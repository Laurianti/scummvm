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

enum { kBoothChunk = 6, kBeltChunk, kTakeBeltChunk, kTrapdoorChunk, kPaintChunk, kRopeChunk, kRestChunk };
enum { kExitSpot = 1, kBeltSpot, kTrapdoorSpot, kPosterSpot, kBoothSpot, kBoilerSpot, kSofaSpot, kNewspapersSpot };

void NextBigThingEngine::enterStoreroom() {
	_map.change(RoomMap::kZone, 1, 0);
	_map.change(RoomMap::kZone, 2, 0);
	updateStoreroom();
}

void NextBigThingEngine::updateStoreroom() {
	const byte *flags = _state.flags;
	// The belt is on the trapdoor, and the booth in front of the sofa.
	const bool open = flags[kUsedBeltWithTobby202], taken = flags[kTookBelt206], booth = flags[kAsked204_92_23];
	_map.change(RoomMap::kHotspot, 2, taken ? 0 : 2);
	_map.change(RoomMap::kHotspot, 3, open ? 3 : 0);
	_map.change(RoomMap::kHotspot, 9, open ? 3 : taken ? 0 : 2);
	_map.change(RoomMap::kHotspot, 5, booth ? 5 : 0);
	_map.change(RoomMap::kHotspot, 10, booth ? 5 : 7);
	if (flags[kUsedSprayCansWithTeletransporterBooth206] == 1)
		_room.hotspots[kBoothSpot].nameVariant = 1;
	if (flags[kUsedSofa206] > 0)
		_room.hotspots[kSofaSpot].approaches[kUse] = RoomInfo::kWalk;
}

bool NextBigThingEngine::playStoreroomEntrance(uint way, bool atOnce) {
	byte *flags = _state.flags;
	switch (way) {
	case 1:
		if (!flags[kVisitedRoom206]) {
			playMovie("VB01");
			placePlayer(Common::Point(1632, 590), 6);
			showGoal(6, TextStore::textId(_room.id, 0, 30));
			playNoise(2, 3, 0.5f, 0.3f);
			playEffect(_ownEffects[9], 59, 0.8f, 0.9f, GameAudio::kLoop);
			say(0, 40);
			wait(160);
			say(0, 41);
			say(0, 42);
			_ownEffects[9].stop();
			walkTo(1364, 625, 5);
			playMusic(kStoreroomMusic, 15, kMusicVolume, 0.5f, kMusicFade);
			say(0, 43);
			walkTo(1022, 765, 5);
			++flags[kVisitedRoom206];
		} else {
			comeIn(way, atOnce);
		}
		return true;
	case 2:
		playMovie("VB23");
		placePlayer(Common::Point(930, 719), 3);
		say(0, 45);
		return true;
	case 3:
		placePlayer(Common::Point(636, 739), 5);
		if (!atOnce) {
			_musics[kMovieMusic].fadeOut(500);
			playMovie("VB05");
			speak(TextStore::textId(kMansionByDay, 7, 30));
		}
		return true;
	default:
		return false;
	}
}

void NextBigThingEngine::drawStoreroom() {
	const byte *flags = _state.flags;
	drawActor(true);
	if (flags[kAsked204_92_23])
		drawAnimation(kBoothChunk, flags[kUsedSprayCansWithTeletransporterBooth206] ? 1 : 0);
	if (!flags[kTookBelt206])
		drawAnimation(kBeltChunk, 0);
	drawActor(false);
	if (flags[kUsedBeltWithTobby202] == 1)
		drawAnimation(kTrapdoorChunk, 0);
}

void NextBigThingEngine::storeroomAction(byte spot, Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (spot) {
	case kExitSpot:
		if (!_atOnce)
			walkTo(1632, 590, _room.hotspots[kBeltSpot].facing);
		enter(kBackyard, 2, _atOnce);
		break;
	case kBeltSpot:
		if (verb == kLook) {
			flags[kSeenBelt206] = 1;
			say(2, 0);
		} else {
			if (!flags[kSeenBelt206]) {
				flags[kSeenBelt206] = 1;
				say(2, 0);
			}
			walkToSpot(kBeltSpot);
			animate(kTakeBeltChunk, 1, 3);
			playStep(0.22f);
			animate(kTakeBeltChunk, 4, 6);
			flags[kTookBelt206] = 1;
			take(kBelt, 3, 0);
			updateStoreroom();
		}
		break;
	case kTrapdoorSpot:
		trapdoorAction(verb, item);
		break;
	case kPosterSpot:
		storeroomPosterAction(verb, item);
		break;
	case kBoothSpot:
		boothAction(verb, item);
		break;
	case kBoilerSpot:
		boilerAction(verb, item);
		break;
	case kSofaSpot:
		sofaAction(verb, item);
		break;
	case kNewspapersSpot:
		newspapersAction(verb, item);
		break;
	default:
		break;
	}
}

void NextBigThingEngine::trapdoorAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kChapter2Phase]) {
				say(4, 0);
			} else if (flags[kSeenTrapdoor206] < 2) {
				say(4, ++flags[kSeenTrapdoor206]);
			} else {
				say(4, 1 + _random.getRandomBit());
			}
		} else if (!flags[kChapter2Phase]) {
			say(5, nextLine(kUsedTrapdoor206, 2));
		} else if (flags[kUsedTrapdoor206] < 3) {
			flags[kUsedTrapdoor206] = 3;
			say(5, 3);
		} else if (flags[kUsedTrapdoor206] < 4) {
			flags[kUsedTrapdoor206] = 4;
			say(5, 2);
		} else {
			say(5, 2 + _random.getRandomBit());
		}
		break;
	case kRope:
		removeItem(kRope);
		say(6, 0);
		animate(kRopeChunk, 1, 12);
		playStep(0.34f);
		animate(kRopeChunk, 13, 18);
		_musics[kStoreroomMusic].leave();
		_noises[2].fadeOut(3000);
		playMovie("VB07");
		flags[kChapter2Phase] = 1;
		flags[kUsedRopeWithTrapdoor206] = 1;
		enter(kBackyard, 3, _atOnce);
		break;
	case kBelt:
		if (!flags[kChapter2Phase])
			say(7, 0);
		else
			say(5, 2 + _random.getRandomBit());
		break;
	default:
		say(8, 0);
		break;
	}
}

void NextBigThingEngine::storeroomPosterAction(Verb verb, byte item) {
	const byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(11, !flags[kAsked208_92_0] ? 0 : 1 + _random.getRandomBit());
		else
			say(12, _random.getRandomBit());
		break;
	case kHat:
		say(13, 0);
		break;
	case kLizsRecorder:
		inventoryLine(51, 0);
		break;
	case kSoulExtractor:
		inventoryLine(52, 0);
		break;
	default:
		inventoryLine(53, 0);
		break;
	}
}

void NextBigThingEngine::boothAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(18, !flags[kUsedSprayCansWithTeletransporterBooth206] ? nextLine(kSeenTeletransporterBooth206, 2) : 2);
		} else if (!flags[kUsedSprayCansWithTeletransporterBooth206]) {
			say(19, _random.getRandomBit());
		} else if (!flags[kUsedTeletransporterBooth206]) {
			++flags[kUsedTeletransporterBooth206];
			say(19, 2);
			say(19, 3);
		} else {
			say(19, 2 + _random.getRandomBit());
		}
		break;
	case kSprayCans:
		if (!flags[kUsedSprayCansWithTeletransporterBooth206]) {
			walkToSpot(kBoothSpot);
			_held = 0;
			// He paints it in the dark.
			say(35, 0);
			fadeLight(0, 0.1f);
			waitForLight();
			wait(2000);
			++flags[kUsedSprayCansWithTeletransporterBooth206];
			updateStoreroom();
			fadeLight(1, 0.1f);
			animate(kPaintChunk, 1, 8);
			playEffect(60, 0.48f, 0.8f);
			animate(kPaintChunk, 9, 19);
			say(35, 1);
		} else {
			say(35, 2);
		}
		break;
	default:
		say(20, 0);
		break;
	}
}

void NextBigThingEngine::boilerAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const uint roll = _random.getRandomNumber(99);
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			say(21, _random.getRandomBit());
		} else if (flags[kTalkedToPoetOfPain203] == 1 && flags[kTalkedToProfessorFly204] < 4) {
			if (flags[kUsedBoiler206] < 2) {
				++flags[kUsedBoiler206];
				say(22, 0);
			} else {
				say(22, roll < 50 ? 0 : roll < 75 ? 1 : 2);
			}
		} else {
			say(22, 1 + _random.getRandomBit());
		}
		break;
	default:
		say(23, 0);
		break;
	}
}

void NextBigThingEngine::sofaAction(Verb verb, byte item) {
	byte *flags = _state.flags;
	const uint roll = _random.getRandomNumber(99);
	switch (item) {
	case kNoItem:
		if (verb == kLook) {
			if (!flags[kSeenSofa206]) {
				say(24, 0);
				++flags[kSeenSofa206];
				say(24, 1);
			} else if (flags[kSeenSofa206] == 1) {
				++flags[kSeenSofa206];
				say(24, 2);
			} else if (roll < 30) {
				say(24, 0);
				_room.hotspots[kSofaSpot].nameVariant = 0;
			} else if (roll < 60) {
				say(24, 2);
				_room.hotspots[kSofaSpot].nameVariant = 0;
			} else {
				say(24, 3);
				_room.hotspots[kSofaSpot].nameVariant = 1;
			}
		} else if (!flags[kUsedSofa206]) {
			++flags[kUsedSofa206];
			updateStoreroom();
			say(25, 0);
			walkToSpot(kSofaSpot);
			restOnSofa();
			say(25, 1);
			getUpFromSofa();
		} else if (flags[kUsedSofa206] < 3) {
			++flags[kUsedSofa206];
			restOnSofa();
			say(25, flags[kUsedSofa206]);
			getUpFromSofa();
		} else {
			restOnSofa();
			say(25, 1 + _random.getRandomNumber(2));
			getUpFromSofa();
		}
		break;
	case kSoulExtractor:
		inventoryLine(52, 0);
		break;
	case kBelt:
	case kRope:
		inventoryLine(54, _random.getRandomBit());
		break;
	default:
		inventoryLine(53, 0);
		break;
	}
}

void NextBigThingEngine::newspapersAction(Verb verb, byte item) {
	switch (item) {
	case kNoItem:
		if (verb == kLook)
			say(29, nextLine(kSeenNewspapers206, 3));
		else
			say(34, _random.getRandomBit());
		break;
	case kClaw:
		say(31, 0);
		break;
	case kSoulExtractor:
		say(32, 0);
		break;
	case kLeaf:
		say(33, 0);
		break;
	default:
		say(30, 0);
		break;
	}
}

void NextBigThingEngine::restOnSofa() {
	animate(kRestChunk, 1, 11);
	playEffect(61, 0.53f, 0.8f);
	animate(kRestChunk, 12, 18);
	hold(kRestChunk, 18, -1, true);
}

void NextBigThingEngine::getUpFromSofa() {
	playEffect(62, 0.53f, 0.8f);
	animate(kRestChunk, 37, 38);
	playStep(0.52f);
	animate(kRestChunk, 39, 45);
	playStep(0.52f);
	animate(kRestChunk, 46, 51);
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
