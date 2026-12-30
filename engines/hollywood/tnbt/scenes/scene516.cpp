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

enum { kElevatorChunk = 4, kTakeTomTomChunk, kDanChunk = 8, kGiveTicketsChunk, kTobbyChunk, kNoTomTomChunk };
enum { kElevatorSpot = 1, kDanSpot, kTomTomSpot, kMenhirSpot, kTreeSpot };
// They have the same numbers as in the other jungle.
enum { kJungleDan, kTobby };
// Dan follows Liz with his eyes until she speaks to him. He climbs a rope to talk with his friend.
enum { kDanWatchesLiz, kDanTurnsToLiz, kDanTalksToLiz, kDanTurnsAway, kDanClimbsRope };
enum { kFirstLook = 4, kLastLook = 40 };
// The menus of the dialogue: the first one, the witch doctor and the crocodile.
enum { kWitchDoctorMenu = 1, kCrocodileMenu };

void NextBigThingEngine::enterOtherJungle() {
	static const AnimationState danStates[] = {{4, 4, 0}, {42, 45, 2}, {46, 46, 2}, {46, 42, 0}, {65, 177, 2}};
	setUpElevator();
	setUpJungleTobby();
	_actors[kJungleDan].setStates(danStates);
	_map.change(RoomMap::kZone, 2, 0);
	updateOtherJungle();
}

void NextBigThingEngine::updateOtherJungle() {
	// Liz goes to him only when there is something to do there.
	const byte *flags = _state.flags;
	RoomInfo::Hotspot &dan = _room.hotspots[kDanSpot];
	if (flags[kVisitedRoom512] == 2)
		dan.itemApproaches[kApple] = RoomInfo::kTurn;
	if (flags[kAsked516_94_0])
		dan.itemApproaches[kDreamTickets] = RoomInfo::kWalk;
	dan.itemApproaches[kTomTom] = flags[kUsedTomTomWithDan516] ? RoomInfo::kTurn : RoomInfo::kWalk;
	if (flags[kTalkedToDan516])
		dan.approaches[kTalk] = RoomInfo::kWalk;
	if (flags[kTookTomTom516])
		_map.change(RoomMap::kHotspot, kTomTomSpot, 0);
}

bool NextBigThingEngine::playOtherJungleEntrance(uint way, bool atOnce) {
	byte *flags = _state.flags;
	if (way == 1) {
		comeFromElevator(atOnce);
		flags[kVisitedRoom516] = 1;
		return true;
	}
	// She has thrown the knife.
	_actors[kJungleDan].set(kDanTalksToLiz);
	comeIn(2, true);
	if (flags[kVisitedRoom512] == 2) {
		say(93, 35);
		say(92, 35);
		say(93, 36);
		addItem(kKnife);
		showItem(kKnife, 92, 36, -1, -1, _room.id);
		showGoal(30, TextStore::textId(_room.id, 93, 40));
	} else {
		say(93, 22);
		say(92, 23);
		if (!flags[kVisitedRoom512]) {
			say(93, 23);
			addItem(kApple);
			showItem(kApple, 93, 24, -1, -1, _room.id);
			flags[kVisitedRoom512] = 1;
			showGoal(30, TextStore::textId(_room.id, 93, 25));
		}
	}
	_actors[kJungleDan].set(kDanTurnsAway);
	return true;
}

void NextBigThingEngine::drawOtherJungle() {
	const Actor &dan = _actors[kJungleDan];
	if (_state.flags[kTookTomTom516])
		drawAnimation(kNoTomTomChunk, 0);
	drawActor(true);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawAnimation(kTobbyChunk, _actors[kTobby].frame());
	drawAnimation(kDanChunk, dan.frame() + (dan.state() == kDanTalksToLiz ? face(_speaking && !isPlayerTalking()) : 0));
	drawActor(false);
}

void NextBigThingEngine::advanceOtherJungle() {
	Actor &dan = _actors[kJungleDan];
	advanceElevator(0.7f);
	advanceJungleTobby();
	dan.advance();
	if (dan.state() == kDanWatchesLiz) {
		// From his left to his right there are 37 frames.
		const Common::Point way = _state.position - Common::Point(825, 850);
		uint frame = way.x < 0 ? kLastLook : kFirstLook;
		if (way.y >= 0 && (way.x || way.y))
			frame = MIN<uint>(kFirstLook + acos(way.x / sqrt((float)way.sqrDist(Common::Point()))) / M_PI * 37, kLastLook);
		dan.setFrame(frame);
	}
}

void NextBigThingEngine::otherJungleAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kElevatorSpot:
		takeElevator();
		break;
	case kDanSpot:
		jungleDanAction(verb, item);
		break;
	case kTomTomSpot:
		if (verb == kLook) {
			say(9, 0);
		} else {
			animate(kTakeTomTomChunk, 1, 4);
			playStep(0.22f, -1, true);
			animate(kTakeTomTomChunk, 5, 10);
			flags[kTookTomTom516] = 1;
			updateOtherJungle();
			take(kTomTom, 10, 0);
		}
		break;
	case kMenhirSpot:
		if (verb == kLook)
			say(11, nextLine(kSeenMenhir516, 2));
		else
			say(12, nextLine(kUsedMenhir516, 2));
		break;
	case kTreeSpot:
		if (item) {
			say(item == kApple ? 15 : 16, 0);
		} else if (verb == kLook) {
			say(13, nextLine(kSeenTree516, 2));
		} else {
			// The first time she remembers what they told her when she was a child.
			byte &used = flags[kUsedTree516];
			const uint line = used < 2 ? 2 * used : !_random.getRandomNumber(3) ? 1 : 2 * _random.getRandomBit();
			say(14, line);
			if (!used)
				say(14, 1);
			used = MIN(used + 1, 2);
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::jungleDanAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(2, nextLine(kSeenDan516, 3));
		else
			talkToJungleDan();
		break;
	case kApple:
		if (flags[kVisitedRoom512] == 2) {
			say(4, 0);
		} else {
			say(92, 30);
			enter(kTreeRings, 0);
		}
		break;
	case kDreamTickets:
		if (flags[kAsked516_94_0])
			giveTicketsToWitchDoctor();
		else
			say(5, 0);
		break;
	case kTomTom:
		if (flags[kUsedTomTomWithDan516]) {
			say(6, 2);
			break;
		}
		callJungleDan(6, 0);
		say(6, 1);
		flags[kUsedTomTomWithDan516] = 1;
		updateOtherJungle();
		_actors[kJungleDan].set(kDanTurnsAway);
		break;
	case kKnife:
		say(7, 0);
		break;
	case kDoll:
		say(8, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::callJungleDan(uint row, uint variant) {
	// He turns to her while she speaks.
	startLine(_texts.find(TextStore::textId(_room.id, row, variant)));
	_actors[kJungleDan].set(kDanTurnsToLiz);
	finishSpeech();
	waitForActor(kJungleDan, kDanTalksToLiz);
}

void NextBigThingEngine::giveTicketsToWitchDoctor() {
	const RoomInfo::Hotspot &dan = _room.hotspots[kDanSpot];
	say(5, 1);
	walkInView(dan.walkPoint, dan.facing);
	_actors[kJungleDan].set(kDanTurnsToLiz);
	waitForActor(kJungleDan, kDanTalksToLiz);
	for (uint i = 2; i < 8; ++i)
		say(5, i);
	// Liz waits below for the sheet music.
	_actors[kJungleDan].set(kDanClimbsRope);
	animate(kGiveTicketsChunk, 0, 16);
	playEffect(142, 0.43f);
	animate(kGiveTicketsChunk, 17, 38);
	playEffect(143, 0.45f);
	animate(kGiveTicketsChunk, 39, 96);
	playStep(0.44f);
	animate(kGiveTicketsChunk, 97, 97);
	playStep(0.44f);
	animate(kGiveTicketsChunk, 98, 102);
	playEffect(142, 0.45f);
	animate(kGiveTicketsChunk, 103, 112);
	waitForActor(kJungleDan, kDanTalksToLiz);
	removeItem(kDreamTickets);
	take(kSheetMusic, 5, 8);
	_state.flags[kTookSheetMusic516] = 1;
	_actors[kJungleDan].set(kDanTurnsAway);
}

void NextBigThingEngine::talkToJungleDan() {
	byte &talked = _state.flags[kTalkedToDan516];
	const RoomInfo::Hotspot &dan = _room.hotspots[kDanSpot];
	if (!talked) {
		say(90, 0);
		walkInView(dan.walkPoint, dan.facing);
		callJungleDan(90, 1);
		say(91, 1);
		talked = 1;
		updateOtherJungle();
	} else {
		say(90, 2);
		_actors[kJungleDan].set(kDanTurnsToLiz);
		waitForActor(kJungleDan, kDanTalksToLiz);
		say(91, 2);
	}
	setUpJungleDanDialogue();
	_inConversation = true;
	bool throwsKnife = false;
	while (running()) {
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0) {
			say(92, 60);
			say(93, 60);
			break;
		}
		jungleDanReply(menu, option);
		throwsKnife = !menu && (option == 6 || option == 7);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	if (throwsKnife)
		enter(kTreeRings, 0);
	else
		_actors[kJungleDan].set(kDanTurnsAway);
}

void NextBigThingEngine::setUpJungleDanDialogue() {
	const byte *flags = _state.flags;
	const bool hasMusic = flags[kTookSheetMusic516], knowsDoctor = flags[kAsked516_92_2];
	_dialogue.clear();
	_dialogue.setOption(0, 0, !flags[kAsked516_92_0], 0, 92, 0, 93, 0);
	_dialogue.setOption(0, 1, flags[kAsked516_92_0] && !knowsDoctor, kWitchDoctorMenu, 92, 2, 93, 2);
	_dialogue.setOption(0, 2, knowsDoctor && !hasMusic, kWitchDoctorMenu, 92, 3, 93, 3);
	// Then she has three more things to tell him, one after the other, and later one of them by chance.
	const uint next = !flags[kAsked516_92_4] ? 0 : !flags[kAsked516_92_5] ? 1 : !flags[kAsked516_92_11] ? 2 : _random.getRandomNumber(2);
	_dialogue.setOption(0, 3, hasMusic && next == 0, kWitchDoctorMenu, 92, 4, 93, 4);
	_dialogue.setOption(0, 4, hasMusic && next == 1, kWitchDoctorMenu, 92, 5, 93, 5);
	_dialogue.setOption(0, 5, hasMusic && next == 2, kWitchDoctorMenu, 92, 11, 93, 11);
	// The test of the knife.
	const bool hasKnife = flags[kVisitedRoom512] == 2;
	_dialogue.setOption(0, 6, !hasKnife && !flags[kAsked516_92_20], Dialogue::kEnd, 92, 20, 93, 20);
	_dialogue.setOption(0, 7, !hasKnife && flags[kAsked516_92_20], Dialogue::kEnd, 92, 30);
	_dialogue.setOption(0, 8, hasKnife, kCrocodileMenu, 92, 45);
	// The people that she knows.
	_dialogue.setOption(0, 9, !flags[kAsked516_92_50], 0, 92, 50, 93, 50);
	_dialogue.setOption(0, 10, flags[kAsked516_92_50] == 1, 0, 92, 53, 93, 53);
	_dialogue.setOption(0, 11, flags[kAsked516_92_50] == 2, 0, 92, 54, 93, 54);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 60, 93, 60);

	const bool needsMusic = flags[kUsedTomTomWithAnneMarie515], askedMusic = flags[kAsked516_94_0];
	_dialogue.setOption(kWitchDoctorMenu, 0, needsMusic && !askedMusic, kWitchDoctorMenu, 94, 0, 95, 0);
	_dialogue.setOption(kWitchDoctorMenu, 1, needsMusic && askedMusic, kWitchDoctorMenu, 94, 3, 95, 3);
	_dialogue.setOption(kWitchDoctorMenu, 2, true, kWitchDoctorMenu, 94, 4, 95, 4);
	_dialogue.setOption(kWitchDoctorMenu, 19, true, 0, 94, 5);
	for (uint i = 0; i < 3; ++i)
		_dialogue.setOption(kCrocodileMenu, i, true, kCrocodileMenu, 94, 10 + i, 95, 10 + i);
	_dialogue.setOption(kCrocodileMenu, 19, true, 0, 94, 13);
}

void NextBigThingEngine::jungleDanReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (20 * menu + option) {
	case 0:
		say(92, 1);
		flags[kAsked516_92_0] = 1;
		_dialogue.showOption(0, 1);
		break;
	case 1:
		flags[kAsked516_92_2] = 1;
		break;
	case 3:
		flags[kAsked516_92_4] = 1;
		break;
	case 4:
		say(92, 6);
		say(93, 6);
		say(92, 10);
		flags[kAsked516_92_5] = 1;
		break;
	case 5:
		say(92, 12);
		wait(160);
		say(92, 13);
		flags[kAsked516_92_11] = 1;
		break;
	case 6:
		say(92, 21);
		say(93, 21);
		flags[kAsked516_92_20] = 1;
		break;
	case 9:
		if (flags[kAsked516_92_2])
			say(93, 51);
		say(92, 52);
		flags[kAsked516_92_50] = 1;
		break;
	case 10:
		flags[kAsked516_92_50] = 2;
		break;
	case 11:
		if (flags[kAsked516_92_2])
			say(93, 55);
		flags[kAsked516_92_50] = 0;
		break;
	case 20:
		say(94, 1);
		say(95, 1);
		if (flags[kTookTickets517])
			say(94, 2);
		_dialogue.showOption(kWitchDoctorMenu, 1);
		flags[kAsked516_94_0] = 1;
		updateOtherJungle();
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
