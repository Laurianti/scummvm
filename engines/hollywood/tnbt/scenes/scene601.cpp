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
	kElevatorChunk = 6, kStairsChunk, kGoIntoElevatorChunk, kLeaveElevatorChunk, kChairChunk, kTiedDanChunk, kStrapsChunk,
	kLeverChunk, kCageChunk, kCagedFlyChunk, kSpitChunk, kSleepingLizChunk, kZelssiusChunk, kTableChunk, kDoorChunk,
	kGoOutChunk, kComeInChunk, kPressSwitchChunk
};
enum {
	kZelssiusPlaceSpot = 1, kDoorSpot, kElevatorSpot, kCageSpot, kLeverSpot, kSwitchSpot, kLegSpot, kLizSpot,
	kLoweredCageSpot, kFeetSpot
};
enum { kDanCalled, kFlyCalled, kZelssiusCalled };
enum { kTiedDan, kCagedFly, kZelssius, kSleepingLiz, kLaboratoryDoor, kElevatorDoor };
enum { kZelssiusSpeaker = 10, kFlySpeaker };

// On the chair he struggles in two ways. Once he has a foot free he hides it from Zelssius.
enum {
	kDanIsTied, kDanStruggles, kDanFreesFoot = 3, kDanHasFootFree, kDanHidesFoot, kDanPullsLever, kDanFreesHand,
	kDanHasHandFree
};
// He listens to Dan when he calls him. Below he does the same things as near the ceiling.
enum {
	kFlyListens, kFlySpits, kFlyWaits, kFlyScratches, kFlyRubsHands, kFlyTurnsAway, kFlyTurns, kBelow,
	kCageGoesDown = 2 * kBelow, kCageGoesUp
};
// In the end he is the one that sits in the cage.
enum { kZelssiusIsAway, kZelssiusComes, kZelssiusTalks, kZelssiusLeaves, kZelssiusPullsLever, kZelssiusSits };
enum { kLizSleeps, kLizSleepsOnSide, kLizTurns, kLizTurnsBack, kLizDreams };
enum { kDoorIsClosed, kDoorOpens, kDoorIsOpen, kDoorCloses };

// What Dan can ask Zelssius. The last question comes when he has thought of the leg.
static const struct {
	Flag asked;
	byte variant;
} zelssiusQuestions[] = {
	{kAsked601_92_0, 0}, {kAsked601_92_1, 1}, {kAsked601_92_3, 3}, {kAsked601_92_4, 4}, {kAsked601_92_5, 5}
};
enum { kLegQuestion = 4, kSendAway, kBetrayFly };

// Later in the chapter there are two other lines: one after the other, and then one of them by chance.
static uint laterLine(byte &count, byte first, Common::RandomSource &random) {
	count = MAX(count, first);
	return count < first + 2 ? count++ - first : random.getRandomBit();
}

void NextBigThingEngine::enterLaboratory() {
	static const AnimationState danStates[] = {
		{0, 0, 0}, {19, 26, 0}, {29, 43, 0}, {46, 63, 4}, {108, 108, 4}, {100, 104, 0}, {66, 84, 4}, {87, 98, 8}, {98, 98, 8}
	};
	static const AnimationState flyStates[] = {
		{0, 0, 0}, {49, 58, 0}, {22, 22, 2}, {23, 31, 2}, {33, 44, 2}, {19, 21, 2}, {21, 19, 0},
		{73, 73, 7}, {122, 131, 7}, {95, 95, 9}, {96, 104, 9}, {106, 117, 9}, {92, 94, 9}, {94, 92, 7}, {61, 70, 9}, {70, 61, 2}
	};
	static const AnimationState doorStates[] = {{3, 3, 0}, {4, 25, 2}, {25, 25, 2}, {24, 3, 0}};
	static const AnimationState elevatorStates[] = {{0, 0, 0}, {1, 25, 2}, {25, 25, 2}, {24, 0, 0}};
	_actors[kTiedDan].setStates(danStates);
	_actors[kCagedFly].setStates(flyStates);
	_actors[kLaboratoryDoor].setStates(doorStates);
	_actors[kLaboratoryDoor].set(kDoorIsClosed);
	_actors[kElevatorDoor].setStates(elevatorStates);
	restInLaboratory(kTiedDan);
	restInLaboratory(kCagedFly);
	setUpSleepers();

	const byte *flags = _state.flags;
	const byte part = flags[kChapter6Phase600];
	RoomInfo::Hotspot *hotspots = _room.hotspots;
	// In the first part Dan is tied to the chair, and nobody walks here.
	_room.hasPlayer = part > 0;
	if (!part) {
		_actors[kTiedDan].set(flags[kAsked601_82_5] ? kDanHasFootFree : kDanIsTied);
		_actors[kCagedFly].set(flags[kLoweredCage601] ? kBelow + kFlyWaits : kFlyWaits);
		hotspots[kDoorSpot].leavesAtOnce = hotspots[kElevatorSpot].leavesAtOnce = false;
	} else {
		static const byte closed[] = {1, 3, 5};
		for (byte zone : closed)
			_map.change(RoomMap::kZone, zone, 0);
		// Now he only goes through the exits.
		for (uint spot = kZelssiusPlaceSpot; spot <= kElevatorSpot; ++spot) {
			hotspots[spot].verbs = 0;
			hotspots[spot].verb = kGo;
		}
		hotspots[kDoorSpot].nameVariant = flags[kVisitedRoom603];
		hotspots[kCageSpot].nameVariant = 1;
		_map.change(RoomMap::kHotspot, kLegSpot, part == 1 ? kLizSpot : 0);
	}
	// In the second part Liz is on the chair, with her feet in front of the lever.
	_map.change(RoomMap::kHotspot, kLizSpot, part == 1 ? kLizSpot : 0);
	_map.change(RoomMap::kHotspot, kFeetSpot, part == 1 ? kLizSpot : kLeverSpot);
	updateLaboratory();
}

void NextBigThingEngine::setUpSleepers() {
	// From the bridge in the cave one sees them too.
	static const AnimationState zelssiusStates[] = {
		{0, 0, 0}, {18, 40, 2}, {41, 41, 2}, {60, 85, 0}, {101, 132, 0}, {136, 136, 5}, {137, 142, 5}, {145, 168, 5}
	};
	static const AnimationState lizStates[] = {{0, 0, 0}, {5, 5, 1}, {1, 4, 1}, {11, 14, 0}, {16, 43, 0}};
	_actors[kZelssius].setStates(zelssiusStates);
	_actors[kSleepingLiz].setStates(lizStates);
	if (_state.flags[kChapter6Phase600])
		_actors[kZelssius].set(kZelssiusSits);
	restInLaboratory(kZelssius);
	restInLaboratory(kSleepingLiz);
}

void NextBigThingEngine::updateLaboratory() {
	const byte *flags = _state.flags;
	const bool below = !_room.hasPlayer && flags[kLoweredCage601];
	_map.change(RoomMap::kHotspot, kCageSpot, below ? 0 : kCageSpot);
	_map.change(RoomMap::kHotspot, kLoweredCageSpot, below ? kCageSpot : 0);
	_room.hotspots[kCageSpot].markerPoint.y = below ? 448 : 138;
	_room.hotspots[kZelssiusPlaceSpot].nameVariant = _room.hasPlayer ? 2 : flags[kTalkedToZelssius601];
}

bool NextBigThingEngine::playLaboratoryEntrance(uint way, bool atOnce) {
	if (way == 1) {
		_state.flags[kVisitedRoom601] = 1;
		// Nobody is there, but the steps are as loud as from that place.
		placePlayer(Common::Point(752, 903), 3);
		_actors[kZelssius].set(kZelssiusTalks);
		_sceneValues[kZelssiusCalled] = 1;
		playMovie("VF01");
		// The music of the zeppelin ends, also when the player does not want to see the movie.
		_musics[kLastMusic].fadeOut(3000);
		playNoise(0, 1, 0.5f);
		say(0, 50);
		_sceneValues[kDanCalled] = 1;
		waitForActors();
		say(0, 51);
		_sceneValues[kDanCalled] = 0;
		showGoal(31, TextStore::textId(_room.id, 0, 52));
		say(0, 53);
		_sceneValues[kZelssiusCalled] = 0;
		waitForActor(kZelssius, kZelssiusIsAway);
		_sceneValues[kFlyCalled] = 1;
		waitForActors();
		say(0, 54);
		_sceneValues[kDanCalled] = 1;
		waitForActors();
		say(0, 55);
		return true;
	}
	if (way == 2 || atOnce)
		return false;
	comeIn(way, true);
	if (way == 4) {
		comeDownStairs();
		return true;
	}
	// The door opens before one sees Dan.
	hold(kComeInChunk, 0);
	_actors[kLaboratoryDoor].set(kDoorOpens);
	wait(9 * kFrameTime);
	animate(kComeInChunk, 1, 10);
	playStep(0.88f);
	animate(kComeInChunk, 11, 17);
	playStep(0.85f);
	animate(kComeInChunk, 18, 27);
	_actors[kLaboratoryDoor].set(kDoorCloses);
	animate(kComeInChunk, 28, 28);
	playStep(0.89f);
	animate(kComeInChunk, 29, 29);
	waitForActor(kLaboratoryDoor, kDoorIsClosed);
	return true;
}

void NextBigThingEngine::drawLaboratory() {
	const Actor &dan = _actors[kTiedDan], &fly = _actors[kCagedFly], &zelssius = _actors[kZelssius];
	const bool below = !_room.hasPlayer && _state.flags[kLoweredCage601], moves = fly.state() >= kCageGoesDown;
	// The lever moves with whoever pulls it.
	uint lever = below || fly.state() == kCageGoesDown ? 76 : 72;
	if (dan.state() == kDanPullsLever)
		lever = CLIP<uint>(dan.frame(), 72, 76);
	else if (zelssius.state() == kZelssiusPullsLever)
		lever = MIN<uint>(zelssius.frame(), 105);
	// The leg is not on the table any more. The original has this picture too, but it never gets on the screen.
	if (_room.hasPlayer)
		drawAnimation(kTableChunk, 0);
	drawAnimation(kElevatorChunk, _actors[kElevatorDoor].frame());
	drawAnimation(kLeverChunk, lever);
	drawAnimation(kCageChunk, moves ? fly.frame() : below ? 71 : 60);
	drawAnimation(kDoorChunk, _actors[kLaboratoryDoor].frame());
	drawAnimation(kChairChunk, _room.hasPlayer ? 2 : 0);
	if (!_room.hasPlayer)
		drawCaptives();
	else if (_state.flags[kChapter6Phase600] == 1)
		drawAnimation(kSleepingLizChunk, _actors[kSleepingLiz].frame());
	drawActor(false);
	drawAnimation(kZelssiusChunk,
		zelssius.frame() + (zelssius.state() == kZelssiusTalks ? face(_speaking && _speaker == kZelssiusSpeaker) : 0));
}

void NextBigThingEngine::drawCaptives() {
	const Actor &dan = _actors[kTiedDan], &fly = _actors[kCagedFly];
	const byte pose = dan.state();
	const bool listens = fly.state() == kFlyListens || fly.state() == kBelow + kFlyListens;
	drawAnimation(kCagedFlyChunk, fly.frame() + (listens ? face(_speaking && _speaker == kFlySpeaker) : 0));
	// The strap of a foot opens, and in the end the one of a hand too.
	uint straps = _state.flags[kAsked601_82_5] ? 50 : 45;
	if (pose >= kDanFreesHand)
		straps = dan.frame();
	else if (pose == kDanFreesFoot || pose == kDanHasFootFree)
		straps = CLIP<uint>(dan.frame(), straps, 50);
	drawAnimation(kStrapsChunk, straps);
	// The saliva of Fly flies there, and the last time it stays.
	if ((fly.state() == kFlySpits && fly.frame() > 53) || (fly.state() == kBelow + kFlySpits && fly.frame() > 126))
		drawAnimation(kSpitChunk, fly.frame());
	else if (pose >= kDanFreesHand)
		drawAnimation(kSpitChunk, 131);
	drawAnimation(kTiedDanChunk, dan.frame() + (pose == kDanIsTied || pose == kDanHasFootFree ? face(isPlayerTalking()) : 0));
}

bool NextBigThingEngine::isLaboratoryStill() const {
	// Whoever has been called is ready to talk, and nobody is at the lever.
	const byte dan = _actors[kTiedDan].state(), fly = _actors[kCagedFly].state(), zelssius = _actors[kZelssius].state();
	return (!isCalled(kDanCalled) || dan == kDanIsTied || dan == kDanHasFootFree || dan == kDanHasHandFree) &&
		(!isCalled(kFlyCalled) || fly == kFlyListens || fly == kBelow + kFlyListens) &&
		(!isCalled(kZelssiusCalled) || zelssius == kZelssiusTalks) && zelssius != kZelssiusPullsLever;
}

void NextBigThingEngine::restInLaboratory(uint who) {
	// For how long each one stays as it is, before it moves by itself.
	static const byte least[] = {30, 50, 30, 30}, more[] = {49, 124, 99, 149};
	_actors[who].pause(least[who] + _random.getRandomNumber(more[who]));
}

void NextBigThingEngine::advanceCagedFly() {
	Actor &fly = _actors[kCagedFly];
	const byte state = fly.state(), place = state < kBelow ? 0 : kBelow;
	const bool called = isCalled(kFlyCalled);
	if (state == place + kFlyListens) {
		if (!called)
			fly.set(place + kFlyTurnsAway);
		return;
	}
	if (state == place + kFlyWaits) {
		if (called)
			fly.set(place + kFlyTurns);
		else if (!fly.isPaused())
			fly.set(place + kFlyScratches + _random.getRandomBit());
		return;
	}
	fly.advance();
	if (fly.state() == kFlyWaits || fly.state() == kBelow + kFlyWaits)
		restInLaboratory(kCagedFly);
	if (state >= kCageGoesDown && fly.state() != state) {
		_state.flags[kLoweredCage601] = state == kCageGoesDown;
		updateLaboratory();
	}
}

void NextBigThingEngine::advanceTiedDan() {
	Actor &dan = _actors[kTiedDan];
	if (dan.state() == kDanIsTied) {
		if (isPlayerTalking() || isCalled(kDanCalled))
			return;
		if (!_state.flags[kAsked601_82_5]) {
			if (!dan.isPaused())
				dan.set(kDanStruggles + _random.getRandomBit());
		} else if (_actors[kZelssius].state() == kZelssiusIsAway) {
			dan.set(kDanFreesFoot);
		}
		return;
	}
	if (dan.state() == kDanHidesFoot && dan.isAtEnd())
		playStep(0.35f, 2);
	dan.advance();
	if (dan.state() == kDanIsTied)
		restInLaboratory(kTiedDan);
	else if (dan.state() == kDanPullsLever && dan.frame() == 77)
		_actors[kCagedFly].set(kCageGoesDown);
}

void NextBigThingEngine::advanceZelssius() {
	static const struct {
		byte frame;
		float side;
	} steps[] = {
		{25, 0.33f}, {31, 0.35f}, {37, 0.36f}, {65, 0.37f}, {70, 0.37f}, {75, 0.35f}, {80, 0.34f}, {85, 0.34f}, {114, 0.36f},
		{119, 0.36f}, {124, 0.34f}, {129, 0.33f}
	};
	Actor &zelssius = _actors[kZelssius];
	switch (zelssius.state()) {
	case kZelssiusIsAway:
		if (isCalled(kZelssiusCalled))
			zelssius.set(kZelssiusComes);
		return;
	case kZelssiusTalks:
		if (!isCalled(kZelssiusCalled))
			zelssius.set(kZelssiusLeaves);
		return;
	case kZelssiusSits:
		if (!zelssius.isPaused())
			zelssius.set(kZelssiusSits + (_random.getRandomNumber(99) < 10 ? 1 : 2));
		return;
	default:
		break;
	}
	zelssius.advance();
	if (zelssius.state() == kZelssiusSits)
		restInLaboratory(kZelssius);
	else if (zelssius.state() == kZelssiusPullsLever && zelssius.frame() == 106)
		_actors[kCagedFly].set(kCageGoesUp);
	for (const auto &step : steps) {
		if (zelssius.frame() == step.frame)
			playStep(step.side, 0);
	}
}

void NextBigThingEngine::advanceSleepingLiz() {
	Actor &liz = _actors[kSleepingLiz];
	if (liz.state() == kLizSleeps) {
		if (!liz.isPaused())
			liz.set(_random.getRandomBit() ? kLizTurns : kLizDreams);
	} else if (liz.state() == kLizSleepsOnSide) {
		if (!liz.isPaused())
			liz.set(kLizTurnsBack);
	} else {
		liz.advance();
		if (liz.state() == kLizSleeps || liz.state() == kLizSleepsOnSide)
			restInLaboratory(kSleepingLiz);
	}
}

void NextBigThingEngine::advanceLaboratory() {
	static const struct {
		byte actor, state, frame, sample;
		float side;
	} noises[] = {
		{kTiedDan, kDanStruggles, 20, 24, 0.23f}, {kTiedDan, kDanStruggles + 1, 30, 25, 0.23f},
		{kTiedDan, kDanPullsLever, 72, 23, 0.35f}, {kTiedDan, kDanFreesHand, 88, 31, 0.35f},
		{kCagedFly, kFlySpits, 52, 30, 0.45f}, {kCagedFly, kFlyScratches, 25, 26, 0.35f},
		{kCagedFly, kFlyRubsHands, 35, 27, 0.35f},
		{kCagedFly, kBelow + kFlySpits, 123, 30, 0.45f}, {kCagedFly, kBelow + kFlySpits, 131, 32, 0.45f},
		{kCagedFly, kBelow + kFlyScratches, 98, 26, 0.35f}, {kCagedFly, kBelow + kFlyRubsHands, 108, 27, 0.35f},
		{kCagedFly, kCageGoesDown, 62, 28, 0.35f}, {kCagedFly, kCageGoesUp, 68, 29, 0.35f},
		{kZelssius, kZelssiusPullsLever, 102, 23, 0.23f},
		{kLaboratoryDoor, kDoorOpens, 5, 34, 0.9f}, {kLaboratoryDoor, kDoorCloses, 16, 35, 0.9f},
		{kLaboratoryDoor, kDoorCloses, 13, 34, 0.9f}, {kElevatorDoor, kDoorOpens, 2, 33, 0.72f},
		{kElevatorDoor, kDoorCloses, 23, 33, 0.72f}
	};
	if (_room.hasPlayer) {
		advanceSleepingLiz();
	} else {
		advanceTiedDan();
		advanceCagedFly();
	}
	advanceZelssius();
	_actors[kLaboratoryDoor].advance();
	_actors[kElevatorDoor].advance();
	for (const auto &noise : noises) {
		if (_actors[noise.actor].state() == noise.state && _actors[noise.actor].frame() == noise.frame)
			playEffect(noise.sample, noise.side);
	}
}

void NextBigThingEngine::laboratoryAction(byte spot, Verb verb, byte item) {
	const bool tied = !_room.hasPlayer;
	if (tied) {
		// Dan stops moving, and he has not called the others yet.
		_sceneValues[kDanCalled] = 1;
		_sceneValues[kFlyCalled] = _sceneValues[kZelssiusCalled] = 0;
		waitForActors();
	}
	switch (spot) {
	case kZelssiusPlaceSpot:
		if (verb == kLook)
			lookForZelssius();
		else
			talkToZelssius();
		break;
	case kDoorSpot:
		if (tied) {
			// The original forgets the second line, and says the first one for both.
			say(verb == kLook ? 3 : 4, 0);
			break;
		}
		if (!_atOnce) {
			animate(kGoOutChunk, 1, 3);
			_actors[kLaboratoryDoor].set(kDoorOpens);
			animate(kGoOutChunk, 4, 21);
			playStep(0.88f);
			animate(kGoOutChunk, 22, 27);
			playStep(0.84f);
			animate(kGoOutChunk, 28, 40);
		}
		enter(kCaveBridge, 1, _atOnce);
		break;
	case kElevatorSpot:
		if (tied) {
			if (verb == kLook)
				say(5, nextLine(kSeenElevator601, 3));
			else
				say(6, nextLine(kWentToElevator601, 2));
			break;
		}
		if (!_atOnce)
			climbStairs();
		enter(kCorridor, 1, _atOnce);
		break;
	case kCageSpot:
		cageAction(verb, item);
		break;
	case kLeverSpot:
		leverAction(verb);
		break;
	case kSwitchSpot:
		switchAction(verb);
		break;
	case kLegSpot:
		if (verb == kLook)
			say(13, nextLine(kSeenLeg601, 2));
		else
			say(14, nextLine(kUsedLeg601, 2));
		break;
	case kLizSpot:
		sleepingLizAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::climbStairs() {
	// Dan fades away on the stairs, and comes back near the elevator.
	animate(kStairsChunk, 1, 4);
	playStep(0.62f, 1);
	animate(kStairsChunk, 5, 9);
	playStep(0.6f, 1, false, 0.7f);
	animate(kStairsChunk, 10, 14);
	playStep(0.58f, 1, false, 0.5f);
	animate(kStairsChunk, 15, 19);
	playStep(0.56f, 1, false, 0.3f);
	animate(kStairsChunk, 20, 27);
	_actors[kElevatorDoor].set(kDoorOpens);
	playStep(0.6f, 1, false, 0.5f);
	animate(kGoIntoElevatorChunk, 1, 6);
	playStep(0.65f, 1, false, 0.6f);
	animate(kGoIntoElevatorChunk, 7, 12);
	playStep(0.69f, 1, false, 0.7f);
	animate(kGoIntoElevatorChunk, 13, 17);
	playStep(0.72f, 1, false, 0.8f);
	animate(kGoIntoElevatorChunk, 18, 22);
	playStep(0.8f, 1);
	animate(kGoIntoElevatorChunk, 23, 25);
}

void NextBigThingEngine::comeDownStairs() {
	_actors[kElevatorDoor].set(kDoorCloses);
	animate(kLeaveElevatorChunk, 1, 6);
	playStep(0.71f, 1);
	animate(kLeaveElevatorChunk, 7, 12);
	playStep(0.68f, 1, false, 0.8f);
	animate(kLeaveElevatorChunk, 13, 18);
	playStep(0.64f, 1, false, 0.6f);
	animate(kLeaveElevatorChunk, 19, 23);
	playStep(0.6f, 1, false, 0.4f);
	animate(kLeaveElevatorChunk, 24, 25);
	animate(kStairsChunk, 29, 34);
	playStep(0.54f, 1, false, 0.5f);
	animate(kStairsChunk, 35, 40);
	playStep(0.57f, 1, false, 0.6f);
	animate(kStairsChunk, 41, 46);
	playStep(0.6f, 1, false, 0.7f);
	animate(kStairsChunk, 47, 52);
	playStep(0.63f, 0, false, 0.8f);
	animate(kStairsChunk, 53, 55);
	playStep(0.63f, 0);
	animate(kStairsChunk, 56, 56);
}

void NextBigThingEngine::cageAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (_room.hasPlayer) {
			if (verb == kLook)
				say(7, 3 + laterLine(flags[kSeenProfessorFly601], 3, _random));
			else
				say(8, laterLine(flags[kTalkedToProfessorFly601], 1, _random));
		} else if (verb == kLook) {
			say(7, nextLineAfter(kSeenProfessorFly601, flags[kAsked601_82_5]));
		} else {
			talkToCagedFly();
		}
		break;
	case kRoboticBat:
		say(16, 0);
		break;
	case kReallyBigThing:
		say(18, 0);
		break;
	case kChipExtractor:
		say(19, 0);
		break;
	default:
		say(17, 0);
		break;
	}
}

void NextBigThingEngine::leverAction(Verb verb) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenLever601], &used = flags[kUsedLever601];
	if (_room.hasPlayer) {
		if (verb == kLook) {
			say(9, seen < 4 ? 3 : 1 + 2 * _random.getRandomBit());
			seen = 4;
		} else {
			say(10, 6 + laterLine(used, 3, _random));
		}
	} else if (verb == kLook) {
		say(9, nextLineAfter(kSeenLever601, flags[kAsked601_82_5]));
	} else if (!flags[kAsked601_82_5]) {
		say(10, nextLine(kUsedLever601, 2));
	} else if (used == 3) {
		say(10, 5);
	} else {
		// Dan can only reach it with his foot.
		_sceneValues[kDanCalled] = 0;
		waitForActor(kTiedDan, kDanHasFootFree);
		_sceneValues[kDanCalled] = 1;
		say(10, 2);
		_actors[kTiedDan].set(kDanPullsLever);
		waitForActors();
		_sceneValues[kFlyCalled] = 1;
		waitForActors();
		say(10, 3);
		_sceneValues[kFlyCalled] = 0;
		say(10, 4);
		used = 3;
	}
}

void NextBigThingEngine::switchAction(Verb verb) {
	byte &used = _state.flags[kUsedSwitch601];
	if (verb == kLook) {
		say(11, used < 3 ? nextLine(kSeenSwitch601, 2) : 2);
	} else if (!_room.hasPlayer) {
		say(12, nextLine(kUsedSwitch601, 2));
	} else if (used == 3) {
		say(12, 3);
	} else {
		walkToSpot(kSwitchSpot);
		_musics[kLaboratoryMusic].fadeTo(0, 2000);
		animate(kPressSwitchChunk, 1, 6);
		playMovie("VF15");
		_musics[kLaboratoryMusic].fadeTo(kMusicVolume, 4000);
		placePlayer(_room.hotspots[kSwitchSpot].walkPoint, 5);
		used = 3;
		say(12, 2);
	}
}

void NextBigThingEngine::sleepingLizAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem: {
		// When Dan has the tickets he does not ask for them any more.
		const uint row = verb == kLook ? 20 : 21;
		const Flag flag = verb == kLook ? kSeenLiz601 : kTalkedToLiz601;
		byte &count = _state.flags[flag];
		if (!hasItem(kReallyBigThing)) {
			say(row, nextLine(flag, 2));
		} else {
			say(row, count < 3 ? 2 : 1 + _random.getRandomBit());
			count = 3;
		}
		break;
	}
	case kRoboticBat:
		say(22, 0);
		break;
	case kBracelet:
		say(23, 0);
		break;
	default:
		say(24, 0);
		break;
	}
}

void NextBigThingEngine::setUpCagedFlyDialogue() {
	const byte *flags = _state.flags;
	const bool dry = flags[kFlyIsDry601];
	_dialogue.clear();
	_dialogue.setOption(0, 0, false, 0, 82, 0, 83, 0);
	_dialogue.setOption(0, 1, false, 0, 82, 1, 83, 1);
	_dialogue.setOption(0, 2, false, 0, 82, 4, 83, 4);
	_dialogue.setOption(0, 3, false, Dialogue::kEnd, 82, 5, 83, 5);
	if (!flags[kAsked601_82_0]) {
		_dialogue.showOption(0, 0);
	} else if (!flags[kAsked601_82_1]) {
		_dialogue.showOption(0, 1);
	} else if (!flags[kAsked601_82_4]) {
		_dialogue.showOption(0, 2);
	} else if (!flags[kAsked601_82_5]) {
		_dialogue.showOption(0, 3);
	} else {
		// He is too far, until the cage is down. Then he has no more saliva.
		const uint refusals = flags[kAsked601_82_12], excuse = refusals < 2 ? refusals : _random.getRandomBit();
		_dialogue.setOption(0, 4, true, 0, 82, 12, 83, 12 + (!flags[kLoweredCage601] ? excuse : dry ? 3 : 2));
	}
	_dialogue.setOption(0, 5, flags[kAsked601_82_1] && !flags[kAsked601_82_20], 0, 82, 20, 83, 20);
	_dialogue.setOption(0, 6, flags[kAsked601_82_20] && dry, 1, 82, 21);
	_dialogue.setOption(0, 7, true, 0, 82, 22, 83, 23);
	_dialogue.setOption(0, 8, false, 0, 82, 25, 83, 25);
	_dialogue.setOption(0, 9, false, 0, 82, 30, 83, 30);
	_dialogue.setOption(0, 10, false, 0, 82, 31, 83, 31);
	_dialogue.setOption(0, 11, false, 0, 82, 34, 83, 34);
	if (!flags[kAsked601_82_30])
		_dialogue.showOption(0, 9);
	else if (!flags[kAsked601_82_31])
		_dialogue.showOption(0, 10);
	else
		_dialogue.showOption(0, 9 + _random.getRandomNumber(flags[kAsked601_82_5] ? 2 : 1));
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 82, dry ? 40 + _random.getRandomBit() : 40);
	for (uint i = 0; i < 4; ++i)
		_dialogue.setOption(1, i, true, 1, 84, 50 + i, 85, 50 + i);
	_dialogue.setOption(1, 19, true, 0, 84, 55);
}

void NextBigThingEngine::talkToCagedFly() {
	setUpCagedFlyDialogue();
	_sceneValues[kFlyCalled] = 1;
	say(80, 0);
	waitForActors();
	say(81, 0);
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(82, _state.flags[kFlyIsDry601] ? 40 + _random.getRandomBit() : 40);
			break;
		}
		cagedFlyReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	_state.flags[kTalkedToProfessorFly601] = 1;
}

void NextBigThingEngine::cagedFlyReply(uint menu, uint option) {
	static const Flag insults[] = {kAsked601_84_50, kAsked601_84_51, kAsked601_84_52, kAsked601_84_53};
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 0:
		flags[kAsked601_82_0] = 1;
		_dialogue.showOption(0, 1);
		break;
	case 1:
		say(82, 2);
		say(83, 2);
		say(82, 3);
		flags[kAsked601_82_1] = 1;
		_dialogue.showOption(0, 2);
		_dialogue.showOption(0, 5);
		break;
	case 2:
		flags[kAsked601_82_4] = 1;
		_dialogue.showOption(0, 3);
		break;
	case 3:
		// Dan wants a hand free, and gets a foot.
		say(82, 6);
		say(83, 6);
		say(82, 7);
		_actors[kCagedFly].set(kFlySpits);
		waitForActors();
		playEffect(32, 0.45f);
		wait(800);
		say(82, 10);
		playEffect(31, 0.35f);
		_actors[kTiedDan].set(kDanFreesFoot);
		say(83, 11);
		flags[kAsked601_82_5] = 1;
		break;
	case 4:
		if (!flags[kLoweredCage601]) {
			flags[kAsked601_82_12] = MIN(2, flags[kAsked601_82_12] + 1);
		} else if (!flags[kFlyIsDry601]) {
			say(82, 15);
			say(83, 15);
			flags[kFlyIsDry601] = 1;
		}
		break;
	case 5:
		flags[kAsked601_82_20] = 1;
		break;
	case 7:
		if (!flags[kAsked601_82_22] || _random.getRandomNumber(99) < 25) {
			say(82, 24);
			say(83, 24);
			flags[kAsked601_82_22] = 1;
		}
		_dialogue.showOption(0, 8);
		break;
	case 9:
		flags[kAsked601_82_30] = 1;
		break;
	case 10:
		if (!flags[kAsked601_82_31] || _random.getRandomNumber(99) < 25) {
			say(82, 32);
			say(83, 32);
			flags[kAsked601_82_31] = 1;
		}
		say(82, 33);
		break;
	case 11:
		say(82, 35);
		say(83, 35);
		break;
	case 100:
	case 101:
	case 102:
	case 103: {
		flags[insults[option]] = 1;
		bool all = true;
		for (Flag insult : insults)
			all &= flags[insult] != 0;
		if (!all)
			break;
		// No insult works. Dan gives up, and another time he can start again.
		say(84, 54);
		for (Flag insult : insults)
			flags[insult] = 0;
		_dialogue.setOption(1, option, true, 0, 84, 50 + option);
		break;
	}
	default:
		break;
	}
}

void NextBigThingEngine::lookForZelssius() {
	const byte *flags = _state.flags;
	byte &seen = _state.flags[kSeenZelssiusPlace601];
	if (!flags[kTalkedToZelssius601]) {
		say(1, 0);
	} else if (flags[kAsked601_82_5]) {
		say(1, seen < 4 ? 3 : 1 + _random.getRandomNumber(2));
		seen = 4;
	} else {
		seen = MAX<byte>(seen, 1);
		say(1, seen < 3 ? seen++ : 1 + _random.getRandomBit());
	}
}

void NextBigThingEngine::setUpZelssiusDialogue() {
	const byte *flags = _state.flags;
	_dialogue.clear();
	for (uint i = 0; i < ARRAYSIZE(zelssiusQuestions); ++i)
		_dialogue.setOption(0, i, false, Dialogue::kEnd, 92, zelssiusQuestions[i].variant, 93, zelssiusQuestions[i].variant);
	// The next question, the one about the leg, and any others until there are two of them.
	uint next = 0, more = 2;
	while (next < kLegQuestion && flags[zelssiusQuestions[next].asked])
		++next;
	if (next < kLegQuestion) {
		_dialogue.showOption(0, next);
		--more;
	}
	const bool leg = flags[kUsedLeg601];
	if (leg && !flags[kAsked601_92_5]) {
		_dialogue.showOption(0, kLegQuestion);
		--more;
	}
	_dialogue.showOptions(0, more, leg ? kLegQuestion + 1 : kLegQuestion, _random);
	if (flags[kLoweredCage601])
		_dialogue.setOption(0, kBetrayFly, true, Dialogue::kEnd, 92, 21, 93, 21);
	else
		_dialogue.setOption(0, kSendAway, true, Dialogue::kEnd, 92, 20, 93, 20);
}

void NextBigThingEngine::talkToZelssius() {
	byte *flags = _state.flags;
	setUpZelssiusDialogue();
	if (_actors[kTiedDan].state() == kDanHasFootFree) {
		_actors[kTiedDan].set(kDanHidesFoot);
		waitForActors();
	}
	const bool first = !flags[kTalkedToZelssius601];
	say(90, first ? 0 : 2);
	_sceneValues[kZelssiusCalled] = 1;
	waitForActors();
	if (first) {
		say(91, 0);
		say(90, 1);
		flags[kTalkedToZelssius601] = 1;
		updateLaboratory();
	}
	say(91, 1);
	// He only answers once.
	const int option = choose();
	if (option < 0) {
		say(92, 20);
		say(93, 20);
	} else if (option <= kLegQuestion) {
		flags[zelssiusQuestions[option].asked] = 1;
		say(95, 10 + nextLine(kZelssiusAnswers601, 3));
	} else if (option == kBetrayFly) {
		escapeFromLaboratory();
	}
}

void NextBigThingEngine::escapeFromLaboratory() {
	say(92, 22);
	say(93, 22);
	say(92, 23);
	say(93, 23);
	playMovie("VF03");
	_sceneValues[kZelssiusCalled] = 0;
	_actors[kZelssius].set(kZelssiusPullsLever);
	waitForActors();
	// Now Fly is angry.
	_sceneValues[kFlyCalled] = 1;
	say(92, 30);
	_sceneValues[kDanCalled] = 0;
	_actors[kTiedDan].set(kDanFreesFoot);
	waitForActors();
	say(93, 30);
	_sceneValues[kDanCalled] = 1;
	waitForActors();
	say(92, 31);
	say(93, 31);
	_sceneValues[kFlyCalled] = 0;
	_actors[kTiedDan].set(kDanPullsLever);
	waitForActors();
	_sceneValues[kFlyCalled] = 1;
	say(92, 33);
	waitForActors();
	_actors[kCagedFly].set(kBelow + kFlySpits);
	waitForActors();
	_actors[kTiedDan].set(kDanFreesHand);
	waitForActors();
	_state.flags[kChapter6Phase600] = 1;
	showGoal(31, TextStore::textId(_room.id, 93, 40));
	_musics[kLaboratoryMusic].fadeOut(2500);
	playMovie("VF05");
	startChapter5(false);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
