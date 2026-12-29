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

enum { kTakePigmentChunk = 5, kTakeVestChunk, kTakenThingsChunk };
enum { kVestibuleSpot = 1, kBookshelvesSpot, kVestSpot, kStaircaseSpot, kArmchairSpot, kOtherArmchairSpot };

void NextBigThingEngine::enterReadingRoom() {
	_map.change(RoomMap::kZone, 1, 0);
	updateReadingRoom();
}

void NextBigThingEngine::updateReadingRoom() {
	if (_state.flags[kTakenPigment])
		_room.hotspots[kBookshelvesSpot].approaches[kUse] = RoomInfo::kStay;
	// The vest was on the staircase.
	if (_state.flags[kTakenVest])
		_map.change(RoomMap::kHotspot, kVestSpot, kStaircaseSpot);
}

bool NextBigThingEngine::playReadingRoomEntrance(uint way, bool atOnce) {
	if (_state.flags[kVisitedReadingRoom])
		return false;
	// The player asks itself something, and answers.
	comeIn(way, atOnce);
	leanPlayer(true);
	say(0, 0);
	leanPlayer(false);
	say(0, 1);
	leanPlayer(true);
	say(0, 2);
	restPlayer();
	say(0, 3);
	_state.flags[kVisitedReadingRoom] = 1;
	return true;
}

void NextBigThingEngine::drawReadingRoom() {
	if (_state.flags[kTakenVest])
		drawAnimation(kTakenThingsChunk, 0);
	if (_state.flags[kTakenPigment])
		drawAnimation(kTakenThingsChunk, 1);
	drawActor(false);
}

void NextBigThingEngine::readingRoomAction(byte spot, Verb verb) {
	byte *flags = _state.flags;
	const bool first = !flags[spot == kVestSpot ? kSeenVest : kSeenBookshelves];
	const uint half = _random.getRandomBit();
	switch (spot) {
	case kBookshelvesSpot:
		if (verb == kUse && flags[kTakenPigment]) {
			say(3, flags[kTakenJacket] ? 1 + half : 1);
			break;
		}
		if (verb == kLook || first)
			say(2, first ? 0 : _random.getRandomNumber(2));
		flags[kSeenBookshelves] = 1;
		if (verb == kUse) {
			animate(kTakePigmentChunk, 1, 6);
			flags[kTakenPigment] = 1;
			updateReadingRoom();
			take(kPigment, 3, 0);
		}
		break;
	case kVestSpot:
		if (verb == kLook || first)
			say(6, 0);
		flags[kSeenVest] = 1;
		if (verb == kUse) {
			animate(kTakeVestChunk, 1, 6);
			flags[kTakenVest] = 1;
			updateReadingRoom();
			take(kVest, 4, 0, chapter() * 100);
		}
		break;
	case kStaircaseSpot:
		if (verb == kLook)
			say(8, half);
		else
			say(9, 0);
		break;
	case kArmchairSpot:
		say(verb == kLook ? 10 : 11, half);
		break;
	case kOtherArmchairSpot:
		say(verb == kLook ? 12 : 13, half);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
