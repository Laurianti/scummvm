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


#include "hollywood/tnbt/engine.h"

namespace Hollywood {
namespace NextBigThing {

enum { kMummyChunk = 4, kDaggerChunk, kSarcophagusChunk, kOpenSarcophagusChunk = 13 };
enum { kExitSpot = 1, kSarcophagusSpot, kMummySpot, kDaggerSpot, kFirstSarcophagusSpot };
enum { kSarcophagusCount = 7 };
// The cover of a sarcophagus that moves by itself.
enum { kCoverPlace, kCoverFrame };
enum { kOpenFrame = 16, kClosedFrame = 22 };

void NextBigThingEngine::enterCrypt() {
	updateCrypt();
	// When a game is loaded the tune goes on.
	if (!_way && !_state.flags[kOpenedSarcophagus304])
		playTheme(61, 0.7f, 0, 0, kShellGameMusic);
}

void NextBigThingEngine::updateCrypt() {
	const byte *flags = _state.flags;
	const bool opened = flags[kOpenedSarcophagus304];
	for (uint i = 0; i < kSarcophagusCount; ++i) {
		const byte spot = kFirstSarcophagusSpot + i;
		_room.hotspots[spot].name = kSarcophagusSpot;
		if (opened)
			_room.hotspots[spot].approaches[kUse] = RoomInfo::kTurn;
		// The map has a place for what is in each sarcophagus.
		const bool mummy = opened && spot == flags[kMummyPlace304];
		_map.change(RoomMap::kHotspot, spot, mummy ? (uint)kMummySpot : spot);
		_map.change(RoomMap::kHotspot, spot + kSarcophagusCount, mummy ? (uint)kMummySpot : spot);
		_map.change(RoomMap::kHotspot, spot + 2 * kSarcophagusCount,
			!mummy ? spot : (uint)(flags[kTookDagger304] ? kMummySpot : kDaggerSpot));
	}
	if (opened) {
		const RoomInfo::Hotspot &sarcophagus = _room.hotspots[flags[kMummyPlace304]];
		RoomInfo::Hotspot &mummy = _room.hotspots[kMummySpot], &dagger = _room.hotspots[kDaggerSpot];
		mummy.walkPoint = dagger.walkPoint = sarcophagus.walkPoint;
		mummy.turnPoint = dagger.turnPoint = sarcophagus.turnPoint;
		mummy.markerPoint = sarcophagus.markerPoint + Common::Point(0, flags[kTookDagger304] ? 50 : 100);
		dagger.markerPoint = sarcophagus.markerPoint;
		dagger.facing = sarcophagus.facing;
	}
}

bool NextBigThingEngine::playCryptEntrance(uint way, bool atOnce) {
	byte *flags = _state.flags;
	if (!flags[kVisitedRoom304]) {
		// The mummy is not in the middle, and it moves on by some places every time.
		uint place = _random.getRandomNumber(5);
		place += place > 2;
		const byte spot = kFirstSarcophagusSpot + place;
		flags[kMummyPlace304] = spot;
		flags[kMummySteps304] = 3 + _random.getRandomNumber(2);
		comeIn(way, false);
		startWalk(_state.position, facingSpot(spot));
		moveCover(place, true);
		finishWalk();
		say(0, 0);
		startWalk(_room.hotspots[spot].walkPoint, _room.hotspots[spot].facing);
		moveCover(place, false);
		finishWalk();
		moveMummy();
		openSarcophagus(place);
		say(0, 1);
		showMummy();
		say(0, 2);
		flags[kVisitedRoom304] = 1;
		_musics[kTempleMusic].leave();
		showGoal(22, TextStore::textId(_room.id, 0, 10));
	} else {
		_musics[kTempleMusic].leave();
		comeIn(way, atOnce);
	}
	if (!flags[kOpenedSarcophagus304]) {
		playMusic(5, 60, 0.7f);
		playEffect(63, 0.5f, 0.8f * kQuiet);
		wait(2000);
		playTheme(61, 0.7f, 0, 0, kShellGameMusic);
	}
	return true;
}

void NextBigThingEngine::moveCover(uint place, bool opens) {
	_sceneValues[kCoverPlace] = place;
	playEffect((opens ? 45 : 47) + _random.getRandomBit(), (2 + place) / 10.0f);
	const uint last = opens ? kOpenFrame : kClosedFrame;
	for (uint frame = opens ? 1 : kOpenFrame + 1; running() && frame <= last; ++frame) {
		_sceneValues[kCoverFrame] = frame;
		wait(kFrameTime);
	}
	if (!opens)
		_sceneValues[kCoverFrame] = 0;
}

void NextBigThingEngine::showMummy() {
	// It laughs at Dan from another sarcophagus, and goes to the next one.
	const byte spot = _state.flags[kMummyPlace304];
	startWalk(_state.position, facingSpot(spot));
	moveCover(spot - kFirstSarcophagusSpot, true);
	finishWalk();
	wait(1000);
	moveCover(spot - kFirstSarcophagusSpot, false);
	moveMummy();
}

void NextBigThingEngine::moveMummy() {
	byte &spot = _state.flags[kMummyPlace304];
	spot = kFirstSarcophagusSpot + (spot - kFirstSarcophagusSpot + _state.flags[kMummySteps304]) % kSarcophagusCount;
}

void NextBigThingEngine::openSarcophagus(uint place) {
	const uint chunk = kOpenSarcophagusChunk + place;
	const float side = (2 + place) / 10.0f;
	const bool found = _state.flags[kMummyPlace304] == kFirstSarcophagusSpot + place;
	animate(chunk, 1, 4);
	playStep(side, 0);
	animate(chunk, 5, 6);
	playEffect(45 + _random.getRandomBit(), side);
	animate(chunk, 7, 21);
	if (found) {
		playMusic(5, 60, 0.7f);
		_musics[kShellGameMusic].fadeOut(300);
		playEffect(63, 0.5f, 0.8f * kQuiet);
		animate(chunk, 59, 62);
		playStep(side, 0);
		animate(chunk, 63, 65);
		return;
	}
	animate(chunk, 22, 29);
	hold(chunk, 29);
	if (_state.flags[kVisitedRoom304])
		stopShellGame();
	animate(chunk, 39, 42);
	playEffect(47 + _random.getRandomBit(), side);
	animate(chunk, 43, 48);
	playStep(side, 0);
	animate(chunk, 49, 54);
}

void NextBigThingEngine::stopShellGame() {
	// The tune gets slower and lower, like an old record that stops.
	playEffect(64, 0.5f, 0.8f * kQuiet);
	for (uint rate = 44000; running() && rate > 10000; rate -= 600) {
		_musics[kShellGameMusic].setRate(rate);
		poll(false);
		tick();
	}
	_musics[kShellGameMusic].stop();
}

void NextBigThingEngine::drawCrypt() {
	const byte *flags = _state.flags;
	const uint mummy = flags[kMummyPlace304] - kFirstSarcophagusSpot;
	drawAnimation(kMummyChunk, mummy);
	if (!flags[kTookDagger304])
		drawAnimation(kDaggerChunk, mummy);
	for (int i = 0; i < kSarcophagusCount; ++i) {
		uint frame = i == _sceneValues[kCoverPlace] ? _sceneValues[kCoverFrame] : 0;
		if (_animation == kOpenSarcophagusChunk + i) {
			// The cover follows the hands of Dan. After frame 58 it is already open.
			if (_frame < 43 || _frame > 58)
				frame = _frame > 22 ? (uint)kOpenFrame : _frame > 6 ? _frame - 6 : 0;
			else
				frame = _frame < 49 ? _frame - 26 : 0;
		} else if (flags[kOpenedSarcophagus304]) {
			frame = i == (int)mummy ? kOpenFrame : 0;
		}
		drawAnimation(kSarcophagusChunk + i, frame);
	}
	drawActor(false);
}

void NextBigThingEngine::cryptAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kExitSpot:
		if (!flags[kOpenedSarcophagus304]) {
			stopShellGame();
			resumeMusic(kTempleMusic, kMusicVolume);
		}
		if (!_atOnce)
			walkInView(Common::Point(960 + (_state.position.x - 960) / 2, 1199), 0xff, false);
		enter(kCourtyard, 5, _atOnce);
		break;
	case kMummySpot:
		mummyAction(verb, item);
		break;
	case kDaggerSpot:
		if (verb == kLook) {
			say(11, 0);
		} else {
			const uint place = flags[kMummyPlace304] - kFirstSarcophagusSpot;
			animate(kOpenSarcophagusChunk + place, 69, 71);
			playStep((2 + place) / 10.0f, 0);
			animate(kOpenSarcophagusChunk + place, 72, 74);
			flags[kTookDagger304] = 1;
			updateCrypt();
			take(kDagger, 12, 0);
			say(12, 1);
		}
		break;
	default:
		if (item) {
			byte &count = flags[kUsedThingsWithSarcophagus304];
			if (count % 5)
				refuse();
			else
				say(3, 0);
			count = count < 255 ? count + 1 : 1;
		} else if (flags[kOpenedSarcophagus304]) {
			// Some lines are of other rooms, or of the whole game.
			static const struct {
				uint16 room;
				byte row, variant;
			} lines[] = {{kBedroom, 28, 1}, {kCourtyard, 22, 0}, {0, 52, 0}, {0, 52, 1}, {0, 56, 0}};
			const auto &line = lines[_random.getRandomNumber(ARRAYSIZE(lines) - 1)];
			speak(TextStore::textId(line.room, line.row, line.variant));
		} else {
			playShellGame(spot);
		}
		break;
	}
}

void NextBigThingEngine::playShellGame(byte spot) {
	byte *flags = _state.flags;
	openSarcophagus(spot - kFirstSarcophagusSpot);
	if (spot == flags[kMummyPlace304]) {
		// In the end Dan says how it goes.
		flags[kOpenedSarcophagus304] = 1;
		updateCrypt();
		say(2, 2);
		wait(160);
		say(2, 3);
		showGoal(22, TextStore::textId(_room.id, 2, 10));
		say(2, 20);
		resumeMusic(kTempleMusic, kMusicVolume, 0.5f, 3000);
		say(2, 18 + flags[kMummySteps304]);
		return;
	}
	byte &count = flags[kWrongSarcophagi304];
	if (count && count % 5 == 0)
		say(2, count % 10 ? 0 : 1);
	count = count < 255 ? count + 1 : 1;
	playEffect(_ownEffects[0], 66, (flags[kMummyPlace304] - 3) / 10.0f, 0.8f);
	showMummy();
	wait(2000);
	playMusic(5, 60, 0.7f);
	wait(2000);
	playTheme(61, 0.7f, 0, 0, kShellGameMusic);
	playEffect(65, 0.5f, 0.8f * kQuiet);
}

void NextBigThingEngine::mummyAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kSeenMummy304]) {
				say(4, 0);
				wait(160);
				flags[kSeenMummy304] = 1;
				say(4, 1);
			} else if (flags[kSeenMummy304] < 3) {
				say(4, 1 + flags[kSeenMummy304]++);
			} else {
				const uint line = _random.getRandomNumber(2);
				say(4, line ? 1 + line : 0);
			}
		} else {
			say(5, _random.getRandomBit());
		}
		break;
	case kTopHat:
		say(6, 0);
		break;
	case kBeetle:
		say(7, 0);
		break;
	case kRemoteControl:
		say(8, 0);
		break;
	case kTempleBat:
		say(9, 0);
		break;
	case kStaff:
		say(10, 0);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
