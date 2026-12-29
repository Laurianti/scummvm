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
	kWreckChunk = 4, kGrassChunk, kTakeBatChunk, kEmptyTrunkChunk, kEmptyGrassChunk, kTakeCorkscrewChunk, kSitChunk, kBatChunk,
	kRegretChunk
};
enum { kFalconSpiritSpot = 2, kCorkscrewSpot, kBatSpot };

void NextBigThingEngine::enterParkingLotByDay() {
	_map.change(RoomMap::kZone, 3, 0);
	_map.change(RoomMap::kZone, 4, 0);
	updateParkingLotByDay();
}

void NextBigThingEngine::updateParkingLotByDay() {
	const byte *flags = _state.flags;
	RoomInfo::Hotspot &car = _room.hotspots[kFalconSpiritSpot];
	const bool wrecked = flags[kUsedBatWithFalconSpirit201_2];
	if (wrecked && _room.background != kWreckChunk) {
		_room.background = kWreckChunk;
		if (!loadBackground())
			fail("Cannot load a scene");
	}
	_map.change(RoomMap::kHotspot, 5, wrecked ? 0 : 2);
	_map.change(RoomMap::kHotspot, 6, wrecked ? 2 : 0);
	if (wrecked) {
		// It gets another name every time that Dan does something to it.
		const bool photographed = flags[kUsedCameraWithFalconSpirit201], finished = photographed && flags[kChapter2Phase] == 2;
		car.nameVariant = finished ? 3 : photographed ? 2 : 1;
		car.arrow = photographed;
		if (finished)
			car.approaches[kUse] = RoomInfo::kStay;
	}
	if (wrecked || flags[kTookBat201])
		_map.change(RoomMap::kHotspot, 4, 0);
	if (flags[kTookSoulExtractor201])
		_map.change(RoomMap::kHotspot, 3, 0);
}

void NextBigThingEngine::drawParkingLotByDay() {
	const byte *flags = _state.flags;
	if (flags[kTookBat201] && !flags[kUsedBatWithFalconSpirit201_2])
		drawAnimation(kEmptyTrunkChunk, 0);
	if (flags[kTookSoulExtractor201])
		drawAnimation(kEmptyGrassChunk, 0);
	drawActor(false);
	drawAnimation(kGrassChunk, flags[kTookSoulExtractor201] ? 1 : 0);
}

void NextBigThingEngine::parkingLotByDayAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kFalconSpiritSpot:
		falconSpiritAction(verb, item);
		break;
	case kCorkscrewSpot:
		if (verb == kLook) {
			// This line has a room of its own.
			speak(TextStore::textId(2, 12, 1));
		} else {
			animate(kTakeCorkscrewChunk, 1, 3);
			playStep(0.79f, -1, true);
			animate(kTakeCorkscrewChunk, 4, 6);
			flags[kTookSoulExtractor201] = 1;
			take(kSoulExtractor, 9, 0);
			updateParkingLotByDay();
			say(9, 1);
		}
		break;
	case kBatSpot:
		if (verb == kLook) {
			inventoryLine(4, 0);
		} else {
			animate(kTakeBatChunk, 1, 6);
			flags[kTookBat201] = 1;
			take(kBat, 4, 1, 200, TextStore::textId(_room.id, 11, 0));
			updateParkingLotByDay();
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::falconSpiritAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kUsedBatWithFalconSpirit201_2]) {
				if (!flags[kSeenFalconSpirit201]) {
					say(2, 0);
					wait(160);
					flags[kSeenFalconSpirit201] = 1;
					say(2, 1);
				} else if (!flags[kVisitedRoom204]) {
					say(2, _random.getRandomBit() << 1);
				} else {
					say(2, 3);
				}
			} else if (!flags[kUsedCameraWithFalconSpirit201]) {
				say(2, 4);
			} else if (flags[kChapter2Phase] < 2) {
				say(2, 5 + _random.getRandomBit());
			} else {
				say(2, 7);
			}
		} else if (!flags[kUsedBatWithFalconSpirit201_2]) {
			if (!flags[kSeenFalconSpirit201])
				say(3, 0);
			walkToSpot(kFalconSpiritSpot);
			sitInCar();
			flags[kSeenFalconSpirit201] = 1;
		} else if (!flags[kUsedCameraWithFalconSpirit201]) {
			say(3, 4);
		} else if (flags[kChapter2Phase] < 2) {
			say(3, 5);
		} else {
			refuse();
		}
		break;
	case kBat:
		if (!flags[kVisitedRoom204]) {
			say(4, _random.getRandomBit());
		} else if (!flags[kUsedBatWithFalconSpirit201_2]) {
			say(4, 2);
			wait(160);
			say(4, 3);
			wait(160);
			say(4, 4);
			wait(2000);
			say(4, 5);
			walkToSpot(kFalconSpiritSpot);
			say(4, 6);
			wreckCar();
		} else if (!flags[kUsedCameraWithFalconSpirit201]) {
			say(4, 11);
		} else if (flags[kChapter2Phase] < 2) {
			say(4, 12);
		} else {
			say(4, 11);
		}
		break;
	case kClaw:
	case kSoulExtractor:
		if (!flags[kVisitedRoom204])
			say(5, 0);
		else if (!flags[kUsedBatWithFalconSpirit201_2])
			say(5, 1);
		else
			say(4, 11);
		break;
	case kCamera:
		if (!flags[kVisitedRoom204]) {
			say(6, 0);
		} else if (!flags[kUsedBatWithFalconSpirit201_2]) {
			say(6, 1);
		} else if (!flags[kUsedCameraWithFalconSpirit201]) {
			say(6, 2);
			turnPlayer(1);
			say(6, 3);
			_musics[kDayMusic].leave();
			playMovie("VB11");
			flags[kUsedCameraWithFalconSpirit201] = 1;
			enter(kFlysShip, 2, _atOnce);
		} else {
			say(6, 20);
		}
		break;
	default:
		say(7, 0);
		break;
	}
}

uint NextBigThingEngine::pickNew(byte &used, byte among) {
	// Chance picks one that has not come yet. When they are over it starts again.
	if (!(among & ~used))
		used = 0;
	uint number;
	do {
		number = _random.getRandomNumber(7);
	} while (!(among & ~used & (1 << number)));
	used |= 1 << number;
	return number;
}

void NextBigThingEngine::setUpCarDialogue() {
	static const byte places[] = {1, 2, 3, 11, 12};
	byte *flags = _state.flags;
	const byte phase = flags[kChapter2Phase];
	uint place = 12;
	if (phase && !flags[kUsedFalconSpirit201_5])
		flags[kUsedFalconSpirit201_5] = 1;
	else
		place = places[pickNew(flags[kUsedFalconSpirit201], 3 | (flags[kSeenStudios203] ? 4 : 0) | (flags[kSeenZeppelin203] ? 8 : 0) |
			(phase ? 16 : 0))];
	const uint other = pickNew(flags[kUsedFalconSpirit201_2], 31);
	// The last one of the nine is rare.
	byte &used = flags[kUsedFalconSpirit201_3], &rare = flags[kUsedFalconSpirit201_4];
	uint last = 8;
	if (!rare && (used == 255 || !_random.getRandomNumber(8))) {
		rare = 1;
	} else {
		if (used == 255)
			rare = 0;
		last = pickNew(used, 255);
	}
	_dialogue.clear();
	_dialogue.setOption(0, 0, true, 0, 92, place, 93, place, true, place == 12);
	_dialogue.setOption(0, 1, true, 0, 92, 20 + other, 93, 20 + other);
	_dialogue.setOption(0, 2, true, 0, 92, 30 + last, 93, 30 + last);
	_dialogue.setOption(0, 3, true, Dialogue::kEnd, 92, 40, 93, 40);
}

void NextBigThingEngine::sitInCar() {
	const byte phase = _state.flags[kChapter2Phase];
	animate(kSitChunk, 1, 6);
	playEffect(20, 0.54f);
	animate(kSitChunk, 7, 11);
	playEffect(21, 0.55f);
	animate(kSitChunk, 12, 17);
	hold(kSitChunk, 17, -1, true);
	say(3, 1);
	// Dan does not know where to go.
	setUpCarDialogue();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0)
			break;
		if (_dialogue.option(option).silent && phase) {
			wait(160);
			say(93, 12 + phase);
		}
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	animate(kSitChunk, 17, 13);
	playEffect(20, 0.55f);
	animate(kSitChunk, 12, 5);
	playStep(0.56f);
	animate(kSitChunk, 4, 1);
}

void NextBigThingEngine::wreckCar() {
	byte *flags = _state.flags;
	animate(kBatChunk, 1, 6);
	playEffect(22, 0.56f);
	animate(kBatChunk, 7, 17);
	playEffect(23, 0.57f);
	animate(kBatChunk, 18, 21);
	playEffect(24, 0.57f);
	animate(kBatChunk, 22, 47);
	playEffect(25, 0.57f);
	animate(kBatChunk, 48, 52);
	playEffect(26, 0.57f);
	animate(kBatChunk, 53, 55);
	playEffect(27, 0.57f);
	animate(kBatChunk, 56, 73);
	playMovie("VB10");
	flags[kUsedBatWithFalconSpirit201] = flags[kUsedBatWithFalconSpirit201_2] = 1;
	updateParkingLotByDay();
	hold(kRegretChunk, 0, -1, true);
	say(4, 10);
	animate(kRegretChunk, 19, 19);
	playMusic(kMovieMusic, 28, 1);
	animate(kRegretChunk, 20, 30);
	playStep(0.57f);
	animate(kRegretChunk, 31, 68);
	playStep(0.51f);
	animate(kRegretChunk, 69, 73);
	playStep(0.56f);
	animate(kRegretChunk, 74, 80);
	placePlayer(Common::Point(1169, 963), 7);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
