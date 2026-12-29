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
#include "hollywood/tnbt/engine.h"

namespace Hollywood {
namespace NextBigThing {

void NextBigThingEngine::playEffect(uint sample, float side, float volume) {
	_audio.play(soundBank(), sample, Audio::Mixer::kSFXSoundType, _effect, volume, side);
}

void NextBigThingEngine::playInterfaceSound(uint sample) {
	_audio.play("RESOURCE.S00", sample, Audio::Mixer::kSFXSoundType, _interface, kInterfaceVolume * kQuiet);
}

void NextBigThingEngine::playMusic(uint sample) {
	_audio.play(soundBank(), sample, Audio::Mixer::kMusicSoundType, _music, 0);
	_music.fade(kMusicVolume, kMusicVolume, 1);
}

void NextBigThingEngine::playNoise(uint sample, FadingSound &noise, uint fadeIn) {
	_audio.play(soundBank(), sample, Audio::Mixer::kSFXSoundType, noise, 0, 0.5f, true);
	noise.fade(0, kNoiseVolume, fadeIn);
}

void NextBigThingEngine::startParty() {
	// The party starts while Dan goes there.
	const uint kFirstPiece = 10, kPieces = 6, kFadeIn = 1500;
	_ambience.stop();
	playNoise(1, _partyNoise, kFadeIn);
	_audio.play(soundBank(), kFirstPiece + _random.getRandomNumber(kPieces - 1), Audio::Mixer::kMusicSoundType, _partyMusic, 0);
	_partyMusic.fade(0, kMusicVolume, kFadeIn);
}

void NextBigThingEngine::advanceSounds(uint elapsed) {
	FadingSound *sounds[] = {&_music, &_partyMusic, &_ambience, &_partyNoise};
	for (FadingSound *sound : sounds)
		sound->advance(elapsed);
}

void NextBigThingEngine::updateMusic(uint elapsed) {
	if (!_room.id || _state.room != kParkingLot || _music.isPlaying()) {
		_musicDelay = 0;
	} else if (!_musicDelay) {
		// After a piece there are from one to two and a half minutes of silence.
		_musicDelay = (2 + _random.getRandomNumber(3)) * 30000;
	} else {
		_musicDelay -= MIN(elapsed, _musicDelay);
		if (!_musicDelay)
			playMusic(5 + _random.getRandomBit());
	}
}

void NextBigThingEngine::updateAmbience(uint fadeIn) {
	if (_state.room != kParkingLot)
		_ambience.stop();
	else if (!_ambience.isPlaying())
		playNoise(0, _ambience, fadeIn);
}

void NextBigThingEngine::playFootstep(bool stop) {
	// Each kind of floor has three sounds for the steps, and one for the last step.
	const uint kFirstStep = 20;
	const byte surface = _map.at(RoomMap::kSurface, _state.position);
	uint step = 3;
	if (!stop) {
		do {
			step = _random.getRandomNumber(2);
		} while (step == _lastStep);
	}
	_lastStep = step;
	// The smaller the player is, the farther it is.
	const float volume = kStepVolume * kQuiet * (0.5f + _room.playerHeight(_map, _state.position) / 2000.0f);
	_audio.play("RESOURCE.S00", kFirstStep + (surface > 7 ? 0 : surface) * 4 + step, Audio::Mixer::kSFXSoundType, _footstep, volume,
		(float)(_state.position.x - _camera.x) / kWidth);
}

void NextBigThingEngine::say(uint row, uint variant) {
	speak(TextStore::textId(_room.id, row, variant));
}

void NextBigThingEngine::inventoryLine(uint row, uint variant) {
	speak(TextStore::textId(chapter() * 100, row, variant));
}

bool NextBigThingEngine::startLine(int line) {
	if (!running() || line < 0)
		return false;
	_subtitle = _texts.read(line);
	_speaker = _texts.speaker(line);
	_audio.playLine(line, _texts.id(line));
	_speaking = true;
	_speechStart = gameTime();
	return true;
}

void NextBigThingEngine::speak(uint32 id) {
	if (!running())
		return;
	int line = _texts.find(id);
	if (line < 0) {
		warning("The Next BIG Thing: Missing dialogue line %u", id);
		return;
	}
	while (_texts.id(line) / 10 == id / 10 && startLine(line)) {
		finishSpeech();
		++line;
	}
	// The answers wait for whoever is moving.
	if (_inConversation)
		waitForDan();
}

void NextBigThingEngine::finishSpeech() {
	if (!_speaking)
		return;
	const uint32 duration = _audio.lineDuration() ? _audio.lineDuration() : MAX<uint32>(1100, _subtitle.size() * 50);
	while (running() && gameTime() - _speechStart < duration) {
		if (poll(false))
			break;
		tick();
	}
	_audio.stopSpeech();
	_speaking = false;
	_subtitle.clear();
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
