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


#include "hollywood/tnbt/engine.h"

namespace Hollywood {
namespace NextBigThing {

enum { kFirstFlowerChunk = 4, kFirstNoteChunk = 10 };
enum { kFirstFlowerSpot = 1, kExitSpot = 7, kOtherExitSpot };
// Each flower has an instrument. On each side of the screen there can be a note, with its flower, its frame and its place.
enum { kInstruments, kLastBeat = 6, kNotes };
enum { kNoteFlower, kNoteFrame, kNoteX, kNoteY, kNoteSize };
enum { kFlowerRests, kFlowerOpens, kFlowerPlays, kFlowerCloses = 4, kFlowerWilts, kFlowerIsWilted, kFlowerRecovers };

void NextBigThingEngine::enterFlowerpot() {
	static const AnimationState flowerStates[] = {
		{18, 18, 0}, {17, 13, 2}, {0, 11, 2}, {0, 11, 4}, {13, 17, 0}, {19, 26, 6}, {26, 26, 6}, {27, 35, 0}
	};
	for (uint i = 0; i < kInstrumentCount; ++i) {
		_actors[i].setStates(flowerStates);
		_actors[i].set(kFlowerRests);
	}
	_room.hotspots[kOtherExitSpot].name = kExitSpot;
	shuffleInstruments();
}

void NextBigThingEngine::shuffleInstruments() {
	int *instruments = _sceneValues + kInstruments;
	for (uint i = 0; i < kInstrumentCount; ++i)
		instruments[i] = i;
	for (uint i = kInstrumentCount - 1; i; --i)
		SWAP(instruments[i], instruments[_random.getRandomNumber(i)]);
}

bool NextBigThingEngine::playFlowerpotEntrance() {
	if (!_state.flags[kVisitedRoom508])
		say(60, 0);
	_state.flags[kVisitedRoom508] = 1;
	return true;
}

void NextBigThingEngine::drawFlowerpot() {
	for (int i = kInstrumentCount - 1; i >= 0; --i)
		drawAnimation(kFirstFlowerChunk + i, _actors[i].frame());
	for (uint side = 0; side < 2; ++side) {
		const int *note = _sceneValues + kNotes + side * kNoteSize;
		if (note[kNoteFlower])
			drawAnimation(kFirstNoteChunk + note[kNoteFlower] - 1, note[kNoteFrame], 255, Common::Point(note[kNoteX], note[kNoteY]));
	}
}

void NextBigThingEngine::advanceFlowerpot() {
	for (uint i = 0; i < kInstrumentCount; ++i)
		_actors[i].advance();
	int *notes[] = {_sceneValues + kNotes, _sceneValues + kNotes + kNoteSize};
	for (int *note : notes) {
		if (note[kNoteFlower] && ++note[kNoteFrame] > 30)
			note[kNoteFlower] = 0;
	}
	// On the first and on the third beat some of the flowers that play let a note go.
	const int now = beat();
	const bool isStrong = now != _sceneValues[kLastBeat] && now % 2 == 0;
	_sceneValues[kLastBeat] = now;
	for (uint i = 0; isStrong && i < kInstrumentCount; ++i) {
		const int flower = i + 1;
		const bool hasNote = notes[0][kNoteFlower] == flower || notes[1][kNoteFlower] == flower;
		if (_actors[i].state() != kFlowerPlays || hasNote || _random.getRandomBit())
			continue;
		uint side = _random.getRandomBit();
		if (notes[side][kNoteFlower])
			side = !side;
		if (notes[side][kNoteFlower])
			break;
		notes[side][kNoteFlower] = flower;
		notes[side][kNoteFrame] = 0;
		notes[side][kNoteX] = (side ? 1520 : 100) + _random.getRandomNumber(199);
		notes[side][kNoteY] = _random.getRandomNumber(119);
	}
}

void NextBigThingEngine::flowerpotAction(byte spot) {
	byte *flags = _state.flags;
	if (spot >= kExitSpot) {
		stopInstruments();
		enter(kBallroom, 2, _atOnce);
		return;
	}
	const uint flower = spot - kFirstFlowerSpot, instrument = _sceneValues[kInstruments + flower];
	_actors[flower].set(_musics[instrument].isHeard() ? kFlowerCloses : kFlowerOpens);
	switch (switchInstrument(instrument)) {
	case kInstrumentFits:
		if (!flags[kPlayedInstrument508])
			say(61, 1);
		flags[kPlayedInstrument508] = 1;
		break;
	case kInstrumentIsOffBeat:
		wiltFlowers();
		say(61, 3);
		// Now and then Armando explains it.
		if (!(flags[kOffBeatInstruments508] % 5))
			say(61, 5);
		++flags[kOffBeatInstruments508];
		shuffleInstruments();
		break;
	case kInstrumentIsWrong:
		wiltFlowers();
		say(61, flags[kWrongInstruments508] % 5 ? 4 : 2);
		++flags[kWrongInstruments508];
		shuffleInstruments();
		break;
	case kTangoIsReady:
		say(63, 30);
		say(63, 31);
		stopInstruments();
		say(62, 32);
		flags[kTunedOrchestra504] = 1;
		playMovie("VE07");
		showGoal(25, TextStore::textId(_room.texts, 63, 40));
		enter(kBallroom, 2);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::wiltFlowers() {
	wait(3000);
	for (uint i = 0; i < kInstrumentCount; ++i)
		_actors[i].set(kFlowerWilts);
	slowInstruments();
	waitForActor(0, kFlowerIsWilted);
	for (uint i = 0; i < kInstrumentCount; ++i)
		_actors[i].set(kFlowerRecovers);
	startInstruments();
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
