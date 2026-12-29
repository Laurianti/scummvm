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
#include "hollywood/tnbt/scenes/scene.h"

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
	{104, 1, {397, 0, 1760, 0}, {4, 5}}, {105, 1, {995, 0, 0, 0}, {4}}, {106, 1, {224, 0, 1402, 0}, {15}},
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

// The number of an entrance is the one of its room, and the way in as the last digit. Most of the times the player comes in
// from a point, walking, and stops at another one.
static const struct {
	uint16 number;
	int16 fromX, fromY;
	byte fromFacing, frame;
	int16 x, y;
	byte facing;
} entrances[] = {
	{1011, 1973, 942, 7, 0, 1797, 926, 5}, {1012, 1267, 957, 7, 0, 1267, 957, 7},
	{1021, 0, 1078, 2, 3, 107, 1075, 3}, {1022, 561, 923, 5, 0, 444, 956, 5}, {1031, 1919, 867, 5, 3, 1571, 847, 5},
	{1041, 1004, 1119, 0, 2, 1004, 1000, 0}, {1042, 467, 766, 3, 3, 837, 793, 3},
	{1043, 1292, 749, 5, 3, 1130, 761, 5}, {1044, 1552, 772, 5, 3, 1240, 820, 5},
	{1045, 711, 747, 3, 3, 899, 750, 3}, {1046, 1289, 775, 5, 3, 1202, 797, 5},
	{1051, 1883, 1076, 7, 3, 1572, 980, 7}, {1061, 550, 1179, 0, 3, 570, 995, 0},
	{1062, 644, 408, 5, 3, 598, 417, 5}, {1071, 541, 707, 4, 0, 722, 882, 3}, {1081, 488, 1063, 0, 3, 488, 1001, 0},
	{1082, 154, 930, 3, 3, 237, 936, 3}, {1101, 1739, 629, 5, 3, 1500, 802, 5},
	{2011, 2019, 946, 7, 3, 1797, 926, 5}, {2021, 0, 1078, 3, 2, 107, 1075, 3},
	{2022, 2918, 1079, 7, 2, 2635, 1022, 7}, {2023, 2887, 837, 5, 2, 2732, 880, 5},
	{2031, 2963, 950, 7, 3, 2550, 742, 7}, {2032, 1200, 535, 4, 3, 908, 708, 7}, {2041, 798, 959, 3, 0, 798, 959, 3},
	{2042, 1510, 892, 1, 0, 1510, 892, 1}, {2061, 1632, 590, 6, 0, 1022, 765, 5},
	{2062, 930, 719, 3, 0, 930, 719, 3}, {2063, 636, 739, 5, 0, 636, 739, 5}, {2081, 0, 1017, 2, 2, 841, 1017, 3},
	{2082, 1350, 704, 4, 2, 1335, 865, 4}, {2083, 1078, 920, 5, 0, 1348, 977, 3},
	{3011, 1339, 761, 1, 0, 1339, 761, 1}, {3012, 50, 680, 3, 3, 436, 786, 3}, {3021, 685, 503, 3, 3, 807, 649, 3},
	{3022, 1056, 445, 3, 3, 1201, 516, 3}, {3031, 89, 989, 3, 0, 89, 989, 3}, {3032, 705, 665, 3, 0, 705, 665, 3},
	{3033, 1747, 652, 5, 7, 1700, 677, 5}, {3034, 1974, 661, 4, 3, 1974, 662, 4},
	{3035, 2360, 800, 5, 7, 2143, 796, 5}, {3036, 2578, 980, 5, 7, 2356, 1008, 5},
	{3037, 1062, 614, 3, 7, 1071, 620, 3}, {3038, 1974, 661, 4, 3, 1974, 662, 4},
	{3041, 960, 1199, 0, 7, 964, 982, 0}, {3051, 984, 676, 3, 2, 1068, 690, 5},
	{3052, 1792, 773, 5, 2, 1635, 797, 5}, {3091, 540, 576, 3, 3, 698, 678, 3},
	{4011, 1239, 651, 5, 2, 1166, 705, 5}, {4012, 37, 817, 2, 2, 273, 814, 3}, {4015, 692, 718, 3, 0, 692, 718, 3},
	{4021, 829, 796, 3, 3, 904, 821, 3}, {4051, 929, 783, 5, 3, 916, 785, 5}, {4061, 1347, 841, 5, 0, 1347, 841, 5},
	{4062, 1870, 1179, 7, 4, 1499, 1036, 7}, {4063, 243, 940, 2, 7, 283, 942, 3},
	{4064, 1347, 841, 5, 0, 1347, 841, 5},
	{5021, 1095, 724, 5, 7, 977, 788, 5}, {5022, 460, 812, 7, 0, 264, 936, 7}, {5031, 739, 885, 3, 7, 839, 985, 3},
	{5041, 1976, 959, 5, 7, 1743, 992, 5}, {5042, 1485, 831, 1, 0, 1485, 831, 1},
	{5043, 988, 871, 7, 0, 988, 871, 7}, {5051, 901, 607, 5, 7, 795, 657, 5}, {5071, 87, 777, 3, 0, 202, 814, 3},
	{5141, 44, 951, 3, 0, 203, 986, 3}, {5151, 1589, 631, 3, 7, 1716, 664, 3}, {5161, 1502, 842, 5, 7, 1382, 945, 5},
	{5162, 972, 939, 7, 0, 972, 939, 7}, {5171, 1832, 777, 5, 0, 1717, 814, 5},
	{6012, 571, 721, 3, 7, 1370, 920, 3}, {6013, 1587, 939, 5, 0, 1587, 939, 5},
	{6014, 1215, 854, 1, 0, 1215, 854, 1}, {6021, 1320, 1079, 0, 7, 1317, 934, 0},
	{6022, 389, 736, 1, 0, 389, 736, 1}, {6031, 1423, 726, 4, 3, 1565, 922, 5},
	{6041, 2170, 270, 5, 0, 2037, 378, 5}, {6042, 314, 582, 3, 0, 314, 582, 3}, {6043, 659, 353, 4, 7, 658, 367, 4},
	{6071, 1732, 817, 5, 0, 1732, 817, 5}
};

// What is always open. The other exits are in the scenes.
static const struct {
	uint16 room;
	byte spot;
	uint16 entrance;
} exits[] = {
	{101, 1, 1021}, {102, 1, 1011}, {102, 2, 1041}, {103, 1, 1043}, {103, 6, 1046}, {104, 1, 1022}, {104, 2, 1051},
	{104, 3, 1031}, {104, 5, 1101}, {105, 1, 1042}, {106, 1, 1044}, {107, 1, 1082}, {108, 1, 1062}, {108, 2, 1071},
	{110, 1, 1045},
	{201, 1, 2021}, {202, 1, 2011}, {202, 4, 2081}, {203, 1, 2022}, {208, 1, 2023}, {208, 2, 2061},
	{301, 1, 3037}, {302, 1, 3034}, {302, 9, 3033}, {303, 1, 3012}, {303, 2, 3022}, {303, 3, 3041}, {303, 5, 3091},
	{303, 13, 3021}, {305, 1, 3032}, {305, 15, 3031}, {309, 1, 3036},
	{401, 1, 4021}, {401, 2, 4062}, {402, 1, 4011}, {405, 1, 4063}, {406, 1, 4012}, {406, 3, 4051},
	{508, 7, 5042}, {508, 8, 5042},
	{601, 1, 6021}, {603, 1, 6013}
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
	// A close-up is a part of another room, and has its lines. Two of them have only a picture.
	texts = id == kTheaterBooth ? (uint)kBedroom : id == kArmchair ? (uint)kDiningRoom : id == kFlowerpot ? (uint)kBallroom : id;
	background = 0;
	maps = id != kTheaterBooth && id != kArmchair;
	routes = 3;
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
	for (const auto &one : exits) {
		if (one.room == id)
			hotspots[one.spot].exit = one.entrance;
	}
	for (const auto &one : roomTurns) {
		if (one.room == id)
			turns.push_back(one.turn);
	}
	followsZones = id == 101 || id == 201 || id == 203;
}

void RoomInfo::turnWall(bool turned) {
	if (id == kOffice) {
		background = turned ? 6 : 0;
	} else if (turned) {
		background = 5;
		maps = 6;
		routes = 8;
		sprites = 1;
		floor.right = 1293;
		covers.back() = 9;
	}
}

void RoomInfo::openTrapdoor(bool booth) {
	maps = booth ? 16 : 13;
	routes = maps + 2;
	floor.left = 453;
}

bool RoomInfo::findEntrance(uint way, Entrance &entrance) const {
	for (const auto &one : entrances) {
		if (one.number == id * 10 + way) {
			entrance.from = Common::Point(one.fromX, one.fromY);
			entrance.fromFacing = one.fromFacing;
			entrance.frame = one.frame;
			entrance.to = Common::Point(one.x, one.y);
			entrance.facing = one.facing;
			return true;
		}
	}
	return false;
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
	case 10615: return x > 598 && y < 417;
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
