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

#include "graphics/macgui/macwindow.h"
#include "graphics/macgui/macwindowmanager.h"

#include "director/director.h"
#include "director/window.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/f/fillxobj.h"

/**************************************************
 *
 * USED IN:
 * Gus and the CyberBuds: Sing, Play and Paint-a-Long
 *
 **************************************************/

/*
 * Mac:
-- Fill XObject 1.1
-- June 6th, 1994
-- Performs paint fills onto the stage.
Fill
IIIII mNew, left, top, right, bottom
X mDispose
IIII mRGBtoIndex, red color, green color, blue color
II mIndextoRed, indexed color
II mIndextoGreen, indexed color
II mIndextoBlue, indexed color
XIII mSetFillColor, red color, green color, blue color
XI mSetIndexedFillColor, indexed color
XIII mSetProtectedColor -- specifies an RGB color to be excluded from being filled
XI mSetIndexedProtectedColor -- specifies an indexed to be excluded from being filled
III mGetIndexedColor, horizontal location, vertical location
III mGetRedColor, horizontal location, vertical location
III mGetGreenColor, horizontal location, vertical location
III mGetBlueColor, horizontal location, vertical location
XII mFill, horizontal location, vertical location -- performs a standard paint bucket fill to the offscreen map
I mSave -- Saves the stage into an offscreen map.
I mRestore -- Restores the offscreen map onto the stage
-- Indexed palette colors are in the range of 0-255
-- Only one color may be protected at a time.
 *
 * Windows has the same without all the methods for indexed colors, and does not
 * care about the protected color.
 */

namespace Director {

const char *FillXObj::xlibName = "Fill";
const XlibFileDesc FillXObj::fileNames[] = {
	{ "Fill",		nullptr },
	{ "Fill XObj",	nullptr },
	{ nullptr,		nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",						FillXObj::m_new,						4,	4,	300 },
	{ "dispose",					FillXObj::m_dispose,					0,	0,	300 },
	{ "rgbToIndex",					FillXObj::m_rgbToIndex,					3,	3,	300 },
	{ "indexToRed",					FillXObj::m_indexToRed,					1,	1,	300 },
	{ "indexToGreen",				FillXObj::m_indexToGreen,				1,	1,	300 },
	{ "indexToBlue",				FillXObj::m_indexToBlue,				1,	1,	300 },
	{ "setFillColor",				FillXObj::m_setFillColor,				3,	3,	300 },
	{ "setIndexedFillColor",		FillXObj::m_setIndexedFillColor,		1,	1,	300 },
	{ "setProtectedColor",			FillXObj::m_setProtectedColor,			3,	3,	300 },
	{ "setIndexedProtectedColor",	FillXObj::m_setIndexedProtectedColor,	1,	1,	300 },
	{ "getIndexedColor",			FillXObj::m_getIndexedColor,			2,	2,	300 },
	{ "getRedColor",				FillXObj::m_getRedColor,				2,	2,	300 },
	{ "getGreenColor",				FillXObj::m_getGreenColor,				2,	2,	300 },
	{ "getBlueColor",				FillXObj::m_getBlueColor,				2,	2,	300 },
	{ "fill",						FillXObj::m_fill,						2,	2,	300 },
	{ "save",						FillXObj::m_save,						0,	0,	300 },
	{ "restore",					FillXObj::m_restore,					0,	0,	300 },
	{ nullptr, nullptr, 0, 0, 0 }
};

FillXObject::FillXObject(ObjectType ObjectType) : Object<FillXObject>("Fill"), _fillColor(g_director->_wm->_colorBlack) {
	_objType = ObjectType;
}

void FillXObj::open(ObjectType type, const Common::Path &path) {
	FillXObject::initMethods(xlibMethods);
	g_lingo->exposeXObject(xlibName, new FillXObject(type));
}

void FillXObj::close(ObjectType type) {
	FillXObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

static FillXObject *getMe() {
	return static_cast<FillXObject *>(g_lingo->_state->me.u.obj);
}

void FillXObj::m_new(int nargs) {
	const int bottom = g_lingo->pop().asInt();
	const int right = g_lingo->pop().asInt();
	const int top = g_lingo->pop().asInt();
	const int left = g_lingo->pop().asInt();
	if (right <= left || bottom <= top) {
		g_lingo->push(-4);	// There is no such bitmap
		return;
	}

	getMe()->_rect = Common::Rect(left, top, right, bottom);
	g_lingo->push(g_lingo->_state->me);
}

void FillXObj::m_dispose(int nargs) {
	getMe()->_saved.free();
}

// Three components, false if one of them is not valid
static bool popColor(uint32 &color) {
	const int b = g_lingo->pop().asInt();
	const int g = g_lingo->pop().asInt();
	const int r = g_lingo->pop().asInt();
	if ((r | g | b) & ~0xff)
		return false;
	color = g_director->_wm->findBestColor(r, g, b);
	return true;
}

static bool popIndexedColor(uint32 &color) {
	const int index = g_lingo->pop().asInt();
	if (index & ~0xff)
		return false;
	color = g_director->transformColor(index);
	return true;
}

static int getComponent(uint32 color, int component) {
	byte rgb[3];
	if (g_director->_pixelformat.bytesPerPixel == 1)
		return g_director->getPalette()[color * 3 + component];
	g_director->_pixelformat.colorToRGB(color, rgb[0], rgb[1], rgb[2]);
	return rgb[component];
}

void FillXObj::m_rgbToIndex(int nargs) {
	uint32 color = 0;
	g_lingo->push(popColor(color) ? g_director->getColorIndex(color) : -1);
}

static void pushIndexedComponent(int component) {
	uint32 color = 0;
	g_lingo->push(popIndexedColor(color) ? getComponent(color, component) : -1);
}

void FillXObj::m_indexToRed(int nargs) {
	pushIndexedComponent(0);
}

void FillXObj::m_indexToGreen(int nargs) {
	pushIndexedComponent(1);
}

void FillXObj::m_indexToBlue(int nargs) {
	pushIndexedComponent(2);
}

void FillXObj::m_setFillColor(int nargs) {
	if (!popColor(getMe()->_fillColor))
		warning("FillXObj::m_setFillColor(): Invalid color");
}

void FillXObj::m_setIndexedFillColor(int nargs) {
	popIndexedColor(getMe()->_fillColor);
}

void FillXObj::m_setProtectedColor(int nargs) {
	getMe()->_hasProtectedColor = popColor(getMe()->_protectedColor);
}

void FillXObj::m_setIndexedProtectedColor(int nargs) {
	getMe()->_hasProtectedColor = popIndexedColor(getMe()->_protectedColor);
}

// False outside of the stage
static bool getStageColor(int x, int y, uint32 &color) {
	const Graphics::ManagedSurface *stage = g_director->getStage()->getSurface();
	if (!Common::Rect(stage->w, stage->h).contains(x, y))
		return false;
	color = stage->getPixel(x, y);
	return true;
}

static bool popStageColor(uint32 &color) {
	const int y = g_lingo->pop().asInt();
	const int x = g_lingo->pop().asInt();
	return getStageColor(x, y, color);
}

static void pushStageComponent(int component) {
	uint32 color = 0;
	g_lingo->push(popStageColor(color) ? getComponent(color, component) : -1);
}

void FillXObj::m_getIndexedColor(int nargs) {
	uint32 color = 0;
	g_lingo->push(popStageColor(color) ? g_director->getColorIndex(color) : -1);
}

void FillXObj::m_getRedColor(int nargs) {
	pushStageComponent(0);
}

void FillXObj::m_getGreenColor(int nargs) {
	pushStageComponent(1);
}

void FillXObj::m_getBlueColor(int nargs) {
	pushStageComponent(2);
}

void FillXObj::m_fill(int nargs) {
	FillXObject *me = getMe();
	const int stageY = g_lingo->pop().asInt();
	const int stageX = g_lingo->pop().asInt();
	const int x = stageX - me->_rect.left;
	const int y = stageY - me->_rect.top;

	if (me->_saved.empty()) {
		warning("FillXObj::m_fill(): Need to call mSave first");
		return;
	}

	if (!Common::Rect(me->_saved.w, me->_saved.h).contains(x, y))
		return;

	const uint32 oldColor = me->_saved.getPixel(x, y);
	if (oldColor == me->_fillColor)
		return;

	if (g_director->getPlatform() == Common::kPlatformWindows) {
		// Fills the color of the stage, which has to be in the copy, too
		uint32 stageColor = 0;
		if (!getStageColor(stageX, stageY, stageColor) || stageColor != oldColor)
			return;
	} else if (me->_hasProtectedColor && oldColor == me->_protectedColor) {
		return;
	}

	Graphics::FloodFill flood(me->_saved.surfacePtr(), oldColor, me->_fillColor);
	flood.addSeed(x, y);
	flood.fill();
}

void FillXObj::m_save(int nargs) {
	FillXObject *me = getMe();
	const Graphics::ManagedSurface *stage = g_director->getStage()->getSurface();
	me->_saved.create(me->_rect.width(), me->_rect.height(), stage->format);
	me->_saved.simpleBlitFrom(*stage, me->_rect, Common::Point());
	g_lingo->push(0);
}

void FillXObj::m_restore(int nargs) {
	const FillXObject *me = getMe();
	if (me->_saved.empty()) {
		warning("FillXObj::m_restore(): Need to call mSave first");
	} else {
		Window *stage = g_director->getStage();
		stage->getSurface()->simpleBlitFrom(me->_saved, Common::Point(me->_rect.left, me->_rect.top));
		stage->getMacWindow()->addDirtyRect(me->_rect);
		stage->getMacWindow()->setContentDirty(true);
	}

	g_lingo->push(0);
}

} // End of namespace Director
