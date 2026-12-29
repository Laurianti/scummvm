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
	if (chapter() != id / 100 || !_state.position.x)
		_audio.loadVoices(id / 100);
	_state.room = id;
	_npcFrame = _actorTime = 0;
	_animation = _companion = -1;
	_inConversation = false;
	_spot = 0;
	placePlayer(position, facing);
	updateAmbience();
	if (id == kParkingLot)
		enterParkingLot();
}

void NextBigThingEngine::placePlayer(Common::Point position, byte facing) {
	_state.position = position;
	_state.facing = facing;
	_walk.reset(position);
	_idleFrame = _idleTime = 0;
	updatePlace();
}

void NextBigThingEngine::updatePlace() {
	// Between two zones the player is still in the last one.
	if (const byte zone = _map.firstZone(_state.position))
		_zone = zone;
	_camera = _room.camera(_state.position);
}

void NextBigThingEngine::walkInView(Common::Point target, byte facing, bool stop) {
	// How long the steps of each player are, clockwise from north.
	static const byte strides[][8] = {{11, 28, 48, 28, 11, 28, 48, 28}, {8, 19, 33, 19, 8, 19, 33, 19}};
	if (!running())
		return;
	_walkMap.findPath(_map, _state.position, _zone, target, _walk.waypoints());
	_walk.start(_room, _map, strides[_character], _state.facing, facing, stop);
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

void NextBigThingEngine::turnTo(Common::Point target) {
	walkInView(_state.position, WalkPath::facingTo(_state.position, target, false));
}

void NextBigThingEngine::animate(uint chunk, uint first, int last, int companion) {
	if (!running())
		return;
	if (!loadGraphic(chunk) || (companion >= 0 && !loadGraphic(companion))) {
		fail("Cannot read an animation");
		return;
	}
	const int end = last < 0 ? (int)_graphics[chunk].frameCount() - 1 : last;
	const bool reverse = (int)first > end;
	const uint length = reverse ? first - end : end - first;
	const uint32 start = _system->getMillis();
	while (running()) {
		const uint elapsed = (_system->getMillis() - start) / kFrameTime;
		if (poll(false) || elapsed > length)
			break;
		hold(chunk, reverse ? first - elapsed : first + elapsed, companion);
		tick();
	}
	_animation = _companion = -1;
}

void NextBigThingEngine::hold(uint chunk, uint frame, int companion, bool talks) {
	_animation = chunk;
	_companion = companion;
	_frame = frame;
	_animationTalks = talks;
}

bool NextBigThingEngine::hasItem(byte item) const {
	for (byte id : _state.items) {
		if (id == item)
			return true;
	}
	return false;
}

void NextBigThingEngine::take(byte item) {
	if (!hasItem(item))
		_state.items.push_back(item);
}

void NextBigThingEngine::doAction(byte spot, Verb verb) {
	const byte item = _held;
	_held = 0;
	const RoomInfo::Hotspot &hotspot = _room.hotspots[spot];
	switch (item ? hotspot.itemApproaches.getValOrDefault(item, RoomInfo::kTurn) : hotspot.approaches[verb]) {
	case RoomInfo::kWalk:
		walkInView(hotspot.walkPoint, hotspot.facing);
		break;
	case RoomInfo::kWalkAway:
		walkInView(hotspot.walkPoint, 0xff, false);
		break;
	default:
		turnTo(hotspot.turnPoint);
		break;
	}
	if (_state.room == kParkingLot)
		parkingLotAction(spot, verb, item);
}

bool NextBigThingEngine::isPlayerCovered() const {
	return _state.room == kParkingLot && _zone == 6;
}

void NextBigThingEngine::drawRoom() {
	_screen.simpleBlitFrom(_background, Common::Rect(_camera.x, _camera.y, _camera.x + kWidth, _camera.y + kHeight), Common::Point());
	if (_state.room == kParkingLot)
		drawParkingLot();
}

void NextBigThingEngine::drawActor() {
	if (_animation < 0) {
		drawPlayer();
		return;
	}
	if (_companion >= 0)
		drawAnimation(_companion, _frame);
	drawAnimation(_animation, _frame + (_animationTalks ? face(isPlayerTalking()) : 0));
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
