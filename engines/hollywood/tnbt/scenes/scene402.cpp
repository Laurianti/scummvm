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
	kRailingChunk = 4, kDomeChunk, kRingChunk, kTurnRingChunk, kLookThroughGlassChunk, kLeanOnRailingChunk, kLookDownChunk,
	kLookUpChunk, kOpenDomeChunk
};
enum { kExitSpot = 1, kCurtainRingSpot, kFootbridgeSpot, kGroundSpot };
// How far the dome is while it opens, up to the last frame.
enum { kDomeFrame };
enum { kOpenFrame = 70 };
static const uint kPanTime = 800;

void NextBigThingEngine::enterBalcony() {
	_map.change(RoomMap::kZone, 2, 0);
	// Through the glass Liz does not look so far.
	if (!_state.flags[kUsedSkiPoleWithCurtainRing402])
		_map.change(RoomMap::kHotspot, kGroundSpot, 0);
}

void NextBigThingEngine::drawBalcony() {
	drawActor(false);
	drawAnimation(kRailingChunk, 0);
	// The ring turns with the pole.
	drawAnimation(kRingChunk, _animation == kTurnRingChunk && _frame > 18 ? _frame - 18 : 0);
	if (_sceneValues[kDomeFrame])
		drawAnimation(kOpenDomeChunk, _sceneValues[kDomeFrame]);
	else
		drawAnimation(kDomeChunk, _state.flags[kUsedSkiPoleWithCurtainRing402]);
}

void NextBigThingEngine::balconyAction(byte spot, Verb verb, byte item) {
	const bool opened = _state.flags[kUsedSkiPoleWithCurtainRing402];
	switch (spot) {
	case kCurtainRingSpot:
		if (item == kSkiPole)
			useSkiPoleWithCurtainRing();
		else
			curtainRingAction(verb, item);
		break;
	case kFootbridgeSpot:
		if (item)
			say(9, opened);
		else if (verb == kLook)
			lookAtFootbridge();
		else
			say(8, opened);
		break;
	case kGroundSpot:
		if (item == kParachute) {
			say(12, 1);
		} else if (item) {
			say(13, _random.getRandomBit());
		} else if (verb == kLook) {
			startGesture(kLookDownChunk, 8);
			say(10, nextLine(kSeenGround402, 2));
			endGesture();
		} else {
			say(11, _random.getRandomBit());
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::curtainRingAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const bool opened = flags[kUsedSkiPoleWithCurtainRing402];
	if (item && opened) {
		refuse();
		return;
	}
	walkToSpot(kCurtainRingSpot);
	startGesture(kLookUpChunk, 4);
	if (item) {
		say(item == kPenKnife ? 5 : 6, 0);
	} else if (verb == kUse) {
		say(3, opened ? 2 : nextLine(kUsedCurtainRing402, 2));
	} else if (opened) {
		say(2, 2 + nextLine(kSeenCurtainRing402, 2));
	} else {
		say(2, 0);
		wait(160);
		say(2, 1);
		flags[kExplainedCurtainRing402] = 1;
	}
	endGesture();
}

void NextBigThingEngine::useSkiPoleWithCurtainRing() {
	byte *flags = _state.flags;
	if (flags[kUsedSkiPoleWithCurtainRing402]) {
		say(4, 20);
		return;
	}
	// The pole needs a hook, and Liz does not leave before she has what she came for.
	const bool hook = flags[kUsedSkiPoleWithMold400], speech = flags[kTookSpeech401], ready = hook && speech;
	byte &explained = flags[kExplainedCurtainRing402];
	if (!explained || !ready) {
		walkToSpot(kCurtainRingSpot);
		startGesture(kLookUpChunk, 4);
		if (!explained) {
			explained = 1;
			say(2, 0);
			if (!ready)
				wait(160);
		}
		if (!ready)
			say(4, hook ? 2 : 0);
		if (!speech) {
			wait(160);
			say(4, 1);
		}
		endGesture();
	}
	if (ready)
		openDome();
}

void NextBigThingEngine::openDome() {
	const RoomInfo::Hotspot &footbridge = _room.hotspots[kFootbridgeSpot];
	_held = 0;
	say(4, 2);
	walkTo(904, 821, 7);
	say(4, 3);
	turnCurtainRing();
	_state.flags[kUsedSkiPoleWithCurtainRing402] = 1;
	_sceneValues[kDomeFrame] = 0;
	_map.change(RoomMap::kHotspot, kGroundSpot, kGroundSpot);
	say(4, 4);
	// She looks in her bag for something that is not there.
	toggleInventory();
	wait(500);
	say(4, 5);
	wait(500);
	toggleInventory();
	placePlayer(footbridge.walkPoint, footbridge.facing);
	say(4, 6);
	startGesture(kLeanOnRailingChunk, 5);
	panCamera(Common::Point(0, _room.scrolling.bottom), kPanTime);
	say(4, 7);
	showGoal(13, TextStore::textId(_room.id, 4, 10));
	panCamera(Common::Point(), kPanTime);
	endGesture();
	say(4, 11);
	wait(160);
	say(4, 12);
	wait(160);
	say(4, 13);
	startGesture(kLookDownChunk, 8);
	say(4, 14);
	wait(160);
	say(4, 15);
	endGesture();
	say(4, 16);
}

void NextBigThingEngine::turnCurtainRing() {
	// The dome is a very large animation: Liz starts when it is ready.
	loadGraphic(kOpenDomeChunk);
	animate(kTurnRingChunk, 1, 4);
	playStep(0.48f);
	animate(kTurnRingChunk, 5, 18);
	playEffect(37, 0.48f);
	animate(kTurnRingChunk, 19, 19);
	playEffect(_ownEffects[9], 38, 0.48f, 1, GameAudio::kLoop);
	// The ring turns ten times.
	for (uint frame = 1; running() && frame <= kOpenFrame; ++frame) {
		_sceneValues[kDomeFrame] = frame;
		hold(kTurnRingChunk, frame < kOpenFrame ? 20 + frame % 7 : 19);
		wait(kFrameTime);
	}
	_ownEffects[9].fadeOut(200);
	animate(kTurnRingChunk, 18, 1);
	playStep(0.48f);
	animate(kTurnRingChunk, 0, 0);
}

void NextBigThingEngine::lookAtFootbridge() {
	byte &seen = _state.flags[kSeenFootbridge402];
	if (_state.flags[kUsedSkiPoleWithCurtainRing402])
		startGesture(kLeanOnRailingChunk, 5);
	else
		startGesture(kLookThroughGlassChunk, 7);
	panCamera(Common::Point(0, _room.scrolling.bottom), kPanTime);
	say(7, seen && _random.getRandomBit());
	seen = 1;
	panCamera(Common::Point(), kPanTime);
	endGesture();
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
