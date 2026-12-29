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

#include "common/config-manager.h"
#include "common/events.h"
#include "common/memstream.h"
#include "common/system.h"
#include "graphics/cursorman.h"
#include "hollywood/tnbt/engine.h"
#include "image/jpeg.h"
#include "image/png.h"

namespace Hollywood {
namespace NextBigThing {

// The largest of the five sheets of cursors, that the original uses on a screen as large as this one.
static const uint kCursorChunk = 4;
static const int kItemCursorColumns = 15;
static const int kRefusingTile = 47, kFirstItemTile = 256;

static const uint kBagChunk = 17, kToolbarChunk = 42;
static const int kBagColumns = 7, kBagSlots = 21, kSlotSize = 192, kSlotPitch = 196;
static const int kBagX = 276, kBagY = 248;

bool NextBigThingEngine::loadPicture(ChunkArchive &archive, uint chunk, Graphics::ManagedSurface &picture) const {
	Common::Array<byte> data;
	if (!archive.readVariableChunk(chunk, data))
		return false;
	Common::MemoryReadStream stream(data.data(), data.size());
	Image::PNGDecoder png;
	Image::JPEGDecoder jpeg;
	jpeg.setOutputPixelFormat(_screen.format);
	const bool photo = data.size() > 2 && data[0] == 0xff && data[1] == 0xd8;
	Image::ImageDecoder &decoder = photo ? (Image::ImageDecoder &)jpeg : (Image::ImageDecoder &)png;
	if (!decoder.loadStream(stream))
		return false;
	picture.convertFrom(*decoder.getSurface(), _screen.format);
	return true;
}

bool NextBigThingEngine::loadInterface() {
	ChunkArchive archive;
	if (!archive.open("RESOURCE.IFZ", 95, true) || !_font.load(archive, Font::kSize36) || !_lineFont.load(archive, Font::kSize48) ||
			!loadPicture(archive, kCursorChunk, _cursors))
		return false;
	for (uint i = 0; i < kButtonCount; ++i) {
		if (!_toolbar[i].load(archive, kToolbarChunk + i, RoomGraphic::kWideAnimation))
			return false;
	}
	return _texts.load() && _audio.load();
}

Common::U32String NextBigThingEngine::hotspotName(byte spot) const {
	if (spot >= kHelpButton)
		return _texts.get(0, kButtonNames, spot - kHelpButton);
	if (_summary)
		return spot == kPageEdge ? Common::U32String() : _texts.get(0, kHotspotNames, spot);
	return _texts.get(_inventory ? chapter() * 100 : _room.id, kHotspotNames, spot);
}

byte NextBigThingEngine::hotspotAt(Common::Point position) const {
	if (_toolbarOpen)
		return buttonAt(position);
	const byte spot = _map.at(RoomMap::kHotspot, position + _camera);
	return spot < RoomInfo::kHotspotCount ? spot : 0;
}

byte NextBigThingEngine::buttonAt(Common::Point position) const {
	static const struct {
		int16 x, y;
		uint radius;
	} buttons[kButtonCount] = {{670, 70, 60}, {810, 70, 60}, {960, 80, 72}, {1110, 70, 60}, {1250, 70, 60}};
	for (uint i = 0; i < kButtonCount; ++i) {
		if (position.sqrDist(Common::Point(buttons[i].x, buttons[i].y)) <= buttons[i].radius * buttons[i].radius)
			return kHelpButton + i;
	}
	return 0;
}

void NextBigThingEngine::advanceInterface() {
	// The bar comes when the mouse goes to the top of the screen. The button under the mouse shines.
	const uint kStep = 40, kOpenFrame = 5, kBrightFrame = 12;
	_toolbarOpen = !_busy && !_inventory && !_summary && Common::Rect(600, 0, 1320, _toolbarOpen ? 160 : 24).contains(_mouse);
	if (_time - _interfaceTime < kStep)
		return;
	_interfaceTime = _time;
	for (uint i = 0; i < kButtonCount; ++i) {
		const byte target = !_toolbarOpen ? 0 : _spot == kHelpButton + i ? kBrightFrame : kOpenFrame;
		if (_toolbarFrames[i] != target)
			_toolbarFrames[i] += _toolbarFrames[i] < target ? 1 : -1;
	}
	// So does the border of a goal.
	for (Goal &goal : _goals) {
		if (goal.number == _spot)
			goal.frame = MIN<uint>(goal.frame + 1, goal.border.frameCount() - 1);
		else if (goal.frame)
			--goal.frame;
	}
}

byte NextBigThingEngine::inventoryAt(Common::Point position) const {
	const int x = position.x - kBagX, y = position.y - kBagY;
	if (x < 0 || y < 0 || x >= kBagColumns * kSlotPitch || x % kSlotPitch >= kSlotSize || y % kSlotPitch >= kSlotSize)
		return 0;
	const uint slot = y / kSlotPitch * kBagColumns + x / kSlotPitch;
	return slot < _state.items.size() && _state.items[slot] != _held ? _state.items[slot] : 0;
}

void NextBigThingEngine::toggleInventory() {
	_inventory = !_inventory;
	_spot = 0;
	if (!_inventory)
		return;
	// Behind the items the room turns to sepia.
	drawRoom();
	turnToSepia();
	ChunkArchive archive;
	Graphics::ManagedSurface bag;
	if (!archive.open("RESOURCE.IFZ", 95, true) || !loadPicture(archive, kBagChunk, bag)) {
		fail("Cannot load the inventory");
		return;
	}
	_bag.copyFrom(_screen);
	_bag.transBlitFrom(bag);
}

void NextBigThingEngine::drawInventory() {
	_screen.simpleBlitFrom(_bag);
	for (int i = 0; i < MIN<int>(kBagSlots, _state.items.size()); ++i) {
		// The item under the mouse shines little by little.
		const byte item = _state.items[i];
		const uint frame = _spot == item ? MIN<uint>(5, (_time - _cursorStart) / 30) : 0;
		if (_held != item)
			_itemIcons.draw(_screen, Common::Point(kBagX + i % kBagColumns * kSlotPitch, kBagY + i / kBagColumns * kSlotPitch),
				itemInfo(item).picture * 6 + frame);
	}
}

Verb NextBigThingEngine::defaultVerb(byte spot) const {
	if (_summary)
		return spot == kPageEdge ? kGo : kUse;
	return _inventory || spot >= kHelpButton ? kUse : (Verb)_room.hotspots[spot].verb;
}

Verb NextBigThingEngine::nextVerb(byte spot, Verb verb) const {
	static const Verb verbs[][2] = {{kLook, kUse}, {kLook, kTalk}, {kUse, kTalk}, {kLook, kGo}, {kUse, kGo}};
	const uint pair = _inventory ? 1 : spot >= kHelpButton ? 0 : _room.hotspots[spot].verbs;
	return pair && pair <= ARRAYSIZE(verbs) ? verbs[pair - 1][verb == verbs[pair - 1][0]] : verb;
}

static uint pulse(uint frame) {
	return frame % 14 < 8 ? frame % 14 : 14 - frame % 14;
}

static int arrowTile(byte arrow, byte direction, uint frame) {
	// Through a door or up the stairs an arrow opens, then goes on moving.
	static const byte arrows[][16] = {
		{4, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23, 22, 21, 20, 19, 18},
		{4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 14, 13, 12, 11, 10}
	};
	const uint first = 48 + direction * 24;
	if (!arrow || arrow > ARRAYSIZE(arrows))
		return first + pulse(frame);
	return first + arrows[arrow - 1][frame < 16 ? frame : 6 + (frame - 6) % 10];
}

int NextBigThingEngine::cursorTile() const {
	const uint frame = (_time - _cursorStart) / kFrameTime, highlight = frame % 12;
	if (_refusing)
		return kRefusingTile;
	if (_summary && _spot == kPageEdge) {
		// Around the page of the goals the arrow points away from it.
		static const byte directions[3][3] = {{7, 0, 1}, {6, 0, 2}, {5, 4, 3}};
		const uint row = _mouse.y < 180 ? 0 : _mouse.y < 900 ? 1 : 2, column = _mouse.x < 320 ? 0 : _mouse.x < 1600 ? 1 : 2;
		return arrowTile((_mouse.x < kWidth / 2) == (_mouse.y < kHeight / 2) ? 1 : 2, directions[row][column], frame);
	}
	if (_summary || _pointing)
		return pulse(frame);
	if (_held)
		return kFirstItemTile + itemInfo(_held).picture * kItemCursorColumns +
			(_spot ? 8 + (highlight < 7 ? highlight : 12 - highlight) : pulse(frame));
	return _spot && _spot < kHelpButton ? hotspotTile(_spot, _verb, frame) : pulse(frame);
}

int NextBigThingEngine::hotspotTile(byte spot, Verb verb, uint frame) const {
	const uint icon = frame % 21, slowPulse = icon < 8 ? icon : icon < 15 ? 7 : 21 - icon;
	if (_inventory || verb != kGo)
		return (verb == kLook ? 8 : verb == kUse ? (!_inventory && _room.hotspots[spot].arrow ? 24 : 16) : 32) + slowPulse;
	return arrowTile(_room.hotspots[spot].arrow, _room.hotspots[spot].arrowDirection, frame);
}

Common::Rect NextBigThingEngine::cursorRect(int tile, int columns) {
	Common::Rect rect(kCursorSize, kCursorSize);
	rect.moveTo(tile % columns * kCursorSize, tile / columns * kCursorSize);
	return rect;
}

void NextBigThingEngine::setCursorTile(int tile) {
	if (_cursor == tile)
		return;
	const bool item = tile >= kFirstItemTile;
	Graphics::ManagedSurface &sheet = item ? _itemCursors : _cursors;
	const Common::Rect rect = item ? cursorRect(tile - kFirstItemTile, kItemCursorColumns) : cursorRect(tile);
	assert(rect.bottom <= sheet.h);
	CursorMan.replaceCursor(sheet.getSubArea(rect), kCursorSize / 2, kCursorSize / 2, 0);
	_cursor = tile;
}

void NextBigThingEngine::updatePointer() {
	const bool enabled = !_busy || _refusing || _pointing || !_choices.empty();
	CursorMan.showMouse(enabled);
	if (!enabled)
		return;
	const byte spot = _busy ? 0 : _summary ? goalAt(_mouse) : _inventory ? inventoryAt(_mouse) : hotspotAt(_mouse);
	if (!_busy && spot != _spot) {
		const Verb verb = defaultVerb(spot);
		const bool silent = _held || _inventory || spot >= kHelpButton || (_summary && spot != kPageEdge);
		if (spot && !silent && (!_spot || _verb != verb))
			playInterfaceSound(0);
		_spot = spot;
		_verb = verb;
		_cursorStart = _time;
	}
	setCursorTile(cursorTile());
	// An item goes out of the inventory with the mouse.
	if (!_busy && _inventory && _held && !Common::Rect(252, 223, 1668, 856).contains(_mouse))
		toggleInventory();
}

void NextBigThingEngine::click(bool right) {
	updatePointer();
	if (_summary) {
		clickSummary(right);
		return;
	}
	if (right && _held) {
		_held = 0;
		return;
	}
	if (_inventory && !_spot) {
		toggleInventory();
		return;
	}
	if (right) {
		if (_spot && _verb != nextVerb(_spot, _verb)) {
			_verb = nextVerb(_spot, _verb);
			_cursorStart = _time;
			playInterfaceSound(0);
		}
		return;
	}
	const byte spot = _spot;
	if (spot >= kHelpButton)
		Common::fill(_toolbarFrames, _toolbarFrames + kButtonCount, 0);
	if (spot == kInventoryButton) {
		toggleInventory();
		return;
	}
	if (spot == kMenuButton) {
		openMainMenuDialog();
		return;
	}
	_busy = true;
	if (spot == kHelpButton) {
		showHelp();
	} else if (spot == kHotspotsButton) {
		showHotspots();
	} else if (spot == kSummaryButton) {
		showSummary();
	} else if (_inventory) {
		if (_held)
			combine(spot);
		else if (_verb == kLook)
			examine(spot);
		else
			_held = spot;
	} else {
		_spot = 0;
		restPlayer();
		if (spot) {
			doAction(spot, _verb);
		} else if (_state.room == kParkingLot) {
			Common::Point target = _mouse + _camera;
			WalkMap::projectToFloor(_map, Common::Rect(471, 0, 2020, _room.height), target);
			walkInView(target, 0xff);
		}
	}
	_busy = false;
}

int NextBigThingEngine::choose() {
	const Common::Array<byte> options = _dialogue.visibleOptions();
	if (options.empty())
		return -1;
	// The player does not have to choose the last option of a menu.
	int selected = 0;
	if (options.size() > 1) {
		Common::Array<Common::U32String> labels;
		for (byte number : options)
			labels.push_back(_texts.get(_room.id, _dialogue.option(number).row, _dialogue.option(number).variant));
		_choices.set(_lineFont, labels);
		selected = -1;
		bool cancel = false;
		while (running() && !cancel && selected < 0) {
			tick();
			Common::Event event;
			while (selected < 0 && _eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_MOUSEMOVE)
					_mouse = event.mouse;
				else if (event.type == Common::EVENT_LBUTTONDOWN)
					selected = _choices.choiceAt(event.mouse);
				else if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
					cancel = true;
			}
		}
		_choices = DialogueChoices();
	}
	if (selected < 0)
		return -1;
	const uint number = options[selected];
	_dialogue.choose(number);
	const Dialogue::Option option = _dialogue.option(number);
	_event = option.event;
	_eventTime = _system->getMillis() + option.delay * 250;
	if (!option.silent)
		say(option.row, option.variant);
	if (option.answerRow || option.answerVariant)
		say(option.answerRow, option.answerVariant);
	return number;
}

uint32 NextBigThingEngine::speakerColor(byte speaker) const {
	static const byte colors[][3] = {{255, 192, 0}, {144, 246, 255}, {255, 255, 255}};
	const byte *color = colors[speaker >= TextStore::kNarrator && speaker <= TextStore::kDanSpeaker ? speaker - TextStore::kNarrator : 2];
	return _screen.format.RGBToColor(color[0], color[1], color[2]);
}

void NextBigThingEngine::draw() {
	if (_closeup.w)
		_screen.simpleBlitFrom(_closeup);
	else if (_inventory)
		drawInventory();
	else
		drawRoom();
	for (const Goal &goal : _goals)
		goal.border.draw(_screen, goal.position, goal.frame);
	for (uint i = 0; i < kButtonCount && !_inventory; ++i) {
		if (_toolbarFrames[i])
			_toolbar[i].draw(_screen, Common::Point(), _toolbarFrames[i]);
	}
	if (!_choices.empty())
		_choices.draw(_screen, _lineFont, _mouse, speakerColor(playerSpeaker()), _screen.format.RGBToColor(0, 160, 255));
	else if (_speaking && !_subtitle.empty() && (ConfMan.getBool("subtitles") || ConfMan.getBool("speech_mute")))
		drawSubtitle(_screen, _lineFont, _subtitle, speakerColor(_speaker));
	else if (!_busy)
		drawHotspotName();
}

void NextBigThingEngine::drawHotspotName() {
	const Common::U32String name = _spot ? hotspotName(_spot) : Common::U32String();
	if (name.empty())
		return;
	// The name goes on the side of the cursor that has more room on the screen.
	const bool page = _inventory || _summary || _spot >= kHelpButton;
	const Common::Point place = page ? _mouse : _room.hotspots[_spot].namePoint - _camera;
	const int width = _font.getStringWidth(name), margin = kCursorSize / 2;
	const int x = place.x < kWidth / 2 ? _mouse.x + margin : _mouse.x - margin - width;
	const int y = place.y < kHeight / 2 ? _mouse.y + margin : _mouse.y - margin - _font.getFontHeight();
	_font.drawString(&_screen, name, x, y, width, _screen.format.RGBToColor(255, 255, 255));
}

} // End of namespace NextBigThing
} // End of namespace Hollywood
