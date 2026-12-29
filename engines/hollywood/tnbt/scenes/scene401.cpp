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
	kPortraitChunk = 6, kFitzArmchairChunk, kFitzChunk, kCartChunk, kSpeechChunk, kArmchairChunk, kSitDownChunk, kCookChunk,
	kFlamesChunk, kSafeChunk, kTurnDialChunk, kPrepareSafeChunk, kUsePipeChunk, kInHandsChunk, kTakeSpeechChunk
};
enum { kFitzSpot = 3, kPipeSpot, kSafeSpot, kCartSpot, kPortraitSpot, kTurnerSpot, kFireplaceSpot, kShelfSpot };
// These parts of the room belong to one of the hotspots, or to nobody.
enum { kMovedSafePart = 11, kSafePart, kPortraitPart, kSleepingPart, kFitzPart };
enum { kPipeInUse, kTimesLeft };
enum { kFitzActor, kCookActor };
enum { kFitzRests, kFitzSleeps = 7, kFitzTurns, kFitzTalks };
enum { kFitzSpeaker = 5, kCookSpeaker = 17 };
// The cart has been taken after some tries.
enum { kCartTaken = 10 };

void NextBigThingEngine::enterDiningRoom() {
	// FitzRandolph rests, smokes his pipe (1, 3, 4) or reads the speech (2, 5, 6), and in the end he sleeps. In the last two
	// states he turns to call the cook.
	static const AnimationState fitzStates[] = {
		{0, 0, kFitzRests}, {1, 11, 3}, {30, 43, 5}, {12, 22, 4}, {24, 28, kFitzRests}, {44, 53, 6}, {43, 30, kFitzRests},
		{120, 120, kFitzSleeps}, {62, 95, kFitzTalks}, {97, 97, kFitzTalks}
	};
	// The cook is away, comes, listens and goes.
	static const AnimationState cookStates[] = {{0, 0, 0}, {65, 99, 2}, {99, 99, 2}, {126, 148, 0}};
	_actors[kFitzActor].setStates(fitzStates);
	_actors[kCookActor].setStates(cookStates);
	_map.change(RoomMap::kZone, 1, 0);
	_map.change(RoomMap::kZone, 5, 0);
	_map.change(RoomMap::kZone, 6, 0);
	setFitz(_state.flags[kTookSpeech401] ? (uint)kFitzSleeps : _random.getRandomNumber(6));
	nameFitz();
}

void NextBigThingEngine::updateDiningRoom() {
	const byte *flags = _state.flags;
	const bool sleeps = flags[kTookSpeech401], moved = flags[kUsedDessertCartWithSafe401];
	// On the cart the safe is in front of the portrait.
	_map.change(RoomMap::kHotspot, kMovedSafePart, moved ? kSafeSpot : 0);
	_map.change(RoomMap::kHotspot, kSafePart, moved ? 0 : kSafeSpot);
	_map.change(RoomMap::kHotspot, kPortraitPart, moved ? kSafeSpot : kPortraitSpot);
	_map.change(RoomMap::kHotspot, kSleepingPart, sleeps ? kFitzSpot : 0);
	_map.change(RoomMap::kHotspot, kFitzPart, sleeps ? 0 : kFitzSpot);
	// The pipe is on the cart only while FitzRandolph rests.
	const byte cart = flags[kUsedCart401] == kCartTaken ? 0 : kCartSpot;
	_map.change(RoomMap::kHotspot, kCartSpot, cart);
	_map.change(RoomMap::kHotspot, kPipeSpot, _actors[kFitzActor].state() == kFitzRests ? (byte)kPipeSpot : cart);
	if (sleeps) {
		_room.hotspots[kFitzSpot].itemApproaches.erase(kSyringe);
		_room.hotspots[kFitzSpot].itemApproaches.erase(kDarts);
	}
	_room.hotspots[kPortraitSpot].nameVariant = flags[kAsked401_94_10];
	_room.hotspots[kTurnerSpot].nameVariant = flags[kSeenTurner401];
}

void NextBigThingEngine::nameFitz() {
	// Liz calls him in more and more ways. After she has seen the parakeet or the photograph the new name comes at once.
	const byte *flags = _state.flags;
	byte &name = _room.hotspots[kFitzSpot].nameVariant;
	if (flags[kTookSpeech401])
		name = 5 + (flags[kBadGuyLines401] < 2 ? flags[kBadGuyLines401] : _random.getRandomBit());
	else if (flags[kVisitedRoom405] && !flags[kSeenBadGuy401])
		name = 3;
	else if (flags[kSeenPhotograph406] && !flags[kRecognizedBadGuy401])
		name = 4;
	else
		name = _random.getRandomNumber(!flags[kVisitedRoom405] ? 2 : !flags[kSeenPhotograph406] ? 3 : 4);
}

bool NextBigThingEngine::playDiningRoomEntrance(uint way) {
	if (way != 4 && way != 5)
		return false;
	// After the talk Liz is still in the armchair.
	placePlayer(_room.hotspots[kFitzSpot].walkPoint, _room.hotspots[kFitzSpot].facing);
	if (way == 4) {
		callCook();
	} else {
		setFitz(kFitzRests);
		leaveArmchair();
	}
	return true;
}

void NextBigThingEngine::callCook() {
	hold(kSitDownChunk, 19);
	playTheme(13, 0.5f, 3000, kAnywhere);
	setFitz(kFitzTurns);
	waitForActor(kFitzActor, kFitzTalks);
	say(97, 10);
	playEffect(34, 0.25f);
	_actors[kCookActor].set(1);
	waitForActor(kCookActor, 2);
	say(96, 11);
	say(97, 11);
	sayInterrupted(96, 12, 600);
	say(97, 12);
	say(96, 13);
	playEffect(35, 0.25f);
	_actors[kCookActor].set(3);
	waitForActor(kCookActor, 0);
	leaveArmchair();
	walkInView(Common::Point(505, 755), 0xff, false);
	_state.flags[kVisitedRoom401_2] = 1;
	_musics[kThemeMusic].fadeOut(6000);
	enter(kLounge, 4);
}

void NextBigThingEngine::leaveArmchair() {
	animate(kSitDownChunk, 18, 18);
	playEffect(20, 0.41f);
	animate(kSitDownChunk, 17, 14);
	playStep(0.41f);
	animate(kSitDownChunk, 13, 6);
	playStep(0.38f);
	animate(kSitDownChunk, 5, 3);
	playStep(0.36f);
	animate(kSitDownChunk, 2, 0);
}

void NextBigThingEngine::drawDiningRoom() {
	const byte *flags = _state.flags;
	const Actor &fitz = _actors[kFitzActor], &cook = _actors[kCookActor];
	const uint frame = fitz.frame();
	const bool atSafe = _animation == kPrepareSafeChunk;
	drawActor(2);

	// The safe goes on the cart, then it gets the strap.
	uint safe = flags[kUsedStrapWithSafe401] ? 62 : flags[kUsedDessertCartWithSafe401] ? 61 : 0;
	if (!safe && atSafe && _frame > 7)
		safe = MIN<uint>(_frame, _frame < 25 ? 16 : 61);
	drawAnimation(kSafeChunk, safe);
	drawAnimation(kArmchairChunk, _animation == kSitDownChunk ? _frame : 0);
	// In her hands there is the parachute, that stays on the safe, or the strap.
	if (flags[kUsedParachuteWithSafe401] == 1)
		drawAnimation(kInHandsChunk, 94);
	else if (atSafe && _frame > 71 && (_frame < 95 || (_frame > 103 && _frame < 118)))
		drawAnimation(kInHandsChunk, _frame);
	if (cook.state())
		drawAnimation(kCookChunk, cook.frame() + (_speaking && _speaker == kCookSpeaker ? mouthFrame() : 0));
	drawActor(1);

	// His armchair turns with him.
	const bool turned = fitz.state() >= kFitzTurns;
	drawAnimation(kFitzArmchairChunk, turned ? CLIP<uint>(frame, 70, 85) : flags[kTookSpeech401] ? 120 : 54);
	if (flags[kUsedCart401] != kCartTaken)
		drawAnimation(kCartChunk, 0);
	// The speech is on the cart, or in his hand.
	if (!flags[kTookSpeech401] || _animation == kTakeSpeechChunk)
		drawAnimation(kSpeechChunk, frame > 39 && frame < 54 ? frame : 39);
	drawAnimation(kFlamesChunk, _time / kFrameTime % 37);
	drawActor(0);
	if (fitz.state() == kFitzSleeps)
		drawAnimation(kFitzChunk, flags[kUsedCart401] == kCartTaken ? 121 : 120);
	else
		drawAnimation(kFitzChunk, frame + (fitz.state() == kFitzTalks ? face(_speaking && _speaker == kFitzSpeaker) : 0));
}

void NextBigThingEngine::setFitz(byte state) {
	_actors[kFitzActor].set(state);
	if (state == kFitzRests)
		_actors[kFitzActor].pause(120 + _random.getRandomNumber(299));
	// How many times he does the same again, when he smokes or reads.
	_sceneValues[kTimesLeft] = 2 + _random.getRandomNumber(9);
	updateDiningRoom();
}

void NextBigThingEngine::advanceDiningRoom() {
	// The noises of the pipe, of the papers and of the armchair.
	static const struct {
		byte state, frame, sample;
	} noises[] = {{2, 31, 20}, {2, 37, 23}, {4, 28, 22}, {6, 42, 24}, {6, 35, 21}, {kFitzTurns, 80, 22}};
	Actor &fitz = _actors[kFitzActor], &cook = _actors[kCookActor];
	const byte state = fitz.state();
	if (state == kFitzRests) {
		if (!fitz.isPaused() && !_sceneValues[kPipeInUse])
			setFitz(1 + _random.getRandomBit());
	} else if ((state == 3 || state == 5) && fitz.isAtEnd() && _sceneValues[kTimesLeft]) {
		--_sceneValues[kTimesLeft];
		fitz.set(state);
	} else {
		fitz.advance();
		if (fitz.state() != state)
			setFitz(fitz.state());
	}
	for (const auto &noise : noises) {
		if (fitz.state() == noise.state && fitz.frame() == noise.frame)
			playEffect(noise.sample, 0.45f);
	}
	cook.advance();
	if (cook.state() == 1 && cook.frame() == 98)
		playEffect(36, 0.25f, 0.7f);
}

void NextBigThingEngine::diningRoomAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kFitzSpot:
		if (item)
			useWithFitz(item);
		else
			fitzAction(verb);
		break;
	case kPipeSpot:
		pipeAction(verb, item);
		break;
	case kSafeSpot:
		safeAction(verb, item);
		break;
	case kCartSpot:
		cartAction(verb);
		break;
	case kPortraitSpot:
		if (item) {
			say(30, _random.getRandomBit());
		} else if (verb == kLook) {
			// She sees it from near.
			if (!loadPicture(_archive, kPortraitChunk, _closeup))
				fail("Cannot load a picture");
			say(28, flags[kAsked401_94_10] ? 1 + nextLine(kSeenPortrait401, 2) : 0);
			_closeup.free();
		} else {
			say(29, flags[kUsedPortrait401] < 3 ? flags[kUsedPortrait401]++ : MIN<uint>(2, _random.getRandomNumber(3)));
		}
		break;
	case kTurnerSpot:
		if (item) {
			say(_random.getRandomBit() ? 30 : 33, 0);
		} else if (verb == kUse) {
			say(32, _random.getRandomBit());
		} else {
			say(31, flags[kSeenTurner401] ? 1 + _random.getRandomBit() : 0);
			flags[kSeenTurner401] = 1;
			updateDiningRoom();
		}
		break;
	case kFireplaceSpot:
		if (item) {
			say(36, _random.getRandomBit());
		} else if (verb == kLook) {
			say(34, _random.getRandomBit());
		} else if (!flags[kUsedFireplace401]) {
			flags[kUsedFireplace401] = 1;
			say(35, 0);
			say(35, 1);
		} else {
			say(35, flags[kUsedFireplace401] == 1 ? 2 : _random.getRandomBit() * 2);
			flags[kUsedFireplace401] = 2;
		}
		break;
	case kShelfSpot:
		if (item) {
			say(39, 0);
		} else if (verb == kUse) {
			say(38, _random.getRandomBit());
		} else {
			// The title of a book.
			if (flags[kSeenShelf401] < 2) {
				++flags[kSeenShelf401];
				say(37, 0);
			}
			say(37, 1 + _random.getRandomNumber(8));
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::fitzAction(Verb verb) {
	byte *flags = _state.flags;
	const bool sleeps = flags[kTookSpeech401];
	if (verb == kLook) {
		if (sleeps) {
			static const byte lines[] = {2, 3, 5};
			const byte line = lines[nextLine(kBadGuyLines401, ARRAYSIZE(lines))];
			say(3, line);
			if (line == 3) {
				// She thanks herself.
				shiftPlayer();
				say(3, 4);
			}
		} else {
			const byte name = _room.hotspots[kFitzSpot].nameVariant;
			say(3, _random.getRandomBit());
			if (name == 3)
				flags[kSeenBadGuy401] = 1;
			else if (name == 4)
				flags[kRecognizedBadGuy401] = 1;
		}
		nameFitz();
	} else if (sleeps) {
		byte &talks = flags[kTalkedToBadGuy401];
		const uint line = talks < 3 ? talks++ : (1 + _random.getRandomNumber(4)) / 2;
		if (line) {
			say(4, 1 + line);
		} else {
			say(4, 0);
			wait(1500);
			say(4, 1);
		}
	} else {
		walkToSpot(kFitzSpot);
		animate(kSitDownChunk, 1, 12);
		playEffect(21, 0.41f);
		animate(kSitDownChunk, 13, 14);
		playStep(0.41f);
		animate(kSitDownChunk, 15, 16);
		playStep(0.41f);
		animate(kSitDownChunk, 17, 19);
		enter(kArmchair, 0);
	}
}

void NextBigThingEngine::useWithFitz(byte item) {
	byte *flags = _state.flags;
	const bool sleeps = flags[kTookSpeech401];
	switch (item) {
	case kGlove:
		say(5, sleeps);
		break;
	case kSyringe:
	case kDarts: {
		// She thinks aloud, and the second thing makes her go on.
		const bool syringe = item == kSyringe;
		const bool other = flags[syringe ? kUsedDartsWithBadGuy401 : kUsedSyringeWithBadGuy401];
		byte &used = flags[syringe ? kUsedSyringeWithBadGuy401 : kUsedDartsWithBadGuy401];
		if (used) {
			say(6, 15);
			break;
		}
		used = 1;
		for (uint i = 0; i < (other ? 3u : 4u); ++i) {
			say(6, (other ? 10 : 0) + i);
			shiftPlayer();
		}
		break;
	}
	case kStrap:
		say(sleeps ? 7 : 5, 0);
		break;
	case kPistol:
		say(sleeps ? 8 : 6, 0);
		break;
	case kSkiPole:
		say(10, sleeps);
		break;
	case kPenKnife:
		if (!sleeps)
			say(11, 0);
		say(11, 1);
		break;
	case kSpeech:
		say(12, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::shiftPlayer() {
	// She moves her weight to a foot, or back to the middle.
	if (_idleFrame)
		restPlayer();
	else
		leanPlayer(_random.getRandomBit());
}

bool NextBigThingEngine::saysMore(Flag flag) {
	// The first time and then once in a while there is something more to say.
	byte &tries = _state.flags[flag];
	tries = tries < 8 ? tries + 1 : 4;
	return tries == 1 || tries == 5;
}

void NextBigThingEngine::pipeAction(Verb verb, byte item) {
	const byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(13, 0);
		} else {
			say(14, 0);
			if (saysMore(kUsedPipe401))
				say(14, 1);
		}
		break;
	case kDarts:
		say(15, 0);
		break;
	case kPistol:
		say(16, flags[kLoadedPistol400]);
		break;
	case kSyringe:
		// Meanwhile FitzRandolph leaves it where it is.
		_sceneValues[kPipeInUse] = 1;
		if (flags[kFilledSyringe400])
			drugFitz();
		else
			say(17, 0);
		_sceneValues[kPipeInUse] = 0;
		break;
	default:
		break;
	}
}

void NextBigThingEngine::drugFitz() {
	byte *flags = _state.flags;
	_held = 0;
	walkToSpot(kCartSpot);
	// If FitzRandolph has just taken the pipe, he has to put it back first.
	waitForActor(kFitzActor, kFitzRests);
	animate(kUsePipeChunk, 2, 6);
	playStep(0.29f);
	animate(kUsePipeChunk, 7, 11);
	playStep(0.32f);
	animate(kUsePipeChunk, 12, 20);
	playStep(0.32f);
	animate(kUsePipeChunk, 21, 29);
	playMovie("VD04");
	flags[kFilledSyringe400] = 2;
	flags[kTookSpeech401] = 1;
	setFitz(kFitzSleeps);
	showGoal(15, TextStore::textId(_room.id, 17, 10));
	animate(kTakeSpeechChunk, 1, 9);
	take(kSpeech, 17, 20);
}

void NextBigThingEngine::cartAction(Verb verb) {
	if (verb == kLook) {
		for (uint i = 0; i < 3; ++i)
			say(26, i);
	} else if (_state.flags[kTookSpeech401]) {
		walkToSpot(kCartSpot);
		animate(kUsePipeChunk, 32, 39);
		_state.flags[kUsedCart401] = kCartTaken;
		updateDiningRoom();
		addItem(kDessertCart);
		showItem(kDessertCart, 27, 3, -1, -1, _room.id);
	} else if (saysMore(kUsedCart401)) {
		say(27, 0);
		say(27, 1);
	} else {
		say(27, 2);
	}
}

void NextBigThingEngine::safeAction(Verb verb, byte item) {
	switch (item) {
	case kPistol:
		say(23, 0);
		break;
	case kPenKnife:
		say(24, 0);
		break;
	default:
		if (!item && verb == kLook)
			lookAtSafe();
		else
			useSafe(item);
		break;
	}
}

void NextBigThingEngine::lookAtSafe() {
	byte *flags = _state.flags, &seen = flags[kSeenSafe401];
	if (!flags[kUsedDessertCartWithSafe401]) {
		say(18, flags[kTookSpeech401] ? _random.getRandomBit() : nextLine(kSeenSafe401, 2));
		return;
	}
	// The cart, the strap and the parachute have a line each. It comes at once, and later most of the times.
	const uint line = flags[kUsedParachuteWithSafe401] == 1 ? 4 : flags[kUsedStrapWithSafe401] ? 3 : 2;
	const bool fresh = seen < 3 + line;
	seen = 3 + line;
	say(18, fresh || _random.getRandomNumber(99) < 75 ? line : 1);
}

void NextBigThingEngine::useSafe(byte item) {
	byte *flags = _state.flags;
	const bool tied = flags[kUsedStrapWithSafe401];
	if (!flags[kTookSpeech401]) {
		say(19, 0);
		if (!flags[kPostponedSafe401]) {
			flags[kPostponedSafe401] = 1;
			say(19, 1);
		}
		return;
	}
	switch (item) {
	case kDessertCart:
		say(20, 0);
		walkTo(318, 749, 1);
		animate(kPrepareSafeChunk, 2, 15);
		playEffect(29, 0.19f);
		animate(kPrepareSafeChunk, 16, 22);
		playStep(0.15f);
		animate(kPrepareSafeChunk, 23, 33);
		playEffect(30, 0.14f);
		animate(kPrepareSafeChunk, 34, 39);
		startLine(_texts.find(TextStore::textId(_room.id, 20, 1)));
		animate(kPrepareSafeChunk, 40, 41);
		playStep(0.16f);
		animate(kPrepareSafeChunk, 42, 48);
		playStep(0.16f);
		animate(kPrepareSafeChunk, 49, 52);
		playEffect(31, 0.17f);
		animate(kPrepareSafeChunk, 53, 65);
		playStep(0.16f);
		animate(kPrepareSafeChunk, 66, 66);
		removeItem(kDessertCart);
		flags[kUsedDessertCartWithSafe401] = 1;
		updateDiningRoom();
		finishSpeech();
		break;
	case kStrap:
		if (!flags[kUsedDessertCartWithSafe401]) {
			say(21, 0);
			break;
		}
		say(21, 1);
		walkTo(318, 749, 1);
		animate(kPrepareSafeChunk, 101, 117);
		playMovie("VD06");
		flags[kUsedStrapWithSafe401] = 1;
		animate(kPrepareSafeChunk, 123, 125);
		playEffect(32, 0.18f);
		animate(kPrepareSafeChunk, 126, 134);
		say(21, 2);
		removeItem(kStrap);
		break;
	case kParachute:
		if (!tied) {
			// Later she will remember it.
			flags[kUsedParachuteWithSafe401] = 2;
			say(22, 0);
			break;
		}
		if (flags[kUsedParachuteWithSafe401] == 2)
			say(22, 1);
		say(22, 2);
		walkTo(318, 749, 1);
		animate(kPrepareSafeChunk, 69, 79);
		playEffect(33, 0.17f);
		animate(kPrepareSafeChunk, 80, 85);
		playEffect(32, 0.17f);
		animate(kPrepareSafeChunk, 86, 94);
		flags[kUsedParachuteWithSafe401] = 1;
		animate(kPrepareSafeChunk, 95, 98);
		say(22, 3);
		removeItem(kParachute);
		break;
	default:
		if (!flags[kUsedDessertCartWithSafe401]) {
			tryCombinations();
		} else if (!tied) {
			say(19, 3);
			say(19, 4);
		} else if (flags[kUsedParachuteWithSafe401] != 1) {
			say(19, 6);
			say(19, 7);
		} else if (!flags[kUsedSkiPoleWithCurtainRing402]) {
			say(19, 8);
		} else {
			say(19, 9);
			walkTo(318, 749, 1);
			flags[kOpenedSafe401] = 1;
			showGoal(14, TextStore::textId(_room.id, 19, 10));
			_musics[kZeppelinMusic].fadeOut(3200);
			playMovie("VD07");
			startChapter6();
		}
		break;
	}
}

void NextBigThingEngine::tryCombinations() {
	byte &tries = _state.flags[kTriedSafe401];
	if (!tries)
		say(19, 2);
	walkToSpot(kSafeSpot);
	animate(kTurnDialChunk, 1, 3);
	playStep(0.18f);
	animate(kTurnDialChunk, 4, 10);
	hold(kTurnDialChunk, 10);

	// The combinations are three times the same line, that has some marks in the place of the numbers.
	const Common::U32String mark("###");
	_dialogue.clear();
	for (uint i = 1; i < 4; ++i) {
		Common::U32String text = _texts.get(_room.id, 98, 10);
		for (uint place = text.find(mark); place != Common::U32String::npos; place = text.find(mark))
			text.replace(place, mark.size(), Common::U32String::format("%u", _random.getRandomNumber(19)));
		_texts.write(TextStore::textId(_room.id, 98, 10 + i), text);
		_dialogue.setOption(0, i, true, 0, 98, 10 + i, 0, 0, true, true);
	}
	_dialogue.setOption(0, 5, tries == 1, Dialogue::kEnd, 98, 20, 0, 0, true, true);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 98, 40, 0, 0, true, true);
	bool patient = false;
	while (running()) {
		const int option = choose();
		if (option < 0)
			break;
		if (option < 4) {
			turnDial(25, 0.6f, 0);
		} else if (option == 5) {
			// It takes so long that the screen goes dark.
			patient = true;
			say(98, 21);
			fadeLight(0, 0.05f);
			for (uint i = 0; i < 3; ++i) {
				if (i)
					wait(9 * kFrameTime);
				playEffect(25 + _random.getRandomNumber(3), 0.25f, 0.6f);
			}
			waitForLight();
			wait(1000);
			turnDial(25, 0.6f, 0.1f);
			wait(1000);
			turnDial(25, 0.3f, 0.1f);
			fadeLight(1, 0.1f);
		}
		if (!_dialogue.advance())
			break;
	}
	animate(kTurnDialChunk, 9, 1);
	playStep(0.18f);
	animate(kTurnDialChunk, 0, 0);
	if (patient)
		say(98, 30);
	tries = MIN(2, tries + 1);
}

void NextBigThingEngine::turnDial(uint sample, float volume, float step) {
	// Three of the four noises.
	const uint first = _random.getRandomNumber(3);
	for (uint i = 0; i < 3; ++i) {
		playEffect(sample + (first + 3 * i) % 4, 0.25f, volume - i * step);
		wait(1000);
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
