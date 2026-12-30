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

enum { kElevatorChunk = 4, kDanChunk = 7, kTobbyChunk };
enum { kTobbyPause, kTobbyTurns };
enum { kJungleDan, kTobby };
enum { kDanSeesLiz, kDanTalks = 2, kDanGrabs, kDanHasGrabbed };
// Tobby lives in the trees. It comes down, looks around for a while and goes away.
enum { kTobbyIsAway, kTobbyComes, kTobbyLooksAround, kTobbyLeaves };

void NextBigThingEngine::enterJungle() {
	static const AnimationState danStates[] = {{0, 10, 1}, {43, 45, 2}, {46, 46, 2}, {64, 68, 4}, {68, 68, 4}};
	setUpElevator();
	_actors[kJungleDan].setStates(danStates);
	setUpJungleTobby();
}

bool NextBigThingEngine::playJungleEntrance() {
	// Here is the one true wish of Liz, and it is the end of the first part of her dream.
	Music &music = _musics[kJungleMusic];
	_state.flags[kFoundWish506] = 1;
	_actors[kJungleDan].set(kDanSeesLiz);
	_actors[kElevator].set(kElevatorCloses);
	playTheme(96, 0.3f, 0, 0, kJungleMusic);
	placePlayer(Common::Point(418, 842), 3, 7);
	walkTo(538, 945, 3);
	walkTo(947, 939, 1);
	say(90, 1);
	waitForActor(kJungleDan, kDanTalks);
	talkToWish();

	showGoal(23, TextStore::textId(_room.id, 93, 40));
	for (uint i = 50; i <= 52; ++i) {
		say(92, i);
		if (i == 52)
			music.fadeTo(1, 2000);
		say(93, i);
	}
	_actors[kJungleDan].set(kDanGrabs);
	waitForActor(kJungleDan, kDanHasGrabbed);
	_ownEffects[3].fadeOut(1000);
	playMovie("VE17");
	music.fadeOut(3000);
	wait(3200);
	stopSounds();
	startChapter6();
	return true;
}

void NextBigThingEngine::drawJungle() {
	const Actor &dan = _actors[kJungleDan];
	drawActor(true);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawAnimation(kTobbyChunk, _actors[kTobby].frame());
	drawAnimation(kDanChunk, dan.frame() + (dan.state() == kDanTalks ? face(_speaking && !isPlayerTalking()) : 0));
	drawActor(false);
}

void NextBigThingEngine::advanceJungle() {
	advanceElevator();
	_actors[kJungleDan].advance();
	advanceJungleTobby();
}

void NextBigThingEngine::setUpJungleTobby() {
	// It is in the jungle of the second part of the dream too.
	static const AnimationState tobbyStates[] = {{29, 29, 0}, {32, 38, 2}, {0, 19, 2}, {21, 29, 0}};
	_actors[kTobby].setStates(tobbyStates);
	_sceneValues[kTobbyPause] = gameTime() + _random.getRandomNumber(9999);
}

void NextBigThingEngine::advanceJungleTobby() {
	const bool first = _state.room == kJungle;
	const float side = first ? 0.7f : 0.3f;
	Actor &tobby = _actors[kTobby];
	Effect &voice = _ownEffects[3];
	int &pause = _sceneValues[kTobbyPause], &turns = _sceneValues[kTobbyTurns];
	if (tobby.state() == kTobbyIsAway && pause < (int)gameTime())
		tobby.set(kTobbyComes);
	else if (tobby.state() == kTobbyLooksAround && tobby.isAtEnd())
		tobby.set(turns-- ? kTobbyLooksAround : kTobbyLeaves);
	else
		tobby.advance();

	switch (tobby.state()) {
	case kTobbyComes:
		if (tobby.frame() == 34)
			playEffect(_ownEffects[2], 141, side, 1);
		else if (tobby.frame() == 35)
			playEffect(voice, 140, side, 1, GameAudio::kLoop);
		turns = 3 + _random.getRandomNumber(3);
		break;
	case kTobbyLeaves:
		if (tobby.frame() == (first ? 27u : 23u))
			voice.fadeOut(1000);
		else if (tobby.frame() == 27)
			playEffect(_ownEffects[2], 144, side, 0.5f);
		pause = gameTime() + 5000 + _random.getRandomNumber(9999);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::talkToWish() {
	// Dan does not know many words: he has the same answer for whatever Liz says.
	_dialogue.clear();
	for (uint menu = 0; menu < 3; ++menu) {
		const uint line = 10 * (menu + 1), next = menu < 2 ? menu + 1 : (uint)Dialogue::kEnd;
		for (uint i = 0; i < 3; ++i)
			_dialogue.setOption(menu, i, true, next, 92, line + i, 93, line + 2);
	}
	_inConversation = true;
	while (running()) {
		choose();
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
