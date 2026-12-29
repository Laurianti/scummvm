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

#include "audio/audiostream.h"
#include "audio/decoders/mp3.h"
#include "audio/decoders/wave.h"
#include "common/debug.h"
#include "common/ptr.h"
#include "common/substream.h"
#include "hollywood/debug.h"
#include "hollywood/tnbt/audio.h"

namespace Hollywood {
namespace NextBigThing {

static const uint kEntrySize = 49;

// How loud a sound is on one of the speakers, that gets this part of its volume.
static float speakerLevel(float part) {
	return part > 0.5f ? 0.6f + 0.4f * part : 1.6f * part;
}

void FadingSound::setLevel(float level) {
	_level = level;
	setVolume(speakerLevel(_level * kQuiet / 2) * Audio::Mixer::kMaxChannelVolume);
}

void FadingSound::fade(float from, float to, uint duration) {
	_target = to;
	_speed = (to - from) / duration;
	setLevel(from);
}

void FadingSound::advance(uint elapsed) {
	if (_level == _target)
		return;
	const float level = _level + _speed * elapsed;
	setLevel(_speed > 0 ? MIN(level, _target) : MAX(level, _target));
	if (_level <= 0)
		stop();
}

bool GameAudio::readEntry(Common::File &file, Entry &entry) {
	entry.offset = file.readUint32LE();
	entry.size = file.readUint32LE();
	entry.type = file.readByte();
	entry.name.clear();
	for (uint i = 0, end = false; i < 20; ++i) {
		const uint16 chr = file.readUint16LE();
		end |= !chr;
		if (!end)
			entry.name += (char)chr;
	}
	return !file.err() && !file.eos();
}

static Common::Path voiceArchive(uint chapter) {
	return Common::Path(Common::String::format("DATAA%u.000", chapter));
}

bool GameAudio::loadVoices(uint chapter) {
	_voices.clear();
	const uint chapters[] = {0, chapter};
	for (uint number : chapters) {
		Common::File file;
		if (!file.open(voiceArchive(number)))
			return false;
		const uint32 count = file.readUint32LE();
		for (uint i = 0; i < count; ++i) {
			Entry entry;
			if (!readEntry(file, entry))
				return false;
			const Voice voice = {number, i};
			_voices[atoi(entry.name.c_str())] = voice;
		}
	}
	return true;
}

uint32 GameAudio::play(const Common::Path &archive, uint index, Audio::Mixer::SoundType type, SoundChannel &channel, float volume,
		float side, bool loop) {
	channel.stop();
	Common::ScopedPtr<Common::File> file(new Common::File);
	Entry entry;
	if (!file->open(archive) || index >= file->readUint32LE() || !file->seek(4 + index * kEntrySize) || !readEntry(*file, entry) ||
			!entry.size || (uint64)entry.offset + entry.size > (uint64)file->size())
		return 0;
	Audio::SeekableAudioStream *sound = nullptr;
	Common::SeekableReadStream *stream = new Common::SeekableSubReadStream(file.release(), entry.offset, entry.offset + entry.size,
		DisposeAfterUse::YES);
	if (entry.type == 1) {
#ifdef USE_MAD
		sound = Audio::makeMP3Stream(stream, DisposeAfterUse::YES);
#else
		delete stream;
#endif
	} else {
		sound = Audio::makeWAVStream(stream, DisposeAfterUse::YES);
	}
	if (!sound)
		return 0;
	const uint32 duration = sound->getLength().msecs();
	// The channel finds the two levels again from the position of the sound.
	const float left = speakerLevel(volume * (1 - side)), right = speakerLevel(volume * side), loudest = MAX(left, right);
	const float angle = loudest > 0 ? (right * right / (left * left + right * right) - 0.5f) * M_PI : 0;
	const Common::Point position(1000 * sinf(angle), 1000 * cosf(angle));
	Audio::AudioStream *playback = sound;
	if (loop)
		playback = new Audio::LoopingAudioStream(sound, 0);
	channel.play(_mixer, type, playback, loudest * Audio::Mixer::kMaxChannelVolume, &position, 0, 1, SoundChannel::kStereoPan);
	debugC(2, kDebugResources, "The Next BIG Thing: sound %u of %s, %u ms", index, archive.toString().c_str(), duration);
	return duration;
}

void GameAudio::playLine(uint position, uint32 id) {
	_mouth.clear();
	if (_lipSync.seek(position * 8)) {
		const uint32 offset = _lipSync.readUint32LE(), count = _lipSync.readUint32LE();
		if (count && (uint64)offset + count <= (uint64)_lipSync.size() && _lipSync.seek(offset)) {
			_mouth.resize(count);
			_lipSync.read(_mouth.data(), count);
		}
	}
	_speech.stop();
	_lineDuration = 0;
	if (_voices.contains(id))
		_lineDuration = play(voiceArchive(_voices[id].chapter), _voices[id].index, Audio::Mixer::kSpeechSoundType, _speech);
}

byte GameAudio::mouth(uint32 elapsed) const {
	const uint i = elapsed / 50;
	return i < _mouth.size() && _mouth[i] <= 16 ? _mouth[i] : 0;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
