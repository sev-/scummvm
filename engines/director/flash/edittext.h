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

#ifndef DIRECTOR_FLASH_EDITTEXT_H
#define DIRECTOR_FLASH_EDITTEXT_H

#include "common/ustr.h"

#include "director/flash/movie.h"

namespace Director {

namespace Flash {

// A text in a movie which scripts can change
class TextField {
public:
	TextField(const Movie &movie, const EditText &style);

	void setText(const Common::U32String &text);	// All with the format of new texts
	void setHTML(const Common::U32String &html);
	const Common::U32String &getText() const { return _text; }
	Common::U32String getHTML() const;

	const TextFormat &getFormat(uint pos) const { return pos < _formats.size() ? _formats[pos] : _newFormat; }
	void setFormat(uint pos, const TextFormat &format) { _formats[pos] = format; _isChanged = true; }
	void replace(uint start, uint end, const Common::U32String &text);

	// Everything below is in twips, from the top left of the matrix
	void layout();
	const Common::Rect32 &getBounds() { layout(); return _bounds; }
	void setSize(int width, int height);
	Common::Array<TextRun> getVisibleRuns();	// Only the lines and letters which fit into the box
	Common::Point32 getOffset();		// Of the texts, it can be scrolled
	int getTextWidth() { layout(); return _textWidth; }
	int getTextHeight() { layout(); return _textHeight; }
	int getLineCount() { layout(); return _lines.size(); }
	int getBottomLine();				// The last one which can be seen, from 1
	int getMaxScroll();

	// Somebody types, or selects letters. The selection is between the anchor and the caret
	void select(int anchor, int caret);	// Scrolls to the caret
	void selectWord(uint position);
	uint getSelectionStart() const { return MIN(_anchor, _caret); }
	uint getSelectionEnd() const { return MAX(_anchor, _caret); }
	uint getCaretAt(const Common::Point32 &place);
	bool isLinkAt(const Common::Point32 &place);
	uint getNextWord(uint position, bool isForward) const;
	uint getNextLine(uint position, int lines);	// The same column there
	uint getLineStart(uint position) { const uint line = findLine(position); return line < _lines.size() ? _lines[line].start : 0; }
	uint getLineEnd(uint position);
	void type(const Common::U32String &text, const Common::U32String *allowed, bool isOverwriting);	// As much as there is room for
	Common::Array<Common::Rect32> getSelection();	// Its letters, or the caret without a width. Relative to getOffset()

	static const int kMargin = 2 * 20;	// On each side

	EditText _style;		// What changes needs _isChanged
	TextFormat _newFormat;
	int _scroll = 1;		// The first line, from 1
	int _sideScroll = 0;
	uint _anchor = 0, _caret = 0;
	bool _isChanged = true;

private:
	struct Line {
		int top, height, ascent, descent;
		uint start, end;	// Of its letters
		int left;
	};

	void measure(const TextFormat &format, int &ascent, int &descent) const;	// Makes them bigger
	uint skip(uint position, bool isForward, bool isWord) const;
	uint findLine(uint position);
	int getPlace(uint line, uint position) const;	// From the left
	int getMaxSideScroll() const;
	void showCaret();

	bool _isMade = false;
	const Movie &_movie;
	Common::U32String _text;
	Common::Array<TextFormat> _formats;	// For each letter
	Common::Rect32 _bounds;
	Common::Array<TextRun> _runs;
	Common::Array<Line> _lines;		// One of them also without a text
	Common::Array<int> _widths;		// Of each letter
	int _textWidth = 0, _textHeight = 0;
};

} // End of namespace Flash

} // End of namespace Director

#endif
