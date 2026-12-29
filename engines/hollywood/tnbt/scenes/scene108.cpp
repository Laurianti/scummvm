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

enum { kNoCaviarChunk = 12, kMugChunk, kTorchChunk, kTakePencilChunk, kTakeCaviarChunk };
enum { kHallwaySpot = 1, kOfficeSpot, kMugSpot, kBookshelvesSpot, kBedSpot, kArmorSpot, kRadioSpot };

void NextBigThingEngine::enterBeverleysOffice() {
	_map.change(RoomMap::kZone, 5, 0);
	_map.change(RoomMap::kZone, 6, 0);
	updateBeverleysOffice();
}

void NextBigThingEngine::updateBeverleysOffice() {
	if (_state.flags[kTakenPencil] && !_state.flags[kChangedRecord])
		_room.hotspots[kMugSpot].approaches[kUse] = RoomInfo::kTurn;
}

bool NextBigThingEngine::playBeverleysOfficeEntrance(uint way, bool atOnce) {
	byte &visited = _state.flags[kVisitedBeverleysOffice];
	if (way == 2)
		visited = MAX<byte>(visited, 1);
	if (way != 2 || visited == 2 || !_state.flags[kChangedRecord])
		return false;
	// The player finds out what the phonograph does.
	comeIn(way, atOnce);
	leanPlayer(true);
	say(0, 0);
	leanPlayer(false);
	say(0, 1);
	leanPlayer(true);
	say(0, 2);
	restPlayer();
	say(0, 3);
	visited = 2;
	return true;
}

void NextBigThingEngine::drawBeverleysOffice() {
	const byte *flags = _state.flags;
	if (flags[kChangedRecord] && flags[kTakenCaviar])
		drawAnimation(kNoCaviarChunk, 0);
	drawAnimation(kTorchChunk, _time / kFrameTime % 37);
	drawActor(false);
	if (!flags[kChangedRecord])
		drawAnimation(kMugChunk, flags[kTakenPencil] ? 1 : 0);
}

void NextBigThingEngine::beverleysOfficeAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kMugSpot:
		if (item) {
			say(3, 1);
		} else if (verb == kLook) {
			say(3, nextLine(kSeenMug, 2));
		} else if (!flags[kTakenPencil]) {
			animate(kTakePencilChunk, 1, 6);
			take(kPencil, 4, 0);
			flags[kTakenPencil] = 1;
			updateBeverleysOffice();
		} else {
			say(4, flags[kTakenPencil] < 3 ? flags[kTakenPencil]++ : 1 + _random.getRandomBit());
		}
		break;
	case kBookshelvesSpot:
		if (item == kCaviar) {
			speak(TextStore::textId(0, 3, 0));
		} else if (item) {
			say(10, 0);
		} else if (verb == kLook) {
			say(7, nextLine(kSeenBeverleysShelves, 2));
		} else if (!flags[kTakenCaviar]) {
			animate(kTakeCaviarChunk, 1, 6);
			take(kCaviar, 8, 0);
			flags[kTakenCaviar] = 1;
		} else {
			say(8, 1);
		}
		break;
	case kBedSpot:
		if (item)
			say(13, 0);
		else if (verb == kLook)
			say(12, nextLine(kSeenBed, 4));
		else
			say(6, nextLine(kTriedBed, 2));
		break;
	case kArmorSpot:
		armorAction(verb, item);
		break;
	case kRadioSpot:
		if (item)
			say(item == kTapeRecorder ? 23 : 24, 0);
		else if (verb == kLook)
			say(21, nextLine(kSeenRadio, 2));
		else
			say(22, nextLine(kTriedRadio, 2));
		break;
	default:
		break;
	}
}

void NextBigThingEngine::armorAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kUse) {
			say(15, nextLine(kTriedArmor, 3));
		} else if (!flags[kChangedRecord]) {
			say(14, nextLine(kSeenArmor, 2));
		} else if (!flags[kSeenArmorAndBed] || _random.getRandomBit()) {
			flags[kSeenArmorAndBed] = 1;
			say(14, 2);
		} else {
			say(14, _random.getRandomBit());
		}
		break;
	case kTapeRecorder:
		inventoryLine(50, _random.getRandomBit());
		break;
	case kJacket:
		say(17, 0);
		break;
	case kCan:
		say(19, 0);
		break;
	case kCrank:
		say(20, 0);
		break;
	default:
		say(18, 0);
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
