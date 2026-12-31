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


#include "common/intrinsics.h"

#include "director/director.h"
#include "director/util.h"
#include "director/flash/player.h"
#include "director/flash/script.h"

namespace Director {

namespace Flash {

// The class flash.display.BitmapData of Flash 8+. Errors are negative numbers

enum BitmapError {
	kBadBitmap = -1,		// Also too few arguments
	kNoSource = -2,
	kDisposedSource = -3,
	kBadRect = -4
};

enum Channel {
	kRed = 1,
	kGreen = 2,
	kBlue = 4,
	kAlphaChannel = 8
};

static const int kMaxBitmapSize = 2880;

BitmapObject *getBitmap(const Value &value) {
	BitmapObject *object = value.object && value.object->kind == Object::kBitmap ? static_cast<BitmapObject *>(value.object) : nullptr;
	return object && object->bitmap ? object : nullptr;
}

// Rounded, unlike the colors of shapes
uint32 multiplyColor(uint32 color) {
	const uint32 alpha = color >> 24;
	uint32 result = alpha << 24;
	for (int shift = 0; shift < 24; shift += 8)
		result |= ((color >> shift & 0xff) * alpha + 127) / 255 << shift;
	return result;
}

uint32 unmultiply(uint32 color) {
	const uint32 alpha = color >> 24;
	if (!alpha || alpha == 255)
		return color;

	// More than its alpha, which some functions leave, gets into the next channel
	const uint32 factor = 255 * 256 / alpha;
	uint32 result = alpha << 24;
	for (int shift = 0; shift < 24; shift += 8)
		result += (((color >> shift & 0xff) * factor + 127) >> 8) << shift;
	return result;
}

static uint32 getColor(const Bitmap &bitmap, int x, int y) {
	const uint32 color = bitmap.pixels[y * bitmap.width + x];
	return bitmap.hasAlpha ? unmultiply(color) : color;
}

static void setColor(Bitmap &bitmap, int x, int y, uint32 color) {
	bitmap.pixels[y * bitmap.width + x] = bitmap.hasAlpha ? multiplyColor(color) : color | 0xff000000;
}

static bool isInside(const Bitmap &bitmap, int x, int y) {
	return x >= 0 && y >= 0 && x < bitmap.width && y < bitmap.height;
}

static Common::SharedPtr<Bitmap> createBitmap(int width, int height, bool hasAlpha, uint32 color) {
	Common::SharedPtr<Bitmap> bitmap(new Bitmap());
	bitmap->width = width;
	bitmap->height = height;
	bitmap->hasAlpha = hasAlpha;
	bitmap->pixels.resize(width * height, hasAlpha ? multiplyColor(color) : color | 0xff000000);
	return bitmap;
}

static Value makeBitmapObject(Script &script, const Common::SharedPtr<Bitmap> &bitmap, Object *prototype) {
	Object *object = script.add(new BitmapObject(bitmap));
	object->prototype = prototype;
	return Value(object);
}

static Value makeBitmapData(Script &script, const Value &self, const Values &args) {
	const int width = script.toInt(args.get(0)), height = script.toInt(args.get(1));
	if (args.size() < 2 || width < 1 || height < 1 || width > kMaxBitmapSize || height > kMaxBitmapSize)
		return Value((Object *)nullptr);
	return Value(script.add(new BitmapObject(createBitmap(width, height, args.size() < 3 || script.toBoolean(args[2]), args.size() < 4 ? 0xffffffff : script.toInt(args[3])))));
}

bool readRectangle(Script &script, const Value &value, Common::Rect32 &rect) {
	static const char *const names[] = { "x", "y", "width", "height" };
	int numbers[4];
	for (int i = 0; i < 4; i++) {
		if (!value.object || !script.has(value.object, names[i]))
			return false;

		numbers[i] = limitPlace(script.toNumber(script.get(value, names[i])), 0xffffff);
	}

	rect = Common::Rect32(numbers[0], numbers[1], numbers[0] + MAX(numbers[2], 0), numbers[1] + MAX(numbers[3], 0));
	return true;
}

static Common::Point32 readPoint(Script &script, const Value &value) {
	return Common::Point32(limitPlace(script.toNumber(script.get(value, "x")), 0xffffff), limitPlace(script.toNumber(script.get(value, "y")), 0xffffff));
}

// A part of one bitmap which goes to a place in this one
struct Transfer {
	// Returns the error, or 0
	int read(Script &script, const Value &self, const Values &args, uint count) {
		BitmapObject *object = getBitmap(self), *other = getBitmap(args.get(0));
		if (args.size() < count || !object)
			return kBadBitmap;
		if (!other)
			return args[0].object && args[0].object->kind == Object::kBitmap ? kDisposedSource : kNoSource;
		if (!readRectangle(script, args[1], area))
			return kBadRect;

		target = object->bitmap;
		const Common::Point32 place = readPoint(script, args.get(2));
		offset = Common::Point32(area.left - place.x, area.top - place.y);
		isSame = target == other->bitmap;

		source = isSame ? Common::SharedPtr<Bitmap>(new Bitmap(*target)) : other->bitmap;	// So the order of the pixels does not matter
		area.translate(-offset.x, -offset.y);
		area.clip(Common::Rect32(-offset.x, -offset.y, source->width - offset.x, source->height - offset.y));
		area.clip(Common::Rect32(target->width, target->height));
		script._player._changes++;

		return 0;
	}

	uint32 getSource(int x, int y) const { return source->pixels[(y + offset.y) * source->width + x + offset.x]; }
	uint32 &getTarget(int x, int y) const { return target->pixels[y * target->width + x]; }

	Common::SharedPtr<Bitmap> target, source;
	Common::Rect32 area;		// In the target
	Common::Point32 offset;		// From there to the source
	bool isSame = false;
};

static Value bitmapGetWidth(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	return object ? object->bitmap->width : kBadBitmap;
}

static Value bitmapGetHeight(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	return object ? object->bitmap->height : kBadBitmap;
}

static Value bitmapGetTransparent(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	return object ? Value(object->bitmap->hasAlpha) : Value(kBadBitmap);
}

static Value bitmapGetRectangle(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	return object ? createRectangle(script, 0, 0, object->bitmap->width, object->bitmap->height) : Value(kBadBitmap);
}

template<bool hasAlpha>
static Value bitmapGetPixel(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	if (!object || args.size() < 2)
		return kBadBitmap;
	const int x = script.toInt(args[0]), y = script.toInt(args[1]);
	const uint32 color = isInside(*object->bitmap, x, y) ? getColor(*object->bitmap, x, y) : 0;
	return (int)(hasAlpha ? color : color & 0xffffff);
}

template<bool hasAlpha>
static Value bitmapSetPixel(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	if (!object || args.size() < 3)
		return kBadBitmap;

	const int x = script.toInt(args[0]), y = script.toInt(args[1]);
	const uint32 color = script.toInt(args[2]);
	if (isInside(*object->bitmap, x, y))
		setColor(*object->bitmap, x, y, hasAlpha ? color : (color & 0xffffff) | (getColor(*object->bitmap, x, y) & 0xff000000));
	script._player._changes++;
	return 0;
}

static Value bitmapFillRect(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	Common::Rect32 area;
	if (!object || args.size() < 2 || !readRectangle(script, args[0], area))
		return kBadBitmap;

	const uint32 color = script.toInt(args[1]);
	area.clip(Common::Rect32(object->bitmap->width, object->bitmap->height));
	for (int y = area.top; y < area.bottom; y++)
		for (int x = area.left; x < area.right; x++)
			setColor(*object->bitmap, x, y, color);

	script._player._changes++;

	return 0;
}

static Value bitmapFloodFill(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	if (!object || args.size() < 3)
		return kBadBitmap;

	Bitmap &bitmap = *object->bitmap;
	Common::Array<Common::Point32> places;
	places.push_back(Common::Point32(script.toInt(args[0]), script.toInt(args[1])));
	if (!isInside(bitmap, places[0].x, places[0].y))
		return 0;

	const uint32 old = bitmap.pixels[places[0].y * bitmap.width + places[0].x], color = bitmap.hasAlpha ? multiplyColor(script.toInt(args[2])) : script.toInt(args[2]) | 0xff000000;
	while (old != color && !places.empty()) {
		const Common::Point32 place = places.back();
		places.pop_back();
		if (!isInside(bitmap, place.x, place.y) || bitmap.pixels[place.y * bitmap.width + place.x] != old)
			continue;

		bitmap.pixels[place.y * bitmap.width + place.x] = color;
		places.push_back(Common::Point32(place.x - 1, place.y));
		places.push_back(Common::Point32(place.x + 1, place.y));
		places.push_back(Common::Point32(place.x, place.y - 1));
		places.push_back(Common::Point32(place.x, place.y + 1));
	}

	script._player._changes++;

	return old != color;
}

static Value bitmapClone(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	return object ? makeBitmapObject(script, Common::SharedPtr<Bitmap>(new Bitmap(*object->bitmap)), object->prototype) : Value(kBadBitmap);
}

static Value bitmapDispose(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	if (!object)
		return kBadBitmap;
	*object->bitmap = Bitmap();		// Sprites do not show it any more
	object->bitmap.reset();
	script._player._changes++;
	return kBadBitmap;
}

// Channels are numbers from 0 for blue to 3 for alpha here
static int getChannelShift(int channel) {
	return channel == kRed ? 16 : channel == kGreen ? 8 : channel == kBlue ? 0 : channel == kAlphaChannel ? 24 : -1;
}

static Value bitmapCopyChannel(Script &script, const Value &self, const Values &args) {
	Transfer transfer;
	if (const int error = transfer.read(script, self, args, 5))
		return error;

	const int from = getChannelShift(script.toInt(args[3])), to = script.toInt(args[4]);
	const Common::Rect32 &area = transfer.area;
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			const uint32 value = from < 0 ? 0 : unmultiply(transfer.getSource(x, y)) >> from & 0xff;
			uint32 color = getColor(*transfer.target, x, y);
			if (getChannelShift(to) >= 0)
				color = (color & ~(0xffu << getChannelShift(to))) | value << getChannelShift(to);
			setColor(*transfer.target, x, y, color);
		}
	}

	return kBadBitmap;		// Without a reason
}

static Value bitmapColorTransform(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	if (!object || args.size() < 2)
		return kBadBitmap;

	Common::Rect32 area;
	if (!readRectangle(script, args[0], area))
		return kNoSource;

	ColorTransform colors;
	if (!readColors(script, args[1], colors))
		return kDisposedSource;

	area.clip(Common::Rect32(object->bitmap->width, object->bitmap->height));
	Common::Array<uint32> &pixels = object->bitmap->pixels;
	for (int y = area.top; y < area.bottom; y++)
		for (int x = area.left; x < area.right; x++)
			pixels[y * object->bitmap->width + x] = transformColor(pixels[y * object->bitmap->width + x], colors);

	script._player._changes++;

	return kBadBitmap;
}

static Value bitmapScroll(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	if (!object || args.size() < 2)
		return kBadBitmap;

	Bitmap &bitmap = *object->bitmap;
	const Bitmap old = bitmap;
	const int stepX = script.toInt(args[0]), stepY = script.toInt(args[1]);
	for (int y = 0; y < bitmap.height; y++)
		for (int x = 0; x < bitmap.width; x++)
			if (isInside(old, x - stepX, y - stepY))
				bitmap.pixels[y * bitmap.width + x] = old.pixels[(y - stepY) * bitmap.width + x - stepX];

	script._player._changes++;

	return 0;
}

static uint32 multiplyPixel(uint32 pixel, uint32 alpha) {
	return alpha == 255 ? pixel : ((pixel & 0xff00ff) * alpha >> 8 & 0xff00ff) | ((pixel >> 8 & 0xff00ff) * alpha & 0xff00ff00);
}

static Value bitmapCopyPixels(Script &script, const Value &self, const Values &args) {
	Transfer transfer;
	if (const int error = transfer.read(script, self, args, 3))
		return error;

	const BitmapObject *alphaObject = args.size() >= 5 ? getBitmap(args[3]) : nullptr;
	const Common::SharedPtr<Bitmap> alpha = !alphaObject ? Common::SharedPtr<Bitmap>() : alphaObject->bitmap == transfer.target ? Common::SharedPtr<Bitmap>(new Bitmap(*alphaObject->bitmap)) : alphaObject->bitmap;
	Common::Rect32 whole;
	readRectangle(script, args[1], whole);

	const Common::Point32 alphaPlace = readPoint(script, args.get(4)), alphaOffset(alphaPlace.x - whole.left + transfer.offset.x, alphaPlace.y - whole.top + transfer.offset.y);
	const bool isMerged = script.toBoolean(args.get(5)) || !transfer.target->hasAlpha || (alpha && args.size() < 6);
	const Common::Rect32 &area = transfer.area;
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			uint32 pixel = transfer.getSource(x, y);

			if (alpha) {
				if (!isInside(*alpha, x + alphaOffset.x, y + alphaOffset.y))
					continue;

				pixel = multiplyPixel(pixel, alpha->pixels[(y + alphaOffset.y) * alpha->width + x + alphaOffset.x] >> 24);
			}

			uint32 &target = transfer.getTarget(x, y);
			target = isMerged ? blend(pixel, target) : pixel;
		}
	}

	return 0;
}

static Value bitmapMerge(Script &script, const Value &self, const Values &args) {
	Transfer transfer;
	if (const int error = transfer.read(script, self, args, 6))
		return error;

	uint32 parts[4];	// From blue to alpha
	for (int i = 0; i < 4; i++)
		parts[i] = i == 3 && args.size() < 7 ? 255 : CLIP<int>(script.toInt(args[i == 3 ? 6 : 5 - i]), 0, 256);

	const Common::Rect32 &area = transfer.area;
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			const uint32 above = unmultiply(transfer.getSource(x, y)), below = getColor(*transfer.target, x, y);
			uint32 color = 0;
			for (int i = 0; i < 4; i++)
				color |= ((above >> i * 8 & 0xff) * parts[i] + (below >> i * 8 & 0xff) * (256 - parts[i])) >> 8 << i * 8;
			setColor(*transfer.target, x, y, color);
		}
	}

	return kBadBitmap;
}

static Value bitmapPaletteMap(Script &script, const Value &self, const Values &args) {
	Transfer transfer;
	if (args.size() < 4)
		return kBadBitmap;
	if (const int error = transfer.read(script, self, args, 4))
		return error;

	Common::Array<uint32> maps[4];		// From blue to alpha
	for (int i = 0; i < 4; i++) {
		const Value source = args.get(i == 3 ? 6 : 5 - i);
		Values items;
		getItems(script, source, items);
		for (uint value = 0; value < 256; value++)
			maps[i].push_back(source.object ? (uint32)script.toInt(items.get(value)) : (uint32)value << i * 8);
	}

	const Common::Rect32 &area = transfer.area;
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			const uint32 color = unmultiply(transfer.getSource(x, y));
			uint32 sum = 0;
			for (int i = 0; i < 4; i++)
				sum += maps[i][color >> i * 8 & 0xff];
			setColor(*transfer.target, x, y, sum);
		}
	}

	return kBadBitmap;
}

static Value bitmapThreshold(Script &script, const Value &self, const Values &args) {
	Transfer transfer;
	if (const int error = transfer.read(script, self, args, 5))
		return error;

	static const char *const operations[] = { "<", "<=", ">", ">=", "==", "!=" };
	const Common::String name = script.toString(args[3]);
	int operation = 0;
	for (int i = 0; i < ARRAYSIZE(operations); i++)
		if (name == operations[i])
			operation = i;

	const uint32 mask = args.size() < 7 ? 0xffffffff : script.toInt(args[6]), limit = script.toInt(args[4]) & mask, color = script.toInt(args.get(5));	// Not multiplied
	const bool isCopied = script.toBoolean(args.get(7));
	const Common::Rect32 &area = transfer.area;
	uint count = 0;
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			const uint32 pixel = transfer.getSource(x, y), value = pixel & mask;	// Premultiplied
			const bool isHit = operation == 0 ? value < limit : operation == 1 ? value <= limit : operation == 2 ? value > limit : operation == 3 ? value >= limit : (value == limit) == (operation == 4);
			if (isHit || isCopied)
				transfer.getTarget(x, y) = isHit ? color : pixel;
			count += isHit;
		}
	}

	return count;
}

static Value bitmapGetColorBoundsRect(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	if (!object || args.size() < 2)
		return kBadBitmap;

	const uint32 mask = script.toInt(args[0]), color = multiplyColor(script.toInt(args[1]));	// All colors here are premultiplied
	const bool isWanted = args.size() < 3 || script.toBoolean(args[2]);
	Common::Rect32 bounds;
	for (int y = 0; y < object->bitmap->height; y++) {
		for (int x = 0; x < object->bitmap->width; x++) {
			if (((object->bitmap->pixels[y * object->bitmap->width + x] & mask) == color) != isWanted)
				continue;

			const Common::Rect32 pixel(x, y, x + 1, y + 1);
			if (bounds.isEmpty())
				bounds = pixel;
			else
				bounds.extend(pixel);
		}
	}

	return createRectangle(script, bounds.left, bounds.top, bounds.width(), bounds.height());
}

static bool isOpaque(const Bitmap &bitmap, int x, int y, uint threshold) {
	return isInside(bitmap, x, y) && bitmap.pixels[y * bitmap.width + x] >> 24 >= threshold;
}

static Value bitmapHitTest(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	if (!object || args.size() < 3)
		return kBadBitmap;
	if (!args[0].object || !script.has(args[0].object, "x") || !script.has(args[0].object, "y"))
		return kNoSource;

	const Bitmap &bitmap = *object->bitmap;
	const Common::Point32 place = readPoint(script, args[0]);
	const uint threshold = CLIP<int>(script.toInt(args[1]), 0, 255);
	const Value &target = args[2];
	if (target.object && target.object->kind == Object::kBitmap) {
		const BitmapObject *other = getBitmap(target);
		if (!other)
			return kDisposedSource;
		if (args.size() > 3 && (!args[3].object || !script.has(args[3].object, "x") || !script.has(args[3].object, "y")))
			return kBadRect;

		const Common::Point32 otherPlace = args.size() > 3 ? readPoint(script, args[3]) : Common::Point32();
		const uint otherThreshold = args.size() > 4 ? CLIP<int>(script.toInt(args[4]), 0, 255) : 1;
		for (int y = 0; y < bitmap.height; y++)
			for (int x = 0; x < bitmap.width; x++)
				if (isOpaque(bitmap, x, y, threshold) && isOpaque(*other->bitmap, x + place.x - otherPlace.x, y + place.y - otherPlace.y, otherThreshold))
					return true;

		return false;
	}

	Common::Rect32 area;
	if (!readRectangle(script, target, area)) {
		if (!target.object || !script.has(target.object, "x") || !script.has(target.object, "y"))
			return kDisposedSource;

		const Common::Point32 point = readPoint(script, target);
		return isOpaque(bitmap, point.x - place.x, point.y - place.y, threshold);
	}

	area.translate(-place.x, -place.y);
	area.clip(Common::Rect32(bitmap.width, bitmap.height));
	for (int y = area.top; y < area.bottom; y++)
		for (int x = area.left; x < area.right; x++)
			if (isOpaque(bitmap, x, y, threshold))
				return true;

	return false;
}

static Value bitmapCompare(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self), *other = getBitmap(args.get(0));
	if (!object || args.empty())
		return kBadBitmap;
	if (!other)
		return kNoSource;

	const Bitmap &a = *object->bitmap, &b = *other->bitmap;
	if (a.width != b.width)
		return -3;
	if (a.height != b.height)
		return -4;

	Common::SharedPtr<Bitmap> result = createBitmap(a.width, a.height, true, 0);
	bool isSame = true;
	for (int y = 0; y < a.height; y++) {
		for (int x = 0; x < a.width; x++) {
			const uint32 first = getColor(a, x, y), second = getColor(b, x, y);
			uint32 color = 0;
			for (int shift = 0; shift < 24; shift += 8)
				color |= (((first >> shift & 0xff) - (second >> shift & 0xff)) & 0xff) << shift;
			if (color)
				color |= 0xff000000;
			else if (first != second)
				color = 0xffffff | ((first >> 24) - (second >> 24)) << 24;

			setColor(*result, x, y, color);
			isSame &= first == second;
		}
	}

	return isSame ? Value(0) : makeBitmapObject(script, result, object->prototype);
}

// Minimal standard generator of Park and Miller
static uint32 getRandom(uint32 &seed) {
	seed = (uint64)seed * 16807 % 2147483647;
	return seed;
}

static Value bitmapNoise(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	if (!object || args.empty())
		return kBadBitmap;

	Bitmap &bitmap = *object->bitmap;
	const int start = script.toInt(args[0]), low = CLIP<int>(script.toInt(args.get(1)), 0, 255);
	const int high = MAX(args.size() < 3 ? 255 : CLIP<int>(script.toInt(args[2]), 0, 255), low), channels = args.size() < 4 ? kRed | kGreen | kBlue : script.toInt(args[3]);
	const bool isGray = script.toBoolean(args.get(4));
	uint32 seed = start <= 0 ? 1 - start : start;
	const auto getLevel = [&]() { return low + getRandom(seed) % (high - low + 1); };
	for (int y = 0; y < bitmap.height; y++) {
		for (int x = 0; x < bitmap.width; x++) {
			uint32 color = isGray ? getLevel() * 0x10101 : 0;
			for (int i = 0; i < 3 && !isGray; i++)
				if (channels & 1 << i)
					color |= getLevel() << (16 - i * 8);

			color |= bitmap.hasAlpha && (channels & kAlphaChannel) ? getLevel() << 24 : 0xff000000;
			setColor(bitmap, x, y, color);
		}
	}

	script._player._changes++;

	return 0;
}

// The turbulence of SVG 1.1, section 15.24
class Turbulence {
public:
	Turbulence(int start) {
		uint32 seed = start <= 0 ? 1 - start % 2147483646 : start;
		for (int channel = 0; channel < 4; channel++) {
			for (int i = 0; i < kSize; i++) {
				double *direction = _directions[channel][i];
				for (int j = 0; j < 2; j++)
					direction[j] = ((int)(getRandom(seed) % (2 * kSize)) - kSize) / (double)kSize;
				const double length = hypot(direction[0], direction[1]);
				direction[0] /= length;
				direction[1] /= length;
			}
		}

		for (int i = 0; i < kSize; i++)
			_order[i] = i;
		for (int i = kSize - 1; i > 0; i--)
			SWAP(_order[i], _order[getRandom(seed) % kSize]);
		for (int i = 0; i < kSize; i++)
			_order[kSize + i] = _order[i];
	}

	// The periods are 0 if it does not have to repeat
	double getNoise(int channel, double x, double y, int periodX, int periodY) const {
		const double places[] = { x + kOffset, y + kOffset };
		const int periods[] = { periodX, periodY };
		int corners[2][2];
		double parts[2], shares[2];
		for (int i = 0; i < 2; i++) {
			const int start = (int)places[i];
			for (int j = 0; j < 2; j++)
				corners[i][j] = (periods[i] && start + j >= periods[i] + kOffset ? start + j - periods[i] : start + j) & (kSize - 1);
			parts[i] = places[i] - start;
			shares[i] = parts[i] * parts[i] * (3 - 2 * parts[i]);
		}

		double rows[2];
		for (int j = 0; j < 2; j++) {
			double values[2];
			for (int i = 0; i < 2; i++) {
				const double *direction = _directions[channel][_order[_order[corners[0][i]] + corners[1][j]]];
				values[i] = (parts[0] - i) * direction[0] + (parts[1] - j) * direction[1];
			}

			rows[j] = values[0] + shares[0] * (values[1] - values[0]);
		}

		return rows[0] + shares[1] * (rows[1] - rows[0]);
	}

private:
	enum {
		kSize = 256,
		kOffset = 4096
	};

	double _directions[4][kSize][2];
	int _order[2 * kSize];
};

// A frequency with which the whole width has a number of complete waves
static double fitFrequency(double frequency, int size) {
	const double low = floor(size * frequency) / size, high = ceil(size * frequency) / size;
	return !frequency || (low && frequency / low < high / frequency) ? low : high;
}

struct NoiseOffset {
	double x, y;
};

static Value bitmapPerlinNoise(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	if (!object || args.size() < 6)
		return kBadBitmap;

	Bitmap &bitmap = *object->bitmap;
	const double baseX = script.toNumber(args[0]), baseY = script.toNumber(args[1]);
	double frequencyX = baseX ? 1 / baseX : 0, frequencyY = baseY ? 1 / baseY : 0;
	const int octaves = CLIP<int>(script.toInt(args[2]), 0, 256), channels = args.size() < 7 ? kRed | kGreen | kBlue : script.toInt(args[6]);
	const bool isStitched = script.toBoolean(args[4]), isFractal = script.toBoolean(args[5]), isGray = script.toBoolean(args.get(7));
	Values offsetItems;
	getItems(script, args.get(8), offsetItems);

	Common::Array<NoiseOffset> offsets;
	for (int i = 0; i < octaves; i++) {
		NoiseOffset offset = { 0, 0 };
		if (offsetItems.get(i).object) {
			offset.x = script.toNumber(script.get(offsetItems[i], "x"));
			offset.y = script.toNumber(script.get(offsetItems[i], "y"));
		}

		offsets.push_back(offset);
	}

	int periodX = 0, periodY = 0;
	if (isStitched) {
		frequencyX = fitFrequency(frequencyX, bitmap.width);
		frequencyY = fitFrequency(frequencyY, bitmap.height);
		periodX = (int)(bitmap.width * frequencyX + 0.5);
		periodY = (int)(bitmap.height * frequencyY + 0.5);
	}

	const Turbulence turbulence(script.toInt(args[3]));
	const auto getLevel = [&](int channel, int x, int y) {
		double sum = 0, scale = 1;
		for (int i = 0; i < octaves; i++, scale *= 2) {
			const double noise = turbulence.getNoise(channel, (x + offsets[i].x) * frequencyX * scale, (y + offsets[i].y) * frequencyY * scale, (int)(periodX * scale), (int)(periodY * scale));
			sum += (isFractal ? noise : fabs(noise)) / scale;
		}

		return (uint32)CLIP(isFractal ? (sum * 255 + 255 + 0.5) / 2 : sum * 255 + 0.5, 0.0, 255.0);
	};

	for (int y = 0; y < bitmap.height; y++) {
		for (int x = 0; x < bitmap.width; x++) {
			// Channels which are not wanted do not count
			int channel = 0;
			uint32 color = isGray ? getLevel(channel++, x, y) * 0x10101 : 0;
			for (int i = 0; i < 3 && !isGray; i++)
				if (channels & 1 << i)
					color |= getLevel(channel++, x, y) << (16 - i * 8);

			// Not multiplied with the alpha, but never more than that
			const uint32 alpha = bitmap.hasAlpha && (channels & kAlphaChannel) ? getLevel(channel, x, y) : 255;
			uint32 &pixel = bitmap.pixels[y * bitmap.width + x];
			pixel = alpha << 24;
			for (int shift = 0; shift < 24; shift += 8)
				pixel |= MIN(color >> shift & 0xff, alpha) << shift;
		}
	}

	script._player._changes++;

	return 0;
}

static bool readFilter(Script &script, const Value &value, Filter &filter) {
	Common::Array<Filter> filters;
	ArrayObject *array = script.createArray();
	array->items.push_back(value);
	readFilters(script, Value(array), filters);
	if (!filters.empty())
		filter = filters[0];
	return !filters.empty();
}

static Value bitmapApplyFilter(Script &script, const Value &self, const Values &args) {
	const int kBadFilter = -5, kNeedsAlpha = -6;
	Transfer transfer;
	if (const int error = transfer.read(script, self, args, 4))
		return error;

	Filter filter;
	if (!readFilter(script, args[3], filter))
		return kBadFilter;

	Bitmap &target = *transfer.target;
	const bool isDisplacement = filter.type == Filter::kDisplacementMap, isBlur = filter.type == Filter::kBlur;
	const bool isMatrix = filter.type == Filter::kColorMatrix || filter.type == Filter::kConvolution;
	if (!target.hasAlpha && !isDisplacement && !isBlur && !isMatrix)
		return kNeedsAlpha;

	Common::Rect32 part;
	readRectangle(script, args[1], part);
	const Common::Point32 start = readPoint(script, args[2]), offset(start.x - part.left, start.y - part.top);
	const Common::Rect bounds(transfer.source->width, transfer.source->height);
	part.clip(Common::Rect32(bounds.right, bounds.bottom));
	if (part.isEmpty())
		return 0;

	const Common::Rect old(part.left, part.top, part.right, part.bottom);
	Common::Rect area = growRect(filter, old);
	Common::Point32 place(area.left + offset.x, area.top + offset.y);
	if (isDisplacement && filter.mode != Displacement::kColor) {
		// The original counts twice how far this grows
		area.clip(bounds);
		place = Common::Point32(2 * area.left - old.left + offset.x, 2 * area.top - old.top + offset.y);
	}

	// If it covers all of the target, it does not take more, so a blur repeats the edges
	const bool isWhole = place.x <= 0 && place.y <= 0 && place.x + area.width() >= target.width && place.y + area.height() >= target.height;
	if (isWhole) {
		area = Common::Rect(area.left - place.x, area.top - place.y, area.left - place.x + target.width, area.top - place.y + target.height);
		place = Common::Point32();
	}

	const int kMaxSize = 2 * kMaxBitmapSize;
	if (area.width() > kMaxSize || area.height() > kMaxSize)
		return 0;

	Bitmap picture = *transfer.source;
	if (isWhole && isBlur && !target.hasAlpha)
		for (int y = 0; y < picture.height; y++)
			for (int x = 0; x < picture.width; x++)
				if (isInside(target, x - area.left, y - area.top))
					picture.pixels[y * picture.width + x] = blend(picture.pixels[y * picture.width + x], transfer.getTarget(x - area.left, y - area.top));

	// Otherwise the blur takes what is around it
	const Common::Rect all = isBlur && !isWhole ? growRect(filter, area) : area;
	applyFilter(filter, picture, all, picture);

	for (int y = 0; y < area.height(); y++) {
		for (int x = 0; x < area.width(); x++) {
			const uint32 pixel = picture.pixels[(y + area.top - all.top) * picture.width + x + area.left - all.left];
			if (isInside(target, place.x + x, place.y + y))
				transfer.getTarget(place.x + x, place.y + y) = isMatrix && !target.hasAlpha ? unmultiply(pixel) | 0xff000000 : pixel;
		}
	}

	return 0;
}

static Value bitmapGenerateFilterRect(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(self);
	Common::Rect32 area;
	if (!object || args.size() < 2 || !readRectangle(script, args[0], area))
		return kBadBitmap;

	Filter filter;
	if (!readFilter(script, args[1], filter))
		return kNoSource;

	area.clip(Common::Rect32(object->bitmap->width, object->bitmap->height));
	const Common::Rect old(1, 1), grown = growRect(filter, old);
	const int nothing = 0x7ffffff;
	if (area.isEmpty())
		area = Common::Rect32(nothing, nothing, nothing, nothing);

	return createRectangle(script, area.left + grown.left, area.top + grown.top, area.width() + grown.width() - old.width(), area.height() + grown.height() - old.height());
}

// Goes through all pixels in an order which looks like chance. The result is where the next call goes on
static Value bitmapPixelDissolve(Script &script, const Value &self, const Values &args) {
	Transfer transfer;
	if (const int error = transfer.read(script, self, args, 5))
		return error;

	const Common::Rect32 &area = transfer.area;
	uint32 place = script.toInt(args[3]);
	if (area.width() < 2 || area.height() < 2)
		return (int)place;

	const auto change = [&](int x, int y) {
		transfer.getTarget(area.left + x, area.top + y) = transfer.isSame ? (uint32)script.toInt(args.get(5)) : transfer.getSource(area.left + x, area.top + y);
	};

	const int bitsX = Common::intLog2(area.width() - 1) + 1, bitsY = Common::intLog2(area.height() - 1) + 1;
	const uint32 mask = getShuffleMask(bitsX + bitsY);
	if (!place)
		place = mask;
	const int count = script.toInt(args[4]);
	change(0, 0);

	for (int left = count < 0 ? area.width() * area.height() - 1 : count; left > 0; place = place >> 1 ^ (place & 1 ? mask : 0)) {
		const uint32 x = place & ((1 << bitsX) - 1), y = place >> bitsX;
		if (x < (uint32)area.width() && y < (uint32)area.height()) {
			change(x, y);
			left--;
		}
	}

	return (int)place;
}

const char *const blendModes[] = { "normal", "layer", "multiply", "screen", "lighten", "darken", "difference", "add", "subtract", "invert", "alpha", "erase", "overlay", "hardlight" };

int getBlendMode(Script &script, const Value &value) {
	if (value.type == Value::kNumber)
		return script.toInt(value);
	for (int i = 0; i < ARRAYSIZE(blendModes); i++)
		if (value.type == Value::kString && value.string == blendModes[i])
			return i + 1;
	return 0;
}

static Value bitmapDraw(Script &script, const Value &self, const Values &args) {
	BitmapObject *object = getBitmap(self);
	if (!object)
		return kBadBitmap;
	if (args.empty())
		return kBadBitmap;

	const Value source = args[0];
	const BitmapObject *other = getBitmap(source);
	if (!other && source.object && source.object->kind == Object::kBitmap)
		return kDisposedSource;

	const Common::SharedPtr<Clip> clip = !other && (source.object || source.type == Value::kString) ? script.toClip(source) : Common::SharedPtr<Clip>();
	if (!other && !clip)
		return kNoSource;

	Common::SWFMatrix matrix;
	if (args.size() > 1 && !readMatrix(script, args[1], matrix))
		return kBadRect;

	ColorTransform colors;
	readColors(script, args.get(2), colors);
	Common::Rect32 area;
	const bool isClipped = readRectangle(script, args.get(4), area);
	script._player.drawInto(*object->bitmap, clip.get(), other ? other->bitmap.get() : nullptr, matrix, colors, MAX(getBlendMode(script, args.get(3)), (int)kBlendNormal), isClipped ? &area : nullptr, script.toBoolean(args.get(5)));
	script._player._changes++;

	return 0;
}

static Value bitmapLoad(Script &script, const Value &self, const Values &args) {
	const Character *character = script._player.findExport(script.getTarget(), script.toString(args.get(0)));
	if (!character || character->type != Character::kBitmap)
		return Value();
	return makeBitmapObject(script, Common::SharedPtr<Bitmap>(new Bitmap(character->bitmap)), script.get(self, "prototype").object);
}

void addBitmapData(Script &script, Object *package) {
	static const NativeMethod methods[] = {
		{ "getPixel", bitmapGetPixel<false> },
		{ "setPixel", bitmapSetPixel<false> },
		{ "getPixel32", bitmapGetPixel<true> },
		{ "setPixel32", bitmapSetPixel<true> },
		{ "fillRect", bitmapFillRect },
		{ "floodFill", bitmapFloodFill },
		{ "copyPixels", bitmapCopyPixels },
		{ "copyChannel", bitmapCopyChannel },
		{ "colorTransform", bitmapColorTransform },
		{ "applyFilter", bitmapApplyFilter },
		{ "generateFilterRect", bitmapGenerateFilterRect },
		{ "scroll", bitmapScroll },
		{ "threshold", bitmapThreshold },
		{ "draw", bitmapDraw },
		{ "pixelDissolve", bitmapPixelDissolve },
		{ "getColorBoundsRect", bitmapGetColorBoundsRect },
		{ "noise", bitmapNoise },
		{ "perlinNoise", bitmapPerlinNoise },
		{ "hitTest", bitmapHitTest },
		{ "paletteMap", bitmapPaletteMap },
		{ "merge", bitmapMerge },
		{ "compare", bitmapCompare },
		{ "clone", bitmapClone },
		{ "dispose", bitmapDispose },
		{ nullptr, nullptr }
	};

	static const NativeMethod statics[] = { { "loadBitmap", bitmapLoad }, { nullptr, nullptr } };
	FunctionObject *constructor = addClass(script, "BitmapData", makeBitmapData, methods, statics, package);
	constructor->set("RED_CHANNEL", kRed);
	constructor->set("GREEN_CHANNEL", kGreen);
	constructor->set("BLUE_CHANNEL", kBlue);
	constructor->set("ALPHA_CHANNEL", kAlphaChannel);

	Object *prototype = script.get(constructor, "prototype").object;
	addAccessor(script, prototype, "width", bitmapGetWidth);
	addAccessor(script, prototype, "height", bitmapGetHeight);
	addAccessor(script, prototype, "rectangle", bitmapGetRectangle);
	addAccessor(script, prototype, "transparent", bitmapGetTransparent);
}

} // End of namespace Flash

} // End of namespace Director
