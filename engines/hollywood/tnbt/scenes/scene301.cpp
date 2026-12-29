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
	kBathChunk = 5, kLookVaseChunk = 7, kDanChunk, kKromHaChunk, kLastBackgroundChunk, kLastBathChunk, kLastDanChunk,
	kLastKromHaChunk
};
enum { kKromHaSpot = 2, kVaseSpot, kBedSpot, kBathSpot, kPlantSpot, kTerraceSpot };
enum { kKromHaListens, kKromHaPause, kAfterEmbrace };
enum { kKromHa = 1 };
// They stay in each other's arms until the player does something else.
enum { kDanEmbraces = 5, kKromHaEmbraces = 8 };

void NextBigThingEngine::enterBedroom() {
	static const AnimationState kromHaStates[] = {
		// She waits and listens, also when she leans forward.
		{0, 0, 16}, {1, 10, 2}, {11, 11, 2}, {10, 1, 0}, {30, 32, 5}, {33, 33, 5}, {32, 30, 2},
		// The embrace, with Dan who takes a coin, and its end.
		{52, 65, 8}, {66, 86, 8}, {87, 111, 10}, {113, 115, 11}, {116, 116, 11}, {135, 147, 3},
		// She stands in two other ways.
		{151, 159, 14}, {160, 160, 15}, {159, 151, 0}, {164, 169, 17}, {170, 170, 18}, {169, 164, 0},
		// The end of the chapter.
		{0, 0, 20}, {41, 42, 20}, {19, 21, 22}, {22, 22, 22}, {21, 19, 19}
	};
	static const AnimationState danStates[] = {
		// In the first state he is the usual player.
		{0, 0, 0}, {1, 16, 2}, {17, 17, 2}, {16, 1, 0}, {52, 65, 5}, {66, 86, 5}, {87, 111, 7}, {113, 115, 8}, {116, 116, 8},
		{135, 144, 0}, {0, 0, 10}, {19, 21, 12}, {22, 22, 12}, {21, 19, 10}
	};
	_actors[kKromHa].setStates(kromHaStates);
	_actors[kDanActor].setStates(danStates);
	_map.change(RoomMap::kZone, 2, 0);
	if (_state.flags[kSeenKromHa301])
		_room.hotspots[kKromHaSpot].nameVariant = 1;
	if (_state.flags[kFoundPassage300]) {
		_room.background = kLastBackgroundChunk;
		_room.width = kWidth;
		_camera = Common::Point();
		if (!loadBackground())
			fail("Cannot load a scene");
	} else if (_state.flags[kEmbraced301]) {
		_actors[kDanActor].set(kDanEmbraces);
		moveKromHa(kKromHaEmbraces);
		playTheme(7, 1, 0, 0, kLoveMusic);
	} else {
		static const byte poses[] = {0, 14, 17};
		moveKromHa(poses[_random.getRandomNumber(ARRAYSIZE(poses) - 1)]);
	}
}

bool NextBigThingEngine::playBedroomEntrance(uint way) {
	if (way == 1)
		wakeWithKromHa();
	else if (way == 3)
		openPassage();
	return way != 2;
}

void NextBigThingEngine::wakeWithKromHa() {
	playTheme(6, kMusicVolume, 2500, 0, kCharacterMusic);
	placePlayer(_room.hotspots[kKromHaSpot].walkPoint, _room.hotspots[kKromHaSpot].facing);
	_state.flags[kVisitedRoom301] = 1;
	_actors[kDanActor].set(2);
	_sceneValues[kKromHaListens] = 1;
	moveKromHa(2);
	say(90, 0);
	say(91, 0);
	sayInterrupted(90, 1);
	say(91, 1);
	say(90, 2);
	say(91, 2);
	say(90, 3);
	say(91, 4);
	moveKromHa(4);
	waitForActor(kKromHa, 5);
	say(91, 5);
	sayInterrupted(90, 6);
	say(91, 6);
	say(90, 7);
	showGoal(19, TextStore::textId(_room.id, 91, 10));
	showGoal(18, TextStore::textId(_room.id, 91, 11));
	moveKromHa(2);
	say(91, 20);
	leaveKromHa();
	_musics[kCharacterMusic].fadeOut(3000);
}

void NextBigThingEngine::drawBedroom() {
	const bool last = _state.flags[kFoundPassage300];
	drawAnimation(last ? kLastBathChunk : kBathChunk, _time / 40 % 48);
	drawAnimation(last ? kLastKromHaChunk : kKromHaChunk,
		_actors[kKromHa].frame() + (canKromHaTalk() ? face(_speaking && !isPlayerTalking()) : 0));
	if (_actors[kDanActor].state())
		drawAnimation(last ? kLastDanChunk : kDanChunk,
			_actors[kDanActor].frame() + (isDanWithKromHa() ? face(isPlayerTalking()) : 0));
	else
		drawActor(false);
}

bool NextBigThingEngine::canKromHaTalk() const {
	const byte state = _actors[kKromHa].state();
	return state == 2 || state == 5 || state == 14 || state == 17 || state == 19 || state == 22;
}

bool NextBigThingEngine::isDanWithKromHa() const {
	const byte state = _actors[kDanActor].state();
	return state == 2 || state == 8 || state == 10 || state == 12;
}

bool NextBigThingEngine::areTheyStill() const {
	return isDanWithKromHa() && (canKromHaTalk() || (_actors[kKromHa].state() == 20 && !_sceneValues[kKromHaListens]));
}

void NextBigThingEngine::moveKromHa(byte state) {
	_actors[kKromHa].set(state);
	if (state == 0 || state == 14 || state == 17)
		_sceneValues[kKromHaPause] = 60 + _random.getRandomNumber(35);
}

void NextBigThingEngine::advanceKromHa() {
	// Her steps, forwards and backwards.
	static const struct {
		byte state, frame;
		float side;
	} steps[] = {{1, 7, 0.7f}, {3, 1, 0.7f}, {12, 142, 0.69f}, {13, 157, 0.75f}, {15, 151, 0.74f}, {16, 169, 0.74f}, {18, 164, 0.74f}};
	Actor &actor = _actors[kKromHa];
	const byte state = actor.state();
	const bool listens = _sceneValues[kKromHaListens];
	int next = -1;
	switch (state) {
	case 0:
	case 14:
	case 17:
		if (listens || !_sceneValues[kKromHaPause])
			next = state ? state + 1 : listens ? 1 : _random.getRandomBit() ? 13 : 16;
		else
			--_sceneValues[kKromHaPause];
		break;
	case kKromHaEmbraces:
		if (actor.isAtEnd() && _sceneValues[kAfterEmbrace])
			next = _sceneValues[kAfterEmbrace] == 1 ? 9 : 10;
		break;
	case 19:
		if (!listens)
			next = 20;
		break;
	case 20:
		if (actor.isAtEnd() && listens)
			next = 19;
		break;
	default:
		break;
	}
	if (next >= 0)
		moveKromHa(next);
	else if (state != 0 && state != 14 && state != 17 && state != 19)
		actor.advance();
	if (actor.state() != state && next < 0)
		moveKromHa(actor.state());
	for (const auto &step : steps) {
		if (actor.state() == step.state && actor.frame() == step.frame)
			playStep(step.side, 0);
	}
}

void NextBigThingEngine::advanceBedroom() {
	advanceKromHa();
	Actor &actor = _actors[kDanActor];
	if (actor.state() == kDanEmbraces && actor.isAtEnd() && _sceneValues[kAfterEmbrace])
		actor.set(_sceneValues[kAfterEmbrace] == 1 ? 6 : 7);
	else
		actor.advance();
	const uint frame = actor.frame();
	switch (actor.state()) {
	case 1:
		if (frame == 10)
			playStep(0.65f);
		break;
	case 3:
		if (frame == 3)
			playStep(0.65f);
		break;
	case 4:
		if (frame == 60)
			playStep(0.69f);
		break;
	case 6:
		// The coins.
		if (frame == 93)
			playEffect(20, 0.6f, 0.3f);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::bedroomAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kKromHaSpot:
		kromHaAction(verb, item);
		break;
	case kVaseSpot:
		vaseAction(verb, item);
		break;
	case kBedSpot:
		bedAction(verb, item);
		break;
	case kBathSpot:
		switch (item) {
		case kNoItem:
			if (verb == kLook)
				say(20, nextLine(kSeenBath301, 3));
			else
				say(21, nextLine(kUsedBath301, 2));
			break;
		case kTempleBat:
		case kStaff:
		case kPyramid:
			say(22, 0);
			break;
		default:
			say(23, nextLine(kUsedThingsWithBath301, 3));
			break;
		}
		break;
	case kPlantSpot:
		plantAction(verb, item);
		break;
	case kTerraceSpot:
		say(28, _random.getRandomBit());
		break;
	default:
		break;
	}
}

void NextBigThingEngine::kromHaAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			byte &seen = flags[kSeenKromHa301];
			const uint line = seen < 4 ? seen++ : _random.getRandomBit() ? 1 : 2 + _random.getRandomBit();
			say(2, line);
			_room.hotspots[kKromHaSpot].nameVariant = 1;
		} else {
			talkToKromHa();
		}
		break;
	case kTopHat:
	case kMagicWand:
		say(5, 0);
		break;
	case kBeetle:
		say(6, 0);
		break;
	case kBookOfTheDead:
		say(7, 0);
		break;
	case kRemoteControl:
		say(8, 0);
		break;
	default:
		say(4, nextLine(kUsedThingsWithKromHa301, 2));
		break;
	}
}

void NextBigThingEngine::talkToKromHa() {
	_actors[kDanActor].set(1);
	waitForActor(kDanActor, 2);
	_musics[kTempleMusic].leave();
	playTheme(6, kMusicVolume, 2500, 0, kCharacterMusic);
	say(90, 21);
	_sceneValues[kKromHaListens] = 1;
	waitForActor(kKromHa, 0);
	moveKromHa(1);
	waitForActor(kKromHa, 2);
	say(91, 21);
	setUpKromHaDialogue();
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 30);
			say(93, 30);
			break;
		}
		kromHaReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
		if (_actors[kKromHa].state() == 5) {
			moveKromHa(6);
			waitForActor(kKromHa, 2);
		}
	}
	_inConversation = false;
	_musics[kCharacterMusic].fadeOut(3000);
	if (_state.flags[kEmbraced301]) {
		playTheme(7, 1, 0, 0, kLoveMusic);
	} else {
		resumeMusic(kTempleMusic, kMusicVolume);
		leaveKromHa();
	}
}

void NextBigThingEngine::leaveKromHa() {
	_sceneValues[kKromHaListens] = 0;
	moveKromHa(3);
	_actors[kDanActor].set(3);
	waitForActor(kKromHa, 0);
	waitForActor(kDanActor, 0);
}

bool NextBigThingEngine::endEmbrace() {
	byte *flags = _state.flags;
	if (_state.room != kBedroom || !flags[kEmbraced301])
		return false;
	// The vase is behind the back of Krom-Ha.
	const bool vase = _spot == kVaseSpot && _verb == kUse && !_held;
	_busy = true;
	_spot = 0;
	if (vase && !flags[kTookCoin301]) {
		_sceneValues[kAfterEmbrace] = 1;
		waitForActor(kDanActor, 7);
		_musics[kLoveMusic].fadeOut(5000);
		resumeMusic(kTempleMusic, kMusicVolume, 0.5f, 5000);
		flags[kTookCoin301] = 1;
		take(kCoin, 10, 2);
		waitForActor(kDanActor, 8);
		say(1, 2);
	} else {
		_sceneValues[kAfterEmbrace] = 2;
		waitForActor(kDanActor, 8);
		say(1, vase ? 3 : flags[kReleaseLine301]);
		if (!vase)
			flags[kReleaseLine301] = (flags[kReleaseLine301] + 1) % 5;
		_musics[kLoveMusic].fadeOut(3000);
		resumeMusic(kTempleMusic, kMusicVolume, 0.5f, 2500);
	}
	_sceneValues[kKromHaListens] = _sceneValues[kAfterEmbrace] = 0;
	_actors[kDanActor].set(9);
	moveKromHa(12);
	waitForActor(kKromHa, 3);
	flags[kEmbraced301] = 0;
	_busy = false;
	updatePointer();
	return vase;
}

void NextBigThingEngine::vaseAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (!flags[kSeenVase301] && !flags[kTookCoin301] && (verb == kLook || !flags[kUsedVase301])) {
			walkToSpot(kVaseSpot);
			animate(kLookVaseChunk, 1, 6);
			playStep(0.58f);
			animate(kLookVaseChunk, 7, 23);
			animate(kLookVaseChunk, 8, 2);
			playStep(0.57f);
			animate(kLookVaseChunk, 1, 0);
			if (verb == kUse)
				flags[kSeenVase301] = 1;
		}
		if (verb == kUse) {
			say(10, flags[kTookCoin301] ? 3 : nextLine(kUsedVase301, 2));
		} else if (!flags[kTookCoin301]) {
			say(9, 1 + nextLine(kSeenVase301, 2));
		} else if (!flags[kSeenVase301_2]) {
			flags[kSeenVase301_2] = 1;
			say(9, 2);
		} else {
			say(9, _random.getRandomBit() ? 2 : _random.getRandomBit() ? 1 : 3);
		}
		break;
	case kTempleBat:
	case kStaff:
		say(12, 0);
		break;
	case kTopHat:
		say(13, 1);
		break;
	case kMagicWand:
		say(14, 0);
		break;
	default:
		say(11, 0);
		break;
	}
}

void NextBigThingEngine::bedAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(15, nextLine(kSeenBed301, 3));
		else
			say(16, nextLine(kUsedBed301, 3));
		break;
	case kTopHat:
		say(17, 0);
		break;
	case kMagicWand:
		say(18, 0);
		break;
	case kRemoteControl:
		say(19, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::plantAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(24, nextLine(kSeenPlant301, 2));
		else
			say(25, nextLine(kUsedPlant301, 2));
		break;
	case kDagger:
		say(26, 0);
		break;
	case kMagicWand:
		say(27, 0);
		if (_state.flags[kSeenPlant301] < 2) {
			wait(160);
			say(27, 1);
		}
		break;
	default:
		break;
	}
}

void NextBigThingEngine::setUpKromHaDialogue() {
	const byte *flags = _state.flags;
	_dialogue.clear();
	_dialogue.setOption(0, 0, true, 1, 92, 0, 0, 0, true, false, 3, 1);
	_dialogue.setOption(0, 1, false, 0, 92, 1, 93, 1);
	_dialogue.setOption(0, 2, false, 0, 92, 2, 93, 2);
	_dialogue.showOption(0, 1 + (flags[kAsked301_92_1] < 2 ? flags[kAsked301_92_1] : _random.getRandomBit()));
	if (!flags[kVisitedRoom302]) {
		_dialogue.setOption(0, 3, true, 0, 92, 10, 93, 10);
	} else if (!flags[kGaveEverything302]) {
		if (!flags[kAsked301_92_11])
			_dialogue.setOption(0, 4, true, 0, 92, 11, 93, 11, true, false, 3, 1);
		else if (flags[kAsked301_92_11] == 1)
			_dialogue.setOption(0, 6, true, 0, 92, 14, 93, 14);
		else if (_random.getRandomNumber(99) < 50)
			_dialogue.setOption(0, 4, true, 0, 92, 11, 93, 11);
		else
			_dialogue.setOption(0, 6, true, 0, 92, 14, 93, 14);
	} else if (!flags[kTookBeetle302]) {
		if (!flags[kAsked301_92_13])
			_dialogue.setOption(0, 5, true, 0, 92, 13, 93, 13);
		else if (flags[kAsked301_92_13] == 1)
			_dialogue.setOption(0, 6, true, 0, 92, 14, 93, 14);
		else if (_random.getRandomNumber(99) < 50)
			_dialogue.setOption(0, 5, true, 0, 92, 13, 93, 13);
		else
			_dialogue.setOption(0, 6, true, 0, 92, 14, 93, 14);
	} else {
		_dialogue.setOption(0, 7, true, 0, 92, 16, 93, 16);
	}
	_dialogue.setOption(0, 8, false, Dialogue::kEnd, 92, 20, 93, 20, true, false, 3, 1);
	_dialogue.setOption(0, 9, false, Dialogue::kEnd, 92, 21, 93, 21, true, false, 3, 1);
	_dialogue.setOption(0, 10, false, Dialogue::kEnd, 92, 22, 93, 22, true, false, 3, 1);
	_dialogue.setOption(0, 11, false, Dialogue::kEnd, 92, 23, 93, 23, true, false, 3, 1);
	_dialogue.setOption(0, 12, false, Dialogue::kEnd, 92, 24, 93, 24, true, false, 3, 1);
	_dialogue.setOption(0, 13, false, Dialogue::kEnd, 92, 25, 93, 25, true, false, 3, 1);
	_dialogue.setOption(0, 14, false, Dialogue::kEnd, 92, 26, 93, 26, true, false, 3, 1);
	_dialogue.showOption(0, 8 + flags[kEmbraceLine301]);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 30, 93, 30);
	_dialogue.setOption(1, 0, false, 1, 94, 0, 95, 0);
	_dialogue.setOption(1, 1, false, 1, 94, 1, 95, 1, true, false, 3, 1);
	_dialogue.setOption(1, 2, false, 1, 94, 2, 95, 2, true, false, 3, 1);
	_dialogue.setOption(1, 3, false, 1, 94, 3, 95, 3);
	_dialogue.setOption(1, 4, false, 1, 94, 4, 95, 4);
	switch (flags[kAsked301_94_0]) {
	case 0:
	case 1:
		_dialogue.showOption(1, flags[kAsked301_94_0]);
		break;
	case 2:
		_dialogue.showOption(1, _random.getRandomBit());
		break;
	}
	if (flags[kAsked302_94_34] == 1)
		_dialogue.showOption(1, 2);
	switch (flags[kAsked301_94_3]) {
	case 0:
	case 1:
		_dialogue.showOption(1, 3 + flags[kAsked301_94_3]);
		break;
	case 2:
		_dialogue.showOption(1, 3 + _random.getRandomBit());
		break;
	}
	_dialogue.setOption(1, 5, true, 0, 94, 5);
}

void NextBigThingEngine::kromHaReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 1:
	case 2:
		if (flags[kAsked301_92_1] < 2)
			++flags[kAsked301_92_1];
		break;
	case 4:
		say(92, 12);
		if (flags[kAsked301_92_11] < 2)
			++flags[kAsked301_92_11];
		break;
	case 5:
		if (flags[kAsked301_92_13] < 2)
			++flags[kAsked301_92_13];
		break;
	case 6:
		say(92, 15);
		moveKromHa(4);
		waitForActor(kKromHa, 5);
		say(93, 15);
		if (flags[kAsked301_92_11] > 0)
			flags[kAsked301_92_11] = 2;
		if (flags[kAsked301_92_13] > 0)
			flags[kAsked301_92_13] = 2;
		break;
	case 8:
	case 9:
	case 10:
	case 11:
	case 12:
	case 13:
	case 14:
		flags[kEmbraceLine301] = (flags[kEmbraceLine301] + 1) % 7;
		flags[kEmbraced301] = 1;
		moveKromHa(7);
		_actors[kDanActor].set(4);
		waitForActor(kDanActor, kDanEmbraces);
		break;
	case 100:
		if (flags[kAsked301_94_0] < 2)
			++flags[kAsked301_94_0];
		break;
	case 101:
		flags[kAsked301_94_1] = 1;
		if (flags[kAsked301_94_0] < 2)
			++flags[kAsked301_94_0];
		break;
	case 103:
	case 104:
		if (flags[kAsked301_94_3] < 2)
			++flags[kAsked301_94_3];
		break;
	default:
		break;
	}
}

void NextBigThingEngine::openPassage() {
	// Dan reads the book, and Krom-Ha is afraid of who is waking up. After three passages she gives up.
	_actors[kDanActor].set(12);
	moveKromHa(22);
	_musics[kTempleMusic].fadeOut(2000);
	playTheme(6, kMusicVolume, 2500, 0, kCharacterMusic);
	say(98, 0);
	say(98, 1);
	wait(160);
	say(98, 2);
	_actors[kDanActor].set(13);
	waitForActor(kDanActor, 10);
	playTheme(9, 1, 0, 0, 3);
	_musics[kCharacterMusic].fadeOut(3000);
	_dialogue.clear();
	for (uint i = 0; i < 5; ++i)
		_dialogue.setOption(0, i, true, 0, 97, 3 + i, 98, 3 + i, true, true);
	_inConversation = true;
	for (uint count = 0; running() && count < 3;) {
		if (choose() < 0)
			continue;
		if (!_musics[kLoveMusic].isPlaying()) {
			_musics[3].fadeOut(2000);
			playTheme(8, kMusicVolume, 0, 0, kLoveMusic);
		}
		_sceneValues[kKromHaListens] = 1;
		if (!count)
			moveKromHa(23);
		waitForActors();
		playEffect(count == 1 ? 13 : 12, count ? 0.2f : 0.8f, kQuiet);
		say(98, 10 + 2 * count);
		_sceneValues[kKromHaListens] = 0;
		_actors[kDanActor].set(11);
		waitForActors();
		if (count == 2)
			playEffect(13, 0.8f, kQuiet);
		say(98, 11 + 2 * count);
		if (++count < 3) {
			_actors[kDanActor].set(13);
			waitForActors();
			_dialogue.advance();
		}
	}
	say(98, 16);
	_inConversation = false;
	_musics[kLoveMusic].fadeOut(5000);
	showGoal(19, TextStore::textId(_room.id, 98, 20));
	_noises[1].fadeOut(1000);
	playMovie("VC07");
	showGoal(18, TextStore::textId(_room.id, 98, 40));
	startChapter4();
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
