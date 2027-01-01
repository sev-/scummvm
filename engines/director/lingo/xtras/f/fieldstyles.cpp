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

#include "graphics/macgui/macfontmanager.h"
#include "graphics/macgui/macwindowmanager.h"

#include "director/director.h"
#include "director/movie.h"
#include "director/castmember/palette.h"
#include "director/castmember/text.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-the.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/lingo-values.h"
#include "director/lingo/xtras/f/fieldstyles.h"

/**************************************************
 *
 * USED IN:
 * Larson's Middle School Math, Course 1 to 3
 *
 **************************************************/

/*
xtra FieldStyles
new object me
* fstyUseThisMovie
* fstyUseCastLib any castLibNameOrNumber
* fstyUseMember any memberNameOrNumber
* fstyGetFieldStylesAtCharPos integer charPosition
* fstySetFieldStyles any stylesList
* fstyCommitChanges
* fstyReleaseMember
* fstyReleaseCastLib
* fstyReleaseMovie
-- Only when the stage has 8 bits or less, for the movie of fstyUseThisMovie()
* fstyMovieIndexColorToRGB integer paletteIndex
* fstyMovieRGBToIndexColor any rgbList
-- With any stage, but only for palettes of a cast
* fstyPaletteIndexColorToRGB any memberReference, integer paletteIndex
* fstyPaletteRGBToIndexColor any memberReference, any rgbList
+ register object xtraReference, string registrationString

A list of styles looks like [#characterRuns: [[1, 5], [8, 8]], #styles: [#bold, #italic], #color: [65535, 0, 0], #face: "Arial", #size: 14].
Styles are added to the old ones, except #plain. The answers are "OK" or a text which begins with "Error: ".
 */

namespace Director {

const char *const FieldStylesXtra::xlibName = "FieldStyles";
const XlibFileDesc FieldStylesXtra::fileNames[] = {
	{ "FieldStyles",	nullptr },
	{ "Fieldsty",		nullptr },
	{ nullptr,			nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",		FieldStylesXtra::m_new,			0, 0,	500 },
	{ "register",	FieldStylesXtra::m_register,	1, 1,	500 },
	{ nullptr, nullptr, 0, 0, 0 }
};

const BuiltinProto FieldStylesXtra::builtins[] = {
	{ "fstyUseThisMovie",				FieldStylesXtra::m_fstyUseThisMovie,			0, 0,	500, HBLTIN },
	{ "fstyUseCastLib",				FieldStylesXtra::m_fstyUseCastLib,				1, 1,	500, HBLTIN },
	{ "fstyUseMember",				FieldStylesXtra::m_fstyUseMember,				1, 1,	500, HBLTIN },
	{ "fstyGetFieldStylesAtCharPos",	FieldStylesXtra::m_fstyGetFieldStylesAtCharPos,	1, 1,	500, HBLTIN },
	{ "fstySetFieldStyles",			FieldStylesXtra::m_fstySetFieldStyles,			1, 1,	500, HBLTIN },
	{ "fstyCommitChanges",			FieldStylesXtra::m_fstyCommitChanges,			0, 0,	500, HBLTIN },
	{ "fstyReleaseMember",			FieldStylesXtra::m_fstyReleaseMember,			0, 0,	500, HBLTIN },
	{ "fstyReleaseCastLib",			FieldStylesXtra::m_fstyReleaseCastLib,			0, 0,	500, HBLTIN },
	{ "fstyReleaseMovie",				FieldStylesXtra::m_fstyReleaseMovie,			0, 0,	500, HBLTIN },
	{ "fstyMovieIndexColorToRGB",		FieldStylesXtra::m_fstyMovieIndexColorToRGB,	1, 1,	500, HBLTIN },
	{ "fstyMovieRGBToIndexColor",		FieldStylesXtra::m_fstyMovieRGBToIndexColor,	1, 1,	500, HBLTIN },
	{ "fstyPaletteIndexColorToRGB",	FieldStylesXtra::m_fstyPaletteIndexColorToRGB,	2, 2,	500, HBLTIN },
	{ "fstyPaletteRGBToIndexColor",	FieldStylesXtra::m_fstyPaletteRGBToIndexColor,	2, 2,	500, HBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

FieldStylesXtraObject::FieldStylesXtraObject(ObjectType objType) : Object<FieldStylesXtraObject>("FieldStyles") {
	_objType = objType;
}

void FieldStylesXtraObject::releaseMember() {
	_member = CastMemberID();
	_changes.clear();
}

void FieldStylesXtraObject::releaseCastLib() {
	releaseMember();
	_castLib = 0;
}

TextCastMember *FieldStylesXtraObject::getMember(Common::String &error) const {
	CastMember *member = nullptr;
	if (!_hasMovie)
		error = "Error: no preserved active movie";
	else if (!_castLib)
		error = "Error: no preserved castLib";
	else if (!_member.member)
		error = "Error: no preserved member";

	// shortcut: the movie is the one which runs now, not the one of fstyUseThisMovie()
	else if (!(member = g_director->getCurrentMovie()->getCastMember(_member)))
		error = "Error: couldn't locate any such member";
	else if (member->_type != kCastText && member->_type != kCastButton)
		error = "Error: media label 'textStyles' not supported for this member";

	return error.empty() ? (TextCastMember *)member : nullptr;
}

static void answer(const Common::String &text) {
	g_lingo->push(text);
}

static FieldStylesXtraObject *getXtra() {
	return (FieldStylesXtraObject *)g_lingo->_globalvars[FieldStylesXtra::xlibName].u.obj;
}

void FieldStylesXtra::open(ObjectType type, const Common::Path &path) {
	FieldStylesXtraObject::initMethods(xlibMethods);
	FieldStylesXtraObject *xobj = new FieldStylesXtraObject(type);
	if (type == kXtraObj) {
		g_lingo->_openXtras.push_back(xlibName);
		g_lingo->_openXtraObjects.push_back(xobj);
	}

	g_lingo->exposeXObject(xlibName, xobj);
	g_lingo->initBuiltIns(builtins);
}

void FieldStylesXtra::close(ObjectType type) {
	g_lingo->cleanupBuiltIns(builtins);
	FieldStylesXtraObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

void FieldStylesXtra::m_new(int nargs) {
	g_lingo->push(g_lingo->_state->me);
}

void FieldStylesXtra::m_register(int nargs) {
	g_lingo->dropStack(nargs);
	answer("OK");
}

void FieldStylesXtra::m_fstyUseThisMovie(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	me->releaseCastLib();
	me->_hasMovie = true;
	answer("OK");
}

void FieldStylesXtra::m_fstyUseCastLib(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	const Datum castLib = g_lingo->pop();
	me->releaseCastLib();
	if (!me->_hasMovie) {
		answer("Error: no active movie has been set");
		return;
	}

	Movie *movie = g_director->getCurrentMovie();
	int id;
	if (castLib.type == CASTLIBREF) {
		id = castLib.u.i;
	} else if (castLib.isNumeric()) {
		id = castLib.asInt();
	} else if (castLib.type == STRING) {
		id = movie->getCastLibIDByName(castLib.asString());
	} else {
		answer("Error: castLibNameOrNumber not a string or an integer");
		return;
	}

	if (id <= 0 || !movie->getCasts()->contains(id)) {
		answer("Error: could not locate any such cast");
		return;
	}

	me->_castLib = id;
	answer("OK");
}

void FieldStylesXtra::m_fstyUseMember(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	const Datum member = g_lingo->pop();
	if (me->_hasMovie && me->_castLib) {
		me->releaseMember();
		me->_member = g_lingo->toCastMemberID(member, me->_castLib);

		if (me->_member.member <= 0) {
			me->releaseMember();
			answer("Error: couldn't locate any such member");
			return;
		}
	}

	Common::String error;
	if (!me->getMember(error))
		me->releaseMember();
	answer(error.empty() ? "OK" : error);
}

static Datum makeColorList(byte r, byte g, byte b) {
	Datum list;
	list.type = ARRAY;
	list.u.farr = new FArray;
	list.u.farr->arr.push_back(r * 0x101);
	list.u.farr->arr.push_back(g * 0x101);
	list.u.farr->arr.push_back(b * 0x101);
	return list;
}

static const struct {
	const char *name;
	int slant;
} styleNames[] = {
	{ "bold",		Graphics::kMacFontBold },
	{ "italic",		Graphics::kMacFontItalic },
	{ "underline",	Graphics::kMacFontUnderline },
	{ "outline",	Graphics::kMacFontOutline },
	{ "shadow",		Graphics::kMacFontShadow },
	{ "condense",	Graphics::kMacFontCondense },
	{ "extend",		Graphics::kMacFontExtend },
	{ "plain",		Graphics::kMacFontRegular }
};

static Datum makeSymbol(const char *name) {
	Datum symbol((Common::String(name)));
	symbol.type = SYMBOL;
	return symbol;
}

void FieldStylesXtra::m_fstyGetFieldStylesAtCharPos(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	int pos = g_lingo->pop().asInt() - 1;
	Common::String error;
	TextCastMember *member = me->getMember(error);
	if (member && pos < 0)
		error = "Error: zero or negative charPosition";
	if (!error.empty()) {
		g_lingo->push(error);
		return;
	}

	// The last style goes on after the end
	const int inText = CLIP<int>(pos, 0, MAX<int>(member->getText().size(), 1) - 1);
	int slant = g_director->_wm->_fontMan->parseSlantFromName(member->getTextStyle(inText, inText + 1));
	Common::String font = member->getTextFont(inText, inText + 1);
	int size = member->getTextSize(inText, inText + 1);
	byte r, g, b;
	LingoValues::toColor(member->getChunkField(kTheColor, inText, inText + 1))->getRGB(r, g, b);

	for (auto &it : me->_changes) {
		if (pos < it.start || pos >= it.end)
			continue;
		if (it.slant >= 0)
			slant = it.slant ? slant | it.slant : 0;
		if (!it.font.empty())
			font = it.font;
		if (it.size >= 0)
			size = it.size;

		if (it.hasColor) {
			r = it.color[0];
			g = it.color[1];
			b = it.color[2];
		}
	}

	Datum styles;
	styles.type = ARRAY;
	styles.u.farr = new FArray;
	for (auto &it : styleNames)
		if (it.slant ? (slant & it.slant) != 0 : !slant)
			styles.u.farr->arr.push_back(makeSymbol(it.name));

	Datum result;
	result.type = PARRAY;
	result.u.parr = new PArray;
	result.u.parr->arr.push_back(PCell(makeSymbol("styles"), styles));
	result.u.parr->arr.push_back(PCell(makeSymbol("color"), makeColorList(r, g, b)));
	result.u.parr->arr.push_back(PCell(makeSymbol("face"), font));
	result.u.parr->arr.push_back(PCell(makeSymbol("size"), size));
	g_lingo->push(result);
}

static const Datum *findProperty(const Datum &list, const char *name) {
	for (auto &it : list.u.parr->arr)
		if (it.p.type == SYMBOL && it.p.u.s->equalsIgnoreCase(name))
			return &it.v;
	return nullptr;
}

// The text of the error, empty if there is none
static Common::String readChange(const Datum &list, FieldStylesXtraObject::Change &change) {
	if (list.type != PARRAY)
		return "Error: argument 1 not a property list";

	if (const Datum *styles = findProperty(list, "styles")) {
		if (styles->type != ARRAY)
			return "Error: argument 1 #styles not a linear list of symbols";

		change.slant = 0;
		bool isPlain = false;
		for (auto &style : styles->u.farr->arr) {
			if (style.type != SYMBOL)
				return "Error: argument 1 #styles element value not a symbol";

			bool isKnown = false;
			for (auto &it : styleNames) {
				if (!style.u.s->equalsIgnoreCase(it.name))
					continue;

				isKnown = true;
				change.slant |= it.slant;
				isPlain |= !it.slant;
			}

			if (!isKnown)
				return "Error: unsupported argument 1 #styles element symbol";
		}

		if (isPlain)
			change.slant = 0;
	}

	if (const Datum *color = findProperty(list, "color")) {
		if (color->type != ARRAY)
			return "Error: argument 1 #color not a linear list of integers";
		if (color->u.farr->arr.size() != 3)
			return "Error: argument 1 #color not an [r,g,b] list";

		for (int i = 0; i < 3; i++) {
			const Datum &value = color->u.farr->arr[i];
			if (value.type != INT)
				return "Error: argument 1 #color component not an integer";
			if (value.u.i < 0 || value.u.i > 65535)
				return "Error: argument 1 #color components must be 0-65535";

			change.color[i] = value.u.i >> 8;
		}

		change.hasColor = true;
	}

	if (const Datum *face = findProperty(list, "face")) {
		if (face->type != STRING)
			return "Error: argument 1 #face not a string";
		change.font = face->asString();
	}

	if (const Datum *size = findProperty(list, "size")) {
		if (size->type != INT)
			return "Error: argument 1 #size not an integer";
		change.size = size->u.i & 0xffff;
	}

	if (change.slant < 0 && !change.hasColor && change.font.empty() && change.size < 0)
		return "Error: no supported properties provided to apply to text runs";
	return Common::String();
}

void FieldStylesXtra::m_fstySetFieldStyles(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	const Datum list = g_lingo->pop();
	Common::String error;
	FieldStylesXtraObject::Change change;
	if (me->getMember(error))
		error = readChange(list, change);
	if (!error.empty()) {
		g_lingo->push(error);
		return;
	}

	const Datum *runs = findProperty(list, "characterRuns");
	if (!runs)
		error = "Error: no #characterRuns provided";
	else if (runs->type != ARRAY)
		error = "Error: argument 1 #characterRuns not a linear list of 2-integer lists";
	else if (runs->u.farr->arr.empty())
		error = "Error: argument 1 #characterRuns list is empty";
	if (!error.empty()) {
		g_lingo->push(error);
		return;
	}

	// The ones before a wrong one count
	for (auto &run : runs->u.farr->arr) {
		if (run.type != ARRAY)
			error = "Error: argument 1 #characterRuns element value not a 2-item linear list";
		else if (run.u.farr->arr.size() != 2)
			error = "Error: argument 1 #characterRuns element sublist count is not 2";
		else if (run.u.farr->arr[0].type != INT)
			error = "Error: argument 1 #characterRuns element start position value not an integer";
		else if (run.u.farr->arr[1].type != INT)
			error = "Error: argument 1 #characterRuns element end position value not an integer";
		else if (run.u.farr->arr[0].u.i < 1)
			error = "Error: argument 1 #characterRuns element start position value < 1";
		else if (run.u.farr->arr[1].u.i < 1)
			error = "Error: argument 1 #characterRuns element end position value < 1";
		else if (run.u.farr->arr[1].u.i < run.u.farr->arr[0].u.i)
			error = "Error: argument 1 #characterRuns element start position after end position";
		if (!error.empty())
			break;

		change.start = run.u.farr->arr[0].u.i - 1;
		change.end = run.u.farr->arr[1].u.i;
		me->_changes.push_back(change);
	}

	answer(error.empty() ? "OK" : error);
}

void FieldStylesXtra::m_fstyCommitChanges(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	Common::String error;
	TextCastMember *member = me->getMember(error);
	if (!member) {
		g_lingo->push(error);
		return;
	}

	const int length = member->getText().size();
	for (auto &it : me->_changes) {
		const int end = MIN(it.end, length);
		if (it.start >= end)
			continue;
		if (!it.font.empty())
			member->setTextFont(it.font, it.start, end);
		if (it.size >= 0)
			member->setTextSize(it.size, it.start, end);

		if (it.slant >= 0) {
			Common::String names;
			for (auto &style : styleNames)
				if (it.slant & style.slant)
					names += Common::String(names.empty() ? "" : ",") + style.name;

			member->setTextStyle(names.empty() ? "plain" : names, it.start, end);
		}

		if (it.hasColor)
			member->setForeColor(g_director->_wm->findBestColor(it.color[0], it.color[1], it.color[2]), it.start, end);
	}

	me->releaseMember();
	answer("OK");
}

void FieldStylesXtra::m_fstyReleaseMember(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	answer(me->_member.member ? "OK: released the preserved member" : "OK: but there was no preserved member to release");
	me->releaseMember();
}

void FieldStylesXtra::m_fstyReleaseCastLib(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	answer(me->_castLib ? "OK: released the preserved castLib" : "OK: but there was no preserved castLib to release");
	me->releaseCastLib();
}

void FieldStylesXtra::m_fstyReleaseMovie(int nargs) {
	FieldStylesXtraObject *me = getXtra();
	answer(me->_hasMovie ? "OK: released the preserved movie" : "OK: but there was no preserved movie to release");
	me->releaseCastLib();
	me->_hasMovie = false;
}

// The text of the error, empty if there is none
static Common::String readColor(const Datum &list, byte *color) {
	static const char *const names[] = { "red", "green", "blue" };
	if (list.type != ARRAY)
		return "Error: argument 1 not an [r,g,b] list";
	if (list.u.farr->arr.size() != 3)
		return "Error: not a 3-element [r,g,b] integer list";

	for (int i = 0; i < 3; i++) {
		const Datum &value = list.u.farr->arr[i];
		if (!value.isNumeric())
			return Common::String::format("Error: trouble converting %s integer element", names[i]);

		const int part = value.asInt();
		if (part < 0 || part > 65535)
			return Common::String::format("Error: %s must be 0-65535", names[i]);

		// As the Xtra rounds
		color[i] = (part >> 8) - (part >= 256 && (part & 0xff) < 128 ? 1 : 0);
	}

	return Common::String();
}

static int findIndex(const byte *palette, int length, const byte *color) {
	int best = 0, bestDistance = 3 * 256 * 256;
	for (int i = length - 1; i >= 0; i--) {
		int distance = 0;
		for (int k = 0; k < 3; k++)
			distance += (palette[i * 3 + k] - color[k]) * (palette[i * 3 + k] - color[k]);
		if (distance < bestDistance) {
			bestDistance = distance;
			best = i;
		}
	}

	return best;
}

void FieldStylesXtra::m_fstyMovieIndexColorToRGB(int nargs) {
	const Datum value = g_lingo->pop();
	const int depth = g_director->_colorDepth;
	const int index = value.asInt();
	if (!getXtra()->_hasMovie) {
		answer("Error: no preserved active movie (needed to verify color depth)");
	} else if (depth > 8) {
		answer("Error: the stage is not using a palette");
	} else if (!value.isNumeric()) {
		answer("Error: trouble converting argument 1 to an integer");
	} else if (index < 0 || index >= (1 << depth)) {
		answer("Error: index must be 0-1 (1-bit), 0-3 (2-bit), 0-15 (4-bit), or 0-255 (8-bit)");
	} else {
		const byte *color = g_director->getPalette() + index * 3;
		g_lingo->push(makeColorList(color[0], color[1], color[2]));
	}
}

void FieldStylesXtra::m_fstyMovieRGBToIndexColor(int nargs) {
	const Datum list = g_lingo->pop();
	const int depth = g_director->_colorDepth;
	byte color[3];
	Common::String error;
	if (!getXtra()->_hasMovie)
		error = "Error: no preserved active movie (needed to verify color depth)";
	else if (depth > 8)
		error = "Error: the preserved movie is not using a palette (the colorDepth > 8)";
	else
		error = readColor(list, color);
	if (!error.empty())
		g_lingo->push(error);
	else
		g_lingo->push(findIndex(g_director->getPalette(), 1 << depth, color));
}

static const PaletteV4 *findPalette(const Datum &member, Common::String &error) {
	if (!member.isCastRef()) {
		error = "Error: argument 1 is not a cast member reference";
		return nullptr;
	}

	CastMember *castMember = g_director->getCurrentMovie()->getCastMember(member.asMemberID());
	if (!castMember) {
		error = "Error: could not identify the member";
	} else if (castMember->_type != kCastPalette) {
		error = "Error: this is not a #palette member";
	} else {
		castMember->load();
		if (const PaletteV4 *palette = ((PaletteCastMember *)castMember)->_palette)
			return palette;

		error = "Error: trouble getting palette media (use a custom palette, not a built-in palette)";
	}

	return nullptr;
}

void FieldStylesXtra::m_fstyPaletteIndexColorToRGB(int nargs) {
	const Datum value = g_lingo->pop();
	const int index = value.asInt();
	Common::String error;
	const PaletteV4 *palette = findPalette(g_lingo->pop(), error);
	if (palette && !value.isNumeric())
		error = "Error: trouble converting argument 2 to an integer";
	else if (palette && (index < 0 || index >= palette->length))
		error = "Error: trouble converting index to RGB (index color out of range? 0-255 for 8-bit palettes)";
	if (!error.empty())
		g_lingo->push(error);
	else
		g_lingo->push(makeColorList(palette->palette[index * 3], palette->palette[index * 3 + 1], palette->palette[index * 3 + 2]));
}

void FieldStylesXtra::m_fstyPaletteRGBToIndexColor(int nargs) {
	const Datum list = g_lingo->pop();
	byte color[3];
	Common::String error;
	const PaletteV4 *palette = findPalette(g_lingo->pop(), error);
	if (palette)
		error = readColor(list, color);
	if (!error.empty())
		g_lingo->push(error);
	else
		g_lingo->push(findIndex(palette->palette, palette->length, color));
}

} // End of namespace Director
