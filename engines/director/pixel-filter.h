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

#ifndef DIRECTOR_PIXEL_FILTER_H
#define DIRECTOR_PIXEL_FILTER_H

#include "common/array.h"
#include "common/rect.h"

namespace Director {

// 32-bit pixels as ARGB
struct FilterImage {
	FilterImage(int width, int height) : w(width), h(height), pixels(width * height, 0) {}

	uint32 &at(int x, int y) { return pixels[y * w + x]; }
	uint32 at(int x, int y) const { return pixels[y * w + x]; }

	int w, h;
	Common::Array<uint32> pixels;
};

// value * alpha / 255, rounded
inline uint32 multiply255(uint32 value, uint32 alpha) {
	const uint32 product = value * alpha + 127;
	return (product + (product >> 8) + 1) >> 8;
}

// The filters of the bitmaps of Director and of Flash movies
struct PixelFilter {
	enum Type {
		kNone,
		kBlur,
		kShadow,		// Also the glow, which has no distance
		kBevel,
		kColorMatrix,
		kConvolution
	};

	enum Place {
		kOuter,
		kInner,
		kFull
	};

	struct Stop {
		uint32 color;	// Not premultiplied, as all colors here
		int ratio;
	};

	// With the filter for the picture in this rectangle
	Common::Rect growRect(const Common::Rect &rect) const;
	// Changes this area. The picture lies in the source rectangle, a convolution counts from its edges
	void apply(FilterImage &image, const Common::Rect &area, const Common::Rect &source) const;

	Type type = kNone;
	bool isPremultiplied = false;	// The pixels, as in Flash. Some results are rounded in another way then
	double blurX = 0, blurY = 0;
	int quality = 1;				// How often it blurs
	double strength = 1;
	int shiftX = 0, shiftY = 0;		// Of a shadow or bevel, with 8 bits of fraction
	int place = kOuter;
	bool isKnockout = false;		// The picture itself is not there
	bool isHidden = false;			// The same, but the shadow shines through
	uint32 color = 0, shadowColor = 0;	// The first one is the highlight of a bevel
	Common::Array<Stop> stops;		// Used instead of these colors
	double matrix[20];				// 4 rows for red, green, blue and alpha
	Common::Array<double> kernel;
	int kernelWidth = 0, kernelHeight = 0;
	double divisor = 1, bias = 0;
	bool isClamped = true;			// Continues the edges, else there is the color
	bool keepsAlpha = true;

private:
	void getMargin(int &x, int &y) const;
	Common::Array<uint32> getGradient() const;
	uint32 scale(uint32 pixel, uint32 alpha) const;
	uint32 putOver(uint32 dst, uint32 src) const;
	uint32 putInside(uint32 pixel, uint32 src) const;
	uint32 getSource(uint32 color) const;

	void applyBlur(FilterImage &image, const Common::Rect &area) const;
	void applyShadow(FilterImage &image, const Common::Rect &area) const;
	void applyBevel(FilterImage &image, const Common::Rect &area) const;
	void applyColorMatrix(FilterImage &image, const Common::Rect &area) const;
	void applyConvolution(FilterImage &image, const Common::Rect &area, const Common::Rect &source) const;
};

// Takes pixels from places which depend on the colors of another picture
struct Displacement {
	enum Mode {
		kWrap,
		kClamp,
		kIgnore,	// The pixel stays where it was
		kColor
	};

	// For the pixel at its own place. Another place can count for it instead
	uint32 getPixel(const FilterImage &source, const int *own, const int *place, uint32 mapPixel) const;

	int shifts[2] = { -1, -1 };	// Of the color, for each axis
	int scales[2] = { 0, 0 };	// With 8 bits of fraction
	int mode = kWrap;
	uint32 outside = 0;
};

} // End of namespace Director

#endif
