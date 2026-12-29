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

enum { kDanChunk = 3, kFitzChunk, kChairChunk };
// Frames of Dan when he sits at the desk, and when he looks at the man on the other side of the room.
enum { kDanSits = 10, kDanLooksAside = 65 };
enum { kFitzSpeaker = 5 };
enum {
	kFitzPutsPipeDown, kFitzTalks, kFitzGivesPipe, kFitzHasGivenPipe, kFitzTurnsAside, kFitzLooksAside, kFitzTurnsToDan
};

void NextBigThingEngine::enterProducersOffice() {
	updateProducersOffice();
	_actors[kFitz].set(_state.flags[kTookPipe605] ? kFitzTalks : kFitzPutsPipeDown);
}

void NextBigThingEngine::updateProducersOffice() {
	// Fitz with his pipe, and without it.
	static const AnimationState fitzStates[][7] = {
		{{19, 43, 1}, {0, 0, 1}, {46, 57, 3}, {57, 57, 3}, {90, 97, 5}, {98, 98, 5}, {97, 90, 1}},
		{{59, 59, 1}, {59, 59, 1}, {57, 57, 3}, {57, 57, 3}, {78, 85, 5}, {86, 86, 5}, {85, 78, 1}}
	};
	_actors[kFitz].setStates(fitzStates[_state.flags[kTookPipe605]]);
}

void NextBigThingEngine::sitWithFitz() {
	byte &visited = _state.flags[kVisitedRoom605];
	animate(kDanChunk, 0, 5);
	playEffect(80, 0.5f, 0.5f);
	animate(kDanChunk, 6, 9);
	hold(kDanChunk, kDanSits, -1, true);
	if (visited) {
		say(90, 10);
	} else {
		say(90, 0);
		waitForActor(kFitz, kFitzTalks);
		say(91, 0);
		say(90, 1);
		visited = 1;
	}
	waitForActor(kFitz, kFitzTalks);
	setUpProducerDialogue();
	_inConversation = true;
	while (running()) {
		const uint menu = _dialogue.menu();
		const int option = choose();
		if (option < 0) {
			say(92, 30);
			break;
		}
		if (!menu)
			producerReply(option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	animate(kDanChunk, 9, 8);
	playEffect(81, 0.5f, 0.5f);
	animate(kDanChunk, 7, 0);
	enter(kCorridor, 3);
}

void NextBigThingEngine::drawProducersOffice() {
	const Actor &fitz = _actors[kFitz];
	drawAnimation(kFitzChunk, fitz.frame() + (fitz.state() == kFitzTalks ? face(_speaking && _speaker == kFitzSpeaker) : 0));
	drawAnimation(kChairChunk, _animation == kDanChunk ? MIN<uint>(_frame, kDanSits) : 0);
	drawActor(false);
}

void NextBigThingEngine::setUpProducerDialogue() {
	const byte *flags = _state.flags;
	_dialogue.clear();
	// His pipe.
	_dialogue.setOption(0, 0, !flags[kAsked605_92_21], 0, 92, 0, 93, 0);
	_dialogue.setOption(0, 1, flags[kAsked605_92_21] && !flags[kTookPipe605], 0, 92, 1, 93, 1);
	_dialogue.setOption(0, 2, flags[kAsked605_92_21] && flags[kTookPipe605], 0, 92, 5, 93, 5);
	// The man who looks like a masseur.
	_dialogue.setOption(0, 3, !flags[kAsked605_92_10], 0, 92, 10, 0, 0, true, true);
	_dialogue.setOption(0, 4, flags[kAsked605_92_10], 0, 92, 15, 0, 0, false, true);
	// The film: one question after the other, and in the end he answers them all again.
	const uint next = flags[kAsked605_92_22] ? 8 : flags[kAsked605_92_21] ? 7 : flags[kAsked605_92_20] ? 6 : 5;
	_dialogue.setOption(0, 5, next == 5, 0, 92, 20, 93, 20);
	_dialogue.setOption(0, 6, next == 6, 0, 92, 21, 93, 21);
	_dialogue.setOption(0, 7, next == 7, 1, 92, 22, 93, 22);
	_dialogue.setOption(0, 8, next == 8, 1, 92, 23);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 30);
	_dialogue.setOption(1, 0, flags[kAsked605_92_22], 1, 94, 0, 93, 21);
	_dialogue.setOption(1, 1, flags[kAsked605_92_22], 1, 94, 1, 93, 22);
	for (uint i = 2; i < 5; ++i)
		_dialogue.setOption(1, i, true, 1, 94, i, 95, i);
	_dialogue.setOption(1, 19, true, 0, 94, 5);
}

void NextBigThingEngine::producerReply(uint option) {
	byte *flags = _state.flags;
	switch (option) {
	case 1:
		say(92, 2);
		sayInterrupted(93, 2);
		say(92, 3);
		say(93, 3);
		_actors[kFitz].set(kFitzGivesPipe);
		animate(kDanChunk, 46, 57);
		waitForActor(kFitz, kFitzHasGivenPipe);
		flags[kTookPipe605] = 1;
		updateProducersOffice();
		_actors[kFitz].set(kFitzTalks);
		hold(kDanChunk, kDanSits, -1, true);
		take(kPipe, 92, 4);
		break;
	case 3:
	case 4:
		askAboutMasseur();
		break;
	case 5:
		_dialogue.showOption(0, 6);
		flags[kAsked605_92_20] = 1;
		break;
	case 6:
		_dialogue.showOption(0, 7);
		flags[kAsked605_92_21] = 1;
		break;
	case 7:
		say(92, 23);
		flags[kAsked605_92_22] = 1;
		break;
	case 19:
		if (!flags[kAsked605_92_30] || _random.getRandomNumber(99) < 25)
			say(93, 31);
		flags[kAsked605_92_30] = 1;
		break;
	default:
		break;
	}
}

void NextBigThingEngine::askAboutMasseur() {
	// They look at the man who sits behind Fitz. Once Dan thinks of what he could do when Fitz does not look at him.
	byte &asked = _state.flags[kAsked605_92_10];
	Actor &fitz = _actors[kFitz];
	animate(kDanChunk, 61, 64);
	hold(kDanChunk, kDanLooksAside, -1, true);
	say(92, asked ? 15 : 10);
	fitz.set(kFitzTurnsAside);
	waitForActor(kFitz, kFitzLooksAside);
	if (asked) {
		say(93, 15 + nextLine(kAsked605_92_15, 2));
		fitz.set(kFitzTurnsToDan);
	} else {
		Music &music = _musics[kCorridorMusic], &thought = _musics[kThoughtMusic];
		say(93, 10);
		say(92, 11);
		sayInterrupted(93, 11);
		music.fadeTo(0, 500);
		playTheme(11, 1, 0, 0, kThoughtMusic);
		say(93, 12);
		thought.fadeOut(500);
		music.fadeTo(kMusicVolume, 500);
		say(93, 13);
		fitz.set(kFitzTurnsToDan);
		say(92, 14);
		asked = 1;
	}
	animate(kDanChunk, 64, 61);
	hold(kDanChunk, kDanSits, -1, true);
	waitForActor(kFitz, kFitzTalks);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
