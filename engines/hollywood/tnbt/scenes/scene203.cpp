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
	kNearRopesChunk = 4, kFarRopesChunk, kScratchesChunk, kNoShipRopeChunk, kNoRopeChunk, kPoetChunk, kLogoChunk, kScratchChunk,
	kTakeRopeChunk, kSeagullChunk
};
enum { kShipSpot = 2, kRopeSpot, kPoetOfPainSpot, kBlackboardSpot, kStudiosSpot, kZeppelinSpot, kGalleonSpot };
enum { kCalled, kSeagull, kSeagullFrame, kSeagullsGone };
enum { kPoet };

void NextBigThingEngine::enterPier() {
	// The poet is not there at the beginning. Then he writes, until somebody calls him.
	static const AnimationState poetStates[] = {
		{43, 43, 0}, {1, 14, 4}, {119, 121, 3}, {15, 34, 1}, {0, 0, 2}, {36, 40, 6}, {41, 41, 6}, {40, 36, 4},
		{49, 56, 9}, {57, 57, 9}, {56, 49, 4}, {76, 87, 12}, {88, 88, 12}, {107, 114, 9}
	};
	byte *flags = _state.flags;
	_actors[kPoet].setStates(poetStates);
	_map.change(RoomMap::kZone, 2, 0);
	if (flags[kWentToShip203] == 2)
		flags[kWentToShip203] = 1;
	showPoet(flags[kTalkedToPoetOfPain203]);
	updatePier();
}

void NextBigThingEngine::showPoet(bool there) {
	_actors[kPoet].set(there ? 4 : 0);
	_map.change(RoomMap::kHotspot, 4, there ? 4 : 0);
}

void NextBigThingEngine::updatePier() {
	const byte *flags = _state.flags;
	RoomInfo::Hotspot &ship = _room.hotspots[kShipSpot];
	if (flags[kUsedClawWithBlackboard203])
		_room.hotspots[kBlackboardSpot].itemApproaches.erase(kClaw);
	// Dan does not go on board before he knows why.
	ship.leavesAtOnce = flags[kChapter2Phase];
	ship.approaches[kGo] = flags[kChapter2Phase] ? RoomInfo::kWalkAway : flags[kWentToShip203] == 2 ? RoomInfo::kTurn : RoomInfo::kWalk;
	if (flags[kTookRope203])
		_map.change(RoomMap::kHotspot, 3, 0);
}

bool NextBigThingEngine::playPierEntrance(uint way) {
	byte *flags = _state.flags;
	if (way == 1 && !flags[kVisitedRoom203])
		flags[kVisitedRoom203] = 1;
	if (way != 2 || flags[kVisitedRoom203] != 1)
		return false;
	// Dan meets the poet when he comes from the ship.
	placePlayer(Common::Point(1200, 535), 4, 3);
	showPoet(true);
	walkToSpot(kPoetOfPainSpot);
	talkToPoet();
	flags[kVisitedRoom203] = 2;
	return true;
}

void NextBigThingEngine::drawPier() {
	const byte *flags = _state.flags;
	const byte state = _actors[kPoet].state();
	if (flags[kUsedClawWithBlackboard203])
		drawAnimation(kScratchesChunk, 0);
	if (flags[kUsedRopeWithTrapdoor206])
		drawAnimation(kNoShipRopeChunk, 0);
	if (flags[kTookRope203])
		drawAnimation(kNoRopeChunk, 0);
	drawAnimation(kLogoChunk, _time / kFrameTime % 96);
	if (_sceneValues[kSeagull])
		drawAnimation(kSeagullChunk + _sceneValues[kSeagull] - 1, _sceneValues[kSeagullFrame]);
	if (state)
		drawAnimation(kPoetChunk, _actors[kPoet].frame() + (state == 9 || state == 12 ? face(_speaking && !isPlayerTalking()) : 0));
	drawActor(false);
	// What is nearer goes by faster.
	drawAnimation(kFarRopesChunk, 0, 255, Common::Point((744 - _camera.x) / 2, 0));
	drawAnimation(kNearRopesChunk, 0, 255, Common::Point(-_camera.x, 0));
}

bool NextBigThingEngine::isPoetStill() const {
	const byte state = _actors[kPoet].state();
	return state == 4 || state == 6 || state == 9 || state == 12;
}

void NextBigThingEngine::advancePoet() {
	Actor &poet = _actors[kPoet];
	const bool called = _sceneValues[kCalled];
	switch (poet.state()) {
	case 0:
		return;
	case 3:
		if (!poet.isAtEnd())
			poet.advance();
		else if (called)
			poet.set(4);
		else
			poet.set(_random.getRandomNumber(9) ? 3 : 1);
		break;
	case 4:
		if (!called && !_random.getRandomNumber(14))
			poet.set(2);
		break;
	default:
		poet.advance();
		break;
	}
	if (poet.frame() == 3)
		playEffect(31 + _random.getRandomBit());
	else if (poet.frame() == 40)
		playEffect(34);
	else if (poet.frame() == 86)
		playEffect(35);
}

void NextBigThingEngine::advancePier() {
	static const uint16 lastFrames[] = {720, 720, 335};
	advancePoet();
	// Now and then a seagull flies by, each one a single time.
	int &seagull = _sceneValues[kSeagull], &frame = _sceneValues[kSeagullFrame], &gone = _sceneValues[kSeagullsGone];
	if (seagull) {
		if (frame < lastFrames[seagull - 1])
			++frame;
		else
			seagull = 0;
		return;
	}
	for (uint next = _random.getRandomNumber(99) / 4; next < ARRAYSIZE(lastFrames) && !seagull; ++next) {
		if (!(gone & (1 << next))) {
			seagull = next + 1;
			frame = 0;
			gone |= 1 << next;
		}
	}
}

void NextBigThingEngine::pierAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kShipSpot:
		shipAction(verb, item);
		break;
	case kRopeSpot:
		ropeAction(verb, item);
		break;
	case kPoetOfPainSpot:
		poetAction(verb, item);
		break;
	case kBlackboardSpot:
		blackboardAction(verb, item);
		break;
	case kStudiosSpot:
		if (verb == kLook)
			say(25, nextLine(kSeenStudios203, 2));
		else
			say(26, nextLine(kWentToStudios203, 2));
		break;
	case kZeppelinSpot:
		if (verb == kLook) {
			say(27, nextLine(kSeenZeppelin203, 2));
		} else if (!flags[kChapter2Phase]) {
			say(26, 0);
			wait(160);
			say(26, 1);
		} else {
			say(28, 0);
		}
		break;
	case kGalleonSpot:
		if (verb == kLook) {
			say(29, flags[kSeenGalleon203]);
			if (flags[kSeenGalleon203] == 3) {
				turnPlayer(4);
				say(29, 4);
			}
			flags[kSeenGalleon203] = (1 + flags[kSeenGalleon203]) % 4;
		} else {
			say(30, 5 + nextLine(kWentToGalleon203, 2));
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::shipAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const byte phase = flags[kChapter2Phase];
	switch (item) {
	case kNoItem:
		if (phase) {
			enter(kFlysShip, 1, _atOnce);
		} else if (flags[kWentToShip203] == 2) {
			say(2, 5);
		} else {
			if (flags[kWentToShip203] == 0) {
				say(2, 0);
				wait(1000);
				say(2, 1);
				wait(2000);
				say(2, 2);
				turnPlayer(4);
			} else {
				say(2, 4);
				wait(160);
			}
			say(2, 3);
			flags[kWentToShip203] = 2;
			updatePier();
		}
		break;
	case kHat:
		say(3, 0);
		break;
	case kBat:
	case kClaw:
		if (!phase) {
			say(item == kBat ? 4 : 5, 0);
		} else {
			say(4, 1);
			wait(160);
			say(4, 1 + phase);
		}
		break;
	case kSoulExtractor:
		say(6, 0);
		break;
	case kSprayCans:
		inventoryLine(55, 0);
		wait(160);
		inventoryLine(55, 1);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::ropeAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(8, !flags[kUsedRope203] ? 0 : 1);
		} else {
			if (nextLine(kUsedRope203, 2)) {
				say(9, 2);
			} else {
				say(9, 0);
				wait(160);
				say(9, 1);
			}
		}
		break;
	case kClaw:
		animate(kTakeRopeChunk, 1, 9);
		playEffect(30, 0.52f);
		animate(kTakeRopeChunk, 10, 12);
		flags[kTookRope203] = 1;
		updatePier();
		take(kRope, 10, 0);
		break;
	case kSoulExtractor:
		inventoryLine(52, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::poetAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(12, !flags[kTalkedToPoetOfPain203] ? 0 : flags[kTalkedToProfessorFly204] < 4 ? 1 : 0);
		else
			talkToPoet();
		break;
	case kSaltAndLemon:
		if (!flags[kTalkedToPoetOfPain203]) {
			say(14, 0);
		} else {
			removeItem(kSaltAndLemon);
			walkToSpot(kPoetOfPainSpot);
			say(14, 1);
			callPoet();
			say(91, 1);
			say(14, 2);
			_musics[kDayMusic].leave();
			playMovie("VB16");
			listenToPoem(14, 23);
			flags[kUsedSaltAndLemonWithPoetOfPain203] = 1;
		}
		break;
	case kSoulExtractor:
		if (!flags[kTalkedToPoetOfPain203]) {
			say(14, 0);
		} else {
			removeItem(kSoulExtractor);
			walkToSpot(kPoetOfPainSpot);
			say(14, 1);
			callPoet();
			say(91, 1);
			say(15, 0);
			_musics[kDayMusic].leave();
			playMovie("VB17");
			listenToPoem(15, 20);
			flags[kUsedSoulExtractorWithPoetOfPain203] = 1;
		}
		break;
	case kBat:
		if (!flags[kTalkedToPoetOfPain203]) {
			say(14, 0);
		} else if (!flags[kUsedBatWithPoetOfPain203]) {
			walkToSpot(kPoetOfPainSpot);
			say(14, 1);
			callPoet();
			say(91, 1);
			say(17, 0);
			say(17, 1);
			say(17, 2);
			say(91, 1);
			leavePoet();
			flags[kUsedBatWithPoetOfPain203] = 1;
			say(17, 3);
		} else {
			say(17, 4);
		}
		break;
	case kClaw:
		if (!flags[kTalkedToPoetOfPain203]) {
			say(14, 0);
		} else if (!flags[kUsedClawWithPoetOfPain203]) {
			walkToSpot(kPoetOfPainSpot);
			say(14, 1);
			callPoet();
			say(91, 1);
			say(18, 0);
			say(17, 1);
			say(18, 1);
			say(91, 1);
			leavePoet();
			flags[kUsedClawWithPoetOfPain203] = 1;
			say(17, 3);
		} else {
			say(17, 4);
		}
		break;
	case kRope:
		if (!flags[kTalkedToPoetOfPain203]) {
			say(14, 0);
		} else if (!flags[kUsedRopeWithPoetOfPain203]) {
			walkToSpot(kPoetOfPainSpot);
			say(14, 1);
			callPoet();
			say(91, 1);
			say(19, 0);
			say(17, 1);
			say(19, 1);
			say(91, 1);
			leavePoet();
			say(17, 3);
			flags[kUsedRopeWithPoetOfPain203] = 1;
		} else {
			say(17, 4);
		}
		break;
	case kSprayCans:
		if (!flags[kTalkedToPoetOfPain203]) {
			say(14, 0);
		} else if (!flags[kUsedSprayCansWithPoetOfPain203]) {
			walkToSpot(kPoetOfPainSpot);
			say(14, 1);
			callPoet();
			say(91, 1);
			say(20, 0);
			say(20, 1);
			say(20, 2);
			say(20, 3);
			wait(160);
			say(20, 4);
			leavePoet();
			say(20, 5);
			flags[kUsedSprayCansWithPoetOfPain203] = 1;
		} else {
			say(20, 6);
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::blackboardAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kUsedClawWithBlackboard203]) {
				say(21, 0);
				if (flags[kSeenBlackboard203] && _random.getRandomNumber(99) >= 25)
					return;
				wait(160);
				flags[kSeenBlackboard203] = 1;
				say(21, 1);
			} else {
				say(21, 2);
			}
		} else {
			say(22, _random.getRandomNumber(2));
		}
		break;
	case kSprayCans:
		inventoryLine(55, 0);
		wait(160);
		inventoryLine(55, 1);
		break;
	case kClaw:
		if (!flags[kTalkedToPoetOfPain203]) {
			speak(TextStore::textId(0, 53, 0));
		} else {
			_held = 0;
			walkToSpot(kBlackboardSpot);
			say(23, 2);
			animate(kScratchChunk, 1, 9);
			playStep(0.35f, -1, true);
			animate(kScratchChunk, 10, 14);
			playEffect(36, 0.35f);
			animate(kScratchChunk, 15, 24);
			flags[kUsedClawWithBlackboard203] = 1;
			updatePier();
			_musics[kDayMusic].leave();
			playMovie("VB15");
			placePlayer(_room.hotspots[kPoetOfPainSpot].walkPoint, _room.hotspots[kPoetOfPainSpot].facing);
			_sceneValues[kCalled] = 1;
			_actors[kPoet].set(9);
			listenToPoem(23, 20);
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::setUpPoetDialogue() {
	const byte *flags = _state.flags;
	_dialogue.clear();
	if (flags[kTalkedToProfessorFly204] < 4)
		_dialogue.setOption(0, 0, true, 1, 92, 0, 93, 0);
	if (flags[kChapter2Phase] == 2) {
		if (!flags[kAsked204_92_23])
			_dialogue.setOption(0, 1, true, 0, 92, 1, 93, 1);
		else
			_dialogue.setOption(0, 2, true, 0, 92, 2, 93, 2);
	}
	_dialogue.setOption(0, 3, true, 2, 92, 10);
	if (!flags[kAsked203_92_11])
		_dialogue.setOption(0, 4, true, 0, 92, 11, 93, 11);
	else
		_dialogue.setOption(0, 5, true, 3, 92, 12);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 20, 93, 20);
	_dialogue.setOption(1, 0, true, 1, 94, 0);
	if (flags[kUsedClawWithBlackboard203] == 1)
		_dialogue.setOption(1, 1, true, 1, 94, 1);
	if (flags[kUsedSoulExtractorWithPoetOfPain203] == 1)
		_dialogue.setOption(1, 2, true, 1, 94, 2);
	if (flags[kUsedSaltAndLemonWithPoetOfPain203] == 1)
		_dialogue.setOption(1, 3, true, 1, 94, 3);
	_dialogue.setOption(1, 4, true, 1, 94, 4, 95, 4);
	if (!flags[kUsedClawWithBlackboard203] || !flags[kUsedSoulExtractorWithPoetOfPain203] || !flags[kUsedSaltAndLemonWithPoetOfPain203])
		_dialogue.setOption(1, 5, true, 1, 94, 5, 95, 5);
	_dialogue.setOption(1, 6, true, 0, 94, 6);
	_dialogue.setOption(2, 2, true, 2, 94, 12, 95, 12);
	_dialogue.setOption(2, 0, false, 2, 94, 10, 95, 10);
	_dialogue.setOption(2, 1, false, 2, 94, 11, 95, 11);
	_dialogue.setOption(2, 7, false, 2, 94, 20, 95, 20);
	_dialogue.setOption(2, 8, false, 2, 94, 21, 95, 21);
	_dialogue.setOption(2, 9, false, 2, 94, 23, 95, 20);
	_dialogue.setOption(2, 10, false, 2, 94, 25, 95, 25);
	static const byte among[] = {0, 1, 7, 8, 9, 10};
	_dialogue.showOptions(2, 2, among, _random);
	_dialogue.setOption(2, 3, false, 2, 94, 13, 95, 13);
	_dialogue.setOption(2, 4, false, 2, 94, 14, 95, 14);
	_dialogue.setOption(2, 5, false, 2, 94, 15, 95, 15);
	_dialogue.setOption(2, 6, false, 2, 94, 16, 95, 12);
	_dialogue.setOption(2, 19, true, 0, 94, 26);
	_dialogue.setOption(3, 0, false, 3, 96, 0, 97, 0);
	_dialogue.setOption(3, 1, false, 3, 96, 1, 97, 1);
	_dialogue.setOption(3, 2, false, 3, 96, 2, 97, 2);
	_dialogue.setOption(3, 3, false, 3, 96, 3, 97, 3);
	_dialogue.setOption(3, 4, false, 3, 96, 4, 97, 4);
	_dialogue.showOptions(3, 3, 5, _random);
	_dialogue.setOption(3, 19, true, 0, 96, 10);
}

void NextBigThingEngine::callPoet() {
	_sceneValues[kCalled] = 1;
	waitForActor(kPoet, 4);
	_actors[kPoet].set(8);
	waitForActor(kPoet, 9);
}

void NextBigThingEngine::leavePoet() {
	_actors[kPoet].set(10);
	_sceneValues[kCalled] = 0;
}

void NextBigThingEngine::recitePoem(uint row, uint variant, bool thinks) {
	if (thinks) {
		_actors[kPoet].set(10);
		waitForActor(kPoet, 4);
		_actors[kPoet].set(5);
		waitForActor(kPoet, 6);
		wait(1000 + _random.getRandomNumber(499));
		_actors[kPoet].set(7);
		waitForActor(kPoet, 4);
		_actors[kPoet].set(8);
		waitForActor(kPoet, 9);
	}
	_actors[kPoet].set(11);
	waitForActor(kPoet, 12);
	say(row, variant);
	_actors[kPoet].set(13);
	waitForActor(kPoet, 9);
}

void NextBigThingEngine::listenToPoem(uint row, uint variant) {
	for (uint i = 20; i <= 22; ++i)
		say(14, i);
	recitePoem(row, variant, true);
	say(14, 24);
	say(14, 25);
	leavePoet();
	leaveTheme();
}

void NextBigThingEngine::askPoet() {
	setUpPoetDialogue();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 20);
			say(93, 20);
			break;
		}
		poetReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
}

void NextBigThingEngine::poetReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 2:
		say(92, 3);
		break;
	case 3:
		if (!flags[kAsked203_92_10]) {
			say(93, 10);
			flags[kAsked203_92_10] = 1;
		}
		break;
	case 4:
		flags[kAsked203_92_11] = 1;
		break;
	case 5:
		if (flags[kAsked203_92_12])
			return;
		say(92, 13);
		flags[kAsked203_92_12] = 1;
		break;
	case 100:
		recitePoem(91, 3, false);
		break;
	case 101:
		recitePoem(23, 20, false);
		break;
	case 102:
		recitePoem(15, 20, false);
		break;
	case 103:
		recitePoem(14, 23, false);
		break;
	case 202:
	case 203:
	case 204:
	case 205:
		_dialogue.showOption(2, option + 1);
		break;
	case 206:
		_dialogue.showOption(2, 3);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToPoet() {
	byte *flags = _state.flags;
	if (!flags[kTalkedToPoetOfPain203]) {
		playPoetTheme(0);
		say(90, 0);
		callPoet();
		say(91, 2);
		recitePoem(91, 3, true);
		say(90, 4);
		say(91, 4);
		say(90, 5);
		flags[kTalkedToPoetOfPain203] = 1;
	} else {
		byte &greeting = flags[kTalkedToPoetOfPain203_2];
		playPoetTheme(kAnywhere);
		say(90, 10);
		callPoet();
		say(91, 10 + greeting);
		greeting = (greeting + 1) % 6;
		askPoet();
	}
	leavePoet();
	leaveTheme();
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
