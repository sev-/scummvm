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
#include "director/lingo/xlibs/d/dirutil.h"
#include "director/lingo/xtras/f/fileio.h"

/*
-- DIRUTIL External Factory. 16Feb93 PTM
DIRUTIL
I      mNew                    --Creates a new instance of the XObject
X      mDispose                --Disposes of XObject instance
S      mName                   --Returns the XObject name (dirutil)
I      mStatus                 --Returns an integer status code
SI     mError, code            --Returns an error string
S      mLastError              --Returns last error string
ISI    mSetAttrib,filename,attrib --Sets the Attibute of attr
IS     mGetAttrib,filename     --Gets the Attibute of filename
II     mGetDriveType,drivenumber --Gets the type of a drive selected
I      mQTVersion              --Returns an integer status code
S      mQTVersionStr           --Returns version as a string
II     mIsCdrom,drivenumber    --Return true if drive CDROM
S      mAuthors                --Information on authors
XI     mSetErrorMode,mode      --sets windoze error mode
 */

namespace Director {

const char *const DirUtilXObj::xlibName = "DirUtil";
const XlibFileDesc DirUtilXObj::fileNames[] = {
	{ "dirutil",	nullptr },
	{ nullptr,		nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",				DirUtilXObj::m_new,		 0, 0,	400 },	// D4
	{ "dispose",				DirUtilXObj::m_dispose,		 0, 0,	400 },	// D4
	{ "name",				DirUtilXObj::m_name,		 0, 0,	400 },	// D4
	{ "status",				DirUtilXObj::m_status,		 0, 0,	400 },	// D4
	{ "error",				DirUtilXObj::m_error,		 1, 1,	400 },	// D4
	{ "lastError",				DirUtilXObj::m_lastError,		 0, 0,	400 },	// D4
	{ "setAttrib",				DirUtilXObj::m_setAttrib,		 2, 2,	400 },	// D4
	{ "getAttrib",				DirUtilXObj::m_getAttrib,		 1, 1,	400 },	// D4
	{ "getDriveType",				DirUtilXObj::m_getDriveType,		 1, 1,	400 },	// D4
	{ "qTVersion",				DirUtilXObj::m_qTVersion,		 0, 0,	400 },	// D4
	{ "qTVersionStr",				DirUtilXObj::m_qTVersionStr,		 0, 0,	400 },	// D4
	{ "isCdrom",				DirUtilXObj::m_isCdrom,		 1, 1,	400 },	// D4
	{ "authors",				DirUtilXObj::m_authors,		 0, 0,	400 },	// D4
	{ "setErrorMode",				DirUtilXObj::m_setErrorMode,		 1, 1,	400 },	// D4
	{ nullptr, nullptr, 0, 0, 0 }
};

DirUtilXObject::DirUtilXObject(ObjectType ObjectType) :Object<DirUtilXObject>("DirUtil") {
	_objType = ObjectType;
}

void DirUtilXObj::open(ObjectType type, const Common::Path &path) {
	if (type == kXObj) {
		DirUtilXObject::initMethods(xlibMethods);
		DirUtilXObject *xobj = new DirUtilXObject(kXObj);
		g_lingo->exposeXObject(xlibName, xobj);
	}
}

void DirUtilXObj::close(ObjectType type) {
	if (type == kXObj) {
		DirUtilXObject::cleanupMethods();
		g_lingo->_globalvars[xlibName] = Datum();
	}
}

void DirUtilXObj::m_new(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(g_lingo->_state->me);
}

void DirUtilXObj::m_dispose(int nargs) {
	g_lingo->dropStack(nargs);
}

void DirUtilXObj::m_name(int nargs) {
	g_lingo->push(Common::String("DirUtil"));
}

// Only 1 if the memory was full in mNew
void DirUtilXObj::m_status(int nargs) {
	g_lingo->push(0);
}

void DirUtilXObj::m_error(int nargs) {
	DirUtilXObject *me = static_cast<DirUtilXObject *>(g_lingo->_state->me.u.obj);
	const int code = g_lingo->pop().asInt();
	me->_lastError = code == 0 ? "" : code == 1 ? "Memory allocation failure" : "Unknown error";
	g_lingo->push(me->_lastError);
}

// The text which mError gave last
void DirUtilXObj::m_lastError(int nargs) {
	g_lingo->push(static_cast<DirUtilXObject *>(g_lingo->_state->me.u.obj)->_lastError);
}

// Gives the error of DOS. Nothing is changed.
void DirUtilXObj::m_setAttrib(int nargs) {
	g_lingo->dropStack(1);
	const Common::String name = g_lingo->pop().asString();
	g_lingo->push(FileIOXtra::getDriveType(name) == FileIOXtra::kDriveCDROM ? 5 :	// Access denied
		FileIOXtra::folderExists(name) || FileIOXtra::fileExists(name) ? 0 : 2);	// File not found
}

// 1 is read only, 16 a folder, 32 a file which is not in the backup
void DirUtilXObj::m_getAttrib(int nargs) {
	const Common::String name = g_lingo->pop().asString();
	const bool isFolder = FileIOXtra::folderExists(name);
	if (!isFolder && !FileIOXtra::fileExists(name))
		g_lingo->push(0);
	else
		g_lingo->push((isFolder ? 16 : 0) | (FileIOXtra::getDriveType(name) == FileIOXtra::kDriveCDROM ? 1 : isFolder ? 0 : 32));
}

static FileIOXtra::DriveType driveOfNumber(const Datum &number) {
	const int drive = number.asInt();	// 0 is A:
	return drive < 0 || drive > 25 ? FileIOXtra::kDriveMissing : FileIOXtra::getDriveType(Common::String::format("%c:\\", 'A' + drive));
}

// Windows 3.1: 3 is a hard disk, 4 the network or a CD
void DirUtilXObj::m_getDriveType(int nargs) {
	const FileIOXtra::DriveType type = driveOfNumber(g_lingo->pop());
	g_lingo->push(type == FileIOXtra::kDriveFixed ? 3 : type == FileIOXtra::kDriveCDROM ? 4 : 0);
}

// 2.03.51 is ((2 * 16 + 0 * 10 + 3) << 8) + 51
void DirUtilXObj::m_qTVersion(int nargs) {
	g_lingo->push(9011);
}

void DirUtilXObj::m_qTVersionStr(int nargs) {
	g_lingo->push(Common::String("2.03.51"));
}

void DirUtilXObj::m_isCdrom(int nargs) {
	g_lingo->push(driveOfNumber(g_lingo->pop()) == FileIOXtra::kDriveCDROM ? 1 : 0);
}

// A longer text with conditions and the address
void DirUtilXObj::m_authors(int nargs) {
	g_lingo->push(Common::String("\rProgramming by Matthew Kennedy, ideas from Paul Farry\r"));
}

// For the message boxes of Windows
void DirUtilXObj::m_setErrorMode(int nargs) {
	g_lingo->dropStack(nargs);
}

} // End of namespace Director
