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
	kPortraitChunk = 4, kEyesChunk, kTryDoorChunk, kTryBeverleysChunk, kTryOfficeChunk, kTalkChunk, kJimmyChunk, kBrokenJimmyChunk,
	kOpenDoorChunk, kFallingDoorChunk, kRunningJimmyChunk
};
enum { kVestibuleSpot = 1, kBeverleysSpot, kOfficeSpot, kDoorSpot, kJimmySpot, kFilmSpot, kSheepSpot, kPortraitSpot };

void NextBigThingEngine::enterHallway() {
	static const AnimationState jimmyStates[] = {
		{87, 116, kJimmyBreathes}, {87, 116, kJimmyWakes}, {0, 0, kJimmySleeps}, {1, 7, kJimmyListens}, {7, 1, kJimmySleeps},
		{8, 8, kJimmyListens}, {118, 172, kJimmyListens}, {27, 46, kJimmyDrinks}, {47, 47, kJimmyDrinks}, {46, 27, kJimmyListens},
		{1, 28, kJimmyRests}, {0, 0, kJimmyShakes}, {29, 33, kJimmyRests}, {35, 42, kJimmyAnswers}, {43, 43, kJimmyAnswers},
		{62, 71, kJimmyRests}, {1, 100, kJimmyIsGone}, {100, 100, kJimmyIsGone}
	};
	Actor &jimmy = _actors[kJimmy];
	RoomInfo::Hotspot &door = _room.hotspots[kBeverleysSpot], &spot = _room.hotspots[kJimmySpot];
	const bool open = isBeverleysDoorOpen();
	jimmy.setStates(jimmyStates);
	jimmy.set(open ? kJimmyShakes : kJimmySleeps);
	jimmy.setFrame(jimmy.frame() + _random.getRandomNumber(27));
	_jimmyCalled = false;
	_map.change(RoomMap::kZone, 9, 0);
	if (open) {
		// Jimmy lies on the floor, somewhere else.
		_map.change(RoomMap::kHotspot, 5, 0);
		_map.change(RoomMap::kHotspot, 9, 5);
		_map.change(RoomMap::kHotspot, 10, 4);
		door.verbs = 6;
		door.verb = kGo;
		door.arrow = 0;
		door.leavesAtOnce = true;
		door.exit = kBeverleysOffice * 10 + 1;
		door.walkPoint = Common::Point(644, 408);
		spot.walkPoint = Common::Point(1348, 1004);
		spot.turnPoint = Common::Point(1920, 1080);
		spot.markerPoint = spot.namePoint = Common::Point(1730, 870);
	} else {
		_map.change(RoomMap::kZone, 8, 0);
		_map.change(RoomMap::kHotspot, 9, 0);
		_map.change(RoomMap::kHotspot, 10, 5);
	}
	updateHallway();
}

void NextBigThingEngine::updateHallway() {
	const byte *flags = _state.flags;
	RoomInfo::Hotspot *spots = _room.hotspots;
	if (flags[kSeenFilm])
		spots[kFilmSpot].approaches[kLook] = RoomInfo::kTurn;
	if (flags[kSeenSheep])
		spots[kSheepSpot].approaches[kLook] = RoomInfo::kTurn;
	spots[kFilmSpot].nameVariant = flags[kSeenFilm] ? 1 : 0;
	spots[kSheepSpot].nameVariant = flags[kSeenSheep] ? 1 : 0;
	spots[kPortraitSpot].nameVariant = flags[kSeenPortrait] ? 1 : 0;
	spots[kJimmySpot].nameVariant = !flags[kTalkedToRobot] ? 0 : !flags[kServedRobot] ? 1 : !flags[kConsoledRobot] ? 2 : 3;
}

bool NextBigThingEngine::isBeverleysDoorOpen() const {
	return _state.flags[kVisitedBeverleysOffice] > 0;
}

bool NextBigThingEngine::playHallwayEntrance(uint way, bool atOnce) {
	const RoomInfo::Hotspot *spots = _room.hotspots;
	if (_state.flags[kVisitedHallway])
		return false;
	// The player tries the doors of both the offices.
	comeIn(way, atOnce);
	say(0, 0);
	walkInView(spots[kOfficeSpot].walkPoint, spots[kOfficeSpot].facing);
	tryDoor(kTryOfficeChunk);
	say(0, 1);
	walkInView(_state.position, 3);
	say(1, 2);
	walkInView(spots[kBeverleysSpot].walkPoint, spots[kBeverleysSpot].facing);
	tryDoor(kTryBeverleysChunk);
	walkInView(_state.position, 4);
	say(1, 3);
	_state.flags[kVisitedHallway] = 1;
	return true;
}

void NextBigThingEngine::drawHallway() {
	const Actor &jimmy = _actors[kJimmy];
	const bool runs = jimmy.state() == kJimmyRuns || jimmy.state() == kJimmyIsGone;
	if (isBeverleysDoorOpen())
		drawAnimation(kOpenDoorChunk, 0);
	if (runs)
		drawAnimation(kFallingDoorChunk, jimmy.frame());
	drawActor(true);
	if (runs)
		drawAnimation(kRunningJimmyChunk, jimmy.frame());
	else
		drawAnimation(isBeverleysDoorOpen() ? kBrokenJimmyChunk : kJimmyChunk,
			jimmy.frame() + (isJimmyStill() ? face(_speaking && (_together || !isPlayerTalking())) : 0));
	drawActor(false);
}

void NextBigThingEngine::advanceJimmy() {
	Actor &jimmy = _actors[kJimmy];
	const byte state = jimmy.state();
	const uint frame = jimmy.frame();
	switch (state) {
	case kJimmyWakes:
		if (frame == 1)
			playEffect(_ownEffects[0], 71, 0.5f, 0.6f);
		else if (frame == 3)
			playEffect(84 + _state.flags[kServedRobot], 0.5f, 0.6f);
		break;
	case kJimmyDozesOff:
		if (frame == 7)
			playEffect(_ownEffects[0], 71, 0.5f, 0.6f);
		break;
	case kJimmyTakesCan:
		if (frame == 28 || frame == 41)
			playEffect(frame == 28 ? 73 : 81, 0.5f, 0.6f);
		break;
	case kJimmyGivesCan:
		if (frame == 45 || frame == 41)
			playEffect(frame == 45 ? 73 : 82, 0.5f, 0.6f);
		break;
	case kJimmyShakes:
		// He beats on the floor one time out of two.
		if (frame == 1 && ++_jimmyBeats % 2)
			playEffect(_jimmyBeats % 4 == 1 ? 36 : 37, 0.9f, 0.8f);
		break;
	case kJimmyRests:
		if (_jimmyCalled)
			return;
		if (!_random.getRandomNumber(24)) {
			jimmy.set(kJimmyTwitches);
			return;
		}
		break;
	case kJimmyRuns:
		playJimmyRun(frame + 1);
		break;
	default:
		break;
	}
	jimmy.advance();
	if (jimmy.state() != state && (state == kJimmyWakes || state == kJimmyDozesOff))
		_ownEffects[0].stop();
}

void NextBigThingEngine::playJimmyRun(uint frame) {
	// He goes back and forward until the door falls.
	static const struct {
		byte frame, sample;
		float side, volume;
	} noises[] = {
		{2, 27, 0.3f, 0.5f}, {16, 28, 0.26f, 0.5f}, {24, 25, 0.31f, 1}, {33, 27, 0.31f, 0.5f}, {41, 28, 0.28f, 0.5f}, {47, 26, 0.31f, 1},
		{54, 27, 0.31f, 0.5f}, {63, 28, 0.24f, 0.5f}, {68, 25, 0.31f, 1}, {70, 31, 0.18f, 1}, {71, 29, 0.3f, 0.5f}, {71, 30, 0.3f, 1},
		{91, 31, 0.18f, 1}
	};
	for (const auto &noise : noises) {
		if (noise.frame == frame)
			playEffect(noise.sample, noise.side, noise.volume);
	}
	if (frame == 24 || frame == 47 || frame == 68)
		playMusic(kSceneMusic, frame == 24 ? 32 : frame == 47 ? 33 : 34, 0.8f);
}

bool NextBigThingEngine::isJimmyStill() const {
	return _actors[kJimmy].state() == kJimmyListens || _actors[kJimmy].state() == kJimmyAnswers;
}

void NextBigThingEngine::hallwayAction(byte spot, Verb verb, byte item) {
	const byte *flags = _state.flags;
	const bool phase2 = flags[kChapter1Phase] == 2;
	switch (spot) {
	case kBeverleysSpot:
	case kOfficeSpot:
	case kDoorSpot:
		if (item) {
			// The original looks for this line in the wrong room, and says nothing.
			if (phase2 && spot != kDoorSpot)
				refuse();
			else
				inventoryLine(52, 0);
		} else if (verb == kLook) {
			if (spot == kDoorSpot)
				lookAtDoor();
			else
				say(spot == kBeverleysSpot ? 2 : 5, _random.getRandomBit());
		} else if (phase2) {
			say(6, 0);
		} else {
			tryDoor(spot == kDoorSpot ? kTryDoorChunk : spot == kBeverleysSpot ? kTryBeverleysChunk : kTryOfficeChunk);
			say(3, _random.getRandomBit());
		}
		break;
	case kJimmySpot:
		jimmyAction(verb, item);
		break;
	case kFilmSpot:
	case kSheepSpot:
	case kPortraitSpot:
		if (verb == kLook)
			lookAtPicture(spot);
		else
			inventoryLine(54, nextLine(kTriedPicture, 4));
		break;
	default:
		break;
	}
}

void NextBigThingEngine::tryDoor(uint chunk) {
	animate(chunk, 1, 8);
	playEffect(35, 0.45f, 0.8f);
	animate(chunk, 9, 11);
	playEffect(35, 0.45f, 0.5f);
	animate(chunk, 12, 16);
	playEffect(35, 0.46f, 0.8f);
	animate(chunk, 17, 26);
}

void NextBigThingEngine::lookAtDoor() {
	byte *flags = _state.flags;
	if (!flags[kPlayedMusic]) {
		say(7, flags[kAskedFirstDoor] ? 1 : 0);
	} else if (flags[kSeenDoor]) {
		say(7, 2 + _random.getRandomBit());
	} else {
		flags[kSeenDoor] = 1;
		say(7, 2);
		wait(160);
		say(7, 3);
	}
}

void NextBigThingEngine::lookAtPicture(byte spot) {
	byte *flags = _state.flags;
	switch (spot) {
	case kFilmSpot:
		say(16, flags[kSeenFilm] < 3 ? flags[kSeenFilm]++ : 1 + _random.getRandomBit());
		break;
	case kSheepSpot:
		if (!flags[kSeenSheep]) {
			say(18, 0);
			wait(160);
		}
		say(18, flags[kSeenSheep] < 2 ? ++flags[kSeenSheep] : 1 + _random.getRandomBit());
		break;
	default:
		// The ghost of the portrait looks back.
		playTheme(22, 0.3f, 500, kAnywhere);
		if (!flags[kSeenPortrait]) {
			showPortrait(1);
			say(20, 0);
			showPortrait(0);
			wait(160);
		} else {
			showPortrait(_random.getRandomBit());
		}
		say(20, flags[kSeenPortrait] < 2 ? ++flags[kSeenPortrait] : 1 + _random.getRandomBit());
		_closeup.free();
		_musics[kThemeMusic].fadeOut(1500);
		break;
	}
	updateHallway();
}

void NextBigThingEngine::showPortrait(uint eyes) {
	if ((!_closeup.w && !loadPicture(_archive, kPortraitChunk, _closeup)) || !loadGraphic(kEyesChunk)) {
		fail("Cannot load a picture");
		return;
	}
	_graphics[kEyesChunk].draw(_closeup, Common::Point(), eyes);
}

void NextBigThingEngine::jimmyAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const RoomInfo::Hotspot &jimmy = _room.hotspots[kJimmySpot];
	const bool half = _random.getRandomBit();
	switch (item) {
	case kNoItem:
		if (verb == kTalk) {
			if (flags[kChapter1Phase] == 2)
				consoleJimmy();
			else
				talkToJimmy();
		} else if (flags[kChapter1Phase] < 2) {
			say(9, flags[kTalkedToRobot] && half ? 1 : 0);
		} else if (!flags[kConsoledRobot]) {
			say(9, !flags[kSeenRobot] || half ? 2 : 1);
			flags[kSeenRobot] = MAX<byte>(flags[kSeenRobot], 1);
		} else {
			say(9, flags[kSeenRobot] < 2 || half ? 3 : 1 + _random.getRandomBit());
			flags[kSeenRobot] = 2;
		}
		break;
	case kCan:
		if (flags[kServedRobot])
			say(11, 10);
		else if (!flags[kTalkedToRobot])
			say(11, 0);
		else if (!flags[kFilledCan])
			say(11, 1);
		else
			serveJimmy();
		break;
	case kHipFlask:
		if (flags[kServedRobot]) {
			say(11, 10);
		} else if (!flags[kTalkedToRobot]) {
			say(11, 0);
		} else if (flags[kOfferedPunch]) {
			say(12, 2);
		} else {
			walkInView(jimmy.walkPoint, jimmy.facing);
			offerPunch();
			leaveJimmy();
			flags[kOfferedPunch] = 1;
		}
		break;
	case kPressPass:
		if (flags[kServedRobot]) {
			say(14, 6);
		} else if (!flags[kShownRobotPass] || _random.getRandomNumber(99) < 25) {
			walkInView(jimmy.walkPoint, jimmy.facing);
			callJimmy(14, 0);
			say(14, 1);
			say(14, 2);
			leaveJimmy();
			flags[kShownRobotPass] = 1;
		} else {
			say(14, 5);
		}
		break;
	case kJacket:
		say(15, 0);
		if (flags[kTalkedToRobot]) {
			wait(160);
			say(15, 1);
		}
		break;
	default:
		inventoryLine(50, _random.getRandomBit());
		break;
	}
}

void NextBigThingEngine::callJimmy(uint row, uint variant) {
	animate(kTalkChunk, 1, 8);
	hold(kTalkChunk, 8, -1, true);
	say(row, variant);
	wakeJimmy();
}

void NextBigThingEngine::wakeJimmy() {
	Actor &jimmy = _actors[kJimmy];
	if (jimmy.state() == kJimmySleeps || jimmy.state() == kJimmyBreathes) {
		// He ends his breath.
		const uint frame = jimmy.state() == kJimmySleeps ? jimmy.frame() : 116;
		jimmy.set(kJimmyHears);
		jimmy.setFrame(frame);
	}
	waitForActor(kJimmy, kJimmyListens);
}

void NextBigThingEngine::leaveJimmy() {
	_actors[kJimmy].set(kJimmyDozesOff);
	animate(kTalkChunk, 7, 1);
	waitForActor(kJimmy, kJimmySleeps);
}

void NextBigThingEngine::offerPunch() {
	callJimmy(12, 0);
	say(12, 1);
	say(12, 10);
	say(12, 11);
	say(12, 12);
}

void NextBigThingEngine::serveJimmy() {
	byte *flags = _state.flags;
	if (!flags[kOfferedPunch]) {
		offerPunch();
		animate(kTalkChunk, 7, 1);
	}
	say(11, 2);
	wakeJimmy();
	say(11, 3);
	restPlayer();
	_held = 0;
	_actors[kJimmy].set(kJimmyTakesCan);
	animate(kTalkChunk, 27, 64);
	playEffect(83, 0.4f, 0.6f);
	animate(kTalkChunk, 65, 74);
	_actors[kJimmy].set(kJimmyGivesCan);
	animate(kTalkChunk, 75, 85);
	waitForActor(kJimmy, kJimmyListens);
	flags[kServedRobot] = 1;
	updateHallway();
	say(11, 4);
	_actors[kJimmy].set(kJimmyDozesOff);
	waitForActor(kJimmy, kJimmySleeps);
}

void NextBigThingEngine::checkPlayer(bool opens) {
	// Jimmy looks at who is there, from head to toe.
	_actors[kJimmy].set(kJimmyChecks);
	animate(kTalkChunk, 119, 121);
	playEffect(_ownEffects[1], 80, 0.5f, 0.4f, GameAudio::kLoop);
	animate(kTalkChunk, 122, 153);
	_ownEffects[1].fadeOut(1000);
	playMovie(opens ? "VA09" : "VA08");
	if (opens)
		return;
	animate(kTalkChunk, 154, 164);
	hold(kTalkChunk, 8, -1, true);
	waitForActor(kJimmy, kJimmyListens);
}

void NextBigThingEngine::talkToJimmy() {
	byte *flags = _state.flags;
	if (!flags[kTalkedToRobot]) {
		// Each one interrupts the other one.
		callJimmy(90, 0);
		sayInterrupted(91, 0);
		say(90, 1);
		sayInterrupted(91, 1);
		say(90, 2);
		sayInterrupted(91, 2);
		sayInterrupted(90, 3);
		sayInterrupted(91, 3);
		say(90, 4);
		checkPlayer(false);
		say(91, 20);
		flags[kTalkedToRobot] = 1;
		showGoal(4, TextStore::textId(_room.id, 91, 30));
		updateHallway();
	} else {
		callJimmy(90, 40);
		say(91, 40);
	}
	setUpJimmyDialogue();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 40);
			break;
		}
		jimmyReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	if (flags[kChapter1Phase] == 2)
		breakDoor();
	else
		leaveJimmy();
}

void NextBigThingEngine::breakDoor() {
	const RoomInfo::Hotspot &jimmy = _room.hotspots[kJimmySpot];
	_musics[kPartyMusic].fadeOut(7000);
	_noises[kPartyNoise].fadeOut(7000);
	checkPlayer(true);
	placePlayer(jimmy.walkPoint, 7);
	_actors[kJimmy].set(kJimmyRuns);
	waitForActor(kJimmy, kJimmyIsGone);
	showGoal(4, TextStore::textId(_room.id, 93, 20));
	enter(kOffice, 1);
}

void NextBigThingEngine::consoleJimmy() {
	_jimmyCalled = true;
	say(90, 40);
	waitForActor(kJimmy, kJimmyRests);
	_actors[kJimmy].set(kJimmyTurns);
	waitForActor(kJimmy, kJimmyAnswers);
	say(10, nextLine(kConsoledRobot, 4));
	_jimmyCalled = false;
	_actors[kJimmy].set(kJimmyTurnsBack);
	updateHallway();
}

void NextBigThingEngine::setUpJimmyDialogue() {
	const byte *flags = _state.flags;
	const bool served = flags[kServedRobot], half = _random.getRandomBit();
	_dialogue.clear();
	_dialogue.setOption(0, 0, true, 0, 92, 0, 93, served ? 1 : 0);
	_dialogue.setOption(0, 1, !served, 1, 92, 3);
	_dialogue.setOption(0, 2, served, Dialogue::kEnd, 92, 4);
	_dialogue.setOption(0, 3, !served, 0, 92, 30, 93, 30);
	if (served || !flags[kQuotedTertullian] || half)
		_dialogue.setOption(0, 4, true, 0, 92, 31);
	else
		_dialogue.setOption(0, 5, true, 0, 92, 34, 93, 34);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 40);

	// The doors.
	_dialogue.setOption(1, 0, true, 1, 94, 0, 95, 0);
	_dialogue.setOption(1, 1, true, 1, 94, 2);
	_dialogue.setOption(1, 2, true, 1, 94, 3);
	_dialogue.setOption(1, 3, true, 1, 94, 5, 95, 5);
	_dialogue.setOption(1, 19, true, 0, 94, 10);
}

void NextBigThingEngine::jimmyReply(uint menu, uint option) {
	byte *flags = _state.flags;
	const bool sometimes = _random.getRandomNumber(99) < 25;
	switch (menu * 100 + option) {
	case 2:
		flags[kChapter1Phase] = 2;
		break;
	case 4:
		flags[kQuotedTertullian] = 1;
		if (flags[kServedRobot]) {
			say(93, 33);
		} else {
			say(93, 31);
			say(92, 32);
			say(93, 32);
		}
		break;
	case 5:
		sayTogether(92, 36, 93, 35);
		say(92, 37);
		break;
	case 100:
		if (!flags[kAskedFirstDoor] || sometimes)
			say(95, 1);
		flags[kAskedFirstDoor] = 1;
		break;
	case 101:
		checkPlayer(false);
		say(91, 20);
		break;
	case 102:
		say(91, 20);
		say(94, 4);
		say(95, 4);
		break;
	case 103:
		if (!flags[kAskedAboutBeverley] || sometimes)
			say(95, 6);
		flags[kAskedAboutBeverley] = 1;
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
