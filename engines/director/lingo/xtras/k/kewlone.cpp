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

#include "common/tokenizer.h"

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-builtins.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xtras/f/fileio.h"
#include "director/lingo/xtras/k/kewlone.h"

/**************************************************
 *
 * USED IN:
 * Adventure Elf
 *
 **************************************************/

/*
xtra kewlOne
new object me, integer gameID
retrieveGameID object me -- pass the gameID back
-- Template handlers --
* kewlOpenURL string theURL -- open a browser window to the specified URL
* kewlDummy -- dummy procedure
* kewlFolderGetSpecialPath string folderType -- get a special folder path
* kewlCreateDir string thePath  -- creates a directory
* kewlCopyFile string sourcePath, string destPath, int failIfExists  -- copies a file
* kewlLinkCreate string appPath, string linkPath -- create a file link
* kewlFolderExists string path -- checks to see if a folder exists
* kewlFileExists string path -- checks to see if a file exists
* kewlSetCookie string url, string field, string value, int numYears -- add data (field = xxx) to a cookie
* kewlGetCookie string url -- get complete data from a cookie

It also has globalHandler, parentHandler and childHandler of the example which it was made from. They do nothing.
 */

namespace Director {

const char *const KewlOneXtra::xlibName = "kewlOne";
const XlibFileDesc KewlOneXtra::fileNames[] = {
	{ "kewlOne",	nullptr },
	{ nullptr,		nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",			KewlOneXtra::m_new,				1, 1,	850 },
	{ "retrieveGameID",	KewlOneXtra::m_retrieveGameID,	0, 0,	850 },
	{ nullptr, nullptr, 0, 0, 0 }
};

const BuiltinProto KewlOneXtra::builtins[] = {
	{ "kewlOpenURL",				KewlOneXtra::m_kewlOpenURL,					1, 1,	850, HBLTIN },
	{ "kewlDummy",					KewlOneXtra::m_kewlDummy,					0, 0,	850, HBLTIN },
	{ "kewlFolderGetSpecialPath",	KewlOneXtra::m_kewlFolderGetSpecialPath,	1, 1,	850, HBLTIN },
	{ "kewlCreateDir",				KewlOneXtra::m_kewlCreateDir,				1, 1,	850, HBLTIN },
	{ "kewlCopyFile",				KewlOneXtra::m_kewlCopyFile,				3, 3,	850, HBLTIN },
	{ "kewlLinkCreate",				KewlOneXtra::m_kewlLinkCreate,				2, 2,	850, HBLTIN },
	{ "kewlFolderExists",			KewlOneXtra::m_kewlFolderExists,			1, 1,	850, HBLTIN },
	{ "kewlFileExists",				KewlOneXtra::m_kewlFileExists,				1, 1,	850, HBLTIN },
	{ "kewlSetCookie",				KewlOneXtra::m_kewlSetCookie,				4, 4,	850, HBLTIN },
	{ "kewlGetCookie",				KewlOneXtra::m_kewlGetCookie,				1, 1,	850, HBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

KewlOneXtraObject::KewlOneXtraObject(ObjectType objType) : Object<KewlOneXtraObject>("kewlOne") {
	_objType = objType;
}

void KewlOneXtra::open(ObjectType type, const Common::Path &path) {
	KewlOneXtraObject::initMethods(xlibMethods);
	KewlOneXtraObject *xobj = new KewlOneXtraObject(type);
	if (type == kXtraObj) {
		g_lingo->_openXtras.push_back(xlibName);
		g_lingo->_openXtraObjects.push_back(xobj);
	}

	g_lingo->exposeXObject(xlibName, xobj);
	g_lingo->initBuiltIns(builtins);
}

void KewlOneXtra::close(ObjectType type) {
	g_lingo->cleanupBuiltIns(builtins);
	KewlOneXtraObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

void KewlOneXtra::m_new(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(g_lingo->_state->me);
}

// Always this number, not that of new()
void KewlOneXtra::m_retrieveGameID(int nargs) {
	g_lingo->push(135);
}

XOBJSTUB(KewlOneXtra::m_kewlOpenURL, 0)

void KewlOneXtra::m_kewlDummy(int nargs) {
	g_lingo->pushVoid();
}

void KewlOneXtra::m_kewlFolderGetSpecialPath(int nargs) {
	static const struct {
		const char *name;
		int id;
	} folders[] = {
		{ "CSIDL_PERSONAL",			5 },
		{ "CSIDL_COOKIES",			33 },
		{ "CSIDL_DESKTOPDIRECTORY",	16 },
		{ "CSIDL_FAVORITES",			6 },
		{ "CSIDL_PROGRAMS",			2 },
		{ "CSIDL_STARTMENU",			11 },
		{ "CSIDL_STARTUP",			7 },
		{ "CSIDL_INTERNET_CACHE",	32 },
	};

	const Common::String name = g_lingo->pop().asString();
	for (auto &it : folders) {
		if (name.equalsIgnoreCase(it.name)) {
			Common::String path = FileIOXtra::getSpecialFolder(it.id);
			path.deleteLastChar();	// The separator
			g_lingo->push(path);
			return;
		}
	}

	g_lingo->push(name + " is not implemented");
	LB::b_alert(1);
	g_lingo->push(Common::String());
}

void KewlOneXtra::m_kewlCreateDir(int nargs) {
	const Common::String path = g_lingo->pop().asString();
	// Not the folders above it
	g_lingo->push(!FileIOXtra::folderExists(path) && FileIOXtra::folderExists(FileIOXtra::getFolderOf(path)) && FileIOXtra::createFolder(path));
}

void KewlOneXtra::m_kewlCopyFile(int nargs) {
	const bool failIfExists = g_lingo->pop().asInt();
	const Common::String to = g_lingo->pop().asString();
	const Common::String from = g_lingo->pop().asString();
	g_lingo->push(!(failIfExists && FileIOXtra::fileExists(to)) && FileIOXtra::copyFile(from, to));
}

XOBJSTUB(KewlOneXtra::m_kewlLinkCreate, 0)

void KewlOneXtra::m_kewlFolderExists(int nargs) {
	g_lingo->push(FileIOXtra::folderExists(g_lingo->pop().asString()));
}

void KewlOneXtra::m_kewlFileExists(int nargs) {
	g_lingo->push(FileIOXtra::fileExists(g_lingo->pop().asString()));
}

// Each host has a file with lines like "field=value". Empty without a host
static Common::String getCookiePath(const Common::String &url) {
	const size_t start = url.find("://");
	if (start == Common::String::npos)
		return Common::String();
	const Common::String rest = url.substr(start + 3);
	const Common::String host = rest.substr(0, rest.findFirstOf("/:?#"));
	return host.empty() ? host : FileIOXtra::getSpecialFolder(33) + host + ".txt";
}

static Common::StringArray readCookies(const Common::String &path) {
	Common::StringArray cookies;
	Common::Array<byte> data;
	if (path.empty() || !FileIOXtra::readFile(path, data))
		return cookies;

	Common::StringTokenizer lines(Common::String((const char *)data.data(), data.size()), "\n");
	while (!lines.empty())
		cookies.push_back(lines.nextToken());
	return cookies;
}

// shortcut: a cookie lives forever unless the number of years is below 1, store the date once a title needs it
void KewlOneXtra::m_kewlSetCookie(int nargs) {
	const int numYears = g_lingo->pop().asInt();
	Common::String value = g_lingo->pop().asString();
	Common::String field = g_lingo->pop().asString();
	const Common::String path = getCookiePath(g_lingo->pop().asString());
	if (path.empty()) {
		g_lingo->push(0);
		return;
	}

	value = value.substr(0, value.findFirstOf(";\r\n"));
	value.trim();
	field.trim();

	Common::String text;
	for (auto &it : readCookies(path))
		if (!it.hasPrefix(field + "="))
			text += it + "\n";
	if (numYears > 0)
		text += field + "=" + value + "\n";
	g_lingo->push(FileIOXtra::writeFile(path, Common::Array<byte>((const byte *)text.c_str(), text.size())));
}

void KewlOneXtra::m_kewlGetCookie(int nargs) {
	Common::String result;
	for (auto &it : readCookies(getCookiePath(g_lingo->pop().asString())))
		result += (result.empty() ? "" : "; ") + it;
	g_lingo->push(result);
}

} // End of namespace Director
