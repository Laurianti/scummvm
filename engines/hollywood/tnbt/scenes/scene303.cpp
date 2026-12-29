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

enum {
	kPondChunk = 5, kFountainChunk, kTheaterDoorChunk, kOtherTheaterDoorChunk, kGoToGuardChunk, kCloseUpChunk, kCloseUpGuardChunk,
	kCloseUpFaceChunk, kTalkToGuardChunk, kGuardChunk, kFreeBeetleChunk = 18, kTorchesChunk
};
enum {
	kOraclesDoorSpot = 2, kCryptDoorSpot, kTheaterSpot, kAltarDoorSpot, kTerraceSpot, kEyeSpot, kSnakeSpot, kStatueSpot, kPondSpot,
	kGuardSpot, kOtherSnakeSpot, kOtherOraclesDoorSpot, kOtherTheaterSpot
};
enum { kGuardCalled, kCloseUp };
enum { kTempleGuard };

void NextBigThingEngine::enterCourtyard() {
	const byte *flags = _state.flags;
	// The guard rests, looks to a side or to the other, or turns to Dan.
	static const AnimationState guardStates[] = {
		{0, 0, 0}, {1, 2, 2}, {3, 3, 2}, {2, 1, 0}, {7, 8, 5}, {9, 9, 5}, {8, 7, 0}, {13, 24, 8}, {25, 25, 8}, {24, 13, 0}
	};
	_actors[kTempleGuard].setStates(guardStates);
	static const byte closed[] = {1, 7, 9, 12};
	for (byte zone : closed)
		_map.change(RoomMap::kZone, zone, 0);
	// The places that one can reach from two sides, and the names that change when Dan knows what is behind a door.
	_room.hotspots[kOtherSnakeSpot].name = kSnakeSpot;
	_room.hotspots[kOtherOraclesDoorSpot].name = kOraclesDoorSpot;
	_room.hotspots[kOtherTheaterSpot].name = kTheaterSpot;
	_room.hotspots[kOraclesDoorSpot].nameVariant = _room.hotspots[kOtherOraclesDoorSpot].nameVariant = flags[kVisitedRoom302];
	_room.hotspots[kCryptDoorSpot].nameVariant = flags[kVisitedRoom304];
	if (flags[kVisitedRoom309])
		_room.hotspots[kAltarDoorSpot].nameVariant = !flags[kUsedTopHatWithPyramid309] ? 1 : !flags[kUsedSpinningTopHat309] ? 2 : 3;
	updateCourtyard();
}

void NextBigThingEngine::updateCourtyard() {
	const byte *flags = _state.flags;
	if (flags[kTalkedToGuard303]) {
		_room.hotspots[kGuardSpot].itemApproaches[kTempleBat] = RoomInfo::kWalk;
		_room.hotspots[kGuardSpot].itemApproaches[kBookOfTheDead] = flags[kShownBook303] ? RoomInfo::kTurn : RoomInfo::kWalk;
	}
	if (flags[kTookBookOfTheDead303]) {
		_room.hotspots[kPondSpot].nameVariant = 1;
		_room.hotspots[kPondSpot].verbs = 4;
		_room.hotspots[kPondSpot].itemApproaches.clear();
	}
}

bool NextBigThingEngine::playCourtyardEntrance(uint way, bool atOnce) {
	if (way == 1 || way == 2) {
		// Out of the theater.
		const uint chunk = way == 1 ? kTheaterDoorChunk : kOtherTheaterDoorChunk;
		placePlayer(_room.hotspots[way == 1 ? kTheaterSpot : kOtherTheaterSpot].walkPoint, 3);
		if (!atOnce) {
			animate(chunk, 1, 5);
			playStep(0.02f);
			animate(chunk, 6, 11);
			playStep(0.03f);
			animate(chunk, 12, 16);
			playStep(0.03f);
			animate(chunk, 17, 17);
		}
		return true;
	}
	if (way == 8) {
		// After the test of the Oracle.
		comeIn(way, false);
		say(0, 0);
	}
	return way == 8;
}

void NextBigThingEngine::drawCourtyard() {
	const byte *flags = _state.flags;
	if (_sceneValues[kCloseUp]) {
		drawAnimation(kCloseUpChunk, 0);
		drawAnimation(kCloseUpGuardChunk, flags[kTookStaff303]);
		drawAnimation(kCloseUpFaceChunk, (flags[kTookStaff303] ? 18 : 0) + face(_speaking && !isPlayerTalking()));
		return;
	}
	if (!flags[kTookBookOfTheDead303])
		drawAnimation(kPondChunk, _time / kFrameTime % 96);
	// Without the staff the guard has other pictures.
	drawAnimation(kGuardChunk, _actors[kTempleGuard].frame() + (flags[kTookStaff303] ? 44 : 0));
	drawAnimation(kTorchesChunk, _time / kFrameTime % 37);
	if (!flags[kTookBookOfTheDead303])
		drawAnimation(kFountainChunk, _time / 40 % 48);
	drawActor(false);
}

void NextBigThingEngine::advanceTempleGuard() {
	Actor &actor = _actors[kTempleGuard];
	const byte state = actor.state();
	const bool called = _sceneValues[kGuardCalled];
	if (state == 0) {
		if (!called && !_random.getRandomNumber(19))
			actor.set(_random.getRandomBit() ? 1 : 4);
	} else if (state == 2 || state == 5) {
		if (called || !_random.getRandomNumber(19))
			actor.set(state + 1);
	} else {
		actor.advance();
	}
}

void NextBigThingEngine::courtyardAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kTheaterSpot:
	case kOtherTheaterSpot:
		if (!_atOnce) {
			const uint chunk = spot == kTheaterSpot ? kTheaterDoorChunk : kOtherTheaterDoorChunk;
			animate(chunk, 21, 23);
			playStep(0.02f);
			animate(chunk, 24, 29);
			playStep(0.01f);
			animate(chunk, 30, 35);
			playStep(0.01f);
			animate(chunk, 36, 36);
		}
		enter(kTheater, spot == kTheaterSpot ? 2 : 1, _atOnce);
		break;
	case kTerraceSpot:
		if (item) {
			if (_random.getRandomNumber(99) < 40)
				say(7, 0);
			else if (_random.getRandomNumber(2) < 2)
				say(7, 1);
			else
				speak(TextStore::textId(0, 56, 0));
		} else {
			say(6, _random.getRandomBit());
		}
		break;
	case kEyeSpot:
		eyeAction(verb, item);
		break;
	case kSnakeSpot:
	case kOtherSnakeSpot:
		snakeAction(verb, item);
		break;
	case kStatueSpot:
		if (item)
			say(19, 0);
		else if (verb == kLook)
			say(17, nextLine(kSeenStatue303, 3));
		else
			say(18, 0);
		break;
	case kPondSpot:
		pondAction(verb, item);
		break;
	case kGuardSpot:
		templeGuardAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::eyeAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kUse) {
			say(9, 0);
		} else if (!flags[kVisitedRoom302]) {
			say(8, 0);
		} else {
			// There is another line when Dan has seen the Oracle, and another one after he has given him the staff.
			const uint line = flags[kGaveStaff302] ? 2 : 1;
			byte &seen = flags[flags[kGaveStaff302] ? kSeenEye303_2 : kSeenEye303];
			say(8, !seen || _random.getRandomBit() ? line : 0);
			seen = 1;
		}
		break;
	case kStaff:
		say(10, 0);
		break;
	case kDagger:
		say(12, 0);
		break;
	default:
		say(11, 0);
		break;
	}
}

void NextBigThingEngine::snakeAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (flags[kSeenSnake303] < 4) {
				say(13, flags[kSeenSnake303]++);
			} else {
				const uint roll = _random.getRandomNumber(4);
				say(13, roll < 4 ? roll : 4 + _random.getRandomBit());
			}
		} else if (!flags[kUsedSnake303]) {
			flags[kUsedSnake303] = 1;
			say(14, 0);
		} else {
			say(14, _random.getRandomNumber(2));
		}
		break;
	case kTempleBat:
	case kStaff:
	case kDagger:
		say(15, 0);
		break;
	default:
		say(16, 0);
		break;
	}
}

void NextBigThingEngine::pondAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (flags[kTookBookOfTheDead303]) {
				say(20, 5);
			} else if (!flags[kSeenPond303]) {
				say(20, 0);
				wait(160);
				flags[kSeenPond303] = 1;
				say(20, 1);
			} else if (flags[kSeenPond303] < 4) {
				say(20, 1 + flags[kSeenPond303]++);
			} else {
				const uint line = _random.getRandomNumber(3);
				say(20, line ? 1 + line : 0);
			}
		} else if (verb == kUse) {
			say(21, nextLine(kUsedPond303, 2));
		} else {
			say(22, 0);
		}
		break;
	case kBeetle:
		removeItem(kBeetle);
		say(23, 0);
		walkInView(_room.hotspots[kPondSpot].walkPoint, 1);
		animate(kFreeBeetleChunk, 1, 9);
		playStep(0.25f);
		animate(kFreeBeetleChunk, 10, 18);
		playEffect(25, 0.4f);
		animate(kFreeBeetleChunk, 19, 28);
		playStep(0.23f);
		animate(kFreeBeetleChunk, 29, 34);
		playStep(0.24f);
		animate(kFreeBeetleChunk, 35, 38);
		playEffect(26, 0.4f);
		animate(kFreeBeetleChunk, 39, 54);
		_musics[kTempleMusic].leave();
		_noises[0].fadeOut(2500);
		playMovie("VC06");
		flags[kTookBookOfTheDead303] = 1;
		updateCourtyard();
		take(kBookOfTheDead, 23, 10);
		placePlayer(_room.hotspots[kPondSpot].walkPoint, 5);
		break;
	case kMagicWand:
	case kTopHat:
		say(24, 0);
		break;
	default:
		say(25, nextLine(kUsedThingsWithPond303, 2));
		break;
	}
}

void NextBigThingEngine::templeGuardAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	// Until they have met, Dan does not know who he is.
	if (item && !flags[kTalkedToGuard303]) {
		say(27, 50);
		return;
	}
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			const bool first = !flags[kSeenGuard303];
			if (!flags[kTalkedToGuard303] || flags[kTookStaff303]) {
				say(26, flags[kTalkedToGuard303] ? 2 : 0);
			} else {
				flags[kSeenGuard303] = 1;
				say(26, first ? 1 : _random.getRandomBit());
			}
		} else {
			talkToTempleGuard();
		}
		break;
	case kTempleBat:
		visitTempleGuard();
		say(27, 20);
		for (uint i = 0; i < 7; ++i)
			say(28, i);
		wait(160);
		_musics[kCharacterMusic].fadeOut(1500);
		say(28, 7);
		playMusic(kMovieMusic, 14, kMusicVolume);
		playMovie("VC08");
		playTheme(4, kMusicVolume, 0, 0, kCharacterMusic);
		flags[kTookStaff303] = 1;
		say(28, 10);
		say(28, 11);
		say(28, 12);
		removeItem(kTempleBat);
		take(kStaff, 13, 0);
		leaveTempleGuard(false);
		break;
	case kBookOfTheDead:
		if (flags[kShownBook303]) {
			say(31, 2);
		} else {
			visitTempleGuard();
			say(27, 20);
			say(31, 0);
			say(27, 31);
			say(31, 1);
			flags[kShownBook303] = 1;
			updateCourtyard();
			leaveTempleGuard();
		}
		break;
	case kCoin:
		say(29, 0);
		break;
	case kStaff:
		say(30, 0);
		break;
	case kMagicWand:
		say(32, 0);
		break;
	case kTopHat:
		say(33, 0);
		break;
	case kDagger:
		say(34, 0);
		break;
	case kRemoteControl:
		say(35, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToTempleGuard() {
	byte *flags = _state.flags;
	visitTempleGuard();
	if (!flags[kTalkedToGuard303]) {
		for (uint i = 0; i < 15; ++i) {
			if (i == 6)
				wait(160);
			say(27, i);
		}
		flags[kTalkedToGuard303] = 1;
		updateCourtyard();
	} else if (flags[kTalkedToGuard303] == 1 && !flags[kTookStaff303]) {
		for (uint i = 20; i < 24; ++i)
			say(27, i);
		flags[kTalkedToGuard303] = 2;
	} else {
		static const byte warnings[] = {31, 32, 1, 20, 22}, answers[] = {7, 9, 11, 23};
		say(27, warnings[_random.getRandomNumber(ARRAYSIZE(warnings) - 1)]);
		say(27, flags[kTookStaff303] ? 34 + _random.getRandomNumber(2) : answers[_random.getRandomNumber(ARRAYSIZE(answers) - 1)]);
	}
	leaveTempleGuard();
}

void NextBigThingEngine::visitTempleGuard() {
	_sceneValues[kGuardCalled] = 1;
	animate(kGoToGuardChunk, 2, 7);
	playStep(0.49f);
	animate(kGoToGuardChunk, 8, 14);
	playStep(0.5f);
	animate(kGoToGuardChunk, 15, 19);
	playStep(0.5f);
	animate(kGoToGuardChunk, 20, 21);
	_actors[kTempleGuard].set(7);
	animate(kTalkToGuardChunk, 16, 20);
	playStep(0.57f);
	animate(kTalkToGuardChunk, 21, 25);
	playStep(0.57f);
	animate(kTalkToGuardChunk, 26, 31);
	playStep(0.57f);
	animate(kTalkToGuardChunk, 32, 33);
	hold(kTalkToGuardChunk, 33);
	waitForActor(kTempleGuard, 8);
	_sceneValues[kCloseUp] = 1;
	_camera.x = 0;
	_musics[kTempleMusic].leave();
	playTheme(4, kMusicVolume, 0, 0, kCharacterMusic);
	_noises[0].stop();
}

void NextBigThingEngine::leaveTempleGuard(bool walksBack) {
	placePlayer(_room.hotspots[kGuardSpot].walkPoint, 5);
	_sceneValues[kCloseUp] = 0;
	resumeMusic(kTempleMusic, kMusicVolume);
	_musics[kCharacterMusic].fadeOut(1000);
	if (!_state.flags[kTookBookOfTheDead303])
		playNoise(0, 11, kNoiseVolume);
	if (walksBack) {
		animate(kTalkToGuardChunk, 35, 42);
		playStep(0.57f);
		animate(kTalkToGuardChunk, 43, 48);
		playStep(0.57f);
		animate(kTalkToGuardChunk, 49, 53);
		playStep(0.57f);
		animate(kTalkToGuardChunk, 54, 55);
	}
	_actors[kTempleGuard].set(9);
	animate(kGoToGuardChunk, 24, 29);
	playStep(0.49f);
	animate(kGoToGuardChunk, 30, 35);
	playStep(0.49f);
	animate(kGoToGuardChunk, 36, 40);
	playStep(0.48f);
	animate(kGoToGuardChunk, 41, 42);
	_sceneValues[kGuardCalled] = 0;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
