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

enum {
	kElevatorChunk = 4, kTakeButtonChunk, kTakeNotebookChunk, kKnockChunk, kOtherLizChunk = 9, kNoNotebookChunk, kNoButtonChunk,
	kGlassChunk
};
enum { kElevatorSpot = 1, kOtherLizSpot, kCactusSpot, kTableSpot, kFirstBoxSpot, kLastBoxSpot = 30 };
// The lines of each box have the number of its own name.
enum { kFirstBoxRow = 17 };
enum { kOtherLizGesture };
enum { kOtherLiz };
enum { kReads = 1, kTurnsPage, kLooksUp, kLooksAhead };

void NextBigThingEngine::enterFilmSet() {
	static const AnimationState otherLizStates[] = {
		{0, 0, 0}, {1, 44, 0}, {46, 54, 0}, {56, 59, kLooksAhead}, {60, 60, 5}, {59, 56, 0}
	};
	setUpElevator();
	_actors[kOtherLiz].setStates(otherLizStates);
	for (byte zone = 2; zone <= 4; ++zone)
		_map.change(RoomMap::kZone, zone, 0);
	_room.hotspots[kOtherLizSpot].nameVariant = _state.flags[kTookCactusButton507];
	for (byte spot = kFirstBoxSpot; spot <= kLastBoxSpot; ++spot)
		nameBox(spot);
}

bool NextBigThingEngine::playFilmSetEntrance(bool atOnce) {
	comeFromElevator(atOnce);
	if (_state.flags[kVisitedRoom507])
		return true;
	playMusic(kFilmSetMusic, 3, kMusicVolume);
	say(0, 0);
	wait(160);
	say(0, 1);
	walkTo(1142, 945, 1);
	animate(kKnockChunk, 1, 9);
	playMovie("VE18");
	placePlayer(_room.hotspots[kOtherLizSpot].walkPoint, _room.hotspots[kOtherLizSpot].facing);
	say(0, 3);
	_state.flags[kVisitedRoom507] = 1;
	return true;
}

void NextBigThingEngine::drawFilmSet() {
	Actor &liz = _actors[kOtherLiz];
	if (_state.flags[kTookNotebook507])
		drawAnimation(kNoNotebookChunk, 0);
	if (_state.flags[kTookCactusButton507])
		drawAnimation(kNoButtonChunk, 0);
	drawActor(true);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawAnimation(kOtherLizChunk, liz.frame() + (liz.state() == kLooksAhead && isBlinking()));
	drawAnimation(kGlassChunk, 0);
	drawActor(false);
}

void NextBigThingEngine::advanceFilmSet() {
	Actor &liz = _actors[kOtherLiz];
	if (!liz.state()) {
		// She reads, looks up, and once in ten times she turns the page.
		const uint gesture = _sceneValues[kOtherLizGesture] = (_sceneValues[kOtherLizGesture] + 1) % 10;
		liz.set(gesture == 8 ? kTurnsPage : gesture % 2 ? kReads : kLooksUp);
		liz.pause(30 + _random.getRandomNumber(39));
	} else if (liz.state() != kLooksAhead || !liz.isPaused()) {
		liz.advance();
	}
	advanceElevator();
}

void NextBigThingEngine::filmSetAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kElevatorSpot:
		takeElevator();
		break;
	case kOtherLizSpot:
		if (item)
			say(4, nextLine(kUsedItemWithMe507, 3));
		else if (verb == kLook)
			say(2, _state.flags[kTookCactusButton507] ? 1 + nextLine(kSeenMe507, 3) : 0);
		else
			say(3, nextLine(kTalkedToMe507, 2));
		break;
	case kCactusSpot:
		cactusAction(verb, item);
		break;
	case kTableSpot:
		filmSetTableAction(verb, item);
		break;
	default:
		boxAction(spot, verb);
		break;
	}
}

void NextBigThingEngine::cactusAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(5, nextLine(kSeenCactus507, 2));
		} else if (!flags[kTookCactusButton507]) {
			say(6, 0);
			walkToSpot(kCactusSpot);
			animate(kTakeButtonChunk, 1, 8);
			flags[kTookCactusButton507] = 1;
			_room.hotspots[kOtherLizSpot].nameVariant = 1;
			take(kCactusButton, 6, 1);
			turnPlayer(3);
			say(6, 2);
		} else {
			say(6, 3 + nextLine(kUsedCactus507, 2));
		}
		break;
	case kSewingKit:
		say(7, 0);
		break;
	case kShowerhead:
		say(9, 0);
		break;
	case kHelmet:
		say(10, 0);
		break;
	case kJuicer:
		say(11, 0);
		break;
	default:
		say(8, 0);
		break;
	}
}

void NextBigThingEngine::filmSetTableAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	if (item) {
		if (!flags[kUsedItemWithTable507] || _random.getRandomNumber(99) < 25)
			say(14, 0);
		else
			refuseAloud();
		flags[kUsedItemWithTable507] = 1;
	} else if (verb == kLook) {
		say(12, nextLine(kSeenTable507, 3));
	} else if (!flags[kTookNotebook507]) {
		say(13, 0);
		walkToSpot(kTableSpot);
		say(13, 1);
		animate(kTakeNotebookChunk, 1, 8);
		flags[kTookNotebook507] = 1;
		take(kDreamNotebook, 13, 2);
	} else {
		say(13, 3 + nextLine(kUsedTable507, 3));
	}
}

void NextBigThingEngine::boxAction(byte spot, Verb verb) {
	// Liz knows what there is in every box, and each time she thinks of something else. The box takes its name from that.
	byte *flags = _state.flags, &thought = flags[kBox507 + spot - kFirstBoxSpot];
	const bool first = !flags[kExplainedBoxes507];
	flags[kExplainedBoxes507] = 1;
	if (first) {
		say(15, 0);
		wait(160);
		say(15, verb == kLook ? 1 : 2);
	}
	if (verb == kLook) {
		say(kFirstBoxRow + spot - kFirstBoxSpot, thought);
		thought = (thought + 1) % 6;
		nameBox(spot);
	} else if (!first) {
		const uint line = nextLine(kUsedBoxes507, 10);
		if (line < 9)
			say(16, line);
		else
			speak(TextStore::textId(0, 5, 1));
	}
}

void NextBigThingEngine::nameBox(byte spot) {
	const byte thought = _state.flags[kBox507 + spot - kFirstBoxSpot];
	_room.hotspots[spot].name = thought ? kFirstBoxRow + spot - kFirstBoxSpot : (uint)kFirstBoxSpot;
	_room.hotspots[spot].nameVariant = thought ? thought - 1 : 0;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
