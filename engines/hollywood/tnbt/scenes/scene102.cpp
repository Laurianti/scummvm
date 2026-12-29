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

#include "common/system.h"
#include "hollywood/tnbt/engine.h"

namespace Hollywood {
namespace NextBigThing {

enum { kTorchesChunk = 5, kTalkChunk = 8, kRobotChunk, kTobbyChunk, kTobbyFrontChunk };
enum { kCarSpot = 1, kDoorSpot, kRobotSpot, kDoghouseSpot, kWindowSpot, kTheaterSpot };

void NextBigThingEngine::enterMansion() {
	static const AnimationState robotStates[] = {
		{0, 0, kRobotSleeps}, {1, 39, kRobotListens}, {39, 1, kRobotSleeps}, {40, 40, kRobotListens},
		{41, 50, kRobotStands}, {51, 51, kRobotStands}, {50, 41, kRobotListens}, {52, 69, kRobotStands}
	};
	static const byte closed[] = {1, 16, 17, 18, 19, 20, 21, 22, 23};
	for (byte zone : closed)
		_map.change(RoomMap::kZone, zone, 0);
	_actors[kRobotActor].setStates(robotStates);
	_actors[kRobotActor].set(kRobotSleeps);
	_robotWanted = kRobotSleeps;
}

void NextBigThingEngine::drawMansion() {
	drawAnimation(kTorchesChunk, _time / kFrameTime % 37);
	drawAnimation(kRobotChunk, _actors[kRobotActor].frame());
	drawActor(false);
}

void NextBigThingEngine::advanceRobot() {
	Actor &robot = _actors[kRobotActor];
	switch (robot.state()) {
	case kRobotSleeps:
		if (_robotWanted) {
			playEffect(45);
			robot.set(kRobotWakes);
		}
		break;
	case kRobotListens:
		if (!_robotWanted)
			robot.set(kRobotLiesDown);
		else if (_robotWanted == kRobotStands)
			raiseRobot(true);
		break;
	case kRobotStands:
		if (_robotWanted != kRobotStands)
			raiseRobot(false);
		else if (_random.getRandomNumber(99) < 5)
			robot.set(kRobotSways);
		break;
	default:
		robot.advance();
		if (robot.state() == kRobotLiesDown && robot.frame() == 33)
			playEffect(46);
		break;
	}
}

void NextBigThingEngine::raiseRobot(bool up) {
	playEffect(47);
	_actors[kRobotActor].set(up ? kRobotRises : kRobotSinks);
}

bool NextBigThingEngine::isRobotStill() const {
	switch (_actors[kRobotActor].state()) {
	case kRobotListens:
		return _robotWanted != kRobotStands;
	case kRobotStands:
	case kRobotSways:
		return _robotWanted != kRobotListens;
	default:
		return false;
	}
}

void NextBigThingEngine::mansionAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kRobotSpot:
		robotAction(verb, item);
		break;
	case kDoghouseSpot:
		doghouseAction(verb, item);
		break;
	case kWindowSpot:
		windowAction(verb, item);
		break;
	case kTheaterSpot: {
		const uint row = verb == kLook ? 18 : 19;
		byte &count = _state.flags[verb == kLook ? kSeenTheater : kTriedTheater];
		const uint roll = count < 3 ? 0 : _random.getRandomNumber(99);
		say(row, count < 3 ? count++ : roll < 40 ? 0 : roll < 80 ? 1 : 2);
		break;
	}
	default:
		break;
	}
}

void NextBigThingEngine::robotAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	if (item == kTapeRecorder) {
		inventoryLine(50, _random.getRandomBit());
	} else if (item == kPressPass) {
		say(6, 0);
	} else if (item) {
		if (flags[kMetPhil])
			say(7, 0);
		else
			speak(TextStore::textId(0, 3, 0));
	} else if (verb == kTalk) {
		talkToPhil();
	} else if (flags[kChapter1Phase] < 2) {
		const uint roll = flags[kSeenPhil] < 3 ? 0 : _random.getRandomNumber(99);
		say(3, flags[kSeenPhil] < 3 ? flags[kSeenPhil]++ : roll < 30 ? 0 : roll < 60 ? 1 : 2);
	} else {
		const uint roll = flags[kSeenPhil] < 4 ? 0 : _random.getRandomNumber(99);
		flags[kSeenPhil] = 4;
		say(3, roll < 50 ? 3 : roll < 75 ? 2 : 1);
	}
}

void NextBigThingEngine::doghouseAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const bool late = flags[kChapter1Phase] == 2;
	if (item == kCaviar) {
		feedTobby();
	} else if (item) {
		say(11, 0);
	} else if (verb == kLook) {
		say(8, late ? flags[kTakenNotebook] + 2 : flags[kAskedTobbyFood]);
	} else if (late && flags[kTakenNotebook]) {
		say(9, 5);
	} else if (!flags[kTouchedDoghouse]) {
		say(9, 0);
		wait(160);
		flags[kTouchedDoghouse] = 1;
		say(9, late ? 3 : 1);
	} else if (late) {
		say(9, 3);
		wait(160);
		say(9, 4);
	} else if (flags[kTouchedDoghouse] == 1 || _random.getRandomNumber(99) < 50) {
		flags[kTouchedDoghouse] = 2;
		say(9, 2);
	} else {
		say(9, 1);
	}
}

void NextBigThingEngine::windowAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenWindow], &tried = flags[kTriedWindow];
	const uint phase = flags[kChapter1Phase];
	const bool half = _random.getRandomNumber(99) < 50;
	switch (item) {
	case kNoItem:
		if (verb == kUse) {
			const uint count = phase < 2 ? 1 : 2;
			if (tried < count || half) {
				tried = count;
				say(13, phase < 2 ? 0 : 2);
			} else {
				say(13, 1);
			}
		} else if (phase == 0) {
			say(12, seen < 2 ? seen++ : _random.getRandomBit());
		} else if (phase == 1) {
			if (seen < 3 || half) {
				seen = 3;
				say(12, 2);
			} else {
				say(12, _random.getRandomBit());
			}
		} else if (seen < 4) {
			seen = 4;
			say(12, 3);
		} else if (seen < 5 || half) {
			seen = 5;
			say(12, 4);
			if (flags[kSeenSculpture] == 4) {
				wait(160);
				say(12, 5);
			}
		} else {
			say(12, 3);
		}
		break;
	case kGlasses:
		say(14, 0);
		break;
	case kCrank:
		if (phase == 2)
			speak(TextStore::textId(0, 3, 0));
		else
			say(15, 0);
		break;
	case kPigment:
		say(17, 0);
		break;
	default:
		say(16, phase == 2 ? 1 : 0);
		break;
	}
}

void NextBigThingEngine::feedTobby() {
	_quiet = true;
	_held = 0;
	_musics[kNightMusic].leave();
	playTheme(16, 1);
	removeItem(kCaviar);
	addItem(kNotebook);
	_state.flags[kTakenNotebook] = 1;
	say(10, 0);

	animate(kTobbyChunk, 1, 5, kTobbyFrontChunk);
	playStep(0.32f);
	animate(kTobbyChunk, 6, 10, kTobbyFrontChunk);
	playStep(0.33f);
	animate(kTobbyChunk, 11, 25, kTobbyFrontChunk);
	playEffect(57, 0.31f, 0.5f);
	animate(kTobbyChunk, 26, 27, kTobbyFrontChunk);
	_musics[kThemeMusic].fadeOut(3000);
	playMusic(kSceneMusic, 17, 1);
	animate(kTobbyChunk, 28, 29, kTobbyFrontChunk);
	Effect *growl = &playEffect(61, 0.34f, 0.5f);
	// Tobby comes out of its house, and then it goes back.
	static const struct {
		byte last, sample;
		float side;
	} comes[] = {{38, 55, 0.34f}, {48, 56, 0.33f}, {51, 55, 0.32f}, {54, 56, 0.31f}, {56, 55, 0.31f}, {60, 56, 0.3f}, {61, 55, 0.31f}},
		goes[] = {{98, 56, 0.31f}, {101, 55, 0.31f}, {105, 56, 0.32f}, {108, 55, 0.33f}, {111, 56, 0.33f}, {116, 55, 0.34f}};
	uint frame = 30;
	for (const auto &step : comes) {
		animate(kTobbyChunk, frame, step.last, kTobbyFrontChunk);
		if (step.last == 61)
			playStep(0.31f);
		playEffect(step.sample, step.side, 0.5f);
		frame = step.last + 1;
	}
	animate(kTobbyChunk, frame, 64, kTobbyFrontChunk);
	playStep(0.32f);
	animate(kTobbyChunk, 65, 67, kTobbyFrontChunk);
	growl->stop();
	animate(kTobbyChunk, 68, 68, kTobbyFrontChunk);
	playEffect(58, 0.3f, 0.7f);
	animate(kTobbyChunk, 69, 82, kTobbyFrontChunk);
	playEffect(59, 0.3f, 0.7f);
	animate(kTobbyChunk, 83, 89, kTobbyFrontChunk);
	playEffect(60, 0.31f);
	animate(kTobbyChunk, 90, 90, kTobbyFrontChunk);
	playStep(0.33f);
	animate(kTobbyChunk, 91, 95, kTobbyFrontChunk);
	hold(kTobbyChunk, 95, kTobbyFrontChunk);
	showItem(kNotebook, 10, 1, -1, -1, _room.id);

	resumeMusic(kNightMusic, kMusicVolume, 0.5f, 4000);
	playStep(0.33f);
	animate(kTobbyChunk, 96, 96, kTobbyFrontChunk);
	growl = &playEffect(61, 0.34f, 0.5f);
	frame = 97;
	for (const auto &step : goes) {
		animate(kTobbyChunk, frame, step.last, kTobbyFrontChunk);
		playEffect(step.sample, step.side, 0.5f);
		frame = step.last + 1;
	}
	animate(kTobbyChunk, frame, 119, kTobbyFrontChunk);
	growl->fadeOut(1500);
	animate(kTobbyChunk, 120, 130, kTobbyFrontChunk);
	playStep(0.32f);
	animate(kTobbyChunk, 131, 139, kTobbyFrontChunk);
	playStep(0.32f);
	animate(kTobbyChunk, 140, 150, kTobbyFrontChunk);
	_quiet = false;
}

void NextBigThingEngine::talkToPhil() {
	byte *flags = _state.flags;
	// The robot has its own music.
	_musics[kNightMusic].leave();
	playTheme(7, 0.7f, flags[kMetPhil] ? kMusicFade : 0, flags[kMetPhil] ? kAnywhere : 0);
	setUpPhilDialogue();
	say(90, flags[kMetPhil] ? 10 : 0);
	_robotWanted = kRobotListens;
	animate(kTalkChunk, 1, 3);
	playStep(0.53f);
	animate(kTalkChunk, 4, 36);
	hold(kTalkChunk, 36, -1, true);
	waitForActor(kRobotActor, kRobotListens);
	_inConversation = true;
	if (!flags[kMetPhil]) {
		for (uint i = 0; i < 3; ++i) {
			say(91, i);
			say(90, i + 1);
		}
		_robotWanted = kRobotStands;
		raiseRobot(true);
		waitForActor(kRobotActor, kRobotStands);
		say(91, 3);
		_robotWanted = kRobotListens;
	}
	while (running()) {
		const int option = choose();
		if (option < 0) {
			_robotWanted = kRobotStands;
			say(92, 30);
			say(93, 30);
			break;
		}
		philReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	_robotWanted = kRobotSleeps;
	animate(kTalkChunk, 35, 2);
	playStep(0.53f);
	animate(kTalkChunk, 1, 0);
	flags[kMetPhil] = 1;
	_musics[kThemeMusic].fadeOut(4000);
	resumeMusic(kNightMusic, kMusicVolume, 0.5f, 4000);
}

void NextBigThingEngine::setUpPhilDialogue() {
	const byte *flags = _state.flags;
	const uint kSorrows = 5;
	_dialogue.clear();
	// What to talk about. The robot goes on with its sorrows, one each time.
	const bool often = _random.getRandomNumber(99) >= 25;
	if (flags[kChapter1Phase] < 2)
		_dialogue.setOption(0, 0, true, 0, 92, 0, 93, flags[kAskedPhilAlbert] >= 2 && (flags[kAskedPhilAlbert] < 3 || often) ? 1 : 0);
	else if (!flags[kAccusedPhil] || (flags[kDiscussedAlbert] && !often))
		_dialogue.setOption(0, 1, true, 1, 92, 3, 93, 3, true, false, 8, 2);
	else
		_dialogue.setOption(0, 2, true, 1, 92, 4);
	_dialogue.setOption(0, 3, true, 3, 92, 10);
	if (flags[kChapter1Phase] == 2 && hasItem(kNotebook)) {
		_dialogue.setOption(0, 8, true, 2, 92, 20);
	} else {
		const uint sorrow = flags[kPhilSorrows] < kSorrows ? flags[kPhilSorrows] : _random.getRandomNumber(kSorrows - 1);
		_dialogue.setOption(0, 9 + sorrow, true, 0, 92, 21 + sorrow, 93, 21 + sorrow, true, false, sorrow == 2 ? 8 : 0, sorrow == 2 ? 2 : 0);
	}
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 30, 93, 30, true, false, 2, 2);

	// Big Albert.
	_dialogue.setOption(1, 0, true, 1, 94, 0, 95, 0);
	_dialogue.setOption(1, 1, true, 1, 94, 1, 95, 1);
	_dialogue.setOption(1, 2, true, 1, 94, 2, 95, 2);
	_dialogue.setOption(1, 3, flags[kAskedPhilNote], 1, 94, 3, 95, 3, true, false, 8, 2);
	_dialogue.setOption(1, 19, true, 0, 94, 4, 95, 4);

	// Tobby and its house.
	_dialogue.setOption(2, 0, !flags[kAskedTobby], 2, 94, 10, 95, 10);
	_dialogue.setOption(2, 1, flags[kAskedTobby], 2, 94, 11, 95, 11);
	_dialogue.setOption(2, 2, true, 2, 94, 13, 95, 13);
	_dialogue.setOption(2, 3, true, 2, 94, 14, 95, 14, true, false, 8, 2);
	_dialogue.setOption(2, 4, !flags[kRefusedDinner], 2, 94, 15, 95, 15);
	_dialogue.setOption(2, 19, true, 0, 94, 16);

	// The robot itself.
	_dialogue.setOption(3, 0, !flags[kAskedPhilJob], 3, 96, 0, 97, 0);
	_dialogue.setOption(3, 1, flags[kAskedPhilJob], 3, 96, 1, 97, 1);
	_dialogue.setOption(3, 2, true, 3, 96, 2, 97, 2);
	_dialogue.setOption(3, 3, !flags[kAskedPhilRest], 3, 96, 4, 97, 4, true, false, 8, 2);
	_dialogue.setOption(3, 4, flags[kAskedPhilRest], 3, 96, 5, 97, 5);
	_dialogue.setOption(3, 19, true, 0, 96, 6);
}

void NextBigThingEngine::philReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 0:
		flags[kAskedPhilAlbert] = MIN(flags[kAskedPhilAlbert] + 1, 3);
		break;
	case 1:
		flags[kAccusedPhil] = 1;
		_robotWanted = kRobotListens;
		break;
	case 2:
		flags[kDiscussedAlbert] = 1;
		break;
	case 9:
	case 10:
	case 11:
	case 12:
	case 13:
		flags[kPhilSorrows] = MAX<uint>(flags[kPhilSorrows], option - 8);
		if (option == 11)
			_robotWanted = kRobotListens;
		break;
	case 100:
		flags[kAskedPhilNote] = 1;
		_dialogue.showOption(1, 3);
		break;
	case 103:
	case 203:
		_robotWanted = kRobotListens;
		break;
	case 200:
		flags[kAskedTobby] = 1;
		_dialogue.showOption(2, 1);
		break;
	case 201:
		if (!flags[kAskedTobbyFood] || _random.getRandomNumber(99) < 25)
			say(95, 12);
		flags[kAskedTobbyFood] = 1;
		break;
	case 204:
		flags[kRefusedDinner] = 1;
		break;
	case 300:
		flags[kAskedPhilJob] = 1;
		_dialogue.showOption(3, 1);
		break;
	case 302:
		say(96, 3);
		say(97, 3);
		break;
	case 303:
		flags[kAskedPhilRest] = 1;
		_dialogue.showOption(3, 4);
		_robotWanted = kRobotListens;
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
