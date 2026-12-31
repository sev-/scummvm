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

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/f/fuji.h"

/**************************************************
 *
 * USED IN:
 * MA-RI-A Ningyoukan no Noroi
 *
 **************************************************/

/*
-- Fuji External Factory. 16Feb95 OKD
--Fuji
I      mNew                --Creates a new instance of the XObject
X      mDispose            --Disposes of XObject instance
S      mPath               --Returns Windows Path
 */

namespace Director {

const char *FujiXObj::xlibName = "Fuji";
const XlibFileDesc FujiXObj::fileNames[] = {
	{ "FUJI", nullptr },
	{ nullptr, nullptr },
};

static MethodProto xlibMethods[] = {
	{ "new",				FujiXObj::m_new,						0, 0,	500 },
	{ "dispose",			FujiXObj::m_dispose,					0, 0,	500 },
	{ "path",				FujiXObj::m_path,						0, 0,	500 },

	{ nullptr, nullptr, 0, 0, 0 }
};

FujiXObject::FujiXObject(ObjectType ObjectType) : Object<FujiXObject>("Fuji") {
	_objType = ObjectType;
}

void FujiXObj::open(ObjectType type, const Common::Path &path) {
	FujiXObject::initMethods(xlibMethods);
	FujiXObject *xobj = new FujiXObject(type);
	g_lingo->exposeXObject(xlibName, xobj);
}

void FujiXObj::close(ObjectType type) {
	FujiXObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

void FujiXObj::m_new(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(g_lingo->_state->me);
}

void FujiXObj::m_dispose(int nargs) {
	g_lingo->dropStack(nargs);
}

void FujiXObj::m_path(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(Common::String("C:\\WINDOWS"));
}

} // End of namespace Director
