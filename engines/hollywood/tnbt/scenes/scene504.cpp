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
	kClockChunk = 4, kElevatorChunk, kTakeBearChunk, kNoHipFlaskChunk, kTakeHipFlaskChunk, kTakeJuicerChunk, kArmandoChunk,
	kLizChunk, kNoJuicerChunk, kNoBearChunk
};
enum {
	kElevatorSpot = 1, kJuicerSpot, kHipFlaskSpot, kBearSpot, kIceBucketSpot, kArmandoSpot, kClockSpot, kPriceListSpot,
	kBarSpot, kOrchestraSpot
};
enum { kArmandoListens };
enum { kArmando };
enum { kArmandoReads, kArmandoLooksUp = 3, kArmandoTalks, kArmandoLooksDown };
// Liz bends to Armando, and she has a frame where she shows him her card.
enum { kLizShowsCard = 26, kLizGivesCard = 45, kLizBends = 8 };
enum { kArmandoSpeaker = 33 };
// The pieces of the orchestra: a tango, and then the other dances in the order of the menu. The last one is silence.
enum { kTango = 15, kNoPiece = 21 };

void NextBigThingEngine::enterBallroom() {
	static const AnimationState armandoStates[] = {{0, 0, 0}, {1, 14, 0}, {15, 34, 0}, {41, 45, 4}, {46, 46, 4}, {45, 41, 0}};
	setUpElevator();
	_actors[kArmando].setStates(armandoStates);
	_map.change(RoomMap::kZone, 3, 0);
	updateBallroom();
}

void NextBigThingEngine::updateBallroom() {
	// Until the orchestra has learned the tango Liz can only try with its instruments, once Armando has seen her card.
	const byte *flags = _state.flags;
	_room.hotspots[kOrchestraSpot].verbs = flags[kShownDanceCard504] && !flags[kTunedOrchestra504] ? 1 : 2;
	if (flags[kTookJuicer504])
		_map.change(RoomMap::kHotspot, kJuicerSpot, 0);
	if (flags[kTookHipFlask504])
		_map.change(RoomMap::kHotspot, kHipFlaskSpot, 0);
	if (flags[kTookTeddyBear504])
		_map.change(RoomMap::kHotspot, kBearSpot, kIceBucketSpot);
	if (flags[kSeenPriceList504])
		_room.hotspots[kPriceListSpot].approaches[kLook] = RoomInfo::kTurn;
}

bool NextBigThingEngine::playBallroomEntrance(uint way, bool atOnce) {
	byte *flags = _state.flags;
	const RoomInfo::Hotspot &orchestra = _room.hotspots[kOrchestraSpot];
	if (way == 2 && flags[kTunedOrchestra504] != 1) {
		placePlayer(orchestra.walkPoint, 1);
	} else if (way == 2) {
		finishDance();
	} else if (way == 3) {
		showDanceCard();
	} else {
		comeFromElevator(atOnce);
		if (!flags[kVisitedRoom504]) {
			say(0, 0);
			turnPlayer(facingSpot(kOrchestraSpot));
			say(0, 1);
			walkToSpot(kArmandoSpot);
			flags[kVisitedRoom504] = 1;
			talkToArmando();
		}
	}
	return true;
}

void NextBigThingEngine::finishDance() {
	placePlayer(_room.hotspots[kArmandoSpot].walkPoint, 7);
	_actors[kArmando].set(kArmandoTalks);
	_sceneValues[kArmandoListens] = 1;
	_state.flags[kTunedOrchestra504] = 2;
	if (_state.flags[kWentToMouth503]) {
		// Now Liz has both halves of the last button.
		speak(TextStore::textId(kJungle, 90, 0));
		enter(kElevatorPanel, 2);
		return;
	}
	take(kThirdButton, 3, 5, kCrocodile);
	say(62, 41);
	say(63, 42);
	_sceneValues[kArmandoListens] = 0;
}

void NextBigThingEngine::showDanceCard() {
	placePlayer(_room.hotspots[kArmandoSpot].walkPoint, 7);
	_actors[kArmando].set(kArmandoTalks);
	_sceneValues[kArmandoListens] = 1;
	hold(kLizChunk, kLizShowsCard, -1, true);
	say(0, 10);
	say(0, 11);
	// They say the same words together.
	sayTogether(0, 12, 0, 13);
	for (uint i = 14; i <= 16; ++i)
		say(0, i);
	animate(kLizChunk, kLizGivesCard, 57);
	hold(kLizChunk, kLizBends, -1, true);
	for (uint i = 17; i <= 20; ++i)
		say(0, i);
	_sceneValues[kArmandoListens] = 0;
	endGesture();
	_state.flags[kShownDanceCard504] = 1;
	updateBallroom();
}

void NextBigThingEngine::drawBallroom() {
	const byte *flags = _state.flags;
	const Actor &armando = _actors[kArmando];
	const bool talks = _speaking && _speaker == kArmandoSpeaker;
	if (flags[kTookHipFlask504])
		drawAnimation(kNoHipFlaskChunk, 0);
	if (flags[kTookJuicer504])
		drawAnimation(kNoJuicerChunk, 0);
	if (flags[kTookTeddyBear504])
		drawAnimation(kNoBearChunk, 0);
	drawAnimation(kClockChunk, _time / kFrameTime % 145);
	drawAnimation(kArmandoChunk, armando.frame() + (armando.state() == kArmandoTalks ? face(talks) : 0));
	drawActor(1);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawActor(0);
}

void NextBigThingEngine::advanceBallroom() {
	Actor &armando = _actors[kArmando];
	const bool listens = _sceneValues[kArmandoListens];
	advanceElevator();
	switch (armando.state()) {
	case kArmandoReads:
		// Now and then he turns some pages.
		if (listens)
			armando.set(kArmandoLooksUp);
		else if (!_random.getRandomNumber(39))
			armando.set(1 + _random.getRandomBit());
		break;
	case 1:
	case 2:
		if (armando.isAtEnd() && !listens && !_random.getRandomNumber(2))
			armando.set(armando.state());
		else
			armando.advance();
		break;
	case kArmandoTalks:
		if (!listens)
			armando.set(kArmandoLooksDown);
		break;
	default:
		armando.advance();
		if (armando.state() == kArmandoLooksUp && armando.frame() == 43)
			playEffect(85, 0.47f);
		break;
	}
}

void NextBigThingEngine::dreamBallroomAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kElevatorSpot:
		takeElevator();
		break;
	case kJuicerSpot:
		if (verb == kLook) {
			say(2, 0);
		} else {
			animate(kTakeJuicerChunk, 1, 5);
			playStep(0.4f);
			animate(kTakeJuicerChunk, 6, 7);
			flags[kTookJuicer504] = 1;
			updateBallroom();
			take(kJuicer, 3, 0);
		}
		break;
	case kHipFlaskSpot:
		if (verb == kLook) {
			say(4, 0);
		} else {
			animate(kTakeHipFlaskChunk, 1, 3);
			playStep(0.32f, -1, true);
			animate(kTakeHipFlaskChunk, 4, 8);
			flags[kTookHipFlask504] = 1;
			updateBallroom();
			take(kDreamHipFlask, 5, 0);
		}
		break;
	case kBearSpot:
		if (verb == kLook) {
			say(6, 0);
		} else {
			animate(kTakeBearChunk, 1, 7);
			flags[kTookTeddyBear504] = 1;
			updateBallroom();
			take(kTeddyBear, 7, 0);
		}
		break;
	case kIceBucketSpot:
		iceBucketAction(verb, item);
		break;
	case kArmandoSpot:
		armandoAction(verb, item);
		break;
	case kClockSpot:
		if (item)
			say(item == kSewingKit ? 24 : 25, 0);
		else if (verb == kLook)
			say(22, nextLine(kSeenClock504, 3));
		else
			say(23, nextLine(kUsedClock504, 3));
		break;
	case kPriceListSpot:
		if (verb == kLook) {
			say(26, nextLine(kSeenPriceList504, 3));
			updateBallroom();
		} else {
			say(27, nextLine(kUsedPriceList504, 2));
		}
		break;
	case kBarSpot:
		if (item == kDreamHipFlask) {
			say(30, 0);
		} else if (item) {
			say(31, nextLine(kUsedItemWithBar504, 3));
		} else if (verb == kLook) {
			say(28, nextLine(kSeenBar504, 3));
		} else if (flags[kUsedBar504]) {
			say(29, _random.getRandomNumber(3));
		} else {
			flags[kUsedBar504] = 1;
			for (uint i = 0; i < 4; ++i) {
				if (i)
					wait(160);
				say(29, i);
			}
		}
		break;
	case kOrchestraSpot:
		orchestraAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::iceBucketAction(Verb verb, byte item) {
	byte &seen = _state.flags[kSeenIceBucket504];
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			// The first two thoughts go on for a second line.
			const bool longer = seen < 2;
			const uint thought = nextLine(kSeenIceBucket504, 3);
			say(8, thought * 2);
			if (longer) {
				wait(160);
				say(8, thought * 2 + 1);
			}
		} else {
			say(9, nextLine(kUsedIceBucket504, 2));
		}
		break;
	case kTeddyBear:
		say(10, 0);
		break;
	case kShowerhead:
		say(11, 0);
		break;
	case kDreamHipFlask:
		say(12, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::armandoAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(13, nextLine(kSeenArmando504, 3));
		else
			talkToArmando();
		break;
	case kShowerhead:
		say(15, 0);
		break;
	case kDreamHipFlask:
		say(16, 0);
		break;
	case kDreamNotebook:
		say(17, 0);
		break;
	case kTeddyBear:
		say(18, 0);
		break;
	case kHelmet:
		say(19, 0);
		break;
	case kPaint:
		say(20, 0);
		break;
	case kCourage:
		say(21, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::orchestraAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kTalk) {
			talkToOrchestra();
		} else if (verb == kUse) {
			_musics[kOrchestraMusic].fadeOut(500);
			enter(kFlowerpot, 1);
		} else if (!flags[kShownDanceCard504]) {
			say(32, nextLine(kSeenOrchestra504, 2));
		} else if (!flags[kTunedOrchestra504]) {
			say(32, 2 + nextLine(kSeenSilentOrchestra504, 2));
		} else {
			const uint line = _random.getRandomNumber(2);
			say(32, !flags[kSeenTunedOrchestra504] || line == 2 ? 4 : line);
			flags[kSeenTunedOrchestra504] = 1;
		}
		break;
	case kSewingKit:
		say(35, 0);
		break;
	case kShowerhead:
		say(36, 0);
		break;
	case kDanceCard:
		say(37, 0);
		break;
	case kDreamHipFlask:
		say(38, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToArmando() {
	byte &talked = _state.flags[kTalkedToArmando504];
	startGesture(kLizChunk, kLizBends);
	say(90, talked ? 20 : 0);
	_sceneValues[kArmandoListens] = 1;
	waitForActor(kArmando, kArmandoTalks);
	if (talked) {
		say(91, 20);
	} else {
		say(91, 0);
		for (uint i = 1; i < 4; ++i) {
			say(90, i);
			say(91, i);
		}
		for (uint i = 4; i <= 6; ++i) {
			if (i > 4)
				wait(160);
			say(90, i);
		}
		say(91, 6);
		for (uint i = 10; i <= 12; ++i) {
			say(90, i);
			say(91, i);
		}
		talked = 1;
	}
	setUpArmandoDialogue();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 20);
			say(93, 20);
			break;
		}
		armandoReply(option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	_sceneValues[kArmandoListens] = 0;
	endGesture();
}

void NextBigThingEngine::setUpArmandoDialogue() {
	const byte *flags = _state.flags, asked = flags[kAsked504_92_10];
	const bool tuned = flags[kTunedOrchestra504], shown = flags[kShownDanceCard504];
	_dialogue.clear();
	_dialogue.setOption(0, 0, !shown, 0, 92, 0, 93, 0);
	_dialogue.setOption(0, 1, shown && !tuned, 0, 92, 1, 93, 1);
	_dialogue.setOption(0, 2, tuned, 0, 92, 2, 93, 2);
	// The dance card, and then the tango.
	const uint step = !flags[kFoundCardTree503] ? 0 : !flags[kTookDanceCard503] ? 1 : !tuned ? 2 : 3;
	_dialogue.setOption(0, 3 + step, true, 0, 92, 5 + step, 93, 5 + step);
	const bool second = asked == 1 || (asked == 2 && _random.getRandomBit());
	_dialogue.setOption(0, 7, !tuned && !second, 0, 92, 10, 93, 10);
	_dialogue.setOption(0, 8, !tuned && second, 0, 92, 12, 93, 12);
	_dialogue.setOption(0, 9, tuned, 0, 92, 14, 93, 14);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 20, 93, 20);
}

void NextBigThingEngine::armandoReply(uint option) {
	byte &asked = _state.flags[kAsked504_92_10];
	switch (option) {
	case 7:
		asked = MAX<byte>(asked, 1);
		say(92, 11);
		break;
	case 8:
		asked = 2;
		say(92, 13);
		break;
	case 9:
		_musics[kOrchestraMusic].leave();
		playMovie("VE07");
		resumeMusic(kOrchestraMusic, kMusicVolume);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToOrchestra() {
	byte &piece = _state.flags[kOrchestraPiece504];
	say(50, nextLine(kTalkedToOrchestra504, 4));
	if (piece >= kTango && piece < kNoPiece && _musics[kOrchestraMusic].isPlaying()) {
		// They stop all of a sudden.
		playMusic(kMomentMusic, 21 + _random.getRandomNumber(2), kMusicVolume);
		wait(300);
		_musics[kOrchestraMusic].stop();
	}
	piece = kNoPiece;
	wait(500);
	playEffect(24 + _random.getRandomBit());

	// Liz can ask for five dances. When they know the tango too the menu has no room for one of the others.
	const bool tango = _state.flags[kTunedOrchestra504];
	_dialogue.clear();
	for (uint i = 0; i <= 5; ++i)
		_dialogue.setOption(0, i, i || tango, Dialogue::kEnd, 51, i, 52, i, true, true);
	if (tango)
		_dialogue.hideOption(0, 1 + _random.getRandomNumber(4));
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 51, 6, 52, 6, true, true);
	const int option = choose();
	if (option < 0) {
		say(52, 6);
		return;
	}
	if (option <= 5)
		playOrchestra(kTango + option);
	say(50, 10);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
