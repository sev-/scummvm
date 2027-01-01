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


#ifndef DIRECTOR_LINGO_XTRAS_K_KEWLONE_H
#define DIRECTOR_LINGO_XTRAS_K_KEWLONE_H

namespace Director {

class KewlOneXtraObject : public Object<KewlOneXtraObject> {
public:
	KewlOneXtraObject(ObjectType objType);
};

namespace KewlOneXtra {

extern const char *const xlibName;
extern const XlibFileDesc fileNames[];

void open(ObjectType type, const Common::Path &path);
void close(ObjectType type);

extern const BuiltinProto builtins[];

void m_new(int nargs);
void m_retrieveGameID(int nargs);
void m_kewlOpenURL(int nargs);
void m_kewlDummy(int nargs);
void m_kewlFolderGetSpecialPath(int nargs);
void m_kewlCreateDir(int nargs);
void m_kewlCopyFile(int nargs);
void m_kewlLinkCreate(int nargs);
void m_kewlFolderExists(int nargs);
void m_kewlFileExists(int nargs);
void m_kewlSetCookie(int nargs);
void m_kewlGetCookie(int nargs);

} // End of namespace KewlOneXtra

} // End of namespace Director

#endif
