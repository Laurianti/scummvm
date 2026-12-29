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

enum { kPhonographChunk = 7, kCrankChunk, kArmchairChunk = 10 };
enum {
	kBeverleysSpot = 1, kDoorSpot, kPhonographSpot, kWindowSpot, kLastWindowSpot, kSculptureSpot, kPaintingSpot, kArmchairSpot,
	kSecondSculptureSpot = 11, kThirdSculptureSpot
};

void NextBigThingEngine::enterOffice() {
	_map.change(RoomMap::kZone, 7, 0);
	_map.change(RoomMap::kZone, 8, 0);
	_room.hotspots[kSecondSculptureSpot].name = _room.hotspots[kThirdSculptureSpot].name = kSculptureSpot;
	updateOffice();
}

void NextBigThingEngine::updateOffice() {
	const byte *flags = _state.flags;
	const byte sculptures[] = {kSculptureSpot, kSecondSculptureSpot, kThirdSculptureSpot};
	_actors[kPhonograph].setFrame(flags[kPlayedMusic] ? 19 : 0);
	if (flags[kPlayedMusic])
		_room.hotspots[kPhonographSpot].approaches[kUse] = RoomInfo::kWalk;
	if (flags[kTriedOfficeArmchair])
		_room.hotspots[kArmchairSpot].approaches[kUse] = RoomInfo::kWalk;
	// Sooner or later the player has had enough of them.
	for (byte sculpture : sculptures) {
		if (flags[kSeenSculpture] == 4)
			_map.change(RoomMap::kHotspot, sculpture, 0);
	}
}

bool NextBigThingEngine::playOfficeEntrance() {
	if (_state.flags[kVisitedOffice])
		return false;
	// Big Albert goes away through the window, with a note.
	_state.flags[kVisitedOffice] = 1;
	_quiet = true;
	playMovie("VA11");
	showGoal(1, TextStore::textId(_room.id, 0, 20));
	showGoal(5, TextStore::textId(_room.id, 0, 22));
	_quiet = false;
	playMusic(kOldRecord, 20, kMusicVolume);
	leaveWindow();
	return true;
}

void NextBigThingEngine::leaveWindow() {
	placePlayer(_room.hotspots[kWindowSpot].walkPoint, 1, 3);
	walkTo(702, 964, 1);
}

void NextBigThingEngine::drawOffice() {
	// The crank moves together with the player, and stays where it is when the player leaves it for a moment.
	if (_companion == kPhonographChunk)
		_actors[kPhonograph].setFrame(_frame);
	else
		drawAnimation(kPhonographChunk, _actors[kPhonograph].frame());
	drawActor(false);
}

void NextBigThingEngine::officeAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kDoorSpot:
		// The original looks for these two lines in the wrong room, and says nothing.
		if (item)
			inventoryLine(item == kPressPass ? 52 : 53, 0);
		else if (verb == kLook)
			say(2, nextLine(kSeenOfficeDoor, 2));
		else
			say(3, nextLine(kTriedOfficeDoor, 2));
		break;
	case kPhonographSpot:
		phonographAction(verb, item);
		break;
	case kWindowSpot:
		if (verb == kLook) {
			setNoise(kNightNoise, 0, kNoiseVolume, 0.5f);
			playMovie("VA12");
			updateSounds();
			leaveWindow();
			say(14, nextLine(kSeenOfficeWindow, 3));
		} else {
			say(15, 0);
			if (!flags[kTriedOfficeWindow] || _random.getRandomNumber(99) < 25) {
				flags[kTriedOfficeWindow] = 1;
				wait(160);
				say(15, 1);
			}
		}
		break;
	case kLastWindowSpot:
		if (item)
			say(item == kCrank ? 19 : 20, 0);
		else if (verb == kLook)
			say(17, nextLine(kSeenLastWindow, 2));
		else
			say(18, nextLine(kTriedLastWindow, 2));
		break;
	case kSculptureSpot:
	case kSecondSculptureSpot:
	case kThirdSculptureSpot:
		if (item) {
			say(item == kJacket ? 23 : item == kHipFlask ? 24 : 25, 0);
		} else if (verb == kUse) {
			say(22, nextLine(kTriedSculpture, 3));
		} else if (flags[kSeenSculpture] < 4) {
			say(21, flags[kSeenSculpture]++);
		} else {
			say(21, 5);
			say(21, 6);
			updateOffice();
		}
		break;
	case kPaintingSpot:
		paintingAction(verb);
		break;
	case kArmchairSpot:
		if (verb == kUse) {
			sitInOffice();
		} else {
			say(28, !flags[kTriedOfficeArmchair] ? 0 : !flags[kSeenOfficeArmchair] ? 1 : _random.getRandomBit());
			flags[kSeenOfficeArmchair] = flags[kTriedOfficeArmchair];
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::phonographAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenPhonograph];
	switch (item) {
	case kNoItem:
		if (verb == kLook && !flags[kPlayedMusic]) {
			say(9, 0);
			if (!seen) {
				seen = 1;
				wait(160);
				say(9, 1);
			}
		} else if (verb == kLook) {
			seen = MAX<byte>(seen, 1);
			say(9, seen < 3 ? ++seen : 2 + _random.getRandomBit());
		} else if (!flags[kPlayedMusic]) {
			say(10, nextLine(kTriedPhonograph, 2));
		} else {
			animate(kCrankChunk, 20, 20);
			animate(kCrankChunk, 21, 24, kPhonographChunk);
			animate(kCrankChunk, 12, 12);
			playEffect(92, 0.73f);
			animate(kCrankChunk, 26, 26);
			animate(kCrankChunk, 27, 32, kPhonographChunk);
			playEffect(93, 0.2f, 0.1f);
			animate(kCrankChunk, 13, 13);
			animate(kCrankChunk, 14, 18, kPhonographChunk);
			turnWall();
		}
		break;
	case kCrank:
		animate(kCrankChunk, 1, 12, kPhonographChunk);
		playEffect(92, 0.73f);
		animate(kCrankChunk, 26, 32, kPhonographChunk);
		playEffect(93, 0.2f, 0.1f);
		animate(kCrankChunk, 13, 18, kPhonographChunk);
		removeItem(kCrank);
		flags[kPlayedMusic] = 1;
		turnWall();
		say(11, 0);
		break;
	case kTapeRecorder:
		say(12, 0);
		break;
	default:
		if (flags[kPlayedMusic])
			refuse();
		else
			say(13, 0);
		break;
	}
}

void NextBigThingEngine::turnWall() {
	// The wall turns with what is in front of it, on both sides, and another record starts.
	byte &changed = _state.flags[kChangedRecord];
	_musics[changed ? kNewRecord : kOldRecord].fadeOut(kMusicFade);
	changed = !changed;
	_room.turnWall(changed);
	if (!loadBackground())
		fail("Cannot load a scene");
	updateOffice();
	playEffect(93, 0.1f);
	playMusic(changed ? kNewRecord : kOldRecord, changed ? 21 : 20, 0.7f, 0.5f, kMusicFade, kAnywhere);
	wait(2500);
}

void NextBigThingEngine::paintingAction(Verb verb) {
	byte &seen = _state.flags[kSeenPainting];
	const uint roll = _random.getRandomNumber(99);
	if (verb == kUse) {
		// The original looks for the last two lines in the wrong room, and says nothing.
		if (roll < 50)
			say(27, 0);
		else
			inventoryLine(54, roll < 75 ? 0 : 2);
	} else if (!seen) {
		seen = 1;
		say(26, 0);
		wait(160);
		say(26, 1);
	} else {
		say(26, seen == 1 ? 2 : 1 + _random.getRandomBit());
		seen = 2;
	}
}

void NextBigThingEngine::sitInOffice() {
	const RoomInfo::Hotspot &armchair = _room.hotspots[kArmchairSpot];
	const bool first = !_state.flags[kTriedOfficeArmchair];
	if (first) {
		_state.flags[kTriedOfficeArmchair] = 1;
		updateOffice();
		say(29, 0);
		walkInView(armchair.walkPoint, armchair.facing);
	}
	animate(kArmchairChunk, 1, 9);
	playEffect(90, 0.52f, 0.4f);
	animate(kArmchairChunk, 10, 20);
	hold(kArmchairChunk, 20, -1, true);
	say(29, first ? 1 : 1 + _random.getRandomNumber(2));
	animate(kArmchairChunk, 40, 41);
	playEffect(91, 0.52f, 0.1f);
	playStep(0.52f);
	animate(kArmchairChunk, 42, 44);
	playStep(0.52f);
	animate(kArmchairChunk, 45, 49);
	playStep(0.52f);
	animate(kArmchairChunk, 50, 50);
	placePlayer(armchair.walkPoint, 3);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
