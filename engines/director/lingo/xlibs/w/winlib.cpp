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
#include "director/lingo/lingo-the.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/w/winlib.h"
#include "director/lingo/xtras/b/budapi.h"
#include "director/lingo/xtras/f/fileio.h"

/**************************************************
 *
 * USED IN:
 * MA-RI-A Ningyoukan no Noroi
 *
 **************************************************/

/*
-- WinLib External Factory. 16Feb93 PTM
--Winlib
I      mNew                --Creates a new instance of the XObject
X      mDispose            --Disposes of XObject instance
S      mName               --Returns the XObject name (Widget)
I      mFind_Bfile         --
I      mDelete_Bfile       --
I      mCreate_Bfile       --
I      mReturn_Bfile       --
SI     mInst               --
II     mSc_Selecter        --
II     mSc_SetScrTime      --
II     mDb_Selecter        --
II     mDb_SetTileWallPaper --
III    mBe_Selecter        --
II     mSup_Selecter       --

Changes wallpaper, screen saver, sounds and logo of Windows. The files for it are
listed in WINLIB.INI, the old settings are kept in BFILE.INI in the Windows folder.
 */

namespace Director {

const char *WinLibXObj::xlibName = "WinLib";
const XlibFileDesc WinLibXObj::fileNames[] = {
	{ "WINLIB", nullptr },
	{ nullptr, nullptr },
};

static MethodProto xlibMethods[] = {
	{ "new",				WinLibXObj::m_new,						0, 0,	500 },
	{ "dispose",			WinLibXObj::m_dispose,					0, 0,	500 },
	{ "name",				WinLibXObj::m_name,						0, 0,	500 },
	{ "find_Bfile",			WinLibXObj::m_find_Bfile,				0, 0,	500 },
	{ "delete_Bfile",		WinLibXObj::m_delete_Bfile,				0, 0,	500 },
	{ "create_Bfile",		WinLibXObj::m_create_Bfile,				0, 0,	500 },
	{ "return_Bfile",		WinLibXObj::m_return_Bfile,				0, 0,	500 },
	{ "inst",				WinLibXObj::m_inst,						1, 1,	500 },
	{ "sc_Selecter",		WinLibXObj::m_sc_Selecter,				1, 1,	500 },
	{ "sc_SetScrTime",		WinLibXObj::m_sc_SetScrTime,			1, 1,	500 },
	{ "db_Selecter",		WinLibXObj::m_db_Selecter,				1, 1,	500 },
	{ "db_SetTileWallPaper",	WinLibXObj::m_db_SetTileWallPaper,		1, 1,	500 },
	{ "be_Selecter",		WinLibXObj::m_be_Selecter,				2, 2,	500 },
	{ "sup_Selecter",		WinLibXObj::m_sup_Selecter,				1, 1,	500 },

	{ nullptr, nullptr, 0, 0, 0 }
};

WinLibXObject::WinLibXObject(ObjectType ObjectType) : Object<WinLibXObject>("WinLib") {
	_objType = ObjectType;
}

void WinLibXObj::open(ObjectType type, const Common::Path &path) {
	WinLibXObject::initMethods(xlibMethods);
	WinLibXObject *xobj = new WinLibXObject(type);
	g_lingo->exposeXObject(xlibName, xobj);
}

void WinLibXObj::close(ObjectType type) {
	WinLibXObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

void WinLibXObj::m_new(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(g_lingo->_state->me);
}

void WinLibXObj::m_dispose(int nargs) {
	g_lingo->dropStack(nargs);
}

void WinLibXObj::m_name(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(Common::String("winlib"));
}

// The settings of Windows are only kept in its files, ScummVM has no desktop. Windows 3.1 has no
// programs to run at the start, and sounds in WIN.INI; this is Windows 95, with sounds in the registry
static const char *const kWinIni = "C:\\WINDOWS\\WIN.INI";
static const char *const kSystemIni = "C:\\WINDOWS\\SYSTEM.INI";
static const char *const kBackupIni = "C:\\WINDOWS\\BFILE.INI";
static const int kPathLength = 143, kNameLength = 31;	// Longer texts are cut

static Common::String readSetting(const Common::String &path, const char *section, const Common::String &key, int length = kPathLength) {
	Common::INIFile ini;
	BudAPIXtra::loadIni(ini, path);
	Common::String value;
	ini.getKey(key, section, value);
	return value.substr(0, length);
}

static void writeSetting(const Common::String &path, const char *section, const Common::String &key, const Common::String &value) {
	Common::INIFile ini;
	BudAPIXtra::loadIni(ini, path);
	ini.setKey(key, section, value);
	BudAPIXtra::saveIni(ini, path);
}

static Common::String getProgramFolder() {
	Datum id;
	return g_lingo->getTheEntity(kTheApplicationPath, id, kTheNOField).asString();
}

// The name of a file in one of the lists of the title
static Common::String getListedFile(const char *section, int number) {
	return readSetting(getProgramFolder() + "WINLIB.INI", section, Common::String::format("FILE%d", (int16)number), kNameLength);
}

static bool isListed(int number) {
	return number >= 1 && number <= 13;
}

static void setWallpaper(const Common::String &path) {
	warning("STUB: WinLib: The wallpaper '%s' is only written to WIN.INI", path.c_str());
	writeSetting(kWinIni, "Desktop", "Wallpaper", path);
}

void WinLibXObj::m_find_Bfile(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(FileIOXtra::fileExists(kBackupIni) ? 1 : 0);
}

void WinLibXObj::m_delete_Bfile(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(FileIOXtra::fileExists(kBackupIni) && FileIOXtra::deleteFile(kBackupIni) ? 1 : 0);
}

struct WinLibSetting {
	const char *path;
	const char *section;
	const char *key;
};

static const WinLibSetting settings[] = {
	{ kSystemIni,	"boot",		"SCRNSAVE.EXE" },
	{ kWinIni,		"windows",	"ScreenSaveActive" },
	{ kWinIni,		"windows",	"ScreenSaveTimeOut" },
	{ kWinIni,		"Desktop",	"Wallpaper" },
	{ kWinIni,		"Desktop",	"TileWallpaper" },
	{ kWinIni,		"Desktop",	"WallpaperStyle" },
	{ kWinIni,		"Desktop",	"Pattern" },
	{ kWinIni,		"windows",	"run" }
};

void WinLibXObj::m_create_Bfile(int nargs) {
	g_lingo->dropStack(nargs);
	writeSetting(kBackupIni, "FALGS", "VALID_FLAG", "1");

	for (auto &it : settings) {
		Common::String value = readSetting(it.path, it.section, it.key);
		if (!strcmp(it.key, "ScreenSaveActive"))
			value = atoi(value.c_str()) == 1 ? "1" : "0";
		else if (!strcmp(it.key, "ScreenSaveTimeOut"))
			value = Common::String::format("%d", atoi(value.c_str()));

		writeSetting(kBackupIni, "BACKUP", it.key, value);
	}

	warning("STUB: WinLib: The sounds of Windows are not kept, there is no registry");
	g_lingo->push(1);
}

void WinLibXObj::m_return_Bfile(int nargs) {
	g_lingo->dropStack(nargs);
	if (!FileIOXtra::fileExists(kBackupIni)) {
		g_lingo->push(0);
		return;
	}

	for (auto &it : settings)
		writeSetting(it.path, it.section, it.key, readSetting(kBackupIni, "BACKUP", it.key));
	g_lingo->push(1);
}

// Returns the name of the file with this number, or "EMPTY" behind the last one
void WinLibXObj::m_inst(int nargs) {
	const Common::String name = getListedFile("INSTFILES", g_lingo->pop().asInt());
	if (name.empty()) {
		g_lingo->push(Common::String("EMPTY"));
		return;
	}

	const Common::String folder = getProgramFolder() + FileIOXtra::addSeparator(readSetting(getProgramFolder() + "WINLIB.INI", "INSTPATH", "PATH"));
	if (!FileIOXtra::copyFile(folder + name, "C:\\WINDOWS\\" + name))
		warning("WinLib: '%s' is not installed", (folder + name).c_str());
	g_lingo->push(name);
}

// 0 for no screen saver
void WinLibXObj::m_sc_Selecter(int nargs) {
	const int number = g_lingo->pop().asInt();
	if (number && !isListed(number)) {
		g_lingo->push(0);
		return;
	}

	const Common::String name = number ? getListedFile("SC_SELECT", number) : "";
	if (!number || !name.empty()) {
		warning("STUB: WinLib: The screen saver '%s' is only written to SYSTEM.INI", name.c_str());

		if (number) {
			writeSetting(kSystemIni, "boot", "SCRNSAVE.EXE", "C:\\WINDOWS\\" + name);
		} else {
			Common::INIFile ini;
			BudAPIXtra::loadIni(ini, kSystemIni);
			ini.removeKey("SCRNSAVE.EXE", "boot");
			BudAPIXtra::saveIni(ini, kSystemIni);
		}

		writeSetting(kWinIni, "windows", "ScreenSaveActive", number ? "1" : "0");
	}

	g_lingo->push(1);
}

// In seconds
void WinLibXObj::m_sc_SetScrTime(int nargs) {
	writeSetting(kWinIni, "windows", "ScreenSaveTimeOut", Common::String::format("%d", (uint16)g_lingo->pop().asInt()));
	g_lingo->push(1);
}

void WinLibXObj::m_db_Selecter(int nargs) {
	const int number = g_lingo->pop().asInt();
	if (!isListed(number)) {
		g_lingo->push(0);
		return;
	}

	const Common::String name = getListedFile("DB_SELECT", number);
	if (!name.empty())
		setWallpaper("C:\\WINDOWS\\" + name);
	g_lingo->push(1);
}

void WinLibXObj::m_db_SetTileWallPaper(int nargs) {
	writeSetting(kWinIni, "Desktop", "TileWallpaper", g_lingo->pop().asInt() ? "1" : "0");
	setWallpaper(readSetting(kWinIni, "Desktop", "Wallpaper"));
	g_lingo->push(1);
}

// The number of an event of Windows, and of a sound for it
void WinLibXObj::m_be_Selecter(int nargs) {
	const int number = g_lingo->pop().asInt();
	const int item = g_lingo->pop().asInt();
	const Common::String event = readSetting(getProgramFolder() + "WINLIB.INI", "BE_ITEM95", Common::String::format("ITEM%d", (int16)item));
	if (!isListed(number) || event.empty()) {
		g_lingo->push(0);
		return;
	}

	warning("STUB: WinLib: The sound '%s' for '%s' is not set, there is no registry", getListedFile("BE_SELECT", number).c_str(), event.c_str());
	g_lingo->push(1);
}

// Another program to run at the start
void WinLibXObj::m_sup_Selecter(int nargs) {
	const int number = g_lingo->pop().asInt();
	if (!isListed(number)) {
		g_lingo->push(0);
		return;
	}

	const Common::String name = getListedFile("SUP_SELECT", number);
	if (!name.empty()) {
		const Common::String programs = readSetting(kWinIni, "windows", "run");
		writeSetting(kWinIni, "windows", "run", programs.empty() ? name : programs + "," + name);
	}

	g_lingo->push(1);
}

} // End of namespace Director
