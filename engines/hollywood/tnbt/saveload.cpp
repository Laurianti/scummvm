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

#include "common/stream.h"
#include "graphics/scaler.h"
#include "hollywood/tnbt/engine.h"

namespace Hollywood {
namespace NextBigThing {

static const byte kSaveVersion = 8;

static bool isSaveRoom(uint room) {
	switch (room) {
	case kTheaterBooth:
	case kArmchair:
	case kJungle:
	case kProducersOffice:
		// The player goes there only for a talk.
		return false;
	case kTreeRings:
		// Liz always has a knife in her hand.
		return false;
	default:
		return room != 0;
	}
}

bool NextBigThingEngine::canSaveGameStateCurrently(Common::U32String *) {
	return !_busy && isSaveRoom(_room.id) && !_inventory && !_summary && !_held && !_walk.active();
}

bool NextBigThingEngine::canLoadGameStateCurrently(Common::U32String *) {
	return _choosing || (!_busy && _room.id);
}

bool NextBigThingEngine::copySaveThumbnail(Graphics::Surface &thumbnail) {
	if (!canSaveGameStateCurrently())
		return false;
	drawRoom();
	return createThumbnail(&thumbnail, &_screen);
}

Common::Error NextBigThingEngine::saveGameStream(Common::WriteStream *stream, bool) {
	if (!canSaveGameStateCurrently())
		return Common::kWritingFailed;
	stream->writeByte(kSaveVersion);
	stream->writeUint16LE(_state.room);
	stream->writeSint16LE(_state.position.x);
	stream->writeSint16LE(_state.position.y);
	stream->writeByte(_state.facing);
	stream->writeByte(_state.difficulty);
	stream->write(_state.flags, kFlagCount);
	stream->writeByte(_state.items.size());
	for (byte item : _state.items)
		stream->writeByte(item);
	stream->writeUint16LE(_state.hints);
	stream->writeByte(_state.helpedRooms.size());
	for (uint16 room : _state.helpedRooms)
		stream->writeUint16LE(room);
	_state.statistics.save(*stream);
	for (const Music &music : _musics) {
		stream->writeByte(music.sample());
		stream->writeUint32LE(music.position());
	}
	return stream->err() ? Common::kWritingFailed : Common::kNoError;
}

Common::Error NextBigThingEngine::loadGameStream(Common::SeekableReadStream *stream) {
	if (stream->readByte() != kSaveVersion)
		return Common::kReadingFailed;
	State state;
	state.room = stream->readUint16LE();
	state.position.x = stream->readSint16LE();
	state.position.y = stream->readSint16LE();
	state.facing = stream->readByte();
	state.difficulty = (Difficulty)stream->readByte();
	if (stream->read(state.flags, kFlagCount) != kFlagCount || state.facing > 7 || state.difficulty < kEasy ||
			state.difficulty > kHard)
		return Common::kReadingFailed;
	// A damaged saved game must not end the one that is going on.
	static const byte lastItems[] = {0, kAlienKit, kNoPressPass, kDagger, kSpeech, kCourage, kSteamGun};
	const uint chapter = state.room / 100;
	RoomInfo room;
	if (!chapter || chapter >= ARRAYSIZE(lastItems) || !isSaveRoom(state.room) || !room.load(state.room) ||
			(room.hasPlayer && !Common::Rect(room.width, room.height).contains(state.position)))
		return Common::kReadingFailed;
	// The second dream has other items than the first one.
	const byte lastItem = chapter == 5 && state.room >= kOtherElevatorPanel ? (byte)kDreamJacket : lastItems[chapter];
	for (uint count = stream->readByte(); count; --count) {
		const byte item = stream->readByte();
		if (!item || item > lastItem || Common::find(state.items.begin(), state.items.end(), item) != state.items.end())
			return Common::kReadingFailed;
		state.items.push_back(item);
	}
	state.hints = stream->readUint16LE();
	for (uint count = stream->readByte(); count; --count)
		state.helpedRooms.push_back(stream->readUint16LE());
	state.statistics.load(*stream);
	byte pieces[kMusicCount];
	uint32 positions[kMusicCount];
	for (uint i = 0; i < kMusicCount; ++i) {
		pieces[i] = stream->readByte();
		positions[i] = stream->readUint32LE();
	}
	if (stream->err() || stream->eos())
		return Common::kReadingFailed;
	closeSummary();
	_state = state;
	_held = 0;
	_way = 0;
	// The pictures of the player can be the ones of another chapter.
	_descriptors.clear();
	stopSounds();
	_musics[kLastMusic].stop();
	if (!loadChapter(chapter)) {
		fail("Cannot load a chapter");
		return _error;
	}
	// The music goes on from where it was.
	for (uint i = 0; i < kMusicCount; ++i)
		_musics[i].setPiece(pieces[i], 0, positions[i]);
	if (openRoom(state.room))
		placePlayer(state.position, state.facing);
	_loadedGame = true;
	return _error;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
