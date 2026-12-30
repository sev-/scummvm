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

#ifndef GRAPHICS_MACGUI_MACMENU_H
#define GRAPHICS_MACGUI_MACMENU_H

#include "common/str-array.h"
#include "graphics/macgui/macfontmanager.h"
#include "graphics/macgui/macwindow.h"
#include "graphics/font.h"

namespace Common {
class U32String;
class MacResManager;
class PEResources;
}

namespace Graphics {

struct MacMenuItem;
struct MacMenuSubMenu;
typedef Common::Array<MacMenuItem *> ItemArray;

struct MacMenuSubMenu {
	ItemArray items;
	Common::Rect bbox;		// With the frame
	int highlight;
	int scroll;				// Distance from the first item to the visible part. Negative if there is free space above it
	bool opensLeft;			// The submenus go on in this direction

	MacMenuSubMenu() : highlight(-1), scroll(0), opensLeft(false) {}

	~MacMenuSubMenu();

	void enableAllItems();

};

struct MacMenuItem {
	Common::String text;
	Common::U32String unicodeText;
	bool unicode;
	int action;
	int style;
	char shortcut;
	int shortcutPos;
	bool enabled;
	bool checked;
	int checkSymbol;
	uint16 iconId = 0;				// Has its place in the menu even if there is no such icon
	Common::Array<uint32> icon;		// The 32 rows of the ICON resource iconId, for the engine to fill
	Common::Rect bbox;

	MacMenuSubMenu *submenu;

	MacMenuItem(const Common::String &t, int a = -1, int s = 0, char sh = 0, int sp = -1, bool e = true, bool c = false, int cs = 0) :
			text(t), unicode(false), action(a), style(s), shortcut(sh),
			shortcutPos(sp), enabled(e), submenu(nullptr), checked(c), checkSymbol(cs) {}
	MacMenuItem(const Common::U32String &t, int a = -1, int s = 0, char sh = 0, int sp = -1, bool e = true, bool c = false, int cs = 0) :
			unicodeText(t), unicode(true), action(a), style(s), shortcut(sh),
			shortcutPos(sp), enabled(e), submenu(nullptr), checked(c), checkSymbol(cs) {}

	~MacMenuItem() {
		if (submenu)
			delete submenu;
	}
};

struct MacMenuData {
	int menunum;
	const char *title;
	int action;
	byte shortcut;
	bool enabled;
};

enum {
	kMenuAcceleratorWidth = 24,	// The same for all letters
	kMenuIconSize = 32,
	kMenuIconText = 36,			// From the icon to the text
	kMenuIconHeight = 34
};

class MacMenu : public BaseMacWindow {
public:
	MacMenu(int id, const Common::Rect &bounds, MacWindowManager *wm);
	~MacMenu();

	ManagedSurface *getBorderSurface() override { return nullptr; }
	const Common::Rect &getInnerDimensions() override { return _dims; }
	bool isDirty() override { return _contentIsDirty || _dimensionsDirty; }

	static const char kMenuLiteral = '\x01';	// The next character belongs to the text of the item
	static Common::StringArray *readMenuFromResource(Common::SeekableReadStream *res);
	static MacMenu *createMenuFromPEexe(Common::PEResources *exe, MacWindowManager *wm);

	Common::CodePage getMenuEncoding() const;
	void setAlignment(Graphics::TextAlign align);

	void setCommandsCallback(void (*callback)(int, Common::String &, void *), void *data) { _ccallback = callback; _cdata = data; }
	void setCommandsCallback(void (*callback)(int, Common::U32String &, void *), void *data) { _unicodeccallback = callback; _cdata = data; }

	void addStaticMenus(const MacMenuData *data);
	void calcDimensions();
	void resize(int width, int height);

	int numberOfMenus();
	int numberOfMenuItems(MacMenuItem *menu);

	MacMenuItem *getMenuItem(int menuId);
	MacMenuItem *getMenuItem(const Common::String &menuId);
	MacMenuItem *getSubMenuItem(MacMenuItem *menu, int itemId);
	MacMenuItem *getSubMenuItem(MacMenuItem *menu, const Common::String &itemId);

	MacMenuSubMenu *addSubMenu(MacMenuSubMenu *submenu, int index = -1);
	int addMenuItem(MacMenuSubMenu *submenu, const Common::String &text, int action = -1, int style = 0, char shortcut = 0, bool enabled = true, bool checked = false);
	int addMenuItem(MacMenuSubMenu *submenu, const Common::U32String &text, int action = 0, int style = 0, char shortcut = 0, bool enabled = true, bool checked = false);
	void insertMenuItem(MacMenuSubMenu *submenu, const Common::String &text, uint pos, int action = -1, int style = 0, char shortcut = 0, bool enabled = true, bool checked = false);
	void insertMenuItem(MacMenuSubMenu *submenu, const Common::U32String &text, uint pos, int action = 0, int style = 0, char shortcut = 0, bool enabled = true, bool checked = false);
	void removeMenuItem(MacMenuSubMenu *submenu, uint pos);
	void loadMenuResource(Common::MacResManager *resFork, uint16 id);
	void loadMenuBarResource(Common::MacResManager *resFork, uint16 id);
	/**
	 * Adds items separated by semicolons or returns like the Menu Manager. Their marks count anywhere in the text:
	 * ( disables the item, /X is its key, <X a style, !X the character in front of it, ^X the number of its icon.
	 */
	void appendMarkedItems(MacMenuSubMenu *submenu, const Common::String &items, int commandId = 0);
	void createSubMenuFromString(int id, const char *string, int commandId);
	void clearSubMenu(int id);

	MacMenuSubMenu *getSubmenu(MacMenuSubMenu *submenu, int index);

	bool draw(ManagedSurface *g, bool forceRedraw = false) override;
	void eventLoop();
	bool mouseClick(int x, int y);
	bool draw(bool forceRedraw = false) override { return false; }
	void blit(ManagedSurface *g, Common::Rect &dest) override {}

	bool processEvent(Common::Event &event) override;

	void enableCommand(int menunum, int action, bool state);
	void enableCommand(const char *menuitem, const char *menuaction, bool state);
	void enableCommand(const Common::U32String &menuitem, const Common::U32String &menuaction, bool state);
	void enableAllMenus();
	void disableAllMenus();

	bool isVisible() { return _isVisible; }
	void setVisible(bool visible, bool silent = false) override { _isVisible = visible; _contentIsDirty = true; }

	void setFont(uint16 fontID, uint16 fontSize);

	void printMenu(int level = 0, MacMenuSubMenu *submenu = nullptr);

	virtual void closeMenu();

	bool checkIntersects(Common::Rect &rect);

	// macmenuItem operations
	void setCheckMark(MacMenuItem *menuItem, bool checkMark);
	bool getCheckMark(MacMenuItem *menuItem);

	void setEnabled(MacMenuItem *menuItem, bool enabled);
	bool getEnabled(MacMenuItem *menuItem);

	void setName(MacMenuItem *menuItem, const Common::String &name);
	Common::String getName(MacMenuItem *menuItem);

	void setAction(MacMenuItem *menuItem, int actionId);
	int getAction(MacMenuItem *menuItem);

	int getLastSelectedMenuItem() { return _lastActiveItem; };
	int getLastSelectedSubmenuItem() { return _lastActiveSubItem; };
	void getMenuShortCut(uint16 key, int &menuItem, int &submenuItem);

	/**
	 * Draw disabled items and separators in gray like a Mac with colors. Without a gray in the palette they get a pattern.
	 *
	 * @param hasGrayTitles	The same for the closed titles of the bar. The system keeps their pixels: a program
	 *						which draws the bar before it sets a palette with a gray has a pattern there.
	 */
	void setGrayItems(bool enable, bool hasGrayTitles = false) { _hasGrayItems = enable; _hasGrayTitles = hasGrayTitles; }

	void setOverlayDirty(bool dirty) { _overlayDirty = dirty; _contentIsDirty |= dirty; }

	Common::Array<MacMenuSubMenu *> _menustack;

protected:
	Common::Rect _bbox;
	ItemArray _items;
	bool _isVisible;
	bool _dimensionsDirty;
	bool _overlayDirty;
	int _menuDropdownItemHeight;

	int _activeItem;

	bool _hasStyle = false;		// The items have their own font and colors
	MacFont _itemFont;
	uint32 _textColor = 0;
	uint32 _backColor = 0;

	void setLook(bool isWin95, bool isMacOS9);
	void sizeSubMenu(MacMenuSubMenu *menu);
	void moveMenu(MacMenuSubMenu *menu, int left, int top) const;	// The inner side of the frame
	void closeSubMenus(uint count = 0);
	/** @return True if something has changed */
	bool selectItem(const Common::Point &pos);
	bool openSubMenu();
	bool scrollMenu();
	void drawMenu(ManagedSurface *dst, const MacMenuSubMenu *menu, bool isEnabled);

	static Common::Rect getContent(const MacMenuSubMenu *menu);	// Without the frame
	int getItemHeight(const MacMenuItem *item) const;
	int getItemsHeight(const MacMenuSubMenu *menu, uint count) const;

private:
	struct Colors {
		uint32 face, light, dark;		// The light and dark edges are inside of the frame
	};

	TextAlign _align;
	int _textLeft;		// These are distances from the inner sides of the frame
	int _textRight;
	int _keyRight;
	int _arrowRight;
	bool _isWin95Look;
	bool _isMacOS9Look;
	bool _hasGrayItems = false;
	bool _hasGrayTitles = false;
	bool _hasNarrowTitles = false;

private:
	bool checkCallback(bool unicode = false);
	void processTabs();
	void processSubmenuTabs(MacMenuSubMenu *submenu);

	const Font *getMenuFont(int slant = kMacFontRegular) const;
	const Font *getItemFont(int style) const;
	const Common::String getAcceleratorString(const MacMenuItem *item, const char *prefix) const;
	int getItemAt(const MacMenuSubMenu *menu, int y) const;	// -1 if there is none to select
	int calcSubMenuWidth(const MacMenuSubMenu *menu) const;
	int getTitleSpacing(const MacMenuItem *title) const;
	Common::Array<int> calcTitleWidths() const;
	bool fitsInBar(const Common::Array<int> &widths) const;
	Common::String shortenText(const Font *font, const Common::String &text, int width) const;
	void placeMenu(const MacMenuItem *title);
	void placeSubMenu(MacMenuSubMenu *menu, const MacMenuSubMenu *parent);

	bool hasGray() const;
	bool hasMacOS9Colors() const;
	Colors getMenuColors() const;
	Colors getSelectionColors() const;
	void drawBar();
	void drawTitle(const MacMenuItem *title, bool isOpen);
	bool drawApple(int x, int y, uint32 color, bool isEnabled);
	void drawFace(ManagedSurface *s, const Common::Rect &r, const Colors &colors) const;
	void drawItem(ManagedSurface *s, const MacMenuItem *item, const Common::Rect &r, bool isSelected, bool isEnabled, bool isOddPattern) const;
	void drawIcon(ManagedSurface *s, const MacMenuItem *item, int x, int y, uint32 color, bool isFilled) const;
	void drawScrollArrow(ManagedSurface *s, bool up) const;
	void saySelection();

	bool keyEvent(Common::Event &event);
	bool mouseRelease(int x, int y);
	bool mouseMove(int x, int y);

	bool processMenuShortCut(uint16 ascii);

	bool contains(int x, int y);

	MacMenuItem *findMenuItem(const Common::String &menuId, const Common::String &itemId);
	MacMenuItem *findMenuItem(int menuId, int itemId);


	uint16 _fontID;
	uint16 _fontSize;
	const Font *_font;
	mutable Font *_loadedFont;

	int _lastActiveItem;
	int _lastActiveSubItem;

	Common::Point _mousePos;
	uint32 _submenuTime = 0;
	uint32 _nextScroll = 0;

	void (*_ccallback)(int action, Common::String &text, void *data);
	void (*_unicodeccallback)(int action, Common::U32String &text, void *data);
	void *_cdata;
};

} // End of namespace Graphics

#endif
