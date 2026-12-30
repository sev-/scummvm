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
#include "common/stack.h"
#include "common/keyboard.h"
#include "common/macresman.h"
#include "common/formats/winexe_pe.h"
#include "common/unicode-bidi.h"

#include "graphics/primitives.h"
#include "graphics/font.h"
#include "graphics/fonts/ttf.h"
#include "graphics/macgui/macfontmanager.h"
#include "graphics/macgui/macwindowmanager.h"
#include "graphics/macgui/macwindow.h"
#include "graphics/macgui/macmenu.h"

namespace Graphics {

enum {
	kMenuHeight = 20,
	kMenuLeftMargin = 7,
	kMenuMacOS9LeftMargin = 6,
	kMenuSpacing = 13,
	kMenuNarrowSpacing = 9,
	kMenuSystemWidth = 77,			// Help and the application at the right side of the bar, and its margins
	kMenuMacOS9SystemWidth = 57,	// Without Help
	kMenuDropdownItemHeight = 16,
	kMenuMacOS9LineHeight = 6,
	kMenuStyleLineHeight = 9,		// With a font of its own
	kMenuMarkMargin = 2,
	kMenuCheckMark = 18,
	kMenuWin95LeftDropdownPadding = 34,
	kMenuWin95RightDropdownPadding = 57,
	kMenuWin95DropdownItemHeight = 20
};

// The places of menus on the screen
enum {
	kMenuScreenMargin = 16,
	kMenuEdgeMargin = 8,
	kMenuTopMargin = 7,
	kMenuBottomMargin = 12,
	kMenuOverlap = 4,
	kMenuScrollHeight = 16,
	kMenuMaxLevels = 5
};

enum {
	kMenuSubMenuDelay = 100,		// Milliseconds
	kMenuSlowScroll = 1000 / 6,		// Milliseconds for a line
	kMenuFastScroll = 1000 / 30
};

enum {
	kMenuHighLevel = -1
};

enum {
	kGrayed = 1,
	kInactive = 2,
	kPopUp = 16,
	kMenuBarBreak = 32,
	kMenuBreak = 64,
	kEndMenu = 128
};

struct MacMenuSubMenu;

MacMenuSubMenu::~MacMenuSubMenu() {
	for (uint i = 0; i < items.size(); i++)
		delete items[i];
}

void MacMenuSubMenu::enableAllItems() {
	for (uint i = 0; i < items.size(); ++i) {
		items[i]->enabled = true;
		if (items[i]->submenu) {
			items[i]->submenu->enableAllItems();
		}
	}
}

MacMenu::MacMenu(int id, const Common::Rect &bounds, MacWindowManager *wm)
		: BaseMacWindow(id, false, wm) {
	_loadedFont = NULL;
	setFont(kMacFontSystem, 12);

	_align = kTextAlignLeft;

	_type = MacWindowConstants::kWindowMenu;

	_composeSurface->create(bounds.width(), bounds.height(), _wm->_pixelformat);

	_bbox.left = 0;
	_bbox.top = 0;
	_bbox.right = _composeSurface->w;
	_bbox.bottom = kMenuHeight;

	_dimensionsDirty = true;
	_overlayDirty = false;

	setLook((_wm->_mode & kWMModeWin95) && !(_wm->_mode & kWMModeForceMacFontsInWin95), _wm->_mode & kWMModeMacOS9);

	if (_wm->_mode & kWMModeAutohideMenu)
		_isVisible = false;
	else
		_isVisible = true;

	_activeItem = -1;
	_lastActiveItem = -1;
	_lastActiveSubItem = -1;

	_ccallback = NULL;
	_unicodeccallback = NULL;
	_cdata = NULL;
}

MacMenu::~MacMenu() {
	for (uint i = 0; i < _items.size(); i++)
		delete _items[i];

	delete _loadedFont;
}

Common::StringArray *MacMenu::readMenuFromResource(Common::SeekableReadStream *res) {
	res->skip(10);
	int enableFlags = res->readUint32BE();
	Common::String menuName = res->readPascalString();
	Common::String menuItem = res->readPascalString();
	int menuItemNumber = 1;
	Common::String menu;
	byte itemData[4];

	while (!menuItem.empty()) {
		if (!menu.empty()) {
			menu += ';';
		}
		if ((enableFlags & (1 << menuItemNumber)) == 0) {
			menu += '(';
		}

		// Only texts for appendMarkedItems() have marks, "About ^3..." has no icon
		for (uint i = 0; i < menuItem.size(); i++) {
			if (strchr(";\r(/!^<", menuItem[i]))
				menu += kMenuLiteral;
			menu += menuItem[i];
		}

		res->read(itemData, 4);
		static const char styles[] = {'B', 'I', 'U', 'O', 'S', 'C', 'E', 0};
		for (int i = 0; styles[i] != 0; i++) {
			if ((itemData[3] & (1 << i)) != 0) {
				menu += '<';
				menu += styles[i];
			}
		}
		if (itemData[1] != 0) {
			menu += '/';
			menu += (char)itemData[1];
		}
		menuItem = res->readPascalString();
		menuItemNumber++;
	}

	Common::StringArray *result = new Common::StringArray;
	result->push_back(menuName);
	result->push_back(menu);

	debug(4, "menuName: %s", menuName.c_str());
	debug(4, "menu: %s", menu.c_str());

	return result;
}

static Common::U32String readUnicodeString(Common::SeekableReadStream *stream) {
	Common::U32String strData;
	uint16 wchar;
	while ((wchar = stream->readUint16LE()) != '\0') {
		strData += wchar;
	}
	return strData;
}

void MacMenu::setLook(bool isWin95, bool isMacOS9) {
	_isWin95Look = isWin95;
	_isMacOS9Look = isMacOS9 && !isWin95;
	_menuDropdownItemHeight = isWin95 ? kMenuWin95DropdownItemHeight : kMenuDropdownItemHeight;
	_textLeft = isWin95 ? kMenuWin95LeftDropdownPadding - 1 : isMacOS9 ? 18 : 14;
	_textRight = isWin95 ? kMenuWin95RightDropdownPadding - 5 : isMacOS9 ? 12 : 10;
	_keyRight = isMacOS9 && !isWin95 ? 30 : kMenuAcceleratorWidth;
	_arrowRight = isWin95 ? 13 : isMacOS9 ? 12 : 14;
}

void MacMenu::setAlignment(Graphics::TextAlign align) {
	_align = align;
}

MacMenu *MacMenu::createMenuFromPEexe(Common::PEResources *exe, MacWindowManager *wm) {
	Common::SeekableReadStream *menuData = exe->getResource(Common::kWinMenu, 128);
	if (!menuData)
		return nullptr;

	menuData->readUint16LE(); // wVersion
	menuData->readUint16LE(); // cbHeaderSize

	MacMenu *menu = wm->addMenu();

	Common::Stack<MacMenuSubMenu *> menus;
	Common::Stack<bool> popups;

	int depth = 0;
	bool lastPopUp = false;
	while (depth >= 0) {
		uint16 flags = menuData->readUint16LE();
		if (flags & kPopUp) {
			if (depth == 0) {
				menu->addMenuItem(nullptr, readUnicodeString(menuData));
			} else {
				Common::U32String name = readUnicodeString(menuData);
				menu->addMenuItem(menus.top(), name, -1, 0, 0, !(flags & kGrayed));
			}

			MacMenuSubMenu *submenu = menu->addSubMenu(menus.size() ? menus.top() : nullptr);
			menus.push(submenu);
			popups.push(lastPopUp);

			lastPopUp = (flags & kEndMenu) != 0;

			depth++;
		} else {
			int action = menuData->readUint16LE();
			Common::U32String name = readUnicodeString(menuData);
			if (depth > 0) {
				menu->addMenuItem(menus.top(), name, action, 0, 0, !(flags & kGrayed));
			}
			if (flags & kEndMenu) {
				menus.pop();
				depth--;

				if (lastPopUp) {
					depth--;

					if (menus.size())
						menus.pop();
				}

				lastPopUp = popups.pop();
			}
		}
	}

	menu->processTabs();

	delete menuData;

	if (gDebugLevel > 5)
		menu->printMenu();

	if (wm->_mode & Graphics::kWMModeWin95)
		menu->enableAllMenus();

	return menu;
}

void MacMenu::setFont(uint16 fontID, uint16 fontSize) {
	_fontID = fontID;
	_fontSize = fontSize;
	_font = getMenuFont();
}

void MacMenu::printMenu(int level, MacMenuSubMenu *submenu) {
	if (!level) {
		for (uint i = 0; i < _items.size(); i++) {
			debug("0. %s --> %d", _items[i]->unicode ? convertFromU32String(_items[i]->unicodeText).c_str() : _items[i]->text.c_str(), _items[i]->action);

			if (_items[i]->submenu != nullptr)
				printMenu(level + 1, _items[i]->submenu);
		}
	} else {
		for (uint i = 0; i < submenu->items.size(); i++) {
			debugN("%d. ", level);
			for (int j = 0; j < level; j++)
				debugN("  ");

			debug("%s --> %d", submenu->items[i]->unicode ? convertFromU32String(submenu->items[i]->unicodeText).c_str() : submenu->items[i]->text.c_str(), submenu->items[i]->action);

			if (submenu->items[i]->submenu != nullptr)
				printMenu(level + 1, submenu->items[i]->submenu);
		}
	}
}

int MacMenu::numberOfMenus() {
	return _items.size();
}

MacMenuItem *MacMenu::getMenuItem(const Common::String &menuId) {
	MacMenuItem *menu = nullptr;

	for (uint i = 0; i < _items.size(); i++) {
		// TODO: support unicode text menu
		// didn't support unicode item finding yet
		if (!_items[i]->unicode) {
			if (_items[i]->text.equalsIgnoreCase(menuId)) {
				menu = _items[i];
				break;
			}
		}
	}
	return menu;
}

MacMenuItem *MacMenu::getMenuItem(int menuId) {
	MacMenuItem *menu = nullptr;

	if ((uint)menuId < _items.size())
		menu = _items[menuId];

	return menu;
}

MacMenuItem *MacMenu::getSubMenuItem(MacMenuItem *menu, const Common::String &itemId) {
	if (!menu) {
		warning("MacMenu::getSubMenuItem: can not find given menu");
		return nullptr;
	}

	if (!menu->submenu) {
		warning("MacMenu::getSubMenuItem: menu %s doesn't have submenu", menu->text.c_str());
		return nullptr;
	}

	for (uint i = 0; i < menu->submenu->items.size(); i++) {
		if (!menu->submenu->items[i]->unicode) {
			if (menu->submenu->items[i]->text.equalsIgnoreCase(itemId))
				return menu->submenu->items[i];
		}
	}

	warning("MacMenu::getSubMenuItem: menu %s doesn't have item with id %s", menu->text.c_str(), itemId.c_str());
	return nullptr;
}

MacMenuItem *MacMenu::getSubMenuItem(MacMenuItem *menu, int itemId) {
	if (!menu) {
		warning("MacMenu::getSubMenuItem: menuId out of bounds");
		return nullptr;
	}

	if (!menu->submenu) {
		warning("MacMenu::getSubMenuItem: menu %s doesn't have submenu", menu->text.c_str());
		return nullptr;
	}

	if ((uint)itemId < menu->submenu->items.size())
		return menu->submenu->items[itemId];

	warning("MacMenu::getSubMenuItem: itemId %d out of bounds in menu %s", itemId, menu->text.c_str());
	return nullptr;
}

int MacMenu::numberOfMenuItems(MacMenuItem *menu) {
	if (!menu) {
		warning("MacMenu::numberOfMenuItems: can not find menu");
		return 0;
	}

	if (!menu->submenu) {
		warning("MacMenu::numberOfMenuItems: menu with id %s has no submenu", menu->text.c_str());
		return 0;
	}

	return menu->submenu->items.size();
}

void MacMenu::addStaticMenus(const MacMenuData *data) {
	MacMenuItem *about = new MacMenuItem(_wm->_fontMan->hasBuiltInFonts() ? "\xa9" : "\xf0"); // (c) Symbol as the most resembling apple
	_items.push_back(about);

	for (int i = 0; data[i].menunum; i++) {
		const MacMenuData *m = &data[i];
		MacMenuSubMenu *submenu = getSubmenu(nullptr, m->menunum);

		if (m->menunum == kMenuHighLevel) {
			addMenuItem(nullptr, m->title);

			continue;
		}

		if (submenu == nullptr)
			submenu = addSubMenu(nullptr, m->menunum);

		addMenuItem(submenu, m->title, m->action, 0, m->shortcut, m->enabled);
	}

	calcDimensions();
}

MacMenuSubMenu *MacMenu::addSubMenu(MacMenuSubMenu *submenu, int index) {
	_dimensionsDirty = true;

	if (submenu == nullptr) {
		if (index == -1)
			index = _items.size() - 1;

		if (_items[index]->submenu != nullptr)
			warning("MacMenu::addSubMenu: Overwriting submenu #%d", index);
		return (_items[index]->submenu = new MacMenuSubMenu());
	} else {
		if (index == -1)
			index = submenu->items.size() - 1;

		if (submenu->items[index]->submenu != nullptr)
			warning("MacMenu::addSubMenu: Overwriting submenu #%d", index);
		return (submenu->items[index]->submenu = new MacMenuSubMenu());
	}
}

MacMenuSubMenu *MacMenu::getSubmenu(MacMenuSubMenu *submenu, int index) {
	if (submenu == nullptr) {
		if (index < 0 || (uint)index >= _items.size())
			return nullptr;
		return _items[index]->submenu;
	} else {
		if (index < 0 || (uint)index >= submenu->items.size())
			return nullptr;
		return submenu->items[index]->submenu;
	}
}

int MacMenu::addMenuItem(MacMenuSubMenu *submenu, const Common::String &text, int action, int style, char shortcut, bool enabled, bool checked) {
	_dimensionsDirty = true;

	if (submenu == nullptr) {
		MacMenuItem *i = new MacMenuItem(text);
		_items.push_back(i);

		return _items.size() - 1;
	}

	_dimensionsDirty = true;

	submenu->items.push_back(new MacMenuItem(text, action, style, shortcut, -1, enabled, checked));

	return submenu->items.size() - 1;
}

int MacMenu::addMenuItem(MacMenuSubMenu *submenu, const Common::U32String &text, int action, int style, char shortcut, bool enabled, bool checked) {
	_dimensionsDirty = true;

	Common::U32String amp("&");
	Common::U32String res;
	int shortcutPos = -1;

	for (uint i = 0; i < text.size(); i++)
		if (text[i] == amp[0]) {
			if (i < text.size() - 1) {
				if ((text[i + 1] & 0xff) != '&') {
					shortcut = text[i + 1] & 0xff;
					shortcutPos = i;
				} else {
					res += text[i];
				}
			}
		} else {
			res += text[i];
		}

	if (submenu == nullptr) {
		_items.push_back(new MacMenuItem(res, -1, 0, shortcut, shortcutPos));

		return _items.size() - 1;
	}

	submenu->items.push_back(new MacMenuItem(res, action, style, shortcut, shortcutPos, enabled, checked));

	return submenu->items.size() - 1;
}

void MacMenu::insertMenuItem(MacMenuSubMenu *submenu, const Common::String &text, uint pos, int action, int style, char shortcut, bool enabled, bool checked) {
	_dimensionsDirty = true;

	if (submenu == nullptr) {
		if (pos >= _items.size()) {
			_dimensionsDirty = false;
		} else {
			MacMenuItem *i = new MacMenuItem(text);
			_items.insert(_items.begin() + pos, i);
		}
		return;
	}

	if (pos > submenu->items.size()) {
		_dimensionsDirty = false;
		return;
	}

	_dimensionsDirty = true;

	submenu->items.insert(submenu->items.begin() + pos, new MacMenuItem(text, action, style, shortcut, -1, enabled, checked));
}

void MacMenu::insertMenuItem(MacMenuSubMenu *submenu, const Common::U32String &text, uint pos, int action, int style, char shortcut, bool enabled, bool checked) {
	_dimensionsDirty = true;

	Common::U32String amp("&");
	Common::U32String res;
	int shortcutPos = -1;

	for (uint i = 0; i < text.size(); i++)
		if (text[i] == amp[0]) {
			if (i < text.size() - 1) {
				if ((text[i + 1] & 0xff) != '&') {
					shortcut = text[i + 1] & 0xff;
					shortcutPos = i;
				} else {
					res += text[i];
				}
			}
		} else {
			res += text[i];
		}

	if (submenu == nullptr) {
		if (pos >= _items.size()) {
			_dimensionsDirty = false;
		} else {
			_items.insert(_items.begin() + pos, new MacMenuItem(res, -1, 0, shortcut, shortcutPos));
		}
		return;
	}

	if (pos > submenu->items.size()) {
		_dimensionsDirty = false;
		return;
	}

	submenu->items.insert(submenu->items.begin() + pos, new MacMenuItem(res, action, style, shortcut, shortcutPos, enabled, checked));
}

void MacMenu::removeMenuItem(MacMenuSubMenu *submenu, uint pos) {
	_dimensionsDirty = true;

	if (submenu == nullptr) {
		if (pos >= _items.size()) {
			_dimensionsDirty = false;
		} else {
			delete _items.remove_at(pos);
		}
		return;
	}

	if (pos >= submenu->items.size()) {
		_dimensionsDirty = false;
		return;
	}
	delete submenu->items.remove_at(pos);
}

static bool isApple(const MacMenuItem *title) {
	return !title->unicode && (title->text == "\xf0" || title->text == "\x14");
}

int MacMenu::getTitleSpacing(const MacMenuItem *title) const {
	return _hasNarrowTitles && !(_isMacOS9Look && isApple(title)) ? kMenuNarrowSpacing : kMenuSpacing;
}

Common::Array<int> MacMenu::calcTitleWidths() const {
	const Font *font = _hasNarrowTitles ? getMenuFont(kMacFontCondense) : _font;
	Common::Array<int> widths;
	for (const MacMenuItem *title : _items) {
		int w = title->unicode ? _font->getStringWidth(title->unicodeText) : font->getStringWidth(title->text);
		if (_isMacOS9Look && isApple(title))
			w = 15;
		widths.push_back(w + getTitleSpacing(title));
	}

	if (_isMacOS9Look)	// The system adds this menu, it gets narrower like the others
		widths.push_back(font->getStringWidth("Help") + (_hasNarrowTitles ? kMenuNarrowSpacing : kMenuSpacing));
	return widths;
}

// The bar of Mac OS shares its width with the menus of the system at the right side
bool MacMenu::fitsInBar(const Common::Array<int> &widths) const {
	int width = _isMacOS9Look ? kMenuMacOS9SystemWidth : kMenuSystemWidth;
	for (int w : widths)
		width += w;
	return width <= _bbox.width();
}

void MacMenu::calcDimensions() {
	_hasNarrowTitles = false;
	Common::Array<int> widths = calcTitleWidths();
	if (!_isWin95Look && !fitsInBar(widths)) {
		_hasNarrowTitles = true;
		widths = calcTitleWidths();

		// Mac OS 9 also shortens the widest title, again and again
		const int minWidth = 2 * _font->getCharWidth('M') + 4;
		while (_isMacOS9Look && !fitsInBar(widths)) {
			uint widest = 0;
			for (uint i = 1; i < widths.size(); i++) {
				if (widths[i] > widths[widest])
					widest = i;
			}

			if (widths[widest] <= minWidth)
				break;

			widths[widest] -= minWidth / 2;
		}
	}

	int x = 18;
	for (uint i = 0; i < _items.size(); i++) {
		MacMenuItem *title = _items[i];

		// In Mac OS 9 the titles touch each other
		title->bbox.left = x - (_isMacOS9Look ? 9 : kMenuLeftMargin);
		title->bbox.top = 1;
		title->bbox.right = title->bbox.left + widths[i];
		title->bbox.bottom = _isMacOS9Look ? kMenuHeight - 1 : title->bbox.top + _font->getFontHeight() + (_wm->_fontMan->hasBuiltInFonts() ? 3 : 2);

		if (_align == kTextAlignRight)
			title->bbox.moveTo(_bbox.right + _bbox.left - title->bbox.right, title->bbox.top);

		sizeSubMenu(title->submenu);
		placeMenu(title);

		x += widths[i];
	}

	for (uint i = 1; i < _menustack.size(); i++)
		placeSubMenu(_menustack[i], _menustack[i - 1]);

	_dimensionsDirty = false;
}

void MacMenu::resize(int width, int height) {
	_composeSurface->create(width, height, _wm->_pixelformat);
	_bbox.right = width;
	_dimensionsDirty = true;
	_contentIsDirty = true;
}

void MacMenu::loadMenuResource(Common::MacResManager *resFork, uint16 id) {
	Common::SeekableReadStream *res = resFork->getResource(MKTAG('M', 'E', 'N', 'U'), id);
	assert(res);

	uint16 menuID = res->readUint16BE();
	/* uint16 width = */ res->readUint16BE();
	/* uint16 height = */ res->readUint16BE();
	/* uint16 resourceID = */ res->readUint16BE();
	/* uint16 placeholder = */ res->readUint16BE();
	uint32 initialState = res->readUint32BE();
	Common::String menuTitle = res->readPascalString();

	if (!menuTitle.empty()) {
		addMenuItem(nullptr, menuTitle);
		MacMenuSubMenu *submenu = addSubMenu(nullptr);
		initialState >>= 1;

		// Read submenu items
		int action = menuID << 16;
		while (true) {
			Common::String subMenuTitle = res->readPascalString();
			if (subMenuTitle.empty())
				break;

			/* uint8 icon = */ res->readByte();
			uint8 key = res->readByte();
			/* uint8 mark = */ res->readByte();
			uint8 style = res->readByte();

			addMenuItem(submenu, subMenuTitle, action++, style, key, initialState & 1);

			initialState >>= 1;
		}
	}

	delete res;
}

void MacMenu::loadMenuBarResource(Common::MacResManager *resFork, uint16 id) {
	Common::SeekableReadStream *res = resFork->getResource(MKTAG('M', 'B', 'A', 'R'), id);
	assert(res);

	uint16 count = res->readUint16BE();
	for (int i = 0; i < count; i++) {
		loadMenuResource(resFork, res->readUint16BE());
	}
}

void MacMenu::setCheckMark(MacMenuItem *menuItem, bool checkMark) {
	if (menuItem) {
		menuItem->checked = checkMark;
		_contentIsDirty = true;
	}
}

void MacMenu::setEnabled(MacMenuItem *menuItem, bool enabled) {
	if (menuItem) {
		menuItem->enabled = enabled;
		_contentIsDirty = true;
	}
}

void MacMenu::setName(MacMenuItem *menuItem, const Common::String &name) {
	if (menuItem) {
		menuItem->text = name;
		_contentIsDirty = true;
	}
}

void MacMenu::setAction(MacMenuItem *menuItem, int actionId) {
	if (menuItem) {
		menuItem->action = actionId;
	}
}

bool MacMenu::getCheckMark(MacMenuItem *menuItem) {
	return menuItem ? menuItem->checked : false;
}

bool MacMenu::getEnabled(MacMenuItem *menuItem) {
	return menuItem ? menuItem->enabled : false;
}

Common::String MacMenu::getName(MacMenuItem *menuItem) {
	return menuItem ? menuItem->text : Common::String();
}

int MacMenu::getAction(MacMenuItem *menuItem) {
	return menuItem ? menuItem->action : 0;
}

void MacMenu::clearSubMenu(int id) {
	if ((id < 0) || ((uint)id >= _items.size()))
		return;
	MacMenuItem *menu = _items[id];

	if (menu->submenu == nullptr)
		return;

	for (uint j = 0; j < menu->submenu->items.size(); j++)
		delete menu->submenu->items[j];

	menu->submenu->items.clear();
	menu->submenu->highlight = -1;
}

void MacMenu::appendMarkedItems(MacMenuSubMenu *submenu, const Common::String &items, int commandId) {
	Common::String text;
	int style = 0;
	char shortcut = 0;
	byte mark = 0;
	byte icon = 0;
	bool enabled = true;

	for (uint i = 0; i <= items.size(); i++) {
		const char next = i + 1 < items.size() ? items[i + 1] : 0;
		switch (i < items.size() ? items[i] : ';') {
		case ';':
		case '\r': {
			// Without a text there is no item, its marks belong to the next one
			if (text.empty())
				break;

			if (text[0] == '-') {	// A line
				text.clear();
				enabled = false;
			}

			const int id = addMenuItem(submenu, text, commandId, style, shortcut, enabled, mark != 0);
			submenu->items[id]->checkSymbol = mark;
			submenu->items[id]->iconId = icon ? 256 + icon : 0;
			text.clear();
			style = shortcut = mark = icon = 0;
			enabled = true;
			break;
		}

		case '(':
			enabled = false;
			break;

		case '/':
			shortcut = next;
			i += next != 0;
			break;

		case '!':
			mark = next;
			i += next != 0;
			break;

		case '^':
			icon = next ? next - '0' : 0;
			i += next != 0;
			break;

		case '<':
			switch (next) {
			case 'B':
				style |= kMacFontBold;
				break;

			case 'I':
				style |= kMacFontItalic;
				break;

			case 'U':
				style |= kMacFontUnderline;
				break;

			case 'O':
				style |= kMacFontOutline;
				break;

			case 'S':
				style |= kMacFontShadow;
				break;

			default:
				break;
			}

			i += next != 0;
			break;

		case kMenuLiteral:
			text += next;
			i++;
			break;

		default:
			text += items[i];
		}
	}
}

void MacMenu::createSubMenuFromString(int id, const char *str, int commandId) {
	clearSubMenu(id);

	MacMenuSubMenu *submenu = getSubmenu(nullptr, id);

	if (submenu == nullptr)
		submenu = addSubMenu(nullptr, id);
	appendMarkedItems(submenu, str, commandId);
}

const Font *MacMenu::getMenuFont(int slant) const {
#ifdef USE_FREETYPE2
	if (_wm->_mode & kWMModeWin95 && !(_wm->_mode & kWMModeForceMacFontsInWin95)) {
		if (!_loadedFont) {
			_loadedFont = Graphics::loadTTFFontFromArchive("ms_sans_serif.ttf", 16);

			if (_loadedFont)
				return _loadedFont;
		} else {
			return _loadedFont;
		}

		// If font was not loaded, fallback
	}
#endif

	return _wm->_fontMan->getFont(Graphics::MacFont(_fontID, _fontSize, slant));
}

const Font *MacMenu::getItemFont(int style) const {
	return _hasStyle ? _wm->_fontMan->getFont(MacFont(_itemFont.getId(), _itemFont.getSize(), style)) : getMenuFont(style);
}

Common::CodePage MacMenu::getMenuEncoding() const {
#ifdef USE_FREETYPE2
	if (_wm->_mode & kWMModeWin95 && !(_wm->_mode & kWMModeForceMacFontsInWin95)) {
		return Common::CodePage::kUtf8;
	}
#endif

	return _wm->_fontMan->getFontEncoding(kMacFontSystem);
}

const Common::String MacMenu::getAcceleratorString(const MacMenuItem *item, const char *prefix) const {
	if (item->shortcut == 0)
		return Common::String();

	return Common::String::format("%s%c%c", prefix, (_wm->_fontMan->hasBuiltInFonts() ? '^' : '\x11'), item->shortcut);
}

void MacMenu::processTabs() {
	for (uint i = 0; i < _items.size(); i++)
		processSubmenuTabs(_items[i]->submenu);
}

void MacMenu::processSubmenuTabs(MacMenuSubMenu *submenu) {
	if (submenu == nullptr)
		return;

	for (uint i = 0; i < submenu->items.size(); i++) {
		MacMenuSubMenu *menu = submenu->items[i]->submenu;

		if (menu != nullptr)
			processSubmenuTabs(menu);
	}

	int maxWidth = 0;
	bool haveTabs = false;

	Common::U32String tabSymbol("\t");

	// First, we replace \t with two spaces, and thus, obtain
	// the widest string
	for (uint i = 0; i < submenu->items.size(); i++) {
		MacMenuItem *item = submenu->items[i];
		if (item->unicodeText.empty())
			continue;

		Common::U32String res(item->unicodeText);

		uint32 pos = item->unicodeText.find(tabSymbol);

		if (pos != Common::U32String::npos) {
			// Sanity check
			if (pos == 0 || pos >= item->unicodeText.size())
				error("Malformed menu: tab position");

			if (item->unicodeText.find(tabSymbol, pos + 1) != Common::U32String::npos)
				error("Malformed menu: extra tab");

			haveTabs = true;

			Common::U32String start = item->unicodeText.substr(0, pos);
			Common::U32String end = item->unicodeText.substr(pos + 1);

			res = start;
			res += Common::U32String("  ");
			res += end;
		}

		int width = _font->getStringWidth(res);
		if (width > maxWidth) {
			maxWidth = width;
		}
	}

	if (!haveTabs)
		return;

	// Now expand each tab to the relevant width
	// And yes, right edge is going to be uneven
	for (uint i = 0; i < submenu->items.size(); i++) {
		MacMenuItem *item = submenu->items[i];
		if (item->unicodeText.empty())
			continue;

		uint32 pos = item->unicodeText.find(tabSymbol);

		if (pos == Common::U32String::npos)
			continue;

		Common::U32String start = item->unicodeText.substr(0, pos);
		Common::U32String end = item->unicodeText.substr(pos + 1);
		Common::U32String res;
		Common::U32String spaces(" ");
		int width;

		do {
			res = start;
			res += spaces;
			res += end;

			width = _font->getStringWidth(res);

			spaces += spaces[0];
		} while (width < maxWidth);

		item->unicodeText = res;
	}
}

int MacMenu::getItemHeight(const MacMenuItem *item) const {
	if (_hasStyle)
		return item->text.empty() && item->unicodeText.empty() ? kMenuStyleLineHeight : getItemFont(item->style)->getFontHeight();
	if (_isWin95Look)
		return _menuDropdownItemHeight;
	if (_isMacOS9Look && item->text.empty() && item->unicodeText.empty())
		return kMenuMacOS9LineHeight;

	// Shadows and outlines make a Mac font higher
	const bool isShadow = item->style & kMacFontShadow, isOutline = item->style & kMacFontOutline;
	const int height = _menuDropdownItemHeight + (isShadow && isOutline ? 4 : isShadow ? 3 : isOutline ? 2 : 0);
	return item->iconId ? MAX<int>(kMenuIconHeight, height) : height;
}

int MacMenu::getItemsHeight(const MacMenuSubMenu *menu, uint count) const {
	int height = 0;
	for (uint i = 0; i < count && i < menu->items.size(); i++)
		height += getItemHeight(menu->items[i]);
	return height;
}

Common::Rect MacMenu::getContent(const MacMenuSubMenu *menu) {
	return Common::Rect(menu->bbox.left + 1, menu->bbox.top + 1, menu->bbox.right - 1, menu->bbox.bottom - 1);
}

int MacMenu::getItemAt(const MacMenuSubMenu *menu, int y) const {
	const Common::Rect content = getContent(menu);
	const int height = getItemsHeight(menu, menu->items.size());

	// The arrows are in the place of items
	if (y < content.top + (menu->scroll > 0 ? kMenuScrollHeight : 0) || y >= content.bottom - (height - menu->scroll > content.height() ? kMenuScrollHeight : 0))
		return -1;

	int bottom = content.top - menu->scroll;
	if (y < bottom)
		return -1;

	for (uint i = 0; i < menu->items.size(); i++) {
		const MacMenuItem *item = menu->items[i];
		bottom += getItemHeight(item);
		if (y < bottom)
			return item->enabled && !(item->text.empty() && item->unicodeText.empty()) ? i : -1;
	}

	return -1;
}

int MacMenu::calcSubMenuWidth(const MacMenuSubMenu *submenu) const {
	int maxWidth = 0;
	for (const MacMenuItem *item : submenu->items) {
		int width = 0;
		if (!item->text.empty()) {
			width = getItemFont(item->style)->getStringWidth(item->text);
			if (item->shortcut)
				width += _isWin95Look ? _font->getStringWidth(getAcceleratorString(item, "  ")) : _keyRight;
			if (item->iconId && !_isWin95Look)
				width += kMenuIconSize;
		} else if (!item->unicodeText.empty()) {
			width = _font->getStringWidth(item->unicodeText);
		}

		if (item->submenu)	// If we're drawing triangle
			width += _isWin95Look ? _font->getStringWidth("  ") : kMenuAcceleratorWidth;
		maxWidth = MAX(maxWidth, width);
	}

	return maxWidth;
}

void MacMenu::sizeSubMenu(MacMenuSubMenu *menu) {
	if (!menu)
		return;

	int width = calcSubMenuWidth(menu) + _textLeft + _textRight, height = 0;
	if (_isWin95Look) {
		width = MIN(width, _bbox.width() - 2);
		const int top = kMenuHeight + 1;
		height = MIN(getItemsHeight(menu, menu->items.size()), (_composeSurface->h - top) / _menuDropdownItemHeight * _menuDropdownItemHeight);
	} else {
		// A later item can still have place if it is less high
		width = MIN(width, _bbox.width() - kMenuScreenMargin);

		for (const MacMenuItem *item : menu->items) {
			const int itemHeight = getItemHeight(item);
			if (height + itemHeight < _composeSurface->h - kMenuHeight - kMenuScreenMargin)
				height += itemHeight;
		}
	}

	menu->bbox = Common::Rect(menu->bbox.left, menu->bbox.top, menu->bbox.left + width + 2, menu->bbox.top + height + 2);

	for (MacMenuItem *item : menu->items)
		sizeSubMenu(item->submenu);
}

void MacMenu::moveMenu(MacMenuSubMenu *menu, int left, int top) const {
	menu->bbox.moveTo(left - 1, top - 1);
}

void MacMenu::placeMenu(const MacMenuItem *title) {
	MacMenuSubMenu *menu = title->submenu;
	if (!menu)
		return;

	const int right = _bbox.width() - (_isWin95Look ? kMenuWin95RightDropdownPadding + 1 : kMenuEdgeMargin);
	int left = title->bbox.left + (_isWin95Look ? 0 : _isMacOS9Look ? 1 : -1);
	if (_align == kTextAlignRight)	// The titles are already on the other side
		left = _bbox.width() - title->bbox.right - (_isWin95Look ? 0 : 1);

	const bool isTooWide = left + menu->bbox.width() - 2 > right;
	menu->opensLeft = _isWin95Look && isTooWide;
	if (isTooWide)
		left = right - (menu->bbox.width() - 2);
	if (_align == kTextAlignRight)
		left = _bbox.width() - left - (menu->bbox.width() - 2);
	moveMenu(menu, left, title->bbox.bottom + (_isWin95Look ? 2 : 1));
}

void MacMenu::placeSubMenu(MacMenuSubMenu *menu, const MacMenuSubMenu *parent) {
	const Common::Rect content = getContent(parent);
	const int width = menu->bbox.width() - 2, height = menu->bbox.height() - 2;
	int top = content.top - parent->scroll;
	if (_isMacOS9Look || _isWin95Look || _hasStyle) {
		top += getItemsHeight(parent, parent->highlight) + (_isWin95Look ? 1 : 0);
	} else {
		// System 7 searches the item at the pointer again, but only knows two heights
		for (const MacMenuItem *item : parent->items) {
			const int itemHeight = item->iconId && !item->submenu ? (int)kMenuIconHeight : (int)kMenuDropdownItemHeight;
			if (top + itemHeight > _mousePos.y)
				break;

			top += itemHeight;
		}
	}

	// The free space around it is for the frame and the shadow
	top = MAX<int>(top, kMenuHeight + kMenuTopMargin);
	if (top + height + kMenuBottomMargin > _composeSurface->h)
		top = MAX(1, _composeSurface->h - kMenuBottomMargin - height);

	const int right = content.right - kMenuOverlap + (_isWin95Look ? 2 : 0), left = content.left + 2 * kMenuOverlap - width;
	const bool hasRight = right + width + kMenuEdgeMargin <= _bbox.width(), hasLeft = left - kMenuEdgeMargin >= 0;
	menu->opensLeft = _align == kTextAlignRight ? hasLeft || !hasRight : parent->opensLeft ? hasLeft || !hasRight : !hasRight && hasLeft;

	int x;
	if (menu->opensLeft)
		x = hasLeft ? left : _bbox.width() - width - kMenuEdgeMargin;
	else
		x = hasRight ? right : kMenuEdgeMargin;
	if (!_isWin95Look && _align != kTextAlignRight)
		menu->opensLeft = x <= content.left;	// Also if it had no room at any side
	moveMenu(menu, x, top);
}

void MacMenu::closeSubMenus(uint count) {
	while (_menustack.size() > count) {
		_menustack.back()->highlight = -1;
		_menustack.pop_back();
	}
}

// The selection goes back to the parent of a submenu, and stays there outside of the menus
bool MacMenu::selectItem(const Common::Point &pos) {
	_mousePos = pos;

	// The last one is above the others
	int index = (int)_menustack.size() - 1;
	while (index > 0 && !getContent(_menustack[index]).contains(pos))
		index--;
	if (index < 0)
		return false;

	MacMenuSubMenu *menu = _menustack[index];
	const bool isInside = getContent(menu).contains(pos);
	const int selected = isInside && (_activeItem == -1 || _items[_activeItem]->enabled) ? getItemAt(menu, pos.y) : -1;
	if (!isInside || (selected != -1 && selected == menu->highlight && index + 1 < (int)_menustack.size())) {
		const uint count = isInside ? index + 2 : _menustack.size();
		if (_menustack.size() == count && _menustack.back()->highlight == -1)
			return false;

		closeSubMenus(count);
		_menustack.back()->highlight = -1;
		return true;
	}

	if (selected == menu->highlight)
		return false;

	closeSubMenus(index + 1);
	menu->highlight = selected;
	_submenuTime = g_system->getMillis() + (_isWin95Look ? 0 : kMenuSubMenuDelay);
	if (_isWin95Look)
		openSubMenu();
	return true;
}

// The submenu of the selected item appears after a moment, so that it does not flash if the pointer only passes by
bool MacMenu::openSubMenu() {
	if (_menustack.empty() || _menustack.back()->highlight == -1 || g_system->getMillis() < _submenuTime)
		return false;
	const MacMenuSubMenu *parent = _menustack.back();
	MacMenuSubMenu *submenu = parent->items[parent->highlight]->submenu;
	if (!submenu || (!_isWin95Look && _menustack.size() == kMenuMaxLevels))
		return false;

	submenu->highlight = -1;
	submenu->scroll = 0;
	placeSubMenu(submenu, parent);
	_menustack.push_back(submenu);
	selectItem(_mousePos);	// It can be above the pointer
	return true;
}

// The pointer can also be above or below the menu. Near to the items it is slower
bool MacMenu::scrollMenu() {
	const Common::Point pos = _mousePos;
	if (_menustack.empty() || g_system->getMillis() < _nextScroll)
		return false;

	MacMenuSubMenu *menu = _menustack.back();
	const Common::Rect content = getContent(menu);
	if (pos.x < content.left || pos.x >= content.right)
		return false;

	const int hiddenBelow = getItemsHeight(menu, menu->items.size()) - menu->scroll - content.height();
	const int above = content.top + kMenuScrollHeight - pos.y, below = pos.y - (content.bottom - kMenuScrollHeight);
	if (menu->scroll > 0 && above > 0)	// Always by a whole line, also at the ends
		menu->scroll -= kMenuScrollHeight;
	else if (hiddenBelow > 0 && below >= 0)
		menu->scroll += kMenuScrollHeight;
	else
		return false;

	selectItem(pos);	// There is an item instead of the arrow after the last line
	_nextScroll = g_system->getMillis() + (MAX(above, below) <= kMenuScrollHeight / 2 ? kMenuSlowScroll : kMenuFastScroll);
	return true;
}

void MacMenu::drawIcon(ManagedSurface *s, const MacMenuItem *item, int x, int y, uint32 color, bool isFilled) const {
	if (item->icon.size() != kMenuIconSize)
		return;

	// Only the part which is drawn counts, it is in the middle of the place
	uint32 columns = 0;
	int top = kMenuIconSize, bottom = 0;
	for (int row = 0; row < kMenuIconSize; row++) {
		columns |= item->icon[row];
		if (item->icon[row]) {
			top = MIN(top, row);
			bottom = row + 1;
		}
	}

	if (!columns)
		return;

	int left = 0, right = kMenuIconSize;
	while (!(columns & (0x80000000 >> left)))
		left++;
	while (!(columns & (0x80000000 >> (right - 1))))
		right--;
	x += (kMenuIconSize - (right - left)) / 2 - left;
	y += (kMenuIconSize - (bottom - top)) / 2 - top;

	// What cannot be reached from the edges is inside of the picture
	uint32 outside[kMenuIconSize];
	for (int row = 0; row < kMenuIconSize; row++)
		outside[row] = (row && row < kMenuIconSize - 1 ? 0x80000001 : 0xffffffff) & ~item->icon[row];

	for (bool isChanged = isFilled; isChanged;) {
		isChanged = false;

		for (int row = 0; row < kMenuIconSize; row++) {
			const uint32 grown = outside[row] | outside[row] << 1 | outside[row] >> 1 | (row ? outside[row - 1] : 0) | (row < kMenuIconSize - 1 ? outside[row + 1] : 0);
			const uint32 reached = grown & ~item->icon[row];
			isChanged |= reached != outside[row];
			outside[row] = reached;
		}
	}

	const Common::Rect clip(s->w, s->h);	// The item can be cut
	for (int row = 0; row < kMenuIconSize; row++) {
		for (int column = 0; column < kMenuIconSize; column++) {
			const uint32 bit = 0x80000000 >> column;
			if (!clip.contains(x + column, y + row))
				continue;

			if (item->icon[row] & bit)
				s->setPixel(x + column, y + row, color);
			else if (isFilled && !(outside[row] & bit))
				s->setPixel(x + column, y + row, _wm->_colorWhite);
		}
	}
}

bool MacMenu::hasGray() const {
	return _hasGrayItems && _wm->_colorGray80 != _wm->_colorWhite && _wm->_colorGray80 != _wm->_colorBlack;
}

bool MacMenu::hasMacOS9Colors() const {
	if (!_isMacOS9Look)
		return false;
	const uint32 face = _wm->findBestColor(0xdd, 0xdd, 0xdd), dark = _wm->findBestColor(0x33, 0x33, 0x99);
	return face != _wm->_colorBlack && dark != _wm->_colorBlack && dark != face;
}

MacMenu::Colors MacMenu::getMenuColors() const {
	Colors colors;
	if (hasMacOS9Colors()) {
		colors.face = _wm->findBestColor(0xdd, 0xdd, 0xdd);
		colors.light = _wm->_colorWhite;
		colors.dark = _wm->findBestColor(0x99, 0x99, 0x99);
	} else {
		colors.face = colors.light = colors.dark = _hasStyle ? _backColor : _wm->_colorWhite;
	}

	return colors;
}

MacMenu::Colors MacMenu::getSelectionColors() const {
	Colors colors;
	if (hasMacOS9Colors()) {
		colors.face = _wm->findBestColor(0x33, 0x33, 0x99);
		colors.light = _wm->findBestColor(0x66, 0x66, 0xcc);
		colors.dark = _wm->findBestColor(0, 0, 0x88);
	} else {
		colors.face = colors.light = colors.dark = _hasStyle ? _textColor : _wm->_colorBlack;
	}

	return colors;
}

// Fills a part of the menu. Its edges are only drawn where they are those of the menu, the other two corners belong to none
void MacMenu::drawFace(ManagedSurface *s, const Common::Rect &r, const Colors &colors) const {
	s->fillRect(r, colors.face);
	if (colors.light == colors.face)
		return;

	const bool isFirst = r.top <= 0, isLast = r.bottom >= s->h;
	s->vLine(0, r.top, r.bottom - (isLast ? 2 : 1), colors.light);
	if (isFirst)
		s->hLine(0, 0, s->w - 2, colors.light);
	s->vLine(s->w - 1, r.top + (isFirst ? 1 : 0), r.bottom - 1, colors.dark);
	if (isLast)
		s->hLine(1, s->h - 1, s->w - 1, colors.dark);
}

// Without gray every second pixel is missing, like in a chessboard
static void drawPattern(ManagedSurface *s, const Common::Rect &r, bool isOdd, uint32 color) {
	for (int y = MAX<int>(r.top, 0); y < MIN<int>(r.bottom, s->h); y++)
		for (int x = MAX<int>(r.left, 0); x < MIN<int>(r.right, s->w); x++)
			if (((x + y) & 1) == (isOdd ? 1 : 0))
				s->setPixel(x, y, color);
}

static void underlineAccelerator(ManagedSurface *dst, const Font *font, const Common::UnicodeBiDiText &txt, int x, int y, int shortcutPos, uint32 color) {
	if (shortcutPos == -1)
		return;

	int visualPos = txt.getVisualPosition(shortcutPos);
	Common::U32String s(txt.visual);

	// Erase characters only if it is not end of the string
	if ((uint)(visualPos + 1) < s.size())
		s.erase(visualPos + 1);

	int pos2 = font->getStringWidth(s);
	s.deleteLastChar();
	int pos1 = font->getStringWidth(s);

	dst->hLine(x + pos1, y + font->getFontHeight(), x + pos2 - 1, color);
}

static uint32 mixWhite(uint32 color) {	// QuickDraw has 16 bits for a color
	return (color * 0x101 + 0xffff) >> 9;
}

// Screens with colors have a colored apple, in Mac OS 9 the black and white ones have a picture as well
bool MacMenu::drawApple(int x, int y, uint32 textColor, bool isEnabled) {
	static const struct { uint16 pixels; uint32 color; } system7Rows[] = {
		{ 0x0180, 0x00bb00 },
		{ 0x0300, 0x00bb00 },
		{ 0x0200, 0x00bb00 },
		{ 0x39c0, 0x00bb00 },
		{ 0x7fe0, 0x00bb00 },
		{ 0xff80, 0xffff00 },
		{ 0xff80, 0xffff00 },
		{ 0xff80, 0xff6600 },
		{ 0xffc0, 0xff6600 },
		{ 0xffe0, 0xdd0000 },
		{ 0x7fe0, 0xff0099 },
		{ 0x7fe0, 0xff0099 },
		{ 0x3fc0, 0x0000dd },
		{ 0x1980, 0x0000dd },
	};

	static const uint32 colors[] = {
		0x00bb00, 0x008800, 0x004400, 0x99cc66, 0x444444, 0xccff99, 0x66ff66, 0x007700,
		0xffcc33, 0xffffff, 0xffff00, 0xff9933, 0x996633, 0xcc6600, 0xffffcc, 0xff6600,
		0xffcc99, 0xbb0000, 0xff99cc, 0xdd0000, 0x880000, 0x660000, 0xcc3399, 0xff0099,
		0x993399, 0x663366, 0x0000aa, 0x3366cc, 0x000088, 0x003399
	};

	static const char *const rows[] = {
		"       AB   ",
		"      ACDE  ",
		"      BDE   ",
		"  AAB  AAB  ",
		" BFGAAABBHE ",
		"IJJKKIILLMEE",
		"IJKKKIILMEE ",
		"NOPPPPNNME  ",
		"NQPPPPPNMM  ",
		"RSTTTTTRRUV ",
		" WXXXXXWWYZE",
		" WWXXXWWYZYE",
		"  abbcdbbcEE",
		"   ccEEccEE ",
		"    EE  EE  "
	};

	static const uint16 bits[] = {
		0x0100, 0x0300, 0x0200, 0x39c0, 0x7fe0, 0xffc0, 0xff80, 0xff80,
		0xff80, 0xffc0, 0x7fe0, 0x7fe0, 0x3fc0, 0x1980
	};

	const bool isMacOS9 = hasMacOS9Colors();
	const uint32 yellow = _wm->findBestColor(0xff, 0xff, 0);
	const bool hasColors = isMacOS9 || (_hasGrayItems && yellow != _wm->_colorWhite && yellow != _wm->_colorBlack);
	if (!hasColors && !_isMacOS9Look)
		return false;

	for (int i = 0; i < (isMacOS9 ? ARRAYSIZE(rows) : ARRAYSIZE(bits)); i++) {
		for (int j = 0; j < 12; j++) {
			uint32 color = 0;
			if (isMacOS9 ? rows[i][j] == ' ' : !((hasColors ? system7Rows[i].pixels : bits[i]) & (0x8000 >> j)))
				continue;

			if (isMacOS9)
				color = colors[rows[i][j] >= 'a' ? rows[i][j] - 'a' + 26 : rows[i][j] - 'A'];
			else if (hasColors)
				color = system7Rows[i].color;
			if (!isEnabled)	// Half of it is white
				color = mixWhite(color >> 16) << 16 | mixWhite((color >> 8) & 0xff) << 8 | mixWhite(color & 0xff);

			_composeSurface->setPixel(x + j, y + i, hasColors ? _wm->findBestColor(color >> 16, (color >> 8) & 0xff, color & 0xff) : textColor);
		}
	}
	return true;
}

void MacMenu::drawBar() {
	Common::Rect r(_bbox);
	const bool shouldUseDesktopArc = !(_wm->_mode & kWMModeWin95) || (_wm->_mode & kWMModeForceMacBorder);

	// Fill in the corners with black
	_composeSurface->fillRect(r, _wm->_colorBlack);

	if (hasMacOS9Colors()) {
		const uint32 dark = getMenuColors().dark;
		_composeSurface->fillRect(Common::Rect(r.left, 1, r.right, kMenuHeight - 2), getMenuColors().face);
		_composeSurface->hLine(r.left, 0, r.right - 1, _wm->_colorWhite);
		_composeSurface->hLine(r.left, kMenuHeight - 2, r.right - 1, dark);
		_composeSurface->vLine(r.left, 8, kMenuHeight - 3, _wm->_colorWhite);
		_composeSurface->vLine(r.right - 1, 8, kMenuHeight - 3, dark);
		_composeSurface->setPixel(r.left, kMenuHeight - 2, getMenuColors().face);

		// The two rounded corners, outside of the lines there is black
		static const byte left[8][8] = {
			{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x55, 0xaa, 0xdd }, { 0x00, 0x00, 0x00, 0x55, 0xaa, 0xff, 0xff, 0xff },
			{ 0x00, 0x00, 0x55, 0xdd, 0xff, 0xdd, 0xdd, 0xdd }, { 0x00, 0x55, 0xdd, 0xff, 0xdd, 0xdd, 0xdd, 0xdd },
			{ 0x00, 0xaa, 0xff, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd }, { 0x55, 0xff, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd },
			{ 0xaa, 0xff, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd }, { 0xdd, 0xff, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd }
		};

		static const byte right[8][8] = {
			{ 0xdd, 0xaa, 0x55, 0x22, 0x00, 0x00, 0x00, 0x00 }, { 0xdd, 0xcc, 0xbb, 0x88, 0x55, 0x00, 0x00, 0x00 },
			{ 0xdd, 0xdd, 0xdd, 0xbb, 0x88, 0x55, 0x00, 0x00 }, { 0xdd, 0xdd, 0xdd, 0xdd, 0xbb, 0x88, 0x55, 0x00 },
			{ 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xbb, 0x88, 0x22 }, { 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xaa, 0x55 },
			{ 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xbb, 0x77 }, { 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xdd, 0xcc, 0x88 }
		};

		for (int y = 0; y < 8; y++) {
			for (int x = 0; x < 8; x++) {
				_composeSurface->setPixel(r.left + x, y, _wm->findBestColor(left[y][x], left[y][x], left[y][x]));
				_composeSurface->setPixel(r.right - 8 + x, y, _wm->findBestColor(right[y][x], right[y][x], right[y][x]));
			}
		}
	} else {
		_composeSurface->drawRoundRect(r, shouldUseDesktopArc ? kDesktopArc : 0, _wm->_colorWhite, true);
		_composeSurface->fillRect(Common::Rect(r.left, 7, r.right, kMenuHeight), _wm->_colorWhite);
	}

	_composeSurface->hLine(r.left, kMenuHeight - 1, r.right - 1, _wm->_colorBlack);

	for (uint i = 0; i < _items.size(); i++)
		drawTitle(_items[i], (uint)_activeItem == i);
}

Common::String MacMenu::shortenText(const Font *font, const Common::String &text, int width) const {
	if (font->getStringWidth(text) <= width)
		return text;

	const char *dots = _wm->_fontMan->hasBuiltInFonts() ? "..." : "\xc9";
	Common::String result = text + dots;
	for (uint length = text.size(); length && font->getStringWidth(result) > width; length--)
		result = text.substr(0, length - 1) + dots;
	return font->getStringWidth(result) > width ? "" : result;
}

void MacMenu::drawTitle(const MacMenuItem *title, bool isOpen) {
	const bool hasColors = hasMacOS9Colors();
	const uint32 backColor = isOpen ? _wm->_colorBlack : _wm->_colorWhite;
	Common::Rect r = title->bbox;
	if (_isMacOS9Look) {
		r.top = 0;
	} else {
		r.left -= _isWin95Look ? 1 : 2;
		r.right += _hasNarrowTitles ? 2 : 3;
		r.bottom++;
		if (_align == kTextAlignRight)
			r.translate(-2, 0);
	}

	if (isOpen && hasColors) {
		const Colors colors = getSelectionColors();
		_composeSurface->fillRect(r, colors.face);
		_composeSurface->hLine(r.left, r.top, r.right - 1, colors.light);
		_composeSurface->hLine(r.left, r.bottom - 1, r.right - 1, colors.dark);
	} else if (isOpen) {
		_composeSurface->fillRect(r, backColor);
	}

	uint32 color = isOpen ? _wm->_colorWhite : _wm->_colorBlack;
	bool hasPattern = !title->enabled;
	if (hasPattern && (hasColors || (hasGray() && (isOpen || _hasGrayTitles)))) {
		hasPattern = false;
		if (!hasColors)
			color = _wm->_colorGray80;
		else if (!isOpen)
			color = _wm->findBestColor(0x77, 0x77, 0x77);
	}

	const int width = title->bbox.width();
	int x = title->bbox.left + (_align == kTextAlignRight ? -kMenuLeftMargin : _isMacOS9Look ? kMenuMacOS9LeftMargin : kMenuLeftMargin);
	if (_hasNarrowTitles && _align != kTextAlignRight && !(_isMacOS9Look && isApple(title)))
		x -= _isMacOS9Look ? 2 : 3;
	const int y = title->bbox.top + (_wm->_fontMan->hasBuiltInFonts() ? 2 : 1);
	if (title->unicode) {
		const int accOff = _align == kTextAlignRight ? width - _font->getStringWidth(title->unicodeText) : 0;
		Common::UnicodeBiDiText utxt(title->unicodeText);

		_font->drawString(_composeSurface, utxt.visual, x, y, width, color, _align, 0, true);
		underlineAccelerator(_composeSurface, _font, utxt, x + accOff, y, title->shortcutPos, color);
	} else if (isApple(title) && drawApple(x + (_isMacOS9Look ? 2 : -1), title->bbox.top + 1, isOpen && !title->enabled ? _wm->_colorWhite : _wm->_colorBlack, title->enabled)) {
		if (hasColors || hasGray())	// It has mixed colors then
			hasPattern = false;
	} else {
		const Font *font = getMenuFont(title->style | (_hasNarrowTitles ? kMacFontCondense : 0));
		Common::String text = title->text;
		if (text == "\xf0") {
			font = _wm->_fontMan->getFont(Graphics::MacFont(kMacFontSymbol, 12, 0));
			if (_wm->_fontMan->hasBuiltInFonts()) // Replace with (c) symbol if we have built-in fonts
				text = "\xa9";
		} else if (_isMacOS9Look && _hasNarrowTitles) {
			text = shortenText(font, text, width - kMenuNarrowSpacing);
		}

		font->drawString(_composeSurface, text, x, y, width, color, Graphics::kTextAlignLeft, 0, true);
		if (_isMacOS9Look && isOpen)
			hasPattern = false;
	}

	if (hasPattern)
		drawPattern(_composeSurface, Common::Rect(x, 1, r.right, kMenuHeight - 2), _isMacOS9Look && isOpen, backColor);
}

bool MacMenu::draw(ManagedSurface *g, bool forceRedraw) {
	if (!_isVisible)
		return false;

	if (_dimensionsDirty)
		calcDimensions();

	if (_active && (openSubMenu() || scrollMenu()))
		_contentIsDirty = true;

	if (!_contentIsDirty && !forceRedraw)
		return false;

	_contentIsDirty = false;

	if (_overlayDirty) {
		// Signal that the menu surface has been drawn on by another process;
		// update the screen without redrawing the menu content.
		_overlayDirty = false;
	} else {
		_composeSurface->clear(_wm->_colorGreen);
		drawBar();
	}

	const bool isEnabled = _activeItem == -1 || _items[_activeItem]->enabled;
	for (const MacMenuSubMenu *menu : _menustack)
		drawMenu(_composeSurface, menu, isEnabled);

	if (!(_wm->_mode & kWMModeNoSystemRedraw)) {
		if (_active && (_wm->_mode & kWMModalMenuMode) && _wm->_screenCopy) {
			// Menus which are closed now have to disappear
			ManagedSurface screen;
			screen.copyFrom(*_wm->_screenCopy);
			screen.transBlitFrom(*_composeSurface, _wm->_colorGreen);
			g_system->copyRectToScreen(screen.getPixels(), screen.pitch, 0, 0, screen.w, screen.h);
		} else if ((_wm->_mode & kWMModalMenuMode) || !_wm->_screen) {
			g_system->copyRectToScreen(_composeSurface->getBasePtr(_bbox.left, _bbox.top), _composeSurface->pitch, _bbox.left, _bbox.top, _bbox.width(), _bbox.height());
		}
	}

	if (g)
		g->transBlitFrom(*_composeSurface, _wm->_colorGreen);

	if (!(_wm->_mode & kWMModeNoSystemRedraw) && !(_wm->_mode & kWMModalMenuMode) && g)
		g_system->copyRectToScreen(g->getPixels(), g->pitch, 0, 0, g->w, g->h);

	return true;
}

void MacMenu::drawMenu(ManagedSurface *dst, const MacMenuSubMenu *menu, bool isEnabled) {
	const Common::Rect &frame = menu->bbox;
	Common::Rect content = getContent(menu);
	content.clip(Common::Rect(dst->w, dst->h));
	if (content.isEmpty())
		return;

	const bool hasColors = hasMacOS9Colors();
	const uint32 frameColor = _hasStyle ? _textColor : _wm->_colorBlack, shadowColor = hasColors ? _wm->findBestColor(0x22, 0x22, 0x22) : frameColor;
	const int shadow = _isMacOS9Look ? 2 : 3;
	dst->frameRect(frame, frameColor);
	for (int i = 0; i < (_isWin95Look ? 2 : 1); i++) {
		dst->vLine(frame.right + i, frame.top + shadow, frame.bottom + (_isWin95Look ? 1 : 0), shadowColor);
		dst->hLine(frame.left + shadow, frame.bottom + i, frame.right + (_isWin95Look ? 1 : 0), shadowColor);
	}

	ManagedSurface s(*dst, content);
	const Colors colors = getMenuColors();
	drawFace(&s, Common::Rect(s.w, s.h), colors);

	Common::Rect r(getContent(menu).width(), 0);
	r.translate(0, -menu->scroll);
	for (int i = 0; i < (int)menu->items.size(); i++) {
		r.bottom = r.top + getItemHeight(menu->items[i]);
		if (r.bottom > 0 && r.top < s.h)
			drawItem(&s, menu->items[i], r, i == menu->highlight, isEnabled && menu->items[i]->enabled, (content.left + content.top) & 1);
		r.top = r.bottom;
	}

	if (menu->scroll > 0)
		drawScrollArrow(&s, true);
	if (r.top > s.h)
		drawScrollArrow(&s, false);
}

void MacMenu::drawScrollArrow(ManagedSurface *s, bool up) const {
	const int top = up ? 0 : s->h - kMenuScrollHeight;
	drawFace(s, Common::Rect(0, top, s->w, top + kMenuScrollHeight), getMenuColors());

	const int x = _textLeft + (_isMacOS9Look ? 0 : -1);
	for (int i = 0; i < 6; i++)
		s->hLine(x + 5 - i, top + (up ? 5 + i : 10 - i), x + 5 + i, _hasStyle ? _textColor : _wm->_colorBlack);
}

void MacMenu::drawItem(ManagedSurface *s, const MacMenuItem *item, const Common::Rect &r, bool isSelected, bool isEnabled, bool isOddPattern) const {
	const bool hasColors = hasMacOS9Colors();
	const uint32 backColor = getMenuColors().face;

	if (item->text.empty() && item->unicodeText.empty()) {
		const int y = r.top + (_isMacOS9Look ? 2 : r.height() / 2);
		s->hLine(0, y, r.right - 1, hasColors ? _wm->findBestColor(0x88, 0x88, 0x88) : hasGray() ? _wm->_colorGray80 : _wm->_colorBlack);
		if (hasColors)
			s->hLine(0, y + 1, r.right - 1, _wm->_colorWhite);
		else if (!hasGray())
			drawPattern(s, Common::Rect(0, y, r.right, y + 1), !isOddPattern, backColor);

		return;
	}

	uint32 color = _hasStyle ? _textColor : _wm->_colorBlack;
	if (!isEnabled && hasColors)
		color = _wm->findBestColor(0x77, 0x77, 0x77);
	else if (!isEnabled && hasGray())
		color = _wm->_colorGray80;

	if (isSelected && isEnabled) {
		color = _hasStyle ? _backColor : _wm->_colorWhite;
		if (_isWin95Look)	// Only as high as the text
			s->fillRect(Common::Rect(0, r.top - (_wm->_fontMan->hasBuiltInFonts() ? 1 : 0), r.right, r.top + _font->getFontHeight()), _wm->_colorBlack);
		else
			drawFace(s, r, getSelectionColors());
	}

	// The text is in the middle of the place for the icon
	const bool isRight = _align == kTextAlignRight, hasIcon = item->iconId && !_isWin95Look;
	const int y = r.top + (hasIcon ? (r.height() - kMenuDropdownItemHeight) / 2 : 0);
	const bool hasPattern = !isEnabled && !hasColors && !hasGray();
	int textEnd = r.right;
	int x = isRight ? -(_isWin95Look ? kMenuWin95RightDropdownPadding + 1 : _textLeft + 2) : _textLeft;
	if (item->unicode) {
		Common::UnicodeBiDiText utxt(item->unicodeText);
		_font->drawString(s, utxt.visual, x, y, r.width() + 2, color, _align, 0, true);
		underlineAccelerator(s, _font, utxt, x + (isRight ? r.width() + 2 - _font->getStringWidth(item->unicodeText) : 0), y, item->shortcutPos, color);
	} else {
		if (hasIcon) {
			if (_isMacOS9Look)	// Without the colors of the selection
				drawIcon(s, item, x - 2, r.top + 1, isEnabled ? _wm->_colorBlack : hasColors ? _wm->findBestColor(0x88, 0x88, 0x88) : color, true);
			else
				drawIcon(s, item, x, r.top + 1, color, false);

			x += kMenuIconText;
		}

		// A text without enough place is cut. Mac OS 9 shows it
		const Font *font = getItemFont(item->style);
		Common::String text = item->text;
		const int width = r.right - x - (item->shortcut ? _keyRight : 0);
		if (_isMacOS9Look && font->getStringWidth(text) >= width) {
			const char *dots = _wm->_fontMan->hasBuiltInFonts() ? "..." : "\xc9";
			while (!text.empty() && font->getStringWidth(text + dots) > width)
				text.deleteLastChar();
			text += dots;
		}
		font->drawString(s, text, x, y, isRight ? r.width() + 2 : 0x7fff, color, _align);
		if (!isRight)
			textEnd = MIN<int>(textEnd, x + font->getStringWidth(text));
	}

	if (item->checked) {
		const bool hasBuiltInFonts = _wm->_fontMan->hasBuiltInFonts();
		int mark = item->checkSymbol ? item->checkSymbol : kMenuCheckMark;

		// The other fonts do not have the marks of the system font
		const Font *font = mark < 32 || (mark == 0xc3 && hasBuiltInFonts) ? getMenuFont() : getItemFont(kMacFontRegular);
		if (hasBuiltInFonts && (mark == kMenuCheckMark || mark == 0xc3))
			mark = 0xd7;
		font->drawChar(s, mark, isRight ? r.right - kMenuMarkMargin - font->getCharWidth(mark) : kMenuMarkMargin, y, color);
	}

	// What an italic letter has beyond its width stays solid
	if (hasPattern)
		drawPattern(s, Common::Rect(r.left, r.top, textEnd, r.bottom), isOddPattern, backColor);

	if (item->shortcut && item->shortcutPos == -1) {
		getItemFont(kMacFontRegular)->drawString(s, getAcceleratorString(item, ""), isRight ? _keyRight : r.right - _keyRight - (_isMacOS9Look ? 2 : 0), y, r.width(), color);
		if (hasPattern && !isRight)
			drawPattern(s, Common::Rect(MAX<int>(textEnd, r.right - _keyRight - 2), r.top, r.right, r.bottom), isOddPattern, backColor);
	}

	if (item->submenu) {
		// A disabled one has its own pattern, except in Mac OS 9
		const int top = r.top + (_isWin95Look ? 1 : r.height() / 2 - 6), last = _isWin95Look ? 11 : 10;
		const int step = hasPattern && !_isMacOS9Look ? 2 : 1;
		for (int i = 0; i < 6; i++) {
			for (int j = i; j <= last - i; j += step)
				s->setPixel(isRight ? _arrowRight - 1 - i : r.right - _arrowRight + i, top + j, color);
		}
	}
}

bool MacMenu::processEvent(Common::Event &event) {
	if (!_isVisible && event.type != Common::EVENT_KEYDOWN)
		return false;

	switch (event.type) {
	case Common::EVENT_QUIT:
		closeMenu();
		return false;
	case Common::EVENT_KEYDOWN:
		return keyEvent(event);
	case Common::EVENT_LBUTTONDOWN:
		return mouseClick(event.mouse.x, event.mouse.y);
	case Common::EVENT_LBUTTONUP:
		return mouseRelease(event.mouse.x, event.mouse.y);
	case Common::EVENT_MOUSEMOVE:
		return mouseMove(event.mouse.x, event.mouse.y);
	default:
		return false;
	}
}

bool MacMenu::keyEvent(Common::Event &event) {
	if (event.type != Common::EVENT_KEYDOWN)
		return false;

	if (event.kbd.flags & (Common::KBD_ALT | Common::KBD_CTRL | Common::KBD_META)) {
		if (event.kbd.ascii >= 0x20 && event.kbd.ascii <= 0x7f) {
			return processMenuShortCut(event.kbd.ascii);
		}
	}

	return false;
}

bool MacMenu::checkIntersects(Common::Rect &rect) {
	if (_bbox.intersects(rect))
		return true;
	for (uint i = 0; i < _menustack.size(); i++)
		if (_menustack[i]->bbox.intersects(rect))
			return true;
	return false;
}

void MacMenu::saySelection() {
	const MacMenuSubMenu *menu = _menustack.back();
	if (menu->highlight == -1)
		return;
	const MacMenuItem *item = menu->items[menu->highlight];
	_wm->sayText(item->unicode ? item->unicodeText : Common::U32String(item->text, getMenuEncoding()));
}

bool MacMenu::mouseClick(int x, int y) {
	if (_dimensionsDirty)		// Nothing was drawn yet
		calcDimensions();

	const Common::Point pos(x, y);
	if (_bbox.contains(x, y)) {
		for (uint i = 0; i < _items.size(); i++) {
			if (_items[i]->bbox.contains(x, y)) {
				if ((uint)_activeItem == i && (_menustack.empty() || (_menustack.size() == 1 && _menustack[0]->highlight == -1)))
					return true; // We catch the event but do not do anything

				_activeItem = i;
				closeSubMenus();

				if (_items[i]->submenu) {
					_items[i]->submenu->highlight = -1;
					_items[i]->submenu->scroll = 0;
					_menustack.push_back(_items[i]->submenu);
				}

				_contentIsDirty = true;
				_wm->setFullRefresh(true);
				break;
			}
		}

		if (!_active)
			_wm->activateMenu();

		setActive(true);
		return true;
	}

	if (!_active)
		return false;

	if (selectItem(pos)) {
		saySelection();
		_contentIsDirty = true;
		_wm->setFullRefresh(true);
	}
	return _activeItem != -1;
}

bool MacMenu::contains(int x, int y) {
	if (_bbox.contains(x, y))
		return true;
	for (uint i = 0; i < _menustack.size(); i++) {
		if (_menustack[i]->bbox.contains(x, y))
			return true;
	}
	return false;
}

bool MacMenu::mouseMove(int x, int y) {
	if (_active) {
		if (mouseClick(x, y))
			return true;
	} else if ((_wm->_mode & kWMModeAutohideMenu) && !_bbox.contains(x, y)) {
		_isVisible = false;
		if (_wm->_mode & kWMModalMenuMode) {
			_wm->disableScreenCopy();
		}
	}

	return false;
}

bool MacMenu::checkCallback(bool unicode) {
	if (unicode) {
		if (_unicodeccallback == nullptr) {
			warning("MacMenu: no Unicode callback set");
			return false;
		}
	} else {
		if (_ccallback == nullptr) {
			warning("MacMenu: no callback set");
			return false;
		}
	}

	return true;
}

void MacMenu::closeMenu() {
	setActive(false);

	if (_wm->_mode & kWMModeAutohideMenu)
		_isVisible = false;

	if (_wm->_mode & kWMModalMenuMode) {
		_wm->disableScreenCopy();
	}

	closeSubMenus();
	_activeItem = -1;

	_wm->setFullRefresh(true);
}

bool MacMenu::mouseRelease(int x, int y) {
	if (!_active)
		return false;

	bool haveCallBack = false;
	const int selected = _menustack.empty() ? -1 : _menustack.back()->highlight;
	if (selected == -1 ? _menustack.size() > 1 && getContent(_menustack[_menustack.size() - 2]).contains(x, y) : _menustack.back()->items[selected]->submenu != nullptr) {
		// no action if item has submenu
		return false;
	}

	// Set last active items and subitems before leaving!
	_lastActiveItem = _activeItem;
	_lastActiveSubItem = selected;

	if (selected != -1) {
		MacMenuItem *item = _menustack.back()->items[selected];
		if (item->unicode) {
			if (checkCallback(true)) {
				(*_unicodeccallback)(item->action, item->unicodeText, _cdata);
				haveCallBack = true;
			}
		} else {
			if (checkCallback()) {
				(*_ccallback)(item->action, item->text, _cdata);
				haveCallBack = true;
			}
		}
	}

	// if the mode is not win95, or the click position is outside of the menu, then we close it
	if (!(_wm->_mode & kWMModeWin95) || !contains(x, y) || haveCallBack)
		closeMenu();
	return true;
}

void MacMenu::getMenuShortCut(uint16 key, int &menuItem, int &submenuItem) {
	menuItem = -1;
	submenuItem = -1;
	if (!key)
		return;
	uint16 ascii = tolower(key);
	for (uint i = 0; i < _items.size(); i++) {
		if (_items[i]->enabled && _items[i]->submenu != nullptr) {
			for (uint j = 0; j < _items[i]->submenu->items.size(); j++) {
				if (_items[i]->submenu->items[j]->enabled && tolower(_items[i]->submenu->items[j]->shortcut) == ascii) {
					menuItem = (int)i;
					submenuItem = (int)j;
					return;
				}
			}
		}
	}
}

bool MacMenu::processMenuShortCut(uint16 ascii) {
	int menuItem;
	int submenuItem;
	getMenuShortCut(ascii, menuItem, submenuItem);

	if ((menuItem >= 0) && (submenuItem >= 0)) {
		if (_items[menuItem]->submenu->items[submenuItem]->unicode) {
			if (checkCallback(true))
				(*_unicodeccallback)(_items[menuItem]->submenu->items[submenuItem]->action, _items[menuItem]->submenu->items[submenuItem]->unicodeText, _cdata);
		} else {
			if (checkCallback())
				(*_ccallback)(_items[menuItem]->submenu->items[submenuItem]->action, _items[menuItem]->submenu->items[submenuItem]->text, _cdata);
		}
		return true;
	}

	return false;
}

void MacMenu::enableCommand(int menunum, int action, bool state) {
	if (!_items[menunum]->submenu)
		return;

	for (uint i = 0; i < _items[menunum]->submenu->items.size(); i++)
		if (_items[menunum]->submenu->items[i]->action == action)
			_items[menunum]->submenu->items[i]->enabled = state;

	_contentIsDirty = true;
}

void MacMenu::enableCommand(const char *menuitem, const char *menuaction, bool state) {
	uint menunum = 0;

	while (menunum < _items.size()) {
		assert(!_items[menunum]->unicode);
		if (_items[menunum]->text.equalsIgnoreCase(menuitem))
			break;
		else
			menunum++;
	}
	if (menunum == _items.size())
		return;

	if (_items[menunum]->submenu != nullptr)
		for (uint i = 0; i < _items[menunum]->submenu->items.size(); i++) {
			assert(!_items[menunum]->submenu->items[i]->unicode);
			if (_items[menunum]->submenu->items[i]->text.equalsIgnoreCase(menuaction))
				_items[menunum]->submenu->items[i]->enabled = state;
		}

	_contentIsDirty = true;
}

void MacMenu::enableCommand(const Common::U32String &menuitem, const Common::U32String &menuaction, bool state) {
	uint menunum = 0;

	while (menunum < _items.size()) {
		assert(_items[menunum]->unicode);
		if (_items[menunum]->unicodeText.equals(menuitem))
			break;
		else
			menunum++;
	}
	if (menunum == _items.size())
		return;

	if (_items[menunum]->submenu != nullptr)
		for (uint i = 0; i < _items[menunum]->submenu->items.size(); i++) {
			assert(_items[menunum]->submenu->items[i]->unicode);
			if (_items[menunum]->submenu->items[i]->unicodeText.equals(menuaction))
				_items[menunum]->submenu->items[i]->enabled = state;
		}

	_contentIsDirty = true;
}

void MacMenu::enableAllMenus() {
	for (uint i = 0; i < _items.size(); i++)
		if (_items[i]->submenu != nullptr)
			_items[i]->submenu->enableAllItems();

	_contentIsDirty = true;
}

void MacMenu::disableAllMenus() {
	for (uint i = 1; i < _items.size(); i++) // Leave About menu on
		if (_items[i]->submenu != nullptr)
			for (uint j = 0; j < _items[i]->submenu->items.size(); j++)
				_items[i]->submenu->items[j]->enabled = false;

	_contentIsDirty = true;
}

void MacMenu::eventLoop() {
	_contentIsDirty = true;

	while (_active) {
		Common::Event event;

		while (g_system->getEventManager()->pollEvent(event)) {
			processEvent(event);

			draw(_wm->_screen);
		}

		if (_active) {
			draw(_wm->_screen);	// It can scroll
			g_system->updateScreen();
			g_system->delayMillis(10);
		}
	}
}

} // End of namespace Graphics
