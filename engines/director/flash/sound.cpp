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

#include "common/endian.h"
#include "common/memstream.h"
#include "common/ptr.h"

#include "audio/audiostream.h"
#include "audio/decoders/adpcm_intern.h"
#include "audio/decoders/mp3.h"

#include "director/director.h"
#include "director/sound.h"
#include "director/window.h"
#include "director/flash/player.h"
#include "director/flash/sound.h"

namespace Director {

namespace Flash {

// Never created, it only gives access to the table
struct StepTable : public Audio::Ima_ADPCMStream {
	static int getStep(int index) { return _imaTable[index]; }
};

// Bits begin with the highest one of each byte. Behind the end they are 0
static uint32 readBits(const Common::Array<byte> &data, uint32 &pos, int count) {
	uint32 value = 0;
	for (; count > 0; count--, pos++)
		value = value << 1 | (pos / 8 < data.size() ? data[pos / 8] >> (7 - pos % 8) & 1 : 0);
	return value;
}

// Two to five bits for each sample, both channels in turn. A block has 4096 samples and begins with a whole one
static void unpackADPCM(const Common::Array<byte> &data, int channels, uint32 count, Common::Array<int16> &samples) {
	static const int8 changes[4][16] = {
		{ -1, 2 },
		{ -1, -1, 2, 4 },
		{ -1, -1, -1, -1, 2, 4, 6, 8 },
		{ -1, -1, -1, -1, -1, -1, -1, -1, 1, 2, 4, 6, 8, 10, 13, 16 }
	};

	const uint kBlockSize = 4096;
	uint32 pos = 0;
	const int bits = readBits(data, pos, 2) + 2;
	int values[2] = { 0, 0 }, indices[2] = { 0, 0 };
	for (uint32 i = 0; i < count && pos < data.size() * 8; i++) {
		for (int channel = 0; channel < channels; channel++) {
			int &value = values[channel], &index = indices[channel];
			if (i % kBlockSize == 0) {
				value = (int16)readBits(data, pos, 16);
				index = MIN<int>(readBits(data, pos, 6), 88);
			} else {
				const int code = readBits(data, pos, bits), sign = 1 << (bits - 1);
				int step = StepTable::getStep(index), change = 0;
				for (int bit = sign >> 1; bit; bit >>= 1, step >>= 1)
					if (code & bit)
						change += step;

				change += step;
				value = CLIP<int>(value + (code & sign ? -change : change), -32768, 32767);
				index = CLIP<int>(index + changes[bits - 2][code & (sign - 1)], 0, 88);
			}

			samples.push_back(value);
		}
	}
}

static void unpack(const Sound &sound, const Common::Array<byte> &data, uint32 count, Common::Array<int16> &samples) {
	if (sound.getCompression() == Sound::kADPCM) {
		unpackADPCM(data, sound.getChannels(), count, samples);
	} else if (sound.getCompression() == Sound::kNative || sound.getCompression() == Sound::kLittleEndian) {
		const uint size = sound.format & 2 ? 2 : 1;
		count = MIN<uint32>(count * sound.getChannels(), data.size() / size);
		for (uint32 i = 0; i < count; i++)
			samples.push_back(size == 2 ? (int16)READ_LE_UINT16(&data[i * 2]) : (int16)((data[i] - 128) * 256));
	}
}

const Common::Array<int16> &Sound::getSamples() const {
	if (!_samples.empty() || data.empty())
		return _samples;

	if (getCompression() != kMP3) {
		unpack(*this, data, count, _samples);
		return _samples;
	}
#ifdef USE_MAD
	Common::ScopedPtr<Audio::AudioStream> stream(Audio::makeMP3Stream(new Common::MemoryReadStream(data.data(), data.size()), DisposeAfterUse::YES));
	int16 buffer[2048];
	const uint32 size = count * getChannels();
	uint32 skipped = delay * getChannels();

	while (stream && !stream->endOfData() && _samples.size() < size) {
		const int read = stream->readBuffer(buffer, ARRAYSIZE(buffer));
		if (read <= 0)
			break;

		const uint32 first = MIN<uint32>(skipped, read);
		skipped -= first;
		for (int i = first; i < read && _samples.size() < size; i++)
			_samples.push_back(buffer[i]);
	}
#endif
	return _samples;
}

void SoundStart::read(Common::SWFReader &reader) {
	flags = reader.readByte();
	if (flags & kHasStart)
		start = reader.readUint32LE();
	if (flags & kHasEnd)
		end = reader.readUint32LE();
	if (flags & kHasLoops)
		loops = reader.readUint16LE();

	if (flags & kHasLevels) {
		levels.resize(reader.readByte());

		for (auto &level : levels) {
			level.time = reader.readUint32LE();
			level.left = reader.readUint16LE();
			level.right = reader.readUint16LE();
		}
	}
}

class MixStream : public Audio::AudioStream {
public:
	MixStream(Audio::AudioStream *stream, const Common::SharedPtr<Mix> &mix) : _stream(stream), _mix(mix) {}

	bool isStereo() const override { return true; }
	int getRate() const override { return _stream->getRate(); }
	bool endOfData() const override { return _stream->endOfData(); }

	int readBuffer(int16 *buffer, const int count) override {
		const int channels = _stream->isStereo() ? 2 : 1;
		int16 samples[512];
		int done = 0;
		while (done + 1 < count && !endOfData()) {
			const int read = _stream->readBuffer(samples, MIN<int>(ARRAYSIZE(samples), (count - done) / 2 * channels));
			if (read <= 0)
				break;

			for (int i = 0; i + channels <= read; i += channels) {
				const int left = samples[i], right = samples[i + channels - 1];
				buffer[done++] = CLIP<int>((left * _mix->ll + right * _mix->lr) / Mix::kOne, -32768, 32767);
				buffer[done++] = CLIP<int>((left * _mix->rl + right * _mix->rr) / Mix::kOne, -32768, 32767);
			}
		}

		return done;
	}

private:
	const Common::ScopedPtr<Audio::AudioStream> _stream;
	const Common::SharedPtr<Mix> _mix;
};

class EventStream : public Audio::AudioStream {
public:
	EventStream(const SoundStart &start) : _sound(*start.sound), _samples(start.sound->getSamples()), _levels(start.levels), _loops(start.loops) {
		_shift = 3 - (_sound.format >> 2 & 3);
		_first = _pos = start.start >> _shift;
		_end = MIN<uint32>(start.end >> _shift, _samples.size() / getSoundChannels());
		if (_pos >= _end)
			_isAtEnd = true;
	}

	bool isStereo() const override { return true; }
	int getRate() const override { return _sound.getRate(); }
	bool endOfData() const override { return _isAtEnd; }

	int readBuffer(int16 *buffer, const int count) override {
		const int channels = getSoundChannels();
		int done = 0;
		while (done + 1 < count && !_isAtEnd) {
			int left = 0x8000, right = 0x8000;
			if (!_levels.empty())
				getLevels(left, right);

			buffer[done++] = _samples[_pos * channels] * left / 0x8000;
			buffer[done++] = _samples[_pos * channels + channels - 1] * right / 0x8000;
			_played++;
			if (++_pos >= _end) {
				_pos = _first;
				_isAtEnd = --_loops <= 0;
			}
		}

		return done;
	}

private:
	int getSoundChannels() const { return _sound.getChannels(); }

	void getLevels(int &left, int &right) const {
		const uint32 time = _played << _shift;
		uint next = 0;
		while (next < _levels.size() && _levels[next].time <= time)
			next++;
		const SoundStart::Level &to = _levels[MIN<uint>(next, _levels.size() - 1)], &from = _levels[next ? next - 1 : 0];
		left = from.left;
		right = from.right;

		if (to.time > from.time) {
			const double part = (double)(time - from.time) / (to.time - from.time);
			left += (int)((to.left - from.left) * part);
			right += (int)((to.right - from.right) * part);
		}
	}

	const Sound &_sound;
	const Common::Array<int16> &_samples;
	const Common::Array<SoundStart::Level> _levels;
	uint32 _first = 0, _end = 0, _pos = 0, _played = 0;
	int _shift = 0, _loops;
	bool _isAtEnd = false;
};

// A frame without its part of the stream is silent
class TimelineStream : public Audio::AudioStream {
public:
	TimelineStream(const Timeline &frames, uint frame) : _frames(frames), _sound(frames.stream), _frame(frame) {}

	bool isStereo() const override { return _sound.getChannels() == 2; }
	int getRate() const override { return _sound.getRate(); }
	bool endOfData() const override { return _isAtEnd; }

	int readBuffer(int16 *buffer, const int count) override {
		int done = 0;
		while (done < count) {
			int read = 0;
			if (_silence) {
				read = MIN<int>(_silence, count - done);
				memset(buffer + done, 0, read * sizeof(int16));
				_silence -= read;
			} else if (_pos < _samples.size()) {
				read = MIN<int>(_samples.size() - _pos, count - done);
				memcpy(buffer + done, &_samples[_pos], read * sizeof(int16));
				_pos += read;
			} else if (_packets) {
				read = _packets->readBuffer(buffer + done, count - done);
			}

			done += MAX(read, 0);
			if (read > 0)
				continue;

			if (_frame >= _frames.size()) {
				_isAtEnd = true;
				break;
			}

			readFrame(_frames[_frame++].streamBlock);
		}

		return done;
	}

private:
	void readFrame(const Common::Array<byte> &block) {
		if (_sound.getCompression() != Sound::kMP3) {
			_samples.clear();
			_pos = 0;
			unpack(_sound, block, _sound.count, _samples);
			if (_samples.empty())
				_silence = _sound.count * _sound.getChannels();
			return;
		}

		if (block.size() < 4) {
			_silence = _sound.count * _sound.getChannels();
			return;
		}

		const int count = READ_LE_UINT16(&block[0]), offset = (int16)READ_LE_UINT16(&block[2]);
		if (!count || block.size() == 4) {
			_silence = MAX(-offset, 0) * _sound.getChannels();
			return;
		}
#ifdef USE_MAD
		if (!_packets) {
			Common::MemoryReadStream first(&block[4], block.size() - 4);
			_packets.reset(Audio::makePacketizedMP3Stream(first));
		}

		byte *packet = (byte *)malloc(block.size() - 4);
		memcpy(packet, &block[4], block.size() - 4);
		_packets->queuePacket(new Common::MemoryReadStream(packet, block.size() - 4, DisposeAfterUse::YES));
#endif
	}

	const Timeline &_frames;
	const Sound &_sound;
	uint _frame;
	uint32 _silence = 0, _pos = 0;
	Common::Array<int16> _samples;
	Common::ScopedPtr<Audio::PacketizedAudioStream> _packets;
	bool _isAtEnd = false;
};

bool SoundPlayer::isPlaying(const Voice &voice) const {
	DirectorSound *manager = _window->getSoundManager();
	return manager && manager->isChannelActive(voice.channel) && manager->getPlayCount(voice.channel) == voice.playCount;
}

void SoundPlayer::stop(uint index) {
	if (isPlaying(_voices[index]))
		_window->getSoundManager()->stopSound(_voices[index].channel);
	_voices.remove_at(index);
}

void SoundPlayer::stop() {
	while (!_voices.empty())
		stop(_voices.size() - 1);
}

void SoundPlayer::stopStream(const Clip *clip) {
	for (int i = _voices.size() - 1; i >= 0; i--)
		if (_voices[i].isStream && _voices[i].clip.get() == clip)
			stop(i);
}

void SoundPlayer::stopSounds(const Clip *clip, const Sound *sound) {
	for (int i = _voices.size() - 1; i >= 0; i--)
		if (!_voices[i].isStream && _voices[i].clip.get() == clip && (!sound || _voices[i].sound == sound))
			stop(i);
}

void SoundPlayer::setLevels(const Levels &levels) {
	_levels = levels;
	for (auto &voice : _voices)
		mix(voice);
}

// A clip which is gone cannot change its sounds any more
void SoundPlayer::mix(Voice &voice) {
	if (voice.clip && voice.clip->isRemoved)
		return;

	double ll = 1, lr = 0, rl = 0, rr = 1;
	const auto add = [&](const Levels &levels) {
		const double left = ll, right = lr, scale = levels.volume / 10000.0;
		ll = (levels.ll * left + levels.lr * rl) * scale;
		lr = (levels.ll * right + levels.lr * rr) * scale;
		rl = (levels.rl * left + levels.rr * rl) * scale;
		rr = (levels.rl * right + levels.rr * rr) * scale;
	};

	for (const Clip *clip = voice.clip.get(); clip; clip = clip->parent)
		add(clip->levels);
	add(_levels);
	const double most = 7 * Mix::kOne;	// Two samples with it fit into an int
	voice.mix->ll = (int)CLIP(ll * Mix::kOne, -most, most);
	voice.mix->lr = (int)CLIP(lr * Mix::kOne, -most, most);
	voice.mix->rl = (int)CLIP(rl * Mix::kOne, -most, most);
	voice.mix->rr = (int)CLIP(rr * Mix::kOne, -most, most);
}

uint SoundPlayer::play(Audio::AudioStream *stream, const Sound *sound, const Common::SharedPtr<Clip> &clip, bool isStream) {
	for (int i = _voices.size() - 1; i >= 0; i--)
		if (!_voices[i].isStream && !isPlaying(_voices[i]))
			_voices.remove_at(i);

	DirectorSound *manager = _window->getSoundManager();
	const int channel = stream->endOfData() ? 0 : manager->getFreeChannel();
	if (!channel) {
		delete stream;
		return 0;
	}
	Voice voice;
	voice.mix.reset(new Mix());
	voice.clip = clip;

	mix(voice);
	manager->playAssetStream(*new MixStream(stream, voice.mix), channel);
	voice.channel = channel;
	voice.playCount = manager->getPlayCount(channel);
	voice.sound = sound;
	voice.isStream = isStream;
	voice.number = ++_voiceCount;
	voice.begin = g_system->getMillis();
	voice.length = 0;
	_voices.push_back(voice);

	return voice.number;
}

uint SoundPlayer::start(const SoundStart &start, const Common::SharedPtr<Clip> &clip) {
	if (!start.sound)
		return 0;

	if (start.flags & SoundStart::kIsStop) {
		for (int i = _voices.size() - 1; i >= 0; i--)
			if (_voices[i].sound == start.sound)
				stop(i);

		return 0;
	}

	if (start.flags & SoundStart::kIsSingle)
		for (auto &voice : _voices)
			if (voice.sound == start.sound && isPlaying(voice))
				return 0;

	const uint number = play(new EventStream(start), start.sound, clip, false);
	if (number)
		_voices.back().length = (uint32)(start.sound->count * 1000.0 / start.sound->getRate());

	return number;
}

const SoundPlayer::Voice *SoundPlayer::findVoice(uint number) const {
	for (auto &voice : _voices)
		if (number && voice.number == number && isPlaying(voice))
			return &voice;
	return nullptr;
}

uint32 SoundPlayer::getPosition(uint number) const {
	const Voice *voice = findVoice(number);
	return voice && voice->length ? (g_system->getMillis() - voice->begin) % voice->length : 0;
}

bool SoundPlayer::isPlaying(uint number) const {
	return findVoice(number) != nullptr;
}

void SoundPlayer::startStream(const Common::SharedPtr<Clip> &clip, const Timeline &frames, int frame) {
	if (frames.stream.getCompression() >= Sound::kUnsupported)
		return;
	for (auto &voice : _voices)
		if (voice.isStream && voice.clip == clip)
			return;	// It has begun already, or ended
	play(new TimelineStream(frames, frame), &frames.stream, clip, true);
}

} // End of namespace Flash

} // End of namespace Director
