#!/usr/bin/env python3
#
# ScummVM - Graphic Adventure Engine
#
# ScummVM is the legal property of its developers, whose names
# are too numerous to list here. Please refer to the COPYRIGHT
# file distributed with this source distribution.
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License

"""Play The Next BIG Thing with the code of the original, without pictures, sounds and waiting.

room NUMBER [ACTION] [VARIABLE=VALUE ...]   what the original does when the player acts in a room
game                                        plays the whole game, and writes what happens
"""

import argparse
import bisect
import collections
import concurrent.futures
import copy
import math
import os
import re
import struct
import sys
import time

import files
import lift
import tables
from machine import Endless, Machine, MachineError, signed, whole


PLAYED = os.path.join(os.path.dirname(os.path.abspath(__file__)), "played")      # where game writes
STORY_RE = re.compile(r"[A-F]\d\d_incid")     # the variables where the original keeps the story
THE_END, MENU = 254, 255                      # the codes of goToRoom that end a game
ROOM = "gameEngine.usCodigoPantalla"          # the code of the current room: its number * 10 + the way in
TALKING = ("gameEngine.Sprite.bPintarTextoSprite", "gameEngine.textControl.bPintarTextoPerso")
MOUSE = "gameEngine.ctrlInterface.mouseControl."

# An action of the player. The kind is "do" for a verb on an object, "with" for an item on an object, "look at" for an
# item, "join" for an item on another one. "function" is an index of functions[], "approach" is in files.APPROACHES.
Action = collections.namedtuple("Action", "kind thing what function approach")


class Game(Machine):
    """The original game without pictures, sounds and waiting: what it does is written in a diary.

    The methods called on_NAME take the place of the function of the engine with that name, and library_NAME
    of a function of a library. The ones called when_NAME run before the function, that then runs as usual.
    Everything else is the original code.
    """

    # The functions of the engine that only draw, play or wait: the scenes do not look at what they do.
    SILENT = """InitSpriteCapitulo clearLayerList clearObjectName closeHelp closeVideo decodeAreas
        deleteResourceFile drawControl drawInventoryItems drawPlayer drawPlayerSprite endInventoryScreen
        freeItemIcons freeRoomLayers handleInterface initControl listLayers loadAlphaLayer loadInventoryScreen
        loadPlayerGestures logMouse logNumber logNumbers logString logText openHelp operator_delete placeObjectName
        presentFrame processMessages redrawPlayer refreshScreen renderInterface reportStackFailure scrollTo
        setPlayerMouth swprintf_s updateCursor updatePlayer waitCloseUpLine waitHelpLine
        waitInventory waitItemLine""".split()
    # How many bytes the functions of Windows and of DirectX take off the stack.
    WINDOWS = {"GetTickCount": 0, "SetRect": 20, "PtInRect": 12, "IntersectRect": 12, "CopyRect": 8, "OffsetRect": 12,
               "D3DXVec2Normalize": 8, "D3DXLoadSurfaceFromFileInMemory": 40}
    # Rooms 206 and 516 count more changes of the maps than they list, and the original takes the others from what is
    # left on the stack: {where changeMaps returns to: how many are listed}.
    SHORT_LISTS = {0x4664C8: 1, 0x4C5D11: 1}
    HELD_STILL = 0x52CCA1       # this is 1 from stopFollowingPlayer to followPlayer
    STEPS = 6           # how many turns of the game a walk takes
    MUSIC = 2000        # how many turns a music lasts
    # How many milliseconds there are between two times when a timer is due. Then there are the eight of the scenes.
    TIMERS = {"timer10ms": 10, "timer20ms": 20, "timer30ms": 30, "timer40ms": 40, "sceneTimer40ms": 40,
              "sceneTimer40ms2": 40, "timer70ms": 70, "playerTimer": 80, "timer80ms": 80, "cursorTimer": 100,
              "soundTimer": 250, "timer1s": 1000, "sceneTimer1s": 1000}

    def __init__(self, program, folder):
        super().__init__(program)
        self.folder = folder
        self.player = None
        self.diary = []                  # what has happened: [(kind, text)]
        self.places = {}                 # what place() has found
        self.names = {name: address for address, name in program.symbols.items()}
        self.names.update({variable[0]: address for address, variable in program.described.items()})
        self.names.update({name: address for address, (_, name, _) in program.saved_variables.items()})
        # The story: where its variables are, in order of address.
        self.story = sorted((address, size, name) for address, (size, name, _) in program.saved_variables.items()
                            if STORY_RE.fullmatch(name))
        self.story_starts = [address for address, _, _ in self.story]
        self.watched = frozenset(address + offset for address, size, _ in self.story for offset in range(size))
        self.flags, self.flag_names = {}, {}
        self.name_flags(os.path.join(tables.SCENES, tables.FLAGS))
        self.archives = {}               # {address of a ResourceFile: name of the archive; of an animation: its chunk}
        self.shown = None                # the animation that the diary ends with: see show_frame()
        self.records = {}                # {id of a text: its place in the memory of the texts}
        self.areas, self.sounds, self.chunks = {}, {}, {}        # what has been read from the disk
        self.loaded = None               # the room that is in memory
        self.leaving = False             # the player goes out to come in again: see Visitor.enter()
        self.read_areas = None           # the archive and the chunk of its areas
        self.frames = self.ticks = self.random = 0       # the turns of the game, the clock, the random numbers
        self.draws = self.stalls = self.checked = 0      # to find out that the code is stuck
        self.playing = {}                # {(kind, channel): the turn of the game when a music started}
        self.video = ""
        self.timers = {self.names[name] - self.BASE: every for name, every in self.TIMERS.items()}
        self.timers.update({self.names["sceneTimers"] - self.BASE + number: 80 for number in range(8)})
        self.replace_functions()
        # What the engine sets when it starts: two counters and the light.
        self.set("playerPause", 7, 1)
        self.set("otherPause", 7, 1)
        self.write_float(self.names["light"], 1.0, 4)

    def replace_functions(self):
        """Put the methods of this class in the place of the functions of the program and of its libraries."""
        for name in self.SILENT:
            self.replace_named(name, lambda: 0)
        for name in dir(self):
            if name.startswith("on_"):
                self.replace_named(name[3:], getattr(self, name))
            elif name.startswith("when_"):
                self.tell(self.names[name[5:]], getattr(self, name))
        for address, imported in self.program.imports.items():
            if "@@3" in imported.decorated:
                # A variable of a library: the program finds here where it is.
                self.write(address, self.heap)
                if imported.name.startswith("?Metronomo@"):
                    self.metronome = self.heap
                elif imported.name.startswith("?Musica@"):
                    self.music = self.heap
                self.heap += 0x60000 if "Info" in imported.name else 0x1000
            else:
                self.replace_library(address, imported)
        for address, name in self.program.special_functions.items():
            self.replace(address, getattr(self, "special_" + name[1:], lambda: None))
            if name == "@chkstk":
                self.blocks[address] = self.make_room

    def replace_named(self, name, function):
        address = self.names[name]
        self.replace(address, function, self.program.calling_convention(address)[0] or 0)

    def replace_library(self, address, imported):
        """Give a function of a library its replacement: its own method, or one that does nothing."""
        name = imported.name
        function = getattr(self, "library_" + re.sub(r"\W", "_", name), None)
        standard = re.fullmatch(r"_\w+@(\d+)", name)
        if imported.is_method:
            size = 4 * (imported.argument_count or 0)
        elif name in self.WINDOWS:
            size = self.WINDOWS[name]
        elif "@@YA" in imported.decorated or function:
            size = 0            # a plain function: who calls it frees the stack
        elif standard:
            size = int(standard.group(1))
        else:
            def function():
                raise MachineError("%s, a function of a library, has no replacement" % name)
            size = 0
        self.replace(address, function or (lambda: 0), size)

    def snapshot(self):
        return (super().snapshot(), dict(self.archives), self.records, self.loaded, self.read_areas, self.ticks,
                self.random, self.video, {music: self.frames - started for music, started in self.playing.items()})

    def restore(self, snapshot):
        (memory, archives, self.records, self.loaded, self.read_areas, self.ticks, self.random, self.video,
         playing) = snapshot
        super().restore(memory)
        self.archives = dict(archives)
        self.playing = {music: self.frames - turns for music, turns in playing.items()}
        self.stalls = self.draws = 0

    # ----- the functions of the compiler: see symbols.txt

    def special_ftol(self):
        return whole(self.floats.pop(), 8)

    def special_pow(self):
        power = self.floats.pop()
        self.floats.append(self.floats.pop() ** power)

    def special_acos(self):
        self.floats.append(math.acos(max(-1.0, min(1.0, self.floats.pop()))))

    def special_sqrt(self):
        self.floats.append(math.sqrt(self.floats.pop()))

    def make_room(self, registers):
        """@chkstk: makes room on the stack for as many bytes as eax says."""
        back = self.words[registers[4] - self.BASE >> 2]
        registers[4] += 4 - registers[0]
        return back

    # ----- the variables, by the names of the drafts

    def name_flags(self, path):
        """Read the names of the variables of the story, that tables.py has written: {"kTookCan101": "A01_incid[3]"}."""
        found = tables.read_flags(path)
        if found:
            self.flags, self.flag_names = found, {variable: name for name, variable in found.items()}
            self.places.clear()

    def place(self, name):
        """The address of a variable: "kTookCan101", "_state.flags[kTookCan101]", "A01_incid[3]", "objects[2].walkX"."""
        if name not in self.places:
            field = name.removeprefix("_state.")
            match = re.fullmatch(r"flags\[(\w+)\]", field)
            field = match.group(1) if match else field
            self.places[name] = self.find_place(self.flags.get(field, field))
        return self.places[name]

    def find_place(self, name):
        structures = self.program.structures
        base = max((one for one in self.names if name == one or name.startswith((one + "[", one + "."))),
                   key=len, default=None)
        if base is None:
            raise MachineError("%s: no variable has this name" % name)
        address = self.names[base]
        _, _, size, type_name = self.program.described.get(address, (base, None, 1, None))
        count = self.program.saved_variables[address][0] if STORY_RE.fullmatch(base) else None
        for index, field in re.findall(r"\[(\d+)\]|\.(\w+)", name[len(base):]):
            if index:
                if count and int(index) >= count:
                    raise MachineError("%s: %s has only %d elements" % (name, base, count))
                address += int(index) * size
                continue
            offset, (_, _, size, type_name) = next(
                (offset, one) for offset, one in structures[type_name].fields.items() if one[0] == field)
            address += offset
            size = size or (structures[type_name].size if type_name else 1)
        return address

    def size_of(self, name):
        """How many bytes a variable of the saved games takes: the elements of an array take one."""
        return next((size for size, one, _ in self.program.saved_variables.values() if one == name and size <= 4), 1)

    def get(self, name, size=2):
        return self.read(self.place(name), size)

    def set(self, name, value, size=2):
        self.write(self.place(name), value, size)

    def story_name(self, address):
        """The name of the variable of the story at an address: "kTookCan101", or "A04_incid[16]"."""
        start, size, name = self.story[bisect.bisect_right(self.story_starts, address) - 1]
        name = name if size <= 4 else "%s[%d]" % (name, address - start)
        return self.flag_names.get(name, name)

    def field_name(self, name):
        """A variable of the saved games as the scene files write it: "_state.flags[kTookCan101]"."""
        name = self.flag_names.get(name, name)
        return "_state.flags[%s]" % name if name in self.flags else "_state." + name

    def story_field(self, address):
        return self.field_name(self.story_name(address))

    def story_values(self):
        """All the variables of the story, one after the other."""
        base = self.BASE
        return [bytes(self.memory[address - base:address - base + size]) for address, size, _ in self.story]

    def story_changes(self, before, after):
        """What has changed between two story_values(): [(address, old value, new value)]."""
        found = []
        for (address, size, _), old, new in zip(self.story, before, after):
            if old == new:
                continue
            if size <= 4:
                found.append((address, int.from_bytes(old, "little"), int.from_bytes(new, "little")))
            else:
                found += [(address + index, one, other)
                          for index, (one, other) in enumerate(zip(old, new)) if one != other]
        return found

    def story_reads(self, function, known={}):
        """The addresses of the story that a function, or one that it calls, looks at or changes."""
        if function not in known:
            seen, work, found = set(), [function], set()
            while work:
                start = work.pop()
                if start in seen or start < self.names["runChapter1"]:
                    continue
                seen.add(start)
                for address in self.program.addresses_between(start, self.program.next_function(start)):
                    mnemonic, operands = self.program.instructions[address]
                    if mnemonic == "call" and lift.CODE_ADDRESS_RE.fullmatch(operands):
                        work.append(int(operands, 16))
                    found.update(place for place in (int(word, 16) for word in re.findall(r"\b01[0-9A-F]{6}", operands))
                                 if place in self.watched)
            known[function] = sorted(found)
        return known[function]

    # ----- the names of things, as in the scene files

    def room(self):
        return self.get(ROOM) // 10

    def item(self, number):
        return tables.identifier(files.item_name(self.program.text_records, self.room(), number))

    def note(self, kind, text):
        """Write something in the diary. What starts with a frame of an animation goes before it."""
        event, chunk, first, last, turn = self.shown or (None,) * 5
        if event and turn == self.frames and self.diary[-1:] == [event]:
            self.diary.pop()
            if first != last:
                before = last - (1 if last > first else -1)
                self.diary.append(("animation", "animate(%d, %d, %d);" % (chunk, first, before)))
            self.diary.append((kind, text))
            self.show_frame(chunk, last)
        else:
            self.diary.append((kind, text))

    def show_frame(self, chunk, frame):
        """An animation takes the place of the player: animate(8, 1, 12); tells its chunk and its frames."""
        event, before, first, last, _ = self.shown or (None,) * 5
        if event and before == chunk and self.diary[-1:] == [event] and (
                abs(frame - last) < 2 and (first == last or (frame - last) * (last - first) >= 0)):
            self.diary.pop()
        else:
            first = frame
        event = "animation", "animate(%d, %d, %d);" % (chunk, first, frame)
        self.shown = event, chunk, first, frame, self.frames
        self.diary.append(event)

    def note_line(self, call, room, group, index):
        """Write down a line of text: say(2, 0); // 4: "What a strange lamp.", where 4 is who says it."""
        words = self.words_of(room, group, index)
        if words is not None:
            place = "" if room == self.room() else "%d, " % room
            speaker = self.program.text_records[files.text_id(room, group, index)][1]
            self.note("say", '%s%s%d, %d); // %d: "%s"' % (call, place, group, index, speaker, words))
        return words

    # ----- the archives

    def on_operator_new(self):
        address = self.heap
        self.heap += self.argument(0) + 3 & ~3
        return address

    def on_ResourceFile(self):
        this = self.registers[1]
        self.archives[this] = self.text_at(self.argument(0))
        self.write(this, 1)
        return this

    def on_readChunk(self):
        """The scenes look into the areas and the maps of the room: room 108 has two of them."""
        name, number, target = self.archives[self.registers[1]], self.argument(0, 1), self.argument(1)
        if target == self.names["packedAreas"]:
            self.read_areas = name, number
        elif target == self.names["maps"]:
            if (name, number) not in self.chunks:
                self.chunks[name, number] = files.read_chunk(self.folder, name, number)
            data = self.chunks[name, number]
            self.memory[target - self.BASE:target - self.BASE + len(data)] = data
        return 0

    def on_readChunkInTwo(self):
        return 0

    def on_chunkSize(self):
        return 0

    def on_loadAnimation(self):
        name, chunk, animation = self.archives[self.registers[1]], self.argument(0, 1), self.argument(3)
        if (name, chunk) not in self.chunks:
            self.chunks[name, chunk] = len(files.read_frames(files.read_chunk(self.folder, name, chunk)) or ())
        self.write(animation + 4, 1, 1)
        self.write(animation + 0x18, self.chunks[name, chunk], 2)
        self.write(animation + 0x1A, 0xFFFF, 2)
        for place in range(animation + 0x1C, animation + 0x2C, 4):
            self.write(place, 0)
        self.write(animation + 0x2C, 0, 1)
        self.archives[animation] = chunk
        return 0

    def on_readRoom(self):
        """Fill the data of a room as the original does, from RESOURCE.TAB: the format is in the README."""
        number, target = self.argument(0, 2), self.argument(1)
        room = self.program.rooms[number]
        if target == self.names["room"]:
            self.loaded, self.read_areas, self.leaving = number, None, False
        for offset, value in zip((0, 2, 4, 8, 12, 16, 20, 24, 28, 32),
                                 (room["width"], room["height"]) + tuple(room["scroll"]) + tuple(room["player"])):
            self.write(target + offset, value, 2)
        for start, planes in zip((44, 460), room["planes"]):
            for number, *points in planes:
                for index, value in enumerate(points):
                    self.write_float(target + start + number * 52 + index * 4, value, 4)
        table, size = target + self.names["objects"] - self.names["room"], self.program.structures["Object"].size
        for thing in room["objects"]:
            place = table + thing["id"] * size
            for offset, key in enumerate(("icons", "cursor", "arrow", "arrow direction")):
                self.write(place + offset, thing[key], 1)
            for index, value in enumerate(thing["walk"] + thing["turn"] + thing["icon"] + thing["name"]):
                self.write(place + 4 + index * 4, value, 2)
            for offset, value in ((0x27, thing["facing"]), (0x28, thing["leaves at once"]), (0x9F, thing["id"]),
                                  (0xA0, 0)):
                self.write(place + offset, value, 1)
        for start, actions in ((0x2A, room["actions"]), (0x3F, room["items"])):
            for thing, which, function, approach in actions:
                self.write(table + thing * size + start + which * 3, function, 2)
                self.write(table + thing * size + start + which * 3 + 2, approach, 1)
        return 0

    def on_areaAt(self):
        key = self.read_areas
        if not key:
            return 0
        if key not in self.areas:
            runs = struct.iter_unpack("<HH", files.read_chunk(self.folder, *key))
            self.areas[key] = b"".join(struct.pack("<H", area) * length for area, length in runs)
        x, y = signed(self.argument(0, 2), 2), signed(self.argument(1, 2), 2)
        place = (y * self.get("room") + x) * 2
        return int.from_bytes(self.areas[key][place:place + 2], "little") if place >= 0 else 0

    # ----- time

    def check_progress(self):
        """The code that has run for long without a new turn of the game is stuck."""
        self.stalls = self.stalls + 1 if self.frames == self.checked else 0
        self.checked = self.frames
        if self.stalls > 12:
            self.stalls = 0
            raise Endless("goes round in circles")

    def on_updateScreen(self):
        """One turn of the game: all the timers are due."""
        self.frames += 1
        self.draws = 0
        if self.player:
            self.player.watch()
        self.ticks += 40
        for place in self.timers:
            self.memory[place] = 2
        place = self.names["quartersOfSecond"] - self.BASE
        self.memory[place] = min(255, self.memory[place] + 1)
        self.move_mouths()
        # The metronome of the dance: the player is always in time.
        self.write(self.metronome, 1, 1)
        return 0

    def move_mouths(self):
        """The mouths of the four that can talk are due."""
        place = self.names["gameEngine.textControl.ctPersonaje"] - self.BASE
        for number in range(4):
            self.memory[place + 12 * number + 1] = 2

    def library_GetTickCount(self):
        self.ticks += 40
        return self.ticks

    def on_randomNumber(self):
        self.draws += 1
        if self.draws > 20000:
            raise Endless("draws random numbers for ever")
        self.random = self.random * 1103515245 + 12345 & 0x7FFFFFFF
        return self.random >> 8

    def on_waitFor(self):
        self.note("wait", "wait(%d);" % self.argument(0))

    def on_waitForPlayerLine(self):
        self.set(TALKING[0], 0, 1)

    def on_waitForLine(self):
        self.set(TALKING[1], 0, 1)

    # ----- the player

    def on_waitForPlayerState(self):
        self.set("gameEngine.Sprite.ucEstadoSprite", self.argument(0), 1)

    def on_waitForPlayerStill(self):
        self.set("gameEngine.Sprite.ucEstadoSprite", 1, 1)

    def on_setPlayerState(self):
        self.set("gameEngine.Sprite.ucEstadoSprite", self.argument(0), 1)

    def on_goBackToRest(self):
        self.set("gameEngine.Sprite.ucEstadoSprite", 1, 1)

    def note_place(self, call, x, y, direction):
        """Write down where the player goes, and the object that has this place, if one has."""
        thing = next((thing for thing in range(1, 32) if (x, y) == (self.get("objects[%d].walkX" % thing),
                                                                    self.get("objects[%d].walkY" % thing))), None)
        name = files.object_name(self.program.text_records, self.room(), thing) if thing else ""
        self.note("walk", "%s(%d, %d, %d);%s" % (call, signed(x, 2), signed(y, 2), direction,
                                                 name and " // at " + name))

    def on_walkTo(self):
        """Walk in a few steps: what the scene does meanwhile, like closing a door, goes on."""
        x, y, direction, pose = (self.argument(number, 2) for number in (2, 3, 4, 5))
        left, top = self.get("gameEngine.Sprite.camAct.x"), self.get("gameEngine.Sprite.camAct.y")
        self.note_place("walkTo", x, y, direction & 0xFF)
        for step in range(1, self.STEPS + 1):
            self.put_player(left + (x - left) * step // self.STEPS, top + (y - top) * step // self.STEPS,
                            direction, pose)
            self.set("gameEngine.Sprite.ucEstadoSprite", 4, 1)
            for name, arguments in (("sceneAnimate", ()), ("sceneDraw", (0, 1))):
                if self.get(name, 4):
                    self.call(self.get(name, 4), *arguments)
            self.on_updateScreen()
        self.set("gameEngine.Sprite.ucEstadoSprite", 1, 1)

    def on_placePlayer(self):
        x, y, direction, pose = (self.argument(number, 2) for number in range(4))
        self.note_place("placePlayer", x, y, direction & 0xFF)
        self.put_player(x, y, direction, pose)
        self.set("gameEngine.Sprite.ucEstadoSprite", 1, 1)

    def put_player(self, x, y, direction, pose):
        player = "gameEngine.Sprite.camAct."
        self.set(player + "x", x)
        self.set(player + "y", y)
        if direction & 0xFF != 255:
            self.set(player + "direction", direction, 1)
        self.set(player + "pose", 0 if pose & 0xFF == 255 else pose, 1)

    def when_startPlayerAnimation(self):
        self.note("gesture", "startPlayerAnimation();")

    def when_endPlayerAnimation(self):
        self.note("gesture", "endPlayerAnimation(%d);" % self.argument(0, 1))

    def on_drawPlayerAnimation(self):
        animation = self.argument(0)
        self.draw(animation)
        if animation in self.archives:
            self.show_frame(self.archives[animation], signed(self.read(animation + 0x2E, 2), 2))
        return 0

    def on_loadPlayerSprites(self):
        numbers = tuple(self.argument(number, 1) for number in range(3))
        self.note("character", "loadPlayerSprites(%d, %d, %d);" % numbers)

    # ----- the room

    def when_goToRoom(self):
        code = self.argument(0, 2)
        name = {THE_END: "the end", MENU: "the menu"}.get(code)
        self.note("go", "goToRoom(%d); // %s" % (code, name) if name
                  else "goToRoom(kRoom%d, %d);" % (code // 10, code % 10))

    def on_isInRoom(self):
        """A room goes on until this is false."""
        return int(self.argument(0) // 10 == self.room() and not self.leaving and not self.get("loadingGame", 1))

    def on_drawScene(self):
        """The camera follows the player, unless the scene holds it still."""
        if self.argument(1, 1) and not self.read(self.HELD_STILL, 1):
            place = self.names["gameEngine.Sprite.camAct"]
            step = [self.read(place + offset) for offset in range(0, 20, 4)]
            self.call(self.names["scrollToPlayer"], *step, 0, this=self.names["room"])
        return 0

    def on_endRoom(self):
        self.set("roomLayers", 0, 1)

    def on_changeMaps(self):
        """Change walking zones and objects."""
        base, names = self.BASE, self.names
        for number in range(self.SHORT_LISTS.get(self.read(self.registers[4])) or self.argument(0, 1)):
            place = self.argument(1) + number * 3 - base
            kind, old, new = self.memory[place:place + 3]
            if kind > 1:
                continue
            self.note("zone", "%s(%d, %d);" % ("changeObject" if kind else "changeZone", old, new))
            source, target = ((names["loadedObjects"], names["maps"] + 0x10000) if kind
                              else (names["maps"], names["changedZones"]))
            values = self.memory[source - base:source - base + 0x10000]
            place = values.find(old)
            while place >= 0:
                self.memory[target - base + place] = new
                place = values.find(old, place + 1)

    def on_setLight(self):
        """The scenes that change the light little by little look at how much there is."""
        value = struct.unpack("<f", struct.pack("<I", self.argument(0)))[0]
        self.write_float(self.names["light"], max(0.0, min(1.0, value)), 4)

    # ----- lines, items and videos

    def on_loadChapterTexts(self):
        """Put the texts of the chapter in memory: a few scenes read them there."""
        chapter = self.memory[self.names["chapter"] - self.BASE]
        table, size = self.names["textRecords"] - self.BASE, self.program.structures["Text"].size
        count = self.program.described[self.names["textRecords"]][1]
        self.memory[table:table + count * size] = bytes(count * size)
        texts = self.program.text_records
        # The texts of the chapter first: the others fill the room that is left.
        chosen = sorted(texts, key=lambda one: (one // 10000000 != chapter, one))[:count]
        self.records = {identifier: number for number, identifier in enumerate(chosen)}
        for number, identifier in enumerate(chosen):
            words, speaker, channel = texts[identifier]
            struct.pack_into("<I401sBB", self.memory, table + number * size, identifier,
                             words.encode("cp1252", "replace"), speaker, channel)

    def on_findText(self):
        """Look for a text: its record, its voice and how many parts follow it."""
        identifier, line = self.argument(0), self.argument(1)
        record = self.records.get(identifier, 0xFFFF)
        parts = next(part for part in range(1, 11) if identifier + part not in self.records)
        self.write(line, record, 2)
        self.write(line + 2, record, 2)
        self.write(line + 5, parts if record != 0xFFFF else 0, 1)

    def words_of(self, room, group, index):
        """All the parts of a line, or None when the text does not exist."""
        texts, first = self.program.text_records, files.text_id(room, group, index)
        if first not in texts:
            return None
        return " ".join(texts[first + part][0] for part in range(10) if first + part in texts)

    def on_startLine(self):
        who, index, line, saying = self.argument(0, 1), self.argument(3, 1), self.argument(4), self.argument(5)
        hidden = self.argument(17, 1) == 2
        if hidden or self.note_line("say(", self.argument(1, 2), self.argument(2, 2), index) is None:
            self.write(saying, 0, 1)
            return
        self.write(line, 1, 2)
        self.write(line + 4, 1, 2)
        self.write(saying, 1, 1)
        self.start_talking(who)

    def start_talking(self, who=0):
        """The mouth of somebody starts to move: 0 is the player."""
        mouth = self.names["gameEngine.textControl.ctPersonaje"] + 12 * who
        self.memory[mouth - self.BASE:mouth - self.BASE + 10] = bytes((0, 2, 5, 0, 0, 0, 0, 0, 1, 0))
        self.set("playerPause", 7, 1)
        self.set("otherPause", 7, 1)

    def line_of(self, first):
        """The room, the group and the index of a line, in three arguments."""
        return self.argument(first, 2), self.argument(first + 1, 2), self.argument(first + 2, 1)

    def note_item(self, name, first):
        """Write down a close-up of an item, with its line when there is one."""
        call = "%s(%s" % (name, self.item(self.argument(0, 1)))
        if self.note_line(call + ", ", *self.line_of(first)) is None:
            self.note("item", call + ");")

    def on_showItem(self):
        self.note_item("showItem", 1)

    def on_showItemStill(self):
        self.note_line("showItemStill(", *self.line_of(0))

    def on_takeItem(self):
        self.note_item("takeItem", 2)
        self.note_line("say(", *self.line_of(5))
        said, self.diary = self.diary, []
        self.call(self.names["addItem"], self.argument(0, 1), this=self.names["chapter"])
        self.diary = said

    def when_addItem(self):
        self.note("item", "addItem(%s);" % self.item(self.argument(0, 1)))

    def when_removeItem(self):
        self.note("item", "removeItem(%s);" % self.item(self.argument(0, 1)))

    def on_showCloseUp(self):
        self.note_line("showCloseUp(%d, " % self.argument(0, 1), *self.line_of(1))

    def on_startHelpLine(self):
        self.note_line("startHelpLine(", *self.line_of(0))

    def on_showHelpPicture(self):
        self.note("hint", "showHelpPicture(%d);" % self.argument(0))

    def on_setHelpStep(self):
        """Whether the help gets to a new step. The original forgets to say so, and gives what is left in a register."""
        step, new = self.argument(0, 1), self.argument(0, 1) > self.get("Help_incid[1]", 1)
        if new:
            self.set("Help_incid[1]", step, 1)
            self.set("Help_incid[2]", 0, 1)
            self.set("Help_incid[3]", self.get("Help_incid[3]", 1) + 1 & 0xFF, 1)
        return int(new)

    def on_showNoEffect(self):
        self.note("nothing", "showNoEffect();")

    def on_openVideo(self):
        self.video = self.text_at(self.argument(1), wide=False).split("\\")[-1]
        return 1

    def on_playVideo(self):
        first, last = self.argument(2), self.argument(3)
        self.note("video", 'playVideo("%s"%s);' % (self.video, ", %d, %d" % (first, last) if first or last else ""))
        return 0

    def on_playEnding(self):
        self.note("video", "playEnding();")

    # ----- dialogues

    def on_prepareChoices(self):
        """List the lines of the menu that the player can choose now."""
        menu = self.names["menus"] + self.get("currentMenu", 1) * self.program.structures["Menu"].size
        shown = [option for option in range(20) if self.read(menu + option * 16, 1)]
        for row, option in enumerate(shown):
            self.write(self.names["optionOfRow"] + row, option, 1)
        self.set("rowCount", len(shown), 1)

    # ----- the library of the pictures

    def library_SetFrame(self):
        this, frame = self.registers[1], self.argument(0, 2)
        if frame != self.read(this + 0x1A, 2):
            self.write(this + 0x2C, 1, 1)
        self.write(this + 0x2E, frame, 2)

    def library_DrawFrame(self):
        """An animation shows its frame on a layer, when it is not there already. The one before goes or stays under."""
        this, layer = self.registers[1], self.argument(0)
        if self.read(this + 0x2C, 1) and self.argument(1, 1):
            self.library_EraseFrame()
        if self.draw(this):
            self.write(this + 0x1C, self.argument(2))
            self.write(this + 0x20, self.argument(3))
            self.write(this + 0x24, layer)
            self.write(this + 0x28, 1)
            self.write(layer + 0x15, 1, 1)
        return 0

    def draw(self, animation):
        """Whether an animation has a new frame to draw: then it is not new any more."""
        frame = signed(self.read(animation + 0x2E, 2), 2)
        new = self.read(animation + 0x2C, 1) and 0 <= frame < self.read(animation + 0x18, 2)
        if new:
            self.write(animation + 0x1A, frame, 2)
            self.write(animation + 0x2C, 0, 1)
        return new

    # The pictures of an animation are at 0x28. Here there is 1 while its frame is on the layer.
    def library_EraseFrame(self):
        self.write(self.registers[1] + 0x28, 0)

    library_EraseLastFrame = library_EraseFrame

    def library_FillTexture(self):
        self.empty_layer(self.registers[1])

    def library_CreateLayer(self):
        self.empty_layer(self.argument(0))
        return 0

    def empty_layer(self, layer):
        for animation, chunk in self.archives.items():
            if isinstance(chunk, int) and self.read(animation + 0x24) == layer:
                self.write(animation + 0x28, 0)

    def library_ChangeAlpha(self):
        self.write(self.registers[1] + 0x17, self.argument(0, 1), 1)

    def library_GetTotalFotogramas(self):
        return self.read(self.registers[1] + 0x18, 2)

    def library_D3DXVec2Normalize(self):
        x, y = self.single(self.argument(1)), self.single(self.argument(1) + 4)
        length = math.hypot(x, y) or 1.0
        self.write_float(self.argument(0), x / length, 4)
        self.write_float(self.argument(0) + 4, y / length, 4)
        return self.argument(0)

    def library_SetRect(self):
        for number in range(4):
            self.write(self.argument(0) + number * 4, self.argument(1 + number))
        return 1

    # ----- the library of the sounds: kind 0 is what one hears in the background, 1 the music, 2 the sounds

    def library_SND_Status(self):
        """4 for what is playing: a music goes on for a while, a sound is over at once."""
        started = self.playing.get((self.argument(0, 1), self.argument(1, 1)))
        return 4 if started is not None and self.frames - started < self.MUSIC else 2

    def library_SND_Detener(self):
        self.playing.pop((self.argument(0, 1), self.argument(1, 1)), None)

    def library_SND_Detener_Audio_Total(self):
        self.playing.clear()

    def library_SND_Fade(self):
        # The last argument says whether the music stops, once the volume has gone down.
        if self.argument(5, 1):
            self.library_SND_Detener()

    def library_SND_Reproducir(self):
        kind, channel, number, loops = self.argument(0, 1), self.argument(1, 1), self.argument(2), self.argument(3)
        self.set_volume(self.argument(10))
        if kind < 2:
            self.playing[kind, channel] = self.frames
        if kind:
            name = self.sound_name(number) if kind == 2 else ""
            call = "SND_Reproducir(%d, %d, %d, %d, ...);" % (kind, signed(channel, 1), number, loops)
            side, *zeros, volume, other = (self.single_argument(one) for one in range(5, 11))
            side, volume, other = side or "0.0f", volume or "0.0f", other or "0.0f"
            if (kind, channel, loops, self.argument(4)) == (2, 255, 1, 0) and not any(zeros) and volume == other:
                call = "playSound(%d, %s%s);" % (number, side, "" if volume == "1.0f" else ", " + volume)
            self.note("sound", call + (name and " // " + name))
        return 0

    def single_argument(self, number):
        """An argument that is a number with a point, as the scene files write it, or nothing for 0."""
        value = struct.unpack("<f", struct.pack("<I", self.argument(number)))[0]
        return lift.float_text(value, True) if value else ""

    def library_SND_ReproducirPasoAni(self):
        """A step of an animation. The scene files tell what is under the feet only when it is not the floor there."""
        place = self.names["gameEngine.Sprite.camAct"]
        floor = self.call(self.names["mapValue"], 6, self.read(place + 3, 2), self.read(place + 5, 2),
                          this=self.names["engine"]) & 0xFF
        ground = self.argument(0, 1)
        self.note("sound", "playStep(%s%s);" % (
            self.single_argument(2) or "0.0f", "" if ground == floor else ", %d" % ground))

    def sound_name(self, number):
        chapter = self.memory[self.names["chapter"] - self.BASE]
        if chapter not in self.sounds:
            path = files.game_file(self.folder, "Resource", "RESOURCE.S%02d" % chapter)
            self.sounds[chapter] = [entry[0] for entry in files.load_named(path)] if os.path.exists(path) else []
        return self.sounds[chapter][number] if number < len(self.sounds[chapter]) else ""

    def library_SND_SetVolumePan(self):
        self.set_volume(self.argument(4))

    def set_volume(self, volume):
        """The dance finds out which instruments are playing from the volume of each music."""
        if self.argument(0, 1) == 1:
            self.write(self.music + self.argument(1, 1) * 60 + 40, volume)

    # ----- the C library

    def on_memset(self):
        target, value, size = self.argument(0) - self.BASE, self.argument(1, 1), self.argument(2)
        if target > 0:
            self.memory[target:target + size] = bytes((value,)) * size
        return self.argument(0)

    def on_memcpy(self):
        target, source, size = self.argument(0) - self.BASE, self.argument(1) - self.BASE, self.argument(2)
        self.memory[target:target + size] = self.memory[source:source + size]
        return self.argument(0)

    def on_rand(self):
        return self.on_randomNumber() & 0x7FFF

    def on_strstr(self):
        found = self.string_at(self.argument(0)).find(self.string_at(self.argument(1)))
        return self.argument(0) + found if found >= 0 else 0

    def on_strncpy_s(self):
        self.put_string(self.argument(0), self.string_at(self.argument(2))[:self.argument(3)])
        return 0

    def on_strcat_s(self):
        self.put_string(self.argument(0), self.string_at(self.argument(0)) + self.string_at(self.argument(2)))
        return 0

    def on_itoa_s(self):
        self.put_string(self.argument(1), str(signed(self.argument(0))).encode())
        return 0

    def string_at(self, address):
        place = address - self.BASE
        return bytes(self.memory[place:self.memory.index(0, place)])

    def put_string(self, address, text):
        place = address - self.BASE
        self.memory[place:place + len(text) + 1] = text + b"\0"


class Finished(Exception):
    """The player has nothing left to do."""


class Step:
    """Something that the player did, or that happened by itself between two actions, and what came out of it."""

    def __init__(self, room, action=None, way=None):
        self.room, self.action = room, action
        self.way = way                  # without an action: the way into the room, or None for what happened later
        self.function = 0               # the address of the function of the action
        self.state = ()                 # [(address or name, value)]: what it looked at of the story, before it
        self.events = []                # [(kind, text)]: what the game did, see Game.note
        self.changes = []               # [(address, old value, new value)]: the variables of the story
        self.gained, self.lost, self.items = [], [], []  # items: the last ones are all that the player has after it
        self.goals = []                 # the goals of the summary that are done since then
        self.choices = []               # the lines of the dialogues that the player chose: [(room, group, index)]
        self.reads = frozenset()        # the addresses of the story that the game looked at
        self.before = []                # all the story before it, as story_values() gives it
        self.leads = 0                  # the code of the room where it ends
        self.after = frozenset()        # see Shortener
        self.made_up = False            # the story was not the one of the game: see situations.py


class Player:
    """Sits in front of the game: sees the objects, clicks on them, chooses the lines of the dialogues.

    What to do is up to the method decide(), that calls begin(). When the action is over done() gets the step.
    """

    FRAMES = 30000          # how many turns of the game an action can take
    PUZZLES = {304: range(5, 12), 508: range(1, 7)}      # {room: the objects of a puzzle that changes every time}

    def __init__(self, game):
        self.game = game
        game.player = self
        self.steps = []
        self.step = None                 # what the player is doing
        self.clicked = False             # the scene has not seen the click yet
        self.limit = self.FRAMES         # the turn of the game when the action has been going on for too long
        self.turns = self.throws = 0     # see look_around
        self.present = {}                # {chunk of the areas: {area: (its widest run of pixels, the middle of it)}}
        self.choices = []
        self.running = None              # the chapter that is running
        self.values, self.items, self.chapter = game.story_values(), [], 0
        self.goals_done, self.goals_place = set(), game.heap
        game.heap += 64
        game.replace_named("handleClick", self.turn)
        game.replace_named("updateChoices", self.choose)
        game.replace_named("updateCursor", self.look_around)

    def decide(self):
        """Do something: called when the game waits for a click."""

    def done(self, step):
        """Called after every step."""

    def pick(self, page, options):
        """Choose a line of a dialogue: options is [(number, line, menu that follows)]. Return its number, or None to
        press Escape."""

    # ----- running the game

    def play(self, code):
        """Play from the start of a chapter. Return why it is over."""
        game = self.game
        game.call(game.names["goToRoom"], code, 0, this=game.names["engine"])
        game.diary = []
        try:
            return self.run_chapters()
        except Finished as reason:
            return str(reason)

    def run_chapters(self):
        """Go on from the room where the player is, one chapter after the other."""
        game = self.game
        while game.get(ROOM) not in (THE_END, MENU):
            chapter = game.get(ROOM) // 1000
            if chapter != self.running:
                # Every chapter gets the same random numbers, whatever came before it.
                self.running, game.random = chapter, 0
                self.start_chapter(game.get(ROOM))
            game.call(game.names["runChapter%d" % chapter])
        return "the end"

    def start_chapter(self, code):
        """Called when a chapter starts, or goes on after another one."""

    def resume(self, start):
        """Go on from a snapshot that decide() has taken. Return why it is over."""
        game = self.game
        game.restore(start)
        self.clicked, self.step, self.running = False, None, game.get(ROOM) // 1000
        self.limit = game.frames + self.FRAMES
        try:
            game.resume(game.program.calling_convention(game.names["handleClick"])[0])
            return self.run_chapters()
        except Finished as reason:
            return str(reason)

    def watch(self):
        """Called at every turn of the game: gives up when an action never ends."""
        if self.game.frames > self.limit:
            raise Endless("waits for ever")

    # ----- what the player sees

    def room(self):
        return self.game.room()

    def objects(self):
        """The objects that are in the picture of the room now, with a point of each one: {number: (x, y)}."""
        game, areas = self.game, self.game.read_areas
        if areas not in self.present:
            widest, place = {}, 0
            # A scene that is only watched has no areas.
            for area, length in struct.iter_unpack("<HH", files.read_chunk(game.folder, *areas)) if areas else ():
                if length > widest.get(area, (0, 0))[0]:
                    widest[area] = (length, place + length // 2)
                place += length
            self.present[areas] = widest
        things, width = game.names["maps"] + 0x10000 - game.BASE, game.get("room")
        found = {}
        for area, (length, place) in self.present[areas].items():
            thing = game.memory[things + area]
            if thing and length > found.get(thing, (0, 0))[0]:
                found[thing] = (length, place)
        return {thing: (place % width, place // width) for thing, (_, place) in sorted(found.items())}

    def inventory(self):
        game = self.game
        count = game.get("gameEngine.Chapter.ucTotalObjetosCogidos", 1)
        table = game.names["gameEngine.Chapter.ucTablaObjetosCogidos"] - game.BASE
        return [item for item in game.memory[table + 1:table + 1 + count] if item]

    def action(self, kind, thing, what):
        """An action, with the function that the game has for it now."""
        game = self.game
        table = "objects" if kind in ("do", "with") else "itemObjects"
        place = game.names[table] + thing * 161 + (0x2A if kind in ("do", "look at") else 0x3F) + what * 3
        return Action(kind, thing, what, game.read(place, 2), game.read(place + 2, 1))

    def actions(self):
        """What the player can do now."""
        game, items = self.game, self.inventory()
        found = []
        for thing in self.objects():
            if thing in self.PUZZLES.get(self.room(), ()) and not self.is_right(thing):
                continue
            place = game.names["objects"] + thing * 161
            icons, cursor = game.read(place, 1), game.read(place + 1, 1)
            found += [("do", thing, verb) for verb in sorted({cursor, *files.ICONS.get(icons, ())} - {0})]
            if cursor != 4:
                found += [("with", thing, item) for item in items]
        for item in items:
            found.append(("look at", item, 1))
            found += [("join", item, other) for other in items if other != item]
        # The functions from 101 on are the ones of the scenes.
        return [action for action in (self.action(*one) for one in found) if action.function > 100]

    def is_right(self, thing):
        """Whether an object of a puzzle is the right one, as one can see or hear."""
        game = self.game
        if self.room() == 304:
            # The mummy always comes out the same number of sarcophagi further on.
            return game.get("C04_incid[3]", 1) or thing == game.get("C04_incid[1]", 1)
        # The dance: two instruments are not for a tango, and the ones that are playing already are not needed.
        instrument = game.memory[game.names["instruments"] + thing - 1 - game.BASE]
        return instrument < 4 and game.single(game.music + instrument * 60 + 40) != 1.0

    # ----- the turns

    def turn(self):
        """The game waits for a click."""
        game = self.game
        self.turns = self.throws = 0
        if self.clicked:
            self.clicked = False
            # The scene has had its chance to deal with the click by itself.
            if game.get("clicked", 1):
                game.set("clicked", 0, 1)
                self.attempt(self.step.action)
            self.end()
        # While somebody talks a click only skips the line, and a room that has just been left has one more turn.
        elif self.room() == game.loaded and game.get("input", 1) and not any(game.get(name, 1) for name in TALKING):
            self.decide()

    def look_around(self):
        """Called at every turn of a scene: one that never asks for a click gets some, here and there."""
        game = self.game
        self.turns += 1
        if self.turns < 40 or not game.get("input", 1) or self.clicked:
            return
        self.turns = 30
        places = list(self.objects().values()) + [(2, 2)]
        self.point_at(*places[self.throws % len(places)])
        self.throws += 1
        game.set("clicked", 1, 1)
        self.limit = game.frames + self.FRAMES
        if self.throws > 200:
            raise Finished("room %d does not listen" % self.room())

    def point_at(self, x, y):
        game = self.game
        game.set("mouseX", x - game.get("gameEngine.Screen.XScrAct"))
        game.set("mouseY", y - game.get("gameEngine.Screen.YScrAct"))

    def begin(self, action):
        """Do something: click on an object, or use the inventory."""
        game = self.game
        between = Step(self.room(), way=game.get(ROOM) % 10 if not self.step or self.step.room != self.room() else None)
        self.close(between)
        if between.events or between.changes:
            self.steps.append(between)
        self.step = Step(self.room(), action)
        self.step.function = game.read(game.names["functions"] + action.function * 4)
        self.limit = game.frames + self.FRAMES
        place = self.objects().get(action.thing) if action.kind in ("do", "with") else None
        if not place:
            self.attempt(action)
            self.end()
            return
        self.point_at(*place)
        self.hold(action)
        game.set("clicked", 1, 1)
        self.clicked = True

    def hold(self, action):
        """Put on the cursor the icon of a verb, or an item."""
        self.game.set(MOUSE + "ucIconoAct", action.what if action.kind == "do" else 5, 1)
        self.game.set(MOUSE + "ucRatonObjeto", action.what if action.kind == "with" else 0, 1)

    def attempt(self, action):
        """Run an action, and get out of it when the original would freeze."""
        game = self.game
        registers = game.registers[:]
        try:
            self.run(action)
        except Endless as error:
            # Leave the action as the original leaves the ones that end.
            game.registers[:] = registers
            game.draws = 0
            game.note("freeze", "// THE ORIGINAL FREEZES HERE: it %s" % error)
            for name in TALKING + ("inDialogue", "gameEngine.Screen.bAccionEnMarcha", "screenMode"):
                game.set(name, 0, 1)
            game.call(game.names["endPlayerAnimation"], 0, this=game.names["engine"])
            game.call(game.names["enableInput"], this=game.names["input"])

    def run(self, action):
        """Run the function of an action as the engine does after a click."""
        game, thing, number = self.game, action.thing, action.function
        game.set("gameEngine.Screen.ucObjetoPanta", thing, 1)
        if action.kind in ("do", "with"):
            if action.approach in (1, 2, 3):
                place = "objects[%d]." % thing
                facing = game.get(place + "facing", 1) if action.approach == 1 else 255
                game.put_player(game.get(place + "walkX"), game.get(place + "walkY"), facing, 0)
            game.set("gameEngine.Screen.ucObjetoAccionAct", thing, 1)
            game.set("gameEngine.Screen.AccionAct.function", number)
            game.set("gameEngine.Screen.AccionAct.approach", action.approach, 1)
            self.hold(action)
            game.call(game.names["runAction"], 0, this=game.names["engine"])
        else:
            game.set("screenMode", 1, 1)
            game.call(game.read(game.names["functions"] + number * 4))
            game.set("screenMode", 0, 1)
            # An item can leave something to do for when the inventory has closed.
            later = game.get("afterInventory", 1)
            if later:
                game.set("afterInventory", 0, 1)
                game.call(game.read(game.names["functions"] + later * 4))
            game.set(TALKING[0], 0, 1)
            game.call(game.names["enableInput"], this=game.names["input"])

    def end(self):
        """The action is over."""
        self.game.set(MOUSE + "ucRatonObjeto", 0, 1)
        step, starts = self.step, self.game.story_starts
        self.close(step)
        # What its own code looked at, and not what the animations of the room did meanwhile.
        for place in self.game.story_reads(step.function):
            if place in step.reads:
                number = bisect.bisect_right(starts, place) - 1
                step.state += ((place, step.before[number][place - starts[number]]),)
        self.steps.append(step)
        self.done(step)

    def close(self, step):
        """Write in a step what has happened since the last one."""
        game = self.game
        step.events, game.diary = game.diary, []
        step.before, self.values = self.values, game.story_values()
        step.changes = game.story_changes(step.before, self.values)
        step.reads = frozenset(game.seen)
        game.seen.clear()
        step.choices, self.choices = self.choices, []
        step.leads = game.get(ROOM)
        # Every chapter has its own items.
        chapter, items = game.memory[game.names["chapter"] - game.BASE], self.inventory()
        if chapter == self.chapter:
            step.gained = [item for item in items if item not in self.items]
            step.lost = [item for item in self.items if item not in items]
        self.chapter, self.items, step.items = chapter, items, items
        # The goals: 2 is for the ones that are done.
        if 1 <= chapter <= 6:
            place = self.goals_place - game.BASE
            game.memory[place:place + 40] = bytes(40)
            game.call(game.names["goalsOfChapter%d" % chapter], self.goals_place)
            step.goals = [goal for goal in range(1, 40)
                          if game.memory[place + goal] == 2 and goal not in self.goals_done]
            self.goals_done.update(step.goals)
            game.seen.clear()

    # ----- the dialogues

    def choose(self):
        """A menu of a dialogue is on the screen."""
        game = self.game
        if game.get("choiceMade", 1) or not game.get("input", 1):
            return
        rows = {game.read(game.names["optionOfRow"] + row, 1): row for row in range(game.get("rowCount", 1))}
        options = []
        for option in sorted(rows):
            place = game.names["menus"] + game.get("currentMenu", 1) * 320 + option * 16
            line = game.read(place + 2, 2), game.read(place + 4, 2), game.read(place + 6, 1)
            options.append((option, line, game.read(place + 1, 1)))
        page = tuple(sorted(line for _, line, _ in options))
        if self.room() == 302 and options[0][1][1] == 96:
            # Another puzzle, the exam of the oracle: one sees which picture has kept its place, and says what it is.
            options = [one for one in options if game.get("C02_incid[%d]" % (31 + one[0]), 1) == one[1][2]] or options
        chosen = self.pick(page, options)
        if chosen is None:
            game.set("escapePressed", 1, 1)
            game.set("choiceMade", 1, 1)
            game.note("choose", "// the player presses Escape")
            return
        line = next(line for option, line, _ in options if option == chosen)
        self.choices.append(line)
        game.set("chosenRow", rows[chosen], 1)
        game.set("choiceMade", 1, 1)
        game.note("choose", "// the player chooses %d, %d, %d: \"%s\"" % (line + (game.words_of(*line),)))


class Explorer(Player):
    """Plays the game by trying everything, until it ends.

    An action is worth trying again only when one of the variables that its code looks at has changed.
    """

    ORDER = {3: 0, 1: 1, 2: 2, 4: 4}     # the verbs: talk, look, use, then the items, then go
    ROOMS = 60                           # the rooms to go through, with nothing new to do, before giving up
    REPEATS = 8                          # how many times an action is repeated when only itself changes something
    ACTIONS, TALKS = 40, 500             # how many times an action is tried in all, and a dialogue

    def __init__(self, game):
        super().__init__(game)
        self.tried, self.count = set(), collections.Counter()
        self.again = {}                  # {action: (what it left in its variables, how many times in a row)}
        self.exits = collections.defaultdict(dict)       # {room: {action: [room where it leads, times it was used]}}
        self.idle = 0
        # The lines of the dialogues: how many times each one was chosen, in all and since the story last changed.
        self.chosen, self.lines = collections.Counter(), {}
        self.fresh, self.shown = collections.Counter(), set()
        self.follows, self.last = {}, None               # {(page, line): the page that came after it}
        self.state = None
        self.parts = []                  # [(code, snapshot, number of the first step)] for each change of chapter

    def start_chapter(self, code):
        self.parts.append((code, self.game.snapshot(), len(self.steps)))
        print("chapter %d" % (code // 1000), file=sys.stderr)

    def state_for(self, action):
        """What an action depends on: the values of the variables that its code looks at."""
        game = self.game
        function = game.read(game.names["functions"] + action.function * 4)
        return bytes(game.memory[place - game.BASE] for place in game.story_reads(function))

    def decide(self):
        room, best = self.room(), None
        for action in self.actions():
            key = (room if action.kind in ("do", "with") else 0,) + action[:4]
            state = (key, self.state_for(action))
            # What an action does by itself, like counting how many times it was done, soon says nothing new.
            left, times = self.again.get(key, (None, 0))
            if left == state[1] and times >= self.REPEATS:
                continue
            limit = self.TALKS if action.what == 3 else self.ACTIONS
            if state not in self.tried and self.count[key] < limit and action[:3] not in self.exits[room]:
                order = (self.count[key] // 4, self.ORDER[action.what] if action.kind == "do" else 3)
                if best is None or order < best[0]:
                    best = (order, action, state)
        if best:
            self.idle = 0
            action, self.state = best[1:]
        else:
            ways = self.exits[room]
            available = [action for action in self.actions() if action[:3] in ways]
            self.idle += 1
            if not available or self.idle > self.ROOMS:
                raise Finished("nothing left to try in room %d" % room)
            action, self.state = min(available, key=lambda one: ways[one[:3]][1]), None
            ways[action[:3]][1] += 1
        self.fresh, self.shown = self.lines.setdefault(self.state, (collections.Counter(), set()))
        self.begin(action)

    def done(self, step):
        """Keep what came out of an action, and decide whether it is worth doing again."""
        if self.last:
            self.follows[self.last] = None
            self.last = None
        if self.room() != step.room:
            self.exits[step.room].setdefault(step.action[:3], [self.room(), 0])
        if self.state is None:
            return
        key, before = self.state
        self.count[key] += 1
        # A dialogue with something else to ask is worth starting again.
        if any(self.fresh[line] == 0 and self.chosen[line] < self.REPEATS for line in self.shown):
            self.again.pop(key, None)
        else:
            self.tried.add(self.state)
            left, times = self.again.get(key, (None, 0))
            self.again[key] = (self.state_for(step.action), times + 1 if left == before else 1)

    def steps_to(self, page, wanted):
        """How many lines away from a page of a dialogue is one that is wanted, or None when no way is known.

        A page is the lines that are shown together; None is the end of the dialogue.
        """
        seen, work = {page}, [(page, 0)]
        for page, steps in work:
            if wanted(page):
                return steps
            for line in page or ():
                if (page, line) in self.follows and self.follows[page, line] not in seen:
                    seen.add(self.follows[page, line])
                    work.append((self.follows[page, line], steps + 1))
        return None

    def pick(self, page, options):
        """A new line, else one on the way to a new one, else one on the way out."""
        if self.last:
            self.follows[self.last] = page
        self.shown.update(page)
        best = None
        for option, line, following in options:
            if not self.fresh[line]:
                worth = (0, following == 255)
            else:
                after = self.follows.get((page, line))
                new = self.steps_to(after, lambda one: one and any(not self.fresh[other] for other in one))
                out = self.steps_to(after, lambda one: one is None)
                worth = (1, new) if new is not None else (2, 99 if out is None else out)
            order = (worth, self.fresh[line], self.chosen[line], option)
            if best is None or order < best[0]:
                best = (order, option, line)
        self.last = (page, best[2])
        self.chosen[best[2]] += 1
        self.fresh[best[2]] += 1
        return best[1]


class Follower(Player):
    """Follows a list of steps, and finds by itself the way from the room of a step to the one of the next.

    A step that cannot be done is skipped. One without an action stands for the start of a chapter, that can
    have a dialogue.
    """

    MOVES = 40              # how many rooms it can go through between two steps
    TRIES = 3               # how many times in a row it tries a door that stays closed
    TURNS = 160             # how many turns of the game it waits for something that is not there
    WAITS = 3               # how many times it waits before it tries the closed doors again

    def __init__(self, game, exits):
        super().__init__(game)
        # {room: {action: room where it leads}}: the exits, and what was used again as one
        self.exits = {room: {way: leads for way, (leads, times) in ways.items() if way[2] == 4 or times}
                      for room, ways in exits.items()}
        self.last_code = None            # the chapter where to stop, or None to go on until the end of the game
        self.allowed = 1000              # how many steps it can skip before it gives up
        self.marks = None                # when it is a list: the game before each step that is done
        self.follow(())

    def follow(self, plan):
        """Set the steps to follow."""
        self.plan, self.position = plan, 0
        self.wanted = []                 # the lines to choose in the next dialogue
        self.asked = collections.Counter()               # the other lines chosen since the last step
        # The story and the items just before each step: {position: (story_values(), inventory())}.
        self.found, self.skipped = {}, []                # skipped: the positions of the ones that could not be done
        self.moves, self.waited, self.waits, self.away = 0, 0, 0, False
        self.closed = collections.Counter()              # {(room, action): how many times a door did not open}

    def start_chapter(self, code):
        if self.last_code is not None and code // 1000 == self.last_code // 1000:
            raise Finished("the part is over")
        if self.position < len(self.plan) and not self.plan[self.position].action:
            self.next_step(self.plan[self.position].choices)

    def decide(self):
        if self.waited % 20:
            # While it waits it does not look around at every turn, that takes long.
            self.waited += 1
            return
        if self.position == len(self.plan) or not self.plan[self.position].action:
            raise Finished("the steps are over")
        step = self.plan[self.position]
        there = self.room() == step.room
        action = self.find(step) if there else self.way_to(step.room)
        if not action:
            # Somebody who walks around, or a door that is about to open.
            self.waited += 1
            if self.waited <= self.TURNS:
                return
            if self.closed and self.waits < self.WAITS:
                self.closed.clear()
                self.waited, self.waits = 0, self.waits + 1
                return
            # A room that one leaves and enters again can have everything in its place.
            if there and not self.away:
                action = next((one for one in self.actions() if one[:3] in self.exits.get(self.room(), ())), None)
            if not action:
                self.skipped.append(self.position)
                self.found[self.position] = self.game.story_values(), self.inventory()
                if len(self.skipped) > self.allowed:
                    raise Finished("%s of room %d cannot be done" % (step.action[:3], step.room))
                self.next_step(())
                self.waited = self.TURNS // 2
                return
            self.away = True
            there = False
        self.waited = 0
        self.moves += 1
        if there:
            self.found[self.position] = self.game.story_values(), self.inventory()
            if self.marks is not None:
                self.marks.append((self.game.snapshot(), step))
            self.next_step(step.choices)
        elif self.moves > self.MOVES:
            raise Finished("lost in room %d, on the way to room %d" % (self.room(), step.room))
        self.asked.clear()
        self.begin(action)

    def next_step(self, choices):
        self.position += 1
        self.wanted, self.moves, self.waits, self.away = list(choices), 0, 0, False
        self.closed.clear()

    def find(self, step):
        """The action of a step, if it can be done now."""
        puzzle = self.PUZZLES.get(step.room, ())
        if step.action.thing in puzzle:
            # The right object is another one every time.
            return next((one for one in self.actions() if one.thing in puzzle and one.what == step.action.what), None)
        return next((one for one in self.actions() if one[:3] == step.action[:3]), None)

    def done(self, step):
        if self.room() == step.room:
            self.closed[step.room, step.action[:3]] += 1

    def way_to(self, target):
        """The action that starts the shortest way to a room."""
        available = {action[:3]: action for action in self.actions()}
        seen, work = {self.room()}, [(self.room(), None)]
        for room, first in work:
            for way, leads in self.exits.get(room, {}).items():
                if leads in seen or self.closed[room, way] >= self.TRIES or not first and way not in available:
                    continue
                if leads == target:
                    return available[first or way]
                seen.add(leads)
                work.append((leads, first or way))
        return None

    def pick(self, page, options):
        """A line that the step wants, else the way out of the dialogue, else the line that was chosen the least."""
        for line in self.wanted:
            for option, other, _ in options:
                if other == line:
                    self.wanted.remove(line)
                    return option
        option, line, _ = min(options, key=lambda one: (self.asked[one[1]], one[2] != 255, one[0]))
        self.asked[line] += 1
        return option

    def go_on(self, start, plan):
        """Follow a list of steps from a snapshot that decide() has taken. Return why it is over."""
        self.follow(plan)
        self.steps = []
        try:
            return self.resume(start)
        except (Endless, MachineError):
            return "stuck"


class Shortener(Follower):
    """Looks for the few steps that lead to the end, among all the ones that were done in one or more parts of the game.

    "kept" holds the steps to follow, by their place in the list of all of them. "choices_of" holds the lines to
    choose, for the dialogues where a few are enough.
    """

    def __init__(self, game, exits, parts, snapshot, last_code=None):
        super().__init__(game, exits)
        self.snapshot, self.last_code = snapshot, last_code
        self.all, self.kept, self.choices_of = [], set(), {}
        for steps in parts:
            self.kept.add(len(self.all))
            self.all.append(Step(0))
            for step in steps:
                last = self.all[-1]
                if step.action:
                    step.after = frozenset()    # what the game looked at later: it says what one finds in the room
                    self.all.append(step)
                    continue
                # What happened by itself goes with what came before it: an action, or the start of the part.
                last.choices, last.changes = last.choices + step.choices, last.changes + step.changes
                last.gained, last.lost = last.gained + step.gained, last.lost + step.lost
                last.after |= step.reads
        for number, step in enumerate(self.all):
            step.number = number
        self.actions_done = [number for number, step in enumerate(self.all) if step.action]
        self.goals = {goal for steps in parts for step in steps for goal in step.goals}      # the ones to reach

    def step_with(self, number, choices=None):
        """A step with fewer lines to choose."""
        step = copy.copy(self.all[number])
        step.choices = self.choices_of.get(number, step.choices) if choices is None else choices
        return step

    def from_start(self):
        """Follow the steps that are kept, from the start. Return why it is over."""
        game = self.game
        game.restore(self.snapshot)
        self.follow([self.step_with(number) for number in sorted(self.kept)])
        self.clicked, self.step, self.steps, self.running = False, None, [], None
        self.limit = game.frames + self.FRAMES
        self.values, self.items, self.chapter = game.story_values(), [], 0
        self.goals_done.clear()
        try:
            return self.run_chapters()
        except Finished as reason:
            return str(reason)
        except (Endless, MachineError):
            return "stuck"

    # ----- which steps are needed

    def touched(self, number):
        """The variables that a step changed, and the items that it gave or took."""
        step = self.all[number]
        # Every inventory numbers its items from 1.
        inventory = files.inventory_room(step.room)
        return {address for address, _, _ in step.changes} | {(inventory, item) for item in step.gained + step.lost}

    def items_of(self, number):
        """The items that an action uses."""
        step = self.all[number]
        kind, thing, what = step.action[:3]
        items = {"with": (what,), "join": (thing, what), "look at": (thing,)}.get(kind, ())
        return {(files.inventory_room(step.room), item) for item in items}

    def guess(self):
        """Keep the steps that changed something that a later one looked at, starting from the last one."""
        looked = set()
        for number in self.actions_done:
            # What the doors look at says whether they are open.
            if self.all[number].leads // 10 != self.all[number].room:
                looked |= self.all[number].reads
        for number in reversed(self.actions_done):
            if number == self.actions_done[-1] or self.all[number].goals or self.touched(number) & looked:
                self.kept.add(number)
                looked |= self.all[number].reads | self.all[number].after | self.all[number - 1].after
                looked |= self.items_of(number)

    def complete(self):
        """Follow the steps from the start, and add the ones that turn out to be missing, until they lead to the end."""
        while True:
            reason, followed = self.from_start(), sorted(self.kept)
            if self.is_over(reason) or len(followed) == len(self.all):
                return reason
            found = {followed[position]: values for position, values in self.found.items()}
            last = self.actions_done[-1]
            found[last] = self.game.story_values(), self.inventory()
            wrong = [followed[position] for position in self.skipped]
            wrong += [number for number in self.actions_done if set(self.all[number].goals) - self.goals_done]
            seen = set()
            if not any(self.explain(number, found, seen) for number in wrong + [last]):
                # When nothing explains it: the last ones that were left out.
                self.kept.update([number for number in self.actions_done if number not in self.kept][-20:])

    def explain(self, number, found, seen):
        """Add the steps without which one could not be done, or did not do what it had done the first time.

        "found" says what the story was before each step, this time. Return False when nothing was different.
        """
        if number in seen or number not in found:
            return False
        seen.add(number)
        step, (values, items) = self.all[number], found[number]
        # What was different the first time: an item, something that the step looks at, or the rest of the room.
        different = {address for address, _, _ in self.game.story_changes(values, step.before)}
        room = set().union(*(one.reads | one.after for one in self.all[:number] if one.room == step.room))
        for looked in ({(inventory, item) for inventory, item in self.items_of(number) if item not in items},
                       different & step.reads, different & room):
            makers = {one for one in self.actions_done if one < number and self.touched(one) & looked}
            if makers - self.kept or makers & set(self.choices_of):
                self.kept |= makers
                for one in makers:
                    self.choices_of.pop(one, None)
                return True
            # All the steps that made it so were done, but something was already different for them.
            if any(self.explain(one, found, seen) for one in sorted(makers, reverse=True)):
                return True
        return False

    # ----- leaving out what is not needed

    def is_over(self, reason):
        return reason in ("the part is over", "the end") and self.goals <= self.goals_done

    def reaches_end(self, start, plan):
        self.goals_done.clear()
        return self.is_over(self.go_on(start, plan))

    def shorten(self, seconds):
        """Leave out the steps that the game can do without, starting from the last ones.

        Every attempt starts from the game as it was before the steps that it leaves out: so it only
        has to play the ones after them, that are few already.
        """
        until = time.monotonic() + seconds
        self.marks = marks = []
        self.from_start()
        self.marks, self.allowed = None, len(self.skipped)
        kept, size, index = [], 1, len(marks)
        while index and time.monotonic() < until:
            size = min(size, index)
            if self.reaches_end(marks[index - size][0], kept):
                index -= size
                size *= 2
            elif size > 1:
                size //= 2
            else:
                index -= 1
                before, step = marks[index]
                kept.insert(0, self.fewer_choices(before, step, kept, until))
        self.allowed = 1000
        self.kept = {number for number in self.kept if not self.all[number].action}
        self.kept |= {step.number for _, step in marks[:index]} | {step.number for step in kept}
        self.choices_of = {step.number: step.choices for step in kept if step.choices != self.all[step.number].choices}

    def fewer_choices(self, start, step, others, until):
        """Leave out of a step the lines of the dialogue that do not matter."""
        size = len(step.choices)
        while size:
            first = 0
            while first < len(step.choices) and time.monotonic() < until:
                shorter = self.step_with(step.number, step.choices[:first] + step.choices[first + size:])
                if self.reaches_end(start, [shorter] + others):
                    step = shorter
                else:
                    first += size
            size //= 2
        return step


class Visitor(Player):
    """Goes into a room with a story of its own, and does there what it is told, every time from the same point.

    An action is repeated until it gives the same result twice, or it takes the player to another room.
    """

    TIMES = 10              # how many times an action is repeated at most
    ENTRIES = 3             # how many times it tries to enter, when the story takes the player elsewhere

    def __init__(self, game, code, story, items, actions):
        super().__init__(game)
        self.code = code                 # where to go: room * 10 + the way in, or None to stay where the chapter starts
        self.story, self.start_items = story, items      # [(variable, value)]; the items, or None for the usual ones
        self.pending = list(actions)                     # [(kind, object, verb or item)]
        self.results = []                                # [(action, steps)]
        self.current, self.mark, self.entries = None, None, 0

    def visit(self, start):
        """Do everything, from the start of a chapter. Return why it could not."""
        try:
            reason = self.play(start)
            # An action can end the game: the others start again from the room.
            while self.pending and self.mark:
                reason = self.resume(self.mark)
        except Endless as error:
            return "with this story the original %s" % error
        return reason if self.pending else ""

    def decide(self):
        game = self.game
        if not self.mark:
            if not self.entries:
                self.set_story()
            if self.code and (not self.entries or self.room() != self.code // 10):
                if self.entries == self.ENTRIES:
                    raise Finished("this story takes the player to room %d" % self.room())
                self.entries += 1
                self.enter()
                return
            self.entries = 1
            self.mark = game.snapshot()
        while not self.current or not self.is_possible(self.current):
            if not self.pending:
                raise Finished("everything is done")
            self.prepare(self.pending.pop(0))
        self.begin(self.action(*self.current))

    def enter(self):
        """Go to the room, also from the room itself: a chapter can start there, before the story was set."""
        game = self.game
        game.leaving = True
        game.call(game.names["goToRoom"], self.code, game.get("skipWalkIn", 1), this=game.names["engine"])

    def set_story(self):
        game = self.game
        for name, value in self.story:
            game.set(name, value, game.size_of(name))
        if self.start_items is not None:
            game.set("gameEngine.Chapter.ucTotalObjetosCogidos", 0, 1)
            self.give(self.start_items)

    def give(self, items):
        game = self.game
        for item in items:
            if item not in self.inventory():
                game.call(game.names["addItem"], item, this=game.names["chapter"])

    def is_possible(self, action):
        """Whether the object is in the picture, and the scene has a function for the action."""
        return (action[0] not in ("do", "with") or action[1] in self.objects()) and self.action(*action).function > 100

    def prepare(self, action):
        """Go back to when the player had just come in, with the items that an action needs."""
        self.game.restore(self.mark)
        self.current = action
        self.results.append((action, []))
        kind, thing, what = action
        self.give({"with": (what,), "join": (thing, what), "look at": (thing,)}.get(kind, ()))
        self.close(Step(0))

    def done(self, step):
        steps = self.results[-1][1]
        known = any(one.events == step.events and one.changes == step.changes for one in steps)
        if known or len(steps) == self.TIMES or self.room() != step.room:
            self.current = None
        if not known:
            steps.append(step)

    def pick(self, page, options):
        """The lines that were chosen the least, and the way out last."""
        option, line, _ = min(options, key=lambda one: (self.choices.count(one[1]), one[2] == 255, one[0]))
        return option


# ----- what comes out


def words_for(texts, room, action):
    """What the player does, in words: "use KEY with DOOR"."""
    kind, thing, what = action[:3]
    if kind in ("look at", "join"):
        name = files.item_name(texts, room, thing)
        return "look " + name if kind == "look at" else "use %s with %s" % (files.item_name(texts, room, what), name)
    name = files.object_name(texts, room, thing) or "object %d" % thing
    return "%s %s" % (files.VERBS[what], name) if kind == "do" else "use %s with %s" % (
        files.item_name(texts, room, what), name)


def goal_words(texts, goal):
    """The first sentence with which the summary of the game tells a goal that is done."""
    return texts[files.text_id(0, 90, goal, 0)][0]


def write_results(out, game, steps):
    """What came out of an action, or of a way into a room: every result that is different from the others."""
    shown = {}
    for step in steps:
        result = tuple(text for _, text in step.events), tuple(step.changes)
        shown.setdefault(result, []).append(step)
    for number, (result, alike) in enumerate(shown.items(), 1):
        state = ", ".join("%s = %d" % (place if isinstance(place, str) else game.story_name(place), value)
                          for place, value in alike[0].state)
        times = ", made up" if alike[0].made_up else ", %d times" % len(alike) if len(alike) > 1 else ""
        out.write("    // %d%s%s\n" % (number, times, ", with " + state if state else ""))
        for text in result[0]:
            out.write("    %s\n" % text)
        for place, old, new in result[1]:
            out.write("    %s = %d; // was %d\n" % (game.story_field(place), new, old))
        if not any(result):
            out.write("    // nothing\n")


def page_of(step):
    """The room where write_rooms() tells a step. What the player does with the items is under 100, 200..."""
    return files.inventory_room(step.room) if step.action and step.action.kind in ("look at", "join") else step.room


def write_rooms(folder, game, steps):
    """One file for each room, and one for the items of each chapter, with all that was done there."""
    texts = game.program.text_records
    pages = collections.defaultdict(lambda: collections.defaultdict(list))
    for step in steps:
        if step.action:
            order = {"do": 1, "with": 2, "look at": 1, "join": 2}[step.action.kind]
            pages[page_of(step)][(1, step.action.thing, order, step.action.what)].append(step)
        else:
            pages[page_of(step)][(0, 9 if step.way is None else step.way)].append(step)
    os.makedirs(folder, exist_ok=True)
    for page, groups in pages.items():
        inventory = page == files.inventory_room(page)
        name = "items%d.txt" % page if inventory else "room%d.txt" % page
        with open(os.path.join(folder, name), "w", encoding="utf-8", newline="\n") as out:
            out.write("What the original does %s, as play.py has seen it.\n" % (
                "with the items of room %d of RESOURCE.TAB" % page if inventory else "in room %d" % page))
            for group, same in sorted(groups.items()):
                step = same[0]
                if step.action:
                    out.write("\n%s: function %X\n" % (words_for(texts, step.room, step.action), step.function))
                elif step.way is None:
                    out.write("\nby itself, between two actions\n")
                else:
                    out.write("\nway in %d\n" % step.way)
                write_results(out, game, same)


def write_walkthrough(out, game, steps):
    """The steps from the start to the end, with what changes and the goals that they reach."""
    texts = game.program.text_records
    room = None
    for step in steps:
        if step.room != room:
            room = step.room
            out.write("\nroom %d\n" % room)
        if step.action:
            leads = step.leads // 10
            out.write("    %s%s%s\n" % (
                words_for(texts, room, step.action),
                "  (the right one changes every time)" if step.action.thing in Player.PUZZLES.get(room, ()) else "",
                "" if leads == room or step.leads in (THE_END, MENU) else "  -> room %d" % leads))
        for line in step.choices:
            out.write('        "%s"\n' % game.words_of(*line))
        for sign, items in (("+", step.gained), ("-", step.lost)):
            for item in items:
                out.write("        %s %s\n" % (sign, files.item_name(texts, room, item)))
        for goal in step.goals:
            out.write("        GOAL %d: %s\n" % (goal, goal_words(texts, goal)))


def write_stories(out, game, steps, last_story):
    """A function for each goal, that puts the story where it is when the goal has just been reached."""
    texts = game.program.text_records
    out.write("// The story of the original when each goal has just been reached, in the walkthrough of play.py.\n"
              "// A command of the debugger that calls these functions lets one start from any point of the game.\n")
    for index, step in enumerate(steps):
        values = steps[index + 1].before if index + 1 < len(steps) else last_story
        for goal in step.goals:
            out.write("\n// %s\nvoid NextBigThingEngine::storyAtGoal%d() {\n" % (goal_words(texts, goal), goal))
            for (address, size, _), data in zip(game.story, values):
                if size <= 4 and any(data):
                    out.write("\t%s = %d;\n" % (game.story_field(address), int.from_bytes(data, "little")))
                elif size > 4:
                    for offset, value in enumerate(data):
                        if value:
                            out.write("\t%s = %d;\n" % (game.story_field(address + offset), value))
            for item in step.items:
                out.write("\taddItem(%s);\n" % tables.identifier(files.item_name(texts, step.room, item)))
            if step.leads not in (THE_END, MENU):
                out.write("\tgoToRoom(kRoom%d, %d);\n" % (step.leads // 10, step.leads % 10))
            out.write("}\n")


# ----- the commands


def search_part(task):
    """Look for the short way through a part of the game: runs in a process of its own."""
    folder, exits, steps, snapshot, last_code, seconds = task
    shortener = Shortener(Game(lift.load_program(folder), folder), exits, [steps], snapshot, last_code)
    shortener.guess()
    shortener.complete()
    shortener.shorten(seconds)
    return shortener.kept, shortener.choices_of


def search_way(folder, explorer, seconds):
    """Find the few steps that lead to the end of the game. Return the Shortener that has followed them."""
    parts, tasks = [], []
    for number, (_, snapshot, first) in enumerate(explorer.parts):
        code, _, last = explorer.parts[number + 1] if number + 1 < len(explorer.parts) else (None, None, None)
        parts.append(explorer.steps[first:last])
        tasks.append((folder, dict(explorer.exits), parts[-1], snapshot, code, seconds))
    with concurrent.futures.ProcessPoolExecutor(max(1, min(len(tasks), (os.cpu_count() or 2) // 2))) as pool:
        found = list(pool.map(search_part, tasks))
    # All the parts together: something that a part can do without can be needed by a later one.
    whole = Shortener(Game(explorer.game.program, folder), explorer.exits, parts, explorer.parts[0][1])
    first = 0
    for steps, (kept, choices) in zip(parts, found):
        whole.kept |= {first + number for number in kept}
        whole.choices_of.update((first + number, lines) for number, lines in choices.items())
        first += 1 + sum(1 for step in steps if step.action)
    return whole, whole.complete()


def play_game(folder, output, seconds):
    """Play the whole game, find the short way to the end and write everything."""
    program = lift.load_program(folder)
    explorer = Explorer(Game(program, folder))
    reason = explorer.play(1000)
    print("%s, after %d actions; %d goals reached" % (
        reason, sum(1 for step in explorer.steps if step.action), len(explorer.goals_done)), file=sys.stderr)
    write_rooms(os.path.join(output, "rooms"), explorer.game, explorer.steps)
    for step in explorer.steps:
        for kind, text in step.events:
            if kind == "freeze":
                print("room %d, %s: %s" % (step.room, words_for(program.text_records, step.room, step.action), text),
                      file=sys.stderr)
    if reason != "the end":
        return
    print("looking for the short way", file=sys.stderr)
    follower, reason = search_way(folder, explorer, seconds)
    print("%s, after %d actions; %d goals reached" % (
        reason, sum(1 for step in follower.steps if step.action), len(follower.goals_done)), file=sys.stderr)
    with open(os.path.join(output, "walkthrough.txt"), "w", encoding="utf-8", newline="\n") as out:
        out.write("The way from the start to the end of the game, tried on the code of the original by play.py.\n")
        write_walkthrough(out, follower.game, follower.steps)
    with open(os.path.join(output, "stories.cpp"), "w", encoding="utf-8", newline="\n") as out:
        write_stories(out, follower.game, follower.steps, follower.values)


def read_story(goal):
    """The story that "game" has written for a goal: [(variable, value)] and the names of the items."""
    path = os.path.join(PLAYED, "stories.cpp")
    if not os.path.exists(path):
        sys.exit("%s is not there: run the command game first" % path)
    match = re.search(r"::storyAtGoal%d\(\) \{\n(.*?)\n\}" % goal, open(path, encoding="utf-8").read(), re.DOTALL)
    if not match:
        sys.exit("%s: there is no goal %d" % (path, goal))
    variables = re.findall(r"(_state\.[\w\[\]]+) = (\d+);", match.group(1))
    return [(name, int(value)) for name, value in variables], re.findall(r"addItem\((\w+)\);", match.group(1))


def prepare_visit(game, code, story, goal=None):
    """What a visitor needs to go into a room: (where the chapter starts, way in, story, items).

    The code is a room, or a room * 10 + the way in. The items are None for the ones of the start of the chapter."""
    room, items = code // 10 if code > 999 else code, None
    if goal:
        (first, item_names), texts = read_story(goal), game.program.text_records
        known = {tables.identifier(files.item_name(texts, room, item)): item for item in range(1, 32)}
        story, items = first + story, [known[name] for name in item_names if name in known]
    try:
        for name, _ in story:
            game.place(name)
    except MachineError as error:
        sys.exit(str(error))
    # A chapter starts from its beginning, but for the last one: it goes on from the point where the story is.
    if room > 601:
        game.set("F00_incid[20]", 2 if room == 608 else 1, 1)
    start = 5100 if files.SECOND_INVENTORY <= room < 600 else room // 100 * 1000
    return start, code if code > 999 else code * 10 + 1, story, items


def visit_room(folder, out, code, words, story, goal=None):
    """Do some actions in a room, or all of them, and write what the original does."""
    program = lift.load_program(folder)
    texts, game = program.text_records, Game(program, folder)
    room = code // 10 if code > 999 else code
    if room not in program.rooms:
        sys.exit("%d: there is no such room" % room)
    inventory = room == files.inventory_room(room)
    data = program.rooms[room]
    actions = [("look at" if inventory else "do", thing, verb)
               for thing, verb, function, _ in data["actions"] if function > 100]
    actions += [("join" if inventory else "with", thing, item)
                for thing, item, function, _ in data["items"] if function > 100]
    names = {action: words_for(texts, room, action) for action in actions}
    chosen = [action for action in actions if words.lower() == names[action].lower()]
    chosen = chosen or [action for action in actions if words.lower() in names[action].lower()]
    if not actions:
        sys.exit("room %d: there is nothing to do there" % room)
    if not chosen:
        sys.exit("room %d has no action like this. It has:\n    %s" % (room, "\n    ".join(names.values())))
    start, code, story, items = prepare_visit(game, code, story, goal)
    visitor = Visitor(game, None if inventory else code, story, items, chosen)
    reason = visitor.visit(start)
    for action, steps in visitor.results:
        out.write("%s: " % names[action])
        if steps:
            out.write("function %X\n" % steps[0].function)
            write_results(out, game, steps)
        else:
            out.write("cannot be done with this story\n")
        out.write("\n")
    if reason:
        sys.exit(reason)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("room", "game"))
    parser.add_argument("what", nargs="*", help="for room: its number, what the player does (every action when nothing "
                                                "is said), and the variables of the story, like A01_incid[3]=1")
    parser.add_argument("--after", type=int, metavar="GOAL",
                        help="with room: start from the story as it is after a goal, that the command game has written")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("--seconds", type=int, default=600, help="with game: how long it can look for the short way")
    parser.add_argument("-o", "--output", help="a file for room, a folder for game (played, next to this script)")
    args = parser.parse_intermixed_args()
    files.check_game(args.game)
    if args.command == "game":
        if args.what:
            parser.error("game takes no words")
        play_game(args.game, args.output or PLAYED, args.seconds)
        return
    if not args.what or not args.what[0].isdigit():
        parser.error("room takes the number of a room")
    story = [re.fullmatch(r"([\w.\[\]]+)=(\d+)", word) for word in args.what[1:] if "=" in word]
    if not all(story):
        parser.error("a variable is set like this: A01_incid[3]=1")
    out = open(args.output, "w", encoding="utf-8", newline="\n") if args.output else sys.stdout
    visit_room(args.game, out, int(args.what[0]), " ".join(word for word in args.what[1:] if "=" not in word),
               [(match.group(1), int(match.group(2))) for match in story], args.after)


if __name__ == "__main__":
    main()
