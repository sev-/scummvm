#include <cxxtest/TestSuite.h>

#include "graphics/font.h"

// Each character is ten pixels wide
class WideFont : public Graphics::Font {
public:
	int getFontHeight() const override { return 10; }
	int getMaxCharWidth() const override { return 10; }
	int getCharWidth(uint32 chr) const override { return 10; }
	void drawChar(Graphics::Surface *dst, uint32 chr, int x, int y, uint32 color) const override {}
};

class FontTestSuite : public CxxTest::TestSuite {
public:
	void test_wrap_full_line() {
		WideFont font;
		Common::Array<Common::String> lines;

		// A line can be filled completely
		TS_ASSERT_EQUALS(font.wordWrapText("abcd", 40, lines), 40);
		TS_ASSERT_EQUALS(lines.size(), 1u);

		lines.clear();
		font.wordWrapText("ab cd ef", 50, lines);
		TS_ASSERT_EQUALS(lines.size(), 2u);
		TS_ASSERT_EQUALS(lines[0], "ab cd");
		TS_ASSERT_EQUALS(lines[1], "ef");

		// One pixel less is too narrow
		lines.clear();
		font.wordWrapText("ab cd ef", 49, lines);
		TS_ASSERT_EQUALS(lines.size(), 3u);
		TS_ASSERT_EQUALS(lines[0], "ab");
	}
};
