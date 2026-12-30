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
	kMexicanChunk = 4, kNearRobotChunk, kFarRobotChunk, kCharangoteChunk, kTakeCharangoteChunk, kCallTobbyChunk = 11, kTobbyChunk,
	kBreakClawChunk, kClawChunk
};
enum { kPierSpot = 2, kTobbySpot = 5, kCharangoteSpot, kElChupacabrasSpot, kDoorSpot, kMansionSpot };
enum { kMexicanFrame, kTobbyCalled };
// The two robots work in front of the mansion.
enum { kFarRobot, kNearRobot, kTobby };

void NextBigThingEngine::enterMansionByDay() {
	static const AnimationState robotStates[] = {
		{0, 0, 9}, {1, 3, 2}, {4, 4, 3}, {3, 1, 0}, {9, 9, 0}, {11, 13, 6}, {14, 14, 7}, {19, 21, 0}, {23, 38, 0},
		{40, 72, 0}
	};
	// Tobby is away, until Dan calls it.
	static const AnimationState tobbyStates[] = {{0, 0, 0}, {1, 50, 2}, {51, 51, 2}, {52, 59, 3}, {60, 95, 0}};
	static const byte closed[] = {1, 2, 17, 18, 19, 20, 21, 22, 26};
	for (byte zone : closed)
		_map.change(RoomMap::kZone, zone, 0);
	for (uint i = kFarRobot; i <= kNearRobot; ++i) {
		_actors[i].setStates(robotStates);
		setRobot(i, _random.getRandomNumber(8));
	}
	_actors[kTobby].setStates(tobbyStates);
	_actors[kTobby].set(0);
	_sceneValues[kMexicanFrame] = _random.getRandomNumber(35);
	updateMansionByDay();
}

void NextBigThingEngine::updateMansionByDay() {
	const byte *flags = _state.flags;
	if (flags[kUsedBeltWithTobby202] == 1)
		_room.hotspots[kTobbySpot].itemApproaches[kBelt] = RoomInfo::kTurn;
	if (flags[kTookSaltOrLemon202])
		_map.change(RoomMap::kHotspot, 6, 0);
	if (flags[kSeenDoor202] == 1 && !flags[kTookClaw202])
		_room.hotspots[kDoorSpot].nameVariant = 1;
	else
		_room.hotspots[kDoorSpot].nameVariant = 0;
	if (flags[kTookClaw202] == 1)
		_room.hotspots[kDoorSpot].itemApproaches[kBat] = RoomInfo::kTurn;
}

void NextBigThingEngine::drawMansionByDay() {
	const byte *flags = _state.flags;
	drawAnimation(kMexicanChunk, _sceneValues[kMexicanFrame]);
	drawAnimation(kFarRobotChunk, _actors[kFarRobot].frame());
	drawAnimation(kCharangoteChunk, flags[kTookSaltOrLemon202] ? 0 : 1);
	drawAnimation(kTobbyChunk, _actors[kTobby].frame());
	// Something else shows the claw while it breaks.
	if (!flags[kTookClaw202] && _companion != kClawChunk)
		drawAnimation(kClawChunk, 49);
	drawAnimation(kNearRobotChunk, _actors[kNearRobot].frame());
	drawActor(false);
}

void NextBigThingEngine::setRobot(uint number, byte state) {
	Actor &robot = _actors[number];
	robot.set(state);
	if (state == 0 || state == 2 || state == 6)
		robot.pause(30 + _random.getRandomNumber(89));
}

void NextBigThingEngine::advanceRobotByDay(uint number) {
	Actor &robot = _actors[number];
	Effect &noise = _ownEffects[8 + number];
	const byte state = robot.state();
	const uint frame = robot.frame();
	// They are at the beginning of the road.
	const float volume = MAX(0.4f * (1 - _camera.x / 1000.0f), 0.0f);
	const float side = _camera.x > 500 ? 0 : (number == kFarRobot ? 0.5f : 0.6f) - _camera.x / 1000.0f;
	bool moves = false, stops = false;
	switch (state) {
	case 0: {
		if (robot.isPaused())
			return;
		const uint roll = _random.getRandomNumber(99);
		if (roll >= 60)
			return;
		setRobot(number, roll < 20 ? 8 : roll < 40 ? 9 : roll < 50 ? 1 : 5);
		if (roll >= 20)
			playEffect(noise, 40 + number, side, volume);
		return;
	}
	case 2:
	case 6:
		if (robot.isPaused())
			return;
		setRobot(number, state + 1);
		playEffect(noise, 40 + number, side, volume);
		return;
	case 8:
		if (frame == 23 || frame == 32)
			playEffect(noise, 42, side, volume);
		break;
	case 9:
		moves = frame == 40 || frame == 45 || frame == 49 || frame == 55 || frame == 60 || frame == 63 || frame == 68;
		stops = frame == 44 || frame == 48 || frame == 53 || frame == 59 || frame == 62 || frame == 66 || robot.isAtEnd();
		break;
	default:
		stops = state != 4 && robot.isAtEnd();
		break;
	}
	if (moves)
		playEffect(noise, 40 + number, side, volume);
	else if (stops)
		noise.stop();
	robot.advance();
	if (robot.state() != state)
		setRobot(number, robot.state());
}

void NextBigThingEngine::advanceTobby() {
	Actor &tobby = _actors[kTobby];
	if (tobby.state() == 3) {
		// It listens until Dan goes back.
		if (!tobby.isAtEnd()) {
			tobby.advance();
		} else if (_sceneValues[kTobbyCalled]) {
			_sceneValues[kTobbyCalled] = 0;
			tobby.set(4);
		} else {
			tobby.setFrame(52);
		}
		return;
	}
	tobby.advance();
	if (tobby.state() != 4)
		return;
	static const struct {
		byte frame, sample;
		float side;
	} steps[] = {{65, 47, 0.34f}, {70, 48, 0.33f}, {75, 47, 0.32f}, {78, 48, 0.31f}, {82, 47, 0.31f}, {86, 48, 0.3f}, {90, 47, 0.31f}};
	for (const auto &step : steps) {
		if (step.frame == tobby.frame())
			playEffect(step.sample, step.side, 0.5f);
	}
	if (tobby.frame() == 93)
		_ownEffects[7].fadeOut(1000);
}

void NextBigThingEngine::advanceMansionByDay() {
	advanceRobotByDay(kFarRobot);
	advanceRobotByDay(kNearRobot);
	advanceTobby();
	// The mexican plays at the end of the road.
	int &frame = _sceneValues[kMexicanFrame];
	frame = (frame + 1) % 36;
	if (frame == 1 || frame == 19)
		playEffect((frame == 1 ? 43 : 45) + _random.getRandomBit(), 1.8f - _camera.x / 1000.0f, 0.35f * _camera.x / 1000.0f);
}

void NextBigThingEngine::mansionByDayAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kPierSpot:
		if (!flags[kVisitedRoom204] && flags[kChapter2Phase] > 0)
			enter(kFlysShip, 1);
		else
			enter(kPier, 1, _atOnce);
		break;
	case kTobbySpot:
		tobbyAction(verb, item);
		break;
	case kCharangoteSpot:
		if (verb == kLook) {
			say(15, 0);
		} else {
			animate(kTakeCharangoteChunk, 1, 4);
			playStep(0.7f, -1, true);
			animate(kTakeCharangoteChunk, 5, 6);
			flags[kTookSaltOrLemon202] = 1;
			take(kSaltOrLemon, 16, 0);
			updateMansionByDay();
		}
		break;
	case kElChupacabrasSpot:
		elChupacabrasAction(verb, item);
		break;
	case kDoorSpot:
		doorAction(verb, item);
		break;
	case kMansionSpot:
		frontAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::tobbyAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const uint roll = _random.getRandomNumber(99);
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kChapter2Phase] || !flags[kUsedLeafWithScale204]) {
				if (!flags[kUsedBeltWithTobby202]) {
					say(5, _random.getRandomBit());
				} else if (!flags[kSeenTobby202]) {
					flags[kSeenTobby202] = 1;
					say(5, 2);
				} else {
					say(5, _random.getRandomNumber(2));
				}
			} else if (flags[kSeenTobby202] < 2) {
				flags[kSeenTobby202] = 2;
				say(5, 3);
			} else {
				say(5, 1 + _random.getRandomNumber(2));
			}
		} else {
			say(6, 0);
			callTobby();
			if (!flags[kUsedBeltWithTobby202]) {
				if (!flags[kUsedTobby202]) {
					say(6, 1);
					say(6, 2);
					say(6, 3);
					leaveTobby();
					say(6, 4);
					++flags[kUsedTobby202];
				} else if (flags[kUsedTobby202] == 1) {
					say(6, 5);
					say(6, 3);
					leaveTobby();
					++flags[kUsedTobby202];
				} else {
					say(6, roll < 33 ? 1 : roll < 66 ? 2 : 5);
					say(6, 3);
					leaveTobby();
				}
			} else {
				if (flags[kUsedTobby202] < 3) {
					flags[kUsedTobby202] = 3;
					say(6, 6);
				} else {
					say(6, roll < 25 ? 1 : roll < 50 ? 2 : roll < 75 ? 5 : 6);
				}
				say(6, 3);
				leaveTobby();
			}
		}
		break;
	case kBelt:
		if (!flags[kChapter2Phase]) {
			if (!flags[kUsedBeltWithTobby202]) {
				flags[kUsedBeltWithTobby202] = 1;
				_held = 0;
				say(6, 0);
				callTobby();
				say(7, 0);
				animate(kCallTobbyChunk, 73, 82);
				_ownEffects[7].stop();
				_musics[kDayMusic].leave();
				playMovie("VB04");
				enter(kStoreroom, 3, _atOnce);
			} else {
				say(7, 40);
			}
		} else {
			say(7, 41 + _random.getRandomBit());
			if (flags[kUsedLeafWithScale204] != 1 || flags[kUsedBeltWithTobby202_2])
				return;
			flags[kUsedBeltWithTobby202_2] = 1;
			say(7, 43);
		}
		break;
	case kHat:
		say(8, 0);
		break;
	case kLizsRecorder:
		inventoryLine(51, 0);
		break;
	case kClaw:
		say(10, 0);
		break;
	case kLeaf:
		say(11, 0);
		break;
	case kCamera:
		say(12, 0);
		break;
	case kSoulExtractor:
		say(13, 0);
		break;
	case kSaltAndLemon:
		say(14, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::elChupacabrasAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (flags[kSeenDoor202] == 1 && !flags[kTookClaw202]) {
				say(17, 0);
			} else if (!flags[kTookSaltOrLemon202]) {
				say(17, 1 + _random.getRandomBit());
			} else if (!flags[kSeenElChupacabras202]) {
				flags[kSeenElChupacabras202] = 1;
				say(17, 3);
			} else {
				say(17, 1 + _random.getRandomNumber(2));
			}
		} else {
			say(18, _random.getRandomBit());
		}
		break;
	case kSaltOrLemon:
		say(19, 0);
		break;
	case kSoulExtractor:
		say(20, 0);
		break;
	case kLizsRecorder:
		inventoryLine(51, 0);
		break;
	case kCamera:
		say(23, 0);
		break;
	default:
		say(21, 1);
		break;
	}
}

void NextBigThingEngine::doorAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			lookAtClaw();
		} else if (!flags[kTookClaw202]) {
			if (!flags[kSeenDoor202]) {
				lookAtClaw();
				pullClaw();
				say(24, 3);
			} else {
				walkToSpot(kDoorSpot);
				pullClaw();
			}
			say(25, 0);
		} else if (flags[kVisitedRoom204] == 1 && !flags[kUsedLeafWithScale204] && !flags[kUsedDoor202]) {
			flags[kUsedDoor202] = 1;
			say(25, 3);
		} else if (flags[kUsedDoor202_2] < 2) {
			say(25, ++flags[kUsedDoor202_2]);
		} else {
			say(25, 1 + _random.getRandomBit());
		}
		break;
	case kBat:
		if (!flags[kTookClaw202]) {
			if (!flags[kSeenDoor202]) {
				lookAtClaw();
				pullClaw();
				say(24, 3);
				say(26, 0);
			} else {
				say(26, 2);
				walkToSpot(kDoorSpot);
			}
			animate(kBreakClawChunk, 1, 8);
			playStep(0.55f, 2);
			animate(kBreakClawChunk, 9, 13);
			playStep(0.55f, 2);
			animate(kBreakClawChunk, 14, 17);
			animate(kBreakClawChunk, 41, 44);
			playMusic(kThemeMusic, 55, 1);
			animate(kBreakClawChunk, 45, 48);
			playEffect(52, 0.59f);
			animate(kBreakClawChunk, 49, 49);
			animate(kBreakClawChunk, 50, 61, kClawChunk);
			playEffect(53, 0.58f);
			animate(kBreakClawChunk, 62, 62, kClawChunk);
			animate(kBreakClawChunk, 63, 65);
			playEffect(54, 0.59f);
			animate(kBreakClawChunk, 66, 71);
			playEffect(52, 0.58f);
			animate(kBreakClawChunk, 72, 94);
			playStep(0.55f, 2);
			animate(kBreakClawChunk, 95, 99);
			playStep(0.55f, 1);
			animate(kBreakClawChunk, 100, 104);
			playStep(0.55f, 1, true);
			animate(kBreakClawChunk, 105, 111);
			flags[kTookClaw202] = 1;
			take(kClaw, 26, 1);
			updateMansionByDay();
		} else {
			say(26, 3);
		}
		break;
	case kClaw:
		say(27, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::frontAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const uint roll = _random.getRandomNumber(99);
	switch (item) {
	case kNoItem:
		switch (flags[kWentToMansion202]) {
		case 0:
			say(28, 0);
			wait(160);
			say(28, 1);
			break;
		case 1:
			++flags[kWentToMansion202];
			say(28, 2);
			break;
		default:
			say(28, roll < 33 ? 0 : roll < 66 ? 2 : 3);
			break;
		}
		break;
	default:
		say(29, nextLine(kUsedBatWithMansion202, 2));
		break;
	}
}

void NextBigThingEngine::lookAtClaw() {
	byte *flags = _state.flags;
	if (!flags[kTookClaw202]) {
		if (!flags[kSeenDoor202]) {
			say(24, 0);
			walkToSpot(kDoorSpot);
			say(24, 1);
			say(24, 2);
			flags[kSeenDoor202] = 1;
			updateMansionByDay();
		} else {
			walkToSpot(kDoorSpot);
			say(24, 3);
		}
	} else {
		say(24, _random.getRandomBit() << 2);
	}
}

void NextBigThingEngine::callTobby() {
	waitForActor(kTobby, 0);
	_sceneValues[kTobbyCalled] = 0;
	animate(kCallTobbyChunk, 1, 1);
	playEffect(_ownEffects[7], 49, 0.34f, 0.0f, GameAudio::kLoop);
	_ownEffects[7].fadeTo(0.6f, 1000);
	animate(kCallTobbyChunk, 2, 9);
	playStep(0.29f, -1, true);
	animate(kCallTobbyChunk, 10, 13);
	playStep(0.29f);
	animate(kCallTobbyChunk, 14, 18);
	playEffect(47, 0.34f, 0.5f);
	animate(kCallTobbyChunk, 19, 21);
	playEffect(47, 0.32f, 0.5f);
	animate(kCallTobbyChunk, 22, 24);
	playEffect(48, 0.31f, 0.5f);
	animate(kCallTobbyChunk, 25, 26);
	playEffect(47, 0.31f, 0.5f);
	animate(kCallTobbyChunk, 27, 30);
	playEffect(48, 0.3f, 0.5f);
	animate(kCallTobbyChunk, 31, 31);
	playEffect(47, 0.31f, 0.5f);
	animate(kCallTobbyChunk, 32, 34);
	playEffect(50, 0.34f, 0.5f);
	animate(kCallTobbyChunk, 35, 51);
	_actors[kTobby].set(3);
	animate(kCallTobbyChunk, 52, 53);
	hold(kCallTobbyChunk, 53, -1, true);
}

void NextBigThingEngine::pullClaw() {
	animate(kBreakClawChunk, 1, 8);
	playStep(0.55f, 2);
	animate(kBreakClawChunk, 9, 13);
	playStep(0.55f, 2);
	animate(kBreakClawChunk, 14, 22);
	playEffect(51, 0.59f, 0.8f);
	animate(kBreakClawChunk, 23, 38);
	animate(kBreakClawChunk, 16, 13);
	playStep(0.55f, 2);
	animate(kBreakClawChunk, 12, 8);
	playStep(0.55f, 1);
	animate(kBreakClawChunk, 7, 2);
	playStep(0.55f, 1, true);
	animate(kBreakClawChunk, 1, 0);
}

void NextBigThingEngine::leaveTobby() {
	_sceneValues[kTobbyCalled] = 1;
	animate(kCallTobbyChunk, 15, 5);
	playStep(0.29f, -1, true);
	animate(kCallTobbyChunk, 4, 0);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
