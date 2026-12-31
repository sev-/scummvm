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

#include "common/memstream.h"
#include "common/printman.h"
#include "common/system.h"
#include "common/util.h"
#include "graphics/managed_surface.h"
#include "graphics/palette.h"
#include "gui/gui-manager.h"
#include "image/bmp.h"

#include "director/director.h"
#include "director/movie.h"
#include "director/picture.h"
#include "director/window.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/m/movutils.h"
#include "director/lingo/xtras/f/fileio.h"

/**************************************************
 *
 * USED IN:
 * Shipped with Director 4 (Mac)
 * AMBER: Journeys Beyond
 * Gahan Wilson's Ultimate Haunted House
 * Momi no Ki no Shita de: The Day of St. Claus
 * Virtual Nightclub
 * Great Adventures by Fisher-Price: Pirate Ship
 * Stay Tooned
 *
 **************************************************/

/*
-- MovieUtilities External Factory, v. 1.0.7  by David Jackson Shields
--MovUtils
I      mNew                  --Create new XObject instance
X      mDispose              --Dispose of XObject instance
S      mName                 --Return the XObject name (MovUtils)
SS     mGetVolName           --Return name of disk drive (volume) from path
S      mGetSystemPath        --Return system directory path as a string
S      mGetWindowsPath       --Return Windows directory path as a string
IS     mSetDefaultPath       --Set current drive:irectory path
SS     mGetChildWindowNames  --Return string of all Child window names,
--                                     given a Parent window name
IS     mGetNamedWindowHdl    --Return the ID handle to the named window
--                                     (needed for MCI commands)
XSLLII mDrawLine             --Draw line in the named window from point A
--                                     to point B, at specified pen width and color
ISLI   mDrawOval             --Draw filled oval (ellipse) in the named window,
--                                     the bounds RECT, using specified fill color
ISLI   mDrawRect             --Draw filled RECT in the named window, within the bounds
--                                     RECT, using specified fill color
ISLII  mDrawRoundRect        --Draw filled rounded RECT in the named window, within bounds
--                                     RECT, with specified curvature and fill color
ISLI   mDrawPoly             --Draw filled polygon in named window from a linear
--                                     list of coordinates, using specified fill color
ISLIII mDrawPie              --Draw filled arc in named window, within bounds RECT, from
--                                     start angle to arc angle, using specified fill color
I      mPrintLandscape       --Print the Stage in Landscape orientation using dithered grays
SS     mNoPunct              --Remove all punctuation chars from text
SS     mToUpperCase          --Convert text to all upperCase chars
SS     mToLowerCase          --Convert text to all lowerCase chars
SS     mTrimWhiteChars       --Remove leading and trailing 'white space' chars from text
SS     mDollarFormat         --Convert number string to US currency format
ISI    mGetWordStart         --Find number of chars to start of specified word
ISI    mGetWordEnd           --Find number of chars to end   of specified word
ISI    mGetLineStart         --Find number of chars to start of specified line
ISI    mGetLineEnd           --Find number of chars to end   of specified line
IS     mIsAlphaNum           --Return Boolean whether char is alphaNumeric
IS     mIsAlpha              --Return Boolean whether char is alphabetic
IS     mIsUpper              --Return Boolean whether char is upperCase alphabetic
IS     mIsLower              --Return Boolean whether char is lowerCase alphabetic
IS     mIsDigit              --Return Boolean whether char is a decimal digit
IS     mIsPunctuation        --Return Boolean whether char is punctuation
IS     mIsWhiteSpace         --Return Boolean whether char is a 'white space' char
IS     mIsPrintable          --Return Boolean whether char is printable
IS     mIsGraphic            --Return Boolean whether char is graphic
IS     mIsControl            --Return Boolean whether char is a control char
IS     mIsHex                --Return Boolean whether char is a hexadecimal digit
III    mBitSet               --Set   specified bit within a long integer
III    mBitTest              --Test  specified bit within a long integer
III    mBitClear             --Clear specified bit within a long integer
II     mBitShiftL            --Shift specified bit left  within a long integer
II     mBitShiftR            --Shift specified bit right within a long integer
III    mBitAnd               --Perform logical AND operation of two long integers
III    mBitOr                --Perform logical OR  operation of two long integers
III    mBitXOr               --Perform logical XOR operation of two long integers
II     mBitNot               --Perform logical NOT operation on a long integer
IS     mBitStringToNumber    --Translate string of '1's and '0's to a long integer
PL     mStageToCast          --Returns a picture handle to the image in the Rect on Stage
ISL    mStageToDIB           --Save, to a named bitmap file, the image in the Rect on Stage
ISL    mStageToPICT          --Save, to a Mac PICT file, the image in the Rect on Stage
SS     mCRtoCRLF             --Add a LineFeed to each Return char within Macintosh text
SS     mCRLFtoCR             --Remove LineFeed from each end of line within Windows text
III    mGetMessage           --Get mouse/key messages from the application message queue
 */

namespace Director {

const char *const MovUtilsXObj::xlibNames[] = {
	"MovUtils",
	"MovieUtilities",
	nullptr
};
const XlibFileDesc MovUtilsXObj::fileNames[] = {
	{ "MOVUTILS",	nullptr },
	{ "MovieUtilities",	nullptr },
	{ "movieutl", nullptr },
	{ nullptr,		nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",				MovUtilsXObj::m_new,		 0, 0,	400 },
	{ "dispose",				MovUtilsXObj::m_dispose,		 0, 0,	400 },
	{ "name",				MovUtilsXObj::m_name,		 0, 0,	400 },
	{ "getVolName",				MovUtilsXObj::m_getVolName,		 1, 1,	400 },
	{ "getSystemPath",				MovUtilsXObj::m_getSystemPath,		 0, 0,	400 },
	{ "getWindowsPath",				MovUtilsXObj::m_getWindowsPath,		 0, 0,	400 },
	{ "setDefaultPath",				MovUtilsXObj::m_setDefaultPath,		 1, 1,	400 },
	{ "getChildWindowNames",				MovUtilsXObj::m_getChildWindowNames,		 1, 1,	400 },
	{ "getNamedWindowHdl",				MovUtilsXObj::m_getNamedWindowHdl,		 1, 1,	400 },
	{ "drawLine",				MovUtilsXObj::m_drawLine,		 5, 5,	400 },
	{ "drawOval",				MovUtilsXObj::m_drawOval,		 3, 3,	400 },
	{ "drawRect",				MovUtilsXObj::m_drawRect,		 3, 3,	400 },
	{ "drawRoundRect",				MovUtilsXObj::m_drawRoundRect,		 4, 4,	400 },
	{ "drawPoly",				MovUtilsXObj::m_drawPoly,		 3, 3,	400 },
	{ "drawPie",				MovUtilsXObj::m_drawPie,		 5, 5,	400 },
	{ "printLandscape",				MovUtilsXObj::m_printLandscape,		 0, 0,	400 },
	{ "noPunct",				MovUtilsXObj::m_noPunct,		 1, 1,	400 },
	{ "toUpperCase",				MovUtilsXObj::m_toUpperCase,		 1, 1,	400 },
	{ "toLowerCase",				MovUtilsXObj::m_toLowerCase,		 1, 1,	400 },
	{ "trimWhiteChars",				MovUtilsXObj::m_trimWhiteChars,		 1, 1,	400 },
	{ "dollarFormat",				MovUtilsXObj::m_dollarFormat,		 1, 1,	400 },
	{ "getWordStart",				MovUtilsXObj::m_getWordStart,		 2, 2,	400 },
	{ "getWordEnd",				MovUtilsXObj::m_getWordEnd,		 2, 2,	400 },
	{ "getLineStart",				MovUtilsXObj::m_getLineStart,		 2, 2,	400 },
	{ "getLineEnd",				MovUtilsXObj::m_getLineEnd,		 2, 2,	400 },
	{ "isAlphaNum",				MovUtilsXObj::m_isAlphaNum,		 1, 1,	400 },
	{ "isAlpha",				MovUtilsXObj::m_isAlpha,		 1, 1,	400 },
	{ "isUpper",				MovUtilsXObj::m_isUpper,		 1, 1,	400 },
	{ "isLower",				MovUtilsXObj::m_isLower,		 1, 1,	400 },
	{ "isDigit",				MovUtilsXObj::m_isDigit,		 1, 1,	400 },
	{ "isPunctuation",				MovUtilsXObj::m_isPunctuation,		 1, 1,	400 },
	{ "isWhiteSpace",				MovUtilsXObj::m_isWhiteSpace,		 1, 1,	400 },
	{ "isPrintable",				MovUtilsXObj::m_isPrintable,		 1, 1,	400 },
	{ "isGraphic",				MovUtilsXObj::m_isGraphic,		 1, 1,	400 },
	{ "isControl",				MovUtilsXObj::m_isControl,		 1, 1,	400 },
	{ "isHex",				MovUtilsXObj::m_isHex,		 1, 1,	400 },
	{ "bitSet",				MovUtilsXObj::m_bitSet,		 2, 2,	400 },
	{ "bitTest",				MovUtilsXObj::m_bitTest,		 2, 2,	400 },
	{ "bitClear",				MovUtilsXObj::m_bitClear,		 2, 2,	400 },
	{ "bitShiftL",				MovUtilsXObj::m_bitShiftL,		 1, 1,	400 },
	{ "bitShiftR",				MovUtilsXObj::m_bitShiftR,		 1, 1,	400 },
	{ "bitAnd",				MovUtilsXObj::m_bitAnd,		 2, 2,	400 },
	{ "bitOr",				MovUtilsXObj::m_bitOr,		 2, 2,	400 },
	{ "bitXOr",				MovUtilsXObj::m_bitXOr,		 2, 2,	400 },
	{ "bitNot",				MovUtilsXObj::m_bitNot,		 1, 1,	400 },
	{ "bitStringToNumber",				MovUtilsXObj::m_bitStringToNumber,		 1, 1,	400 },
	{ "stageToCast",				MovUtilsXObj::m_stageToCast,		 1, 1,	400 },
	{ "stageToDIB",				MovUtilsXObj::m_stageToDIB,		 2, 2,	400 },
	{ "stageToPICT",				MovUtilsXObj::m_stageToPICT,		 2, 2,	400 },
	{ "cRtoCRLF",				MovUtilsXObj::m_cRtoCRLF,		 1, 1,	400 },
	{ "cRLFtoCR",				MovUtilsXObj::m_cRLFtoCR,		 1, 1,	400 },
	{ "getMessage",				MovUtilsXObj::m_getMessage,		 2, 2,	400 },
	{ nullptr, nullptr, 0, 0, 0 }
};

static const BuiltinProto xlibBuiltins[] = {
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

MovUtilsXObject::MovUtilsXObject(ObjectType ObjectType) :Object<MovUtilsXObject>("MovUtils") {
	_objType = ObjectType;
}

void MovUtilsXObj::open(ObjectType type, const Common::Path &path) {
    MovUtilsXObject::initMethods(xlibMethods);
    MovUtilsXObject *xobj = new MovUtilsXObject(type);
	for (uint i = 0; xlibNames[i]; i++) {
		g_lingo->exposeXObject(xlibNames[i], xobj);
	}
    g_lingo->initBuiltIns(xlibBuiltins);
}

void MovUtilsXObj::close(ObjectType type) {
    MovUtilsXObject::cleanupMethods();
	for (uint i = 0; xlibNames[i]; i++) {
		g_lingo->_globalvars[xlibNames[i]] = Datum();
	}
}

void MovUtilsXObj::m_new(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(g_lingo->_state->me);
}

void MovUtilsXObj::m_dispose(int nargs) {
	g_lingo->dropStack(nargs);
}

void MovUtilsXObj::m_name(int nargs) {
	g_lingo->push(Common::String("MovUtils"));
}

// The library works with bytes, strings are UTF-8
static Common::String popText() {
	return g_lingo->pop().asString().decode(Common::kUtf8).encode(g_director->getPlatformEncoding());
}

static void pushText(const Common::String &text) {
	g_lingo->push(text.decode(g_director->getPlatformEncoding()).encode(Common::kUtf8));
}

void MovUtilsXObj::m_getVolName(int nargs) {
	const Common::String path = popText();
	pushText(path.empty() ? path : path.substr(0, 1) + ":");
}

void MovUtilsXObj::m_getSystemPath(int nargs) {
	g_lingo->push(Common::String("C:\\WINDOWS\\SYSTEM"));
}

void MovUtilsXObj::m_getWindowsPath(int nargs) {
	g_lingo->push(Common::String("C:\\WINDOWS"));
}

// Only tells if the folder exists: files are found and saved without a current folder of the system
void MovUtilsXObj::m_setDefaultPath(int nargs) {
	g_lingo->push(FileIOXtra::folderExists(g_lingo->pop().asString()) ? 0 : -1);
}

static bool isStageName(const Common::String &name) {
	return name.equalsIgnoreCase("the stage") || name.equalsIgnoreCase("thestage") || name.equalsIgnoreCase("stage");
}

static Window *findWindow(const Common::String &name) {
	if (isStageName(name))
		return g_director->getStage();
	for (Window *window : *g_director->getWindowList())
		if (!name.empty() && window->_title.equalsIgnoreCase(name))
			return window;
	return nullptr;
}

// Of the windows beside the stage, the others have no children with a title.
void MovUtilsXObj::m_getChildWindowNames(int nargs) {
	Common::String names;
	if (isStageName(g_lingo->pop().asString())) {
		for (Window *window : *g_director->getWindowList()) {
			bool isPrintable = !window->_title.empty();
			for (uint i = 0; i < window->_title.size(); i++)
				isPrintable &= Common::isPrint(window->_title[i]);
			if (isPrintable)
				names += (names.empty() ? "" : ", ") + window->_title;
		}
	}

	g_lingo->push(names);
}

void MovUtilsXObj::m_getNamedWindowHdl(int nargs) {
	Window *window = findWindow(g_lingo->pop().asString());
	g_lingo->push(window ? window->getId() + 1 : 0);
}

// Also rects and points. The result is an error code
static int readNumbers(const Datum &list, uint count, int *numbers) {
	if (list.type != ARRAY && list.type != RECT && list.type != POINT)
		return -1;
	if (list.u.farr->arr.size() < count)
		return -2;
	for (uint i = 0; i < count; i++)
		numbers[i] = (int16)list.u.farr->arr[i].asInt();
	return 0;
}

static int readRect(const Datum &list, Common::Rect &rect) {
	int numbers[4];
	const int error = readNumbers(list, 4, numbers);
	if (!error) {
		if (numbers[2] < numbers[0])
			numbers[2] = MIN(numbers[0] + 16, 0x7fff);
		if (numbers[3] < numbers[1])
			numbers[3] = MIN(numbers[1] + 16, 0x7fff);
		rect = Common::Rect(numbers[0], numbers[1], numbers[2], numbers[3]);
	}

	return error;
}

// Draws into a window until something else is drawn there. Without such a window it is the screen.
class WindowPainter {
public:
	WindowPainter(const Datum &windowName, int color) {
		_window = findWindow(windowName.asString());

		if (!_window) {
			_window = g_director->getStage();
			const Common::Rect &inner = _window->getMacWindow()->getInnerDimensions();
			_offset = Common::Point(-inner.left, -inner.top);
		}

		// It is an index of Windows, whose palettes have the opposite order
		color = ABS<int>((int16)color);
		_color = g_director->transformColor(color > 255 ? 255 : 255 - color);
	}

	~WindowPainter() {
		_window->addDirtyRect(_dirtyRect);
		_window->getMacWindow()->setContentDirty(true);
	}

	void fill(int left, int top, int right, int bottom) {
		Graphics::ManagedSurface *surface = _window->getSurface();
		left = MAX<int>(left + _offset.x, 0);
		top = MAX<int>(top + _offset.y, 0);
		right = MIN<int>(right + _offset.x, surface->w);
		bottom = MIN<int>(bottom + _offset.y, surface->h);
		if (left >= right || top >= bottom)
			return;

		const Common::Rect rect(left, top, right, bottom);
		surface->fillRect(rect, _color);
		if (_dirtyRect.isEmpty())
			_dirtyRect = rect;
		else
			_dirtyRect.extend(rect);
	}

	void fillRow(int left, int right, int y) {
		fill(left, y, right, y + 1);
	}

private:
	Window *_window;
	Common::Point _offset;
	uint32 _color;
	Common::Rect _dirtyRect;
};

static bool hasPalette() {
	return g_director->_colorDepth == 8;
}

// The empty pixels at both ends of a row of an oval, within a pixel of those of Windows 95
static int getOvalInset(int width, int height, int row) {
	const double y = (2 * row + 1 - height) / (double)height;
	return (int)(width / 2.0 * (1 - sqrt(1 - y * y)) + 0.375);
}

// The way to a pixel of a line, in the direction with less pixels
static int getLineOffset(int distance, int pixel, int length) {
	if (ABS(distance) == length)
		return distance < 0 ? -pixel : pixel;
	const int offset = MAX((ABS(distance) * pixel + length - 1) / length - 1, 0);
	return distance < 0 ? -offset : offset;
}

void MovUtilsXObj::m_drawLine(int nargs) {
	const int color = g_lingo->pop().asInt();
	const int width = MAX(ABS(g_lingo->pop().asInt()) / 2, 1);
	const Datum toArg = g_lingo->pop();
	const Datum fromArg = g_lingo->pop();
	const Datum window = g_lingo->pop();

	int from[2], to[2];
	int error = readNumbers(fromArg, 2, from);
	if (!error)
		error = readNumbers(toArg, 2, to);
	if (!error && !hasPalette())
		error = -1;

	g_lingo->push(error);
	if (error)
		return;

	WindowPainter painter(window, color);
	const int distanceX = to[0] - from[0], distanceY = to[1] - from[1];
	const int length = MAX(ABS(distanceX), ABS(distanceY));
	for (int i = 0; i <= length; i++) {
		const int left = from[0] + getLineOffset(distanceX, i, length) - width / 2;
		const int top = from[1] + getLineOffset(distanceY, i, length) - width / 2;
		for (int row = 0; row < width; row++) {
			const int inset = getOvalInset(width, width, row);
			painter.fillRow(left + inset, left + width - inset, top + row);
		}
	}
}

// The arguments of the shapes in a rectangle: true if it can be drawn
static bool popShape(Datum &window, Common::Rect &rect) {
	const Datum rectArg = g_lingo->pop();
	window = g_lingo->pop();
	int error = readRect(rectArg, rect);
	if (!error && !hasPalette())
		error = -1;
	g_lingo->push(error);
	return !error;
}

void MovUtilsXObj::m_drawOval(int nargs) {
	const int color = g_lingo->pop().asInt();
	Datum window;
	Common::Rect rect;
	if (!popShape(window, rect) || rect.width() < 2)
		return;

	WindowPainter painter(window, color);
	for (int y = 0; y < rect.height(); y++) {
		const int inset = getOvalInset(rect.width(), rect.height(), y);
		painter.fillRow(rect.left + inset, rect.right - inset, rect.top + y);
	}
}

// Without an outline Windows leaves out the last pixels
void MovUtilsXObj::m_drawRect(int nargs) {
	const int color = g_lingo->pop().asInt();
	Datum window;
	Common::Rect rect;
	if (popShape(window, rect))
		WindowPainter(window, color).fill(rect.left, rect.top, rect.right - 1, rect.bottom - 1);
}

void MovUtilsXObj::m_drawRoundRect(int nargs) {
	const int color = g_lingo->pop().asInt();
	const int curvature = ABS(g_lingo->pop().asInt());
	Datum window;
	Common::Rect rect;
	if (!popShape(window, rect))
		return;

	WindowPainter painter(window, color);
	if (!curvature) {
		painter.fill(rect.left, rect.top, rect.right - 1, rect.bottom - 1);
		return;
	}

	const int width = MIN<int>(curvature + 1, rect.width()), height = MIN<int>(curvature + 1, rect.height());
	for (int y = 0; y < rect.height() - 1; y++) {
		const int row = MIN(y, rect.height() - 1 - y);
		const int inset = row < height / 2 ? getOvalInset(width, height, row) : 0;
		painter.fillRow(rect.left + inset, rect.right - inset, rect.top + y);
	}
}

void MovUtilsXObj::m_drawPoly(int nargs) {
	const int color = g_lingo->pop().asInt();
	const Datum list = g_lingo->pop();
	const Datum window = g_lingo->pop();

	if (list.type != ARRAY || !hasPalette()) {
		g_lingo->push(-1);
		return;
	}

	const uint count = list.u.farr->arr.size();
	if (count > 16384) {
		g_lingo->push(-500);
		return;
	}

	g_lingo->push(0);

	// The original forgets to copy the last point, so it is 0, 0
	Common::Array<Common::Point> polygon((count + 1) / 2);
	int top = 0, bottom = 0;
	for (uint i = 0; i + 1 < polygon.size(); i++) {
		polygon[i] = Common::Point(list.u.farr->arr[i * 2].asInt(), list.u.farr->arr[i * 2 + 1].asInt());
		top = MIN<int>(top, polygon[i].y);
		bottom = MAX<int>(bottom, polygon[i].y);
	}

	// Each pixel which is touched at the top of its row is filled
	WindowPainter painter(window, color);
	Common::Array<double> edges;
	for (int y = top; y < bottom; y++) {
		edges.clear();

		for (uint i = 0; i < polygon.size(); i++) {
			const Common::Point &a = polygon[i], &b = polygon[(i + 1) % polygon.size()];
			if ((a.y <= y) != (b.y <= y))
				edges.push_back(a.x + (double)(y - a.y) * (b.x - a.x) / (b.y - a.y));
		}

		Common::sort(edges.begin(), edges.end());
		for (uint i = 0; i + 1 < edges.size(); i += 2)
			painter.fillRow((int)floor(edges[i]), (int)ceil(edges[i + 1]), y);
	}
}

void MovUtilsXObj::m_drawPie(int nargs) {
	const int color = g_lingo->pop().asInt();
	const int arcAngle = g_lingo->pop().asInt();
	const int startAngle = g_lingo->pop().asInt();
	Datum window;
	Common::Rect rect;
	if (!popShape(window, rect))
		return;

	// 0 degrees are at the top. The ends are rounded to pixels, if they are the same it is the whole oval
	const int radiusX = rect.width() / 2, radiusY = rect.height() / 2;
	const double start = (90 - startAngle) * M_PI / 180, end = (90 - startAngle - arcAngle) * M_PI / 180;
	const int startX = (int)(cos(start) * radiusX), startY = (int)(sin(start) * radiusY);
	const int endX = (int)(cos(end) * radiusX), endY = (int)(sin(end) * radiusY);
	const int turn = endX * startY - endY * startX;
	const bool isWhole = turn == 0 && endX * startX + endY * startY >= 0;

	WindowPainter painter(window, color);
	for (int y = 0; y < rect.height() - 1; y++) {
		const int inset = getOvalInset(rect.width(), rect.height() - 1, y);
		for (int x = inset; x < rect.width() - inset; x++) {
			// From the middle, in halves of a pixel
			const int posX = (x + 1 - radiusX) * 2, posY = (radiusY - y) * 2 - 1;
			const bool isAfterEnd = endX * posY - endY * posX >= 0, isBeforeStart = posX * startY - posY * startX >= 0;
			if (isWhole || (turn < 0 ? isAfterEnd || isBeforeStart : isAfterEnd && isBeforeStart))
				painter.fillRow(rect.left + x, rect.left + x + 1, rect.top + y);
		}
	}
}

// Each pixel gets 4 x 4 dots of the printer
void MovUtilsXObj::m_printLandscape(int nargs) {
	static const uint16 patterns[] = {
		0x0000, 0x0400, 0x0401, 0x0501, 0x0505, 0x0525, 0xA425, 0xA5A5,
		0xA7A5, 0xE5B5, 0xF5B6, 0xF5F5, 0xF5FD, 0xF7FD, 0xF7FF, 0xFFFF
	};

	g_lingo->push(0);
	if (g_director->getGameGID() == GID_TEST || debugChannelSet(-1, kDebugFewFramesOnly)) {
		warning("MovUtilsXObj::m_printLandscape(): Not printing due to tests");
		return;
	}

	const Graphics::ManagedSurface *stage = g_director->getStage()->getSurface();
	const byte *palette = g_director->getPalette();
	Graphics::ManagedSurface page(stage->w * 4, stage->h * 4, Graphics::PixelFormat::createFormatRGBA32());
	for (int y = 0; y < page.h; y++) {
		for (int x = 0; x < page.w; x++) {
			const uint32 color = stage->getPixel(x / 4, y / 4);
			byte r, g, b;
			if (stage->format.isCLUT8()) {
				r = palette[color * 3];
				g = palette[color * 3 + 1];
				b = palette[color * 3 + 2];
			} else {
				stage->format.colorToRGB(color, r, g, b);
			}

			// The original has exchanged red and blue
			const uint16 pattern = patterns[(11 * r + 59 * g + 30 * b) / 1600];
			const bool isWhite = pattern & (1 << (y % 4 * 4 + 3 - x % 4));
			const byte level = isWhite ? 0xff : 0;
			page.setPixel(x, y, page.format.RGBToColor(level, level, level));
		}
	}

	Movie *movie = g_director->getCurrentMovie();
	movie->_inGuiMessageBox = true;
	g_director->_wm->clearHandlingWidgets();
	g_system->getPrintingManager()->setJobName("Director 4.0 - Spooler Job");
	g_gui.printImage(page, true, false, kPageOrientationLandscape);
	movie->_inGuiMessageBox = false;
}

void MovUtilsXObj::m_noPunct(int nargs) {
	Common::String text = popText();
	for (uint i = 0; i < text.size(); i++)
		if (Common::isPunct(text[i]))
			text.setChar(' ', i);
	pushText(text);
}

// The case of the letters in the code page of Windows
static byte toWindowsUpper(byte c) {
	if (Common::isLower(c) || (c >= 0xe0 && c <= 0xfe && c != 0xf7))
		return c - 0x20;
	return c == 0x9a || c == 0x9c ? c - 0x10 : c == 0xff ? 0x9f : c;
}

static byte toWindowsLower(byte c) {
	if (Common::isUpper(c) || (c >= 0xc0 && c <= 0xde && c != 0xd7))
		return c + 0x20;
	return c == 0x8a || c == 0x8c ? c + 0x10 : c == 0x9f ? 0xff : c;
}

void MovUtilsXObj::m_toUpperCase(int nargs) {
	Common::String text = popText();
	for (uint i = 0; i < text.size(); i++)
		text.setChar(toWindowsUpper(text[i]), i);
	pushText(text);
}

void MovUtilsXObj::m_toLowerCase(int nargs) {
	Common::String text = popText();
	for (uint i = 0; i < text.size(); i++)
		text.setChar(toWindowsLower(text[i]), i);
	pushText(text);
}

void MovUtilsXObj::m_trimWhiteChars(int nargs) {
	Common::String text = popText();
	text.trim();
	pushText(text);
}

void MovUtilsXObj::m_dollarFormat(int nargs) {
	Common::String text = popText().substr(0, 63);

	// Large numbers wrap around, and can get negative
	uint32 value = 0;
	const char *digit = text.c_str();
	while (Common::isSpace(*digit))
		digit++;

	const bool hasMinus = *digit == '-';
	if (hasMinus || *digit == '+')
		digit++;
	for (; Common::isDigit(*digit); digit++)
		value = value * 10 + *digit - '0';
	const bool isNegative = (int32)(hasMinus ? 0 - value : value) < 0;

	// The digits are written over the text if it starts with a point, so other characters can stay behind them
	Common::String number;
	if (text.firstChar() == '.') {
		number = text;
		text = "0" + text;
	}

	uint count = 0, point = 0;
	for (uint i = 0; i < text.size(); i++) {
		if (!Common::isDigit(text[i]) && text[i] != '.')
			continue;

		if (count < number.size())
			number.setChar(text[i], count);
		else
			number += text[i];

		count++;
		if (text[i] == '.')
			point = i;
	}

	if (!count) {
		pushText(text);
		return;
	}

	if (!point) {
		number += ".00";
		point = count;
	}

	// Thousands are counted from the point in the text as it was given, and without the bracket
	text = isNegative ? "($" + number + ")" : "$" + number + " ";
	Common::String result = text.substr(0, isNegative ? 3 : 2);
	for (uint i = result.size(); i < text.size(); i++) {
		if (i < point && (uint16)(i - point + 11) % 3 == 0)
			result += ',';
		result += text[i];
	}

	pushText(result);
}

// All of these return a position from 1. Without such a word or line it is the start or the end of the text.
void MovUtilsXObj::m_getWordStart(int nargs) {
	const int number = g_lingo->pop().asInt();
	const Common::String text = popText();
	int found = 0;
	uint i = 0;
	for (; i < text.size(); i++) {
		found += Common::isAlnum(text[i]) && (i == 0 || !Common::isAlnum(text[i - 1]));
		if (found >= number)
			break;
	}

	g_lingo->push(i < text.size() ? (int)i + 1 : 1);
}

void MovUtilsXObj::m_getWordEnd(int nargs) {
	const int number = g_lingo->pop().asInt();
	const Common::String text = popText();
	int found = 0;
	uint i = 0;
	for (; i < text.size(); i++) {
		found += Common::isAlnum(text[i]) && (i + 1 == text.size() || !Common::isAlnum(text[i + 1]));
		if (found >= number)
			break;
	}

	g_lingo->push((int)MIN(i + 1, text.size()));
}

void MovUtilsXObj::m_getLineStart(int nargs) {
	const int number = g_lingo->pop().asInt();
	const Common::String text = popText();
	int found = 0;
	uint i = 0;
	for (; i < text.size(); i++)
		if ((i == 0 || text[i - 1] == '\r') && ++found >= number)
			break;

	g_lingo->push(i < text.size() ? (int)i + 1 : 1);
}

void MovUtilsXObj::m_getLineEnd(int nargs) {
	const int number = g_lingo->pop().asInt();
	const Common::String text = popText();
	int found = 0;
	uint i = 0;
	for (; i < text.size(); i++)
		if ((i + 1 == text.size() || text[i + 1] == '\r') && ++found >= number)
			break;

	g_lingo->push((int)MIN(i + 1, text.size()));
}

void MovUtilsXObj::m_isAlphaNum(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isAlphaNum(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isAlnum(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isAlpha(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isAlpha(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isAlpha(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isUpper(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isUpper(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isUpper(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isLower(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isLower(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isLower(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isDigit(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isDigit(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isDigit(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isPunctuation(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isPunctuation(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isPunct(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isWhiteSpace(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isWhiteSpace(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isSpace(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isPrintable(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isPrintable(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isPrint(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isGraphic(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isGraphic(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isGraph(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isControl(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isControl(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isCntrl(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

void MovUtilsXObj::m_isHex(int nargs) {
	Datum result(0);
	if (nargs != 1) {
		warning("MovUtilsXObj::m_isHex(): expected 1 arg");
		g_lingo->dropStack(nargs);
	} else {
		char test = g_lingo->pop().asString().firstChar();
		result = Datum(Common::isXDigit(test) ? 1 : 0);
	}
	g_lingo->push(result);
}

static uint32 getBitMask(int bit) {
	bit %= 32;
	return bit < 0 ? 0 : 1U << bit;
}

void MovUtilsXObj::m_bitSet(int nargs) {
	const uint32 mask = getBitMask(g_lingo->pop().asInt());
	g_lingo->push((int)(g_lingo->pop().asInt() | mask));
}

void MovUtilsXObj::m_bitTest(int nargs) {
	const uint32 mask = getBitMask(g_lingo->pop().asInt());
	g_lingo->push((g_lingo->pop().asInt() & mask) == mask ? 1 : 0);
}

void MovUtilsXObj::m_bitClear(int nargs) {
	const uint32 mask = getBitMask(g_lingo->pop().asInt());
	g_lingo->push((int)(g_lingo->pop().asInt() & ~mask));
}

void MovUtilsXObj::m_bitShiftL(int nargs) {
	g_lingo->push((g_lingo->pop().asInt() & 0x3fffffff) << 1);
}

void MovUtilsXObj::m_bitShiftR(int nargs) {
	g_lingo->push(g_lingo->pop().asInt() >> 1);
}

void MovUtilsXObj::m_bitAnd(int nargs) {
	const int b = g_lingo->pop().asInt();
	g_lingo->push(g_lingo->pop().asInt() & b);
}

void MovUtilsXObj::m_bitOr(int nargs) {
	const int b = g_lingo->pop().asInt();
	g_lingo->push(g_lingo->pop().asInt() | b);
}

void MovUtilsXObj::m_bitXOr(int nargs) {
	const int b = g_lingo->pop().asInt();
	g_lingo->push(g_lingo->pop().asInt() ^ b);
}

void MovUtilsXObj::m_bitNot(int nargs) {
	g_lingo->push(~g_lingo->pop().asInt() & 0x7fffffff);
}

// Characters which are no bits are skipped
void MovUtilsXObj::m_bitStringToNumber(int nargs) {
	Common::String text = popText().substr(0, 32);
	if (text.size() == 32)	// The sign is ignored
		text.deleteChar(0);

	uint32 result = 0, bit = 1;
	for (uint i = text.size(); i-- > 0;) {
		if (text[i] == '1')
			result |= bit;
		if (text[i] == '0' || text[i] == '1')
			bit <<= 1;
	}

	g_lingo->push((int)result);
}

static int readCaptureRect(const Datum &list, Common::Rect &rect) {
	int numbers[4];
	const int error = readNumbers(list, 4, numbers);
	// Nothing is captured if it is the wrong way round
	if (!error && numbers[0] < numbers[2] && numbers[1] < numbers[3])
		rect = Common::Rect(numbers[0], numbers[1], numbers[2], numbers[3]);
	return error;
}

// The part of the rectangle on the stage. The picture gets a width which is a multiple of 4.
static void captureStage(Common::Rect &rect, Graphics::ManagedSurface &picture) {
	const Graphics::ManagedSurface *stage = g_director->getStage()->getSurface();
	rect.clip(Common::Rect(stage->w, stage->h));
	if (rect.isEmpty()) {
		rect = Common::Rect();
		return;
	}

	picture.create((rect.width() + 3) & ~3, rect.height(), stage->format);
	picture.clear(g_director->_wm->_colorWhite);
	picture.copyRectToSurface(*stage, 0, 0, Common::Rect(rect.left, rect.top, MIN<int>(rect.left + picture.w, stage->w), rect.bottom));
}

void MovUtilsXObj::m_stageToCast(int nargs) {
	Datum result(0);
	Common::Rect rect;
	Graphics::ManagedSurface picture;
	if (readCaptureRect(g_lingo->pop(), rect))
		warning("MovUtilsXObj::m_stageToCast(): expected a rect");
	else
		captureStage(rect, picture);

	if (!picture.empty()) {
		result.type = PICTUREREF;
		result.u.picture = new PictureReference;
		result.u.picture->_picture = new Picture(picture);
	}
	g_lingo->push(result);
}

// The picture has the indices of Windows, whose palettes have the opposite order
static int captureForFile(Common::Rect &rect, Graphics::ManagedSurface &picture, Graphics::Palette &palette) {
	const int error = readCaptureRect(g_lingo->pop(), rect);
	if (error)
		return error;

	Graphics::ManagedSurface capture;
	captureStage(rect, capture);
	const byte *colors = g_director->getPalette();
	for (int i = 0; i < 256; i++)
		palette.set(255 - i, colors[i * 3], colors[i * 3 + 1], colors[i * 3 + 2]);

	picture.create(capture.w, capture.h, Graphics::PixelFormat::createFormatCLUT8());
	for (int y = 0; y < capture.h; y++)
		for (int x = 0; x < capture.w; x++)
			picture.setPixel(x, y, 255 - g_director->getColorIndex(capture.getPixel(x, y)));

	return 0;
}

static int writePicture(const Common::String &path, Common::MemoryWriteStreamDynamic &stream) {
	// E: is a CD-ROM
	if (path.hasPrefixIgnoreCase("E:") || !FileIOXtra::writeFile(path, Common::Array<byte>(stream.getData(), stream.size())))
		return 3;
	return 0;
}

void MovUtilsXObj::m_stageToDIB(int nargs) {
	Common::Rect rect;
	Graphics::ManagedSurface picture;
	Graphics::Palette palette(256);
	const int error = captureForFile(rect, picture, palette);
	const Common::String path = g_lingo->pop().asString();

	if (error) {
		g_lingo->push(error);
		return;
	}

	Common::MemoryWriteStreamDynamic stream(DisposeAfterUse::YES);
	Image::writeBMP(stream, picture.rawSurface(), palette);
	g_lingo->push(writePicture(path, stream));
}

static void writeRect(Common::WriteStream &stream, int left, int top, int right, int bottom) {
	stream.writeUint16BE(top);
	stream.writeUint16BE(left);
	stream.writeUint16BE(bottom);
	stream.writeUint16BE(right);
}

void MovUtilsXObj::m_stageToPICT(int nargs) {
	Common::Rect rect;
	Graphics::ManagedSurface picture;
	Graphics::Palette palette(256);
	const int error = captureForFile(rect, picture, palette);
	const Common::String path = g_lingo->pop().asString();

	if (error) {
		g_lingo->push(error);
		return;
	}

	const uint32 size = 0x880 + picture.w * picture.h;
	Common::MemoryWriteStreamDynamic stream(DisposeAfterUse::YES);
	for (int i = 0; i < 512; i++)
		stream.writeByte(0);

	stream.writeUint16BE((picture.w * picture.h + 10) & 0xffff);
	writeRect(stream, rect.left, rect.top, rect.right, rect.bottom);
	stream.writeUint16BE(0x0011);	// Version 2
	stream.writeUint16BE(0x02ff);
	stream.writeUint16BE(0x0c00);	// Header
	stream.writeUint32BE(size);
	stream.writeUint32BE(rect.left << 16);
	stream.writeUint32BE(rect.top << 16);
	stream.writeUint32BE(rect.right << 16);
	stream.writeUint32BE(rect.bottom << 16);
	stream.writeUint32BE(0);
	stream.writeUint16BE(0x0001);	// Clip
	stream.writeUint16BE(10);
	writeRect(stream, rect.left, rect.top, rect.right, rect.bottom);

	stream.writeUint16BE(0x0090);	// Bitmap without compression
	stream.writeUint16BE(0x8000 | picture.w);
	writeRect(stream, 0, 0, picture.w, picture.h);

	stream.writeUint16BE(0);		// Version
	stream.writeUint16BE(1);		// Pack type
	stream.writeUint32BE(0);		// Pack size
	stream.writeUint32BE(96 << 16);	// Resolution
	stream.writeUint32BE(96 << 16);
	stream.writeUint16BE(0);		// Pixel type
	stream.writeUint16BE(8);		// Pixel size
	stream.writeUint16BE(1);		// Components
	stream.writeUint16BE(8);		// Component size
	stream.writeUint32BE(0);		// Plane bytes
	stream.writeUint32BE(0);		// Table
	stream.writeUint32BE(0);

	// The colors have the order of the Mac, the pixels do not: the mode inverts them
	stream.writeUint32BE(0x10110);
	stream.writeUint16BE(0x8000);
	stream.writeUint16BE(255);

	for (int i = 0; i < 256; i++) {
		byte color[3];
		palette.get(255 - i, color[0], color[1], color[2]);
		stream.writeUint16BE(0);
		for (byte component : color)
			stream.writeUint16BE(component * 0x101);
	}

	writeRect(stream, 0, 0, picture.w, picture.h);
	writeRect(stream, rect.left, rect.top, rect.right, rect.bottom);
	stream.writeUint16BE(6);		// notSrcXor
	for (int y = 0; y < picture.h; y++)
		stream.write(picture.getBasePtr(0, y), picture.w);
	stream.writeUint16BE(0x00ff);
	g_lingo->push(writePicture(path, stream));
}

void MovUtilsXObj::m_cRtoCRLF(int nargs) {
	const Common::String text = popText();
	Common::String result;
	for (uint i = 0; i < text.size(); i++) {
		result += text[i];
		if (text[i] == '\r')
			result += '\n';
	}

	pushText(result);
}

void MovUtilsXObj::m_cRLFtoCR(int nargs) {
	const Common::String text = popText();
	Common::String result;
	for (uint i = 0; i < text.size(); i++) {
		result += text[i];
		// The character after a return is not looked at, also if it is another return
		if (text[i] == '\r' && ++i < text.size() && text[i] != '\n')
			result += text[i];
	}

	pushText(result);
}

// The code of a PC keyboard
static int getScanCode(Common::KeyCode key) {
	static const struct {
		int first;
		const char *keys;
	} rows[] = { { 2, "1234567890-=" }, { 16, "qwertyuiop[]" }, { 30, "asdfghjkl;'`" }, { 43, "\\zxcvbnm,./" } };
	static const struct {
		Common::KeyCode key;
		int code;
	} others[] = {
		{ Common::KEYCODE_ESCAPE, 1 }, { Common::KEYCODE_BACKSPACE, 14 }, { Common::KEYCODE_TAB, 15 },
		{ Common::KEYCODE_RETURN, 28 }, { Common::KEYCODE_KP_ENTER, 28 }, { Common::KEYCODE_LCTRL, 29 },
		{ Common::KEYCODE_RCTRL, 29 }, { Common::KEYCODE_LSHIFT, 42 }, { Common::KEYCODE_KP_DIVIDE, 53 },
		{ Common::KEYCODE_RSHIFT, 54 }, { Common::KEYCODE_KP_MULTIPLY, 55 }, { Common::KEYCODE_LALT, 56 },
		{ Common::KEYCODE_RALT, 56 }, { Common::KEYCODE_SPACE, 57 }, { Common::KEYCODE_CAPSLOCK, 58 },
		{ Common::KEYCODE_NUMLOCK, 69 }, { Common::KEYCODE_SCROLLOCK, 70 }, { Common::KEYCODE_HOME, 71 },
		{ Common::KEYCODE_KP7, 71 }, { Common::KEYCODE_UP, 72 }, { Common::KEYCODE_KP8, 72 },
		{ Common::KEYCODE_PAGEUP, 73 }, { Common::KEYCODE_KP9, 73 }, { Common::KEYCODE_KP_MINUS, 74 },
		{ Common::KEYCODE_LEFT, 75 }, { Common::KEYCODE_KP4, 75 }, { Common::KEYCODE_KP5, 76 },
		{ Common::KEYCODE_RIGHT, 77 }, { Common::KEYCODE_KP6, 77 }, { Common::KEYCODE_KP_PLUS, 78 },
		{ Common::KEYCODE_END, 79 }, { Common::KEYCODE_KP1, 79 }, { Common::KEYCODE_DOWN, 80 },
		{ Common::KEYCODE_KP2, 80 }, { Common::KEYCODE_PAGEDOWN, 81 }, { Common::KEYCODE_KP3, 81 },
		{ Common::KEYCODE_INSERT, 82 }, { Common::KEYCODE_KP0, 82 }, { Common::KEYCODE_DELETE, 83 },
		{ Common::KEYCODE_KP_PERIOD, 83 }, { Common::KEYCODE_F11, 87 }, { Common::KEYCODE_F12, 88 }
	};

	if (key >= Common::KEYCODE_F1 && key <= Common::KEYCODE_F10)
		return 59 + key - Common::KEYCODE_F1;
	for (auto &it : others)
		if (it.key == key)
			return it.code;

	for (auto &it : rows) {
		const char *found = key > 0 && key < 0x80 ? strchr(it.keys, key) : nullptr;
		if (found)
			return it.first + (int)(found - it.keys);
	}

	return 0;
}

// The number of the message in Windows
static int getMessageNumber(const Common::Event &event) {
	switch (event.type) {
	case Common::EVENT_KEYDOWN:
		return event.kbd.hasFlags(Common::KBD_ALT) || event.kbd.keycode == Common::KEYCODE_F10 ? 0x104 : 0x100;
	case Common::EVENT_KEYUP:
		return event.kbd.hasFlags(Common::KBD_ALT) || event.kbd.keycode == Common::KEYCODE_F10 ? 0x105 : 0x101;
	case Common::EVENT_MOUSEMOVE:
		return 0x200;
	case Common::EVENT_LBUTTONDOWN:
		return 0x201;
	case Common::EVENT_LBUTTONUP:
		return 0x202;
	case Common::EVENT_RBUTTONDOWN:
		return 0x204;
	case Common::EVENT_RBUTTONUP:
		return 0x205;
	case Common::EVENT_MBUTTONDOWN:
		return 0x207;
	case Common::EVENT_MBUTTONUP:
		return 0x208;
	default:
		return 0;
	}
}

// 1 looks for the mouse, 2 for keys, 3 for both. The movie does not get a message which is removed.
void MovUtilsXObj::m_getMessage(int nargs) {
	const bool remove = g_lingo->pop().asInt() != 0;
	const int kind = g_lingo->pop().asInt();

	Common::Array<Common::Event> events;
	Common::Event event;
	while (g_director->pollEvent(event))
		events.push_back(event);

	int message = 0;
	for (uint i = 0; i < events.size() && !message; i++) {
		const int number = getMessageNumber(events[i]);
		if (!number || kind < 1 || kind > 3 || !(kind & (number >= 0x200 ? 1 : 2)))
			continue;

		message = number;
		event = events[i];

		if (remove) {
			events.remove_at(i);
		} else {
			// The movie gets it at once, so that the next call finds the next message
			g_director->_injectedEvents = Common::Array<Common::Event>(events.data(), i + 1);
			g_director->processSysEvents();
			events.erase(events.begin(), events.begin() + i + 1);
		}
	}

	g_director->_injectedEvents.push_back(events);

	if (message >= 0x200) {
		const Common::Rect &stage = g_director->getStage()->getMacWindow()->getInnerDimensions();
		g_lingo->_globalvars["utilMouseH"] = Common::String::format("%d", event.mouse.x - stage.left);
		g_lingo->_globalvars["utilMouseV"] = Common::String::format("%d", event.mouse.y - stage.top);
	} else if (message) {
		if (remove && message % 4 == 0)
			g_director->_pressedKeys[event.kbd.keycode] = true;
		else if (remove)
			g_director->_pressedKeys.erase(event.kbd.keycode);

		const uint16 key = event.kbd.ascii;
		g_lingo->_globalvars["utilKeyChar"] = key > 0 && key < 0x100 ? Common::U32String(Common::u32char_type_t(key)).encode(Common::kUtf8) : Common::String();
		g_lingo->_globalvars["utilKeyCode"] = Common::String::format("%d", getScanCode(event.kbd.keycode));
	}

	g_lingo->push(message);
}

}
