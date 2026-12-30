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
	kPyramidChunk = 5, kTopHatChunk, kRabbitChunk, kLookPyramidChunk, kPushPyramidChunk, kHitPyramidChunk, kPutTopHatChunk,
	kUseMagicWandChunk, kRightFireChunk, kLeftFireChunk
};
// The pyramid, the top hat over it and the rabbit that comes out of it are in the same place.
enum { kPyramidSpot = 2, kTopHatSpot, kRabbitSpot };
enum { kLeansOver, kSpinStart, kHeldFrame };

void NextBigThingEngine::enterAltarRoom() {
	_state.flags[kVisitedRoom309] = 1;
	_map.change(RoomMap::kZone, 2, 0);
	updateAltarRoom();
}

void NextBigThingEngine::updateAltarRoom() {
	const byte *flags = _state.flags;
	_map.change(RoomMap::kHotspot, kPyramidSpot, altarThing());
	if (flags[kUsedBatWithPyramid309])
		_room.hotspots[kPyramidSpot].itemApproaches[kTempleBat] = RoomInfo::kTurn;
	if (flags[kUsedMagicWandWithSpinningTopHat309]) {
		_room.hotspots[kTopHatSpot].approaches[kUse] = RoomInfo::kWalk;
		_room.hotspots[kTopHatSpot].itemApproaches[kMagicWand] = RoomInfo::kTurn;
	}
}

byte NextBigThingEngine::altarThing() const {
	const byte *flags = _state.flags;
	return flags[kUsedSpinningTopHat309] ? kRabbitSpot : flags[kUsedTopHatWithPyramid309] ? kTopHatSpot : kPyramidSpot;
}

uint NextBigThingEngine::spinFrame() const {
	return _sceneValues[kHeldFrame] ? _sceneValues[kHeldFrame] : (_time / 40 + _sceneValues[kSpinStart]) % 96;
}

bool NextBigThingEngine::isOverPyramid() const {
	return _sceneValues[kLeansOver];
}

void NextBigThingEngine::drawAltarRoom() {
	drawActor(true);
	drawAnimation(kPyramidChunk + altarThing() - kPyramidSpot, spinFrame());
	drawAnimation(kRightFireChunk, _time / kFrameTime % 48);
	drawAnimation(kLeftFireChunk, _time / kFrameTime % 48);
	drawActor(false);
}

void NextBigThingEngine::altarRoomAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kPyramidSpot:
		pyramidAction(verb, item);
		break;
	case kTopHatSpot:
		spinningTopHatAction(verb, item);
		break;
	case kRabbitSpot:
		switch (item) {
		case kNoItem:
			if (verb == kLook)
				say(13, nextLine(kSeenSpinningRabbit309, 2));
			else
				say(14, nextLine(kUsedSpinningRabbit309, 2));
			break;
		case kPyramid:
			say(16, 0);
			break;
		default:
			say(12, 0);
			break;
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::pyramidAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			byte &count = flags[kSeenPyramid309];
			if (!count || count % 2) {
				walkToSpot(kPyramidSpot);
				if (!count)
					say(2, 0);
				lookAtPyramid();
				say(2, 1);
			} else {
				say(2, 2);
			}
			count = count < 255 ? count + 1 : 2;
		} else {
			byte &count = flags[kUsedPyramid309];
			say(3, count ? 2 : 0);
			pushPyramid();
			say(3, !count || count % 2 ? 1 : 3);
			count = count < 255 ? count + 1 : 2;
		}
		break;
	case kTopHat:
		say(4, 0);
		wait(160);
		say(4, 1);
		removeItem(kTopHat);
		animate(kPutTopHatChunk, 1, 11);
		flags[kUsedTopHatWithPyramid309] = 1;
		updateAltarRoom();
		playEffect(30, 0.52f);
		animate(kPutTopHatChunk, 12, 18);
		break;
	case kMagicWand:
		say(5, flags[kUsedPyramid309] ? 1 : 0);
		break;
	case kCoin:
		say(6, 0);
		break;
	case kStaff:
		if (!flags[kUsedPyramid309])
			say(5, 0);
		else
			say(7, 0);
		break;
	case kTempleBat:
		if (!flags[kUsedPyramid309]) {
			say(5, 0);
		} else if (!flags[kUsedBatWithPyramid309]) {
			say(8, 0);
			_held = 0;
			animate(kHitPyramidChunk, 1, 6);
			playEffect(34, 0.53f);
			animate(kHitPyramidChunk, 7, 17);
			playEffect(35, 0.5f);
			animate(kHitPyramidChunk, 18, 20);
			playEffect(36, 0.5f);
			animate(kHitPyramidChunk, 21, 39);
			playStep(0.5f);
			animate(kHitPyramidChunk, 40, 51);
			playEffect(37, 0.51f);
			animate(kHitPyramidChunk, 52, 75);
			playStep(0.49f);
			animate(kHitPyramidChunk, 76, 81);
			say(8, 1);
			flags[kUsedBatWithPyramid309] = 1;
			updateAltarRoom();
		} else {
			say(8, 1 + _random.getRandomNumber(3));
		}
		break;
	case kRemoteControl:
		say(9, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::spinningTopHatAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(10, flags[kUsedMagicWandWithSpinningTopHat309]);
		} else if (!flags[kUsedMagicWandWithSpinningTopHat309]) {
			say(11, 0);
		} else {
			walkToSpot(kTopHatSpot);
			animate(kPutTopHatChunk, 17, 12);
			flags[kUsedSpinningTopHat309] = 1;
			updateAltarRoom();
			animate(kPutTopHatChunk, 11, 0);
			take(kTopHat, 11, 1);
		}
		break;
	case kMagicWand:
		if (!flags[kUsedMagicWandWithSpinningTopHat309]) {
			say(12, 0);
			_held = 0;
			animate(kUseMagicWandChunk, 1, 24);
			playEffect(31, 0.53f);
			animate(kUseMagicWandChunk, 25, 25);
			playEffect(32, 0.53f);
			animate(kUseMagicWandChunk, 26, 45);
			say(12, 1);
			flags[kUsedMagicWandWithSpinningTopHat309] = 1;
			updateAltarRoom();
		} else {
			say(12, 2);
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::lookAtPyramid() {
	_sceneValues[kLeansOver] = 1;
	animate(kLookPyramidChunk, 1, 3);
	playStep(0.51f);
	animate(kLookPyramidChunk, 4, 26);
	playStep(0.48f);
	animate(kLookPyramidChunk, 27, 29);
	_sceneValues[kLeansOver] = 0;
}

void NextBigThingEngine::pushPyramid() {
	// Dan waits for one of the sides, and keeps it there for a while.
	while (running() && spinFrame() % 12 / 2 != 3) {
		poll(false);
		tick();
	}
	_sceneValues[kLeansOver] = 1;
	animate(kPushPyramidChunk, 1, 2);
	playStep(0.54f);
	animate(kPushPyramidChunk, 3, 4);
	_sceneValues[kHeldFrame] = spinFrame();
	animate(kPushPyramidChunk, 5, 21);
	playEffect(33, 0.54f);
	animate(kPushPyramidChunk, 22, 27);
	_sceneValues[kSpinStart] = 96 + _sceneValues[kHeldFrame] - _time / 40 % 96;
	_sceneValues[kHeldFrame] = 0;
	animate(kPushPyramidChunk, 28, 28);
	playStep(0.55f);
	animate(kPushPyramidChunk, 29, 32);
	playStep(0.49f);
	animate(kPushPyramidChunk, 33, 35);
	_sceneValues[kLeansOver] = 0;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
