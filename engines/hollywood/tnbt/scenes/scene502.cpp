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
	kMobileChunk = 5, kSpencerChunk, kElevatorChunk, kShowerheadChunk, kTakeHelmetChunk, kTakeShowerheadChunk, kFaucetChunk,
	kTurnFaucetChunk, kSafeChunk, kUseSafeChunk, kWaterChunk, kNoHelmetChunk
};
enum {
	kElevatorSpot = 1, kSafeSpot, kPaintingSpot, kBogeymanSpot, kShowerheadSpot, kFaucetSpot, kBrokenFaucetSpot, kBathtubSpot,
	kMobileSpot, kHelmetSpot
};
enum { kWaterStart };
enum { kSpencerSpeaker = 32 };
enum { kWaterTime = 40, kWaterLength = 121 };

void NextBigThingEngine::enterBathroom() {
	setUpElevator();
	_map.change(RoomMap::kZone, 3, 0);
	updateBathroom();
}

void NextBigThingEngine::updateBathroom() {
	const byte *flags = _state.flags;
	RoomInfo::Hotspot *spots = _room.hotspots;
	// Once Spencer has spoken Liz can talk to him.
	if (flags[kUsedSafe502]) {
		spots[kPaintingSpot].nameVariant = flags[kUsedPaintWithQueenie505] ? 2 : 1;
		spots[kPaintingSpot].verbs = 2;
	}
	if (flags[kUsedSafe502] > 3)
		spots[kSafeSpot].approaches[kUse] = RoomInfo::kTurn;
	if (flags[kTookHelmet502])
		spots[kBogeymanSpot].approaches[kUse] = RoomInfo::kTurn;
	_map.change(RoomMap::kHotspot, kHelmetSpot, flags[kTookHelmet502] ? 0 : kBogeymanSpot);
	if (flags[kTookShowerhead502])
		_map.change(RoomMap::kHotspot, kShowerheadSpot, 0);
}

bool NextBigThingEngine::playBathroomEntrance(uint way, bool atOnce) {
	if (way != 2) {
		comeFromElevator(atOnce);
		return true;
	}
	// Queenie has painted a body for Spencer, and he tells the combination.
	playMovie("VE15", false, 1, 416);
	placePlayer(_room.hotspots[kPaintingSpot].walkPoint, _room.hotspots[kPaintingSpot].facing);
	for (uint i = 10; i <= 17; ++i)
		say(0, i);
	leavePaintingTheme();
	showGoal(27, TextStore::textId(_room.id, 0, 20));
	walkInView(_room.hotspots[kSafeSpot].walkPoint, 7);
	turnSafeDial();
	animate(kUseSafeChunk, 11, 15);
	playStep(0.15f);
	animate(kUseSafeChunk, 16, 27);
	placePlayer(_room.hotspots[kSafeSpot].walkPoint, _room.hotspots[kSafeSpot].facing);
	take(kCourage, 0, 30);
	say(0, 31);
	return true;
}

void NextBigThingEngine::drawBathroom() {
	const byte *flags = _state.flags;
	const bool talks = _speaking && _speaker == kSpencerSpeaker;
	const uint water = _sceneValues[kWaterStart] ? (_time - _sceneValues[kWaterStart]) / kWaterTime : (uint)kWaterLength;
	if (flags[kTookHelmet502])
		drawAnimation(kNoHelmetChunk, 0);
	drawActor(1);
	drawAnimation(kMobileChunk, _time / kFrameTime % 30);
	// At first he has his head in his hands.
	drawAnimation(kSpencerChunk, (flags[kUsedPaintWithQueenie505] ? 18 : 0) + face(talks));
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawAnimation(kSafeChunk, _animation == kUseSafeChunk && _frame > 10 ? _frame - 10 : 0);
	// The showerhead comes off in the hands of Liz.
	const bool unscrews = _animation == kTakeShowerheadChunk && _frame > 5;
	if (unscrews)
		drawAnimation(kShowerheadChunk, _frame - 6);
	drawActor(0);
	if (!flags[kTookShowerhead502] && !unscrews)
		drawAnimation(kShowerheadChunk, 0);
	drawAnimation(kFaucetChunk, _animation == kTurnFaucetChunk && _frame > 4 ? _frame - 4 : 0);
	if (water < kWaterLength)
		drawAnimation(kWaterChunk, water);
}

void NextBigThingEngine::bathroomAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kElevatorSpot:
		takeElevator();
		break;
	case kSafeSpot:
		bathroomSafeAction(verb, item);
		break;
	case kPaintingSpot:
		bathroomPaintingAction(verb, item);
		break;
	case kBogeymanSpot:
		bogeymanAction(verb, item);
		break;
	case kShowerheadSpot:
		if (verb == kLook) {
			say(18, 0);
			break;
		}
		if (!flags[kUsedFaucet502]) {
			say(19, 0);
			turnFaucet(true);
			say(19, 1);
			wait(160);
			say(19, 2);
		}
		animate(kTakeShowerheadChunk, 1, 9);
		playEffect(72, 0.73f);
		animate(kTakeShowerheadChunk, 10, 16);
		playEffect(73, 0.73f);
		animate(kTakeShowerheadChunk, 17, 19);
		flags[kTookShowerhead502] = 1;
		updateBathroom();
		take(kShowerhead, 19, 3);
		break;
	case kFaucetSpot:
		faucetAction(verb);
		break;
	case kBrokenFaucetSpot:
		brokenFaucetAction(verb, item);
		break;
	case kBathtubSpot:
		bathtubAction(verb, item);
		break;
	case kMobileSpot:
		if (item)
			say(30, 0);
		else if (verb == kLook)
			say(28, nextLine(kSeenMobile502, 2));
		else
			say(29, nextLine(kUsedMobile502, 2));
		break;
	default:
		break;
	}
}

void NextBigThingEngine::bathroomSafeAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenSafe502], &tries = flags[kUsedSafe502];
	const bool opened = flags[kUsedPaintWithQueenie505];
	if (item) {
		if (item == kShowerhead)
			say(5, nextLine(kUsedShowerheadWithSafe502, 2));
		else if (opened)
			refuse();
		else
			say(item == kSewingKit ? 4 : 6, 0);
	} else if (verb == kLook) {
		if (opened) {
			say(2, 4);
		} else if (!seen) {
			say(2, 0);
			wait(160);
			say(2, 1);
			seen = 1;
		} else {
			const uint line = seen < 3 ? ++seen : _random.getRandomNumber(2);
			say(2, line == 1 ? 3 : line);
		}
	} else if (opened) {
		say(3, 40);
	} else if (!tries) {
		meetSpencer();
	} else {
		if (tries < 4) {
			trySafe();
			++tries;
			say(3, 28 + tries);
		} else {
			say(3, 30 + _random.getRandomNumber(2));
		}
		updateBathroom();
	}
}

void NextBigThingEngine::turnSafeDial() {
	animate(kUseSafeChunk, 1, 3);
	playStep(0.13f, -1, true);
	animate(kUseSafeChunk, 4, 10);
	hold(kUseSafeChunk, 10);
	turnDial(74, 1, 0);
}

void NextBigThingEngine::trySafe() {
	turnSafeDial();
	animate(kUseSafeChunk, 9, 2);
	playStep(0.15f);
	animate(kUseSafeChunk, 1, 0);
	placePlayer(_room.hotspots[kSafeSpot].walkPoint, _room.hotspots[kSafeSpot].facing);
}

void NextBigThingEngine::meetSpencer() {
	// The painting knows the combination, but Liz has never done anything for him.
	say(3, 0);
	trySafe();
	playTheme(0, 0.45f, 3000, 0, kPaintingMusic);
	say(3, 1);
	startLine(_texts.find(TextStore::textId(_room.id, 3, 2)));
	walkInView(_room.hotspots[kPaintingSpot].walkPoint, 7);
	finishSpeech();
	for (uint i = 3; i <= 13; ++i) {
		if (i <= 6 || i >= 10)
			say(3, i);
	}
	leavePaintingTheme();
	_state.flags[kUsedSafe502] = 1;
	showGoal(27, TextStore::textId(_room.id, 3, 20));
	updateBathroom();
}

void NextBigThingEngine::bathroomPaintingAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const bool met = flags[kUsedSafe502], helped = flags[kUsedPaintWithQueenie505];
	if (item && !met) {
		say(9, 0);
		return;
	}
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(7, !met ? 0 : helped ? 3 : 1 + _random.getRandomBit());
		else if (verb == kUse)
			say(8, 0);
		else
			talkToSpencer();
		break;
	case kPaint:
		if (helped) {
			say(14, 4);
		} else {
			for (uint i = 0; i < 4; ++i)
				say(14, i);
		}
		break;
	case kSewingKit:
	case kDreamHipFlask: {
		const uint row = item == kSewingKit ? 10 : 13;
		if (helped) {
			refuse();
		} else {
			say(row, 0);
			say(row, 1);
		}
		break;
	}
	case kShowerhead:
	case kDanceCard: {
		const uint row = item == kShowerhead ? 11 : 12;
		say(row, 0);
		say(row, 1);
		break;
	}
	default:
		break;
	}
}

void NextBigThingEngine::bogeymanAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &uses = flags[kUsedBogeyman502];
	if (item) {
		const uint line = _random.getRandomNumber(2);
		if (line)
			say(17, line - 1);
		else
			inventoryLine(53, 3);
	} else if (verb == kLook) {
		say(15, nextLine(kSeenBogeyman502, 3));
	} else if (!flags[kTookHelmet502]) {
		say(16, 0);
		animate(kTakeHelmetChunk, 1, 7);
		flags[kTookHelmet502] = 1;
		updateBathroom();
		take(kHelmet, 16, 1);
	} else {
		say(16, uses == 0 || (uses > 1 && _random.getRandomBit()) ? 2 : 4);
		if (!uses && flags[kWentToMouth503]) {
			wait(160);
			say(16, 3);
		}
		uses = MIN(uses + 1, 2);
	}
}

void NextBigThingEngine::faucetAction(Verb verb) {
	byte *flags = _state.flags;
	byte &waterings = flags[kWateredCardTree502];
	if (verb == kLook) {
		const bool turned = flags[kUsedFaucet502] || waterings;
		say(20, !turned ? 0 : !flags[kSeenFaucet502] ? 1 : _random.getRandomBit());
		flags[kSeenFaucet502] = turned;
	} else if (!flags[kTookShowerhead502]) {
		const bool first = !flags[kUsedFaucet502];
		if (first)
			say(19, 0);
		turnFaucet(true);
		if (first)
			say(19, 1);
		flags[kUsedFaucet502] = 1;
	} else if (!flags[kUsedShowerheadWithCardTree503]) {
		say(21, 0);
	} else if (!waterings) {
		// The water comes out in another room.
		turnFaucet(false);
		_noises[0].fadeOut(500);
		_noises[1].fadeOut(500);
		playEffect(79, 0.77f);
		playMovie("VE06");
		playNoise(0, 56, 0.8f, 0.5f, 500);
		playNoise(1, 57, 0.8f, 0.5f, 500);
		closeFaucet();
		waterings = 1;
	} else {
		say(21, waterings < 3 ? waterings++ : 1 + _random.getRandomBit());
	}
}

void NextBigThingEngine::turnFaucet(bool water) {
	animate(kTurnFaucetChunk, 1, 6);
	if (water) {
		playEffect(78, 0.77f);
		_sceneValues[kWaterStart] = gameTime();
	}
	animate(kTurnFaucetChunk, 7, 7);
	playEffect(70, 0.7f);
	animate(kTurnFaucetChunk, 8, 13);
	playEffect(71, 0.7f);
	animate(kTurnFaucetChunk, 14, 23);
	hold(kTurnFaucetChunk, 23);
	if (water) {
		wait(1000);
		closeFaucet();
		while (running() && gameTime() - _sceneValues[kWaterStart] < kWaterLength * kWaterTime && !poll(false))
			tick();
		_sceneValues[kWaterStart] = 0;
	}
}

void NextBigThingEngine::closeFaucet() {
	animate(kTurnFaucetChunk, 22, 18);
	playEffect(71, 0.7f);
	animate(kTurnFaucetChunk, 17, 10);
	playEffect(70, 0.7f, 0.6f);
	animate(kTurnFaucetChunk, 9, 0);
}

void NextBigThingEngine::brokenFaucetAction(Verb verb, byte item) {
	byte &seen = _state.flags[kSeenBrokenFaucet502];
	if (item) {
		say(item == kSewingKit ? 23 : 24, 0);
	} else if (verb != kLook) {
		say(31, nextLine(kUsedBrokenFaucet502, 2));
	} else {
		say(22, seen < 2 ? seen : _random.getRandomBit());
		if (seen == 1) {
			wait(160);
			say(22, 2);
		}
		seen = MIN(seen + 1, 2);
	}
}

void NextBigThingEngine::bathtubAction(Verb verb, byte item) {
	byte &seen = _state.flags[kSeenBathtub502];
	if (item) {
		say(27, nextLine(kUsedItemWithBathtub502, 2));
	} else if (verb != kLook) {
		say(26, nextLine(kUsedBathtub502, 2));
	} else {
		say(25, seen < 3 ? MIN<uint>(seen, 1) : _random.getRandomBit());
		if (seen == 2) {
			wait(160);
			say(25, 2);
		}
		seen = MIN(seen + 1, 3);
	}
}

void NextBigThingEngine::talkToSpencer() {
	say(90, 0);
	playPaintingTheme();
	say(91, nextLine(kTalkedToSpencer502, 4));
	setUpSpencerDialogue();
	_inConversation = true;
	while (running()) {
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0) {
			say(92, 30);
			say(93, 30);
			break;
		}
		spencerReply(menu, option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	leavePaintingTheme();
}

void NextBigThingEngine::setUpSpencerDialogue() {
	const byte *flags = _state.flags;
	const bool helped = flags[kUsedPaintWithQueenie505];
	_dialogue.clear();
	// Liz asks for the combination in three ways, and then he does not let her finish.
	for (uint i = 0; i < 4; ++i)
		_dialogue.setOption(0, i, !helped && !i, 0, 92, i, 93, i, i < 3, i == 3);
	_dialogue.setOption(0, 4, helped, 0, 92, 10, 93, 10);
	_dialogue.setOption(0, 5, !helped, 0, 92, 11);
	_dialogue.setOption(0, 6, helped, 0, 92, 15, 93, 15);
	_dialogue.setOption(0, 7, !flags[kAsked502_92_20], 0, 92, 20, 93, 20);
	_dialogue.setOption(0, 8, flags[kAsked502_92_20], 1, 92, 21);
	// The first dance on her card is a tango, and the orchestra cannot play it.
	const bool tango = flags[kTookDanceCard503] && !flags[kTunedOrchestra504] && !flags[kAsked502_92_22];
	_dialogue.setOption(0, 9, tango, 0, 92, 22, 93, 22);
	static const byte farewells[] = {0, 1, 1, 2};
	const uint talks = flags[kLeftSpencer502], line = 30 + (talks < 3 ? talks : farewells[_random.getRandomNumber(3)]);
	_dialogue.setOption(0, 10, true, Dialogue::kEnd, 92, line, 93, line);

	for (uint i = 0; i < 4; ++i)
		_dialogue.setOption(1, i, true, 1, 94, i, 95, i);
	_dialogue.setOption(1, 19, true, 0, 94, 4);
}

void NextBigThingEngine::spencerReply(uint menu, uint option) {
	byte *flags = _state.flags;
	if (menu)
		return;
	switch (option) {
	case 0:
	case 1:
	case 2:
		_dialogue.showOption(0, option + 1);
		break;
	case 3:
		say(92, 4);
		say(93, 4);
		break;
	case 5:
		say(93, 11 + nextLine(kAsked502_92_11, 4));
		break;
	case 7:
		flags[kAsked502_92_20] = 1;
		break;
	case 9:
		say(92, 23);
		say(93, 23);
		flags[kAsked502_92_22] = 1;
		break;
	case 10:
		flags[kLeftSpencer502] = MIN(flags[kLeftSpencer502] + 1, 3);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
