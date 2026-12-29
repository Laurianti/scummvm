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

#include "common/hashmap.h"
#include "common/random.h"
#include "engines/engine.h"
#include "graphics/framelimiter.h"
#include "hollywood/runaway/graphics.h"
#include "hollywood/tnbt/font.h"
#include "hollywood/tnbt/room.h"
#include "hollywood/tnbt/scenes/scene.h"
#include "hollywood/tnbt/text.h"
#include "hollywood/tnbt/walk.h"

namespace Hollywood {
namespace NextBigThing {

class NextBigThingEngine : public Engine {
public:
	explicit NextBigThingEngine(OSystem *system);
	void initializePath(const Common::FSNode &path) override;
	Common::Error run() override;
	bool hasFeature(EngineFeature feature) const override;

private:
	enum { kWidth = 1920, kHeight = 1080, kFrameTime = 80, kCursorSize = 52 };
	enum { kPlayerSize = 1080, kPlayerFrames = 123 };
	enum { kHotspotNames = 99 };

	enum DanState { kDanAway, kDanWaits, kDanGestures, kDanLooksUp, kDanDrinks, kDanTurns, kDanListens, kDanTurnsBack };

	struct State {
		uint room = kParkingLot;
		Common::Point position;
		byte facing = 3;
		byte flags[kFlagCount] = {};
	};

	bool running() const;
	void fail(const char *message);
	bool poll(bool interactive);
	void tick();
	void advanceScene(uint elapsed);

	bool loadInterface();
	Common::U32String hotspotName(byte hotspot) const;
	byte hotspotAt(Common::Point position) const;
	void click();
	void draw();
	void drawHotspotName();

	bool loadRoom(uint id);
	bool loadBackground(uint chunk);
	bool loadCover(uint chunk);
	void enter(uint id, Common::Point position, byte facing);
	void placePlayer(Common::Point position, byte facing);
	void updatePlace();
	void walkTo(int x, int y, byte facing = 0xff);
	void walkInView(Common::Point target, byte facing);
	bool isPlayerCovered() const;
	void drawRoom();

	static bool openArchive(ChunkArchive &archive, const Common::Path &name);
	bool loadPlayer(uint chapter, Character character, uint costume);
	bool loadPlayerFrame(uint facing, uint frame);
	bool loadGraphic(uint chunk);
	void drawAnimation(uint chunk, uint frame);
	void drawPlayer();
	void drawPlayerPart(const RoomGraphic &graphic, RoomGraphic::Part part, Common::Rect bounds);

	void enterParkingLot();
	void setDan(DanState state);
	void advanceDan();
	void drawParkingLot();

	Common::RandomSource _random;
	Graphics::FrameLimiter _limiter;
	ChunkArchive _archive, _sprites;
	Graphics::ManagedSurface _screen, _background, _actor;
	Font _font;
	TextStore _texts;
	RoomInfo _room;
	RoomMap _map;
	WalkMap _walkMap;
	WalkPath _walk;
	Character _character = kLiz;
	uint _spriteBank = 0;
	// Something of the background that hides the player.
	Common::Array<byte> _cover;
	Common::Array<byte> _descriptors;
	Common::HashMap<uint, RoomGraphic> _frames;
	Common::HashMap<uint, RoomGraphic> _graphics;
	State _state;
	Common::Point _camera, _mouse;
	Common::Error _error = Common::kNoError;
	byte _zone = 0, _spot = 0;
	DanState _dan = kDanAway;
	uint _npcFrame = 0, _actorTime = 0;
	uint32 _time = 0;
	bool _busy = false;
};

} // End of namespace NextBigThing
} // End of namespace Hollywood

#endif
