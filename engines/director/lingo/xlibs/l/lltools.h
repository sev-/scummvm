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

#ifndef DIRECTOR_LINGO_XLIBS_L_LLTOOLS_H
#define DIRECTOR_LINGO_XLIBS_L_LLTOOLS_H

namespace Director {

class LLToolsXObject : public Object<LLToolsXObject> {
public:
	LLToolsXObject(ObjectType objType);

	Common::String _lastError;
	Common::HashMap<byte, byte> _table;	// Macintosh to Windows
};


namespace LLToolsXObj {

extern const char *const xlibName;
extern const XlibFileDesc fileNames[];

void open(ObjectType type, const Common::Path &path);
void close(ObjectType type);

void m_new(int nargs);
void m_name(int nargs);
void m_status(int nargs);
void m_error(int nargs);
void m_lastError(int nargs);
void m_findDisk(int nargs);
void m_getName(int nargs);
void m_loadTable(int nargs);
void m_translateMacToWin(int nargs);

} // End of namespace LLToolsXObj

} // End of namespace Director

#endif
