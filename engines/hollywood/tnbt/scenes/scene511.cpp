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

// The red button is the last one that Liz has sewn on. The number of its floor is the other way round now: 73 is 37.
enum { kFilmSetButtonChunk = 3, kPianoRoomButtonChunk, kMachineHallButtonChunk, kRedButtonChunk, kNumberChunk };
enum { kRedButtonSpot = 1, kFilmSetSpot, kPianoRoomSpot, kMachineHallSpot };

enum { kRedFloor };

void NextBigThingEngine::enterOtherElevatorPanel() {
	uint floor = 0;
	while (floor < 2 && _state.flags[kHole501 + floor] != kThirdButton)
		++floor;
	_sceneValues[kRedFloor] = floor;
	// The names are in another order.
	_room.hotspots[kRedButtonSpot].name = floor + 1;
	_room.hotspots[kRedButtonSpot].nameVariant = floor;
	_room.hotspots[kFilmSetSpot].name = 4;
	_room.hotspots[kPianoRoomSpot].name = 2;
	_room.hotspots[kMachineHallSpot].name = 3;
}

bool NextBigThingEngine::playOtherElevatorPanelEntrance() {
	if (!_state.flags[kVisitedRoom511]) {
		say(0, 0);
		_state.flags[kVisitedRoom511] = 1;
	}
	return true;
}

void NextBigThingEngine::drawOtherElevatorPanel() {
	drawAnimation(kNumberChunk + _sceneValues[kRedFloor], 0);
	if (_animation >= 0)
		drawAnimation(_animation, _frame);
}

void NextBigThingEngine::otherElevatorPanelAction(byte spot) {
	switch (spot) {
	case kRedButtonSpot:
		pressElevatorButton(kRedButtonChunk);
		enter(kOtherJungle, 1);
		break;
	case kFilmSetSpot:
		pressElevatorButton(kFilmSetButtonChunk);
		enter(kOtherFilmSet, 1);
		break;
	case kPianoRoomSpot:
		pressElevatorButton(kPianoRoomButtonChunk);
		enter(kPianoRoom, 1);
		break;
	case kMachineHallSpot:
		pressElevatorButton(kMachineHallButtonChunk);
		enter(kMachineHall, 1);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
