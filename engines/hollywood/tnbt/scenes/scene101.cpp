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

enum { kGrassChunk = 4, kCarChunk, kDanChunk, kHeadlightChunk, kTakeChunk, kTicketsChunk, kTrunkChunk, kTrunkLidChunk, kTalkChunk };
enum { kMansionSpot = 1, kDanSpot, kTrunkSpot, kHipFlaskSpot, kHoodSpot, kHeadlightSpot };

void NextBigThingEngine::enterParkingLot() {
	static const WalkTurn turns[] = {
		{1, 1, 3}, {2, 2, 1}, {3, 3, 3}, {4, 4, 3}, {5, 5, 3}, {6, 6, 1},
		{1, 2, 7}, {2, 1, 1}, {2, 3, 5}, {3, 4, 7}, {4, 3, 3}, {4, 5, 7}, {5, 4, 3}, {5, 6, 7}, {6, 5, 5}
	};
	_walkMap.setTurns(turns, ARRAYSIZE(turns));
	if (!loadPlayer(1, kLiz, 1) || !loadCover(kCarChunk)) {
		fail("Cannot load the parking lot");
		return;
	}
	updateParkingLot();
	if (_state.flags[kChapter1Phase]) {
		setDan(kDanAway);
	} else {
		static const DanState states[] = {kDanGestures, kDanLooksUp, kDanDrinks};
		setDan(states[_random.getRandomNumber(2)]);
		_npcFrame += _random.getRandomNumber(23);
	}
}

void NextBigThingEngine::updateParkingLot() {
	// Dan leaves his hip flask on the car. He does not let anybody go to the trunk.
	const bool away = _state.flags[kChapter1Phase] != 0;
	const bool flask = away && !_state.flags[kTakenHipFlask];
	_map.change(RoomMap::kZone, 4, 0);
	_map.change(RoomMap::kHotspot, kDanSpot, away ? 0 : kDanSpot);
	_map.change(RoomMap::kHotspot, kHipFlaskSpot, flask ? kHipFlaskSpot : 0);
	_map.change(RoomMap::kHotspot, kHeadlightSpot, flask ? kHipFlaskSpot : kHoodSpot);
	_room.hotspots[kTrunkSpot].approaches[kUse] = away ? RoomInfo::kWalk : RoomInfo::kTurn;
}

struct DanAnimation {
	byte first, last;
	int8 step;
	byte next;
};

static const DanAnimation kDanAnimations[] = {
	{0, 0, 0, 0}, {24, 24, 0, 1}, {1, 24, 1, 1}, {43, 69, 1, 1}, {71, 99, 1, 1}, {101, 104, 1, 6}, {105, 105, 0, 6}, {104, 101, -1, 1}
};

void NextBigThingEngine::setDan(DanState state) {
	_dan = state;
	_npcFrame = kDanAnimations[state].first;
}

void NextBigThingEngine::waitForDan(DanState state) {
	while (running() && _dan != state) {
		if (poll(false))
			setDan(state);
		tick();
	}
}

void NextBigThingEngine::advanceDan() {
	const DanAnimation &animation = kDanAnimations[_dan];
	if (_dan == kDanWaits) {
		const uint roll = _inConversation ? 0 : _random.getRandomNumber(99);
		if (roll == 1 || roll == 2)
			setDan(kDanDrinks);
		else if (roll >= 3 && roll <= 5)
			setDan(kDanGestures);
		else if (roll == 6)
			setDan(kDanLooksUp);
	} else if (_npcFrame != animation.last) {
		_npcFrame += animation.step;
	} else {
		setDan((DanState)animation.next);
	}
}

void NextBigThingEngine::drawParkingLot() {
	if (_state.flags[kChapter1Phase]) {
		drawAnimation(kHeadlightChunk, _state.flags[kTakenHipFlask] ? 0 : 1);
		drawActor();
	} else {
		// Behind the car the player is also behind Dan.
		const bool behind = _zone == 6;
		if (behind)
			drawActor();
		const bool still = _dan == kDanWaits || _dan == kDanListens;
		drawAnimation(kDanChunk, _npcFrame + (still ? face(_speaking && _speaker == TextStore::kDanSpeaker) : 0));
		if (!behind)
			drawActor();
	}
	drawAnimation(kGrassChunk, 0);
}

void NextBigThingEngine::parkingLotAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kMansionSpot:
		// The mansion is still to do: the player comes back.
		placePlayer(Common::Point(1973, 942), 7);
		walkTo(1797, 926, 5);
		break;
	case kDanSpot:
		danAction(verb, item);
		break;
	case kTrunkSpot:
		trunkAction(verb);
		break;
	case kHipFlaskSpot:
		hipFlaskAction(verb, item);
		break;
	case kHoodSpot:
		hoodAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::danAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(2, _state.flags[kVisitedHall] ? 1 : 0);
		else
			talkToDan();
		break;
	case kTapeRecorder:
	case kPressPass:
		say(4, 0);
		break;
	case kGlasses:
	case kVest:
	case kPigment:
		say(5, 0);
		break;
	case kJacket:
		say(6, 0);
		break;
	case kTickets:
		say(7, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToDan() {
	animate(kTalkChunk, 1, 7);
	playEffect(40, 0.62f, 0.6f);
	hold(kTalkChunk, 8, -1, true);
	_inConversation = true;
	say(90, 0);
	waitForDan(kDanWaits);
	setDan(kDanTurns);
	waitForDan(kDanListens);
	say(91, 0);
	setDan(kDanTurnsBack);
	waitForDan(kDanWaits);
	_inConversation = false;
	animate(kTalkChunk, 7, 1);
	playFootstep(false);
}

void NextBigThingEngine::trunkAction(Verb verb) {
	if (verb == kLook) {
		if (_state.flags[kChapter1Phase]) {
			speak(TextStore::textId(100, 0, 5));
		} else {
			// The player wonders what is in there, until Dan has said that it cannot open it. Then either thing.
			const bool tried = _state.flags[kTriedTrunk] && (!_state.flags[kSeenTrunk] || _random.getRandomBit());
			if (tried)
				_state.flags[kSeenTrunk] = 1;
			say(8, tried ? 1 : 0);
		}
	} else if (_state.flags[kChapter1Phase]) {
		animate(kTrunkChunk, 1, 5, kTrunkLidChunk);
		playEffect(42, 0.32f, 0.7f);
		animate(kTrunkChunk, 6, 13, kTrunkLidChunk);
		hold(kTrunkChunk, 13, kTrunkLidChunk);
		if (_state.flags[kTakenCan]) {
			say(9, 13);
		} else {
			say(9, 10);
			take(kCan);
			say(9, 11);
			if (_state.flags[kTriedTrunk])
				say(9, 12);
			_state.flags[kTakenCan] = 1;
		}
		animate(kTrunkChunk, 12, 7, kTrunkLidChunk);
		playEffect(43, 0.32f, 0.7f);
		animate(kTrunkChunk, 6, 1, kTrunkLidChunk);
	} else if (_state.flags[kTriedTrunk]) {
		say(8, 1);
	} else {
		walkInView(_room.hotspots[kDanSpot].walkPoint, _room.hotspots[kDanSpot].facing);
		_inConversation = true;
		say(9, 0);
		waitForDan(kDanWaits);
		setDan(kDanTurns);
		waitForDan(kDanListens);
		for (uint i = 1; i < 8; ++i)
			say(9, i);
		setDan(kDanTurnsBack);
		_inConversation = false;
		_state.flags[kTriedTrunk] = 1;
	}
}

void NextBigThingEngine::hipFlaskAction(Verb verb, byte item) {
	if (verb == kLook && !item) {
		say(11, 0);
		return;
	}
	if (item)
		say(13, 0);
	animate(kTakeChunk, 1, 6);
	_state.flags[kTakenHipFlask] = 1;
	updateParkingLot();
	take(kHipFlask);
	say(item ? 13 : 12, item ? 1 : 0);
	if (item)
		say(13, 2);
}

void NextBigThingEngine::hoodAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		break;
	case kCan:
		say(_state.flags[kFilledCan] ? 17 : 16, _state.flags[kFilledCan] ? 1 : 0);
		return;
	case kCrank:
		say(17, 0);
		return;
	case kHipFlask:
		say(16, 1);
		return;
	case kCaviar:
		say(19, 0);
		return;
	default:
		return;
	}
	const uint roll = _state.flags[kSeenHood] ? _random.getRandomNumber(99) : 0;
	if (verb == kUse) {
		say(15, _state.flags[kSeenHood] ? roll % 2 : 0);
	} else if (roll >= 50) {
		say(14, 2);
	} else {
		say(14, 0);
		if (roll < 25) {
			wait(160);
			say(14, 1);
		}
		_state.flags[kSeenHood] = 1;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
