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

void NextBigThingEngine::startChapter5(bool secondPart) {
	// Liz is dreaming. Between the two parts of her dream comes the first half of chapter 6.
	if (secondPart) {
		_state.items.clear();
		enter(kOtherFilmSet, 2);
	} else {
		_state.items = {kFirstButton, kSecondButton};
		enter(kElevatorPanel, 1);
	}
}

bool NextBigThingEngine::isSecondDream() const {
	return _state.room >= kOtherElevatorPanel;
}

NextBigThingEngine::ItemInfo NextBigThingEngine::chapter5Item(byte item) const {
	static const ItemInfo items[] = {
		{0, 1, 49}, {1, 50, 98}, {2, 99, 147}, {3, 148, 196}, {4, 197, 245}, {5, 246, 294}, {6, 295, 343}, {7, 344, 392},
		{8, 393, 441}, {9, 442, 490}, {10, 491, 539}, {11, 540, 588}, {12, 589, 637}, {13, 638, 686}
	};
	static const ItemInfo secondItems[] = {
		{0, 1, 49}, {1, 50, 98}, {2, 99, 147}, {3, 148, 196}, {4, 197, 245}, {5, 246, 294}, {7, 344, 392}, {8, 393, 441},
		{9, 442, 490}, {14, 687, 735}, {15, 736, 784}, {16, 785, 833}, {17, 834, 882}
	};
	assert(item && item <= (isSecondDream() ? ARRAYSIZE(secondItems) : ARRAYSIZE(items)));
	return isSecondDream() ? secondItems[item - 1] : items[item - 1];
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
