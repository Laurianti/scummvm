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
#include "common/events.h"
#include "common/fs.h"
#include "common/memstream.h"
#include "common/system.h"
#include "engines/util.h"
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
	if (!_texts.load() || !loadScene())
		return Common::Error(Common::kReadingFailed, "Cannot load the first scene");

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

bool NextBigThingEngine::loadScene() {
	debugC(1, kDebugScene, "The Next BIG Thing: room 1010");
	return _archive.open("RESOURCE.A01", 13, true) && loadBackground(0) &&
		loadGraphic(4, _foreground) && loadGraphic(8, _liz);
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
	return _background.w >= kWidth && _background.h >= kHeight && _background.format == _screen.format;
}

bool NextBigThingEngine::loadGraphic(uint chunk, RoomGraphic &graphic) {
	return graphic.load(_archive, chunk, RoomGraphic::kWideAnimation);
}

void NextBigThingEngine::processEvents() {
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
		if (event.type == Common::EVENT_LBUTTONDOWN && !_gesture) {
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
	_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, kWidth, kHeight);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
