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
#include "director/util.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/xlibs/l/lltools.h"
#include "director/lingo/xtras/f/fileio.h"

/**************************************************
 *
 * USED IN:
 * Paris, Promenades & Histoire
 *
 **************************************************/

/*
-- LLTools xObjet. (c)94-95 Le LAB - Denis Gillier
LLTools
I      mNew                                --Creates a new instance of the XObject
X      mDispose                            --Disposes of XObject instance
S      mName                               --Returns the XObject name (Widget)
I      mStatus                             --Returns an integer status code
SI     mError, code                        --Returns an error string
S      mLastError                          --Returns last error string
SS     mFindDisk, diskName                 --Returns drive letter
SS     mGetName, drive                     --Returns disk name
SS         mLoadTable, path                --Load Char Translation table
SS         mTranslateMacToWin, string  --Returns translated chars

The table is the FONTMAP.TXT of Director.
 */

namespace Director {

const char *const LLToolsXObj::xlibName = "LLTools";
const XlibFileDesc LLToolsXObj::fileNames[] = {
	{ "LLTools",	nullptr },
	{ nullptr,		nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",				LLToolsXObj::m_new,					0, 0,	400 },
	{ "name",				LLToolsXObj::m_name,				0, 0,	400 },
	{ "status",				LLToolsXObj::m_status,				0, 0,	400 },
	{ "error",				LLToolsXObj::m_error,				1, 1,	400 },
	{ "lastError",			LLToolsXObj::m_lastError,			0, 0,	400 },
	{ "findDisk",			LLToolsXObj::m_findDisk,			1, 1,	400 },
	{ "getName",			LLToolsXObj::m_getName,				1, 1,	400 },
	{ "loadTable",			LLToolsXObj::m_loadTable,			1, 1,	400 },
	{ "translateMacToWin",	LLToolsXObj::m_translateMacToWin,	1, 1,	400 },
	{ nullptr, nullptr, 0, 0, 0 }
};

void LLToolsXObj::open(ObjectType type, const Common::Path &path) {
	LLToolsXObject::initMethods(xlibMethods);
	g_lingo->exposeXObject(xlibName, new LLToolsXObject(type));
}

void LLToolsXObj::close(ObjectType type) {
	LLToolsXObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

LLToolsXObject::LLToolsXObject(ObjectType objType) : Object<LLToolsXObject>("LLTools") {
	_objType = objType;
}

static LLToolsXObject *getMe() {
	return static_cast<LLToolsXObject *>(g_lingo->_state->me.u.obj);
}

void LLToolsXObj::m_new(int nargs) {
	g_lingo->push(g_lingo->_state->me);
}

void LLToolsXObj::m_name(int nargs) {
	g_lingo->push(Common::String(xlibName));
}

void LLToolsXObj::m_status(int nargs) {
	g_lingo->push(0);
}

// Keeps the text for mLastError, whatever the code is
void LLToolsXObj::m_error(int nargs) {
	const int code = (int16)g_lingo->pop().asInt();
	getMe()->_lastError = code == 0 ? "" : code == 1 ? "Memory allocation failure" : "Unknown error";
	g_lingo->push(getMe()->_lastError);
}

void LLToolsXObj::m_lastError(int nargs) {
	g_lingo->push(getMe()->_lastError);
}

// The names of the disks are not known. A movie looks for its own CD, which is always there.
// The hard disk has no name
void LLToolsXObj::m_findDisk(int nargs) {
	const FileIOXtra::DriveType type = g_lingo->pop().asString().empty() ? FileIOXtra::kDriveFixed : FileIOXtra::kDriveCDROM;
	char letter = 'C';
	while (letter < 'Z' && FileIOXtra::getDriveType(Common::String(letter)) != type)
		letter++;
	g_lingo->push(Common::String(letter));	// Z if there is none
}

void LLToolsXObj::m_getName(int nargs) {
	const Common::String drive = g_lingo->pop().asString().substr(0, 1);
	if (FileIOXtra::getDriveType(drive) == FileIOXtra::kDriveCDROM)
		warning("STUB: LLToolsXObj::m_getName(): The name of the CD is not known");
	g_lingo->push(Common::String());
}

// Lines like "Mac: => Win: 128=>196 129=>197 ", and one pair more than it will use
void LLToolsXObj::m_loadTable(int nargs) {
	Common::Array<byte> data;
	if (!FileIOXtra::readFile(g_lingo->pop().asString(), data)) {
		g_lingo->push(-1);
		return;
	}

	const Common::String marker("Mac: => Win: "), text((const char *)data.data(), data.size());
	Common::HashMap<byte, byte> &table = getMe()->_table;
	table.clear();

	int lastMac = -1;
	byte lastWin = 0;
	for (size_t pos = text.find(marker); pos != Common::String::npos; pos = text.find(marker, pos)) {
		for (pos += marker.size(); pos + 9 <= text.size() && text[pos] != '\r'; pos += 9) {
			if (lastMac != -1)
				table[lastMac] = lastWin;
			lastMac = atoi(text.substr(pos, 3).c_str()) & 0xFF;
			lastWin = atoi(text.substr(pos + 5, 3).c_str());
		}
	}

	g_lingo->push(0);
}

void LLToolsXObj::m_translateMacToWin(int nargs) {
	const Common::U32String text = g_lingo->pop().asString().decode(Common::kUtf8);
	const Common::HashMap<byte, byte> &table = getMe()->_table;
	Common::String result;
	for (Common::u32char_type_t ch : text) {
		const int num = charToNum(ch);
		result += numToChar(num >= 0 && num <= 0xFF ? table.getValOrDefault(num, num) : num);
	}

	g_lingo->push(result);
}

} // End of namespace Director
