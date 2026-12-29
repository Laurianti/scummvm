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

enum { kFitzChunk = 5, kFitzShadowChunk, kPlayerChunk, kPlayerShadowChunk, kTakeChunk, kNoCrankChunk };
enum { kVestibuleSpot = 1, kArmchairSpot, kSofaSpot, kJarSpot, kHallwaySpot, kOtherVestibuleSpot };

void NextBigThingEngine::enterHall() {
	static const AnimationState hostStates[] = {
		{0, 0, kHostSmokes}, {1, 15, kHostListens}, {15, 1, kHostSmokes}, {16, 16, kHostListens}, {35, 39, kHostIsNear},
		{40, 40, kHostIsNear}, {59, 67, kHostListens}, {71, 72, kHostIsPuzzled}, {73, 73, kHostIsPuzzled}, {72, 71, kHostListens}
	};
	static const AnimationState guestStates[] = {
		{11, 0, kGuestIsUp}, {0, 11, kGuestSits}, {12, 12, kGuestSits}, {31, 33, kGuestLeans}, {34, 34, kGuestLeans},
		{33, 31, kGuestSits}, {0, 0, kGuestIsUp}
	};
	for (byte zone = 3; zone < 7; ++zone)
		_map.change(RoomMap::kZone, zone, 0);
	_room.hotspots[kOtherVestibuleSpot].name = kVestibuleSpot;
	if (_state.flags[kTriedHallway] == 3) {
		_room.hotspots[kHallwaySpot].exit = kHallway * 10 + 1;
		_room.hotspots[kHallwaySpot].approaches[kGo] = RoomInfo::kWalkAway;
	}
	_actors[kFitz].setStates(hostStates);
	_actors[kFitz].set(kHostSmokes);
	_actors[kGuest].setStates(guestStates);
	_actors[kGuest].set(kGuestSitsDown);
}

bool NextBigThingEngine::playHallEntrance() {
	// While FitzRandolph is there the player can only talk to him.
	Actor &fitz = _actors[kFitz];
	if (_state.flags[kChapter1Phase])
		return false;
	fitz.set(kHostTakesPipe);
	waitForActor(kFitz, kHostListens);
	if (!_state.flags[kVisitedHall]) {
		say(91, 0);
		say(90, 1);
		say(91, 1);
		say(90, 2);
		say(91, 2);
		say(90, 3);
	}
	fitz.set(kHostDrawsBack);
	waitForActor(kFitz, kHostIsPuzzled);
	say(91, _state.flags[kVisitedHall] ? 10 : 4);
	fitz.set(kHostRelaxes);
	if (!_state.flags[kVisitedHall])
		say(90, 4);
	_state.flags[kVisitedHall] = 1;
	talkToFitz();
	_actors[kGuest].set(kGuestRises);
	waitForActor(kGuest, kGuestIsUp);
	enter(kVestibule, 3);
	return true;
}

void NextBigThingEngine::drawHall() {
	if (_state.flags[kTakenCrank])
		drawAnimation(kNoCrankChunk, 0);
	if (_state.flags[kChapter1Phase]) {
		drawActor(false);
		return;
	}
	const Actor &fitz = _actors[kFitz], &guest = _actors[kGuest];
	const uint kShadowFrames = 16;
	drawAnimation(kFitzShadowChunk, MIN<uint>(fitz.frame(), kShadowFrames - 1));
	drawAnimation(kPlayerShadowChunk, guest.frame());
	drawAnimation(kPlayerChunk, guest.frame() + (isGuestStill() ? face(isPlayerTalking()) : 0));
	drawAnimation(kFitzChunk, fitz.frame() + (isHostStill() ? face(_speaking && (_together || !isPlayerTalking())) : 0));
}

void NextBigThingEngine::advanceHall() {
	Actor &guest = _actors[kGuest];
	const byte state = guest.state();
	const uint frame = guest.frame();
	if (_state.flags[kChapter1Phase])
		return;
	if (state == kGuestSitsDown && frame == 6)
		playEffect(65, 0.35f, 0.8f);
	else if (state == kGuestRises && frame == 10)
		playEffect(66, 0.35f, 0.6f);
	else if (state == kGuestRises && frame == 2)
		playStep(0.37f);
	guest.advance();
	if (guest.state() != state)
		guest.pause(11000 / kFrameTime);
	else if (_inConversation && isGuestStill() && !guest.isPaused() && !isPlayerTalking())
		guest.set(state == kGuestSits ? kGuestLeansOver : kGuestStraightens);
	_actors[kFitz].advance();
}

bool NextBigThingEngine::isHostStill() const {
	const byte state = _actors[kFitz].state();
	return state == kHostListens || state == kHostIsNear || state == kHostIsPuzzled;
}

bool NextBigThingEngine::isGuestStill() const {
	return _actors[kGuest].state() == kGuestSits || _actors[kGuest].state() == kGuestLeans;
}

void NextBigThingEngine::hallAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	const RoomInfo::Hotspot &target = _room.hotspots[spot];
	switch (spot) {
	case kArmchairSpot:
		if (flags[kTakenCrank]) {
			if (verb == kLook)
				say(2, 1 + nextLine(kSeenArmchair, 2));
			else
				say(3, 1 + nextLine(kTriedArmchair, 2));
			break;
		}
		say(2, 0);
		if (verb == kUse) {
			walkInView(target.walkPoint, target.facing);
			animate(kTakeChunk, 1, 6);
			take(kCrank, 3, 0);
			flags[kTakenCrank] = 1;
		}
		break;
	case kSofaSpot:
		if (verb == kLook)
			say(4, nextLine(kSeenSofa, 2));
		else
			say(5, nextLine(kTriedSofa, 2));
		break;
	case kJarSpot:
		if (item) {
			say(item == kCaviar ? 9 : 8, 0);
		} else if (verb == kLook) {
			say(6, nextLine(kSeenJar, 3));
		} else if (flags[kTriedJar] > 3) {
			say(7, _random.getRandomBit() ? 3 : 0);
		} else {
			if (flags[kTriedJar] == 2) {
				// The player goes to see them from near.
				say(7, 1);
				walkInView(target.walkPoint, target.facing);
			}
			say(7, flags[kTriedJar]++);
		}
		break;
	case kHallwaySpot:
		speak(TextStore::textId(kVestibule, 7, 2));
		walkInView(target.walkPoint, 0xff);
		flags[kTriedHallway] = 3;
		enter(kHallway, 1);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToFitz() {
	setUpFitzDialogue();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 20);
			leaveFitz();
			break;
		}
		fitzReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
}

void NextBigThingEngine::leaveFitz() {
	byte *flags = _state.flags;
	Actor &guest = _actors[kGuest];
	const bool worried = !flags[kWorriedFitz] && (flags[kToldAboutAlbert] || flags[kDiscussedSoup]);
	if (worried) {
		say(93, 21);
		say(92, 21);
		moveFitz(kHostDrawsBack);
		say(93, 22);
		say(92, 22);
		say(93, 23);
		say(92, 23);
	}
	if (guest.state() == kGuestLeans)
		guest.set(kGuestStraightens);
	say(93, worried ? 24 : 20);
	_actors[kFitz].set(worried ? kHostRelaxes : kHostPutsPipeBack);
	if (worried)
		flags[kWorriedFitz] = 1;
}

void NextBigThingEngine::moveFitz(byte state) {
	_actors[kFitz].set(state);
	waitForActors();
}

void NextBigThingEngine::setUpFitzDialogue() {
	const byte *flags = _state.flags;
	const uint kReproaches = 4;
	const uint reproach = flags[kReproachedFitz] < kReproaches ? flags[kReproachedFitz] : _random.getRandomNumber(kReproaches - 1);
	_dialogue.clear();
	// The player says every time something else about him, that is there alone.
	_dialogue.setOption(0, 0, reproach == 0, 0, 92, 0, 93, 0);
	_dialogue.setOption(0, 1, reproach == 1, 0, 92, 1);
	_dialogue.setOption(0, 2, reproach == 2, 0, 92, 4, 93, 4, true, false, 3, 2);
	_dialogue.setOption(0, 3, reproach == 3, 0, 92, 5, 93, 5, true, false, 2, 2);
	_dialogue.setOption(0, 4, true, 1, 92, 10);
	if (!flags[kDeniedIntern])
		_dialogue.setOption(0, 5, true, 2, 92, 11, 93, 11, true, false, 2, 1);
	else
		_dialogue.setOption(0, 6, true, 2, 92, 12);
	_dialogue.setOption(0, 7, true, 3, 92, 13, 93, 13);
	_dialogue.setOption(0, 8, !flags[kTakenTickets] && flags[kAskedPunishment], 0, 92, 14, 93, 14 + flags[kAskedFitzTickets]);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 20);

	// The interview.
	_dialogue.setOption(1, 0, true, 1, 94, 30, 95, 30);
	_dialogue.setOption(1, 1, !flags[kToldAboutAlbert], 1, 94, 31, 0, 0, true, true);
	_dialogue.setOption(1, 2, true, 1, 94, 35, 95, 35);
	_dialogue.setOption(1, 3, true, 1, 94, 40, 95, 40);
	_dialogue.setOption(1, 4, true, 1, 94, 44, 95, 44);
	_dialogue.setOption(1, 19, true, 0, 94, 45);

	// Dan.
	_dialogue.setOption(2, 0, true, 2, 94, 50, 95, 50);
	_dialogue.setOption(2, 1, true, 2, 94, 53, 95, 53, true, false, 2, 1);
	_dialogue.setOption(2, 2, flags[kToldStory], 2, 94, 54, 95, 54, true, false, 2, 2);
	_dialogue.setOption(2, 3, !flags[kInsultedDan], 2, 94, 60, 95, 60, true, false, 2, 1);
	_dialogue.setOption(2, 19, true, 0, 94, 62);

	// How the player dances.
	_dialogue.setOption(3, 0, true, 3, 96, 70, 97, 70, true, false, 2, 1);
	_dialogue.setOption(3, 1, true, 3, 96, 71, 97, 71);
	_dialogue.setOption(3, 2, !flags[kDiscussedSoup], 3, 96, 73, 97, 73, true, false, 1, 2);
	_dialogue.setOption(3, 3, true, 0, 96, 76);
}

void NextBigThingEngine::fitzReply(uint menu, uint option) {
	byte *flags = _state.flags;
	Actor &fitz = _actors[kFitz];
	if (menu == 0 && option < 4 && flags[kReproachedFitz] < 4)
		++flags[kReproachedFitz];
	switch (menu * 100 + option) {
	case 1:
		moveFitz(kHostLeansForward);
		say(93, 1);
		say(92, 2);
		say(93, 2);
		say(92, 3);
		moveFitz(kHostLeansBack);
		moveFitz(kHostDrawsBack);
		say(93, 3);
		moveFitz(kHostRelaxes);
		break;
	case 2:
		moveFitz(kHostRelaxes);
		break;
	case 3:
		fitz.set(kHostRelaxes);
		say(92, 6);
		break;
	case 5:
		moveFitz(kHostLeansBack);
		flags[kDeniedIntern] = 1;
		break;
	case 8:
		say(93, 16);
		if (!flags[kAskedFitzTickets]) {
			moveFitz(kHostLeansForward);
			say(93, 17);
			moveFitz(kHostLeansBack);
			flags[kAskedFitzTickets] = 1;
		}
		break;
	case 19:
		leaveFitz();
		break;
	case 101:
		say(94, 32);
		say(95, 32);
		say(94, 33);
		say(95, 33);
		say(94, 34);
		moveFitz(kHostDrawsBack);
		say(95, 34);
		moveFitz(kHostRelaxes);
		flags[kToldAboutAlbert] = 1;
		break;
	case 103:
		sayTogether(94, 41, 95, 41);
		moveFitz(kHostDrawsBack);
		say(95, 42);
		say(94, 42);
		say(95, 43);
		moveFitz(kHostRelaxes);
		break;
	case 200:
		say(94, 51);
		moveFitz(kHostLeansForward);
		say(95, 51);
		say(94, 52);
		moveFitz(kHostLeansBack);
		say(95, 52);
		break;
	case 201:
		moveFitz(kHostLeansBack);
		break;
	case 202:
		say(94, 55);
		say(95, 55);
		say(94, 56);
		say(95, 56);
		moveFitz(kHostRelaxes);
		break;
	case 203:
		moveFitz(kHostLeansBack);
		_event = 2;
		_eventTime = gameTime() + 2500;
		say(94, 61);
		moveFitz(kHostRelaxes);
		flags[kInsultedDan] = 1;
		break;
	case 300:
		fitz.set(kHostLeansBack);
		break;
	case 301:
		say(96, 72);
		break;
	case 302:
		say(96, 74);
		say(97, 74);
		say(96, 75);
		say(97, 75);
		moveFitz(kHostRelaxes);
		flags[kDiscussedSoup] = 1;
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
