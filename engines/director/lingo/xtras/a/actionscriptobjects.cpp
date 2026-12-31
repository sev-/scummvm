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

#include "common/system.h"

#include "common/system.h"

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-builtins.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/lingo-values.h"
#include "director/lingo/xtras-cast/flashobject.h"
#include "director/lingo/xtras/a/actionscriptobjects.h"

/**************************************************
 *
 * USED IN:
 * Shipped with Director 9-12
 * thefool
 * tokimemotypegs
 *
 **************************************************/

/*
-- xtra ActionScriptObjects
* newObject string objectType, * --
* setCallback object asObject, string asfunction, symbol lingohandler, * lingoScriptObject --
* clearASObjects --
* commonPlayerOptions symbol type, symbol setting --
 */

/*
Since D9, a part of the Flash Asset. They work without a sprite, with an invisible player.
- newObject(class, ...): an object of ActionScript, like "Array", "XML", "LocalConnection" or "NetConnection". Its properties
  and methods are then used like those of Lingo objects
- setCallback(object, event, #handler, scriptObject): the handler gets the object and then the arguments of the event.
  With two arguments it is the old command for XCMDs
- clearASObjects(): forgets all objects of the invisible player
- commonPlayerOptions(#name, #setting): for the players which members share by the property commonPlayer (stub)
The methods with the same names are in xtras-cast/flashxtra.cpp.
*/

namespace Director {

const char *ActionScriptObjectsXtra::xlibName = "ActionScriptObjects";
const XlibFileDesc ActionScriptObjectsXtra::fileNames[] = {
	{ "ActionScriptObjects",	nullptr },
	{ "Flash Asset",			nullptr },
	{ nullptr,					nullptr },
};

static MethodProto xlibMethods[] = {
	{ nullptr, nullptr, 0, 0, 0 }
};

const BuiltinProto ActionScriptObjectsXtra::builtins[] = {
	{ "newObject",				ActionScriptObjectsXtra::m_newObject,			-1, 0,  900, HBLTIN },
	{ "setCallback",			ActionScriptObjectsXtra::m_setCallback,			-1, 0,  900, HBLTIN },
	{ "clearASObjects",			ActionScriptObjectsXtra::m_clearASObjects,		0, 0,  900, HBLTIN },
	{ "commonPlayerOptions",	ActionScriptObjectsXtra::m_commonPlayerOptions,	2, 2,  900, HBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

ActionScriptObjectsXtraObject::ActionScriptObjectsXtraObject(ObjectType objectType) : Object<ActionScriptObjectsXtraObject>("ActionScriptObjects") {
	_objType = objectType;
}

bool ActionScriptObjectsXtraObject::hasProp(const Common::String &propName) {
	return (propName == "name");
}

Datum ActionScriptObjectsXtraObject::getProp(const Common::String &propName) {
	if (propName == "name")
		return Datum(ActionScriptObjectsXtra::xlibName);
	warning("ActionScriptObjectsXtra::getProp: unknown property '%s'", propName.c_str());
	return Datum();
}

void ActionScriptObjectsXtra::open(ObjectType type, const Common::Path &path) {
	ActionScriptObjectsXtraObject::initMethods(xlibMethods);
	ActionScriptObjectsXtraObject *xobj = new ActionScriptObjectsXtraObject(type);
	if (type == kXtraObj) {
		g_lingo->_openXtras.push_back(xlibName);
		g_lingo->_openXtraObjects.push_back(xobj);
	}

	g_lingo->exposeXObject(xlibName, xobj);
	g_lingo->initBuiltIns(builtins);
}

void ActionScriptObjectsXtra::close(ObjectType type) {
	ActionScriptObjectsXtraObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

// Files which its objects load
void ActionScriptObjectsXtraObject::idle() {
	const Common::SharedPtr<Stage> stage = _stage;
	if (!stage)
		return;
	stage->player.getScript().step(g_system->getMillis());
	stage->player.runActions();
	g_lingo->callIdle(this);
}

ActionScriptObjectsXtraObject::Stage::Stage() {
	movie._version = 7;
	movie._frames.resize(1);
	player.start(movie);
}

static ActionScriptObjectsXtraObject *getXtra() {
	for (auto &it : g_lingo->_openXtraObjects)
		if (ActionScriptObjectsXtraObject *xtra = it.type == OBJECT ? dynamic_cast<ActionScriptObjectsXtraObject *>(it.u.obj) : nullptr)
			return xtra;
	return nullptr;
}

static Common::SharedPtr<ActionScriptObjectsXtraObject::Stage> getStage() {
	ActionScriptObjectsXtraObject *xtra = getXtra();
	if (!xtra)
		return Common::SharedPtr<ActionScriptObjectsXtraObject::Stage>();

	if (!xtra->_stage) {
		xtra->_stage.reset(new ActionScriptObjectsXtraObject::Stage());
		g_lingo->callIdle(xtra);
	}

	return xtra->_stage;
}

void ActionScriptObjectsXtra::m_newObject(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const Common::SharedPtr<ActionScriptObjectsXtraObject::Stage> stage = getStage();
	Datum result;
	if (!nargs || args[0].type != STRING)
		g_lingo->lingoError(nargs ? "String expected" : "Wrong number of parameters");
	else if (stage)
		result = FlashLingo::newObject(stage->player, args);

	g_lingo->push(result);
}

void ActionScriptObjectsXtra::m_setCallback(int nargs) {
	// There is an old command with the same name
	if (nargs == 2) {
		LB::b_setCallBack(nargs);
		return;
	}

	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const Common::SharedPtr<ActionScriptObjectsXtraObject::Stage> stage = getStage();
	if (nargs < 3 || args[2].type != SYMBOL)
		g_lingo->lingoError("Symbol expected");
	else if (stage)
		FlashLingo::setCallback(stage->player, args);

	g_lingo->pushVoid();
}

void ActionScriptObjectsXtra::m_clearASObjects(int nargs) {
	g_lingo->dropStack(nargs);
	if (ActionScriptObjectsXtraObject *xtra = getXtra())
		xtra->_stage.reset();
	g_lingo->pushVoid();
}

// There are no common players
XOBJSTUBV(ActionScriptObjectsXtra::m_commonPlayerOptions)

} // End of namespace Director
