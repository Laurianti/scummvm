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
#include "common/events.h"
#include "common/fs.h"
#include "common/system.h"
#include "engines/util.h"
#include "graphics/cursorman.h"
#include "hollywood/tnbt/engine.h"

namespace Hollywood {
namespace NextBigThing {

NextBigThingEngine::NextBigThingEngine(OSystem *system) : Engine(system), _random("tnbt"), _limiter(system, 60) {
}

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

bool NextBigThingEngine::running() const {
	return !shouldQuit() && _error.getCode() == Common::kNoError;
}

void NextBigThingEngine::fail(const char *message) {
	if (_error.getCode() == Common::kNoError)
		_error = Common::Error(Common::kReadingFailed, message);
}

Common::Error NextBigThingEngine::run() {
	const Graphics::PixelFormat format = Graphics::PixelFormat::createFormatRGBA32();
	initGraphics(kWidth, kHeight, &format);
	if (_system->getScreenFormat() != format)
		return Common::kUnsupportedColorMode;
	_limiter.initialize();
	_screen.create(kWidth, kHeight, format);
	_actor.create(kPlayerSize + 2, kPlayerSize + 2, format);
	if (!loadInterface())
		return Common::Error(Common::kReadingFailed, "Cannot load the interface");
	CursorMan.setDefaultArrowCursor();
	_mouse = _eventMan->getMousePos();
	_time = _system->getMillis();
	enter(ConfMan.hasKey("boot_param") ? ConfMan.getInt("boot_param") : kParkingLot, Common::Point(1267, 957), 7);
	while (running()) {
		poll(true);
		if (running())
			tick();
	}
	return _error;
}

bool NextBigThingEngine::poll(bool interactive) {
	Common::Event event;
	bool advance = false;
	while (_eventMan->pollEvent(event)) {
		if (event.type == Common::EVENT_MOUSEMOVE) {
			_mouse = event.mouse;
		} else if (event.type == Common::EVENT_LBUTTONDOWN) {
			_mouse = event.mouse;
			if (interactive)
				click();
			else
				advance = true;
		}
		if (!running())
			break;
	}
	return advance;
}

void NextBigThingEngine::tick() {
	_limiter.startFrame();
	const uint32 now = _system->getMillis();
	advanceScene(MIN<uint32>(now - _time, 100));
	_time = now;
	_spot = _busy ? 0 : hotspotAt(_mouse);
	CursorMan.showMouse(!_busy);
	draw();
	_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, kWidth, kHeight);
	_limiter.delayBeforeSwap();
	_system->updateScreen();
}

void NextBigThingEngine::advanceScene(uint elapsed) {
	if (_walk.active()) {
		_walk.advance(elapsed, _state.position, _state.facing);
		updatePlace();
	}
	for (_actorTime += elapsed; _actorTime >= kFrameTime; _actorTime -= kFrameTime) {
		if (_state.room == kParkingLot)
			advanceDan();
	}
}

bool NextBigThingEngine::loadInterface() {
	ChunkArchive archive;
	return archive.open("RESOURCE.IFZ", 95, true) && _font.load(archive, Font::kSize36) && _texts.load();
}

Common::U32String NextBigThingEngine::hotspotName(byte hotspot) const {
	return _texts.get(_room.id, kHotspotNames, hotspot);
}

byte NextBigThingEngine::hotspotAt(Common::Point position) const {
	return _map.at(RoomMap::kHotspot, position + _camera);
}

void NextBigThingEngine::click() {
	if (_state.room != kParkingLot)
		return;
	_busy = true;
	Common::Point target = _mouse + _camera;
	WalkMap::projectToFloor(_map, Common::Rect(471, 0, 2020, _room.height), target);
	walkInView(target, 0xff);
	_busy = false;
}

void NextBigThingEngine::draw() {
	drawRoom();
	if (!_busy)
		drawHotspotName();
}

void NextBigThingEngine::drawHotspotName() {
	const Common::U32String name = hotspotName(_spot);
	if (name.empty() || _spot >= RoomInfo::kHotspotCount)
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
