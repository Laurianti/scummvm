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
	kComeInChunk = 5, kGoOutChunk, kFlyChunk, kVisitorChunk, kCameraChunk, kTakeCameraChunk, kLightsChunk, kFanChunk, kHatchChunk,
	kFetusChunk, kOnScaleChunk, kScaleChunk, kFishesChunk, kNearFishesChunk = 19, kTestChunk
};
enum { kDockSpot = 1, kProfessorFlySpot, kScaleSpot, kCameraSpot, kPortholeSpot, kConsoleSpot, kTableSpot, kTankSpot };
enum { kCalled, kWanted, kTesting, kHatchFrame, kHatchWanted, kFishes, kFishesFrame, kFishesTime };
// Dan while he talks to Professor Fly, that comes down from the ceiling.
enum { kVisitor, kFly };
// What Dan has to do in the talk.
enum { kGoOn, kStandUp, kSitDown, kLookAtTest };
static const uint kHatchClosed = 12;

// The test of Professor Fly has four pictures, each one with some wrong answers. Dan finds the right one in a poem.
static const struct Test {
	Flag done, poem, wrong;
	byte rightOption, firstVariant, rightVariant;
} tests[] = {
	{kTalkedToProfessorFly204_3, kTalkedToPoetOfPain203, kAsked204_96_10, 4, 10, 16},
	{kTalkedToProfessorFly204_4, kUsedClawWithBlackboard203, kAsked204_96_60, 3, 60, 64},
	{kTalkedToProfessorFly204_5, kUsedSaltAndLemonWithPoetOfPain203, kAsked204_96_70, 4, 70, 74},
	{kTalkedToProfessorFly204_6, kUsedSoulExtractorWithPoetOfPain203, kAsked204_96_80, 1, 80, 84}
};
enum { kFirstTestMenu = 5, kForgetTest = 19 };

void NextBigThingEngine::enterFlysShip() {
	// He sits down in front of the console, and moves now and then.
	static const AnimationState visitorStates[] = {
		{-1, -1, 0}, {0, 0, 1}, {124, 124, 2}, {120, 123, 2}, {123, 120, 1}, {1, 2, 6}, {3, 3, 7}, {2, 1, 1},
		{22, 25, 9}, {26, 26, 10}, {64, 66, 6}, {45, 52, 12}, {53, 53, 13}, {54, 61, 9}, {68, 73, 15}, {74, 74, 16},
		{112, 114, 6}, {93, 100, 18}, {101, 101, 19}, {103, 110, 15}, {116, 119, 21}, {119, 119, 21}
	};
	static const AnimationState flyStates[] = {
		{-1, -1, 0}, {0, 0, 1}, {1, 17, 4}, {110, 118, 1}, {18, 18, 3}, {37, 45, 4}, {47, 58, 4}, {60, 72, 4},
		{74, 81, 9}, {81, 81, 9}, {81, 74, 4}, {82, 82, 12}, {101, 108, 4}
	};
	_actors[kVisitor].setStates(visitorStates);
	_actors[kVisitor].set(0);
	_actors[kFly].setStates(flyStates);
	_map.change(RoomMap::kZone, 5, 0);
	_sceneValues[kFishesTime] = 200 + _random.getRandomNumber(399);
	_sceneValues[kHatchFrame] = _sceneValues[kHatchWanted] = kHatchClosed;
	_sceneValues[kCalled] = !_state.flags[kVisitedRoom204] || _way == 2;
	moveFly(!_state.flags[kVisitedRoom204] ? 4 : _way == 2 ? 11 : 1);
	updateFlysShip();
}

void NextBigThingEngine::updateFlysShip() {
	const byte *flags = _state.flags;
	if (flags[kTookCamera204])
		_map.change(RoomMap::kHotspot, 4, 0);
	if (flags[kSeenTank204] > 1) {
		// Dan does not look at what is in the tank any more.
		_room.hotspots[kTankSpot].turnPoint = Common::Point(1334, 794);
		_room.hotspots[kTankSpot].nameVariant = 1;
	}
	if (flags[kAsked204_92_5] || flags[kAsked204_92_9])
		_room.hotspots[kScaleSpot].nameVariant = 1;
}

bool NextBigThingEngine::playFlysShipEntrance(uint way, bool atOnce) {
	byte *flags = _state.flags;
	if (way == 1) {
		placePlayer(Common::Point(798, 959), 3);
		if (!flags[kVisitedRoom204]) {
			++flags[kVisitedRoom204];
			_noises[0].stop();
			_noises[1].stop();
			setNoise(2, 2, 0.2f, 0.3f);
			playMovie("VB09");
			_noises[2].stop();
			setNoise(0, 76, 0.06f, 0.5f);
			startLine(_texts.find(TextStore::textId(_room.id, 91, 0)));
			comeThroughHatch();
			walkToSpot(kProfessorFlySpot);
			finishSpeech();
			talkToFly();
		} else if (!atOnce) {
			comeThroughHatch();
		}
		return true;
	}
	if (way != 2)
		return false;
	// Dan brings a picture of the car.
	placePlayer(_room.hotspots[kProfessorFlySpot].walkPoint, _room.hotspots[kProfessorFlySpot].facing);
	moveVisitor(6);
	say(0, 30);
	say(0, 31);
	showGoal(9, TextStore::textId(_room.id, 0, 32));
	leaveFly();
	return true;
}

void NextBigThingEngine::drawFlysShip() {
	const byte state = _actors[kFly].state(), visitor = _actors[kVisitor].state();
	const bool flyTalks = _speaking && !isPlayerTalking();
	if (!_state.flags[kTookCamera204])
		drawAnimation(kCameraChunk, 0);
	drawAnimation(kLightsChunk, _time / kFrameTime % 16);
	drawAnimation(kFanChunk, _time / kFrameTime % 6);
	drawAnimation(kHatchChunk, _sceneValues[kHatchFrame]);
	drawAnimation(kFetusChunk, _time / kFrameTime % 48);
	if (_companion != kScaleChunk)
		drawAnimation(kScaleChunk, 0);
	if (!_sceneValues[kFishesTime])
		drawAnimation(kFishesChunk + _sceneValues[kFishes], _sceneValues[kFishesFrame]);
	drawAnimation(kFlyChunk, _actors[kFly].frame() + (state == 4 || state == 11 ? face(flyTalks) : 0));
	drawAnimation(kNearFishesChunk, _time / kFrameTime % 200);
	if (visitor)
		drawAnimation(kVisitorChunk, _actors[kVisitor].frame() +
			(visitor == 6 || visitor == 9 || visitor == 15 ? face(isPlayerTalking()) : 0));
	else
		drawActor(false);
}

bool NextBigThingEngine::isVisitorStill() const {
	const byte state = _actors[kVisitor].state();
	return state == 0 || state == 6 || state == 9 || state == 15 || state == 21;
}

bool NextBigThingEngine::isFlyStill() const {
	const byte state = _actors[kFly].state();
	return state == 1 || state == 4 || state == 9 || state == 11;
}

void NextBigThingEngine::moveVisitor(byte state) {
	Actor &visitor = _actors[kVisitor];
	visitor.set(state);
	if (state == 6 || state == 9 || state == 15)
		visitor.pause(36 + _random.getRandomNumber(79));
	else if (state == 12 || state == 18)
		visitor.pause(6 + _random.getRandomNumber(19));
}

void NextBigThingEngine::advanceVisitor() {
	Actor &visitor = _actors[kVisitor];
	const byte state = visitor.state(), fly = _actors[kFly].state();
	const int wanted = _sceneValues[kWanted];
	switch (state) {
	case 0:
	case 21:
		return;
	case 1:
		// He sits down when Fly is near.
		if (wanted == kSitDown && (fly >= 4 || (fly == 2 && _actors[kFly].frame() > 9)))
			moveVisitor(5);
		return;
	case 2:
		if (wanted == kSitDown)
			moveVisitor(4);
		return;
	case 6:
	case 9:
	case 15: {
		if (isPlayerTalking())
			return;
		if (wanted == kGoOn) {
			const uint roll = visitor.isPaused() ? 99 : _random.getRandomNumber(99);
			if (roll < 20)
				moveVisitor(state == 6 ? (roll < 10 ? 8 : 14) : state + (roll < 10 ? 1 : 2));
		} else if (state != 6) {
			moveVisitor(state + 1);
		} else if (wanted != kSitDown) {
			moveVisitor(wanted == kStandUp ? 7 : 20);
		}
		return;
	}
	case 12:
	case 18:
		if (wanted != kGoOn || !visitor.isPaused())
			moveVisitor(state + 1);
		return;
	default:
		break;
	}
	const uint frame = visitor.frame();
	visitor.advance();
	if (visitor.state() != state) {
		moveVisitor(visitor.state());
		return;
	}
	if (frame == 122 && state == 3)
		playEffect(87, 0.43f);
	if ((frame == 122 && state == 3) || (frame == 121 && state == 4) || (frame == 71 && state == 14) || (frame == 113 && state == 16))
		playStep(0.43f);
}

void NextBigThingEngine::moveFly(byte state) {
	_actors[kFly].set(state);
	if (state == 3)
		_sceneValues[kWanted] = kStandUp;
	else if (state == 4)
		_actors[kFly].pause(12 + _random.getRandomNumber(49));
}

void NextBigThingEngine::advanceFly() {
	static const struct {
		byte frame, sample;
		float volume;
	} noises[] = {{1, 70, 1}, {12, 71, 0.7f}, {38, 72, 0.6f}, {47, 73, 0.6f}, {60, 74, 1}, {110, 75, 1}};
	Actor &fly = _actors[kFly];
	const byte state = fly.state();
	const bool called = _sceneValues[kCalled];
	switch (state) {
	case 1:
		if (called)
			moveFly(2);
		break;
	case 4:
		if (!called) {
			moveFly(3);
		} else if (_sceneValues[kTesting]) {
			moveFly(8);
		} else if ((!_speaking || isPlayerTalking()) && !fly.isPaused()) {
			const uint roll = _random.getRandomNumber(99);
			if (roll < 20)
				moveFly(roll < 5 ? 5 : roll < 10 ? 6 : 7);
		}
		break;
	case 9:
		break;
	case 11:
		if (!called)
			moveFly(12);
		break;
	default:
		fly.advance();
		if (fly.state() != state)
			moveFly(fly.state());
		break;
	}
	for (const auto &noise : noises) {
		if (noise.frame == fly.frame())
			playEffect(noise.sample, 0.48f, noise.volume);
	}
}

void NextBigThingEngine::advanceFlysShip() {
	advanceFly();
	advanceVisitor();
	int &hatch = _sceneValues[kHatchFrame];
	hatch += (hatch < _sceneValues[kHatchWanted]) - (hatch > _sceneValues[kHatchWanted]);
	// Now and then some fishes go by behind the window.
	int &frame = _sceneValues[kFishesFrame], &fishesTime = _sceneValues[kFishesTime];
	if (fishesTime) {
		--fishesTime;
	} else if (frame < (_sceneValues[kFishes] ? 38 : 58)) {
		++frame;
	} else {
		frame = 0;
		_sceneValues[kFishes] = _random.getRandomBit();
		fishesTime = 200 + _random.getRandomNumber(399);
	}
}

void NextBigThingEngine::flysShipAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kDockSpot:
		if (!_atOnce)
			goThroughHatch();
		enter(kPier, 2, _atOnce);
		break;
	case kProfessorFlySpot:
		professorFlyAction(verb, item);
		break;
	case kScaleSpot:
		scaleAction(verb, item);
		break;
	case kCameraSpot:
		if (verb == kLook) {
			say(12, 0);
		} else {
			animate(kTakeCameraChunk, 1, 4);
			playStep(0.41f);
			animate(kTakeCameraChunk, 5, 6);
			flags[kTookCamera204] = 1;
			take(kCamera, 13, 0);
			say(13, 1);
			say(13, 2);
			updateFlysShip();
		}
		break;
	case kPortholeSpot:
		portholeAction(verb, item);
		break;
	case kConsoleSpot:
		consoleAction(verb, item);
		break;
	case kTableSpot:
		tableAction(verb, item);
		break;
	case kTankSpot:
		tankAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::professorFlyAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (flags[kSeenProfessorFly204] < 2) {
				say(2, ++flags[kSeenProfessorFly204]);
			} else {
				say(2, 1 + _random.getRandomBit());
			}
		} else {
			talkToFly();
		}
		break;
	case kLizsRecorder:
		inventoryLine(51, 0);
		break;
	case kCamera:
		say(6, 0);
		break;
	case kBelt:
	case kRope:
		say(7, 0);
		break;
	default:
		say(5, 0);
		break;
	}
}

void NextBigThingEngine::scaleAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const bool known = flags[kAsked204_92_5] || flags[kAsked204_92_9];
	if (item == kLeaf) {
		if (known)
			breatheThroughLeaf();
		else
			speak(TextStore::textId(0, 53, 0));
	} else if (item) {
		inventoryLine(53, 0);
	} else if (verb == kLook) {
		say(8, !known ? 0 : flags[kUsedLeafWithScale204] ? 3 : flags[kUsedScale204] ? 2 : 1);
		flags[kSeenScale204] = 1;
	} else if (!known) {
		say(9, 0);
	} else if (!flags[kUsedLeafWithScale204]) {
		say(9, flags[kUsedScale204] ? 5 : 1);
		walkToSpot(kScaleSpot);
		breatheOnScale(!flags[kUsedScale204]);
		walkTo(2642, 935);
		if (!flags[kUsedScale204]) {
			say(9, 4);
			flags[kUsedScale204] = 1;
		}
	} else if (flags[kUsedScale204] < 2) {
		say(9, 6);
		say(9, 7);
		flags[kUsedScale204] = 2;
		say(9, 8);
	} else {
		say(9, 7);
	}
}

void NextBigThingEngine::portholeAction(Verb verb, byte item) {
	const byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(14, _random.getRandomBit());
		else
			say(15, 0);
		break;
	case kClaw:
		say(16, !flags[kUsedClawWithBlackboard203] ? 0 : 1);
		break;
	case kBat:
		say(17, 0);
		break;
	case kCamera:
		say(18, 0);
		break;
	case kSoulExtractor:
		say(19, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::consoleAction(Verb verb, byte item) {
	const byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(20, !flags[kAsked204_92_0] ? 0 : flags[kTalkedToProfessorFly204] < 4 ? 1 : 2);
		else
			say(21, !flags[kAsked204_92_0] ? 0 : flags[kTalkedToProfessorFly204] < 4 ? 1 : 2);
		break;
	case kBat:
		if (!flags[kAsked204_92_0])
			say(21, 0);
		else if (flags[kTalkedToProfessorFly204] < 4)
			say(22, 0);
		else
			say(21, 2);
		break;
	case kBaseballCard:
		say(23, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::tableAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	if (item) {
		say(26, 0);
	} else if (verb == kUse) {
		say(25, flags[kUsedTable204] < 2 ? flags[kUsedTable204]++ : _random.getRandomNumber(flags[kVisitedRoom203] < 2 ? 1 : 2));
	} else {
		const uint line = flags[kSeenTable204] && flags[kVisitedRoom203] == 2 ? _random.getRandomBit() * 2 : 0;
		flags[kSeenTable204] = 1;
		say(24, line);
		if (!line && flags[kUsedCameraWithFalconSpirit201])
			say(24, 1);
	}
}

void NextBigThingEngine::tankAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kSeenTank204]) {
				++flags[kSeenTank204];
				say(27, 0);
			} else if (flags[kSeenTank204] == 1) {
				say(27, 1);
				++flags[kSeenTank204];
				updateFlysShip();
				turnPlayer(WalkPath::facingTo(_state.position, _room.hotspots[kTankSpot].turnPoint, false));
				say(27, 2);
			} else {
				say(27, 3);
			}
		} else {
			say(28, 0);
		}
		break;
	case kCamera:
		say(29, 0);
		break;
	case kBelt:
		say(31, 0);
		break;
	case kSoulExtractor:
		say(32, 0);
		break;
	default:
		say(30, 0);
		break;
	}
}

void NextBigThingEngine::setUpTests() {
	// First come the pictures that Dan can already answer. Each right answer leads to the next picture.
	const byte *flags = _state.flags;
	Common::Array<byte> order;
	for (uint ready = 2; ready--;) {
		for (uint i = 0; i < ARRAYSIZE(tests); ++i) {
			if (!flags[tests[i].done] && (flags[tests[i].poem] > 0) == (ready == 1))
				order.push_back(i);
		}
	}
	const uint first = order.empty() ? 0 : kFirstTestMenu + order[0];
	if (!flags[kAsked204_92_0])
		_dialogue.setOption(0, 0, true, first, 92, 0, 93, 1);
	else
		_dialogue.setOption(0, 1, true, first, 92, 1);
	for (uint i = 0; i < order.size(); ++i) {
		const Test &test = tests[order[i]];
		const uint menu = kFirstTestMenu + order[i];
		uint wrong = 0, hidden = flags[test.poem] ? 2 : 1;
		for (uint option = 0; option < 5; ++option) {
			if (option != test.rightOption)
				_dialogue.setOption(menu, option, true, 0, 96, test.firstVariant + wrong++, 97, 14);
			else if (flags[test.poem])
				_dialogue.setOption(menu, option, true, i + 1 < order.size() ? kFirstTestMenu + order[i + 1] : 0, 96, test.rightVariant, 97, 17);
		}
		_dialogue.setOption(menu, kForgetTest, true, 0, 96, 18);
		// Not all the wrong answers are there.
		while (hidden) {
			const uint option = _random.getRandomNumber(4);
			if (option != test.rightOption && _dialogue.isVisible(menu, option)) {
				_dialogue.hideOption(menu, option);
				--hidden;
			}
		}
	}
}

void NextBigThingEngine::setUpFlyDialogue() {
	const byte *flags = _state.flags;
	const bool tested = flags[kTalkedToProfessorFly204] >= 4, old = flags[kUsedLeafWithScale204], photo = flags[kUsedCameraWithFalconSpirit201];
	const uint passed = tested + old + photo;
	_dialogue.clear();
	if (!tested)
		setUpTests();
	if (!old) {
		if (flags[kAsked204_92_5] || flags[kAsked204_92_9])
			_dialogue.setOption(0, 4, true, 0, 92, 10, 93, 7);
		else if (!flags[kSeenScale204])
			_dialogue.setOption(0, 2, true, 0, 92, 5, 93, 5);
		else
			_dialogue.setOption(0, 3, true, 0, 92, 9);
	}
	if (!photo) {
		if (!flags[kAsked204_92_15])
			_dialogue.setOption(0, 5, true, 0, 92, 15, 93, 15);
		else
			_dialogue.setOption(0, 6, true, 0, 92, 16, 93, 16);
	}
	_dialogue.setOption(0, 7, true, 4, 92, 17);
	if (flags[kChapter2Phase] < 2) {
		if (passed)
			_dialogue.setOption(0, 8, true, 2, 92, 20, 93, 20);
		if (passed > 1)
			_dialogue.setOption(0, 9, true, 0, 92, 21, 93, 22);
	} else {
		_dialogue.setOption(0, 9, true, 0, 92, 21, 93, 22);
		if (!flags[kAsked204_92_23])
			_dialogue.setOption(0, 10, true, 0, 92, 23, 93, 23);
	}
	_dialogue.setOption(0, 18, false, Dialogue::kEnd, 92, 40);
	_dialogue.setOption(0, 19, false, Dialogue::kEnd, 92, 41);
	_dialogue.showOption(0, flags[kTalkedToProfessorFly204_2] < 2 ? 18 + flags[kTalkedToProfessorFly204_2] : 18 + _random.getRandomBit());

	_dialogue.setOption(2, 0, true, 2, 94, 0, 95, 0);
	if (!old)
		_dialogue.setOption(2, 1, true, 2, 94, 1, 95, 1);
	if (!tested) {
		if (_random.getRandomBit())
			_dialogue.setOption(2, 2, true, 2, 94, 3, 95, 3);
		else
			_dialogue.setOption(2, 3, true, 2, 94, 4, 95, 4);
	}
	if (!photo)
		_dialogue.setOption(2, 4, true, 3, 94, 5, 95, 5);
	_dialogue.setOption(2, 5, true, 0, 96, 7);
	for (uint i = 0; i < 4; ++i)
		_dialogue.setOption(3, i, true, 3, 94, 10 + i, 95, 10 + i);
	_dialogue.setOption(3, 4, true, 2, 94, 14);
	_dialogue.setOption(4, 0, true, 4, 94, 20, 95, 20);
	for (uint i = 1; i < 9; ++i)
		_dialogue.setOption(4, i, false, 4, 94, 20 + i, 95, 20 + i);
	_dialogue.setOption(4, 9, false, 4, 94, 29, 95, 20);
	for (uint i = 0; i < 4; ++i)
		_dialogue.setOption(4, 10 + i, true, 4, 94, 40 + i, 95, 40 + i);
	_dialogue.setOption(4, 14, true, 0, 94, 44);
}

void NextBigThingEngine::showTest(byte menu) {
	if (menu >= kFirstTestMenu && !loadPicture(_archive, kTestChunk + menu - kFirstTestMenu, _closeup))
		fail("Cannot load a picture of the test");
	say(97, _state.flags[kTalkedToProfessorFly204]);
	say(97, 4);
}

void NextBigThingEngine::closeTest() {
	_closeup.free();
	_sceneValues[kTesting] = 0;
	_sceneValues[kWanted] = kGoOn;
	moveFly(4);
	moveVisitor(6);
}

void NextBigThingEngine::getOnScale() {
	animate(kOnScaleChunk, 1, 7, kScaleChunk);
	playEffect(79, 0.78f, 0.5f);
	animate(kOnScaleChunk, 8, 13, kScaleChunk);
	playEffect(80, 0.8f, 0.5f);
	animate(kOnScaleChunk, 14, 26, kScaleChunk);
}

void NextBigThingEngine::breathe() {
	animate(kOnScaleChunk, 47, 50, kScaleChunk);
	playEffect(81, 0.8f);
	animate(kOnScaleChunk, 51, 59, kScaleChunk);
	playEffect(82, 0.8f);
	animate(kOnScaleChunk, 60, 70, kScaleChunk);
	_noises[0].setSide(0.5f);
}

void NextBigThingEngine::breatheOnScale(bool surprised) {
	getOnScale();
	breathe();
	playMovie("VB12");
	hold(kOnScaleChunk, 26, kScaleChunk, true);
	if (surprised)
		say(9, 2);
	say(9, 3);
	animate(kOnScaleChunk, 25, 10, kScaleChunk);
	playStep(0.78f);
	animate(kOnScaleChunk, 9, 1, kScaleChunk);
	playStep(0.76f);
	animate(kOnScaleChunk, 0, 0, kScaleChunk);
}

void NextBigThingEngine::breatheThroughLeaf() {
	removeItem(kLeaf);
	if (_state.flags[kUsedScale204]) {
		say(10, 0);
		walkToSpot(kScaleSpot);
	} else {
		say(10, 10);
		walkToSpot(kScaleSpot);
		breatheOnScale(true);
		say(9, 4);
		say(10, 11);
	}
	getOnScale();
	animate(kOnScaleChunk, 71, 89, kScaleChunk);
	playEffect(83, 0.82f);
	animate(kOnScaleChunk, 90, 107, kScaleChunk);
	playEffect(84, 0.81f);
	animate(kOnScaleChunk, 108, 147, kScaleChunk);
	playEffect(85, 0.8f);
	animate(kOnScaleChunk, 148, 152, kScaleChunk);
	playEffect(86, 0.8f);
	animate(kOnScaleChunk, 153, 162, kScaleChunk);
	breathe();
	playMovie("VB13");
	_playerHidden = true;
	say(10, 24);
	_playerHidden = false;
	placePlayer(_room.hotspots[kProfessorFlySpot].walkPoint, _room.hotspots[kProfessorFlySpot].facing);
	_sceneValues[kWanted] = kGoOn;
	_sceneValues[kCalled] = 1;
	moveVisitor(6);
	moveFly(4);
	say(10, 1);
	say(10, 2);
	_state.flags[kUsedLeafWithScale204] = 1;
	showGoal(10, TextStore::textId(_room.id, 10, 3));
	say(10, 4);
	say(10, 5);
	leaveFly();
}

void NextBigThingEngine::comeThroughHatch() {
	_sceneValues[kHatchFrame] = _sceneValues[kHatchWanted] = 0;
	animate(kComeInChunk, 1, 4);
	playStep(0.23f, 4);
	animate(kComeInChunk, 5, 12);
	playStep(0.17f, 0);
	animate(kComeInChunk, 13, 13);
	_sceneValues[kHatchWanted] = kHatchClosed;
	playEffect(78, 0.16f, 0.6f);
	animate(kComeInChunk, 14, 18);
	playStep(0.22f, 0);
	animate(kComeInChunk, 19, 21);
	while (running() && _sceneValues[kHatchFrame] != kHatchClosed) {
		poll(false);
		tick();
	}
}

void NextBigThingEngine::goThroughHatch() {
	_sceneValues[kHatchWanted] = 0;
	playEffect(77, 0.2f, 0.6f);
	animate(kGoOutChunk, 1, 5);
	playStep(0.23f, 0);
	animate(kGoOutChunk, 6, 11);
	playStep(0.2f, 4);
	animate(kGoOutChunk, 12, 16);
	playStep(0.18f, 4);
	animate(kGoOutChunk, 17, 23);
	playStep(0.16f, 4);
	animate(kGoOutChunk, 24, 32);
}

bool NextBigThingEngine::becomeVolunteer() {
	// Dan has passed the three tests.
	byte *flags = _state.flags;
	if (flags[kChapter2Phase] != 1 || !flags[kUsedLeafWithScale204] || !flags[kUsedCameraWithFalconSpirit201] || flags[kTalkedToProfessorFly204] != 4)
		return false;
	say(0, 33);
	say(0, 34);
	flags[kFlyTests204] = 4;
	showGoal(8, TextStore::textId(_room.id, 0, 35));
	playMovie("VB20");
	flags[kChapter2Phase] = 2;
	showGoal(12, TextStore::textId(_room.id, 0, 41));
	_inConversation = false;
	_sceneValues[kCalled] = _sceneValues[kTesting] = 0;
	_sceneValues[kWanted] = kGoOn;
	moveFly(1);
	moveVisitor(0);
	placePlayer(Common::Point(1708, 1079), 7, 3);
	walkTo(1538, 978, 7);
	return true;
}

void NextBigThingEngine::leaveFly() {
	if (becomeVolunteer())
		return;
	_sceneValues[kCalled] = 0;
	moveVisitor(7);
	waitForActor(kVisitor, 1);
	moveVisitor(0);
}

void NextBigThingEngine::panCamera(int x) {
	const uint kPanTime = 1000;
	const int from = _camera.x;
	const uint32 start = gameTime();
	while (running() && _camera.x != x) {
		const uint elapsed = poll(false) ? kPanTime : MIN<uint>(gameTime() - start, kPanTime);
		_camera.x = from + (x - from) * (int)elapsed / (int)kPanTime;
		tick();
	}
}

void NextBigThingEngine::explainScale(bool asks) {
	// Everybody looks at the scale, in the corner of the ship.
	const int x = _camera.x;
	panCamera(_room.scrolling.right);
	if (asks) {
		say(92, 6);
		say(93, 6);
	}
	say(93, 7);
	panCamera(x);
	say(92, 8);
	say(93, 8);
}

void NextBigThingEngine::meetFly() {
	byte *flags = _state.flags;
	moveVisitor(5);
	waitForActor(kVisitor, 6);
	say(90, 0);
	say(91, 1);
	say(90, 1);
	say(91, 2);
	say(90, 2);
	say(91, 3);
	_noises[0].stop();
	_musics[kShipMusic].leave();
	playMovie("VB19");
	playNoise(0, 76, 0.06f, 0.5f);
	resumeMusic(kShipMusic, kMusicVolume, 0.5f, 4000);
	showGoal(8, TextStore::textId(_room.id, 90, 20));
	say(90, 30);
	say(91, 30);
	say(90, 31);
	say(91, 31);
	say(91, 32);
	// He explains his three tests.
	for (uint i = 0; i < 3; ++i) {
		flags[kFlyTests204] = i + 1;
		showGoal(9 + i, TextStore::textId(_room.id, 90, 40 + i));
	}
}

void NextBigThingEngine::callFly() {
	moveVisitor(3);
	waitForActor(kVisitor, 2);
	wait(2000);
	if (_state.flags[kTalkedToProfessorFly204_2] == 1)
		say(91, 40);
	_sceneValues[kWanted] = kSitDown;
	_sceneValues[kCalled] = 1;
	waitForActor(kFly, 4);
	say(91, 41);
	waitForActor(kVisitor, 6);
	_sceneValues[kWanted] = kGoOn;
}

void NextBigThingEngine::talkToFly() {
	byte &count = _state.flags[kTalkedToProfessorFly204_2];
	setUpFlyDialogue();
	_sceneValues[kTesting] = 0;
	_sceneValues[kWanted] = kGoOn;
	if (!count)
		meetFly();
	else
		callFly();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			if (_sceneValues[kTesting])
				closeTest();
			say(92, _dialogue.isVisible(0, 18) ? 40 : 41);
			break;
		}
		flyReply(_dialogue.menu(), option);
		if (_state.room != kFlysShip || becomeVolunteer())
			return;
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	_sceneValues[kCalled] = 0;
	_sceneValues[kWanted] = kSitDown;
	if (!count || _random.getRandomNumber(99) < 25) {
		waitForActor(kFly, 1);
		say(93, 42);
	}
	if (count < 2)
		++count;
	waitForActor(kVisitor, 1);
	moveVisitor(0);
}

void NextBigThingEngine::flyReply(uint menu, uint option) {
	byte *flags = _state.flags;
	if (menu >= kFirstTestMenu) {
		const Test &test = tests[menu - kFirstTestMenu];
		if (option == test.rightOption) {
			flags[test.done] = 1;
			if (++flags[kTalkedToProfessorFly204] < 4) {
				showTest(_dialogue.option(option).nextMenu);
			} else {
				say(97, 90);
				showGoal(11, TextStore::textId(_room.id, 97, 91));
				closeTest();
			}
		} else {
			if (option != kForgetTest && flags[test.wrong] < 2) {
				++flags[test.wrong];
				say(97, 15);
			}
			closeTest();
		}
		return;
	}
	switch (menu * 100 + option) {
	case 0:
	case 1:
		flags[kAsked204_92_0] = 1;
		_sceneValues[kWanted] = kLookAtTest;
		_sceneValues[kTesting] = 1;
		waitForActor(kFly, 9);
		waitForActor(kVisitor, 21);
		showTest(_dialogue.option(option).nextMenu);
		break;
	case 2:
		explainScale(true);
		flags[kAsked204_92_5] = 1;
		break;
	case 3:
		explainScale(false);
		flags[kAsked204_92_9] = 1;
		break;
	case 5:
		flags[kAsked204_92_15] = 1;
		break;
	case 10:
		// The booth goes to the storeroom, and Dan with it.
		say(92, 24);
		say(93, 24);
		say(92, 25);
		_noises[0].fadeOut(1500);
		_musics[kShipMusic].leave();
		playMovie("VB21");
		flags[kAsked204_92_23] = 1;
		enter(kStoreroom, 2);
		break;
	case 201:
		if (!flags[kAsked204_94_1]) {
			say(95, 2);
			++flags[kAsked204_94_1];
		}
		break;
	case 204:
		say(94, 6);
		break;
	case 400:
	case 401:
	case 402:
	case 403:
	case 404:
	case 405:
	case 406:
	case 407:
	case 408:
		_dialogue.showOption(4, option + 1);
		break;
	case 409:
		_dialogue.showOption(4, 1);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
