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

#ifndef DIRECTOR_FLASH_FILTER_H
#define DIRECTOR_FLASH_FILTER_H

#include "common/formats/swf.h"
#include "common/ptr.h"
#include "director/pixel-filter.h"

namespace Director {

namespace Flash {

struct Bitmap;

// Changes the picture of a sprite, Flash 8+. The numbers are those of the original
struct Filter {
	enum Type {
		kDropShadow,
		kBlur,
		kGlow,
		kBevel,
		kGradientGlow,
		kConvolution,
		kColorMatrix,
		kGradientBevel,
		kDisplacementMap	// Only scripts have it
	};

	explicit Filter(int type_ = kBlur);

	bool read(Common::SWFReader &reader);	// False if the type is unknown
	// Sizes are pixels of the movie, the picture can have others
	PixelFilter getPixelFilter(double scaleX = 1, double scaleY = 1) const;
	bool hasAngle() const { return type == kDropShadow || type == kBevel || isGradient(); }
	bool isGradient() const { return type == kGradientGlow || type == kGradientBevel; }

	int type;
	PixelFilter pixels;		// All that does not depend on the size of the picture
	double angle = 0;		// Clockwise
	double distance = 0;

	Common::SharedPtr<Bitmap> map;		// Of a displacement
	Common::Point32 mapPlace;
	int components[2] = { 0, 0 };		// As channels are numbered: 1 is red, 2 green, 4 blue and 8 alpha
	float sizes[2] = { 0, 0 };
	int mode = Displacement::kWrap;
};

// The part of the picture which the filter changes for this one
Common::Rect growRect(const Filter &filter, const Common::Rect &rect, double scaleX = 1, double scaleY = 1);
// This part of the source becomes the result, it can be larger. Both can be the same bitmap
void applyFilter(const Filter &filter, const Bitmap &source, const Common::Rect &area, Bitmap &result, double scaleX = 1, double scaleY = 1);

} // End of namespace Flash

} // End of namespace Director

#endif
