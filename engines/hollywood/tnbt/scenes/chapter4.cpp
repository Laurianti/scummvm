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

void NextBigThingEngine::startChapter4() {
	// Liz is on the zeppelin.
	_state.items = {kGlove};
	enter(kDiningRoom, 1);
}

NextBigThingEngine::ItemInfo NextBigThingEngine::chapter4Item(byte item) const {
	static const ItemInfo items[] = {
		{0, 1, 49}, {1, 50, 98}, {4, 197, 245}, {5, 246, 294}, {7, 344, 392}, {8, 638, 686}, {10, 736, 784},
		{11, 785, 833}, {12, 834, 882}, {13, 883, 931}, {14, 932, 980}
	};
	assert(item && item <= ARRAYSIZE(items));
	return items[item - 1];
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
