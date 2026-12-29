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

enum { kSarcophagusChunk = 1, kDanChunk };

void NextBigThingEngine::meetKromHa() {
	playMovie("VC01");
	if (!_musics[kCharacterMusic].isPlaying())
		playTheme(6, kMusicVolume, 2500, 0, kCharacterMusic);
	_dialogue.clear();
	_dialogue.setOption(0, 0, true, 0, 80, 0, 0, 0, true, true);
	_dialogue.setOption(0, 1, true, 0, 80, 2, 0, 0, true, true);
	_dialogue.setOption(0, 2, true, 0, 80, 3, 0, 0, true, true);
	_dialogue.setOption(0, 3, true, 0, 81, 5, 0, 0, true, true);
	// Dan does not say what one reads, and Krom-Ha wants to hear the first three lines.
	_inConversation = true;
	while (running() && (_dialogue.isVisible(0, 0) || _dialogue.isVisible(0, 1) || _dialogue.isVisible(0, 2))) {
		switch (choose()) {
		case 0:
			say(81, 0);
			say(82, _dialogue.isVisible(0, 1) ? 0 : 1);
			break;
		case 1:
			say(81, 2);
			say(82, 2);
			break;
		case 2:
			say(81, 3);
			say(82, _dialogue.isVisible(0, 0) || _dialogue.isVisible(0, 1) ? 3 : 4);
			break;
		case 3:
			say(81, 5);
			say(82, 5);
			say(81, 6);
			break;
		default:
			continue;
		}
		_dialogue.advance();
	}
	_inConversation = false;
	say(82, 10);
	wait(160);
	say(82, 11);
	_musics[kCharacterMusic].fadeOut(3000);
	showGoal(7, TextStore::textId(_room.texts, 83, 0));
	playMovie("VC02");
	enter(kBedroom, 1);
}

void NextBigThingEngine::drawTheaterBooth() {
	drawAnimation(kSarcophagusChunk, 0);
	drawAnimation(kDanChunk, 22 + face(isPlayerTalking()));
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
