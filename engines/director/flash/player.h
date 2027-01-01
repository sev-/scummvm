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

#ifndef DIRECTOR_FLASH_PLAYER_H
#define DIRECTOR_FLASH_PLAYER_H

#include "common/str-array.h"
#include "director/flash/edittext.h"
#include "director/flash/script.h"

namespace Director {

namespace Flash {

enum ButtonState {
	kButtonIdle,
	kButtonOverUp,		// The mouse is above it
	kButtonOverDown,	// It is pressed
	kButtonOutDown		// It was pressed, but the mouse went away
};

// What the keys do in a text
enum TextKey {
	kTextNothing,
	kTextLetter,
	kTextLeft,
	kTextRight,
	kTextHome,
	kTextEnd,
	kTextInsert,	// Typed letters replace others, or not
	kTextDelete,
	kTextBackspace,
	kTextCut,
	kTextCopy,
	kTextPaste,
	kTextSelectAll,
	kTextEnter,
	kTextUp,
	kTextDown,
	kTextTab
};

// Scripts count depths from here on, what a timeline places is below
const int kScriptDepth = 16384;

// What a script has drawn into a sprite
struct Drawing {
	Common::SWFShape shape;
	Common::Point32 place, start;	// Where the fill began
	uint fill = 0, line = 0;
	bool isMoved = true;	// The next line begins a new path
	bool hasBounds = false;
	bool isFlash8 = false;	// The bounds are exact
	Common::Rect32 edgeBounds;	// Without the width of the lines
	Common::Array<Common::SharedPtr<Bitmap> > bitmaps;	// The fills know them by their number
	enum Snapping { kNoSnapping, kSnapUnscaled, kAlwaysSnap } snapping = kNoSnapping;	// Of an attached bitmap to whole pixels
};

// A character in the picture. The movie itself and its sprites have a timeline of their own
struct Clip {
	Clip *parent = nullptr;
	const Character *character = nullptr;	// Not of the movie itself
	const Timeline *frames = nullptr;
	int depth = 0;
	uint16 ratio = 0;
	uint16 maskDepth = 0;
	Common::SWFMatrix matrix;
	ColorTransform colors;
	Common::String name;
	// Flash 8+
	Common::Array<Filter> filters;
	int blendMode = kBlendNormal;
	bool isCached = false;		// Drawn as a picture of its own
	uint32 background = 0;		// Of the whole area, if it is opaque
	Common::SharedPtr<Common::Rect32> scale9Grid;	// The part which changes its size
	Common::SharedPtr<Common::Rect32> scrollRect;	// Shows only this part, which moves to the place of the clip

	int frame = -1;		// Counted from 0, -1 as long as nothing was shown
	bool isPlaying = true;
	Common::Array<Common::SharedPtr<Clip> > children;	// The lowest one first
	// Of a loaded movie, the clip is its main timeline then
	Common::SharedPtr<Movie> movie;
	Common::String url;
	enum Loading { kNothingLoaded, kCreated, kLoaded, kUnloaded, kFailed, kUnreadable, kNoMovie } loading = kNothingLoaded;	// The second one is made by a script
	int initFrame = 0;		// The ones before have run their first actions
	bool isRootLocked = false;	// _root of its scripts is this clip
	uint number = 0;	// Counts all clips
	int level = 0;		// The number in the name of a level. It stays if the depth changes
	ButtonState buttonState = kButtonIdle;
	bool isRemoved = false;
	bool isLeaving = false;		// Removed as soon as the last actions have run

	// For scripts
	bool canHaveObject() const { return frames || (character && (character->type == Character::kButton || character->type == Character::kEditText)); }
	void move(const Common::SWFMatrix &newMatrix);
	void splitMatrix();
	void joinMatrix();		// Of these three, the angle between the axes stays
	double xScale = 100, yScale = 100, rotation = 0;
	double skew = 0;
	bool isSplit = false;
	bool isLoaded = false;		// It had its first event
	bool isScripted = false;	// Its timeline does not move it any more
	bool isVisible = true;
	bool isMask = false;		// Of another sprite
	Common::SharedPtr<Clip> mask;
	Object *object = nullptr;
	const Common::Array<ClipAction> *clipActions = nullptr;
	Common::SharedPtr<Drawing> drawing;
	Common::SharedPtr<TextField> text;
	Levels levels;
	Common::SharedPtr<Clip> textTarget;	// Has its variable
	Common::String textVariable;
};

// Keeps the size of the corners of a clip when its scale changes, and stretches what is between them
struct ScalingGrid {
	Common::Point32 apply(const Common::Point32 &place) const;
	ShapeSegment apply(const ShapeSegment &segment) const;

	Common::Rect32 bounds, inner;
	double scaleX = 0, scaleY = 0;
	Transform toClip;	// From the space of the shape which is drawn
};

// One performance of a movie
class Player : public Common::NonCopyable {
public:
	Player() : _main(new Clip()) {}
	~Player() { clear(); }

	void clear();	// Another movie can start

	void start(const Movie &movie);
	bool hasStarted() const { return _main->frames != nullptr; }

	const Common::SharedPtr<Clip> &getMain() const { return _main; }
	Common::SharedPtr<Clip> findLevel(const Common::String &name, bool isExact) const;	// "_level1". Null if it is empty
	Common::SharedPtr<Clip> getRoot(const Clip &clip) const;	// As its scripts see it
	// A clip or level gets the contents or variables of a file with the next step. Without an address it is empty then
	void startLoading(const Common::SharedPtr<Clip> &clip, int level, const Common::String &url, bool hasVariables = false, Object *loader = nullptr);
	bool hasQueued(const Common::SharedPtr<Clip> &clip, ClipEvent event) const;
	bool isWaitingFor(const Common::SharedPtr<Clip> &clip) const;	// It gets other contents with the next step
	Common::SharedPtr<Clip> addLevel(int depth);	// Without a movie, or the one which is there
	void removeLevel(const Common::SharedPtr<Clip> &level);
	void reachObjects(Script &script) const;	// Those which are still needed
	const Movie &getMovie(const Clip &clip) const;	// It is a part of
	int getActionVersion(const Clip &clip) const;	// 0 if there is none
	// The path has names with . or /, and _root, _parent, _level0 or "..". Null if there is nothing
	Common::SharedPtr<Clip> findClip(const Common::SharedPtr<Clip> &from, const Common::String &path);

	// All timelines go on by a frame. The main one stops at its end if it does not loop
	void step(bool isLooping, bool isMoving = true);	// Without moving, the sprites only hear of the frame
	void runTimers();
	void goToFrame(const Common::SharedPtr<Clip> &clip, int frame);	// Without its actions, they wait for runActions
	void setPlaying(const Common::SharedPtr<Clip> &clip, bool isPlaying);	// The sound of its frames ends with it
	void startSounds(const Common::SharedPtr<Clip> &clip, int frame);
	void queueActions(const Common::SharedPtr<Clip> &clip, int frame);
	void sendEvent(const Common::SharedPtr<Clip> &clip, ClipEvent event);	// At once
	void queueEvent(const Common::SharedPtr<Clip> &clip, ClipEvent event);
	void runActions();

	// Which is at this point of the raster, or a text whose letters can be selected, or null. It can be invisible
	Common::SharedPtr<Clip> findButton(Raster &raster, const Transform &transform, int x, int y);
	bool isHit(Raster &raster, const Transform &transform, int x, int y);	// If something is drawn there
	// The mouse is above this button or text, or none
	void trackMouse(const Common::SharedPtr<Clip> &clip, bool isDown, bool isDoubleClick = false);
	bool isSelecting() const { return _isSelecting; }
	bool hasEditText() const { return _hasEditText; }	// It was defined in one of the frames so far
	bool hasButton() const { return _button && !_button->isRemoved; }	// Which follows the mouse

	void draw(Raster &raster, const Transform &transform, const ColorTransform &colors);

	// For scripts
	Script &getScript();	// Made when it is needed
	const Movie &getMovie() const { return *_movie; }
	Common::SharedPtr<Clip> getShared(const Clip *clip) const;	// Or null
	Common::Array<Common::SharedPtr<Clip> > getQueuedClips() const;
	Common::String getPath(const Common::SharedPtr<Clip> &clip, bool hasSlashes) const;
	int findFrame(const Common::SharedPtr<Clip> &clip, const Common::String &name) const;	// A label or number, or -1
	const Character *findExport(const Common::SharedPtr<Clip> &clip, const Common::String &name) const { return getMovie(clip ? *clip : *_main).findExport(name); }
	Common::SharedPtr<Clip> attach(const Common::SharedPtr<Clip> &parent, const Character &character, const Common::String &name, int depth, const Value &properties);
	Common::SharedPtr<Clip> duplicate(const Common::SharedPtr<Clip> &clip, const Common::String &name, int depth);
	void removeClip(const Common::SharedPtr<Clip> &clip);	// Only which scripts have made
	void changeDepth(const Common::SharedPtr<Clip> &clip, int depth);
	Transform getGlobalTransform(const Clip &clip) const;	// To the space of the movie
	Transform getPixelTransform(const Clip &clip) const;	// To the pixels of the picture
	Common::Rect32 getClipBounds(const Clip &clip, const Transform &transform, bool hasLines = true) const;	// The transform includes its matrix
	// Draws a clip or the other bitmap into this one, without what belongs to the place of the clip. The area can be null
	void drawInto(Bitmap &bitmap, const Clip *clip, const Bitmap *other, const Common::SWFMatrix &matrix, const ColorTransform &colors, int blendMode, const Common::Rect32 *area, bool isSmooth);
	bool isClipAt(const Common::SharedPtr<Clip> &clip, const Common::Point32 &place);	// In the space of the movie
	void bindText(const Common::SharedPtr<Clip> &clip, bool isNew = true);	// To its variable
	void changeVariable(const Common::SharedPtr<Clip> &clip, const Common::String &name);	// Shows it in the texts
	void sendTextToVariable(const Common::SharedPtr<Clip> &clip);
	void startDrag(const Common::SharedPtr<Clip> &clip, bool isCentered, const Common::Rect32 *limits);
	void stopDrag() { _dragged.reset(); }
	Common::String getDropTarget() const { return ""; }
	void setMouse(const Common::Point32 &place, bool isDown);	// In the space of the movie
	Common::Point32 getMouse(const Clip &clip) const { return getGlobalTransform(clip).getInverse().apply(_mouse, 0x3ffffff); }
	void pressKey(int code, int ascii, bool isDown);	// The codes are those of Windows
	void typeKey(TextKey key, char letter, bool isControl, bool isExtended);	// Into the text which has the focus
	bool tab(bool isBack);		// To the next text or button. False if there is no other one
	void leaveTexts();		// The keys go somewhere else
	Common::SharedPtr<Clip> getFocus() const { return _focus && !_focus->isRemoved ? _focus : Common::SharedPtr<Clip>(); }
	void setFocus(const Common::SharedPtr<Clip> &clip, bool isAllSelected);	// Null for none
	Common::SharedPtr<Clip> findText(const Common::SharedPtr<Clip> &from, const Common::String &path);	// With this variable
	bool isButton(const Clip &clip);
	bool isKeyDown(int code) const { return _keys.contains(code); }
	void stopSounds();
	uint startSound(const Character &sound, double offset, int loops, TargetObject *object);
	void openLink(const Common::String &url, const Common::String &window);
	uint32 getTime() const;
	static Common::Rect32 makeRect(double left, double top, double right, double bottom);	// From pixels, sorted

	Common::SharedPtr<SoundPlayer> _sounds;	// Null if there is nobody to hear them
	Levels _soundLevels;		// Of all clips together
	bool _isMuted = false;		// No new ones begin
	bool _areActionsEnabled = true;
	uint _changes = 0;		// Counts the changes of the picture
	Transform _toPixels;	// Where the picture is seen, for scripts. In twips
	int _keyCode = 0, _keyAscii = 0;
	Common::String _url;		// Of the movie
	bool _isMouseShown = true;	// shortcut: only known to scripts, the pointer belongs to Lingo
	Common::StringArray _links;		// Which it wants to open, each is followed by its window

private:
	struct QueuedAction {
		Common::SharedPtr<Clip> clip;
		const Code *actions = nullptr;
		int event = -1;			// Or the one of this event
	};

	struct Load {
		Common::SharedPtr<Clip> clip;	// Null for a level which is not there yet
		int level = 0;
		Common::String url;
		bool hasVariables = false;
		Object *loader = nullptr;	// Hears of it, or null
	};

	Common::Array<Common::SharedPtr<Clip> > getLevels() const;	// The lowest one first
	void sendFirstEvents(const Common::SharedPtr<Clip> &clip);
	void finishLoading(Common::Array<Common::SharedPtr<Clip> > &changed);
	Common::SharedPtr<Movie> loadMovie(const Common::String &url, bool isFlash8);
	void sendToLoader(const Load &load, const char *event, const Value &first = Value(), const Value &second = Value());
	void setContents(const Common::SharedPtr<Clip> &clip, const Common::SharedPtr<Movie> &movie, const Common::String &url, bool isFirst = true);	// Only the first one unloads
	void queueLoadEvents(const Common::SharedPtr<Clip> &clip);
	void showFrame(const Common::SharedPtr<Clip> &clip, int frame);
	Common::SharedPtr<Clip> place(Clip &clip, const Placement &placement);	// Null if something was removed
	void remove(const Common::SharedPtr<Clip> &clip);
	bool unload(const Common::SharedPtr<Clip> &clip);
	void retire(Clip &parent, const Common::SharedPtr<Clip> &clip);
	Common::Array<Common::SharedPtr<Clip> > _leaving;
	void mergeChildren(Clip &clip, Common::Array<Common::SharedPtr<Clip> > &oldChildren);
	static void queue(Common::Array<QueuedAction> &list, const Common::SharedPtr<Clip> &clip, const Code *actions, int event = -1);
	void sendToAll(ClipEvent event, const char *source);
	void construct(const Common::SharedPtr<Clip> &clip);
	void trackText(const Common::SharedPtr<Clip> &clip, bool isDown, bool isDoubleClick);
	void sendTyping(const Common::SharedPtr<Clip> &clip);
	int getTabWeight(const Clip &clip) const;
	bool isMenu(const Clip &clip);	// It follows the mouse also if that was pressed elsewhere
	void moveDragged();
	void setButtonState(Clip &button, ButtonState state);
	void changeButton(const Common::SharedPtr<Clip> &button, ButtonChange change);
	Common::SharedPtr<Clip> getTimeline(const Clip &clip) const;

	bool hitClip(Raster &raster, const Common::SharedPtr<Clip> &clip, Transform transform, int x, int y, bool isButton, Common::SharedPtr<Clip> &hit);
	void drawCharacter(Raster &raster, const Character &character, uint16 ratio, const Transform &transform, const ColorTransform &colors, uint mask);
	void drawText(Raster &raster, const Common::Array<TextRun> &runs, const AntiAlias &style, const Transform &transform, const ColorTransform &colors, uint mask);
	void drawShape(Raster &raster, const Common::SWFShape &shape, const Common::SWFShape *endShape, uint16 ratio, const Transform &transform, const ColorTransform &colors, uint mask, const Drawing *drawing = nullptr);
	uint addFill(Raster &raster, const Common::SWFFillStyle &style, const Transform &transform, const ColorTransform &colors, const Drawing *drawing = nullptr);

	void drawTextField(Raster &raster, TextField &field, bool hasFocus, const Transform &transform, const ColorTransform &colors, uint mask);
	void drawContent(Raster &raster, const Clip &clip, const Transform &transform, const ColorTransform &colors, uint mask);
	Common::Rect getPixelArea(const Clip &clip, const Transform &own, int scale, const Common::Rect &limits) const;
	// From here on the transform includes the matrix of the clip
	void drawLayer(Raster &raster, const Clip &clip, const Transform &transform, const ColorTransform &colors, int blendMode);
	void drawPlainClip(Raster &raster, const Clip &clip, Transform own, const ColorTransform &colors, int blendMode, bool isLayer);
	void drawContents(Raster &raster, const Clip &clip, const Transform &transform, const ColorTransform &colors, uint mask);
	void drawClip(Raster &raster, const Clip &clip, const Transform &transform, ColorTransform colors, uint mask = 0);
	uint drawChild(Raster &raster, const Clip &parent, uint index, const Transform &transform, const ColorTransform &colors);

	const Movie *_movie = nullptr, *_drawnMovie = nullptr;	// The second one has the bitmaps of the shapes which are drawn now
	Common::SharedPtr<Clip> _main;
	Common::Array<Common::SharedPtr<Clip> > _levels;	// With the main one, by their depth
	Common::Array<Load> _loads, _finishedLoads;	// The second ones still tell their loader
	Common::HashMap<Common::String, Common::SharedPtr<Movie> > _movies;	// Scripts can keep functions of one which is not shown any more
	bool _hasEditText = false;
	Common::SharedPtr<Clip> _button;	// Can be removed already, the next one at its place goes on
	Common::Array<QueuedAction> _queue, _initQueue;	// The second one goes first
	bool _isRunning = false;
	uint _clipCount = 0, _nameCount = 0;
	Common::SharedPtr<Script> _script;
	Common::Array<Common::SharedPtr<Clip> > _textFields;	// With a variable
	Common::Point32 _mouse;
	bool _isMouseDown = false;
	Common::SharedPtr<Clip> _focus, _lastStop;	// Has the keys, and where the next tab begins if there is none
	bool _isSelecting = false;		// With the mouse
	bool _isOverwriting = false;
	bool _hadFocus = false;
	bool _isFocusSet = false;		// By the scripts for the last key
	Common::SharedPtr<Clip> _dragged;
	Common::Point32 _dragOffset;
	bool _isDragLimited = false;
	Common::Rect32 _dragLimits;
	Common::HashMap<int, bool> _keys;
	uint32 _startTime = 0;
	Transform _view;		// Of the picture which is drawn
	const ScalingGrid *_grid = nullptr;	// For the shapes which are drawn now
};

} // End of namespace Flash

} // End of namespace Director

#endif
