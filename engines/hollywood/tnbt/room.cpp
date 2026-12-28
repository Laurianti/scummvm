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

#include "common/file.h"
#include "hollywood/tnbt/room.h"

namespace Hollywood {
namespace NextBigThing {

bool RoomInfo::load(uint room) {
	Common::File file;
	if (!file.open("RESOURCE.TAB"))
		return false;
	const uint count = file.readByte();
	uint index = 0;
	while (index < count && file.readUint16LE() != room)
		++index;
	if (index == count || !file.seek(1 + count * 2 + index * 4) || !file.seek(file.readUint32LE()))
		return false;

	id = room;
	width = file.readUint16LE();
	height = file.readUint16LE();
	file.skip(16); // Scrolling
	for (uint i = 0; i < 2; ++i)
		file.skip(file.readByte() * 37); // Height and slope of the character
	for (uint maps = file.readByte(); maps; --maps)
		file.skip(file.readByte() * 29); // Lighting

	for (uint hotspots = file.readByte(); hotspots; --hotspots) {
		const uint hotspot = file.readByte();
		if (hotspot >= kHotspotCount)
			return false;
		file.skip(16); // Cursor and walking points
		namePoints[hotspot].x = file.readUint16LE();
		namePoints[hotspot].y = file.readUint16LE();
		file.skip(6);
	}
	return !file.err() && !file.eos();
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
