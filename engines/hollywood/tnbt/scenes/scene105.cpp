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

enum { kPumpkinChunk = 5, kEdgarWithJacketChunk, kEdgarChunk, kPointChunk };
enum { kVestibuleSpot = 1, kEdgarSpot, kPosterSpot, kBookSpot, kSignSpot };

void NextBigThingEngine::enterCoatCheck() {
	static const AnimationState edgarStates[] = {
		{0, 0, kEdgarActs}, {1, 53, kEdgarStopsActing}, {53, 1, kEdgarRests}, {54, 121, kEdgarAsks}, {121, 121, kEdgarAsks},
		{140, 189, kEdgarListens}, {295, 305, kEdgarComes}, {310, 320, kEdgarComes}, {190, 190, kEdgarGoesBack},
		{264, 261, kEdgarIsShy}, {242, 242, kEdgarRecovers}, {261, 264, kEdgarListens}, {266, 290, kEdgarRests}
	};
	const uint kActingFrames = 52;
	Actor &edgar = _actors[kEdgar];
	edgar.setStates(edgarStates);
	if (_state.flags[kVisitedCoatCheck]) {
		edgar.set(kEdgarActs);
		edgar.setFrame(1 + _random.getRandomNumber(kActingFrames - 1));
	} else {
		edgar.set(kEdgarTurnsHead);
	}
	_edgarWanted = kEdgarRests;
	_room.hotspots[kEdgarSpot].nameVariant = _state.flags[kTakenJacket] ? 1 : 0;
}

bool NextBigThingEngine::playCoatCheckEntrance() {
	const RoomInfo::Hotspot &edgar = _room.hotspots[kEdgarSpot];
	if (_state.flags[kVisitedCoatCheck])
		return false;
	placePlayer(Common::Point(1883, 1076), 7, 3);
	walkInView(edgar.walkPoint, edgar.facing);
	talkToEdgar();
	_state.flags[kVisitedCoatCheck] = 1;
	return true;
}

void NextBigThingEngine::drawCoatCheck() {
	const Actor &edgar = _actors[kEdgar];
	drawAnimation(kPumpkinChunk, _time / kFrameTime % 49);
	drawAnimation(_state.flags[kTakenJacket] ? kEdgarChunk : kEdgarWithJacketChunk,
		edgar.frame() + (isEdgarStill() ? face(_speaking && (_together || !isPlayerTalking())) : 0));
	drawActor(false);
}

void NextBigThingEngine::advanceEdgar() {
	// He plays his part in front of the window until the player calls him. Now and then he does not hear it at once.
	const uint kLastToCome = 84, kHalfWay = 172;
	Actor &edgar = _actors[kEdgar];
	const bool wanted = _edgarWanted != kEdgarRests, asks = _edgarWanted == kEdgarAsks;
	const bool sometimes = _random.getRandomNumber(99) < 10;
	switch (edgar.state()) {
	case kEdgarRests:
		if (wanted)
			edgar.set(asks ? kEdgarActs : kEdgarTurns);
		else if (sometimes)
			edgar.set(kEdgarActs);
		break;
	case kEdgarActs:
		if (wanted && edgar.isAtEnd())
			edgar.set(asks ? kEdgarTurnsHead : kEdgarBreaksOff);
		else
			edgar.advance();
		break;
	case kEdgarTurnsHead:
		if (wanted && !asks && edgar.frame() == kLastToCome)
			edgar.set(kEdgarBreaksOff);
		else
			edgar.advance();
		break;
	case kEdgarAsks:
		if (wanted && !asks)
			edgar.set(kEdgarComes);
		break;
	case kEdgarBreaksOff:
	case kEdgarTurns:
		if (edgar.isAtEnd()) {
			edgar.set(kEdgarComes);
			edgar.setFrame(kHalfWay);
		} else {
			edgar.advance();
		}
		break;
	case kEdgarListens:
		if (_edgarWanted == kEdgarIsShy)
			edgar.set(kEdgarGetsShy);
		else if (!wanted || asks)
			edgar.set(kEdgarGoesBack);
		break;
	case kEdgarIsShy:
		if (wanted ? _edgarWanted != kEdgarIsShy : sometimes)
			edgar.set(kEdgarRecovers);
		break;
	default:
		edgar.advance();
		break;
	}
}

bool NextBigThingEngine::isEdgarStill() const {
	const byte state = _actors[kEdgar].state();
	return state == kEdgarAsks || state == kEdgarListens || state == kEdgarIsShy;
}

void NextBigThingEngine::coatCheckAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kEdgarSpot:
		edgarAction(verb, item);
		break;
	case kPosterSpot:
		posterAction(verb, item);
		break;
	case kBookSpot:
		bookAction(verb, item);
		break;
	case kSignSpot:
		say(item ? 23 : verb == kLook ? 20 : 21, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::edgarAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kTalk) {
			talkToEdgar();
		} else if (!flags[kTakenKit]) {
			say(2, 0);
		} else if (!flags[kTakenJacket]) {
			say(2, 3);
		} else {
			say(2, flags[kSeenEdgar] ? 4 + _random.getRandomNumber(2) : 0);
			flags[kSeenEdgar] = 1;
		}
		break;
	case kGlasses:
	case kPigment:
	case kVest:
		if (flags[kTakenKit]) {
			say(4, 0);
			addToKit(item == kGlasses ? kAddedGlasses : item == kPigment ? kAddedPigment : kAddedVest);
		} else {
			say(4, 10);
		}
		break;
	case kAlienKit:
		if (isKitComplete())
			dressEdgar();
		else
			say(7, 40);
		break;
	case kJacket:
		say(9, 0);
		break;
	default:
		inventoryLine(50, _random.getRandomBit());
		break;
	}
}

void NextBigThingEngine::dressEdgar() {
	const RoomInfo::Hotspot &edgar = _room.hotspots[kEdgarSpot];
	removeItem(kAlienKit);
	_edgarWanted = kEdgarAsks;
	say(7, 0);
	walkInView(edgar.walkPoint, edgar.facing);
	say(90, 10);
	waitForActor(kEdgar, kEdgarAsks);
	say(91, 10);
	_edgarWanted = kEdgarListens;
	say(7, 1);
	waitForActor(kEdgar, kEdgarListens);
	say(7, 2);
	say(7, 3);
	playMovie("VA04");

	_state.flags[kTakenJacket] = 1;
	_room.hotspots[kEdgarSpot].nameVariant = 1;
	say(7, 4);
	showGoal(3, TextStore::textId(_room.id, 7, 30));
	say(7, 5);
	say(7, 6);
	take(kJacket, 7, 10);
	say(7, 11);
	say(7, 12);
	say(7, 13);
	sayTogether(7, 15, 7, 14);
	say(7, 16);
	sayTogether(7, 21, 7, 20);
	say(7, 22);
	say(93, 51);
	_edgarWanted = kEdgarRests;
	say(7, 23);
}

void NextBigThingEngine::posterAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const RoomInfo::Hotspot &edgar = _room.hotspots[kEdgarSpot];
	const uint parts = flags[kAddedGlasses] + flags[kAddedPigment] + flags[kAddedVest];
	switch (item) {
	case kNoItem:
		break;
	case kAlienKit:
		// The color of the skin is what makes the difference.
		say(13, !parts ? 0 : isKitComplete() ? 3 : flags[kAddedPigment] ? 2 : 1);
		return;
	case kTapeRecorder:
		say(14, 0);
		return;
	default:
		say(12, 0);
		return;
	}
	if (verb == kUse) {
		say(15, flags[kTriedPoster] ? _random.getRandomBit() : 0);
		flags[kTriedPoster] = 1;
	} else if (flags[kTakenJacket]) {
		say(11, 11 + _random.getRandomBit());
	} else if (flags[kTakenKit]) {
		say(11, 10);
	} else {
		// Edgar could take the place of the star of the poster.
		flags[kTakenKit] = 1;
		_edgarWanted = kEdgarListens;
		say(11, 0);
		say(11, 1);
		walkInView(edgar.walkPoint, edgar.facing);
		animate(kPointChunk, 1, 5);
		playStep(0.61f, -1, true);
		animate(kPointChunk, 6, 36);
		playStep(0.61f, -1, true);
		animate(kPointChunk, 37, 38);
		say(11, 2);
		waitForActor(kEdgar, kEdgarListens);
		say(11, 3);
		say(11, 4);
		say(11, 5);
		_edgarWanted = kEdgarRests;
		showGoal(3, TextStore::textId(_room.id, 11, 6));
		take(kAlienKit, 11, 7);
	}
}

void NextBigThingEngine::bookAction(Verb verb, byte item) {
	const uint roll = _random.getRandomNumber(99);
	if (item)
		say(item == kPigment ? 18 : 19, 0);
	else if (!_state.flags[kAskedBook])
		say(verb == kLook ? 16 : 17, 0);
	else if (verb == kLook)
		say(16, roll < 65 ? 1 : 2);
	else
		say(17, roll < 50 ? 1 : 2);
}

void NextBigThingEngine::talkToEdgar() {
	byte *flags = _state.flags;
	setUpEdgarDialogue();
	if (!flags[kMetEdgar]) {
		_edgarWanted = kEdgarAsks;
		say(90, 0);
		waitForActor(kEdgar, kEdgarAsks);
		say(91, 0);
		_edgarWanted = kEdgarListens;
		say(90, 1);
		waitForActor(kEdgar, kEdgarListens);
		say(91, 1);
		say(90, 2);
		say(91, 2);
		say(90, 3);
		_edgarWanted = kEdgarIsShy;
		waitForActor(kEdgar, kEdgarIsShy);
		say(91, 3);
	} else {
		_edgarWanted = _random.getRandomNumber(99) < 20 ? kEdgarAsks : kEdgarListens;
		say(90, 10);
		if (_edgarWanted == kEdgarAsks) {
			waitForActor(kEdgar, kEdgarAsks);
			say(91, 10);
		}
	}
	_edgarWanted = kEdgarListens;
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 51);
			break;
		}
		edgarReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
	flags[kMetEdgar] = 1;
	_edgarWanted = kEdgarRests;
}

void NextBigThingEngine::setUpEdgarDialogue() {
	const byte *flags = _state.flags;
	const uint phase = flags[kChapter1Phase], kThoughts = 4;
	const uint thought = flags[kEdgarThoughts] < kThoughts ? flags[kEdgarThoughts] : _random.getRandomNumber(kThoughts - 1);
	const bool half = _random.getRandomBit();
	_dialogue.clear();
	if (phase < 2)
		_dialogue.setOption(0, 0, true, 1, 92, 0);
	else
		_dialogue.setOption(0, 1, true, 0, 92, 1, 93, 1);
	if (!flags[kTakenJacket]) {
		// How the player can get his jacket.
		if (!flags[kAskedBook])
			_dialogue.setOption(0, 2, true, 0, 92, 10, 93, 10);
		else if (!flags[kAskedBoxer])
			_dialogue.setOption(0, 3, true, 0, 92, 11, 93, 11);
		else
			_dialogue.setOption(0, 4, true, 0, 92, 14, 93, 14);
	} else if (phase == 2) {
		_dialogue.setOption(0, 8, true, 2, 92, 30, 93, flags[kAskedForWarning] ? 31 : 30);
	} else if (!flags[kTalkedToRobot]) {
		_dialogue.setOption(0, 5, true, 0, 92, 20, 93, 20);
	} else if (!flags[kAskedBeverley] || half) {
		_dialogue.setOption(0, 6, true, 0, 92, 22, 93, 22);
	} else {
		_dialogue.setOption(0, 7, true, 0, 92, 23, 93, 23);
	}
	if (flags[kTakenKit] && !flags[kTakenJacket])
		_dialogue.setOption(0, 13, true, 3, 92, 50);
	else
		_dialogue.setOption(0, 9 + thought, true, 0, 92, 40 + thought * 2, 93, 40 + thought * 2);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 51, 93, 51);

	// Edgar and his work.
	for (uint i = 0; i < 5; ++i)
		_dialogue.setOption(1, i, true, 1, 94, i, 95, i);
	_dialogue.setOption(1, 19, true, 0, 94, 20);

	// Dan.
	for (uint i = 0; i < 4; ++i)
		_dialogue.setOption(2, i, i < 3, 2, 94, 30 + i, 95, 30 + i);
	_dialogue.setOption(2, 4, true, 0, 94, 34);

	// The new Vulkan Flash.
	_dialogue.setOption(3, 0, true, 3, 96, 0, 97, 0);
	_dialogue.setOption(3, 1, true, 3, 96, 1, 97, 1);
	_dialogue.setOption(3, 2, true, 3, 96, 3, 97, 3);
	_dialogue.setOption(3, 3, true, 0, 96, 6);
}

void NextBigThingEngine::edgarReply(uint menu, uint option) {
	byte *flags = _state.flags;
	const bool sometimes = _random.getRandomNumber(99) < 25;
	switch (menu * 100 + option) {
	case 2:
		flags[kAskedBook] = 1;
		break;
	case 3:
		flags[kAskedBoxer] = 1;
		say(92, 12);
		say(93, 12);
		say(92, 13);
		say(93, 13);
		break;
	case 4:
		if (!flags[kAskedJacket] || sometimes) {
			flags[kAskedJacket] = 1;
			say(92, 15);
			say(93, 15);
			say(92, 16);
		}
		break;
	case 5:
		say(92, 21);
		break;
	case 6:
		flags[kAskedBeverley] = 1;
		break;
	case 7:
		if (!flags[kAskedBeverleysOffice] || sometimes) {
			flags[kAskedBeverleysOffice] = 1;
			say(92, 24);
		}
		break;
	case 8:
		flags[kAskedForWarning] = 1;
		say(92, 32);
		say(92, 33);
		break;
	case 9:
	case 10:
	case 11:
	case 12:
		flags[kEdgarThoughts] = MAX<uint>(flags[kEdgarThoughts], option - 8);
		say(92, 41 + (option - 9) * 2);
		break;
	case 19:
		if (!flags[kWatchedEdgar]) {
			flags[kWatchedEdgar] = 1;
			_edgarWanted = kEdgarRests;
			_actors[kEdgar].set(kEdgarGoesBack);
			waitForActor(kEdgar, kEdgarRests);
			_actors[kEdgar].set(kEdgarActs);
			wait(1000);
			say(92, 52);
		}
		break;
	case 104: {
		// When Edgar was a child. Each part of the movie waits for him.
		static const byte parts[] = {1, 25, 49, 63, 1};
		for (uint i = 0; i + 1 < ARRAYSIZE(parts); ++i) {
			if (!playMovie("VA05", true, parts[i], parts[i + 1] - 1))
				break;
			finishSpeech();
		}
		_closeup.free();
		say(95, 13);
		break;
	}
	case 202:
		_dialogue.showOption(2, 3);
		break;
	case 301:
		if (flags[kAskedHarrelson] < 2 && flags[kAskedHarrelson]++)
			say(96, 2);
		break;
	case 302:
		if (!flags[kAskedProducers]) {
			flags[kAskedProducers] = 1;
			say(96, 4);
			say(97, 4);
			say(96, 5);
		}
		break;
	default:
		break;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
