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
#include "hollywood/tnbt/font.h"
#include "hollywood/tnbt/room.h"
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
	enum { kWidth = 1920, kHeight = 1080, kFrameTime = 80, kCursorSize = 52 };
	enum { kParkingLot = 101 };
	enum { kHotspotNames = 99 };

	bool loadInterface();
	bool loadRoom(uint room);
	Common::U32String hotspotName(byte hotspot) const;
	bool loadBackground(uint chunk);
	bool loadMask(uint chunk);
	byte hotspotAt(Common::Point position) const;
	bool loadGraphic(uint chunk, RoomGraphic &graphic);
	void processEvents();
	void draw();
	void drawHotspotName();

	ChunkArchive _archive;
	Graphics::ManagedSurface _screen;
	Graphics::ManagedSurface _background;
	// Each pixel of the mask is an area. The maps give the walking zone, hotspot, depth and lighting of the areas.
	Common::Array<uint16> _mask;
	Common::Array<byte> _maps;
	Font _font;
	RoomInfo _room;
	TextStore _texts;
	RoomGraphic _liz;
	RoomGraphic _foreground;
	uint32 _gestureStart = 0;
	bool _gesture = false;
	Common::Point _mouse;
	byte _hotspot = 0;
};

} // End of namespace NextBigThing
} // End of namespace Hollywood

#endif
