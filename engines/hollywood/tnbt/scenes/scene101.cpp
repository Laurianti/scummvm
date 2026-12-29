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

void NextBigThingEngine::waitForDan() {
	while (running() && (_event || (_dan != kDanWaits && _dan != kDanListens))) {
		poll(false);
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
	if (_state.flags[kChapter1Phase])
		drawAnimation(kHeadlightChunk, _state.flags[kTakenHipFlask] ? 0 : 1);
	// Behind the car the player is also behind Dan.
	drawActor(true);
	if (!_state.flags[kChapter1Phase]) {
		const bool still = _dan == kDanWaits || _dan == kDanListens;
		drawAnimation(kDanChunk, _npcFrame + (still ? face(_speaking && _speaker == TextStore::kDanSpeaker) : 0));
	}
	drawActor(false);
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
		if (_state.flags[kVisitedHall])
			giveTicketsToDan();
		else
			say(7, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::giveTicketsToDan() {
	const RoomInfo::Hotspot &hotspot = _room.hotspots[kDanSpot];
	_held = 0;
	walkInView(hotspot.walkPoint, hotspot.facing);
	_inConversation = true;
	say(7, 1);
	waitForDan(kDanWaits);
	setDan(kDanTurns);
	waitForDan(kDanListens);
	say(7, 2);
	say(7, 3);
	_inConversation = false;
	animate(kTicketsChunk, 1, 12);

	// Dan goes to the party, and the owner of the office leaves his place to follow him.
	const uint kFade = 4000;
	_music.pause(true);
	playMovie("VA07");
	_partyMusic.fadeOut(kFade);
	_partyNoise.fadeOut(kFade);
	_ambience.stop();
	updateAmbience(kFade);
	_music.pause(false);
	_music.fade(0, kMusicVolume, kFade);
	_state.flags[kChapter1Phase] = 1;
	setDan(kDanAway);
	updateParkingLot();
	showGoal(2, TextStore::textId(_room.id, 7, 40));
}

void NextBigThingEngine::quarrelWithDan() {
	// The player has seen the hall, and cannot get to the office without some help.
	const RoomInfo::Hotspot &hotspot = _room.hotspots[kDanSpot];
	placePlayer(hotspot.walkPoint, hotspot.facing);
	hold(kTalkChunk, 34, -1, true);
	setDan(kDanListens);
	_inConversation = true;
	for (uint i = 80; i <= 90; ++i)
		say(0, i);
	_inConversation = false;
	setDan(kDanTurnsBack);
	_state.flags[kQuarrelled] = 1;
	showGoal(2, TextStore::textId(_room.id, 0, 91));
	_animation = -1;
}

void NextBigThingEngine::leanOnCar(bool closer) {
	if (closer) {
		animate(kTalkChunk, 27, 32);
		playFootstep(false);
		playEffect(41, 0.57f);
	} else {
		animate(kTalkChunk, 33, 28);
		playEffect(40, 0.62f, 0.6f);
	}
	hold(kTalkChunk, closer ? 34 : 8, -1, true);
}

void NextBigThingEngine::talkToDan() {
	animate(kTalkChunk, 1, 7);
	playEffect(40, 0.62f, 0.6f);
	hold(kTalkChunk, 8, -1, true);
	_inConversation = true;
	say(90, 0);
	waitForDan(kDanWaits);
	setDan(kDanTurns);
	waitForDan();
	say(91, 0);
	setDan(kDanTurnsBack);
	waitForDan();

	setUpDanDialogue();
	while (running()) {
		const int option = choose();
		if (option < 0) {
			if (_frame == 34)
				leanOnCar(false);
			say(92, 40);
			if (_random.getRandomBit())
				say(93, 40);
			break;
		}
		danReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	animate(kTalkChunk, 7, 1);
	playFootstep(false);
}

void NextBigThingEngine::setUpDanDialogue() {
	const byte *flags = _state.flags;
	_dialogue.clear();
	// What to talk about. The question about the punishment comes out when Dan knows who writes the interviews.
	if (!flags[kThreatenedDan])
		_dialogue.setOption(0, 0, true, 0, 92, 0, 93, 0);
	_dialogue.setOption(0, 1, flags[kThreatenedDan], 1, 92, 3);
	if (!flags[kVisitedVestibule])
		_dialogue.setOption(0, 2, true, 2, 92, 10);
	else if (!flags[kAskedForHelp])
		_dialogue.setOption(0, 6, true, 4, 92, 30, 93, 30);
	else
		_dialogue.setOption(0, 7, true, 4, 92, 32);
	if (!flags[kAccusedDan] && flags[kToldStory])
		_dialogue.setOption(0, 3, true, 3, 92, 15, 93, 15, true, false, 2, 1);
	else if (!flags[kAskedAntifreeze])
		_dialogue.setOption(0, 4, true, 0, 92, 16, 93, 16);
	else
		_dialogue.setOption(0, 5, true, 0, 92, 20, 93, 20);
	if (_random.getRandomBit())
		_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 40, 93, 40);
	else
		_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 40);

	// Why has Dan been punished? There are three guesses each time.
	_dialogue.setOption(1, 0, false, 1, 94, 0, 95, 0);
	_dialogue.setOption(1, 1, false, 1, 94, 1, 95, 1);
	_dialogue.setOption(1, 2, false, 1, 94, 3, 95, 3);
	_dialogue.setOption(1, 3, false, 1, 94, 10, 95, 10);
	_dialogue.setOption(1, 4, false, 1, 94, 11, 95, 11);
	_dialogue.setOption(1, 5, false, 1, 94, 12, 95, 12, true, false, 2, 1);
	_dialogue.setOption(1, 6, false, 1, 94, 13, 95, 13);
	_dialogue.setOption(1, 7, false, 1, 94, 14, 95, 14);
	_dialogue.setOption(1, 8, false, 1, 94, 4, 0, 0, true, true);
	_dialogue.showOptions(1, 3, flags[kAskedFault] ? 9 : 8, _random);
	_dialogue.setOption(1, 19, true, 0, 94, 20, 95, 20);

	// Big Albert.
	_dialogue.setOption(2, 0, true, 2, 94, 30, 95, 30);
	_dialogue.setOption(2, 1, true, 2, 94, 32);
	_dialogue.setOption(2, 2, true, 2, 94, 40, 95, 40);
	_dialogue.setOption(2, 3, true, 2, 94, 42, 95, 42);
	_dialogue.setOption(2, 19, true, 0, 94, 44);

	// Dan has to apologize.
	_dialogue.setOption(3, 0, true, 3, 96, 0, 97, 0, true, false, 2, 2);
	_dialogue.setOption(3, 1, true, 3, 96, 1, 97, 1);
	_dialogue.setOption(3, 2, true, 3, 96, 2, 97, 2);
	_dialogue.setOption(3, 19, true, 0, 96, 3, 97, 3);

	// The boxing match.
	_dialogue.setOption(4, 0, true, 4, 96, 10, 97, 10);
	if (!flags[kAskedPunishment])
		_dialogue.setOption(4, 1, true, 4, 96, 11, 97, 11);
	else
		_dialogue.setOption(4, 2, true, 4, 96, 14, 97, 14, true, false, 2, 1);
	if (flags[kMetEdgar])
		_dialogue.setOption(4, 3, true, 4, 96, 20);
	_dialogue.setOption(4, 19, true, 0, 96, 22);
}

void NextBigThingEngine::danReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 0:
		setDan(kDanTurns);
		say(92, 1);
		say(93, 1);
		say(92, 2);
		setDan(kDanTurnsBack);
		waitForDan();
		_dialogue.showOption(0, 1);
		flags[kThreatenedDan] = 1;
		break;
	case 1:
		if (!flags[kAskedFault]) {
			say(93, 3);
			say(92, 4);
		} else {
			say(93, flags[kAskedFault] == 1 ? 5 : 6);
		}
		if (flags[kAskedFault] < 2)
			++flags[kAskedFault];
		break;
	case 2: {
		const bool needlepoint = flags[kAskedOffice] == 1 || (flags[kAskedOffice] && _random.getRandomBit());
		if (needlepoint) {
			say(93, 12);
		} else {
			setDan(kDanTurns);
			waitForDan();
			say(93, 10);
			if (!flags[kAskedOffice])
				say(93, 11);
			setDan(kDanTurnsBack);
			waitForDan();
		}
		if (flags[kAskedOffice] < 2)
			++flags[kAskedOffice];
		break;
	}
	case 3:
		setDan(kDanTurnsBack);
		leanOnCar(true);
		waitForDan();
		flags[kAccusedDan] = 1;
		break;
	case 4:
		say(92, 17);
		flags[kAskedAntifreeze] = 1;
		break;
	case 6:
		leanOnCar(true);
		say(92, 31);
		say(93, 31);
		leanOnCar(false);
		flags[kAskedForHelp] = 1;
		break;
	case 101:
		setDan(kDanLooksUp);
		waitForDan();
		setDan(kDanTurns);
		waitForDan();
		say(95, 2);
		setDan(kDanTurnsBack);
		waitForDan();
		break;
	case 105:
	case 402:
		setDan(kDanTurnsBack);
		waitForDan();
		if (menu == 4)
			say(97, 13);
		break;
	case 107:
		leanOnCar(true);
		say(94, 15);
		setDan(kDanTurns);
		waitForDan();
		say(95, 15);
		say(95, 16);
		setDan(kDanTurnsBack);
		leanOnCar(false);
		waitForDan();
		break;
	case 108:
		say(94, 5);
		setDan(kDanTurns);
		waitForDan();
		say(95, 5);
		say(94, 6);
		say(95, 6);
		setDan(kDanTurnsBack);
		waitForDan();
		break;
	case 119:
		if (flags[kStoppedGuessing] == 1 || (flags[kStoppedGuessing] == 2 && _random.getRandomNumber(99) < 25))
			say(95, 21);
		if (flags[kStoppedGuessing] < 2)
			++flags[kStoppedGuessing];
		break;
	case 200:
		say(94, 31);
		break;
	case 201: {
		const uint variant = 32 + (flags[kDiscussedMonsters] < 3 ? flags[kDiscussedMonsters]++ : _random.getRandomNumber(2));
		say(95, variant);
		if (variant == 34)
			say(94, 35);
		break;
	}
	case 202:
		say(95, 41);
		break;
	case 203:
		leanOnCar(true);
		say(94, 43);
		say(95, 43);
		leanOnCar(false);
		break;
	case 319:
		leanOnCar(false);
		break;
	case 401:
		say(97, 12);
		say(97, 13);
		flags[kAskedPunishment] = 1;
		break;
	case 403:
		if (!flags[kTakenTickets]) {
			say(97, 20);
			say(96, 21);
		} else {
			setDan(kDanTurns);
			waitForDan();
			say(97, 21);
			setDan(kDanTurnsBack);
			waitForDan();
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::trunkAction(Verb verb) {
	if (verb == kLook) {
		if (_state.flags[kChapter1Phase]) {
			speak(TextStore::textId(0, 5, 1));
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
			take(kCan, 9, 11);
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
	take(kHipFlask, item ? 13 : 12, item ? 1 : 0);
	if (item) {
		// The punch goes from the flask to the can.
		const ItemInfo &info = itemInfo(kCan);
		playMovie("VA00", true, info.firstFrame, info.lastFrame);
		say(13, 2);
		_closeup.free();
		_state.flags[kFilledCan] = 1;
	}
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
