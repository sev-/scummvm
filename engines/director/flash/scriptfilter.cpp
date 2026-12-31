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


#include "director/flash/raster.h"
#include "director/flash/script.h"

namespace Director {

namespace Flash {

// The package flash.filters of Flash 8+

enum FilterProperty {
	kDistance,
	kAngle,
	kColor,
	kAlpha,
	kShadowColor,
	kShadowAlpha,
	kBlurX,
	kBlurY,
	kStrength,
	kQuality,
	kInner,
	kKnockout,
	kHideObject,
	kType,
	kColors,
	kAlphas,
	kRatios,
	kMatrix,
	kMatrixX,
	kMatrixY,
	kKernel,
	kDivisor,
	kBias,
	kPreserveAlpha,
	kClamp,
	kMapBitmap,
	kMapPoint,
	kComponentX,
	kComponentY,
	kScaleX,
	kScaleY,
	kMode
};

static const char *const places[] = { "outer", "inner", "full" };
static const char *const modes[] = { "wrap", "clamp", "ignore", "color" };

void getItems(Script &script, const Value &array, Values &items) {
	const int kMaxItems = 65536;
	const int count = array.object ? CLIP<int>(script.toInt(script.get(array, "length")), 0, kMaxItems) : 0;
	for (int i = 0; i < count; i++)
		items.push_back(script.get(array, Common::String::format("%d", i)));
}

static double getAlpha(uint32 color) {
	return (color >> 24) / 255.0;
}

static void setColor(uint32 &color, uint32 value) {
	color = (color & 0xff000000) | (value & 0xffffff);
}

static void setAlpha(uint32 &color, double value) {
	color = (color & 0xffffff) | (uint32)limitPlace(MAX(value, 0.0) * 255, 255) << 24;
}

static double limitBlur(double value) {
	return value != value ? value : CLIP(value, 0.0, 255.0);
}

static Value getFilterProperty(Script &script, const Filter &filter, int property) {
	const PixelFilter &pixels = filter.pixels;
	switch (property) {
	case kDistance:
		return filter.distance;

	case kAngle:
		return filter.angle * 180 / M_PI;

	case kColor:
		return pixels.color & 0xffffff;

	case kAlpha:
		return getAlpha(pixels.color);

	case kShadowColor:
		return pixels.shadowColor & 0xffffff;

	case kShadowAlpha:
		return getAlpha(pixels.shadowColor);

	case kBlurX:
		return pixels.blurX;

	case kBlurY:
		return pixels.blurY;

	case kStrength:
		return pixels.strength;

	case kQuality:
		return pixels.quality;

	case kInner:
		return pixels.place == PixelFilter::kInner;

	case kKnockout:
		return pixels.isKnockout;

	case kHideObject:
		return pixels.isHidden;

	case kType:
		return places[pixels.place];

	case kDivisor:
		return pixels.divisor;

	case kBias:
		return pixels.bias;

	case kPreserveAlpha:
		return pixels.keepsAlpha;

	case kClamp:
		return pixels.isClamped;

	case kMatrixX:
		return pixels.kernelWidth;

	case kMatrixY:
		return pixels.kernelHeight;

	case kMapBitmap: {
		if (!filter.map)
			return Value();

		Object *bitmap = script.add(new BitmapObject(filter.map));
		bitmap->prototype = script.get(script.get(script.get(script.get(script._global, "flash"), "display"), "BitmapData"), "prototype").object;
		return Value(bitmap);
	}

	case kMapPoint: {
		Values args;
		args.push_back(filter.mapPlace.x);
		args.push_back(filter.mapPlace.y);
		return createFlash(script, "geom", "Point", args);
	}

	case kComponentX:
	case kComponentY:
		return filter.components[property - kComponentX];

	case kScaleX:
	case kScaleY:
		return (double)filter.sizes[property - kScaleX];

	case kMode:
		return modes[filter.mode];

	default:
		break;
	}

	ArrayObject *array = script.createArray();
	if (property == kMatrix) {
		for (double number : pixels.matrix)
			array->items.push_back(number);
	} else if (property == kKernel) {
		for (double number : pixels.kernel)
			array->items.push_back(number);
	} else {
		for (auto &stop : pixels.stops)
			array->items.push_back(property == kColors ? Value(stop.color & 0xffffff) : property == kAlphas ? Value(getAlpha(stop.color)) : Value(stop.ratio));
	}

	return Value(array);
}

// It only becomes larger
static void resizeKernel(PixelFilter &pixels) {
	pixels.kernel.resize(MAX<uint>(pixels.kernelWidth * pixels.kernelHeight, pixels.kernel.size()));
}

static void setFilterProperty(Script &script, Filter &filter, int property, const Value &value) {
	const int kMaxSize = 15;
	const uint kMaxStops = 16;
	PixelFilter &pixels = filter.pixels;
	switch (property) {
	case kDistance:
		filter.distance = script.toNumber(value);
		break;

	case kAngle:
		filter.angle = fmod(script.toNumber(value), 360) * M_PI / 180;
		break;

	case kColor:
		setColor(pixels.color, script.toInt(value));
		break;

	case kAlpha:
		setAlpha(pixels.color, script.toNumber(value));
		break;

	case kShadowColor:
		setColor(pixels.shadowColor, script.toInt(value));
		break;

	case kShadowAlpha:
		setAlpha(pixels.shadowColor, script.toNumber(value));
		break;

	case kBlurX:
		pixels.blurX = limitBlur(script.toNumber(value));
		break;

	case kBlurY:
		pixels.blurY = limitBlur(script.toNumber(value));
		break;

	case kStrength:
		pixels.strength = limitPlace(MAX(script.toNumber(value), 0.0) * 256, 255 * 256) / 256.0;
		break;

	case kQuality:
		pixels.quality = CLIP<int>(script.toInt(value), 0, kMaxSize);
		break;

	case kInner:
		pixels.place = script.toBoolean(value) ? PixelFilter::kInner : PixelFilter::kOuter;
		break;

	case kKnockout:
		pixels.isKnockout = script.toBoolean(value);
		break;

	case kHideObject:
		pixels.isHidden = script.toBoolean(value);
		break;

	case kType: {
		const Common::String name = script.toString(value);
		pixels.place = name == places[PixelFilter::kInner] ? PixelFilter::kInner : name == places[PixelFilter::kOuter] ? PixelFilter::kOuter : PixelFilter::kFull;
		break;
	}

	case kColors:
	case kAlphas:
	case kRatios: {
		// The colors say how many there are, the ratios can only take some away
		if (!value.object)
			break;

		Values items;
		getItems(script, value, items);
		if (property != kAlphas)
			pixels.stops.resize(MIN(items.size(), property == kColors ? kMaxStops : pixels.stops.size()));

		for (uint i = 0; i < pixels.stops.size(); i++) {
			PixelFilter::Stop &stop = pixels.stops[i];
			if (property == kColors) {
				setColor(stop.color, script.toInt(items[i]));
			} else if (property == kAlphas) {
				const double alpha = i < items.size() ? script.toNumber(items[i]) : 1;
				setAlpha(stop.color, alpha == alpha ? alpha + 0.5 / 255 : 1);
			} else {
				stop.ratio = CLIP<int>(script.toInt(items[i]), 0, 255);
			}
		}
		break;
	}

	case kMatrix:
	case kKernel: {
		if (!value.object)
			break;

		Values items;
		getItems(script, value, items);
		const uint size = property == kMatrix ? ARRAYSIZE(pixels.matrix) : pixels.kernel.size();
		for (uint i = 0; i < size; i++)
			(property == kMatrix ? pixels.matrix[i] : pixels.kernel[i]) = i < items.size() ? (float)script.toNumber(items[i]) : 0;
		break;
	}

	case kMatrixX:
		pixels.kernelWidth = CLIP<int>(script.toInt(value), 0, kMaxSize);
		resizeKernel(pixels);
		break;

	case kMatrixY:
		pixels.kernelHeight = CLIP<int>(script.toInt(value), 0, kMaxSize);
		resizeKernel(pixels);
		break;

	case kDivisor:
		pixels.divisor = (float)script.toNumber(value);
		break;

	case kBias:
		pixels.bias = (float)script.toNumber(value);
		break;

	case kPreserveAlpha:
		pixels.keepsAlpha = script.toBoolean(value);
		break;

	case kClamp:
		pixels.isClamped = script.toBoolean(value);
		break;

	case kMapBitmap:
		if (const BitmapObject *object = getBitmap(value))
			filter.map = object->bitmap;
		break;

	case kMapPoint:
		filter.mapPlace = value.object ? Common::Point32(script.toInt(script.get(value, "x")), script.toInt(script.get(value, "y"))) : Common::Point32();
		break;

	case kComponentX:
	case kComponentY:
		filter.components[property - kComponentX] = script.toInt(value);
		break;

	case kScaleX:
	case kScaleY: {
		const double number = script.toNumber(value);
		filter.sizes[property - kScaleX] = number == number ? CLIP(number, -65535.0, 65535.0) : 0;
		break;
	}

	case kMode: {
		const Common::String name = script.toString(value);
		filter.mode = Displacement::kWrap;
		for (int i = 0; i < ARRAYSIZE(modes); i++)
			if (name == modes[i])
				filter.mode = i;
		break;
	}

	default:
		break;
	}
}

static Filter *getFilter(const Value &value) {
	return value.object && value.object->kind == Object::kFilter ? &static_cast<FilterObject *>(value.object)->filter : nullptr;
}

template<int property>
static Value filterGet(Script &script, const Value &self, const Values &args) {
	const Filter *filter = getFilter(self);
	return filter ? getFilterProperty(script, *filter, property) : Value();
}

template<int property>
static Value filterSet(Script &script, const Value &self, const Values &args) {
	if (Filter *filter = getFilter(self))
		setFilterProperty(script, *filter, property, args.get(0));
	return Value();
}

struct FilterMember {
	const char *name;
	int property;
	Native getter, setter;
};

#define MEMBER(name, property) { name, property, filterGet<property>, filterSet<property> }

// In the order of the arguments of a new one
static const FilterMember shadowMembers[] = {
	MEMBER("distance", kDistance), MEMBER("angle", kAngle), MEMBER("color", kColor), MEMBER("alpha", kAlpha), MEMBER("blurX", kBlurX), MEMBER("blurY", kBlurY), MEMBER("strength", kStrength),
	MEMBER("quality", kQuality), MEMBER("inner", kInner), MEMBER("knockout", kKnockout), MEMBER("hideObject", kHideObject), { nullptr, 0, nullptr, nullptr }
};
static const FilterMember blurMembers[] = { MEMBER("blurX", kBlurX), MEMBER("blurY", kBlurY), MEMBER("quality", kQuality), { nullptr, 0, nullptr, nullptr } };
static const FilterMember glowMembers[] = {
	MEMBER("color", kColor), MEMBER("alpha", kAlpha), MEMBER("blurX", kBlurX), MEMBER("blurY", kBlurY), MEMBER("strength", kStrength), MEMBER("quality", kQuality),
	MEMBER("inner", kInner), MEMBER("knockout", kKnockout), { nullptr, 0, nullptr, nullptr }
};
static const FilterMember bevelMembers[] = {
	MEMBER("distance", kDistance), MEMBER("angle", kAngle), MEMBER("highlightColor", kColor), MEMBER("highlightAlpha", kAlpha), MEMBER("shadowColor", kShadowColor), MEMBER("shadowAlpha", kShadowAlpha),
	MEMBER("blurX", kBlurX), MEMBER("blurY", kBlurY), MEMBER("strength", kStrength), MEMBER("quality", kQuality), MEMBER("type", kType), MEMBER("knockout", kKnockout), { nullptr, 0, nullptr, nullptr }
};
static const FilterMember gradientMembers[] = {
	MEMBER("distance", kDistance), MEMBER("angle", kAngle), MEMBER("colors", kColors), MEMBER("alphas", kAlphas), MEMBER("ratios", kRatios), MEMBER("blurX", kBlurX), MEMBER("blurY", kBlurY),
	MEMBER("strength", kStrength), MEMBER("quality", kQuality), MEMBER("type", kType), MEMBER("knockout", kKnockout), { nullptr, 0, nullptr, nullptr }
};
static const FilterMember convolutionMembers[] = {
	MEMBER("matrixX", kMatrixX), MEMBER("matrixY", kMatrixY), MEMBER("matrix", kKernel), MEMBER("divisor", kDivisor), MEMBER("bias", kBias), MEMBER("preserveAlpha", kPreserveAlpha),
	MEMBER("clamp", kClamp), MEMBER("color", kColor), MEMBER("alpha", kAlpha), { nullptr, 0, nullptr, nullptr }
};
static const FilterMember matrixMembers[] = { MEMBER("matrix", kMatrix), { nullptr, 0, nullptr, nullptr } };
static const FilterMember displacementMembers[] = {
	MEMBER("mapBitmap", kMapBitmap), MEMBER("mapPoint", kMapPoint), MEMBER("componentX", kComponentX), MEMBER("componentY", kComponentY), MEMBER("scaleX", kScaleX), MEMBER("scaleY", kScaleY),
	MEMBER("mode", kMode), MEMBER("color", kColor), MEMBER("alpha", kAlpha), { nullptr, 0, nullptr, nullptr }
};

#undef MEMBER

static const struct {
	const char *name;
	const FilterMember *members;
} filterClasses[] = {	// As the types are numbered
	{ "DropShadowFilter", shadowMembers },
	{ "BlurFilter", blurMembers },
	{ "GlowFilter", glowMembers },
	{ "BevelFilter", bevelMembers },
	{ "GradientGlowFilter", gradientMembers },
	{ "ConvolutionFilter", convolutionMembers },
	{ "ColorMatrixFilter", matrixMembers },
	{ "GradientBevelFilter", gradientMembers },
	{ "DisplacementMapFilter", displacementMembers }
};

template<int type>
static Value makeFilter(Script &script, const Value &self, const Values &args) {
	Filter filter(type);
	PixelFilter &pixels = filter.pixels;
	pixels.blurX = pixels.blurY = type == Filter::kGlow ? 6 : 4;
	if (type == Filter::kGlow)
		pixels.strength = 2;
	if (type != Filter::kConvolution && type != Filter::kDisplacementMap)
		pixels.color = type == Filter::kGlow ? 0xffff0000 : type == Filter::kBevel ? 0xffffffff : 0xff000000;
	pixels.shadowColor = 0xff000000;

	if (type == Filter::kBevel || filter.isGradient())
		pixels.place = PixelFilter::kInner;
	if (filter.hasAngle()) {
		filter.angle = 0.785398163;		// 45 degrees
		filter.distance = 4;
	}

	const FilterMember *member = filterClasses[type].members;
	for (uint i = 0; i < args.size() && member->name; i++, member++)
		setFilterProperty(script, filter, member->property, args[i]);

	if (type == Filter::kConvolution && args.size() == 3) {
		pixels.divisor = 0;
		for (double number : pixels.kernel)
			pixels.divisor += number;
	}

	return Value(script.add(new FilterObject(filter)));
}

static Value filterClone(Script &script, const Value &self, const Values &args) {
	const Filter *filter = getFilter(self);
	if (!filter)
		return Value();
	Object *object = script.add(new FilterObject(*filter));
	object->prototype = self.object->prototype;
	return Value(object);
}

static Value makeNoFilter(Script &script, const Value &self, const Values &args) {
	return Value();
}

void readFilters(Script &script, const Value &array, Common::Array<Filter> &filters) {
	Values items;
	getItems(script, array, items);
	filters.clear();
	for (auto &item : items)
		if (const Filter *filter = getFilter(item))
			filters.push_back(*filter);
}

Value createFilters(Script &script, const Common::Array<Filter> &filters) {
	ArrayObject *array = script.createArray();
	const Value package = script.get(script.get(script._global, "flash"), "filters");
	for (auto &filter : filters) {
		Object *object = script.add(new FilterObject(filter));
		object->prototype = script.get(script.get(package, filterClasses[filter.type].name), "prototype").object;
		array->items.push_back(Value(object));
	}

	return Value(array);
}

void addFilters(Script &script, Object *package) {
	static const NativeMethod methods[] = { { "clone", filterClone }, { nullptr, nullptr } };
	Object *base = script.get(addClass(script, "BitmapFilter", makeNoFilter, methods, nullptr, package), "prototype").object;
	static const Native constructors[] = { makeFilter<0>, makeFilter<1>, makeFilter<2>, makeFilter<3>, makeFilter<4>, makeFilter<5>, makeFilter<6>, makeFilter<7>, makeFilter<8> };
	for (uint i = 0; i < ARRAYSIZE(filterClasses); i++) {
		Object *prototype = script.get(addClass(script, filterClasses[i].name, constructors[i], nullptr, nullptr, package), "prototype").object;
		prototype->prototype = base;
		for (const FilterMember *member = filterClasses[i].members; member->name; member++)
			addAccessor(script, prototype, member->name, member->getter, member->setter);
	}
}

} // End of namespace Flash

} // End of namespace Director
