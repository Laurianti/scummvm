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
	kElevatorChunk = 4, kZelssiusChunk, kCutZelssiusChunk, kLizChunk, kNearRobotChunk, kFarRobotChunk, kUseMagnetChunk,
	kScratchRecordChunk, kCarsChunk, kEmptyCarsChunk, kMotorcycleChunk, kRecordChunk, kLeftSparkChunk, kRightSparkChunk,
	kTakeParachuteChunk, kSpeakersChunk, kMalletChunk
};
enum { kElevatorSpot = 1, kZelssiusSpot, kGramophoneSpot, kSpeakerSpot, kCarSpot, kOtherSpeakerSpot };
// Everything here goes round and round. The robots march while Zelssius beats his drums.
enum { kDrummer, kCars, kMotorcycle, kRecord, kLeftSpark, kRightSpark };
enum { kCarsComeNearer, kCarIsNear, kCarsGoAway };
// The record says one of its two lines after some steps of the robots. Now and then one hears some notes with the drums.
enum { kRecordPause, kRecordLine, kRecordEnd, kSpeakersFrame, kDrumNote, kDrumRounds };
enum { kRobotFrames = 14, kFirstNote = 102, kLastNote = 110, kLoudestSpeakers = 3, kRecordEffect = 4 };

void NextBigThingEngine::enterMachineHall() {
	static const AnimationState drummerStates[] = {{0, 27, 0}}, turnStates[] = {{0, 47, 0}}, sparkStates[] = {{0, 23, 0}};
	static const AnimationState carStates[] = {{0, 35, 1}, {36, 36, 2}, {37, 47, 0}};
	setUpElevator();
	_actors[kDrummer].setStates(drummerStates);
	_actors[kDrummer].setFrame(_random.getRandomNumber(13));
	_actors[kCars].setStates(carStates);
	_actors[kCars].setFrame(_random.getRandomNumber(35));
	_actors[kMotorcycle].setStates(turnStates);
	_actors[kMotorcycle].setFrame(_random.getRandomNumber(47));
	_actors[kRecord].setStates(turnStates);
	_actors[kRecord].setFrame(_random.getRandomNumber(47));
	for (uint spark = kLeftSpark; spark <= kRightSpark; ++spark) {
		_actors[spark].setStates(sparkStates);
		_actors[spark].setFrame(_random.getRandomNumber(23));
	}
	_sceneValues[kRecordPause] = 1 + _random.getRandomNumber(9);
	_sceneValues[kRecordLine] = _random.getRandomBit();
	_map.change(RoomMap::kZone, 2, 0);
	_room.hotspots[kOtherSpeakerSpot].name = kSpeakerSpot;
	updateMachineHall();
}

void NextBigThingEngine::updateMachineHall() {
	const byte *flags = _state.flags;
	if (flags[kSeenGramophone514])
		_room.hotspots[kGramophoneSpot].approaches[kLook] = RoomInfo::kTurn;
	if (flags[kTookParachute514]) {
		_room.hotspots[kCarSpot].approaches[kUse] = RoomInfo::kTurn;
		_room.hotspots[kCarSpot].arrow = 1;
	}
}

bool NextBigThingEngine::playMachineHallEntrance(bool atOnce) {
	byte &visited = _state.flags[kVisitedRoom514];
	if (!visited)
		_sceneValues[kRecordPause] = 100;
	comeFromElevator(atOnce);
	if (!visited) {
		say(0, 0);
		say(0, 10);
		say(0, 1);
		say(0, 11);
		_sceneValues[kRecordPause] = 10;
		_sceneValues[kRecordLine] = 0;
		visited = 1;
	}
	return true;
}

void NextBigThingEngine::drawMachineHall() {
	const byte *flags = _state.flags;
	const uint beat = _actors[kDrummer].frame(), step = beat % kRobotFrames;
	drawActor(1);
	drawAnimation(kElevatorChunk, _actors[kElevator].frame());
	drawAnimation(flags[kTookPieceOfApron514] ? kCutZelssiusChunk : kZelssiusChunk, beat);
	drawAnimation(kFarRobotChunk, step);
	drawAnimation(flags[kTookParachute514] ? kEmptyCarsChunk : kCarsChunk, _actors[kCars].frame());
	drawAnimation(kMotorcycleChunk, _actors[kMotorcycle].frame());
	drawAnimation(kLeftSparkChunk, _actors[kLeftSpark].frame());
	drawAnimation(kRightSparkChunk, _actors[kRightSpark].frame());
	drawAnimation(kMalletChunk, beat);
	drawAnimation(kRecordChunk, _actors[kRecord].frame());
	drawAnimation(kSpeakersChunk, _sceneValues[kSpeakersFrame]);
	drawAnimation(kNearRobotChunk, step);
	drawActor(0);
}

void NextBigThingEngine::advanceMachineHall() {
	advanceElevator(0.2f);
	for (uint i = kDrummer; i <= kRightSpark; ++i)
		_actors[i].advance();
	const uint beat = _actors[kDrummer].frame();
	int &pause = _sceneValues[kRecordPause], &line = _sceneValues[kRecordLine], &speakers = _sceneValues[kSpeakersFrame];
	if (beat % kRobotFrames == 0 && --pause <= 0) {
		_sceneValues[kRecordEnd] = gameTime() +
			_audio.playVoice(TextStore::textId(_room.id, 0, line), _ownEffects[kRecordEffect], GameAudio::kRecorded);
		pause = 10;
		line = !line;
	}
	// The speakers shake with the voice.
	if ((int)gameTime() > _sceneValues[kRecordEnd] && !(_speaking && !isPlayerTalking()))
		speakers = 0;
	else if (!speakers || (speakers < kLoudestSpeakers && _random.getRandomBit()))
		speakers = MIN<int>(speakers + 1 + _random.getRandomBit(), kLoudestSpeakers);
	else
		speakers = MAX<int>(speakers - 1 - _random.getRandomBit(), 0);
	advanceDrums(beat);
}

void NextBigThingEngine::advanceDrums(uint beat) {
	int &note = _sceneValues[kDrumNote], &rounds = _sceneValues[kDrumRounds];
	if (!note && _random.getRandomNumber(149) == 1) {
		rounds = 2 + _random.getRandomNumber(5);
		note = kFirstNote;
	}
	const bool strong = !beat, weak = beat == kRobotFrames;
	if (strong || weak)
		playEffect(_ownEffects[strong ? 2 : 3], strong ? 101 : 100, 0.8f, 1);
	// The first note comes with the weaker beat, and the last one goes before it.
	if ((weak && note) || (strong && note > kFirstNote)) {
		playEffect(note++);
	} else if (note == kLastNote && beat == 7) {
		playEffect(note);
		note = rounds-- > 0 ? kFirstNote : 0;
	}
}

void NextBigThingEngine::machineHallAction(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kElevatorSpot:
		takeElevator();
		break;
	case kZelssiusSpot:
		drummerAction(verb, item);
		break;
	case kGramophoneSpot:
		gramophoneAction(verb, item);
		break;
	case kSpeakerSpot:
	case kOtherSpeakerSpot:
		if (item)
			say(21, _state.flags[kUsedMagnetWithGramophone514]);
		else if (verb == kLook)
			say(19, nextLine(kSeenLoudspeaker514, 2));
		else
			say(20, nextLine(kUsedLoudspeaker514, 2));
		break;
	case kCarSpot:
		carAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::drummerAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kTalk)
			talkToDrummer();
		else if (!flags[kTalkedToDrZelssius514])
			say(2, 0);
		else if (!flags[kUsedCrankWithDrZelssius514])
			say(2, flags[kSeenDrZelssius514] ? _random.getRandomBit() : 1);
		else
			say(2, flags[kFeltNothing514] ? _random.getRandomNumber(2) : 2);
		if (verb == kLook && flags[kTalkedToDrZelssius514])
			flags[flags[kUsedCrankWithDrZelssius514] ? kFeltNothing514 : kSeenDrZelssius514] = 1;
		break;
	case kDreamTickets:
		say(4, 0);
		break;
	case kDreamBracelet:
		say(5, 0);
		break;
	case kClamp:
		say(6, 0);
		break;
	case kMagnet:
		animate(kLizChunk, 70, 111);
		say(7, 0);
		break;
	case kTomTom:
		say(8, 0);
		break;
	case kApple:
		say(9, 0);
		break;
	case kKnife:
		if (flags[kTookPieceOfApron514]) {
			say(10, 3);
			break;
		}
		say(10, 0);
		animate(kLizChunk, 114, 129);
		flags[kTookPieceOfApron514] = 1;
		take(kPieceOfApron, 10, 1);
		say(10, 2);
		break;
	case kDoll:
		// A real voodoo doll needs something of him and something that he likes.
		say(11, (flags[kTookPieceOfApron514] > 0) + (flags[kTookTickets517] > 0));
		break;
	case kDreamCrank: {
		byte &used = flags[kUsedCrankWithDrZelssius514];
		if (!used)
			say(12, 0);
		if (used == 1) {
			say(12, 2);
		} else {
			animate(kLizChunk, 38, 67);
			say(12, 1);
		}
		used = MIN(used + 1, 2);
		break;
	}
	default:
		break;
	}
}

void NextBigThingEngine::talkToDrummer() {
	const RoomInfo::Hotspot &zelssius = _room.hotspots[kZelssiusSpot];
	byte &talked = _state.flags[kTalkedToDrZelssius514];
	if (!talked) {
		say(3, 0);
		walkInView(zelssius.walkPoint, zelssius.facing);
		say(3, 1);
		wait(2000);
		say(3, 2);
		animate(kLizChunk, 2, 35);
		talked = 1;
		say(3, 3);
	} else if (talked == 1 || _random.getRandomNumber(9) < 8) {
		say(3, 4);
		wait(160);
		say(3, 5);
		talked = 2;
	} else {
		walkInView(zelssius.walkPoint, zelssius.facing);
		animate(kLizChunk, 2, 35);
		say(3, 4);
	}
}

void NextBigThingEngine::gramophoneAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(13, nextLine(kSeenGramophone514, 2));
			updateMachineHall();
		} else {
			say(14, nextLine(kUsedGramophone514, 2));
		}
		break;
	case kMagnet:
		walkTo(854, 894, _room.hotspots[kZelssiusSpot].facing);
		animate(kUseMagnetChunk, 2, 26);
		playEffect(120, 0.43f);
		animate(kUseMagnetChunk, 27, 38);
		playEffect(121, 0.43f);
		animate(kUseMagnetChunk, 39, 51);
		say(15, 0);
		flags[kUsedMagnetWithGramophone514] = 1;
		break;
	case kClamp:
		say(16, 0);
		break;
	case kKnife:
		if (!flags[kUsedKnifeWithGramophone514])
			say(17, 0);
		scratchRecord();
		flags[kUsedKnifeWithGramophone514] = 1;
		say(17, 1);
		break;
	case kDreamCrank:
		say(18, 0);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::scratchRecord() {
	animate(kScratchRecordChunk, 2, 3);
	playStep(0.47f);
	animate(kScratchRecordChunk, 4, 13);
	playEffect(122, 0.48f);
	animate(kScratchRecordChunk, 14, 17);
	hold(kScratchRecordChunk, 17);
	wait(1000);
	const int line = _sceneValues[kRecordLine];
	animate(kScratchRecordChunk, 16, 2);
	playStep(0.47f);
	animate(kScratchRecordChunk, 1, 1);
	// Then she listens to what it says.
	if (line == _sceneValues[kRecordLine])
		_sceneValues[kRecordPause] = 1;
	while (running() && (line == _sceneValues[kRecordLine] || (int)gameTime() < _sceneValues[kRecordEnd]) && !poll(false))
		tick();
}

void NextBigThingEngine::carAction(Verb verb, byte item) {
	byte &took = _state.flags[kTookParachute514];
	if (item) {
		say(item == kDreamCrank ? 24 : 25, 0);
	} else if (verb == kLook) {
		say(22, took ? 1 + nextLine(kSeenCar514, 2) : 0);
	} else if (!took) {
		waitForActor(kCars, kCarIsNear);
		animate(kTakeParachuteChunk, 2, 8);
		took = 1;
		updateMachineHall();
		take(kDreamParachute, 23, 0);
	} else {
		say(23, took == 1 ? 1 : 1 + _random.getRandomBit());
		took = 2;
	}
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
