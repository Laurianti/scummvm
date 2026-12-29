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

void NextBigThingEngine::startChapter1(uint boot) {
	_state.items = {kTapeRecorder, kPressPass};
	if (boot) {
		enter(boot, Common::Point(1267, 957), 7);
		return;
	}
	if (!loadChapter(1)) {
		fail("Cannot load the first chapter");
		return;
	}
	_busy = true;
	// The narrator has a second thought about how to start.
	playMovie("VA01", true);
	for (uint i = 15; i <= 17; ++i)
		speak(TextStore::textId(104, 50, i));
	_closeup.free();
	playMovie("VA02");
	if (!_music.isPlaying())
		playMusic(5);
	enter(kParkingLot, Common::Point(1267, 957), 7);
	showGoal(1, TextStore::textId(104, 0, 0));
	_busy = false;
}

void NextBigThingEngine::chapter1Goals(byte *goals) const {
	// Each goal is unknown, to do or done. The player has to find the way to the office, and to get rid of its owner.
	goals[0] = 1;
	goals[1] = _state.flags[kChapter1Phase] ? 2 : _state.flags[kVisitedHall] ? 1 : 0;
}

const NextBigThingEngine::ItemInfo &NextBigThingEngine::itemInfo(byte item) const {
	static const ItemInfo chapter1[] = {
		{0, 1, 49}, {1, 50, 98}, {2, 99, 147}, {3, 148, 196}, {4, 197, 245}, {5, 246, 294}, {6, 295, 343},
		{7, 344, 392}, {8, 393, 441}, {9, 442, 538}, {10, 636, 684}, {11, 685, 733}, {12, 734, 782}, {13, 783, 831}
	};
	assert(item && item <= ARRAYSIZE(chapter1));
	return chapter1[item - 1];
}

void NextBigThingEngine::examineChapter1(byte item) {
	byte *flags = _state.flags;
	const uint roll = _random.getRandomNumber(99);
	switch (item) {
	case kTapeRecorder:
		if (!flags[kExaminedRecorder] || roll < 25)
			showItem(item, 1, 0, 1);
		else
			showItem(item, 1, roll < 50 ? 0 : roll < 75 ? 2 : 3);
		flags[kExaminedRecorder] = 1;
		break;
	case kPressPass:
		showItem(item, 2, nextLine(kExaminedPass, 2));
		break;
	case kGlasses:
		showItem(item, 3, nextLine(kExaminedGlasses, 2));
		break;
	case kCan:
		showItem(item, 8, flags[kFilledCan] ? 1 : 0);
		break;
	case kHipFlask:
		showItem(item, 9, flags[kFilledCan] && flags[kExaminedFlask] && roll >= 50 ? 1 : 0);
		flags[kExaminedFlask] = flags[kFilledCan];
		break;
	case kPencil:
		showItem(item, 11, hasItem(kNotebook) ? 1 : 0);
		break;
	case kCaviar:
		showItem(item, 13, nextLine(kExaminedCaviar, 2));
		break;
	default:
		showItem(item, item, 0);
		break;
	}
}

void NextBigThingEngine::combineChapter1(byte item) {
	byte *flags = _state.flags;
	switch (_held) {
	case kTapeRecorder:
		if (!flags[kUsedRecorder] || _random.getRandomNumber(99) < 75)
			inventoryLine(22, 0);
		else
			inventoryLine(50, _random.getRandomBit());
		flags[kUsedRecorder] = 1;
		break;
	case kGlasses:
		inventoryLine(23, nextLine(kUsedGlasses, 2));
		break;
	case kPigment:
		inventoryLine(24, _random.getRandomBit());
		break;
	case kCan:
	case kHipFlask:
		if (item != kCan && item != kHipFlask) {
			refuse();
		} else if (flags[kFilledCan]) {
			inventoryLine(19, 1);
		} else {
			speak(TextStore::textId(0, 2, 1));
			_held = 0;
			showItem(kCan, 19, 0);
			flags[kFilledCan] = 1;
		}
		break;
	case kCrank:
		inventoryLine(25, 0);
		break;
	case kCaviar:
		if (!flags[kUsedCaviar] || _random.getRandomBit())
			inventoryLine(26, 0);
		else
			speak(TextStore::textId(0, 3, 0));
		flags[kUsedCaviar] = 1;
		break;
	default:
		refuse();
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
