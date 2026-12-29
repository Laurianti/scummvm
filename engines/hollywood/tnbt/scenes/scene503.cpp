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
	kElevatorChunk = 4, kFirstCageChunk, kEyeChunk = 9, kTreeChunk, kPlaceShowerheadChunk, kFaceFearChunk, kCardChunk,
	kPickCardChunk, kShowerheadChunk, kRunAwayChunk
};
// After the first ones there are the places where the tree and the fire extinguisher are before the tree grows, and then.
enum {
	kElevatorSpot = 1, kMouthSpot, kTreeSpot, kExtinguisherSpot, kParakeetsSpot, kShowerheadSpot, kThinTreeSpot, kThickTreeSpot,
	kThinTreeExtinguisherSpot, kThickTreeExtinguisherSpot
};
enum { kEyeFrame };
enum { kArrivalX = 839, kArrivalY = 985 };

void NextBigThingEngine::enterCrocodile() {
	setUpElevator();
	_sceneValues[kEyeFrame] = _random.getRandomNumber(8);
	_map.change(RoomMap::kZone, 5, 0);
	if (_state.flags[kUsedPaintWithQueenie505]) {
		// Now Liz has the courage to go in.
		_room.hotspots[kMouthSpot].verb = kGo;
		_room.hotspots[kMouthSpot].nameVariant = 1;
	}
	updateCrocodile();
}

void NextBigThingEngine::updateCrocodile() {
	// The tree comes out of the dark when Liz has to find a dance card. It becomes thicker when somebody waters it.
	const byte *flags = _state.flags;
	const bool found = flags[kVisitedRoom504], thick = flags[kUsedShowerheadWithCardTree503] && flags[kWateredCardTree502];
	_map.change(RoomMap::kHotspot, kTreeSpot, found ? kTreeSpot : 0);
	_map.change(RoomMap::kHotspot, kExtinguisherSpot, found ? kExtinguisherSpot : 0);
	_map.change(RoomMap::kHotspot, kThinTreeSpot, found && !thick ? kTreeSpot : 0);
	_map.change(RoomMap::kHotspot, kThickTreeSpot, found && thick ? kTreeSpot : 0);
	_map.change(RoomMap::kHotspot, kThinTreeExtinguisherSpot, found && !thick ? kExtinguisherSpot : 0);
	_map.change(RoomMap::kHotspot, kThickTreeExtinguisherSpot, found && thick ? kExtinguisherSpot : 0);
	_map.change(RoomMap::kHotspot, kShowerheadSpot, flags[kUsedShowerheadWithCardTree503] ? kShowerheadSpot : 0);
	if (thick)
		_room.hotspots[kTreeSpot].turnPoint = Common::Point(421, 848);
}

bool NextBigThingEngine::playCrocodileEntrance(bool atOnce) {
	if (_state.flags[kVisitedRoom503])
		comeFromElevator(atOnce);
	else
		runFromCrocodile();
	return true;
}

void NextBigThingEngine::runFromCrocodile() {
	// Liz sees the crocodile, runs back into the elevator, and comes out again when she has calmed down.
	static const struct {
		byte frame;
		float side;
	} steps[] = {{6, 0.37f}, {12, 0.4f}, {18, 0.43f}, {22, 0.44f}, {37, 0.39f}, {41, 0.34f}};
	Actor &doors = _actors[kElevator];
	placePlayer(Common::Point(kArrivalX, kArrivalY), 3);
	hold(kRunAwayChunk, 0);
	doors.set(kElevatorOpens);
	playMusic(kMomentMusic, 160, 1);
	while (running() && doors.frame() <= 26) {
		poll(false);
		tick();
	}
	uint frame = 1;
	for (const auto &step : steps) {
		if (step.frame == 37) {
			animate(kRunAwayChunk, frame, 29);
			playEffect(61, 0.43f);
			frame = 30;
		}
		animate(kRunAwayChunk, frame, step.frame);
		playStep(step.side, -1, step.frame == 22);
		frame = step.frame + 1;
	}
	animate(kRunAwayChunk, frame, 43);
	hold(kRunAwayChunk, 46);
	playMusic(kCrocodileMusic, 1, kMusicVolume);
	doors.set(kElevatorCloses);
	waitForActor(kElevator, kElevatorIsClosed);
	wait(2000);
	doors.set(kElevatorOpens);
	animate(kRunAwayChunk, 46, 110);
	playStep(0.38f);
	animate(kRunAwayChunk, 111, 116);
	playStep(0.4f);
	animate(kRunAwayChunk, 117, 119);
	doors.set(kElevatorCloses);
	animate(kRunAwayChunk, 120, 121);
	playStep(0.43f);
	animate(kRunAwayChunk, 122, 126);
	playStep(0.44f, -1, true);
	animate(kRunAwayChunk, 127, 128);
	placePlayer(Common::Point(kArrivalX, kArrivalY), 3);
	_state.flags[kVisitedRoom503] = 1;
}

bool NextBigThingEngine::isBehindDoors(byte zone) const {
	if (_animation == kRunAwayChunk)
		return _frame < 5 || (_frame > 45 && _frame < 65);
	return (_state.position.y < 913 && zone == 5) || (_state.position.y < 975 && zone == 2);
}

void NextBigThingEngine::drawCrocodile() {
	const byte *flags = _state.flags;
	const bool hasShowerhead = flags[kUsedShowerheadWithCardTree503], thick = hasShowerhead && flags[kWateredCardTree502];
	const bool juiced = flags[kUsedJuicerWithFireExtinguisher503];
	// The four boxes of the parakeets, from the nearest one.
	for (uint i = 0; i < 4; ++i)
		drawAnimation(kFirstCageChunk + i, (_time / kFrameTime + 9 * i) % 35);
	drawAnimation(kEyeChunk, _sceneValues[kEyeFrame]);
	if (flags[kVisitedRoom504])
		drawAnimation(kTreeChunk, (thick ? 2 : 0) + juiced);
	if (thick && !flags[kTookDanceCard503])
		drawAnimation(kCardChunk, _animation == kPickCardChunk && _frame > 29 ? _frame - 29 : juiced);
	if (hasShowerhead)
		drawAnimation(kShowerheadChunk, 0);
	drawActor(1);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawActor(0);
}

void NextBigThingEngine::advanceCrocodile() {
	// The eye follows Liz.
	int &eye = _sceneValues[kEyeFrame];
	const int wanted = _state.position.x / 240;
	eye += wanted > eye ? 1 : wanted < eye ? -1 : 0;
	advanceElevator();
}

void NextBigThingEngine::crocodileAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kElevatorSpot:
		takeElevator();
		break;
	case kMouthSpot:
		mouthAction(verb, item);
		break;
	case kTreeSpot:
		cardTreeAction(verb, item);
		break;
	case kExtinguisherSpot:
		extinguisherAction(verb, item);
		break;
	case kParakeetsSpot:
		parakeetsAction(verb, item);
		break;
	case kShowerheadSpot:
		if (verb == kLook)
			say(24, nextLine(kSeenShowerhead503, 2));
		else
			say(25, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::mouthAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
	case kCourage:
		if (verb == kLook)
			say(2, flags[kWentToMouth503] ? 3 : nextLine(kSeenMouth503, 3));
		else if (!flags[kUsedPaintWithQueenie505])
			say(3, _random.getRandomNumber(2));
		else if (flags[kWentToMouth503])
			say(3, 6);
		else
			faceFear();
		break;
	case kSewingKit:
		say(4, 0);
		break;
	case kDreamHipFlask:
		say(5, 0);
		break;
	case kJuicer:
		if (flags[kUsedJuicerWithMouth503]) {
			say(7, 0);
			break;
		}
		// Liz talks with herself.
		for (uint i = 0; i < 4; ++i) {
			leanPlayer(i % 2);
			say(7, i);
		}
		restPlayer();
		flags[kUsedJuicerWithMouth503] = 1;
		break;
	default:
		break;
	}
}

void NextBigThingEngine::faceFear() {
	const bool last = _state.flags[kTunedOrchestra504];
	startLine(_texts.find(TextStore::textId(_room.id, 3, 3)));
	walkInView(_room.hotspots[kMouthSpot].walkPoint, 1);
	finishSpeech();
	animate(kFaceFearChunk, 1, 25);
	hold(kFaceFearChunk, 26);
	_state.flags[kWentToMouth503] = 1;
	playMovie("VE19");
	showGoal(24, TextStore::textId(_room.id, 3, 4));
	if (!last)
		take(kThirdButton, 3, 5);
	animate(kFaceFearChunk, 27, 28);
	playStep(0.58f);
	animate(kFaceFearChunk, 29, 33);
	playStep(0.57f);
	animate(kFaceFearChunk, 34, 34);
	placePlayer(_state.position, 5);
	if (last) {
		// Now Liz has both halves of the last button.
		speak(TextStore::textId(kJungle, 90, 0));
		enter(kElevatorPanel, 2);
	}
}

void NextBigThingEngine::cardTreeAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const bool thick = flags[kWateredCardTree502];
	flags[kFoundCardTree503] = 1;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(8, thick ? 2 + nextLine(kSeenThickTree503, 2) : nextLine(kSeenCardTree503, 2));
		} else if (!thick) {
			byte &uses = flags[kUsedCardTree503];
			say(9, uses < 2 ? uses++ : !_random.getRandomNumber(3));
		} else if (flags[kTookDanceCard503]) {
			say(9, 4 + _random.getRandomBit());
		} else {
			walkInView(_room.hotspots[kTreeSpot].walkPoint, 7);
			say(9, 2);
			animate(kPickCardChunk, 1, 45);
			playEffect(83, 0.35f);
			animate(kPickCardChunk, 46, 52);
			flags[kTookDanceCard503] = 1;
			take(kDanceCard, 9, 3);
			enter(kBallroom, 3);
		}
		break;
	case kShowerhead:
		removeItem(kShowerhead);
		say(10, 0);
		walkTo(192, 889, 7);
		animate(kPlaceShowerheadChunk, 1, 20);
		playMovie(flags[kUsedJuicerWithFireExtinguisher503] ? "VE20" : "VE05");
		flags[kUsedShowerheadWithCardTree503] = 1;
		updateCrocodile();
		say(10, 1);
		break;
	case kDreamHipFlask:
		say(11, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::extinguisherAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenExtinguisher503];
	const bool juiced = flags[kUsedJuicerWithFireExtinguisher503];
	if (item) {
		if (juiced) {
			say(15, 3);
			return;
		}
		// Queenie needs its color, but Liz does not always know it yet.
		const bool wanted = flags[kPaintings505] == 5;
		if (!wanted)
			say(15, 0);
		playMovie("VE14");
		take(kPaint, 15, wanted ? 2 : 1);
		flags[kUsedJuicerWithFireExtinguisher503] = 1;
	} else if (verb != kLook) {
		say(14, nextLine(kUsedExtinguisher503, 3));
	} else if (juiced) {
		say(13, 3);
	} else if (seen == 1 || (seen && _random.getRandomBit())) {
		say(13, 2);
		seen = 2;
	} else {
		say(13, 0);
		if (!seen || _random.getRandomBit()) {
			wait(160);
			say(13, 1);
		}
		seen = MAX<byte>(seen, 1);
	}
}

void NextBigThingEngine::parakeetsAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			byte &seen = flags[kSeenParakeets503];
			say(16, seen < 2 ? seen : _random.getRandomNumber(2));
			if (seen == 1) {
				wait(160);
				say(16, 2);
			}
			seen = MIN(seen + 1, 2);
		} else {
			static const byte lines[] = {0, 1, 1, 2};
			byte &uses = flags[kUsedParakeets503];
			say(17, uses < 3 ? uses++ : lines[_random.getRandomNumber(3)]);
		}
		break;
	case kSewingKit:
		say(18, 0);
		break;
	case kShowerhead:
		say(19, 0);
		break;
	case kDreamHipFlask:
		say(20, 0);
		break;
	case kTeddyBear:
		say(21, 0);
		break;
	case kHelmet:
		say(22, 0);
		break;
	case kCourage:
		say(23, 0);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
