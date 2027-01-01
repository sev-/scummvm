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

#ifndef DIRECTOR_CHANNEL_H
#define DIRECTOR_CHANNEL_H

#include "director/cursor.h"
#include "director/sprite.h"

namespace Graphics {
	struct Surface;
	class ManagedSurface;
	class MacWidget;
}

namespace Director {

class Channel;
class Sprite;
class Cursor;
class Score;
class DigitalVideoCastMember;
struct VideoPlayback;
struct XtraSpriteState;

// The playback of a film loop, each sprite with the loop has its own
struct FilmLoopState {
	CastMemberID member;
	uint frame = 0;
	bool isNew = true;	// Its first frame comes without a step
	Common::Array<Common::SharedPtr<FilmLoopState>> loops;	// The film loops in its channels
	struct Behaviors {
		Datum instances;	// VOID or a list
		int startFrame = 0;	// Of the sprite in this channel now
	};
	Common::Array<Behaviors> behaviors;	// Of its sprites, 0 is the frame script
	bool isStepped = false;
	CastMemberID sounds[2];	// The last ones of its sound channels
	// Sprites which are not only those of the frame: scripts know them, or they have filters. By channel
	Common::HashMap<int, Common::SharedPtr<Channel>> channels;
};

class Channel {
public:
	Channel(Score *sc, Sprite *sp, int priority = 0);
	Channel(const Channel &channel);
	Channel& operator=(const Channel &channel);
	~Channel();

	struct BitmapInk {
		InkType ink;
		bool blend;	// the blend percentage counts
		bool matte;
	};
	BitmapInk getBitmapInk() const;
	DirectorPlotData getPlotData();
	const Graphics::Surface *getMask(bool forceMatte = false);
	const Graphics::Surface *getDrawnMatte();

	inline int getWidth() { return _sprite->_width; };
	inline int getHeight() { return _sprite->_height; };
	inline Common::Point getPosition() { return _sprite->getPosition(); };
	// Return the area of screen to be used for drawing content.
	Common::Rect getBbox(bool unstretched = false);
	// The same with what the filters add around it
	Common::Rect getDrawRect();

	// D11+, a list which scripts can change
	const Datum &getFilterList();
	bool hasFilters() const { return _filterList.type == ARRAY && !_filterList.u.farr->arr.empty(); }
	void updateFilters();
	// Draws the sprite with its filters into the rectangle of the stage
	void drawFiltered(const Common::Rect &rect, Graphics::ManagedSurface *dst);

	bool isStretched();
	bool isDirty(Sprite *nextSprite = nullptr);
	bool isEmpty();
	void updateDrawnBbox();
	Common::Rect getDrawnBbox();
	bool isActiveText();
	CollisionTest isMouseIn(const Common::Point &pos);
	bool isMatteIntersect(Channel *channel);
	bool isMatteBoxIntersect(Channel *channel);
	bool isMatteWithin(Channel *channel);
	bool isActiveVideo();
	DigitalVideoCastMember *getVideo();	// The member, about to use the playback of this sprite. Or nullptr
	void closeVideo();
	bool isInScore() const { return _score != nullptr; }	// The others are parts of film loops
	bool isMemberModified();
	bool isDirectToStage();
	bool isStillOnStage();

	inline void setWidth(int w) { _sprite->setWidth(w); replaceWidget(); setNeedsDraw(); };
	inline void setHeight(int h) { _sprite->setHeight(h); replaceWidget(); setNeedsDraw(); };
	inline void setBbox(int l, int t, int r, int b) { _sprite->setBbox(l, t, r, b); replaceWidget(); updateTextCast(); setNeedsDraw(); };
	void setDirty();
	bool hasOldShape() const;	// Pictures of shapes have the ink, the colors and the blend in them
	DigitalVideoCastMember *getControlBar(Common::Rect &bar);
	void setNeedsDraw(bool isChanged = true) { _needsDraw = true; _isChanged |= isChanged; }
	void clearQuad();
	Common::Point constrainPosition(const Common::Point &pos) const;
	void setPosition(int x, int y);
	void setLocZ(int locZ);
	void setCast(CastMemberID memberID);
	void setClean(Sprite *nextSprite, bool partial = false);
	void clearAutoPuppet(Sprite *nextSprite);
	void endAutoPuppet(const Sprite *nextSprite, int frameNum, bool startsOver);
	void replaceSpan(Sprite *nextSprite);
	// D7+, a sprite which keeps its member, but shows it only once that is set again
	bool isCleared() { return isEmpty() && _sprite->_castId.member && _sprite->getAutoPuppet(kAPCast); }
	void setStretch(bool enabled);
	void setEditable(bool editable);
	void startVideo(Sprite *sprite);
	void replaceSprite(Sprite *nextSprite);
	void replaceWidget(CastMemberID previousCastId = CastMemberID(0, 0), bool force = false);
	bool needsNewWidget();
	bool updateWidget();
	void updateWidgetDims();
	void updateTextCast();

	bool isTrail();
	bool isShowing(const CastMember *member) const; // Since the last time it was drawn

	void updateGlobalAttr();

	bool canKeepWidget(CastMemberID castId);
	bool canKeepWidget(Sprite *currentSprite, Sprite *nextSprite);

	int getMouseChar(int x, int y);
	int getMouseWord(int x, int y);
	int getMouseItem(int x, int y);
	int getMouseLine(int x, int y);

	void updateVideoTime();

	// used for film loops
	bool hasSubChannels();
	Common::Array<Channel> *getSubChannels();
	CastMemberID getSubChannelSound1();
	CastMemberID getSubChannelSound2();

	Common::String formatInfo();

public:
	Sprite *_sprite;
	Cursor _cursor;
	Graphics::MacWidget *_widget;

	bool _widgetDirty;
	bool _isDirtyDrawn;	// The stage already shows what made the widget dirty
	bool _needsDraw;
	bool _isChanged;	///< Not only drawn again with the whole stage
	bool _visible;
	CastMemberID _widgetCastId;	// The member _widget was made for
	bool _wasVisible = false;	// See Score::noteEditableFields()
	bool _wasMemberEditable = false;
	bool _hideFromStage; // Used in DT for hiding the channel from rendering
	uint _constraint;
	Graphics::ManagedSurface *_mask;

	int _priority;		// The locZ: what is drawn in front, the number of the channel at first

	// Used in digital movie sprites
	double _movieRate;
	int _movieTime;
	int _startTime;
	int _stopTime;
	Common::SharedPtr<VideoPlayback> _videoPlayback;
	Common::Point _lastPosition; // Of the last sprite with a member

	// Used in film loops
	Common::SharedPtr<FilmLoopState> _filmLoop;
	uint getFilmLoopFrame() const { return _filmLoop && !_filmLoop->isNew ? _filmLoop->frame : 0; }
	void restartFilmLoop() { if (_filmLoop) _filmLoop->isNew = true; }

	Common::Rect _lastRenderedBbox;
	Common::Point _lastRenderedPos;	// Of the registration point
	Common::Rect _fieldFrameVW;			// Around a text field of VideoWorks
	CastMemberID _lastRenderedCastId;
	// For Lingo, which gets the place of a sprite from the last time the stage was updated.
	// Without a member the sprite keeps it.
	Common::Rect _drawnBbox;
	Common::Rect _rollOverBbox; // The same for rollOver
	bool _drawnEmpty = true;
	Common::Point _drawnSize;	// Of the member, without the stretch
	bool _isWaiting = false;	// In a new frame, for the sprites before to begin
	bool _drawnDistorted = false;
	int _drawnType = kCastTypeNull;	// Of the member
	InkType _drawnInk = kInkTypeCopy;
	double _drawnQuad[8] = {};
	bool _isTyped = false; // The widget needs an update because of a typed text
	Common::Rect _typedRect; // Before Director 5 typed letters are written in front of the other sprites, at this place of the widget
	bool _lastTrail;

	int _startFrame;
	int _endFrame;
	Datum _scriptInstanceList;	// VOID or a list, which scripts can change and share
	const Common::Array<Datum> &getScriptInstances() const { return getInstances(_scriptInstanceList); }
	static const Common::Array<Datum> &getInstances(const Datum &list);
	void setScriptInstances(const Datum &list);
	bool hasMouseBehavior(bool isRollover) const;
	bool _isImpliedActive = false;	// A list from Lingo gets all mouse events
	Datum _filterList;	// VOID or a list, until another sprite starts here
	Datum _xtraData; // Used by Asset Xtras, until another sprite starts here
	Common::SharedPtr<XtraSpriteState> _xtraState; // The same, but it also ends with another member

private:
	Graphics::ManagedSurface *getSurface();
	const Graphics::Surface *getUndistortedMask(Common::Rect bbox, bool forceMatte);
	const Graphics::Surface *getQuadMask(const Graphics::Surface *mask, const double *quad, const Common::Rect &bbox);
	const Graphics::Surface *getDrawnQuadMask(bool useMatte);
	Common::String _filterState;	// Of the filters when the sprite was drawn
	Common::Array<Datum> _drawnFilters;	// Which filters these were
	Common::Rect _filterGrowth;	// What they add to each side
	Graphics::ManagedSurface *_quadMask = nullptr;
	bool _plainQuadMask = false; // It only depends on these two
	bool _isPlainFast = false;
	double _plainQuad[8];
	Score *_score;
};

} // End of namespace Director

#endif
