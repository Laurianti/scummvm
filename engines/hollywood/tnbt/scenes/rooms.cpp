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

#include "hollywood/tnbt/room.h"

namespace Hollywood {
namespace NextBigThing {

// The rooms with a player. A side of the floor that is 0 is the one of the room, and a cover that is 0 is not there.
static const struct {
	uint16 room;
	byte sprites;
	struct {
		uint16 left, top, right, bottom;
	} floor;
	byte covers[4];
} rooms[] = {
	{101, 3, {471, 0, 2019, 0}, {5}}, {102, 3, {0, 0, 2519, 0}, {4, 6, 7}}, {103, 1, {478, 0, 1571, 0}, {4, 11}},
	{104, 1, {397, 0, 1760, 0}, {4, 5}}, {105, 1, {995, 0, 0, 0}, {4}}, {106, 1, {224, 0, 1402, 0}, {0}},
	{107, 3, {541, 0, 2134, 0}, {4, 5, 9}}, {108, 2, {237, 0, 1335, 0}, {10, 11, 4}},
	{110, 1, {302, 0, 1536, 0}, {4}},
	{201, 1, {1000, 0, 2019, 0}, {0}}, {202, 1, {0, 0, 0, 0}, {9, 10}}, {203, 1, {419, 0, 2578, 0}, {0}},
	{204, 3, {737, 0, 2678, 0}, {4}}, {206, 3, {403, 0, 1022, 0}, {4, 5}}, {208, 1, {0, 0, 1719, 0}, {4}},
	{301, 0, {425, 0, 1358, 0}, {4, 6}}, {302, 0, {756, 0, 1601, 0}, {4, 37, 38, 39}},
	{303, 0, {14, 0, 2356, 0}, {4, 15, 16, 17}}, {304, 0, {201, 0, 1661, 0}, {0}},
	{305, 0, {798, 0, 1758, 1079}, {7, 9, 10, 12}}, {309, 0, {534, 0, 1139, 0}, {4}},
	{401, 1, {170, 0, 1570, 0}, {5, 4}}, {402, 1, {904, 0, 1034, 0}, {0}}, {405, 1, {324, 0, 1465, 0}, {12, 11, 10}},
	{406, 1, {218, 0, 1573, 1079}, {4, 9, 18}},
	{502, 3, {264, 0, 1635, 0}, {4}}, {503, 3, {0, 0, 0, 0}, {0}}, {504, 3, {0, 0, 0, 0}, {0}},
	{505, 3, {37, 0, 1630, 0}, {13}}, {506, 3, {0, 0, 0, 0}, {5, 6}}, {507, 3, {143, 0, 1132, 0}, {8}},
	{514, 2, {203, 0, 0, 0}, {0}}, {515, 2, {210, 0, 2323, 0}, {16, 17}}, {516, 2, {0, 0, 0, 0}, {6, 7}},
	{517, 2, {0, 0, 1776, 0}, {10}},
	{601, 0, {730, 0, 0, 0}, {4, 5}}, {602, 0, {0, 500, 2940, 0}, {8}}, {603, 0, {456, 0, 1665, 0}, {4, 5, 6}},
	{604, 0, {314, 0, 2272, 0}, {4}}, {607, 0, {0, 0, 1733, 0}, {4, 5}}
};

static const struct {
	uint16 room;
	RoomInfo::Turn turn;
} roomTurns[] = {
	{101, {1, 1, 3, 7}}, {101, {2, 2, 1, 5}}, {101, {3, 3, 3, 7}}, {101, {4, 4, 3, 7}}, {101, {5, 5, 3, 7}},
	{101, {6, 6, 1, 5}}, {101, {1, 2, 7, 7}}, {101, {2, 1, 1, 1}}, {101, {2, 3, 5, 5}}, {101, {3, 4, 7, 7}},
	{101, {4, 3, 3, 3}}, {101, {4, 5, 7, 7}}, {101, {5, 4, 3, 3}}, {101, {5, 6, 7, 7}}, {101, {6, 5, 5, 5}},
	{201, {1, 1, 3, 7}}, {201, {2, 2, 1, 5}}, {201, {1, 2, 7, 7}}, {201, {2, 1, 1, 1}},
	{603, {1, 1, 0, 0}}, {603, {1, 2, 4, 4}}, {603, {2, 1, 0, 0}}, {603, {2, 3, 4, 4}}, {603, {3, 2, 0, 0}},
	{603, {3, 4, 4, 4}}
};

void RoomInfo::loadScene() {
	hasPlayer = false;
	covers.clear();
	turns.clear();
	for (const auto &one : rooms) {
		if (one.room != id)
			continue;
		hasPlayer = true;
		sprites = one.sprites;
		floor = Common::Rect(one.floor.left, one.floor.top, one.floor.right ? one.floor.right + 1 : width,
			one.floor.bottom ? one.floor.bottom + 1 : height);
		for (byte cover : one.covers) {
			if (cover)
				covers.push_back(cover);
		}
	}
	for (const auto &one : roomTurns) {
		if (one.room == id)
			turns.push_back(one.turn);
	}
	followsZones = id == 101 || id == 201 || id == 203;
}

bool RoomInfo::isCovered(byte cover, Common::Point position, byte zone) const {
	const int x = position.x, y = position.y;
	switch (id * 100 + cover) {
	case 10105: return zone >= 6;
	case 10206: return zone == 1 || zone == 23;
	case 10207: return zone == 16;
	case 10311: return y < 767;
	case 10404: return y < 850;
	case 10405: return y < 760;
	case 10705: return y < 860;
	case 10709: return y < 648;
	case 10804: return zone == 2 || zone == 3;
	case 10809: return zone == 1 || zone == 2;
	case 10811: return zone != 5;
	case 20210: return zone == 26;
	case 30106: return y < 755;
	case 30238: return zone == 2;
	case 30239: return zone == 3;
	case 30315: return y < (x < 940 ? 936 : 819);
	case 30316: return y < 747;
	case 30317: return zone == 17 || (x > 1800 && y < 857);
	case 30509: return y < 700;
	case 30510: return y < 795;
	case 30904: return y < 688;
	case 40104: return zone > 2;
	case 40510: return zone == 1;
	case 40511: return zone == 4;
	case 40609: return zone == 4 || zone == 7;
	case 40618: return zone == 2;
	case 50513: return zone == 3;
	case 50606: return y < 907;
	case 51516: return y < 643;
	case 51607: return y < 907;
	case 60104: return zone == 1 || zone == 5 || (zone == 3 && y < 890);
	case 60105: return zone == 1 || zone == 5;
	case 60305: return zone >= 1 && zone <= 3;
	case 60306: return zone == 1;
	case 60705: return x > 1744;
	default: return true;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
