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

#include "common/config-manager.h"
#include "common/memstream.h"
#include "graphics/cursorman.h"
#include "hollywood/tnbt/engine.h"
#include "image/png.h"

namespace Hollywood {
namespace NextBigThing {

// The largest of the five sheets of cursors, that the original uses on a screen as large as this one.
static const uint kCursorChunk = 4;
static const int kCursorSize = 96;
static const uint kCursorColumns = 16;

bool NextBigThingEngine::loadInterface() {
	ChunkArchive archive;
	Common::Array<byte> data;
	if (!archive.open("RESOURCE.IFZ", 95, true) || !_font.load(archive, Font::kSize36) || !_lineFont.load(archive, Font::kSize48) ||
			!archive.readVariableChunk(kCursorChunk, data))
		return false;
	Common::MemoryReadStream stream(data.data(), data.size());
	Image::PNGDecoder decoder;
	if (decoder.loadStream(stream))
		_cursors.convertFrom(*decoder.getSurface(), _screen.format);
	else
		CursorMan.setDefaultArrowCursor();
	return _texts.load() && _audio.load();
}

Common::U32String NextBigThingEngine::hotspotName(byte spot) const {
	return _texts.get(_room.id, kHotspotNames, spot);
}

byte NextBigThingEngine::hotspotAt(Common::Point position) const {
	const byte spot = _map.at(RoomMap::kHotspot, position + _camera);
	return spot < RoomInfo::kHotspotCount ? spot : 0;
}

Verb NextBigThingEngine::nextVerb(byte spot, Verb verb) const {
	static const Verb verbs[][2] = {{kLook, kUse}, {kLook, kTalk}, {kUse, kTalk}, {kLook, kGo}, {kUse, kGo}};
	const uint pair = _room.hotspots[spot].verbs;
	return pair && pair <= ARRAYSIZE(verbs) ? verbs[pair - 1][verb == verbs[pair - 1][0]] : verb;
}

uint NextBigThingEngine::cursorTile() const {
	const uint frame = (_time - _cursorStart) / kFrameTime;
	const uint cross = frame % 14, icon = frame % 21;
	const uint pulse = cross < 8 ? cross : 14 - cross;
	const uint slowPulse = icon < 8 ? icon : icon < 15 ? 7 : 21 - icon;
	if (!_spot)
		return pulse;
	const RoomInfo::Hotspot &hotspot = _room.hotspots[_spot];
	switch (_verb) {
	case kLook:
		return 8 + slowPulse;
	case kUse:
		return (hotspot.arrow ? 24 : 16) + slowPulse;
	case kTalk:
		return 32 + slowPulse;
	default: {
		// Through a door or up the stairs an arrow opens, then goes on moving.
		static const byte arrows[][16] = {
			{4, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23, 22, 21, 20, 19, 18},
			{4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 14, 13, 12, 11, 10}
		};
		const uint first = 48 + hotspot.arrowDirection * 24;
		if (!hotspot.arrow || hotspot.arrow > ARRAYSIZE(arrows))
			return first + pulse;
		return first + arrows[hotspot.arrow - 1][frame < 16 ? frame : 6 + (frame - 6) % 10];
	}
	}
}

void NextBigThingEngine::setCursorTile(int tile) {
	if (_cursor == tile || !_cursors.w)
		return;
	const int x = tile % kCursorColumns * kCursorSize, y = tile / kCursorColumns * kCursorSize;
	assert(y + kCursorSize <= _cursors.h);
	CursorMan.replaceCursor(_cursors.getSubArea(Common::Rect(x, y, x + kCursorSize, y + kCursorSize)), kCursorSize / 2, kCursorSize / 2, 0);
	_cursor = tile;
}

void NextBigThingEngine::updatePointer() {
	CursorMan.showMouse(!_busy);
	if (_busy)
		return;
	const byte spot = hotspotAt(_mouse);
	if (spot != _spot) {
		const Verb verb = defaultVerb(spot);
		if (spot && (!_spot || _verb != verb))
			_audio.play("RESOURCE.S00", 0, Audio::Mixer::kSFXSoundType, _effect);
		_spot = spot;
		_verb = verb;
		_cursorStart = _time;
	}
	setCursorTile(cursorTile());
}

void NextBigThingEngine::click(bool right) {
	updatePointer();
	if (right) {
		if (_spot && _verb != nextVerb(_spot, _verb)) {
			_verb = nextVerb(_spot, _verb);
			_cursorStart = _time;
			_audio.play("RESOURCE.S00", 0, Audio::Mixer::kSFXSoundType, _effect);
		}
		return;
	}
	_busy = true;
	const byte spot = _spot;
	_spot = 0;
	restPlayer();
	if (spot) {
		doAction(spot, _verb);
	} else if (_state.room == kParkingLot) {
		Common::Point target = _mouse + _camera;
		WalkMap::projectToFloor(_map, Common::Rect(471, 0, 2020, _room.height), target);
		walkInView(target, 0xff);
	}
	_busy = false;
}

void NextBigThingEngine::draw() {
	drawRoom();
	if (_speaking)
		drawSubtitle();
	else if (!_busy)
		drawHotspotName();
}

void NextBigThingEngine::drawSubtitle() {
	if (_subtitle.empty() || (!ConfMan.getBool("subtitles") && !ConfMan.getBool("speech_mute")))
		return;
	// The words are on a dark rectangle with round corners.
	const int kMaxWidth = 1680, kMiddle = 950, kBottom = 1060, kLineHeight = 43, kRadius = 16;
	const int kMarginX = 30, kMarginY = 15;
	Common::Array<Common::U32String> lines;
	const int width = _lineFont.wordWrapText(_subtitle, kMaxWidth, lines) + 2 * kMarginX;
	const int height = (lines.size() - 1) * kLineHeight + _lineFont.getFontHeight() + 2 * kMarginY;
	const Common::Rect box(kMiddle - width / 2, kBottom - height, kMiddle - width / 2 + width, kBottom);
	for (int y = box.top; y < box.bottom; ++y) {
		const int down = MAX(0, kRadius - MIN(y - box.top, box.bottom - 1 - y));
		const int inside = kRadius - (int)sqrtf(kRadius * kRadius - down * down);
		uint32 *pixel = (uint32 *)_screen.getBasePtr(box.left + inside, y);
		for (int x = box.left + inside; x < box.right - inside; ++x, ++pixel) {
			byte r, g, b;
			_screen.format.colorToRGB(*pixel, r, g, b);
			*pixel = _screen.format.RGBToColor(r / 2, g / 2, b / 2);
		}
	}
	static const byte colors[][3] = {{255, 192, 0}, {144, 246, 255}, {255, 255, 255}};
	const byte *color = colors[_speaker >= TextStore::kNarrator && _speaker <= TextStore::kDanSpeaker ? _speaker - TextStore::kNarrator : 2];
	int y = box.top + kMarginY;
	for (const Common::U32String &line : lines) {
		_lineFont.drawString(&_screen, line, box.left, y, width, _screen.format.RGBToColor(color[0], color[1], color[2]),
			Graphics::kTextAlignCenter);
		y += kLineHeight;
	}
}

void NextBigThingEngine::drawHotspotName() {
	const Common::U32String name = hotspotName(_spot);
	if (name.empty())
		return;
	// The name goes on the side of the cursor that has more room on the screen.
	const Common::Point hotspot = _room.hotspots[_spot].namePoint - _camera;
	const int width = _font.getStringWidth(name), margin = kCursorSize / 2;
	const int x = hotspot.x < kWidth / 2 ? _mouse.x + margin : _mouse.x - margin - width;
	const int y = hotspot.y < kHeight / 2 ? _mouse.y + margin : _mouse.y - margin - _font.getFontHeight();
	_font.drawString(&_screen, name, x, y, width, _screen.format.RGBToColor(255, 255, 255));
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
