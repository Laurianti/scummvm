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

#ifndef HOLLYWOOD_TNBT_ROOM_H
#define HOLLYWOOD_TNBT_ROOM_H

#include "common/rect.h"

namespace Hollywood {
namespace NextBigThing {

// RESOURCE.TAB describes every room: its size, scrolling, lighting and hotspots.
struct RoomInfo {
	enum { kHotspotCount = 32 };

	bool load(uint room);

	uint id = 0;
	int width = 0, height = 0;
	// Where each hotspot is, to choose on which side of the cursor its name goes.
	Common::Point namePoints[kHotspotCount];
};

} // End of namespace NextBigThing
} // End of namespace Hollywood

#endif
