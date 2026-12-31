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

#include "director/flash/movie.h"
#include "director/flash/raster.h"

namespace Director {

namespace Flash {

// How far the edge of a letter reaches outside and inside of its outline, in pixels. Measured in the original:
// for thin, medium and thick fonts, first with dark letters and then with light ones
struct SoftEdge {
	double outside, inside;
};

static SoftEdge getSoftEdge(double height, int weight, bool isLight, const AntiAlias &style) {
	static const byte heights[] = { 8, 10, 11, 12, 13, 14, 16, 18, 20, 24, 27 };
	static const int kHeights = ARRAYSIZE(heights);
	static const int16 edges[2][3][kHeights][2] = {	// By parts of 10000
		{
			{ { -5316, 2535 }, { -4884, 2291 }, { -4644, 2157 }, { -4410, 2031 }, { -4403, 2307 }, { -4488, 2484 }, { -4718, 2713 }, { -4993, 2985 }, { -5224, 3224 }, { -5698, 3689 }, { -6050, 4025 } },
			{ { -4415, 4400 }, { -4353, 4828 }, { -4298, 5144 }, { -4230, 5641 }, { -4229, 5640 }, { -4216, 5637 }, { -4227, 5637 }, { -4270, 5680 }, { -4394, 5790 }, { -4605, 6000 }, { -4745, 6120 } },
			{ { -4220, 5643 }, { -4220, 5643 }, { -4220, 5643 }, { -4220, 5643 }, { -4220, 5643 }, { -4220, 5643 }, { -4220, 5643 }, { -4335, 5734 }, { -4439, 5835 }, { -4622, 6007 }, { -4745, 6120 } }
		},
		{
			{ { -8220, 779 }, { -8240, 533 }, { -8232, 397 }, { -8225, 262 }, { -8221, 514 }, { -8215, 757 }, { -8185, 1237 }, { -8260, 1637 }, { -8351, 2055 }, { -8497, 2877 }, { -8600, 3425 } },
			{ { -6750, 785 }, { -6078, 1920 }, { -5770, 2517 }, { -5480, 3070 }, { -5314, 3404 }, { -5200, 3746 }, { -4993, 4431 }, { -5080, 4827 }, { -5170, 5208 }, { -5366, 6003 }, { -5500, 6525 } },
			{ { -5733, 1779 }, { -4836, 3175 }, { -4386, 3870 }, { -4196, 4310 }, { -4005, 4749 }, { -4060, 4903 }, { -4168, 5210 }, { -4427, 5471 }, { -4686, 5732 }, { -5136, 6185 }, { -5500, 6525 } }
		}
	};

	const auto &row = edges[isLight][CLIP(weight, 0, 2)];
	const double place = CLIP<double>(height, heights[0], heights[kHeights - 1]);
	int next = 1;
	while (next < kHeights - 1 && place > heights[next])
		next++;
	const double part = (place - heights[next - 1]) / (heights[next] - heights[next - 1]);

	// Scripts can set them to no number
	const double sharpness = style.sharpness == style.sharpness ? CLIP<double>(style.sharpness, -400, 400) / 2 : 0;
	const double thickness = style.thickness == style.thickness ? CLIP<double>(style.thickness, -200, 200) : 0;
	SoftEdge edge;
	edge.outside = (row[next - 1][0] + (row[next][0] - row[next - 1][0]) * part + (sharpness - thickness) * height) / 10000;
	edge.inside = (row[next - 1][1] + (row[next][1] - row[next - 1][1]) * part + (-sharpness - thickness) * height) / 10000;

	return edge;
}

struct Point {
	double x, y;
};

static double getSquareDistance(const Point &point, const Point &from, const Point &to) {
	const double wayX = to.x - from.x, wayY = to.y - from.y, square = wayX * wayX + wayY * wayY;
	const double part = square ? CLIP<double>(((point.x - from.x) * wayX + (point.y - from.y) * wayY) / square, 0, 1) : 0;
	const double x = from.x + part * wayX - point.x, y = from.y + part * wayY - point.y;
	return x * x + y * y;
}

bool Raster::addSoftLetter(const Common::SWFShape &letter, int emSize, double height, const Common::Point32 &place, const Transform &toPicture, const AntiAlias &style, int weight, uint32 color) {
	double xx = toPicture.xx / _scale, xy = toPicture.xy / _scale, yx = toPicture.yx / _scale, yy = toPicture.yy / _scale;
	if (xx * yy <= xy * yx || letter.layers.empty())
		return false;

	double x = xx * place.x + xy * place.y, y = yx * place.x + yy * place.y;
	const bool isStraight = !yx || (!xx && !yy);
	if (isStraight) {
		// They stand on parts of a pixel, but what moves the whole text counts by whole pixels
		const int stepsX = style.fit == AntiAlias::kPixelFit ? 8 : 4, stepsY = style.fit == AntiAlias::kPixelFit ? 1 : 4;
		x = floor(x * stepsX + 0.5) / stepsX + floor(toPicture.dx / _scale + 0.25);
		y = floor(y * stepsY + 0.5) / stepsY + floor(toPicture.dy / _scale + 0.25);
		if (!yx)
			xy = 0;		// The original never slants them
	} else {
		x += toPicture.dx / _scale;
		y += toPicture.dy / _scale;
	}

	// The distances are those within the letter, as if both directions had the average of the scales
	const double scaleX = hypot(xx, yx), scaleY = hypot(xy, yy), scale = (scaleX + scaleY) / 2, determinant = xx * yy - xy * yx;
	const bool isLight = (color >> 16 & 0xff) * 299 + (color >> 8 & 0xff) * 587 + (color & 0xff) * 114 > 200000;
	const SoftEdge soft = getSoftEdge(height * scaleY, weight, isLight, style);
	const double reach = MAX(MAX(-soft.outside, soft.inside), 0.0), span = MAX(soft.inside - soft.outside, 1.0 / 256);
	const double pixelReach = MIN(reach * MAX(scaleX, scaleY) / scale, 1000.0) + 1;

	// All lines, from the place of the letter, in pixels and in the space of the distances
	struct Line {
		Point from, to, innerFrom, innerTo;
	};

	Common::Array<Line> lines;
	auto map = [&](double pointX, double pointY, Point &pixel, Point &inner) {
		pointX *= height / emSize;
		pointY *= height / emSize;
		pixel.x = xx * pointX + xy * pointY;
		pixel.y = yx * pointX + yy * pointY;
		inner.x = pointX * scale;
		inner.y = pointY * scale;
	};

	double left = kMaxPlace, top = kMaxPlace, right = -kMaxPlace, bottom = -kMaxPlace;
	for (auto &path : letter.layers[0].paths) {
		Common::Point32 from = path.from;
		for (auto &edge : path.edges) {
			if ((path.fill0 != 0) != (path.fill1 != 0)) {
				const int parts = edge.isCurve ? 8 : 1;
				Line line;
				map(from.x, from.y, line.from, line.innerFrom);

				for (int i = 1; i <= parts; i++) {
					const double b = (double)i / parts, a = 1 - b, control = edge.isCurve ? 2 * a * b : 0, end = edge.isCurve ? b * b : 1;
					map(a * a * from.x + control * edge.control.x + end * edge.to.x, a * a * from.y + control * edge.control.y + end * edge.to.y, line.to, line.innerTo);
					lines.push_back(line);
					left = MIN(left, MIN(line.from.x, line.to.x));
					right = MAX(right, MAX(line.from.x, line.to.x));

					top = MIN(top, MIN(line.from.y, line.to.y));
					bottom = MAX(bottom, MAX(line.from.y, line.to.y));
					line.from = line.to;
					line.innerFrom = line.innerTo;
				}
			}

			from = edge.to;
		}
	}

	if (lines.empty())
		return true;

	// Where the original looks for the pixels. With ClearType it does so three times, a bit apart for red and blue,
	// but Windows XP begins with gray letters, and those fit to all other texts
	const double shiftX = (isStraight ? -0.5 : 0) - x, shiftY = 1 - y;
	const int areaLeft = MAX(limitPlace(floor(left - pixelReach - shiftX), kMaxPlace), 0), areaTop = MAX(limitPlace(floor(top - pixelReach - shiftY), kMaxPlace), 0);
	const int areaRight = MIN(limitPlace(ceil(right + pixelReach - shiftX) + 1, kMaxPlace), getWidth()), areaBottom = MIN(limitPlace(ceil(bottom + pixelReach - shiftY) + 1, kMaxPlace), getHeight());
	if (areaLeft >= areaRight || areaTop >= areaBottom)
		return true;

	const Common::Rect32 area(areaLeft, areaTop, areaRight, areaBottom);
	const int width = area.width();
	Common::Array<float> distances;
	Common::Array<int16> turns;
	distances.resize(width * area.height());
	turns.resize(width * area.height());
	for (float &distance : distances)
		distance = (float)(reach * reach + 1);

	const double inverseScale = scale / determinant;
	for (const Line &line : lines) {
		const int firstRow = MAX<int>((int)floor(MIN(line.from.y, line.to.y) - pixelReach - shiftY), area.top), endRow = MIN<int>((int)ceil(MAX(line.from.y, line.to.y) + pixelReach - shiftY) + 1, area.bottom);
		const int first = MAX<int>((int)floor(MIN(line.from.x, line.to.x) - pixelReach - shiftX), area.left), end = MIN<int>((int)ceil(MAX(line.from.x, line.to.x) + pixelReach - shiftX) + 1, area.right);
		for (int row = firstRow; row < endRow; row++) {
			const int start = (row - area.top) * width;
			const double pointY = row + shiftY;
			for (int column = first - area.left; column < end - area.left; column++) {
				const double pointX = area.left + column + shiftX;
				const Point inner = { (yy * pointX - xy * pointY) * inverseScale, (xx * pointY - yx * pointX) * inverseScale };
				distances[start + column] = MIN(distances[start + column], (float)getSquareDistance(inner, line.innerFrom, line.innerTo));
			}

			if ((line.from.y <= pointY) != (line.to.y <= pointY)) {
				const double crossing = line.from.x + (pointY - line.from.y) * (line.to.x - line.from.x) / (line.to.y - line.from.y);
				const int column = MAX<int>((int)floor(crossing - shiftX) + 1 - area.left, 0);
				if (column < width)
					turns[start + column] += line.from.y < line.to.y ? 1 : -1;
			}
		}
	}

	Common::SharedPtr<Bitmap> cover(new Bitmap());
	cover->width = area.width();
	cover->height = area.height();
	cover->pixels.resize(cover->width * cover->height);

	for (int row = 0; row < area.height(); row++) {
		int turn = 0;
		for (int column = 0; column < width; column++) {
			turn += turns[row * width + column];
			const double distance = sqrt(distances[row * width + column]);
			cover->pixels[row * width + column] = CLIP<int>((int)(((turn ? distance : -distance) - soft.outside) / span * 255), 0, 254);
		}
	}

	addCover(cover, Common::Point32(area.left, area.top), color);

	return true;
}

} // End of namespace Flash

} // End of namespace Director
