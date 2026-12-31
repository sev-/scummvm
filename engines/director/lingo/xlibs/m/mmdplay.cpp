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
 * L-ZONE (Windows 3.1)
 *
 *************************************/

/*
 * The player of "L-ZONE" for Windows 3.1, which is not from Macromedia. It does not run the handlers of the movies,
 * but has its own commands with the same names. The movies for the Macintosh have them for the XCMD QTMovie.
 *
 * vidTest "file", "x,y"        opens an AVI file. It is not visible yet
 * vidTest2 "file", "x,y"       the same
 * playMovie                    plays it and waits for the end
 * playMovie endTime, "label"   the same, then goes to the label. The time is ignored
 * playMovie2                   plays it again and again, until the mouse is clicked
 * exitMovie                    closes it
 * goNext "label", "label2"     goes to the first label and keeps the second one
 * goTwo                        goes to the label which goNext has kept
 *
 * Not done: no sound of the score starts between vidTest and the next command.
 */

#include "common/events.h"

#include "graphics/macgui/macwindow.h"

#include "video/avi_decoder.h"

#include "director/director.h"
#include "director/movie.h"
#include "director/score.h"
#include "director/sound.h"
#include "director/util.h"
#include "director/window.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/xlibs/m/mmdplay.h"
#include "director/lingo/xlibs/q/qtmovie.h"


namespace Director {

const char *const MMDPlay::xlibName = "MMDPlay";
const XlibFileDesc MMDPlay::fileNames[] = {
	{ "MMDPlay",	nullptr },
	{ nullptr,		nullptr },
};

static const BuiltinProto builtins[] = {
	{ "vidTest",	MMDPlay::m_vidTest,		2, 2, 300, CBLTIN },
	{ "vidTest2",	MMDPlay::m_vidTest,		2, 2, 300, CBLTIN },
	{ "playMovie",	MMDPlay::m_playMovie,	-1, 0, 300, CBLTIN },
	{ "playMovie2",	MMDPlay::m_playMovie2,	-1, 0, 300, CBLTIN },
	{ "exitMovie",	MMDPlay::m_exitMovie,	0, 0, 300, CBLTIN },
	{ "goNext",		MMDPlay::m_goNext,		2, 2, 300, CBLTIN },
	{ "goTwo",		MMDPlay::m_goTwo,		0, 0, 300, CBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

static Video::AVIDecoder *openVideo = nullptr;
static Common::Point videoPosition;
static char secondLabel[256];

void MMDPlay::open(ObjectType type, const Common::Path &path) {
	g_lingo->initBuiltIns(builtins);
}

static void closeVideo() {
	delete openVideo;
	openVideo = nullptr;
}

void MMDPlay::close(ObjectType type) {
	g_lingo->cleanupBuiltIns(builtins);
	closeVideo();
	secondLabel[0] = 0;
}

bool MMDPlay::hasHandler(const Common::String &name) {
	for (const BuiltinProto *it = builtins; it->name; it++) {
		if (name.equalsIgnoreCase(it->name))
			return true;
	}
	return false;
}

// The first frame, if there is no such label
static void goToLabel(Common::String label) {
	Datum frame(MAX<int>(g_director->getCurrentMovie()->getScore()->getLabel(label), 1)), movie;
	g_lingo->func_goto(frame, movie, true);
}

static bool isMovie(const char *name) {
	return g_director->getCurrentMovie()->getMacName().equalsIgnoreCase(name);
}

static void playVideo(bool isLooping) {
	if (!openVideo)
		return;

	Window *stage = g_director->getStage();
	Video::AVIDecoder &video = *openVideo;
	const Common::Rect rect(videoPosition, video.getWidth(), video.getHeight());

	// The player knows these movies by their names
	const bool endsWithClick = isLooping || isMovie("map-map") || isMovie("MAP-TOP") || isMovie("Tank.B-2");
	isLooping |= isMovie("MAP-TOP") || isMovie("Tank.B-2");

	// The sounds of the movie and the one of the video cannot play at the same time
	DirectorSound *sound = g_director->getCurrentWindow()->getSoundManager();
	if (video.getAudioTrackCount() > 0)
		sound->stopSound();
	if (!video.isPlaying())
		video.start();

	bool isDone = false, isClicked = false;
	while (!isDone && !isClicked) {
		if (video.endOfVideo()) {
			if (!isLooping)
				break;

			video.rewind();
		}

		Common::Event event;
		while (g_director->pollEvent(event)) {
			if (event.type == Common::EVENT_QUIT) {
				g_director->processEventQUIT();
				isDone = true;
			} else if (event.type == Common::EVENT_LBUTTONUP && endsWithClick && video.getTime() > 0) {
				isClicked = true;
			} else if (event.type != Common::EVENT_LBUTTONDOWN && event.type != Common::EVENT_LBUTTONUP) {
				g_director->_wm->processEvent(event);
			}
		}

		if (!isDone && !isClicked && video.needsUpdate())
			QTMovie::showFrame(video, stage, rect);
		g_director->draw();
		g_director->delayMillis(10);
	}

	sound->stopSound();
	if (isClicked)
		closeVideo();
	stage->render(true);
}

void MMDPlay::m_vidTest(int nargs) {
	const Common::String position = g_lingo->pop().asString();
	const Common::String file = g_lingo->pop().asString();

	closeVideo();
	int x = 0, y = 0;
	if (sscanf(position.c_str(), "%d,%d", &x, &y) != 2)
		warning("MMDPlay: Wrong position '%s'", position.c_str());
	videoPosition = Common::Point(x, y);

	const Common::Path path = findPath(file);
	openVideo = new Video::AVIDecoder();
	if (path.empty() || !openVideo->loadFile(path)) {
		warning("MMDPlay: Cannot open the video '%s'", file.c_str());
		closeVideo();
	} else if (g_director->_pixelformat.bytesPerPixel == 1) {
		openVideo->setDitheringPalette(g_director->getPalette());
	}
}

void MMDPlay::m_playMovie(int nargs) {
	Common::String label;
	if (nargs > 1)
		label = g_lingo->pop().asString();
	g_lingo->dropStack(nargs > 1 ? nargs - 1 : nargs);

	playVideo(false);
	if (nargs > 1)
		goToLabel(label);
}

void MMDPlay::m_playMovie2(int nargs) {
	g_lingo->dropStack(nargs);
	playVideo(true);
}

void MMDPlay::m_exitMovie(int nargs) {
	closeVideo();
}

void MMDPlay::m_goNext(int nargs) {
	Common::strlcpy(secondLabel, g_lingo->pop().asString().c_str(), sizeof(secondLabel));
	goToLabel(g_lingo->pop().asString());
}

void MMDPlay::m_goTwo(int nargs) {
	goToLabel(secondLabel);
}

} // End of namespace Director
