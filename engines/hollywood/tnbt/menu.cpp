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

#include "common/events.h"
#include "hollywood/runaway/menu.h"
#include "hollywood/tnbt/engine.h"

namespace Hollywood {
namespace NextBigThing {

// The panel and Dan at rest, for each level.
static const byte panelFrames[] = {0, 8, 16}, danFrames[] = {0, 7, 16};

bool MenuButton::load(ChunkArchive &archive, uint chunk, Common::Point center, uint radius) {
	_center = center;
	_radius = radius;
	return _graphic.load(archive, chunk, RoomGraphic::kWideAnimation);
}

void MenuButton::advance(bool selected) {
	if (isEnabled())
		_frame = selected ? MIN<uint>(_frame + 1, kLit) : kDark;
}

bool DifficultyMenu::load(ChunkArchive &archive, const Graphics::ManagedSurface &background) {
	// The flag is the one of the texts. The rest is about the player, that in the original has a name and chooses its
	// picture: ScummVM needs no players, and here there is Liz.
	static const struct {
		byte chunk, frame;
		int16 x, y;
	} pictures[] = {{88, 6, 0, 0}, {72, 11, 754, 258}, {83, 100, 746, 266}, {83, 100, 746, 314}};
	static const struct {
		byte chunk;
		int16 x, y;
		uint radius;
	} buttons[] = {{26, 146, 977, 75}, {81, 1777, 977, 75}, {79, 683, 800, 82}, {80, 1237, 800, 82}};
	const uint kPanelChunk = 78, kDanChunk = 94, kSignChunk = 85, kIconChunk = 82;

	_background.copyFrom(background);
	for (uint i = 0; i < ARRAYSIZE(pictures); ++i) {
		RoomGraphic picture;
		if (!picture.load(archive, pictures[i].chunk, RoomGraphic::kWideAnimation))
			return false;
		picture.draw(_background, Common::Point(pictures[i].x, pictures[i].y), pictures[i].frame);
	}
	for (uint i = 0; i < kNoControl; ++i) {
		if (!_buttons[i].load(archive, buttons[i].chunk, Common::Point(buttons[i].x, buttons[i].y), buttons[i].radius))
			return false;
	}
	showDifficulty();
	return _panelGraphic.load(archive, kPanelChunk, RoomGraphic::kWideAnimation) &&
		_danGraphic.load(archive, kDanChunk, RoomGraphic::kWideAnimation) &&
		_signGraphic.load(archive, kSignChunk, RoomGraphic::kWideAnimation) &&
		_iconGraphic.load(archive, kIconChunk, RoomGraphic::kWideAnimation);
}

void DifficultyMenu::showDifficulty() {
	_shown = _difficulty;
	_buttons[kEasier].enable(_shown != kEasy);
	_buttons[kHarder].enable(_shown != kHard);
}

DifficultyMenu::Control DifficultyMenu::controlAt(Common::Point mouse) const {
	for (uint i = 0; i < kNoControl && !isMoving(); ++i) {
		if (_buttons[i].isEnabled() && _buttons[i].contains(mouse))
			return (Control)i;
	}
	return kNoControl;
}

uint DifficultyMenu::caption(Common::Point mouse) const {
	const uint kBackText = 14, kPlayText = 15, kLevelTexts = 16;
	switch (controlAt(mouse)) {
	case kBack:
		return kBackText;
	case kPlay:
		return kPlayText;
	default:
		return kLevelTexts + _shown - kEasy;
	}
}

static byte stepTo(byte frame, byte target) {
	return frame < target ? frame + 1 : frame > target ? frame - 1 : frame;
}

void DifficultyMenu::advance(uint elapsed, Common::Point mouse) {
	const uint kPanelTime = 40, kDanTime = 80;
	const byte panel = panelFrames[_difficulty - kEasy], dan = danFrames[_difficulty - kEasy];
	for (_panelTime += elapsed; _panelTime >= kPanelTime; _panelTime -= kPanelTime) {
		_panel = stepTo(_panel, panel);
		for (MenuButton &button : _buttons) {
			if (!isMoving())
				button.advance(button.contains(mouse));
		}
	}
	for (_danTime += elapsed; _danTime >= kDanTime; _danTime -= kDanTime) {
		if (_panel == panel)
			_dan = stepTo(_dan, dan);
	}
	if (isMoving() && _panel == panel && _dan == dan)
		showDifficulty();
}

void DifficultyMenu::draw(Graphics::ManagedSurface &screen, bool blinking) const {
	screen.copyFrom(_background);
	_panelGraphic.draw(screen, Common::Point(), _panel);
	_signGraphic.draw(screen, Common::Point(1001, 338), _shown - kEasy);
	_danGraphic.draw(screen, Common::Point(), _dan + (blinking && !isMoving()));
	// The help and the hotspots, each one with a picture for when they are there and one for when they are not.
	_iconGraphic.draw(screen, Common::Point(746, 266), _shown == kEasy ? 1 : 0);
	_iconGraphic.draw(screen, Common::Point(746, 314), _shown == kHard ? 2 : 3);
	for (const MenuButton &button : _buttons)
		button.draw(screen);
}

bool NextBigThingEngine::chooseDifficulty() {
	const uint kBackgroundChunk = 77, kMenuTexts = 92;
	const Common::Rect line(460, 977, 1460, 1013);
	DifficultyMenu menu;
	ChunkArchive archive;
	Graphics::ManagedSurface background;
	if (!openArchive(archive, "RESOURCE.IFZ") || !loadPicture(archive, kBackgroundChunk, background) ||
			!menu.load(archive, background)) {
		fail("Cannot load the menu");
		return false;
	}

	_busy = _choosing = true;
	bool chosen = false;
	// A saved game can be loaded from here too.
	while (running() && !chosen && !_room.id) {
		DifficultyMenu::Control control = DifficultyMenu::kNoControl;
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			switch (event.type) {
			case Common::EVENT_MOUSEMOVE:
				_mouse = event.mouse;
				break;
			case Common::EVENT_LBUTTONDOWN:
				_mouse = event.mouse;
				control = menu.controlAt(_mouse);
				break;
			case Common::EVENT_CUSTOM_ENGINE_ACTION_START:
				if (event.customType == RunawayMenuEngine::kSkip)
					control = menu.controlAt(_mouse);
				else if (event.customType == RunawayMenuEngine::kCancelAction)
					control = DifficultyMenu::kBack;
				else if (event.customType == RunawayMenuEngine::kPauseMenu)
					openMainMenuDialog();
				break;
			default:
				break;
			}
		}
		Common::Event launcher;
		switch (control) {
		case DifficultyMenu::kBack:
			launcher.type = Common::EVENT_RETURN_TO_LAUNCHER;
			_eventMan->pushEvent(launcher);
			break;
		case DifficultyMenu::kPlay:
			chosen = true;
			break;
		case DifficultyMenu::kEasier:
			menu.setDifficulty((Difficulty)(menu.difficulty() - 1));
			break;
		case DifficultyMenu::kHarder:
			menu.setDifficulty((Difficulty)(menu.difficulty() + 1));
			break;
		default:
			break;
		}
		menu.draw(_closeup, isBlinking());
		_font.drawString(&_closeup, _texts.get(0, kMenuTexts, menu.caption(_mouse)), line.left, line.top, line.width(),
			_screen.format.RGBToColor(255, 255, 255), Graphics::kTextAlignCenter);
		_pointing = !menu.isMoving();
		const uint32 last = _time;
		tick();
		menu.advance(_time - last, _mouse);
	}
	_closeup.free();
	_busy = _choosing = _pointing = false;
	if (chosen)
		_state.difficulty = menu.difficulty();
	return chosen;
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
