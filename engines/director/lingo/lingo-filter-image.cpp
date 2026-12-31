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

#include "director/director.h"
#include "director/lingo/lingo-filter.h"
#include "director/lingo/lingo-matrix.h"

namespace Director {

// The filters of Director work on bitmaps with the last line first. Everything here
// counts the lines from there.

// Multiplies with a step, whose missing last row is 0, 0, 0, 0, 1
static void multiplyColorMatrix(double *matrix, const double *step) {
	double result[20];
	for (int row = 0; row < 4; row++) {
		for (int column = 0; column < 5; column++) {
			double sum = column == 4 ? matrix[row * 5 + 4] : 0;
			for (int i = 0; i < 4; i++)
				sum += matrix[row * 5 + i] * step[i * 5 + column];
			result[row * 5 + column] = sum;
		}
	}

	memcpy(matrix, result, sizeof(result));
}

void FilterObject::updateColorMatrix() {
	// By the contrast
	static const float contrasts[] = {
		0, 0.01f, 0.02f, 0.04f, 0.05f, 0.06f, 0.07f, 0.08f, 0.1f, 0.11f, 0.12f, 0.14f, 0.15f, 0.16f, 0.17f, 0.18f, 0.2f, 0.21f, 0.22f, 0.24f,
		0.25f, 0.27f, 0.28f, 0.3f, 0.32f, 0.34f, 0.36f, 0.38f, 0.4f, 0.42f, 0.44f, 0.46f, 0.48f, 0.5f, 0.53f, 0.56f, 0.59f, 0.62f, 0.65f, 0.68f,
		0.71f, 0.74f, 0.77f, 0.8f, 0.83f, 0.86f, 0.89f, 0.92f, 0.95f, 0.98f, 1, 1.06f, 1.12f, 1.18f, 1.24f, 1.3f, 1.36f, 1.42f, 1.48f, 1.54f,
		1.6f, 1.66f, 1.72f, 1.78f, 1.84f, 1.9f, 1.96f, 2, 2.12f, 2.25f, 2.37f, 2.5f, 2.62f, 2.75f, 2.87f, 3, 3.2f, 3.4f, 3.6f, 3.8f,
		4, 4.3f, 4.7f, 4.9f, 5, 5.5f, 6, 6.5f, 6.8f, 7, 7.3f, 7.5f, 7.8f, 8, 8.4f, 8.7f, 9, 9.4f, 9.6f, 9.8f, 10
	};

	for (int i = 0; i < ARRAYSIZE(_colorMatrix); i++)
		_colorMatrix[i] = i % 6 == 0;
	if (_type != kFilterAdjustColor)
		return;

	if (const int hue = getInt("hue")) {
		const double c = cos(hue * M_PI / 180), s = sin(hue * M_PI / 180);
		const double step[20] = {
			0.787 * c - 0.213 * s + 0.213, 0.715 - 0.715 * (s + c), 0.928 * s - 0.072 * c + 0.072, 0, 0,
			0.143 * s - 0.213 * c + 0.213, 0.285 * c + 0.14 * s + 0.715, -0.072 * c - 0.283 * s + 0.072, 0, 0,
			-0.213 * c - 0.787 * s + 0.213, 0.715 * (s + 1) - 0.715 * c, 0.928 * c + 0.072 * (s + 1), 0, 0,
			0, 0, 0, 1, 0
		};

		multiplyColorMatrix(_colorMatrix, step);
	}

	if (const int contrast = getInt("contrast")) {
		const double value = contrast < 0 ? contrast * 1.27 + 127 : (contrasts[contrast] + 1) * 127;
		const double factor = value / 127, offset = (127 - value) * 0.5;
		const double step[20] = {
			factor, 0, 0, 0, offset,
			0, factor, 0, 0, offset,
			0, 0, factor, 0, offset,
			0, 0, 0, 1, 0
		};

		multiplyColorMatrix(_colorMatrix, step);
	}

	if (const int brightness = getInt("brightness")) {
		const double step[20] = {
			1, 0, 0, 0, (double)brightness,
			0, 1, 0, 0, (double)brightness,
			0, 0, 1, 0, (double)brightness,
			0, 0, 0, 1, 0
		};

		multiplyColorMatrix(_colorMatrix, step);
	}

	if (const int saturation = getInt("saturation")) {
		const double factor = 1 + saturation * (saturation > 0 ? 0.03 : 0.01);
		const double r = (1 - factor) * 0.3086, g = (1 - factor) * 0.6094, b = (1 - factor) * 0.082;
		const double step[20] = {
			r + factor, g, b, 0, 0,
			r, g + factor, b, 0, 0,
			r, g, b + factor, 0, 0,
			0, 0, 0, 1, 0
		};

		multiplyColorMatrix(_colorMatrix, step);
	}
}

// The part of the matrix which has values, with the same size on both sides of the center.
// The sizes are mixed up as in Director, which only matters if the matrix is not a square,
// and one with an even size also gets the values of the next line.
static Common::Array<double> getKernel(const MatrixObject &matrix, int &width, int &height) {
	const int w = matrix._rows, h = matrix._columns;
	int sideX = 0, sideY = 0;
	auto value = [&](int index) { return index < w * h ? matrix.at(index / h, index % h) : 0; };
	for (int i = 0; i < w * h; i++) {
		if (value(i) != 0) {
			sideX = MAX(sideX, ABS(i % w - w / 2));
			sideY = MAX(sideY, ABS(i / w - h / 2));
		}
	}

	width = 2 * sideX + 1;
	height = 2 * sideY + 1;
	Common::Array<double> kernel(width * height, 0.0);
	for (int y = 0; y < height; y++)
		for (int x = 0; x < width; x++)
			kernel[y * width + x] = value(w / 2 - sideX + x + h * (h / 2 - sideY + y));

	return kernel;
}

static uint32 setAlpha(uint32 color, uint32 alpha) {
	return alpha ? (color & 0xffffff) | alpha << 24 : 0;
}

PixelFilter FilterObject::getPixelFilter() const {
	PixelFilter filter;
	switch (_type) {
	case kFilterBlur:
		filter.type = PixelFilter::kBlur;
		break;

	case kFilterDropShadow:
	case kFilterGlow:
	case kFilterGradientGlow:
		filter.type = PixelFilter::kShadow;
		break;

	case kFilterBevel:
	case kFilterGradientBevel:
		filter.type = PixelFilter::kBevel;
		break;

	case kFilterAdjustColor:
		filter.type = PixelFilter::kColorMatrix;
		memcpy(filter.matrix, _colorMatrix, sizeof(_colorMatrix));
		return filter;

	case kFilterConvolution:
		filter.type = PixelFilter::kConvolution;
		filter.kernel = getKernel(*LingoMatrix::toMatrix(get("matrix")), filter.kernelWidth, filter.kernelHeight);
		filter.divisor = getFloat("divisor");
		filter.bias = getFloat("bias");
		filter.isClamped = getInt("clamp") != 0;
		filter.keepsAlpha = getInt("preserveAlpha") != 0;
		filter.color = (getColor("color") & 0xffffff) | (uint32)getInt("alpha") << 24;
		return filter;

	default:
		return filter;
	}

	filter.blurX = getInt("blurX");
	filter.blurY = getInt("blurY");
	filter.quality = getInt("quality");
	if (_type == kFilterBlur)
		return filter;

	filter.strength = getFloat("strength");
	filter.place = getInt("inner");
	filter.isKnockout = getInt("knockout") != 0;
	filter.isHidden = _type == kFilterDropShadow && getInt("hideObject");

	if (_type == kFilterBevel) {
		filter.color = setAlpha(getColor("highlightColor"), getInt("highlightAlpha"));
		filter.shadowColor = setAlpha(getColor("shadowColor"), getInt("shadowAlpha"));
	} else if (_type == kFilterGradientBevel || _type == kFilterGradientGlow) {
		for (auto &it : get("colorList").u.farr->arr) {
			if (const ColorRatioObject *stop = it.type == OBJECT ? dynamic_cast<const ColorRatioObject *>(it.u.obj) : nullptr) {
				PixelFilter::Stop color = { stop->_rgb | (uint32)stop->_alpha << 24, stop->_ratio };
				filter.stops.push_back(color);
			}
		}
	} else {
		filter.color = getColor("color");
	}

	if (findProp("angle")) {
		// A right angle can give a little less than 0, which counts as one step in Director 11.5
		const double angle = getInt("angle") * M_PI / 180 + M_PI / 2;
		const double tolerance = g_director->getVersion() < 1150 ? 1e-6 : 0;
		filter.shiftX = (int)floor(getInt("distance") * sin(angle) * 256 + tolerance);
		filter.shiftY = (int)floor(getInt("distance") * -cos(angle) * 256 + tolerance);
	}

	return filter;
}

static Common::Rect flip(const Common::Rect &rect, int height) {
	return Common::Rect(rect.left, height - rect.bottom, rect.right, height - rect.top);
}

Common::Rect FilterObject::growRect(const Common::Rect &rect) const {
	return flip(getPixelFilter().growRect(flip(rect, 0)), 0);
}

void FilterObject::apply(FilterImage &image, const Common::Rect &rect) const {
	Common::Rect area = growRect(rect);
	area.clip(image.w, image.h);
	if (area.isEmpty())
		return;

	area = flip(area, image.h);
	if (_type == kFilterDisplacement)
		applyDisplacement(image, area);
	else
		getPixelFilter().apply(image, area, Common::Rect(image.w, image.h));
}

// Takes each pixel from a place which depends on the color of the map there
void FilterObject::applyDisplacement(FilterImage &image, const Common::Rect &area) const {
	const Datum &map = get("map");
	const ImageObject mapImage(map.isCastRef() ? *map.u.cast : CastMemberID());
	const Graphics::Surface &surface = mapImage.getSurface();
	if (!surface.getPixels())
		return;

	const int mapX = getInt("mapX"), mapY = getInt("mapY"), mode = getInt("mode");
	const uint32 outside = (getColor("color") & 0xffffff) | (uint32)getInt("alpha") << 24;
	int shifts[2], scales[2];
	for (int i = 0; i < 2; i++) {
		static const char *const names[] = { "none", "blue", "green", "red", "alpha" };
		const Common::String component = get(i ? "componentY" : "componentX").asString();
		shifts[i] = -1;

		for (int j = 1; j < ARRAYSIZE(names); j++)
			if (component.equalsIgnoreCase(names[j]))
				shifts[i] = (j - 1) * 8;

		scales[i] = (int)CLIP(getFloat(i ? "scaleY" : "scaleX") * 256, -8388608.0, 8388608.0);
	}

	// Here the lines count from the first one, but the ones of the area do not. The place of
	// the area is also added to the one of the source.
	const FilterImage source = image;
	const int size[2] = { source.w, source.h };
	auto pixel = [&](int x, int y) { return source.at(x, source.h - 1 - y); };

	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			const int64 fromX = (int64)x - mapX, fromY = (int64)y - mapY;
			if (fromX < 0 || fromY < 0 || fromX >= surface.w || fromY >= surface.h)
				continue;

			uint32 mapPixel = mapImage.getColorAt(fromX, fromY);
			if (!(mapPixel >> 24))
				mapPixel = 0;

			const int place[2] = { x + area.left, y + area.top }, own[2] = { x, y };
			int corners[2][2], fraction[2];
			bool isOutside[2][2];
			for (int i = 0; i < 2; i++) {
				const int distance = shifts[i] < 0 ? 0 : (scales[i] * ((int)(mapPixel >> shifts[i] & 0xff) - 128)) >> 8;
				fraction[i] = distance & 0xff;

				for (int j = 0; j < 2; j++) {
					int &corner = corners[i][j];
					corner = j && mode == 2 ? corners[i][0] + 1 : place[i] + (distance >> 8) + j;
					isOutside[i][j] = corner < 0 || corner >= size[i];
					if (!isOutside[i][j])
						continue;

					if (mode == 0)
						corner = ((corner % size[i]) + size[i]) % size[i];
					else if (mode == 2)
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
					const bool isColor = mode == 3 && (isOutside[0][i & 1] || isOutside[1][i >> 1]);
					const uint32 color = isColor ? outside : pixel(corners[0][i & 1], corners[1][i >> 1]);
					sum += (weightX * weightY >> 8) * (color >> shift & 0xff);
				}

				result |= (sum >> 8 & 0xff) << shift;
			}

			image.at(x, image.h - 1 - y) = result;
		}
	}
}

// Only 32-bit images are changed
void ImageObject::applyFilter(const FilterObject &filter, const Common::Rect &rect) {
	if (_depth != 32)
		return;

	FilterImage image(_surface->w, _surface->h);
	for (int y = 0; y < image.h; y++)
		for (int x = 0; x < image.w; x++)
			image.at(x, image.h - 1 - y) = getColorAt(x, y);

	filter.apply(image, rect);
	for (int y = 0; y < image.h; y++)
		for (int x = 0; x < image.w; x++)
			storePixel(x, y, image.at(x, image.h - 1 - y));

	setModified();
}

} // End of namespace Director
