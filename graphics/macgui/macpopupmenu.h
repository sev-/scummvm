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

#ifndef GRAPHICS_MACGUI_MACPOPUPMENU_H
#define GRAPHICS_MACGUI_MACPOPUPMENU_H

#include "graphics/macgui/macmenu.h"

namespace Graphics {

/** A menu of System 7 which opens at any place, while the mouse button is down. It can have submenus. */
class MacPopUp : public MacMenu {
public:
	/** @param items In the format of the Menu Manager, separated by semicolons or returns */
	MacPopUp(MacWindowManager *wm, const Common::String &items);

	void appendItems(const Common::String &items);
	/** The items are counted from 1. Returns nullptr if there is none. */
	MacMenuItem *getItem(int item) const;
	MacMenuSubMenu *getMenu() const { return _items[0]->submenu; }

	/** Use this font and these colors for the items. The selected one has the colors exchanged. */
	void setStyle(const MacFont &font, uint32 textColor, uint32 backColor);
	/** Like in Windows, the menu stays open if the button is released and no item is selected. */
	void setStaysOpen(bool enable) { _staysOpen = enable; }

	/**
	 * Show the menu until the button is released.
	 * @param item	The one which is placed at this position, 0 for the first one
	 * @return The selected item, 0 if there is none. See getSelection() for those of submenus
	 */
	int run(int x, int y, int item);
	/** The selected item, after the items of the menus which contain it. Empty if there is none. */
	const Common::Array<int> &getSelection() const { return _selection; }

private:
	bool place(int x, int y, int item);
	bool contains(const Common::Point &pos) const;
	void drawPopUp();

	ManagedSurface _background;
	Common::Array<int> _selection;
	bool _staysOpen = false;
};

} // End of namespace Graphics
#endif
