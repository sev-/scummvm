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

#include "common/system.h"

#include "director/director.h"
#include "director/flash/edittext.h"
#include "director/flash/player.h"
#include "director/flash/script.h"

namespace Director {

namespace Flash {

// The classes for what can be seen and heard

const char *const clipProperties[] = {
	"_x", "_y", "_xscale", "_yscale", "_currentframe", "_totalframes", "_alpha", "_visible", "_width", "_height", "_rotation",
	"_target", "_framesloaded", "_name", "_droptarget", "_url", "_highquality", "_focusrect", "_soundbuftime", "_quality", "_xmouse", "_ymouse"
};

enum ClipProperty {
	kX, kY, kXScale, kYScale, kCurrentFrame, kTotalFrames, kAlpha, kVisible, kWidth, kHeight, kRotation,
	kTarget, kFramesLoaded, kName, kDropTarget, kURL, kHighQuality, kFocusRect, kSoundBufTime, kQuality, kXMouse, kYMouse
};

static int findClipProperty(const Script &script, const Common::String &name) {
	for (int i = 0; i < ARRAYSIZE(clipProperties); i++)
		if (Script::compareNames(name, clipProperties[i], script.isExact()))
			return i;
	return -1;
}

// Newer players have more classes and members, but only movies of their version see them
static bool isFlash8(const Script &script) {
	return g_director->getVersion() >= 1100 && script._version >= 8;
}

static double toPixels(double twips) {
	return twips / kTwips;
}

static int toTwips(double pixels) {
	return limitPlace(pixels * kTwips, 0x3ffffff);	// Cut, not rounded
}

// Texts

static const char *const textProperties[] = {
	"text", "htmlText", "html", "textColor", "textWidth", "textHeight", "autoSize", "wordWrap", "multiline", "border", "borderColor", "background",
	"backgroundColor", "selectable", "type", "maxChars", "password", "embedFonts", "scroll", "maxscroll", "bottomScroll", "hscroll", "maxhscroll", "variable", "length"
};

enum TextProperty {
	kText, kHTMLText, kHTML, kTextColor, kTextWidth, kTextHeight, kAutoSize, kWordWrap, kMultiline, kBorder, kBorderColor, kBackground,
	kBackgroundColor, kSelectable, kType, kMaxChars, kPassword, kEmbedFonts, kScroll, kMaxScroll, kBottomScroll, kHScroll, kMaxHScroll, kVariable, kLength
};

static int findTextProperty(const Script &script, const Common::String &name) {
	for (int i = 0; i < ARRAYSIZE(textProperties); i++)
		if (Script::compareNames(name, textProperties[i], script.isExact()))
			return i;
	return -1;
}

static const char *const autoSizes[] = { "none", "left", "center", "right" };

static bool getTextProperty(Script &script, TextField &field, const Common::String &name, Value &value) {
	const EditText &style = field._style;
	switch (findTextProperty(script, name)) {
	case kText:
		value = encodeText(script._version, field.getText());
		break;
	case kHTMLText:
		value = encodeText(script._version, style.isHTML ? field.getHTML() : field.getText());
		break;
	case kHTML:
		value = style.isHTML;
		break;
	case kTextColor:
		value = field.getFormat(0).color & 0xffffff;
		break;
	case kTextWidth:
		value = toPixels(field.getTextWidth());
		break;
	case kTextHeight:
		value = toPixels(field.getTextHeight());
		break;
	case kAutoSize:
		value = autoSizes[style.autoSize];
		break;
	case kWordWrap:
		value = style.isWrapped;
		break;
	case kMultiline:
		value = style.isMultiline;
		break;
	case kBorder:
		value = style.hasBorder;
		break;
	case kBorderColor:
		value = style.borderColor & 0xffffff;
		break;
	case kBackground:
		value = style.hasBackground;
		break;
	case kBackgroundColor:
		value = style.backgroundColor & 0xffffff;
		break;
	case kSelectable:
		value = style.isSelectable;
		break;
	case kType:
		value = style.isInput ? "input" : "dynamic";
		break;
	case kMaxChars:
		value = style.maxLength ? Value(style.maxLength) : Value(static_cast<Object *>(nullptr));
		break;
	case kPassword:
		value = style.isPassword;
		break;
	case kEmbedFonts:
		value = style.hasOutlines;
		break;
	case kScroll:
		field.layout();
		value = field._scroll;
		break;
	case kMaxScroll:
		field.layout();
		value = field.getMaxScroll();
		break;
	case kBottomScroll:
		value = field.getBottomLine();
		break;
	case kHScroll:
		field.layout();
		value = style.hasOutlines ? field._sideScroll : toPixels(field._sideScroll);
		break;
	case kMaxHScroll:
		value = toPixels(MAX<int>(field.getTextWidth() + 2 * TextField::kMargin - field.getBounds().width(), 0));
		break;
	case kVariable:
		value = style.variable.empty() ? Value(static_cast<Object *>(nullptr)) : Value(style.variable);
		break;
	case kLength:
		value = field.getText().size();
		break;
	default:
		return false;
	}

	return true;
}

static bool setTextProperty(Script &script, const Common::SharedPtr<Clip> &clip, const Common::String &name, const Value &value) {
	TextField &field = *clip->text;
	EditText &style = field._style;
	const uint32 color = 0xff000000 | (script.toInt(value) & 0xffffff);
	switch (findTextProperty(script, name)) {
	case kText:
		field.setText(decodeText(script._version, script.toString(value)));

		script._player.sendTextToVariable(clip);
		break;

	case kHTMLText:
		if (style.isHTML)
			field.setHTML(decodeText(script._version, script.toString(value)));
		else
			field.setText(decodeText(script._version, script.toString(value)));

		script._player.sendTextToVariable(clip);
		break;

	case kHTML:
		style.isHTML = script.toBoolean(value);
		break;

	case kTextColor: {
		TextFormat format = field._newFormat;
		format.color = color;
		field._newFormat = format;

		for (uint i = 0; i < field.getText().size(); i++) {
			format = field.getFormat(i);
			format.color = color;
			field.setFormat(i, format);
		}
		break;
	}

	case kAutoSize: {
		const Common::String mode = value.type == Value::kBoolean ? (value.number ? "left" : "none") : script.toString(value);
		style.autoSize = EditText::kNoAutoSize;
		for (int i = 0; i < ARRAYSIZE(autoSizes); i++)
			if (mode.equalsIgnoreCase(autoSizes[i]))
				style.autoSize = i;
		break;
	}

	case kWordWrap:
		style.isWrapped = script.toBoolean(value);
		break;

	case kMultiline:
		style.isMultiline = script.toBoolean(value);
		break;

	case kBorder:
		style.hasBorder = script.toBoolean(value);
		break;

	case kBorderColor:
		style.borderColor = color;
		break;

	case kBackground:
		style.hasBackground = script.toBoolean(value);
		break;

	case kBackgroundColor:
		style.backgroundColor = color;
		break;

	case kSelectable:
		style.isSelectable = script.toBoolean(value);
		break;

	case kType:
		style.isInput = script.toString(value).equalsIgnoreCase("input");
		break;

	case kMaxChars:
		style.maxLength = script.toInt(value);
		break;

	case kPassword:
		style.isPassword = script.toBoolean(value);
		break;

	case kEmbedFonts:
		style.hasOutlines = script.toBoolean(value);
		break;

	case kScroll:
		field.layout();
		field._scroll = CLIP<int>(script.toInt(value), 1, field.getMaxScroll());
		break;

	case kHScroll:
		field._sideScroll = MAX(style.hasOutlines ? script.toInt(value) : toTwips(script.toNumber(value)), 0);
		break;

	case kVariable:
		style.variable = value.isUndefined() ? "" : script.toString(value);
		script._player.bindText(clip, false);
		break;

	case kTextWidth:
	case kTextHeight:
	case kMaxScroll:
	case kBottomScroll:
	case kMaxHScroll:
	case kLength:
		break;

	default:
		return false;
	}

	field._isChanged = true;
	script._player._changes++;

	return true;
}

// Sprites, buttons and texts

bool getClipProperty(Script &script, const Common::SharedPtr<Clip> &clip, const Common::String &name, Value &value) {
	Player &player = script._player;
	if (clip->text && getTextProperty(script, *clip->text, name, value))
		return true;

	if (!name.hasPrefix("_")) {
		for (auto &child : clip->children) {
			if (Script::compareNames(child->name, name, script.isExact())) {
				// Shapes have no object, the sprite around them is meant
				value = Value(script.getClipObject(child->canHaveObject() && (script._version >= 6 || !child->text) ? child : clip));
				return true;
			}
		}

		return false;
	}

	if (Script::compareNames(name, "_root", script.isExact())) {
		value = Value(script.getClipObject(player.getRoot(*clip)));
		return true;
	}

	if (const Common::SharedPtr<Clip> level = player.findLevel(name, script.isExact())) {
		value = Value(script.getClipObject(level));
		return true;
	}

	if (Script::compareNames(name, "_lockroot", script.isExact()) && clip->frames) {
		value = clip->isRootLocked;
		return true;
	}

	if (Script::compareNames(name, "_parent", script.isExact())) {
		value = clip->parent ? Value(script.getClipObject(player.getShared(clip->parent))) : Value();
		return true;
	}

	if (Script::compareNames(name, "_global", script.isExact()) && script._version >= 6) {
		value = Value(script._global);
		return true;
	}

	const int property = findClipProperty(script, name);
	if (property >= 0 && clip->loading == Clip::kNoMovie) {
		value = Value();
		return true;
	}

	switch (property) {
	case kX:
	case kY: {
		Common::Point32 place(clip->matrix.x, clip->matrix.y);
		if (clip->text)
			place = Transform(clip->matrix).apply(Common::Point32(clip->text->getBounds().left, clip->text->getBounds().top), 0x3ffffff);
		value = toPixels(property == kX ? place.x : place.y);
		break;
	}

	case kXScale:
	case kYScale:
	case kRotation:
		clip->splitMatrix();
		value = property == kXScale ? clip->xScale : property == kYScale ? clip->yScale : clip->rotation;
		break;

	case kCurrentFrame:
		value = clip->frames ? Value(clip->loading == Clip::kCreated ? 0 : clip->frame + 1) : Value();
		break;

	case kTotalFrames:
	case kFramesLoaded:
		value = clip->frames ? Value(MAX<uint>(clip->frames->size(), clip->loading >= Clip::kUnloaded ? 0 : 1)) : Value();
		if (clip->loading >= Clip::kFailed && property == kFramesLoaded)
			value = -1;
		break;

	case kAlpha:
		value = clip->colors.factors[0] * 100 / 256.0;
		break;

	case kVisible:
		value = clip->isVisible;
		break;

	case kWidth:
	case kHeight: {
		const Common::Rect32 bounds = player.getClipBounds(*clip, clip->matrix);
		value = toPixels(property == kWidth ? bounds.width() : bounds.height());
		break;
	}

	case kTarget:
		value = player.getPath(clip, true);
		break;

	case kName:
		value = clip->parent || script._version >= 6 ? Value(clip->name) : Value();
		break;

	case kDropTarget:
		value = script._version < 6 ? Value() : Value(player.getDropTarget());
		break;

	case kURL: {
		const Clip *root = clip.get();
		while (root->parent && root->url.empty())
			root = root->parent;
		value = root->url.empty() ? player._url : root->url;
		break;
	}

	case kHighQuality:
		value = 1;
		break;

	case kFocusRect:
		value = script._version < 6 ? Value(1) : Value(static_cast<Object *>(nullptr));
		break;

	case kSoundBufTime:
		value = 5;
		break;

	case kQuality:
		value = "HIGH";
		break;

	case kXMouse:
	case kYMouse: {
		const Common::Point32 place = player.getMouse(*clip);
		value = toPixels(property == kXMouse ? place.x : place.y);
		break;
	}

	default:
		for (auto &child : clip->children) {
			if (Script::compareNames(child->name, name, script.isExact())) {
				value = Value(script.getClipObject(child));
				return true;
			}
		}

		return false;
	}

	return true;
}

// Percent to parts of 256. More than 16 bits wrap around
static int16 toColorFactor(double percent) {
	const double factor = trunc(percent * 2.56);
	return fabs(factor) <= 0x7fffffff ? (int16)(int)factor : 0;
}

bool setClipProperty(Script &script, const Common::SharedPtr<Clip> &clip, const Common::String &name, const Value &value) {
	Player &player = script._player;
	if (clip->text && setTextProperty(script, clip, name, value))
		return true;
	if (!name.hasPrefix("_"))
		return false;

	if (Script::compareNames(name, "_lockroot", script.isExact()) && clip->frames) {
		clip->isRootLocked = script.toBoolean(value);
		return true;
	}

	const int property = findClipProperty(script, name);
	if (property < 0)
		return false;

	const double number = script.toNumber(value);
	const bool isNumber = number == number && !value.isUndefined();
	switch (property) {
	case kX:
	case kY: {
		if (!isNumber)
			return true;

		int place = toTwips(number);
		if (clip->text) {
			const Common::Point32 corner = Transform(clip->matrix).apply(Common::Point32(clip->text->getBounds().left, clip->text->getBounds().top), 0x3ffffff);
			place -= property == kX ? corner.x - clip->matrix.x : corner.y - clip->matrix.y;
		}

		(property == kX ? clip->matrix.x : clip->matrix.y) = place;
		break;
	}

	case kXScale:
	case kYScale:
	case kRotation:
		if (!isNumber)
			return true;

		clip->splitMatrix();
		if (property == kRotation)
			clip->rotation = fmod(number, 360) > 180 ? fmod(number, 360) - 360 : fmod(number, 360) < -180 ? fmod(number, 360) + 360 : fmod(number, 360);
		else
			(property == kXScale ? clip->xScale : clip->yScale) = number;

		clip->joinMatrix();
		break;

	case kAlpha:
		if (!isNumber)
			return true;

		clip->colors.factors[0] = toColorFactor(number);
		break;

	case kVisible:
		clip->isVisible = value.type == Value::kString ? isNumber && number != 0 : script.toBoolean(value);
		break;

	case kWidth:
	case kHeight: {
		if (!isNumber || number < 0)
			return true;

		if (clip->text) {
			clip->text->setSize(property == kWidth ? toTwips(number) : -1, property == kHeight ? toTwips(number) : -1);
			break;
		}

		clip->splitMatrix();
		const Common::Rect32 bounds = player.getClipBounds(*clip, Transform(1, 0, 0, 1));
		const int size = property == kWidth ? bounds.width() : bounds.height();
		if (size <= 0)
			return true;

		(property == kWidth ? clip->xScale : clip->yScale) = toTwips(number) * 100.0 / size;
		clip->joinMatrix();
		break;
	}

	case kName:
		clip->name = script.toString(value);
		return true;

	default:	// They cannot be changed, or it has no effect
		return true;
	}

	clip->isScripted = true;
	player._changes++;

	return true;
}

static Common::SharedPtr<Clip> getSelf(Script &script, const Value &self) {
	return script.toClip(self);
}

static Value clipPlay(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self))
		script._player.setPlaying(clip, true);
	return Value();
}

static Value clipStop(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self))
		script._player.setPlaying(clip, false);
	return Value();
}

static void goTo(Script &script, const Value &self, const Value &place, bool isPlaying) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!clip || !clip->frames)
		return;

	const int frame = place.type == Value::kString ? script._player.findFrame(clip, place.string) : script.toInt(place) - 1;
	if (frame < 0)
		return;

	script._player.setPlaying(clip, isPlaying);
	script._player.goToFrame(clip, frame);
}

static Value clipGotoAndPlay(Script &script, const Value &self, const Values &args) {
	goTo(script, self, args.get(0), true);
	return Value();
}

static Value clipGotoAndStop(Script &script, const Value &self, const Values &args) {
	goTo(script, self, args.get(0), false);
	return Value();
}

static Value clipNextFrame(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	goTo(script, self, clip ? Value(clip->frame + 2) : Value(), false);
	return Value();
}

static Value clipPrevFrame(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	goTo(script, self, clip ? Value(MAX(clip->frame, 1)) : Value(), false);
	return Value();
}

static void copyProperties(Script &script, Object *target, const Value &source) {
	if (!target || !source.object)
		return;
	Common::StringArray names;
	script.listNames(source.object, names);
	for (uint i = names.size(); i > 0; i--)
		script.set(target, names[i - 1], script.get(source.object, names[i - 1]));
}

static Value clipAttachMovie(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!clip || args.size() < 3)
		return Value();

	const Common::String id = script.toString(args[0]);
	const Character *character = script._player.findExport(clip, id);
	if (!character) {
		warning("Flash::clipAttachMovie(): The movie has no %s", id.c_str());
		return Value();
	}

	const Common::SharedPtr<Clip> child = script._player.attach(clip, *character, script.toString(args[1]), script.toInt(args[2]), args.get(3));

	return child && script._version >= 6 ? Value(script.getClipObject(child)) : Value();
}

static Value clipCreateEmpty(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	static const Character empty(Character::kSprite);
	const Common::SharedPtr<Clip> child = clip && args.size() > 1 ? script._player.attach(clip, empty, script.toString(args[0]), script.toInt(args[1]), Value()) : Common::SharedPtr<Clip>();
	if (!child)
		return Value();
	child->loading = Clip::kCreated;
	return Value(script.getClipObject(child));
}

static Value clipCreateTextField(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!clip || args.size() < 6)
		return Value();

	static const Character empty(Character::kEditText);
	const Common::SharedPtr<Clip> child = script._player.attach(clip, empty, script.toString(args[0]), script.toInt(args[1]), Value());
	if (!child)
		return Value();

	child->matrix.x = toTwips(script.toNumber(args[2]));
	child->matrix.y = toTwips(script.toNumber(args[3]));
	child->text->setSize(toTwips(script.toNumber(args[4])), toTwips(script.toNumber(args[5])));

	return Value(script.getClipObject(child));
}

static Value clipDuplicate(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	const Common::SharedPtr<Clip> copy = clip ? script._player.duplicate(clip, script.toString(args.get(0)), script.toInt(args.get(1)) + kScriptDepth) : clip;
	if (!copy)
		return Value();
	copyProperties(script, script.getClipObject(copy), args.get(2));
	return Value(script.getClipObject(copy));
}

// shortcut: the variables for the address are not sent, a file has no use for them
static Value clipLoad(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (clip && clip->frames)
		script._player.startLoading(clip, 0, script.toFileName(script.toString(args.get(0)), false));
	return Value();
}

static Value clipUnload(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (clip && clip->frames)
		script._player.startLoading(clip, 0, "");
	return Value();
}

static Value clipRemove(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self))
		script._player.removeClip(clip);
	return Value();
}

static Value clipGetDepth(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip ? Value(clip->depth - kScriptDepth) : Value();
}

static Value clipGetNextHighestDepth(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip ? Value(clip->children.empty() ? 0 : MAX(clip->children.back()->depth - kScriptDepth + 1, 0)) : Value();
}

static Value clipGetInstanceAtDepth(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	const int depth = script.toInt(args.get(0)) + kScriptDepth;
	for (uint i = 0; clip && i < clip->children.size(); i++)
		if (clip->children[i]->depth == depth)
			return Value(script.getClipObject(clip->children[i]->canHaveObject() ? clip->children[i] : clip));
	return Value();
}

// A path begins at the clip itself
static Common::SharedPtr<Clip> getOther(Script &script, const Common::SharedPtr<Clip> &clip, const Value &value) {
	return value.type == Value::kString ? script._player.findClip(clip, value.string) : value.type == Value::kObject ? script.toClip(value) : Common::SharedPtr<Clip>();
}

// Bitmaps know pixels, their matrix here twips
static Common::SWFMatrix scaleToTwips(Common::SWFMatrix matrix) {
	matrix.scaleX *= kTwips;
	matrix.skewX *= kTwips;
	matrix.skewY *= kTwips;
	matrix.scaleY *= kTwips;
	return matrix;
}

static int findName(Script &script, const Value &value, const char *const *names, int count, int other = 0) {
	const Common::String name = script.toString(value);
	for (int i = 0; i < count; i++)
		if (name == names[i])
			return i;
	return other;
}

static Value clipAttachBitmap(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	const BitmapObject *object = getBitmap(args.get(0));
	if (!clip || !object || args.size() < 2)
		return Value();

	static const Character nothing;
	const Common::SharedPtr<Clip> child = script._player.attach(clip, nothing, "", script.toInt(args[1]), Value());
	if (!child)
		return Value();

	Drawing *drawing = new Drawing();
	child->drawing.reset(drawing);
	drawing->bitmaps.push_back(object->bitmap);
	drawing->hasBounds = true;
	drawing->shape.bounds = drawing->edgeBounds = Common::Rect32(object->bitmap->width * kTwips, object->bitmap->height * kTwips);

	static const char *const snappings[] = { "never", "auto", "always" };
	drawing->snapping = (Drawing::Snapping)findName(script, args.get(2), snappings, ARRAYSIZE(snappings), Drawing::kSnapUnscaled);
	Common::SWFFillStyle style;
	style.type = script.toBoolean(args.get(3)) ? Common::SWFFillStyle::kClippedBitmap : Common::SWFFillStyle::kClippedHardBitmap;
	style.matrix = scaleToTwips(style.matrix);

	Common::SWFPath path;
	path.fill1 = 1;
	const Common::Rect32 &bounds = drawing->shape.bounds;
	const Common::Point32 corners[] = { Common::Point32(bounds.right, 0), Common::Point32(bounds.right, bounds.bottom), Common::Point32(0, bounds.bottom), Common::Point32() };
	for (auto &corner : corners) {
		Common::SWFEdge edge;
		edge.to = corner;
		path.edges.push_back(edge);
	}

	Common::SWFShapeLayer layer;
	layer.fills.push_back(style);
	layer.paths.push_back(path);
	drawing->shape.layers.push_back(layer);

	return Value();
}

static Value clipSwapDepths(Script &script, const Value &self, const Values &args) {
	Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!clip || args.empty())
		return Value();

	Common::SharedPtr<Clip> other = getOther(script, clip, args[0]);

	// The original looks for levels by their name. Since Director 9 it finds the one which has that depth now
	const bool isOld = g_director->getVersion() < 900;
	if (!clip->parent && !isOld)
		clip = script._player.findLevel(script._player.getPath(clip, false), true);
	if (other && !other->parent && args[0].object && !isOld)
		other = script._player.findLevel(script._player.getPath(other, false), true);
	if (!clip)
		return Value();

	if (other && other->parent == clip->parent)
		script._player.changeDepth(clip, other->depth);
	else if (!other && args[0].type == Value::kNumber)
		script._player.changeDepth(clip, script.toInt(args[0]) + kScriptDepth);

	return Value();
}

static Value clipSetMask(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self), mask = args.get(0).object ? script.toClip(args[0]) : Common::SharedPtr<Clip>();
	if (!clip)
		return false;
	if (clip->mask)
		clip->mask->isMask = false;
	clip->mask = mask;

	if (mask)
		mask->isMask = true;
	script._player._changes++;

	return true;
}

static Value makeRectObject(Script &script, const Common::Rect32 &rect) {
	Object *object = script.createObject();
	script.set(object, "yMax", toPixels(rect.bottom));
	script.set(object, "yMin", toPixels(rect.top));
	script.set(object, "xMax", toPixels(rect.right));
	script.set(object, "xMin", toPixels(rect.left));
	return Value(object);
}

template<bool hasLines>
static Value clipGetBounds(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self), space = args.empty() ? clip : script.toClip(args[0]);
	if (!clip || !space)
		return Value();

	Transform transform = script._player.getGlobalTransform(*clip);
	transform.concat(script._player.getGlobalTransform(*space).getInverse());
	const Common::Rect32 bounds = script._player.getClipBounds(*clip, clip == space ? Transform() : transform, hasLines);
	const int nothing = 0x7ffffff;
	return makeRectObject(script, (isFlash8(script) ? bounds == Common::Rect32() : bounds.isEmpty()) ? Common::Rect32(nothing, nothing, nothing, nothing) : bounds);
}

static void convertPoint(Script &script, const Value &self, const Value &point, bool isToGlobal) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!clip || !point.object)
		return;
	const Transform global = script._player.getGlobalTransform(*clip), transform = isToGlobal ? global : global.getInverse();
	const Common::Point32 place = transform.apply(Common::Point32(toTwips(script.toNumber(script.get(point, "x"))), toTwips(script.toNumber(script.get(point, "y")))), 0x3ffffff);
	script.set(point.object, "x", toPixels(place.x));
	script.set(point.object, "y", toPixels(place.y));
}

static Value clipLocalToGlobal(Script &script, const Value &self, const Values &args) {
	convertPoint(script, self, args.get(0), true);
	return Value();
}

static Value clipGlobalToLocal(Script &script, const Value &self, const Values &args) {
	convertPoint(script, self, args.get(0), false);
	return Value();
}

static Value clipHitTest(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!clip)
		return false;

	Player &player = script._player;
	const Common::Rect32 bounds = player.getClipBounds(*clip, player.getGlobalTransform(*clip));
	if (args.size() >= 2) {
		const Common::Point32 place(toTwips(script.toNumber(args[0])), toTwips(script.toNumber(args[1])));
		return bounds.contains(place) && (!script.toBoolean(args.get(2)) || player.isClipAt(clip, place));
	}

	const Common::SharedPtr<Clip> other = getOther(script, clip, args.get(0));

	return other && bounds.intersects(player.getClipBounds(*other, player.getGlobalTransform(*other)));
}

static Value clipStartDrag(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	const Common::Rect32 limits = args.size() < 5 ? Common::Rect32() : Player::makeRect(script.toNumber(args[1]), script.toNumber(args[2]), script.toNumber(args[3]), script.toNumber(args[4]));
	if (clip)
		script._player.startDrag(clip, script.toBoolean(args.get(0)), args.size() < 5 ? nullptr : &limits);
	return Value();
}

static Value clipStopDrag(Script &script, const Value &self, const Values &args) {
	script._player.stopDrag();
	return Value();
}

static Value clipGetURL(Script &script, const Value &self, const Values &args) {
	script._player.openLink(script.toString(args.get(0)), args.get(1).type ? script.toString(args[1]) : Common::String());
	return Value();
}

template<bool isTotal>
static Value clipGetBytes(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!clip || !clip->frames)
		return Value();
	if (clip != script._player.getMain() && !clip->movie)
		return isTotal && clip->loading >= Clip::kFailed ? Value(-1) : Value(clip->character && clip->loading <= Clip::kCreated ? clip->character->size : 0);
	return script._player.getMovie(*clip)._size;
}

static Value clipGetVersion(Script &script, const Value &self, const Values &args) {
	// Only of loaded ones and what is in them
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	const Movie *movie = clip && clip->loading < Clip::kFailed ? &script._player.getMovie(*clip) : nullptr;
	return movie && movie != &script._player.getMovie() && movie->_version != Movie::kPictureVersion ? movie->_version : -1;
}

// The target of a loader is a clip, its path or the number of a level
static bool getLoaderTarget(Script &script, const Value &value, Common::SharedPtr<Clip> &clip, int &level) {
	level = value.type == Value::kNumber ? script.toInt(value) : -1;
	clip = level >= 0 ? script._player.findLevel(Common::String::format("_level%d", level), true) : value.type ? script.toClip(value) : Common::SharedPtr<Clip>();
	return level >= 0 || (clip && clip->frames);
}

static Value makeLoader(Script &script, const Value &self, const Values &args) {
	if (!self.object)
		return Value();
	addBroadcaster(script, self.object);
	Values listener;
	listener.push_back(self);
	script.callMethod(self, "addListener", listener);
	return Value();
}

static Value loaderLoad(Script &script, const Value &self, const Values &args) {
	if (args.size() < 2)
		return Value();

	Common::SharedPtr<Clip> clip;
	int level;
	if (args[0].type != Value::kString || !getLoaderTarget(script, args[1], clip, level))
		return false;

	script._player.startLoading(clip, level, script.toString(args[0]), false, self.object);
	return true;
}

static Value loaderUnload(Script &script, const Value &self, const Values &args) {
	Common::SharedPtr<Clip> clip;
	int level;
	if (!getLoaderTarget(script, args.get(0), clip, level))
		return false;
	script._player.startLoading(clip, level, "");
	return true;
}

static Value loaderGetProgress(Script &script, const Value &self, const Values &args) {
	Common::SharedPtr<Clip> clip;
	int level;
	const bool hasTarget = getLoaderTarget(script, args.get(0), clip, level) && clip;
	if (!hasTarget && args.get(0).type != Value::kString && args.get(0).type != Value::kNumber)
		return Value();

	Object *progress = script.createObject();
	if (!hasTarget)
		return Value(progress);

	const Value target(script.getClipObject(clip));
	progress->set("bytesLoaded", MAX(clipGetBytes<false>(script, target, Values()).number, 0.0), 0);
	progress->set("bytesTotal", MAX(clipGetBytes<true>(script, target, Values()).number, 0.0), 0);

	return Value(progress);
}

static Value clipLoadVariables(Script &script, const Value &self, const Values &args) {
	if (self.object && self.object->kind == Object::kClip)
		script.startLoading(self, script.toString(args.get(0)));
	return Value();
}

static Value missing(Script &script, const Value &self, const Values &args) {
	warning("STUB: Flash::missing(): A method for files or the network does nothing");
	return Value();
}

static Value systemSetClipboard(Script &script, const Value &self, const Values &args) {
	const Common::U32String text = decodeText(script._version, script.toString(args.get(0)));
	if (args.size() == 1 && !text.empty())
		g_system->setTextInClipboard(text);
	return Value();
}

// Drawing

static Common::SWFShape *getDrawing(Script &script, const Value &self) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!clip || !clip->frames)
		return nullptr;

	if (!clip->drawing) {
		clip->drawing.reset(new Drawing());
		clip->drawing->isFlash8 = isFlash8(script);
		clip->drawing->shape.layers.push_back(Common::SWFShapeLayer());
	}

	script._player._changes++;

	return &clip->drawing->shape;
}

static uint32 getColor(Script &script, const Value &color, const Value &alpha) {
	return (script.toInt(color) & 0xffffff) | (uint32)(alpha.type ? CLIP<double>(script.toNumber(alpha), 0, 100) * 255 / 100 : 255) << 24;
}

static void addPath(Drawing &drawing) {
	Common::SWFPath path;
	path.fill1 = drawing.fill;
	path.line = drawing.line;
	path.from = drawing.place;
	drawing.shape.layers.back().paths.push_back(path);
}

static void growBounds(Common::Rect32 &bounds, const Common::Rect32 &area, bool isFirst) {
	bounds = isFirst ? area : Common::Rect32(MIN(bounds.left, area.left), MIN(bounds.top, area.top), MAX(bounds.right, area.right), MAX(bounds.bottom, area.bottom));
}

// Where a curve turns in one direction, or its end
static int getTurn(int from, int control, int to) {
	const int64 before = (int64)from - control, after = (int64)to - control;
	return before * after > 0 ? control + before * after / (before + after) : to;
}

static void addEdge(Drawing &drawing, const Common::SWFEdge &edge) {
	Common::SWFShapeLayer &layer = drawing.shape.layers.back();
	if (layer.paths.empty() || drawing.isMoved)
		addPath(drawing);

	drawing.isMoved = false;
	layer.paths.back().edges.push_back(edge);
	const int width = (drawing.line ? layer.lines[drawing.line - 1].width : 0) / (drawing.isFlash8 ? 2 : 1);
	Common::Point32 control = edge.isCurve ? edge.control : edge.to;
	if (drawing.isFlash8)
		control = Common::Point32(getTurn(drawing.place.x, control.x, edge.to.x), getTurn(drawing.place.y, control.y, edge.to.y));

	const Common::Point32 points[] = { drawing.place, edge.to, control };
	for (auto &point : points) {
		growBounds(drawing.shape.bounds, Common::Rect32(point.x - width, point.y - width, point.x + width, point.y + width), !drawing.hasBounds);
		growBounds(drawing.edgeBounds, Common::Rect32(point.x, point.y, point.x, point.y), !drawing.hasBounds);
		drawing.hasBounds = true;
	}

	drawing.place = edge.to;
}

// Ends the fill, it goes back to where it began
static void closeFill(Drawing &drawing) {
	if (drawing.fill && drawing.place != drawing.start) {
		Common::SWFEdge edge;
		edge.to = drawing.start;

		const uint line = drawing.line;
		drawing.line = 0;
		drawing.isMoved = true;
		addEdge(drawing, edge);
		drawing.line = line;
	}

	drawing.fill = 0;
	drawing.isMoved = true;
}

static void beginFill(Script &script, const Value &self, const Common::SWFFillStyle &style) {
	if (!getDrawing(script, self))
		return;

	Drawing &drawing = *getSelf(script, self)->drawing;
	closeFill(drawing);

	// It covers what was drawn before, so it needs a layer of its own
	Common::SWFShapeLayer layer;
	if (drawing.line)
		layer.lines.push_back(drawing.shape.layers.back().lines[drawing.line - 1]);

	drawing.line = layer.lines.size();
	layer.fills.push_back(style);
	drawing.shape.layers.push_back(layer);
	drawing.fill = 1;
	drawing.start = drawing.place;
}

static Value clipBeginFill(Script &script, const Value &self, const Values &args) {
	Common::SWFFillStyle style;
	style.color = getColor(script, args.get(0), args.get(1));
	beginFill(script, self, style);
	return Value();
}

static Common::SWFFillStyle readGradient(Script &script, const Values &args) {
	Common::SWFFillStyle style;
	style.type = script.toString(args.get(0)).equalsIgnoreCase("radial") ? Common::SWFFillStyle::kRadialGradient : Common::SWFFillStyle::kLinearGradient;
	int count = CLIP<int>(script.toInt(script.get(args.get(1), "length")), 0, isFlash8(script) ? 256 : 15);
	if (isFlash8(script) && (count != script.toInt(script.get(args.get(2), "length")) || count != script.toInt(script.get(args.get(3), "length"))))
		count = 0;

	for (int i = 0; i < count; i++) {
		const Common::String index = Common::String::format("%d", i);
		Common::SWFGradientStop stop;
		stop.color = getColor(script, script.get(args[1], index), script.get(args.get(2), index));
		stop.ratio = script.toInt(script.get(args.get(3), index));
		style.stops.push_back(stop);
	}

	const Value matrix = args.get(4);
	const auto number = [&](const char *name) { return script.toNumber(script.get(matrix, name)); };
	if (script.toString(script.get(matrix, "matrixType")) == "box") {
		const double angle = script.get(matrix, "r").type ? number("r") : 0, width = number("w") * kTwips / 32768, height = number("h") * kTwips / 32768;
		style.matrix.scaleX = cos(angle) * width;
		style.matrix.skewX = sin(angle) * height;
		style.matrix.skewY = -sin(angle) * width;
		style.matrix.scaleY = cos(angle) * height;
		style.matrix.x = toTwips(number("x") + number("w") / 2);
		style.matrix.y = toTwips(number("y") + number("h") / 2);
	} else if (!isFlash8(script) || !readMatrix(script, matrix, style.matrix)) {
		style.matrix.scaleX = number("a") / 32768 * kTwips;
		style.matrix.skewX = number("b") / 32768 * kTwips;
		style.matrix.skewY = number("d") / 32768 * kTwips;
		style.matrix.scaleY = number("e") / 32768 * kTwips;
		style.matrix.x = toTwips(number("g"));
		style.matrix.y = toTwips(number("h"));
	}

	if (isFlash8(script)) {
		static const char *const spreads[] = { "pad", "reflect", "repeat" };
		style.spread = findName(script, args.get(5), spreads, ARRAYSIZE(spreads));
		style.isLinearRGB = script.toString(args.get(6)) == "linearRGB";

		if (args.size() > 7 && style.type == Common::SWFFillStyle::kRadialGradient) {
			style.type = Common::SWFFillStyle::kFocalGradient;
			style.focus = script.toNumber(args[7]);
		}
	}

	return style;
}

static Value clipBeginGradientFill(Script &script, const Value &self, const Values &args) {
	const Common::SWFFillStyle style = readGradient(script, args);
	if (!isFlash8(script) || !style.stops.empty())
		beginFill(script, self, style);
	else if (getDrawing(script, self))
		closeFill(*getSelf(script, self)->drawing);
	return Value();
}

static Value clipBeginBitmapFill(Script &script, const Value &self, const Values &args) {
	const BitmapObject *object = getBitmap(args.get(0));
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	if (!object || !getDrawing(script, self))
		return Value();

	Common::SWFFillStyle style;
	Common::SWFMatrix matrix;
	readMatrix(script, args.get(1), matrix);
	style.matrix = scaleToTwips(matrix);

	const bool isClipped = args.size() > 2 && !script.toBoolean(args[2]), isSmooth = script.toBoolean(args.get(3));
	style.type = isSmooth ? (isClipped ? Common::SWFFillStyle::kClippedBitmap : Common::SWFFillStyle::kRepeatedBitmap) : isClipped ? Common::SWFFillStyle::kClippedHardBitmap : Common::SWFFillStyle::kRepeatedHardBitmap;
	style.bitmapId = clip->drawing->bitmaps.size();
	clip->drawing->bitmaps.push_back(object->bitmap);
	beginFill(script, self, style);

	return Value();
}

// The last line style gets the gradient instead of its color
static Value clipLineGradientStyle(Script &script, const Value &self, const Values &args) {
	if (!getDrawing(script, self))
		return Value();

	Drawing &drawing = *getSelf(script, self)->drawing;
	if (!drawing.line)
		return Value();

	Common::SWFShapeLayer &layer = drawing.shape.layers.back();
	Common::SWFLineStyle style = layer.lines[drawing.line - 1];
	style.hasFill = true;
	style.fill = readGradient(script, args);
	layer.lines.push_back(style);
	drawing.line = layer.lines.size();
	drawing.isMoved = true;

	return Value();
}

static Value clipEndFill(Script &script, const Value &self, const Values &args) {
	if (getDrawing(script, self))
		closeFill(*getSelf(script, self)->drawing);
	return Value();
}

static Value clipLineStyle(Script &script, const Value &self, const Values &args) {
	Common::SWFShape *shape = getDrawing(script, self);
	if (!shape)
		return Value();

	Drawing &drawing = *getSelf(script, self)->drawing;
	drawing.isMoved = true;
	drawing.line = 0;
	const bool hasWidth = args.get(0).type != Value::kUndefined;
	if (!hasWidth && (args.size() < 2 || !isFlash8(script)))
		return Value();

	Common::SWFLineStyle style;
	style.width = hasWidth ? CLIP<double>(script.toNumber(args[0]), 0, 255) * kTwips : kTwips;
	style.color = getColor(script, args.get(1), args.get(2));

	if (isFlash8(script)) {
		static const char *const scales[] = { "normal", "none", "vertical", "horizontal" };
		static const char *const caps[] = { "round", "none", "square" };
		static const char *const joins[] = { "round", "bevel", "miter" };
		static const int scaleFlags[] = { 0, Common::SWFLineStyle::kNoVerticalScale | Common::SWFLineStyle::kNoHorizontalScale, Common::SWFLineStyle::kNoVerticalScale, Common::SWFLineStyle::kNoHorizontalScale };
		style.flags = scaleFlags[findName(script, args.get(4), scales, ARRAYSIZE(scales))] | (script.toBoolean(args.get(3)) ? Common::SWFLineStyle::kPixelHinting : 0);
		style.startCap = style.endCap = findName(script, args.get(5), caps, ARRAYSIZE(caps));
		style.join = findName(script, args.get(6), joins, ARRAYSIZE(joins));
		style.miterLimit = args.size() > 7 ? CLIP(script.toNumber(args[7]), 1.0, 255.0) : 3;
	}

	Common::SWFShapeLayer &layer = shape->layers.back();
	layer.lines.push_back(style);
	drawing.line = layer.lines.size();

	return Value();
}

static Common::Point32 getPoint(Script &script, const Values &args, uint index) {
	return Common::Point32(toTwips(script.toNumber(args.get(index))), toTwips(script.toNumber(args.get(index + 1))));
}

static Value clipMoveTo(Script &script, const Value &self, const Values &args) {
	if (getDrawing(script, self)) {
		Drawing &drawing = *getSelf(script, self)->drawing;
		const uint fill = drawing.fill;
		if (fill)
			closeFill(drawing);

		drawing.fill = fill;
		drawing.place = drawing.start = getPoint(script, args, 0);
		drawing.isMoved = true;
	}

	return Value();
}

static Value clipLineTo(Script &script, const Value &self, const Values &args) {
	if (getDrawing(script, self)) {
		Common::SWFEdge edge;
		edge.to = getPoint(script, args, 0);
		addEdge(*getSelf(script, self)->drawing, edge);
	}
	return Value();
}

static Value clipCurveTo(Script &script, const Value &self, const Values &args) {
	if (getDrawing(script, self)) {
		Common::SWFEdge edge;
		edge.isCurve = true;
		edge.control = getPoint(script, args, 0);
		edge.to = getPoint(script, args, 2);
		addEdge(*getSelf(script, self)->drawing, edge);
	}

	return Value();
}

static Value clipClear(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self))
		clip->drawing.reset();
	script._player._changes++;
	return Value();
}

static Value makeNothing(Script &script, const Value &self, const Values &args) {
	return Value();
}

// Formats of texts are plain objects, nulls are no part of them

static Value makeTextFormat(Script &script, const Value &self, const Values &args) {
	static const char *const names[] = { "font", "size", "color", "bold", "italic", "underline", "url", "target", "align", "leftMargin", "rightMargin", "indent", "leading" };
	for (uint i = 0; i < ARRAYSIZE(names) && self.object; i++)
		script.set(self.object, names[i], args.get(i).isUndefined() ? Value(static_cast<Object *>(nullptr)) : args[i]);
	return Value();
}

static const char *const alignments[] = { "left", "right", "center", "justify" };

static void readFormat(Script &script, const Value &source, TextFormat &format) {
	const auto takeTwips = [&](const char *name, int &value) {
		const Value number = script.get(source, name);
		if (!number.isUndefined())
			value = toTwips(script.toNumber(number));
	};

	const auto takeFlag = [&](const char *name, bool &value) {
		const Value flag = script.get(source, name);
		if (!flag.isUndefined())
			value = script.toBoolean(flag);
	};

	const Value font = script.get(source, "font"), color = script.get(source, "color"), align = script.get(source, "align"), url = script.get(source, "url");
	if (!font.isUndefined())
		format.fontName = script.toString(font);
	if (!color.isUndefined())
		format.color = 0xff000000 | (script.toInt(color) & 0xffffff);
	if (!url.isUndefined())
		format.url = script.toString(url);
	for (int i = 0; i < 4; i++)
		if (!align.isUndefined() && script.toString(align).equalsIgnoreCase(alignments[i]))
			format.align = i;

	takeTwips("size", format.height);
	takeTwips("leftMargin", format.leftMargin);
	takeTwips("rightMargin", format.rightMargin);
	takeTwips("indent", format.indent);
	takeTwips("leading", format.leading);
	takeTwips("letterSpacing", format.letterSpacing);

	takeFlag("bold", format.isBold);
	takeFlag("italic", format.isItalic);
	takeFlag("underline", format.isUnderlined);
}

static Value writeFormat(Script &script, const TextFormat &format) {
	Object *object = script.createObject("TextFormat");
	script.set(object, "font", format.fontName);
	script.set(object, "size", toPixels(format.height));
	script.set(object, "color", format.color & 0xffffff);
	script.set(object, "bold", format.isBold);
	script.set(object, "italic", format.isItalic);
	script.set(object, "underline", format.isUnderlined);
	script.set(object, "url", format.url);
	script.set(object, "target", "");
	script.set(object, "align", alignments[format.align & 3]);
	script.set(object, "leftMargin", toPixels(format.leftMargin));
	script.set(object, "rightMargin", toPixels(format.rightMargin));
	script.set(object, "indent", toPixels(format.indent));
	script.set(object, "leading", toPixels(format.leading));
	script.set(object, "letterSpacing", toPixels(format.letterSpacing));

	return Value(object);
}

static Value formatGetTextExtent(Script &script, const Value &self, const Values &args) {
	EditText style;
	readFormat(script, self, style.format);
	style.isMultiline = true;
	style.isWrapped = args.get(1).type != Value::kUndefined;
	style.bounds.right = style.isWrapped ? toTwips(script.toNumber(args[1])) : 0;

	TextField field(script._player.getMovie(*script.getTarget()), style);
	field.setText(decodeText(script._version, script.toString(args.get(0))));
	Object *object = script.createObject();
	script.set(object, "width", toPixels(field.getTextWidth()));
	script.set(object, "height", toPixels(field.getTextHeight()));
	script.set(object, "textFieldWidth", toPixels(field.getTextWidth() + 2 * TextField::kMargin));
	script.set(object, "textFieldHeight", toPixels(field.getTextHeight() + 2 * TextField::kMargin));

	return Value(object);
}

static TextField *getField(Script &script, const Value &self) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip ? clip->text.get() : nullptr;
}

static Value textSetFormat(Script &script, const Value &self, const Values &args) {
	TextField *field = getField(script, self);
	if (!field || args.empty())
		return Value();

	const uint size = field->getText().size();
	const uint start = args.size() > 1 ? MAX(script.toInt(args[0]), 0) : 0, end = args.size() > 2 ? MAX(script.toInt(args[1]), 0) : args.size() > 1 ? start + 1 : size;
	for (uint i = start; i < end && i < size; i++) {
		TextFormat format = field->getFormat(i);
		readFormat(script, args.back(), format);
		field->setFormat(i, format);
	}

	script._player._changes++;

	return Value();
}

static Value textSetNewFormat(Script &script, const Value &self, const Values &args) {
	if (TextField *field = getField(script, self))
		readFormat(script, args.get(0), field->_newFormat);
	return Value();
}

static Value textGetFormat(Script &script, const Value &self, const Values &args) {
	const TextField *field = getField(script, self);
	if (!field)
		return Value();

	const int size = field->getText().size(), start = args.empty() ? 0 : CLIP(script.toInt(args[0]), 0, size);
	const int end = args.size() > 1 ? CLIP(script.toInt(args[1]), start, size) : args.empty() ? size : start + 1;
	const TextFormat &first = field->getFormat(start);
	const Value format = writeFormat(script, first);

	// What is not the same everywhere is not told
	for (int i = start + 1; i < end; i++) {
		const Value other = writeFormat(script, field->getFormat(i));
		Common::StringArray names;
		script.listNames(other.object, names);
		for (auto &name : names)
			if (!script.isEqual(script.get(format, name), script.get(other, name)))
				script.set(format.object, name, Value(static_cast<Object *>(nullptr)));
	}

	return format;
}

static Value textGetNewFormat(Script &script, const Value &self, const Values &args) {
	const TextField *field = getField(script, self);
	return field ? writeFormat(script, field->_newFormat) : Value();
}

static Value textReplace(Script &script, const Value &self, const Values &args) {
	TextField *field = getField(script, self);
	if (!field || args.size() < 3)
		return Value();
	field->replace(MAX(script.toInt(args[0]), 0), MAX(script.toInt(args[1]), 0), decodeText(script._version, script.toString(args[2])));
	script._player.sendTextToVariable(getSelf(script, self));
	script._player._changes++;
	return Value();
}

// Colors

static Common::SharedPtr<Clip> getTarget(Script &script, const Value &self) {
	if (!self.object || (self.object->kind != Object::kColor && self.object->kind != Object::kSound))
		return Common::SharedPtr<Clip>();
	const Common::String &path = static_cast<TargetObject *>(self.object)->path;
	return path.empty() ? Common::SharedPtr<Clip>() : script.toClip(path, true);
}

static Value makeColor(Script &script, const Value &self, const Values &args) {
	TargetObject *color = script.add(new TargetObject(Object::kColor));
	if (!args.get(0).isUndefined())
		color->path = script.toString(args[0]);
	color->set("target", args.get(0).isUndefined() ? Value() : Value(color->path), Property::kHidden | Property::kReadOnly);
	return Value(color);
}

static const char *const colorParts[4][2] = { { "aa", "ab" }, { "ra", "rb" }, { "ga", "gb" }, { "ba", "bb" } };

static Value colorSetTransform(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getTarget(script, self);
	if (!clip || !args.get(0).object)
		return Value();

	for (int i = 0; i < 4; i++) {
		const Value factor = script.get(args[0], colorParts[i][0]), sum = script.get(args[0], colorParts[i][1]);
		if (factor.type)
			clip->colors.factors[i] = toColorFactor(script.toNumber(factor));
		if (sum.type)
			clip->colors.sums[i] = (int16)script.toInt(sum);
	}

	clip->isScripted = true;
	script._player._changes++;

	return Value();
}

static Value colorGetTransform(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getTarget(script, self);
	if (!clip)
		return Value();

	Object *object = script.createObject();
	for (int i = 0; i < 4; i++) {
		script.set(object, colorParts[i][0], clip->colors.factors[i] / 2.56);
		script.set(object, colorParts[i][1], clip->colors.sums[i]);
	}

	return Value(object);
}

static Value colorSetRGB(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getTarget(script, self);
	if (!clip)
		return Value();

	const int color = script.toInt(args.get(0));
	for (int i = 1; i < 4; i++) {
		clip->colors.factors[i] = 0;
		clip->colors.sums[i] = color >> (24 - i * 8) & 0xff;
	}

	clip->isScripted = true;
	script._player._changes++;

	return Value();
}

static Value colorGetRGB(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getTarget(script, self);
	return clip ? Value((clip->colors.sums[1] & 0xff) << 16 | (clip->colors.sums[2] & 0xff) << 8 | (clip->colors.sums[3] & 0xff)) : Value();
}

// Sounds

static TargetObject *getSound(const Value &self) {
	return self.object && self.object->kind == Object::kSound ? static_cast<TargetObject *>(self.object) : nullptr;
}

static Value makeSound(Script &script, const Value &self, const Values &args) {
	TargetObject *sound = script.add(new TargetObject(Object::kSound));
	sound->isGlobal = args.get(0).isUndefined() && (args.get(0).type == Value::kUndefined || g_director->getVersion() >= 900);
	if (!sound->isGlobal)
		sound->path = script.toString(args[0]);
	return Value(sound);
}

// They belong to the clip, not to the object
static Levels *getLevels(Script &script, const Value &self) {
	TargetObject *sound = getSound(self);
	if (!sound)
		return nullptr;
	sound->clip = getTarget(script, self);
	return sound->isGlobal ? &script._player._soundLevels : sound->clip ? &sound->clip->levels : nullptr;
}

static void changeLevels(Script &script) {
	if (script._player._sounds)
		script._player._sounds->setLevels(script._player._soundLevels);
}

static Value soundAttach(Script &script, const Value &self, const Values &args) {
	TargetObject *sound = getLevels(script, self) ? getSound(self) : nullptr;
	const Common::String name = script.toString(args.get(0));
	if (sound && script._player.findExport(sound->clip, name))
		sound->sound = name;
	return Value();
}

static Value soundStart(Script &script, const Value &self, const Values &args) {
	TargetObject *sound = getLevels(script, self) ? getSound(self) : nullptr;
	const Character *character = sound ? script._player.findExport(sound->clip, sound->sound) : nullptr;
	if (character && character->type == Character::kSound)
		sound->number = script._player.startSound(*character, script.toNumber(args.get(0)), MAX(script.toInt(args.get(1)), 1), sound);
	return Value();
}

static Value soundStop(Script &script, const Value &self, const Values &args) {
	if (!getLevels(script, self) || !script._player._sounds)
		return Value();

	const Common::SharedPtr<Clip> &clip = getSound(self)->clip;
	const Character *character = args.empty() ? nullptr : script._player.findExport(clip, script.toString(args[0]));
	if (character && character->type == Character::kSound)
		script._player._sounds->stopSounds(clip.get(), &character->sound);
	else if (!args.empty())
		return Value();	// There is no such sound
	else if (clip)
		script._player._sounds->stopSounds(clip.get(), nullptr);
	else
		script._player.stopSounds();

	return Value();
}

static Value soundSetVolume(Script &script, const Value &self, const Values &args) {
	if (Levels *levels = getLevels(script, self)) {
		levels->volume = script.toInt(args.get(0));
		changeLevels(script);
	}
	return Value();
}

static Value soundGetVolume(Script &script, const Value &self, const Values &args) {
	const Levels *levels = getLevels(script, self);
	return levels ? Value(levels->volume) : Value();
}

static Value soundSetPan(Script &script, const Value &self, const Values &args) {
	if (Levels *levels = getLevels(script, self)) {
		const int pan = script.toInt(args.get(0));
		levels->ll = 100 - MAX(pan, 0);
		levels->rr = 100 + MIN(pan, 0);
		levels->lr = levels->rl = 0;
		changeLevels(script);
	}

	return Value();
}

static Value soundGetPan(Script &script, const Value &self, const Values &args) {
	const Levels *levels = getLevels(script, self);
	return levels ? Value(levels->ll == 100 ? ABS(levels->rr) - 100 : 100 - ABS(levels->ll)) : Value();
}

static const struct {
	const char *name;
	int Levels::*level;
} levelNames[] = { { "ll", &Levels::ll }, { "lr", &Levels::lr }, { "rr", &Levels::rr }, { "rl", &Levels::rl } };

static Value soundSetTransform(Script &script, const Value &self, const Values &args) {
	Levels *levels = getLevels(script, self);
	Object *object = args.get(0).object;
	if (!levels || !object)
		return Value();
	for (const auto &it : levelNames)
		if (script.has(object, it.name))
			levels->*it.level = script.toInt(script.get(object, it.name));

	changeLevels(script);
	return Value();
}

static Value soundGetTransform(Script &script, const Value &self, const Values &args) {
	const Levels *levels = getLevels(script, self);
	if (!levels)
		return Value();

	Object *object = script.createObject();
	for (const auto &it : levelNames)
		object->set(it.name, levels->*it.level, 0);
	return Value(object);
}

static Value soundGetDuration(Script &script, const Value &self, const Values &args) {
	const Character *character = getLevels(script, self) ? script._player.findExport(getSound(self)->clip, getSound(self)->sound) : nullptr;
	return character && character->type == Character::kSound ? Value(floor(character->sound.count * 1000.0 / character->sound.getRate())) : Value();
}

static Value soundGetPosition(Script &script, const Value &self, const Values &args) {
	return getSound(self) && !soundGetDuration(script, self, args).isUndefined() ? Value(script._player._sounds->getPosition(getSound(self)->number)) : Value();
}

// Keys and mouse

static Value keyIsDown(Script &script, const Value &self, const Values &args) {
	return script._player.isKeyDown(script.toInt(args.get(0)));
}

static Value keyGetCode(Script &script, const Value &self, const Values &args) {
	return script._player._keyCode;
}

static Value keyGetAscii(Script &script, const Value &self, const Values &args) {
	return script._player._keyAscii;
}

// Both tell if it was there before
template<bool IS_SHOWN>
static Value mouseShow(Script &script, const Value &self, const Values &args) {
	const bool wasShown = script._player._isMouseShown;
	script._player._isMouseShown = IS_SHOWN;
	return wasShown ? 1 : 0;
}

// Selection

static TextField *getFocusText(Script &script) {
	const Common::SharedPtr<Clip> focus = script._player.getFocus();
	return focus ? focus->text.get() : nullptr;
}

static Value selectionGetStart(Script &script, const Value &self, const Values &args) {
	const TextField *field = getFocusText(script);
	return field ? (int)field->getSelectionStart() : -1;
}

static Value selectionGetEnd(Script &script, const Value &self, const Values &args) {
	const TextField *field = getFocusText(script);
	return field ? (int)field->getSelectionEnd() : -1;
}

static Value selectionGetCaret(Script &script, const Value &self, const Values &args) {
	const TextField *field = getFocusText(script);
	return field ? (int)field->_caret : -1;
}

static Value selectionSet(Script &script, const Value &self, const Values &args) {
	TextField *field = getFocusText(script);
	if (field && args.size() == 2) {
		field->select(script.toInt(args[0]), script.toInt(args[1]));
		script._player._changes++;
	}
	return Value();
}

static Value selectionGetFocus(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> focus = script._player.getFocus();
	if (focus && script._version >= 6)
		return script._player.getPath(focus, false);
	if (!focus || !focus->textTarget)	// Then it is known by its variable
		return Value(static_cast<Object *>(nullptr));
	return script._player.getPath(focus->textTarget, false) + "." + focus->textVariable;
}

static Common::SharedPtr<Clip> findFirstButton(const Common::SharedPtr<Clip> &clip) {
	Common::SharedPtr<Clip> button = clip->character && clip->character->type == Character::kButton ? clip : Common::SharedPtr<Clip>();
	for (uint i = 0; !button && i < clip->children.size(); i++)
		button = findFirstButton(clip->children[i]);
	return button;
}

static Value selectionSetFocus(Script &script, const Value &self, const Values &args) {
	Player &player = script._player;
	const Value target = args.get(0);
	const bool isNone = script._version >= 6 && args.size() == 1 && !target.object && target.type != Value::kString;
	Common::SharedPtr<Clip> clip = args.size() == 1 && !isNone ? script.toClip(target) : Common::SharedPtr<Clip>();
	if (clip && script._version < 6)
		clip = findFirstButton(clip);
	else if (clip && !clip->text && !player.isButton(*clip) && !script.toBoolean(script.get(clip->object, "focusEnabled")))
		clip.reset();
	if (!clip && target.type == Value::kString)
		clip = player.findText(script.getTarget(), target.string);
	if (clip || isNone)
		player.setFocus(clip, true);

	// The player of Director 11.5 always says no
	const int version = g_director->getVersion();

	return (version < 1150 || version >= 1200) && (clip || isNone);
}

static Value getVersionText(Script &script, const Value &self, const Values &args) {
	return g_director->getVersion() >= 1100 ? "WIN 9,0,115,0" : g_director->getVersion() >= 1000 ? "WIN 7,0,14,0" : g_director->getVersion() >= 900 ? "WIN 6,0,79,0" : "WIN 5,0,30,0";
}

static Value clipStopSounds(Script &script, const Value &self, const Values &args) {
	script._player.stopSounds();
	return Value();
}

// What changes the picture of a sprite, Flash 8+

static Value clipGetFilters(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip ? createFilters(script, clip->filters) : Value();
}

static Value clipSetFilters(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self)) {
		readFilters(script, args.get(0), clip->filters);
		script._player._changes++;
	}
	return Value();
}

static Value clipGetBlendMode(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip && clip->blendMode > 0 && clip->blendMode <= ARRAYSIZE(blendModes) ? Value(blendModes[clip->blendMode - 1]) : Value();
}

static Value clipSetBlendMode(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	const int mode = args.get(0).isUndefined() ? (int)kBlendNormal : getBlendMode(script, args[0]);
	if (clip && (mode || args[0].type == Value::kNumber)) {
		clip->blendMode = mode;
		script._player._changes++;
	}
	return Value();
}

static Value clipGetCacheAsBitmap(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip ? Value(clip->isCached || !clip->filters.empty()) : Value();
}

static Value clipSetCacheAsBitmap(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self)) {
		clip->isCached = script.toBoolean(args.get(0));
		script._player._changes++;
	}
	return Value();
}

static Value clipGetOpaqueBackground(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip && clip->background ? Value(clip->background & 0xffffff) : Value();
}

static Value clipSetOpaqueBackground(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self)) {
		clip->background = args.get(0).type == Value::kNumber ? 0xff000000 | (script.toInt(args[0]) & 0xffffff) : 0;
		script._player._changes++;
	}
	return Value();
}

static Value getRectProperty(Script &script, const Common::SharedPtr<Common::Rect32> &rect) {
	return rect ? createRectangle(script, rect->left / kTwips, rect->top / kTwips, rect->width() / kTwips, rect->height() / kTwips) : Value();
}

static void setRectProperty(Script &script, Common::SharedPtr<Common::Rect32> &rect, const Value &value) {
	Common::Rect32 area;
	rect.reset(readRectangle(script, value, area) ? new Common::Rect32(area.left * kTwips, area.top * kTwips, area.right * kTwips, area.bottom * kTwips) : nullptr);
	script._player._changes++;
}

static Value clipGetScrollRect(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip ? getRectProperty(script, clip->scrollRect) : Value();
}

static Value clipSetScrollRect(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self))
		setRectProperty(script, clip->scrollRect, args.get(0));
	return Value();
}

static Value clipGetScale9Grid(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip ? getRectProperty(script, clip->scale9Grid) : Value();
}

static Value clipSetScale9Grid(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self))
		setRectProperty(script, clip->scale9Grid, args.get(0));
	return Value();
}

static Value clipGetTransform(Script &script, const Value &self, const Values &args) {
	const Common::SharedPtr<Clip> clip = getSelf(script, self);
	return clip ? createTransform(script, clip) : Value();
}

static Value clipSetTransform(Script &script, const Value &self, const Values &args) {
	if (const Common::SharedPtr<Clip> clip = getSelf(script, self))
		copyTransform(script, *clip, args.get(0));
	return Value();
}

static const char *const antiAliasTypes[] = { "normal", "advanced" }, *const gridFitTypes[] = { "none", "pixel", "subpixel" };

static Value textGetAntiAliasType(Script &script, const Value &self, const Values &args) {
	const TextField *field = getField(script, self);
	return field ? Value(antiAliasTypes[field->_style.antiAlias.isSoft]) : Value();
}

static Value textSetAntiAliasType(Script &script, const Value &self, const Values &args) {
	if (TextField *field = getField(script, self)) {
		bool &isSoft = field->_style.antiAlias.isSoft;
		isSoft = findName(script, args.get(0), antiAliasTypes, ARRAYSIZE(antiAliasTypes), isSoft) != 0;
		script._player._changes++;
	}
	return Value();
}

static Value textGetGridFitType(Script &script, const Value &self, const Values &args) {
	const TextField *field = getField(script, self);
	return field && field->_style.antiAlias.fit < ARRAYSIZE(gridFitTypes) ? Value(gridFitTypes[field->_style.antiAlias.fit]) : Value();
}

static Value textSetGridFitType(Script &script, const Value &self, const Values &args) {
	if (TextField *field = getField(script, self)) {
		int &fit = field->_style.antiAlias.fit;
		fit = findName(script, args.get(0), gridFitTypes, ARRAYSIZE(gridFitTypes), fit);
		script._player._changes++;
	}
	return Value();
}

static Value textGetSharpness(Script &script, const Value &self, const Values &args) {
	const TextField *field = getField(script, self);
	return field ? Value((double)field->_style.antiAlias.sharpness) : Value();
}

static Value textSetSharpness(Script &script, const Value &self, const Values &args) {
	if (TextField *field = getField(script, self)) {
		field->_style.antiAlias.sharpness = (float)script.toNumber(args.get(0));
		script._player._changes++;
	}
	return Value();
}

static Value textGetThickness(Script &script, const Value &self, const Values &args) {
	const TextField *field = getField(script, self);
	return field ? Value((double)field->_style.antiAlias.thickness) : Value();
}

static Value textSetThickness(Script &script, const Value &self, const Values &args) {
	if (TextField *field = getField(script, self)) {
		field->_style.antiAlias.thickness = (float)script.toNumber(args.get(0));
		script._player._changes++;
	}
	return Value();
}

static void addFlash8(Script &script) {
	Object *flash = script.createObject();
	script._global->set("flash", Value(flash));
	static const struct {
		const char *name;
		void (*add)(Script &script, Object *package);
	} packages[] = { { "display", addBitmapData }, { "geom", addGeometry }, { "filters", addFilters } };
	for (auto &it : packages) {
		Object *package = script.createObject();
		it.add(script, package);
		flash->set(it.name, Value(package), 0);
	}

	Object *clip = script.getPrototype("MovieClip"), *button = script.getPrototype("Button");
	Object *owners[] = { clip, button };
	for (Object *owner : owners) {
		addAccessor(script, owner, "blendMode", clipGetBlendMode, clipSetBlendMode, Property::kHidden);
		addAccessor(script, owner, "cacheAsBitmap", clipGetCacheAsBitmap, clipSetCacheAsBitmap, Property::kHidden);
		addAccessor(script, owner, "filters", clipGetFilters, clipSetFilters, Property::kHidden);
		addAccessor(script, owner, "scale9Grid", clipGetScale9Grid, clipSetScale9Grid, Property::kHidden);
	}

	addAccessor(script, clip, "opaqueBackground", clipGetOpaqueBackground, clipSetOpaqueBackground, Property::kHidden);
	addAccessor(script, clip, "scrollRect", clipGetScrollRect, clipSetScrollRect, Property::kHidden);
	addAccessor(script, clip, "transform", clipGetTransform, clipSetTransform, Property::kHidden);

	Object *text = script.getPrototype("TextField");
	addAccessor(script, text, "filters", clipGetFilters, clipSetFilters);
	addAccessor(script, text, "sharpness", textGetSharpness, textSetSharpness);
	addAccessor(script, text, "thickness", textGetThickness, textSetThickness);
	addAccessor(script, text, "antiAliasType", textGetAntiAliasType, textSetAntiAliasType);
	addAccessor(script, text, "gridFitType", textGetGridFitType, textSetGridFitType);
}

static void objectProperty(Script &script, Object *object, const char *name, Native getter) {
	Property &property = object->make(name, false);
	property.getter = script.createFunction(getter);
	property.flags = Property::kHidden;
}

static Object *addObject(Script &script, const char *name, const NativeMethod *methods) {
	Object *object = script.createObject();
	for (; methods->name; methods++)
		object->set(methods->name, Value(script.createFunction(methods->native)));
	script._global->set(name, Value(object));
	return object;
}

void addVersion(Script &script, const Common::SharedPtr<Clip> &level) {
	script.getClipObject(level)->set("$version", getVersionText(script, Value(), Values()), 0);
}

void addMovieClasses(Script &script) {
	static const NativeMethod clipMethods[] = {
		{ "play", clipPlay },
		{ "stop", clipStop },
		{ "gotoAndPlay", clipGotoAndPlay },
		{ "gotoAndStop", clipGotoAndStop },
		{ "nextFrame", clipNextFrame },
		{ "prevFrame", clipPrevFrame },
		{ "attachMovie", clipAttachMovie },
		{ "createEmptyMovieClip", clipCreateEmpty },
		{ "createTextField", clipCreateTextField },
		{ "duplicateMovieClip", clipDuplicate },
		{ "removeMovieClip", clipRemove },
		{ "getDepth", clipGetDepth },
		{ "getNextHighestDepth", clipGetNextHighestDepth },
		{ "getInstanceAtDepth", clipGetInstanceAtDepth },
		{ "swapDepths", clipSwapDepths },
		{ "setMask", clipSetMask },
		{ "getBounds", clipGetBounds<true> },
		{ "getRect", clipGetBounds<false> },
		{ "localToGlobal", clipLocalToGlobal },
		{ "globalToLocal", clipGlobalToLocal },
		{ "hitTest", clipHitTest },
		{ "startDrag", clipStartDrag },
		{ "stopDrag", clipStopDrag },
		{ "getURL", clipGetURL },
		{ "getBytesLoaded", clipGetBytes<false> },
		{ "getBytesTotal", clipGetBytes<true> },
		{ "getSWFVersion", clipGetVersion },
		{ "loadMovie", clipLoad },
		{ "loadVariables", clipLoadVariables },
		{ "unloadMovie", clipUnload },
		{ "attachAudio", missing },
		{ "attachBitmap", clipAttachBitmap },
		{ "beginFill", clipBeginFill },
		{ "beginBitmapFill", clipBeginBitmapFill },
		{ "beginGradientFill", clipBeginGradientFill },
		{ "lineGradientStyle", clipLineGradientStyle },
		{ "endFill", clipEndFill },
		{ "lineStyle", clipLineStyle },
		{ "moveTo", clipMoveTo },
		{ "lineTo", clipLineTo },
		{ "curveTo", clipCurveTo },
		{ "clear", clipClear },
		{ nullptr, nullptr }
	};

	FunctionObject *movieClip = addClass(script, "MovieClip", makeNothing, clipMethods);
	static const char *const laterMethods[] = {
		"createEmptyMovieClip", "getDepth", "setMask", "beginFill", "beginGradientFill", "endFill", "lineStyle", "moveTo", "lineTo", "curveTo",
		"clear", "getNextHighestDepth", "getInstanceAtDepth"
	};

	for (uint i = 0; i < ARRAYSIZE(laterMethods); i++)
		if (script._version < (i < 11 ? 6 : 7))
			script.remove(script.get(movieClip, "prototype").object, laterMethods[i]);
	if (g_director->getVersion() < 1000)
		script.remove(script.get(movieClip, "prototype").object, "getSWFVersion");

	static const char *const newMethods[] = { "attachBitmap", "beginBitmapFill", "getRect", "lineGradientStyle" };
	for (const char *name : newMethods)
		if (!isFlash8(script))
			script.remove(script.get(movieClip, "prototype").object, name);

	static const NativeMethod buttonMethods[] = { { "getDepth", clipGetDepth }, { nullptr, nullptr } };
	addClass(script, "Button", makeNothing, buttonMethods);

	static const NativeMethod textMethods[] = {
		{ "setTextFormat", textSetFormat },
		{ "setNewTextFormat", textSetNewFormat },
		{ "getTextFormat", textGetFormat },
		{ "getNewTextFormat", textGetNewFormat },
		{ "replaceText", textReplace },
		{ "removeTextField", clipRemove },
		{ "getDepth", clipGetDepth },
		{ nullptr, nullptr }
	};

	FunctionObject *text = addClass(script, "TextField", makeNothing, textMethods);
	addBroadcaster(script, script.getPrototype("TextField"));
	script.getPrototype("TextField")->set("restrict", Value(static_cast<Object *>(nullptr)));
	if (script._version >= 7)
		text->set("StyleSheet", Value(addClass(script, "$StyleSheet", makeNothing, nullptr)));
	static const NativeMethod formatMethods[] = { { "getTextExtent", formatGetTextExtent }, { nullptr, nullptr } };
	addClass(script, "TextFormat", makeTextFormat, formatMethods);

	static const NativeMethod colorMethods[] = {
		{ "setTransform", colorSetTransform },
		{ "getTransform", colorGetTransform },
		{ "setRGB", colorSetRGB },
		{ "getRGB", colorGetRGB },
		{ nullptr, nullptr }
	};

	addClass(script, "Color", makeColor, colorMethods);

	static const NativeMethod soundMethods[] = {
		{ "attachSound", soundAttach },
		{ "start", soundStart },
		{ "stop", soundStop },
		{ "setVolume", soundSetVolume },
		{ "getVolume", soundGetVolume },
		{ "setPan", soundSetPan },
		{ "getPan", soundGetPan },
		{ "setTransform", soundSetTransform },
		{ "getTransform", soundGetTransform },
		{ "getDuration", soundGetDuration },
		{ "getPosition", soundGetPosition },
		{ "loadSound", missing },
		{ nullptr, nullptr }
	};

	addClass(script, "Sound", makeSound, soundMethods);
	Object *sound = script.getPrototype("Sound");
	objectProperty(script, sound, "duration", soundGetDuration);
	objectProperty(script, sound, "position", soundGetPosition);

	static const NativeMethod keyMethods[] = {
		{ "isDown", keyIsDown },
		{ "isToggled", keyIsDown },
		{ "getCode", keyGetCode },
		{ "getAscii", keyGetAscii },
		{ nullptr, nullptr }
	};

	Object *key = addObject(script, "Key", keyMethods);
	addBroadcaster(script, key);
	static const struct {
		const char *name;
		int code;
	} keys[] = {
		{ "BACKSPACE", 8 }, { "TAB", 9 }, { "ENTER", 13 }, { "SHIFT", 16 }, { "CONTROL", 17 }, { "CAPSLOCK", 20 }, { "ESCAPE", 27 }, { "SPACE", 32 },
		{ "PGUP", 33 }, { "PGDN", 34 }, { "END", 35 }, { "HOME", 36 }, { "LEFT", 37 }, { "UP", 38 }, { "RIGHT", 39 }, { "DOWN", 40 }, { "INSERT", 45 }, { "DELETEKEY", 46 }
	};

	for (auto &it : keys)
		key->set(it.name, it.code);

	static const NativeMethod mouseMethods[] = { { "show", mouseShow<true> }, { "hide", mouseShow<false> }, { nullptr, nullptr } };
	addBroadcaster(script, addObject(script, "Mouse", mouseMethods));

	static const NativeMethod selectionMethods[] = {
		{ "getBeginIndex", selectionGetStart },
		{ "getEndIndex", selectionGetEnd },
		{ "getCaretIndex", selectionGetCaret },
		{ "getFocus", selectionGetFocus },
		{ "setFocus", selectionSetFocus },
		{ "setSelection", selectionSet },
		{ nullptr, nullptr }
	};

	addBroadcaster(script, addObject(script, "Selection", selectionMethods));

	static const NativeMethod none[] = { { nullptr, nullptr } };
	const Common::Rect32 &rect = script._player.getMovie()._rect;
	Object *stage = addObject(script, "Stage", none);
	addBroadcaster(script, stage);

	stage->set("width", toPixels(rect.width()));
	stage->set("height", toPixels(rect.height()));
	stage->set("scaleMode", "exactFit");
	stage->set("align", "");
	stage->set("showMenu", true);

	static const NativeMethod systemMethods[] = { { "setClipboard", systemSetClipboard }, { "showSettings", missing }, { nullptr, nullptr } };
	Object *system = addObject(script, "System", systemMethods);
	Object *abilities = script.createObject();
	abilities->set("version", getVersionText(script, Value(), Values()));
	abilities->set("os", g_director->getPlatform() == Common::kPlatformWindows ? "Windows XP" : "MacOS");
	abilities->set("language", "en");
	abilities->set("hasAudio", true);
	abilities->set("hasMP3", true);
	abilities->set("screenColor", "color");
	abilities->set("playerType", "ActiveX");
	abilities->set("screenResolutionX", g_system->getWidth());
	abilities->set("screenResolutionY", g_system->getHeight());

	system->set("capabilities", Value(abilities));
	addVersion(script, script._player.getMain());
	system->set("useCodepage", false);

	static const NativeMethod functions[] = {
		{ "getURL", clipGetURL },
		{ "updateAfterEvent", makeNothing },
		{ "stopAllSounds", clipStopSounds },
		{ nullptr, nullptr }
	};

	for (const NativeMethod *it = functions; it->name; it++)
		script._global->set(it->name, Value(script.createFunction(it->native)));
	static const NativeMethod loaderMethods[] = { { "load", missing }, { "send", missing }, { "sendAndLoad", missing }, { "connect", missing }, { "start", missing }, { "get", missing }, { nullptr, nullptr } };
	static const char *const loaderNames[] = { "NetConnection", "NetStream", "LocalConnection", "XMLSocket", "ContextMenu", "ContextMenuItem", "PrintJob", "Camera", "Microphone" };
	for (const char *name : loaderNames)
		addClass(script, name, makeNothing, loaderMethods, loaderMethods);

	static const NativeMethod clipLoaderMethods[] = { { "loadClip", loaderLoad }, { "unloadClip", loaderUnload }, { "getProgress", loaderGetProgress }, { nullptr, nullptr } };
	if (script._version >= 7)
		addClass(script, "MovieClipLoader", makeLoader, clipLoaderMethods);
	else
		addClass(script, "MovieClipLoader", makeNothing, nullptr);
	if (isFlash8(script))
		addFlash8(script);
}

} // End of namespace Flash

} // End of namespace Director
