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
	kTalkToOracleChunk = 5, kTakeSignChunk, kOracleChunk, kFaceBackgroundChunk, kBodyChunk, kFaceChunk, kNoSignChunk = 17,
	kBoardBackgroundChunk, kHieroglyphChunk, kDropChunk = 27, kGiftChunk = 35, kTouchSignChunk, kFireChunk = 40, kTankChunk,
	kFarBoardChunk, kBoardChunk, kSmallHieroglyphChunk
};
enum {
	kExitSpot = 1, kOracleSpot, kFishbowlSpot, kEmergencyExitSpot, kSignSpot, kSmallObjectSpot, kBirdwomanSpot, kStatueSpot,
	kOtherExitSpot
};
// Dan sees the room, the face of the Oracle or the board with the hieroglyphs.
enum { kView, kGift, kFallingPlace, kFallingFrame };
enum { kWholeRoom, kFaceView, kBoardView };
enum { kOracle };
// The board has a place for eight hieroglyphs, and the test has six of them. They have the numbers of their names.
enum { kPlaces = 8, kTestPlaces = 6, kFirstHieroglyph = 20 };

void NextBigThingEngine::enterOraclesRoom() {
	// He leans forward to talk, and goes back.
	static const AnimationState oracleStates[] = {{0, 0, 0}, {1, 10, 2}, {10, 10, 2}, {10, 1, 0}};
	_actors[kOracle].setStates(oracleStates);
	_map.change(RoomMap::kZone, 2, 0);
	_map.change(RoomMap::kZone, 3, 0);
	_room.hotspots[kOtherExitSpot].name = kExitSpot;
	nameOracle();
	updateOraclesRoom();
}

void NextBigThingEngine::updateOraclesRoom() {
	if (_state.flags[kTookEmergencySign302])
		_map.change(RoomMap::kHotspot, kSignSpot, kEmergencyExitSpot);
	const bool seen = _state.flags[kSeenStatue302];
	_room.hotspots[kStatueSpot].name = seen ? kBirdwomanSpot : kStatueSpot;
	_room.hotspots[kStatueSpot].nameVariant = seen;
}

void NextBigThingEngine::nameOracle() {
	// He gets a new name when he has something from Dan, and another one when Dan has the beetle. At first only the new one.
	byte &names = _state.flags[kOracleNames302];
	const byte last = !countHieroglyphs() ? 0 : !_state.flags[kTookBeetle302] ? 1 : 2;
	const bool fresh = last && names <= last;
	_room.hotspots[kOracleSpot].nameVariant = fresh ? last : _random.getRandomNumber(last);
	names += fresh;
}

uint NextBigThingEngine::countHieroglyphs() const {
	const byte *flags = _state.flags;
	return flags[kGaveCoin302] + flags[kGaveEmergencySign302] + flags[kGaveStaff302] + flags[kGaveDagger302] +
		flags[kGavePyramid302] * 4;
}

bool NextBigThingEngine::playOraclesRoomEntrance(uint way) {
	byte *flags = _state.flags;
	if (flags[kVisitedRoom302])
		return false;
	flags[kVisitedRoom302] = 1;
	comeIn(way, false);
	turnPlayer(5);
	say(0, 0);
	walkToSpot(kOracleSpot);
	goToOracle();
	say(90, 0);
	_actors[kOracle].set(1);
	waitForActor(kOracle, 2);
	showOracle(kFaceView);
	say(91, 0);
	sayInterrupted(90, 1);
	say(91, 1);
	wait(160);
	say(91, 2);
	say(90, 3);
	say(91, 3);
	say(90, 4);
	say(91, 4);
	wait(160);
	say(91, 5);
	showGoal(20, TextStore::textId(_room.id, 91, 10));
	showGoal(21, TextStore::textId(_room.id, 91, 11));
	showOracle(kWholeRoom);
	_actors[kOracle].set(3);
	leaveOracle();
	return true;
}

void NextBigThingEngine::showOracle(byte view) {
	_sceneValues[kView] = view;
	_sceneValues[kGift] = _sceneValues[kFallingFrame] = 0;
	if (view == kFaceView) {
		_musics[kTempleMusic].leave();
		if (!_musics[kCharacterMusic].isPlaying())
			playTheme(5, 1, 1000, kAnywhere, kCharacterMusic);
	} else if (view == kWholeRoom) {
		resumeMusic(kTempleMusic, kMusicVolume);
		_musics[kCharacterMusic].fadeOut(2000);
	}
	_room.background = view == kFaceView ? kFaceBackgroundChunk : view == kBoardView ? kBoardBackgroundChunk : 0;
	if (!loadBackground())
		fail("Cannot load a scene");
}

void NextBigThingEngine::goToOracle() {
	animate(kTalkToOracleChunk, 1, 6);
	playStep(0.41f);
	animate(kTalkToOracleChunk, 7, 8);
	hold(kTalkToOracleChunk, 8, -1, true);
}

void NextBigThingEngine::leaveOracle() {
	animate(kTalkToOracleChunk, 7, 1);
	playStep(0.44f);
	animate(kTalkToOracleChunk, 0, 0);
}

void NextBigThingEngine::drawOraclesRoom() {
	const byte *flags = _state.flags;
	const byte pose = flags[kOraclePose302], *hieroglyphs = flags + kHieroglyph302;
	const uint count = flags[kTookBeetle302] ? 0 : countHieroglyphs();
	if (_sceneValues[kView] == kFaceView) {
		if (count)
			drawAnimation(kFarBoardChunk, 0);
		drawAnimation(kBodyChunk + 2 * pose, 0);
		// In a pose he does something with his hands, in the other ones he moves his mouth.
		drawAnimation(kFaceChunk + 2 * pose, pose == 2 ? _time / kFrameTime % 13 : face(_speaking && !isPlayerTalking()));
	} else if (_sceneValues[kView] == kBoardView) {
		for (uint i = 0; i < kPlaces && hieroglyphs[i]; ++i) {
			const bool falls = _sceneValues[kFallingFrame] && i == (uint)_sceneValues[kFallingPlace];
			const uint frame = falls ? _sceneValues[kFallingFrame] : 4;
			drawAnimation(kDropChunk + i, frame);
			drawAnimation(kHieroglyphChunk + i, (hieroglyphs[i] - kFirstHieroglyph) * 5 + frame);
		}
		if (_sceneValues[kGift])
			drawAnimation(kGiftChunk, _sceneValues[kGift] - 1);
	} else {
		// After a test there are only its hieroglyphs.
		const uint shown = count < kPlaces ? count : kTestPlaces;
		static const byte frames[] = {0, 12, 24, 12};
		if (flags[kTookEmergencySign302])
			drawAnimation(kNoSignChunk, 0);
		drawAnimation(kBoardChunk, shown);
		drawActor(false);
		drawAnimation(kOracleChunk, _actors[kOracle].frame() + (_actors[kOracle].state() ? frames[pose] : 0));
		drawAnimation(kFireChunk, _time / kFrameTime % 37);
		drawAnimation(kTankChunk, _time / kFrameTime % 151);
		for (uint i = 0; i < shown && hieroglyphs[i]; ++i)
			drawAnimation(kSmallHieroglyphChunk + i, hieroglyphs[i] - kFirstHieroglyph);
	}
}

void NextBigThingEngine::advanceOracle() {
	Actor &actor = _actors[kOracle];
	const byte state = actor.state();
	actor.advance();
	// The next time he takes another pose.
	if (state == 3 && !actor.state() && _state.flags[kOraclePose302] != 3)
		_state.flags[kOraclePose302] = _random.getRandomNumber(2);
}

void NextBigThingEngine::oraclesRoomAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kOracleSpot:
		oracleAction(verb, item);
		break;
	case kFishbowlSpot:
		fishbowlAction(verb, item);
		break;
	case kEmergencyExitSpot:
		emergencyExitAction(item);
		break;
	case kSignSpot:
		emergencySignAction(verb, item);
		break;
	case kSmallObjectSpot:
		if (verb == kLook)
			say(22, nextLine(kSeenSmallObject302, 2) * 2);
		else
			say(23, nextLine(kUsedSmallObject302, 2));
		break;
	case kBirdwomanSpot:
		switch (item) {
		case kNoItem:
			if (verb == kLook)
				say(24, nextLine(kSeenBirdwoman302, 2));
			else
				say(25, nextLine(kUsedBirdwoman302, 2));
			break;
		case kTopHat:
		case kMagicWand:
			say(27, 0);
			break;
		default:
			say(26, 0);
			break;
		}
		break;
	case kStatueSpot:
		statueAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::oracleAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kTalk) {
			talkToOracle();
		} else {
			say(2, flags[kTookBeetle302] ? 2 : nextLine(kSeenOracle302, 2));
			nameOracle();
		}
		break;
	case kTempleBat:
		say(4, nextLine(kUsedBatWithOracle302, 2));
		break;
	case kTopHat:
		say(5, 0);
		break;
	case kMagicWand:
		say(6, 0);
		break;
	case kBeetle:
		say(7, 0);
		break;
	case kBookOfTheDead:
		say(8, 0);
		break;
	default:
		if (flags[kTookBeetle302])
			say(9, 8);
		else if (flags[kGaveEverything302])
			say(9, 7);
		else
			giveToOracle(item);
		break;
	}
}

void NextBigThingEngine::talkToOracle() {
	byte *flags = _state.flags;
	if (flags[kGaveEverything302] && !flags[kTookBeetle302]) {
		if (flags[kPostponedExam302] == 1) {
			say(97, 5);
			flags[kPostponedExam302] = 2;
		}
		goToOracle();
		_musics[kTempleMusic].leave();
		say(97, 6);
		takeTest();
		return;
	}
	goToOracle();
	if (!flags[kTookBeetle302])
		say(90, 15);
	_actors[kOracle].set(1);
	waitForActor(kOracle, 2);
	showOracle(kFaceView);
	if (flags[kTookBeetle302]) {
		sayInterrupted(3, 0);
		say(3, 1 + nextLine(kFinalAnswers302, 2));
		nameOracle();
	} else {
		askOracle();
	}
	showOracle(kWholeRoom);
	_actors[kOracle].set(3);
	leaveOracle();
}

void NextBigThingEngine::giveToOracle(byte item) {
	// There is something written on each thing.
	static const struct {
		byte item;
		Flag given;
		byte line, hieroglyphs[4], pictures[4];
	} gifts[] = {
		{kCoin, kGaveCoin302, 3, {24}, {6}}, {kStaff, kGaveStaff302, 1, {27}, {8}},
		{kEmergencySign, kGaveEmergencySign302, 1, {23}, {7}}, {kDagger, kGaveDagger302, 1, {20}, {1}},
		{kPyramid, kGavePyramid302, 2, {26, 21, 25, 22}, {2, 3, 4, 5}}
	};
	byte *flags = _state.flags;
	for (const auto &gift : gifts) {
		if (gift.item != item)
			continue;
		if (flags[gift.given]) {
			say(9, item == kPyramid ? 6 : 5);
			nameOracle();
			return;
		}
		walkToSpot(kOracleSpot);
		goToOracle();
		showOracle(kBoardView);
		uint place = countHieroglyphs();
		if (!place)
			playMovie("VC09");
		say(9, 0);
		for (uint i = 0; i < ARRAYSIZE(gift.hieroglyphs) && gift.hieroglyphs[i]; ++i) {
			_sceneValues[kGift] = gift.pictures[i];
			placeHieroglyph(place++, gift.hieroglyphs[i]);
			wait(500);
		}
		say(9, gift.line);
		if (item == kCoin)
			say(9, 4);
		flags[gift.given] = 1;
	}
	_held = 0;
	if (countHieroglyphs() == kPlaces) {
		flags[kGaveEverything302] = flags[kPostponedExam302] = 1;
		showGoal(20, TextStore::textId(_room.id, 98, 0));
		say(97, 0);
		say(98, 1);
		say(97, 1);
		_musics[kTempleMusic].leave();
		say(98, 2);
		takeTest();
	} else {
		showOracle(kWholeRoom);
		leaveOracle();
		nameOracle();
	}
}

void NextBigThingEngine::placeHieroglyph(uint place, byte hieroglyph) {
	_state.flags[kHieroglyph302 + place] = hieroglyph;
	_sceneValues[kFallingPlace] = place;
	for (uint frame = 1; running() && frame <= 4; ++frame) {
		_sceneValues[kFallingFrame] = frame;
		if (frame == 2)
			playEffect(40, (2 + place) / 10.0f, 0.7f);
		wait(kFrameTime);
	}
}

void NextBigThingEngine::takeTest() {
	// Six hieroglyphs come, with six names: only one of them has its own. The player has to find it five times.
	byte *flags = _state.flags, &answers = flags[kRightAnswers302];
	answers = 0;
	_inConversation = true;
	bool right = true;
	while (running() && right && answers < 5) {
		playTheme(15, kMusicVolume, 0, 0, kCharacterMusic);
		say(98, 10 + answers);
		showOracle(kBoardView);
		Common::fill(flags + kHieroglyph302, flags + kHieroglyph302 + kPlaces, 0);
		byte hieroglyphs[] = {20, 22, 24, 25, 23, 27, 21, 26};
		// The last two are not there, and their names take two other places. These two are too much like each other.
		const byte *missing = hieroglyphs + kTestPlaces;
		do {
			for (uint i = kPlaces - 1; answers < 4 && i; --i)
				SWAP(hieroglyphs[i], hieroglyphs[_random.getRandomNumber(i)]);
		} while (answers < 4 && missing[0] + missing[1] == 21 + 26 && (missing[0] == 21 || missing[0] == 26));
		byte names[kTestPlaces];
		const uint place = _random.getRandomNumber(kTestPlaces - 1);
		Common::copy(hieroglyphs, hieroglyphs + kTestPlaces, names);
		names[place] = missing[0];
		names[(place + kTestPlaces - 1) % kTestPlaces] = missing[1];
		_dialogue.clear();
		for (uint i = 0; i < kTestPlaces; ++i) {
			placeHieroglyph(i, hieroglyphs[i]);
			_dialogue.setOption(0, i, true, 0, 96, i == place ? hieroglyphs[i] : names[(i + 2) % kTestPlaces], 0, 0, true, true);
		}
		const int option = choose();
		if (option < 0) {
			answers = 0;
			break;
		}
		say(97, _dialogue.option(option).variant);
		right = option == (int)place;
		_musics[kCharacterMusic].fadeOut(200);
		playMusic(3, right ? 16 : 17, 1);
		if (right) {
			say(98, 50 + answers++);
			if (answers == 4)
				say(97, 53);
		} else {
			say(98, 40 + flags[kFailedExams302]);
			if (flags[kFailedExams302] % 2)
				say(97, 45);
			flags[kFailedExams302] = (flags[kFailedExams302] + 1) % 6;
		}
	}
	if (answers == 5 && running())
		winBeetle();
	_inConversation = false;
	resumeMusic(kTempleMusic, kMusicVolume);
	showOracle(kWholeRoom);
	leaveOracle();
	nameOracle();
	if (answers == 5) {
		walkToSpot(kExitSpot);
		enter(kCourtyard, 8);
	}
}

void NextBigThingEngine::winBeetle() {
	showGoal(21, TextStore::textId(_room.id, 97, 54));
	say(98, 55);
	playTheme(5, 1, 2500, kAnywhere, kCharacterMusic);
	say(97, 55);
	say(98, 56);
	playMovie("VC10");
	playMovie("VC11");
	addItem(kBeetle);
	showItem(kBeetle, 97, 60, -1, -1, _room.id);
	_state.flags[kTookBeetle302] = 1;
	_state.flags[kOraclePose302] = 3;
	showOracle(kFaceView);
	_actors[kOracle].set(2);
	say(98, 60);
	for (uint i = 1; i <= 6; ++i) {
		say(97, 60 + i);
		say(98, 60 + i);
		if (i < 4)
			wait(i < 3 ? 2000 : 1000);
	}
	say(97, 67);
}

void NextBigThingEngine::askOracle() {
	setUpOracleDialogue();
	_inConversation = true;
	while (running()) {
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0) {
			say(92, 40);
			say(93, 40);
			break;
		}
		// What one reads is shorter than what Dan says. The last option of each menu is the same.
		const Dialogue::Option chosen = _dialogue.option(option);
		sayInterrupted(chosen.row, chosen.variant + (option != 19), 200);
		if (option != 19 && menu * 100 + option != 1)
			say(chosen.row + 1, chosen.variant + 1);
		oracleReply(menu, option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
}

void NextBigThingEngine::fishbowlAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kUse) {
			say(11, flags[kUsedFishbowl302] < 2 ? flags[kUsedFishbowl302]++ : _random.getRandomNumber(99) < 25);
		} else if (!flags[kAsked302_94_34]) {
			say(10, nextLine(kSeenFishbowl302, 2));
		} else if (flags[kSeenFishbowl302] < 4) {
			flags[kSeenFishbowl302] = MAX<byte>(3, flags[kSeenFishbowl302] + 1);
			say(10, flags[kSeenFishbowl302] - 1);
		} else {
			say(10, _random.getRandomNumber(99) < 25 ? 2 : 3);
		}
		break;
	case kMagicWand:
		say(13, 0);
		break;
	case kBeetle:
		say(14, 0);
		break;
	default:
		say(12, flags[kUsedThingsWithFishbowl302] < 2 ? flags[kUsedThingsWithFishbowl302]++ : _random.getRandomNumber(99) < 25);
		break;
	}
}

void NextBigThingEngine::emergencyExitAction(byte item) {
	// Some lines are for the whole game.
	static const byte others[] = {52, 54, 56};
	const uint roll = _random.getRandomNumber(4);
	if (!item)
		say(15, nextLine(kWentToEmergencyExit302, 3));
	else if (roll < 2)
		say(16, roll);
	else
		speak(TextStore::textId(0, others[roll - 2], 0));
}

void NextBigThingEngine::emergencySignAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(17, nextLine(kSeenEmergencySign302, 2));
		} else {
			// The first time Dan wants to know whether it moves.
			const bool first = !flags[kUsedEmergencySign302];
			if (first && flags[kSeenEmergencySign302] < 2)
				say(17, 1);
			if (first || _random.getRandomNumber(99) < 25) {
				walkToSpot(kSignSpot);
				animate(kTouchSignChunk, 1, 7);
				playEffect(42, 0.78f);
				animate(kTouchSignChunk, 8, 29);
			}
			flags[kUsedEmergencySign302] = 1;
			say(18, 0);
		}
		break;
	case kDagger:
		animate(kTakeSignChunk, 1, 13);
		playEffect(41, 0.78f);
		animate(kTakeSignChunk, 14, 26);
		flags[kTookEmergencySign302] = 1;
		updateOraclesRoom();
		addItem(kEmergencySign);
		showItem(kEmergencySign, 19, 0, -1, -1, _room.id);
		break;
	case kMagicWand:
		say(20, 0);
		break;
	default:
		say(21, 0);
		break;
	}
}

void NextBigThingEngine::statueAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(28, flags[kSeenStatue302] < 3 ? flags[kSeenStatue302]++ : 1 + _random.getRandomBit());
			updateOraclesRoom();
		} else {
			say(29, !flags[kSeenStatue302] ? 0 : _random.getRandomBit());
		}
		break;
	default:
		say(30, 0);
		break;
	}
}

void NextBigThingEngine::setUpOracleDialogue() {
	const byte *flags = _state.flags;
	_dialogue.clear();
	_dialogue.setOption(0, 0, false, 0, 92, 0, 0, 0, true, true);
	_dialogue.setOption(0, 1, false, 0, 92, 3, 0, 0, true, true);
	_dialogue.setOption(0, 2, false, 0, 92, 20, 0, 0, true, true);
	_dialogue.setOption(0, 3, false, 0, 92, 22, 0, 0, true, true);
	if (!countHieroglyphs())
		_dialogue.showOption(0, 0);
	else if (!flags[kGaveEverything302])
		_dialogue.showOption(0, 1);
	else if (!flags[kTookBeetle302])
		_dialogue.showOption(0, 3);
	_dialogue.setOption(0, 4, true, 0, 92, 30, 0, 0, true, true);
	_dialogue.setOption(0, 5, true, 1, 92, 32, 0, 0, true, true);
	_dialogue.setOption(0, 6, true, 2, 92, 34, 0, 0, true, true);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 40, 0, 0, true, true);
	_dialogue.setOption(1, 0, true, 1, 94, 0, 0, 0, true, true);
	_dialogue.setOption(1, 1, true, 1, 94, 2, 0, 0, true, true);
	_dialogue.setOption(1, 2, false, 1, 94, 10, 0, 0, true, true);
	if (flags[kOpenedSarcophagus304])
		_dialogue.showOption(1, 2);
	_dialogue.setOption(1, 3, true, 1, 94, 14, 0, 0, true, true);
	_dialogue.setOption(1, 19, true, 0, 94, 18, 0, 0, true, true);
	_dialogue.setOption(2, 0, true, 2, 94, 30, 0, 0, true, true);
	_dialogue.setOption(2, 1, true, 2, 94, 32, 0, 0, true, true);
	_dialogue.setOption(2, 2, true, 2, 94, 34, 0, 0, true, true);
	_dialogue.setOption(2, 3, false, 2, 94, 40, 0, 0, true, true);
	_dialogue.setOption(2, 4, false, 2, 94, 44, 0, 0, true, true);
	if (flags[kAsked301_94_1])
		_dialogue.showOption(2, 4);
	_dialogue.setOption(2, 19, true, 0, 94, 46, 0, 0, true, true);
}

void NextBigThingEngine::oracleReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 0:
		say(92, 2);
		say(93, 2);
		break;
	case 1:
		// He counts them.
		say(93, countHieroglyphs() < 7 ? 3 + countHieroglyphs() : 10);
		if (countHieroglyphs() == 7) {
			say(92, 11);
			say(93, 11);
		}
		_dialogue.showOption(0, 2);
		break;
	case 3:
		say(92, 24);
		break;
	case 101:
		say(94, 4);
		say(95, 4);
		say(94, 5);
		break;
	case 102:
		say(94, 12);
		say(95, 12);
		say(94, 13);
		say(95, 13);
		break;
	case 103:
		say(94, 16);
		say(95, 16);
		say(94, 17);
		break;
	case 202:
		flags[kAsked302_94_34] = 1;
		_dialogue.showOption(2, 3);
		break;
	case 203:
		sayInterrupted(94, 42, 200);
		say(95, 42);
		say(94, 43);
		break;
	case 19:
		say(93, 40);
		break;
	case 119:
		say(95, 19);
		break;
	case 219:
		say(95, 47);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
