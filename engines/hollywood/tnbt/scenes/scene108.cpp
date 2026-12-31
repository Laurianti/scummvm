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

class Scene108 final : public NextBigThingScene {
public:
	void init(NextBigThingEngine &vm) const override;
	void enter(NextBigThingEngine &vm, uint way, bool atOnce) const override;
	void draw(NextBigThingEngine &vm) const override;
	void performAction(NextBigThingEngine &vm, byte spot, Verb verb, byte item) const override;

private:
	static void updateRoom(NextBigThingEngine &vm);
	static void armorAction(NextBigThingEngine &vm, Verb verb, byte item);
};

static const Scene108 kBeverleysOfficeScene;

const Room kScene108 = {kBeverleysOffice, kBeverleysOfficeScene};

void Scene108::init(NextBigThingEngine &vm) const {
	vm._map.change(RoomMap::kZone, 5, 0);
	vm._map.change(RoomMap::kZone, 6, 0);
	updateRoom(vm);
}

void Scene108::updateRoom(NextBigThingEngine &vm) {
	if (vm._state.flags[kTakenPencil] && !vm._state.flags[kChangedRecord])
		vm._room.hotspots[kMugSpot].approaches[kUse] = RoomInfo::kTurn;
}

void Scene108::enter(NextBigThingEngine &vm, uint way, bool atOnce) const {
	byte &visited = vm._state.flags[kVisitedBeverleysOffice];
	if (way == 2)
		visited = MAX<byte>(visited, 1);
	if (way != 2 || visited == 2 || !vm._state.flags[kChangedRecord]) {
		vm.comeIn(way, atOnce);
		return;
	}
	// The player finds out what the phonograph does.
	vm.comeIn(way, atOnce);
	vm.leanPlayer(true);
	vm.say(0, 0);
	vm.leanPlayer(false);
	vm.say(0, 1);
	vm.leanPlayer(true);
	vm.say(0, 2);
	vm.restPlayer();
	vm.say(0, 3);
	visited = 2;
}

void Scene108::draw(NextBigThingEngine &vm) const {
	const byte *flags = vm._state.flags;
	if (flags[kChangedRecord] && flags[kTakenCaviar])
		vm.drawAnimation(kNoCaviarChunk, 0);
	vm.drawAnimation(kTorchChunk, vm._time / NextBigThingEngine::kFrameTime % 37);
	vm.drawActor(false);
	if (!flags[kChangedRecord])
		vm.drawAnimation(kMugChunk, flags[kTakenPencil] ? 1 : 0);
}

void Scene108::performAction(NextBigThingEngine &vm, byte spot, Verb verb, byte item) const {
	byte *flags = vm._state.flags;
	switch (spot) {
	case kMugSpot:
		if (item) {
			vm.say(3, 1);
		} else if (verb == kLook) {
			vm.say(3, vm.nextLine(kSeenMug, 2));
		} else if (!flags[kTakenPencil]) {
			vm.animate(kTakePencilChunk, 1, 6);
			vm.take(kPencil, 4, 0);
			flags[kTakenPencil] = 1;
			updateRoom(vm);
		} else {
			vm.say(4, flags[kTakenPencil] < 3 ? flags[kTakenPencil]++ : 1 + vm._random.getRandomBit());
		}
		break;
	case kBookshelvesSpot:
		if (item == kCaviar) {
			vm.speak(TextStore::textId(0, 3, 0));
		} else if (item) {
			vm.say(10, 0);
		} else if (verb == kLook) {
			vm.say(7, vm.nextLine(kSeenBeverleysShelves, 2));
		} else if (!flags[kTakenCaviar]) {
			vm.animate(kTakeCaviarChunk, 1, 6);
			vm.take(kCaviar, 8, 0);
			flags[kTakenCaviar] = 1;
		} else {
			vm.say(8, 1);
		}
		break;
	case kBedSpot:
		if (item)
			vm.say(13, 0);
		else if (verb == kLook)
			vm.say(12, vm.nextLine(kSeenBed, 4));
		else
			vm.say(6, vm.nextLine(kTriedBed, 2));
		break;
	case kArmorSpot:
		armorAction(vm, verb, item);
		break;
	case kRadioSpot:
		if (item)
			vm.say(item == kTapeRecorder ? 23 : 24, 0);
		else if (verb == kLook)
			vm.say(21, vm.nextLine(kSeenRadio, 2));
		else
			vm.say(22, vm.nextLine(kTriedRadio, 2));
		break;
	default:
		break;
	}
}

void Scene108::armorAction(NextBigThingEngine &vm, Verb verb, byte item) {
	byte *flags = vm._state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kUse) {
			vm.say(15, vm.nextLine(kTriedArmor, 3));
		} else if (!flags[kChangedRecord]) {
			vm.say(14, vm.nextLine(kSeenArmor, 2));
		} else if (!flags[kSeenArmorAndBed] || vm._random.getRandomBit()) {
			flags[kSeenArmorAndBed] = 1;
			vm.say(14, 2);
		} else {
			vm.say(14, vm._random.getRandomBit());
		}
		break;
	case kTapeRecorder:
		vm.inventoryLine(50, vm._random.getRandomBit());
		break;
	case kJacket:
		vm.say(17, 0);
		break;
	case kCan:
		vm.say(19, 0);
		break;
	case kCrank:
		vm.say(20, 0);
		break;
	default:
		vm.say(18, 0);
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
