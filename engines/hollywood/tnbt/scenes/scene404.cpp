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

enum { kLizChunk = 4, kDoorChunk, kDoorLightChunk, kRefrigeratorLightsChunk, kIndicatorsChunk };
enum {
	kExitSpot = 1, kSkierSpot, kLobsterSpot, kKingCrabSpot, kCaviarSpot, kBlueBagSpot, kCrabetchupSpot, kSeaWaterSpot,
	kCubanCrabsSpot, kSurimiSpot, kFoodSpot
};
enum { kWantedPose, kPoseTime };
// Liz stays at the door, and only looks.
enum { kLizActor };
enum { kLizIsAway, kLizComesIn, kLizLeaves, kLooksAtFloor, kLooksAtCrabs, kLooksAtSkier, kLooksAtRefrigerator };

void NextBigThingEngine::enterColdRoom() {
	static const AnimationState lizStates[] = {
		{0, 0, 0}, {0, 24, 3}, {134, 157, 0},
		// The four things that she looks at.
		{24, 24, 3}, {46, 46, 4}, {69, 69, 5}, {90, 90, 6},
		// From each one she turns to the other ones, or to the door.
		{43, 45, 4}, {126, 128, 5}, {130, 131, 6}, {114, 115, 2},
		{45, 43, 3}, {65, 68, 5}, {159, 161, 6}, {117, 119, 2},
		{128, 126, 3}, {68, 65, 4}, {88, 90, 6}, {122, 123, 2},
		{131, 130, 3}, {161, 159, 4}, {90, 88, 5}, {109, 111, 2}
	};
	_actors[kLizActor].setStates(lizStates);
	_actors[kLizActor].set(kLooksAtFloor);
	_sceneValues[kWantedPose] = kLooksAtFloor;
	_room.hotspots[kFoodSpot].name = 40;
	// Liz still thinks of the photograph that she has seen in the lounge.
	if (_state.flags[kSeenPhotograph406])
		_room.hotspots[kExitSpot].nameVariant = 1;
	nameSkier();
	updateColdRoom();
}

void NextBigThingEngine::updateColdRoom() {
	// Until Liz has looked at all the food it is a single thing.
	const byte *flags = _state.flags;
	for (byte spot = kLobsterSpot; spot <= kSurimiSpot; ++spot)
		_map.change(RoomMap::kHotspot, spot, flags[kSeenShelves404] ? spot : (uint)kFoodSpot);
	_room.hotspots[kLobsterSpot].nameVariant = flags[kSeenLobster404] > 0;
	_room.hotspots[kBlueBagSpot].nameVariant = flags[kSeenBlueBag404];
}

void NextBigThingEngine::nameSkier() {
	const byte seen = _state.flags[kSeenSkier404];
	_room.hotspots[kSkierSpot].nameVariant = seen == 3 ? 2 : seen ? _random.getRandomBit() : 0;
}

void NextBigThingEngine::openColdRoom() {
	byte &visited = _state.flags[kVisitedRoom404];
	if (visited)
		playEffect(48, 0.3f);
	_actors[kLizActor].set(kLizComesIn);
	waitForActor(kLizActor, kLooksAtFloor);
	if (!visited)
		say(0, 0);
	visited = 1;
}

void NextBigThingEngine::drawColdRoom() {
	const Actor &liz = _actors[kLizActor];
	// The door moves with her hands: it opens until frame 13, and closes from frame 149.
	const uint door = liz.state() == kLizLeaves && liz.frame() > 148 ? liz.frame() : MIN<uint>(liz.frame(), 13);
	drawAnimation(kDoorChunk, door);
	drawAnimation(kDoorLightChunk, door);
	drawAnimation(kRefrigeratorLightsChunk, _time / kFrameTime % 49);
	drawAnimation(kIndicatorsChunk, _time / kFrameTime % 49);
	drawAnimation(kLizChunk, liz.frame() + (isLookingInside() ? face(isPlayerTalking()) : 0));
}

bool NextBigThingEngine::isLookingInside() const {
	const byte state = _actors[kLizActor].state();
	return state >= kLooksAtFloor && state <= kLooksAtRefrigerator;
}

void NextBigThingEngine::lookInside(byte pose) {
	_sceneValues[kWantedPose] = pose;
	waitForActor(kLizActor, pose);
}

void NextBigThingEngine::advanceColdRoom() {
	// From what she looks at to the door, and to the other things.
	static const byte turns[][5] = {{10, 0, 7, 8, 9}, {14, 11, 0, 12, 13}, {18, 15, 16, 0, 17}, {22, 19, 20, 21, 0}};
	Actor &liz = _actors[kLizActor];
	const byte state = liz.state();
	int &wanted = _sceneValues[kWantedPose], &time = _sceneValues[kPoseTime];
	if (isLookingInside()) {
		// With nothing to do she looks at something else after six seconds, or some more.
		if (!_busy && ++time >= 75) {
			wanted = kLooksAtFloor + _random.getRandomNumber(3);
			time -= 12;
		}
		if (wanted != state) {
			liz.set(turns[state - kLooksAtFloor][wanted - kLizLeaves]);
			time = 0;
		}
	} else {
		liz.advance();
	}
	switch (liz.frame()) {
	case 12:
		playEffect(50, 0.3f);
		break;
	case 19:
		playEffect(51, 0.3f);
		break;
	case 137:
		playStep(0.29f, 0);
		break;
	case 145:
		playStep(0.23f, 0);
		break;
	case 154:
		playStep(0.2f, 0);
		break;
	case 156:
		playEffect(49, 0.3f);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::coldRoomAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kExitSpot:
		if (!_atOnce) {
			_sceneValues[kWantedPose] = kLizLeaves;
			waitForActor(kLizActor, kLizIsAway);
		}
		enter(kLounge, 1, _atOnce);
		break;
	case kSkierSpot:
		skierAction(verb, item);
		break;
	case kFoodSpot:
		lookInside(kLooksAtRefrigerator);
		say(40, 0);
		lookInside(kLooksAtFloor);
		say(40, 1);
		lookInside(kLooksAtCrabs);
		say(40, 2);
		lookInside(kLooksAtFloor);
		say(40, 3);
		_state.flags[kSeenShelves404] = 1;
		updateColdRoom();
		break;
	default:
		foodAction(spot, verb, item);
		break;
	}
}

void NextBigThingEngine::skierAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	lookInside(kLooksAtSkier);
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			byte &seen = flags[kSeenSkier404];
			say(2, seen);
			seen = (seen + 1) % 4;
			// The last line is about the name that he has only now and then.
			if (seen == 3 && _random.getRandomBit())
				seen = 0;
			nameSkier();
		} else if (!hasItem(kSkiPole)) {
			say(3, 0);
		} else if (flags[kUsedSkier404] < 2) {
			say(3, ++flags[kUsedSkier404]);
		} else {
			say(3, _random.getRandomNumber(99) < 25 ? 1 : 2);
		}
		break;
	case kGlove:
		say(4, 0);
		break;
	case kParachute:
		say(6, 0);
		break;
	case kSkiPole:
		say(7, 0);
		break;
	default:
		say(3, 1);
		break;
	}
}

void NextBigThingEngine::foodAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	lookInside(spot == kSurimiSpot ? kLooksAtFloor : spot == kCubanCrabsSpot ? kLooksAtCrabs : kLooksAtRefrigerator);
	if (item) {
		if (!flags[kUsedSkiPoleWithFood404] || _random.getRandomNumber(99) < 25) {
			flags[kUsedSkiPoleWithFood404] = 1;
			say(19, 19);
		} else {
			say(16, _random.getRandomNumber(2));
		}
		return;
	}
	if (verb == kUse) {
		if (spot == kSeaWaterSpot)
			say(17, 0);
		else if (spot == kBlueBagSpot)
			say(18, 0);
		else
			say(16, nextLine(kUsedFood404, 8));
		return;
	}
	switch (spot) {
	case kLobsterSpot: {
		byte &seen = flags[kSeenLobster404];
		say(8, !seen ? 0 : seen < 3 ? 1 + seen : 2 + _random.getRandomBit());
		seen = MIN(seen + 1, 3);
		updateColdRoom();
		break;
	}
	case kKingCrabSpot:
		say(9, nextLine(kSeenKingCrab404, 2));
		break;
	case kCaviarSpot:
		say(10, nextLine(kSeenCaviar404, 2));
		break;
	case kBlueBagSpot:
		// Each time she says something else about its color, and it has another name.
		say(11, flags[kSeenBlueBag404]);
		flags[kSeenBlueBag404] = (flags[kSeenBlueBag404] + 1) % 10;
		updateColdRoom();
		break;
	case kCrabetchupSpot:
		say(12, nextLine(kSeenCrabetchup404, 2));
		break;
	case kSeaWaterSpot:
		say(13, nextLine(kSeenSeaWater404, 2));
		break;
	case kCubanCrabsSpot:
		say(14, nextLine(kSeenCubanCrabs404, 2));
		break;
	case kSurimiSpot:
		say(15, nextLine(kSeenSurimi404, 3));
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
