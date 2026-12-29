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
	kLeftPumpkinsChunk = 6, kRightPumpkinsChunk, kPumpkinChunk, kPumpkinWithGlassesChunk, kGuardChunk, kTakeChunk = 12, kTalkChunk,
	kPartyLightsChunk = 15, kWaiterChunk, kFitzChunk, kGardenerChunk
};
enum {
	kExitSpot = 1, kCoatCheckSpot, kSeatsSpot, kHallwaySpot, kReadingRoomSpot, kPumpkinSpot, kRightGuardSpot, kBallroomSpot, kLeftGuardSpot
};

void NextBigThingEngine::enterVestibule() {
	static const AnimationState guardStates[] = {
		{0, 0, kGuardRests}, {1, 3, kGuardLooksAside}, {4, 4, kGuardTurnsBack}, {3, 1, kGuardRests}, {9, 9, kGuardRests},
		{11, 13, kGuardLooksAhead}, {14, 14, kGuardReturns}, {19, 21, kGuardRests}, {23, 38, kGuardRests}, {40, 72, kGuardRests},
		{74, 76, kGuardListens}, {77, 77, kGuardLeaves}, {76, 74, kGuardRests}, {96, 97, kGuardThreatens},
		{98, 98, kGuardLowersFists}, {97, 96, kGuardListens}
	};
	static const AnimationState waiterStates[] = {{0, 0, 4}, {1, 31, 2}, {32, 32, 3}, {33, 59, 0}, {61, 95, 5}, {96, 96, 6}, {97, 119, 2}};
	static const AnimationState fitzStates[] = {
		{0, 0, kFitzIsAway}, {0, 0, kFitzSmokes}, {1, 24, kFitzSmokes}, {25, 36, kFitzListens}, {37, 37, kFitzPutsPipeBack}, {36, 25, kFitzWaits}
	};
	for (byte zone = 2; zone < 8; ++zone)
		_map.change(RoomMap::kZone, zone, 0);
	for (uint i = 0; i < ARRAYSIZE(_guardWanted); ++i) {
		_actors[kLeftGuard + i].setStates(guardStates);
		_actors[kLeftGuard + i].set(_random.getRandomNumber(kGuardBoxes));
		_guardWanted[i] = kGuardRests;
	}
	_actors[kWaiter].setStates(waiterStates);
	_actors[kWaiter].set(_random.getRandomNumber(ARRAYSIZE(waiterStates) - 1));
	_actors[kFitz].setStates(fitzStates);
	_actors[kFitz].set(_state.flags[kChapter1Phase] ? kFitzIsAway : kFitzSmokes);
	_fitzCalled = false;
	updateVestibule();
}

void NextBigThingEngine::updateVestibule() {
	const byte *flags = _state.flags;
	RoomInfo::Hotspot *spots = _room.hotspots;
	// The player finds out what some of the things are.
	spots[kCoatCheckSpot].nameVariant = flags[kVisitedCoatCheck] ? 1 : 0;
	spots[kReadingRoomSpot].nameVariant = flags[kVisitedReadingRoom] ? 1 : 0;
	spots[kLeftGuardSpot].name = kRightGuardSpot;
	spots[kLeftGuardSpot].nameVariant = spots[kRightGuardSpot].nameVariant = flags[kMetGuards] ? 1 : 0;
	if (flags[kChapter1Phase])
		spots[kSeatsSpot].itemApproaches.clear();
	if (flags[kTakenGlasses])
		spots[kPumpkinSpot].itemApproaches.erase(kAlienKit);
	if (flags[kTriedHallway] == 3) {
		spots[kHallwaySpot].exit = kHallway * 10 + 1;
		spots[kHallwaySpot].approaches[kGo] = RoomInfo::kWalkAway;
		spots[kHallwaySpot].leavesAtOnce = true;
	}
}

bool NextBigThingEngine::playVestibuleEntrance(uint way, bool &atOnce) {
	static const AnimationState gardenerStates[] = {{0, 31, 0}};
	byte &visited = _state.flags[kVisitedVestibule];
	if (way == 1 && !visited) {
		// FitzRandolph stops the player, that is going away.
		const Common::Point door = _room.hotspots[kExitSpot].walkPoint;
		visited = 1;
		_fitzCalled = true;
		placePlayer(door, 0, 2);
		startWalk(Common::Point(door.x, 790), 1);
		for (bool called = false; running() && (_walk.active() || !called);) {
			if (poll(false)) {
				_walk.finish(_state.position, _state.facing);
				_actors[kFitz].set(kFitzListens);
			}
			tick();
			if (!called && _state.position.y < 830 && _actors[kFitz].state() == kFitzListens) {
				called = true;
				startLine(_texts.find(TextStore::textId(_room.id, 0, 10)));
			}
		}
		updatePlace();
		finishSpeech();
		say(0, 11);
		say(0, 12);
		walkInView(_room.hotspots[kSeatsSpot].walkPoint, 0xff);
		_fitzCalled = false;
		enter(kHall, 1);
		return true;
	}
	if (way == 3 && visited == 1) {
		visited = 2;
		placePlayer(Common::Point(1292, 749), 5, 3);
		walkTo(1073, 815, 5);
		say(0, 20);
		enter(kParkingLot, 2);
		return true;
	}
	if (way == 4 && _state.flags[kChapter1Phase] == 2 && visited < 3) {
		visited = 3;
		_actors[kGardener].setStates(gardenerStates);
		_actors[kGardener].set(0);
		atOnce = false;
	}
	return false;
}

void NextBigThingEngine::drawVestibule() {
	const uint turn = _time / kFrameTime;
	const Actor &fitz = _actors[kFitz];
	drawAnimation(kPartyLightsChunk, turn % 37);
	drawAnimation(kLeftPumpkinsChunk, turn % 37);
	drawAnimation(kRightPumpkinsChunk, turn % 49);
	drawAnimation(_state.flags[kTakenGlasses] ? kPumpkinChunk : kPumpkinWithGlassesChunk, turn % 49);
	drawAnimation(kWaiterChunk, _actors[kWaiter].frame());
	if (fitz.state() != kFitzIsAway)
		drawAnimation(kFitzChunk, fitz.frame() + (fitz.state() == kFitzListens ? face(_speaking && !isPlayerTalking()) : 0));
	drawActor(true);
	for (uint i = 0; i < ARRAYSIZE(_guardWanted); ++i) {
		const Actor &guard = _actors[kLeftGuard + i];
		const bool still = guard.state() == kGuardListens || guard.state() == kGuardThreatens;
		drawAnimation(kGuardChunk + i, guard.frame() + (still ? face(_speaking && (_together || !isPlayerTalking())) : 0));
	}
	if (!_actors[kGardener].isAtEnd())
		drawAnimation(kGardenerChunk, _actors[kGardener].frame());
	drawActor(false);
}

void NextBigThingEngine::advanceVestibule() {
	for (uint i = 0; i < ARRAYSIZE(_guardWanted); ++i)
		advanceGuard(i);

	// The robot that serves the drinks stops for a while, here and there.
	static const uint chances[] = {8, 100, 4, 100, 100, 5, 100};
	Actor &waiter = _actors[kWaiter];
	const uint roll = _random.getRandomNumber(99);
	if (waiter.state() == 0 && roll < 4)
		waiter.set(1);
	else if (roll < chances[waiter.state()])
		waiter.advance();

	Actor &fitz = _actors[kFitz];
	if (_fitzCalled && fitz.state() == kFitzWaits)
		fitz.set(kFitzTakesPipe);
	else if (_fitzCalled && fitz.state() == kFitzSmokes && fitz.isAtEnd())
		fitz.set(kFitzWaits);
	else if (!_fitzCalled || fitz.state() != kFitzListens)
		fitz.advance();

	Actor &gardener = _actors[kGardener];
	if (!gardener.isAtEnd()) {
		gardener.advance();
		if (gardener.frame() == 1)
			playEffect(70);
	}
}

void NextBigThingEngine::advanceGuard(uint number) {
	// When it trains it squeaks at each punch.
	static const byte squeaks[][2] = {{40, 44}, {45, 48}, {49, 53}, {55, 59}, {60, 62}, {63, 66}, {68, 72}};
	Actor &guard = _actors[kLeftGuard + number];
	const byte state = guard.state(), wanted = _guardWanted[number];
	const uint frame = guard.frame();
	switch (state) {
	case kGuardRests:
		if (wanted) {
			moveGuard(number, kGuardTurns);
			playEffect(74 + number, number ? 0.72f : 0.28f, 0.6f);
		} else if (!guard.isPaused()) {
			const Common::Point eyes = _room.hotspots[number ? kRightGuardSpot : kLeftGuardSpot].turnPoint;
			const uint roll = _random.getRandomNumber(99);
			if (roll < 60)
				moveGuard(number, roll < 20 ? kGuardTurnsAhead : roll < 40 ? kGuardTurnsAside : kGuardBounces);
			else if (ABS(_state.position.x - eyes.x) + ABS(_state.position.y - eyes.y) < 300)
				moveGuard(number, kGuardBoxes);
		}
		break;
	case kGuardLooksAside:
		if (wanted)
			moveGuard(number, kGuardStartles);
		else if (!guard.isPaused())
			moveGuard(number, kGuardTurnsBack);
		break;
	case kGuardLooksAhead:
		if (wanted || !guard.isPaused())
			moveGuard(number, kGuardReturns);
		break;
	case kGuardListens:
		if (wanted != kGuardListens)
			moveGuard(number, wanted ? kGuardRaisesFists : kGuardLeaves);
		break;
	case kGuardThreatens:
		if (wanted != kGuardThreatens)
			moveGuard(number, kGuardLowersFists);
		break;
	case kGuardBounces:
		if (frame == 23 || frame == 32)
			playEffect(_ownEffects[number], 73, number ? 0.72f : 0.28f, 0.6f);
		if (guard.isAtEnd() && !wanted && _random.getRandomBit()) {
			guard.set(kGuardBounces);
			break;
		}
		// fall through
	default:
		if (state == kGuardBoxes) {
			for (const auto &squeak : squeaks) {
				if (frame == squeak[0])
					playEffect(_ownEffects[number], 71 + number, number ? 0.72f : 0.28f, 0.6f);
				else if (frame == squeak[1])
					_ownEffects[number].stop();
			}
		}
		guard.advance();
		if (guard.state() != state)
			moveGuard(number, guard.state());
		break;
	}
}

void NextBigThingEngine::moveGuard(uint number, byte state) {
	Actor &guard = _actors[kLeftGuard + number];
	guard.set(state);
	switch (state) {
	case kGuardRests:
	case kGuardLooksAside:
		guard.pause(30 + _random.getRandomNumber(89));
		// fall through
	case kGuardListens:
	case kGuardThreatens:
		_ownEffects[number].stop();
		break;
	case kGuardStartles:
	case kGuardBounces:
	case kGuardBoxes:
		break;
	default:
		playEffect(_ownEffects[number], 71 + number, number ? 0.72f : 0.28f, 0.6f);
		break;
	}
}

bool NextBigThingEngine::isGuardStill() const {
	return _actors[kLeftGuard + _guard].state() == _guardWanted[_guard];
}

void NextBigThingEngine::vestibuleAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kSeatsSpot:
		say(item == kTapeRecorder ? 4 : item == kPressPass ? 5 : 6, 0);
		break;
	case kHallwaySpot:
		if (!_state.flags[kChapter1Phase]) {
			say(7, nextLine(kTriedHallway, 2));
		} else {
			say(7, 2);
			walkInView(_room.hotspots[spot].walkPoint, 0xff);
			_state.flags[kTriedHallway] = 3;
			enter(kHallway, 1);
		}
		break;
	case kPumpkinSpot:
		pumpkinAction(verb, item);
		break;
	case kLeftGuardSpot:
	case kRightGuardSpot:
		guardAction(spot == kRightGuardSpot ? 1 : 0, verb, item);
		break;
	case kBallroomSpot:
		ballroomAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::pumpkinAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const RoomInfo::Hotspot &pumpkin = _room.hotspots[kPumpkinSpot];
	const bool half = _random.getRandomBit();
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kTakenGlasses]) {
				say(9, 0);
			} else if (flags[kTakenJacket] && (!flags[kSeenPumpkin] || half)) {
				flags[kSeenPumpkin] = 1;
				say(9, 1);
			} else {
				say(9, 2);
			}
		} else if (!flags[kTakenGlasses]) {
			walkInView(pumpkin.walkPoint, pumpkin.facing);
			animate(kTakeChunk, 1, 6);
			take(kGlasses, 10, 0);
			flags[kTakenGlasses] = 1;
			updateVestibule();
		} else {
			walkInView(_state.position, WalkPath::facingTo(_state.position, pumpkin.turnPoint, false));
			if (flags[kTakenHipFlask] && (!flags[kTriedPumpkin] || half)) {
				flags[kTriedPumpkin] = 1;
				say(10, 2);
			} else {
				say(10, 1);
			}
		}
		break;
	case kAlienKit:
		say(33, 0);
		walkInView(pumpkin.walkPoint, pumpkin.facing);
		animate(kTakeChunk, 1, 6);
		take(kGlasses, 33, 1);
		addToKit(kAddedGlasses);
		flags[kTakenGlasses] = 1;
		updateVestibule();
		break;
	case kTapeRecorder:
		say(11, 0);
		break;
	case kGlasses:
		say(12, 0);
		break;
	case kVest:
	case kJacket:
		say(13, 0);
		break;
	case kCaviar:
		say(15, 0);
		break;
	default:
		say(14, 0);
		break;
	}
}

void NextBigThingEngine::ballroomAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const uint phase = flags[kChapter1Phase], roll = _random.getRandomNumber(99);
	switch (item) {
	case kPressPass:
		say(30, 0);
		return;
	case kHipFlask:
		say(31, 0);
		return;
	case kTapeRecorder:
		say(32, 0);
		return;
	default:
		break;
	}
	if (verb == kLook) {
		byte &seen = flags[kSeenBallroom];
		if (seen < (phase ? 3 : 1)) {
			// The player also says something about who is still there.
			if (!phase || seen < 2)
				say(28, phase ? 2 : 0);
			say(28, phase ? 3 : 1);
			seen = phase ? 3 : 1;
		} else {
			say(28, _random.getRandomNumber(phase ? 3 : 1));
		}
	} else if (!flags[kSeenBallroom]) {
		say(28, 0);
		say(29, 0);
	} else if (!phase) {
		say(29, roll < 50 ? 0 : 1);
	} else {
		say(29, !flags[kTriedBallroom] || roll >= 50 ? 2 : roll < 25 ? 0 : 1);
		flags[kTriedBallroom] = 1;
	}
}

void NextBigThingEngine::guardAction(uint number, Verb verb, byte item) {
	byte *flags = _state.flags;
	const RoomInfo::Hotspot &spot = _room.hotspots[number ? kRightGuardSpot : kLeftGuardSpot];
	const bool often = _random.getRandomNumber(99) < 25;
	switch (item) {
	case kNoItem:
		if (verb == kTalk) {
			talkToGuard(number);
		} else if (!flags[kMetGuards]) {
			say(16, nextLine(kSeenGuards, 2));
		} else if (!flags[kProvokedGuard + number]) {
			say(16, 2);
		} else {
			say(16, 3);
			if (_random.getRandomBit())
				say(16, 4);
		}
		break;
	case kTapeRecorder:
		inventoryLine(50, _random.getRandomBit());
		break;
	case kPressPass:
		if (!flags[kMetGuards]) {
			speak(TextStore::textId(0, 7, 0));
		} else if (!flags[kShownPass] || often) {
			flags[kShownPass] = 1;
			walkInView(spot.walkPoint, spot.facing);
			callGuard(number, 19, 1);
			// The player already knows the answer.
			sayTogether(19, 0, 19, 2);
			leaveGuard();
		} else {
			say(19, 0);
		}
		break;
	case kCan:
		if (!flags[kOfferedOil] || often) {
			flags[kOfferedOil] = 1;
			walkInView(spot.walkPoint, spot.facing);
			callGuard(number, 20, 0);
			say(19, 2);
			animate(kTalkChunk + number, 28, 30);
			walkInView(_state.position, _state.facing == 7 ? 3 : 5);
			say(20, 1);
			say(19, 2);
			_guardWanted[number] = kGuardRests;
			say(20, 2);
		} else {
			say(19, 0);
		}
		break;
	default:
		callGuard(number, 21, nextLine(kOfferedThings, 3));
		say(19, 2);
		leaveGuard();
		break;
	}
}

void NextBigThingEngine::callGuard(uint number, uint row, uint variant) {
	_guard = number;
	animate(kTalkChunk + number, 1, 8);
	hold(kTalkChunk + number, 8, -1, true);
	_guardWanted[number] = kGuardListens;
	say(row, variant);
	waitForActor(kLeftGuard + number, kGuardListens);
}

void NextBigThingEngine::leaveGuard() {
	_guardWanted[_guard] = kGuardRests;
	animate(kTalkChunk + _guard, 28, 30);
}

void NextBigThingEngine::talkToGuard(uint number) {
	byte &met = _state.flags[kMetGuards];
	const bool known = met == 3 || met == number + 1;
	setUpGuardDialogue();
	_guardWanted[number] = kGuardListens;
	callGuard(number, 90, !met ? 0 : known ? 12 : 10);
	_inConversation = true;
	if (!known) {
		say(91, 0);
		say(91, 1);
		say(90, met ? 11 : 1);
	}
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 10);
			say(19, 2);
			break;
		}
		guardReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	met |= number + 1;
	updateVestibule();
	leaveGuard();
}

void NextBigThingEngine::setUpGuardDialogue() {
	const byte *flags = _state.flags;
	const uint kQuestions = 9, kBlanks = 6;
	bool shown[kQuestions] = {};
	if (!flags[kMetGuards]) {
		shown[0] = shown[1] = shown[2] = true;
	} else {
		uint count = 0;
		if (!flags[kAskedStairs] || !flags[kToldStory]) {
			shown[flags[kAskedStairs] ? kBlanks : 1] = true;
			++count;
		}
		// The other ones come by chance. Later on the same one can come out again, and then there are less of them.
		while (count < 3) {
			const uint question = _random.getRandomNumber(kQuestions - 1);
			if (flags[kAskedStairs] || (question != kBlanks && !shown[question])) {
				shown[question] = true;
				++count;
			}
		}
	}
	_dialogue.clear();
	_dialogue.setOption(0, 0, shown[0], 0, 92, 0, 91, 0, true, false, 4, 1);
	_dialogue.setOption(0, 1, shown[1], 0, 92, 1, 93, 1, true, false, 4, 2);
	_dialogue.setOption(0, 2, shown[2], 0, 92, 2, 19, 2, true, false, 4, 1);
	_dialogue.setOption(0, 3, shown[3], 0, 92, 3, 91, 0, true, false, 4, 1);
	_dialogue.setOption(0, 4, shown[4], 0, 92, 4, 19, 2, true, false, 4, 1);
	_dialogue.setOption(0, 5, shown[5], 0, 92, 5, 19, 2, true, false, 4, 1);
	_dialogue.setOption(0, kBlanks, shown[kBlanks], 1, 92, 6);
	_dialogue.setOption(0, 7, shown[7], 0, 92, 7, 91, 0, true, false, 4, 1);
	_dialogue.setOption(0, 8, shown[8], 0, 92, 8, 19, 2, true, false, 4, 1);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 10, 19, 2, true, false, 4, 1);

	// The guard fills in the blanks.
	_dialogue.setOption(1, 0, true, 0, 94, 0, 91, 0, true, false, 4, 1);
	_dialogue.setOption(1, 1, true, 0, 94, 5, 19, 2, true, false, 4, 1);
	_dialogue.setOption(1, 2, true, 0, 94, 11);
}

void NextBigThingEngine::guardReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 1:
		flags[kAskedStairs] = 1;
		flags[kProvokedGuard + _guard] = 1;
		_guardWanted[_guard] = kGuardListens;
		break;
	case 3:
		flags[kProvokedGuard + _guard] = 1;
		break;
	case 8:
		say(92, 9);
		say(93, 9);
		break;
	case 100:
		say(94, 1);
		say(19, 2);
		say(94, 2);
		say(91, 0);
		say(94, 3);
		say(19, 2);
		say(94, 4);
		say(93, 1);
		break;
	case 101:
		say(94, 6);
		say(91, 0);
		say(94, 10);
		_guardWanted[_guard] = kGuardThreatens;
		waitForActors();
		say(93, 1);
		_guardWanted[_guard] = kGuardListens;
		flags[kToldStory] = 1;
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
