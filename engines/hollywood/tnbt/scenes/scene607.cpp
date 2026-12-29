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
	kReaperChunk = 6, kEvaChunk, kSearchJacketChunk, kTalkChunk, kTakeNoteChunk, kSearchPurseChunk, kPurseChunk, kNoteChunk,
	kGoThroughDoorChunk, kDoorChunk
};
enum { kHallwaySpot = 1, kPurseSpot, kChairSpot, kReaperSpot, kEvaSpot, kJacketSpot };
enum { kEvaCalled, kReaperCalled, kSearchStep };
enum { kEva, kReaper, kTalkingDan };
enum { kReaperSpeaker = 16, kEvaSpeaker = 38 };
// The last option of the dialogue.
enum { kLeave = 6 };

// Eva Morte looks at herself in a mirror, and turns to who talks to her. When she blinks there it is another frame.
enum {
	kEvaAdmiresHerself, kEvaLicksHerLips, kEvaTurnsToDan, kEvaLooksAtDan, kEvaTurnsToMirror, kEvaTurnsToReaper,
	kEvaLooksAtReaper, kEvaTurnsBackToDan
};
enum { kEvaBlinks = 16 };
enum {
	kReaperRests, kReaperIsBored, kReaperTurnsToDan, kReaperLooksAtDan, kReaperTurnsFromDan, kReaperTurnsToEva,
	kReaperLooksAtEva, kReaperTurnsFromEva
};
enum { kDanIsSilent, kDanGetsNearer, kDanLooksAtEva, kDanDrawsBack, kDanTurnsToReaper, kDanLooksAtReaper, kDanTurnsToEva };

void NextBigThingEngine::enterStudio() {
	static const AnimationState evaStates[] = {
		{0, 0, 0}, {1, 15, 0}, {17, 20, 3}, {21, 21, 3}, {20, 17, 0}, {40, 43, 6}, {44, 44, 6}, {43, 40, 3}
	};
	static const AnimationState reaperStates[] = {
		{0, 0, 0}, {1, 30, 0}, {57, 60, 3}, {61, 61, 3}, {60, 57, 0}, {31, 35, 6}, {36, 36, 6}, {35, 31, 0}
	};
	static const AnimationState danStates[] = {
		{0, 0, 0}, {1, 7, 2}, {8, 8, 2}, {7, 1, 0}, {27, 32, 5}, {33, 33, 5}, {32, 27, 2}
	};
	_actors[kEva].setStates(evaStates);
	_actors[kEva].pause(36 + _random.getRandomNumber(36));
	_actors[kReaper].setStates(reaperStates);
	_actors[kTalkingDan].setStates(danStates);
}

bool NextBigThingEngine::playStudioEntrance(bool atOnce) {
	if (!atOnce) {
		animate(kGoThroughDoorChunk, 26, 28);
		playStep(0.9f);
		animate(kGoThroughDoorChunk, 29, 31);
		playEffect(62, 0.9f);
		animate(kGoThroughDoorChunk, 32, 33);
	}
	placePlayer(_room.hotspots[kHallwaySpot].walkPoint, 5);
	if (!_state.flags[kVisitedRoom607]) {
		say(90, 0);
		walkToSpot(kEvaSpot);
		talkToEva(true);
		_state.flags[kVisitedRoom607] = 1;
	}
	return true;
}

void NextBigThingEngine::drawStudio() {
	const Actor &eva = _actors[kEva], &reaper = _actors[kReaper];
	// The purse and the door move together with Dan.
	uint door = 0;
	if (_animation == kGoThroughDoorChunk && _frame < 32)
		door = _frame > 25 ? _frame - 17 : CLIP<int>(_frame - 5, 0, 7);
	uint evaFrame = eva.frame(), reaperFrame = reaper.frame();
	if (eva.state() == kEvaLooksAtDan || eva.state() == kEvaLooksAtReaper)
		evaFrame += face(_speaking && _speaker == kEvaSpeaker);
	else if (eva.state() == kEvaAdmiresHerself && isBlinking())
		evaFrame = kEvaBlinks;
	if (reaper.state() == kReaperLooksAtDan || reaper.state() == kReaperLooksAtEva)
		reaperFrame += face(_speaking && _speaker == kReaperSpeaker);
	drawAnimation(kPurseChunk, _animation == kSearchPurseChunk && _frame > 15 ? _frame - 15 : 0);
	if (!_state.flags[kTookNote607])
		drawAnimation(kNoteChunk, 0);
	drawAnimation(kDoorChunk, door);
	drawAnimation(kEvaChunk, evaFrame);
	drawAnimation(kReaperChunk, reaperFrame);
	drawActor(false);
}

void NextBigThingEngine::advanceStudio() {
	Actor &eva = _actors[kEva], &reaper = _actors[kReaper], &dan = _actors[kTalkingDan];
	if (eva.state() != kEvaAdmiresHerself) {
		eva.advance();
		if (eva.state() == kEvaAdmiresHerself)
			eva.pause(36 + _random.getRandomNumber(36));
	} else if (!_sceneValues[kEvaCalled] && !eva.isPaused()) {
		eva.set(kEvaLicksHerLips);
	}
	if (reaper.state() == kReaperRests && !_sceneValues[kReaperCalled])
		reaper.set(kReaperIsBored);
	else
		reaper.advance();

	if (dan.state() != kDanIsSilent) {
		dan.advance();
		hold(kTalkChunk, dan.frame(), -1, dan.state() == kDanLooksAtEva || dan.state() == kDanLooksAtReaper);
		if (dan.state() == kDanIsSilent)
			_animation = -1;
	}
	// While he talks he goes on looking for something in the purse.
	int &step = _sceneValues[kSearchStep];
	if (step) {
		if (_frame == 24 || _frame == 32)
			step = _frame == 24 ? 1 : -1;
		hold(kSearchPurseChunk, _frame + step);
	}
}

void NextBigThingEngine::studioAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kHallwaySpot:
		if (!_atOnce) {
			animate(kGoThroughDoorChunk, 1, 5);
			playEffect(61, 0.91f);
			animate(kGoThroughDoorChunk, 6, 17);
			playStep(0.9f);
			animate(kGoThroughDoorChunk, 18, 23);
		}
		enter(kCorridor, 2, _atOnce);
		break;
	case kPurseSpot:
		purseAction(verb, item);
		break;
	case kChairSpot:
		chairAction(verb);
		break;
	case kReaperSpot:
		reaperAction(verb, item);
		break;
	case kEvaSpot:
		evaAction(verb, item);
		break;
	case kJacketSpot:
		if (verb == kLook) {
			say(20, nextLine(kSeenJacket607, 2));
		} else {
			byte &used = flags[kUsedJacket607];
			if (!used) {
				animate(kSearchJacketChunk, 1, 4);
				playEffect(63, 0.8f);
				animate(kSearchJacketChunk, 5, 26);
			}
			if (!used || (used > 1 && _random.getRandomBit()))
				say(0, 0);
			else
				say(21, 1);
			used = MIN(used + 1, 2);
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::purseAction(Verb verb, byte item) {
	byte &took = _state.flags[kTookBigThing607];
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(2, took > 0);
		} else if (!took) {
			findBigThing();
		} else if (took == 1) {
			say(3, 20);
			openPurse();
			animate(kSearchPurseChunk, 31, 25);
			_ownEffects[9].stop();
			closePurse(24);
			say(3, 21);
			took = 2;
		} else {
			say(3, took < 4 ? 20 + took++ : 22 + _random.getRandomBit());
		}
		break;
	case kBracelet:
		say(4, 0);
		break;
	case kReallyBigThing:
		say(5, 0);
		break;
	default:
		if (took)
			say(6, 0);
		else
			refuse();
		break;
	}
}

void NextBigThingEngine::openPurse() {
	walkToSpot(kPurseSpot);
	animate(kSearchPurseChunk, 1, 10);
	playStep(0.2f);
	animate(kSearchPurseChunk, 11, 18);
	playEffect(_ownEffects[9], 60, 0.25f, 1, GameAudio::kLoop);
	animate(kSearchPurseChunk, 19, 32);
}

void NextBigThingEngine::closePurse(uint frame) {
	animate(kSearchPurseChunk, frame, 2);
	playStep(0.2f);
	animate(kSearchPurseChunk, 1, 0);
}

void NextBigThingEngine::findBigThing() {
	// It is the purse of Liz, and in it there is what Dan has been looking for since the first chapter.
	static const byte parts[] = {1, 27, 40, 56};
	Effect &noise = _ownEffects[9];
	Music &music = _musics[kCorridorMusic];
	int &step = _sceneValues[kSearchStep];
	say(3, 0);
	openPurse();
	hold(kSearchPurseChunk, 32);
	step = -1;
	say(3, 1);
	addItem(kBracelet);
	noise.set(0, 0.25f);
	showItem(kBracelet, 3, 2, 3, -1, _room.id);
	noise.set(1, 0.25f);
	_quiet = true;
	music.fadeTo(0, 3000);
	say(3, 4);
	noise.stop();
	step = 0;

	// What Dan imagines.
	playMusic(kGreatMomentMusic, 10, 1);
	playMovie("VF14", true, parts[0], parts[1] - 1);
	wait(3000);
	playTheme(11, 1, 0, 0, kThoughtMusic);
	for (uint i = 1; i < ARRAYSIZE(parts); ++i) {
		say(3, 9 + i);
		playMovie("VF14", true, parts[i], i + 1 < ARRAYSIZE(parts) ? parts[i + 1] - 1 : 85);
	}
	_musics[kThoughtMusic].fadeOut(4000);
	music.fadeTo(kMusicVolume, 3000);
	_quiet = false;
	addItem(kReallyBigThing);
	showItem(kReallyBigThing, 3, 13, -1, -1, _room.id);
	closePurse(7);
	placePlayer(_room.hotspots[kPurseSpot].walkPoint, _room.hotspots[kPurseSpot].facing);
	say(3, 14);
	_state.flags[kTookBigThing607] = 1;
}

void NextBigThingEngine::chairAction(Verb verb) {
	byte *flags = _state.flags;
	byte &took = flags[kTookNote607];
	if (verb == kLook || !flags[kSeenChair607]) {
		say(7, !took ? 0 : flags[kUsedNoteWithHiddenElevator604] ? 2 : 1);
		flags[kSeenChair607] = 1;
	}
	if (verb == kLook)
		return;
	if (took) {
		say(8, took < 3 ? took++ : 1 + _random.getRandomBit());
		return;
	}
	animate(kTakeNoteChunk, 1, 3);
	playStep(0.2f, -1, false, 0.7f);
	animate(kTakeNoteChunk, 4, 6);
	took = 1;
	take(kNote, 8, 0);
}

void NextBigThingEngine::reaperAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(9, nextLine(kSeenGrimReaper607, 3));
		else
			say(10, nextLine(kTalkedToGrimReaper607, 2));
		break;
	case kRoboticBat:
		say(11, 0);
		break;
	case kBracelet:
		say(12, 0);
		break;
	case kReallyBigThing:
		say(13, 0);
		break;
	default:
		speak(TextStore::textId(0, 54, 3));
		break;
	}
}

void NextBigThingEngine::evaAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(15, nextLine(kSeenEvaMorte607, 3));
		else
			talkToEva(false);
		break;
	case kRoboticBat:
		say(17, 0);
		break;
	case kBracelet:
		say(18, 0);
		break;
	case kReallyBigThing:
		say(13, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToEva(bool first) {
	_actors[kTalkingDan].set(kDanGetsNearer);
	waitForActor(kTalkingDan, kDanLooksAtEva);
	_sceneValues[kEvaCalled] = 1;
	say(90, first ? 1 : 10);
	waitForActor(kEva, kEvaAdmiresHerself);
	turnEva(kEvaTurnsToDan);
	if (first)
		meetEva();
	setUpEvaDialogue();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 70);
			say(93, 70);
			evaReply(kLeave);
			break;
		}
		evaReply(option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	_sceneValues[kEvaCalled] = 0;
	_actors[kEva].set(kEvaTurnsToMirror);
	_actors[kTalkingDan].set(kDanDrawsBack);
	waitForActor(kTalkingDan, kDanIsSilent);
	_animation = -1;
}

void NextBigThingEngine::meetEva() {
	Actor &reaper = _actors[kReaper];
	say(91, 1);
	say(90, 2);
	say(91, 2);
	say(90, 3);
	turnEva(kEvaTurnsToReaper);
	say(91, 3);
	turnDan(true);
	callReaper(kReaperTurnsToEva);
	for (uint i = 4; i < 7; ++i) {
		say(91, i);
		turnDan(i == 5);
	}
	reaper.set(kReaperTurnsFromEva);
	say(91, 7);
	leaveReaper();
	turnEva(kEvaTurnsBackToDan);
}

void NextBigThingEngine::turnEva(byte state) {
	_actors[kEva].set(state);
	waitForActor(kEva, state == kEvaTurnsToReaper ? kEvaLooksAtReaper : kEvaLooksAtDan);
}

void NextBigThingEngine::turnDan(bool toReaper) {
	// He can change his mind before he has finished.
	Actor &dan = _actors[kTalkingDan];
	const byte state = dan.state(), wanted = toReaper ? kDanTurnsToReaper : kDanTurnsToEva;
	const uint frame = dan.frame();
	if (state == wanted || state == (toReaper ? kDanLooksAtReaper : kDanLooksAtEva))
		return;
	dan.set(wanted);
	if (state == kDanTurnsToReaper || state == kDanTurnsToEva)
		dan.setFrame(frame);
}

void NextBigThingEngine::callReaper(byte state) {
	_sceneValues[kReaperCalled] = 1;
	waitForActor(kReaper, kReaperRests);
	_actors[kReaper].set(state);
	waitForActor(kReaper, state + 1);
}

void NextBigThingEngine::leaveReaper() {
	Actor &reaper = _actors[kReaper];
	if (reaper.state() == kReaperLooksAtDan || reaper.state() == kReaperLooksAtEva)
		reaper.set(reaper.state() + 1);
	waitForActor(kReaper, kReaperRests);
	_sceneValues[kReaperCalled] = 0;
}

void NextBigThingEngine::quarrel() {
	// They call each other names, and then they love each other again.
	for (uint i = 4; i < 10; ++i) {
		turnDan(i % 2);
		say(93, i);
	}
}

void NextBigThingEngine::setUpEvaDialogue() {
	const byte *flags = _state.flags, reason = flags[kAsked607_92_60];
	const bool asksAboutFilm = flags[kSeenDoor604] && flags[kAsked607_92_40];
	const bool second = reason == 1 || (reason > 1 && _random.getRandomBit());
	_dialogue.clear();
	_dialogue.setOption(0, 0, true, 0, 92, 0, 93, 0);
	_dialogue.setOption(0, 1, true, 0, 92, 20);
	_dialogue.setOption(0, 2, !asksAboutFilm, 0, 92, 40, 93, 40);
	_dialogue.setOption(0, 3, asksAboutFilm, 0, 92, 50, 93, 50);
	_dialogue.setOption(0, 4, !second, 0, 92, 60, 93, 60);
	_dialogue.setOption(0, 5, second, 0, 92, 62, 93, 62);
	_dialogue.setOption(0, kLeave, true, Dialogue::kEnd, 92, 70, 93, 70);
}

void NextBigThingEngine::evaReply(uint option) {
	byte *flags = _state.flags;
	switch (option) {
	case 0:
		callReaper(kReaperTurnsToEva);
		turnDan(true);
		say(93, 1);
		if (!flags[kAsked607_92_0]) {
			say(92, 2);
			turnDan(false);
			turnEva(kEvaTurnsToReaper);
			say(93, 2);
			turnDan(true);
			say(93, 3);
			quarrel();
			say(92, 10);
			_actors[kEva].set(kEvaTurnsBackToDan);
			flags[kAsked607_92_0] = 1;
		}
		break;
	case 1: {
		// They like five pairs of things.
		byte &count = flags[kAsked607_92_20];
		const bool isNew = count < 5;
		const uint pair = isNew ? count++ : _random.getRandomNumber(4);
		say(93, 20 + 2 * pair);
		callReaper(kReaperTurnsToEva);
		turnDan(true);
		say(93, 21 + 2 * pair);
		if (isNew && (pair == 1 || pair == 4)) {
			turnEva(kEvaTurnsToReaper);
			quarrel();
			_actors[kEva].set(kEvaTurnsBackToDan);
		}
		break;
	}
	case 2:
		callReaper(kReaperTurnsToDan);
		turnDan(true);
		say(93, 41);
		if (!flags[kAsked607_92_40]) {
			say(92, 42);
			say(93, 42);
			turnDan(false);
			say(93, 43);
			turnDan(true);
			say(93, 44);
			say(92, 45);
			flags[kAsked607_92_40] = 1;
		}
		break;
	case 3:
		callReaper(kReaperTurnsToDan);
		turnDan(true);
		say(93, 51);
		leaveReaper();
		turnDan(false);
		if (!flags[kAsked607_92_50]) {
			say(93, 52);
			callReaper(kReaperTurnsToEva);
			for (uint i = 53; i <= 58; ++i) {
				if (i == 54)
					turnEva(kEvaTurnsToReaper);
				turnDan(i % 2);
				say(93, i);
			}
			_actors[kEva].set(kEvaTurnsBackToDan);
			flags[kAsked607_92_50] = 1;
		}
		break;
	case 4:
	case 5:
		callReaper(kReaperTurnsToDan);
		turnDan(true);
		say(93, option == 4 ? 61 : 63);
		flags[kAsked607_92_60] = MIN(flags[kAsked607_92_60] + 1, 2);
		break;
	case kLeave:
		callReaper(kReaperTurnsToDan);
		say(93, 71);
		break;
	default:
		break;
	}
	leaveReaper();
	turnDan(false);
	waitForActor(kTalkingDan, kDanLooksAtEva);
	waitForActor(kEva, kEvaLooksAtDan);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
