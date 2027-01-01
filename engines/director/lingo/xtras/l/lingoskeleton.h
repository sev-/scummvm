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

#ifndef DIRECTOR_LINGO_XTRAS_L_LINGOSKELETON_H
#define DIRECTOR_LINGO_XTRAS_L_LINGOSKELETON_H

#include "common/random.h"

namespace Director {

class LingoSkeletonXtraObject : public Object<LingoSkeletonXtraObject> {
public:
	LingoSkeletonXtraObject(ObjectType objType);
	LingoSkeletonXtraObject(const LingoSkeletonXtraObject &old) : Object<LingoSkeletonXtraObject>(old) {}	// Loads its own data

	bool load(const Common::String &folder);
	void learn(const Common::String &page);
	void getPages(Common::Array<Common::String> &result);

	bool _hasLearned = false;

private:
	// Another opinion on which pages belong together. It orders all pages after each visited one
	struct Guide {
		bool isNew = true;
		Common::Array<byte> weights;		// One for each subject, 0 to 15
		Common::Array<int> scores[4];		// By page. The first forgets at once, the last has the longest memory
		Common::Array<uint16> pages[4];		// Best score first
	};

	int pick(int count) { return _random.getRandomNumber(count - 1); }
	int getDistance(int page1, int page2, int subject) const;
	int getFitness(const Guide &guide) const;
	void orderPages(Guide &guide);
	void changeGuides();

	Common::RandomSource _random{"director_guide"};
	Common::Array<Guide> _guides;
	Common::Array<uint> _order;			// Of the guides, the best one first
	Common::Array<int> _fitness;
	Common::Array<Common::String> _names;
	Common::Array<bool> _isVisited;
	Common::Array<byte> _distances;		// 9 bits for each subject of each pair of pages
	int _subjects = 0;
	int _page = 0;
};

namespace LingoSkeletonXtra {

extern const char *const xlibName;
extern const XlibFileDesc fileNames[];

void open(ObjectType type, const Common::Path &path);
void close(ObjectType type);

void m_new(int nargs);
void m_forget(int nargs);
void m_getHint(int nargs);

} // End of namespace LingoSkeletonXtra

} // End of namespace Director

#endif
