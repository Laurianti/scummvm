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

#ifndef HOLLYWOOD_TNBT_ENGINE_H
#define HOLLYWOOD_TNBT_ENGINE_H

#include "engines/engine.h"
#include "hollywood/runaway/graphics.h"
#include "hollywood/tnbt/text.h"

namespace Hollywood {
namespace NextBigThing {

class NextBigThingEngine : public Engine {
public:
	explicit NextBigThingEngine(OSystem *system) : Engine(system) {}
	void initializePath(const Common::FSNode &path) override;
	Common::Error run() override;
	bool hasFeature(EngineFeature feature) const override;

private:
	enum { kWidth = 1920, kHeight = 1080, kFrameTime = 80 };

	bool loadScene();
	bool loadBackground(uint chunk);
	bool loadGraphic(uint chunk, RoomGraphic &graphic);
	void processEvents();
	void draw();

	ChunkArchive _archive;
	Graphics::ManagedSurface _screen;
	Graphics::ManagedSurface _background;
	TextStore _texts;
	RoomGraphic _liz;
	RoomGraphic _foreground;
	uint32 _gestureStart = 0;
	bool _gesture = false;
};

} // End of namespace NextBigThing
} // End of namespace Hollywood

#endif
