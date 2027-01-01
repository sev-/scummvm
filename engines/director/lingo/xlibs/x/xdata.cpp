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

#include "common/formats/ini-file.h"

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/x/xdata.h"
#include "director/lingo/xtras/b/budapi.h"

/**************************************************
 *
 * USED IN:
 * Computerwoche 20 Jahre
 *
 **************************************************/

/*
-- Xdata External Factory. 29Aug95
Xdata
I      mNew                                        --Creates a new instance of the XObject
X      mDispose                                    --Disposes of XObject instance
SSSSS  mGetPrivateProfile, str1, str2, str3, str4  --Returns private profile entry
SSIIII mMciOpenVideo, str, x1, y1, x2, y2          --Opens video and moves window to location
SS     mMciSendString, str                         --Executes MCI command string
S      mMciHideClose                               --Hides and closes video

mGetPrivateProfile: path, section, key, default. The video has the MCI alias "dvideo".
 */

namespace Director {

const char *const XDataXObj::xlibName = "Xdata";
const XlibFileDesc XDataXObj::fileNames[] = {
	{ "Xdata",	nullptr },
	{ nullptr,	nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",				XDataXObj::m_new,				0, 0,	400 },
	{ "getPrivateProfile",	XDataXObj::m_getPrivateProfile,	4, 4,	400 },
	{ "mciOpenVideo",		XDataXObj::m_mciOpenVideo,		5, 5,	400 },
	{ "mciSendString",		XDataXObj::m_mciSendString,		1, 1,	400 },
	{ "mciHideClose",		XDataXObj::m_mciHideClose,		0, 0,	400 },
	{ nullptr, nullptr, 0, 0, 0 }
};

void XDataXObj::open(ObjectType type, const Common::Path &path) {
	XDataXObject::initMethods(xlibMethods);
	g_lingo->exposeXObject(xlibName, new XDataXObject(type));
}

void XDataXObj::close(ObjectType type) {
	XDataXObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

XDataXObject::XDataXObject(ObjectType objType) : Object<XDataXObject>("Xdata") {
	_objType = objType;
}

void XDataXObj::m_new(int nargs) {
	g_lingo->push(g_lingo->_state->me);
}

void XDataXObj::m_getPrivateProfile(int nargs) {
	Common::String value = g_lingo->pop().asString();
	const Common::String key = g_lingo->pop().asString();
	const Common::String section = g_lingo->pop().asString();
	const Common::String path = g_lingo->pop().asString();

	Common::INIFile ini;
	BudAPIXtra::loadIni(ini, path);
	ini.getKey(key, section, value);
	g_lingo->push(value.substr(0, 62));
}

void XDataXObj::m_mciSendString(int nargs) {
	const Common::String command = g_lingo->pop().asString();
	const Datum oldResult = g_lingo->_theResult;
	if (!command.empty())
		g_lingo->func_mci(command);
	const Common::String result = command.empty() ? "" : g_lingo->_theResult.asString();
	g_lingo->_theResult = oldResult;
	g_lingo->push(result.hasPrefix("MCI Error:") ? Common::String() : result);
}

// MCI plays only sounds
XOBJSTUB(XDataXObj::m_mciOpenVideo, "")
XOBJSTUB(XDataXObj::m_mciHideClose, "OK")

} // End of namespace Director
