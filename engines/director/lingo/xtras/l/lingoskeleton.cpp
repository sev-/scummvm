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

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xtras/f/fileio.h"
#include "director/lingo/xtras/l/lingoskeleton.h"

/**************************************************
 *
 * USED IN:
 * Paris, Promenades & Histoire
 *
 **************************************************/

/*
-- xtra LingoSkeleton
new object me, string path
forget object me
getHint object me, any listIn, any listOut

It kept the name of the example which it was made from. getHint learns from the visited
pages in listIn and adds 8 others to listOut which fit to them. The path is the folder of:
- guides.dat: the number of guides, subjects and pages, then the weights of each guide
- dist.dat: the names of pages and subjects, then how far each page is from all others
 */

namespace Director {

const char *const LingoSkeletonXtra::xlibName = "LingoSkeleton";
const XlibFileDesc LingoSkeletonXtra::fileNames[] = {
	{ "LingoSkeleton",	nullptr },
	{ "LNGO",			nullptr },
	{ "LNGO16",			nullptr },
	{ nullptr,			nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",		LingoSkeletonXtra::m_new,		1, 1,	500 },
	{ "forget",		LingoSkeletonXtra::m_forget,	0, 0,	500 },
	{ "getHint",	LingoSkeletonXtra::m_getHint,	2, 2,	500 },
	{ nullptr, nullptr, 0, 0, 0 }
};

static const int kNameLength = 16;
static const uint kHintCount = 8;
static const int kMemory[4] = { 0, 5, 9, 14 };	// Parts of 16 which are kept of the old score

LingoSkeletonXtraObject::LingoSkeletonXtraObject(ObjectType objType) : Object<LingoSkeletonXtraObject>("LingoSkeleton") {
	_objType = objType;
}

bool LingoSkeletonXtraObject::load(const Common::String &folder) {
	Common::Array<byte> guides, data;
	if (!FileIOXtra::readFile(folder + "guides.dat", guides) || !FileIOXtra::readFile(folder + "dist.dat", data) || guides.size() < 6)
		return false;

	const uint guideCount = guides[0], pageCount = READ_BE_UINT32(&guides[2]);
	_subjects = guides[1];
	const uint start = 8 + (pageCount + _subjects) * kNameLength;
	if (!guideCount || !_subjects || !pageCount || pageCount > 0xFFFF || guides.size() < 6 + guideCount * (_subjects + 1) ||
			data.size() < start + ((uint64)pageCount * (pageCount - 1) / 2 * _subjects * 9 + 7) / 8) {
		warning("LingoSkeletonXtraObject::load(): Damaged data in '%s'", folder.c_str());
		return false;
	}

	for (uint i = 0; i < pageCount; i++) {
		const char *name = (const char *)&data[8 + i * kNameLength];
		_names.push_back(Common::String(name, Common::strnlen(name, kNameLength)));
	}

	_distances = Common::Array<byte>(&data[start], data.size() - start);
	_isVisited.resize(pageCount);
	_order.resize(guideCount);
	_fitness.resize(guideCount);
	_guides.resize(guideCount);

	for (uint i = 0; i < guideCount; i++) {
		_guides[i].weights = Common::Array<byte>(&guides[6 + i * (_subjects + 1)], _subjects);
		for (int j = 0; j < 4; j++) {
			_guides[i].scores[j].resize(pageCount);
			_guides[i].pages[j].resize(pageCount);
		}
	}

	return true;
}

int LingoSkeletonXtraObject::getDistance(int page1, int page2, int subject) const {
	if (page1 == page2)
		return 0;
	const uint first = MIN(page1, page2), second = MAX(page1, page2);
	const uint pair = first * (2 * _names.size() - first - 1) / 2 + second - first - 1;
	const uint bit = (pair * _subjects + subject) * 9;
	return READ_BE_UINT16(&_distances[bit / 8]) >> (7 - bit % 8) & 0x1FF;
}

// How late the visited page comes, so the smallest is the best
int LingoSkeletonXtraObject::getFitness(const Guide &guide) const {
	if (guide.isNew)
		return _names.size();

	int sum = 0;
	for (const auto &pages : guide.pages)
		for (uint i = 0; i < pages.size(); i++)
			if (pages[i] == _page)
				sum += i;

	return sum / 4;
}

void LingoSkeletonXtraObject::orderPages(Guide &guide) {
	int weightSum = 0;
	for (byte weight : guide.weights)
		weightSum += weight;

	for (int i = 0; i < 4; i++) {
		Common::Array<int> &scores = guide.scores[i];
		const int memory = guide.isNew ? 0 : kMemory[i];
		for (uint page = 0; page < _names.size(); page++) {
			int distance = 0;
			for (int subject = 0; subject < _subjects; subject++)
				distance += getDistance(_page, page, subject) * guide.weights[subject];
			scores[page] = (memory * scores[page] + (16 - memory) * (511 - distance / MAX(weightSum, 1))) / 16;
			guide.pages[i][page] = page;
		}

		Common::sort(guide.pages[i].begin(), guide.pages[i].end(), [&scores](uint16 a, uint16 b) { return scores[a] > scores[b]; });
		guide.isNew = false;
	}
}

// The worst guide learns from the best ones, and another one tries something new
void LingoSkeletonXtraObject::changeGuides() {
	const Common::Array<byte> &best = _guides[_order[0]].weights, &second = _guides[_order[MIN<uint>(1, _order.size() - 1)]].weights;
	Common::Array<byte> &worst = _guides[_order.back()].weights;
	for (int i = pick(_subjects) + 1; i > 0; i--) {
		const int kind = pick(6), subject = pick(_subjects);
		const byte a = best[subject], b = second[subject];
		switch (kind) {
		case 0:
			worst[subject] = (b & 3) | (a & 12);
			break;
		case 1:
			worst[subject] = (b & 12) | (a & 3);
			break;
		case 2:
		case 4:
			worst[subject] = a & b;
			break;
		default:
			worst[subject] = a | b;
			break;
		}
	}

	const int number = pick(MIN<int>(_subjects, _guides.size()));
	Guide &guide = _guides[number];
	const Common::Array<byte> oldWeights = guide.weights;
	for (int i = pick(_subjects) + 1; i > 0; i--) {
		const int subject = pick(_subjects);
		guide.weights[subject] ^= 1 << pick(4);
	}

	orderPages(guide);
	if (getFitness(guide) > _fitness[number])
		guide.weights = oldWeights;
}

void LingoSkeletonXtraObject::learn(const Common::String &page) {
	if (_names.empty())
		return;

	_page = 0;	// Also for unknown names

	for (uint i = 0; i < _names.size(); i++) {
		if (_names[i] == page) {
			_page = i;
			break;
		}
	}

	_isVisited[_page] = true;

	for (uint i = 0; i < _guides.size(); i++) {
		_order[i] = i;
		_fitness[i] = getFitness(_guides[i]);
	}

	Common::sort(_order.begin(), _order.end(), [this](uint a, uint b) { return _fitness[a] < _fitness[b]; });
	changeGuides();
	for (auto &guide : _guides)
		orderPages(guide);
	_hasLearned = true;
}

// The first half comes from the last page alone, the others also from the pages before it.
// Visited pages only come if there are not enough others
void LingoSkeletonXtraObject::getPages(Common::Array<Common::String> &result) {
	const Guide &guide = _guides[_order[0]];
	Common::Array<bool> isAdded;
	isAdded.resize(_names.size());

	for (int pass = 0; pass < 2; pass++) {
		for (uint i = 0; i < _names.size() && result.size() < kHintCount; i++) {
			const uint page = guide.pages[result.size() / 4][i];
			if (!isAdded[page] && (pass || !_isVisited[page])) {
				isAdded[page] = true;
				result.push_back(_names[page]);
			}
		}
	}
}

void LingoSkeletonXtra::open(ObjectType type, const Common::Path &path) {
	LingoSkeletonXtraObject::initMethods(xlibMethods);
	LingoSkeletonXtraObject *xobj = new LingoSkeletonXtraObject(type);
	if (type == kXtraObj) {
		g_lingo->_openXtras.push_back(xlibName);
		g_lingo->_openXtraObjects.push_back(xobj);
	}
	g_lingo->exposeXObject(xlibName, xobj);
}

void LingoSkeletonXtra::close(ObjectType type) {
	LingoSkeletonXtraObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

void LingoSkeletonXtra::m_new(int nargs) {
	const Common::String folder = g_lingo->pop().asString();
	LingoSkeletonXtraObject *me = static_cast<LingoSkeletonXtraObject *>(g_lingo->_state->me.u.obj);
	if (!me->load(folder))
		warning("LingoSkeletonXtra::m_new(): No data in '%s'", folder.c_str());
	g_lingo->push(g_lingo->_state->me);
}

void LingoSkeletonXtra::m_forget(int nargs) {
	g_lingo->_state->me.u.obj->dispose();
	g_lingo->pushVoid();
}

void LingoSkeletonXtra::m_getHint(int nargs) {
	Datum listOut = g_lingo->pop();
	const Datum listIn = g_lingo->pop();
	g_lingo->pushVoid();
	TYPECHECK(listIn, ARRAY);
	TYPECHECK(listOut, ARRAY);

	LingoSkeletonXtraObject *me = static_cast<LingoSkeletonXtraObject *>(g_lingo->_state->me.u.obj);
	for (const auto &it : listIn.u.farr->arr)
		me->learn(it.asString());
	if (!me->_hasLearned)
		return;

	Common::Array<Common::String> pages;
	me->getPages(pages);
	for (const auto &it : pages)
		listOut.u.farr->arr.push_back(it);
}

} // End of namespace Director
