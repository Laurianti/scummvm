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

void NextBigThingEngine::startChapter3() {
	// Dan is in the temple of Krom-ha.
	_state.items = {kNoTickets, kTempleBat, kRemoteControl};
	enter(kTheaterBooth, 1);
}

NextBigThingEngine::ItemInfo NextBigThingEngine::chapter3Item(byte item) const {
	static const ItemInfo items[] = {
		{0, 1, 49}, {0, 1, 49}, {1, 50, 98}, {2, 99, 147}, {3, 148, 196}, {4, 197, 341}, {5, 342, 390}, {6, 391, 439},
		{7, 440, 488}, {8, 489, 537}, {9, 635, 683}, {10, 684, 732}
	};
	assert(item && item <= ARRAYSIZE(items));
	return items[item - 1];
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
