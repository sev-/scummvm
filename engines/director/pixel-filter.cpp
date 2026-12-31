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

#include "common/util.h"

#include "director/pixel-filter.h"

namespace Director {

// Largest side of the mask of a shadow or bevel
static const int kMaxMaskSize = 2880;

static uint32 scaleAlpha(uint32 argb, uint32 alpha) {
	if (alpha == 0)
		return 0;
	return alpha == 255 ? argb : (argb & 0xffffff) | multiply255(argb >> 24, alpha) << 24;
}

static uint32 scaleAll(uint32 argb, uint32 alpha) {
	uint32 result = 0;
	for (int shift = 0; shift < 32; shift += 8)
		result |= multiply255(argb >> shift & 0xff, alpha) << shift;
	return result;
}

static uint32 premultiply(uint32 argb) {
	return (argb & 0xff000000) | (scaleAll(argb, argb >> 24) & 0xffffff);
}

static uint32 unpremultiply(uint32 argb) {
	const uint32 alpha = argb >> 24;
	if (alpha == 0 || alpha == 255)
		return alpha ? argb : 0;
	uint32 result = alpha << 24;
	for (int shift = 0; shift < 24; shift += 8)
		result |= MIN<uint32>(255, ((argb >> shift & 0xff) * (0xff00 / alpha) + 127) >> 8) << shift;
	return result;
}

// The color over the destination, for an opaque one
static uint32 blendOver(uint32 dst, uint32 src) {
	const uint32 alpha = src >> 24;
	const uint32 rest = 256 - (alpha << 8) / 255;
	uint32 result = 0;
	for (int shift = 0; shift < 32; shift += 8) {
		const uint32 color = shift == 24 ? alpha : multiply255(src >> shift & 0xff, alpha);
		result |= MIN<uint32>(255, color + (rest * (dst >> shift & 0xff) >> 8)) << shift;
	}

	return result;
}

static uint32 weighColor(uint32 color, uint32 weight) {
	uint32 product = color * weight;
	if ((product & 0xff) > 0x7f && (product & 0xff00) != 0xff00)
		product += 256;
	return product >> 8;
}

// The color over a transparent destination, the alphas are added
static uint32 drawOver(uint32 dst, uint32 src) {
	const uint32 alpha = src >> 24;
	if (!(dst >> 24) || alpha == 255)
		return src;
	if (!alpha)
		return dst;

	const uint32 weight = (alpha << 8) / 255;
	uint32 result = MIN<uint32>(255, alpha + (dst >> 24)) << 24;
	for (int shift = 0; shift < 24; shift += 8) {
		const uint32 sum = weighColor(src >> shift & 0xff, weight) + weighColor(dst >> shift & 0xff, 256 - weight);
		result |= MIN<uint32>(255, sum) << shift;
		if (sum > 255)
			result |= 0x100 << shift;	// The carry gets into the next channel
	}

	return result;
}

// Blurs every step-th byte
static void blurLine(byte *line, int count, int step, double width, int passes, bool isMask, Common::Array<byte> &buffer) {
	width = MIN(MIN(width, 254.0), count * 0.5);
	if (width <= 1)
		return;

	int bits = 1;
	while (bits < 8 && (1 << bits) <= width)
		bits++;

	const int shift = bits == 8 ? 0 : (isMask ? 8 : 7) - bits;
	const int one = 1 << shift;
	const double radius = width * 0.5 - 0.5;
	const int full = (int)radius;
	const int fraction = (int)(one * radius - full * one);
	const int total = one + 2 * (fraction + one * full);
	const uint64 factor = 0x1000000 / total + 1;

	buffer.resize(count);
	auto pixel = [&](int x) { return (int)buffer[CLIP(x, 0, count - 1)]; };
	while (passes--) {
		for (int x = 0; x < count; x++)
			buffer[x] = line[x * step];

		int sum = 0;
		for (int x = -full; x <= full; x++)
			sum += pixel(x);
		for (int x = 0; x < count; x++) {
			line[x * step] = (byte)((factor * (uint)(one * sum + fraction * (pixel(x - full - 1) + pixel(x + full + 1)))) >> 24);
			sum += pixel(x + full + 1) - pixel(x - full);
		}
	}
}

// The alpha of a part of the picture and its surroundings
struct FilterMask {
	FilterMask(const FilterImage &image, int left, int top, int width, int height, bool isInverted) : w(width), h(height), levels(width * height) {
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				const int imageX = left + x, imageY = top + y;
				const byte alpha = imageX >= 0 && imageY >= 0 && imageX < image.w && imageY < image.h ? image.at(imageX, imageY) >> 24 : 0;
				levels[y * w + x] = isInverted ? 255 - alpha : alpha;
			}
		}
	}

	void blur(double blurX, double blurY, int quality) {
		Common::Array<byte> buffer;
		for (int y = 0; y < h; y++)
			blurLine(&levels[y * w], w, 1, blurX, quality, true, buffer);
		for (int x = 0; x < w; x++)
			blurLine(&levels[x], h, w, blurY, quality, true, buffer);
	}

	// Between the pixel and its neighbors in the direction of the steps, by fractions of 256
	int sample(int x, int y, int stepX, int stepY, int fractionX, int fractionY) const {
		if (x < 0 || y < 0 || x >= w || y >= h || x + stepX < 0 || y + stepY < 0 || x + stepX >= w || y + stepY >= h)
			return 0;
		const int weight = (256 - fractionX) * (256 - fractionY) / 256;
		const int weightX = fractionX * (256 - fractionY) / 256;
		const int weightY = fractionY * (256 - fractionX) / 256;
		return (weight * at(x, y) + weightX * at(x + stepX, y) + weightY * at(x, y + stepY) +
			(256 - weight - weightX - weightY) * at(x + stepX, y + stepY)) >> 8;
	}

	int at(int x, int y) const { return levels[y * w + x]; }

	int w, h;
	Common::Array<byte> levels;
};

static uint32 addOver(uint32 dst, uint32 src) {
	const uint32 rest = 256 - (src >> 24);
	uint32 result = 0;
	for (int shift = 0; shift < 32; shift += 8)
		result |= MIN<uint32>(255, (src >> shift & 0xff) + ((dst >> shift & 0xff) * rest >> 8)) << shift;
	return result;
}

uint32 PixelFilter::scale(uint32 pixel, uint32 alpha) const {
	return isPremultiplied ? scaleAll(pixel, alpha) : scaleAlpha(pixel, alpha);
}

uint32 PixelFilter::putOver(uint32 dst, uint32 src) const {
	return isPremultiplied ? addOver(dst, src) : drawOver(dst, src);
}

// The alpha of the pixel stays
uint32 PixelFilter::putInside(uint32 pixel, uint32 src) const {
	const uint32 alpha = pixel >> 24;
	if (isKnockout || isHidden)
		return scale(src, alpha);
	if (isPremultiplied)
		return alpha ? alpha << 24 | (scaleAll(addOver(unpremultiply(pixel), src), alpha) & 0xffffff) : 0;
	return alpha == 255 ? blendOver(pixel, src) : scaleAlpha(blendOver(pixel | 0xff000000, src), alpha);
}

uint32 PixelFilter::getSource(uint32 argb) const {
	return isPremultiplied ? premultiply(argb) : argb;
}

// How far the blur gets out of the picture
void PixelFilter::getMargin(int &x, int &y) const {
	static const double factors[] = { 0, 1, 2.1, 2.7, 3.1, 3.5, 3.8, 4, 4.2, 4.4, 4.6 };
	const float factor = (quality < ARRAYSIZE(factors) ? factors[quality] : quality / 2) * 0.5;
	const auto getSize = [&](double blur) {
		const double size = factor * MAX(1.0, blur);
		if (!isPremultiplied || type == kBlur)
			return (int)(size + (isPremultiplied ? 0.75 : 0.5));

		// The next number of size + 0.5, the even one of two
		const int next = (int)(size + 1);
		return next == size + 1 && (next & 1) ? next - 1 : next;
	};

	x = getSize(blurX);
	y = getSize(blurY);
}

static void grow(Common::Rect &rect, int x, int y) {
	rect.left -= x;
	rect.top -= y;
	rect.right += x;
	rect.bottom += y;
}

Common::Rect PixelFilter::growRect(const Common::Rect &rect) const {
	Common::Rect result = rect;
	int marginX, marginY;
	getMargin(marginX, marginY);
	const int x = shiftX >> 8, y = shiftY >> 8;
	if (rect.isEmpty())
		return result;

	if (type == kBlur) {
		if (quality)
			grow(result, marginX, marginY);
	} else if (type == kBevel && (isPremultiplied || place != kInner)) {
		grow(result, marginX + ABS(x), marginY + ABS(y));
	} else if (type == kShadow && (place != kInner || (isPremultiplied && !stops.empty()))) {
		result.left += MIN(0, x - marginX);
		result.right += MAX(0, x + marginX);
		result.top += MIN(0, y - marginY);
		result.bottom += MAX(0, y + marginY);
	} else if (type == kConvolution && isPremultiplied) {
		grow(result, kernelWidth / 2, kernelHeight / 2);
	}

	return result;
}

void PixelFilter::apply(FilterImage &image, const Common::Rect &fullArea, const Common::Rect &source) const {
	Common::Rect area = fullArea;
	area.clip(image.w, image.h);
	if (area.isEmpty())
		return;

	switch (type) {
	case kBlur:
		applyBlur(image, area);
		break;
	case kShadow:
		applyShadow(image, area);
		break;
	case kBevel:
		applyBevel(image, area);
		break;
	case kColorMatrix:
		applyColorMatrix(image, area);
		break;
	case kConvolution:
		applyConvolution(image, area, source);
		break;
	default:
		break;
	}
}

// Only the last step of the first direction multiplies with the alpha, and only the one of
// the second direction divides, unless the pixels are premultiplied. A direction with a width of 1 does nothing at all.
void PixelFilter::applyBlur(FilterImage &image, const Common::Rect &area) const {
	if (!quality || (blurX <= 1 && blurY <= 1))
		return;

	const int w = area.width(), h = area.height();
	Common::Array<byte> channels[4], buffer;	// Blue, green, red and alpha
	for (int i = 0; i < 4; i++)
		channels[i].resize(w * h);

	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			const uint32 pixel = image.at(area.left + x, area.top + y);
			const uint32 alpha = pixel >> 24;
			for (int i = 0; i < 4; i++) {
				const uint32 value = pixel >> (i * 8) & 0xff;
				channels[i][y * w + x] = !isPremultiplied && i < 3 && alpha != 255 && MIN<double>(blurX, w * 0.5) > 1 ? value * alpha >> 8 : value;
			}
		}
	}

	for (auto &channel : channels) {
		for (int y = 0; y < h; y++)
			blurLine(&channel[y * w], w, 1, blurX, quality, false, buffer);
		for (int x = 0; x < w; x++)
			blurLine(&channel[x], h, w, blurY, quality, false, buffer);
	}

	const bool isDivided = !isPremultiplied && MIN<double>(blurY, h * 0.5) > 1;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			const uint32 alpha = channels[3][y * w + x];
			uint32 pixel = alpha << 24;
			for (int i = 0; i < 3; i++) {
				uint32 value = channels[i][y * w + x];
				if (isDivided && alpha && alpha != 255)
					value = MIN<uint32>(255, (value << 8) / alpha);
				pixel |= value << (i * 8);
			}

			image.at(area.left + x, area.top + y) = pixel;
		}
	}
}

// 256 colors, multiplied with their alpha
Common::Array<uint32> PixelFilter::getGradient() const {
	Common::Array<uint32> table(256, 0);
	if (stops.empty())
		return table;

	uint next = 0;
	for (int i = 0; i < 256; i++) {
		while (next < stops.size() && stops[next].ratio <= i)
			next++;

		const Stop &from = stops[next ? next - 1 : 0], &to = stops[MIN(next, stops.size() - 1)];
		const int distance = to.ratio - from.ratio;
		uint32 result = 0;
		for (int shift = 0; shift < 32; shift += 8) {
			const int first = from.color >> shift & 0xff, last = to.color >> shift & 0xff;
			result |= (uint32)(first + (distance > 0 ? (int)floor((last - first) * (i - from.ratio) / (double)distance) : 0)) << shift;
		}

		const uint32 alpha = result >> 24;
		if (alpha != 255) {
			uint32 multiplied = alpha << 24;
			for (int shift = 0; alpha && shift < 24; shift += 8)
				multiplied |= (result >> shift & 0xff) * (alpha + 1) >> 8 << shift;
			result = multiplied;
		}

		table[i] = result;
	}

	return table;
}

// The drop shadow, and the glow, which is one without a distance
void PixelFilter::applyShadow(FilterImage &image, const Common::Rect &area) const {
	const bool isGradient = !stops.empty();
	const uint32 single = getSource(color);
	const Common::Array<uint32> gradient = isGradient ? getGradient() : Common::Array<uint32>();

	int marginX, marginY;
	getMargin(marginX, marginY);
	const int fullX = shiftX >> 8, fullY = shiftY >> 8, fractionX = shiftX & 0xff, fractionY = shiftY & 0xff;
	const int w = area.width() + 2 * marginX + 1, h = area.height() + 2 * marginY + 1;
	if (w > kMaxMaskSize || h > kMaxMaskSize)
		return;

	FilterMask mask(image, area.left - fullX - marginX - 1, area.top - fullY - marginY - 1, w, h, place != kOuter && !isGradient);
	mask.blur(blurX, blurY, quality);

	const FilterImage source = image;
	if (isHidden && isKnockout)
		for (auto &it : image.pixels)
			it = 0;

	for (int y = 0; y < area.height(); y++) {
		for (int x = 0; x < area.width(); x++) {
			const int level = (int)MIN(255.0, mask.sample(x + marginX + 1, y + marginY + 1, -1, -1, fractionX, fractionY) * strength);
			const uint32 pixel = source.at(area.left + x, area.top + y);
			uint32 result = isGradient ? gradient[level] : scale(single, level);
			if (isGradient && place == kFull)
				result = isKnockout ? result : putOver(pixel, result);
			else if (place != kOuter)
				result = putInside(pixel, result);
			else if (isKnockout)
				result = scale(result, 255 - (pixel >> 24));
			else if (!isHidden)
				result = putOver(result, pixel);

			image.at(area.left + x, area.top + y) = result;
		}
	}
}

void PixelFilter::applyBevel(FilterImage &image, const Common::Rect &area) const {
	const bool isGradient = !stops.empty();
	const uint32 highlight = getSource(color), shadow = getSource(shadowColor);
	const Common::Array<uint32> gradient = isGradient ? getGradient() : Common::Array<uint32>();

	int marginX, marginY;
	getMargin(marginX, marginY);
	const int fullX = shiftX >> 8, fullY = shiftY >> 8, fractionX = shiftX & 0xff, fractionY = shiftY & 0xff;
	const int left = marginX + ABS(fullX), top = marginY + ABS(fullY);
	const int w = area.width() + 2 * left + 1, h = area.height() + 2 * top + 1;
	if (w > kMaxMaskSize || h > kMaxMaskSize)
		return;

	FilterMask mask(image, area.left - left, area.top - top, w, h, false);
	mask.blur(blurX, blurY, quality);

	for (int y = 0; y < area.height(); y++) {
		for (int x = 0; x < area.width(); x++) {
			const int difference = mask.sample(left + x + fullX, top + y + fullY, 1, 1, fractionX, fractionY) -
				mask.sample(left + x - fullX, top + y - fullY, -1, -1, fractionX, fractionY);
			uint32 &pixel = image.at(area.left + x, area.top + y);
			uint32 level;
			if (isGradient)
				level = gradient[CLIP((int)(difference * strength + 256) / 2, 0, 255)];
			else
				level = scale(difference >= 0 ? highlight : shadow, (int)MIN(255.0, ABS(difference) * strength));

			if (place == kInner)
				pixel = putInside(pixel, level);
			else if (place == kFull)
				pixel = isKnockout ? level : putOver(pixel, level);
			else
				pixel = isKnockout ? scale(level, 255 - (pixel >> 24)) : putOver(level, pixel);
		}
	}
}

void PixelFilter::applyColorMatrix(FilterImage &image, const Common::Rect &area) const {
	// Flash has a short way if it only fades
	const int fading = (int)(matrix[18] * 256);
	bool isFading = isPremultiplied && fading >= 0 && fading <= 256;
	for (int i = 0; i < ARRAYSIZE(matrix); i++)
		isFading &= i == 18 || matrix[i] == (i % 6 == 0 ? 1 : 0);

	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			uint32 &pixel = image.at(x, y);
			if (isFading) {
				uint32 result = 0;
				for (int shift = 0; shift < 32; shift += 8)
					result |= (pixel >> shift & 0xff) * fading >> 8 << shift;
				pixel = result;
				continue;
			}

			const uint32 plain = isPremultiplied ? unpremultiply(pixel) : pixel;
			const double source[5] = { (double)(plain >> 16 & 0xff), (double)(plain >> 8 & 0xff), (double)(plain & 0xff), (double)(plain >> 24), 1 };
			uint32 values[4];
			for (int row = 0; row < 4; row++) {
				double sum = isPremultiplied ? 0.5 : 0;
				for (int i = 0; i < 5; i++)
					sum += matrix[row * 5 + i] * source[i];
				values[row] = (uint32)(isPremultiplied ? (float)CLIP(sum, 0.0, 255.0) : CLIP(sum, 0.0, 255.0));
			}

			if (isPremultiplied) {
				pixel = values[3] << 24;
				for (int i = 0; i < 3; i++)
					pixel |= values[i] * values[3] / 255 << (16 - i * 8);
			} else {
				pixel = scaleAlpha(0xff000000 | values[0] << 16 | values[1] << 8 | values[2], values[3]);
			}
		}
	}
}

void PixelFilter::applyConvolution(FilterImage &image, const Common::Rect &area, const Common::Rect &source) const {
	FilterImage plain = image;
	bool isAverage = kernelWidth == 3 && kernelHeight == 3 && divisor > 1;
	for (double factor : kernel)
		isAverage &= factor >= 0;
	if (isPremultiplied)
		for (uint32 &pixel : plain.pixels)
			pixel = unpremultiply(pixel);

	auto isInside = [&](int x, int y) { return x >= source.left && y >= source.top && x < source.right && y < source.bottom; };
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			double sums[4] = {};
			const int left = x - kernelWidth / 2, top = y - kernelHeight / 2;

			for (int row = 0; row < kernelHeight; row++) {
				for (int column = 0; column < kernelWidth; column++) {
					const double factor = kernel[row * kernelWidth + column];
					if (factor == 0)
						continue;

					uint32 pixel = color;
					if (isClamped || isInside(left + column, top + row))
						pixel = plain.at(CLIP<int>(left + column, source.left, source.right - 1), CLIP<int>(top + row, source.top, source.bottom - 1));
					for (int i = 0; pixel >> 24 && i < 4; i++)
						sums[i] += factor * (pixel >> (i * 8) & 0xff);
				}
			}

			uint32 values[4];
			for (int i = 0; i < 4; i++)	// The filter of Director gives one less
				values[i] = (uint32)CLIP(trunc(sums[i] / (divisor ? divisor : 1) + bias - (isPremultiplied ? 0 : 0.499)), 0.0, 255.0);
			if (keepsAlpha)
				values[3] = (isClamped ? plain.at(CLIP<int>(x, source.left, source.right - 1), CLIP<int>(y, source.top, source.bottom - 1)) : isInside(x, y) ? plain.at(x, y) : color) >> 24;

			// Averages are rounded down inside of the picture
			const bool isCut = isAverage && isInside(left, top) && isInside(left + 2, top + 2);
			uint32 result = values[3] << 24;
			for (int i = 0; i < 3; i++)
				result |= (!isPremultiplied ? values[i] : isCut ? values[i] * values[3] / 255 : multiply255(values[i], values[3])) << (i * 8);
			image.at(x, y) = result;
		}
	}
}

uint32 Displacement::getPixel(const FilterImage &source, const int *own, const int *place, uint32 mapPixel) const {
	const int size[2] = { source.w, source.h };
	int corners[2][2], fraction[2];
	bool isOutside[2][2];
	for (int i = 0; i < 2; i++) {
		const int distance = shifts[i] < 0 ? 0 : (scales[i] * ((int)(mapPixel >> shifts[i] & 0xff) - 128)) >> 8;
		fraction[i] = distance & 0xff;

		for (int j = 0; j < 2; j++) {
			int &corner = corners[i][j];
			corner = j && mode == kIgnore ? corners[i][0] + 1 : place[i] + (distance >> 8) + j;
			isOutside[i][j] = corner < 0 || corner >= size[i];
			if (!isOutside[i][j])
				continue;

			if (mode == kWrap)
				corner = ((corner % size[i]) + size[i]) % size[i];
			else if (mode == kIgnore)
				corner = j ? corners[i][0] : own[i];
			else
				corner = CLIP(corner, 0, size[i] - 1);
		}
	}

	uint32 result = 0;
	for (int shift = 0; shift < 32; shift += 8) {
		uint32 sum = 0;
		for (int i = 0; i < 4; i++) {
			const int weightX = i & 1 ? fraction[0] : 256 - fraction[0], weightY = i >> 1 ? fraction[1] : 256 - fraction[1];
			const bool isColor = mode == kColor && (isOutside[0][i & 1] || isOutside[1][i >> 1]);
			const uint32 color = isColor ? outside : source.at(corners[0][i & 1], corners[1][i >> 1]);
			sum += (weightX * weightY >> 8) * (color >> shift & 0xff);
		}

		result |= (sum >> 8 & 0xff) << shift;
	}

	return result;
}

} // End of namespace Director
