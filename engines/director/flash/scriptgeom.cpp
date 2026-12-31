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


#include "director/flash/player.h"
#include "director/flash/script.h"

namespace Director {

namespace Flash {

// The package flash.geom of Flash 8+. Only a transform and its colors are more than plain objects

static double getNumber(Script &script, const Value &object, const char *name) {
	return script.toNumber(script.get(object, name));
}

static void put(Script &script, const Value &object, const char *name, const Value &value) {
	if (object.object)
		script.set(object.object, name, value);
}

// With numbers in their order. None of them gives what the class begins with, and the others are undefined
static Value construct(Script &script, const Value &self, const Values &args, const char *const *names, uint count, double (*getStart)(uint)) {
	for (uint i = 0; i < count; i++)
		put(script, self, names[i], args.empty() ? Value(getStart(i)) : args.get(i));
	return Value();
}

static Value makeText(Script &script, const Value &self, const char *const *names, const char *const *titles, uint count) {
	Common::String text = "(";
	for (uint i = 0; i < count; i++)
		text += Common::String(i ? ", " : "") + titles[i] + "=" + script.toString(script.get(self, names[i]));
	return text + ")";
}

Value createFlash(Script &script, const char *package, const char *name, const Values &args) {
	return script.construct(script.get(script.get(script.get(script._global, "flash"), package), name), args);
}

// Points

static const char *const pointNames[] = { "x", "y" };

static double getNothing(uint) {
	return 0;
}

struct GeomPoint {
	GeomPoint(double x_, double y_) : x(x_), y(y_) {}
	GeomPoint(Script &script, const Value &object) : x(getNumber(script, object, "x")), y(getNumber(script, object, "y")) {}

	Value toValue(Script &script) const {
		Values args;
		args.push_back(x);
		args.push_back(y);
		return createFlash(script, "geom", "Point", args);
	}

	void store(Script &script, const Value &object) const {
		put(script, object, "x", x);
		put(script, object, "y", y);
	}

	double x, y;
};

static Value makePoint(Script &script, const Value &self, const Values &args) {
	return construct(script, self, args, pointNames, 2, getNothing);
}

static Value pointToString(Script &script, const Value &self, const Values &args) {
	return makeText(script, self, pointNames, pointNames, 2);
}

static Value pointClone(Script &script, const Value &self, const Values &args) {
	Values parts;
	for (const char *name : pointNames)
		parts.push_back(script.get(self, name));
	return createFlash(script, "geom", "Point", parts);
}

static Value pointAdd(Script &script, const Value &self, const Values &args) {
	const GeomPoint a(script, self), b(script, args.get(0));
	return GeomPoint(a.x + b.x, a.y + b.y).toValue(script);
}

static Value pointSubtract(Script &script, const Value &self, const Values &args) {
	const GeomPoint a(script, self), b(script, args.get(0));
	return GeomPoint(a.x - b.x, a.y - b.y).toValue(script);
}

static Value pointOffset(Script &script, const Value &self, const Values &args) {
	const GeomPoint point(script, self);
	GeomPoint(point.x + script.toNumber(args.get(0)), point.y + script.toNumber(args.get(1))).store(script, self);
	return Value();
}

static Value pointGetLength(Script &script, const Value &self, const Values &args) {
	const GeomPoint point(script, self);
	return hypot(point.x, point.y);
}

static Value pointNormalize(Script &script, const Value &self, const Values &args) {
	const GeomPoint point(script, self);
	const double length = hypot(point.x, point.y), scale = script.toNumber(args.get(0)) / length;
	if (length != 0)
		GeomPoint(point.x * scale, point.y * scale).store(script, self);
	return Value();
}

static bool areSame(Script &script, const Value &self, const Value &other, const char *className, const char *const *names, uint count) {
	bool isSame = other.object && script.isInstance(other.object, script.get(script.get(script.get(script._global, "flash"), "geom"), className).object);
	for (uint i = 0; i < count && isSame; i++)
		isSame = script.isEqual(script.get(self, names[i]), script.get(other, names[i]));
	return isSame;
}

static Value pointEquals(Script &script, const Value &self, const Values &args) {
	return areSame(script, self, args.get(0), "Point", pointNames, 2);
}

static Value pointDistance(Script &script, const Value &self, const Values &args) {
	const GeomPoint a(script, args.get(0)), b(script, args.get(1));
	return hypot(a.x - b.x, a.y - b.y);
}

static Value pointInterpolate(Script &script, const Value &self, const Values &args) {
	const GeomPoint a(script, args.get(0)), b(script, args.get(1));
	const double part = script.toNumber(args.get(2));
	return GeomPoint(b.x + (a.x - b.x) * part, b.y + (a.y - b.y) * part).toValue(script);
}

static Value pointPolar(Script &script, const Value &self, const Values &args) {
	const double length = script.toNumber(args.get(0)), angle = script.toNumber(args.get(1));
	return GeomPoint(length * cos(angle), length * sin(angle)).toValue(script);
}

// Rectangles

static const char *const rectNames[] = { "x", "y", "width", "height" };

struct GeomRect {
	GeomRect() {}
	GeomRect(Script &script, const Value &object) : x(getNumber(script, object, "x")), y(getNumber(script, object, "y")), width(getNumber(script, object, "width")), height(getNumber(script, object, "height")) {}

	bool isEmpty() const { return !(width > 0 && height > 0); }
	Value toValue(Script &script) const { return createRectangle(script, x, y, width, height); }

	void store(Script &script, const Value &object) const {
		const double values[] = { x, y, width, height };
		for (int i = 0; i < 4; i++)
			put(script, object, rectNames[i], values[i]);
	}

	double x = 0, y = 0, width = 0, height = 0;
};

Value createRectangle(Script &script, double x, double y, double width, double height) {
	Values args;
	args.push_back(x);
	args.push_back(y);
	args.push_back(width);
	args.push_back(height);
	return createFlash(script, "geom", "Rectangle", args);
}

static Value makeRectangle(Script &script, const Value &self, const Values &args) {
	return construct(script, self, args, rectNames, 4, getNothing);
}

static Value rectToString(Script &script, const Value &self, const Values &args) {
	static const char *const titles[] = { "x", "y", "w", "h" };
	return makeText(script, self, rectNames, titles, 4);
}

static Value rectClone(Script &script, const Value &self, const Values &args) {
	Values parts;
	for (const char *name : rectNames)
		parts.push_back(script.get(self, name));
	return createFlash(script, "geom", "Rectangle", parts);
}

static Value rectSetEmpty(Script &script, const Value &self, const Values &args) {
	GeomRect().store(script, self);
	return Value();
}

static Value rectIsEmpty(Script &script, const Value &self, const Values &args) {
	return GeomRect(script, self).isEmpty();
}

static Value rectEquals(Script &script, const Value &self, const Values &args) {
	return areSame(script, self, args.get(0), "Rectangle", rectNames, 4);
}

static void inflate(Script &script, const Value &self, double x, double y) {
	GeomRect rect(script, self);
	rect.x -= x;
	rect.y -= y;
	rect.width += 2 * x;
	rect.height += 2 * y;
	rect.store(script, self);
}

static Value rectInflate(Script &script, const Value &self, const Values &args) {
	inflate(script, self, script.toNumber(args.get(0)), script.toNumber(args.get(1)));
	return Value();
}

static Value rectInflatePoint(Script &script, const Value &self, const Values &args) {
	const GeomPoint size(script, args.get(0));
	inflate(script, self, size.x, size.y);
	return Value();
}

static Value rectOffsetPoint(Script &script, const Value &self, const Values &args) {
	const GeomPoint offset(script, args.get(0)), place(script, self);
	GeomPoint(place.x + offset.x, place.y + offset.y).store(script, self);
	return Value();
}

static bool contains(const GeomRect &rect, double x, double y) {
	return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

static Value rectContains(Script &script, const Value &self, const Values &args) {
	return contains(GeomRect(script, self), script.toNumber(args.get(0)), script.toNumber(args.get(1)));
}

static Value rectContainsPoint(Script &script, const Value &self, const Values &args) {
	const GeomPoint point(script, args.get(0));
	return contains(GeomRect(script, self), point.x, point.y);
}

static Value rectContainsRectangle(Script &script, const Value &self, const Values &args) {
	const GeomRect rect(script, self), other(script, args.get(0));
	const double right = other.x + other.width, bottom = other.y + other.height;
	return contains(rect, other.x, other.y) && right > rect.x && right <= rect.x + rect.width && bottom > rect.y && bottom <= rect.y + rect.height;
}

static GeomRect intersect(const GeomRect &a, const GeomRect &b) {
	GeomRect result;
	if (a.isEmpty() || b.isEmpty())
		return result;

	result.x = MAX(a.x, b.x);
	result.y = MAX(a.y, b.y);
	result.width = MIN(a.x + a.width, b.x + b.width) - result.x;
	result.height = MIN(a.y + a.height, b.y + b.height) - result.y;
	return result.isEmpty() ? GeomRect() : result;
}

static Value rectIntersection(Script &script, const Value &self, const Values &args) {
	return intersect(GeomRect(script, self), GeomRect(script, args.get(0))).toValue(script);
}

static Value rectIntersects(Script &script, const Value &self, const Values &args) {
	return !intersect(GeomRect(script, self), GeomRect(script, args.get(0))).isEmpty();
}

static Value rectUnion(Script &script, const Value &self, const Values &args) {
	const GeomRect a(script, self), b(script, args.get(0));
	if (a.isEmpty() || b.isEmpty())
		return rectClone(script, a.isEmpty() ? args.get(0) : self, Values());

	GeomRect result;
	result.x = MIN(a.x, b.x);
	result.y = MIN(a.y, b.y);
	result.width = MAX(a.x + a.width, b.x + b.width) - result.x;
	result.height = MAX(a.y + a.height, b.y + b.height) - result.y;
	return result.toValue(script);
}

enum RectPart {
	kLeft = 1 << 0,
	kTop = 1 << 1,
	kRight = 1 << 2,
	kBottom = 1 << 3,
	kSize = 1 << 4
};

template<int part>
static Value rectGetPart(Script &script, const Value &self, const Values &args) {
	const GeomRect rect(script, self);
	const double x = part & kSize ? rect.width : part & kRight ? rect.x + rect.width : rect.x;
	const double y = part & kSize ? rect.height : part & kBottom ? rect.y + rect.height : rect.y;
	return part & (kLeft | kRight) ? (part & (kTop | kBottom) ? GeomPoint(x, y).toValue(script) : Value(x)) : part & kSize ? GeomPoint(x, y).toValue(script) : Value(y);
}

// The other sides stay where they are
template<int part>
static Value rectSetPart(Script &script, const Value &self, const Values &args) {
	const bool isPoint = part == kSize || ((part & (kLeft | kRight)) && (part & (kTop | kBottom)));
	const double number = isPoint ? 0 : script.toNumber(args.get(0));
	const GeomPoint place = isPoint ? GeomPoint(script, args.get(0)) : GeomPoint(number, number);
	GeomRect rect(script, self);
	if (part & kLeft) {
		rect.width += rect.x - place.x;
		rect.x = place.x;
	}

	if (part & kTop) {
		rect.height += rect.y - place.y;
		rect.y = place.y;
	}

	if (part & (kRight | kSize))
		rect.width = part & kSize ? place.x : place.x - rect.x;
	if (part & (kBottom | kSize))
		rect.height = part & kSize ? place.y : place.y - rect.y;
	rect.store(script, self);

	return Value();
}

// Matrices

static const char *const matrixNames[] = { "a", "b", "c", "d", "tx", "ty" };

static double getIdentity(uint index) {
	return index % 3 == 0 && index < 4;
}

// The numbers as they are, others do not become anything else
struct GeomMatrix {
	GeomMatrix() {}
	GeomMatrix(double a_, double b_, double c_, double d_, double x_, double y_) : a(a_), b(b_), c(c_), d(d_), x(x_), y(y_) {}
	GeomMatrix(Script &script, const Value &object) : a(getNumber(script, object, "a")), b(getNumber(script, object, "b")), c(getNumber(script, object, "c")), d(getNumber(script, object, "d")),
		x(getNumber(script, object, "tx")), y(getNumber(script, object, "ty")) {}

	void store(Script &script, const Value &object) const {
		const double values[] = { a, b, c, d, x, y };
		for (int i = 0; i < 6; i++)
			put(script, object, matrixNames[i], values[i]);
	}

	void concat(const GeomMatrix &next) {
		*this = GeomMatrix(a * next.a + b * next.c, a * next.b + b * next.d, c * next.a + d * next.c, c * next.b + d * next.d, x * next.a + y * next.c + next.x, x * next.b + y * next.d + next.y);
	}

	void turn(double angle) { concat(GeomMatrix(cos(angle), sin(angle), -sin(angle), cos(angle), 0, 0)); }

	double a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
};

static Value makeMatrix(Script &script, const Value &self, const Values &args) {
	return construct(script, self, args, matrixNames, 6, getIdentity);
}

static Value matrixToString(Script &script, const Value &self, const Values &args) {
	return makeText(script, self, matrixNames, matrixNames, 6);
}

static Value matrixClone(Script &script, const Value &self, const Values &args) {
	Values parts;
	for (const char *name : matrixNames)
		parts.push_back(script.get(self, name));
	return createFlash(script, "geom", "Matrix", parts);
}

static Value matrixIdentity(Script &script, const Value &self, const Values &args) {
	GeomMatrix().store(script, self);
	return Value();
}

static Value matrixConcat(Script &script, const Value &self, const Values &args) {
	GeomMatrix matrix(script, self);
	matrix.concat(GeomMatrix(script, args.get(0)));
	matrix.store(script, self);
	return Value();
}

static Value matrixInvert(Script &script, const Value &self, const Values &args) {
	const GeomMatrix matrix(script, self);
	GeomMatrix result;
	const double size = matrix.a * matrix.d - matrix.b * matrix.c;
	if (matrix.b == 0 && matrix.c == 0)
		result = GeomMatrix(1 / matrix.a, 0, 0, 1 / matrix.d, -matrix.x / matrix.a, -matrix.y / matrix.d);
	else if (size != 0)
		result = GeomMatrix(matrix.d / size, -matrix.b / size, -matrix.c / size, matrix.a / size, (matrix.c * matrix.y - matrix.d * matrix.x) / size, (matrix.b * matrix.x - matrix.a * matrix.y) / size);

	result.store(script, self);
	return Value();
}

static Value matrixRotate(Script &script, const Value &self, const Values &args) {
	GeomMatrix matrix(script, self);
	matrix.turn(script.toNumber(args.get(0)));
	matrix.store(script, self);
	return Value();
}

static Value matrixScale(Script &script, const Value &self, const Values &args) {
	GeomMatrix matrix(script, self);
	matrix.concat(GeomMatrix(script.toNumber(args.get(0)), 0, 0, script.toNumber(args.get(1)), 0, 0));
	matrix.store(script, self);
	return Value();
}

static Value matrixTranslate(Script &script, const Value &self, const Values &args) {
	put(script, self, "tx", getNumber(script, self, "tx") + script.toNumber(args.get(0)));
	put(script, self, "ty", getNumber(script, self, "ty") + script.toNumber(args.get(1)));
	return Value();
}

static void createBox(Script &script, const Value &self, double scaleX, double scaleY, double angle, double x, double y) {
	GeomMatrix matrix;
	matrix.turn(angle);
	matrix.concat(GeomMatrix(scaleX, 0, 0, scaleY, 0, 0));
	matrix.x = x;
	matrix.y = y;
	matrix.store(script, self);
}

static double getArg(Script &script, const Values &args, uint index) {
	return index < args.size() ? script.toNumber(args[index]) : 0;
}

static Value matrixCreateBox(Script &script, const Value &self, const Values &args) {
	createBox(script, self, script.toNumber(args.get(0)), script.toNumber(args.get(1)), script.toNumber(args.get(2)), getArg(script, args, 3), getArg(script, args, 4));
	return Value();
}

static Value matrixCreateGradientBox(Script &script, const Value &self, const Values &args) {
	const double kSize = 1638.4, width = script.toNumber(args.get(0)), height = script.toNumber(args.get(1));
	createBox(script, self, width / kSize, height / kSize, getArg(script, args, 2), getArg(script, args, 3) + width / 2, getArg(script, args, 4) + height / 2);
	return Value();
}

static Value matrixDeltaTransformPoint(Script &script, const Value &self, const Values &args) {
	const GeomMatrix matrix(script, self);
	const GeomPoint point(script, args.get(0));
	return GeomPoint(matrix.a * point.x + matrix.c * point.y, matrix.b * point.x + matrix.d * point.y).toValue(script);
}

static Value matrixTransformPoint(Script &script, const Value &self, const Values &args) {
	const GeomMatrix matrix(script, self);
	const GeomPoint point(script, args.get(0));
	return GeomPoint(matrix.a * point.x + matrix.c * point.y + matrix.x, matrix.b * point.x + matrix.d * point.y + matrix.y).toValue(script);
}

static Value createMatrix(Script &script, const Transform &transform) {
	Values args;
	const double values[] = { transform.xx, transform.yx, transform.xy, transform.yy, transform.dx, transform.dy };
	for (double value : values)
		args.push_back(value);
	return createFlash(script, "geom", "Matrix", args);
}

bool readMatrix(Script &script, const Value &value, Common::SWFMatrix &matrix) {
	if (!value.object)
		return false;
	for (const char *name : matrixNames)
		if (!script.has(value.object, name))
			return false;

	const GeomMatrix source(script, value);
	const auto take = [](double number) { return number == number ? Transform::roundTo(CLIP(number, -32768.0, 32767.0)) : 0; };
	matrix.scaleX = take(source.a);
	matrix.skewX = take(source.b);
	matrix.skewY = take(source.c);
	matrix.scaleY = take(source.d);
	matrix.x = limitPlace(source.x * kTwips, 0x3ffffff);
	matrix.y = limitPlace(source.y * kTwips, 0x3ffffff);

	return true;
}

// Colors

static const char *const colorNames[] = { "redMultiplier", "greenMultiplier", "blueMultiplier", "alphaMultiplier", "redOffset", "greenOffset", "blueOffset", "alphaOffset" };

struct ColorTransformObject : public Object {
	ColorTransformObject() : Object(kColorTransform) {}
	double values[8] = { 1, 1, 1, 1, 0, 0, 0, 0 };
};

static ColorTransformObject *getColors(const Value &value) {
	return value.object && value.object->kind == Object::kColorTransform ? static_cast<ColorTransformObject *>(value.object) : nullptr;
}

static Value makeColorTransform(Script &script, const Value &self, const Values &args) {
	ColorTransformObject *object = script.add(new ColorTransformObject());
	if (args.size() >= ARRAYSIZE(object->values))
		for (uint i = 0; i < ARRAYSIZE(object->values); i++)
			object->values[i] = script.toNumber(args[i]);
	return Value(object);
}

static Value colorsToString(Script &script, const Value &self, const Values &args) {
	return makeText(script, self, colorNames, colorNames, ARRAYSIZE(colorNames));
}

template<int index>
static Value colorsGet(Script &script, const Value &self, const Values &args) {
	const ColorTransformObject *object = getColors(self);
	return object ? Value(object->values[index]) : Value();
}

template<int index>
static Value colorsSet(Script &script, const Value &self, const Values &args) {
	if (ColorTransformObject *object = getColors(self))
		object->values[index] = script.toNumber(args.get(0));
	return Value();
}

static Value colorsGetRGB(Script &script, const Value &self, const Values &args) {
	const ColorTransformObject *object = getColors(self);
	return object ? Value((int)((uint32)script.toInt(object->values[4]) << 16 | (uint32)script.toInt(object->values[5]) << 8 | (uint32)script.toInt(object->values[6]))) : Value();
}

static Value colorsSetRGB(Script &script, const Value &self, const Values &args) {
	if (ColorTransformObject *object = getColors(self)) {
		const int color = script.toInt(args.get(0));
		for (int i = 0; i < 3; i++) {
			object->values[i] = 0;
			object->values[4 + i] = color >> (16 - 8 * i) & 0xff;
		}
	}

	return Value();
}

static Value colorsConcat(Script &script, const Value &self, const Values &args) {
	ColorTransformObject *object = getColors(self), *other = getColors(args.get(0));
	for (int i = 0; object && other && i < 4; i++) {
		object->values[4 + i] += other->values[4 + i] * object->values[i];
		object->values[i] *= other->values[i];
	}
	return Value();
}

static Value createColors(Script &script, const ColorTransform &colors) {
	Values args;
	for (int i = 0; i < 8; i++) {
		const int part = (i + 1) % 4;	// There alpha is the first one
		args.push_back(i < 4 ? Value(colors.factors[part] / 256.0) : Value(colors.sums[part]));
	}
	return createFlash(script, "geom", "ColorTransform", args);
}

bool readColors(Script &script, const Value &value, ColorTransform &colors) {
	const ColorTransformObject *object = getColors(value);
	for (int i = 0; object && i < 4; i++) {
		const int part = (i + 1) % 4;
		colors.factors[part] = limitPlace(object->values[i] * 256, 32767);
		colors.sums[part] = limitPlace(object->values[4 + i], 32767);
	}
	return object;
}

// The transform of a sprite

static Common::SharedPtr<Clip> getClip(const Value &self) {
	return self.object && self.object->kind == Object::kTransform ? static_cast<TargetObject *>(self.object)->clip : Common::SharedPtr<Clip>();
}

Value createTransform(Script &script, const Common::SharedPtr<Clip> &clip) {
	Values args;
	args.push_back(Value(script.getClipObject(clip)));
	return createFlash(script, "geom", "Transform", args);
}

static Value makeTransform(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = args.get(0).object ? script.toClip(args[0]) : Common::SharedPtr<Clip>();
	if (!clip)
		return Value((Object *)nullptr);
	TargetObject *object = script.add(new TargetObject(Object::kTransform));
	object->clip = clip;
	return Value(object);
}

static void finishChange(Script &script, Clip &clip) {
	clip.isScripted = true;
	script._player._changes++;
}

void copyTransform(Script &script, Clip &clip, const Value &source) {
	if (const Common::SharedPtr<Clip> other = getClip(source)) {
		clip.matrix = other->matrix;
		clip.colors = other->colors;
		finishChange(script, clip);
	}
}

static Value transformGetMatrix(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getClip(self);
	if (!clip)
		return Value();

	const Common::SWFMatrix &matrix = clip->matrix;
	Transform transform(Transform::roundTo(matrix.scaleX), Transform::roundTo(matrix.skewX), Transform::roundTo(matrix.skewY), Transform::roundTo(matrix.scaleY));
	transform.dx = (double)matrix.x / kTwips;
	transform.dy = (double)matrix.y / kTwips;
	return createMatrix(script, transform);
}

// The angle and sizes of the sprite do not follow, as in the original
static Value transformSetMatrix(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getClip(self);
	if (clip && readMatrix(script, args.get(0), clip->matrix))
		finishChange(script, *clip);
	return Value();
}

static Value transformGetConcatenatedMatrix(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getClip(self);
	return clip ? createMatrix(script, script._player.getPixelTransform(*clip)) : Value();
}

static Value transformGetColors(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getClip(self);
	return clip ? createColors(script, clip->colors) : Value();
}

static Value transformSetColors(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getClip(self);
	if (clip && readColors(script, args.get(0), clip->colors))
		finishChange(script, *clip);
	return Value();
}

static Value transformGetConcatenatedColors(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getClip(self);
	if (!clip)
		return Value();

	ColorTransform colors = clip->colors;
	for (const Clip *parent = clip->parent; parent; parent = parent->parent) {
		ColorTransform outer = parent->colors;
		outer.concat(colors);
		colors = outer;
	}

	return createColors(script, colors);
}

static Value transformGetPixelBounds(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getClip(self);
	if (!clip)
		return Value();

	Transform transform = script._player.getPixelTransform(*clip);
	transform.dx *= kTwips;
	transform.dy *= kTwips;
	Common::Rect32 bounds = script._player.getClipBounds(*clip, transform);
	if (bounds == Common::Rect32())		// Nothing, but it has a place
		bounds.moveTo((int)transform.dx, (int)transform.dy);
	const auto toPixel = [](double place) { return floor(place / kTwips + 0.5); };
	const double left = toPixel(bounds.left), top = toPixel(bounds.top);

	return createRectangle(script, left, top, toPixel(bounds.right) - left, toPixel(bounds.bottom) - top);
}

// Their methods are seen by "for in", unlike those of the other classes
static FunctionObject *addVisibleClass(Script &script, Object *package, const char *name, Native constructor, const NativeMethod *methods, const NativeMethod *statics = nullptr) {
	FunctionObject *function = addClass(script, name, constructor, methods, statics, package);
	for (; methods && methods->name; methods++)
		script.get(function, "prototype").object->find(methods->name, false)->flags = 0;
	return function;
}

void addGeometry(Script &script, Object *package) {
	static const NativeMethod pointMethods[] = {
		{ "add", pointAdd },
		{ "clone", pointClone },
		{ "equals", pointEquals },
		{ "normalize", pointNormalize },
		{ "offset", pointOffset },
		{ "subtract", pointSubtract },
		{ "toString", pointToString },
		{ nullptr, nullptr }
	};

	static const NativeMethod pointStatics[] = { { "distance", pointDistance }, { "interpolate", pointInterpolate }, { "polar", pointPolar }, { nullptr, nullptr } };
	FunctionObject *point = addVisibleClass(script, package, "Point", makePoint, pointMethods, pointStatics);
	addAccessor(script, script.get(point, "prototype").object, "length", pointGetLength);

	static const NativeMethod rectMethods[] = {
		{ "clone", rectClone },
		{ "contains", rectContains },
		{ "containsPoint", rectContainsPoint },
		{ "containsRectangle", rectContainsRectangle },
		{ "equals", rectEquals },
		{ "inflate", rectInflate },
		{ "inflatePoint", rectInflatePoint },
		{ "intersection", rectIntersection },
		{ "intersects", rectIntersects },
		{ "isEmpty", rectIsEmpty },
		{ "offset", pointOffset },
		{ "offsetPoint", rectOffsetPoint },
		{ "setEmpty", rectSetEmpty },
		{ "toString", rectToString },
		{ "union", rectUnion },
		{ nullptr, nullptr }
	};

	Object *rect = script.get(addVisibleClass(script, package, "Rectangle", makeRectangle, rectMethods), "prototype").object;
	addAccessor(script, rect, "left", rectGetPart<kLeft>, rectSetPart<kLeft>);
	addAccessor(script, rect, "top", rectGetPart<kTop>, rectSetPart<kTop>);
	addAccessor(script, rect, "right", rectGetPart<kRight>, rectSetPart<kRight>);
	addAccessor(script, rect, "bottom", rectGetPart<kBottom>, rectSetPart<kBottom>);
	addAccessor(script, rect, "topLeft", rectGetPart<kLeft | kTop>, rectSetPart<kLeft | kTop>);
	addAccessor(script, rect, "bottomRight", rectGetPart<kRight | kBottom>, rectSetPart<kRight | kBottom>);
	addAccessor(script, rect, "size", rectGetPart<kSize>, rectSetPart<kSize>);

	static const NativeMethod matrixMethods[] = {
		{ "clone", matrixClone },
		{ "concat", matrixConcat },
		{ "createBox", matrixCreateBox },
		{ "createGradientBox", matrixCreateGradientBox },
		{ "deltaTransformPoint", matrixDeltaTransformPoint },
		{ "identity", matrixIdentity },
		{ "invert", matrixInvert },
		{ "rotate", matrixRotate },
		{ "scale", matrixScale },
		{ "toString", matrixToString },
		{ "transformPoint", matrixTransformPoint },
		{ "translate", matrixTranslate },
		{ nullptr, nullptr }
	};

	addVisibleClass(script, package, "Matrix", makeMatrix, matrixMethods);

	static const NativeMethod colorMethods[] = { { "concat", colorsConcat }, { "toString", colorsToString }, { nullptr, nullptr } };
	static const Native getters[] = { colorsGet<0>, colorsGet<1>, colorsGet<2>, colorsGet<3>, colorsGet<4>, colorsGet<5>, colorsGet<6>, colorsGet<7> };
	static const Native setters[] = { colorsSet<0>, colorsSet<1>, colorsSet<2>, colorsSet<3>, colorsSet<4>, colorsSet<5>, colorsSet<6>, colorsSet<7> };
	Object *colors = script.get(addVisibleClass(script, package, "ColorTransform", makeColorTransform, colorMethods), "prototype").object;
	for (uint i = 0; i < ARRAYSIZE(colorNames); i++)
		addAccessor(script, colors, colorNames[i], getters[i], setters[i]);
	addAccessor(script, colors, "rgb", colorsGetRGB, colorsSetRGB);

	Object *transform = script.get(addVisibleClass(script, package, "Transform", makeTransform, nullptr), "prototype").object;
	addAccessor(script, transform, "matrix", transformGetMatrix, transformSetMatrix);
	addAccessor(script, transform, "concatenatedMatrix", transformGetConcatenatedMatrix);
	addAccessor(script, transform, "colorTransform", transformGetColors, transformSetColors);
	addAccessor(script, transform, "concatenatedColorTransform", transformGetConcatenatedColors);
	addAccessor(script, transform, "pixelBounds", transformGetPixelBounds);
}

} // End of namespace Flash

} // End of namespace Director
