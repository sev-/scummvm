/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef DIRECTOR_FLASH_SCRIPT_H
#define DIRECTOR_FLASH_SCRIPT_H

#include "common/array.h"
#include "common/hashmap.h"
#include "common/hash-str.h"
#include "common/ptr.h"
#include "common/random.h"
#include "common/str.h"
#include "common/str-array.h"
#include "common/stream.h"
#include "common/ustr.h"
#include "director/flash/filter.h"

namespace Director {

namespace Flash {

struct Clip;
struct ColorTransform;
struct Object;
class Player;
class Script;

struct Value {
	enum Type {
		kUndefined,
		kNull,
		kBoolean,
		kNumber,
		kString,
		kObject
	};

	Value() {}
	Value(double value) : type(kNumber), number(value) {}
	Value(int value) : type(kNumber), number(value) {}
	Value(uint value) : type(kNumber), number(value) {}
	Value(long value) : type(kNumber), number(value) {}
	Value(unsigned long value) : type(kNumber), number(value) {}
	Value(bool value) : type(kBoolean), number(value) {}
	Value(const char *value) : type(kString), string(value) {}
	Value(const Common::String &value) : type(kString), string(value) {}
	Value(Object *value) : type(value ? kObject : kNull), object(value) {}

	bool isUndefined() const { return type <= kNull; }	// Or null

	Type type = kUndefined;
	double number = 0;		// Also of a boolean
	Common::String string;
	Object *object = nullptr;
};

// Behind the last one all are undefined
class Values : public Common::Array<Value> {
public:
	const Value &get(uint index) const { return index < size() ? (*this)[index] : _none; }

private:
	Value _none;
};

typedef Value (*Native)(Script &script, const Value &self, const Values &args);

struct Property {
	enum Flags {
		kHidden = 1 << 0,		// From "for in"
		kPermanent = 1 << 1,
		kReadOnly = 1 << 2
	};

	Common::String name;
	Value value;
	int flags = 0;
	Object *getter = nullptr, *setter = nullptr;
	bool isDeleted = false;
};

// Hears of new values of a property before they are set, and can change them
struct Watch {
	Common::String name;
	Value function, data;
	int depth = 0;		// Of calls in its own calls
};

// They live until nothing leads to them any more, see Script::collect()
struct Object {
	enum Kind {
		kPlain,
		kArray,
		kFunction,
		kSuper,
		kClip,
		kBox,		// A string, number or boolean as an object
		kDate,
		kColor,
		kSound,
		kTextFormat,
		kShared,
		kXML,
		kColorTransform,	// These are of Flash 8
		kTransform,
		kFilter,
		kBitmap,
		kForeign
	};

	Object(Kind kind_ = kPlain) : kind(kind_) {}
	virtual ~Object() {}

	Property *find(const Common::String &name, bool isExact);	// Only its own, or null
	Property &make(const Common::String &name, bool isExact);
	void set(const char *name, const Value &value, int flags = Property::kHidden) { Property &property = make(name, false); property.value = value; property.flags = flags; }

	const Kind kind;
	Object *prototype = nullptr;
	Common::Array<Property> properties;	// In the order they were made
	Common::HashMap<Common::String, uint> index;	// By names in lower case, those with the same one follow each other
	Common::Array<Object *> interfaces;
	Common::Array<Watch> watches;
	bool isReached = false;
	uint deleted = 0;
};

struct ArrayObject : public Object {
	ArrayObject() : Object(kArray) {}
	Values items;
};

struct BoxObject : public Object {
	BoxObject(const Value &value_) : Object(kBox), value(value_) {}
	Value value;
};

struct DateObject : public Object {
	DateObject() : Object(kDate) {}
	double time = 0;	// Milliseconds since 1970, UTC
};

// Of a sprite, button or text. It stays when that is gone, but does nothing any more
struct ClipObject : public Object {
	ClipObject(const Common::SharedPtr<Clip> &clip_) : Object(kClip), clip(clip_) {}
	Common::SharedPtr<Clip> clip;
};

// The target of a color, transform or sound, the movie if there is none
struct TargetObject : public Object {
	TargetObject(Kind kind_) : Object(kind_) {}
	Common::SharedPtr<Clip> clip;
	Common::String path;	// Of the clip for a Color or Sound, which look for it each time
	bool isGlobal = false;	// For all sounds
	Common::String sound;	// Its name
	uint number = 0;		// For the player of the sounds
};

// Its data is in a file
struct SharedObject : public Object {
	SharedObject() : Object(kShared) {}
	Common::String name, fileName;
	Common::Array<byte> saved;	// What the file has, empty without one
};

struct FilterObject : public Object {
	FilterObject(const Filter &filter_) : Object(kFilter), filter(filter_) {}
	Filter filter;
};

// Sprites can show it as well, and see its changes
struct BitmapObject : public Object {
	BitmapObject(const Common::SharedPtr<Bitmap> &bitmap_) : Object(kBitmap), bitmap(bitmap_) {}
	Common::SharedPtr<Bitmap> bitmap;	// Null as soon as it is disposed
};

typedef Common::Array<byte> Code;

struct FunctionObject : public Object {
	enum Flags {
		kPreloadThis = 1 << 0,
		kNoThis = 1 << 1,
		kPreloadArguments = 1 << 2,
		kNoArguments = 1 << 3,
		kPreloadSuper = 1 << 4,
		kNoSuper = 1 << 5,
		kPreloadRoot = 1 << 6,
		kPreloadParent = 1 << 7,
		kPreloadGlobal = 1 << 8
	};

	FunctionObject() : Object(kFunction) {}

	Native native = nullptr;
	Common::String name;
	// One of the movie
	const Code *code = nullptr;
	int version = 0;
	uint start = 0, end = 0;
	Common::SharedPtr<Common::StringArray> pool;
	Common::StringArray params;
	Common::Array<byte> paramRegisters;	// 0 for a variable
	int registerCount = 0, flags = 0;
	bool hasRegisters = false;			// It has its own ones
	Common::Array<Object *> scopes;		// Where it was made
	Object *target = nullptr;
};

// "super" in a method: the object, but methods come from what is above the owner of the current one
struct SuperObject : public Object {
	SuperObject(Object *self_, Object *owner_) : Object(kSuper), self(self_), owner(owner_) {}
	Object *self, *owner;
};

// Keeps an object for somebody outside of the movie. Both are null as soon as the movie ends
struct Reference {
	Reference(Script &script_, Object *object_);
	Reference(const Reference &source);
	virtual ~Reference();
	Reference &operator=(const Reference &source) = delete;

	Script *script;
	Object *object;
};

// An object of another movie. This one can keep it and give it back. Each movie has its own names, so this one finds only
// the variables which it has set itself, and the properties of clips
struct ForeignObject : public Object {
	ForeignObject(const Reference &source_) : Object(kForeign), source(source_) {}
	Common::SharedPtr<Clip> getClip() const { return source.object && source.object->kind == kClip ? static_cast<ClipObject *>(source.object)->clip : Common::SharedPtr<Clip>(); }
	bool isFunction() const { return source.object && source.object->kind == kFunction; }
	const Reference source;
};

// Can answer the calls of functions instead of the movie
struct Host {
	virtual ~Host() {}
	// The object is null for functions which are no methods. False if the movie shall do it
	virtual bool call(Script &script, Object *object, const Common::String &name, const Values &args, Value &result) = 0;
};

// Runs the actions of a movie, ActionScript 1 and 2
class Script {
public:
	Script(Player &player, int version);
	~Script();

	void run(const Common::SharedPtr<Clip> &clip, const Code &code);
	// Calls a function which the clip can have, true if it does
	bool callHandler(const Common::SharedPtr<Clip> &clip, const char *name, const Values &args = Values());
	void step(uint32 now);		// Timers
	void collect();				// Not while something runs
	void reach(Object *object);	// It is still needed
	void reachClip(Clip &clip);
	bool isRunning() const { return _depth > 0; }

	// For Lingo and texts: paths with dots or slashes and a name
	bool getVariable(const Common::SharedPtr<Clip> &from, const Common::String &path, Value &value);
	void setVariable(const Common::SharedPtr<Clip> &from, const Common::String &path, const Value &value);
	bool callFunction(Object *object, const Common::String &name, const Values &args, Value &result);	// False if there is none
	Value create(const Common::String &className, const Value &constructor, const Values &args);

	double toNumber(const Value &value);
	int toInt(const Value &value);
	bool toBoolean(const Value &value) const;
	Common::String toString(const Value &value);
	Object *toObject(const Value &value);	// Or null
	Value toPrimitive(const Value &value, bool isNumber = true);

	Value get(Object *object, const Common::String &name, Object **owner = nullptr);
	Value get(const Value &value, const Common::String &name) { return get(toObject(value), name); }
	void set(Object *object, const Common::String &name, const Value &value);
	Watch *findWatch(Object *object, const Common::String &name);	// Or null
	bool has(Object *object, const Common::String &name);
	bool remove(Object *object, const Common::String &name);
	void listNames(Object *object, Common::StringArray &names);	// For "for in", the last one first
	Value call(const Value &function, const Value &self, const Values &args, Object *owner = nullptr);
	Value callMethod(const Value &value, const Common::String &name, const Values &args);
	Value construct(const Value &function, const Values &args);
	bool isInstance(Object *object, Object *constructor);

	template<class T>
	T *add(T *object) {
		_objects.push_back(object);
		return object;
	}
	Object *createObject(const char *className = "Object");	// Plain, with the prototype of the class
	ArrayObject *createArray();
	FunctionObject *createFunction(Native native);
	Object *getForeignObject(const Reference &source);	// Always the same one
	ClipObject *getClipObject(const Common::SharedPtr<Clip> &clip);
	Object *getPrototype(const Common::String &className);
	Common::SharedPtr<Clip> toClip(const Value &value, bool isFromBase = false);	// Also a path, or null
	Common::SharedPtr<Clip> getTarget() const;	// Of the actions which run

	static bool compareNames(const Common::String &a, const Common::String &b, bool isExact) { return isExact ? a == b : a.equalsIgnoreCase(b); }
	bool isExact() const { return _version >= 7 && !_isLingo; }
	bool _isLingo = false;		// Its names can be written in any case
	bool isEqual(const Value &a, const Value &b, bool isStrict = false);
	Value isLess(const Value &a, const Value &b);	// Undefined if one is no number

	struct Timer {
		uint id;
		Value function;		// Or an object and the name of its method
		Common::String method;
		Values args;
		uint32 interval, next;
		bool isOnce;
	};

	struct Load {
		Value target;		// A clip, XML or LoadVars
		Common::String url;
	};
	void startLoading(const Value &target, const Common::String &url);
	Common::String toFileName(const Common::String &url, bool hasVariables) const;	// For a clip
	void finishLoading();

	Player &_player;
	int _version;				// Of the movie whose actions run, many rules depend on it
	Object *_global = nullptr;
	Common::Array<Timer> _timers;
	uint _timerCount = 0;
	Common::Array<Load> _loads;
	Common::Array<TargetObject *> _playingSounds;	// They want to know when it ends
	Common::HashMap<Common::String, Object *, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _classes;	// By the names of the characters which get them
	Common::RandomSource _random{"director_flash"};
	Common::SharedPtr<Host> _host;	// Or null
	Common::Array<Reference *> _references;
	Common::Array<SharedObject *> _sharedObjects;	// Each one once
	void saveSharedObjects();
	Value _exception;
	bool _isThrown = false;

private:
	struct Activation {
		const Code *code = nullptr;
		Common::SharedPtr<Common::StringArray> pool;
		Common::Array<Object *> scopes;	// The last one is the innermost
		Object *base = nullptr, *target = nullptr;
		Object *locals = nullptr;		// Null outside of functions
		Value self;
		Object *callee = nullptr, *owner = nullptr, *arguments = nullptr;
		bool isForeign = false;		// The function of another movie
		Values *registers = nullptr;
		Value result;
	};

	void addClasses();
	bool execute(Activation &activation, uint start, uint end);	// False after a return
	void executeSimple(byte code);
	void executeTimeline(Activation &activation, byte code, const byte *data, uint size);
	void executeObject(Activation &activation, byte code);
	void push(const Activation &activation, const byte *data, uint size);
	FunctionObject *readFunction(Activation &activation, byte code, const byte *data, uint size, uint pos);
	Value getName(Activation &activation, const Common::String &name, Value *self = nullptr);
	void setName(Activation &activation, const Common::String &name, const Value &value);
	void setTarget(Activation &activation, const Value &target);
	void openLink(const Common::String &url, const Common::String &window, byte flags);
	bool callHost(Object *object, const Common::String &name, const Values &args, Value &result);
	Object *findPath(const Common::String &path, Object *from, Common::String &name);
	Value takeProperty(int index, const Common::SharedPtr<Clip> &clip);
	void putProperty(int index, const Common::SharedPtr<Clip> &clip, const Value &value);

	Value pop();
	void push(const Value &value) { _stack.push_back(value); }
	void takeArgs(Values &args);
	void reach(const Value &value) { reach(value.object); }

	Common::Array<Object *> _objects;
	uint _nextCollection = 10000;
	Common::Array<Object *> _reached;
	Values _stack;
	Values _registers;		// Outside of functions
	Activation *_activation = nullptr;
	Object *_objectPrototype = nullptr, *_functionPrototype = nullptr;
	int _depth = 0;
	uint32 _deadline = 0;
	uint _jumps = 0;
	bool _isStopped = false;	// It took too long
};

// Classes which are part of the player
struct NativeMethod {
	const char *name;
	Native native;
};

Common::String formatNumber(double value, int radix = 10);
double parseNumber(const Common::String &text, int version);
Common::U32String decodeText(int version, const Common::String &text);	// Since version 6 texts are UTF-8
Common::String encodeText(int version, const Common::U32String &text);

// Members which are no variables, such as _x. False if there is none with this name
bool getClipProperty(Script &script, const Common::SharedPtr<Clip> &clip, const Common::String &name, Value &value);
bool setClipProperty(Script &script, const Common::SharedPtr<Clip> &clip, const Common::String &name, const Value &value);
extern const char *const clipProperties[22];	// As numbered in the actions

void addCoreClasses(Script &script);
void addMovieClasses(Script &script);
void addVersion(Script &script, const Common::SharedPtr<Clip> &level);
void addSharedClass(Script &script);
void addXMLClasses(Script &script);
Common::SeekableReadStream *openFile(const Common::String &url);	// Next to the movie, or null. Not from the network
void reachNode(const Object &object, Common::Array<Object *> &found);	// All it leads to, also null
Object *createXML(Script &script, const Common::String &text);
Common::String getXMLText(Script &script, Object &object);
Common::String escapeText(const Common::String &text);		// For addresses
Common::String unescapeText(const Common::String &text);
void addBroadcaster(Script &script, Object *object);	// It can have listeners
FunctionObject *addClass(Script &script, const char *name, Native constructor, const NativeMethod *methods, const NativeMethod *statics = nullptr, Object *package = nullptr);	// The global object without a package
void addAccessor(Script &script, Object *object, const char *name, Native getter, Native setter = nullptr, int flags = 0);

// The package flash of version 8
void addGeometry(Script &script, Object *package);
void addFilters(Script &script, Object *package);
void addBitmapData(Script &script, Object *package);
Value createFlash(Script &script, const char *package, const char *name, const Values &args);	// An object of such a class
Value createRectangle(Script &script, double x, double y, double width, double height);
Value createTransform(Script &script, const Common::SharedPtr<Clip> &clip);
void copyTransform(Script &script, Clip &clip, const Value &source);
bool readMatrix(Script &script, const Value &value, Common::SWFMatrix &matrix);		// These are false if it is something else
bool readRectangle(Script &script, const Value &value, Common::Rect32 &rect);
bool readColors(Script &script, const Value &value, ColorTransform &colors);
void getItems(Script &script, const Value &array, Values &items);
void readFilters(Script &script, const Value &array, Common::Array<Filter> &filters);
Value createFilters(Script &script, const Common::Array<Filter> &filters);
BitmapObject *getBitmap(const Value &value);		// Null if it is disposed
uint32 multiplyColor(uint32 color);		// By its alpha, as the bitmaps of scripts are kept
uint32 unmultiply(uint32 color);
int getBlendMode(Script &script, const Value &value);	// 0 if there is none with this name
extern const char *const blendModes[14];

} // End of namespace Flash

} // End of namespace Director

#endif
