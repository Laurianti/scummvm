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
	kElevatorChunk = 4, kEnterPaintingChunk, kCrankChunk, kTurnCrankChunk, kAnneMarieChunk, kTomTomChunk, kGiveTomTomChunk,
	kPianoChunk, kSnailChunk, kTakeJacketChunk, kShamanChunk, kNoDollChunk
};
// The snail that holds the coats has two more areas: one is for when it goes down, and the other one for when it goes up.
// When Anne-Marie has played for the first time Liz thanks her: that is an action too.
enum {
	kElevatorSpot = 1, kAnneMarieSpot, kRitualSpot, kTomTomSpot, kLosAngelesSpot, kBusinessDiplomaSpot, kMusicDiplomaSpot,
	kCrankSpot, kCoatRackSpot, kLowerSnailSpot, kUpperSnailSpot, kAnneMarieHasPlayed = 31
};
enum { kAnneMarieCalled, kRounds, kIsInPainting, kShamanFrame, kPianoAlpha, kSnailSteps };
enum { kAnneMarie };
enum {
	kPlaysPiano, kTurnsToLiz, kListensToLiz, kTurnsToPiano, kTakesTomTom, kPlaysTomTom, kPutsTomTomDown
};
// The tom-tom in its place, and the moment when Anne-Marie moves it and the piano goes away.
enum { kTomTomRests = 15, kTomTomMoves = 76, kPianoMoves = 80 };
enum { kLizHasTomTom = 7, kPlayedRounds = 10, kSnailTime = 125, kLowestSnail = 170, kHighestSnail = 70 };

void NextBigThingEngine::enterPianoRoom() {
	static const AnimationState anneMarieStates[] = {
		{0, 46, 0}, {47, 50, 2}, {51, 51, 2}, {50, 47, 0}, {70, 89, 5}, {90, 112, 5}, {89, 70, 2}
	};
	setUpElevator();
	_actors[kAnneMarie].setStates(anneMarieStates);
	_map.change(RoomMap::kZone, 7, 0);
	_sceneValues[kPianoAlpha] = 255;
	_sceneValues[kSnailSteps] = kSnailTime;
	if (_state.flags[kUsedTomTomWithAnneMarie515] == 2) {
		// In a saved game she can be playing for the first time.
		_musics[kStudioMusic].stop();
		_sceneValues[kPianoAlpha] = 0;
		playTomTom();
	}
	if (_state.flags[kSnailHeight515])
		updatePianoRoom();
	else
		placeSnail();
}

void NextBigThingEngine::updatePianoRoom() {
	const byte state = _actors[kAnneMarie].state();
	const bool hasTomTom = _state.flags[kUsedTomTomWithAnneMarie515] > 1 && (state < kTakesTomTom ||
		(state == kPutsTomTomDown && _actors[kAnneMarie].frame() < kTomTomMoves));
	const bool rises = _state.flags[kSnailRises515];
	_map.change(RoomMap::kHotspot, kTomTomSpot, hasTomTom ? kTomTomSpot : kLosAngelesSpot);
	_map.change(RoomMap::kHotspot, kLowerSnailSpot, rises ? 0 : kCoatRackSpot);
	_map.change(RoomMap::kHotspot, kUpperSnailSpot, rises ? kCoatRackSpot : 0);
	if (_state.flags[kTookCrank515])
		_map.change(RoomMap::kHotspot, kCrankSpot, 0);
}

void NextBigThingEngine::placeSnail() {
	// It goes up or down the wall, very slowly. Each time that Liz comes back it is somewhere else.
	const bool rises = _random.getRandomBit();
	_state.flags[kSnailRises515] = rises;
	_state.flags[kSnailHeight515] = rises ? 110 - _random.getRandomNumber(39) : 140 + _random.getRandomNumber(29);
	updatePianoRoom();
}

bool NextBigThingEngine::playPianoRoomEntrance(bool atOnce) {
	byte &visited = _state.flags[kVisitedRoom515];
	placeSnail();
	comeFromElevator(atOnce && visited);
	if (!visited) {
		turnPlayer(facingSpot(kAnneMarieSpot));
		say(0, 0);
		visited = 1;
		showGoal(29, TextStore::textId(_room.id, 0, 1));
	}
	return true;
}

void NextBigThingEngine::startPiano(uint fadeIn) {
	// This piece has no end.
	playTheme(115, kMusicVolume, fadeIn, 0, kStudioMusic);
	_musics[kStudioMusic].setPiece(115, 0, 0);
}

void NextBigThingEngine::playTomTom() {
	_actors[kAnneMarie].set(kPlaysTomTom);
	_sceneValues[kRounds] = kPlayedRounds + 1;
	playTheme(116, 1, 0, 0, kMomentMusic);
}

bool NextBigThingEngine::playsTomTom() const {
	const byte state = _actors[kAnneMarie].state();
	return state == kTakesTomTom || state == kPlaysTomTom;
}

void NextBigThingEngine::drawPianoRoom() {
	const byte *flags = _state.flags;
	const Actor &anne = _actors[kAnneMarie];
	const byte state = anne.state();
	const uint frame = anne.frame();
	const bool gives = _animation == kGiveTomTomChunk && _frame >= kLizHasTomTom && state != kTakesTomTom;
	// Between these two moments the piano is in front, and it is not solid any more.
	const bool goesAway = (state == kTakesTomTom && frame >= kPianoMoves) || state == kPlaysTomTom ||
		(state == kPutsTomTomDown && frame > kPianoMoves);
	const bool moves = state >= kTakesTomTom && frame >= kTomTomMoves;
	drawActor(1);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawAnimation(kShamanChunk, _sceneValues[kShamanFrame]);
	if (flags[kTookDoll515])
		drawAnimation(kNoDollChunk, 0);
	if (!flags[kTookCrank515] && _animation != kTurnCrankChunk)
		drawAnimation(kCrankChunk, 9);
	drawAnimation(kSnailChunk, 2 * (flags[kTookJacket515] > 0) + flags[kSnailRises515], 255, Common::Point(0, flags[kSnailHeight515]));
	drawAnimation(kAnneMarieChunk, frame + (state == kListensToLiz ? face(_speaking && !isPlayerTalking()) : 0));
	if (!goesAway)
		drawAnimation(kPianoChunk, 0, _sceneValues[kPianoAlpha]);
	if (flags[kUsedTomTomWithAnneMarie515] > 1 || gives || state >= kTakesTomTom)
		drawAnimation(kTomTomChunk, gives ? MIN<uint>(_frame, kTomTomRests) : moves ? frame : (uint)kTomTomRests);
	if (goesAway)
		drawAnimation(kPianoChunk, 0, _sceneValues[kPianoAlpha]);
	drawActor(0);
}

void NextBigThingEngine::advancePianoRoom() {
	const Actor &anne = _actors[kAnneMarie];
	int &alpha = _sceneValues[kPianoAlpha], &shaman = _sceneValues[kShamanFrame];
	byte *flags = _state.flags, &snail = flags[kSnailHeight515];
	advanceElevator(0.6f);
	advanceAnneMarie();
	const bool goesAway = anne.state() == kPlaysTomTom || (anne.state() == kTakesTomTom && anne.frame() >= kPianoMoves);
	alpha = goesAway ? MAX(alpha - 16, 0) : MIN(alpha + 16, 255);
	// In the painting there is a shaman, who dances with the tom-tom.
	if (anne.state() == kPlaysTomTom)
		shaman = (shaman + 1) % 45;
	if (_sceneValues[kSnailSteps]-- <= 0) {
		snail = flags[kSnailRises515] ? MAX(snail - 1, (int)kHighestSnail) : MIN(snail + 1, (int)kLowestSnail);
		_sceneValues[kSnailSteps] = kSnailTime;
	}
	if (flags[kUsedTomTomWithAnneMarie515] == 3 && !_busy && !_action.spot)
		_action.spot = kAnneMarieHasPlayed;
}

void NextBigThingEngine::advanceAnneMarie() {
	Actor &anne = _actors[kAnneMarie];
	const byte state = anne.state();
	const bool called = _sceneValues[kAnneMarieCalled];
	byte &played = _state.flags[kUsedTomTomWithAnneMarie515];
	int &rounds = _sceneValues[kRounds];
	if (state == kPlaysPiano && called && !anne.frame())
		// She goes on until the end of a measure.
		anne.set(kTurnsToLiz);
	else if (state == kListensToLiz && !called)
		anne.set(kTurnsToPiano);
	else if (state == kPlaysTomTom && anne.isAtEnd() && (rounds > 0 || _sceneValues[kIsInPainting]))
		anne.setFrame(91);
	else if (state == kPlaysTomTom && anne.isAtEnd())
		anne.set(kPutsTomTomDown);
	else
		anne.advance();

	if (state == kPlaysTomTom && anne.frame() == 91)
		rounds = rounds > 0 ? rounds - 1 : (int)kPlayedRounds;
	if (state == kPutsTomTomDown && anne.frame() == 77)
		playEffect(126, 0.42f);
	if (anne.state() == state) {
		if (state == kPutsTomTomDown)
			updatePianoRoom();
		return;
	}
	if (state == kTurnsToLiz) {
		_musics[kStudioMusic].fadeOut(100);
	} else if (state == kTurnsToPiano) {
		startPiano(100);
	} else if (anne.state() == kPlaysTomTom) {
		playTomTom();
	} else if (state == kPlaysTomTom) {
		_musics[kMomentMusic].fadeOut(100);
		played = MAX<byte>(played, 3);
	}
}

void NextBigThingEngine::pianoRoomAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kElevatorSpot:
		if (playsTomTom()) {
			turnPlayer(facingSpot(kAnneMarieSpot));
			say(1, nextLine(kWentToElevator515, 2));
			break;
		}
		if (!_atOnce)
			walkToSpot(kElevatorSpot);
		takeElevator();
		break;
	case kAnneMarieSpot:
		anneMarieAction(verb, item);
		break;
	case kRitualSpot:
		if (item)
			say(11, 0);
		else if (verb == kLook)
			lookAtRitual();
		else
			enterRitual();
		break;
	case kTomTomSpot:
		if (item == kDoll)
			say(14, 0);
		else if (item)
			speak(TextStore::textId(500, 72, 0));
		else if (verb == kLook)
			say(12, nextLine(kSeenTomTom515, 2));
		else
			say(13, 0);
		break;
	case kLosAngelesSpot:
		if (item)
			say(18, nextLine(kUsedItemWithLosAngeles515, 2));
		else if (verb == kLook)
			say(16, nextLine(kSeenLosAngeles515, 3));
		else
			say(17, nextLine(kWentToLosAngeles515, 2));
		break;
	case kBusinessDiplomaSpot:
	case kMusicDiplomaSpot: {
		// After the first one that she reads she thinks of both.
		const bool business = spot == kBusinessDiplomaSpot;
		const uint row = business ? 19 : 21, first = business ? 2 : 0;
		byte &seen = flags[business ? kSeenDiploma515 : kSeenDiploma515_2], &other = flags[business ? kSeenDiploma515_2 : kSeenDiploma515];
		if (verb == kUse) {
			say(row + 1, 0);
			break;
		}
		if (!seen) {
			say(row, 0);
			if (!other)
				say(19, 1);
		} else {
			say(row, seen == 1 ? (business ? 2 : 1) : first + _random.getRandomBit());
		}
		seen = MIN(seen + 1, 2);
		break;
	}
	case kCrankSpot:
		if (verb == kLook || !flags[kSeenCrank515]) {
			say(23, 0);
			flags[kSeenCrank515] = 1;
		}
		if (verb == kLook)
			break;
		walkToSpot(kCrankSpot);
		animate(kTurnCrankChunk, 1, 8, kCrankChunk);
		playEffect(125, 0.91f);
		animate(kTurnCrankChunk, 9, 30, kCrankChunk);
		flags[kTookCrank515] = 1;
		updatePianoRoom();
		take(kDreamCrank, 24, 0);
		break;
	case kCoatRackSpot:
		coatRackAction(verb, item);
		break;
	case kAnneMarieHasPlayed:
		walkToSpot(kAnneMarieSpot);
		callAnneMarie(4, 30);
		say(4, 31);
		_sceneValues[kAnneMarieCalled] = 0;
		flags[kUsedTomTomWithAnneMarie515] = 4;
		showGoal(29, TextStore::textId(_room.id, 4, 40));
		break;
	default:
		break;
	}
}

void NextBigThingEngine::callAnneMarie(uint row, uint variant) {
	_sceneValues[kAnneMarieCalled] = 1;
	say(row, variant);
	waitForActor(kAnneMarie, kListensToLiz);
}

void NextBigThingEngine::anneMarieAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &played = flags[kUsedTomTomWithAnneMarie515], &seen = flags[kSeenAnneMarie515];
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			// Some of what she thinks of her is the same as in the studio of Queenie.
			if (seen < 4)
				say(2, seen++);
			else
				speak(TextStore::textId(kQueeniesStudio, 2, _random.getRandomBit()));
		} else if (playsTomTom()) {
			turnPlayer(facingSpot(kAnneMarieSpot));
			say(3, 0);
		} else {
			walkToSpot(kAnneMarieSpot);
			talkToAnneMarie();
		}
		break;
	case kTomTom:
	case kSheetMusic:
		if (hasItem(kSheetMusic)) {
			callAnneMarie(4, 20);
			say(4, 21);
			giveTomTom();
		} else if (played) {
			say(4, 10);
		} else {
			callAnneMarie(4, 0);
			for (uint i = 1; i < 4; ++i)
				say(4, i);
			played = 1;
			_held = 0;
		}
		_sceneValues[kAnneMarieCalled] = 0;
		break;
	case kDreamTickets:
		if (flags[kUsedTicketsWithAnneMarie515]) {
			say(6, 5);
		} else {
			for (uint i = 0; i < 5; ++i)
				say(6, i);
			flags[kUsedTicketsWithAnneMarie515] = 1;
		}
		break;
	case kDreamBracelet:
		say(7, 0);
		break;
	case kDoll:
		say(8, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::giveTomTom() {
	animate(kGiveTomTomChunk, 1, 8);
	playStep(0.38f);
	animate(kGiveTomTomChunk, 9, 13);
	playEffect(126, 0.38f);
	animate(kGiveTomTomChunk, 14, 14);
	_actors[kAnneMarie].set(kTakesTomTom);
	animate(kGiveTomTomChunk, 15, 21);
	playStep(0.37f);
	animate(kGiveTomTomChunk, 22, 23);
	removeItem(kTomTom);
	removeItem(kSheetMusic);
	_state.flags[kUsedTomTomWithAnneMarie515] = 2;
}

void NextBigThingEngine::lookAtRitual() {
	byte &seen = _state.flags[kSeenRitual515];
	if (_state.flags[kUsedTomTomWithAnneMarie515] < 2) {
		say(9, nextLine(kSeenRitual515, 2));
	} else if (!hasItem(kDoll)) {
		// Then it moves, and it has something that she could take.
		say(9, seen < 3 ? 2 : seen < 4 ? 1 : 1 + _random.getRandomBit());
		seen = CLIP<byte>(seen + 1, 3, 4);
	} else {
		say(9, seen < 5 || _random.getRandomBit() ? 3 : 0);
		seen = 5;
	}
}

void NextBigThingEngine::enterRitual() {
	byte &took = _state.flags[kTookDoll515];
	if (!playsTomTom()) {
		turnPlayer(facingSpot(kRitualSpot));
		say(10, nextLine(kUsedRitual515, 2));
		return;
	}
	if (took) {
		say(10, 22);
		return;
	}
	_sceneValues[kIsInPainting] = 1;
	walkToSpot(kRitualSpot);
	animate(kEnterPaintingChunk, 1, 9);
	playMovie("VE52", true, 1, 293);
	listenFromPainting();
	playEffect(135);
	playMovie("VE52", true, 294);
	_closeup.free();
	took = 1;
	_sceneValues[kIsInPainting] = 0;
	animate(kEnterPaintingChunk, 11, 12);
	playStep(0.31f);
	animate(kEnterPaintingChunk, 13, 14);
	playStep(0.3f);
	animate(kEnterPaintingChunk, 15, 20);
	placePlayer(_room.hotspots[kRitualSpot].walkPoint, 5);
	if (_state.flags[kUsedTomTomWithAnneMarie515] > 3) {
		_sceneValues[kAnneMarieCalled] = 1;
		walkToSpot(kAnneMarieSpot);
		waitForActor(kAnneMarie, kListensToLiz);
		say(4, 30);
		say(10, 20);
		_sceneValues[kAnneMarieCalled] = 0;
	}
	take(kDoll, 10, 21);
}

void NextBigThingEngine::listenFromPainting() {
	// Liz only sees the room from there, and hears Anne-Marie who gets up and answers the telephone, on the right.
	static const struct {
		uint16 sample, time;
	} voices[] = {{131, 600}, {132, 500}, {133, 400}, {134, 300}};
	const uint kStepsTime = 1148;
	Effect &voice = _ownEffects[7];
	playEffect(127, 1);
	_musics[kMomentMusic].fadeOut(20);
	for (uint i = 0; i < 3; ++i) {
		playEffect(130, 1);
		wait(kStepsTime);
	}
	wait(4000 - 3 * kStepsTime);
	playEffect(128, 1);
	wait(1000);
	_voiceSide = 1;
	say(10, 2);
	for (uint i = 0; i < ARRAYSIZE(voices); ++i) {
		playEffect(voice, voices[i].sample, 1, 1);
		wait(voices[i].time);
		voice.stop();
		say(10, 3 + i);
	}
	say(10, 7);
	playEffect(129, 1);
	wait(500);
	playEffect(130, 1);
	wait(kStepsTime);
	playEffect(130, 1);
	wait(2000 - kStepsTime);
	say(10, 8);
	wait(300);
	say(10, 9);
	wait(300);
	_voiceSide = 0.5f;
	playTheme(116, 1, 0, 0, kMomentMusic);
}

void NextBigThingEngine::coatRackAction(Verb verb, byte item) {
	byte &took = _state.flags[kTookJacket515];
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(25, took ? 1 + nextLine(kSeenCoatRack515, 2) : 0);
		} else if (took) {
			turnPlayer(facingSpot(kCoatRackSpot));
			say(25, took < 3 ? 5 + took++ : 6 + _random.getRandomBit());
		} else if (playsTomTom()) {
			turnPlayer(facingSpot(kAnneMarieSpot));
			say(26, 0);
			say(26, 1);
		} else {
			walkToSpot(kAnneMarieSpot);
			callAnneMarie(26, 2);
			say(26, 3);
			_sceneValues[kAnneMarieCalled] = 0;
			say(26, 4);
			walkToSpot(kCoatRackSpot);
			if (_state.flags[kSnailRises515])
				animate(kTakeJacketChunk, 2, 6);
			else
				animate(kTakeJacketChunk, 9, 14);
			took = 1;
			take(kDreamJacket, 26, 5);
		}
		break;
	case kClamp:
		say(27, 0);
		break;
	case kDreamBracelet:
		say(28, 1);
		break;
	case kMagnet:
		say(29, 0);
		break;
	case kApple:
		say(30, 0);
		break;
	case kKnife:
		say(31, 0);
		break;
	case kDreamParachute:
		say(32, 0);
		break;
	case kDreamJacket:
		say(33, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToAnneMarie() {
	byte &talked = _state.flags[kTalkedToAnneMarie515];
	_sceneValues[kAnneMarieCalled] = 1;
	setUpAnneMarieDialogue();
	if (talked) {
		say(90, 10);
		say(91, 10);
	} else {
		for (uint i = 0; i < 3; ++i) {
			say(90, i);
			say(91, i);
		}
		talked = 1;
	}
	_inConversation = true;
	while (running()) {
		waitForActor(kAnneMarie, kListensToLiz);
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0) {
			say(92, 30);
			say(93, 30);
			break;
		}
		if (!menu)
			anneMarieReply(option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	_sceneValues[kAnneMarieCalled] = 0;
}

void NextBigThingEngine::setUpAnneMarieDialogue() {
	static const struct {
		Flag asked;
		byte variant;
	} voodoo[] = {{kAsked515_92_0, 0}, {kAsked515_92_1, 1}, {kAsked515_92_2, 2}, {kAsked515_92_3, 3}, {kAsked515_92_4, 4}},
		sister[] = {{kAsked515_92_13, 13}, {kAsked515_92_14, 14}, {kAsked515_92_15, 15}, {kAsked515_92_16, 16}};
	const byte *flags = _state.flags, played = flags[kUsedTomTomWithAnneMarie515];
	_dialogue.clear();
	// What happened with a doll when they were children: one question after the other, and then all of them again.
	uint next = 0;
	while (next < ARRAYSIZE(voodoo) && flags[voodoo[next].asked])
		++next;
	for (uint i = 0; i < ARRAYSIZE(voodoo); ++i)
		_dialogue.setOption(0, i, i == next, 0, 92, i, 93, i);
	_dialogue.setOption(0, 5, next == ARRAYSIZE(voodoo), 1, 92, 7);
	// The tom-tom.
	_dialogue.setOption(0, 6, !played, 0, 92, 10, 93, 10);
	_dialogue.setOption(0, 7, played == 1, 0, 92, 11, 93, 11);
	_dialogue.setOption(0, 8, played > 1, Dialogue::kEnd, 92, 12, 93, 12);
	next = 0;
	while (next < ARRAYSIZE(sister) && flags[sister[next].asked])
		++next;
	if (next == ARRAYSIZE(sister))
		next = _random.getRandomNumber(3);
	for (uint i = 0; i < ARRAYSIZE(sister); ++i)
		_dialogue.setOption(0, 9 + i, i == next, 0, 92, sister[i].variant, 93, sister[i].variant);
	// What has just happened to Liz.
	const bool told = flags[kAsked515_92_20], thrilling = told && !flags[kAsked515_92_21] && flags[kTookSheetMusic516];
	_dialogue.setOption(0, 13, !told, 0, 92, 20, 93, 20);
	_dialogue.setOption(0, 14, thrilling, 0, 92, 21, 93, 21);
	_dialogue.setOption(0, 15, told && !thrilling && !flags[kAsked515_92_22] && flags[kTookDoll515], 0, 92, 22, 93, 22);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 30, 93, 30);
	for (uint i = 0; i < 4; ++i)
		_dialogue.setOption(1, i, true, 1, 92, 1 + i, 93, 1 + i);
	_dialogue.setOption(1, 4, true, 1, 94, 40, 95, 40);
	_dialogue.setOption(1, 19, true, 0, 94, 41);
}

void NextBigThingEngine::anneMarieReply(uint option) {
	static const struct {
		byte option;
		Flag asked;
	} answers[] = {
		{0, kAsked515_92_0}, {1, kAsked515_92_1}, {2, kAsked515_92_2}, {3, kAsked515_92_3}, {4, kAsked515_92_4},
		{9, kAsked515_92_13}, {10, kAsked515_92_14}, {11, kAsked515_92_15}, {12, kAsked515_92_16}, {13, kAsked515_92_20},
		{14, kAsked515_92_21}, {15, kAsked515_92_22}
	};
	for (const auto &answer : answers) {
		if (answer.option == option)
			_state.flags[answer.asked] = 1;
	}
	if (option < 4) {
		_dialogue.showOption(0, option + 1);
	} else if (option == 4) {
		say(92, 5);
		say(93, 5);
		say(92, 6);
	} else if (option == 8) {
		_actors[kAnneMarie].set(kTakesTomTom);
		updatePianoRoom();
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
