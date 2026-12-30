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
	kPazzoChunk = 4, kDuckyChunk, kStopChunk, kBoothChunk = 8, kUseRemoteChunk = 11, kFarPropsChunk = 13, kNearPropsChunk,
	kTakePropsChunk
};
enum {
	kExitSpot = 1, kToolsSpot, kRabbitSpot, kCarrotSpot, kPyramidSpot, kPazzoSpot, kDuckySpot, kSarcophagusSpot, kBoothSpot,
	kVomitoriumSpot, kPropsSpot, kFirstBackSpot, kSecondBackSpot, kFloorSpot, kOtherExitSpot, kSharedSpot
};
enum { kBoothFrame };
enum { kPazzo, kDucky };
enum { kPazzoSpeaker = 30, kDuckySpeaker };

void NextBigThingEngine::enterTheater() {
	// Pazzo leans forward to talk, and Ducky turns to him. For his trick Ducky goes away.
	static const AnimationState pazzoStates[] = {{0, 0, 0}, {19, 21, 2}, {22, 22, 2}, {21, 19, 0}};
	static const AnimationState duckyStates[] = {{0, 0, 0}, {1, 5, 2}, {6, 6, 2}, {5, 1, 0}, {25, 74, 5}, {74, 74, 5}};
	_actors[kPazzo].setStates(pazzoStates);
	_actors[kDucky].setStates(duckyStates);
	_room.hotspots[kFirstBackSpot].name = _room.hotspots[kSecondBackSpot].name = _room.hotspots[kOtherExitSpot].name = kExitSpot;
	_map.change(RoomMap::kZone, 2, 0);
	_map.change(RoomMap::kZone, 9, 0);
	// A saved game can be near the things of the magician.
	if (!_way)
		showProps(_state.position.y > kHeight);
	updateTheater();
}

void NextBigThingEngine::updateTheater() {
	// Where there is nothing one sees only the floor.
	const byte *flags = _state.flags;
	const bool trick = flags[kSeenTrick305], pyramid = flags[kUsedMagicWandWithSpinningTopHat309];
	const byte thing = !pyramid ? kRabbitSpot : flags[kTookPyramid305] ? kFloorSpot : kPyramidSpot;
	_map.change(RoomMap::kHotspot, kToolsSpot, trick && !flags[kTookMagicWand305] ? kToolsSpot : kFloorSpot);
	_map.change(RoomMap::kHotspot, kCarrotSpot, trick ? kCarrotSpot : kFloorSpot);
	_map.change(RoomMap::kHotspot, kRabbitSpot, trick && !pyramid ? kRabbitSpot : kFloorSpot);
	_map.change(RoomMap::kHotspot, kPyramidSpot, trick && pyramid ? thing : (uint)kFloorSpot);
	_map.change(RoomMap::kHotspot, kSharedSpot, trick ? thing : (uint)kFloorSpot);
}

void NextBigThingEngine::showProps(bool close) {
	// The lower half of the picture is a corner of the stage, seen from near.
	_room.scrolling.top = _room.scrolling.bottom = close ? kHeight : 0;
}

bool NextBigThingEngine::playTheaterEntrance(uint way) {
	byte *flags = _state.flags;
	if (flags[kMetPazzo305])
		return false;
	comeIn(way, false);
	say(90, 0);
	walkToSpot(kSarcophagusSpot);
	animate(kStopChunk, 1, 5);
	playStep(0.48f);
	animate(kStopChunk, 6, 7);
	startLine(_texts.find(TextStore::textId(_room.id, 91, 0)));
	animate(kStopChunk, 8, 14);
	playStep(0.49f);
	animate(kStopChunk, 15, 16);
	playStep(0.49f);
	animate(kStopChunk, 17, 17);
	turnPlayer(facingSpot(kPazzoSpot));
	finishSpeech();
	talkToPazzo(false);
	flags[kMetPazzo305] = 1;
	return true;
}

void NextBigThingEngine::drawTheater() {
	drawActor(true);
	drawAnimation(kPazzoChunk, _actors[kPazzo].frame() + (isPazzoStill() ? face(_speaking && _speaker == kPazzoSpeaker) : 0));
	drawAnimation(kBoothChunk, _sceneValues[kBoothFrame]);
	drawProps(kNearPropsChunk);
	drawAnimation(kDuckyChunk,
		_actors[kDucky].frame() + (_actors[kDucky].state() == 2 ? face(_speaking && _speaker == kDuckySpeaker) : 0));
	drawActor(false);
	drawProps(kFarPropsChunk);
}

bool NextBigThingEngine::isPazzoStill() const {
	return _actors[kPazzo].state() == 0 || _actors[kPazzo].state() == 2;
}

void NextBigThingEngine::drawProps(uint chunk) {
	// The hat with the wand, the carrot, and the rabbit or the pyramid.
	const byte *flags = _state.flags;
	if (!flags[kSeenTrick305])
		return;
	if (!flags[kTookMagicWand305])
		drawAnimation(chunk, 0);
	drawAnimation(chunk, 1);
	if (!flags[kUsedMagicWandWithSpinningTopHat309])
		drawAnimation(chunk, 2);
	else if (!flags[kTookPyramid305])
		drawAnimation(chunk, 3);
}

void NextBigThingEngine::advanceTheater() {
	static const struct {
		byte frame, sample;
		float side, volume;
	} steps[] = {{40, 54, 0.45f, 0.5f}, {47, 55, 0.46f, 0.5f}, {54, 54, 0.46f, 0.3f}, {61, 55, 0.46f, 0.2f}, {68, 54, 0.46f, 0.1f}};
	Actor &ducky = _actors[kDucky];
	_actors[kPazzo].advance();
	ducky.advance();
	if (ducky.state() != 4)
		return;
	for (const auto &step : steps) {
		if (ducky.frame() == step.frame)
			playEffect(step.sample, step.side, step.volume);
	}
	// Before the trick the theater gets dark.
	if (ducky.frame() == 43)
		fadeLight(0, 0.04f);
}

void NextBigThingEngine::theaterAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kToolsSpot:
		if (verb == kLook) {
			say(2, 0);
		} else {
			animate(kTakePropsChunk, 2, 6);
			addItem(kTopHat);
			flags[kTookMagicWand305] = 1;
			take(kMagicWand, 3, 0);
			updateTheater();
		}
		break;
	case kRabbitSpot:
		rabbitAction(verb, item);
		break;
	case kCarrotSpot:
		carrotAction(verb, item);
		break;
	case kPyramidSpot:
		if (verb == kLook) {
			say(15, 0);
		} else {
			animate(kTakePropsChunk, 10, 15);
			flags[kTookPyramid305] = 1;
			take(kPyramid, 16, 0);
			updateTheater();
		}
		break;
	case kPazzoSpot:
		pazzoAction(verb, item);
		break;
	case kDuckySpot:
		duckyAction(verb, item);
		break;
	case kSarcophagusSpot:
		theaterSarcophagusAction(verb, item);
		break;
	case kBoothSpot:
		theaterBoothAction(verb, item);
		break;
	case kVomitoriumSpot:
		if (verb == kLook) {
			say(42, nextLine(kSeenVomitorium305, 2));
		} else if (flags[kWentToVomitorium305] < 2) {
			// The second time there is one more line.
			const bool first = !flags[kWentToVomitorium305]++;
			say(43, first ? 0 : 1);
			if (!first)
				say(43, 2);
		} else {
			say(43, _random.getRandomBit() * 2);
		}
		break;
	case kPropsSpot:
		showProps(true);
		placePlayer(Common::Point(758, 2099), 4);
		break;
	case kFirstBackSpot:
	case kSecondBackSpot:
		showProps(false);
		placePlayer(_room.hotspots[kPropsSpot].walkPoint, _room.hotspots[kPropsSpot].facing);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::rabbitAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(4, 0);
		} else {
			say(5, 0);
			say(5, 1);
		}
		break;
	case kMagicWand:
		say(6, 0);
		break;
	case kTopHat:
		say(7, 0);
		break;
	default:
		say(8, 0);
		break;
	}
}

void NextBigThingEngine::carrotAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(9, nextLine(kSeenCarrot305, 3));
		else
			say(10, nextLine(kUsedCarrot305, 2));
		break;
	case kMagicWand:
		say(6, 0);
		break;
	case kTopHat:
		say(12, 0);
		break;
	case kBeetle:
		say(13, 0);
		break;
	default:
		say(8, 0);
		break;
	}
}

void NextBigThingEngine::pazzoAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(17, nextLine(kSeenPazzo305, 3));
		else
			talkToPazzo(false);
		break;
	case kRemoteControl:
		say(19, 0);
		break;
	case kStaff:
		say(21, 0);
		break;
	case kTempleBat:
	case kDagger:
		say(22, 0);
		if (!flags[kUsedBatWithPazzo305]++)
			say(22, 1);
		break;
	case kCoin:
		say(23, 0);
		break;
	case kBookOfTheDead:
		say(24, 0);
		break;
	default:
		say(20, 0);
		break;
	}
}

void NextBigThingEngine::duckyAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(25, nextLine(kSeenDucky305, 3));
		else
			talkToPazzo(true);
		break;
	case kRemoteControl:
		say(19, 0);
		break;
	case kStaff:
		say(21, 0);
		break;
	case kTempleBat:
	case kDagger:
		say(22, 0);
		if (!flags[kUsedBatWithDucky305]++)
			say(22, 1);
		break;
	case kCoin:
		say(31, 0);
		break;
	case kBookOfTheDead:
		say(24, 0);
		break;
	default:
		say(28, 0);
		if (flags[kUsedTopHatWithDucky305] && _random.getRandomNumber(99) < 20)
			say(28, 1);
		flags[kUsedTopHatWithDucky305] = 1;
		break;
	}
}

void NextBigThingEngine::theaterSarcophagusAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(33, nextLine(kSeenSarcophagus305, 3));
		} else if (verb == kTalk) {
			say(34, 0);
			wait(2000);
			say(34, 1);
		} else {
			say(35, nextLine(kUsedSarcophagus305, 6));
		}
		break;
	case kRemoteControl:
		say(36, 0);
		break;
	default:
		say(35, nextLine(kUsedSarcophagus305, 6));
		break;
	}
}

void NextBigThingEngine::theaterBoothAction(Verb verb, byte item) {
	byte &tries = _state.flags[kWentToTeletransporterBooth305];
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(38, nextLine(kSeenTeletransporterBooth305, 3));
		} else if (!tries) {
			tries = 1;
			say(39, 0);
			say(39, 1);
		} else {
			say(39, tries == 1 ? 2 : _random.getRandomBit() * 2);
			tries = 2;
		}
		break;
	case kRemoteControl:
		useRemoteControl();
		say(40, nextLine(kUsedRemoteControlWithTeletransporterBooth305, 3));
		break;
	default:
		say(41, 0);
		break;
	}
}

void NextBigThingEngine::useRemoteControl() {
	// The booth opens and closes.
	animate(kUseRemoteChunk, 1, 11);
	playEffect(53, 0.75f);
	animate(kUseRemoteChunk, 12, 13);
	playEffect(53, 0.75f);
	playEffect(50, 0.81f);
	playEffect(_ownEffects[9], 52, 0.81f, 0, GameAudio::kLoop);
	_ownEffects[9].fadeTo(0.7f, 500);
	for (uint frame = 1; running() && frame <= 12; ++frame) {
		_sceneValues[kBoothFrame] = frame;
		hold(kUseRemoteChunk, MIN<uint>(13 + frame, 22));
		wait(kFrameTime);
	}
	wait(500);
	animate(kUseRemoteChunk, 23, 26);
	playEffect(53, 0.75f);
	animate(kUseRemoteChunk, 27, 28);
	playEffect(51, 0.78f);
	_ownEffects[9].fadeOut(1000);
	for (uint frame = 11; running() && frame; --frame) {
		_sceneValues[kBoothFrame] = frame;
		hold(kUseRemoteChunk, 40 - frame);
		wait(kFrameTime);
	}
	_sceneValues[kBoothFrame] = 0;
	animate(kUseRemoteChunk, 40, 40);
}

void NextBigThingEngine::setUpPazzoDialogue() {
	const byte *flags = _state.flags;
	_dialogue.clear();
	_dialogue.setOption(0, 0, false, 0, 92, 0, 93, 0);
	_dialogue.setOption(0, 1, false, 0, 92, 1, 93, 1);
	_dialogue.setOption(0, 2, false, 0, 92, 6, 93, 6);
	_dialogue.showOption(0, flags[kAsked305_92_0]);
	_dialogue.setOption(0, 3, true, 1, 92, 10);
	_dialogue.setOption(0, 19, true, Dialogue::kEnd, 92, 11, 93, 11);
	_dialogue.setOption(1, 0, true, 1, 94, 0, 95, 0);
	_dialogue.setOption(1, 1, true, 1, 94, 1, 95, 1);
	_dialogue.setOption(1, 2, false, 1, 94, 2);
	_dialogue.setOption(1, 3, false, 1, 94, 3);
	_dialogue.setOption(1, 4, false, 1, 94, 4);
	if (flags[kAsked305_94_1]) {
		if (!flags[kSeenTrick305])
			_dialogue.showOption(1, 2);
		else if (!flags[kTookMagicWand305])
			_dialogue.showOption(1, 3);
		_dialogue.showOption(1, 4);
	}
	if (flags[kTookMagicWand305])
		_dialogue.setOption(1, 5, true, 1, 94, 12);
	_dialogue.setOption(1, 19, true, 0, 94, 14);
}

void NextBigThingEngine::talkToPazzo(bool ducky) {
	byte *flags = _state.flags;
	setUpPazzoDialogue();
	if (!flags[kTalkedToPazzo305]) {
		for (uint i = 1; i <= 4; ++i) {
			say(90, i);
			say(91, i);
		}
		flags[kTalkedToPazzo305] = 1;
	} else if (!ducky) {
		say(90, 10);
		say(91, 10);
	} else {
		// Pazzo answers for him, and Dan turns.
		say(90, 10);
		startLine(_texts.find(TextStore::textId(_room.id, 91, 11)));
		turnPlayer(facingSpot(kPazzoSpot));
		finishSpeech();
	}
	_inConversation = true;
	while (running()) {
		const int option = choose();
		if (option < 0) {
			say(92, 11);
			say(93, 11);
			break;
		}
		pazzoReply(_dialogue.menu(), option);
		if (!_dialogue.advance())
			break;
	}
	_inConversation = false;
}

void NextBigThingEngine::pazzoReply(uint menu, uint option) {
	byte *flags = _state.flags;
	switch (menu * 100 + option) {
	case 1:
		callDucky();
		say(93, 2);
		waitForActor(kDucky, 2);
		say(92, 3);
		say(93, 4);
		sendDucky();
		waitForActor(kPazzo, 0);
		say(93, 5);
		// fall through
	case 0:
	case 2:
		flags[kAsked305_92_0] = (1 + flags[kAsked305_92_0]) % 3;
		_dialogue.showOption(0, flags[kAsked305_92_0]);
		break;
	case 101:
		if (!flags[kAsked305_94_1]) {
			flags[kAsked305_94_1] = 1;
			_dialogue.showOption(1, 2);
			_dialogue.showOption(1, 4);
		}
		break;
	case 102:
	case 103:
		// A trick, and later the same one again.
		callDucky();
		say(95, 2);
		waitForActor(kDucky, 2);
		_actors[kDucky].set(4);
		waitForActor(kDucky, 5);
		_musics[kTempleMusic].leave();
		playMovie("VC03");
		_light = _lightWanted = 1;
		_actors[kPazzo].set(0);
		_actors[kDucky].set(0);
		if (option == 2) {
			flags[kSeenTrick305] = 1;
			updateTheater();
		}
		break;
	case 104: {
		const bool fresh = flags[kAsked305_94_4] < 3;
		const uint thought = nextLine(kAsked305_94_4, 3);
		callDucky();
		say(95, 4);
		waitForActor(kDucky, 2);
		if (thought == 2) {
			say(94, 10);
			say(94, 11);
		} else {
			say(94, 5 + thought);
			say(95, fresh ? 5 + thought : 5);
		}
		sendDucky();
		break;
	}
	case 105: {
		_actors[kPazzo].set(1);
		waitForActor(kPazzo, 2);
		say(95, 12);
		// The song is not in the files of the game.
		wait(12000);
		_actors[kPazzo].set(3);
		if (!flags[kAsked305_94_12]) {
			flags[kAsked305_94_12] = 1;
			say(94, 13);
			say(95, 13);
		}
		break;
	}
	default:
		break;
	}
}

void NextBigThingEngine::callDucky() {
	_actors[kPazzo].set(1);
	waitForActor(kPazzo, 2);
	_actors[kDucky].set(1);
}

void NextBigThingEngine::sendDucky() {
	_actors[kPazzo].set(3);
	_actors[kDucky].set(3);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
