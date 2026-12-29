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

enum { kGraffitiChunk = 5, kSpraysChunk, kLeafChunk, kTakeLeafChunk, kTakeSpraysChunk, kEdgarChunk, kSteamChunk };
enum { kKajdanovskiSpot = 3, kSpraysSpot, kLeafSpot, kGraffitiSpot };
enum { kCalled, kWorkTime, kSteamTime, kSteamFrame, kInsults };

// Edgar cleans the wall with steam in three places. From each one he goes to another one, or to the player when it calls him.
static const struct WorkPlace {
	byte state, called, others[2];
	int firstFrame, lastFrame;
} workPlaces[] = {{1, 4, {2, 3}, 152, 166}, {5, 8, {6, 7}, 167, 180}, {9, 12, {10, 11}, 181, 196}};

void NextBigThingEngine::enterBackyard() {
	static const AnimationState edgarStates[] = {
		// He works in the first place, and goes to the second one, to the third one or to the player. The same from the other ones.
		{0, 0, 0}, {0, 0, 2}, {1, 7, 5}, {40, 45, 9}, {9, 14, 13}, {8, 8, 6}, {35, 38, 1}, {25, 32, 9}, {17, 22, 13},
		{33, 33, 10}, {47, 53, 1}, {56, 62, 5}, {65, 70, 13}, {132, 132, 15}, {91, 96, 1}, {82, 89, 5}, {73, 79, 9},
		{99, 105, 18}, {106, 106, 20}, {125, 131, 13}, {197, 207, 5}
	};
	_actors[kEdgar].setStates(edgarStates);
	_map.change(RoomMap::kZone, 3, 0);
	if (!_state.flags[kUsedBeltWithTobby202]) {
		_map.change(RoomMap::kHotspot, 7, 6);
		_map.change(RoomMap::kHotspot, 3, 0);
	} else {
		_map.change(RoomMap::kHotspot, 7, 3);
		moveWorker(workPlaces[_random.getRandomNumber(ARRAYSIZE(workPlaces) - 1)].state);
	}
	updateBackyard();
}

void NextBigThingEngine::updateBackyard() {
	const byte *flags = _state.flags;
	if (flags[kSeenKajdanovski208] > 0)
		_room.hotspots[kKajdanovskiSpot].nameVariant = 1 + _random.getRandomNumber(8);
	if (flags[kUsedSprays208])
		_map.change(RoomMap::kHotspot, 4, 0);
	if (!flags[kUsedBeltWithTobby202] || flags[kUsedLeaf208] > 0)
		_map.change(RoomMap::kHotspot, 5, 0);
}

bool NextBigThingEngine::playBackyardEntrance(uint way, bool atOnce) {
	if (way != 3)
		return false;
	// Dan comes out of the storeroom with the news.
	placePlayer(_room.hotspots[kKajdanovskiSpot].walkPoint, _room.hotspots[kKajdanovskiSpot].facing);
	showGoal(6, TextStore::textId(_room.id, 0, 10));
	_sceneValues[kCalled] = 1;
	moveWorker(18);
	for (uint i = 20; i <= 25; ++i)
		say(0, i);
	_musics[kDayMusic].fadeTo(0, 2000);
	playMovie("VB08");
	_state.flags[kVisitedRoom208] = 1;
	showGoal(7, TextStore::textId(_room.id, 0, 40));
	_sceneValues[kCalled] = 0;
	moveWorker(5);
	placePlayer(Common::Point(1122, 971), 2, 2);
	walkTo(1348, 977, 3);
	say(0, 50);
	turnPlayer(4);
	say(0, 51);
	return true;
}

void NextBigThingEngine::drawBackyard() {
	const byte *flags = _state.flags;
	// The wall gets clean while the player is away.
	const uint clean = flags[kChapter2Phase] == 2 ? 3 : flags[kChapter2Phase] + (flags[kChapter2Phase] && flags[kVisitedRoom204]);
	drawAnimation(kGraffitiChunk, clean);
	if (!flags[kUsedSprays208])
		drawAnimation(kSpraysChunk, 0);
	if (flags[kUsedBeltWithTobby202]) {
		if (!flags[kUsedLeaf208])
			drawAnimation(kLeafChunk, 0);
		if (_sceneValues[kSteamFrame])
			drawAnimation(kSteamChunk + clean, _sceneValues[kSteamFrame], 200);
		drawAnimation(kEdgarChunk, _actors[kEdgar].frame() + (isWorkerStill() ? face(_speaking && !isPlayerTalking()) : 0));
	}
	drawActor(false);
}

bool NextBigThingEngine::isWorkerStill() const {
	const byte state = _actors[kEdgar].state();
	return state == 13 || state == 18;
}

void NextBigThingEngine::moveWorker(byte state) {
	_actors[kEdgar].set(state);
	if (state == 1 || state == 5 || state == 9) {
		_sceneValues[kWorkTime] = 30 + _random.getRandomNumber(14);
		_sceneValues[kSteamTime] = 3;
		_sceneValues[kSteamFrame] = 0;
	}
}

void NextBigThingEngine::advanceWorker() {
	static const struct {
		byte frame;
		float side;
	} steps[] = {
		{5, 0.27f}, {7, 0.27f}, {12, 0.3f}, {25, 0.27f}, {30, 0.28f}, {37, 0.27f}, {44, 0.27f}, {46, 0.29f}, {52, 0.27f}, {61, 0.27f},
		{67, 0.28f}, {70, 0.34f}, {85, 0.3f}, {130, 0.32f}
	};
	Actor &edgar = _actors[kEdgar];
	const byte state = edgar.state();
	const bool called = _sceneValues[kCalled];
	for (const WorkPlace &place : workPlaces) {
		if (place.state == state)
			cleanWall(place);
	}
	if (state == 13) {
		if (!called)
			moveWorker(14 + _random.getRandomNumber(2));
	} else if (state == 18) {
		if (!called)
			moveWorker(20);
	} else if (state && state != 1 && state != 5 && state != 9) {
		edgar.advance();
		if (edgar.state() != state)
			moveWorker(edgar.state());
	}
	for (const auto &step : steps) {
		if (step.frame == edgar.frame())
			playStep(step.side, 0);
	}
}

void NextBigThingEngine::cleanWall(const WorkPlace &place) {
	int &frame = _sceneValues[kSteamFrame], &workTime = _sceneValues[kWorkTime], &steamTime = _sceneValues[kSteamTime];
	const bool steam = !steamTime;
	if (!steam) {
		--steamTime;
		if (_sceneValues[kCalled]) {
			moveWorker(place.called);
			return;
		}
		if (!workTime) {
			moveWorker(place.others[_random.getRandomBit()]);
			return;
		}
	}
	if (workTime)
		--workTime;
	if (!steam)
		return;
	if (!_ownEffects[9].isPlaying()) {
		playEffect(_ownEffects[9], 93, 0.3f, 0);
		_ownEffects[9].fadeTo(0.1f, 200);
	}
	if (frame < place.lastFrame) {
		frame = frame ? frame + 1 : place.firstFrame + 1;
	} else {
		steamTime = 3 + _random.getRandomNumber(5);
		frame = 0;
		_ownEffects[9].fadeOut(200);
	}
}

void NextBigThingEngine::backyardAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kKajdanovskiSpot:
		kajdanovskiAction(verb, item);
		break;
	case kSpraysSpot:
		if (verb == kLook) {
			flags[kSeenSprays208] = 1;
			say(11, 0);
		} else {
			animate(kTakeSpraysChunk, 1, 3);
			playStep(0.57f);
			animate(kTakeSpraysChunk, 4, 6);
			flags[kUsedSprays208] = 1;
			updateBackyard();
			if (!flags[kSeenSprays208])
				take(kSprayCans, 11, 0);
			else
				take(kSprayCans, 13, 1, 200);
		}
		break;
	case kLeafSpot:
		if (verb == kLook) {
			flags[kSeenLeaf208] = 1;
			say(13, 0);
		} else {
			animate(kTakeLeafChunk, 1, 3);
			playStep(0.88f, -1, true);
			animate(kTakeLeafChunk, 4, 6);
			flags[kUsedLeaf208] = 1;
			updateBackyard();
			if (!flags[kSeenLeaf208])
				take(kLeaf, 13, 0);
			else
				take(kLeaf, 14, 0);
		}
		break;
	case kGraffitiSpot:
		graffitiAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::kajdanovskiAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kSeenKajdanovski208]) {
				say(3, 0);
				++flags[kSeenKajdanovski208];
			} else if (!flags[kUsedSprayCansWithTeletransporterBooth206]) {
				say(3, 1 + _random.getRandomBit());
			} else {
				say(3, 3);
			}
			_room.hotspots[kKajdanovskiSpot].nameVariant = 1 + _random.getRandomNumber(8);
		} else {
			talkToKajdanovski();
		}
		break;
	case kLizsRecorder:
		inventoryLine(51, 0);
		break;
	case kSoulExtractor:
		say(6, 0);
		break;
	case kBelt:
		say(7, 0);
		break;
	case kHat:
		say(8, 0);
		break;
	case kCamera:
		say(9, 0);
		break;
	case kSprayCans:
		say(20, 0);
		break;
	default:
		say(10, 0);
		break;
	}
}

void NextBigThingEngine::graffitiAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	byte &seen = flags[kSeenGraffiti208];
	const byte phase = flags[kChapter2Phase];
	switch (item) {
	case kNoItem:
		if (verb == kUse) {
			say(16, phase ? 1 : 0);
		} else if (!seen && (!phase || (phase == 1 && !flags[kVisitedRoom204]))) {
			say(15, 0);
			++seen;
			say(15, 1);
		} else if (phase != 1) {
			say(15, phase ? 5 : 0);
		} else if (!flags[kVisitedRoom204]) {
			say(15, 2);
		} else {
			say(15, 3);
			if (seen == 2)
				say(15, 4);
			seen = seen < 2 ? 2 : 3;
		}
		break;
	case kSprayCans:
		say(17, phase ? 1 + _random.getRandomNumber(2) : 0);
		break;
	case kCamera:
		say(18, 0);
		break;
	case kSaltAndLemon:
		say(19, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::setUpBackyardDialogue() {
	const byte *flags = _state.flags;
	_dialogue.clear();
	_sceneValues[kInsults] = 0;
	if (!flags[kAsked208_92_0]) {
		_dialogue.setOption(0, 0, true, 0, 92, 0, 93, 0, true, false, 2, 2);
		_dialogue.setOption(0, 1, false, 0, 92, 3, 93, 3);
	} else if (!flags[kAsked208_92_3]) {
		_dialogue.setOption(0, 1, true, 0, 92, 3, 93, 3);
	} else if (!flags[kUsedScale204] && !flags[kUsedLeafWithScale204]) {
		_dialogue.setOption(0, 2, true, 1, 92, 4);
	}
	_dialogue.setOption(0, 3, true, 2, 92, 5, 93, 5);
	if (flags[kChapter2Phase] > 0 && !flags[kUsedSprayCansWithTeletransporterBooth206])
		_dialogue.setOption(0, 4, true, 3, 92, 10);
	else if (flags[kUsedSprayCansWithTeletransporterBooth206])
		_dialogue.setOption(0, 5, true, Dialogue::kEnd, 92, 11, 93, 11, true, false, 2, 2);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 30, 0, 0, true, true);
	_dialogue.setOption(1, 0, true, 1, 94, 0, 95, 0);
	_dialogue.setOption(1, 1, true, 4, 94, 2);
	_dialogue.setOption(1, 2, true, 1, 94, 3, 95, 3);
	_dialogue.setOption(1, 3, true, 1, 94, 4, 95, 4);
	_dialogue.setOption(1, 4, true, 1, 94, 6, 95, 6);
	_dialogue.setOption(1, 19, true, 0, 94, 7);
	_dialogue.setOption(2, 0, true, 2, 94, 10, 95, 10);
	if (flags[kSeenGraffiti208] > 0) {
		_dialogue.setOption(2, 1, true, 2, 94, 11, 95, 11);
		_dialogue.setOption(2, 2, false, 2, 94, 12, 95, 12);
		_dialogue.setOption(2, 3, false, 2, 94, 13, 95, 13);
	}
	if (hasItem(kSprayCans))
		_dialogue.setOption(2, 4, true, 2, 94, 14, 95, 14);
	_dialogue.setOption(2, 19, true, 0, 94, 16);
	_dialogue.setOption(3, 0, true, 5, 96, 0, 97, 0);
	_dialogue.setOption(3, 1, true, 3, 96, 1, 97, 1);
	_dialogue.setOption(3, 2, true, 3, 96, 2, 97, 2);
	_dialogue.setOption(3, 3, false, 3, 96, 3, 97, 3);
	_dialogue.setOption(3, 4, false, 3, 96, 4, 97, 4);
	_dialogue.setOption(3, 19, false, 0, 96, 5, 97, 5);
	_dialogue.setOption(4, 0, true, 4, 96, 10, 97, 10);
	_dialogue.setOption(4, 1, true, 4, 96, 11, 97, 11);
	_dialogue.setOption(4, 2, true, 4, 96, 12, 97, 12);
	_dialogue.setOption(4, 3, true, 4, 96, 13, 97, 13);
	_dialogue.setOption(4, 4, true, 4, 96, 14, 97, 14);
	_dialogue.setOption(4, 5, false, 1, 96, 15, 97, 15);
	_dialogue.setOption(4, 19, true, 0, 96, 17);
	_dialogue.setOption(5, 0, true, 5, 96, 20, 97, 20);
	_dialogue.setOption(5, 1, false, 5, 96, 21, 97, 21);
	_dialogue.setOption(5, 2, true, 5, 96, 23, 97, 23);
	_dialogue.setOption(5, 19, true, 5, 96, 25);
}

void NextBigThingEngine::talkToKajdanovski() {
	byte *flags = _state.flags;
	setUpBackyardDialogue();
	_quiet = true;
	_musics[kDayMusic].leave();
	if (!flags[kTalkedToKajdanovski208]) {
		say(90, 0);
		_sceneValues[kCalled] = 1;
		waitForActor(kEdgar, 13);
		playMusic(5, 96, 1);
		_musics[5].fadeTo(0.6f, 600);
		say(91, 0);
		playMusic(7, 94, 0.6f);
		wait(2000);
		_musics[7].fadeTo(0.4f, 2000);
		_musics[5].fadeTo(0.4f, 2000);
		wait(2000);
		say(90, 1);
		_musics[7].fadeOut(500);
		_musics[5].fadeOut(1500);
		playMusic(6, 95, 0.4f, 0.5f, 500);
		say(91, 1);
		playTheme(19, 0.4f);
		moveWorker(17);
		say(90, 2);
		waitForActor(kEdgar, 18);
		say(91, 2);
		say(90, 3);
		++flags[kTalkedToKajdanovski208];
	} else {
		playTheme(19, 0.4f, 3000, kAnywhere);
		say(90, 10);
		_sceneValues[kCalled] = 1;
		waitForActor(kEdgar, 13);
		say(91, 10);
		moveWorker(17);
		waitForActor(kEdgar, 18);
	}
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 31 + flags[kTalkedToKajdanovski208_2]);
			flags[kTalkedToKajdanovski208_2] = (flags[kTalkedToKajdanovski208_2] + 1) % 7;
			say(93, 37);
			break;
		}
		backyardReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	_sceneValues[kCalled] = 0;
	_quiet = false;
	// In the end he makes a phone call, and the player goes to the temple.
	if (_state.room == kBackyard)
		leaveTheme();
}

void NextBigThingEngine::backyardReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 0:
		moveWorker(17);
		say(92, 1);
		waitForActor(kEdgar, 18);
		say(93, 1);
		say(92, 2);
		say(93, 2);
		flags[kAsked208_92_0] = 1;
		_dialogue.showOption(0, 1);
		break;
	case 1:
		flags[kAsked208_92_3] = 1;
		break;
	case 5:
		say(92, 12);
		say(93, 12);
		moveWorker(17);
		say(92, 13);
		waitForActor(kEdgar, 18);
		say(93, 13);
		say(92, 14);
		playNoise(2, 3, 0.5f, 0.3f);
		_noises[0].stop();
		_noises[1].stop();
		playMovie("VB18");
		stopSounds();
		startChapter3();
		break;
	case 100:
		say(94, 1);
		break;
	case 103:
		say(94, 5);
		break;
	case 201:
		_dialogue.showOption(2, 2);
		break;
	case 202:
		_dialogue.showOption(2, 3);
		break;
	case 204:
		say(94, 15);
		break;
	case 302:
		_dialogue.showOption(3, 3);
		break;
	case 303:
		_dialogue.showOption(3, 4);
		break;
	case 400:
	case 401:
	case 402:
	case 403:
	case 404:
		if (++_sceneValues[kInsults] == 5)
			_dialogue.showOption(4, 5);
		break;
	case 405:
		say(96, 16);
		break;
	case 500:
		_dialogue.showOption(5, 1);
		break;
	case 501:
		say(96, 22);
		break;
	case 502:
		say(96, 24);
		say(97, 24);
		break;
	case 19:
		say(92, 31 + flags[kTalkedToKajdanovski208_2]);
		flags[kTalkedToKajdanovski208_2] = (flags[kTalkedToKajdanovski208_2] + 1) % 7;
		say(93, 37);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
