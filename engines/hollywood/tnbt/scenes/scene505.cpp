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
	kElevatorChunk = 4, kQueenieChunk, kTakeSewingKitChunk, kHammockChunk, kHammockShadowChunk, kDresserChunk, kShelfChunk,
	kPaintingsChunk, kPaintedCanvasChunk
};
enum {
	kElevatorSpot = 1, kQueenieSpot, kWindowSpot, kHaySpot, kCanvasSpot, kDresserSpot, kShelfSpot, kBearSpot, kBeginningSpot,
	kCharismaSpot, kWomanSpot, kBigThingSpot, kSharedSpot
};
// How much of the studio one sees while it comes out of the dark, and whether Queenie has to listen.
enum { kStudioAppears, kQueenieListens, kPaintingTurns };
enum { kQueenie };
enum {
	kQueenieLooks = 1, kQueenieTurns = 5, kQueenieRests, kQueenieStepsBack = 8, kQueeniePaints = 11, kQueenieTalks = 13,
	kQueeniePoses = 15, kQueenieIsProud, kQueenieRelaxes, kQueenieShowsPalette, kPaletteIsThere, kQueenieHidesPalette,
	kPaletteIsGone
};
// The four parts of the studio appear one after the other.
enum { kNextPart = 160, kWholeStudio = 3 * kNextPart + 255 };

// Queenie paints five things that Liz remembers. Each of them has its item, its lines, its place and frame in the studio, its
// movie, that has the painting without and then with the signature, and its music.
static const struct {
	byte item;
	Flag told, seen;
	byte row, firstLine, spot, frame, lookRow;
	const char *movie;
	byte music;
} memories[] = {
	{kDreamHipFlask, kGaveHipFlask505, kSeenCharisma505, 4, 3, kCharismaSpot, 2, 32, "VE08", 90},
	{kDreamNotebook, kUsedNotebookWithQueenie505, kSeenBeginning505, 5, 0, kBeginningSpot, 4, 30, "VE09", 93},
	{kTeddyBear, kUsedTeddyBearWithQueenie505, kSeenLizVsBear505, 6, 0, kBearSpot, 1, 28, "VE10", 91},
	{kHelmet, kUsedHelmetWithQueenie505, kSeenLiberatedWoman505, 7, 0, kWomanSpot, 3, 34, "VE11", 92},
	{kCactusButton, kUsedCactusButtonWithQueenie505, kSeenBigThing505, 8, 0, kBigThingSpot, 0, 36, "VE12", 94}
};

void NextBigThingEngine::enterQueeniesStudio() {
	// Queenie looks at her painting, steps back, or goes on with it. She turns to talk with Liz.
	static const AnimationState queenieStates[] = {
		{0, 0, 0}, {0, 0, 1}, {11, 15, 6}, {18, 25, 8}, {1, 4, 11}, {46, 58, 13}, {16, 16, 7}, {15, 11, 1}, {26, 26, 9},
		{25, 18, 1}, {28, 44, 1}, {5, 8, 12}, {4, 1, 1}, {59, 59, 13}, {58, 46, 1}, {78, 81, 16}, {82, 82, 16}, {81, 78, 13},
		{101, 103, 19}, {103, 103, 19}, {107, 101, 21}, {101, 101, 21}
	};
	setUpElevator();
	_actors[kQueenie].setStates(queenieStates);
	if (_state.flags[kSeenCanvas505]) {
		_sceneValues[kStudioAppears] = kWholeStudio;
		moveQueenie(1 + _random.getRandomNumber(3));
	}
	_map.change(RoomMap::kZone, 3, 0);
	updateQueeniesStudio();
}

void NextBigThingEngine::updateQueeniesStudio() {
	// At first there is only a canvas in the dark.
	const byte *flags = _state.flags;
	const bool seen = flags[kSeenCanvas505];
	static const byte things[] = {kQueenieSpot, kWindowSpot, kHaySpot, kDresserSpot, kShelfSpot};
	for (byte thing : things)
		_map.change(RoomMap::kHotspot, thing, seen ? thing : 0);
	_map.change(RoomMap::kHotspot, kSharedSpot, seen ? kQueenieSpot : kCanvasSpot);
	for (const auto &memory : memories)
		_map.change(RoomMap::kHotspot, memory.spot, flags[memory.told] ? memory.spot : 0);
}

bool NextBigThingEngine::playQueeniesStudioEntrance(bool atOnce) {
	// While nobody was looking Queenie has begun another painting.
	byte &visits = _state.flags[kVisitedRoom505];
	if (!visits)
		visits = 1;
	else if (_state.flags[kPaintings505] == ARRAYSIZE(memories))
		visits = 2;
	comeFromElevator(atOnce);
	return true;
}

void NextBigThingEngine::drawQueeniesStudio() {
	const byte *flags = _state.flags;
	const auto visible = [&](uint part) { return CLIP<int>(_sceneValues[kStudioAppears] - part * kNextPart, 0, 255); };
	drawAnimation(kHammockShadowChunk, 0, visible(0));
	drawAnimation(kShelfChunk, 0, visible(2));
	for (const auto &memory : memories) {
		if (flags[memory.told])
			drawAnimation(kPaintingsChunk, memory.frame);
	}
	if (flags[kVisitedRoom505] == 2)
		drawAnimation(kPaintedCanvasChunk, 0);
	drawActor(2);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawAnimation(kDresserChunk, 0, visible(1));
	drawActor(1);
	drawAnimation(kQueenieChunk, _actors[kQueenie].frame() + (isQueenieStill() ? face(_speaking && !isPlayerTalking()) : 0),
		visible(3));
	drawActor(0);
	drawAnimation(kHammockChunk, 0, visible(0));
}

bool NextBigThingEngine::isQueenieStill() const {
	return _actors[kQueenie].state() == kQueenieTalks || _actors[kQueenie].state() == kQueenieIsProud;
}

void NextBigThingEngine::moveQueenie(byte state) {
	_actors[kQueenie].set(state);
	if (state == kQueenieLooks || state == kQueenieRests || state == kQueenieStepsBack)
		_actors[kQueenie].pause(50 + _random.getRandomNumber(99));
	else if (state == kQueeniePaints)
		_sceneValues[kPaintingTurns] = 2 + _random.getRandomNumber(9);
}

void NextBigThingEngine::advanceQueeniesStudio() {
	static const struct {
		byte state, frame, sample;
		float side;
	} steps[] = {
		{kQueenieTurns, 53, 87, 0.2f}, {kQueenieTurns, 58, 88, 0.21f}, {kQueenieTalks + 1, 50, 87, 0.2f},
		{kQueenieTalks + 1, 46, 88, 0.21f}
	};
	Actor &queenie = _actors[kQueenie];
	const byte state = queenie.state();
	const bool listens = _sceneValues[kQueenieListens];
	advanceElevator();
	switch (state) {
	case kQueenieLooks:
		if (listens) {
			moveQueenie(kQueenieTurns);
		} else if (!queenie.isPaused()) {
			static const byte gestures[] = {2, 3, 4, 10};
			moveQueenie(gestures[_random.getRandomNumber(3)]);
		}
		break;
	case kQueenieRests:
	case kQueenieStepsBack:
		if (listens || !queenie.isPaused())
			moveQueenie(state + 1);
		break;
	case kQueeniePaints:
		if (queenie.isAtEnd() && !listens && _sceneValues[kPaintingTurns]) {
			--_sceneValues[kPaintingTurns];
			queenie.setFrame(5);
		} else {
			queenie.advance();
		}
		break;
	case kQueenieTalks:
		if (!listens)
			moveQueenie(state + 1);
		break;
	default:
		queenie.advance();
		if (queenie.state() != state)
			moveQueenie(queenie.state());
		break;
	}
	for (const auto &step : steps) {
		if (queenie.state() == step.state && queenie.frame() == step.frame)
			playEffect(step.sample, step.side, 0.8f);
	}
}

void NextBigThingEngine::queeniesStudioAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kElevatorSpot:
		takeElevator();
		break;
	case kQueenieSpot:
		queenieAction(verb, item);
		break;
	case kWindowSpot:
		if (item)
			say(16, 0);
		else if (verb == kLook)
			say(14, nextLine(kSeenWindow505, 4));
		else
			say(15, nextLine(kUsedWindow505, 2));
		break;
	case kHaySpot:
		if (verb == kLook) {
			say(17, nextLine(kSeenHay505, 2));
		} else if (flags[kTookSewingKit505]) {
			say(18, 2 + nextLine(kUsedHay505, 3));
		} else {
			say(18, 0);
			walkToSpot(kHaySpot);
			animate(kTakeSewingKitChunk, 1, 5);
			playStep(0.28f);
			animate(kTakeSewingKitChunk, 6, 9);
			playEffect(86, 0.28f, 0.8f);
			animate(kTakeSewingKitChunk, 10, 20);
			addItem(kSewingKit);
			showItem(kSewingKit, 18, 1, -1, -1, _room.id);
			flags[kTookSewingKit505] = 1;
		}
		break;
	case kCanvasSpot:
		canvasAction(verb, item);
		break;
	case kDresserSpot:
		if (!item) {
			if (verb == kLook)
				say(23, nextLine(kSeenDresser505, 3));
			else
				say(24, nextLine(kUsedDresser505, 2));
			break;
		}
		if (!flags[kUsedItemWithDresser505] || _random.getRandomNumber(99) < 75)
			say(25, 0);
		else
			speak(TextStore::textId(0, 3, 0));
		flags[kUsedItemWithDresser505] = 1;
		break;
	case kShelfSpot:
		if (verb == kLook)
			say(26, nextLine(kSeenShelf505, 2));
		else
			say(27, nextLine(kUsedShelf505, 2));
		break;
	default:
		if (verb == kLook)
			lookAtPainting(spot);
		else if (flags[kUsedPaintings505] < 4 || _random.getRandomNumber(99) < 80)
			say(29, nextLine(kUsedPaintings505, 4));
		else
			speak(TextStore::textId(0, 7, 0));
		break;
	}
}

void NextBigThingEngine::queenieAction(Verb verb, byte item) {
	for (uint i = 0; i < ARRAYSIZE(memories); ++i) {
		if (item == memories[i].item) {
			tellMemory(i);
			return;
		}
	}
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(2, nextLine(kSeenQueenie505, 4));
		else
			talkToQueenie();
		break;
	case kPaint:
		if (_state.flags[kPaintings505] < ARRAYSIZE(memories)) {
			say(10, 0);
			break;
		}
		walkToSpot(kQueenieSpot);
		_sceneValues[kQueenieListens] = 1;
		say(4, 1);
		say(10, 1);
		waitForActor(kQueenie, kQueenieTalks);
		say(10, 2);
		say(10, 3);
		removeItem(kPaint);
		_state.flags[kUsedPaintWithQueenie505] = 1;
		enter(kBathroom, 2, _atOnce);
		break;
	case kSewingKit:
		say(11, 0);
		break;
	case kDanceCard:
		say(13, 0);
		break;
	default:
		say(12, 0);
		break;
	}
}

void NextBigThingEngine::tellMemory(uint number) {
	const auto &memory = memories[number];
	byte *flags = _state.flags;
	Music &music = _musics[kStudioMusic];
	if (flags[memory.told]) {
		speak(TextStore::textId(0, 3, 1));
		return;
	}
	flags[memory.told] = 1;
	++flags[kPaintings505];
	_quiet = true;
	_held = 0;
	say(4, 0);
	walkToSpot(kQueenieSpot);
	_sceneValues[kQueenieListens] = 1;
	say(4, 1);
	if (memory.item == kDreamHipFlask)
		say(4, 2);
	startLine(_texts.find(TextStore::textId(_room.id, memory.row, memory.firstLine)));
	if (music.isPlaying())
		music.fadeTo(0, 3000);
	// Her voice goes away with the light.
	fadeLight(0, 0.02f);
	while (running() && _light > 0) {
		poll(false);
		tick();
		_audio.setSpeechVolume(_light);
	}
	finishSpeech(UINT_MAX);
	wait(1500);
	_light = _lightWanted = 1;
	playMusic(kJungleMusic, memory.music, 1);
	playMovie(memory.movie, true, 1, 120);
	// The first memory has more lines before the painting.
	const uint line = memory.firstLine ? 10 : 1;
	say(memory.row, line);
	say(memory.row, line + 1);
	_closeup.free();
	updateQueeniesStudio();
	if (music.isPlaying())
		music.fadeTo(kMusicVolume, 3000);
	if (flags[kPaintings505] < ARRAYSIZE(memories)) {
		say(4, 12);
		_sceneValues[kQueenieListens] = 0;
		moveQueenie(1 + _random.getRandomNumber(3));
		placePlayer(_room.hotspots[memory.spot].walkPoint, _room.hotspots[memory.spot].facing);
	} else {
		finishPaintings();
	}
	_quiet = false;
}

void NextBigThingEngine::finishPaintings() {
	// All of them are there, but Queenie signs only with a color that she does not have.
	showGoal(26, TextStore::textId(_room.id, 9, 0));
	moveQueenie(kQueenieTalks);
	say(9, 1);
	say(9, 2);
	moveQueenie(kQueenieShowsPalette);
	waitForActor(kQueenie, kPaletteIsThere);
	playMovie("VE13", false, 10);
	say(9, 3);
	say(9, 4);
	moveQueenie(kQueenieHidesPalette);
	waitForActor(kQueenie, kPaletteIsGone);
	moveQueenie(kQueenieTalks);
	say(9, 5);
	sayToQueenie(9, 6, kQueeniePoses);
	say(9, 7);
	moveQueenie(kQueenieRelaxes);
	_sceneValues[kQueenieListens] = 0;
}

void NextBigThingEngine::lookAtPainting(byte spot) {
	const bool isSigned = _state.flags[kUsedPaintWithQueenie505];
	for (const auto &memory : memories) {
		if (memory.spot != spot)
			continue;
		startLine(_texts.find(TextStore::textId(_room.id, memory.lookRow, nextLine(memory.seen, 2))));
		playMovie(memory.movie, true, isSigned ? 120 : 1, isSigned ? 240 : 120);
		finishSpeech();
		_closeup.free();
	}
}

void NextBigThingEngine::canvasAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenCanvas505];
	const bool painted = flags[kVisitedRoom505] == 2;
	if (item == kSewingKit) {
		say(21, nextLine(kUsedSewingKitWithCanvas505, 2));
	} else if (item) {
		say(20, 1);
	} else if (verb != kLook) {
		byte &used = flags[kUsedCanvas505];
		if (!flags[kTalkedToQueenie505]) {
			say(20, 1);
		} else if (!painted) {
			say(20, nextLine(kUsedCanvas505, 2));
		} else {
			say(20, used < 3 || _random.getRandomNumber(99) < 75 ? 2 : 1);
			used = 3;
		}
	} else if (!seen) {
		findStudio();
	} else if (!painted) {
		say(19, seen < 4 ? seen++ : 1 + _random.getRandomNumber(2));
	} else if (!flags[kAsked505_92_22]) {
		say(19, 4);
	} else {
		say(19, seen < 5 ? 5 : 4 + _random.getRandomBit());
		seen = 5;
	}
}

void NextBigThingEngine::findStudio() {
	// Liz remembers her sister, and the studio comes out of the dark.
	int &visible = _sceneValues[kStudioAppears];
	walkToSpot(kQueenieSpot);
	say(19, 0);
	playEffect(89, 0.5f, kQuiet);
	playMusic(kStudioMusic, 2, kMusicVolume);
	wait(500);
	moveQueenie(1 + _random.getRandomNumber(3));
	while (running() && visible < kWholeStudio) {
		visible = MIN<int>(visible + 16, kWholeStudio);
		wait(40);
	}
	_state.flags[kSeenCanvas505] = 1;
	updateQueeniesStudio();
	talkToQueenie();
}

void NextBigThingEngine::sayToQueenie(uint row, uint variant, byte state) {
	// She changes her pose while Liz speaks.
	startLine(_texts.find(TextStore::textId(_room.id, row, variant)));
	moveQueenie(state);
	finishSpeech();
	waitForActors();
}

void NextBigThingEngine::talkToQueenie() {
	_sceneValues[kQueenieListens] = 1;
	_inConversation = true;
	if (_state.flags[kTalkedToQueenie505]) {
		say(90, 20);
		say(91, 20);
	} else {
		_state.flags[kTalkedToQueenie505] = 1;
		for (uint i = 0; i < 8; ++i) {
			if (i == 3 || i == 5)
				sayToQueenie(90, i, i == 3 ? kQueeniePoses : kQueenieRelaxes);
			else
				say(90, i);
			say(91, i);
		}
		showGoal(26, TextStore::textId(_room.id, 91, 10));
	}
	setUpQueenieDialogue();
	while (running()) {
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0) {
			say(92, 40);
			say(93, 40);
			break;
		}
		queenieReply(menu, option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	_sceneValues[kQueenieListens] = 0;
}

void NextBigThingEngine::setUpQueenieDialogue() {
	const byte *flags = _state.flags;
	const bool all = flags[kPaintings505] == ARRAYSIZE(memories), isSigned = flags[kUsedPaintWithQueenie505];
	_dialogue.clear();
	// One question at a time, and then again the second one.
	if (!flags[kAsked505_92_0])
		_dialogue.setOption(0, 0, true, 0, 92, 0, 93, 0);
	else if (flags[kAsked505_92_3] && !flags[kAsked505_92_10])
		_dialogue.setOption(0, 2, true, 0, 92, 10, 93, 10);
	else if (flags[kAsked505_92_10] && !flags[kAsked505_92_14])
		_dialogue.setOption(0, 3, true, 0, 92, 14, 93, 14);
	else
		_dialogue.setOption(0, 1, true, 0, 92, 3, 93, 3);

	// The opening, and then what she is painting now.
	const bool askedFirst = flags[isSigned ? kAsked505_92_23 : kAsked505_92_21];
	const bool askedNow = flags[kAsked505_92_22] > (isSigned ? 1 : 0);
	const bool first = !askedFirst || (askedNow && _random.getRandomBit());
	_dialogue.setOption(0, 4, !all, 1, 92, 20);
	_dialogue.setOption(0, 5, all && !isSigned && first, 0, 92, 21, 93, 21);
	_dialogue.setOption(0, 6, all && !first, 0, 92, 22, 93, 22);
	_dialogue.setOption(0, 7, isSigned && first, 0, 92, 23, 93, 23);
	_dialogue.setOption(0, 8, true, 2, 92, 30);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 40, 93, 40);

	_dialogue.setOption(1, 0, !all, 1, 94, 0, 95, flags[kPaintings505]);
	_dialogue.setOption(1, 1, true, 1, 94, 10, 95, 10);
	_dialogue.setOption(1, 2, flags[kAsked505_92_0], 1, 94, 12, 95, 12);
	_dialogue.setOption(1, 3, true, 1, 94, 14, 95, 14);
	_dialogue.setOption(1, 4, true, 0, 94, 15);

	// The family.
	const byte sitters = flags[kAsked505_94_22];
	_dialogue.setOption(2, 0, !flags[kAsked505_94_20], 2, 94, 20, 95, 20);
	_dialogue.setOption(2, 1, flags[kAsked505_94_20], 2, 94, 22, 95, 22 + (sitters < 6 ? sitters : _random.getRandomNumber(5)));
	_dialogue.setOption(2, 2, true, 2, 94, 30, 95, 30, true, false, 2, 3);
	_dialogue.setOption(2, 3, true, 2, 94, 32, 95, 32);
	_dialogue.setOption(2, 4, true, 0, 94, 35);
}

void NextBigThingEngine::queenieReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 0:
		say(92, 1);
		say(93, 1);
		say(92, 2);
		say(93, 2);
		flags[kAsked505_92_0] = 1;
		break;
	case 1:
		if (!flags[kAsked505_92_3]) {
			say(92, 4);
			say(93, 4);
			say(92, 5);
			flags[kAsked505_92_3] = 1;
		}
		break;
	case 2:
		say(92, 11);
		say(93, 11);
		say(92, 12);
		say(93, 12);
		sayToQueenie(92, 13, kQueeniePoses);
		say(93, 13);
		moveQueenie(kQueenieRelaxes);
		flags[kAsked505_92_10] = 1;
		break;
	case 3:
		flags[kAsked505_92_14] = 1;
		break;
	case 5:
		flags[kAsked505_92_21] = 1;
		break;
	case 6:
		flags[kAsked505_92_22] = flags[kUsedPaintWithQueenie505] ? 2 : 1;
		break;
	case 7:
		say(92, 24);
		say(93, 24);
		sayToQueenie(92, 25, kQueeniePoses);
		say(93, 25);
		moveQueenie(kQueenieRelaxes);
		flags[kAsked505_92_23] = 1;
		break;
	case 101:
		say(94, 11);
		say(95, 11);
		break;
	case 102:
		say(94, 13);
		say(95, 13);
		break;
	case 200:
		say(94, 21);
		flags[kAsked505_94_20] = 1;
		break;
	case 201:
		say(94, _random.getRandomBit() ? 28 : 21);
		flags[kAsked505_94_22] = MIN(flags[kAsked505_94_22] + 1, 6);
		break;
	case 202:
		say(94, 31);
		say(95, 31);
		moveQueenie(kQueenieRelaxes);
		break;
	case 203:
		say(95, 33);
		say(94, 34);
		say(95, 34);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
