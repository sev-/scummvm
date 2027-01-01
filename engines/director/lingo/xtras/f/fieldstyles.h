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

#ifndef DIRECTOR_LINGO_XTRAS_F_FIELDSTYLES_H
#define DIRECTOR_LINGO_XTRAS_F_FIELDSTYLES_H

namespace Director {

class TextCastMember;

class FieldStylesXtraObject : public Object<FieldStylesXtraObject> {
public:
	FieldStylesXtraObject(ObjectType objType);

	// Properties for some of the characters, which the member gets with fstyCommitChanges
	struct Change {
		int start, end;		// From 0, without the last one
		int slant = -1;		// Is added to the old one, 0 is plain
		bool hasColor = false;
		byte color[3] = { 0, 0, 0 };
		Common::String font;
		int size = -1;
	};

	TextCastMember *getMember(Common::String &error) const;
	void releaseMember();
	void releaseCastLib();

	bool _hasMovie = false;
	int _castLib = 0;		// 0 is none
	CastMemberID _member;	// 0 is none
	Common::Array<Change> _changes;
};

namespace FieldStylesXtra {

extern const char *const xlibName;
extern const XlibFileDesc fileNames[];

void open(ObjectType type, const Common::Path &path);
void close(ObjectType type);

extern const BuiltinProto builtins[];

void m_new(int nargs);
void m_register(int nargs);
void m_fstyUseThisMovie(int nargs);
void m_fstyUseCastLib(int nargs);
void m_fstyUseMember(int nargs);
void m_fstyGetFieldStylesAtCharPos(int nargs);
void m_fstySetFieldStyles(int nargs);
void m_fstyCommitChanges(int nargs);
void m_fstyReleaseMember(int nargs);
void m_fstyReleaseCastLib(int nargs);
void m_fstyReleaseMovie(int nargs);
void m_fstyMovieIndexColorToRGB(int nargs);
void m_fstyMovieRGBToIndexColor(int nargs);
void m_fstyPaletteIndexColorToRGB(int nargs);
void m_fstyPaletteRGBToIndexColor(int nargs);

} // End of namespace FieldStylesXtra

} // End of namespace Director

#endif
