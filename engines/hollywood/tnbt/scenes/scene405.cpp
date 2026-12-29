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
	kLoweredBoxChunk = 4, kHangingBoxChunk, kNoDartsChunk, kNoPenKnifeChunk, kNoSkiPoleChunk, kNoPistolChunk,
	kTakePistolChunk = 13, kTakeDartsChunk, kTakeSkiPoleChunk, kCrankChunk, kTurnCrankChunk, kGrowlChunk, kTakeStrapChunk,
	kLookAtBoxChunk, kShootChunk
};
enum {
	kExitSpot = 1, kPistolsSpot, kRiflesSpot, kTargetSpot, kHangingBoxSpot, kPulleySpot, kLoweredBoxSpot, kShelfSpot,
	kBearSpot, kFishHeadSpot, kDragonHeadSpot
};
// While the box hangs it is at frame 0.
enum { kBoxFrame };
enum { kOnFloorFrame = 45, kWithoutStrapFrame };
enum { kParakeet };

void NextBigThingEngine::enterTrophyRoom() {
	// The parakeet is quiet, or shakes its box a little or a lot.
	static const AnimationState parakeetStates[] = {{0, 0, 0}, {5, 13, 0}, {20, 34, 0}};
	_actors[kParakeet].setStates(parakeetStates);
	_state.flags[kVisitedRoom405] = 1;
	_map.change(RoomMap::kZone, 1, 0);
	if (_state.flags[kSeenPhotograph406])
		_room.hotspots[kExitSpot].nameVariant = 1;
	_room.hotspots[kLoweredBoxSpot].name = kHangingBoxSpot;
	_room.hotspots[kLoweredBoxSpot].nameVariant = 1;
	updateTrophyRoom();
}

void NextBigThingEngine::updateTrophyRoom() {
	const byte *flags = _state.flags;
	const bool lowered = flags[kUsedPulley405];
	_sceneValues[kBoxFrame] = flags[kTookStrap405] ? kWithoutStrapFrame : lowered ? kOnFloorFrame : 0;
	_map.change(RoomMap::kHotspot, kHangingBoxSpot, lowered ? 0 : kHangingBoxSpot);
	_map.change(RoomMap::kHotspot, kPulleySpot, flags[kSeenBox405] && !lowered ? kPulleySpot : 0);
	_map.change(RoomMap::kHotspot, kLoweredBoxSpot, lowered ? kLoweredBoxSpot : 0);
	_room.hotspots[kHangingBoxSpot].nameVariant = flags[kSeenBox405] > 0;
	_room.hotspots[kTargetSpot].nameVariant = flags[kSeenTarget405] > 0;
	_room.hotspots[kTargetSpot].arrow = flags[kTookDarts405] > 0;
	_room.hotspots[kFishHeadSpot].nameVariant = flags[kSeenFishHead405] > 0;
	_room.hotspots[kDragonHeadSpot].nameVariant = flags[kSeenDragonHead405] > 0;
}

void NextBigThingEngine::drawTrophyRoom() {
	const byte *flags = _state.flags;
	if (flags[kTookDarts405])
		drawAnimation(kNoDartsChunk, 0);
	// Through the door one sees where the knife was, in the lounge.
	if (flags[kTookPenKnife406])
		drawAnimation(kNoPenKnifeChunk, 0);
	if (flags[kTookSkiPole405])
		drawAnimation(kNoSkiPoleChunk, 0);
	if (flags[kTookPistol405])
		drawAnimation(kNoPistolChunk, 0);
	drawActor(true);
	drawAnimation(kCrankChunk, _animation == kTurnCrankChunk ? _frame : 0);
	if (_sceneValues[kBoxFrame])
		drawAnimation(kLoweredBoxChunk, _sceneValues[kBoxFrame]);
	else
		drawAnimation(kHangingBoxChunk, _actors[kParakeet].frame());
	drawActor(false);
}

bool NextBigThingEngine::isBehindBox(byte zone) const {
	// To take the strap she puts her hands on the box.
	return zone == 4 && _animation != kTakeStrapChunk;
}

void NextBigThingEngine::advanceTrophyRoom() {
	Actor &parakeet = _actors[kParakeet];
	const uint roll = _random.getRandomNumber(39);
	if (!parakeet.state() && roll < 2 && !_state.flags[kUsedPistolWithBox405])
		parakeet.set(1 + roll);
	else
		parakeet.advance();
}

void NextBigThingEngine::trophyRoomAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kPistolsSpot:
		pistolsAction(verb, item);
		break;
	case kRiflesSpot:
		if (item)
			say(4, 0);
		else if (verb == kLook)
			say(5, nextLine(kSeenRifles405, 2));
		else
			say(6, nextLine(kUsedRifles405, 2));
		break;
	case kTargetSpot:
		targetAction(verb, item);
		break;
	case kHangingBoxSpot:
		hangingBoxAction(verb, item);
		break;
	case kPulleySpot:
		if (verb == kLook)
			lookAtPulley();
		else if (flags[kUsedPistolWithBox405])
			lowerBox();
		else
			say(19, 0);
		break;
	case kLoweredBoxSpot:
		loweredBoxAction(verb, item);
		break;
	case kShelfSpot: {
		byte &taken = flags[kTookSkiPole405];
		if (verb == kLook) {
			say(23, nextLine(kSeenShelf405, 2));
		} else if (!taken) {
			walkToSpot(kShelfSpot);
			animate(kTakeSkiPoleChunk, 1, 7);
			taken = 1;
			take(kSkiPole, 24, 0);
		} else if (taken < 4) {
			say(24, taken++);
		} else {
			const uint roll = _random.getRandomNumber(99);
			say(24, roll < 20 ? 1 : roll < 50 ? 2 : 3);
		}
		break;
	}
	case kBearSpot:
		bearAction(verb, item);
		break;
	case kFishHeadSpot:
	case kDragonHeadSpot:
		if (verb == kUse) {
			say(31, 0);
			break;
		}
		if (spot == kFishHeadSpot)
			lookAtFishHead();
		else
			say(32, nextLine(kSeenDragonHead405, 3));
		// From now on each head has its name.
		updateTrophyRoom();
		break;
	default:
		break;
	}
}

void NextBigThingEngine::pistolsAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	if (item) {
		say(4, 0);
	} else if (verb == kUse) {
		if (!flags[kTookPistol405]) {
			walkToSpot(kPistolsSpot);
			animate(kTakePistolChunk, 1, 5);
			playStep(0.27f);
			animate(kTakePistolChunk, 6, 7);
			flags[kTookPistol405] = 1;
			take(kPistol, 3, 0);
		} else {
			say(3, 1 + nextLine(kUsedPistols405, 2));
		}
	} else if (!flags[kTookPistol405]) {
		say(2, 0);
	} else {
		byte &seen = flags[kSeenPistols405];
		const uint line = seen < 3 ? seen++ : _random.getRandomNumber(99) < 20 ? 1 : _random.getRandomBit() * 2;
		if (line == 1) {
			// Liz interviews herself.
			leanPlayer(true);
			say(2, 2);
			leanPlayer(false);
			say(2, 3);
			leanPlayer(true);
			say(2, 4);
			restPlayer();
			say(2, 5);
		} else {
			say(2, line ? 6 : 1);
		}
	}
}

void NextBigThingEngine::targetAction(Verb verb, byte item) {
	byte &taken = _state.flags[kTookDarts405];
	if (item && item != kDarts) {
		say(11, 0);
	} else if (!item && verb == kLook) {
		say(8, nextLine(kSeenTarget405, 3));
		updateTrophyRoom();
	} else if (taken) {
		say(9, taken < 3 ? ++taken : 2 + _random.getRandomBit());
	} else {
		walkToSpot(kTargetSpot);
		say(9, 0);
		animate(kTakeDartsChunk, 1, 5);
		playStep(0.56f, 6);
		animate(kTakeDartsChunk, 6, 7);
		taken = 1;
		addItem(kDarts);
		showItem(kDarts, 9, 1, -1, -1, _room.id);
		updateTrophyRoom();
	}
}

void NextBigThingEngine::hangingBoxAction(Verb verb, byte item) {
	const byte *flags = _state.flags;
	const bool seen = flags[kSeenBox405], asleep = flags[kUsedPistolWithBox405];
	switch (item) {
	case kNoItem:
		if (verb == kLook || !seen)
			lookAtHangingBox();
		if (verb == kUse)
			say(13, !seen ? 0 : asleep ? 2 : 1);
		break;
	case kPistol:
		if (asleep) {
			say(14, 11);
			break;
		}
		if (!seen)
			lookAtHangingBox();
		if (!flags[kLoadedPistol400]) {
			say(14, 1);
			wait(160);
			say(14, 0);
			break;
		}
		if (!seen) {
			say(14, 2);
			wait(160);
		}
		shootParakeet();
		break;
	case kDarts:
		if (!seen) {
			refuse();
		} else if (asleep) {
			say(14, 11);
		} else {
			say(15, 0);
			wait(160);
			say(15, 1);
		}
		break;
	case kSyringe:
		if (!seen)
			refuse();
		else if (flags[kFilledSyringe400] != 1)
			say(16, 0);
		else if (asleep)
			say(14, 11);
		else
			say(16, 1);
		break;
	case kPenKnife:
		say(17, 0);
		if (!asleep) {
			wait(160);
			say(17, 2);
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::lookAtHangingBox() {
	byte &seen = _state.flags[kSeenBox405];
	if (!seen) {
		say(12, 0);
		seen = 1;
		updateTrophyRoom();
		showGoal(17, TextStore::textId(_room.id, 12, 2));
	} else if (_state.flags[kUsedPistolWithBox405]) {
		say(12, 5);
	} else {
		say(12, seen < 3 ? 2 + seen++ : 3 + _random.getRandomBit());
	}
}

void NextBigThingEngine::shootParakeet() {
	say(14, 3);
	walkToSpot(kHangingBoxSpot);
	_held = 0;
	_musics[kTrophyRoomMusic].fadeTo(0, 2000);
	playMusic(kBoxMusic, 17, 0.7f);
	animate(kShootChunk, 1, 25);
	playStep(0.3f);
	animate(kShootChunk, 26, 32);
	playStep(0.33f);
	animate(kShootChunk, 33, 39);
	playStep(0.41f);
	animate(kShootChunk, 40, 41);
	_noises[0].fadeOut(1000);
	playMovie("VD05");
	_musics[kTrophyRoomMusic].fadeTo(kMusicVolume, 4000);
	_state.flags[kUsedPistolWithBox405] = 1;
	_state.flags[kLoadedPistol400] = 0;
	_actors[kParakeet].set(0);
	showGoal(17, TextStore::textId(_room.id, 14, 10));
}

void NextBigThingEngine::lookAtPulley() {
	byte &seen = _state.flags[kSeenPulley405];
	if (!seen) {
		say(18, 0);
		wait(160);
		say(18, 1);
		seen = 1;
	} else if (seen == 1 || _random.getRandomNumber(99) < 25) {
		say(18, 2);
		seen = 2;
	} else {
		say(18, 0);
	}
}

void NextBigThingEngine::lowerBox() {
	walkToSpot(kPulleySpot);
	animate(kTurnCrankChunk, 1, 5);
	playStep(0.29f);
	animate(kTurnCrankChunk, 6, 8);
	playEffect(_ownEffects[9], 38, 0.3f, 1, GameAudio::kLoop);
	// The box gets to the floor after five turns of the crank.
	for (uint frame = 1; running() && frame <= kOnFloorFrame; ++frame) {
		_sceneValues[kBoxFrame] = frame;
		hold(kTurnCrankChunk, 9 + (frame - 1) % 9);
		if (frame == 41)
			playEffect(39, 0.22f);
		else if (frame == kOnFloorFrame)
			playEffect(40, 0.22f);
		wait(kFrameTime);
	}
	_ownEffects[9].fadeOut(200);
	animate(kTurnCrankChunk, 7, 0);
	_state.flags[kUsedPulley405] = 1;
	updateTrophyRoom();
}

void NextBigThingEngine::loweredBoxAction(Verb verb, byte item) {
	byte &taken = _state.flags[kTookStrap405];
	if (item) {
		say(22, _random.getRandomBit());
	} else if (verb == kLook) {
		byte &seen = _state.flags[kSeenLoweredBox405];
		startGesture(kLookAtBoxChunk, 8);
		say(20, seen < 3 ? seen++ : _random.getRandomNumber(99) < 20 ? 2 : _random.getRandomBit());
		endGesture();
	} else if (taken) {
		say(21, taken == 1 || _random.getRandomBit() ? 3 : 0);
		taken = 2;
	} else {
		say(21, 0);
		wait(160);
		say(21, 1);
		walkToSpot(kLoweredBoxSpot);
		animate(kTakeStrapChunk, 1, 3);
		playStep(0.23f, 6);
		animate(kTakeStrapChunk, 4, 8);
		playStep(0.23f, 6);
		animate(kTakeStrapChunk, 9, 9);
		playEffect(41, 0.23f);
		animate(kTakeStrapChunk, 10, 16);
		taken = 1;
		updateTrophyRoom();
		take(kStrap, 21, 2);
	}
}

void NextBigThingEngine::bearAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(25, nextLine(kSeenBear405, 3));
		} else {
			animate(kGrowlChunk, 1, 8);
			playMovie("VD09");
			animate(kGrowlChunk, 34, 35);
			say(26, nextLine(kUsedBear405, 4));
		}
		break;
	case kSkiPole:
		say(28, 0);
		break;
	case kGlove:
		say(29, 0);
		break;
	default:
		say(27, 0);
		break;
	}
}

void NextBigThingEngine::lookAtFishHead() {
	byte &seen = _state.flags[kSeenFishHead405];
	const uint line = seen < 3 ? seen++ : 1 + _random.getRandomBit();
	say(30, line == 2 ? 3 : line);
	// The second time Liz adds something, and later only now and then.
	if (line == 1 && (seen == 2 || _random.getRandomNumber(99) < 15)) {
		wait(160);
		say(30, 2);
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
