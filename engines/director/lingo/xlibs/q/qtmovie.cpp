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
 * L-Zone (Mac II)
 *
 *************************************/

/*
 * QTMovie OpenMovie, windowType, fileName, location, options...
 *    returns the ID of the movie, or "Error: ..."
 *    windowType: number, Direct, Plain, Document, Dialog, AltDialog, Windoid, TallWindoid, MovieWDEF
 *    location: a point, a rect, or card, main, largest, deepest
 *    options: Loop, CloseOnFinish, LoadIntoRAM, Mute, ShowPoster, NoController, Paused, ShowPreview, Palindrome,
 *        SeeAllFrames, Invisible, DontPaintWhite, Badge, FastIdle, CmdKeyDraggable, BorderWidth n, ClipTo rect, DirectWindow name
 * QTMovie Direct, movieID, Idle | Play | Pause | Reverse | StepFwd | StepRev | Dispose | CopyFrame | ShowPoster ...
 * QTMovie Direct, movieID, Get, property
 * QTMovie Direct, movieID, Set, property, value
 *
 * A movie of the type Direct is drawn on the stage. It gets time for a new frame only with Idle, and the first
 * Idle starts it.
 */

#include "common/macresman.h"

#include "graphics/macgui/macwindow.h"

#include "video/qt_decoder.h"

#include "director/director.h"
#include "director/util.h"
#include "director/window.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/q/qtmovie.h"


namespace Director {

const char *const QTMovie::xlibName = "QTMovie";
const XlibFileDesc QTMovie::fileNames[] = {
	{ "QTMovie",	nullptr },
	{ nullptr,		nullptr },
};

static const BuiltinProto builtins[] = {
	{ "QTMovie", QTMovie::m_qtmovie, -1, 0, 300, HBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

// What the file says about how to show the movie
struct QTMovieHeader {
	int preferredRate = 0x10000;	// 16.16
	int volume = 256;
	int posterTime = 0;
};

struct OpenQTMovie {
	Common::ScopedPtr<Video::VideoDecoder> video;
	Common::Path path;
	QTMovieHeader header;
	Common::Rect rect;
	Common::Rect clip;				// Empty: no clipping
	int scale = 600;				// Units of a second
	int preferredRate = 0x10000;
	int volume = 256;				// Negative while it is muted
	bool isLooping = false;
	bool isPalindrome = false;
	bool isPaused = false;			// Until the first Idle
	bool hadIdle = false;
	bool closesOnFinish = false;
	bool seesAllFrames = false;
	Common::StringMap properties;	// The ones which are only kept

	int toUnits(const Audio::Timestamp &time) const { return time.convertToFramerate(scale).totalNumberOfFrames(); }
	Audio::Timestamp toTime(int units) const { return Audio::Timestamp(0, CLIP(units, 0, toUnits(video->getDuration())), scale); }
};

typedef Common::HashMap<int, Common::SharedPtr<OpenQTMovie> > OpenQTMovies;
static OpenQTMovies *openMovies = nullptr;
static int lastMovieId = 0;

void QTMovie::open(ObjectType type, const Common::Path &path) {
	g_lingo->initBuiltIns(builtins);
	if (!openMovies)
		openMovies = new OpenQTMovies;
}

void QTMovie::close(ObjectType type) {
	g_lingo->cleanupBuiltIns(builtins);
	delete openMovies;
	openMovies = nullptr;
}

void QTMovie::showFrame(Video::VideoDecoder &video, Window *window, const Common::Rect &rect, const Common::Rect &clip) {
	const Graphics::Surface *frame = video.decodeNextFrame();
	if (!frame)
		return;

	// 8-bit frames keep their colors on an 8-bit screen
	Graphics::Surface *converted = frame->convertTo(g_director->_pixelformat, video.getPalette(), 256,
			frame->format.bytesPerPixel > 1 ? g_director->getPalette() : nullptr, g_director->getPaletteColorCount());
	if (rect.width() != converted->w || rect.height() != converted->h) {
		Graphics::Surface *scaled = converted->scale(rect.width(), rect.height());
		converted->free();
		delete converted;
		converted = scaled;
	}

	const Common::Rect visible = clip.isEmpty() ? rect : rect.findIntersectingRect(clip);
	if (!visible.isEmpty()) {
		Common::Rect source = visible;
		source.translate(-rect.left, -rect.top);
		window->getSurface()->simpleBlitFrom(*converted, source, Common::Point(visible.left, visible.top));
		window->getMacWindow()->addDirtyRect(visible);
		window->getMacWindow()->setContentDirty(true);
	}

	converted->free();
	delete converted;
}

// Numbers with nothing but commas between them. Fewer than wanted: all are 0
static Common::Array<int> parseNumbers(const Common::String &text, uint count) {
	Common::Array<int> numbers;
	const char *next = text.c_str();
	while (next && numbers.size() < count) {
		numbers.push_back((int16)atoi(next));
		next = strchr(next, ',');
		if (next)
			next++;
	}

	if (numbers.size() < count) {
		numbers.clear();
		numbers.resize(count);
	}

	return numbers;
}

static Common::Point parsePoint(const Common::String &text) {
	const Common::Array<int> n = parseNumbers(text, 2);
	return Common::Point(n[0], n[1]);
}

// An empty one if it is none
static Common::Rect parseRect(const Common::String &text) {
	const Common::Array<int> n = parseNumbers(text, 4);
	return n[0] < n[2] && n[1] < n[3] ? Common::Rect(n[0], n[1], n[2], n[3]) : Common::Rect();
}

static Common::String toString(const Common::Rect &r) {
	return Common::String::format("%d,%d,%d,%d", r.left, r.top, r.right, r.bottom);
}

static Common::String toString(bool value) {
	return value ? "true" : "false";
}

static bool readHeader(Common::SeekableReadStream &stream, QTMovieHeader &header) {
	while (stream.pos() + 8 <= stream.size()) {
		const int64 start = stream.pos();
		const uint32 size = stream.readUint32BE();
		const uint32 type = stream.readUint32BE();
		if (type == MKTAG('m', 'v', 'h', 'd')) {
			stream.skip(20);
			header.preferredRate = stream.readSint32BE();
			header.volume = stream.readSint16BE();
			stream.skip(10 + 36 + 8);	// Reserved, matrix, preview
			header.posterTime = stream.readSint32BE();
			return !stream.err() && !stream.eos();
		}

		if (type == MKTAG('m', 'o', 'o', 'v'))
			continue;
		if (size < 8 || !stream.seek(start + size))
			break;
	}

	return false;
}

static void readHeader(const Common::Path &path, QTMovieHeader &header) {
	Common::MacResManager resources;
	if (resources.open(path)) {
		const Common::MacResIDArray ids = resources.getResIDArray(MKTAG('m', 'o', 'o', 'v'));
		if (!ids.empty()) {
			Common::ScopedPtr<Common::SeekableReadStream> movie(resources.getResource(MKTAG('m', 'o', 'o', 'v'), ids[0]));
			if (movie && readHeader(*movie, header))
				return;
		}
	}

	Common::ScopedPtr<Common::SeekableReadStream> file(Common::MacResManager::openFileOrDataFork(path));
	if (file)
		readHeader(*file, header);
}

static void showFrame(OpenQTMovie &movie) {
	QTMovie::showFrame(*movie.video, g_director->getStage(), movie.rect, movie.clip);
}

// Frames which are late are left out
static void giveTime(OpenQTMovie &movie) {
	Video::VideoDecoder &video = *movie.video;
	while (!video.isPaused() && video.needsUpdate()) {
		showFrame(movie);
		if (movie.seesAllFrames)
			break;
	}
}

static bool isAtEnd(const OpenQTMovie &movie) {
	return !movie.video->isPaused() && movie.video->endOfVideo();
}

static void repeat(OpenQTMovie &movie) {
	Video::VideoDecoder &video = *movie.video;
	if (movie.isPalindrome)
		video.setRate(-video.getRate());
	if (video.endOfVideo())
		video.seek(video.getRate() < 0 ? video.getDuration() : Audio::Timestamp(0, movie.scale));
}

// Of the movie, 16.16. A stopped decoder would forget its palette
static void setRate(OpenQTMovie &movie, int rate) {
	Video::VideoDecoder &video = *movie.video;
	if (video.isPaused() != (rate == 0))
		video.pauseVideo(rate == 0);
	if (rate != 0)
		video.setRate(Common::Rational(rate, 0x10000));
}

static void showTime(OpenQTMovie &movie, int units) {
	movie.video->seek(movie.toTime(units));
	showFrame(movie);
}

static void setVolume(OpenQTMovie &movie, int volume) {
	movie.volume = volume;
	movie.video->setVolume(CLIP(volume, 0, 255));
}

static void setMute(OpenQTMovie &movie, bool isMute) {
	setVolume(movie, isMute ? -ABS(movie.volume) : ABS(movie.volume));
}

static Common::String openMovie(const Common::StringArray &args) {
	if (args.size() < 4)
		return "Error: Not enough parameters to OpenMovie";

	if (!args[1].equalsIgnoreCase("direct")) {
		warning("STUB: QTMovie: A movie in a window of the type '%s'", args[1].c_str());
		return "Error: Couldn't open XWindow.[1]";
	}

	Common::SharedPtr<OpenQTMovie> movie(new OpenQTMovie);
	bool isPaused = false, isInvisible = false, isMute = false, showsPoster = false;
	for (uint i = 4; i < args.size(); i++) {
		const Common::String &option = args[i];
		if (option.equalsIgnoreCase("Loop")) {
			movie->isLooping = true;
			movie->properties["Loop"] = "true";
		} else if (option.equalsIgnoreCase("Palindrome")) {
			movie->isLooping = movie->isPalindrome = true;
			movie->properties["Palindrome"] = "true";
		} else if (option.equalsIgnoreCase("CloseOnFinish")) {
			movie->closesOnFinish = true;
		} else if (option.equalsIgnoreCase("Mute")) {
			isMute = true;
		} else if (option.equalsIgnoreCase("Paused")) {
			isPaused = true;
		} else if (option.equalsIgnoreCase("Invisible")) {
			isInvisible = true;
		} else if (option.equalsIgnoreCase("ShowPoster")) {
			isPaused = showsPoster = true;
		} else if (option.equalsIgnoreCase("SeeAllFrames")) {
			movie->seesAllFrames = true;
		} else if (option.equalsIgnoreCase("BorderWidth")) {
			// For windows only, but always checked
			if (++i >= args.size())
				return "Error: No borderwidth specified";
			if (atoi(args[i].c_str()) < 0 || atoi(args[i].c_str()) > 6)
				return "Error: Invalid borderwidth";
		} else if (option.equalsIgnoreCase("ClipTo")) {
			if (++i >= args.size())
				return "Error: No clip rect specified";

			movie->clip = parseRect(args[i]);
			if (movie->clip.isEmpty())
				return "Error: Invalid clip rect";
		} else if (option.equalsIgnoreCase("DirectWindow")) {
			if (++i >= args.size())
				return "Error: No Direct window name specified";

			warning("STUB: QTMovie: Option 'DirectWindow', '%s'", args[i].c_str());
		} else if (option.equalsIgnoreCase("ShowPreview")) {
			warning("STUB: QTMovie: Option 'ShowPreview'");
		}

		// The others are for windows, or make no difference for us. With FastIdle one Idle shows many frames
		// until something happens, but we have the same frames with many of them.
	}

	movie->path = findPath(args[2]);
	Common::ScopedPtr<Common::SeekableReadStream> file(movie->path.empty() ? nullptr : Common::MacResManager::openFileOrDataFork(movie->path));
	if (!file) {
		warning("QTMovie: Movie file '%s' not found", args[2].c_str());
		return "Error: OpenMovieFile failed[-43]";
	}

	file.reset();
	movie->video.reset(new Video::QuickTimeDecoder());
	if (!movie->video->loadFile(movie->path))
		return "Error: NewMovieFromFile failed[-2048]";
	if (g_director->_pixelformat.bytesPerPixel == 1)
		movie->video->setDitheringPalette(g_director->getPalette());
	if (movie->video->getDuration().framerate() > 0)
		movie->scale = movie->video->getDuration().framerate();
	readHeader(movie->path, movie->header);
	movie->preferredRate = movie->header.preferredRate;

	movie->rect = parseRect(args[3]);

	if (movie->rect.isEmpty()) {
		int width = movie->video->getWidth(), height = movie->video->getHeight();
		if (width == 0 || height == 0) {
			width = 160;
			height = 0;
		}

		Common::Point position = parsePoint(args[3]);
		if (args[3].equalsIgnoreCase("card") || args[3].equalsIgnoreCase("main") || args[3].equalsIgnoreCase("largest") || args[3].equalsIgnoreCase("deepest")) {
			const Graphics::ManagedSurface *stage = g_director->getStage()->getSurface();
			position = Common::Point(stage->w / 2 - width / 2, stage->h / 2 - height / 2);
		}

		movie->rect = Common::Rect(position, width, height);
	}

	const Common::String position = Common::String::format("%d,%d", movie->rect.left, movie->rect.top);
	const Common::String duration = Common::String::format("%d", movie->toUnits(movie->video->getDuration()));
	movie->properties["pathStartPt"] = movie->properties["pathEndPt"] = position;
	movie->properties["pathEndTime"] = movie->properties["SegmentEnd"] = duration;
	movie->properties["pathNumFrames"] = "1";

	movie->isPaused = isPaused;
	setVolume(*movie, movie->header.volume);
	setMute(*movie, isMute);
	movie->video->start();
	setRate(*movie, 0);

	const int start = showsPoster ? movie->header.posterTime : 0;
	if (isInvisible && !showsPoster)
		movie->video->seek(movie->toTime(start));
	else
		showTime(*movie, start);

	(*openMovies)[++lastMovieId] = movie;
	debugC(3, kDebugXObj, "QTMovie: %d is '%s', %s", lastMovieId, movie->path.toString().c_str(), toString(movie->rect).c_str());
	return Common::String::format("%d", lastMovieId);
}

enum PropertyKind {
	kTextProperty,
	kNumberProperty,
	kPointProperty,
	kBoolProperty,
	kReadOnlyProperty
};

// Nothing happens with these: the ones for windows and paths, and the texts of messages
static const struct {
	const char *name;
	PropertyKind kind;
} keptProperties[] = {
	{ "CursorMsg",		kTextProperty },
	{ "WindowCloseMsg",	kTextProperty },
	{ "MouseDownMsg",	kTextProperty },
	{ "CallBackMsg",	kTextProperty },
	{ "CallBackTime",	kNumberProperty },
	{ "SegmentStart",	kNumberProperty },
	{ "SegmentEnd",		kNumberProperty },
	{ "pathStartPt",	kPointProperty },
	{ "pathEndPt",		kPointProperty },
	{ "pathStartTime",	kNumberProperty },
	{ "pathEndTime",	kNumberProperty },
	{ "pathNumFrames",	kNumberProperty },
	{ "pathPlayFrames",	kBoolProperty },
	{ "Loop",			kBoolProperty },
	{ "Palindrome",		kBoolProperty },
	{ "Badge",			kBoolProperty },
	{ "HasController",	kReadOnlyProperty },
	{ nullptr,			kReadOnlyProperty }
};

static Common::String getProperty(const OpenQTMovie &movie, const Common::String &name) {
	const Video::VideoDecoder &video = *movie.video;
	int number = 0;

	for (int i = 0; keptProperties[i].name; i++) {
		if (!name.equalsIgnoreCase(keptProperties[i].name))
			continue;
		if (movie.properties.contains(name))
			return movie.properties[name];

		const PropertyKind kind = keptProperties[i].kind;
		return kind == kTextProperty ? "" : kind == kNumberProperty ? "0" : "false";
	}

	if (name.equalsIgnoreCase("CurrTime")) {
		number = video.endOfVideo() ? movie.toUnits(video.getDuration()) : movie.toUnits(Audio::Timestamp(MAX<int>(video.getTime(), 0), 1000));
	} else if (name.equalsIgnoreCase("Duration")) {
		number = movie.toUnits(video.getDuration());
	} else if (name.equalsIgnoreCase("MovieScale")) {
		number = movie.scale;
	} else if (name.equalsIgnoreCase("AudioLevel")) {
		number = movie.volume;
	} else if (name.equalsIgnoreCase("FileSize")) {
		// Both forks
		Common::MacResManager resources;
		Common::ScopedPtr<Common::SeekableReadStream> file(Common::MacResManager::openFileOrDataFork(movie.path));
		number = file ? file->size() : 0;
		if (resources.open(movie.path) && resources.hasResFork())
			number += resources.getResForkDataSize();
	} else if (name.equalsIgnoreCase("Rate")) {
		return Common::String::format("%.2f", video.isPaused() || video.endOfVideo() ? 0.0 : video.getRate().toDouble());
	} else if (name.equalsIgnoreCase("MovieRect")) {
		return toString(movie.rect);
	} else if (name.equalsIgnoreCase("ClipRect")) {
		return toString(movie.clip.isEmpty() ? movie.rect : movie.clip);
	} else if (name.equalsIgnoreCase("MovieLoc")) {
		return Common::String::format("%d,%d", movie.rect.left, movie.rect.top);
	} else if (name.equalsIgnoreCase("Mute")) {
		return toString(movie.volume <= 0);
	} else if (name.equalsIgnoreCase("SeeAllFrames")) {
		return toString(movie.seesAllFrames);
	} else if (name.equalsIgnoreCase("CloseOnFinish")) {
		return toString(movie.closesOnFinish);
	} else if (name.equalsIgnoreCase("TimedCallBack")) {
		return getProperty(movie, "CallBackMsg") + " " + getProperty(movie, "CallBackTime");
	} else if (name.equalsIgnoreCase("ForeColor") || name.equalsIgnoreCase("BackColor")) {
		return "0,0,0";	// These are for windows
	} else if (name.equalsIgnoreCase("WindowRect") || name.equalsIgnoreCase("WindowLoc")) {
		return "";
	} else if (name.equalsIgnoreCase("WindowName")) {
		return "No Window";
	} else if (name.equalsIgnoreCase("Version")) {
		return "12/13/91  6:39 PM";
	} else if (name.equalsIgnoreCase("MovieLanguage") || name.equalsIgnoreCase("MovieLanguages") || name.equalsIgnoreCase("Properties")
			|| name.equalsIgnoreCase("WindowTypes") || name.equalsIgnoreCase("InitialOptions1") || name.equalsIgnoreCase("InitialOptions2")
			|| name.equalsIgnoreCase("GeneralProperties1") || name.equalsIgnoreCase("GeneralProperties2")
			|| name.equalsIgnoreCase("WindowProperties1") || name.equalsIgnoreCase("WindowProperties2")
			|| name.equalsIgnoreCase("DirectProperties") || name.equalsIgnoreCase("Messages1") || name.equalsIgnoreCase("Messages2")) {
		warning("STUB: QTMovie: Get, %s", name.c_str());
		return "";
	} else {
		return "Error: Couldn't get that property";
	}

	return Common::String::format("%d", number);
}

// The time of a message is always one unit before
static int parseCallBackTime(const OpenQTMovie &movie, const Common::String &text) {
	return (text.equalsIgnoreCase("End") ? movie.toUnits(movie.video->getDuration()) : atoi(text.c_str())) - 1;
}

static void moveMovie(OpenQTMovie &movie, const Common::Rect &rect) {
	if (!movie.clip.isEmpty())
		movie.clip.translate(rect.left - movie.rect.left, rect.top - movie.rect.top);
	if (rect != movie.rect && !movie.properties.contains("EraseOnMove"))
		warning("STUB: QTMovie: The place where the movie was is not erased");
	movie.rect = rect;
}

static Common::String setProperty(OpenQTMovie &movie, const Common::String &name, const Common::String &value) {
	const bool isTrue = value.equalsIgnoreCase("true");
	for (int i = 0; keptProperties[i].name; i++) {
		if (!name.equalsIgnoreCase(keptProperties[i].name))
			continue;

		switch (keptProperties[i].kind) {
		case kTextProperty:
			movie.properties[name] = value;
			break;
		case kNumberProperty:
			movie.properties[name] = Common::String::format("%d", atoi(value.c_str()));
			break;
		case kPointProperty:
			movie.properties[name] = Common::String::format("%d,%d", parsePoint(value).x, parsePoint(value).y);
			break;
		case kBoolProperty:
			movie.properties[name] = toString(isTrue);
			break;
		default:
			return "";
		}
	}

	if (name.equalsIgnoreCase("CurrTime")) {
		showTime(movie, atoi(value.c_str()));
	} else if (name.equalsIgnoreCase("Rate")) {
		movie.preferredRate = (int)(atof(value.c_str()) * 0x10000);
		if (!movie.video->isPaused() && !movie.video->endOfVideo())
			setRate(movie, movie.preferredRate);
	} else if (name.equalsIgnoreCase("Mute")) {
		setMute(movie, isTrue);
	} else if (name.equalsIgnoreCase("AudioLevel")) {
		setVolume(movie, (int16)atoi(value.c_str()));
	} else if (name.equalsIgnoreCase("Loop")) {
		// The answer for the other one becomes the opposite, even if this one is switched off
		movie.isLooping = isTrue;
		if (isTrue)
			movie.isPalindrome = false;
		movie.properties["Palindrome"] = toString(!isTrue);
	} else if (name.equalsIgnoreCase("Palindrome")) {
		if (getProperty(movie, "Loop") != "true")
			movie.isLooping = isTrue;
		movie.isPalindrome = isTrue;
		movie.properties["Loop"] = toString(!isTrue);
	} else if (name.equalsIgnoreCase("CloseOnFinish")) {
		movie.closesOnFinish = isTrue;
	} else if (name.equalsIgnoreCase("SeeAllFrames")) {
		movie.seesAllFrames = isTrue;
	} else if (name.equalsIgnoreCase("ClipRect")) {
		movie.clip = parseRect(value);
		showFrame(movie);
	} else if (name.equalsIgnoreCase("MovieLoc")) {
		moveMovie(movie, Common::Rect(parsePoint(value), movie.rect.width(), movie.rect.height()));
		showFrame(movie);
	} else if (name.equalsIgnoreCase("MovieRect")) {
		const Common::Rect rect = parseRect(value);
		if (rect.isEmpty())
			return "Error: Invalid rectangle";

		moveMovie(movie, rect);
		showFrame(movie);
	} else if (name.equalsIgnoreCase("EraseOnMove")) {
		if (isTrue)
			movie.properties.erase("EraseOnMove");
		else
			movie.properties["EraseOnMove"] = "false";
	} else if (name.equalsIgnoreCase("CallBackTime")) {
		movie.properties["CallBackTime"] = Common::String::format("%d", parseCallBackTime(movie, value));
		warning("STUB: QTMovie: The message at the time %s", value.c_str());
	} else if (name.equalsIgnoreCase("TimedCallBack")) {
		const size_t space = value.findFirstOf(' ');
		movie.properties["CallBackMsg"] = space == Common::String::npos ? value : value.substr(0, space);
		movie.properties["CallBackTime"] = Common::String::format("%d", space == Common::String::npos ? movie.toUnits(Audio::Timestamp(movie.video->getTime(), 1000))
				: parseCallBackTime(movie, value.substr(space + 1)));
		warning("STUB: QTMovie: The message '%s'", value.c_str());
	} else if (name.equalsIgnoreCase("Badge") || name.equalsIgnoreCase("SegmentPlay") || name.equalsIgnoreCase("BitMapClip")
			|| name.equalsIgnoreCase("MovieLanguage") || name.equalsIgnoreCase("QueuedMovie")) {
		warning("STUB: QTMovie: Set, %s, %s", name.c_str(), value.c_str());
	}

	// The others are for windows
	return "";
}

static Common::String directCommand(const Common::StringArray &args) {
	if (args.size() < 3)
		return "Error: Direct Command Syntax: QTMovie Direct, movieID, command";
	const int id = atoi(args[1].c_str());
	if (!openMovies->contains(id))
		return "Error: Invalid movie ID";

	OpenQTMovie &movie = *openMovies->getVal(id);
	Video::VideoDecoder &video = *movie.video;
	const Common::String &command = args[2];
	if (command.equalsIgnoreCase("Idle")) {
		if (!movie.hadIdle) {
			movie.hadIdle = true;
			if (!movie.isPaused)
				setRate(movie, movie.preferredRate);
		}

		giveTime(movie);

		if (isAtEnd(movie)) {
			if (movie.closesOnFinish && video.getRate() > 0)
				openMovies->erase(id);
			else if (movie.isLooping)
				repeat(movie);
		}
	} else if (command.equalsIgnoreCase("Dispose")) {
		openMovies->erase(id);
	} else if (command.equalsIgnoreCase("Get")) {
		return args.size() < 4 ? "Error: Get Command Syntax: QTMovie Direct, movieID, Get, property" : getProperty(movie, args[3]);
	} else if (command.equalsIgnoreCase("Set")) {
		return args.size() < 5 ? "Error: Set Command Syntax: QTMovie Direct, movieID, Set, property, value" : setProperty(movie, args[3], args[4]);
	} else if (command.equalsIgnoreCase("Play")) {
		setRate(movie, movie.preferredRate);
	} else if (command.equalsIgnoreCase("Pause")) {
		setRate(movie, 0);
	} else if (command.equalsIgnoreCase("Reverse")) {
		setRate(movie, -movie.preferredRate);
	} else if (command.equalsIgnoreCase("StepFwd") || command.equalsIgnoreCase("StepRev")) {
		const int frame = CLIP(video.getCurFrame() + (command.equalsIgnoreCase("StepFwd") ? 1 : -1), 0, MAX<int>(video.getFrameCount() - 1, 0));
		setRate(movie, 0);
		if (video.seekToFrame(frame))
			showFrame(movie);
	} else if (command.equalsIgnoreCase("ShowPoster")) {
		setRate(movie, 0);
		showTime(movie, movie.header.posterTime);
	} else if (command.equalsIgnoreCase("PlotPath") || command.equalsIgnoreCase("CopyFrame") || command.equalsIgnoreCase("CopyPreview")
			|| command.equalsIgnoreCase("CopyPoster") || command.equalsIgnoreCase("ShowController")) {
		warning("STUB: QTMovie: %s", command.c_str());
	}

	// Anything else does nothing, some titles have "revers"
	return "";
}

void QTMovie::m_qtmovie(int nargs) {
	Common::StringArray args;
	for (int i = 0; i < nargs; i++)
		args.insert_at(0, g_lingo->pop().asString());

	Common::String result = "Unrecognized command name";
	if (args.empty())
		result = "Not enough parameters";
	else if (args[0].equalsIgnoreCase("OpenMovie"))
		result = openMovie(args);
	else if (args[0].equalsIgnoreCase("Direct"))
		result = directCommand(args);
	else if (args[0].equalsIgnoreCase("Version") || args[0] == "!")
		result = "12/13/91  6:39 PM";
	else if (args[0] == "?")
		result = "QTMovie OpenMovie, windowType, fileName, location, options...";

	g_lingo->push(result);
}

} // End of namespace Director
