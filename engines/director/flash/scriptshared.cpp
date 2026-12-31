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

#include "common/memstream.h"
#include "common/savefile.h"
#include "common/system.h"

#include "director/director.h"
#include "director/movie.h"
#include "director/util.h"
#include "director/flash/player.h"
#include "director/flash/script.h"

namespace Director {

namespace Flash {

// Data which movies keep for the next time. The files are those of the original player, in its format AMF 0:
// "00 BF", the size of all behind it, "TCSO", 00 04, four zeros, the name, four zeros, then the
// variables of "data", each one with a zero at its end

enum {
	kSharedHeaderSize = 6,
	kMaxSharedDepth = 100
};

enum SharedType {
	kSharedNumber = 0,
	kSharedBoolean = 1,
	kSharedString = 2,
	kSharedObject = 3,
	kSharedNull = 5,
	kSharedUndefined = 6,
	kSharedReference = 7,	// To an object which was there before
	kSharedArray = 8,
	kSharedEnd = 9,
	kSharedList = 10,
	kSharedDate = 11,
	kSharedLongString = 12,
	kSharedUnsupported = 13,
	kSharedXML = 15,
	kSharedClass = 16
};

class SharedWriter {
public:
	SharedWriter(Script &script) : _script(script) {}

	void writeName(const Common::String &name) {
		const uint size = MIN<uint>(name.size(), 0xffff);
		stream.writeUint16BE(size);
		stream.write(name.c_str(), size);
	}

	bool writeVariables(Object *object, bool hasEnds) {
		bool isEmpty = true;
		_objects.push_back(object);

		if (object->kind == Object::kArray) {
			const Values &items = static_cast<ArrayObject *>(object)->items;
			for (uint i = 0; i < items.size(); i++) {
				writeName(Common::String::format("%u", i));
				writeValue(items[i]);
			}
		}

		for (uint i = 0; i < object->properties.size(); i++) {
			const Property &property = object->properties[i];
			if (property.isDeleted || (property.flags & Property::kHidden) || (property.value.object && property.value.object->kind == Object::kFunction))
				continue;

			isEmpty = false;
			writeName(property.name);
			writeValue(property.value);
			if (hasEnds)
				stream.writeByte(0);
		}

		return !isEmpty;
	}

	Common::MemoryWriteStreamDynamic stream{DisposeAfterUse::YES};

private:
	void writeValue(const Value &value) {
		switch (value.type) {
		case Value::kNumber:
			stream.writeByte(kSharedNumber);
			stream.writeDoubleBE(value.number);
			break;

		case Value::kBoolean:
			stream.writeByte(kSharedBoolean);
			stream.writeByte(value.number != 0);
			break;

		case Value::kString:
			if (value.string.size() > 0xffff) {
				stream.writeByte(kSharedLongString);
				stream.writeUint32BE(value.string.size());
				stream.write(value.string.c_str(), value.string.size());
			} else {
				stream.writeByte(kSharedString);
				writeName(value.string);
			}
			break;

		case Value::kNull:
			stream.writeByte(kSharedNull);
			break;

		case Value::kObject:
			writeObject(value.object);
			break;

		default:
			stream.writeByte(kSharedUndefined);
			break;
		}
	}

	void writeObject(Object *object) {
		for (uint i = 0; i < _objects.size() && i <= 0xffff; i++) {
			if (_objects[i] == object) {
				stream.writeByte(kSharedReference);
				stream.writeUint16BE(i);
				return;
			}
		}

		if (object->kind == Object::kDate) {
			stream.writeByte(kSharedDate);
			stream.writeDoubleBE(static_cast<DateObject *>(object)->time);
			stream.writeUint16BE(0);	// Minutes to UTC
			return;
		}

		if (object->kind == Object::kXML) {
			const Common::String text = getXMLText(_script, *object);
			stream.writeByte(kSharedXML);
			stream.writeUint32BE(text.size());
			stream.write(text.c_str(), text.size());
			return;
		}

		if ((object->kind != Object::kPlain && object->kind != Object::kArray) || _depth >= kMaxSharedDepth) {
			stream.writeByte(kSharedUnsupported);
			return;
		}

		_depth++;

		if (object->kind == Object::kArray) {
			stream.writeByte(kSharedArray);
			stream.writeUint32BE(static_cast<ArrayObject *>(object)->items.size());
		} else {
			const Common::String *className = nullptr;
			const Value constructor = _script.get(object, "constructor");
			for (auto &it : _script._classes)
				if (constructor.object && it._value == constructor.object)
					className = &it._key;

			stream.writeByte(className ? kSharedClass : kSharedObject);
			if (className)
				writeName(*className);
		}

		writeVariables(object, false);
		_depth--;
		stream.writeUint16BE(0);
		stream.writeByte(kSharedEnd);
	}

	Script &_script;
	Common::Array<Object *> _objects;
	int _depth = 0;
};

class SharedReader {
public:
	SharedReader(Script &script, const Common::Array<byte> &data) : _script(script), _stream(data.data(), data.size()) {}

	void read(const Common::String &name, Object *data) {
		_stream.skip(kSharedHeaderSize);
		const uint32 tag = _stream.readUint32BE();
		const uint16 version = _stream.readUint16BE();
		_stream.skip(4);
		if (tag != MKTAG('T', 'C', 'S', 'O') || version != 4 || readName() != name || _stream.readUint32BE()) {
			warning("Flash::SharedReader::read(): Unknown format of %s", name.c_str());
			return;
		}

		_objects.push_back(data);

		while (_stream.pos() < _stream.size()) {
			const Common::String variable = readName();
			const Value value = readValue();
			_stream.readByte();
			if (_stream.eos() || _isBroken)
				break;

			_script.set(data, variable, value);
		}
	}

private:
	Common::String readText(uint32 size) {
		size = MIN<uint32>(size, _stream.size() - _stream.pos());
		return _stream.readString(0, size);
	}

	Common::String readName() { return readText(_stream.readUint16BE()); }

	Value readObject(Object *object) {
		_objects.push_back(object);
		if (++_depth > kMaxSharedDepth)
			_isBroken = true;

		while (!_isBroken) {
			const Common::String name = readName();
			if (name.empty()) {
				_isBroken = _stream.readByte() != kSharedEnd;
				break;
			}

			const Value value = readValue();
			_script.set(object, name, value);
		}

		_depth--;

		return Value(object);
	}

	Value readValue() {
		const byte type = _stream.readByte();
		if (_stream.eos()) {
			_isBroken = true;
			return Value();
		}

		switch (type) {
		case kSharedNumber:
			return Value(_stream.readDoubleBE());

		case kSharedBoolean:
			return Value(_stream.readByte() != 0);

		case kSharedString:
			return Value(readName());

		case kSharedLongString:
			return Value(readText(_stream.readUint32BE()));

		case kSharedXML:
			return Value(createXML(_script, readText(_stream.readUint32BE())));

		case kSharedObject:
			return readObject(_script.createObject());

		case kSharedClass: {
			Object *object = _script.createObject();
			const Common::String className = readName();
			if (_script._classes.contains(className))
				object->prototype = _script.get(_script._classes[className], "prototype").object;
			return readObject(object);
		}

		case kSharedNull:
			return Value(static_cast<Object *>(nullptr));

		case kSharedReference: {
			const uint16 index = _stream.readUint16BE();
			return index < _objects.size() ? Value(_objects[index]) : Value();
		}

		case kSharedArray:
			_stream.skip(4);
			return readObject(_script.createArray());

		case kSharedList: {
			ArrayObject *array = _script.createArray();
			_objects.push_back(array);
			if (++_depth > kMaxSharedDepth)
				_isBroken = true;
			for (uint32 count = _stream.readUint32BE(); count && !_isBroken; count--)
				array->items.push_back(readValue());

			_depth--;
			return Value(array);
		}

		case kSharedDate: {
			DateObject *date = _script.add(new DateObject());
			date->prototype = _script.getPrototype("Date");
			date->time = _stream.readDoubleBE();
			_stream.skip(2);
			return Value(date);
		}

		case kSharedUndefined:
		case kSharedUnsupported:
			return Value();

		default:
			_isBroken = true;
			return Value();
		}
	}

	Script &_script;
	Common::MemoryReadStream _stream;
	Common::Array<Object *> _objects;
	bool _isBroken = false;
	int _depth = 0;
};

// False if there is nothing in it
static bool writeShared(Script &script, SharedObject &shared, Common::Array<byte> &bytes) {
	SharedWriter writer(script);
	writer.stream.writeUint16BE(0xbf);
	writer.stream.writeUint32BE(0);
	writer.stream.writeUint32BE(MKTAG('T', 'C', 'S', 'O'));
	writer.stream.writeUint16BE(4);
	writer.stream.writeUint32BE(0);
	writer.writeName(shared.name);
	writer.stream.writeUint32BE(0);

	Object *data = script.get(&shared, "data").object;
	const bool hasData = data && writer.writeVariables(data, true);
	bytes.assign(writer.stream.getData(), writer.stream.getData() + writer.stream.size());
	WRITE_BE_UINT32(&bytes[2], bytes.size() - kSharedHeaderSize);

	return hasData;
}

static bool saveShared(Script &script, SharedObject &shared) {
	Common::Array<byte> bytes;
	const bool hasData = writeShared(script, shared, bytes);
	if (!hasData)
		bytes.clear();
	if (bytes == shared.saved)
		return true;

	Common::SaveFileManager *saves = g_system->getSavefileManager();
	if (hasData) {
		Common::ScopedPtr<Common::OutSaveFile> file(saves->openForSaving(shared.fileName, false));
		if (!file)
			return false;

		file->write(bytes.data(), bytes.size());
		file->finalize();
		if (file->err())
			return false;
	} else {
		saves->removeSavefile(shared.fileName);
	}

	shared.saved = bytes;

	return true;
}

void Script::saveSharedObjects() {
	for (SharedObject *shared : _sharedObjects)
		if (!saveShared(*this, *shared))
			warning("Flash::Script::saveSharedObjects(): Cannot write %s", shared->fileName.c_str());
}

static SharedObject *toShared(const Value &self) {
	return self.object && self.object->kind == Object::kShared ? static_cast<SharedObject *>(self.object) : nullptr;
}

static bool isSharedName(const Common::String &name) {
	for (uint i = 0; i < name.size(); i++)
		if ((byte)name[i] < 32 || strchr("~&\\;:\"',<>? #", name[i]))
			return false;
	return !name.empty() && !name.contains("//") && !name.contains("/../") && !name.hasPrefix("../");
}

// The name and the folder: a part of the path of the movie, all movies below it have the same object
static Value sharedGetLocal(Script &script, const Value &self, const Values &args) {
	const Value none(static_cast<Object *>(nullptr));
	Common::String name = args.size() ? script.toString(args[0]) : Common::String();
	if (!args.size() || !isSharedName(name))
		return none;

	Common::String url = script._player._url;
	const size_t protocol = url.find("://");
	if (protocol != Common::String::npos) {
		const size_t start = url.find('/', protocol + 3);
		url = start == Common::String::npos ? Common::String("/") : url.substr(start);
	}

	if (url.empty())	// It is a part of the movie of Director
		url = "/" + g_director->getCurrentMovie()->getMacName();
	Common::String path = args.get(1).isUndefined() ? url : script.toString(args[1]);
	if (path.size() > 1 && path.hasSuffix("/"))
		path.deleteLastChar();
	if (path != "/" && !url.equalsIgnoreCase(path) && !url.hasPrefixIgnoreCase(path + "/"))
		return none;
	if (name[0] == '/')
		name.deleteChar(0);

	Common::String fileName = (path == "/" ? Common::String() : path.substr(1) + "-") + name + ".sol";
	for (uint i = 0; i < fileName.size(); i++)
		if (strchr("/\\:", fileName[i]))
			fileName.setChar('_', i);

	fileName = savePrefix() + "flash-" + fileName;
	for (SharedObject *shared : script._sharedObjects)
		if (shared->fileName == fileName)
			return Value(shared);

	SharedObject *shared = script.add(new SharedObject());
	shared->prototype = script.getPrototype("SharedObject");
	shared->name = name;
	shared->fileName = fileName;
	Object *data = script.createObject();
	shared->set("data", Value(data), Property::kPermanent | Property::kReadOnly);
	script._sharedObjects.push_back(shared);

	Common::ScopedPtr<Common::InSaveFile> file(g_system->getSavefileManager()->openForLoading(fileName));
	if (file) {
		shared->saved.resize(file->size());
		file->read(shared->saved.data(), shared->saved.size());
		SharedReader(script, shared->saved).read(name, data);
	}

	return Value(shared);
}

static Value sharedFlush(Script &script, const Value &self, const Values &args) {
	SharedObject *shared = toShared(self);
	return shared ? Value(saveShared(script, *shared)) : Value();
}

static Value sharedGetSize(Script &script, const Value &self, const Values &args) {
	SharedObject *shared = toShared(self);
	Common::Array<byte> bytes;
	return shared ? Value((double)(writeShared(script, *shared, bytes) ? bytes.size() : 0)) : Value();
}

static Value sharedClear(Script &script, const Value &self, const Values &args) {
	if (SharedObject *shared = toShared(self)) {
		shared->set("data", Value(script.createObject()), Property::kPermanent | Property::kReadOnly);
		saveShared(script, *shared);
	}
	return Value();
}

static Value sharedClose(Script &script, const Value &self, const Values &args) {
	if (SharedObject *shared = toShared(self))
		saveShared(script, *shared);
	return Value();
}

static Value sharedNothing(Script &script, const Value &self, const Values &args) {
	return Value();
}

static Value sharedGetRemote(Script &script, const Value &self, const Values &args) {
	warning("STUB: Flash::sharedGetRemote(): There are no servers");
	return Value(static_cast<Object *>(nullptr));
}

void addSharedClass(Script &script) {
	static const NativeMethod methods[] = {
		{ "clear", sharedClear },
		{ "close", sharedClose },
		{ "connect", sharedNothing },
		{ "flush", sharedFlush },
		{ "getSize", sharedGetSize },
		{ "send", sharedNothing },
		{ "setFps", sharedNothing },
		{ nullptr, nullptr }
	};

	static const NativeMethod statics[] = { { "getLocal", sharedGetLocal }, { "getRemote", sharedGetRemote }, { nullptr, nullptr } };
	addClass(script, "SharedObject", sharedNothing, methods, statics);
}

} // End of namespace Flash

} // End of namespace Director
