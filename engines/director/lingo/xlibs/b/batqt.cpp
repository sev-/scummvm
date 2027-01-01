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

/*************************************
 *
 * USED IN:
 * Discovery Channel Multimedia preview
 * teamxtreme1-win
 * teamxtreme2-win
 *
 *************************************/

/*
 * -- BatQt quicktime factory. 9Aug94 RNB
 * BatQt
 * I      mNew                    --Creates a new instance of the XObject
 * X      mDispose                --Disposes of XObject instance
 * S      mName                   --Returns the XObject name
 * I      mStatus                 --Returns an integer status code
 * SI     mError, code            --Returns an error string
 * S      mLastError              --Returns last error string
 * ISI    mOpen                   --Opens the specified movie
 * IIIS   mPlay                   --Play the movie, after setting parms
 * I      mStop                   --Stop the movie
 * S      mGetTimeRange           --Gets the current time range
 * S      mGetMovieBox            --Gets the current bounds box of the movie
 * I      mGetTime                --Gets the current time of the movie
 * SI     mSetTime                --Sets the current time of the movie
 * SI     mSetVolume              --Sets the volume of the movie
 * I      mLength                 --Gets the length of the movie
 * IIIII  mSetMovieBox            --Sets the bounding box of the movie
 * III    mSetTimeRange           -- Sets the active segment of the movie
 * II     mAddCallback            -- Adds a callback for the movie
 * II     mRemoveCallback         -- Removes a callback for the movie
 * I      mResetCallbacks         -- Resets the sent status of the callbacks
 * XS     mSetBatch               -- Applies a set of batch commands
 */

#include "common/system.h"
#include "common/tokenizer.h"
#include "graphics/paletteman.h"
#include "video/qt_decoder.h"
#include "director/director.h"
#include "director/util.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/b/batqt.h"


namespace Director {

// The name is different from the obj filename.
const char *const BatQT::xlibName = "batQT";
const XlibFileDesc BatQT::fileNames[] = {
	{ "batQT",	nullptr },
	{ nullptr,	nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",			BatQT::m_new,			0, 0,	400 },	// D4
	{ "dispose",		BatQT::m_dispose,		1, 1,	400 },	// D4
	{ "name",			BatQT::m_name,			0, 0,	400 },	// D4
	{ "status",			BatQT::m_status,		0, 0,	400 },	// D4
	{ "error",			BatQT::m_error,			1, 1,	400 },	// D4
	{ "lastError",		BatQT::m_lastError,		0, 0,	400 },	// D4
	{ "open",			BatQT::m_open,			2, 2,	400 },	// D4
	{ "play",			BatQT::m_play,			3, 3,	400 },	// D4
	{ "stop",			BatQT::m_stop,			0, 0,	400 },  // D4
	{ "getTimeRange",	BatQT::m_getTimeRange,	0, 0,	400 },  // D4
	{ "getMovieBox",	BatQT::m_getMovieBox,	0, 0,	400 },  // D4
	{ "getTime",		BatQT::m_getTime,		0, 0,	400 },  // D4
	{ "setTime",		BatQT::m_setTime,		1, 1,	400 },  // D4
	{ "setVolume",		BatQT::m_setVolume,		1, 1,	400 },  // D4
	{ "length",			BatQT::m_length,		0, 0,	400 },  // D4
	{ "setMovieBox",	BatQT::m_setMovieBox,	4, 4,	400 },  // D4
	{ "setTimeRange",	BatQT::m_setTimeRange,	2, 2,	400 },  // D4
	{ "addCallback",	BatQT::m_addCallback,	1, 1,	400 },  // D4
	{ "removeCallback",	BatQT::m_removeCallback,1, 1,	400 },  // D4
	{ "resetCallbacks",	BatQT::m_resetCallbacks,0, 0,	400 },  // D4
	{ "setBatch",		BatQT::m_setBatch,		1, 1,	400 },  // D4
	{ nullptr, nullptr, 0, 0, 0 }
};

void BatQT::open(ObjectType type, const Common::Path &path) {
	if (type == kXObj) {
		BatQTXObject::initMethods(xlibMethods);
		BatQTXObject *xobj = new BatQTXObject(kXObj);
		g_lingo->exposeXObject(xlibName, xobj);
	}
}

void BatQT::close(ObjectType type) {
	if (type == kXObj) {
		BatQTXObject::cleanupMethods();
		g_lingo->_globalvars[xlibName] = Datum();
	}
}


BatQTXObject::BatQTXObject(ObjectType ObjectType) : Object<BatQTXObject>("BatQt") {
	_objType = ObjectType;
	_video = nullptr;
}

BatQTXObject::~BatQTXObject() {
	if (_video) {
		delete _video;
		_video = nullptr;
	}
}

static BatQTXObject *getMe() {
	return static_cast<BatQTXObject *>(g_lingo->_state->me.u.obj);
}

// Times are counted in units of the movie
uint32 BatQTXObject::getLength() const {
	return _video ? _video->getDuration().totalNumberOfFrames() : 0;
}

uint32 BatQTXObject::getTime() const {
	if (!_video)
		return 0;
	if (_video->endOfVideo())
		return getLength();
	return MIN<uint32>(Audio::Timestamp(_video->getTime(), _video->getDuration().framerate()).totalNumberOfFrames(), getLength());
}

void BatQTXObject::setTime(int time) {
	if (!_video)
		return;
	_video->seek(Audio::Timestamp(0, CLIP<int>(time, 0, getLength()), _video->getDuration().framerate()));
	drawFrame();
}

void BatQTXObject::drawFrame() {
	if (!_video || !_video->needsUpdate())
		return;

	const Graphics::Surface *frame = _video->decodeNextFrame();
	if (!frame || _movieBox.isEmpty())
		return;

	Graphics::Surface *scaled = frame->scale(_movieBox.width(), _movieBox.height(), false);
	drawToScreen(*scaled, _movieBox.left, _movieBox.top, _video->getPalette());
	g_system->updateScreen();
	scaled->free();
	delete scaled;
}

// Commands like "\TIME=600\RECT=0,0,320,240", only the first letter counts
void BatQTXObject::applyBatch(const Common::String &batch) {
	Common::StringTokenizer commands(batch, "\\");
	while (!commands.empty()) {
		const Common::String command = commands.nextToken();
		const uint pos = command.findFirstOf('=');
		Common::StringTokenizer values(pos == Common::String::npos ? "" : command.substr(pos + 1), ",");
		int v[4];
		for (int &value : v)
			value = atoi(values.nextToken().c_str());

		switch (toupper(command.firstChar())) {
		case 'R':
			setMovieBox(v[0], v[1], v[2], v[3]);
			break;
		case 'T':
			setTime(v[0]);
			break;
		case 'V':
			setVolume(v[0]);
			break;
		default:	// Callback, Segment, and E, which resets the callbacks
			warning("STUB: BatQTXObject::applyBatch: '%s'", command.c_str());
			break;
		}
	}
}

void BatQTXObject::setMovieBox(int left, int top, int right, int bottom) {
	_movieBox = Common::Rect(left, top, MAX(left, right), MAX(top, bottom));
}

void BatQTXObject::setVolume(int volume) {
	if (_video)
		_video->setVolume(volume & 0xff);
}

void BatQT::m_new(int nargs) {
	g_lingo->push(g_lingo->_state->me);
}

void BatQT::m_dispose(int nargs) {
	debug(5, "BatQT::m_dispose");
	BatQTXObject *me = static_cast<BatQTXObject *>(g_lingo->_state->me.u.obj);
	if (me->_video) {
		delete me->_video;
		me->_video = nullptr;
	}
}

void BatQT::m_name(int nargs) {
	g_lingo->push(Datum("BatQt"));
}

void BatQT::m_status(int nargs) {
	g_lingo->push(Datum(0));
}

void BatQT::m_error(int nargs) {
	ARGNUMCHECK(1);
	// The texts of the codes 2 and 3 are never given
	const int code = g_lingo->pop().asInt();
	getMe()->_lastError = code == 0 ? "No Error" : code == 1 ? "Memory allocation failure" : "Unknown error";
	g_lingo->push(Datum(getMe()->_lastError));
}

void BatQT::m_lastError(int nargs) {
	g_lingo->push(Datum(getMe()->_lastError));
}

void BatQT::m_open(int nargs) {
	ARGNUMCHECK(2);
	g_lingo->pop(); // Whether the bar of the controller is shown
	Datum path = g_lingo->pop();
	TYPECHECK(path, STRING);

	BatQTXObject *me = getMe();
	delete me->_video;
	me->_video = new Video::QuickTimeDecoder();
	const Common::Path normPath = findPath(path.asString());
	debugC(5, kDebugXObj, "BatQT::m_open: Loading QT file %s", normPath.toString().c_str());

	if (normPath.empty() || !me->_video->loadFile(normPath)) {
		warning("BatQT::m_open: Could not load QT file %s", path.asString().c_str());
		delete me->_video;
		me->_video = nullptr;
		g_lingo->push(Datum(3));
		return;
	}

	me->_movieBox = Common::Rect(me->_video->getWidth(), me->_video->getHeight());

	if (g_director->_pixelformat.bytesPerPixel == 1) {
		// Director supports playing back RGB and paletted video in 256 colour mode.
		// In both cases they are dithered to match the Director palette.
		me->_video->setDitheringPalette(g_director->getPalette());
	}

	g_lingo->push(Datum(0));
}

void BatQT::m_play(int nargs) {
	ARGNUMCHECK(3);
	Datum batch = g_lingo->pop();
	g_lingo->pop(); // Whether the click which ended the film is passed on

	const int waitFor = g_lingo->pop().asInt();
	getMe()->applyBatch(batch.asString());
	if (waitFor)
		warning("STUB: BatQT::m_play: waiting for a click or key (%d)", waitFor);
	if (getMe()->_video)
		getMe()->_video->start();
	else
		warning("BatQT::m_play: No video loaded");

	g_lingo->push(Datum(0));
}

void BatQT::m_stop(int nargs) {
	if (getMe()->_video)
		getMe()->_video->stop();
	else
		warning("BatQT::m_stop: No video loaded");
	g_lingo->push(Datum(0));
}

XOBJSTUB(BatQT::m_getTimeRange, "")

void BatQT::m_getMovieBox(int nargs) {
	const Common::Rect &box = getMe()->_movieBox;
	g_lingo->push(Datum(Common::String::format("%d, %d, %d, %d", box.left, box.top, box.right, box.bottom)));
}

void BatQT::m_getTime(int nargs) {
	// The movies ask for the time again and again, therefore the frames are drawn here
	getMe()->drawFrame();
	g_lingo->push(Datum((int)getMe()->getTime()));
}

void BatQT::m_setTime(int nargs) {
	ARGNUMCHECK(1);
	getMe()->setTime(g_lingo->pop().asInt());
	g_lingo->push(Datum("No error"));
}

void BatQT::m_setVolume(int nargs) {
	ARGNUMCHECK(1);
	const int volume = g_lingo->pop().asInt();
	getMe()->setVolume(volume);
	g_lingo->push(Datum("No Error"));
}

void BatQT::m_length(int nargs) {
	g_lingo->push(Datum((int)getMe()->getLength()));
}

void BatQT::m_setMovieBox(int nargs) {
	ARGNUMCHECK(4);
	const int bottom = g_lingo->pop().asInt();
	const int right = g_lingo->pop().asInt();
	const int top = g_lingo->pop().asInt();
	const int left = g_lingo->pop().asInt();
	getMe()->setMovieBox(left, top, right, bottom);
	g_lingo->push(Datum(0));
}

XOBJSTUB(BatQT::m_setTimeRange, 0)
XOBJSTUB(BatQT::m_addCallback, 0)
XOBJSTUB(BatQT::m_removeCallback, 0)
XOBJSTUB(BatQT::m_resetCallbacks, 0)

void BatQT::m_setBatch(int nargs) {
	ARGNUMCHECK(1);
	getMe()->applyBatch(g_lingo->pop().asString());
}

} // End of namespace Director
