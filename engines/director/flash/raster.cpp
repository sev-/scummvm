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

#include "common/algorithm.h"
#include "graphics/surface.h"

#include "director/flash/raster.h"

namespace Director {

namespace Flash {

static double addRounded(double a, double b, bool isLate) {
	return isLate ? Transform::roundTo(a + b, 1) : Transform::roundTo(a, 1) + Transform::roundTo(b, 1);
}

void Transform::concat(Transform next) {
	next.xx = roundTo(next.xx);
	next.xy = roundTo(next.xy);
	next.yx = roundTo(next.yx);
	next.yy = roundTo(next.yy);

	const Transform old = *this;
	xx = roundTo(old.xx * next.xx) + roundTo(old.yx * next.xy);
	xy = roundTo(old.xy * next.xx) + roundTo(old.yy * next.xy);
	yx = roundTo(old.xx * next.yx) + roundTo(old.yx * next.yy);
	yy = roundTo(old.xy * next.yx) + roundTo(old.yy * next.yy);

	isFlash8 |= next.isFlash8;
	dx = addRounded(old.dx * next.xx, old.dy * next.xy, isFlash8) + next.dx;
	dy = addRounded(old.dx * next.yx, old.dy * next.yy, isFlash8) + next.dy;
}

Common::Point32 Transform::apply(const Common::Point32 &point, int limit, int unit) const {
	const double x = (double)point.x / unit, y = (double)point.y / unit;
	return Common::Point32(limitPlace(addRounded(xx * x, xy * y, isFlash8) + dx, limit), limitPlace(addRounded(yx * x, yy * y, isFlash8) + dy, limit));
}

int Transform::getThickness(int width) const {
	const double x = (xx + xy) * width, y = (yx + yy) * width, thickness = hypot(x, y) * M_SQRT1_2;
	// More than the largest picture has, NaN also becomes this
	return !width ? 0 : thickness < kMaxPlace ? MAX((int)round(thickness), 1) : kMaxPlace;
}

Transform Transform::getInverse() const {
	const double size = xx * yy - xy * yx;
	if (!size)
		return Transform();
	Transform result(roundTo(yy / size), roundTo(-yx / size), roundTo(-xy / size), roundTo(xx / size));
	result.dx = -roundTo(result.xx * dx, 1) - roundTo(result.xy * dy, 1);
	result.dy = -roundTo(result.yx * dx, 1) - roundTo(result.yy * dy, 1);
	return result;
}

bool ColorTransform::isIdentity() const {
	for (int i = 0; i < 4; i++)
		if (factors[i] != 256 || sums[i])
			return false;
	return true;
}

void ColorTransform::concat(const ColorTransform &inner) {
	for (int i = 0; i < 4; i++) {
		sums[i] += factors[i] * inner.sums[i] >> 8;
		factors[i] = factors[i] * inner.factors[i] >> 8;
	}
}

uint32 ColorTransform::apply(uint32 color) const {
	uint32 result = 0;
	for (int i = 0; i < 4; i++)
		result = result << 8 | CLIP(((int)(color >> (24 - i * 8) & 0xff) * factors[i] >> 8) + sums[i], 0, 255);
	return result;
}

uint32 premultiply(uint32 color) {
	const uint32 alpha = color >> 24;
	if (alpha == 255)
		return color;
	return alpha << 24 | (((color & 0xff00ff) * (alpha + 1) >> 8) & 0xff00ff) | (((color & 0xff00) * (alpha + 1) >> 8) & 0xff00);
}

uint32 blend(uint32 color, uint32 background) {
	const uint32 part = 256 - (color >> 24);
	return color + (((background & 0xff00ff) * part >> 8) & 0xff00ff) + (((background >> 8 & 0xff00ff) * part) & 0xff00ff00);
}

uint32 transformColor(uint32 color, const ColorTransform &colors) {
	const uint32 alpha = color >> 24;
	if (colors.isIdentity() || !alpha)
		return color;

	const uint32 factor = 256 * 255 / alpha;
	uint32 plain = alpha;
	for (int shift = 16; shift >= 0; shift -= 8)
		plain = plain << 8 | MIN<uint32>((color >> shift & 0xff) * factor >> 8, 255);
	return premultiply(colors.apply(plain));
}

static uint32 transformLayer(uint32 color, const ColorTransform &colors) {
	const uint32 alpha = color >> 24;
	uint32 plain = alpha;
	for (int shift = 16; shift >= 0; shift -= 8)
		plain = plain << 8 | (alpha ? MIN<uint32>((color >> shift & 0xff) * 255 / alpha, 255) : 0);
	return alpha ? premultiply(colors.apply(plain)) : 0;
}

// All colors are premultiplied, so a and b are 255 at most
static int blendChannel(int mode, int color, int alpha, int background, int backAlpha) {
	const int rest = color * (255 - backAlpha) + background * (255 - alpha);
	switch (mode) {
	case kBlendMultiply:
		return (color * background + rest) / 255;
	case kBlendScreen:
		return color + background - color * background / 255;
	case kBlendLighten:
		return (MAX(color * backAlpha, background * alpha) + rest) / 255;
	case kBlendDarken:
		return (MIN(color * backAlpha, background * alpha) + rest) / 255;
	case kBlendDifference:
		return color + background - 2 * (MIN(color * backAlpha, background * alpha) / 255);
	case kBlendAdd:
		return color + background;
	case kBlendSubtract:
		return background - color;
	case kBlendInvert:
		return alpha + background - 2 * (alpha * background / 255);
	case kBlendAlpha:
		return background * alpha / 255;
	case kBlendErase:
		return background * (255 - alpha) / 255;
	case kBlendOverlay:
	case kBlendHardLight:
		if (mode == kBlendOverlay ? background <= backAlpha / 2 : color <= alpha / 2)
			return (2 * color * background + rest) / 255;

		return (alpha * backAlpha - 2 * (backAlpha - background) * (alpha - color) + rest - 1) / 255;
	default:
		return color;
	}
}

// Where a layer is empty it gets the colors, the stage does not
static uint32 blend(uint32 color, uint32 background, int mode, bool isLayer) {
	if (mode <= kBlendLayer || mode > kBlendHardLight)
		return blend(color, background);

	const int alpha = color >> 24, backAlpha = background >> 24;
	if (isLayer && !backAlpha && mode != kBlendAlpha && mode != kBlendErase)
		return color;

	int resultAlpha = (255 * (alpha + backAlpha) - alpha * backAlpha) / 255;
	if (mode == kBlendAdd || mode == kBlendSubtract)
		resultAlpha = MIN(alpha + backAlpha, 255);
	else if (mode == kBlendAlpha || mode == kBlendErase)
		resultAlpha = blendChannel(mode, alpha, alpha, backAlpha, backAlpha);

	uint32 result = resultAlpha;
	for (int shift = 16; shift >= 0; shift -= 8)
		result = result << 8 | CLIP(blendChannel(mode, color >> shift & 0xff, alpha, background >> shift & 0xff, backAlpha), 0, 255);

	return result;
}

int fastDistance(const Common::Point32 &a, const Common::Point32 &b) {
	const int dx = ABS(a.x - b.x), dy = ABS(a.y - b.y);
	return dx + dy - (MIN(dx, dy) >> 1);
}

void divide(const ShapeSegment &segment, ShapeSegment &first, ShapeSegment &second) {
	const Common::Point32 a = average(segment.from, segment.control), b = average(segment.control, segment.to);
	first = makeSegment(segment.from, a, average(a, b), segment.isLine);
	second = makeSegment(first.to, b, segment.to, segment.isLine);
}

static Common::Point32 getBetween(const Common::Point32 &from, const Common::Point32 &to, int part) {
	return Common::Point32(from.x + multiplyFixed(to.x - from.x, part), from.y + multiplyFixed(to.y - from.y, part));
}

// Where part is one of 65536
static void divide(const ShapeSegment &segment, int part, ShapeSegment &first, ShapeSegment &second) {
	const Common::Point32 a = getBetween(segment.from, segment.control, part), b = getBetween(segment.control, segment.to, part);
	first = makeSegment(segment.from, a, getBetween(a, b, part), segment.isLine);
	second = makeSegment(first.to, b, segment.to, segment.isLine);
}

void Raster::addEdge(const ShapeSegment &source, Edge edge, int depth) {
	ShapeSegment segment = source;
	const bool isUp = segment.from.y > segment.to.y;
	if (isUp)
		SWAP(segment.from, segment.to);
	const Common::Point32 &from = segment.from, &to = segment.to;
	Common::Point32 &control = segment.control;

	if (!segment.isLine && depth < 16) {
		ShapeSegment first, second;
		bool isSplit = false;
		if (control.y < from.y && from.y - control.y < 3) {
			control.y = from.y;
		} else if (control.y > to.y && control.y - to.y < 3) {
			control.y = to.y;
		} else if (control.y < from.y || control.y > to.y) {
			divide(source, divideFixed(source.from.y - source.control.y, source.from.y - 2 * source.control.y + source.to.y), first, second);
			isSplit = true;
		} else if (to.y - from.y > 256) {
			divide(source, first, second);
			isSplit = true;
		}

		if (isSplit) {
			addEdge(first, edge, depth + 1);
			addEdge(second, edge, depth + 1);
			return;
		}
	}

	// Curves which are nearly straight become lines
	if (!segment.isLine && fastDistance(average(from, to), control) <= 1)
		segment.isLine = true;

	const int rows = _edges.size();
	const int top = MAX<int>(from.y, 0), bottom = MIN<int>(to.y, rows);
	if (from.y >= to.y || top >= bottom)
		return;

	if (isUp)
		edge.direction = -edge.direction;

	if (segment.isLine) {
		const int slope = (int)((int64)(to.x - from.x) * 65536 / (to.y - from.y));
		for (int y = top; y < bottom; y++) {
			edge.x = from.x + (int)(((int64)slope * (y - from.y) + 0x8000) >> 16);
			_edges[y].push_back(edge);
		}

		return;
	}

	// The curve is walked in steps of half a row. The original changes the direction after each step,
	// so all curves are a bit too round. Positions have 16 bits of fraction, steps 24.
	int steps = (to.y - from.y) * 2;
	const int step = (1 << 24) / steps;
	const int64 square = ((int64)step * step + (1 << 23)) >> 24;
	int64 stepX = 2LL * (control.x - from.x) * step, stepY = 2LL * (control.y - from.y) * step;
	const int64 changeX = 2LL * (from.x - 2 * control.x + to.x) * square, changeY = 2LL * (from.y - 2 * control.y + to.y) * square;
	int64 x = (int64)from.x << 16, y = (int64)from.y << 16;
	for (int row = from.y; row < bottom; row++) {
		const int64 previousX = x, previousY = y, rowY = (int64)row << 16;

		while (y < rowY && steps-- >= 0) {
			y += stepY >> 8;
			stepY += changeY;
			x += stepX >> 8;
			stepX += changeX;
		}

		if (row < top)
			continue;

		int64 exactX = x;
		if (_scale == 1 && y != previousY)
			exactX += (rowY - y) * (x - previousX) / (y - previousY);
		edge.x = (int)((exactX + 0x8000) >> 16);
		_edges[row].push_back(edge);
	}
}

// Degrees with 16 bits of fraction
static int getAngle(const Common::Point32 &point, const Common::Point32 &center) {
	return (int)round(atan2((double)point.y - center.y, (double)point.x - center.x) * 180 / M_PI * 65536);
}

static Common::Point32 getPolar(const Common::Point32 &center, int length, int angle) {
	const double turn = angle / 65536.0 * M_PI / 180;
	return Common::Point32(center.x + multiplyFixed(length, (int)round(cos(turn) * 65536)), center.y + multiplyFixed(length, (int)round(sin(turn) * 65536)));
}

void Raster::addJoin(const Common::Point32 &from, const Common::Point32 &to, const Common::Point32 &center) {
	const int kDegree = 1 << 16;
	if (_thickness > 3 && fastDistance(from, to) > 4) {
		int angle = getAngle(from, center), delta = angle - getAngle(to, center);
		if (delta < 0)
			delta += 360 * kDegree;

		if (delta > kDegree && delta <= 180 * kDegree) {
			const int count = MAX((delta + 44 * kDegree) / (45 * kDegree), 1), step = -delta / count;
			const int length = divideFixed(_thickness / 2, (int)round(cos(step / 131072.0 * M_PI / 180) * 65536));
			angle += step >> 1;

			Common::Point32 anchor = from, control = getPolar(center, length, angle);
			for (int i = 0; i < count; i++) {
				angle += step;
				const Common::Point32 following = getPolar(center, length, angle), next = i == count - 1 ? to : average(control, following);
				addEdge(makeSegment(anchor, control, next), _lineEdge);
				anchor = next;
				control = following;
			}

			return;
		}
	}

	addLine(from, to);
}

// Where two sides of a line meet, with one end of each. Only the outer sides have a gap to fill
void Raster::addCorner(const ShapeSegment &first, bool isFirstEnd, const ShapeSegment &second, bool isSecondEnd, const Common::Point32 &center) {
	const Common::Point32 &from = isFirstEnd ? first.to : first.from, &to = isSecondEnd ? second.to : second.from;
	if (!_join) {
		addJoin(from, to, center);
		return;
	}

	const double x1 = from.x - center.x, y1 = from.y - center.y, x2 = to.x - center.x, y2 = to.y - center.y;
	const Common::Point32 far1 = isFirstEnd ? first.from : first.to, far2 = isSecondEnd ? second.from : second.to;
	const Common::Point32 way1 = from - (first.isLine || first.control == from ? far1 : first.control), way2 = to - (second.isLine || second.control == to ? far2 : second.control);
	const double turn = (double)way1.x * way2.y - (double)way1.y * way2.x;
	if (_join != 2 || !turn || x1 * y2 - y1 * x2 >= 0) {
		addLine(from, to);
		return;
	}

	// A tip which is longer than its limit is cut
	const double part = ((double)(to.x - from.x) * way2.y - (double)(to.y - from.y) * way2.x) / turn;
	const double tipX = from.x + way1.x * part, tipY = from.y + way1.y * part, length = hypot(tipX - center.x, tipY - center.y);
	auto cut = [&](const Common::Point32 &point) {
		const double height = length ? ((point.x - center.x) * (tipX - center.x) + (point.y - center.y) * (tipY - center.y)) / length : 0;
		const double rest = length > height ? CLIP((_miterLimit * _thickness / 2 - height) / (length - height), 0.0, 1.0) : 0;
		return Common::Point32((int)round(point.x + (tipX - point.x) * rest), (int)round(point.y + (tipY - point.y) * rest));
	};

	const Common::Point32 cut1 = cut(from), cut2 = cut(to);
	addLine(from, cut1);
	addLine(cut1, cut2);
	addLine(cut2, to);
}

// 0 is a round one, 1 none and 2 half a square
void Raster::addCap(const Common::Point32 &from, const Common::Point32 &to, const Common::Point32 &center, int cap) {
	if (!cap) {
		addJoin(from, to, center);
		return;
	}

	const Common::Point32 offset = cap == 2 ? Common::Point32((from.y - to.y) / 2, (to.x - from.x) / 2) : Common::Point32();
	addLine(from, from + offset);
	addLine(from + offset, to + offset);
	addLine(to + offset, to);
}

void Raster::addSides(const Common::Point32 &center, const Common::Point32 &nextCenter, const ShapeSegment &left, const ShapeSegment &right) {
	addEdge(makeSegment(left.to, left.control, left.from, left.isLine), _lineEdge);
	addEdge(right, _lineEdge);

	if (!_isStarted) {
		_isStarted = true;
		_start = center;
		_startLeft = left;
		_startRight = right;
	} else {
		addCorner(left, false, _lastLeft, true, _last);
		addCorner(_lastRight, true, right, false, _last);
	}

	_last = nextCenter;
	_lastLeft = left;
	_lastRight = right;
}

static int getLength(const Common::Point32 &vector) {
	return (int)round(hypot(vector.x, vector.y));
}

// To the left of a line, with the given length
static Common::Point32 getNormal(const Common::Point32 &from, const Common::Point32 &to, int length, bool isFlash8) {
	const Common::Point32 normal(to.y - from.y, from.x - to.x);
	const int factor = isFlash8 ? (int)round(length * 65536.0 / MAX(hypot(normal.x, normal.y), 1.0)) : divideFixed(length, getLength(normal));
	return Common::Point32(multiplyFixed(normal.x, factor), multiplyFixed(normal.y, factor));
}

// The curve beside another one, between new ends
static ShapeSegment moveCurve(const ShapeSegment &source, const Common::Point32 &from, const Common::Point32 &to) {
	if (source.isLine)
		return makeSegment(from, from, to, true);
	const Common::Point32 v1 = source.control - source.from, v2 = source.control - source.to;
	const int size = getLength(source.to - source.from), ratio = size ? divideFixed(getLength(to - from), size) : 1 << 16;
	const bool isFirst = fastDistance(v1, Common::Point32()) > fastDistance(v2, Common::Point32());
	const Common::Point32 &offset = isFirst ? v1 : v2;
	return makeSegment(from, (isFirst ? from : to) + Common::Point32(multiplyFixed(offset.x, ratio), multiplyFixed(offset.y, ratio)), to);
}

void Raster::strokeThick(const ShapeSegment &segment, int depth) {
	const int bend = fastDistance(segment.control, average(segment.from, segment.to));
	if (!segment.isLine && depth < 5 && bend > 6 && 2 * bend > fastDistance(segment.from, segment.to)) {
		ShapeSegment first, second;
		divide(segment, first, second);
		strokeThick(first, depth + 1);
		strokeThick(second, depth + 1);
		return;
	}

	const Common::Point32 &from = segment.from, &to = segment.to;
	const Common::Point32 control1 = segment.control == from ? to : segment.control;
	const Common::Point32 control2 = segment.control == to ? from : segment.control;
	const Common::Point32 normal1 = getNormal(from, control1, _thickness / 2, _isFlash8);
	const Common::Point32 normal2 = segment.isLine ? normal1 : getNormal(control2, to, _thickness / 2, _isFlash8);
	addSides(from, to, moveCurve(segment, from + normal1, to + normal2), moveCurve(segment, from - normal1, to - normal2));
}

static int getSign(int value) {
	return value > 0 ? 1 : (value < 0 ? -1 : 0);
}

// Up to 3 points wide. They are moved along the rows or columns only
void Raster::strokeThin(const ShapeSegment &segment, int depth) {
	const Common::Point32 &from = segment.from, &control = segment.control, &to = segment.to;
	if (!segment.isLine && depth < 16 && fastDistance(control, average(from, to)) > 2) {
		const Common::Point32 a = control - from, b = to - control;
		if ((ABS(a.y) > ABS(a.x)) != (ABS(b.y) > ABS(b.x)) || getSign(a.x) * getSign(b.x) < 0 || getSign(a.y) * getSign(b.y) < 0) {
			ShapeSegment first, second;
			divide(segment, first, second);
			strokeThin(first, depth + 1);
			strokeThin(second, depth + 1);
			return;
		}
	}

	const bool isSteep = ABS(to.y - from.y) > ABS(to.x - from.x);
	const int sign = isSteep ? getSign(to.y - from.y) : getSign(from.x - to.x);
	int left = sign, right = -sign * (_thickness == 3 ? 2 : 1);
	if (_thickness == 1) {
		left = MAX(sign, 0);
		right = MAX(-sign, 0);
	}

	ShapeSegment sides[2] = { segment, segment };
	for (int i = 0; i < 2; i++) {
		const int distance = i ? right : left;
		const Common::Point32 offset(isSteep ? distance : 0, isSteep ? 0 : distance);
		sides[i].from += offset;
		sides[i].control += offset;
		sides[i].to += offset;
	}

	addSides(from, to, sides[0], sides[1]);
}

void Raster::addStroke(const ShapeCurve &curve, int width, uint paint, const Common::SWFLineStyle &style) {
	_join = style.join;
	_miterLimit = style.miterLimit;
	_lineEdge.paints[0] = paint;

	const bool isHinted = style.flags & Common::SWFLineStyle::kPixelHinting;
	_thickness = MAX(isHinted ? (width + _scale / 4) / _scale * _scale : width, _scale);
	_isStarted = false;

	for (auto &it : curve) {
		if (it.from == it.to && (it.isLine || it.control == it.from))
			continue;

		if (_thickness <= 3) {
			strokeThin(it);
			continue;
		}

		ShapeSegment segment = it;
		if (isHinted) {
			// Everything lies on whole pixels
			const int offset = _thickness / _scale % 2 ? 0 : _scale / 2, middle = _scale / 2 - offset;
			auto snap = [&](const Common::Point32 &point) {
				return Common::Point32(((point.x + offset) & ~(_scale - 1)) + middle, ((point.y + offset) & ~(_scale - 1)) + middle);
			};

			segment = makeSegment(snap(it.from), snap(it.control), snap(it.to), it.isLine);
		} else if (_scale == 4 && it.isLine && (_thickness == 4 || _thickness == 8 || _thickness == 12)) {
			// Horizontal and vertical lines lie on whole pixels
			const int offset = _thickness == 8 ? 2 : 0, middle = _thickness == 8 ? 0 : 2;
			if (it.from.x == it.to.x && ABS(it.from.y - it.to.y) > 12)
				segment.from.x = segment.to.x = ((it.from.x + offset) & ~3) + middle;
			else if (it.from.y == it.to.y && ABS(it.from.x - it.to.x) > 12)
				segment.from.y = segment.to.y = ((it.from.y + offset) & ~3) + middle;
		}

		strokeThick(segment);
	}

	if (_isStarted && _start == _last && !(style.flags & Common::SWFLineStyle::kNoClose)) {
		addCorner(_startLeft, false, _lastLeft, true, _start);
		addCorner(_lastRight, true, _startRight, false, _last);
	} else if (_isStarted) {
		addCap(_startLeft.from, _startRight.from, _start, style.startCap);
		addCap(_lastRight.to, _lastLeft.to, _last, style.endCap);
	}
}

uint Raster::addPaint(const Paint &paint) {
	_paints.push_back(paint);
	_paints.back().mask = _mask;
	_paints.back().group = _group;
	return _paints.size() - 1;
}

uint Raster::addColor(uint32 color) {
	Paint paint;
	paint.color = premultiply(color);
	paint.isOpaque = color >> 24 == 255;
	return addPaint(paint);
}

uint Raster::addBitmap(const Bitmap &bitmap, const Common::SWFFillStyle &style, const Transform &toPicture, const ColorTransform &colors, bool isSmooth) {
	Paint paint;
	paint.type = Paint::kBitmap;
	paint.bitmap = &bitmap;
	paint.colors = colors;
	paint.isOpaque = !bitmap.hasAlpha && colors.factors[0] >= 256 && colors.sums[0] >= 0;
	paint.isClipped = style.type & 1;

	if (_isFlash8) {
		paint.toPaint = getExactInverse(toPicture, style.matrix);
		paint.isSmooth = isSmooth && !(style.type & 2);
		return addPaint(paint);
	}

	paint.toPaint = getInverse(toPicture, style.matrix, 65536);
	// Only the width counts for that
	const int scaleX = (int)(paint.toPaint.xx * 65536), skew = (int)(paint.toPaint.yx * 65536);
	const bool isPlain = ((ABS(scaleX) + 0xf) & ~0x1f) == 65536 && !skew && !paint.toPaint.xy;
	paint.isSmooth = isSmooth && _scale > 1 && !(style.type & 2) && !isPlain;

	return addPaint(paint);
}

uint Raster::addMask() {
	Paint paint;
	paint.type = Paint::kMask;
	return addPaint(paint);
}

void Raster::beginGroup(int blendMode, const ColorTransform &colors) {
	Group group;
	group.parent = _group;
	group.blendMode = blendMode;
	group.colors = colors;
	_group = _groups.size();
	_groups.push_back(group);
}

void Raster::addLayer(const Common::SharedPtr<Bitmap> &layer, const Common::Point32 &place, const ColorTransform &colors, int blendMode) {
	Paint paint;
	paint.type = Paint::kLayer;
	paint.layer = layer;
	paint.layerPlace = place;
	if (!colors.isIdentity())
		for (uint32 &pixel : layer->pixels)
			pixel = transformLayer(pixel, colors);

	beginGroup(blendMode);
	const uint number = addPaint(paint);
	endGroup();

	// It has no alpha outside, there it erases everything
	addArea(blendMode == kBlendAlpha ? Common::Rect32(0, 0, getWidth(), getHeight()) : Common::Rect32(place.x, place.y, place.x + layer->width, place.y + layer->height), number);
}

void Raster::addCover(const Common::SharedPtr<Bitmap> &cover, const Common::Point32 &place, uint32 color) {
	Paint paint;
	paint.type = Paint::kCover;
	paint.layer = cover;
	paint.layerPlace = place;
	paint.color = color;
	addArea(Common::Rect32(place.x, place.y, place.x + cover->width, place.y + cover->height), addPaint(paint));
}

void Raster::addArea(const Common::Rect32 &area, uint paint) {
	const int top = area.top * _scale, bottom = area.bottom * _scale;
	addEdge(makeSegment(Common::Point32(area.left * _scale, top), Common::Point32(), Common::Point32(area.left * _scale, bottom), true), paint);
	addEdge(makeSegment(Common::Point32(area.right * _scale, top), Common::Point32(), Common::Point32(area.right * _scale, bottom), true), paint);
}

// From pixels to a gradient or bitmap, with this number of steps for each
Transform Raster::getInverse(const Transform &toPicture, const Common::SWFMatrix &matrix, int steps) const {
	Transform toPixels = toPicture, fill = matrix;
	toPixels.concat(Transform(1.0 / _scale, 0, 0, 1.0 / _scale));
	toPixels.dx *= steps;
	toPixels.dy *= steps;
	fill.dx *= steps;
	fill.dy *= steps;
	fill.concat(toPixels);
	return fill.getInverse();
}

// The same for gradients, without rounding
Transform Raster::getExactInverse(const Transform &toPicture, const Transform &fill, bool isGradient) const {
	const Transform &outer = toPicture;
	const double part = 1.0 / _scale;
	const double xx = (fill.xx * outer.xx + fill.yx * outer.xy) * part, xy = (fill.xy * outer.xx + fill.yy * outer.xy) * part;
	const double yx = (fill.xx * outer.yx + fill.yx * outer.yy) * part, yy = (fill.xy * outer.yx + fill.yy * outer.yy) * part;
	const double dx = (fill.dx * outer.xx + fill.dy * outer.xy + outer.dx) * part, dy = (fill.dx * outer.yx + fill.dy * outer.yy + outer.dy) * part;
	const double size = xx * yy - xy * yx;
	if (!size)
		return Transform();

	Transform result(yy / size, -yx / size, -xy / size, xx / size);
	if (_isForScript && isGradient)
		result = Transform(Transform::roundTo(result.xx), Transform::roundTo(result.yx), Transform::roundTo(result.xy), Transform::roundTo(result.yy));
	result.dx = -(result.xx * dx + result.xy * dy);
	result.dy = -(result.yx * dx + result.yy * dy);

	return result;
}

// As sRGB defines it
static double getLight(double share) {
	return share <= 0.04045 ? share / 12.92 : pow((share + 0.055) / 1.055, 2.4);
}

// Between two colors of a gradient. Linear ones are mixed by their light
static int mixChannel(int from, int to, int part, int whole, bool isLinear) {
	if (!isLinear)
		return ((whole - part) * from + part * to) / whole;
	const int light = ((whole - part) * (int)(getLight(from / 255.0) * 255) + part * (int)(getLight(to / 255.0) * 255)) / whole;
	const double share = light / 255.0;
	const int mixed = (int)((share <= 0.0031308 ? share * 12.92 : 1.055 * pow(share, 1 / 2.4) - 0.055) * 255 + 1e-6);
	return mixed;
}

uint Raster::addGradient(const Common::SWFFillStyle &style, const Transform &toPicture, const ColorTransform &colors) {
	Paint paint;
	if (style.stops.empty())
		return addPaint(paint);

	paint.type = style.type == Common::SWFFillStyle::kLinearGradient ? Paint::kLinearGradient : Paint::kRadialGradient;
	paint.spread = style.spread;
	paint.focus = style.type == Common::SWFFillStyle::kFocalGradient ? CLIP(style.focus, -0.98, 0.98) : 0;
	paint.toPaint = _isFlash8 ? getExactInverse(toPicture, style.matrix, true) : getInverse(toPicture, style.matrix, 256);

	paint.isOpaque = true;
	uint next = 1;
	int from = 0, to = style.stops[0].ratio;
	uint32 fromColor = colors.apply(style.stops[0].color), toColor = fromColor;
	for (int i = 0; i <= 256; i++) {
		if (i > to) {
			from = to;
			fromColor = toColor;
			to = 256;

			if (next < style.stops.size()) {
				to = style.stops[next].ratio;
				toColor = colors.apply(style.stops[next].color);
				next++;
			}
		}

		uint32 color = fromColor;
		if (to > from || style.isLinearRGB) {
			color = 0;
			for (int shift = 24; shift >= 0; shift -= 8)
				color |= (mixChannel(fromColor >> shift & 0xff, toColor >> shift & 0xff, i - from, MAX(to - from, 1), style.isLinearRGB && shift < 24) & 0xff) << shift;
			if (style.isLinearRGB)		// The original does not reach 255, except for red
				color = (color & 0xffff0000) | MIN<uint32>(color & 0xff00, 0xfe00) | MIN<uint32>(color & 0xff, 0xfe);
		}

		paint.isOpaque &= color >> 24 == 255;
		paint.ramp.push_back(premultiply(color));
	}

	return addPaint(paint);
}

uint32 Raster::getBitmapColor(const Paint &paint, const Common::Point32 &place) {
	uint32 color = paint.isSmooth ? paint.bitmap->getSmoothPixel(place, paint.isClipped) : paint.bitmap->getPixel(place.x >> 16, place.y >> 16, paint.isClipped);
	return paint.isOpaque ? paint.colors.apply(color) : transformColor(color, paint.colors);
}

// 1 behind the bitmap in this direction, -1 elsewhere outside, or 0
static int getSide(int place, double step, int size) {
	const bool isAfter = place >> 16 >= size;
	return !isAfter && place >= 0 ? 0 : isAfter ? (step > 0 ? 1 : -1) : (step < 0 ? 1 : -1);
}

void Raster::getSides(const Paint &paint, const Common::Point32 &place, int &sideX, int &sideY) {
	sideX = getSide(place.x, paint.toPaint.xx, paint.bitmap->width - paint.isSmooth);
	sideY = getSide(place.y, paint.toPaint.yx, paint.bitmap->height - paint.isSmooth);
}

uint32 Raster::getColor(Paint &paint, int x, int y, int first) const {
	if (paint.type == Paint::kColor)
		return paint.color;

	if (paint.type == Paint::kLayer || paint.type == Paint::kCover) {
		const Bitmap *layer = paint.layer.get();
		const int layerX = x - paint.layerPlace.x, layerY = y - paint.layerPlace.y;
		return layerX >= 0 && layerY >= 0 && layerX < layer->width && layerY < layer->height ? layer->pixels[layerY * layer->width + layerX] : 0;
	}

	if (paint.row.empty()) {
		paint.row.resize(_width / _scale);
		paint.rowNumbers.resize(_width / _scale, -1);
	}

	if (paint.rowNumbers[x] == y)
		return paint.row[x];

	if (_isFlash8 && paint.type != Paint::kBitmap) {
		// The original is a bit ahead when the colors go on outside
		const bool isAhead = paint.spread && !_isForScript;
		const double pointX = x + (isAhead ? 0.1175 : 0), pointY = y + (isAhead ? 0.089 : 0), corner = _isForScript ? 0 : 1;
		const double gradientX = paint.toPaint.xx * pointX + paint.toPaint.xy * pointY + paint.toPaint.dx + corner, gradientY = paint.toPaint.yx * pointX + paint.toPaint.yy * pointY + paint.toPaint.dy + corner;
		double place;
		if (paint.type == Paint::kLinearGradient) {
			place = gradientX / 128 + 128 + (paint.spread && _isForScript ? 0.7 : 0);
		} else if (!paint.focus) {
			place = hypot(gradientX, gradientY) / 64;
		} else {
			// How far it is on the way from the focus to the circle
			const double radius = 1 << 14, focusX = gradientX - paint.focus * radius, height = paint.focus * gradientY, square = focusX * focusX + gradientY * gradientY;
			const double way = sqrt(MAX(square - height * height, 0.0)) - paint.focus * focusX;
			place = way > 0 ? MIN(square / way, 1e6) / 64 : focusX || gradientY ? 1e6 : 0;
		}

		int index = (int)floor(CLIP(place, -1e6, 1e6));
		if (paint.spread == 1)
			index = index & 256 ? ~index & 255 : index & 255;
		else if (paint.spread == 2)
			index &= 255;

		paint.rowNumbers[x] = y;

		return paint.row[x] = paint.ramp[CLIP(index, 0, 256)];
	}

	if (_isFlash8) {
		// The middle of the pixel decides, but it moves if that lies askew in the bitmap: half of its size
		// is counted from the corner of the area which it covers there.
		// The place is known by parts of 256, a bit less counts as a whole one
		const Transform &matrix = paint.toPaint;
		const double pointX = x + 0.5, pointY = y + 0.5, middle = paint.isSmooth ? 0.5 : 0;
		const double moveX = (hypot(matrix.xx, matrix.xy) - fabs(matrix.xx) - fabs(matrix.xy)) / 2, moveY = (hypot(matrix.yx, matrix.yy) - fabs(matrix.yx) - fabs(matrix.yy)) / 2;
		const int limit = 1 << 22;
		const int placeX = limitPlace(floor((matrix.xx * pointX + matrix.xy * pointY + matrix.dx + moveX - middle) * 256 + 0.25), limit);
		const int placeY = limitPlace(floor((matrix.yx * pointX + matrix.yy * pointY + matrix.dy + moveY - middle) * 256 + 0.25), limit);
		paint.rowNumbers[x] = y;

		uint32 color = paint.isSmooth ? paint.bitmap->getMixedPixel(placeX, placeY, paint.isClipped) : paint.bitmap->getPixel(placeX >> 8, placeY >> 8, paint.isClipped);
		return paint.row[x] = paint.isOpaque ? paint.colors.apply(color) : transformColor(color, paint.colors);
	}

	const int shift = paint.type == Paint::kBitmap ? 16 : 8;
	Common::Point32 place = paint.toPaint.apply(Common::Point32(x << shift, y << shift), 0x7fffffff);
	if (paint.type == Paint::kBitmap) {
		// Where a row leaves a clipped bitmap the original is one step ahead, but not if it has never been in it
		if (paint.isClipped) {
			const Common::Point32 next = place + Common::Point32((int)(paint.toPaint.xx * 65536), (int)(paint.toPaint.yx * 65536));
			int sideX, sideY, firstX, firstY;
			getSides(paint, next, sideX, sideY);
			getSides(paint, paint.toPaint.apply(Common::Point32(first << 16, y << 16), 0x7fffffff), firstX, firstY);
			if (sideX + sideY > 0 && firstX <= 0 && firstY <= 0)
				place = next;
		}

		paint.rowNumbers[x] = y;
		return paint.row[x] = getBitmapColor(paint, place);
	}

	const int index = paint.type == Paint::kLinearGradient ? (place.x >> 15) + 128 : (int)hypot(place.x >> 14, place.y >> 14);
	paint.rowNumbers[x] = y;

	return paint.row[x] = paint.ramp[CLIP(index, 0, 256)];
}

uint32 Raster::mix(Paint &paint, int x, int y, int first, uint32 below) const {
	const uint32 color = getColor(paint, x, y, first);
	if (paint.type != Paint::kCover)
		return blend(color, below);
	return blend(premultiply((color * (paint.color >> 24) / 255) << 24 | (paint.color & 0xffffff)), below);
}

void Raster::togglePaint(uint index, int direction) {
	int &visible = _paints[index].visible;
	const bool wasVisible = visible != 0;
	visible = direction ? visible + direction : !visible;
	if (wasVisible == (visible != 0))
		return;

	uint place = 0;
	while (place < _active.size() && _active[place] > index)
		place++;
	if (visible)
		_active.insert_at(place, index);
	else
		_active.remove_at(place);
}

bool Raster::isMasked(const Paint &paint) const {
	for (uint mask = paint.mask; mask; mask = _paints[mask].mask)
		if (!_paints[mask].visible)
			return true;
	return paint.type == Paint::kMask;
}

// Ends the groups which it is not in and begins its own
void Raster::goToGroup(uint group, Common::Array<Level> &levels) const {
	auto isWithin = [&](uint inner, uint outer) {
		while (inner > outer)
			inner = _groups[inner].parent;
		return inner == outer;
	};

	while (!isWithin(group, levels.back().group)) {
		const Level top = levels.back();
		levels.pop_back();
		const Level parent = { _groups[top.group].parent, 0 };
		if (levels.back().group != parent.group)
			levels.push_back(parent);

		const Group &ended = _groups[top.group];
		const uint32 color = ended.colors.isIdentity() ? top.color : transformLayer(top.color, ended.colors);
		levels.back().color = blend(color, levels.back().color, ended.blendMode, _isLayer || parent.group);
	}

	const Level level = { group, 0 };
	if (levels.back().group != group)
		levels.push_back(level);
}

// Adds the same paints for a part of a row to the sums of its pixels
void Raster::addSpan(int left, int right, int y, Common::Array<uint32> &sums) {
	bool isPlain = !_below, isGrouped = false;
	Common::Array<Paint *> stack;	// Down to the first opaque one
	for (uint i = 0; i < _active.size(); i++) {
		Paint &paint = _paints[_active[i]];
		if (isMasked(paint))
			continue;

		stack.push_back(&paint);
		isPlain &= paint.type == Paint::kColor;
		isGrouped |= paint.group != 0;

		if (paint.isOpaque && !paint.group)
			break;
	}

	if (stack.empty())
		return;

	uint32 color = 0;
	bool isKnown = false;
	Common::Array<Level> levels;
	for (int x = left; x < right;) {
		const int pixel = x / _scale, end = MIN((pixel + 1) * _scale, right);
		if (!isKnown || !isPlain) {
			if (isGrouped) {
				const Level stage = { 0, getBackground(pixel, y) };
				levels.clear();
				levels.push_back(stage);

				for (int i = (int)stack.size() - 1; i >= 0; i--) {
					goToGroup(stack[i]->group, levels);
					levels.back().color = mix(*stack[i], pixel, y, left / _scale, levels.back().color);
				}

				goToGroup(0, levels);
				color = levels.back().color;
			} else {
				color = _isFlash8 ? getBackground(pixel, y) : 0;
				for (int i = (int)stack.size() - 1; i >= 0; i--)
					color = mix(*stack[i], pixel, y, left / _scale, color);
			}

			isKnown = true;
		}

		for (int i = 0; i < 4; i++)
			sums[pixel * 4 + i] += (color >> (24 - i * 8) & 0xff) * (end - x);
		x = end;
	}
}

bool Raster::takeHit(int x, int y) {
	if (y >= 0 && y < (int)_edges.size()) {
		for (const Edge &edge : _edges[y])
			for (int i = 0; i < 2; i++)
				if (edge.x <= x && edge.paints[i])
					togglePaint(edge.paints[i], edge.direction);
	}

	const bool isHit = !_active.empty();
	for (auto &row : _edges)
		row.clear();
	_active.clear();
	_paints.clear();
	_paints.resize(1);

	return isHit;
}

void Raster::addRow(int y, int width, Common::Array<uint32> &sums) {
	sums.clear();
	sums.resize(width * 4);

	for (int part = 0; part < _scale; part++) {
		Common::Array<Edge> &edges = _edges[y * _scale + part];
		Common::sort(edges.begin(), edges.end(), isLeft);

		int left = 0;
		for (const Edge &edge : edges) {
			const int right = MIN(edge.x, width * _scale);
			if (right > left) {
				addSpan(left, right, y, sums);
				left = right;
			}

			for (int i = 0; i < 2; i++)
				if (edge.paints[i])
					togglePaint(edge.paints[i], edge.direction);
		}

		// Damaged shapes can be open
		for (uint i = 0; i < _active.size(); i++)
			_paints[_active[i]].visible = 0;
		_active.clear();
	}
}

void Raster::draw(Graphics::Surface &picture, uint32 background) {
	const bool isTransparent = background >> 24 != 255;
	const int width = MIN<int>(picture.w, getWidth()), height = MIN<int>(picture.h, getHeight()), points = _scale * _scale;
	_background = isTransparent ? 0 : background;
	Common::Array<uint32> sums;
	for (int y = 0; y < height; y++) {
		addRow(y, width, sums);

		for (int x = 0; x < width; x++) {
			const uint32 *sum = &sums[x * 4];
			uint32 color = (sum[0] / points) << 24 | (sum[1] / points) << 16 | (sum[2] / points) << 8 | sum[3] / points;
			if (_below)
				background = getBackground(x, y);

			if (!isTransparent && _isFlash8) {
				// Each point which is covered has the background in it already
				const uint32 rest = points - sum[0] / 255;
				color = 0xff000000;
				for (int i = 1; i < 4; i++)
					color |= ((sum[i] + rest * (background >> (24 - i * 8) & 0xff)) / points) << (24 - i * 8);
			} else if (!isTransparent) {
				color = blend(color, background);
			} else if (_isFlash8) {
				const uint32 alpha = color >> 24;
				uint32 plain = alpha;
				for (int shift = 16; shift >= 0; shift -= 8)
					plain = plain << 8 | (alpha ? MIN<uint32>(((color >> shift & 0xff) << 8) / (alpha == 255 ? 256 : alpha), 255) : 0);
				color = plain;
			} else if (sum[0]) {
				color &= 0xff000000;
				for (int i = 1; i < 4; i++)
					color |= MIN<uint32>((sum[i] * 255 + sum[0] / 2) / sum[0], 255) << (24 - i * 8);
			}

			picture.setPixel(x, y, picture.format.ARGBToColor(color >> 24, color >> 16 & 0xff, color >> 8 & 0xff, color & 0xff));
		}
	}
}

void Raster::drawOver(Graphics::Surface &picture, const uint32 *below) {
	_below = below;
	draw(picture, 0xff000000);
	_below = nullptr;
}

bool Raster::isMixedWithBackground() const {
	for (uint i = 1; i < _groups.size(); i++)
		if (!_groups[i].parent && _groups[i].blendMode > kBlendLayer && _groups[i].blendMode != kBlendAlpha && _groups[i].blendMode != kBlendErase)
			return true;
	return false;
}

void Raster::drawLayer(Bitmap &layer) {
	const int points = _scale * _scale;
	layer.width = getWidth();
	layer.height = getHeight();
	layer.hasAlpha = true;
	layer.pixels.resize(layer.width * layer.height);

	Common::Array<uint32> sums;
	for (int y = 0; y < layer.height; y++) {
		addRow(y, layer.width, sums);
		for (int x = 0; x < layer.width; x++) {
			const uint32 *sum = &sums[x * 4];
			layer.pixels[y * layer.width + x] = (sum[0] / points) << 24 | (sum[1] / points) << 16 | (sum[2] / points) << 8 | sum[3] / points;
		}
	}
}

} // End of namespace Flash

} // End of namespace Director
