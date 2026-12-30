#include <cxxtest/TestSuite.h>

#include "common/events.h"
#include "engines/engine.h"
#include "graphics/macgui/macmenu.h"
#include "graphics/macgui/macwindowmanager.h"
#include "graphics/managed_surface.h"
#include "../system/null_osystem.h"

// The window manager can pause the engine, but there is none here, and the tests are linked without it
PauseToken::~PauseToken() {}
void PauseToken::clear() {}
PauseToken Engine::pauseEngine() { return PauseToken(); }

// Where System 7 and Mac OS 9 place menus which do not fit on the screen, measured in the real systems with a screen of 640x480.
// The numbers in the comments belong to these systems, the widths depend on the font.
class MacMenuTestSuite : public CxxTest::TestSuite {
	enum {
		kWidth = 640,
		kHeight = 480
	};

	struct Lab {
		Graphics::ManagedSurface screen;
		Graphics::MacWindowManager wm;
		Graphics::MacMenu *menu;

		Lab(uint32 mode) : screen(kWidth, kHeight, Graphics::PixelFormat::createFormatRGBA32()),
				wm(Graphics::kWMModeNoDesktop | Graphics::kWMModeNoCursorOverride | Graphics::kWMModeNoSystemRedraw | mode, nullptr, Common::UNK_LANG, screen.format) {
			wm.setScreen(&screen);
			menu = wm.addMenu();
		}

		// Of a title in a bar with enough place
		int getTitleWidth(const Common::String &title) {
			return wm._fontMan->getFont(Graphics::MacFont(Graphics::kMacFontSystem, 12))->getStringWidth(title) + 13;
		}

		Graphics::MacMenuSubMenu *addTitle(const char *title) {
			menu->addMenuItem(nullptr, title);
			return menu->addSubMenu(nullptr);
		}

		Graphics::MacMenuSubMenu *addNested(Graphics::MacMenuSubMenu *parent, const char *text) {
			menu->addMenuItem(parent, text);
			return menu->addSubMenu(parent);
		}

		void addRows(Graphics::MacMenuSubMenu *submenu, int count) {
			for (int i = 0; i < count; i++)
				menu->addMenuItem(submenu, Common::String::format("Row %d", i + 1));
		}

		void send(Common::EventType type, int x, int y) {
			Common::Event event;
			event.type = type;
			event.mouse = Common::Point(x, y);
			menu->processEvent(event);
		}

		void open(int title) {
			menu->calcDimensions();
			const Common::Rect &r = menu->getMenuItem(title)->bbox;
			send(Common::EVENT_LBUTTONDOWN, r.left + r.width() / 2, 8);
			menu->draw(&screen, true);
		}

		// The pointer goes to this item of the last open menu, whose submenu opens after a moment
		void choose(int item) {
			const Graphics::MacMenuSubMenu *last = menu->_menustack.back();
			send(Common::EVENT_MOUSEMOVE, last->bbox.left + 20, last->bbox.top + 1 + item * 16 - last->scroll + 8);
			wait(120);
		}

		void wait(int milliseconds) {
			for (int i = 0; i < milliseconds; i += 10) {
				g_system->delayMillis(10);
				menu->draw(&screen, true);
			}
		}

		// Without the frame
		Common::Rect getContent(uint level) const {
			Common::Rect r(menu->_menustack[level]->bbox);
			r.grow(-1);
			return r;
		}
	};

	static const uint32 kModes[2];

public:
	void setUp() {
		Common::install_null_g_system();
	}

	void tearDown() {
		Common::uninstall_null_g_system();
	}

	void test_titles_fit() {
		for (uint32 mode : kModes) {
			Lab lab(mode);
			lab.addTitle("One");
			lab.addTitle("Two");
			lab.menu->calcDimensions();

			// 13 pixels from the text of a title to the next one
			const Common::Rect &first = lab.menu->getMenuItem(0)->bbox, &second = lab.menu->getMenuItem(1)->bbox;
			TS_ASSERT_EQUALS(first.right, second.left);
			TS_ASSERT_EQUALS(first.width(), lab.getTitleWidth("One"));
		}
	}

	void test_too_many_titles() {
		for (uint32 mode : kModes) {
			Lab lab(mode);
			for (int i = 0; i < 20; i++)
				lab.menu->addMenuItem(lab.addTitle(Common::String::format("Title %d", i + 1).c_str()), "Item");
			lab.menu->calcDimensions();

			for (int i = 0; i < 20; i++) {
				const Common::Rect &r = lab.menu->getMenuItem(i)->bbox;
				TS_ASSERT_LESS_THAN(r.width(), lab.getTitleWidth(lab.menu->getMenuItem(i)->text));
				TS_ASSERT_EQUALS(r.left, i ? lab.menu->getMenuItem(i - 1)->bbox.right : r.left);
			}

			// Mac OS 9 shortens the texts until all fit, in System 7 they go on under the icons and out of the screen
			TS_ASSERT_EQUALS(lab.menu->getMenuItem(19)->bbox.right < kWidth, (mode & Graphics::kWMModeMacOS9) != 0);

			// Any title can be opened, and its menu is on the screen
			lab.open(9);
			TS_ASSERT_EQUALS(lab.menu->_menustack.size(), 1u);
			TS_ASSERT_EQUALS(lab.menu->_menustack[0], lab.menu->getMenuItem(9)->submenu);
			TS_ASSERT_LESS_THAN(lab.menu->_menustack[0]->bbox.right, kWidth);
		}
	}

	void test_long_title_is_shortened_first() {
		Lab lab(Graphics::kWMModeMacOS9);
		lab.addTitle("One");
		lab.addTitle("AVeryLongTitleWithoutAnySpacesWhichDoesNotFitInTheMenuBarOfTheScreenAtAllBecauseItHasSoManyLettersAndSomeMore");
		lab.addTitle("Two");
		lab.menu->calcDimensions();
		TS_ASSERT_LESS_THAN(lab.menu->getMenuItem(1)->bbox.width(), lab.getTitleWidth(lab.menu->getMenuItem(1)->text) - 100);
		for (int i = 0; i < 3; i += 2)	// These only stand closer
			TS_ASSERT_LESS_THAN_EQUALS(lab.getTitleWidth(lab.menu->getMenuItem(i)->text) - 7, lab.menu->getMenuItem(i)->bbox.width());
		TS_ASSERT_LESS_THAN(lab.menu->getMenuItem(2)->bbox.right, kWidth);
	}

	void test_chain_turns_at_both_edges() {
		for (uint32 mode : kModes) {
			Lab lab(mode);
			Graphics::MacMenuSubMenu *submenu = lab.addTitle("Chain");
			for (int i = 0; i < 6; i++)
				submenu = lab.addNested(submenu, "Go on with the next menu");
			lab.menu->addMenuItem(submenu, "End");

			lab.open(0);
			for (int i = 0; i < 6; i++)
				lab.choose(0);

			// The bar and four more, then an item has only the triangle
			TS_ASSERT_EQUALS(lab.menu->_menustack.size(), 5u);
			bool isLeft = false;
			for (uint i = 1; i < lab.menu->_menustack.size(); i++) {
				const Common::Rect parent = lab.getContent(i - 1), r = lab.getContent(i);
				const int right = parent.right - 4, left = parent.left + 8 - r.width();
				if (isLeft ? left < 8 : right + r.width() + 8 > kWidth)
					isLeft = !isLeft;
				TS_ASSERT_EQUALS(r.left, isLeft ? left : right);
			}
		}
	}

	void test_no_room_at_any_side() {
		const char *kWide = "A text which is so long that there is no room for two of these menus side by side";
		for (uint32 mode : kModes) {
			Lab lab(mode);
			lab.addTitle("One");
			Graphics::MacMenuSubMenu *first = lab.addTitle("Two"), *second = lab.addNested(first, kWide), *third = lab.addNested(second, kWide);
			lab.menu->addMenuItem(third, "End");

			lab.open(1);
			lab.choose(0);
			lab.choose(0);
			TS_ASSERT_EQUALS(lab.menu->_menustack.size(), 3u);
			TS_ASSERT_EQUALS(lab.getContent(1).left, 8);
			TS_ASSERT_LESS_THAN_EQUALS(lab.getContent(2).right, kWidth - 8);
		}
	}

	void test_menu_at_right_edge() {
		for (uint32 mode : kModes) {
			Lab lab(mode);
			lab.addTitle("A title which needs a lot of room in the bar");
			Graphics::MacMenuSubMenu *submenu = lab.addTitle("Last");
			lab.menu->addMenuItem(lab.addNested(submenu, "A long item of a menu near the right edge of the screen"), "A long item, too long for the place beside the other one");

			lab.open(1);
			lab.choose(0);
			TS_ASSERT_EQUALS(lab.getContent(0).right, kWidth - 8);
			TS_ASSERT_EQUALS(lab.menu->_menustack.size(), 2u);
			// The menu of the bar counts as one which goes to the right, also if it was moved
			TS_ASSERT_EQUALS(lab.getContent(1).left, 8);
		}
	}

	void test_no_room_below() {
		for (uint32 mode : kModes) {
			Lab lab(mode);
			Graphics::MacMenuSubMenu *submenu = lab.addTitle("Down");
			lab.addRows(submenu, 23);
			lab.addRows(lab.addNested(submenu, "Short"), 4);
			lab.addRows(lab.addNested(submenu, "Tall"), 20);
			lab.addRows(lab.addNested(submenu, "Too tall"), 50);

			lab.open(0);
			lab.choose(23);
			TS_ASSERT_EQUALS(lab.getContent(1).top, lab.getContent(0).top + 23 * 16);

			lab.menu->_menustack.resize(1);
			lab.choose(24);
			TS_ASSERT_EQUALS(lab.getContent(1).bottom, kHeight - 12);
			TS_ASSERT_EQUALS(lab.getContent(1).height(), 20 * 16);

			lab.menu->_menustack.resize(1);
			lab.choose(25);
			TS_ASSERT_LESS_THAN(lab.getContent(1).bottom, kHeight);
			TS_ASSERT_LESS_THAN(lab.getContent(1).height(), 50 * 16);

			// To the end and back
			const Common::Rect r = lab.getContent(1);
			lab.send(Common::EVENT_MOUSEMOVE, r.left + 20, r.bottom - 1);
			lab.wait(2000);
			TS_ASSERT_EQUALS(lab.menu->_menustack[1]->scroll, 50 * 16 - r.height());
			lab.send(Common::EVENT_MOUSEMOVE, r.left + 20, r.top + 1);
			lab.wait(2000);
			TS_ASSERT_EQUALS(lab.menu->_menustack[1]->scroll, 0);
		}
	}

	void test_long_word() {
		const Common::String kWord = "Donaudampfschifffahrtsgesellschaftskapitaensmuetzenfabrikantenwitwenverein";
		for (uint32 mode : kModes) {
			Lab lab(mode);
			Graphics::MacMenuSubMenu *submenu = lab.addTitle("One");
			lab.menu->addMenuItem(submenu, kWord + kWord + kWord, 0, 0, 'K');
			lab.menu->addMenuItem(lab.addNested(submenu, "Nested"), kWord + kWord + kWord, 0, 0, 0, false, true);

			// Both are cut at the width of the screen
			lab.open(0);
			lab.choose(1);
			TS_ASSERT_EQUALS(lab.menu->_menustack.size(), 2u);
			for (uint i = 0; i < lab.menu->_menustack.size(); i++) {
				TS_ASSERT_EQUALS(lab.getContent(i).width(), kWidth - 16);
				TS_ASSERT_EQUALS(lab.getContent(i).left, 8);
			}
		}
	}
};

const uint32 MacMenuTestSuite::kModes[2] = { 0, Graphics::kWMModeMacOS9 };
