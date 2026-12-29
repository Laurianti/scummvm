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

// In the archive of the interface: the frame around the page, what is transparent in it, and two sizes of borders
// for the pictures of the goals, twice.
enum { kMaskChunk = 47, kFrameChunk, kBorderChunk = 51 };
// In the archive of the items of the chapter: the page, then the picture of each goal, before and after. The last one
// tells where they are.
enum { kPageChunk = 6, kGoalChunk, kLinkChunk = 12, kPageMapChunk };
enum { kGoalLines = 90 };

void NextBigThingEngine::turnToSepia() {
	for (int y = 0; y < kHeight; ++y) {
		uint32 *pixel = (uint32 *)_screen.getBasePtr(0, y);
		for (int x = 0; x < kWidth; ++x, ++pixel) {
			byte r, g, b;
			_screen.format.colorToRGB(*pixel, r, g, b);
			*pixel = _screen.format.RGBToColor(MIN(255.0f, (0.393f * r + 0.769f * g + 0.189f * b) / 1.12f),
				MIN(255.0f, (0.349f * r + 0.686f * g + 0.168f * b) / 1.2f), MIN(255.0f, (0.272f * r + 0.534f * g + 0.131f * b) / 1.2f));
		}
	}
}

bool NextBigThingEngine::loadSummary() {
	static const struct {
		int16 x, y;
		bool small;
	} borders[kGoalCount] = {{534, 310, false}, {199, 169, true}, {199, 401, true}, {199, 632, true}, {1095, 441, false}};
	static const byte links[kGoalCount][2] = {{1, 2}, {2, 3}, {3, 0}, {0, 4}, {4, 4}};
	ChunkArchive interface, items;
	Graphics::ManagedSurface frame;
	Common::Array<byte> mask;
	const uint kMaskHeader = 18;
	const Common::Path name(Common::String::format("RESOURCE.%c00", 'A' + chapter() - 1));
	if (!openArchive(interface, "RESOURCE.IFZ") || !openArchive(items, name) || !loadPicture(items, kPageChunk, _closeup) ||
			!loadPicture(interface, kFrameChunk, frame) || !_page.load(items, kPageMapChunk, kWidth, kHeight) ||
			!interface.readChunkRange(kMaskChunk, kMaskHeader, kWidth * kHeight, mask))
		return false;
	byte goals[kGoalCount] = {};
	chapter1Goals(goals);
	// The pictures of two goals that have been reached are linked.
	for (uint i = 0; i < kGoalCount - 1; ++i) {
		RoomGraphic link;
		if (goals[links[i][0]] == 2 && goals[links[i][1]] == 2 && link.load(items, kLinkChunk, RoomGraphic::kWideAnimation))
			link.draw(_closeup, Common::Point(), i);
	}
	_goals.clear();
	for (uint i = 0; i < kGoalCount; ++i) {
		RoomGraphic picture;
		if (!goals[i])
			continue;
		_goals.push_back(Goal());
		Goal &goal = _goals.back();
		goal.number = i + 1;
		goal.done = goals[i] == 2;
		goal.position = Common::Point(borders[i].x, borders[i].y);
		if (!picture.load(items, kGoalChunk + i, RoomGraphic::kWideAnimation) ||
				!goal.border.load(interface, kBorderChunk + goal.done * 2 + borders[i].small, RoomGraphic::kWideAnimation))
			return false;
		picture.draw(_closeup, Common::Point(), goal.done);
	}

	// The page is seen through the frame, over the room in sepia. The mask starts from the bottom.
	drawRoom();
	turnToSepia();
	_screen.transBlitFrom(frame);
	for (int y = 0; y < kHeight; ++y) {
		const byte *alpha = &mask[(kHeight - 1 - y) * kWidth];
		const uint32 *over = (const uint32 *)_screen.getBasePtr(0, y);
		uint32 *pixel = (uint32 *)_closeup.getBasePtr(0, y);
		for (int x = 0; x < kWidth; ++x, ++over, ++pixel, ++alpha) {
			byte r, g, b, r2, g2, b2;
			_screen.format.colorToRGB(*over, r, g, b);
			_screen.format.colorToRGB(*pixel, r2, g2, b2);
			*pixel = _screen.format.RGBToColor((r * *alpha + r2 * (255 - *alpha)) / 255, (g * *alpha + g2 * (255 - *alpha)) / 255,
				(b * *alpha + b2 * (255 - *alpha)) / 255);
		}
	}
	return true;
}

void NextBigThingEngine::showGoal(uint goal, uint32 id) {
	if (!running())
		return;
	if (!loadSummary()) {
		fail("Cannot load the summary");
		return;
	}
	_spot = goal;
	playInterfaceSound(1);
	speak(id);
	closeSummary();
}

void NextBigThingEngine::showSummary() {
	if (loadSummary())
		_summary = true;
	else
		fail("Cannot load the summary");
}

void NextBigThingEngine::closeSummary() {
	_summary = false;
	_spot = 0;
	_goals.clear();
	_closeup.free();
}

void NextBigThingEngine::clickSummary(bool right) {
	if (right || _spot == kPageEdge) {
		closeSummary();
		return;
	}
	for (const Goal &goal : _goals) {
		if (goal.number == _spot && goal.done) {
			// The narrator tells how the player did it.
			_busy = true;
			speak(TextStore::textId(0, kGoalLines, goal.number));
			_busy = false;
			break;
		}
	}
}

byte NextBigThingEngine::goalAt(Common::Point position) const {
	const byte spot = _page.at(RoomMap::kHotspot, position);
	for (const Goal &goal : _goals) {
		if (goal.number == spot)
			return spot;
	}
	return spot == kPageEdge ? spot : 0;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
