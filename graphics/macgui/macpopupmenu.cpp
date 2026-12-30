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

#include "common/events.h"
#include "common/system.h"

#include "graphics/macgui/macfontmanager.h"
#include "graphics/macgui/macpopupmenu.h"
#include "graphics/macgui/macwindowmanager.h"

namespace Graphics {

enum {
	kPopUpMenuBar = 20,
	kPopUpTop = 2,			// The free space at the edges of the screen
	kPopUpBottom = 5,
	kPopUpSide = 4,
	kPopUpLine = 16,		// It moves by whole lines
	kBlinks = 3,
	kBlinkDelay = 15
};

MacPopUp::MacPopUp(MacWindowManager *wm, const Common::String &items) : MacMenu(-1, wm->getScreenBounds(), wm) {
	setGrayItems(true);
	addMenuItem(nullptr, "");
	addSubMenu(nullptr, 0);
	appendItems(items);
}

void MacPopUp::appendItems(const Common::String &items) {
	appendMarkedItems(getMenu(), items);
}

void MacPopUp::setStyle(const MacFont &font, uint32 textColor, uint32 backColor) {
	setLook(false, false);
	_hasStyle = true;
	_itemFont = font;
	_textColor = textColor;
	_backColor = backColor;
}

MacMenuItem *MacPopUp::getItem(int item) const {
	const ItemArray &items = getMenu()->items;
	return item > 0 && item <= (int)items.size() ? items[item - 1] : nullptr;
}

// The items stay at their place if the menu is moved. Then there is free space above them or a part of them is hidden
bool MacPopUp::place(int x, int y, int item) {
	if (_composeSurface->w != _background.w || _composeSurface->h != _background.h)
		resize(_background.w, _background.h);
	MacMenuSubMenu *menu = getMenu();
	sizeSubMenu(menu);
	menu->highlight = -1;

	const int width = menu->bbox.width() - 2, height = getItemsHeight(menu, menu->items.size());
	if (!height)
		return false;

	const int first = y - getItemsHeight(menu, MAX(item - 1, 0));
	int top = first, bottom = first + height;
	if (_staysOpen) {
		x = CLIP(x, 1, MAX(1, _background.w - width - 2));
		top = MAX(top, 1);
		bottom = MIN<int>(bottom, _background.h);
		if (bottom - top < MIN<int>(height, 2 * kPopUpLine))
			return false;
	} else {
		const int menuBar = _wm->isMenuActive() && !(_wm->_mode & kWMModeFullscreen) ? kPopUpMenuBar : 0;
		const int minTop = kPopUpTop + menuBar, maxBottom = _background.h - kPopUpBottom;
		if (height <= maxBottom - minTop) {
			while (top < minTop)
				top += kPopUpLine;
			bottom = top + height;
			while (bottom > maxBottom)
				bottom -= kPopUpLine;
			top = bottom - height;
		} else {
			while (top - kPopUpLine >= minTop)
				top -= kPopUpLine;
			while (top < minTop)
				top += kPopUpLine;
			bottom = top + (maxBottom - top) / kPopUpLine * kPopUpLine;
		}

		x = MAX<int>(MIN<int>(x, _background.w - kPopUpSide - width), kPopUpSide);
	}

	menu->scroll = top - first;
	menu->bbox = Common::Rect(width + 2, bottom - top + 2);
	moveMenu(menu, x, top);
	_menustack.push_back(menu);
	return true;
}

bool MacPopUp::contains(const Common::Point &pos) const {
	for (const MacMenuSubMenu *menu : _menustack)
		if (getContent(menu).contains(pos))
			return true;
	return false;
}

int MacPopUp::run(int x, int y, int item) {
	_selection.clear();

	_wm->draw();	// Without the menu bar's open menu
	_background.copyFrom(*_wm->_screen);

	if (!place(x, y, item))
		return 0;

	_wm->pushCursor(kMacCursorArrow, nullptr);
	selectItem(g_system->getEventManager()->getMousePos());
	drawPopUp();

	bool isCanceled = false;
	for (bool isOpen = true; isOpen;) {
		Common::Event event;
		while (isOpen && g_system->getEventManager()->pollEvent(event)) {
			switch (event.type) {
			case Common::EVENT_QUIT:
			case Common::EVENT_RETURN_TO_LAUNCHER:
				isCanceled = true;
				isOpen = false;
				break;

			case Common::EVENT_KEYDOWN:
				if (_staysOpen && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					isCanceled = true;
					isOpen = false;
				}
				break;

			case Common::EVENT_LBUTTONDOWN:
				if (!contains(event.mouse))
					isOpen = false;
				// fall through
			case Common::EVENT_MOUSEMOVE:
				if (selectItem(event.mouse))
					drawPopUp();
				break;

			case Common::EVENT_LBUTTONUP:
				if (selectItem(event.mouse))
					drawPopUp();
				isOpen = _staysOpen && (_menustack.back()->highlight == -1 || _menustack.back()->items[_menustack.back()->highlight]->submenu);
				break;

			default:
				break;
			}
		}

		if (isOpen && (openSubMenu() || scrollMenu()))
			drawPopUp();

		g_system->updateScreen();
		g_system->delayMillis(10);
	}

	const int result = _menustack.back()->highlight;
	if (!isCanceled && result != -1 && !_menustack.back()->items[result]->submenu) {
		for (const MacMenuSubMenu *menu : _menustack)
			_selection.push_back(menu->highlight + 1);

		for (int i = 0; i < 2 * kBlinks; i++) {
			_menustack.back()->highlight = i & 1 ? result : -1;
			drawPopUp();
			g_system->updateScreen();
			g_system->delayMillis(kBlinkDelay);
		}
	}

	closeSubMenus();
	_wm->_screen->blitFrom(_background);
	g_system->copyRectToScreen(_background.getPixels(), _background.pitch, 0, 0, _background.w, _background.h);
	_wm->popCursor();
	return _selection.empty() ? 0 : _selection[0];
}

void MacPopUp::drawPopUp() {
	ManagedSurface *screen = _wm->_screen;
	screen->blitFrom(_background);	// Submenus may have been closed
	for (const MacMenuSubMenu *menu : _menustack)
		drawMenu(screen, menu, true);
	g_system->copyRectToScreen(screen->getPixels(), screen->pitch, 0, 0, screen->w, screen->h);
}

} // End of namespace Graphics
