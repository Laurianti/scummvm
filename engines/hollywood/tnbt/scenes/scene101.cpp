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

enum { kGrassChunk = 4, kCarChunk, kDanChunk, kTrunkChunk };

void NextBigThingEngine::enterParkingLot() {
	static const WalkTurn turns[] = {
		{1, 1, 3}, {2, 2, 1}, {3, 3, 3}, {4, 4, 3}, {5, 5, 3}, {6, 6, 1},
		{1, 2, 7}, {2, 1, 1}, {2, 3, 5}, {3, 4, 7}, {4, 3, 3}, {4, 5, 7}, {5, 4, 3}, {5, 6, 7}, {6, 5, 5}
	};
	_walkMap.setTurns(turns, ARRAYSIZE(turns));
	if (!loadPlayer(1, kLiz, 1) || !loadCover(kCarChunk)) {
		fail("Cannot load the parking lot");
		return;
	}
	// Nobody walks where Dan is.
	_map.change(RoomMap::kZone, 4, 0);
	_dan = kDanAway;
	if (_state.flags[kChapter1Phase]) {
		_map.change(RoomMap::kHotspot, 2, 0);
	} else {
		static const DanState states[] = {kDanGestures, kDanLooksUp, kDanDrinks};
		setDan(states[_random.getRandomNumber(2)]);
		_npcFrame += _random.getRandomNumber(23);
	}
	if (!_state.flags[kChapter1Phase] || _state.flags[kTookHipFlask]) {
		_map.change(RoomMap::kHotspot, 4, 0);
		_map.change(RoomMap::kHotspot, 6, 5);
	} else {
		_map.change(RoomMap::kHotspot, 6, 4);
	}
}

struct DanAnimation {
	byte first, last;
	int8 step;
	byte next;
};

static const DanAnimation kDanAnimations[] = {
	{0, 0, 0, 0}, {24, 24, 0, 1}, {1, 24, 1, 1}, {43, 69, 1, 1}, {71, 99, 1, 1}, {101, 104, 1, 6}, {105, 105, 0, 6}, {104, 101, -1, 1}
};

void NextBigThingEngine::setDan(DanState state) {
	_dan = state;
	_npcFrame = kDanAnimations[state].first;
}

void NextBigThingEngine::advanceDan() {
	const DanAnimation &animation = kDanAnimations[_dan];
	if (_dan == kDanWaits) {
		const uint roll = _random.getRandomNumber(99);
		if (roll == 1 || roll == 2)
			setDan(kDanDrinks);
		else if (roll >= 3 && roll <= 5)
			setDan(kDanGestures);
		else if (roll == 6)
			setDan(kDanLooksUp);
	} else if (_npcFrame != animation.last) {
		_npcFrame += animation.step;
	} else {
		setDan((DanState)animation.next);
	}
}

void NextBigThingEngine::drawParkingLot() {
	if (_state.flags[kChapter1Phase]) {
		drawAnimation(kTrunkChunk, _state.flags[kTookHipFlask] ? 0 : 1);
		drawPlayer();
	} else {
		// Behind the car Liz is also behind Dan.
		const bool behind = _zone == 6;
		if (behind)
			drawPlayer();
		drawAnimation(kDanChunk, _npcFrame);
		if (!behind)
			drawPlayer();
	}
	drawAnimation(kGrassChunk, 0);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
