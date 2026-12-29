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

#include "common/debug.h"
#include "common/memstream.h"
#include "hollywood/debug.h"
#include "hollywood/tnbt/engine.h"
#include "image/jpeg.h"

namespace Hollywood {
namespace NextBigThing {

// All the rooms keep these things in the same chunks.
enum { kBackgroundChunk, kMapChunk, kRouteChunk = 3 };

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

bool NextBigThingEngine::loadCover(uint chunk) {
	// A DDS picture with only the alpha.
	const uint kHeaderSize = 128;
	return _archive.readChunkRange(chunk, kHeaderSize, _room.width * _room.height, _cover);
}

bool NextBigThingEngine::loadRoom(uint id) {
	_graphics.clear();
	_cover.clear();
	_archive.close();
	// Room 101 is in RESOURCE.A01 and room 507 in RESOURCE.E07.
	return id >= 100 && _room.load(id) &&
		openArchive(_archive, Common::Path(Common::String::format("RESOURCE.%c%02u", 'A' + id / 100 - 1, id % 100))) &&
		loadBackground(kBackgroundChunk) && _map.load(_archive, kMapChunk, _room.width, _room.height) &&
		_walkMap.load(_archive, kRouteChunk);
}

void NextBigThingEngine::enter(uint id, Common::Point position, byte facing) {
	if (!running())
		return;
	debugC(1, kDebugScene, "The Next BIG Thing: room %u, position (%d, %d)", id, position.x, position.y);
	if (!loadRoom(id)) {
		fail("Cannot load a scene");
		return;
	}
	_state.room = id;
	_npcFrame = _actorTime = 0;
	_spot = 0;
	placePlayer(position, facing);
	if (id == kParkingLot)
		enterParkingLot();
}

void NextBigThingEngine::placePlayer(Common::Point position, byte facing) {
	_state.position = position;
	_state.facing = facing;
	_walk.reset(position);
	updatePlace();
}

void NextBigThingEngine::updatePlace() {
	// Between two zones the player is still in the last one.
	if (const byte zone = _map.firstZone(_state.position))
		_zone = zone;
	_camera = _room.camera(_state.position);
}

void NextBigThingEngine::walkInView(Common::Point target, byte facing) {
	// How long the steps of each player are, clockwise from north.
	static const byte strides[][8] = {{11, 28, 48, 28, 11, 28, 48, 28}, {8, 19, 33, 19, 8, 19, 33, 19}};
	if (!running())
		return;
	_walkMap.findPath(_map, _state.position, _zone, target, _walk.waypoints());
	_walk.start(_room, _map, strides[_character], _state.facing, facing);
	while (running() && _walk.active()) {
		if (poll(false))
			_walk.finish(_state.position, _state.facing);
		tick();
	}
	updatePlace();
}

void NextBigThingEngine::walkTo(int x, int y, byte facing) {
	walkInView(Common::Point(x, y), facing);
}

bool NextBigThingEngine::isPlayerCovered() const {
	return _state.room == kParkingLot && _zone == 6;
}

void NextBigThingEngine::drawRoom() {
	_screen.simpleBlitFrom(_background, Common::Rect(_camera.x, _camera.y, _camera.x + kWidth, _camera.y + kHeight), Common::Point());
	if (_state.room == kParkingLot)
		drawParkingLot();
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
