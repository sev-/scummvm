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

/**************************************************
 *
 * USED IN:
 * GADGET: Past as Future
 *
 **************************************************/

/*
 * FileXCMD("COPY", from, to)
 * FileXCMD("DEL", path)		A file or an empty folder
 * FileXCMD("CREATEDIR", path)
 *    Return "success" or "error"
 * FileXCMD("BOOTDISK")			The name of the volume
 * FileXCMD("BOOTDISKFREE")		In bytes
 * FileXCMD("GETQTVER")			As "2,5,0"
 *    Return "error" when it fails
 *
 * The commands are in capital letters. An unknown one returns nothing.
 */

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/xlibs/f/filexcmd.h"
#include "director/lingo/xtras/f/fileio.h"

namespace Director {

const char *const FileXCMD::xlibName = "FileXCMD";
const XlibFileDesc FileXCMD::fileNames[] = {
	{ "FileXCMD",	nullptr },
	{ nullptr,		nullptr },
};

static const BuiltinProto builtins[] = {
	{ "FileXCMD", FileXCMD::m_filexcmd, -1, 0, 400, HBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

void FileXCMD::open(ObjectType type, const Common::Path &path) {
	g_lingo->initBuiltIns(builtins);
}

void FileXCMD::close(ObjectType type) {
	g_lingo->cleanupBuiltIns(builtins);
}

static bool deleteItem(const Common::String &path) {
	if (FileIOXtra::fileExists(path))
		return FileIOXtra::deleteFile(path);
	return FileIOXtra::folderExists(path) && FileIOXtra::listFiles(path).empty() && FileIOXtra::listFolders(path).empty() && FileIOXtra::deleteFolder(path);
}

// An empty folder of the name is deleted first, as a file
static bool copyFile(const Common::String &from, const Common::String &to) {
	if (from == to || !FileIOXtra::fileExists(from))
		return false;
	const Common::String folder = FileIOXtra::getFolderOf(to);
	if (!folder.empty() && !FileIOXtra::folderExists(folder))
		return false;
	return (!FileIOXtra::folderExists(to) || deleteItem(to)) && FileIOXtra::copyFile(from, to);
}

static bool createFolder(const Common::String &path) {
	Common::String folder = path;
	if (folder.hasSuffix(":"))
		folder.deleteLastChar();
	const Common::String parent = FileIOXtra::getFolderOf(folder);
	return !FileIOXtra::fileExists(folder) && !FileIOXtra::folderExists(folder) && (parent.empty() || FileIOXtra::folderExists(parent)) && FileIOXtra::createFolder(folder);
}

void FileXCMD::m_filexcmd(int nargs) {
	Common::StringArray args;
	for (int i = 0; i < nargs; i++)
		args.insert_at(0, g_lingo->pop().asString());

	const Common::String command = nargs ? args[0] : "";
	Common::String result = "error";
	if (command == "COPY") {
		if (nargs == 3 && copyFile(args[1], args[2]))
			result = "success";
	} else if (command == "DEL") {
		if (nargs == 2 && deleteItem(args[1]))
			result = "success";
	} else if (command == "CREATEDIR") {
		if (nargs == 2 && createFolder(args[1]))
			result = "success";
	} else if (command == "BOOTDISK") {
		if (nargs == 1)
			result = "Macintosh HD";
	} else if (command == "BOOTDISKFREE") {
		if (nargs == 1)
			result = Common::String::format("%d", FileIOXtra::getDriveSize(FileIOXtra::kDriveFixed, true) * 1024);
	} else if (command == "GETQTVER") {
		if (nargs == 1)
			result = "2,5,0";
	} else if (nargs) {
		result = "";
	}

	g_lingo->push(result);
}

} // End of namespace Director
