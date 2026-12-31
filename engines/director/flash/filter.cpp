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

#include "director/flash/filter.h"
#include "director/flash/raster.h"

namespace Director {

namespace Flash {

Filter::Filter(int type_) : type(type_) {
	static const PixelFilter::Type types[] = { PixelFilter::kShadow, PixelFilter::kBlur, PixelFilter::kShadow, PixelFilter::kBevel,
		PixelFilter::kShadow, PixelFilter::kConvolution, PixelFilter::kColorMatrix, PixelFilter::kBevel, PixelFilter::kNone };
	pixels.type = type >= 0 && type < ARRAYSIZE(types) ? types[type] : PixelFilter::kNone;
	pixels.isPremultiplied = true;
	for (int i = 0; i < ARRAYSIZE(pixels.matrix); i++)
		pixels.matrix[i] = i % 6 == 0;
}

static double readFixed(Common::SWFReader &reader) {
	return (int32)reader.readUint32LE() / 65536.0;
}

static float readFloat(Common::SWFReader &reader) {
	const uint32 bits = reader.readUint32LE();
	float value;
	memcpy(&value, &bits, sizeof(value));
	return value;
}

bool Filter::read(Common::SWFReader &reader) {
	enum { kInner = 1 << 7, kKnockout = 1 << 6, kWithObject = 1 << 5, kOnTop = 1 << 4 };
	*this = Filter(reader.readByte());
	byte flags;

	switch (type) {
	case kBlur:
		pixels.blurX = readFixed(reader);
		pixels.blurY = readFixed(reader);
		pixels.quality = reader.readByte() >> 3;
		return true;

	case kConvolution:
		pixels.kernelWidth = reader.readByte();
		pixels.kernelHeight = reader.readByte();
		pixels.divisor = readFloat(reader);
		pixels.bias = readFloat(reader);
		for (int i = pixels.kernelWidth * pixels.kernelHeight; i; i--)
			pixels.kernel.push_back(readFloat(reader));

		pixels.color = reader.readColor(true);
		flags = reader.readByte();
		pixels.keepsAlpha = flags & 1;
		pixels.isClamped = flags & 2;
		return true;

	case kColorMatrix:
		for (double &value : pixels.matrix)
			value = readFloat(reader);
		return true;

	case kGradientGlow:
	case kGradientBevel:
		pixels.stops.resize(reader.readByte());
		for (auto &stop : pixels.stops)
			stop.color = reader.readColor(true);
		for (auto &stop : pixels.stops)
			stop.ratio = reader.readByte();
		break;

	case kBevel:
		pixels.color = reader.readColor(true);
		pixels.shadowColor = reader.readColor(true);
		break;

	case kDropShadow:
	case kGlow:
		pixels.color = reader.readColor(true);
		break;

	default:
		return false;
	}

	pixels.blurX = readFixed(reader);
	pixels.blurY = readFixed(reader);
	if (hasAngle()) {
		angle = readFixed(reader);
		distance = readFixed(reader);
	}

	pixels.strength = (int16)reader.readUint16LE() / 256.0;
	flags = reader.readByte();
	const bool hasTop = type != kDropShadow && type != kGlow;
	pixels.place = flags & kInner ? PixelFilter::kInner : hasTop && (flags & kOnTop) ? PixelFilter::kFull : PixelFilter::kOuter;
	pixels.isKnockout = flags & kKnockout;
	pixels.isHidden = type == kDropShadow && !(flags & kWithObject);
	pixels.quality = flags & (hasTop ? 0xf : 0x1f);

	return true;
}

// The original rounds a bit less than half of a step up
static int getShift(double distance) {
	const int shift = (int)CLIP(fabs(distance) * 256 + 0.48, 0.0, 8191.0 * 256);
	return distance < 0 ? -shift : shift;
}

PixelFilter Filter::getPixelFilter(double scaleX, double scaleY) const {
	PixelFilter result = pixels;
	// A width of 1 does nothing in any size
	result.blurX = pixels.blurX > 1 ? 1 + (pixels.blurX - 1) * scaleX : 1;
	result.blurY = pixels.blurY > 1 ? 1 + (pixels.blurY - 1) * scaleY : 1;
	result.shiftX = getShift(distance * cos(angle) * scaleX);
	result.shiftY = getShift(distance * sin(angle) * scaleY);
	return result;
}

// Fills the image, which is this area of the picture. The source begins at its own place there
static void applyDisplacement(const Filter &filter, const FilterImage &source, const Common::Point &start, FilterImage &image, const Common::Rect &area, double scaleX, double scaleY) {
	Displacement displacement;
	displacement.mode = filter.mode;
	displacement.outside = premultiply(filter.pixels.color);

	for (int i = 0; i < 2; i++) {
		static const int channels[] = { 4, 2, 1, 8 };
		for (int j = 0; j < 4; j++)
			if (filter.components[i] == channels[j])
				displacement.shifts[i] = j * 8;

		displacement.scales[i] = (int)CLIP(filter.sizes[i] * (i ? scaleY : scaleX) * 256, -8388608.0, 8388608.0);
	}

	for (int y = 0; y < image.h; y++) {
		for (int x = 0; x < image.w; x++) {
			const int place[2] = { area.left + x - start.x, area.top + y - start.y }, mapX = area.left + x - filter.mapPlace.x, mapY = area.top + y - filter.mapPlace.y;
			const bool isMapped = filter.map && mapX >= 0 && mapY >= 0 && mapX < filter.map->width && mapY < filter.map->height;
			image.at(x, y) = displacement.getPixel(source, place, place, isMapped ? filter.map->pixels[mapY * filter.map->width + mapX] : 0x80808080);
		}
	}
}

Common::Rect growRect(const Filter &filter, const Common::Rect &rect, double scaleX, double scaleY) {
	if (filter.type != Filter::kDisplacementMap)
		return filter.getPixelFilter(scaleX, scaleY).growRect(rect);

	Common::Rect result = rect;
	int margins[2] = {};
	for (int i = 0; filter.map && i < 2; i++) {
		// Only the largest number counts, also if smaller ones move further
		const int shift = filter.components[i] == 1 ? 16 : filter.components[i] == 2 ? 8 : filter.components[i] == 4 ? 0 : 24;
		int largest = 0;
		for (uint32 pixel : filter.map->pixels)
			largest = MAX<int>(largest, (pixel >> shift & 0xff) - 128);
		if (filter.components[i])
			margins[i] = (int)MIN(largest * fabs(filter.sizes[i] * (i ? scaleY : scaleX)) / 256, 8191.0);
	}

	result.left -= margins[0];
	result.right += margins[0];
	result.top -= margins[1];
	result.bottom += margins[1];

	return result;
}

void applyFilter(const Filter &filter, const Bitmap &source, const Common::Rect &area, Bitmap &result, double scaleX, double scaleY) {
	Common::Rect picture(source.width, source.height), all = picture;
	all.extend(area);
	const bool isDisplacement = filter.type == Filter::kDisplacementMap;
	FilterImage image(all.width(), all.height()), changed(isDisplacement ? area.width() : 0, isDisplacement ? area.height() : 0);
	for (int y = 0; y < source.height; y++)
		memcpy(&image.at(-all.left, y - all.top), &source.pixels[y * source.width], source.width * sizeof(uint32));

	Common::Rect place = area;
	place.translate(-all.left, -all.top);
	picture.translate(-all.left, -all.top);

	if (!isDisplacement) {
		filter.getPixelFilter(scaleX, scaleY).apply(image, place, picture);
	} else {
		if (filter.mode == Displacement::kWrap) {	// Goes on behind the grown picture
			applyDisplacement(filter, image, Common::Point(all.left, all.top), changed, area, scaleX, scaleY);
		} else {
			FilterImage own(source.width, source.height);
			own.pixels = source.pixels;
			applyDisplacement(filter, own, Common::Point(), changed, area, scaleX, scaleY);
		}

		place = Common::Rect(area.width(), area.height());
	}

	const FilterImage &from = isDisplacement ? changed : image;
	Common::Array<uint32> pixels;
	pixels.reserve(area.width() * area.height());
	for (int y = place.top; y < place.bottom; y++)
		for (int x = place.left; x < place.right; x++)
			pixels.push_back(from.at(x, y));

	result.width = area.width();
	result.height = area.height();
	result.hasAlpha = true;
	result.pixels = pixels;
}

} // End of namespace Flash

} // End of namespace Director
