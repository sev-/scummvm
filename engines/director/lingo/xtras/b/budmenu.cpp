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
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xtras/b/budmenu.h"

/**************************************************
 *
 * USED IN:
 * Biont3D
 *
 **************************************************/

/*
-- xtra BudMenu
new object me

* bmMenu *                      -- shows a menu, returns the text of the chosen item

The Xtra for Director (budmenu.x32, "Buddy Menu") is needed to implement it: only the one for Authorware
(budmenu.u32) is known, which has other functions (mCreatePopupMenu, mAppendMenu, mTrackPopupMenu, ...).
 */

namespace Director {

const char *const BudMenuXtra::xlibName = "BudMenu";
const XlibFileDesc BudMenuXtra::fileNames[] = {
	{ "budmenu",   nullptr },
	{ "Buddy Menu Xtra", nullptr },
	{ nullptr,        nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",				BudMenuXtra::m_new,		 0, 0,	500 },
	{ nullptr, nullptr, 0, 0, 0 }
};

static const BuiltinProto xlibBuiltins[] = {
	{ "bmMenu", BudMenuXtra::m_bmMenu, -1, 0, 500, HBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

BudMenuXtraObject::BudMenuXtraObject(ObjectType ObjectType) : Object<BudMenuXtraObject>("BudMenu") {
	_objType = ObjectType;
}

bool BudMenuXtraObject::hasProp(const Common::String &propName) {
	return (propName == "name");
}

Datum BudMenuXtraObject::getProp(const Common::String &propName) {
	if (propName == "name")
		return Datum(BudMenuXtra::xlibName);
	warning("BudMenuXtra::getProp: unknown property '%s'", propName.c_str());
	return Datum();
}

void BudMenuXtra::open(ObjectType type, const Common::Path &path) {
	BudMenuXtraObject::initMethods(xlibMethods);
	BudMenuXtraObject *xobj = new BudMenuXtraObject(type);
	if (type == kXtraObj) {
		g_lingo->_openXtras.push_back(xlibName);
		g_lingo->_openXtraObjects.push_back(xobj);
	}

	g_lingo->exposeXObject(xlibName, xobj);
	g_lingo->initBuiltIns(xlibBuiltins);
}

void BudMenuXtra::close(ObjectType type) {
	BudMenuXtraObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

void BudMenuXtra::m_new(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(g_lingo->_state->me);
}

// Nothing is chosen
XOBJSTUB(BudMenuXtra::m_bmMenu, "")

} // End of namespace Director
