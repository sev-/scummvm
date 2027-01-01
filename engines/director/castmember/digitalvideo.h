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

#ifndef DIRECTOR_CASTMEMBER_DIGITALVIDEO_H
#define DIRECTOR_CASTMEMBER_DIGITALVIDEO_H

#include "director/sound.h"
#include "director/castmember/castmember.h"

namespace Video {
class QuickTimeDecoder;
class VideoDecoder;
}

namespace Director {

class XtraCastMember;

enum DigitalVideoType {
	kDVQuickTime,
	kDVVideoForWindows,
	kDVUnknown = -1,
};

class XtraWidget;
class DigitalVideoCastMember;

struct VideoSpriteState;

// Each sprite plays the video on its own
struct VideoPlayback {
	VideoPlayback() { close(); }
	~VideoPlayback() { close(); }
	void close();	// Back to the state without a file

	DigitalVideoCastMember *member = nullptr;
	Channel *channel = nullptr;	// Without one it only tells about the file

	Common::String filename;
	Video::VideoDecoder *video = nullptr;
	Graphics::Surface *lastFrame = nullptr;
	byte ditheringPalette[256 * 3];
	bool getFirstFrame;
	bool dirty;
	bool hasLooped;	// Since the tempo channel began to wait
	bool ignoresStopTime;	// Direct to stage on the Mac, see setMovieRate()
	int volume;	// Not heard when the sound of the member is off
	uint32 lastBackwardStep;	// When the video was moved for a negative movieRate

	Common::Rect movieRect;	// All pictures and texts together
	Common::Rect pictureRect;	// The place of the picture in it

	Common::Array<CuePoint> cuePoints;
	bool hasReadCuePoints;
	uint nextCuePoint;
	int mostRecentCuePoint;	// From 1 on
	uint lastCueTime;
};

class DigitalVideoCastMember : public CastMember {
public:
	DigitalVideoCastMember(Cast *cast, uint16 castId);
	DigitalVideoCastMember(Cast *cast, uint16 castId, Common::SeekableReadStreamEndian &stream, uint16 version);
	DigitalVideoCastMember(Cast *cast, uint16 castId, DigitalVideoCastMember &source);

	CastMember *duplicate(Cast *cast, uint16 castId) override { return (CastMember *)(new DigitalVideoCastMember(cast, castId, *this)); }

	static CastMember *createFromXtra(Cast *cast, uint16 castId, XtraCastMember *xtra);

	bool isModified() override;
	bool isDirectToStage() override;
	bool hasOwnWindow();
	Graphics::MacWidget *createWidget(Common::Rect &bbox, Channel *channel, SpriteType spriteType) override;

	bool loadVideoFromCast();
	bool loadVideo(Common::String path);
	void startSprite(Channel *channel) override { setChannel(channel); }
	// From now on everything is about the playback of this sprite
	void setChannel(Channel *channel);
	void startVideo();
	void stopVideo();
	void rewindVideo();

	// The control bar of QuickTime, which is only shown direct to stage
	bool hasControlBar() { return _showControls && isDirectToStage(); }
	Common::Rect getControlBarRect(const Common::Rect &spriteRect) const;
	void drawControlBar(Graphics::ManagedSurface *surface, const Common::Rect &bar);
	// Both take the position in the bar. Returns whether the slider is dragged now.
	bool clickControlBar(int x, int width);
	void dragControlBar(int x, int width);
	bool endOfVideo();
	void beginTempoWait() { _playback->hasLooped = false; }
	bool holdsTempoWait();
	int getVolume() const { return _playback->volume; }
	void setVolume(int volume);
	void reloadVideo();

	uint getTimeScale();
	uint getMovieCurrentTime();
	uint getMovieCurrentTimeMillis();
	void drawLastFrame(Graphics::ManagedSurface *surface, const Common::Rect &bbox);
	uint getDuration();
	uint getMovieTotalTime();
	uint getMovieTotalTimeMillis();
	void seekMovie(int stamp);
	void setStartTime(int stamp);
	void setStopTime(int stamp);
	void setMovieTime(int units);
	void setMovieRate(double rate);
	void setFrameRate(int rate);
	// The numbers of the tracks begin with 1. Times are in the time scale of the movie.
	int getTrackCount();
	const char *getTrackType(int track);	// nullptr for unknown ones
	int getTrackTime(int track, bool isEnd);
	int findTrackSample(int track, bool isForward, bool onlyKeyFrames);
	Common::String getTrackText(int track);
	const Common::Array<CuePoint> &getCuePoints();
	// Returns the numbers of the ones which are passed since the last call
	Common::Array<int> processCuePoints();
	int getMostRecentCuePoint() const { return _playback->mostRecentCuePoint; }
	bool getTrackEnabled(int track);
	void setTrackEnabled(int track, bool value);

	bool hasField(int field) override;
	Datum getField(int field) override;
	void setField(int field, const Datum &value) override;
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override;
	bool hasSpriteProp(const Common::String &propName) override;
	Datum getSpriteProp(int spriteId, const Common::String &propName) override;
	void setSpriteProp(int spriteId, const Common::String &propName, const Datum &value) override;
	Symbol getSpriteMethod(const Common::String &methodName) override;
	bool ignoresControlBar(const Channel *channel) const;	// The sprite was told not to use clicks

	Common::String formatInfo() override;

	Common::Rect getInitialRect() override;
	void getSpriteSize(int16 &width, int16 &height);	// Of sprites which are not stretched
	Common::Point getRegistrationOffset() override;
	Common::Point getRegistrationOffset(int16 width, int16 height) override;

	void writeCastData(Common::SeekableWriteStream *writeStream) override;
	bool canWriteCastData() override;

	uint32 _vflags;
	bool _looping;
	bool _pausedAtStart;
	bool _enableVideo;
	bool _enableSound;
	bool _crop;
	bool _center;
	bool _preload;
	int _scaleX, _scaleY;	// D7+: playback size percentages [x, y]; [100, 100] = original size
	bool _showControls;
	bool _directToStage;
	bool _avimovie, _qtmovie;
	bool _isXtra = false;
	bool _emptyFile;
	bool _useLinkedPath;
	FrameRateType _frameRateType;
	DigitalVideoType _videoType;

	uint16 _frameRate;

	void updateControlBar(bool hadControlBar);

private:
	void readCuePoints();
	void syncCuePoints();

	Common::Array<Channel *> getChannels();	// Of all sprites which play it
	void setAllDirty();

	Common::SharedPtr<VideoPlayback> _playback;	// Of the last sprite which was used
	bool _isStreamed = false;	// The file is played before all of it is loaded

	// The rest is only used by the QuickTime Xtra
	double _rotation = 0;	// Clockwise
	Common::Point _translation;
	CastMemberID _maskId;	// Its dark pixels show the video
	bool _invertMask = false;
	void drawTurned(Graphics::ManagedSurface *surface, const Graphics::Surface &frame);
	void createMask(XtraWidget *widget);
	Common::String _storedFilename;	// Of the data of Director 6.5
	void readOldXtraData(const Common::Array<byte> &data);
	VideoSpriteState getView(Channel *channel) const;
	double getStartRate();

	Video::QuickTimeDecoder *getQuickTime();
	int getTrackIndex(int track);
	void updateMovieRect();
	void drawTextTracks(Graphics::ManagedSurface *surface);
	bool playBackwards();
};

} // End of namespace Director

#endif
