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
#include "director/director.h"
#include "director/movie.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-code.h"
#include "director/lingo/lingo-values.h"
#include "director/lingo/xtras-cast/flashobject.h"

namespace Director {

const uint kMaxCallbackArgs = 13;

// Lingo writes the names of a movie in any case
class LingoNames {
public:
	LingoNames(Flash::Script &script) : _script(script), _wasLingo(script._isLingo) { script._isLingo = true; }
	~LingoNames() { _script._isLingo = _wasLingo; }

private:
	Flash::Script &_script;
	const bool _wasLingo;
};

static FlashObject *getFlashObject(const Datum &value) {
	return value.type == OBJECT ? dynamic_cast<FlashObject *>(value.u.obj) : nullptr;
}

// What it is for a property. As an argument, everything unknown is 0
static Flash::Value toValue(const Flash::Script &script, const Datum &value, bool isArgument) {
	switch (value.type) {
	case INT:
		return Flash::Value(value.u.i);

	case FLOAT:
		return Flash::Value(isArgument ? (double)(float)value.u.f : value.u.f);

	case STRING:
		return Flash::Value(value.asString());

	case SYMBOL:
		if (isArgument && (g_director->getVersion() < 1000 || g_director->getVersion() >= 1100))
			return Flash::Value(value.asString());
		break;

	case OBJECT: {
		FlashObject *object = getFlashObject(value);
		if (!object || !object->script)
			break;
		if (object->script == &script)
			return Flash::Value(object->object);

		warning("STUB: A Flash movie cannot use the object of another one, it gets undefined");
		return Flash::Value();
	}

	default:
		break;
	}

	return isArgument ? Flash::Value(0) : Flash::Value();
}

Datum FlashLingo::toDatum(Flash::Script &script, const Flash::Value &value) {
	Datum result;
	switch (value.type) {
	case Flash::Value::kBoolean:
		return Datum(value.number != 0 ? 1 : 0);
	case Flash::Value::kNumber:
		return Datum(value.number);
	case Flash::Value::kString:
		return Datum(value.string);
	case Flash::Value::kObject:
		return Datum(new FlashObject(script, value.object));
	default:
		if (!g_director->getCurrentMovie()->_executionStyle10)
			result.type = NULLVALUE;
		return result;
	}
}

// Functions of a movie for which handlers are called
class FlashCallbacks : public Flash::Host {
public:
	bool call(Flash::Script &script, Flash::Object *object, const Common::String &name, const Flash::Values &args, Flash::Value &result) override;

	struct Callback {
		Datum object;		// VOID for the function of any object
		Common::String name;
		Common::String handler;		// Empty: nothing happens
		Datum script;
	};
	Common::Array<Callback> _callbacks;
};

bool FlashCallbacks::call(Flash::Script &script, Flash::Object *object, const Common::String &name, const Flash::Values &args, Flash::Value &result) {
	for (auto &it : _callbacks) {
		const FlashObject *owner = getFlashObject(it.object);
		if ((owner && owner->object != object) || !it.name.equalsIgnoreCase(name))
			continue;
		if (args.size() > kMaxCallbackArgs)
			return false;

		const Callback callback = it;	// The handler can change them
		result = Flash::Value();
		const bool isMethod = callback.script.type == OBJECT && callback.script.u.obj->getMethod(callback.handler).type != VOIDSYM;
		if (callback.handler.empty() || (!isMethod && g_lingo->getHandler(callback.handler).type == VOIDSYM))
			return true;

		const uint height = g_lingo->_state->stack.size(), frame = g_lingo->_state->callstack.size();
		g_lingo->push(callback.script);
		if (owner)
			g_lingo->push(callback.object);
		for (auto &arg : args)
			g_lingo->push(FlashLingo::toDatum(script, arg));

		LC::call(callback.handler, args.size() + (owner ? 2 : 1), true);
		if (g_lingo->_state->callstack.size() > frame)
			g_lingo->_state->callstack.back()->ignoreErrors = true;
		g_lingo->execute(frame);
		if (g_lingo->_state->stack.size() > height)
			result = toValue(script, g_lingo->pop(), true);
		return true;
	}

	return false;
}

Datum FlashLingo::getVariable(Flash::Player &player, const Common::String &path) {
	Flash::Script &script = player.getScript();
	const LingoNames names(script);
	Flash::Value value;
	return script.getVariable(player.getMain(), path, value) ? toDatum(script, value) : Datum();
}

Datum FlashLingo::newObject(Flash::Player &player, const Common::Array<Datum> &args) {
	Flash::Script &script = player.getScript();
	const LingoNames names(script);
	const Common::String name = args[0].asString();
	Flash::Value function;
	script.getVariable(player.getMain(), name, function);

	// These have no constructor
	static const char *const singles[] = { "Math", "SharedObject", "Camera", "Microphone" };
	for (uint i = 0; i < ARRAYSIZE(singles); i++)
		if (name.equalsIgnoreCase(singles[i]))
			return toDatum(script, function);

	Flash::Values values;
	for (uint i = 1; i < args.size(); i++)
		values.push_back(toValue(script, args[i], true));
	const Datum result = toDatum(script, script.create(name, function, values));
	player.runActions();
	return result;
}

void FlashLingo::setCallback(Flash::Player &player, const Common::Array<Datum> &args) {
	Flash::Script &script = player.getScript();
	if (!script._host)
		script._host.reset(new FlashCallbacks());
	Common::Array<FlashCallbacks::Callback> &callbacks = static_cast<FlashCallbacks &>(*script._host)._callbacks;

	FlashCallbacks::Callback callback;
	if (getFlashObject(args[0]))
		callback.object = args[0];

	callback.name = args[1].asString();
	if (args.size() > 2 && args[2].type == SYMBOL)
		callback.handler = args[2].asString();
	if (args.size() > 3)
		callback.script = args[3];
	else if (g_director->getVersion() < 1100)
		callback.script.type = NULLVALUE;

	const FlashObject *object = getFlashObject(args[0]);
	uint i = 0;
	while (i < callbacks.size()) {
		const FlashObject *other = getFlashObject(callbacks[i].object);
		if ((!object || !other || object->object == other->object) && callbacks[i].name.equalsIgnoreCase(callback.name))
			break;

		i++;
	}

	if (i < callbacks.size())
		callbacks[i] = callback;
	else
		callbacks.push_back(callback);
}

FlashObject::FlashObject(Flash::Script &script_, Flash::Object *object_) :
		Object<FlashObject>(object_->kind == Flash::Object::kArray ? "flashObjectArray" : "flashObject"), Flash::Reference(script_, object_) {
	_objType = kValueObj;
}

FlashObject::FlashObject(const FlashObject &source) : Object<FlashObject>(source), Flash::Reference(source) {}

Common::String FlashObject::asString() {
	return Common::String::format("<FlashObject %x>", (uint)(uintptr)object);
}

bool FlashObject::hasVariable(const Common::String &name) {
	if (!script)
		return false;
	const LingoNames names(*script);
	return script->has(object, name);
}

Datum FlashObject::getProp(const Common::String &propName) {
	if (propName.equalsIgnoreCase("ilk")) {
		Datum result(_name);
		result.type = SYMBOL;
		return result;
	}

	if (!hasVariable(propName))
		return Datum();

	const LingoNames names(*script);
	return FlashLingo::toDatum(*script, script->get(object, propName));
}

void FlashObject::setProp(const Common::String &propName, const Datum &value, bool force) {
	if (!script) {
		g_lingo->lingoError("Property cannot be set, the Flash movie is gone: %s", propName.c_str());
		return;
	}

	// D9 does not make new ones
	const LingoNames names(*script);
	if (force || g_director->getVersion() >= 1000 || script->has(object, propName))
		script->set(object, propName, toValue(*script, value, false));
}

Datum FlashObject::getNames() {
	Datum list;
	list.type = ARRAY;
	list.u.farr = new FArray();

	for (uint i = 0; script && i < object->properties.size(); i++) {
		const Flash::Property &property = object->properties[i];
		if (property.isDeleted || (property.flags & Flash::Property::kHidden))
			continue;

		Datum name(property.name);
		name.type = SYMBOL;
		list.u.farr->arr.push_back(name);
	}

	return list;
}

// Arrays count from 0, a text is the name of a property
Datum FlashObject::getAt(const Datum &index) {
	return getProp(index.type == STRING ? index.asString() : Common::String::format("%d", (int)index.asFloat()));
}

void FlashObject::setAt(const Datum &index, const Datum &value) {
	setProp(index.type == STRING ? index.asString() : Common::String::format("%d", (int)index.asFloat()), value);
}

static bool isIndex(const Datum &index) {
	return index.type == STRING || (index.isNumeric() && index.asFloat() >= 0);
}

// Everything but the methods below is a function of the object
bool FlashObject::call(const Common::String &name, int nargs, bool allowRetVal) {
	if (!script)
		return false;

	const Datum keep(this);
	const bool isSymbol = nargs > 1 && g_lingo->peek(nargs - 2).type == SYMBOL;
	const bool isArray = object->kind == Flash::Object::kArray;
	Datum result;
	if (nargs == 1 && name.equalsIgnoreCase("handler")) {
		g_lingo->dropStack(nargs);
		result = Datum(object->kind == Flash::Object::kFunction ? 1 : 0);
	} else if (nargs == 2 && isSymbol && name.equalsIgnoreCase("propExists")) {
		g_lingo->dropStack(nargs);
		result = Datum(1);	// Of all names
	} else if (name.equalsIgnoreCase("dbgPropList")) {
		g_lingo->dropStack(nargs);
		result = getNames();
	} else if (nargs == 1 && object->kind == Flash::Object::kClip && name.equalsIgnoreCase("toString")) {
		g_lingo->dropStack(nargs);
		result = Datum("[type MovieClip]");
	} else if (nargs == 2 && isSymbol && name.equalsIgnoreCase("count")) {
		g_lingo->dropStack(nargs);
		result = Datum(0);
	} else if (nargs == 2 && isSymbol && (name.equalsIgnoreCase("getProp") || name.equalsIgnoreCase("getaProp") || name.equalsIgnoreCase("getPropRef"))) {
		const Common::String prop = g_lingo->pop().asString();
		g_lingo->dropStack(1);
		result = getProp(prop);
	} else if (nargs == 3 && isSymbol && (name.equalsIgnoreCase("getProp") || name.equalsIgnoreCase("getPropRef"))) {	// a.list[1]
		const Datum index = g_lingo->pop();
		const Datum list = getProp(g_lingo->pop().asString());
		g_lingo->dropStack(1);
		if (FlashObject *other = getFlashObject(list))
			result = other->getAt(index);
	} else if (nargs == 3 && isSymbol && (name.equalsIgnoreCase("setProp") || name.equalsIgnoreCase("setaProp"))) {
		const Datum value = g_lingo->pop();
		const Common::String prop = g_lingo->pop().asString();
		g_lingo->dropStack(1);
		setProp(prop, value);
	} else if (nargs == 4 && isSymbol && name.equalsIgnoreCase("setProp")) {	// a.list[1] = value
		const Datum value = g_lingo->pop(), index = g_lingo->pop();
		const Datum list = getProp(g_lingo->pop().asString());
		g_lingo->dropStack(1);
		if (FlashObject *other = getFlashObject(list))
			other->setAt(index, value);
	} else if (nargs == 2 && name.equalsIgnoreCase("getAt") && isIndex(g_lingo->peek(0)) && (isArray || g_lingo->peek(0).type == STRING)) {
		const Datum index = g_lingo->pop();
		g_lingo->dropStack(1);
		// Behind the end of an array is undefined
		result = index.type != STRING && !hasVariable(Common::String::format("%d", (int)index.asFloat())) ? FlashLingo::toDatum(*script, Flash::Value()) : getAt(index);
	} else if (nargs == 3 && name.equalsIgnoreCase("setAt") && isIndex(g_lingo->peek(1)) && (isArray || g_lingo->peek(1).type == STRING)) {
		const Datum value = g_lingo->pop(), index = g_lingo->pop();
		g_lingo->dropStack(1);
		setAt(index, value);
	} else {
		Flash::Script &flash = *script;
		const LingoNames names(flash);
		Flash::Values args;
		for (int i = nargs - 2; i >= 0; i--)
			args.push_back(toValue(flash, g_lingo->peek(i), true));

		Flash::Value value;
		if (!flash.callFunction(object, name, args, value))
			return false;

		g_lingo->dropStack(nargs);
		result = FlashLingo::toDatum(flash, value);
		if (script)		// The handler of a callback could end the movie
			flash._player.runActions();
	}

	if (allowRetVal)
		g_lingo->push(result);
	else
		g_lingo->_theResult = result;

	return true;
}

} // End of namespace Director
