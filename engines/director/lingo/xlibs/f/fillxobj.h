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

#ifndef DIRECTOR_LINGO_XLIBS_F_FILLXOBJ_H
#define DIRECTOR_LINGO_XLIBS_F_FILLXOBJ_H

#include "graphics/managed_surface.h"

namespace Director {

class FillXObject : public Object<FillXObject> {
public:
	FillXObject(ObjectType objType);
	FillXObject(const FillXObject &old) : Object<FillXObject>(old), _fillColor(old._fillColor) {} // A new object has no picture yet

	Common::Rect _rect;
	Graphics::ManagedSurface _saved;	// Empty until the stage is saved
	uint32 _fillColor;					// In the format of the stage
	uint32 _protectedColor = 0;
	bool _hasProtectedColor = false;
};

namespace FillXObj {

extern const char *xlibName;
extern const XlibFileDesc fileNames[];

void open(ObjectType type, const Common::Path &path);
void close(ObjectType type);

void m_new(int nargs);
void m_dispose(int nargs);
void m_rgbToIndex(int nargs);
void m_indexToRed(int nargs);
void m_indexToGreen(int nargs);
void m_indexToBlue(int nargs);
void m_setFillColor(int nargs);
void m_setIndexedFillColor(int nargs);
void m_setProtectedColor(int nargs);
void m_setIndexedProtectedColor(int nargs);
void m_getIndexedColor(int nargs);
void m_getRedColor(int nargs);
void m_getGreenColor(int nargs);
void m_getBlueColor(int nargs);
void m_fill(int nargs);
void m_save(int nargs);
void m_restore(int nargs);

} // End of namespace FillXObj

} // End of namespace Director

#endif
