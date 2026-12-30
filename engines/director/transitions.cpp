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

#include "graphics/managed_surface.h"
#include "graphics/primitives.h"
#include "graphics/macgui/macwindowmanager.h"

#include "director/director.h"
#include "director/channel.h"
#include "director/movie.h"
#include "director/score.h"
#include "director/window.h"

namespace Director {

enum TransitionAlgo {
	kTransAlgoBlinds,
	kTransAlgoBoxy,
	kTransAlgoStrips,
	kTransAlgoCenterOut,
	kTransAlgoChecker,
	kTransAlgoCover,
	kTransAlgoDissolve,
	kTransAlgoEdgesIn,
	kTransAlgoPush,
	kTransAlgoRandomLines,
	kTransAlgoReveal,
	kTransAlgoWipe,
	kTransAlgoZoom
};

enum TransitionDirection {
	kTransDirNone,
	kTransDirHorizontal,
	kTransDirVertical,
	kTransDirBoth,
	kTransDirStepsH,
	kTransDirStepsV,
	kTransDirCheckers,
	kTransDirBlindsV,
	kTransDirBlindsH,
	kTransDirDissolve
};

enum {
	kNumStrips = 16,
	kNumChecks = 16
};

#define TRANS(t,a,d) {t,#t,a,d}

#define TSTEP_FRAC 1024

// One picture per tick at most
#define MAX_STEPS(duration) ((duration)*60/1000)

struct {
	TransitionType type;
	const char *name;
	TransitionAlgo algo;
	TransitionDirection dir;
} static const transProps[] = {
	TRANS(kTransNone, 					kTransAlgoWipe,		kTransDirNone),
	TRANS(kTransWipeRight, 				kTransAlgoWipe,		kTransDirHorizontal),
	TRANS(kTransWipeLeft,				kTransAlgoWipe,		kTransDirHorizontal),
	TRANS(kTransWipeDown,				kTransAlgoWipe,		kTransDirVertical),
	TRANS(kTransWipeUp,					kTransAlgoWipe,		kTransDirVertical),
	TRANS(kTransCenterOutHorizontal, 	kTransAlgoCenterOut,kTransDirHorizontal),	// 5
	TRANS(kTransEdgesInHorizontal, 		kTransAlgoEdgesIn,	kTransDirHorizontal),
	TRANS(kTransCenterOutVertical,		kTransAlgoCenterOut,kTransDirVertical),
	TRANS(kTransEdgesInVertical,		kTransAlgoEdgesIn,	kTransDirVertical),
	TRANS(kTransCenterOutSquare,		kTransAlgoCenterOut,kTransDirBoth),
	TRANS(kTransEdgesInSquare,			kTransAlgoEdgesIn,	kTransDirBoth),			// 10
	TRANS(kTransPushLeft,				kTransAlgoPush,		kTransDirHorizontal),
	TRANS(kTransPushRight,				kTransAlgoPush,		kTransDirHorizontal),
	TRANS(kTransPushDown,				kTransAlgoPush,		kTransDirVertical),
	TRANS(kTransPushUp,					kTransAlgoPush,		kTransDirVertical),
	TRANS(kTransRevealUp,				kTransAlgoReveal,	kTransDirVertical),		// 15
	TRANS(kTransRevealUpRight,			kTransAlgoReveal,	kTransDirBoth),
	TRANS(kTransRevealRight,			kTransAlgoReveal,	kTransDirHorizontal),
	TRANS(kTransRevealDownRight,		kTransAlgoReveal,	kTransDirBoth),
	TRANS(kTransRevealDown,				kTransAlgoReveal,	kTransDirVertical),
	TRANS(kTransRevealDownLeft,			kTransAlgoReveal,	kTransDirBoth),			// 20
	TRANS(kTransRevealLeft,				kTransAlgoReveal,	kTransDirHorizontal),
	TRANS(kTransRevealUpLeft,			kTransAlgoReveal,	kTransDirBoth),
	TRANS(kTransDissolvePixelsFast,		kTransAlgoDissolve,	kTransDirDissolve),
	TRANS(kTransDissolveBoxyRects,		kTransAlgoDissolve,	kTransDirDissolve),
	TRANS(kTransDissolveBoxySquares,	kTransAlgoDissolve,	kTransDirDissolve),			// 25
	TRANS(kTransDissolvePatterns,		kTransAlgoDissolve,	kTransDirDissolve),
	TRANS(kTransRandomRows,				kTransAlgoDissolve,	kTransDirDissolve),
	TRANS(kTransRandomColumns,			kTransAlgoDissolve,	kTransDirDissolve),
	TRANS(kTransCoverDown,				kTransAlgoCover,	kTransDirVertical),
	TRANS(kTransCoverDownLeft,			kTransAlgoCover,	kTransDirBoth),			// 30
	TRANS(kTransCoverDownRight,			kTransAlgoCover,	kTransDirBoth),
	TRANS(kTransCoverLeft,				kTransAlgoCover,	kTransDirHorizontal),
	TRANS(kTransCoverRight,				kTransAlgoCover,	kTransDirHorizontal),
	TRANS(kTransCoverUp,				kTransAlgoCover,	kTransDirVertical),
	TRANS(kTransCoverUpLeft,			kTransAlgoCover,	kTransDirBoth),			// 35
	TRANS(kTransCoverUpRight,			kTransAlgoCover,	kTransDirBoth),
	TRANS(kTransVenetianBlind,			kTransAlgoBlinds,	kTransDirBlindsH),
	TRANS(kTransCheckerboard,			kTransAlgoChecker,	kTransDirCheckers),
	TRANS(kTransStripsBottomBuildLeft, 	kTransAlgoStrips,	kTransDirStepsV),
	TRANS(kTransStripsBottomBuildRight,	kTransAlgoStrips,	kTransDirStepsV),		// 40
	TRANS(kTransStripsLeftBuildDown, 	kTransAlgoStrips,	kTransDirStepsH),
	TRANS(kTransStripsLeftBuildUp,		kTransAlgoStrips,	kTransDirStepsH),
	TRANS(kTransStripsRightBuildDown,	kTransAlgoStrips,	kTransDirStepsH),
	TRANS(kTransStripsRightBuildUp,		kTransAlgoStrips,	kTransDirStepsH),
	TRANS(kTransStripsTopBuildLeft,		kTransAlgoStrips,	kTransDirStepsV),		// 45
	TRANS(kTransStripsTopBuildRight,	kTransAlgoStrips,	kTransDirStepsV),
	TRANS(kTransZoomOpen,				kTransAlgoZoom,		kTransDirBoth),
	TRANS(kTransZoomClose,				kTransAlgoZoom,		kTransDirBoth),
	TRANS(kTransVerticalBinds,			kTransAlgoBlinds,	kTransDirBlindsV),
	TRANS(kTransDissolveBitsFast,		kTransAlgoDissolve,	kTransDirDissolve),			// 50
	TRANS(kTransDissolvePixels,			kTransAlgoDissolve,	kTransDirDissolve),
	TRANS(kTransDissolveBits,			kTransAlgoDissolve,	kTransDirDissolve)
};

void Window::exitTransition(TransParams &t, Graphics::ManagedSurface *nextFrame, Common::Rect clipRect) {
	Graphics::ManagedSurface *composeSurface = _window->getSurface();
	composeSurface->blitFrom(*nextFrame, clipRect, Common::Point(clipRect.left, clipRect.top));
	stepTransition(t, t.steps);
}

void Window::stepTransition(TransParams &t, int step) {
	_window->setDirty(true);

	if (t.sourcePal != t.targetPal) {
		for (int i = 0; i < 768; i++) {
			t.tempPal[i] = lerpByte(
				(i < t.sourcePalLength * 3 ? t.sourcePal[i] : 0),
				(i < t.targetPalLength * 3 ? t.targetPal[i] : 0),
				step, t.steps);
		}
		g_director->setPalette(t.tempPal, 256);
	}
	g_director->draw();
}

static int divUp(int a, int b) {
	return (a + b - 1) / b;
}

// A transition consists of small steps of the chunk size. For more than fit into its time several are shown at once
static void initTransSteps(TransParams &t, int limit, bool isEven = true) {
	t.limit = MAX(limit, 1);
	t.perStep = 0;

	if (debugChannelSet(-1, kDebugFast)) {
		t.steps = 1;
	} else if (t.stepTicks >= 0) {
		t.steps = t.limit;
		t.duration = t.limit * MAX(t.stepTicks, 1) * 1000 / 60;
	} else if (g_director->getVersion() < 700 || !isEven) {
		const int ticks = MAX<int>(MAX_STEPS(t.duration), 1);
		t.steps = MIN(ticks, t.limit);

		// D5 and D6 show the first picture at once and the last one when the time is over
		if (t.limit > ticks && g_director->getVersion() >= 500 && g_director->getVersion() < 700) {
			t.steps++;
			t.duration = t.duration * t.steps / ticks;
		}
	} else {
		// All pictures have the same number of small steps. It gets lower while the time between them is long enough
		t.perStep = t.limit;

		for (int count = 1; t.perStep > 1;) {
			count += count / 4 + 1;
			if (t.duration / count < 1000 / 60)
				break;

			t.perStep = divUp(t.limit, count);
		}

		t.steps = divUp(t.limit, t.perStep);

		// The complete picture is there instead of an incomplete last one
		if (!t.isLastAtOnce && t.limit % t.perStep) {
			t.duration = t.duration * (t.steps - 1) / t.steps;
			t.steps--;
		}
	}

	t.stepDuration = t.duration / t.steps;
}

// The number of small steps which are done in a picture, counted from 1
static int getTransPos(const TransParams &t, int step) {
	if (t.perStep)
		return MIN(step * t.perStep, t.limit);
	if (g_director->getVersion() >= 500 && g_director->getVersion() < 700)
		return (step * t.limit * 2 + t.steps) / (t.steps * 2);	// rounded
	return divUp(step * t.limit, t.steps);
}

// Shows a picture and waits for the time of the next one. Returns false if the user has skipped the rest
bool Window::showTransStep(TransParams &t, const Common::Rect &clipRect, Graphics::ManagedSurface *nextFrame, int step) {
	if (_vm->processSysEvents(true)) {
		exitTransition(t, nextFrame, clipRect);
		return false;
	}

	// Since D7 the complete picture comes as an additional one, which has a delay too
	const bool isLast = step == t.steps;
	const bool isFinishLater = isLast && g_director->getVersion() >= 700 && !debugChannelSet(-1, kDebugFast);
	if (isLast && !isFinishLater)
		_window->getSurface()->blitFrom(*nextFrame, clipRect, Common::Point(clipRect.left, clipRect.top));

	stepTransition(t, step);
	g_lingo->executePerFrameHook(t.frame, step, false);

	auto waitUntil = [&](int delays) {
		const uint32 end = t.startTime + delays * t.duration / t.steps, now = g_system->getMillis();
		debugC(6, kDebugImages, "Window::showTransStep(): delaying for %d", (int)(end - now));
		if (end > now)
			g_director->delayMillis(end - now);
	};

	// In D5 and D6 the last picture has no delay
	if (!isLast || t.stepTicks >= 0 || g_director->getVersion() < 500 || g_director->getVersion() >= 700)
		waitUntil(step);

	if (isFinishLater) {
		_window->getSurface()->blitFrom(*nextFrame, clipRect, Common::Point(clipRect.left, clipRect.top));
		_window->setDirty(true);
		g_director->draw();
		if (!t.isLastAtOnce)
			waitUntil(step + 1);
	}

	return true;
}

void Window::playTransition(uint frame, RenderMode mode, uint16 transDuration, uint8 transArea, uint8 transChunkSize, TransitionType transType, CastMemberID paletteId, int stepTicks, int blinds, const TransitionXtra *xtra) {
	// Play a transition and return the number of subframes rendered
	TransParams t;

	if (xtra && !xtra->symbol.empty()) {
		t.xtra = *xtra;
		transType = kTransNone;
	} else if (transType < 1 || transType > ARRAYSIZE(transProps) - 1) {
		warning("playTransition(): transType is not in [1..%d]: %d", ARRAYSIZE(transProps) - 1, transType);
		return;
	}

	t.type = transType;
	t.duration = MAX<uint16>(250, transDuration); // When duration is < 1/4s, make it 1/4
	t.frame = frame;
	t.blinds = blinds;
	t.stepTicks = stepTicks;
	t.chunkSize = stepTicks >= 0 && !transChunkSize ? 16 : MAX<uint>(1, transChunkSize);
	t.area = MAX<uint>(0, transArea);

	debugC(2, kDebugImages, "Window::playTransition(): Playing transition %d", t.type);

	if (!t.xtra.symbol.empty())
		t.duration = transDuration;	// Without a shortest one

	// If we requested fast transitions, speed everything up
	if (debugChannelSet(-1, kDebugFast))
		t.duration = 250;

	// Copy palette information
	t.sourcePal = g_director->getPalette();
	t.sourcePalLength = g_director->getPaletteColorCount();
	t.targetPal = g_director->getPalette();
	t.targetPalLength = g_director->getPaletteColorCount();

	// A puppet palette overrides the score's palette channel until puppetPalette 0, so a
	// transition must not fade to the frame's palette while one is set.
	Score *score = g_director->getCurrentMovie()->getScore();
	if (!paletteId.isNull() && !score->_puppetPalette) {
		PaletteV4 *target = g_director->getPalette(paletteId);
		if (target) {
			t.targetPal = target->palette;
			t.targetPalLength = target->length;
		}
	}

	// Cache a copy of the frame before the transition.
	Graphics::ManagedSurface *composeSurface = _window->getSurface();
	Graphics::ManagedSurface currentFrame(Graphics::ManagedSurface(composeSurface->w, composeSurface->h, g_director->_pixelformat));
	currentFrame.copyFrom(*composeSurface);

	// If a transition is being played, render the frame after the transition.
	Graphics::ManagedSurface nextFrame(Graphics::ManagedSurface(composeSurface->w, composeSurface->h, g_director->_pixelformat));

	Common::Rect clipRect;
	Common::Rect innerDims = _window->getInnerDimensions();
	if (t.area) {
		// Changed area transition
		score->updateSprites(mode);

		clipRect = _overviewTransitionRect.isEmpty() ? score->getChannelDirtyRectBounds() : _overviewTransitionRect;

		// Without any change the transition covers the entire stage
		if (clipRect.isEmpty())
			clipRect = Common::Rect(innerDims.width(), innerDims.height());

		// Some transitions of Xtras depend upon an even clipRect size
		if (!t.xtra.symbol.empty()) {
			clipRect.right += clipRect.width() & 1;
			clipRect.bottom += clipRect.height() & 1;
		}

		clipRect.clip(Common::Rect(innerDims.width(), innerDims.height()));

		// Up to D6 trails inside of the area are wiped, later versions paint only what has changed
		const bool keepTrails = g_director->getVersion() >= 700;
		if (keepTrails)
			nextFrame.copyFrom(currentFrame);

		render(!keepTrails, &nextFrame);
	} else {
		// Full stage transition
		score->updateSprites(mode);
		render(true, &nextFrame);

		clipRect = innerDims;
		clipRect.moveTo(0, 0);
	}

	if (!t.xtra.symbol.empty()) {
		transXtra(t, clipRect, currentFrame, &nextFrame);
		return;
	}

	if (clipRect.isEmpty()) {
		warning("Window::playTransition(): zero-sized clip rect, aborting");
		return;
	}

	Common::Rect rfrom, rto;

	initTransParams(t, clipRect);

	Graphics::ManagedSurface *blitFrom;

	const uint32 transStartTime = t.startTime = g_system->getMillis();

	debugC(2, kDebugImages, "Window::playTransition(): type: %d, duration: %d, area: %d, chunkSize: %d, steps: %d, stepDuration: %d, xStepSize: %d, yStepSize: %d, stripSize: %d, clipRect: %d %d %d %d", t.type, t.duration, t.area, t.chunkSize, t.steps, t.stepDuration, t.xStepSize, t.yStepSize, t.stripSize, clipRect.left, clipRect.top, clipRect.right, clipRect.bottom);

	switch (transProps[t.type].algo) {
	case kTransAlgoDissolve:
		if (t.type == kTransDissolvePatterns)
			dissolvePatternsTrans(t, clipRect, &nextFrame);
		else
			dissolveTrans(t, clipRect, &nextFrame);
		debugC(2, kDebugImages, "Window::playTransition(): Transition %d finished in %d ms", t.type, g_system->getMillis() - transStartTime);
		return;

	case kTransAlgoChecker:
	case kTransAlgoStrips:
	case kTransAlgoBlinds:
		transMultiPass(t, clipRect, &nextFrame);
		debugC(2, kDebugImages, "Window::playTransition(): Transition %d finished in %d ms", t.type, g_system->getMillis() - transStartTime);
		return;

	case kTransAlgoZoom:
		transZoom(t, clipRect, &currentFrame, &nextFrame);
		debugC(2, kDebugImages, "Window::playTransition(): Transition %d finished in %d ms", t.type, g_system->getMillis() - transStartTime);
		return;

	case kTransAlgoCenterOut:
	case kTransAlgoCover:
	case kTransAlgoWipe:
		blitFrom = &nextFrame;
		break;

 	case kTransAlgoEdgesIn:
	case kTransAlgoReveal:
	case kTransAlgoPush:
		blitFrom = &currentFrame;
		break;

	default:
		blitFrom = &nextFrame;
		break;
	}

	const int w = clipRect.width();
	const int h = clipRect.height();

	// Since D7 the column or row in the middle of an odd size is not twice as far from the edge
	const int xOdd = g_director->getVersion() < 700 ? 0 : w & 1, yOdd = g_director->getVersion() < 700 ? 0 : h & 1;
	for (int i = 1; i <= t.steps; i++) {
		const int x = t.xpos + t.xStepSize * getTransPos(t, i);
		const int y = t.ypos + t.yStepSize * getTransPos(t, i);
		bool stop = false;
		rto = clipRect;
		rfrom = clipRect;

		if (transProps[t.type].algo == kTransAlgoReveal ||
 				transProps[t.type].algo == kTransAlgoEdgesIn) {
			composeSurface->copyRectToSurface(nextFrame, clipRect.left, clipRect.top, clipRect);
		}

		switch (t.type) {
		case kTransWipeRight:								// 1
			rto.setWidth(x);
			rfrom = rto;
			break;

		case kTransWipeLeft:								// 2
			rto.setWidth(x);
			rto.translate(w - x, 0);
			rfrom = rto;
			debugC(5, kDebugImages, "WipeLeft: %d %d %d %d", rto.left, rto.top, rto.right, rto.bottom);
			break;

		case kTransWipeDown:								// 3
			rto.setHeight(y);
			rfrom = rto;
			break;

		case kTransWipeUp:									// 4
			rto.setHeight(y);
			rto.translate(0, h - y);
			rfrom = rto;
			break;

		case kTransCenterOutHorizontal:						// 5
			rto.setWidth(x * 2 - xOdd);
			rto.translate((w + xOdd) / 2 - x, 0);
			rto.clip(clipRect);
			rfrom = rto;
			break;

		case kTransEdgesInHorizontal:						// 6
			rto.setWidth(MAX((int16)0, (int16)(w - x * 2)));
			rto.translate(x, 0);
			rfrom = rto;
			break;

		case kTransCenterOutVertical:						// 7
			rto.setHeight(y * 2 - yOdd);
			rto.translate(0, (h + yOdd) / 2 - y);
			rto.clip(clipRect);
			rfrom = rto;
			break;

		case kTransEdgesInVertical:							// 8
			rto.setHeight(MAX((int16)0, (int16)(h - y * 2)));
			rto.translate(0, y);
			rfrom = rto;
			break;

		case kTransCenterOutSquare: 						// 9
			rto.setHeight(y * 2 - yOdd);
			rto.setWidth(x * 2 - xOdd);
			rto.translate((w + xOdd) / 2 - x, (h + yOdd) / 2 - y);
			rto.clip(clipRect);
			rfrom = rto;
			break;

		case kTransEdgesInSquare:							// 10
			rto.setHeight(MAX((int16)0, (int16)(h - y * 2)));
			rto.setWidth(MAX((int16)0, (int16)(w - x * 2)));
			rto.translate(x, y);
			rfrom = rto;
			break;

		case kTransPushLeft:								// 11
			rto.translate(w - x, 0);
			rfrom.right -= w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			composeSurface->blitFrom(nextFrame, rfrom, Common::Point(rto.left, rto.top));

			rfrom.translate(x, 0);
			rfrom.setWidth(MAX((int16)0, (int16)(w - x)));
			rto.moveTo(clipRect.left, clipRect.top);
			break;

		case kTransPushRight:								// 12
			rfrom.translate(w - x, 0);
			rfrom.setWidth(x);
			composeSurface->blitFrom(nextFrame, rfrom, Common::Point(rto.left, rto.top));

			rto.setWidth(MAX((int16)0, (int16)(w - x)));
			rto.translate(x, 0);
			rfrom.moveTo(clipRect.left, clipRect.top);
			rfrom.setWidth(MAX((int16)0, (int16)(w - x)));
			break;

		case kTransPushDown:								// 13
			rfrom.translate(0, h - y);
			rfrom.setHeight(y);
			composeSurface->blitFrom(nextFrame, rfrom, Common::Point(rto.left, rto.top));

			rto.setHeight(MAX((int16)0, (int16)(h - y)));
			rto.translate(0, y);
			rfrom.moveTo(clipRect.left, clipRect.top);
			rfrom.setHeight(MAX((int16)0, (int16)(h - y)));
			break;

		case kTransPushUp:									// 14
			rto.translate(0, h - y);
			rfrom.bottom -= h - clipRect.findIntersectingRect(rto).height();
			rto.clip(clipRect);
			composeSurface->blitFrom(nextFrame, rfrom, Common::Point(rto.left, rto.top));

			rfrom.translate(0, y);
			rfrom.setHeight(MAX((int16)0, (int16)(h - y)));
			rto.moveTo(clipRect.left, clipRect.top);
			break;

		case kTransRevealUp:								// 15
			rto.translate(0, -y);
			rfrom.top += h - clipRect.findIntersectingRect(rto).height();
			rto.clip(clipRect);
			break;

		case kTransRevealUpRight:							// 16
			rto.translate(x, -y);
			rfrom.top += h - clipRect.findIntersectingRect(rto).height();
			rfrom.right -= w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransRevealRight:								// 17
			rto.translate(x, 0);
			rfrom.right -= w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransRevealDownRight:							// 18
			rto.translate(x, y);
			rfrom.bottom -= h - clipRect.findIntersectingRect(rto).height();
			rfrom.right -= w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransRevealDown:								// 19
			rto.translate(0, y);
			rfrom.bottom -= h - clipRect.findIntersectingRect(rto).height();
			rto.clip(clipRect);
			break;

		case kTransRevealDownLeft:							// 20
			rto.translate(-x, y);
			rfrom.bottom -= h - clipRect.findIntersectingRect(rto).height();
			rfrom.left += w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransRevealLeft:								// 21
			rto.translate(-x, 0);
			rfrom.left += w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransRevealUpLeft:							// 22
			rto.translate(-x, -y);
			rfrom.top += h - clipRect.findIntersectingRect(rto).height();
			rfrom.left += w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransDissolvePixelsFast:						// 23
		case kTransDissolveBoxyRects:						// 24
		case kTransDissolveBoxySquares:						// 25
		case kTransDissolvePatterns:						// 26
		case kTransRandomRows:								// 27
		case kTransRandomColumns:							// 28
			// Dissolve
			break;

		case kTransCoverDown:								// 29
			rto.setHeight(h);
			rto.translate(0, -h + y);
			rfrom.top += h - clipRect.findIntersectingRect(rto).height();
			rto.clip(clipRect);
			break;

		case kTransCoverDownLeft:							// 30
			rto.translate(w - x, -h + y);
			rfrom.top += h - clipRect.findIntersectingRect(rto).height();
			rfrom.right -= w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransCoverDownRight:							// 31
			rto.translate(-w + x, -h + y);
			rfrom.top += h - clipRect.findIntersectingRect(rto).height();
			rfrom.left += w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransCoverLeft:								// 32
			rto.translate(w - x, 0);
			rfrom.right -= w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransCoverRight:								// 33
			rto.translate(-w + x, 0);
			rfrom.left += w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransCoverUp:									// 34
			rto.translate(0, h - y);
			rfrom.bottom -= h - clipRect.findIntersectingRect(rto).height();
			rto.clip(clipRect);
			break;

		case kTransCoverUpLeft:								// 35
			rto.translate(w - x, h - y);
			rfrom.bottom -= h - clipRect.findIntersectingRect(rto).height();
			rfrom.right -= w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransCoverUpRight:							// 36
			rto.translate(-w + x, h - y);
			rfrom.bottom -= h - clipRect.findIntersectingRect(rto).height();
			rfrom.left += w - clipRect.findIntersectingRect(rto).width();
			rto.clip(clipRect);
			break;

		case kTransVenetianBlind:							// 37
		case kTransCheckerboard:							// 38
		case kTransStripsBottomBuildLeft:					// 39
		case kTransStripsBottomBuildRight:					// 40
		case kTransStripsLeftBuildDown:						// 41
		case kTransStripsLeftBuildUp:						// 42
		case kTransStripsRightBuildDown:					// 43
		case kTransStripsRightBuildUp:						// 44
		case kTransStripsTopBuildLeft:						// 45
		case kTransStripsTopBuildRight:						// 46
			// Multipass
			break;

		case kTransZoomOpen:								// 47
		case kTransZoomClose:								// 48
			// Zoom
			break;

		case kTransVerticalBinds:							// 49
			// Multipass
			break;

		case kTransDissolveBitsFast:						// 50
		case kTransDissolvePixels:							// 51
		case kTransDissolveBits:							// 52
			// Dissolve
			break;

		default:
			warning("Window::playTransition(): Unhandled transition type %s %d %d", transProps[t.type].name, t.duration, t.chunkSize);
			// fallthrough

		case kTransNone:
			stop = true;
			break;
		}

		if (stop)
			break;

		composeSurface->blitFrom(*blitFrom, rfrom, Common::Point(rto.left, rto.top));

		if (!showTransStep(t, clipRect, &nextFrame, i))
			break;
	}

	debugC(2, kDebugImages, "Window::playTransition(): Transition %d finished in %d ms", t.type, g_system->getMillis() - transStartTime);
}

static int getLog2(int n) {
	int res;

	for (res = 0; n != 0; res++)
		n >>= 1;

	return res;
}

static uint32 randomSeed[33] = {
	0x00000000UL,
	0x00000000UL, 0x00000003UL, 0x00000006UL, 0x0000000cUL,
	0x00000014UL, 0x00000030UL, 0x00000060UL, 0x000000b8UL,
	0x00000110UL, 0x00000240UL, 0x00000500UL, 0x00000ca0UL,
	0x00001b00UL, 0x00003500UL, 0x00006000UL, 0x0000b400UL,
	0x00012000UL, 0x00020400UL, 0x00072000UL, 0x00090000UL,
	0x00140000UL, 0x00300000UL, 0x00420000UL, 0x00d80000UL,
	0x01200000UL, 0x03880000UL, 0x07200000UL, 0x09000000UL,
	0x14000000UL, 0x32800000UL, 0x48000000UL, 0xa3000000UL
};

// Draws the frame. Each separate area which has changed appears with the dissolve of its sprite
bool Window::playDissolvesVW(RenderMode mode) {
	Score *score = getCurrentMovie()->getScore();
	Graphics::ManagedSurface *composeSurface = _window->getSurface();
	const Common::Rect stage(composeSurface->w, composeSurface->h);
	Graphics::ManagedSurface nextFrame(composeSurface->w, composeSurface->h, g_director->_pixelformat);
	nextFrame.copyFrom(*composeSurface);

	score->updateSprites(mode);

	struct Area {
		Common::Rect rect;
		int channel;	// The last one with a dissolve
	};

	Common::Array<Area> areas;
	if (_dissolvesVW.contains(0)) {
		// The player fills the screen
		areas.push_back({ Common::Rect(MAX<int>(stage.width(), 640), MAX<int>(stage.height(), 480)), 0 });
	} else {
		for (uint i = 0; i < score->_channels.size(); i++) {
			Channel *channel = score->_channels[i];
			if (!channel->_needsDraw)
				continue;

			Area area = { channel->getBbox(), _dissolvesVW.contains(i) ? (int)i : -1 };
			if (area.rect.isEmpty())
				area.rect = channel->_lastRenderedBbox;
			else if (!channel->_lastRenderedBbox.isEmpty())
				area.rect.extend(channel->_lastRenderedBbox);

			area.rect.clip(stage);
			area.rect.left &= ~15;
			if (area.rect.isEmpty())
				continue;

			// The larger area can touch others
			for (uint j = 0; j < areas.size();) {
				if (areas[j].rect.intersects(area.rect)) {
					area.rect.extend(areas[j].rect);
					area.channel = MAX(area.channel, areas[j].channel);
					areas.remove_at(j);
					j = 0;
				} else {
					j++;
				}
			}

			areas.push_back(area);
		}
	}

	render(false, &nextFrame);

	bool isShown = true;
	for (auto &it : areas) {
		DissolveVW dissolve;
		if (it.channel >= 0) {
			dissolve = _dissolvesVW[it.channel];
			_dissolvesVW.erase(it.channel);
		}

		// After pixels have dissolved, the original does not show the other areas until they are drawn again
		if (!isShown)
			continue;

		if (it.channel >= 0) {
			dissolveVW(dissolve, it.rect, nextFrame);
			_window->setDirty(true);
			isShown = !dissolve.isRandom;
			if (dissolve.amount > 0 && dissolve.amount < 100)	// It stays like this
				continue;
		}

		it.rect.clip(stage);
		composeSurface->blitFrom(nextFrame, it.rect, Common::Point(it.rect.left, it.rect.top));
		_window->setDirty(true);
	}

	g_director->draw();

	return true;
}

// The original has no clock here, the times are measured (Macintosh II). With 6 patterns it never ends
void Window::dissolveVW(const DissolveVW &dissolve, const Common::Rect &r, const Graphics::ManagedSurface &nextFrame) {
	Graphics::ManagedSurface *composeSurface = _window->getSurface();
	const uint32 width = r.width();
	const uint32 total = width * r.height();
	const uint32 start = g_system->getMillis();
	auto copyPixel = [&](int x, int y) {
		if (x < composeSurface->w && y < composeSurface->h)
			composeSurface->setPixel(x, y, nextFrame.getPixel(x, y));
	};

	if (!dissolve.isRandom) {
		static const byte patterns[][8] = {
			{ 0x02, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
			{ 0x02, 0x04, 0x08, 0x10, 0x00, 0x00, 0x00, 0x00 },
			{ 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x00 },
			{ 0x03, 0x06, 0x0c, 0x18, 0x30, 0x60, 0xc0, 0x80 },
			{ 0x48, 0x91, 0x23, 0x46, 0x8c, 0x19, 0x32, 0x64 },
			{ 0x37, 0x6e, 0xdc, 0xb9, 0x73, 0xe6, 0xcc, 0x98 },
			{ 0xfc, 0xf9, 0xf3, 0xe7, 0xcf, 0x9f, 0x3f, 0x7f },
			{ 0xfd, 0xfb, 0xf7, 0xef, 0xdf, 0xbf, 0x7f, 0xff },
			{ 0xfd, 0xfb, 0xf7, 0xef, 0xef, 0xff, 0xff, 0xff },
			{ 0xfd, 0xfb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }
		};

		const uint32 kPixelsPerMilli = 1200;
		for (int i = 1; i <= dissolve.rate; i++) {
			const int pattern = 11 * i / (dissolve.rate + 1);
			for (int y = r.top; pattern && y < r.bottom; y++) {
				for (int x = r.left; x < r.right; x++) {
					if (patterns[pattern - 1][y & 7] & (0x80 >> (x & 7)))
						copyPixel(x, y);
				}
			}

			_window->setDirty(true);
			g_director->draw();
			if (_vm->processSysEvents(true))
				return;

			const uint32 end = start + i * total / kPixelsPerMilli, now = g_system->getMillis();
			g_director->delayMillis(end > now ? end - now : 1);
		}

		return;
	}

	const uint32 kCyclesPerMilli = 15667, kPixelCycles = 48, kDelayCycles = 40, kStepMillis = 17;
	const uint32 seed = randomSeed[MAX(getLog2(total - 1), 2)];
	const uint32 cycles = kPixelCycles + (dissolve.rate > 1 ? dissolve.rate * kDelayCycles : 0);
	uint32 left = total / 100 * dissolve.amount;
	if (dissolve.amount == 0 || dissolve.amount == 100)
		left = total;
	uint32 count = 0, steps = 0;

	// The first pixel is not part of the sequence
	copyPixel(r.left, r.top);

	for (uint32 pos = seed; pos && left; pos = pos == 1 ? 0 : (pos & 1) ? (pos >> 1) ^ seed : pos >> 1) {
		if (pos < total) {
			copyPixel(r.left + pos % width, r.top + pos / width);
			left--;
		}

		count++;
		if ((uint64)count * cycles < (uint64)(steps + 1) * kStepMillis * kCyclesPerMilli)
			continue;

		steps++;
		_window->setDirty(true);
		g_director->draw();
		if (_vm->processSysEvents(true))
			return;

		const uint32 end = start + steps * kStepMillis, now = g_system->getMillis();
		if (end > now)
			g_director->delayMillis(end - now);
	}
}

void Window::dissolveTrans(TransParams &t, Common::Rect &clipRect, Graphics::ManagedSurface *nextFrame) {
	Graphics::ManagedSurface *composeSurface = _window->getSurface();
	int w = clipRect.width();
	int h = clipRect.height();
	byte pixmask[8];
	memset(pixmask, 0, 8);

	// The size of a block in pixels
	t.xStepSize = 1;
	t.yStepSize = 1;

	const bool isNew = g_director->getVersion() >= 700;
	const int chunk = t.chunkSize;
	bool isPixels = false;

	switch (t.type) {
	case kTransDissolveBitsFast:
	case kTransDissolveBits:
		isPixels = true;

		// The chunk size is in bits, but in high color at least whole pixels are copied
		if (g_director->_pixelformat.bytesPerPixel > 1) {
			t.xStepSize = MAX<int>(1, t.chunkSize / (8 * g_director->_pixelformat.bytesPerPixel));
			w = (w + t.xStepSize - 1) / t.xStepSize;
		} else if (t.chunkSize >= 32) {
			w = (w + 3) >> 2;
			t.xStepSize = 4;
		} else if (t.chunkSize >= 16) {
			w = (w + 1) >> 1;
			t.xStepSize = 2;
		} else if (t.chunkSize >= 8) {
			t.xStepSize = 1;
		} else if (t.chunkSize >= 4) {
			w <<= 1;
			t.xStepSize = -2;
			pixmask[0] = 0x0f;
			pixmask[1] = 0xf0;
		} else if (t.chunkSize >= 2) {
			w <<= 2;
			t.xStepSize = -4;

			for (int i = 0; i < 4; i++)
				pixmask[i] = 0x3 << (i * 2);
		} else {
			w <<= 3;
			t.xStepSize = -8;

			for (int i = 0; i < 8; i++)
				pixmask[i] = 1 << i;
		}
		break;

	case kTransRandomRows:
		t.xStepSize = w;
		t.yStepSize = isNew ? chunk : divUp(h, MAX(h / chunk, 1));
		break;

	case kTransRandomColumns:
		t.xStepSize = isNew ? chunk : divUp(w, MAX(w / chunk, 1));
		t.yStepSize = h;
		break;

	case kTransDissolveBoxySquares:
	case kTransDissolveBoxyRects:
		{
			// The shorter side has as many blocks as chunks fit into it
			const int count = MAX(MIN(w, h) / chunk, 1);
			const bool isWide = isNew ? w >= h : w > h;
			t.xStepSize = t.yStepSize = isNew ? chunk : divUp(isWide ? h : w, count);

			if (t.type == kTransDissolveBoxyRects) {
				int &longer = isWide ? t.xStepSize : t.yStepSize;
				longer = isNew ? MAX(w, h) / count : divUp(MAX(w, h), count);
			}
		}
		break;

	default:
		isPixels = true;
		break;
	}

	if (!isPixels) {
		w = divUp(w, t.xStepSize);
		h = divUp(h, t.yStepSize);
	}

	// All positions come in a pseudo random order, the lower bits are the column
	const bool isBoxes = t.type == kTransDissolveBoxyRects || t.type == kTransDissolveBoxySquares;
	const bool isShort = isPixels || isNew;
	const int xBits = getLog2(isShort ? w - 1 : w), yBits = getLog2(isShort ? h - 1 : h);
	const uint32 seed = randomSeed[isPixels ? xBits + yBits : MAX(xBits + yBits, 2)];
	uint32 pos = isPixels ? seed : 1;
	const uint32 first = pos;
	int perStep = 1;

	if (isPixels) {
		int limit = (1 << (xBits + yBits)) - 1;
		while (limit > (isNew ? 64 : 128)) {
			perStep <<= 1;
			limit >>= 1;
		}

		initTransSteps(t, limit + 1, false);
	} else if (isNew) {
		perStep = MIN(w, h);
		initTransSteps(t, MAX(w, h));
	} else {
		initTransSteps(t, w * h);
	}

	// The fast ones have no delay between the pictures. Here they take the shortest time in which one can see them
	const uint32 end = t.startTime + t.duration;
	const bool isFast = t.type == kTransDissolvePixelsFast || t.type == kTransDissolveBitsFast;
	if (isFast) {
		t.duration = 250;
		initTransSteps(t, t.limit, false);
	}

	int done = 0;
	bool isEnd = false;
	for (int i = 1; i <= t.steps; i++) {
		int count = getTransPos(t, i) * perStep;
		if (isBoxes && g_director->getVersion() < 500)
			count = i * t.limit / t.steps + 1;	// One ahead

		while (done < count && !isEnd) {
			int x = pos & ((1 << xBits) - 1), y = pos >> xBits;
			if (!isPixels && pos == 1)
				x = y = 0;

			const bool isInside = x < w && y < h;
			if (isInside && t.xStepSize >= 1) {
				Common::Rect r(t.xStepSize, t.yStepSize);
				r.moveTo(clipRect.left + x * t.xStepSize, clipRect.top + y * t.yStepSize);
				r.clip(clipRect);
				if (!r.isEmpty())
					composeSurface->copyRectToSurface(*nextFrame, r.left, r.top, r);
			} else if (isInside) {
				const byte mask = pixmask[x % -t.xStepSize];
				x = clipRect.left + x / -t.xStepSize;
				byte *dst = (byte *)composeSurface->getBasePtr(x, clipRect.top + y);
				const byte *src = (const byte *)nextFrame->getBasePtr(x, clipRect.top + y);

				*dst = (*dst & ~mask) | (*src & mask);
			}

			// Of the pixels those outside count too
			if (isInside || isPixels)
				done++;
			pos = (pos & 1) ? (pos >> 1) ^ seed : pos >> 1;
			isEnd = pos == first;
		}

		if (!showTransStep(t, clipRect, nextFrame, i))
			return;
	}

	// Up to D6 the rows have one more delay at the end
	if (t.type == kTransRandomRows && !isNew && t.limit > 1)
		g_director->delayMillis(t.duration / t.limit);

	// Up to D4 the time of the transition passes nevertheless
	const uint32 now = g_system->getMillis();
	if (isFast && g_director->getVersion() < 500 && end > now)
		g_director->delayMillis(end - now);
}

static byte dissolvePatterns[][8] = {
	{ 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x80, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00 },
	{ 0x88, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00 },
	{ 0x88, 0x00, 0x00, 0x00, 0x88, 0x00, 0x00, 0x00 },
	{ 0x88, 0x00, 0x20, 0x00, 0x88, 0x00, 0x00, 0x00 },
	{ 0x88, 0x00, 0x20, 0x00, 0x88, 0x00, 0x02, 0x00 },
	{ 0x88, 0x00, 0x22, 0x00, 0x88, 0x00, 0x02, 0x00 },
	{ 0x88, 0x00, 0x22, 0x00, 0x88, 0x00, 0x22, 0x00 },
	{ 0xa8, 0x00, 0x22, 0x00, 0x88, 0x00, 0x22, 0x00 },
	{ 0xa8, 0x00, 0x22, 0x00, 0x8a, 0x00, 0x22, 0x00 },
	{ 0xaa, 0x00, 0x22, 0x00, 0x8a, 0x00, 0x22, 0x00 },
	{ 0xaa, 0x00, 0x22, 0x00, 0xaa, 0x00, 0x22, 0x00 },
	{ 0xaa, 0x00, 0xa2, 0x00, 0xaa, 0x00, 0x22, 0x00 },
	{ 0xaa, 0x00, 0xa2, 0x00, 0xaa, 0x00, 0x2a, 0x00 },
	{ 0xaa, 0x00, 0xaa, 0x00, 0xaa, 0x00, 0x2a, 0x00 },
	{ 0xaa, 0x00, 0xaa, 0x00, 0xaa, 0x00, 0xaa, 0x00 },
	{ 0xaa, 0x40, 0xaa, 0x00, 0xaa, 0x00, 0xaa, 0x00 },
	{ 0xaa, 0x40, 0xaa, 0x00, 0xaa, 0x04, 0xaa, 0x00 },
	{ 0xaa, 0x44, 0xaa, 0x00, 0xaa, 0x04, 0xaa, 0x00 },
	{ 0xaa, 0x44, 0xaa, 0x00, 0xaa, 0x44, 0xaa, 0x00 },
	{ 0xaa, 0x44, 0xaa, 0x10, 0xaa, 0x44, 0xaa, 0x00 },
	{ 0xaa, 0x44, 0xaa, 0x10, 0xaa, 0x44, 0xaa, 0x01 },
	{ 0xaa, 0x44, 0xaa, 0x11, 0xaa, 0x44, 0xaa, 0x01 },
	{ 0xaa, 0x44, 0xaa, 0x11, 0xaa, 0x44, 0xaa, 0x11 },
	{ 0xaa, 0x54, 0xaa, 0x11, 0xaa, 0x44, 0xaa, 0x11 },
	{ 0xaa, 0x54, 0xaa, 0x11, 0xaa, 0x45, 0xaa, 0x11 },
	{ 0xaa, 0x55, 0xaa, 0x11, 0xaa, 0x45, 0xaa, 0x11 },
	{ 0xaa, 0x55, 0xaa, 0x11, 0xaa, 0x55, 0xaa, 0x11 },
	{ 0xaa, 0x55, 0xaa, 0x51, 0xaa, 0x55, 0xaa, 0x11 },
	{ 0xaa, 0x55, 0xaa, 0x51, 0xaa, 0x55, 0xaa, 0x15 },
	{ 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x15 },
	{ 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55 },
	{ 0xea, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55 },
	{ 0xea, 0x55, 0xaa, 0x55, 0xae, 0x55, 0xaa, 0x55 },
	{ 0xee, 0x55, 0xaa, 0x55, 0xae, 0x55, 0xaa, 0x55 },
	{ 0xee, 0x55, 0xaa, 0x55, 0xee, 0x55, 0xaa, 0x55 },
	{ 0xee, 0x55, 0xba, 0x55, 0xee, 0x55, 0xaa, 0x55 },
	{ 0xee, 0x55, 0xba, 0x55, 0xee, 0x55, 0xab, 0x55 },
	{ 0xee, 0x55, 0xbb, 0x55, 0xee, 0x55, 0xab, 0x55 },
	{ 0xee, 0x55, 0xbb, 0x55, 0xee, 0x55, 0xbb, 0x55 },
	{ 0xfe, 0x55, 0xbb, 0x55, 0xee, 0x55, 0xbb, 0x55 },
	{ 0xfe, 0x55, 0xbb, 0x55, 0xef, 0x55, 0xbb, 0x55 },
	{ 0xff, 0x55, 0xbb, 0x55, 0xef, 0x55, 0xbb, 0x55 },
	{ 0xff, 0x55, 0xbb, 0x55, 0xff, 0x55, 0xbb, 0x55 },
	{ 0xff, 0x55, 0xfb, 0x55, 0xff, 0x55, 0xbb, 0x55 },
	{ 0xff, 0x55, 0xfb, 0x55, 0xff, 0x55, 0xbf, 0x55 },
	{ 0xff, 0x55, 0xff, 0x55, 0xff, 0x55, 0xbf, 0x55 },
	{ 0xff, 0x55, 0xff, 0x55, 0xff, 0x55, 0xff, 0x55 },
	{ 0xff, 0xd5, 0xff, 0x55, 0xff, 0x55, 0xff, 0x55 },
	{ 0xff, 0xd5, 0xff, 0x55, 0xff, 0x5d, 0xff, 0x55 },
	{ 0xff, 0xdd, 0xff, 0x55, 0xff, 0x5d, 0xff, 0x55 },
	{ 0xff, 0xdd, 0xff, 0x55, 0xff, 0xdd, 0xff, 0x55 },
	{ 0xff, 0xdd, 0xff, 0x75, 0xff, 0xdd, 0xff, 0x55 },
	{ 0xff, 0xdd, 0xff, 0x75, 0xff, 0xdd, 0xff, 0x57 },
	{ 0xff, 0xdd, 0xff, 0x77, 0xff, 0xdd, 0xff, 0x57 },
	{ 0xff, 0xdd, 0xff, 0x77, 0xff, 0xdd, 0xff, 0x77 },
	{ 0xff, 0xfd, 0xff, 0x77, 0xff, 0xdd, 0xff, 0x77 },
	{ 0xff, 0xfd, 0xff, 0x77, 0xff, 0xdf, 0xff, 0x77 },
	{ 0xff, 0xff, 0xff, 0x77, 0xff, 0xdf, 0xff, 0x77 },
	{ 0xff, 0xff, 0xff, 0x77, 0xff, 0xff, 0xff, 0x77 },
	{ 0xff, 0xff, 0xff, 0xf7, 0xff, 0xff, 0xff, 0x77 },
	{ 0xff, 0xff, 0xff, 0xf7, 0xff, 0xff, 0xff, 0x7f },
	{ 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f },
	{ 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }
};

void Window::dissolvePatternsTrans(TransParams &t, Common::Rect &clipRect, Graphics::ManagedSurface *nextFrame) {
	Graphics::ManagedSurface *composeSurface = _window->getSurface();
	int patternSteps = 64;

	for (int i = 0; i < t.steps; i++) {
		int patternIndex = (patternSteps - 1) * (i + 1) / t.steps;
		uint32 startTime = g_system->getMillis();
		for (int y = clipRect.top; y < clipRect.bottom; y++) {
			byte pat = dissolvePatterns[patternIndex][y % 8];
			if (g_director->_pixelformat.bytesPerPixel == 1) {

				byte *dst = (byte *)composeSurface->getBasePtr(clipRect.left, y);
				byte *src = (byte *)nextFrame->getBasePtr(clipRect.left, y);

				for (int x = clipRect.left; x < clipRect.right;) {
					byte mask = 0x80;
					for (int b = 0; b < 8 && x < clipRect.right; b++, x++) {
						if (pat & mask)
							*dst = *src;

						dst++;
						src++;
						mask >>= 1;
					}
				}
			} else if (g_director->_pixelformat.bytesPerPixel == 2) {
				uint16 *dst = (uint16 *)composeSurface->getBasePtr(clipRect.left, y);
				uint16 *src = (uint16 *)nextFrame->getBasePtr(clipRect.left, y);

				for (int x = clipRect.left; x < clipRect.right;) {
					byte mask = 0x80;
					for (int b = 0; b < 8 && x < clipRect.right; b++, x++) {
						if (pat & mask)
							*dst = *src;
						dst++;
						src++;
						mask >>= 1;
					}
				}
			} else {
				uint32 *dst = (uint32 *)composeSurface->getBasePtr(clipRect.left, y);
				uint32 *src = (uint32 *)nextFrame->getBasePtr(clipRect.left, y);

				for (int x = clipRect.left; x < clipRect.right;) {
					byte mask = 0x80;
					for (int b = 0; b < 8 && x < clipRect.right; b++, x++) {
						if (pat & mask)
							*dst = *src;

						dst++;
						src++;
						mask >>= 1;
					}
				}
			}
		}

		stepTransition(t, i);

		g_lingo->executePerFrameHook(t.frame, i + 1, false);

		if (_vm->processSysEvents(true)) {
			exitTransition(t, nextFrame, clipRect);
			break;
		}

		uint32 endTime = g_system->getMillis();
		int diff = MAX(0, (int)t.stepDuration - (int)(endTime - startTime));
		debugC(6, kDebugImages, "Window::dissolvePatternsTrans(): delaying for %d", diff);
		g_director->delayMillis(diff);
	}
}

void Window::transMultiPass(TransParams &t, Common::Rect &clipRect, Graphics::ManagedSurface *nextFrame) {
	Graphics::ManagedSurface *composeSurface = _window->getSurface();
	Common::Rect rto;
	uint w = clipRect.width();
	uint h = clipRect.height();
	bool flag = false;

	Common::Array<Common::Rect> rects;
	rects.reserve(128);

	for (uint16 i = 0; i < t.steps; i++) {
		uint32 startTime = g_system->getMillis();

		bool stop = false;
		rto = clipRect;

		switch (t.type) {
		case kTransVenetianBlind:							// 37
			rto.setHeight(t.yStepSize * (i + 1));
			for (int r = 0; r < t.blinds; r++) {
				rto.moveTo(0, r * t.stripSize);
				rects.push_back(rto);
			}
			break;

		case kTransCheckerboard:							// 38
			rto.setWidth(t.stripSize);
			rto.setHeight((i % ((t.steps + 1) / 2)) * t.chunkSize);

			flag = i + i > t.steps;

			for (int y = 0; y < t.yStepSize; y++) {
				for (int x = 0; x < t.xStepSize; x++) {
					if ((x & 2) ^ (y & 2) ^ (int)flag) {
						rto.moveTo(x * t.stripSize, y * t.stripSize);
						rects.push_back(rto);
					}
				}
			}
			break;

		case kTransStripsBottomBuildLeft:					// 39
			for (int r = 0; r < kNumStrips; r++) {
				int len = t.yStepSize * i - (kNumStrips - r - 1) * t.stripSize;
				if (len > 0) {
					rto.setHeight(len);
					rto.setWidth(t.xStepSize);
					rto.moveTo(t.xStepSize * r, h - len);
					rects.push_back(rto);
				}
			}
			break;

		case kTransStripsBottomBuildRight:					// 40
			for (int r = 0; r < kNumStrips; r++) {
				int len = t.yStepSize * i - r * t.stripSize;
				if (len > 0) {
					rto.setHeight(len);
					rto.setWidth(t.xStepSize);
					rto.moveTo(t.xStepSize * r, h - len);
					rects.push_back(rto);
				}
			}
			break;

		case kTransStripsLeftBuildDown:						// 41
			for (int r = 0; r < kNumStrips; r++) {
				int len = t.xStepSize * i - r * t.stripSize;
				if (len > 0) {
					rto.setWidth(len);
					rto.setHeight(t.yStepSize);
					rto.moveTo(0, t.yStepSize * r);
					rects.push_back(rto);
				}
			}
			break;

		case kTransStripsLeftBuildUp:						// 42
			for (int r = 0; r < kNumStrips; r++) {
				int len = t.xStepSize * i - (kNumStrips - r - 1) * t.stripSize;
				if (len > 0) {
					rto.setWidth(len);
					rto.setHeight(t.yStepSize);
					rto.moveTo(0, t.yStepSize * r);
					rects.push_back(rto);
				}
			}
			break;

		case kTransStripsRightBuildDown:					// 43
			for (int r = 0; r < kNumStrips; r++) {
				int len = t.xStepSize * i - r * t.stripSize;
				if (len > 0) {
					rto.setWidth(len);
					rto.setHeight(t.yStepSize);
					rto.moveTo(w - len, t.yStepSize * r);
					rects.push_back(rto);
				}
			}
			break;

		case kTransStripsRightBuildUp:						// 44
			for (int r = 0; r < kNumStrips; r++) {
				int len = t.xStepSize * i - (kNumStrips - r - 1) * t.stripSize;
				if (len > 0) {
					rto.setWidth(len);
					rto.setHeight(t.yStepSize);
					rto.moveTo(w - len, t.yStepSize * r);
					rects.push_back(rto);
				}
			}
			break;

		case kTransStripsTopBuildLeft:						// 45
			for (int r = 0; r < kNumStrips; r++) {
				int len = t.yStepSize * i - (kNumStrips - r - 1) * t.stripSize;
				if (len > 0) {
					rto.setHeight(len);
					rto.setWidth(t.xStepSize);
					rto.moveTo(t.xStepSize * r, 0);
					rects.push_back(rto);
				}
			}
			break;

		case kTransStripsTopBuildRight:						// 46
			for (int r = 0; r < kNumStrips; r++) {
				int len = t.yStepSize * i - r * t.stripSize;
				if (len > 0) {
					rto.setHeight(len);
					rto.setWidth(t.xStepSize);
					rto.moveTo(t.xStepSize * r, 0);
					rects.push_back(rto);
				}
			}
			break;

		case kTransVerticalBinds:							// 49
			rto.setWidth(t.xStepSize * (i + 1));
			for (int r = 0; r < t.blinds; r++) {
				rto.moveTo(r * t.stripSize, 0);
				rects.push_back(rto);
			}
			break;

		default:
			warning("Window::transMultiPass(): Unhandled transition type %s %d %d", transProps[t.type].name, t.duration, t.chunkSize);
			stop = true;
			break;
		}

		if (stop)
			break;

		for (uint r = 0; r < rects.size(); r++) {
			rto = rects[r];
			rto.translate(clipRect.left, clipRect.top);
			rto.clip(clipRect);

			if (rto.height() > 0 && rto.width() > 0) {
				composeSurface->blitFrom(*nextFrame, rto, Common::Point(rto.left, rto.top));
			}
		}
		stepTransition(t, i);
		rects.clear();

		g_lingo->executePerFrameHook(t.frame, i, false);

		uint32 endTime = g_system->getMillis();
		int diff = MAX(0, (int)t.stepDuration - (int)(endTime - startTime));
		debugC(6, kDebugImages, "Window::transMultiPass(): delaying for %d", diff);
		g_director->delayMillis(diff);

		if (_vm->processSysEvents(true)) {
			exitTransition(t, nextFrame, clipRect);
			break;
		}

	}
}

void Window::transZoom(TransParams &t, Common::Rect &clipRect, Graphics::ManagedSurface *currentFrame, Graphics::ManagedSurface *nextFrame) {
	Graphics::ManagedSurface *composeSurface = _window->getSurface();
	Common::Rect r = clipRect;
	uint w = clipRect.width();
	uint h = clipRect.height();
	t.steps >>= 1;
	t.xStepSize <<= 1;
	t.yStepSize <<= 1;
	t.steps += 1;

	DirectorPlotData pd(g_director, kLineTopBottomSprite, kInkTypeReverse, 0, _wm->_colorWhite, _wm->_colorBlack);
	pd.destRect = clipRect;
	pd.dst = composeSurface;

	Graphics::Primitives *primitives = g_director->getInkPrimitives();

	for (uint16 i = 1; i < t.steps; i++) {
		uint32 startTime = g_system->getMillis();

		// FIXME: figure out the bounding box of the drawn bits
		composeSurface->copyRectToSurface(*currentFrame, clipRect.left, clipRect.top, clipRect);

		for (int s = 2; s >= 0; s--) {
			if (i - s < 0 || i - s > t.steps - 2)
				continue;

			if (t.type == kTransZoomOpen) {
				r.setHeight(t.yStepSize * (i - s) * 2 / TSTEP_FRAC);
				r.setWidth(t.xStepSize * (i - s) * 2 / TSTEP_FRAC);
				r.moveTo(clipRect.left + w / 2 - t.xStepSize * (i - s) / TSTEP_FRAC, clipRect.top + h / 2 - t.yStepSize * (i - s) / TSTEP_FRAC);
			} else {
				r.setHeight(h - t.yStepSize * (i - s) * 2 / TSTEP_FRAC);
				r.setWidth(w - t.xStepSize * (i - s) * 2 / TSTEP_FRAC);
				r.moveTo(clipRect.left + t.xStepSize * (i - s) / TSTEP_FRAC, clipRect.top + t.yStepSize * (i - s) / TSTEP_FRAC);
			}

			primitives->drawLine(r.left,  r.top,    r.right, r.top,    _wm->_colorBlack, &pd);
			primitives->drawLine(r.right, r.top,    r.right, r.bottom, _wm->_colorBlack, &pd);
			primitives->drawLine(r.left,  r.bottom, r.right, r.bottom, _wm->_colorBlack, &pd);
			primitives->drawLine(r.left,  r.top,    r.left,  r.bottom, _wm->_colorBlack, &pd);
		}

		r.setHeight(t.yStepSize * i * 2 / TSTEP_FRAC);
		r.setWidth(t.xStepSize * i * 2 / TSTEP_FRAC);
		r.moveTo(clipRect.left + w / 2 - t.xStepSize * i / TSTEP_FRAC, clipRect.top + h / 2 - t.yStepSize * i / TSTEP_FRAC);

		if (_vm->processSysEvents(true)) {
			exitTransition(t, nextFrame, clipRect);
			break;
		}

		stepTransition(t, i);

		uint32 endTime = g_system->getMillis();
		int diff = MAX(0, (int)t.stepDuration - (int)(endTime - startTime));
		debugC(6, kDebugImages, "Window::transZoom(): delaying for %d", diff);
		g_director->delayMillis(diff);

		g_lingo->executePerFrameHook(t.frame, i, false);
	}

	render(true, composeSurface);
	_window->setDirty(true);
	g_director->draw();
}

void Window::initTransParams(TransParams &t, Common::Rect &clipRect) {
	int w = clipRect.width();
	int h = clipRect.height();
	const TransitionAlgo algo = transProps[t.type].algo;
	const bool isHalf = algo == kTransAlgoCenterOut || algo == kTransAlgoEdgesIn || algo == kTransAlgoZoom;

	if (isHalf) {
		w = (w + 1) >> 1;	// round up
		h = (h + 1) >> 1;
	}

	// If we requested fast transitions, speed everything up
	// Ensure the chunksize isn't larger than the amount of pixels.
	if (debugChannelSet(-1, kDebugFast))
		t.chunkSize = CLIP<uint>(t.chunkSize * 16, 1, MAX(MIN(w, h), 1));

	const uint maxSteps = MAX_STEPS(t.duration);
	int limit = -1;
	switch (transProps[t.type].dir) {
	case kTransDirHorizontal:
		limit = w / t.chunkSize;
		break;

	case kTransDirVertical:
		limit = h / t.chunkSize;
		break;

	case kTransDirBoth:
		limit = MIN(w, h) / t.chunkSize;
		break;

	// Multipass algorithms, using pixel sizing
	case kTransDirStepsH:
		{
			uint minChunkSize = (w - 1)/((maxSteps/2) - 1);
			t.xStepSize = MAX(t.chunkSize, minChunkSize);
			t.yStepSize = (h + kNumStrips - 1) / kNumStrips;
			t.stripSize = (w + kNumStrips - 1) / kNumStrips;
			t.steps = ((w + t.xStepSize - 1) / t.xStepSize) * 2;
		}
		break;

	case kTransDirStepsV:
		{
			uint minChunkSize = (h - 1)/((maxSteps/2) - 1);
			t.xStepSize = (w + kNumStrips - 1) / kNumStrips;
			t.yStepSize = MAX(t.chunkSize, minChunkSize);
			t.stripSize = (h + kNumStrips - 1) / kNumStrips;
			t.steps = ((h + t.yStepSize - 1) / t.yStepSize) * 2;
		}
		break;

	case kTransDirCheckers:
		if (w > h)
			t.stripSize = (w + kNumStrips - 1) / kNumStrips;
		else
			t.stripSize = (h + kNumStrips - 1) / kNumStrips;

		t.steps = ((t.stripSize + t.chunkSize - 1) / t.chunkSize) * 2 + 2;
		t.xStepSize = (w + t.stripSize - 1) / t.stripSize;		// number of checkers
		t.yStepSize = (h + t.stripSize - 1) / t.stripSize;		// number of checkers
		break;

	case kTransDirBlindsV:
		t.xStepSize = t.chunkSize;
		t.stripSize = (w + t.blinds - 1) / t.blinds;
		t.steps = (t.stripSize + t.xStepSize - 1) / t.xStepSize;
		break;

	case kTransDirBlindsH:
		t.yStepSize = t.chunkSize;
		t.stripSize = (h + t.blinds - 1) / t.blinds;
		t.steps = (t.stripSize + t.yStepSize - 1) / t.yStepSize;
		break;

	case kTransDirDissolve:
		if (t.type == kTransDissolvePixelsFast ||
			t.type == kTransDissolveBitsFast)
			t.duration = 250;						// Smallest possible delay
		t.steps = MIN<int>(MAX_STEPS(t.duration), 64);
		t.stepDuration = t.duration / t.steps;
		break;

	default:
		return;
	}

	if (limit < 0) {
		if (debugChannelSet(-1, kDebugFast))
			t.steps = 1;

		t.stepDuration = t.duration / t.steps;
		return;
	}

	const bool isOldEdgesIn = t.type == kTransEdgesInSquare && g_director->getVersion() < 700;
	if (isOldEdgesIn)
		limit = MIN(clipRect.width(), clipRect.height()) / 2 / t.chunkSize;

	t.isLastAtOnce = algo == kTransAlgoZoom;
	initTransSteps(t, limit);

	if (algo == kTransAlgoZoom) {
		t.xStepSize = (w * TSTEP_FRAC) / t.steps;
		t.yStepSize = (h * TSTEP_FRAC) / t.steps;
		return;
	}

	// The first small step has the remainder too
	t.xpos = w % t.limit;
	t.ypos = h % t.limit;
	t.xStepSize = w / t.limit;
	t.yStepSize = h / t.limit;

	if (g_director->getVersion() >= 700) {
		if (!isHalf && transProps[t.type].dir != kTransDirBoth && limit > 0)
			t.xStepSize = t.yStepSize = t.chunkSize;
	} else if (isOldEdgesIn) {
		t.xpos = 0;		// But not in this direction
	}
}

} // End of namespace Director
