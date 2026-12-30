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

enum { kElevatorChunk = 4, kOtherLizChunk, kLizChunk, kSearchToolsChunk, kSearchBagChunk, kBagChunk };
// After the last box there is the moment when the other Liz comes back, that is an action too.
enum {
	kElevatorSpot = 1, kOtherLizSpot, kCactusSpot, kTableSpot, kFirstBoxSpot, kToolsSpot = 14, kBagSpot, kPaperBoxSpot,
	kLastBoxSpot = 30, kOtherLizReturns
};
enum { kOtherLizCalled, kOtherLizGesture, kStepsToReturn };
enum { kOtherLiz, kTalkingLiz };
enum { kOtherLizSpeaker = 35 };

// The other Liz reads her script, turns to Liz when she speaks to her, and goes away to look for some makeup.
enum {
	kHoldsScript, kReads, kTurnsPage, kLooksUp, kLooksAhead, kLooksDown, kTurnsToLiz, kLooksAtLiz, kTurnsToScript, kGoesAway,
	kIsAway, kComesBack
};
// While they talk Liz stands in three ways.
enum {
	kLizIsSilent, kLizComesNearer, kLizStands, kLizDrawsBack, kLizRaisesHand, kLizHasHandOnHip, kLizLowersHand,
	kLizTurnsAside, kLizStandsAside, kLizTurnsAhead
};
enum { kClosedBag = 8 };

void NextBigThingEngine::enterOtherFilmSet() {
	static const AnimationState otherLizStates[] = {
		{0, 0, 0}, {1, 43, 0}, {45, 54, 0}, {55, 58, 4}, {59, 59, 4}, {58, 55, 0}, {79, 82, 7}, {83, 83, 7}, {82, 79, 0},
		{103, 140, 10}, {140, 140, 10}, {142, 181, 0}
	};
	static const AnimationState lizStates[] = {
		{0, 0, 0}, {0, 2, 2}, {3, 3, 2}, {2, 0, 0}, {22, 24, 5}, {25, 25, 5}, {63, 65, 2}, {67, 72, 8}, {73, 73, 8}, {111, 113, 2}
	};
	setUpElevator();
	_actors[kOtherLiz].setStates(otherLizStates);
	_actors[kTalkingLiz].setStates(lizStates);
	if (_state.flags[kOtherLizIsOut517])
		waitForOtherLiz();
	_map.change(RoomMap::kZone, 4, 0);
	_map.change(RoomMap::kZone, 5, 0);
	// The names are in another order.
	RoomInfo::Hotspot *hotspots = _room.hotspots;
	hotspots[kToolsSpot].name = kCactusSpot;
	hotspots[kBagSpot].name = kTableSpot;
	hotspots[kCactusSpot].name = kFirstBoxSpot;
	hotspots[kTableSpot].name = kFirstBoxSpot + 1;
	for (uint spot = kFirstBoxSpot; spot < kLastBoxSpot; ++spot) {
		if (spot != kToolsSpot && spot != kBagSpot)
			hotspots[spot].name = spot + 12;
	}
	updateOtherFilmSet();
}

void NextBigThingEngine::updateOtherFilmSet() {
	// Liz does not leave while the other one is out.
	const bool alone = _state.flags[kOtherLizIsOut517];
	RoomInfo::Hotspot &elevator = _room.hotspots[kElevatorSpot];
	_map.change(RoomMap::kHotspot, kOtherLizSpot, alone ? 0 : kOtherLizSpot);
	elevator.leavesAtOnce = !alone;
	elevator.approaches[kGo] = alone ? RoomInfo::kTurn : RoomInfo::kWalk;
}

void NextBigThingEngine::waitForOtherLiz() {
	// She comes back after ten seconds.
	_actors[kOtherLiz].set(kIsAway);
	_sceneValues[kStepsToReturn] = 10000 / kFrameTime;
}

bool NextBigThingEngine::playOtherFilmSetEntrance(uint way, bool atOnce) {
	// They look at each other for a while before they find something to say.
	static const uint16 pauses[][2] = {
		{500, 1000}, {1000, 1000}, {1000, 1500}, {1000, 1000}, {500, 500}, {0, 500}, {500, 500}, {0, 0}
	};
	Actor &otherLiz = _actors[kOtherLiz];
	if (way == 1) {
		comeFromElevator(atOnce);
		return true;
	}
	// The second part of the dream starts here.
	_state.flags[kVisitedRoom517] = 1;
	playMovie("VE51");
	placePlayer(Common::Point(915, 945), 7);
	say(0, 3);
	wait(160);
	say(0, 4);
	walkToSpot(kOtherLizSpot);
	meetOtherLiz();
	for (uint i = 0; i < ARRAYSIZE(pauses); ++i) {
		say(90, i);
		wait(pauses[i][0]);
		if (i < 2)
			waitForActor(kOtherLiz, i ? kLooksAtLiz : kHoldsScript);
		say(91, i);
		if (!i)
			otherLiz.set(kTurnsToLiz);
		wait(pauses[i][1]);
	}
	showGoal(28, TextStore::textId(_room.id, 91, 10));
	_actors[kTalkingLiz].set(kLizIsSilent);
	_animation = -1;
	otherLiz.set(kHoldsScript);
	_sceneValues[kOtherLizCalled] = 0;
	return true;
}

void NextBigThingEngine::drawOtherFilmSet() {
	const Actor &otherLiz = _actors[kOtherLiz];
	const bool talks = _speaking && _speaker == kOtherLizSpeaker;
	uint frame = otherLiz.frame();
	if (otherLiz.state() == kHoldsScript)
		frame = 60 + face(talks);
	else if (otherLiz.state() == kLooksAtLiz)
		frame += face(talks);
	else if (otherLiz.state() == kLooksAhead && isBlinking())
		frame = 78;
	drawActor(true);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawAnimation(kOtherLizChunk, frame);
	drawAnimation(kBagChunk, _animation == kSearchBagChunk ? MAX<uint>(_frame, kClosedBag) : (uint)kClosedBag);
	drawActor(false);
}

void NextBigThingEngine::advanceOtherFilmSet() {
	advanceElevator(0.82f);
	advanceOtherLiz();
	advanceTalkingLiz();
	if (_state.flags[kOtherLizIsOut517] && !_busy && !_action.spot && --_sceneValues[kStepsToReturn] <= 0)
		_action.spot = kOtherLizReturns;
}

void NextBigThingEngine::advanceOtherLiz() {
	static const struct {
		byte frame, sample;
		float side;
	} steps[] = {
		{110, 0, 0.2f}, {111, 151, 0.2f}, {120, 0, 0.15f}, {127, 0, 0.1f}, {133, 0, 0.05f}, {139, 0, 0}, {149, 0, 0}, {155, 0, 0.1f},
		{161, 0, 0.15f}, {167, 0, 0.2f}, {175, 150, 0.21f}
	};
	Actor &liz = _actors[kOtherLiz];
	const bool called = _sceneValues[kOtherLizCalled];
	switch (liz.state()) {
	case kHoldsScript:
		if (!called) {
			// She does the same things as on the other film set.
			const uint gesture = _sceneValues[kOtherLizGesture] = (_sceneValues[kOtherLizGesture] + 1) % 10;
			liz.set(gesture == 8 ? kTurnsPage : gesture % 2 ? kReads : kLooksUp);
			liz.pause(30 + _random.getRandomNumber(39));
		}
		return;
	case kLooksAhead:
		if (called || !liz.isPaused())
			liz.set(kLooksDown);
		return;
	default:
		liz.advance();
		break;
	}
	for (const auto &step : steps) {
		if (step.frame != liz.frame())
			continue;
		if (step.sample)
			playEffect(step.sample, step.side);
		else
			playStep(step.side, 2);
	}
}

void NextBigThingEngine::advanceTalkingLiz() {
	Actor &liz = _actors[kTalkingLiz];
	const byte state = liz.state();
	if (state == kLizIsSilent)
		return;
	const bool aside = state == kLizHasHandOnHip || state == kLizStandsAside;
	if (state == kLizStands || aside) {
		// She changes only while somebody talks, and in the end she stands as before.
		if (!_inConversation && aside)
			liz.set(state + 1);
		else if (_inConversation && !isPlayerTalking() && !liz.isPaused())
			liz.set(aside ? state + 1 : _random.getRandomBit() ? kLizRaisesHand : kLizTurnsAside);
	} else {
		liz.advance();
		liz.pause(40 + _random.getRandomNumber(19));
	}
	const byte now = liz.state();
	hold(kLizChunk, liz.frame(), -1, now == kLizStands || now == kLizHasHandOnHip || now == kLizStandsAside);
	if (now == kLizIsSilent)
		_animation = -1;
}

void NextBigThingEngine::otherFilmSetAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kElevatorSpot:
		if (_state.flags[kOtherLizIsOut517])
			say(1, nextLine(kWentToElevator517, 2));
		else
			takeElevator();
		break;
	case kOtherLizSpot:
		otherLizAction(verb, item);
		break;
	case kCactusSpot:
		if (item)
			say(49, 0);
		else if (verb == kLook)
			speak(TextStore::textId(kFilmSet, 5, nextLine(kSeenCactus517, 2)));
		else
			speak(TextStore::textId(kFilmSet, 6, 3 + _random.getRandomBit()));
		break;
	case kTableSpot:
		if (item) {
			byte &used = _state.flags[kUsedItemWithTable517];
			if (!used || _random.getRandomNumber(99) < 25)
				speak(TextStore::textId(kFilmSet, 14, 0));
			else
				refuseAloud();
			used = 1;
		} else if (verb == kLook) {
			speak(TextStore::textId(kFilmSet, 12, nextLine(kSeenTable517, 3)));
		} else {
			speak(TextStore::textId(kFilmSet, 13, 3 + _random.getRandomNumber(2)));
		}
		break;
	case kToolsSpot:
		toolsAction(verb, item);
		break;
	case kBagSpot:
		otherLizsBagAction(verb, item);
		break;
	case kOtherLizReturns:
		welcomeOtherLiz();
		break;
	default:
		// The boxes of the other film set are here too.
		if (verb == kLook && spot == kPaperBoxSpot) {
			speak(TextStore::textId(kFilmSet, 28, 1));
		} else if (verb == kLook) {
			say(spot + 12, 0);
		} else {
			const uint line = nextLine(kUsedBoxes517, 10);
			speak(line < 9 ? TextStore::textId(kFilmSet, 16, line) : TextStore::textId(0, 5, 1));
		}
		break;
	}
}

void NextBigThingEngine::meetOtherLiz() {
	_sceneValues[kOtherLizCalled] = 1;
	_actors[kTalkingLiz].set(kLizComesNearer);
	waitForActor(kTalkingLiz, kLizStands);
}

void NextBigThingEngine::askOtherLiz(uint row, uint variant) {
	// She turns to Liz after the first line.
	walkToSpot(kOtherLizSpot);
	meetOtherLiz();
	waitForActor(kOtherLiz, kHoldsScript);
	say(row, variant);
	_actors[kOtherLiz].set(kTurnsToLiz);
	waitForActor(kOtherLiz, kLooksAtLiz);
}

void NextBigThingEngine::leaveOtherLiz() {
	const bool stays = !_state.flags[kOtherLizIsOut517];
	if (stays)
		_actors[kOtherLiz].set(kTurnsToScript);
	waitForActor(kTalkingLiz, kLizStands);
	_actors[kTalkingLiz].set(kLizDrawsBack);
	waitForActor(kTalkingLiz, kLizIsSilent);
	if (stays)
		waitForActor(kOtherLiz, kHoldsScript);
	_animation = -1;
	_sceneValues[kOtherLizCalled] = 0;
}

void NextBigThingEngine::welcomeOtherLiz() {
	Actor &otherLiz = _actors[kOtherLiz];
	playEffect(156, 0);
	wait(1800);
	otherLiz.set(kComesBack);
	walkToSpot(kOtherLizSpot);
	meetOtherLiz();
	waitForActor(kOtherLiz, kHoldsScript);
	otherLiz.set(kTurnsToLiz);
	waitForActor(kOtherLiz, kLooksAtLiz);
	say(92, 31);
	say(93, 31);
	_state.flags[kOtherLizIsOut517] = 0;
	leaveOtherLiz();
	updateOtherFilmSet();
}

void NextBigThingEngine::otherLizAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(2, nextLine(kSeenMe517, 3));
		else
			talkToOtherLiz();
		break;
	case kDreamTickets:
	case kDreamBracelet:
		if (flags[kUsedTicketsWithMe517]) {
			say(4, 4);
			break;
		}
		askOtherLiz(4, 0);
		if (flags[kAsked517_92_5])
			say(4, 1);
		say(4, 2);
		say(4, 3);
		leaveOtherLiz();
		flags[kUsedTicketsWithMe517] = 1;
		break;
	case kTomTom: {
		byte &used = flags[kUsedTomTomWithMe517];
		if (!used && !flags[kAsked517_92_32]) {
			say(5, 0);
			wait(160);
			say(5, 1);
			used = 1;
		} else {
			say(5, 2);
			if (used < 2) {
				wait(160);
				say(5, 3);
			}
			used = 2;
		}
		break;
	}
	case kApple:
		if (flags[kUsedAppleWithMe517]) {
			say(6, 6);
			break;
		}
		askOtherLiz(6, 0);
		say(6, 1);
		say(6, 2);
		if (flags[kMagnetizedApple510]) {
			wait(160);
			say(6, 3);
		}
		say(6, 4);
		say(6, 5);
		leaveOtherLiz();
		flags[kUsedAppleWithMe517] = 1;
		break;
	case kKnife:
		say(7, 0);
		break;
	case kSheetMusic:
		if (flags[kUsedSheetMusicWithMe517]) {
			say(8, 5);
			break;
		}
		askOtherLiz(8, 0);
		for (uint i = 1; i < 5; ++i)
			say(8, i);
		leaveOtherLiz();
		flags[kUsedSheetMusicWithMe517] = 1;
		break;
	default:
		break;
	}
}

void NextBigThingEngine::toolsAction(Verb verb, byte item) {
	byte &took = _state.flags[kTookMagnet517];
	if (item) {
		say(11, nextLine(kUsedItemWithTools517, 2));
	} else if (verb == kLook) {
		say(9, nextLine(kSeenTools517, 3));
	} else if (!took) {
		walkToSpot(kToolsSpot);
		animate(kSearchToolsChunk, 1, 4);
		hold(kSearchToolsChunk, 4, -1, true);
		say(10, 0);
		animate(kSearchToolsChunk, 24, 31);
		playEffect(157, 0.33f);
		take(kClamp, 10, 1);
		playEffect(158, 0.33f);
		take(kMagnet, 10, 2);
		took = 1;
		say(10, 3);
	} else if (took == 1 || _random.getRandomBit()) {
		took = 2;
		say(10, 4);
	} else {
		speak(TextStore::textId(0, 5, 1));
	}
}

void NextBigThingEngine::otherLizsBagAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenBag517], &used = flags[kUsedItemWithBag517];
	const bool alone = flags[kOtherLizIsOut517];
	if (item) {
		if (!used || _random.getRandomBit())
			say(14, 0);
		else
			speak(TextStore::textId(0, 5, 0));
		used = 1;
	} else if (verb == kLook) {
		// The other Liz hears her, and answers when she can.
		_sceneValues[kOtherLizCalled] = 1;
		if (!seen) {
			say(12, 0);
			wait(160);
			say(12, 1);
		} else {
			say(12, 3);
		}
		if (!alone)
			waitForActor(kOtherLiz, kHoldsScript);
		if (seen && !alone)
			sayTogether(12, 4, 12, 2);
		else if (seen)
			say(12, 4);
		else if (!alone)
			say(12, 2);
		seen = 1;
		_sceneValues[kOtherLizCalled] = 0;
	} else if (!alone) {
		say(13, nextLine(kUsedBag517, 2));
	} else if (!flags[kTookTickets517]) {
		walkToSpot(kBagSpot);
		say(13, 2);
		animate(kSearchBagChunk, 1, 3);
		playStep(0.2f);
		animate(kSearchBagChunk, 4, 10);
		playEffect(159, 0.3f);
		animate(kSearchBagChunk, 11, 25);
		addItem(kDreamBracelet);
		showItem(kDreamBracelet, 13, 3, -1, -1, _room.id);
		addItem(kDreamTickets);
		showItem(kDreamTickets, 13, 4, -1, -1, _room.id);
		flags[kTookTickets517] = 1;
	} else {
		speak(TextStore::textId(0, 5, 1));
	}
}

void NextBigThingEngine::talkToOtherLiz() {
	meetOtherLiz();
	say(90, 0);
	waitForActor(kOtherLiz, kHoldsScript);
	say(91, 0);
	_actors[kOtherLiz].set(kTurnsToLiz);
	setUpOtherLizDialogue();
	_inConversation = true;
	while (running()) {
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0) {
			say(92, 40);
			say(93, 40);
			break;
		}
		otherLizReply(menu, option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	leaveOtherLiz();
	if (_state.flags[kOtherLizIsOut517]) {
		waitForOtherLiz();
		updateOtherFilmSet();
	}
}

void NextBigThingEngine::setUpOtherLizDialogue() {
	const byte *flags = _state.flags;
	// Liz wants to look in her bag for some makeup. Then she talks about what she has found there.
	const bool hasTickets = flags[kTookTickets517];
	const uint bag = !flags[kAsked517_92_20] ? 0 : !hasTickets ? 1 + flags[kAsked517_92_3] : 3 + flags[kAsked517_92_5];
	uint other = 9;
	if (!flags[kAsked517_92_20])
		other = 5;
	else if (!hasTickets)
		other = 6;
	else if (!flags[kAsked517_92_32] && flags[kTookTomTom516] && !flags[kTookDoll515])
		other = 7;
	else if (!flags[kAsked517_92_34] && flags[kVisitedRoom512] == 1)
		other = 8;
	static const byte lines[] = {0, 3, 4, 5, 12, 20, 30, 32, 34, 36}, reasons[] = {0, 1, 2, 4, 5, 10, 12};
	_dialogue.clear();
	for (uint i = 0; i < ARRAYSIZE(lines); ++i)
		_dialogue.setOption(0, i, i == bag || i == other, i == 6 ? (byte)Dialogue::kEnd : 0, 92, lines[i], 93, lines[i]);
	_dialogue.setOption(0, 10, true, 1, 92, 37);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 40, 93, 40);

	// Three of the reasons why FitzRandolph is not fab: first the ones that she has not told her yet.
	uint left = 3;
	for (uint i = 0; i < ARRAYSIZE(reasons); ++i) {
		const bool isNew = left && !flags[kToldOtherLiz517 + i];
		_dialogue.setOption(1, i, isNew, 1, 94, reasons[i], 95, reasons[i]);
		left -= isNew;
	}
	_dialogue.showOptions(1, left, ARRAYSIZE(reasons), _random);
	_dialogue.setOption(1, 19, true, 0, 94, 14);
}

void NextBigThingEngine::otherLizReply(uint menu, uint option) {
	byte *flags = _state.flags;
	if (menu == 1) {
		// Some of the reasons have something more.
		static const byte more[] = {0, 0, 3, 0, 6, 11, 13};
		if (option < ARRAYSIZE(more)) {
			if (more[option]) {
				say(94, more[option]);
				say(95, more[option]);
			}
			flags[kToldOtherLiz517 + option] = 1;
		} else if (!flags[kAsked517_94_14]) {
			say(95, 14);
			flags[kAsked517_94_14] = 1;
		}
		return;
	}
	switch (option) {
	case 0:
		if (!flags[kAsked517_92_0]) {
			say(92, 1);
			say(93, 1);
			say(92, 2);
			flags[kAsked517_92_0] = 1;
		}
		break;
	case 1:
		flags[kAsked517_92_3] = 1;
		break;
	case 3:
		say(92, 10);
		say(93, 10);
		say(92, 11);
		say(93, 11);
		flags[kAsked517_92_5] = 1;
		break;
	case 4:
		say(92, 13);
		break;
	case 5:
		sendOtherLizAway();
		flags[kAsked517_92_20] = 1;
		break;
	case 6:
		_actors[kOtherLiz].set(kGoesAway);
		waitForActor(kOtherLiz, kIsAway);
		playEffect(155, 0);
		flags[kOtherLizIsOut517] = 1;
		break;
	case 7:
		say(92, 33);
		flags[kAsked517_92_32] = 1;
		break;
	case 8:
		say(92, 35);
		flags[kAsked517_92_34] = 1;
		break;
	default:
		break;
	}
}

void NextBigThingEngine::sendOtherLizAway() {
	// She looks for the makeup artist, and does not find her. One hears it from the left.
	Actor &otherLiz = _actors[kOtherLiz];
	Effect &noise = _ownEffects[4];
	for (uint i = 21; i <= 23; ++i) {
		say(92, i);
		say(93, i);
	}
	otherLiz.set(kGoesAway);
	waitForActor(kOtherLiz, kIsAway);
	_voiceSide = 0;
	playEffect(noise, 152, 0, 1);
	wait(3000);
	say(93, 24);
	playEffect(noise, 153, 0, 1);
	wait(1300);
	say(93, 25);
	playEffect(noise, 154, 0, 1);
	wait(1400);
	_voiceSide = 0.5f;
	otherLiz.set(kComesBack);
	waitForActor(kOtherLiz, kHoldsScript);
	otherLiz.set(kTurnsToLiz);
	waitForActor(kOtherLiz, kLooksAtLiz);
	for (uint i = 26; i <= 27; ++i) {
		say(92, i);
		say(93, i);
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
