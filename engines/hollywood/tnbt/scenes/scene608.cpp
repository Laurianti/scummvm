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

enum { kDanChunk = 4, kLizChunk, kReaperChunk, kEvaChunk };
enum { kReaperSpot = 1, kEvaSpot, kLizSpot };
enum { kDanCalled };
enum { kStandingDan };
// Dan breathes until he has something to say. In the end he gives them his tickets.
enum { kDanRests, kDanBreathes, kDanRaisesHead, kDanTalks, kDanLowersHead, kDanGivesTickets, kDanHasGivenTickets };
enum { kReaperSpeaker = 16, kEvaSpeaker = 38 };

void NextBigThingEngine::enterLastScene() {
	static const AnimationState danStates[] = {
		{0, 0, 0}, {1, 19, 0}, {21, 24, 3}, {25, 25, 3}, {24, 21, 0}, {44, 56, 6}, {56, 56, 6}
	};
	_actors[kStandingDan].setStates(danStates);
}

bool NextBigThingEngine::playLastSceneEntrance() {
	// Nobody moves from here until Dan has done something that he will hate himself for.
	byte &visited = _state.flags[kVisitedRoom608];
	visited = 1;
	playMovie("VF09");
	showGoal(35, TextStore::textId(_room.id, 0, 40));
	playMovie("VF10");
	visited = 2;
	showGoal(34, TextStore::textId(_room.id, 0, 85));
	_sceneValues[kDanCalled] = 1;
	_actors[kStandingDan].set(kDanTalks);
	playTheme(11, 1, 0, 0, kThoughtMusic);
	for (uint i = 90; i <= 92; ++i)
		say(0, i);
	_actors[kStandingDan].set(kDanLowersHead);
	_sceneValues[kDanCalled] = 0;
	return true;
}

void NextBigThingEngine::drawLastScene() {
	const Actor &dan = _actors[kStandingDan];
	drawAnimation(kDanChunk, dan.frame() + (dan.state() == kDanTalks ? face(isPlayerTalking()) : 0));
	drawAnimation(kEvaChunk, face(_speaking && _speaker == kEvaSpeaker));
	drawAnimation(kReaperChunk, face(_speaking && _speaker == kReaperSpeaker));
	drawAnimation(kLizChunk, face(_speaking && _speaker == TextStore::kLizSpeaker));
}

void NextBigThingEngine::advanceLastScene() {
	Actor &dan = _actors[kStandingDan];
	if (dan.state() == kDanRests && !_sceneValues[kDanCalled])
		dan.set(kDanBreathes);
	else
		dan.advance();
}

void NextBigThingEngine::lastSceneAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	Actor &dan = _actors[kStandingDan];
	_sceneValues[kDanCalled] = 1;
	waitForActor(kStandingDan, kDanRests);
	dan.set(kDanRaisesHead);
	waitForActor(kStandingDan, kDanTalks);
	switch (item) {
	case kNoItem:
		if (verb == kLook && spot == kLizSpot) {
			say(5, nextLine(kSeenLiz608, 2));
		} else if (verb == kLook) {
			say(spot, nextLine(spot == kEvaSpot ? kSeenEvaMorte608 : kSeenGrimReaper608, 2));
		} else if (spot == kLizSpot) {
			const uint pair = nextLine(kTalkedToLiz608, 2);
			say(6, 2 * pair);
			say(6, 2 * pair + 1);
		} else {
			// What he says to one of them he says to both.
			const uint count = flags[kTalkedToGrimReaper608];
			say(3, nextLine(kTalkedToGrimReaper608, 3));
			if (spot == kEvaSpot)
				say(4, nextLine(kTalkedToEvaMorte608, 2));
			else
				say(3, 3 + (count < 2 ? count : _random.getRandomBit()));
		}
		break;
	case kReallyBigThing:
		if (spot != kLizSpot) {
			giveTicketsAway();
			return;
		}
		say(7, 0);
		break;
	case kNote:
		say(8, 0);
		break;
	case kChipExtractor:
		say(spot == kLizSpot ? 9 : 10, 0);
		break;
	case kRoboticBat:
		if (spot == kEvaSpot)
			say(11, 0);
		else
			say(12, 1);
		break;
	default:
		break;
	}
	dan.set(kDanLowersHead);
	_sceneValues[kDanCalled] = 0;
}

void NextBigThingEngine::giveTicketsAway() {
	removeItem(kReallyBigThing);
	_state.flags[kChapter6Phase600] = 3;
	_musics[kThoughtMusic].fadeOut(4000);
	playMusic(kGreatMomentMusic, 12, kMusicVolume);
	say(13, 0);
	wait(160);
	for (uint i = 1; i <= 4; ++i)
		say(13, i);
	wait(160);
	say(13, 5);
	_actors[kStandingDan].set(kDanGivesTickets);
	waitForActor(kStandingDan, kDanHasGivenTickets);
	showGoal(34, TextStore::textId(_room.id, 13, 10));
	_musics[kGreatMomentMusic].fadeOut(1000);
	playMovie("VF12");
	_musics[kThoughtMusic].stop();
	enter(kCorridor, 2);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
