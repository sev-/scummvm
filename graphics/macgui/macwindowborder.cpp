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

#include "graphics/macgui/macwindowborder.h"
#include "graphics/macgui/macwindowmanager.h"
#include "graphics/macgui/macfontmanager.h"

namespace Graphics {

using namespace Graphics::MacGUIConstants;

static const byte noborderData[3][3] = {
	{ 0, 1, 0 },
	{ 1, 0, 1 },
	{ 0, 1, 0 },
};

MacWindowBorder::MacWindowBorder() {

	_border = Common::Array<NinePatchBitmap *>(kWindowBorderMaxFlag);
	_window = nullptr;
	_wm = nullptr;
	_useInternalBorder = false;

	for (uint32 i = 0; i < kWindowBorderMaxFlag; i++)
		_border[i] = nullptr;

	_borderOffsets.left = -1;
	_borderOffsets.right = -1;
	_borderOffsets.top = -1;
	_borderOffsets.bottom = -1;
	_borderOffsets.titleTop = -1;
	_borderOffsets.titleBottom = -1;
	_borderOffsets.dark = false;
	_borderOffsets.titlePos = 0;
	_borderOffsets.closeButtonTop = -1;
	_borderOffsets.closeButtonLeft = -1;
	_borderOffsets.closeButtonWidth = 0;
	_borderOffsets.resizeButtonTop = -1;
	_borderOffsets.resizeButtonHeight = 0;
	_borderOffsets.upperScrollHeight = 0;
	_borderOffsets.lowerScrollHeight = 0;

	_borderType = 0;

	_scrollSize = -1;
	_scrollPos = 0;
}

MacWindowBorder::~MacWindowBorder() {
	for (uint32 i = 0; i < kWindowBorderMaxFlag; i++) {
		if (_border[i])
			delete _border[i];
	}
}

bool MacWindowBorder::hasBorder(uint32 flags) {
	if (flags >= kWindowBorderMaxFlag) {
		warning("Accessing non-existed border type, %d", flags);
		return false;
	}

	if (isWindowsBorder() || isMacPalette())
		return true;
	if (_useInternalBorder && !_border[flags]) {
		loadInternalBorder(flags);
	}
	return _border[flags] != nullptr;
}

void MacWindowBorder::disableBorder() {
	const byte palette[] = {
		255, 0,   255,
		0,   0,   0,
		255, 255, 255,
	};

	Graphics::ManagedSurface *noborder = new Graphics::ManagedSurface();
	noborder->create(3, 3, Graphics::PixelFormat::createFormatCLUT8());
	noborder->setPalette(palette, 0, 3);
	noborder->setTransparentColor(0);

	for (int y = 0; y < 3; y++)
		for (int x = 0; x < 3; x++)
			*((byte *)noborder->getBasePtr(x, y)) = noborderData[y][x];

	setBorder(noborder, kWindowBorderActive);

	Graphics::ManagedSurface *noborder2 = new Graphics::ManagedSurface();
	noborder2->copyFrom(*noborder);
	setBorder(noborder2, 0);
}

void MacWindowBorder::addBorder(ManagedSurface *source, uint32 flags, int titlePos) {
	if (flags >= kWindowBorderMaxFlag) {
		warning("Accessing non-existed border type");
		return;
	}
	if (_border[flags])
		delete _border[flags];

	_border[flags] = new NinePatchBitmap(source, true, titlePos);

	if (_border[flags]->getPadding().isValidRect() && _border[flags]->getPadding().left > -1 && _border[flags]->getPadding().top > -1)
		setOffsets(_border[flags]->getPadding());
}

bool MacWindowBorder::hasOffsets() const {
	return _borderOffsets.left > -1 && _borderOffsets.right > -1
		&& _borderOffsets.top > -1 && _borderOffsets.bottom > -1;
}

void MacWindowBorder::setOffsets(int left, int right, int top, int bottom) {
	_borderOffsets.left = left;
	_borderOffsets.right = right;
	_borderOffsets.top = top;
	_borderOffsets.bottom = bottom;
}

void MacWindowBorder::setOffsets(Common::Rect &rect) {
	_borderOffsets.left = rect.left;
	_borderOffsets.right = rect.right;
	_borderOffsets.top = rect.top;
	_borderOffsets.bottom = rect.bottom;
}

void MacWindowBorder::setOffsets(const BorderOffsets &offsets) {
	_borderOffsets = offsets;
}

BorderOffsets &MacWindowBorder::getOffset() {
	return _borderOffsets;
}

const BorderOffsets &MacWindowBorder::getOffset() const {
	return _borderOffsets;
}

int MacWindowBorder::getMinWidth(uint32 flags) const {
	if (isWindowsBorder())
		return hasCaption() ? 112 : _borderOffsets.left + _borderOffsets.right + 40;	// Windows allows no less
	if (isMacPalette())
		return _borderOffsets.left + _borderOffsets.right + 2 * _borderOffsets.closeButtonWidth;
	return _border[flags]->getMinWidth();
}

int MacWindowBorder::getMinHeight(uint32 flags) const {
	if (isWindowsBorder() && hasCaption())
		return 27;
	if (isWindowsBorder() || isMacPalette())
		return _borderOffsets.top + _borderOffsets.bottom;
	return _border[flags]->getMinHeight();
}

// The parts of a Mac title bar which a long title leaves free. In Mac OS 9 it can be 62 to 66
static const int kTitleMargins = 62;

// Mac OS 9 moves the letters of a long title together first, then it cuts off the end. Returns the
// width, and in condense by how much each letter is narrower
static int shortenTitle(const Font *font, Common::String &title, int maxWidth, int &condense, const char *dots = "...") {
	condense = 0;
	int width = font->getStringWidth(title);
	if (width < maxWidth)
		return width;

	condense = 1;
	width -= title.size() - 1;
	Common::String start(title);
	for (bool isCut = false; width + isCut > maxWidth && !title.empty(); isCut = true) {
		start.deleteLastChar();
		title = start.empty() ? start : start + dots;
		width = font->getStringWidth(title) - title.size() + 1;
	}

	return width;
}

static void drawCondensed(const Font *font, ManagedSurface *g, const Common::String &title, int x, int y, int condense, uint32 color) {
	for (uint i = 0; i < title.size(); i++) {
		font->drawChar(g, (byte)title[i], x, y, color);
		x += font->getCharWidth((byte)title[i]) - condense;
	}
}

void MacWindowBorder::setTitle(const Common::String& title, int width) {
	_title = title;
	const Graphics::Font *font = _wm->_fontMan->getFont(Graphics::MacFont(kMacFontSystem, 12));
	int titleWidth = font->getStringWidth(_title) + getOffset().titlePadding;

	// if titleWidth is changed, then we modify it
	// here, we change all the border that has title
	for (uint32 i = 0; i < kWindowBorderMaxFlag; i++) {
		if ((_border[i] != nullptr) && (i & kWindowBorderTitle)) {
			int maxWidth = MAX<int>(width - _border[i]->getMinWidth() + getOffset().titlePadding, 0);
			if (_useInternalBorder && getOffset().titlePadding) {
				maxWidth = MAX<int>(width - 57, 0);

				if (isMacOS9Border()) {
					Common::String shortened(_title);
					int condense;
					maxWidth = shortenTitle(font, shortened, width - kTitleMargins, condense) + getOffset().titlePadding;
				}
			}

			if (titleWidth > maxWidth)
				titleWidth = maxWidth;
			_border[i]->modifyTitleWidth(titleWidth, _useInternalBorder);
		}
	}
}

void MacWindowBorder::drawScrollBar(ManagedSurface *g) {
	// here, we first check the _scrollSize, and if it is negative, then we don't draw the scrollBar
	if (_scrollSize < 0)
		return;
	int width = _borderOffsets.right;
	int height = _borderOffsets.upperScrollHeight;
	int rx1 = g->w - width + 2;
	int ry1 = height + _scrollPos;
	int rx2 = rx1 + width - 5;
	int ry2 = ry1 + _scrollSize ;
	Common::Rect rr(rx1, ry1, rx2, ry2);

	MacPlotData pd(g, nullptr,  &_wm->getPatterns(), 1, 0, 0, {1, 1}, _wm->_colorWhite, true);
	Primitives &primitives = _wm->getDrawInvertPrimitives();
	primitives.drawFilledRect1(rr, _wm->_colorWhite, &pd);

	// after drawing, we set the _scrollSize negative, to indicate no more drawing is needed
	// if win95 mode is enabled, then we keep on drawing the scrollbar
	if (!(_wm->_mode & kWMModeWin95))
		_scrollSize = -1;
}

void MacWindowBorder::drawTitle(ManagedSurface *g, int titleOffset, int minWidth, bool active) {
	const Graphics::Font *font = _wm->_fontMan->getFont(Graphics::MacFont(kMacFontSystem, 12));
	int width = g->w;

	// The dark title bar is white while the window is not active
	uint32 titleColor = getOffset().dark && (active || !_useInternalBorder) ? _wm->_colorWhite : _wm->_colorBlack;
	if (!active && _useInternalBorder && !getOffset().dark)
		titleColor = (_wm->_mode & kWMModeMacOS9) ? _wm->findBestColor(0x77, 0x77, 0x77) : _wm->findBestColor(0x88, 0x88, 0x88);

	int titleY = getOffset().titleTop;
	int titleWidth = font->getStringWidth(_title) + 8;
	int yOff = _wm->_fontMan->hasBuiltInFonts() ? 3 : _useInternalBorder ? 0 : 1;
	int xOff = _useInternalBorder ? getOffset().titlePadding / 2 : 4;
	int maxWidth = MAX<int>(width - minWidth - 7 - 4, 0);
	if (titleWidth > maxWidth)
		titleWidth = maxWidth;

	if (_useInternalBorder && getOffset().titlePadding && font->getStringWidth(_title) >= width - kTitleMargins) {
		Common::String title(_title);
		int condense = 0;
		if (isMacOS9Border())
			shortenTitle(font, title, width - kTitleMargins, condense);

		ManagedSurface bar(*g, Common::Rect(CLIP<int>(titleOffset + xOff + width - kTitleMargins, 0, width), getOffset().top));
		drawCondensed(font, &bar, title, titleOffset + xOff, titleY + yOff, condense, titleColor);
		return;
	}

	font->drawString(g, _title, titleOffset + xOff, titleY + yOff, titleWidth, titleColor);
}

void MacWindowBorder::setBorderType(int type) {
	if (_window)
		setOffsets(_window->_wm->getBorderOffsets(type));

	// The bitmaps belong to the old type
	if (_useInternalBorder && type != _borderType) {
		for (uint32 i = 0; i < kWindowBorderMaxFlag; i++) {
			delete _border[i];
			_border[i] = nullptr;
		}
	}

	_useInternalBorder = true;
	_borderType = type;
}

void MacWindowBorder::loadBorder(Common::SeekableReadStream &file, uint32 flags, int lo, int ro, int to, int bo) {
	BorderOffsets offsets;
	offsets.left = lo;
	offsets.right = ro;
	offsets.top = to;
	offsets.bottom = bo;
	offsets.titleTop = -1;
	offsets.titleBottom = -1;
	offsets.titlePos = 0;
	offsets.dark = false;
	offsets.closeButtonTop = -1;
	offsets.closeButtonLeft = -1;
	offsets.closeButtonWidth = 0;
	offsets.resizeButtonTop = -1;
	offsets.resizeButtonHeight = 0;
	offsets.upperScrollHeight = 0;
	offsets.lowerScrollHeight = 0;

	loadBorder(file, flags, offsets);
}

void MacWindowBorder::loadBorder(Common::SeekableReadStream &file, uint32 flags, const BorderOffsets &offsets) {
	Image::BitmapDecoder bmpDecoder;
	bmpDecoder.loadStream(file);

	Graphics::ManagedSurface *surface = new Graphics::ManagedSurface();
	surface->copyFrom(*bmpDecoder.getSurface());
	surface->setPalette(bmpDecoder.getPalette().data(), 0,
	                    bmpDecoder.getPalette().size());

	if (surface->format.isCLUT8()) {
		const Graphics::Palette &palette = bmpDecoder.getPalette();
		uint i = palette.find(255, 0, 255);
		if (i < palette.size())
			surface->setTransparentColor(i);
	} else {
		if (!_window || _window->_wm->_pixelformat.isCLUT8())
			surface->convertToInPlace(Graphics::PixelFormat::createFormatRGBA32());
		else
			surface->convertToInPlace(_window->_wm->_pixelformat);
		surface->setTransparentColor(surface->format.RGBToColor(255, 0, 255));
	}

	setBorder(surface, flags, offsets);
}

void MacWindowBorder::setBorder(Graphics::ManagedSurface *surface, uint32 flags, int lo, int ro, int to, int bo) {
	BorderOffsets offsets;
	offsets.left = lo;
	offsets.right = ro;
	offsets.top = to;
	offsets.bottom = bo;
	offsets.titleTop = -1;
	offsets.titleBottom = -1;
	offsets.titlePos = 0;
	offsets.dark = false;
	offsets.closeButtonTop = -1;
	offsets.closeButtonLeft = -1;
	offsets.closeButtonWidth = 0;
	offsets.resizeButtonTop = -1;
	offsets.resizeButtonHeight = 0;
	offsets.upperScrollHeight = 0;
	offsets.lowerScrollHeight = 0;
	setBorder(surface, flags, offsets);
}

void MacWindowBorder::setBorder(Graphics::ManagedSurface *surface, uint32 flags, const BorderOffsets &offsets) {
	addBorder(surface, flags, offsets.titlePos);

	if ((flags & kWindowBorderActive) && offsets.left + offsets.right + offsets.top + offsets.bottom > -4) { // Checking against default -1
		setOffsets(offsets);
		if (_window)
			_window->resizeBorderSurface();
	}

	if (_window) {
		_window->setBorderDirty(true);
		_window->_wm->setFullRefresh(true);
	}
}

void MacWindowBorder::loadInternalBorder(uint32 flags) {
	if (_borderType < 0) {
		warning("trying to load non-existing internal border type");
		return;
	}
	const BorderOffsets &offsets = _wm->getBorderOffsets(_borderType);
	Common::SeekableReadStream *file = _wm->getBorderFile(_borderType, flags);
	if (file) {
		loadBorder(*file, flags, offsets);
		delete file;
	}
}

// The icon of ScummVM, 16 x 16 pixels, RGBA
static const uint32 windowIcon[16 * 16] = {
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000000, 0xce670039, 0xcc66006e, 0xcc670077, 0xcc670077, 0xcc670077,
	0xcc670077, 0xcc670077, 0xcc670077, 0xcc66006e, 0xce670039, 0x00000000, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0xcc650097, 0xcc6600ff, 0xcc6600ff, 0xac5b0aff, 0x6c451eff, 0x543d26ff,
	0x563d25ff, 0x73471bff, 0xb25d07ff, 0xcc6600ff, 0xcc6600ff, 0xcc670095, 0x00000000, 0x00000000,
	0x00000000, 0xce670039, 0xcc6600ff, 0xcc6600ff, 0x905111ff, 0x2d4a33ff, 0x119733ff, 0x06b732ff,
	0x06b632ff, 0x129332ff, 0x2b4d32ff, 0x794817ff, 0xcc6600ff, 0xcc6600ff, 0xcd640038, 0x00000000,
	0x00000000, 0xcc65006a, 0xcc6600ff, 0xc96501ff, 0x3b3630ff, 0x07b533ff, 0x00c832ff, 0x00c832ff,
	0x02c132ff, 0x00c832ff, 0x01c432ff, 0x2c4632ff, 0xa1560bff, 0xcc6600ff, 0xcc65006a, 0x00000000,
	0x00000000, 0xcd660070, 0xcc6600ff, 0xb35e08ff, 0x2e4233ff, 0x00c832ff, 0x00c832ff, 0x06b531ff,
	0x1f532bff, 0x14762cff, 0x0aa430ff, 0x343b2fff, 0xba5f04ff, 0xcc6600ff, 0xcd660070, 0x00000000,
	0x00000000, 0xcd660070, 0xcc6600ff, 0xbe6104ff, 0x323933ff, 0x02c432ff, 0x00c832ff, 0x00c832ff,
	0x06b632ff, 0x226633ff, 0x2b4030ff, 0x774615ff, 0xcc6600ff, 0xcc6600ff, 0xcd660070, 0x00000000,
	0x00000000, 0xcd660070, 0xcc6600ff, 0xcc6600ff, 0x593e23ff, 0x1c7131ff, 0x00c632ff, 0x00c832ff,
	0x00c832ff, 0x00c832ff, 0x158932ff, 0x603f1fff, 0xcc6600ff, 0xcc6600ff, 0xcd660070, 0x00000000,
	0x00000000, 0xcd660070, 0xcc6600ff, 0xcc6600ff, 0xb05c08ff, 0x333333ff, 0x1f6331ff, 0x07b432ff,
	0x00c832ff, 0x00c832ff, 0x00c832ff, 0x2c4832ff, 0xad5a08ff, 0xcc6600ff, 0xcd660070, 0x00000000,
	0x00000000, 0xcd660070, 0xcc6600ff, 0xc86501ff, 0x513e27ff, 0x198133ff, 0x2e4133ff, 0x2e3d32ff,
	0x0e9e32ff, 0x00c832ff, 0x00c832ff, 0x265a33ff, 0x894e13ff, 0xcc6600ff, 0xcd660070, 0x00000000,
	0x00000000, 0xcd660070, 0xcc6600ff, 0x854e16ff, 0x255c33ff, 0x00c832ff, 0x02c132ff, 0x119632ff,
	0x09af33ff, 0x00c832ff, 0x00c832ff, 0x2a4f33ff, 0x8c4f12ff, 0xcc6600ff, 0xcd660070, 0x00000000,
	0x00000000, 0xcc65006a, 0xcc6600ff, 0x925212ff, 0x313733ff, 0x0f9c33ff, 0x00c832ff, 0x00c832ff,
	0x00c832ff, 0x00c732ff, 0x128f32ff, 0x373631ff, 0xbc5f03ff, 0xcc6600ff, 0xcc65006a, 0x00000000,
	0x00000000, 0xce670039, 0xcc6600ff, 0xcc6600ff, 0x764717ff, 0x333431ff, 0x265230ff, 0x1e6931ff,
	0x1f6931ff, 0x274e30ff, 0x37342fff, 0x834a11ff, 0xcc6600ff, 0xcc6600ff, 0xcc660037, 0x00000000,
	0x00000000, 0x00000000, 0xcc670095, 0xcc6600ff, 0xcc6600ff, 0xb15c06ff, 0x7b4917ff, 0x67421dff,
	0x69431dff, 0x824b14ff, 0xb95e04ff, 0xcc6600ff, 0xcc6600ff, 0xcb660094, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000000, 0xcd640038, 0xcc66006e, 0xcc670077, 0xcc670077, 0xcc670077,
	0xcc670077, 0xcc670077, 0xcc670077, 0xcc66006e, 0xcc660037, 0x00000000, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};

// The colors are those of a new installation
void MacWindowBorder::drawWindowsBorder(ManagedSurface &g, uint32 flags) {
	const uint32 black = _wm->_colorBlack, white = _wm->_colorWhite;
	const uint32 face = _wm->findBestColor(0xc0, 0xc0, 0xc0), shadow = _wm->findBestColor(0x80, 0x80, 0x80);
	const uint32 light = _wm->findBestColor(0xdf, 0xdf, 0xdf), blue = _wm->findBestColor(0, 0, 0x80);

	// Nothing to frame, for example when the movie of a window was not found
	const bool isMinimized = _window && _window->isMinimized();
	if (!isMinimized && (g.w <= _borderOffsets.left + _borderOffsets.right || g.h <= _borderOffsets.top + _borderOffsets.bottom))
		return;

	// Light comes from the upper left
	auto drawEdge = [&](const Common::Rect &r, uint32 upper, uint32 lower) {
		g.hLine(r.left, r.top, r.right - 1, upper);
		g.vLine(r.left, r.top, r.bottom - 1, upper);
		g.hLine(r.left, r.bottom - 1, r.right - 1, lower);
		g.vLine(r.right - 1, r.top, r.bottom - 1, lower);
	};

	Common::Rect r(g.w, g.h);
	if (_borderType == kWindowBorderWindowsLine) {
		g.frameRect(r, black);
		return;
	}

	if (_borderType == kWindowBorderWindowsLineShadow) {
		const int size = 3;
		g.fillRect(Common::Rect(size, g.h - size, g.w, g.h), black);
		g.fillRect(Common::Rect(g.w - size, size, g.w, g.h), black);
		g.frameRect(Common::Rect(g.w - size, g.h - size), black);
		return;
	}

	if (_borderType == kWindowBorderWindowsPalette) {
		drawWindowsPalette(g, flags & kWindowBorderActive);
		return;
	}

	if (_borderType == kWindowBorderWindowsPaletteDirector4) {
		drawWindowsPaletteDirector4(g, flags & kWindowBorderActive);
		return;
	}

	drawEdge(r, light, black);
	r.grow(-1);
	drawEdge(r, white, shadow);

	const int frame = isMinimized ? 3 : _borderOffsets.left;
	for (int i = 2; i < frame; i++) {
		r.grow(-1);
		g.frameRect(r, face);
	}

	if (_borderOffsets.titleTop < 0)
		return;

	r.grow(-1);
	const bool active = flags & kWindowBorderActive;
	const bool isPalette = _borderType == kWindowBorderWindowsPaletteDirector5;
	const Common::Rect caption(r.left, r.top, r.right, isMinimized ? r.bottom : _borderOffsets.top - (isPalette ? 0 : 1));
	g.fillRect(caption, active ? blue : shadow);
	if (!isMinimized && !isPalette)
		g.hLine(r.left, caption.bottom, r.right - 1, face);

	const int backR = active ? 0 : 0x80, backG = backR, backB = 0x80;

	// Without the close button the icon and the other buttons are missing too
	const bool hasSystemMenu = _borderOffsets.closeButtonWidth;
	const bool hasIcon = hasSystemMenu && _borderType != kWindowBorderWindowsFixedNoIcon && !isPalette;
	const int titleLeft = caption.left + (hasIcon ? 20 : 2);

	for (int i = 0; hasIcon && i < ARRAYSIZE(windowIcon); i++) {
		const uint32 color = windowIcon[i];
		const int alpha = color & 0xff;
		const int x = caption.left + 2 + i % 16;
		if (!alpha || x >= caption.right)
			continue;

		auto mix = [alpha](int c, int back) { return (c * alpha + back * (255 - alpha)) / 255; };
		g.setPixel(x, caption.top + 1 + i / 16,
			_wm->findBestColor(mix(color >> 24, backR), mix((color >> 16) & 0xff, backG), mix((color >> 8) & 0xff, backB)));
	}

	// The symbol of a pressed button moves with its new edges
	const WindowClick pressed = _window ? _window->getPressedBox() : kBorderNone;
	auto drawButton = [&](Common::Rect &button, WindowClick part) {
		g.fillRect(button, face);
		Common::Rect inner(button);
		inner.grow(-1);

		if (part == pressed) {
			drawEdge(button, black, white);
			drawEdge(inner, shadow, light);
			button.translate(1, 1);
		} else {
			drawEdge(button, white, black);
			drawEdge(inner, light, shadow);
		}
	};

	int right = caption.right - 2;
	if (hasSystemMenu) {
		Common::Rect button(right - _borderOffsets.closeButtonWidth, caption.top + 2, right, caption.bottom - 2);
		right = button.left - 2;
		drawButton(button, kBorderCloseButton);

		for (int i = 0; isPalette && i < 5; i++) {
			g.setPixel(button.left + 2 + i, button.top + 3 + i, black);
			g.setPixel(button.left + 6 - i, button.top + 3 + i, black);
		}

		for (int i = 0; !isPalette && i < 7; i++) {
			g.hLine(button.left + 4 + i, button.top + 3 + i, button.left + 5 + i, black);
			g.hLine(button.left + 10 - i, button.top + 3 + i, button.left + 11 - i, black);
		}
	}

	// Both buttons are there if the window has one of them, the other one is disabled
	if (hasSystemMenu && _window && (_window->isZoomable() || _window->isMinimizable())) {
		const Common::Rect place(right - _borderOffsets.closeButtonWidth, caption.top + 2, right, caption.bottom - 2);
		Common::Rect button(place);
		drawButton(button, _window->isZoomable() ? kBorderMaximizeButton : kBorderBorder);

		auto drawPane = [&](int x, int y, int w, int h, uint32 color) {
			const Common::Rect pane(Common::Point(button.left + x, button.top + y), w, h);
			if (color == black)
				g.fillRect(pane, face);
			g.frameRect(pane, color);
			g.hLine(pane.left, pane.top + 1, pane.right - 1, color);
		};

		auto drawRestore = [&]() {
			drawPane(5, 2, 6, 6, black);
			drawPane(3, 5, 6, 6, black);
		};

		if (!_window->isZoomable()) {
			drawPane(4, 3, 9, 9, white);
			drawPane(3, 2, 9, 9, shadow);
		} else if (_window->isZoomed() && !isMinimized) {
			drawRestore();
		} else {
			drawPane(3, 2, 9, 9, black);
		}

		button = place;
		button.translate(-_borderOffsets.closeButtonWidth, 0);
		right = button.left - 2;
		drawButton(button, kBorderCollapseButton);

		const Common::Rect bar(Common::Point(button.left + 4, button.top + 9), 6, 2);
		if (isMinimized) {
			drawRestore();
		} else if (_window->isMinimizable()) {
			g.fillRect(bar, black);
		} else {
			Common::Rect barLight(bar);
			barLight.translate(1, 1);
			g.fillRect(barLight, white);
			g.fillRect(bar, shadow);
		}
	}

	const int fontId = _wm->_fontMan->registerWindowsFont("MS Sans Serif");
	if (fontId == -1)
		return;

	const Font *font = _wm->_fontMan->getFont(MacFont(fontId, 11, isPalette ? kMacFontRegular : kMacFontBold));
	if (font && right > titleLeft)
		font->drawString(&g, _title, titleLeft, _borderOffsets.titleTop - _borderOffsets.left + frame, right - titleLeft,
			active ? white : face, kTextAlignLeft, 0, !isPalette);
}

// Director draws it over the frame of Windows, half as high as other captions
void MacWindowBorder::drawWindowsPaletteDirector4(ManagedSurface &g, bool isActive) {
	const uint32 black = _wm->_colorBlack, white = _wm->_colorWhite;
	const uint32 face = _wm->findBestColor(0xc0, 0xc0, 0xc0), shadow = _wm->findBestColor(0x80, 0x80, 0x80);
	const Common::Rect button(1, 1, 13, _borderOffsets.top - 1);
	const Common::Rect caption(button.right + 2, 1, MAX<int>(button.right + 2, g.w - 1), button.bottom);

	g.frameRect(Common::Rect(g.w, g.h), black);
	g.hLine(0, button.bottom, g.w - 1, black);
	g.fillRect(caption, isActive ? _wm->findBestColor(0, 0, 0x80) : shadow);

	const bool isPressed = _window && _window->getPressedBox() == kBorderCloseButton;
	g.fillRect(button, face);
	g.hLine(button.left, button.top, button.right - 1, isPressed ? shadow : white);
	g.vLine(button.left, button.top, button.bottom - (isPressed ? 1 : 2), isPressed ? shadow : white);
	if (!isPressed)
		g.hLine(button.left + 1, button.bottom - 1, button.right - 1, shadow);

	g.fillRect(Common::Rect(button.right, button.top, caption.left, button.bottom), black);
	Common::Rect dash(Common::Point(4 + isPressed, 6 + isPressed), 7, 3);
	dash.translate(1, 1);
	g.fillRect(dash, shadow);
	dash.translate(-1, -1);
	g.fillRect(dash, white);
	g.frameRect(dash, black);

	const int fontId = _wm->_fontMan->registerWindowsFont("MS Sans Serif");
	const Font *font = fontId == -1 ? nullptr : _wm->_fontMan->getFont(MacFont(fontId, 11));
	if (font && !caption.isEmpty()) {
		// Both ends of a long title are cut off
		ManagedSurface bar(g, caption);
		font->drawString(&bar, _title, (caption.width() - font->getStringWidth(_title)) >> 1, _borderOffsets.titleTop - 1, g.w * 4, isActive ? white : face);
	}
}

void MacWindowBorder::drawWindowsPalette(ManagedSurface &g, bool isActive) {
	const uint32 black = _wm->_colorBlack, white = _wm->_colorWhite;
	const uint32 face = _wm->findBestColor(0xc0, 0xc0, 0xc0), shadow = _wm->findBestColor(0x80, 0x80, 0x80);
	const uint32 light = _wm->findBestColor(0xdf, 0xdf, 0xdf), blue = _wm->findBestColor(0, 0, 0x80);
	const int height = 9;

	Common::Rect r(g.w, g.h);
	g.frameRect(r, light);
	g.hLine(0, g.h - 1, g.w - 1, shadow);
	g.vLine(g.w - 1, 0, g.h - 1, shadow);
	for (int i = 1; i < _borderOffsets.left; i++) {
		r.grow(-1);
		g.frameRect(r, face);
	}

	g.hLine(1, height + 2, g.w - 2, face);
	g.hLine(0, height + 3, g.w - 2, face);
	g.fillRect(Common::Rect(2, 2, g.w - 2, height + 2), isActive ? blue : shadow);

	const int fontId = _wm->_fontMan->registerWindowsFont("Small Fonts");
	const Font *font = fontId == -1 ? nullptr : _wm->_fontMan->getFont(MacFont(fontId, height));
	if (font) {
		// The button hides the start of a long title
		const int x = (g.w - font->getStringWidth(_title)) / 2;
		font->drawString(&g, _title, x, _borderOffsets.titleTop, g.w - 2 - x, isActive ? white : face);
	}

	g.fillRect(Common::Rect(3, 3, height + 1, height + 1), face);
	const int offset = _window && _window->getPressedBox() == kBorderCloseButton;
	g.hLine(4 + offset, 6 + offset, 8 + offset, black);
	g.vLine(height + 2, 3, height + 1, black);
}

// Returns the place of the title without the pattern of the bar
Common::Rect MacWindowBorder::drawPaletteTitle(ManagedSurface &g, uint32 color) {
	const bool isOS9 = isMacOS9Border(), isOld = _borderType == kWindowBorderMacPaletteDirector5;
	const Font *font = _wm->_fontMan->getFont(MacFont(kMacFontGeneva, isOS9 ? 10 : 9, isOS9 ? kMacFontBold : kMacFontRegular));
	const int baseline = isOS9 ? 12 : isOld ? 10 : 11;
	const int left = isOld ? 27 : 24, right = g.w - (isOS9 ? 28 : isOld ? 30 : 12);

	Common::String title(_title);
	int condense = 0;
	int width = isOS9 ? shortenTitle(font, title, right - left, condense, "\xc9") : font->getStringWidth(title);
	if (title.empty())
		return Common::Rect();

	int x = (g.w - (isOS9 ? 0 : 1) - width) / 2;
	if (isOld) {
		// Everything fits to the dots
		x = MAX(left, (x - 1) | 1);
		width = (MIN(width, right - left) - 1) | 1;
	} else if (x < left)
		x = MAX(left, (left + right - width) / 2);

	width = MAX(MIN(width, right - x), 0);

	ManagedSurface bar(g, Common::Rect(0, 0, x + width, _borderOffsets.top));
	drawCondensed(font, &bar, title, x, baseline - font->getFontAscent(), condense, color);
	return Common::Rect(x, 0, x + width, 1);
}

// It never has a title
void MacWindowBorder::drawMacPaletteDirector4(ManagedSurface &g, bool isActive) {
	const uint32 black = _wm->_colorBlack;
	const int line = _borderOffsets.top - 1;
	const Common::Rect frame(g.w - 1, g.h - 1);

	g.frameRect(frame, black);
	g.hLine(0, g.h - 1, g.w - 1, black);
	g.vLine(g.w - 1, 0, g.h - 1, black);
	g.fillRect(Common::Rect(1, 1, frame.right - 1, line), _wm->_colorWhite);
	g.hLine(0, line, g.w - 1, black);
	if (!isActive)
		return;

	for (int y = 2; y < line; y += 2) {
		for (int x = 2; x <= g.w - 4; x += 2)
			g.setPixel(x, y, black);
	}

	Common::Rect box(Common::Point(4, 2), _borderOffsets.closeButtonWidth, _borderOffsets.closeButtonWidth);
	box.grow(1);
	g.fillRect(box, _wm->_colorWhite);
	box.grow(-1);
	g.frameRect(box, black);
}

void MacWindowBorder::drawMacPalette(ManagedSurface &g, bool isActive) {
	// The palettes of Director 5 always look active
	const bool isOld = _borderType == kWindowBorderMacPaletteDirector5;
	isActive |= isOld;
	const uint32 black = _wm->_colorBlack, dark = _wm->findBestColor(0x33, 0x33, 0x66), line = _wm->findBestColor(0x55, 0x55, 0x55);
	const uint32 light = _wm->findBestColor(0xcc, 0xcc, 0xff), shadow = _wm->findBestColor(0xa3, 0xa3, 0xd7);
	const Common::Rect frame(g.w - 1, g.h - 1);
	const Common::Rect bar(1, 1, frame.right - 1, _borderOffsets.top - 1);

	g.hLine(1, g.h - 1, g.w - 1, black);
	g.vLine(g.w - 1, 1, g.h - 1, black);
	g.frameRect(frame, isActive ? black : line);
	g.hLine(0, bar.bottom, frame.right - 1, isActive ? black : line);
	g.fillRect(bar, isActive ? _wm->findBestColor(0xee, 0xee, 0xee) : _wm->_colorWhite);

	if (!isActive) {
		drawPaletteTitle(g, _wm->findBestColor(0x88, 0x88, 0x88));
		return;
	}

	g.hLine(bar.left, bar.top, bar.right - 1, light);
	g.vLine(bar.left, bar.top, bar.bottom - 1, light);
	g.hLine(bar.left, bar.bottom - 1, bar.right - 1, shadow);
	g.vLine(bar.right - 1, bar.top, bar.bottom - 1, shadow);
	const Common::Rect title = drawPaletteTitle(g, black);

	Common::Rect box(Common::Point(4, 3), _borderOffsets.closeButtonWidth, _borderOffsets.closeButtonWidth);
	if (isOld) {
		box.translate(4, 0);

		const uint32 dot = _wm->findBestColor(0x77, 0x77, 0x77);
		for (int x = 3; x <= g.w - 4; x += 2) {
			if ((x > 5 && x < 17) || (title.right && x > title.left - 6 && x < title.right + 5))
				continue;
			for (int y = 3; y <= 9; y += 2)
				g.setPixel(x, y, dot);
		}
	} else {
		const uint32 dot = _wm->findBestColor(0x33, 0x33, 0x33);
		for (int x = 16; x <= g.w - 7; x += 3) {
			if (!title.isEmpty() && x >= title.left - 4 && x < title.right + 3)
				continue;
			for (int y = 4; y <= 10; y += 3)
				g.setPixel(x, y, dot);
		}
	}

	g.frameRect(box, light);
	g.hLine(box.left, box.top, box.right - 1, dark);
	g.vLine(box.left, box.top, box.bottom - 1, dark);
	box.grow(-1);
	g.fillRect(box, isOld ? _wm->findBestColor(0xaa, 0xaa, 0xaa) : _wm->findBestColor(0xbb, 0xbb, 0xbb));
	g.frameRect(box, dark);
	g.hLine(box.left, box.top, box.right - 1, light);
	g.vLine(box.left, box.top, box.bottom - 1, light);
}

void MacWindowBorder::drawMacOS9Palette(ManagedSurface &g, bool isActive) {
	auto grey = [&](byte value) { return _wm->findBestColor(value, value, value); };
	const uint32 line = isActive ? _wm->_colorBlack : grey(0x55), face = grey(isActive ? 0xcc : 0xdd);
	const uint32 white = _wm->_colorWhite, shadow = grey(0x99);
	const Common::Rect frame(g.w - 1, g.h - 1);
	const Common::Rect inner(_borderOffsets.left - 1, _borderOffsets.top - 1, g.w - _borderOffsets.right + 1, g.h - _borderOffsets.bottom + 1);

	g.hLine(2, g.h - 1, g.w - 1, line);
	g.vLine(g.w - 1, 2, g.h - 1, line);
	g.frameRect(frame, line);
	g.fillRect(Common::Rect(1, 1, frame.right - 1, inner.top), face);
	for (int i = 1; i < inner.left; i++)
		g.frameRect(Common::Rect(i, i, frame.right - i, frame.bottom - i), face);

	if (isActive) {
		g.hLine(1, 1, frame.right - 3, white);
		g.vLine(1, 1, frame.bottom - 3, white);
		g.hLine(2, frame.bottom - 2, frame.right - 2, shadow);
		g.vLine(frame.right - 2, 2, frame.bottom - 2, shadow);
		g.hLine(2, inner.top - 1, inner.right - 1, shadow);
		g.vLine(2, inner.top - 1, inner.bottom - 1, shadow);
		g.hLine(3, inner.bottom, inner.right, white);
		g.vLine(inner.right, inner.top, inner.bottom, white);
	}

	g.frameRect(inner, line);

	const Common::Rect title = drawPaletteTitle(g, isActive ? line : grey(0x77));
	if (!isActive)
		return;

	// The right half of the pattern begins at the right
	const int patternLeft = 14, patternRight = g.w - 18;
	for (int x = patternLeft; x <= patternRight; x++) {
		if (!title.isEmpty() && x >= title.left - 2 && x < title.right + 3)
			continue;

		const int step = (x < g.w / 2 ? x - patternLeft : x - patternRight + 1 + g.w * 3) % 3;
		for (int y = 4; y <= 10; y += 3) {
			if (step == 0)
				g.setPixel(x, y, white);
			else if (step == 1)
				g.setPixel(x, y + 1, grey(0x77));
		}
	}

	const int size = 10;
	static const char *const closeBox[size] = {
		"888888888c",
		"822222222f",
		"82fccccc2f",
		"82c99ac82f",
		"82c9acd82f",
		"82cacde82f",
		"82ccdef82f",
		"82c888882f",
		"822222222f",
		"cfffffffff"
	};

	const int collapseX = g.w - 13;
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			auto shade = [&](char c) { return grey((c <= '9' ? c - '0' : c - 'a' + 10) * 0x11); };
			g.setPixel(2 + x, 3 + y, shade(closeBox[y][x]));
			g.setPixel(collapseX + x, 3 + y, shade(closeBox[y == 3 || y == 5 ? 1 : y][x]));
		}
	}
}

bool MacWindowBorder::isMacOS9Border() const {
	return _useInternalBorder && _wm->isMacOS9Border(_borderType);
}

void MacWindowBorder::drawPressedBox(ManagedSurface *g, const Common::Point &pos, int box) const {
	const bool isPalette = isMacPalette();
	const int size = isPalette && isMacOS9Border() ? 8 : isPalette ? _borderOffsets.closeButtonWidth : 11;
	const int last = size - 1, middle = size / 2;
	const Common::Point start = isPalette && isMacOS9Border() ? pos + Common::Point(1, 1) : pos;

	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			const bool isFrame = x == 0 || y == 0 || x == last || y == last;
			const int dx = ABS(x - middle), dy = ABS(y - middle);
			uint32 color;

			if (isPalette && isMacOS9Border()) {
				const bool isCollapse = box == kBorderCollapseButton && (y == 2 || y == 4);
				byte grey = 0x44 + 0x11 * MAX(x + y - 3, 0);
				if (x == last - 1 || y == last - 1)
					grey = 0x99;
				if (isFrame || isCollapse)
					grey = 0x22;

				color = _wm->findBestColor(grey, grey, grey);
			} else if (isMacOS9Border()) {
				// The same symbols as before on a darker gradient
				const bool isZoom = box == kBorderMaximizeButton && ((x == 6 && y <= 6) || (y == 6 && x <= 6));
				const bool isCollapse = box == kBorderCollapseButton && (y == 4 || y == 6);
				int step = (x + y) / 2 - 1;
				if (x == last - 1 || y == last - 1)
					step = MIN(step, 5);

				const byte grey = isFrame || isZoom || isCollapse ? 0x22 : 0x44 + 0x11 * step;
				color = _wm->findBestColor(grey, grey, grey);
			} else if (_borderType == kWindowBorderMacPaletteDirector4) {
				color = isFrame ? _wm->_colorWhite : _wm->_colorBlack;
			} else if (_borderType == kWindowBorderMacPaletteDirector5) {
				color = isFrame || dx == dy ? _wm->_colorBlack : _wm->findBestColor(0x7a, 0x7a, 0xae);
			} else if (isPalette) {
				color = isFrame || (dx == dy && dx > 0 && dx < 3) ? _wm->_colorBlack : _wm->findBestColor(0xcc, 0xcc, 0xff);
			} else {
				// A star with a gap in the middle
				const bool isStar = MAX(dx, dy) >= 2 && (dx == 0 || dy == 0 || (dx == dy && dx < 4));
				color = isFrame || isStar ? _wm->_colorBlack : _wm->findBestColor(0x92, 0x92, 0xb6);
			}

			if (start.x + x < g->w && start.y + y < g->h)
				g->setPixel(start.x + x, start.y + y, color);
		}
	}
}

void MacWindowBorder::blitBorderInto(ManagedSurface &destination, uint32 flags, bool maskOnly, uint32 maskColor) {
	if (flags >= kWindowBorderMaxFlag) {
		warning("Accessing non-existed border type");
		return;
	}

	if (isWindowsBorder()) {
		assert(!maskOnly);
		drawWindowsBorder(destination, flags);
		return;
	}

	if (isMacPalette()) {
		assert(!maskOnly);
		if (destination.w < getMinWidth(flags) || destination.h <= getMinHeight(flags))
			return;

		if (_borderType == kWindowBorderMacPaletteDirector4)
			drawMacPaletteDirector4(destination, flags & kWindowBorderActive);
		else if (isMacOS9Border())
			drawMacOS9Palette(destination, flags & kWindowBorderActive);
		else
			drawMacPalette(destination, flags & kWindowBorderActive);

		return;
	}

	// In Mac OS 9 the lines without a title are always black
	if (_useInternalBorder && (_borderType == 2 || _borderType == 3) && (_wm->_mode & kWMModeMacOS9) && hasBorder(flags | kWindowBorderActive))
		flags |= kWindowBorderActive;

	NinePatchBitmap *src = _border[flags];

	if (!src) {
		warning("Attempt to blit uninitialized border");
		return;
	}

	if (destination.w == 0 || destination.h == 0) {
		warning("Attempt to draw %d x %d window", destination.w, destination.h);
		return;
	}

	// The window may have got another size since then
	if (flags & kWindowBorderTitle)
		setTitle(_title, destination.w);

	src->blit(destination, 0, 0, destination.w, destination.h, _wm, maskOnly, maskColor);

	const int kThickMargin = 3, kThickWidth = 8;
	if (_useInternalBorder && !maskOnly && !isMacOS9Border() && _borderOffsets.left == kThickWidth &&
			destination.w >= _borderOffsets.left + _borderOffsets.right && destination.h >= _borderOffsets.top + _borderOffsets.bottom) {
		Common::Rect margin(_borderOffsets.left, _borderOffsets.top, destination.w - _borderOffsets.right, destination.h - _borderOffsets.bottom);
		for (int i = 0; i < kThickMargin; i++) {
			margin.grow(1);
			destination.frameRect(margin, _wm->_colorWhite);
		}
	}

	if (flags & kWindowBorderTitle && !maskOnly)
		drawTitle(&destination, src->getTitleOffset(), _border[flags]->getMinWidth(), flags & kWindowBorderActive);

	if (flags & kWindowBorderScrollbar && !maskOnly)
		drawScrollBar(&destination);
}

} // End of namespace Graphics
