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

enum { kHeadChunk = 7, kTakeHeadChunk, kFillBagChunk, kLizChunk, kZelssiusChunk, kShadeChunk };
enum { kHeadSpot = 2, kBarrelSpot, kBridgeSpot, kExitSpot };
// They have the same numbers as in the laboratory.
enum { kZelssius = 2, kSleepingLiz };

void NextBigThingEngine::enterCaveBridge() {
	static const byte closed[] = {1, 2, 3, 4};
	for (byte zone : closed)
		_map.change(RoomMap::kZone, zone, 0);
	setUpSleepers();
	updateCaveBridge();
	_state.flags[kVisitedRoom603] = 1;
}

void NextBigThingEngine::updateCaveBridge() {
	if (_state.flags[kFilledTeaBag603])
		_room.hotspots[kBarrelSpot].itemApproaches[kTeaBag] = RoomInfo::kTurn;
	if (_state.flags[kTookRobotHead603])
		_map.change(RoomMap::kHotspot, kHeadSpot, 0);
}

void NextBigThingEngine::drawCaveBridge() {
	// In the last part Liz is not on the chair any more.
	if (_state.flags[kChapter6Phase600] < 3)
		drawAnimation(kLizChunk, _actors[kSleepingLiz].frame());
	drawAnimation(kZelssiusChunk, _actors[kZelssius].frame());
	drawAnimation(kShadeChunk, 0);
	if (!_state.flags[kTookRobotHead603])
		drawAnimation(kHeadChunk, 0);
	drawActor(false);
}

void NextBigThingEngine::advanceCaveBridge() {
	advanceSleepingLiz();
	advanceZelssius();
}

void NextBigThingEngine::caveBridgeAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kHeadSpot:
		if (verb == kLook) {
			say(2, 0);
		} else {
			animate(kTakeHeadChunk, 1, 5);
			playStep(0.25f);
			animate(kTakeHeadChunk, 6, 13);
			_state.flags[kTookRobotHead603] = 1;
			updateCaveBridge();
			take(kRobotHead, 3, 0);
		}
		break;
	case kBarrelSpot:
		barrelAction(verb, item);
		break;
	case kBridgeSpot:
		if (verb == kLook)
			say(9, nextLine(kSeenBridge603, 2));
		else
			say(10, nextLine(kWentToBridge603, 2));
		break;
	case kExitSpot:
		if (verb == kLook)
			say(11, nextLine(kSeenExit603, 2));
		else
			say(12, nextLine(kWentToExit603, 2));
		break;
	default:
		break;
	}
}

void NextBigThingEngine::barrelAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	if (!flags[kSeenBarrel603] && ((item == kTeaBag && !flags[kFilledTeaBag603]) || item == kPipe))
		lookAtBarrel();
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			lookAtBarrel();
		else
			say(5, flags[kFilledTeaBag603] ? 2 : nextLine(kUsedBarrel603, 2));
		break;
	case kTeaBag:
		if (flags[kFilledTeaBag603]) {
			say(6, 4);
			break;
		}
		say(6, flags[kUsedPipeWithBarrel603] ? 3 : 0);
		wait(160);
		say(6, 1);
		animate(kFillBagChunk, 1, 9);
		playStep(0.5f, 3);
		animate(kFillBagChunk, 10, 13);
		playStep(0.5f, 3, true);
		animate(kFillBagChunk, 14, 34);
		playEffect(48, 0.5f, 0.8f);
		animate(kFillBagChunk, 35, 47);
		playEffect(49, 0.5f, 0.8f);
		animate(kFillBagChunk, 48, 53);
		_held = 0;
		flags[kFilledTeaBag603] = 1;
		updateCaveBridge();
		showItem(kTeaBag, 6, 2, 3, -1, _room.id);
		break;
	case kPipe:
		say(6, 0);
		wait(160);
		flags[kUsedPipeWithBarrel603] = 1;
		say(7, 0);
		break;
	default:
		say(8, flags[kSeenBarrel603] ? 1 + nextLine(kUsedThingsWithBarrel603, 2) : 0);
		break;
	}
}

void NextBigThingEngine::lookAtBarrel() {
	// Dan has to be near to smell what is in it.
	byte &seen = _state.flags[kSeenBarrel603];
	if (!seen || _random.getRandomBit()) {
		walkToSpot(kBarrelSpot);
		say(4, 0);
		seen = 1;
	} else {
		turnPlayer(facingSpot(kBarrelSpot));
		say(4, 1);
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
