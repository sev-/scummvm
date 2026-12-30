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
#include "director/lingo/xlibs/m/miscx.h"
#include "director/lingo/xtras/f/fileio.h"

/**************************************************
 *
 * USED IN:
 * Pippi
 * AMBER: Journeys Beyond
 * Total Distortion
 * Backpacker
 * Gus and the CyberBuds
 *
 *************************************/

/*
 * -- Misc_X, Misc Utilities XObject v2.0
 * Misc_X
 * I      mNew
 * X      mDispose
 * S      mBootName                     -- get the name of the boot disk
 * S      mWindowsDirectory             -- get the path to the Windows directory
 * IS     mFileExists, filePath             -- return 1 if file is there, otherwise 0
 * ISS    mCopyFile, sourcePath, destPath   -- return 1 if successful, otherwise 0
 * IS     mFolderExists, folderPath         -- return 1 if folder exists, otherwise 0
 * IS     mInsureFolder, folderPath         -- create a full path to the folder, return possible error
 * XS     mDeleteFolder, folderPath         -- delete folder along with contents
 * SS     mFileList, fontainerPath          -- return list of files in the folder
 * SSSSS  mAsk, query, default, btnOK, btnCancel  -- dialog box that accepts user input
 * SSSSS  mAnswer, query, btnL, btnM, btnR        -- alert type dialog box with variable number of buttons
 * IS     mSpaceOnVol, volumeName     -- return the number of free bytes on volume
 * IS     mDeleteGroup, groupName     -- delete program group under Windows
 *
 * The one for the Mac has these in place of mWindowsDirectory, mFileList and mDeleteGroup:
 * S      mSystemFolder                 -- get the path to the system folder
 * S      mPrefsFolder                  -- get the path to the preferences folder
 * SS     mFolderList, folderPath       -- return list of folders in the folder
 * X      mFlushActions                 -- destroy all pending events in the queue
 * ----
 * -- Copyright 1994 Sanctuary Woods --
 * --    written by Bob McKay and Brian Parkinson
 * --
 * -- Append folder name in mInsureFolder with a colon
 * --   gXObject(mInsureFolder, the pathName & "bands:genesis:"
 * --
 * -- The mAsk dialog box returns the text field if btnOk clicked, otherwise the btnCancel text
 * -- The mAnswer dialog box returns the text of the button clicked
 * --
 * -- For mAnswer dialog box, the number of buttons is variable
 * --   gXObject(mAnswer, "Are you sure ?", "", "Yes", "No")  -- two buttons
 * --   gXObject(mAnswer, "A simple alert box", "", "", "Ok") -- one button
 * ----
 */

namespace Director {

const char *const MiscX::xlibName = "Misc_X";
const XlibFileDesc MiscX::fileNames[] = {
	{ "MISC_X",		nullptr },
	{ "sharCOPY",	nullptr }, // TD loads this up using openXLib("@:sharCOPY.DLL")
	{ "BPXLIB",		nullptr }, // Backpacker
	{ nullptr, 		nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",					MiscX::m_new,				0,	0,	400 },	// D4
	{ "dispose",				MiscX::m_dispose,			0,	0,	400 },	// D4
	{ "bootName",				MiscX::m_bootName,			0,	0,	400 },	// D4
	{ "windowsDirectory",		MiscX::m_windowsDirectory,	0,	0,	400 },	// D4
	{ "fileExists",				MiscX::m_fileExists,		1,	1,	400 },	// D4
	{ "copyFile",				MiscX::m_copyFile,			2,	2,	400 },	// D4
	{ "folderExists",			MiscX::m_folderExists,		1,	1,	400 },	// D4
	{ "insureFolder",			MiscX::m_insureFolder,		1,	1,	400 },	// D4
	{ "systemFolder",			MiscX::m_windowsDirectory,	0,	0,	400 },	// D4
	{ "prefsFolder",			MiscX::m_prefsFolder,		0,	0,	400 },	// D4
	{ "deleteFolder",			MiscX::m_deleteFolder,		1,	1,	400 },	// D4
	{ "fileList",				MiscX::m_fileList,			1,	1,	400 },	// D4
	{ "ask",					MiscX::m_ask,				4,	4,	400 },	// D4
	{ "answer",					MiscX::m_answer,			4,	4,	400 },	// D4
	{ "spaceOnVol",				MiscX::m_spaceOnVol,		1,	1,	400 },	// D4
	{ "folderList",				MiscX::m_folderList,		1,	1,	400 },	// D4
	{ "flushActions",			MiscX::m_flushActions,		0,	0,	400 },	// D4
	{ "deleteGroup",			MiscX::m_deleteGroup,		1,	1,	400 },	// D4
	{ nullptr, nullptr, 0, 0, 0 }
};

MiscXObject::MiscXObject(ObjectType ObjectType) :Object<MiscXObject>("MiscX") {
	_objType = ObjectType;
}

void MiscX::open(ObjectType type, const Common::Path &path) {
	if (type == kXObj) {
		MiscXObject::initMethods(xlibMethods);
		MiscXObject *xobj = new MiscXObject(kXObj);
		g_lingo->exposeXObject(xlibName, xobj);
	}
}

void MiscX::close(ObjectType type) {
	if (type == kXObj) {
		MiscXObject::cleanupMethods();
		g_lingo->_globalvars[xlibName] = Datum();
	}
}

void MiscX::m_new(int nargs) {
	if (nargs != 0) {
		warning("MiscX::m_new: expected 0 arguments");
		g_lingo->dropStack(nargs);
	}
	g_lingo->push(g_lingo->_state->me);
}

void MiscX::m_dispose(int nargs) {
	g_lingo->dropStack(nargs);
}

static bool isWindows() {
	return g_director->getPlatform() == Common::kPlatformWindows;
}

// "|" may stand for ":", which older versions of Lingo cannot keep in the paths of Windows
static Common::String popPath() {
	Common::String path = g_lingo->pop().asString();
	if (isWindows())
		Common::replace(path, "|", ":");
	return path;
}

void MiscX::m_bootName(int nargs) {
	g_lingo->push(Common::String(isWindows() ? "C:\\" : "Macintosh HD"));
}

void MiscX::m_windowsDirectory(int nargs) {
	g_lingo->push(Common::String(isWindows() ? "C:\\WINDOWS\\" : "Macintosh HD:System Folder:"));
}

void MiscX::m_fileExists(int nargs) {
	g_lingo->push(FileIOXtra::fileExists(popPath()));
}

void MiscX::m_copyFile(int nargs) {
	const Common::String to = popPath();
	const Common::String from = popPath();
	g_lingo->push(FileIOXtra::copyFile(from, to));
}

void MiscX::m_folderExists(int nargs) {
	g_lingo->push(FileIOXtra::folderExists(popPath()));
}

void MiscX::m_insureFolder(int nargs) {
	const Common::String path = popPath();
	g_lingo->push(FileIOXtra::folderExists(path) || FileIOXtra::createFolder(path) ? 0 : -1);
}

void MiscX::m_prefsFolder(int nargs) {
	g_lingo->push(Common::String(isWindows() ? "C:\\WINDOWS\\" : "Macintosh HD:System Folder:Preferences:"));
}

void MiscX::m_deleteFolder(int nargs) {
	const Common::String path = popPath();
	// The root of a disk stays
	if (path.size() > 3)
		FileIOXtra::deleteFolder(path);
}

static void pushNames(const Common::StringArray &names) {
	Common::String list;
	for (auto &it : names)
		list += (list.empty() ? "" : ",") + it;
	g_lingo->push(list);
}

void MiscX::m_fileList(int nargs) {
	pushNames(FileIOXtra::listFiles(popPath()));
}

void MiscX::m_folderList(int nargs) {
	pushNames(FileIOXtra::listFolders(popPath()));
}

void MiscX::m_flushActions(int nargs) {
	g_director->flushInputEvents();
}

void MiscX::m_ask(int nargs) {
	const Common::String cancel = g_lingo->pop().asString();
	const Common::String ok = g_lingo->pop().asString();
	Common::String text = g_lingo->pop().asString();
	const Common::String message = g_lingo->pop().asString();
	g_lingo->push(showTextPrompt(message, text, ok, cancel) ? text : cancel);
}

void MiscX::m_answer(int nargs) {
	Common::StringArray buttons;
	for (int i = 0; i < 3; i++) {
		const Common::String name = g_lingo->pop().asString();
		if (!name.empty() || buttons.empty())
			buttons.insert_at(0, name);
	}

	const Common::String message = g_lingo->pop().asString();
	g_lingo->push(buttons[showMessageBox(message, buttons)]);
}

void MiscX::m_spaceOnVol(int nargs) {
	const Common::String path = popPath();
	const FileIOXtra::DriveType type = isWindows() ? FileIOXtra::getDriveType(path + ":") : FileIOXtra::kDriveFixed;
	g_lingo->push(type == FileIOXtra::kDriveMissing ? -1 : FileIOXtra::getDriveSize(type, true) * 1024);
}

// Groups are those of the Program Manager, there are none
void MiscX::m_deleteGroup(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(-1);
}

} // End of namespace Director
