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

// Changing the score from Lingo, between beginRecording and endRecording (D5+)
//
// Recorded frames are collected separately and replace the frames which were passed
// meanwhile at the end. From the first recording on the score is played from _scoreCache.

#include "director/director.h"
#include "director/cast.h"
#include "director/channel.h"
#include "director/frame.h"
#include "director/movie.h"
#include "director/score.h"
#include "director/sound.h"
#include "director/sprite.h"
#include "director/window.h"

namespace Director {

static bool isBlankFrame(const Frame &frame) {
	const MainChannels &main = frame._mainChannels;
	if (main.actionId.member || main.trans.member || main.transType != kTransNone || main.tempo ||
			main.sound1.member || main.sound2.member || !main.palette.paletteId.isNull())
		return false;

	for (auto &sprite : frame._sprites) {
		if (sprite->_castId.member || sprite->_spriteType != kInactiveSprite)
			return false;
	}
	return true;
}

// Playing on only changes what is different in the score, like in Frame::readChannels()
static uint32 getChanges(const Sprite &a, const Sprite &b) {
	uint32 mask = 0;
	if (a._scriptId != b._scriptId)
		mask |= kSCBScriptId;
	if (a._spriteType != b._spriteType)
		mask |= kSCBSpriteType;
	if (a._enabled != b._enabled)
		mask |= kSCBEnabled;
	if (a._foreColor != b._foreColor || a._fgColorR != b._fgColorR || a._fgColorG != b._fgColorG || a._fgColorB != b._fgColorB)
		mask |= kSCBForeColor;
	if (a._backColor != b._backColor || a._bgColorR != b._bgColorR || a._bgColorG != b._bgColorG || a._bgColorB != b._bgColorB)
		mask |= kSCBBackColor;
	if (a._thickness != b._thickness)
		mask |= kSCBThickness;
	if (a._inkData != b._inkData || a._ink != b._ink || a._trails != b._trails || a._stretch != b._stretch)
		mask |= kSCBInk;
	if (a._pattern != b._pattern)
		mask |= kSCBPattern;
	if (a._castId != b._castId)
		mask |= kSCBCastId;
	if (a._startPoint != b._startPoint)
		mask |= kSCBStartPoint;
	if (a._height != b._height)
		mask |= kSCBHeight;
	if (a._width != b._width)
		mask |= kSCBWidth;
	if (a._moveable != b._moveable || a._colorcode != b._colorcode)
		mask |= kSCBMoveable;
	if (a._blendAmount != b._blendAmount)
		mask |= kSCBBlendAmount;
	if (a._angleRot != b._angleRot || a._angleSkew != b._angleSkew)
		mask |= kSCBAngle;

	return mask;
}

bool Score::loadCachedFrame(int frameNum, bool loadCast) {
	if (frameNum < 1 || frameNum > (int)_scoreCache.size())
		return false;

	const int lastFrame = _curFrameNumber;
	const bool isNext = frameNum == lastFrame + 1;
	setCurrentFrameData(new Frame(*_scoreCache[frameNum - 1]), frameNum);

	if (isNext && frameNum > 1) {
		// A rate which stays the same is no change, it does not end puppetTempo
		MainChannels &main = _currentFrame->_mainChannels;
		const int16 frameRate = main.getFrameRate(_fileVersion);
		if (frameRate && frameRate == _scoreCache[frameNum - 2]->_mainChannels.getFrameRate(_fileVersion))
			main.tempo = 0;
	}

	for (uint i = 0; i < _currentFrame->_sprites.size(); i++) {
		uint32 mask = lastFrame >= 1 && lastFrame < frameNum ? 0 : static_cast<uint32>(kSCBNoMask);
		for (int j = lastFrame; !(mask & 1u << 31) && j < frameNum; j++)
			mask |= getChanges(*_scoreCache[j - 1]->_sprites[i], *_scoreCache[j]->_sprites[i]);
		_currentFrame->_sprites[i]->_copyBackMask = mask;
	}

	if (loadCast)
		setSpriteCasts();

	return true;
}

// The channel gets an empty sprite, but stays a puppet
static void clearPuppet(Channel *channel, Frame *frame) {
	Sprite *sprite = channel->_sprite;
	Sprite empty(frame);
	empty._scriptId = sprite->_scriptId;
	empty._behaviors = sprite->_behaviors;
	empty._spriteInfo = sprite->_spriteInfo;
	empty._spriteListIdx = sprite->_spriteListIdx;
	sprite->_puppet = false;
	sprite->_autoPuppet = 0;

	channel->replaceSprite(&empty);
	channel->setDirty();
	sprite->_puppet = true;
}

void Score::updateChannels() {
	for (auto &sprite : _currentFrame->_sprites)
		sprite->_copyBackMask = static_cast<uint32>(kSCBNoMask);

	Common::Array<bool> puppets;
	for (uint i = 0; i < _channels.size(); i++) {
		Sprite *sprite = _channels[i]->_sprite;
		const bool isPuppet = sprite->_puppet;
		puppets.push_back(isPuppet);

		if (_version >= kFileVer700) {
			// They are still puppets, but take the frame
			sprite->_puppet = false;
			sprite->_autoPuppet = 0;
		} else if (_stepSprites.size()) {
			// What was set since the last step gets lost, also in puppets
			*sprite = *_stepSprites[i];
			sprite->_puppet = isPuppet;
			_channels[i]->setDirty();
		}
	}

	updateSprites(kRenderModeNormal, true);
	for (uint i = 0; i < puppets.size(); i++)
		_channels[i]->_sprite->_puppet = puppets[i];
}

void Score::forgetStepSprites() {
	for (auto &sprite : _stepSprites)
		delete sprite;
	_stepSprites.clear();
}

void Score::reloadFrame(int frameNum) {
	const bool isPastEnd = !loadCachedFrame(frameNum, true);
	if (isPastEnd)
		loadEmptyFrame(frameNum);

	if (_version >= kFileVer700) {
		updateChannels();
		const int16 frameRate = _currentFrame->_mainChannels.getFrameRate(_fileVersion);
		if (frameRate)
			setPuppetTempo(frameRate);
		return;
	}

	updateChannels();
	forgetStepSprites();

	for (auto &channel : _channels) {
		if (isPastEnd && channel->_sprite->_puppet)
			clearPuppet(channel, _currentFrame);
		else if (isPastEnd && channel->_sprite->_autoPuppet) {
			clearPuppet(channel, _currentFrame);
			channel->_sprite->_puppet = false;
		}

		_stepSprites.push_back(new Sprite(*channel->_sprite));
	}
}

// Shows a frame at once, without events and transitions
void Score::moveToFrame(int frameNum) {
	// The tempo of the frameTempo comes with the next frame
	const int16 frameRate = _currentFrame->_mainChannels.getFrameRate(_fileVersion);
	if (_version < kFileVer700 && frameRate)
		_currentFrameRate = frameRate;

	reloadFrame(frameNum);

	_movie->getWindow()->render();
}

void Score::beginRecording() {
	if (_recording)
		return;

	_recording = _playFromCache = true;
	_recordStart = _curFrameNumber;
	_replacedFrames = 0;

	// Earlier changes by Lingo are not recorded. Before D7, those of puppets and single properties are
	reloadFrame(_curFrameNumber);
	if (_version < kFileVer700)
		updateStageTempo();
}

void Score::recordFrame() {
	Frame *frame = new Frame(*_currentFrame);
	// See loadCachedFrame()
	if (frame->_sourceFrame && !frame->_mainChannels.tempo && _curFrameNumber <= _scoreCache.size())
		frame->_mainChannels.tempo = _scoreCache[_curFrameNumber - 1]->_mainChannels.tempo;

	for (uint i = 0; i < _channels.size() && i < frame->_sprites.size(); i++) {
		const CastMemberID oldScript = frame->_sprites[i]->_scriptId;
		Sprite *sprite = frame->_sprites[i];
		*sprite = *_channels[i]->_sprite;
		sprite->_puppet = false;
		sprite->_autoPuppet = 0;

		// D6+ runs the scripts of the behavior list
		if (sprite->_scriptId != oldScript) {
			sprite->_behaviors.clear();

			if (sprite->_scriptId.member) {
				BehaviorElement behavior;
				behavior.memberID = sprite->_scriptId;
				sprite->_behaviors.push_back(behavior);
			}
		}
	}

	_recordedFrames.push_back(frame);
}

void Score::updateRecordedFrame() {
	if (!_recording)
		return;

	recordFrame();
	_replacedFrames++;
	moveToFrame(_curFrameNumber + 1);
}

void Score::insertRecordedFrame() {
	if (!_recording)
		return;

	recordFrame();
	// A label of this frame moves too
	shiftLabels(getRecordedPosition() - 2, 1);
}

void Score::deleteRecordedFrame() {
	if (!_recording)
		return;

	const int position = getRecordedPosition();
	removeLabel(position);
	shiftLabels(position, -1);

	_replacedFrames++;
	moveToFrame(_curFrameNumber + 1);
}

void Score::clearRecordedFrame() {
	if (!_recording)
		return;

	_currentFrame->reset();
	updateChannels();
}

void Score::endRecording() {
	if (!_recording)
		return;

	const int lastFrame = _curFrameNumber;
	updateRecordedFrame();

	// The movie may have ended before the first recorded frame
	const uint start = _recordStart - 1;
	while (_scoreCache.size() < start)
		_scoreCache.push_back(new Frame(this, _currentFrame->_numChannels));

	const uint end = MIN<uint>(start + _replacedFrames, _scoreCache.size());
	Common::Array<Frame *> frames;
	for (uint i = 0; i < start; i++)
		frames.push_back(_scoreCache[i]);

	frames.push_back(_recordedFrames);
	for (uint i = start; i < end; i++)
		delete _scoreCache[i];
	for (uint i = end; i < _scoreCache.size(); i++)
		frames.push_back(_scoreCache[i]);
	_scoreCache = frames;
	_recordedFrames.clear();

	while (_scoreCache.size() > 1 && isBlankFrame(*_scoreCache.back())) {
		delete _scoreCache.back();
		_scoreCache.pop_back();
	}

	_numFrames = _scoreCache.size() + 1;

	for (auto &frame : _scoreCache) {
		for (int i = _maxChannelsUsed + 1; i < (int)frame->_sprites.size(); i++) {
			if (frame->_sprites[i]->_castId.member)
				_maxChannelsUsed = i;
		}
	}

	if (_version >= kFileVer600)
		updateSpriteSpans();

	reloadFrame(_version >= kFileVer700 ? _curFrameNumber : lastFrame);
	_recording = false;
	forgetStepSprites();

	// The sprites of puppets are lost. In Director 7.0 they are still puppets
	if (_version >= kFileVer700) {
		for (auto &channel : _channels) {
			Sprite *sprite = channel->_sprite;
			if (!sprite->_puppet)
				continue;

			sprite->_puppet = false;
			if (_version < kFileVer800)
				clearPuppet(channel, _currentFrame);
		}
	}

	if (_version >= kFileVer800) {
		_puppetPalette = false;
		DirectorSound *sound = _movie->getWindow()->getSoundManager();
		for (int i = 1; i <= 2; i++) {
			sound->playPuppetSound(i);
			sound->disablePuppetSound(i);
		}
	}

	_movie->getWindow()->render();
}

void Score::setFrameScript(CastMemberID script) {
	MainChannels &main = _currentFrame->_mainChannels;
	main.actionId = script;
	main.scriptSpriteListIdx = 0;

	main.behaviors.clear();
	if (script.member) {
		BehaviorElement behavior;
		behavior.memberID = script;
		main.behaviors.push_back(behavior);
	}
}

bool Score::hasLabel(int frameNum) const {
	if (_labels)
		for (const auto &label : *_labels)
			if (label->number == frameNum)
				return true;
	return false;
}

void Score::removeLabel(int frameNum) {
	if (!_labels)
		return;

	for (auto it = _labels->begin(); it != _labels->end();) {
		if ((*it)->number == frameNum) {
			delete *it;
			it = _labels->erase(it);
		} else {
			it++;
		}
	}
}

// The first line is the name, the others are a comment
void Score::setLabel(int frameNum, const Common::String &text) {
	if (!_labels)
		_labels = new Common::SortedArray<Label *>(compareLabels);

	const size_t end = text.findFirstOf('\r');
	Common::String comment;
	if (end != Common::String::npos)
		comment = _movie->getCast()->encodeString(text.substr(end + 1));
	comment.replace('\r', '\n');

	removeLabel(frameNum);
	_labels->insert(new Label(text.substr(0, end), frameNum, comment));
}

Datum Score::getMarkerList() {
	Datum list;
	list.type = PARRAY;
	list.u.parr = new PArray;
	if (!_labels)
		return list;

	for (auto &label : *_labels) {
		Common::String text = label->name;
		if (!label->comment.empty()) {
			text += '\r' + _movie->getCast()->decodeString(label->comment).encode(Common::kUtf8);
			text.replace('\n', '\r');
		}

		list.u.parr->arr.push_back(PCell((int)label->number, text));
	}

	return list;
}

void Score::shiftLabels(int position, int offset) {
	if (!_labels)
		return;

	for (auto &label : *_labels) {
		if (label->number > position)
			label->number += offset;
	}
}

// Changes the behaviors of a sprite in all frames of its span
void Score::setSpriteBehaviors(int channelId, const Common::Array<BehaviorElement> &behaviors) {
	Channel *channel = _channels[channelId];
	channel->_sprite->_behaviors = behaviors;
	_currentFrame->_sprites[channelId]->_behaviors = behaviors;

	_playFromCache = true;
	const SpriteInfo &span = _currentFrame->_sprites[channelId]->_spriteInfo;
	for (int i = MAX<int>(span.startFrame, 1); i <= span.endFrame && i <= (int)_scoreCache.size(); i++) {
		if (channelId < (int)_scoreCache[i - 1]->_sprites.size())
			_scoreCache[i - 1]->_sprites[channelId]->_behaviors = behaviors;
	}

	// The new behaviors start with the next visit of the sprite
	if (channel->_scriptInstanceList.isVoid() && channel->_startFrame > 0) {
		channel->_scriptInstanceList.type = ARRAY;
		channel->_scriptInstanceList.u.farr = new FArray;
	}
}

// A sprite of D6+ lasts as long as its entry in the sprite list, new ones as long as the channel is not empty
void Score::updateSpriteSpans() {
	for (uint channel = 0; channel < _currentFrame->_sprites.size(); channel++) {
		for (uint first = 0, last; first < _scoreCache.size(); first = last + 1) {
			const Sprite *sprite = _scoreCache[first]->_sprites[channel];
			for (last = first; last + 1 < _scoreCache.size(); last++) {
				const Sprite *next = _scoreCache[last + 1]->_sprites[channel];
				if (next->_spriteListIdx != sprite->_spriteListIdx || !next->_castId.member != !sprite->_castId.member)
					break;
			}

			for (uint i = first; i <= last; i++) {
				_scoreCache[i]->_sprites[channel]->_spriteInfo.startFrame = first + 1;
				_scoreCache[i]->_sprites[channel]->_spriteInfo.endFrame = last + 1;
			}
		}
	}

	for (uint first = 0, last; first < _scoreCache.size(); first = last + 1) {
		const MainChannels &main = _scoreCache[first]->_mainChannels;
		for (last = first; last + 1 < _scoreCache.size(); last++) {
			const MainChannels &next = _scoreCache[last + 1]->_mainChannels;
			if (next.scriptSpriteListIdx != main.scriptSpriteListIdx || next.actionId != main.actionId)
				break;
		}

		for (uint i = first; i <= last; i++) {
			_scoreCache[i]->_mainChannels.scriptSpriteInfo.startFrame = first + 1;
			_scoreCache[i]->_mainChannels.scriptSpriteInfo.endFrame = last + 1;
		}
	}
}

} // End of namespace Director
