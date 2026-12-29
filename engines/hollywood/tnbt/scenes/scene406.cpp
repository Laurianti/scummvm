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
	kNoParachuteChunk = 5, kNoPenKnifeChunk, kTakePenKnifeChunk, kTakeParachuteChunk, kLookIntoKitchenChunk = 10, kGoDownChunk,
	kComeUpChunk, kHandleChunk, kOpenFreezerChunk, kCounterChunk, kAdrianChunk, kTakeFromCounterChunk
};
// The last four belong to Adrian and to the exit, or to what is behind them when he has gone.
enum {
	kDiningRoomSpot = 1, kFreezerSpot, kTrophyRoomSpot, kAdrianSpot, kParachuteSpot, kSyringeSpot, kMoldSpot, kBowlSpot,
	kKitchenKnivesSpot, kStaircaseSpot, kKitchenSpot, kPhotographSpot, kSculptureSpot, kPhotographCornerSpot,
	kKitchenMiddleSpot, kMoldTopSpot, kKitchenEdgeSpot
};
enum { kAdrian };
enum { kAdrianIsGone, kAdrianWorks, kAdrianFinishes, kAdrianLooksUp, kAdrianListens, kAdrianLooksDown };

void NextBigThingEngine::enterLounge() {
	// Adrian makes buns without end. To talk he finishes the last one and looks up, and then he looks down again.
	static const AnimationState adrianStates[] = {
		{0, 0, kAdrianIsGone}, {0, 59, kAdrianWorks}, {0, 59, kAdrianLooksUp}, {61, 64, kAdrianListens}, {65, 65, kAdrianListens},
		{64, 61, kAdrianWorks}
	};
	static const byte closed[] = {2, 4, 5}, hidden[] = {kSyringeSpot, kMoldSpot, kBowlSpot, kKitchenSpot};
	static const byte covered[] = {kPhotographCornerSpot, kKitchenMiddleSpot, kMoldTopSpot};
	Actor &adrian = _actors[kAdrian];
	adrian.setStates(adrianStates);
	for (byte zone : closed)
		_map.change(RoomMap::kZone, zone, 0);
	if (_state.flags[kVisitedRoom401_2]) {
		// He is in the cold room, and one can reach what was behind him.
		adrian.set(kAdrianIsGone);
		_map.change(RoomMap::kHotspot, kAdrianSpot, 0);
		_map.change(RoomMap::kHotspot, kPhotographCornerSpot, kPhotographSpot);
		_map.change(RoomMap::kHotspot, kKitchenMiddleSpot, kKitchenSpot);
		_map.change(RoomMap::kHotspot, kMoldTopSpot, kMoldSpot);
		_map.change(RoomMap::kHotspot, kKitchenEdgeSpot, kKitchenSpot);
	} else {
		adrian.set(kAdrianWorks);
		adrian.setFrame(_random.getRandomNumber(59));
		for (byte spot : hidden)
			_map.change(RoomMap::kHotspot, spot, 0);
		for (byte spot : covered)
			_map.change(RoomMap::kHotspot, spot, kAdrianSpot);
		_map.change(RoomMap::kHotspot, kKitchenEdgeSpot, kDiningRoomSpot);
	}
	_room.hotspots[kTrophyRoomSpot].nameVariant = _state.flags[kVisitedRoom405];
	updateLounge();
}

void NextBigThingEngine::updateLounge() {
	const byte *flags = _state.flags;
	RoomInfo::Hotspot *spots = _room.hotspots;
	RoomInfo::Hotspot &freezer = spots[kFreezerSpot];
	// Once Liz has opened the freezer it is an exit like the others, until Adrian is inside.
	const bool gone = flags[kVisitedRoom401_2];
	if (flags[kSeenDoor406] || gone) {
		freezer.verbs = 6;
		freezer.verb = kGo;
	}
	if (flags[kWentToDoor406] && !gone) {
		freezer.leavesAtOnce = true;
		freezer.approaches[kGo] = RoomInfo::kWalk;
	}
	freezer.nameVariant = flags[kWentToDoor406] || gone;
	spots[kAdrianSpot].nameVariant = flags[kTalkedToRobot406];
	if (flags[kAsked406_92_20])
		spots[kAdrianSpot].itemApproaches[kSkiPole] = RoomInfo::kTurn;
	if (flags[kTookParachute406])
		_map.change(RoomMap::kHotspot, kParachuteSpot, 0);
	if (flags[kTookSyringe406])
		_map.change(RoomMap::kHotspot, kSyringeSpot, 0);
	if (flags[kTookMold406]) {
		_map.change(RoomMap::kHotspot, kMoldSpot, 0);
		_map.change(RoomMap::kHotspot, kMoldTopSpot, kKitchenSpot);
	}
	if (flags[kTookPenKnife406])
		spots[kKitchenKnivesSpot].approaches[kUse] = RoomInfo::kTurn;
	if (flags[kSeenPhotograph406])
		spots[kPhotographSpot].approaches[kLook] = RoomInfo::kTurn;
	// She uses these things only when she knows who is there.
	if (flags[kSeenKitchen406]) {
		static const byte items[] = {kSyringe, kPistol, kDarts, kPenKnife};
		spots[kKitchenSpot].approaches[kLook] = spots[kKitchenSpot].approaches[kGo] = RoomInfo::kTurn;
		for (byte item : items)
			spots[kKitchenSpot].itemApproaches[item] = RoomInfo::kTurn;
	}
	if (flags[kWentToSpiralStaircase406]) {
		static const byte items[] = {kGlove, kSyringe, kPistol, kDarts, kPenKnife};
		spots[kStaircaseSpot].approaches[kGo] = RoomInfo::kWalk;
		for (byte item : items)
			spots[kStaircaseSpot].itemApproaches[item] = RoomInfo::kWalk;
	}
}

bool NextBigThingEngine::playLoungeEntrance(uint way) {
	if (way != 4)
		return false;
	// Adrian has to look for the dinner in the freezer, and Liz shuts him in.
	playMovie("VD08");
	comeIn(way, true);
	showGoal(16, TextStore::textId(_room.id, 0, 0));
	return true;
}

void NextBigThingEngine::drawLounge() {
	const byte *flags = _state.flags;
	const Actor &adrian = _actors[kAdrian];
	if (flags[kTookParachute406])
		drawAnimation(kNoParachuteChunk, 0);
	if (flags[kTookPenKnife406])
		drawAnimation(kNoPenKnifeChunk, 0);
	if (_companion != kHandleChunk)
		drawAnimation(kHandleChunk, 0);
	drawActor(true);
	if (adrian.state() == kAdrianIsGone) {
		// The bowl, with the syringe and the mold until Liz takes them.
		drawAnimation(kCounterChunk, 83 + flags[kTookMold406] + 2 * flags[kTookSyringe406]);
	} else {
		const uint frame = adrian.frame() + (adrian.state() == kAdrianListens ? face(_speaking && !isPlayerTalking()) : 0);
		drawAnimation(kCounterChunk, frame);
		drawAnimation(kAdrianChunk, frame);
	}
	drawActor(false);
}

void NextBigThingEngine::advanceAdrian() {
	static const struct {
		byte frame, sample;
		float side;
	} noises[] = {
		{3, 47, 0.93f}, {5, 46, 0.92f}, {12, 42, 0.92f}, {17, 43, 0.92f}, {23, 44, 0.93f}, {29, 47, 0.91f}, {36, 47, 0.93f},
		{45, 47, 0.92f}, {47, 45, 0.92f}, {53, 47, 0.92f}, {57, 46, 0.93f}, {62, 36, 0.9f}
	};
	Actor &adrian = _actors[kAdrian];
	adrian.advance();
	for (const auto &noise : noises) {
		// The last noise is for when he looks up. When he looks down there is none.
		if (noise.frame == adrian.frame() && adrian.state() != kAdrianLooksDown)
			playEffect(noise.sample, noise.side);
	}
}

void NextBigThingEngine::loungeAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kFreezerSpot:
		freezerAction(verb);
		break;
	case kAdrianSpot:
		adrianAction(verb, item);
		break;
	case kParachuteSpot:
		if (verb == kLook) {
			say(12, 0);
		} else {
			say(13, 0);
			wait(160);
			say(13, 1);
			wait(1000);
			animate(kTakeParachuteChunk, 1, 5);
			playStep(0.63f);
			animate(kTakeParachuteChunk, 6, 7);
			flags[kTookParachute406] = 1;
			take(kParachute, 13, 2);
			updateLounge();
		}
		break;
	case kSyringeSpot:
		if (verb == kLook) {
			say(14, 0);
		} else {
			leanPlayer(true);
			say(15, 0);
			leanPlayer(false);
			say(15, 1);
			leanPlayer(true);
			say(15, 2);
			restPlayer();
			animate(kTakeFromCounterChunk, 2, 4);
			playStep(0.84f);
			animate(kTakeFromCounterChunk, 5, 7);
			flags[kTookSyringe406] = 1;
			take(kSyringe, 15, 3);
			updateLounge();
		}
		break;
	case kMoldSpot:
		if (verb == kLook) {
			say(16, 0);
		} else {
			animate(kTakeFromCounterChunk, 12, 15);
			playStep(0.86f);
			animate(kTakeFromCounterChunk, 16, 17);
			flags[kTookMold406] = 1;
			take(kMold, 17, 0);
			updateLounge();
			say(17, 1);
		}
		break;
	case kBowlSpot:
		if (item)
			say(item == kSyringe ? 20 : 21, 0);
		else if (verb == kLook)
			say(18, nextLine(kSeenBowl406, 2));
		else
			say(19, nextLine(kUsedBowl406, 2));
		break;
	case kKitchenKnivesSpot:
		if (item) {
			say(24, 0);
		} else if (verb == kLook) {
			say(22, nextLine(kSeenKitchenKnives406, 2));
		} else if (!flags[kTookPenKnife406]) {
			animate(kTakePenKnifeChunk, 1, 10);
			flags[kTookPenKnife406] = 1;
			take(kPenKnife, 23, 0);
			updateLounge();
		} else {
			say(23, flags[kTookPenKnife406] < 3 ? flags[kTookPenKnife406]++ : 1 + _random.getRandomBit());
		}
		break;
	case kStaircaseSpot:
		staircaseAction(verb, item);
		break;
	case kKitchenSpot:
		kitchenAction(verb, item);
		break;
	case kPhotographSpot:
		if (item)
			say(39, 0);
		else if (verb == kLook || !flags[kSeenPhotograph406])
			lookAtPhotograph();
		else
			say(38, _random.getRandomBit());
		break;
	case kSculptureSpot:
		if (verb == kLook)
			lookAtSculpture();
		else
			say(41, nextLine(kUsedSculpture406, 2));
		break;
	default:
		break;
	}
}

void NextBigThingEngine::freezerAction(Verb verb) {
	byte *flags = _state.flags;
	if (verb == kLook) {
		say(2, 0);
		flags[kSeenDoor406] = 1;
		updateLounge();
	} else if (flags[kVisitedRoom401_2]) {
		say(3, nextLine(kWentToDoor406_2, 2));
	} else {
		if (!flags[kWentToDoor406]) {
			if (!flags[kSeenDoor406])
				freezerAction(kLook);
			walkToSpot(kFreezerSpot);
			animate(kOpenFreezerChunk, 1, 10, kHandleChunk);
			playEffect(48, 0.7f);
			animate(kOpenFreezerChunk, 11, 13, kHandleChunk);
			flags[kWentToDoor406] = 1;
		}
		enter(kColdRoom, 1);
	}
}

void NextBigThingEngine::adrianAction(Verb verb, byte item) {
	const byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(5, flags[kAsked406_92_20]);
		else
			talkToAdrian();
		break;
	case kGlove:
		say(7, 0);
		break;
	case kPistol:
	case kDarts:
		if (item == kPistol && !flags[kLoadedPistol400]) {
			say(8, 0);
			break;
		}
		say(8, 1);
		if (flags[kAsked406_92_20]) {
			wait(160);
			say(8, 2);
		}
		break;
	case kSkiPole:
		say(10, 0);
		break;
	case kPenKnife:
		say(11, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::kitchenAction(Verb verb, byte item) {
	byte &seen = _state.flags[kSeenKitchen406];
	switch (item) {
	case kNoItem:
		if (!seen) {
			animate(kLookIntoKitchenChunk, 1, 7);
			hold(kLookIntoKitchenChunk, 8, -1, true);
			say(32, 0);
			animate(kLookIntoKitchenChunk, 7, 1);
			seen = 1;
			updateLounge();
		} else if (verb == kLook) {
			say(32, 1 + _random.getRandomNumber(2));
		} else {
			say(33, _random.getRandomBit());
		}
		break;
	case kDessertCart:
		say(35, 0);
		break;
	case kMold:
		say(36, 0);
		break;
	default:
		say(34, _random.getRandomNumber(2));
		break;
	}
}

void NextBigThingEngine::lookAtPhotograph() {
	byte &seen = _state.flags[kSeenPhotograph406];
	if (seen) {
		say(37, seen < 6 ? 29 + seen++ : 30 + _random.getRandomNumber(4));
		return;
	}
	// The crocodile in the photograph frightens Liz so much that she runs through the zeppelin.
	say(37, 0);
	playMovie("VD03");
	placePlayer(Common::Point(1623, 1079), 0);
	say(37, 20);
	leanPlayer(true);
	say(37, 21);
	leanPlayer(false);
	say(37, 22);
	leanPlayer(true);
	say(37, 23);
	restPlayer();
	walkTo(1622, 1061, 0);
	seen = 1;
	updateLounge();
}

void NextBigThingEngine::lookAtSculpture() {
	byte &last = _state.flags[kSeenSculpture406];
	if (!last) {
		last = 2;
		say(40, 0);
		return;
	}
	// Each time Liz adds something to the list of what he cannot be. After the last line she goes on from the second one.
	for (uint line = 2; line <= last; ++line) {
		if (line > 2)
			wait(160);
		say(40, line > 2 ? 3 + (line - 3) % 17 : 2);
	}
	++last;
}

void NextBigThingEngine::staircaseAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &visits = flags[kWentToSpiralStaircase406];
	if (!item && verb == kLook) {
		// Liz tells who is downstairs when she has been there.
		byte &told = flags[kSeenSpiralStaircase406];
		say(25, visits && (!told || _random.getRandomBit()) ? 1 : 0);
		told = visits > 0;
		return;
	}
	if (!visits) {
		say(26, 0);
		walkToSpot(kStaircaseSpot);
	}
	goDownstairs();
	talkToCowboy(item);
	comeUpstairs();
	if (item)
		return;
	if (visits == 1)
		say(26, 20);
	if (visits < 6)
		++visits;
	updateLounge();
}

void NextBigThingEngine::goDownstairs() {
	// There is a step after each of these frames. After the one without a side the music of the robot downstairs begins.
	static const struct {
		byte frame;
		float side;
	} steps[] = {
		{4, 0.52f}, {11, 0.51f}, {17, 0.5f}, {23, 0.51f}, {29, 0.51f}, {35, 0.54f}, {39, 0}, {42, 0.56f}, {48, 0.56f}, {54, 0.56f},
		{60, 0.55f}, {63, 0.55f}
	};
	uint frame = 1;
	for (const auto &step : steps) {
		animate(kGoDownChunk, frame, step.frame);
		if (step.side)
			playStep(step.side, 5);
		else
			playRobotTheme(kStaircaseMusic, 14, _state.flags[kWentToSpiralStaircase406] ? kAnywhere : 16900);
		frame = step.frame + 1;
	}
	// Nobody is on the stairs any more.
	hold(kGoDownChunk, frame);
}

void NextBigThingEngine::comeUpstairs() {
	static const struct {
		byte frame;
		float side;
	} steps[] = {
		{5, 0.56f}, {8, 0.55f}, {14, 0.56f}, {19, 0.54f}, {26, 0.53f}, {29, 0}, {31, 0.51f}, {36, 0.5f}, {42, 0.51f}, {48, 0.52f}
	};
	uint frame = 1;
	playStep(0.57f, 5);
	for (const auto &step : steps) {
		animate(kComeUpChunk, frame, step.frame);
		if (step.side)
			playStep(step.side, step.frame < 48 ? 5 : 0);
		else
			leaveRobotTheme(kStaircaseMusic);
		frame = step.frame + 1;
	}
	animate(kComeUpChunk, frame, 53);
	placePlayer(_state.position, 3);
}

void NextBigThingEngine::talkToCowboy(byte item) {
	byte *flags = _state.flags;
	const uint visits = flags[kWentToSpiralStaircase406];
	switch (item) {
	case kNoItem:
		if (!visits) {
			for (uint i = 1; i <= 8; ++i)
				say(26, i);
		} else if (visits == 1) {
			say(26, 1);
			say(26, 15);
			say(26, 16);
		} else {
			say(26, _random.getRandomBit() ? 1 : 3);
			say(26, visits < 6 ? 28 + visits : 30 + _random.getRandomNumber(3));
		}
		break;
	case kGlove:
		say(27, 0);
		if (flags[kUsedGloveWithSpiralStaircase406]) {
			say(27, 2);
		} else {
			say(27, 1);
			say(27, 3);
			wait(160);
		}
		say(27, 4);
		flags[kUsedGloveWithSpiralStaircase406] = 1;
		break;
	case kSyringe:
		say(28, 0);
		say(28, 1);
		say(27, 3);
		break;
	case kPenKnife:
		for (uint i = 0; i <= 5; ++i)
			say(30, i);
		say(29, 2);
		break;
	default:
		// The pistol, or only its darts.
		say(29, 0);
		if (item == kPistol && !flags[kLoadedPistol400]) {
			say(29, 3);
			say(27, 3);
		} else {
			say(29, 1);
			say(29, 2);
		}
		break;
	}
}

void NextBigThingEngine::talkToAdrian() {
	byte *flags = _state.flags;
	Actor &adrian = _actors[kAdrian];
	playRobotTheme(kThemeMusic, 13, kAnywhere);
	say(90, 0);
	// He goes on from where he is.
	const uint frame = adrian.frame();
	adrian.set(kAdrianFinishes);
	adrian.setFrame(frame);
	waitForActor(kAdrian, kAdrianListens);
	if (!flags[kTalkedToRobot406]) {
		for (uint i = 0; i < 4; ++i) {
			say(91, i);
			say(90, i + 1);
		}
	}
	setUpAdrianDialogue();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 31);
			say(93, 31);
			break;
		}
		adrianReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	adrian.set(kAdrianLooksDown);
	waitForActor(kAdrian, kAdrianWorks);
	flags[kTalkedToRobot406] = 1;
	updateLounge();
	leaveRobotTheme(kThemeMusic);
}

void NextBigThingEngine::setUpAdrianDialogue() {
	// First the hat and then the hallway. The next times only one of them, by chance.
	const byte *flags = _state.flags;
	const bool hat = !flags[kAsked406_92_10] || _random.getRandomBit();
	_dialogue.clear();
	for (uint i = 0; i < 4; ++i)
		_dialogue.setOption(0, i, !i, 0, 92, i, 93, i);
	_dialogue.setOption(0, 4, hat, 0, 92, 10, 93, 10);
	_dialogue.setOption(0, 5, !hat, 0, 92, 12, 93, 12);
	_dialogue.setOption(0, 6, !flags[kAsked406_92_20], 0, 92, 20, 93, 20);
	_dialogue.setOption(0, 7, flags[kAsked406_92_20], 0, 92, 25, 93, 25);
	_dialogue.setOption(0, 8, true, 1, 92, 30, 93, 30);
	_dialogue.setOption(0, 9, true, Dialogue::kEnd, 92, 31, 93, 31);

	// The recipes.
	for (uint i = 0; i < 6; ++i)
		_dialogue.setOption(1, i, false, 1, 94, i, 95, i);
	_dialogue.showOptions(1, 3, 6, _random);
	_dialogue.setOption(1, 9, true, 0, 94, 6);
}

void NextBigThingEngine::adrianReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 0:
	case 1:
	case 2:
		_dialogue.showOption(0, option + 1);
		break;
	case 4:
		if (!flags[kAsked406_92_10])
			_dialogue.showOption(0, 5);
		flags[kAsked406_92_10] = 1;
		say(92, 11);
		break;
	case 6:
		flags[kAsked406_92_20] = 1;
		updateLounge();
		for (uint i = 21; i <= 23; ++i) {
			say(92, i);
			say(93, i);
		}
		if (flags[kVisitedRoom404])
			_dialogue.showOption(0, 7);
		showGoal(16, TextStore::textId(_room.id, 93, 24));
		break;
	default:
		break;
	}
}

void NextBigThingEngine::playRobotTheme(uint channel, uint sample, uint32 start) {
	// Each of the two robots has its own music. The one of the last talk can still be there.
	Music &theme = _musics[channel];
	_quiet = true;
	_musics[kZeppelinMusic].leave();
	if (theme.isPlaying())
		theme.fadeTo(0.5f, 3000);
	else
		playTheme(sample, 0.5f, start == kAnywhere ? 3000 : 100, start, channel);
}

void NextBigThingEngine::leaveRobotTheme(uint channel) {
	_musics[channel].fadeOut(4000);
	resumeMusic(kZeppelinMusic, kMusicVolume, 0.5f, 4000);
	_quiet = false;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
