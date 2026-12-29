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

enum { kFitzChunk = 2, kLizChunk };
// Each of them has a shot, with the background of the same number.
enum { kFitzActor, kLizActor };
// The face that each of them has to show, and whether Liz is whistling.
enum { kFitzFace, kLizFace, kWhistling };
enum { kUsualFace, kLizFrowns = 3, kLizWhistles = 5, kLizListens = 8 };
enum { kFitzSquints = 3, kFitzStares = 5 };
enum { kDinnerMenu = 4 };

void NextBigThingEngine::enterArmchair() {
	// Between two faces there are the states where one becomes the other.
	static const AnimationState fitzStates[] = {
		{0, 0, kUsualFace}, {43, 45, kFitzSquints}, {19, 20, kFitzStares}, {46, 46, kFitzSquints}, {45, 43, kUsualFace},
		{21, 21, kFitzStares}, {20, 19, kUsualFace}
	};
	// While she thinks of what to say Liz listens to the music. Now and then she whistles, or she sways her head.
	static const AnimationState lizStates[] = {
		{19, 19, kUsualFace}, {38, 39, kLizFrowns}, {99, 97, kLizListens}, {40, 40, kLizFrowns}, {39, 38, kUsualFace},
		{78, 95, 6}, {77, 77, kLizListens}, {61, 75, kLizListens}, {61, 61, kLizListens}, {97, 99, kUsualFace},
		{77, 77, kLizWhistles}
	};
	_actors[kFitzActor].setStates(fitzStates);
	_actors[kLizActor].setStates(lizStates);
	moveLiz(kUsualFace);
	changeBackground(kLizActor);
}

void NextBigThingEngine::talkInArmchair() {
	byte *flags = _state.flags;
	if (!flags[kVisitedRoom421]) {
		playMovie("VD02");
		if (!_musics[kArmchairMusic].isPlaying())
			playArmchairMusic();
		say(91, 0);
		say(90, 0);
		say(91, 1);
		for (uint i = 1; i < 5; ++i)
			say(90, i);
		wait(160);
		say(90, 5);
		wait(160);
		say(90, 6);
		wait(2000);
		say(90, 7);
		say(91, 10);
		showGoal(15, TextStore::textId(_room.texts, 91, 11));
		showGoal(14, TextStore::textId(_room.texts, 91, 12));
		showGoal(13, TextStore::textId(_room.texts, 91, 13));
		say(91, 20);
		say(90, 20);
		say(91, 21);
		say(90, 21);
	}
	setUpArmchairDialogue();
	_inConversation = true;
	bool ordered = false;
	while (running()) {
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0)
			break;
		armchairReply(menu, option);
		// For this dinner the cook has to go to the cold room.
		ordered = menu == kDinnerMenu && option == 0;
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	flags[kVisitedRoom421] = 1;
	enter(kDiningRoom, ordered ? 4 : 5);
}

void NextBigThingEngine::showSpeaker(uint row, uint variant) {
	// One sees who speaks, with the usual face. These lines are different: the last two digits are the variant.
	static const struct {
		byte actor, face;
		uint16 lines[13];
	} shots[] = {
		{kLizActor, kLizFrowns, {9000, 9001, 9007, 9020, 9021, 9225, 9423, 9425, 9428, 9603, 9622}},
		{kFitzActor, kFitzSquints, {9101, 9121, 9301, 9310, 9311, 9321, 9324, 9506, 9514, 9515, 9521, 9527, 9705}},
		{kFitzActor, kFitzStares, {9120, 9325, 9504, 9524, 9722}},
		// Here one sees who listens.
		{kLizActor, kUsualFace, {9100, 9300, 9303}},
		{kFitzActor, kUsualFace, {9411, 9413}}
	};
	const int line = _texts.find(TextStore::textId(_room.texts, row, variant));
	if (line < 0 || _texts.speaker(line) == TextStore::kNarrator)
		return;
	byte actor = _texts.speaker(line) == TextStore::kLizSpeaker ? kLizActor : kFitzActor, face = kUsualFace;
	for (const auto &shot : shots) {
		for (uint16 one : shot.lines) {
			if (one == row * 100 + variant) {
				actor = shot.actor;
				face = shot.face;
			}
		}
	}
	_sceneValues[kFitzFace + actor] = face;
	if (_room.background == actor) {
		waitForActor(actor, face);
		return;
	}
	changeBackground(actor);
	if (actor == kLizActor)
		moveLiz(face);
	else
		_actors[kFitzActor].set(face);
}

void NextBigThingEngine::drawArmchair() {
	if (_room.background == kLizActor)
		drawAnimation(kLizChunk, _actors[kLizActor].frame() + (isLizStill() ? face(isPlayerTalking()) : 0));
	else
		drawAnimation(kFitzChunk, _actors[kFitzActor].frame() + (isFitzStill() ? face(_speaking && !isPlayerTalking()) : 0));
}

bool NextBigThingEngine::isFitzStill() const {
	const byte state = _actors[kFitzActor].state();
	return state == kUsualFace || state == kFitzSquints || state == kFitzStares;
}

bool NextBigThingEngine::isLizStill() const {
	return _actors[kLizActor].state() == kUsualFace || _actors[kLizActor].state() == kLizFrowns;
}

void NextBigThingEngine::advanceArmchair() {
	Actor &fitz = _actors[kFitzActor];
	const byte state = fitz.state();
	// From a face to another one he goes through the usual one.
	if (!isFitzStill() || state == _sceneValues[kFitzFace])
		fitz.advance();
	else
		fitz.set(state != kUsualFace ? state + 1 : _sceneValues[kFitzFace] == kFitzSquints ? 1 : 2);
	advanceLiz();
}

void NextBigThingEngine::advanceLiz() {
	Actor &liz = _actors[kLizActor];
	const byte state = liz.state();
	switch (state) {
	case kUsualFace:
	case kLizFrowns:
		if (state != _sceneValues[kLizFace]) {
			moveLiz(state + 1);
		} else if (!_speaking && !liz.isPaused()) {
			// When nobody has spoken for some time one sees her again. She stops frowning, and later she begins to listen.
			_sceneValues[kLizFace] = kUsualFace;
			if (_room.background == kLizActor) {
				moveLiz(state == kLizFrowns ? 4 : 2);
			} else {
				changeBackground(kLizActor);
				moveLiz(state == kLizFrowns ? kUsualFace : kLizListens);
			}
		}
		break;
	case kLizListens:
		if (_choices.empty())
			moveLiz(9);
		else if (!liz.isPaused())
			moveLiz(_random.getRandomBit() ? 10 : 7);
		break;
	default:
		liz.advance();
		if (liz.state() != state)
			moveLiz(liz.state());
		break;
	}
	// One hears her in the music only while she whistles.
	const bool whistles = liz.state() == kLizWhistles;
	if (whistles != (bool)_sceneValues[kWhistling])
		_musics[kWhistleMusic].fadeTo(whistles, 150);
	_sceneValues[kWhistling] = whistles;
}

void NextBigThingEngine::moveLiz(byte state) {
	Actor &liz = _actors[kLizActor];
	liz.set(state);
	// After some time in silence she does something else.
	liz.pause(state == kUsualFace ? 30 : 30 + _random.getRandomNumber(69));
}

void NextBigThingEngine::setUpArmchairDialogue() {
	const byte *flags = _state.flags;
	const bool ordered = flags[kVisitedRoom401_2];
	_dialogue.clear();
	if (!ordered)
		_dialogue.setOption(0, 0, true, 0, 92, 0, 93, flags[kAsked401_92_0]);
	else
		_dialogue.setOption(0, 1, flags[kAsked401_92_0] && !flags[kAsked401_92_3], 0, 92, 3, 93, 3);
	if (!flags[kAsked401_94_4])
		_dialogue.setOption(0, 2, true, 1, 92, 10, 93, 10);
	else
		_dialogue.setOption(0, 3, true, 1, 92, 12, 93, 12);
	_dialogue.setOption(0, 4, true, 2, 92, 20);
	if (!flags[kAsked401_92_21])
		_dialogue.setOption(0, 5, true, 3, 92, 21, 93, 21);
	else
		_dialogue.setOption(0, 5, true, 3, 92, 21);
	if (ordered)
		_dialogue.setOption(0, 8, !flags[kAsked401_92_24], 0, 92, 24, 93, 24);
	else if (!flags[kAsked401_92_22])
		_dialogue.setOption(0, 6, true, 0, 92, 22, 93, 22);
	else
		_dialogue.setOption(0, 7, true, kDinnerMenu, 92, 23);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 26, 0, 0, true, true);

	// What he wants from her.
	for (uint i = 0; i < 5; ++i)
		_dialogue.setOption(1, i, true, 1, 94, i, 95, i);
	_dialogue.setOption(1, 19, true, 0, 94, 7);

	// His things.
	_dialogue.setOption(2, 0, true, 0, 94, 10, 95, 10);
	_dialogue.setOption(2, 1, true, 0, 94, 13, 95, 13);
	_dialogue.setOption(2, 2, flags[kAsked401_94_24], 0, 94, 20, 95, 20);
	_dialogue.setOption(2, 3, true, 0, 94, 22, 95, 22);
	_dialogue.setOption(2, 4, !flags[kAsked401_94_24], 0, 94, 24, 95, 24);
	_dialogue.setOption(2, 5, true, 0, 94, 27, 95, 27);
	_dialogue.setOption(2, 19, true, 0, 94, 28);

	// Big Albert.
	_dialogue.setOption(3, 0, true, 3, 96, 0, 97, 1);
	for (uint i = 1; i < 5; ++i)
		_dialogue.setOption(3, i, true, 3, 96, 1 + i, 97, 1 + i);
	_dialogue.setOption(3, 19, true, 0, 96, 6);

	_dialogue.setOption(kDinnerMenu, 0, flags[kSeenShelves404] && flags[kAsked406_92_20], Dialogue::kEnd, 96, 10);
	for (uint i = 0; i < 3; ++i)
		_dialogue.setOption(kDinnerMenu, 1 + i, true, kDinnerMenu, 96, 20 + i, 97, 20 + i);
	_dialogue.setOption(kDinnerMenu, 19, true, 0, 96, 23, 97, 23);
}

void NextBigThingEngine::armchairReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 0:
		if (!flags[kAsked401_92_0]) {
			say(92, 1);
			say(93, 1);
			flags[kAsked401_92_0] = 1;
		}
		say(92, 2);
		break;
	case 1:
		say(92, 4);
		flags[kAsked401_92_3] = 1;
		break;
	case 2:
		if (!flags[kAsked401_92_10])
			say(93, 11);
		flags[kAsked401_92_10] = 1;
		break;
	case 3: {
		// She answers in two ways, then in one of them or not at all.
		const uint answer = flags[kAsked401_92_12] < 2 ? flags[kAsked401_92_12]++ : _random.getRandomNumber(3);
		if (answer == 0) {
			say(92, 13);
			say(93, 13);
			say(92, 14);
		} else if (answer == 1) {
			say(92, 15);
			say(93, 15);
		}
		break;
	}
	case 5:
		flags[kAsked401_92_21] = 1;
		break;
	case 6:
		flags[kAsked401_92_22] = 1;
		break;
	case 8:
		say(92, 25);
		say(93, 25);
		flags[kAsked401_92_24] = 1;
		break;
	case 104:
		say(94, 5);
		say(95, 5);
		say(94, 6);
		say(95, 6);
		flags[kAsked401_94_4] = 1;
		break;
	case 200:
		if (!flags[kAsked401_94_10]) {
			say(94, 11);
			say(95, 11);
			if (flags[kAsked401_94_4])
				say(94, 12);
			flags[kAsked401_94_10] = 1;
		}
		break;
	case 201:
		if (!flags[kAsked401_94_13]) {
			say(95, 14);
			say(94, 15);
			say(95, 15);
			flags[kAsked401_94_13] = 1;
		}
		break;
	case 202:
		say(94, 21);
		say(95, 21);
		break;
	case 203:
		if (!flags[kAsked401_94_22] || _random.getRandomNumber(99) < 25) {
			say(94, 23);
			say(95, 23);
			flags[kAsked401_94_22] = 1;
		}
		break;
	case 204:
		say(94, 25);
		say(95, 25);
		say(94, 26);
		flags[kAsked401_94_24] = 1;
		break;
	case 303:
		say(96, 7);
		say(97, 7);
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
