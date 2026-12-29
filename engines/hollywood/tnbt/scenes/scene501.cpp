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

// There are three buttons, and three holes for the ones that Liz has with her. Each hole has its own pictures for the button
// that she sews on, in three colors, and for the number of the floor.
enum { kFilmSetButtonChunk = 3, kStudioButtonChunk, kBathroomButtonChunk, kSewnButtonChunk, kNumberChunk = 9 };
enum { kFilmSetSpot = 1, kStudioSpot, kBathroomSpot, kHoleSpot };
enum { kHoleCount = 3 };

// The button that appears little by little.
enum { kNewButton, kTransparency };

static uint sewnButtonFrame(byte button) {
	return button == kFirstButton ? 7 : button == kSecondButton ? 0 : 14;
}

void NextBigThingEngine::enterElevatorPanel() {
	for (uint i = 0; i < kHoleCount; ++i) {
		RoomInfo::Hotspot &hotspot = _room.hotspots[kHoleSpot + i];
		if (_state.flags[kHole501 + i]) {
			hotspot.itemApproaches.erase(kSewingKit);
			hotspot.itemApproaches.erase(kCactusButton);
		} else {
			// It is only a hole, without the name of a floor.
			hotspot.name = 0;
		}
	}
}

bool NextBigThingEngine::playElevatorPanelEntrance(uint way) {
	byte *flags = _state.flags;
	if (way == 2) {
		// Liz has both halves of the last button.
		playMovie("VE16");
		uint hole = 0;
		while (hole + 1 < kHoleCount && flags[kHole501 + hole])
			++hole;
		attachButton(hole, kThirdButton);
		pressSewnButton(hole);
	} else if (!flags[kVisitedRoom501]) {
		flags[kVisitedRoom501] = 1;
		playMovie("VE01");
		for (uint i = 0; i < 3; ++i) {
			// Around the goals it is dark: the elevator comes with the next movie.
			_closeup.create(kWidth, kHeight, _screen.format);
			showGoal(23 + i, TextStore::textId(kElevatorPanel, 0, 10 + i));
		}
		playMovie("VE02");
	}
	return true;
}

void NextBigThingEngine::drawElevatorPanel() {
	for (int i = 0; i < kHoleCount; ++i) {
		const byte button = _state.flags[kHole501 + i];
		if (!button)
			continue;
		const byte alpha = i == _sceneValues[kNewButton] ? 255 - _sceneValues[kTransparency] : 255;
		drawAnimation(kNumberChunk + i, 0, alpha);
		drawAnimation(kSewnButtonChunk + i, sewnButtonFrame(button), alpha);
	}
	if (_animation >= 0)
		drawAnimation(_animation, _frame);
}

void NextBigThingEngine::elevatorPanelAction(byte spot, byte item) {
	const int hole = spot - kHoleSpot;
	const bool empty = hole >= 0 && !_state.flags[kHole501 + hole];
	switch (item) {
	case kNoItem:
		if (empty) {
			say(1, nextLine(kUsedHole501, 4));
		} else if (hole >= 0) {
			pressSewnButton(hole);
		} else {
			pressElevatorButton(kFilmSetButtonChunk + spot - kFilmSetSpot);
			enter(spot == kFilmSetSpot ? kFilmSet : spot == kStudioSpot ? kQueeniesStudio : kBathroom, 1);
		}
		break;
	case kFirstButton:
	case kSecondButton:
	case kThirdButton:
		if (!empty)
			say(4, nextLine(kUsedButtonWithFloor501, 2));
		else if (item == kThirdButton)
			say(3, 0);
		else
			sewButton(hole, item);
		break;
	case kSewingKit:
		say(5, _state.flags[kSewnButtons501] < 2 ? 0 : 1);
		break;
	case kCactusButton:
		say(6, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::attachButton(uint hole, byte button) {
	int &transparency = _sceneValues[kTransparency];
	playEffect(66);
	_state.flags[kHole501 + hole] = button;
	_sceneValues[kNewButton] = hole;
	for (transparency = 230; running() && transparency > 0; transparency -= 25)
		wait(kFrameTime);
	transparency = 0;
}

void NextBigThingEngine::sewButton(uint hole, byte button) {
	byte *flags = _state.flags;
	if (!flags[kTookSewingKit505]) {
		say(2, nextLine(kTriedButtons501, 2));
		return;
	}
	const bool second = flags[kSewnButtons501];
	removeItem(button);
	say(2, second ? 4 : 2);
	attachButton(hole, button);
	say(2, second ? 5 : 3);
	flags[kFloor501 + hole] = ++flags[kSewnButtons501];
	pressSewnButton(hole);
}

void NextBigThingEngine::pressSewnButton(uint hole) {
	const byte button = _state.flags[kHole501 + hole];
	pressElevatorButton(kSewnButtonChunk + hole, sewnButtonFrame(button));
	// It does not matter which floor it is: the first button that she sews on takes her to the ballroom, the second one to
	// the crocodile, and the one in two halves to the jungle.
	enter(button == kThirdButton ? kJungle : _state.flags[kFloor501 + hole] == 1 ? kBallroom : kCrocodile, 1);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
