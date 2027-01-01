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

#include "director/director.h"
#include "director/movie.h"
#include "director/score.h"
#include "director/window.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-code.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/xlibs/r/rectmove.h"

/**************************************************
 *
 * USED IN:
 * Paris, Promenades & Histoire
 *
 **************************************************/

/*
-- Rct External Factory. 20 Fev 96
Rct
I              mNew                -- Creates a new instance of the XObject
X              mDispose            -- Disposes of XObject instance
S              mName               -- Returns the XObject name
I              mStatus             -- Returns an integer status code
SI             mError, code        -- Returns an error string
S              mLastError          -- Returns last error string
XIIIIO         mMove               -- RectMove fonction
XII            mSetProp            -- UpdateRect fonction

mMove takes a picture of a part of the stage (left, top, right, bottom) and lets the user
drag it until the mouse button is released. The method RctCallBack of the object is called
before the picture is shown, and after each move.
 */

namespace Director {

const char *const RectMoveXObj::xlibName = "Rct";
const XlibFileDesc RectMoveXObj::fileNames[] = {
	{ "RectMove",	nullptr },
	{ nullptr,		nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",		RectMoveXObj::m_new,		0, 0,	400 },
	{ "name",		RectMoveXObj::m_name,		0, 0,	400 },
	{ "status",		RectMoveXObj::m_status,		0, 0,	400 },
	{ "error",		RectMoveXObj::m_error,		1, 1,	400 },
	{ "lastError",	RectMoveXObj::m_lastError,	0, 0,	400 },
	{ "move",		RectMoveXObj::m_move,		5, 5,	400 },
	{ "setProp",	RectMoveXObj::m_setProp,	2, 2,	400 },
	{ nullptr, nullptr, 0, 0, 0 }
};

void RectMoveXObj::open(ObjectType type, const Common::Path &path) {
	RectMoveXObject::initMethods(xlibMethods);
	g_lingo->exposeXObject(xlibName, new RectMoveXObject(type));
}

void RectMoveXObj::close(ObjectType type) {
	RectMoveXObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
}

RectMoveXObject::RectMoveXObject(ObjectType objType) : Object<RectMoveXObject>("Rct") {
	_objType = objType;
}

static RectMoveXObject *getMe() {
	return static_cast<RectMoveXObject *>(g_lingo->_state->me.u.obj);
}

void RectMoveXObj::m_new(int nargs) {
	g_lingo->push(g_lingo->_state->me);
}

void RectMoveXObj::m_name(int nargs) {
	g_lingo->push(Common::String(xlibName));
}

void RectMoveXObj::m_status(int nargs) {
	g_lingo->push(0);
}

// Keeps the text for mLastError, whatever the code is
void RectMoveXObj::m_error(int nargs) {
	const int code = (int16)g_lingo->pop().asInt();
	getMe()->_lastError = code == 0 ? "" : code == 1 ? "Memory allocation failure" : "Unknown error";
	g_lingo->push(getMe()->_lastError);
}

void RectMoveXObj::m_lastError(int nargs) {
	g_lingo->push(getMe()->_lastError);
}

static void callBack(const Datum &object) {
	if (object.type != OBJECT)
		return;

	const Symbol method = object.u.obj->getMethod("RctCallBack");
	if (method.type == VOIDSYM)
		return;

	const int frame = g_lingo->_state->callstack.size();
	g_lingo->push(object);
	LC::call(method, 1, false);
	g_lingo->execute(frame);
}

static Common::Rect getVisibleRect(const Graphics::ManagedSurface &picture, const Common::Point &pos) {
	const Graphics::ManagedSurface *stage = g_director->getStage()->getSurface();
	return Common::Rect(pos.x, pos.y, pos.x + picture.w, pos.y + picture.h).findIntersectingRect(Common::Rect(stage->w, stage->h));
}

static void copyStage(Graphics::ManagedSurface &picture, const Common::Point &pos) {
	const Common::Rect rect = getVisibleRect(picture, pos);
	if (!rect.isEmpty())
		picture.simpleBlitFrom(*g_director->getStage()->getSurface(), rect, Common::Point(rect.left - pos.x, rect.top - pos.y));
}

static void drawPicture(const Graphics::ManagedSurface &picture, const Common::Point &pos) {
	Window *stage = g_director->getStage();
	stage->getSurface()->simpleBlitFrom(picture, pos);
	stage->getMacWindow()->addDirtyRect(getVisibleRect(picture, pos));
	stage->getMacWindow()->setContentDirty(true);
}

static bool isDragging() {
	return g_director->_wm->_mouseDown && g_director->getCurrentMovie()->getScore()->_playState != kPlayStopped;
}

void RectMoveXObj::m_move(int nargs) {
	const Datum object = g_lingo->pop();
	const int bottom = g_lingo->pop().asInt();
	const int right = g_lingo->pop().asInt();
	const int top = g_lingo->pop().asInt();
	const int left = g_lingo->pop().asInt();
	g_lingo->pushVoid();

	Window *stage = g_director->getStage();
	if (right <= left || bottom <= top)
		return;

	Graphics::ManagedSurface picture(right - left, bottom - top, stage->getSurface()->format);
	Graphics::ManagedSurface background(picture.w, picture.h, picture.format);
	Common::Point pos(left, top);
	copyStage(picture, pos);

	callBack(object);
	Common::Point mouse = stage->getMousePos();
	bool isMoved = false;
	while (true) {
		copyStage(background, pos);
		drawPicture(picture, pos);
		if (isMoved)
			callBack(object);

		do {
			g_director->draw();
			g_system->delayMillis(10);
			g_director->processSysEvents();
		} while (isDragging() && stage->getMousePos() == mouse);

		drawPicture(background, pos);
		if (!isDragging())
			break;

		mouse = stage->getMousePos();
		pos = mouse - Common::Point(picture.w / 2, picture.h / 2);
		isMoved = true;
	}

	g_director->draw();
}

// Does nothing in Windows
void RectMoveXObj::m_setProp(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->pushVoid();
}

} // End of namespace Director
