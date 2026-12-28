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

#include "common/algorithm.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/events.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/memstream.h"
#include "common/system.h"
#include "engines/util.h"
#include "graphics/cursorman.h"
#include "graphics/framelimiter.h"
#include "hollywood/debug.h"
#include "hollywood/tnbt/engine.h"
#include "image/jpeg.h"

namespace Hollywood {
namespace NextBigThing {

void NextBigThingEngine::initializePath(const Common::FSNode &path) {
	const Common::FSNode root = path.getName().equalsIgnoreCase("Resource") ? path.getParent() : path;
	Engine::initializePath(root);
	SearchMan.addSubDirectoryMatching(root, "Resource");
	SearchMan.addSubDirectoryMatching(root, "Dataa");
	SearchMan.addSubDirectoryMatching(root, "Datav");
}

bool NextBigThingEngine::hasFeature(EngineFeature feature) const {
	return feature == kSupportsReturnToLauncher;
}

Common::Error NextBigThingEngine::run() {
	const Graphics::PixelFormat format = Graphics::PixelFormat::createFormatRGBA32();
	initGraphics(kWidth, kHeight, &format);
	if (_system->getScreenFormat() != format)
		return Common::kUnsupportedColorMode;
	_screen.create(kWidth, kHeight, format);
	if (!loadInterface())
		return Common::Error(Common::kReadingFailed, "Cannot load the interface");
	const uint room = ConfMan.hasKey("boot_param") ? ConfMan.getInt("boot_param") : kParkingLot;
	if (!loadRoom(room))
		return Common::Error(Common::kReadingFailed, Common::String::format("Cannot load room %u", room));
	CursorMan.setDefaultArrowCursor();
	CursorMan.showMouse(true);

	Graphics::FrameLimiter limiter(_system, 60);
	while (!shouldQuit()) {
		limiter.startFrame();
		processEvents();
		draw();
		limiter.delayBeforeSwap();
		_system->updateScreen();
	}
	return Common::kNoError;
}

bool NextBigThingEngine::loadInterface() {
	ChunkArchive archive;
	return archive.open("RESOURCE.IFZ", 95, true) && _font.load(archive, Font::kSize36) && _texts.load();
}

bool NextBigThingEngine::loadRoom(uint room) {
	debugC(1, kDebugScene, "The Next BIG Thing: room %u", room);
	// Room 101 is in RESOURCE.A01 and room 507 in RESOURCE.E07.
	const Common::Path name(Common::String::format("RESOURCE.%c%02u", 'A' + room / 100 - 1, room % 100));
	Common::File file;
	if (room < 100 || !_room.load(room) || !file.open(name))
		return false;
	const uint chunks = file.readUint32LE() / 4;
	file.close();
	if (!_archive.open(name, chunks, true) || !loadBackground(0) || !loadMask(1))
		return false;
	// Only the parking lot has its own graphics so far.
	return room != kParkingLot || (loadGraphic(4, _foreground) && loadGraphic(8, _liz));
}

Common::U32String NextBigThingEngine::hotspotName(byte hotspot) const {
	return _texts.get(_room.id, kHotspotNames, hotspot);
}

bool NextBigThingEngine::loadBackground(uint chunk) {
	Common::Array<byte> data;
	if (!_archive.readVariableChunk(chunk, data))
		return false;
	Common::MemoryReadStream stream(data.data(), data.size());
	Image::JPEGDecoder decoder;
	decoder.setOutputPixelFormat(_screen.format);
	if (!decoder.loadStream(stream))
		return false;
	_background.copyFrom(*decoder.getSurface());
	return _background.w == _room.width && _background.h == _room.height && _background.format == _screen.format;
}

bool NextBigThingEngine::loadMask(uint chunk) {
	const uint kMapsSize = 9 * 0x10000;
	Common::Array<byte> packed;
	if (!_archive.readVariableChunk(chunk, packed) || packed.size() % 4 ||
			!_archive.readVariableChunk(chunk + 1, _maps) || _maps.size() != kMapsSize)
		return false;
	_mask.resize(_background.w * _background.h);
	uint offset = 0;
	// Some rooms have more rows of areas than the background: like the original, stop at the last row.
	for (uint i = 0; i < packed.size() && offset < _mask.size(); i += 4) {
		const uint16 area = READ_LE_UINT16(&packed[i]);
		const uint length = MIN<uint>(READ_LE_UINT16(&packed[i + 2]), _mask.size() - offset);
		Common::fill(_mask.begin() + offset, _mask.begin() + offset + length, area);
		offset += length;
	}
	return offset == _mask.size();
}

byte NextBigThingEngine::hotspotAt(Common::Point position) const {
	const uint kHotspotMap = 0x10000;
	if (position.x < 0 || position.x >= _background.w || position.y < 0 || position.y >= _background.h)
		return 0;
	return _maps[kHotspotMap + _mask[position.y * _background.w + position.x]];
}

bool NextBigThingEngine::loadGraphic(uint chunk, RoomGraphic &graphic) {
	return graphic.load(_archive, chunk, RoomGraphic::kWideAnimation);
}

void NextBigThingEngine::processEvents() {
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
		if (event.type == Common::EVENT_MOUSEMOVE) {
			_mouse = event.mouse;
			_hotspot = hotspotAt(_mouse);
		} else if (event.type == Common::EVENT_LBUTTONDOWN && !_gesture) {
			_gesture = true;
			_gestureStart = _system->getMillis();
		}
	}
}

void NextBigThingEngine::draw() {
	uint frame = _gesture ? (_system->getMillis() - _gestureStart) / kFrameTime : 0;
	if (frame >= _liz.frameCount()) {
		_gesture = false;
		frame = 0;
	}
	_screen.simpleBlitFrom(_background, Common::Rect(kWidth, kHeight), Common::Point());
	_liz.draw(_screen, Common::Point(), frame);
	_foreground.draw(_screen, Common::Point());
	drawHotspotName();
	_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, kWidth, kHeight);
}

void NextBigThingEngine::drawHotspotName() {
	const Common::U32String name = hotspotName(_hotspot);
	if (name.empty() || _hotspot >= RoomInfo::kHotspotCount)
		return;
	// The name goes on the side of the cursor that has more room on the screen.
	const Common::Point hotspot = _room.namePoints[_hotspot];
	const int width = _font.getStringWidth(name), margin = kCursorSize / 2;
	const int x = hotspot.x < kWidth / 2 ? _mouse.x + margin : _mouse.x - margin - width;
	const int y = hotspot.y < kHeight / 2 ? _mouse.y + margin : _mouse.y - margin - _font.getFontHeight();
	_font.drawString(&_screen, name, x, y, width, _screen.format.RGBToColor(255, 255, 255));
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
