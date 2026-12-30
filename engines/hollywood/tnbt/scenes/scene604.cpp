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
	kMachineChunk = 5, kMachineShadowChunk, kPressButtonsChunk, kStudioDoorChunk, kGoThroughStudioDoorChunk,
	kForceMachineChunk, kFilmRoomDoorChunk, kKeyholeChunk, kAtFilmRoomChunk, kFitzAtDoorChunk, kGoToOfficeChunk,
	kOfficeDoorChunk, kFitzGoesToOfficeChunk, kPosterChunk = 19
};
enum {
	kMachineSpot = 1, kStudioSpot, kOfficeSpot, kFilmRoomSpot, kPosterSpot, kZombieSpot, kOtherZombieSpot, kNearPosterSpot,
	kLastPosterSpot = 11
};
enum { kPosterIsNear };
enum { kMachine, kOfficeDoor, kFilmRoomDoor };
// The vending machine is the door of an elevator.
enum { kMachineIsClosed, kMachineOpens, kMachineIsOpen, kMachineCloses };
enum { kOfficeIsClosed, kOfficeDoorSwings };
enum { kFilmRoomIsClosed, kFilmRoomOpens, kFilmRoomIsOpen, kFilmRoomCloses, kFilmRoomExplodes, kFilmRoomIsBroken };
enum { kFitzIsInside, kFitzComesToDoor, kFitzIsAtDoor, kFitzGoesBack, kFitzGoesToOffice };
// Frames of Dan in front of the film room, where he can talk.
enum { kDanPeeps = 50, kDanTalksToFitz = 76, kDanHasNote = 105, kDanLiftsBat = 148 };
enum { kFitzSpeaker = 5 };

static const uint kPanTime = 800;

void NextBigThingEngine::enterCorridor() {
	static const AnimationState machineStates[] = {{0, 0, 0}, {0, 24, 2}, {24, 24, 2}, {24, 1, 0}};
	static const AnimationState officeStates[] = {{0, 0, 0}, {1, 42, 0}};
	static const AnimationState filmRoomStates[] = {{0, 0, 0}, {1, 2, 2}, {2, 2, 2}, {1, 0, 0}, {3, 5, 5}, {5, 5, 5}};
	static const AnimationState fitzStates[] = {{0, 0, 0}, {1, 7, 2}, {8, 8, 2}, {7, 1, 0}, {0, 25, 0}};
	_actors[kMachine].setStates(machineStates);
	_actors[kOfficeDoor].setStates(officeStates);
	_actors[kFilmRoomDoor].setStates(filmRoomStates);
	_actors[kFitz].setStates(fitzStates);
	if (_state.flags[kTookSteamGun604])
		_actors[kFilmRoomDoor].set(kFilmRoomIsBroken);
	_map.change(RoomMap::kZone, 6, 0);
	_room.hotspots[kOtherZombieSpot].name = kZombieSpot;
	for (uint spot = kNearPosterSpot; spot <= kLastPosterSpot; ++spot)
		_room.hotspots[spot].name = kPosterSpot;
	updateCorridor();
}

void NextBigThingEngine::updateCorridor() {
	const byte *flags = _state.flags;
	const bool lastPart = flags[kChapter6Phase600] == 3;
	RoomInfo::Hotspot &machine = _room.hotspots[kMachineSpot], &studio = _room.hotspots[kStudioSpot];
	RoomInfo::Hotspot &office = _room.hotspots[kOfficeSpot], &filmRoom = _room.hotspots[kFilmRoomSpot];
	// In the last part Dan does not go back to the studio, and before it he does not go to the office.
	studio.leavesAtOnce = !lastPart;
	studio.approaches[kGo] = lastPart ? RoomInfo::kTurn : RoomInfo::kWalk;
	studio.nameVariant = flags[kVisitedRoom607];
	office.leavesAtOnce = lastPart && flags[kWentToOffice604];
	office.approaches[kGo] = lastPart ? RoomInfo::kWalk : RoomInfo::kTurn;

	if (flags[kUsedNoteWithHiddenElevator604]) {
		const bool goes = flags[lastPart ? kVisitedRoom605 : kConvincedFitz604];
		machine.verbs = 6;
		machine.verb = kGo;
		machine.leavesAtOnce = goes;
		machine.approaches[kGo] = goes ? RoomInfo::kWalk : RoomInfo::kTurn;
	}
	if (flags[kUsedNoteWithHiddenElevator604] || flags[kUsedRoboticBatWithHiddenElevator604])
		machine.itemApproaches.erase(kRoboticBat);
	// He pushes it from a side, and presses its buttons from the other one.
	const bool presses = flags[kPressesButtons604] || flags[kUsedNoteWithHiddenElevator604];
	machine.walkPoint = presses ? Common::Point(2124, 362) : Common::Point(2272, 359);
	machine.facing = presses ? 1 : 7;

	filmRoom.verbs = flags[kSeenDoor604] && !flags[kTookSteamGun604] ? 1 : 4;
	if (flags[kKnockedOnDoor604]) {
		filmRoom.approaches[kLook] = RoomInfo::kTurn;
		filmRoom.nameVariant = 1;
	}
	if (!lastPart || flags[kUsedTeaBagWithDoor604])
		filmRoom.itemApproaches.erase(kRoboticBat);
}

bool NextBigThingEngine::playCorridorEntrance(uint way, bool atOnce) {
	byte &visited = _state.flags[kVisitedRoom604];
	const RoomInfo::Hotspot &studio = _room.hotspots[kStudioSpot];
	if (way == 1) {
		atOnce = atOnce && visited;
		_actors[kMachine].set(atOnce ? kMachineCloses : kMachineIsOpen);
		comeIn(1, atOnce);
		_actors[kMachine].set(kMachineCloses);
		if (!visited) {
			turnPlayer(1);
			say(0, 0);
			visited = 1;
		}
	} else if (way == 2) {
		const bool alone = visited != 1 || _state.flags[kChapter6Phase600] != 3;
		if (!alone)
			_actors[kFitz].set(kFitzGoesToOffice);
		if (!alone || !atOnce) {
			animate(kGoThroughStudioDoorChunk, 19, 22);
			playEffect(62, 0.15f);
			animate(kGoThroughStudioDoorChunk, 23, 24);
			playStep(0.15f);
			animate(kGoThroughStudioDoorChunk, 25, 28);
		}
		if (!alone) {
			// Dan sees who goes into the office.
			hold(kGoThroughStudioDoorChunk, 28);
			waitForActor(kFitz, kFitzIsInside);
			waitForActor(kOfficeDoor, kOfficeIsClosed);
			_animation = -1;
		}
		placePlayer(studio.walkPoint, 3);
		if (!alone) {
			say(0, 10);
			walkToSpot(kFilmRoomSpot);
			peepIntoFilmRoom();
			say(0, 11);
			leaveKeyhole();
			tryFilmRoomDoor();
			say(0, 12);
			visited = 2;
		}
	} else {
		// The door swings behind him.
		_actors[kOfficeDoor].set(kOfficeDoorSwings);
		_actors[kOfficeDoor].setFrame(24);
		comeIn(3, false);
	}
	return true;
}

void NextBigThingEngine::drawCorridor() {
	const byte *flags = _state.flags;
	const Actor &machine = _actors[kMachine], &fitz = _actors[kFitz];
	const bool goesThroughDoor = _animation == kGoThroughStudioDoorChunk && _frame > 5 && _frame < 25;
	drawAnimation(kMachineShadowChunk, machine.frame());
	drawAnimation(kStudioDoorChunk, goesThroughDoor ? _frame - 5 : 0);
	drawAnimation(kFilmRoomDoorChunk, _actors[kFilmRoomDoor].frame());
	drawAnimation(kOfficeDoorChunk, _actors[kOfficeDoor].frame());
	drawAnimation(kMachineChunk, machine.frame());
	if (flags[kUsedTeaBagWithDoor604] && !flags[kTookSteamGun604])
		drawAnimation(kKeyholeChunk, 0);
	if (fitz.state() == kFitzGoesToOffice)
		drawAnimation(kFitzGoesToOfficeChunk, fitz.frame());
	else
		drawAnimation(kFitzAtDoorChunk, fitz.frame() + (fitz.state() == kFitzIsAtDoor ? face(_speaking && _speaker == kFitzSpeaker) : 0));
	drawActor(false);
	if (_sceneValues[kPosterIsNear])
		drawAnimation(kPosterChunk, 0, 255, _camera);
}

void NextBigThingEngine::advanceCorridor() {
	static const struct {
		byte actor, state, frame, sample;
		float side, volume;
	} noises[] = {
		{kMachine, kMachineOpens, 1, 58, 0.72f, 1}, {kMachine, kMachineCloses, 23, 58, 0.7f, 1},
		{kOfficeDoor, kOfficeDoorSwings, 25, 72, 0.3f, 1}, {kOfficeDoor, kOfficeDoorSwings, 34, 73, 0.3f, 0.5f},
		{kOfficeDoor, kOfficeDoorSwings, 39, 72, 0.3f, 1}, {kOfficeDoor, kOfficeDoorSwings, 42, 74, 0.3f, 1}
	};
	// He goes away: one hears him less and less.
	static const struct {
		byte frame, surface;
		float volume;
	} steps[] = {{1, 2, 1}, {7, 2, 0.8f}, {13, 0, 0.6f}, {20, 0, 0.4f}, {25, 0, 0.2f}};
	Actor &fitz = _actors[kFitz];
	fitz.advance();
	if (fitz.state() == kFitzComesToDoor && fitz.frame() == 4)
		playStep(0.29f);
	if (fitz.state() == kFitzGoesToOffice) {
		if (fitz.frame() == 6) {
			_actors[kOfficeDoor].set(kOfficeDoorSwings);
			playEffect(71, 0.3f);
		}
		for (const auto &step : steps) {
			if (step.frame == fitz.frame())
				playStep(0.3f, step.surface, false, step.volume);
		}
	}
	for (uint i = kMachine; i <= kFilmRoomDoor; ++i)
		_actors[i].advance();
	for (const auto &noise : noises) {
		if (_actors[noise.actor].state() == noise.state && _actors[noise.actor].frame() == noise.frame)
			playEffect(noise.sample, noise.side, noise.volume);
	}
}

void NextBigThingEngine::corridorAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	const bool lastPart = flags[kChapter6Phase600] == 3;
	switch (spot) {
	case kMachineSpot:
		machineAction(verb, item);
		break;
	case kStudioSpot:
		if (lastPart) {
			say(6, nextLine(kWentToStudio604, 3));
			break;
		}
		if (!_atOnce) {
			animate(kGoThroughStudioDoorChunk, 1, 4);
			playStep(0.15f);
			animate(kGoThroughStudioDoorChunk, 5, 5);
			playEffect(61, 0.15f);
			animate(kGoThroughStudioDoorChunk, 6, 11);
			playStep(0.15f);
			animate(kGoThroughStudioDoorChunk, 12, 17);
		}
		enter(kStudio, 1, _atOnce);
		break;
	case kOfficeSpot:
		if (!lastPart) {
			say(7, nextLine(kUsedOfficeDoor604, 3));
			break;
		}
		if (!flags[kWentToOffice604]) {
			say(7, 3);
			flags[kWentToOffice604] = 1;
			_atOnce = false;
		}
		if (!_atOnce) {
			animate(kGoToOfficeChunk, 1, 3);
			playStep(0.23f, 2);
			animate(kGoToOfficeChunk, 4, 5);
			_actors[kOfficeDoor].set(kOfficeDoorSwings);
			playEffect(71, 0.22f);
			animate(kGoToOfficeChunk, 6, 12);
			playStep(0.22f, 0);
			animate(kGoToOfficeChunk, 13, 18);
			playStep(0.22f, 0);
			animate(kGoToOfficeChunk, 19, 19);
		}
		enter(kProducersOffice, 0, _atOnce);
		break;
	case kFilmRoomSpot:
		filmRoomAction(verb, item);
		break;
	case kZombieSpot:
	case kOtherZombieSpot:
		if (item == kRoboticBat)
			say(17, 0);
		else if (item == kBracelet)
			say(18, 0);
		else if (verb == kLook)
			say(15, nextLine(kSeenZombie604, 3));
		else
			say(16, nextLine(kUsedZombie604, 2));
		break;
	default:
		if (item) {
			say(14, 0);
		} else if (verb == kLook) {
			// This one is seen from near.
			_sceneValues[kPosterIsNear] = spot == kNearPosterSpot;
			say(12, nextLine(kSeenPoster604, 7));
			_sceneValues[kPosterIsNear] = 0;
		} else {
			// Two of the lines are for every chapter.
			byte &used = flags[kUsedPoster604];
			const uint line = used < 5 ? used++ : _random.getRandomNumber(6);
			if (line < 5)
				say(13, line);
			else
				speak(TextStore::textId(0, line == 5 ? 52 : 56, 0));
		}
		break;
	}
}

void NextBigThingEngine::machineAction(Verb verb, byte item) {
	// The lines that tell how many times the elevator has won.
	static const byte scores[] = {1, 2, 4};
	byte *flags = _state.flags;
	byte &used = flags[kUsedHiddenElevator604], &presses = flags[kPressesButtons604];
	const bool usedBat = flags[kUsedRoboticBatWithHiddenElevator604];
	_held = 0;
	if (item == kRoboticBat) {
		say(4, 1);
		walkTo(2272, 359, 7);
		animate(kForceMachineChunk, 59, 67);
		playEffect(57, 0.7f);
		animate(kForceMachineChunk, 68, 105);
		say(4, 2);
		say(2, scores[used]);
		hearFromFar(false);
		flags[kUsedRoboticBatWithHiddenElevator604] = 1;
		updateCorridor();
		say(2, 5);
	} else if (item == kNote && !flags[kUsedNoteWithHiddenElevator604]) {
		walkTo(2124, 362, 1);
		dialCode();
	} else if (item == kNote || verb == kGo) {
		if (item)
			walkTo(2124, 362, 1);
		goDownToLaboratory();
	} else if (verb == kLook) {
		say(1, nextLine(kSeenHiddenElevator604, 2));
	} else {
		// The first time he pushes it, the second one he presses its buttons, and then he does one of the two.
		if (used == 1 || (used && presses))
			pressButtons(used == 1 ? 0 : _random.getRandomBit());
		else
			pushMachine();
		if (used == 2) {
			say(2, 5);
		} else {
			say(2, used ? 3 : 0);
			say(2, scores[used + usedBat]);
			++used;
		}
		presses = used == 1 || _random.getRandomBit();
		updateCorridor();
	}
}

void NextBigThingEngine::pushMachine() {
	animate(kForceMachineChunk, 1, 9);
	playStep(0.78f);
	animate(kForceMachineChunk, 10, 12);
	playEffect(55, 0.6f);
	animate(kForceMachineChunk, 13, 29);
	playStep(0.8f);
	animate(kForceMachineChunk, 30, 32);
	playEffect(56, 0.6f);
	animate(kForceMachineChunk, 33, 43);
	playStep(0.78f);
	animate(kForceMachineChunk, 44, 51);
	playStep(0.78f);
	animate(kForceMachineChunk, 52, 57);
}

void NextBigThingEngine::pressButtons(uint way) {
	// There are three ways, and four buttons in each of them.
	static const byte buttons[] = {7, 9, 14, 17, 21};
	const uint start = 23 * way;
	uint last = 1;
	for (uint button : buttons) {
		animate(kPressButtonsChunk, start + last + 1, start + button);
		if (button < 21)
			playEffect(51 + _random.getRandomNumber(3), 0.7f, 0.3f);
		last = button;
	}
}

void NextBigThingEngine::dialCode() {
	byte *flags = _state.flags;
	const byte used = flags[kUsedHiddenElevator604];
	say(5, 0);
	pressButtons(2);
	_actors[kMachine].set(kMachineOpens);
	waitForActor(kMachine, kMachineIsOpen);
	if (used || flags[kUsedRoboticBatWithHiddenElevator604]) {
		say(5, 2 + used);
		say(5, 6);
	} else {
		say(5, 1);
		say(5, 5);
	}
	flags[kUsedNoteWithHiddenElevator604] = 1;
	updateCorridor();
	if (flags[kChapter6Phase600] == 1 && !flags[kConvincedFitz604]) {
		_actors[kMachine].set(kMachineCloses);
		say(5, 7);
	} else {
		enterElevator();
	}
}

void NextBigThingEngine::goDownToLaboratory() {
	const byte *flags = _state.flags;
	const bool lastPart = flags[kChapter6Phase600] == 3;
	if (!flags[lastPart ? kVisitedRoom605 : kConvincedFitz604]) {
		say(3, lastPart);
	} else if (_atOnce) {
		enter(kLaboratory, 4, true);
	} else {
		pressButtons(2);
		_actors[kMachine].set(kMachineOpens);
		waitForActor(kMachine, kMachineIsOpen);
		enterElevator();
	}
}

void NextBigThingEngine::enterElevator() {
	walkTo(2170, 270, 1);
	_actors[kMachine].set(kMachineCloses);
	wait(400);
	enter(kLaboratory, 4);
}

void NextBigThingEngine::hearFromFar(bool fromRight) {
	// One sees the other end of the corridor, and hears Dan who beats something here.
	const Common::Point corner = _camera;
	panCamera(Common::Point(fromRight ? _room.scrolling.right : _room.scrolling.left, corner.y), kPanTime);
	playEffect(50, fromRight ? 0.05f : 0.95f);
	wait(fromRight ? 3200 : 3400);
	panCamera(corner, kPanTime);
}

void NextBigThingEngine::filmRoomAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const bool closed = flags[kChapter6Phase600] == 3, hasBag = flags[kUsedTeaBagWithDoor604];
	switch (item) {
	case kNoItem:
		if (!closed && verb == kUse) {
			knock();
			sayBehindDoor(10, 0);
			talkAtDoor();
		} else if (verb == kUse) {
			if (!hasBag)
				tryFilmRoomDoor();
			say(10, 1 + hasBag);
		} else if (verb == kGo && flags[kSeenDoor604]) {
			turnPlayer(facingSpot(kFilmRoomSpot));
			say(9, 0);
		} else if (!flags[kKnockedOnDoor604]) {
			peepIntoFilmRoom();
			say(8, 0);
			wait(160);
			say(8, 1 + (flags[kVisitedRoom607] > 0));
			wait(160);
			say(8, 3);
			leaveKeyhole();
			knock();
			sayBehindDoor(8, 4);
			sayBehindDoor(8, 5);
			talkAtDoor();
		} else if (!closed) {
			say(8, 20);
		} else if (!hasBag) {
			say(8, 21 + nextLine(kSeenLockedDoor604, 2));
		} else {
			say(8, 23 + flags[kTookSteamGun604]);
		}
		break;
	case kRoboticBat:
		if (flags[kUsedRoboticBatWithDoor604]) {
			say(11, 3);
			break;
		}
		_held = 0;
		say(11, 0);
		animate(kAtFilmRoomChunk, 109, 117);
		playEffect(67, 0.4f);
		animate(kAtFilmRoomChunk, 118, 123);
		playEffect(68, 0.4f);
		animate(kAtFilmRoomChunk, 124, 147);
		hold(kAtFilmRoomChunk, kDanLiftsBat, -1, true);
		say(11, 1);
		hearFromFar(true);
		_animation = -1;
		say(11, 2);
		flags[kUsedRoboticBatWithDoor604] = 1;
		break;
	case kTeaBag:
		_held = 0;
		if (!flags[kFilledTeaBag603]) {
			say(19, 0);
			return;
		}
		say(19, 1);
		walkToSpot(kFilmRoomSpot);
		removeItem(kTeaBag);
		animate(kAtFilmRoomChunk, 170, 177);
		playStep(0.4f);
		animate(kAtFilmRoomChunk, 178, 190);
		flags[kUsedTeaBagWithDoor604] = 1;
		animate(kAtFilmRoomChunk, 191, 199);
		playStep(0.4f);
		animate(kAtFilmRoomChunk, 200, 203);
		updateCorridor();
		say(19, 2);
		return;
	case kPipe:
		if (!hasBag)
			say(20, 0);
		else if (flags[kTookSteamGun604])
			speak(TextStore::textId(0, 52, 1));
		else
			blowUpDoor();
		return;
	default:
		return;
	}
	flags[kSeenDoor604] = 1;
	updateCorridor();
}

void NextBigThingEngine::peepIntoFilmRoom() {
	animate(kAtFilmRoomChunk, 44, 47);
	playStep(0.4f);
	animate(kAtFilmRoomChunk, 48, 49);
	hold(kAtFilmRoomChunk, kDanPeeps, -1, true);
}

void NextBigThingEngine::leaveKeyhole() {
	animate(kAtFilmRoomChunk, 49, 44);
	playStep(0.4f);
}

void NextBigThingEngine::knock() {
	animate(kAtFilmRoomChunk, 28, 31);
	playEffect(65, 0.4f);
	animate(kAtFilmRoomChunk, 32, 41);
}

void NextBigThingEngine::tryFilmRoomDoor() {
	animate(kAtFilmRoomChunk, 1, 6);
	playEffect(66, 0.4f);
	playStep(0.4f);
	animate(kAtFilmRoomChunk, 7, 25);
	playStep(0.4f);
}

void NextBigThingEngine::blowUpDoor() {
	byte *flags = _state.flags;
	Effect &fuse = _ownEffects[9];
	say(20, 1);
	walkToSpot(kFilmRoomSpot);
	animate(kAtFilmRoomChunk, 206, 213);
	playStep(0.4f);
	animate(kAtFilmRoomChunk, 214, 232);
	playEffect(fuse, 70, 0.4f, 1, GameAudio::kLoop);
	animate(kAtFilmRoomChunk, 233, 237);
	playStep(0.4f);
	animate(kAtFilmRoomChunk, 238, 242);
	hold(kAtFilmRoomChunk, 243);
	fuse.stop();
	playEffect(69, 0.4f);
	_actors[kFilmRoomDoor].set(kFilmRoomExplodes);
	waitForActor(kFilmRoomDoor, kFilmRoomIsBroken);
	flags[kTookSteamGun604] = 1;
	updateCorridor();
	animate(kAtFilmRoomChunk, 245, 249);
	playStep(0.4f);
	animate(kAtFilmRoomChunk, 250, 251);
	playStep(0.4f);
	animate(kAtFilmRoomChunk, 252, 254);
	say(20, 2);
	say(20, 3);
	take(kSteamGun, 20, 4);
	placePlayer(_room.hotspots[kFilmRoomSpot].walkPoint, 5);
}

void NextBigThingEngine::sayBehindDoor(uint row, uint variant) {
	_muffled = true;
	say(row, variant);
	_muffled = false;
}

void NextBigThingEngine::talkAtDoor() {
	byte *flags = _state.flags;
	byte &convinced = flags[kConvincedFitz604];
	_actors[kFilmRoomDoor].set(kFilmRoomOpens);
	waitForActor(kFilmRoomDoor, kFilmRoomIsOpen);
	_actors[kFitz].set(kFitzComesToDoor);
	animate(kAtFilmRoomChunk, 70, 70);
	playStep(0.4f);
	animate(kAtFilmRoomChunk, 71, 71);
	playEffect(61, 0.4f);
	animate(kAtFilmRoomChunk, 72, 74);
	playStep(0.4f);
	animate(kAtFilmRoomChunk, 75, 75);
	hold(kAtFilmRoomChunk, kDanTalksToFitz, -1, true);
	waitForActor(kFitz, kFitzIsAtDoor);
	if (flags[kMetFitz604]) {
		say(91, 5);
	} else {
		for (uint i = 0; i < 4; ++i) {
			say(91, i);
			say(90, i);
		}
		say(91, 4);
		flags[kMetFitz604] = 1;
	}

	setUpDoorDialogue();
	_inConversation = true;
	while (running()) {
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0) {
			say(92, 24);
			say(93, 24);
			break;
		}
		doorReply(menu, option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;

	if (convinced == 1) {
		_actors[kFitz].set(kFitzIsInside);
		convinced = 2;
	} else {
		_actors[kFitz].set(kFitzGoesBack);
		animate(kAtFilmRoomChunk, 75, 72);
		playStep(0.26f);
		animate(kAtFilmRoomChunk, 71, 70);
		playEffect(62, 0.4f);
	}
	_animation = -1;
	_actors[kFilmRoomDoor].set(kFilmRoomCloses);
	waitForActor(kFilmRoomDoor, kFilmRoomIsClosed);
	waitForActor(kFitz, kFitzIsInside);
	sayBehindDoor(8, 10);
	sayBehindDoor(8, 11);
	flags[kKnockedOnDoor604] = 1;
}

void NextBigThingEngine::setUpDoorDialogue() {
	const byte *flags = _state.flags, asked = flags[kAsked604_92_5];
	const bool convinced = flags[kConvincedFitz604], knowsCode = flags[kUsedNoteWithHiddenElevator604];
	const bool again = flags[kAsked604_92_0] && flags[kTookBigThing607], asksName = asked == 1 || (asked && _random.getRandomBit());
	const bool polite = _random.getRandomBit();
	_dialogue.clear();
	_dialogue.setOption(0, 0, !convinced && !again, 1, 92, 0);
	_dialogue.setOption(0, 1, !convinced && again, 1, 92, 1);
	_dialogue.setOption(0, 2, convinced && !knowsCode && !flags[kAsked604_92_2], 0, 92, 2, 93, 2);
	_dialogue.setOption(0, 3, convinced && !knowsCode && flags[kAsked604_92_2], 0, 92, 4, 93, 4);
	_dialogue.setOption(0, 4, convinced && knowsCode && !asksName, 0, 92, 5, 93, 5);
	_dialogue.setOption(0, 5, convinced && knowsCode && asksName, 0, 92, 10, 93, 10);
	_dialogue.setOption(0, 6, true, 0, 92, 13, 93, 13 + flags[kAsked604_92_13]);
	_dialogue.setOption(0, 7, true, 0, 92, 20, 93, flags[kAsked604_92_20] ? 22 : 20);
	_dialogue.setOption(0, 18, polite, Dialogue::kEnd, 92, 23, 93, 24);
	_dialogue.setOption(0, 19, !polite, Dialogue::kEnd, 92, 24, 93, 24);
	if (convinced)
		return;
	// The reasons why he should not go down to the laboratory. The good one needs what is in the purse of Liz.
	for (uint i = 0; i < 3; ++i)
		_dialogue.setOption(1, i, true, 1, 94, i, 95, i);
	_dialogue.setOption(1, 3, flags[kTookBigThing607], Dialogue::kEnd, 94, 3);
	_dialogue.setOption(1, 4, true, 0, 94, 31);
}

void NextBigThingEngine::doorReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (10 * menu + option) {
	case 0:
		flags[kAsked604_92_0] = 1;
		break;
	case 2:
		say(92, 3);
		flags[kAsked604_92_2] = 1;
		break;
	case 4:
		flags[kAsked604_92_5] = MAX<byte>(flags[kAsked604_92_5], 1);
		break;
	case 5:
		say(92, 11);
		say(92, 12);
		say(93, 12);
		flags[kAsked604_92_5] = 2;
		break;
	case 6:
		flags[kAsked604_92_13] = 1;
		break;
	case 7:
		if (!flags[kAsked604_92_20]) {
			say(92, 21);
			say(93, 21);
			wait(160);
			say(93, 22);
			flags[kAsked604_92_20] = 1;
		}
		say(92, 22);
		break;
	case 13:
		// He shows him the note that was with the bracelet. FitzRandolph begins to read it in the movie.
		animate(kAtFilmRoomChunk, 95, 104);
		hold(kAtFilmRoomChunk, kDanHasNote);
		playMovie("VF07");
		finishSpeech();
		say(95, 11);
		say(95, 12);
		hold(kAtFilmRoomChunk, kDanTalksToFitz, -1, true);
		say(95, 20);
		say(94, 21);
		say(95, 21);
		say(94, 22);
		flags[kConvincedFitz604] = 1;
		showGoal(33, TextStore::textId(_room.id, 95, 30));
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
