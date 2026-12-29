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

void NextBigThingEngine::startChapter6() {
	// The chapter has three parts, and the dream of Liz comes between one and the other.
	switch (_state.flags[kChapter6Phase600]) {
	case 0:
		_state.items = {kNoPassNoTickets};
		enter(kLaboratory, 1);
		break;
	case 1:
		_state.items = {kNoPassNoTickets, kRoboticBat};
		enter(kIceCave, 2);
		break;
	default:
		_state.items = {kNoPassNoTickets, kRoboticBat, kReallyBigThing, kNote, kChipExtractor};
		enter(kLastScene, 1);
		break;
	}
}

NextBigThingEngine::ItemInfo NextBigThingEngine::chapter6Item(byte item) const {
	static const ItemInfo items[] = {
		{0, 1, 49}, {0, 1, 49}, {1, 50, 98}, {2, 99, 147}, {3, 148, 196}, {4, 197, 245}, {5, 246, 294}, {6, 295, 395},
		{7, 396, 444}, {9, 494, 542}
	};
	assert(item && item <= ARRAYSIZE(items));
	return items[item - 1];
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
