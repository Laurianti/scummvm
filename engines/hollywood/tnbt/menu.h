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

#ifndef HOLLYWOOD_TNBT_MENU_H
#define HOLLYWOOD_TNBT_MENU_H

#include "hollywood/runaway/graphics.h"

namespace Hollywood {
namespace NextBigThing {

// The bar at the top has no help from the second level on, and no hotspots in the third one.
enum Difficulty { kEasy = 1, kMedium, kHard };

// A round button of the menus. It lights up little by little under the mouse.
class MenuButton {
public:
	bool load(ChunkArchive &archive, uint chunk, Common::Point center, uint radius);
	bool isEnabled() const { return _frame != kDisabled; }
	void enable(bool enabled) { _frame = enabled ? kDark : kDisabled; }
	bool contains(Common::Point point) const { return point.sqrDist(_center) < _radius * _radius; }
	void advance(bool selected);
	void draw(Graphics::ManagedSurface &screen) const { _graphic.draw(screen, Common::Point(), _frame); }

private:
	enum { kDark, kLit = 7, kDisabled };

	RoomGraphic _graphic;
	Common::Point _center;
	uint _radius = 0;
	byte _frame = kDark;
};

// The page where a new game starts.
class DifficultyMenu {
public:
	enum Control { kBack, kPlay, kEasier, kHarder, kNoControl };

	bool load(ChunkArchive &archive, const Graphics::ManagedSurface &background);
	Difficulty difficulty() const { return _difficulty; }
	void setDifficulty(Difficulty difficulty) { _difficulty = difficulty; }
	// The panel and Dan move to the new level, one after the other. The rest of the page changes when they are there.
	bool isMoving() const { return _shown != _difficulty; }
	Control controlAt(Common::Point mouse) const;
	// The number of the text at the bottom.
	uint caption(Common::Point mouse) const;
	void advance(uint elapsed, Common::Point mouse);
	void draw(Graphics::ManagedSurface &screen, bool blinking) const;

private:
	void showDifficulty();

	Graphics::ManagedSurface _background;
	RoomGraphic _panelGraphic, _danGraphic, _signGraphic, _iconGraphic;
	MenuButton _buttons[kNoControl];
	Difficulty _difficulty = kEasy, _shown = kEasy;
	byte _panel = 0, _dan = 0;
	uint _panelTime = 0, _danTime = 0;
};

} // End of namespace NextBigThing
} // End of namespace Hollywood

#endif
