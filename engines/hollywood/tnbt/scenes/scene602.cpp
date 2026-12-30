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

enum { kMonstersChunk = 4, kGlassChunk = 7, kButtonChunk = 9, kFlyChunk, kGiveChunk, kBraceletChunk, kRobotHeadChunk };
enum { kLaboratorySpot = 1, kFlySpot, kImmaterialManSpot, kPoetSpot, kBigAlbertSpot, kBoxSpot };
enum { kFlyCalled };
enum { kPoet, kImmaterialMan, kBigAlbert, kMonsterCount, kGlass = kMonsterCount, kFly };

// Behind the glass each monster looks to one side, and then to the other one. Later they have their tea.
enum { kMonsterRests, kMonsterLooksAside, kMonsterTurns, kMonsterTurnsBack, kMonsterHasTea };
enum { kGlassIsDown, kGlassIsUp, kGlassGoesUp, kGlassGoesDown };
// Fly works in the back of the cave, and comes when Dan calls him.
enum {
	kFlyWorks, kFlyComes, kFlyListens, kFlyLeaves, kFlyTakesHead, kFlyTakesBracelet, kFlyScratches, kFlyRubsHands,
	kFlyShakesWings
};

void NextBigThingEngine::enterIceCave() {
	static const AnimationState monsterStates[][5] = {
		{{0, 0, 0}, {24, 24, 1}, {19, 23, 1}, {23, 19, 0}, {43, 43, 4}},
		{{0, 0, 0}, {23, 23, 1}, {19, 22, 1}, {22, 19, 0}, {70, 70, 4}},
		{{0, 0, 0}, {23, 23, 1}, {19, 22, 1}, {22, 19, 0}, {42, 42, 4}}
	};
	static const AnimationState glassStates[] = {{0, 0, 0}, {10, 10, 1}, {1, 9, 1}, {9, 1, 0}};
	static const AnimationState flyStates[] = {
		{0, 0, 0}, {1, 17, 2}, {18, 18, 2}, {74, 80, 0}, {85, 98, 0}, {103, 115, 0}, {37, 45, 2}, {47, 58, 2}, {60, 72, 2}
	};
	for (uint i = 0; i < kMonsterCount; ++i) {
		_actors[i].setStates(monsterStates[i]);
		_actors[i].set(_state.flags[kChapter6Phase600] == 3 ? kMonsterHasTea : kMonsterRests);
		_actors[i].pause(30 + _random.getRandomNumber(49));
	}
	_actors[kGlass].setStates(glassStates);
	_actors[kFly].setStates(flyStates);
}

bool NextBigThingEngine::playIceCaveEntrance(uint way) {
	_state.flags[kTalkedToMonsters602] = 0;
	if (way != 2)
		return false;
	// The second part of the chapter starts here.
	const RoomInfo::Hotspot &fly = _room.hotspots[kFlySpot];
	_state.flags[kVisitedRoom602] = 1;
	playMovie("VF06");
	playMusic(kLaboratoryMusic, 6, kMusicVolume);
	_actors[kFly].set(kFlyListens);
	_sceneValues[kFlyCalled] = 1;
	placePlayer(fly.walkPoint, fly.facing);
	for (uint i = 10; i <= 14; ++i)
		say(0, i);
	showGoal(32, TextStore::textId(_room.id, 0, 20));
	showGoal(33, TextStore::textId(_room.id, 0, 21));
	for (uint i = 30; i <= 33; ++i)
		say(0, i);
	say(1, 34);
	say(0, 35);
	_sceneValues[kFlyCalled] = 0;
	return true;
}

void NextBigThingEngine::drawIceCave() {
	const Actor &fly = _actors[kFly];
	drawMonster(kBigAlbert);
	drawAnimation(kFlyChunk, fly.frame() + (fly.state() == kFlyListens ? face(_speaking && !isPlayerTalking()) : 0));
	drawMonster(kPoet);
	drawMonster(kImmaterialMan);
	if (fly.state() == kFlyTakesHead || fly.state() == kFlyTakesBracelet)
		drawAnimation(fly.state() == kFlyTakesHead ? kRobotHeadChunk : kBraceletChunk, fly.frame());
	drawAnimation(kGlassChunk, _actors[kGlass].frame());
	drawActor(false);
}

void NextBigThingEngine::drawMonster(uint number) {
	static const byte speakers[] = {15, 13, 12};
	const Actor &monster = _actors[number];
	const bool moves = monster.state() == kMonsterTurns || monster.state() == kMonsterTurnsBack;
	drawAnimation(kMonstersChunk + number, monster.frame() + (moves ? 0 : face(_speaking && _speaker == speakers[number])));
}

void NextBigThingEngine::advanceIceCave() {
	Actor &glass = _actors[kGlass];
	if (glass.state() == kGlassGoesDown && glass.isAtEnd())
		playEffect(41, 0.75f);
	glass.advance();
	for (uint i = 0; i < kMonsterCount; ++i) {
		Actor &monster = _actors[i];
		const byte state = monster.state();
		if (state == kMonsterTurns || state == kMonsterTurnsBack) {
			monster.advance();
			if (monster.state() != state)
				monster.pause(30 + _random.getRandomNumber(49));
		} else if (state != kMonsterHasTea && !(_speaking && !isPlayerTalking()) && !monster.isPaused()) {
			monster.set(state == kMonsterRests ? kMonsterTurns : kMonsterTurnsBack);
		}
	}
	advanceIceCaveFly();
}

void NextBigThingEngine::advanceIceCaveFly() {
	Actor &fly = _actors[kFly];
	const byte state = fly.state();
	const bool called = _sceneValues[kFlyCalled];
	if (state == kFlyWorks) {
		if (called)
			moveIceCaveFly(kFlyComes);
	} else if (state == kFlyListens) {
		if (!called) {
			moveIceCaveFly(kFlyLeaves);
		} else if (!(_speaking && !isPlayerTalking()) && !fly.isPaused()) {
			const uint chance = _random.getRandomNumber(99);
			if (chance < 20)
				moveIceCaveFly(chance < 5 ? kFlyScratches : chance < 10 ? kFlyRubsHands : kFlyShakesWings);
		}
	} else {
		fly.advance();
		if (fly.state() == kFlyListens)
			moveIceCaveFly(kFlyListens);
		else if (fly.state() == kFlyComes && fly.frame() == 11)
			playEffect(44, 0.35f);
	}
}

void NextBigThingEngine::moveIceCaveFly(byte state) {
	static const byte sounds[] = {0, 45, 0, 46, 46, 46, 26, 27, 47};
	_actors[kFly].set(state);
	if (state == kFlyListens)
		_actors[kFly].pause(12 + _random.getRandomNumber(49));
	else
		playEffect(sounds[state], 0.35f);
}

void NextBigThingEngine::iceCaveAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kLaboratorySpot:
		if (!_atOnce)
			walkInView(Common::Point((_state.position.x + 1320) / 2, 1199), 0xff, false);
		enter(kLaboratory, 2, _atOnce);
		break;
	case kFlySpot:
		iceCaveFlyAction(verb, item);
		break;
	case kImmaterialManSpot:
	case kPoetSpot:
	case kBigAlbertSpot:
		monsterAction(spot, verb, item);
		break;
	case kBoxSpot:
		if (verb == kLook || (!flags[kTookTeaBag602] && !flags[kSeenBox602])) {
			flags[kSeenBox602] = 1;
			say(21, 0);
		}
		if (verb == kLook)
			break;
		if (flags[kTookTeaBag602]) {
			refuse();
		} else {
			animate(kGiveChunk, 51, 57);
			flags[kTookTeaBag602] = 1;
			take(kTeaBag, 22, 0);
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::iceCaveFlyAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenProfessorFly602];
	const bool hasHead = flags[kUsedRobotHeadWithProfessorFly602], hasBracelet = flags[kUsedBraceletWithProfessorFly602];
	const bool lastPart = flags[kChapter6Phase600] == 3;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!lastPart)
				say(2, nextLine(kSeenProfessorFly602, 2));
			else if (!flags[kTalkedToProfessorFly602])
				say(2, 3);
			else
				say(2, seen < 3 || _random.getRandomBit() ? 4 : 1);
			if (lastPart && flags[kTalkedToProfessorFly602])
				seen = 3;
			break;
		}
		_sceneValues[kFlyCalled] = 1;
		say(3, 0);
		waitForActor(kFly, kFlyListens);
		say(3, hasHead && hasBracelet ? 4 : hasHead ? 2 : hasBracelet ? 3 : 1);
		if (lastPart)
			flags[kTalkedToProfessorFly602] = 1;
		break;
	case kRobotHead:
	case kBracelet:
		giveToFly(item);
		break;
	case kRoboticBat:
	case kChipExtractor: {
		const uint row = item == kRoboticBat ? 6 : 8;
		_sceneValues[kFlyCalled] = 1;
		say(row, 0);
		waitForActor(kFly, kFlyListens);
		say(row, 1);
		if (item == kChipExtractor && !flags[kUsedChipExtractorWithProfessorFly602]) {
			say(8, 2);
			flags[kUsedChipExtractorWithProfessorFly602] = 1;
		}
		break;
	}
	case kReallyBigThing:
		say(7, 0);
		break;
	case kPipe:
		say(9, 0);
		break;
	case kTeaBag:
		say(10, 0);
		break;
	default:
		break;
	}
	_sceneValues[kFlyCalled] = 0;
}

void NextBigThingEngine::giveToFly(byte item) {
	// He needs both the chip in the robot head and the glass in the bracelet.
	static const struct {
		byte first, shows, gives, hides, last;
	} frames[] = {{22, 34, 40, 45, 47}, {2, 6, 11, 18, 18}};
	const bool head = item == kRobotHead;
	const uint chunk = head ? kRobotHeadChunk : kBraceletChunk;
	const auto &frame = frames[head];
	byte *flags = _state.flags;
	animate(kGiveChunk, frame.first, frame.shows - 1);
	animate(kGiveChunk, frame.shows, frame.gives - 1, chunk);
	playEffect(head ? 42 : 43, 0.35f);
	animate(kGiveChunk, frame.gives, frame.hides - 1, chunk);
	animate(kGiveChunk, frame.hides, frame.last);
	_sceneValues[kFlyCalled] = 1;
	say(4, 0);
	waitForActor(kFly, kFlyListens);
	say(head ? 4 : 5, head);
	removeItem(item);
	flags[head ? kUsedRobotHeadWithProfessorFly602 : kUsedBraceletWithProfessorFly602] = 1;
	if (flags[kUsedRobotHeadWithProfessorFly602] && flags[kUsedBraceletWithProfessorFly602]) {
		say(5, 1);
		say(5, 2);
		_musics[kLaboratoryMusic].fadeOut(2500);
		flags[kChapter6Phase600] = 2;
		showGoal(32, TextStore::textId(_room.id, 5, 10));
		playMovie("VF08");
		stopSounds();
		startChapter5(true);
		return;
	}
	say(4, 2);
	waitForActor(kFly, kFlyListens);
	_sceneValues[kFlyCalled] = 0;
	moveIceCaveFly(head ? kFlyTakesHead : kFlyTakesBracelet);
	waitForActor(kFly, kFlyWorks);
}

void NextBigThingEngine::monsterAction(byte spot, Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kTalk) {
			// Every third time Dan listens to their game first.
			byte &count = _state.flags[kTalkedToMonsters602];
			if (!count)
				listenToMonsters();
			say(12, _random.getRandomNumber(3));
			count = (count + 1) % 3;
		} else if (spot == kImmaterialManSpot) {
			say(11, _random.getRandomBit());
		} else if (spot == kPoetSpot) {
			say(19, nextLine(kSeenPoet602, 2));
		} else {
			say(20, nextLine(kSeenBigAlbert602, 2));
		}
		break;
	case kSteamGun:
		if (spot == kImmaterialManSpot)
			cleanImmaterialMan();
		else
			say(14, 0);
		break;
	case kRoboticBat:
		say(15, 0);
		break;
	case kChipExtractor:
		say(16, 0);
		break;
	case kTeaBag:
		say(17, 0);
		break;
	case kPipe:
		say(18, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::openGlass() {
	// Only a button on the wall lets Dan hear what they say, and be heard.
	walkToSpot(kImmaterialManSpot);
	animate(kButtonChunk, 1, 4);
	playEffect(40, 0.75f);
	animate(kButtonChunk, 5, 7);
	_actors[kGlass].set(kGlassGoesUp);
	animate(kButtonChunk, 8, 11);
	hold(kButtonChunk, 11, -1, true);
	waitForActor(kGlass, kGlassIsUp);
}

void NextBigThingEngine::listenToMonsters() {
	// They play a game where one says the first letter of something, and the other two guess. Who starts is always another one.
	byte &last = _state.flags[kStartedGame602];
	uint who;
	do {
		who = _random.getRandomNumber(2);
	} while (who + 1 == last);
	last = who + 1;
	const uint question = 10 * (who + 1), letter = _random.getRandomNumber(2), answers = 40 + 18 * who + 6 * letter;
	openGlass();
	for (uint i = 0; i < 5; ++i)
		say(12, question + i);
	say(12, question + 5 + letter);
	say(12, answers + _random.getRandomNumber(2));
	say(12, answers + 3 + _random.getRandomNumber(2));

	animate(kButtonChunk, 10, 9);
	playEffect(40, 0.75f);
	animate(kButtonChunk, 8, 4);
	_actors[kGlass].set(kGlassGoesDown);
	animate(kButtonChunk, 3, 1);
	waitForActor(kGlass, kGlassIsDown);
}

void NextBigThingEngine::cleanImmaterialMan() {
	// Without his paint nobody can see him, and this is how the story ends.
	_held = 0;
	say(13, 0);
	openGlass();
	say(13, 1);
	_musics[kLaboratoryMusic].fadeOut(1000);
	playMovie("VF13");
	_state.flags[kUsedSteamGunWithImmaterialMan602] = 1;
	showGoal(35, TextStore::textId(_room.id, 13, 30));
	stopSounds();
	playEnding();
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
