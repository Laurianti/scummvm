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

"""See where the animations of the rooms are drawn and how they move, by running the original.

animations.py                 all the rooms, in played/animations
animations.py 101 104 ...     some rooms, on the screen

First there are the animations of the room, from the back to the front: which ones are behind the player, in front, or
in the place of the player. Then how they move. Nearly everything that moves has a state, a number: in each state its
animation goes from a frame to another one, sometimes with a sound, and then another state comes. In the scene files
this takes two long functions: one gives the first frame of each state, the other moves the frames on. Here it is a
table, with a line for each state.
"""

import argparse
import bisect
import collections
import concurrent.futures
import io
import os
import re
import sys

import compare
import files
import lift
import play
import tables
from machine import Endless, MachineError, signed
from scenes import Function, NotUnderstood, Scenes


SET_FRAME_RE = re.compile(r"(\.|->)SetFrame\(")

# Something that moves: its animation and the other ones that go with it, as {name: address}, the function that sets
# its state, where the state is, the function that moves the frames on, and the numbers of its states.
Thing = collections.namedtuple("Thing", "animation others setter argument state mover numbers")

# What one sees in a state: the frames as [first, last] pieces, the sounds as [(frame or None for the end, sound)], the
# state that comes after or None when it goes on for ever, how many turns it has lasted, the frames of the other
# animations as {name: (first, last)}, and whether it has asked for a random number.
Run = collections.namedtuple("Run", "pieces sounds after turns others chance")

# An animation that a room loads: its name in the scene files, where it is in memory, its chunk, how many frames it has,
# when it is loaded, the layers where it is drawn, whether a frame takes the place of the one before, whether it is
# always at the same place, and the functions that draw it.
Picture = collections.namedtuple("Picture", "name place chunk frames condition layers erases still functions")
PLAYER = 99         # the layer of what is drawn in the place of the player


class Game(compare.Game):
    """The game of compare.py, where nobody opens the mouth. It keeps in mind how every room uses its layers."""

    def __init__(self, program, folder):
        # {animation: {(layer or PLAYER, whether the frame before goes away, x, y): the functions that draw it there}}
        self.ways = collections.defaultdict(lambda: collections.defaultdict(set))
        # The functions that change the alpha of a layer, {(room, layer): {alpha: functions}}, or the light.
        self.alphas = collections.defaultdict(lambda: collections.defaultdict(set))
        self.lights = collections.defaultdict(set)
        self.playing_on = True                           # nobody has moved anything by hand yet
        super().__init__(program, folder)

    # The mouth stays shut: what is left is the first of the frames where somebody talks.
    def on_mouthFrame(self):
        return 0

    def on_playerMouthFrame(self):
        return 0

    def caller(self):
        """The function that has called the one that takes the place of the original."""
        starts = self.program.function_starts
        return starts[bisect.bisect_right(starts, self.read(self.registers[4])) - 1]

    def layer_at(self, address):
        """The number of a layer of the room, or None."""
        number, inside = divmod(address - self.names["roomLayer"], self.program.structures["Layer"].size)
        return PLAYER if address == self.names["playerLayer"] else number if not inside and 0 <= number < 11 else None

    def library_DrawFrame(self):
        way = self.layer_at(self.argument(0)), self.argument(1, 1), signed(self.argument(2)), signed(self.argument(3))
        if way[0] is not None and self.playing_on:
            self.ways[self.registers[1]][way].add(self.caller())
        return super().library_DrawFrame()

    def on_drawPlayerAnimation(self):
        if self.playing_on:
            self.ways[self.argument(0)][PLAYER, 1, 0, 0].add(self.caller())
        return super().on_drawPlayerAnimation()

    def library_ChangeAlpha(self):
        super().library_ChangeAlpha()
        layer = self.layer_at(self.registers[1])
        if layer is not None and self.playing_on:
            self.alphas[self.loaded, layer][self.argument(0, 1)].add(self.caller())

    def on_setLight(self):
        super().on_setLight()
        if self.playing_on:
            self.lights[self.loaded].add(self.caller())


class Player(compare.ChapterPlayer):
    """Plays some chapters, and keeps every room as it is at the first turn."""

    def __init__(self, game, chapters):
        super().__init__(game, chapters)
        self.starts = {}            # {room: a snapshot}

    def look_around(self):
        if not self.alone and self.room() not in self.starts:
            self.starts[self.room()] = self.game.snapshot()
        super().look_around()


def add_frame(pieces, frame):
    """Add a frame to the [first, last] pieces of an animation."""
    if not pieces:
        pieces.append([frame, frame])
        return
    first, last = pieces[-1]
    if frame - last in (1, -1) and (first == last or (last > first) == (frame > last)):
        pieces[-1][1] = frame
    elif frame != last:
        pieces.append([frame, frame])


class Watcher:
    """Runs the functions that move the things of the rooms, and looks at their frames."""

    SEEDS, TURNS = 12, 1500     # how many times each state is seen, with other random numbers, and for how long
    FRAME = 0x2E                # where an animation keeps its frame
    NO_FRAME, NO_STATE = 0x7FFF, 250        # numbers that nobody uses

    def __init__(self, player, scenes):
        self.player, self.game, self.scenes, self.program = player, player.game, scenes, player.game.program
        self.start = None           # the room at rest
        self.numbers = {}           # {function: what function_numbers() has found}
        self.first, self.last = (place - self.game.BASE for place in self.game.CHANGING[-1])    # the scene variables

    # ----- small tools

    def call(self, address, *arguments):
        """Run a function of the original. Return its result, or None when it does not get to the end."""
        self.game.draws = 0
        try:
            return self.game.call(address, *arguments)
        except (Endless, MachineError, play.Finished):
            return None

    def go_back(self, seed=0):
        self.game.put_back(self.start)
        self.game.random = seed * 7919 + 1
        self.player.turns, self.player.limit = 0, self.game.frames + 50

    def names_place(self, address, place, reads=False):
        """Whether the code of a function names a place in memory, or reads what is there."""
        word = re.compile(r"\b0?%Xh" % place)
        for one in self.program.addresses_between(address, self.program.next_function(address)):
            mnemonic, operands = self.program.instructions[one]
            if reads and mnemonic == "mov":
                operands = operands.partition(",")[2]
            if word.search(operands):
                return True
        return False

    def calls(self, address, other):
        return any(self.program.instructions[one] == ("call", "%08X" % other) for one in self.program.addresses_between(
            address, self.program.next_function(address)))

    def animations(self, room, methods):
        """The animations of a room, by name: {name: address}."""
        found = {name: place for name, place in self.scenes.objects[methods[0].address].addresses.items()
                 if "." not in name and place > self.game.BASE}
        letter = "%s%02d_" % ("ABCDEF"[room // 100 - 1], room % 100)
        for address, (name, _, _, kind) in self.program.described.items():
            if kind == "Animation" and name.startswith(letter):
                found["_state." + name] = address
        return found

    def pictures(self, room, methods):
        """The animations that a room loads, from the back to the front, and the ones that nobody has seen."""
        places = {name.replace("_state.", ""): place for name, place in self.animations(room, methods).items()}
        path = os.path.join(compare.SCENES, methods[0].file)
        loads = [(chunk, name, places.get(name, 0), frames, condition)
                 for chunk, name, frames, condition in read_loads(path)]
        written = ways_in_text(methods, [(chunk, name) for chunk, name, *_ in loads],
                               self.scenes.groups[self.scenes.objects[methods[0].address].number])
        drawn, unseen = [], []
        for chunk, name, place, frames, condition in loads:
            ways = collections.defaultdict(set, written[name])
            still = True
            for (layer, erase, x, y), functions in self.game.ways[place].items():
                ways[layer, erase] |= {self.scenes.methods[one].name for one in functions if one in self.scenes.methods}
                still = still and not x and not y
            layers = sorted({layer for layer, _ in ways})
            picture = Picture(name, place, chunk, frames, condition, layers, any(erase for _, erase in ways), still,
                              sorted(set().union(*ways.values())))
            (drawn if layers else unseen).append(picture)
        return sorted(drawn, key=lambda one: (one.layers[0], one.chunk)), unseen

    def shown_frame(self, picture):
        """The frame of an animation that is on one of the layers of the room now, or None."""
        game, layers = self.game, range(self.game.get("roomLayers", 1) + 1)
        if (game.archives.get(picture.place) == picture.chunk and game.read(picture.place + 0x28)
                and game.layer_at(game.read(picture.place + 0x24)) in layers):
            return game.read(picture.place + 0x1A, 2)
        return None

    def function_numbers(self, method):
        """The numbers that a function compares each place with: {place: numbers}. The arguments are at 8, 12..."""
        if method.address not in self.numbers:
            found = {}
            try:
                for where, _, numbers in Function(self.scenes, method).compared:
                    try:
                        found.setdefault(where(0), set()).update(numbers)
                    except (NameError, MachineError, TypeError):
                        pass            # an index that only the function knows, or a pointer
            except NotUnderstood:
                pass
            self.numbers[method.address] = found
        return self.numbers[method.address]

    # ----- finding what moves

    def find_things(self, room, methods):
        animations = self.animations(room, methods)
        for method in methods:
            kinds = [kind for kind, _ in method.parameters]
            if SET_FRAME_RE.search(method.text) and "case " in method.text and kinds in (["int"], ["int", "int"]):
                for argument in range(len(kinds)):
                    thing = self.find_thing(method, argument, methods, animations)
                    if thing:
                        yield thing
                        break

    def find_thing(self, method, argument, methods, animations):
        """What a function moves, when one of its arguments is a state: it leaves the number in a variable."""
        memory, base = self.game.memory, self.game.BASE
        first, last = compare.Game.CHANGING[-1]
        places, frames, numbers = None, collections.defaultdict(set), []
        for number in sorted(self.function_numbers(method).get(8 + 4 * argument, ()), reverse=True):
            self.go_back()
            for place in animations.values():
                self.game.write(place + self.FRAME, self.NO_FRAME, 2)
            if self.call(method.address, *[number if one == argument else 0 for one in range(len(method.parameters))]
                         ) is None:
                continue
            found = {place for place in (range(first, last) if places is None else places)
                     if memory[place - base] == number}
            if places is not None and not found:
                continue            # a number of something else
            moved = [name for name, place in animations.items()
                     if self.game.read(place + self.FRAME, 2) != self.NO_FRAME]
            if not numbers and not moved:
                continue            # one more than the last state
            places = found
            numbers.append(number)
            for name in moved:
                frames[name].add(number)
        places = [place for place in sorted(places or ()) if self.names_place(method.address, place)]
        if not places or not frames or len(numbers) < 2:
            return None
        state, animation = places[0], max(frames, key=lambda name: len(frames[name]))
        thing = Thing(animation, animations, method, argument, state, None, sorted(numbers))
        # The function that moves it on looks at the state, and gives the frames or calls the first one.
        movers = [other for other in methods if other.address != method.address and len(other.parameters) < 2
                  and self.names_place(other.address, state, True) and (
                      self.calls(other.address, method.address) or SET_FRAME_RE.search(other.text))]
        best = max(((self.count_moves(thing._replace(mover=other)), -other.address, other) for other in movers),
                   default=(0, 0, None))
        return thing._replace(mover=best[2] if best[0] else None)

    def count_moves(self, thing):
        """How many frames a function goes through, in all the states. One that waits for the game is not the one."""
        seen = set()
        for number in thing.numbers:
            self.go_back()
            self.set_state(thing, number)
            frames = self.game.frames
            for _ in range(40):
                self.move_on(thing)
                if self.game.frames != frames:
                    return 0
                frame, state = self.look_at(thing)
                seen.add((number, state, frame))
        return len(seen) - len(thing.numbers)

    # ----- looking at it

    def set_state(self, thing, number):
        arguments = [number if one == thing.argument else 0 for one in range(len(thing.setter.parameters))]
        return self.call(thing.setter.address, *arguments)

    def move_on(self, thing):
        """One turn: all the timers are due."""
        for place in self.game.timers:
            self.game.memory[place] = 2
        return self.call(thing.mover.address, *[0] * len(thing.mover.parameters))

    def frame_of(self, place):
        return signed(self.game.read(place + self.FRAME, 2), 2)

    def look_at(self, thing):
        return self.frame_of(thing.others[thing.animation]), self.game.read(thing.state, 1)

    def watch(self, thing, number, seed=0, change=None, before=None):
        """See a state from its start to its end. "change" is (a place, another value for it), and "before" too, but
        when the state has not been set yet."""
        game = self.game
        self.go_back(seed)
        if before:
            game.write(*before, 1)
        self.set_state(thing, number)
        if change:
            game.write(*change, 1)
        first_random, kept = game.random, None
        pieces = [[self.look_at(thing)[0]] * 2]
        others = {name: [self.frame_of(place)] for name, place in thing.others.items() if name != thing.animation}
        sounds, after, turn = [], None, 0
        for turn in range(1, self.TURNS):
            said = len(game.diary)
            if not thing.mover or self.move_on(thing) is None:
                break
            frame, state = self.look_at(thing)
            if state != number:
                after = state
            sounds += [(frame if after is None else None, text) for kind, text in game.diary[said:] if kind == "sound"]
            if after is not None:
                break
            for name, seen in others.items():
                other = self.frame_of(thing.others[name])
                if other != seen[-1]:
                    seen.append(other)
            add_frame(pieces, frame)
            if not turn % 100:
                # When nothing at all is different it goes on like this for ever.
                now = bytes(game.memory[self.first:self.last])
                if now == kept:
                    break
                kept = now
        moved = {}
        for name, seen in others.items():
            parts = []
            for frame in seen[1:]:
                add_frame(parts, frame)
            if parts:
                moved[name] = parts
        if after is None and pieces[1:]:
            pieces.pop()            # it was cut in the middle
        return Run(pieces, sounds, after, turn, moved, game.random != first_random)

    def see_state(self, thing, number):
        """The runs of a state, grouped by the state that comes after: the most common first."""
        runs = []
        for seed in range(self.SEEDS):
            runs.append(self.watch(thing, number, seed))
            if not runs[-1].chance:
                break
        # What chance has not ended yet would end later on.
        runs = [run for run in runs if run.after is not None] or runs
        groups = collections.defaultdict(list)
        for run in runs:
            groups[run.after].append(run)
        return sorted(groups.values(), key=len, reverse=True)

    def variables_of(self, method, thing):
        """The variables that a function compares with something, but for the state, the frames and the timers."""
        known = {thing.state} | {one + self.FRAME for one in thing.others.values()} | {
            self.game.BASE + one for one in self.game.timers}
        return {place: sorted(number for number in numbers if 0 <= number < 256)
                for place, numbers in self.function_numbers(method).items()
                if place > self.game.BASE and place not in known}

    def see_choices(self, thing, number, usual):
        """The states that come after when another variable has other values: {variable: {value: state}}."""
        found = {}
        for place, numbers in self.variables_of(thing.mover, thing).items() if thing.mover else ():
            ways = {value: self.watch(thing, number, change=(place, value)).after for value in numbers}
            if any(state not in usual for state in ways.values()):
                found[place] = ways
        return found

    def see_starts(self, thing, number):
        """The frames of a state when they depend on another variable: {variable: {value: pieces}}."""
        found = {}
        for place, numbers in self.variables_of(thing.setter, thing).items():
            starts = {value: self.watch(thing, number, before=(place, value)).pieces for value in numbers
                      if self.sets_frame(thing, number, place, value)}
            if len({pieces[0][0] for pieces in starts.values()}) > 1:
                found[place] = starts
        return found

    def sets_frame(self, thing, number, place, value):
        """Whether a state has a frame of its own when a variable has a value."""
        self.go_back()
        self.game.write(place, value, 1)
        self.game.write(thing.others[thing.animation] + self.FRAME, self.NO_FRAME, 2)
        self.set_state(thing, number)
        return self.look_at(thing)[0] != self.NO_FRAME

    def see_loops(self, animations):
        """What moves in the room without a state, while nobody does anything: {name: (pieces, milliseconds)}."""
        turns = max([200] + [self.game.read(place + 0x18, 2) for place in animations.values()]) * 3
        found = {name: pieces for name, pieces in self.see_frames(animations, self.game.timers, turns).items()
                 if len(pieces) > 1 or pieces[0][0] != pieces[0][1]}
        for pieces in found.values():
            if len(pieces) > 3:
                del pieces[0], pieces[-1]       # these are cut in the middle
        times = {}
        for timer in self.game.timers if found else ():
            for name, pieces in self.see_frames({name: animations[name] for name in found}, [timer], 12).items():
                if len(pieces) > 1 or pieces[0][0] != pieces[0][1]:
                    times[name] = self.time_of(timer)
        return {name: (pieces, times.get(name, 80)) for name, pieces in found.items()}

    def see_frames(self, animations, timers, turns):
        """The frames of some animations while nobody does anything, when only some timers go on: {name: pieces}."""
        self.go_back()
        for place in self.game.timers:
            self.game.memory[place] = 1
        found = {name: [[self.frame_of(place)] * 2] for name, place in animations.items()}
        for _ in range(turns):
            for place in timers:
                self.game.memory[place] = 2
            if self.call(self.game.read(self.game.names["sceneAnimate"])) is None:
                break
            for name, place in animations.items():
                add_frame(found[name], self.frame_of(place))
        return found

    def time_of(self, timer):
        """How many milliseconds a timer lasts."""
        name = next((name for name in self.game.TIMERS if self.game.names[name] - self.game.BASE == timer), "")
        match = re.search(r"(\d+)ms", name)
        return int(match.group(1)) if match else 1000 if name.endswith("1s") else 80

    def see_mouths(self, thing, methods):
        """The first frame where somebody talks in each state: {state: frame}."""
        for method in methods:
            if "outhFrame" in method.name and [kind for kind, _ in method.parameters] == ["int"]:
                frames = {}
                for number in thing.numbers + [self.NO_STATE]:
                    self.go_back()
                    self.game.write(thing.state, number, 1)
                    # When a state has no frame the function gives what it finds on the stack.
                    top = self.game.registers[4] - self.game.BASE
                    self.game.memory[top - 0x100:top] = b"\x55" * 0x100
                    frames[number] = self.call(method.address, 1)
                other = frames.pop(self.NO_STATE)
                found = {number: frame & 0xFFFF for number, frame in frames.items() if frame not in (None, other)}
                if found:
                    return found
        return {}


# ----- the layers


# An animation in the scene files: "_state.A01_DanAnim", "animation[13 + a1]", or a pointer to one.
NAME = r"(?:_state\.)?(\w+)(?:\[((?:[^\[\]]|\[\w*\])*)\])?"
DRAW_RE = re.compile(NAME + r"(?:\.|->)DrawFrame\(&roomLayer\[(\d+)\], (\d), ")
REPLACE_RE = re.compile(r"drawPlayerAnimation\(&?" + NAME + r"\);|animate\((\d+), ")
POINTER_RE = re.compile(r"\b(\w+) = &" + NAME + ";")
# A condition on the place of the player: "y < 850".
LIMIT_RE = re.compile(r"(\w+) ([<>])=? (\d+)")


def split(condition):
    """The conditions that must all be true for one to be true: "!(a || b)" is "!a" and "!b"."""
    either = condition.startswith("!(") and tables.split_outside(condition[2:-1], "||")
    if either and len(either) > 1:
        return [part for one in either for part in split(tables.negate(one))]
    both = tables.split_outside(condition, "&&")
    if len(both) == 1 or len(tables.split_outside(condition, "||")) > 1:
        return [condition]
    return [part for one in both for part in split(one)]


def statements(method):
    """The statements of a function of the scene files, each one with the conditions that lead to it."""
    text = re.sub(r"\(u?int16\)|\b(step|gameEngine\.Sprite\.camAct)\.", "", method.text)
    body = [(len(line) - len(line.lstrip("\t")), line.strip()) for line in text.split("\n") if line.strip()]
    for conditions, text in tables.Function(None, "", [], body).statements():
        yield list(dict.fromkeys(part for one in conditions for part in split(one))), text


def simplify(conditions):
    """Some conditions without what goes without saying, or None when they cannot be true together."""
    conditions = list(dict.fromkeys(conditions))
    for known in conditions:
        match = re.fullmatch(r"(!?)([\w.\[\]]+)(?: == (\d+))?", known)
        if match and (match.group(1) or match.group(3)):
            found = {one: tables.truth(one, match.group(2), int(match.group(3) or 0)) for one in conditions}
            if not all(true for true, _ in found.values()):
                return None
            conditions = [one for one in conditions if one == known or found[one][1]]
    return keep_one(conditions, strict=True)


def keep_one(conditions, strict):
    """Of "y < 850" and "y < 760" keep only the one that counts: the second when both must be true, else the first."""
    limits = {}
    for one in conditions:
        match = LIMIT_RE.fullmatch(one)
        if match:
            name, sign, number = match.group(1), match.group(2), int(match.group(3))
            best = limits.get((name, sign))
            if best is None or (number < best[0]) == ((sign == "<") == strict):
                limits[name, sign] = number, one
    kept = {one for _, one in limits.values()}
    return [one for one in conditions if one in kept or not LIMIT_RE.fullmatch(one)]


def join_ways(ways):
    """Two ways that differ only in a condition, true in one and false in the other, are one without it."""
    for way in ways:
        for condition in way:
            rest = [one for one in way if one != condition]
            other = next((one for one in ways if set(one) == {*rest, tables.negate(condition)}), None)
            if other:
                return join_ways([one for one in ways if one is not way and one is not other] + [rest])
    return ways


def tell_any(ways):
    """Some ways to get to the same place in a few words: "(y < 850 and zone == 3) or zone == 5", or "" for always."""
    ways = join_ways([way for way in map(simplify, ways) if way is not None])
    for alone in [way[0] for way in ways if len(way) == 1]:
        # "a, or else b" is "a or b"
        ways = [[one for one in way if one != tables.negate(alone)] for way in ways]
    if not ways or not all(ways):
        return "" if ways else "never"
    single = keep_one([way[0] for way in ways if len(way) == 1], strict=False)
    ways = [way for way in ways if len(way) > 1 or way[0] in single]
    told = [" and ".join("(%s)" % one if " or " in one and len(way) > 1 else one for one in map(tell_one, way))
            for way in ways]
    return " or ".join("(%s)" % one if len(told) > 1 and " and " in one else one for one in dict.fromkeys(told))


def tell_one(condition):
    """A condition in words: "!(a && b)" is "!a or !b"."""
    both = condition.startswith("!(") and tables.split_outside(condition[2:-1], "&&")
    if both and len(both) > 1:
        condition = " || ".join(map(tables.negate, both))
    text = re.sub(r"_state\.(?:flags\[(\w+)\])?", lambda found: found.group(1) or "", condition)
    text = re.sub(r"gameEngine\.usCodigoPantalla == \d+(\d)", r"the way in is \1", text)
    text = re.sub(r"(\S+) == (\w+(?: or \w+)+)", r"\1 is \2", text)
    return " or ".join("(%s)" % one.replace("&&", "and") if "||" in text and "&&" in one else one.replace("&&", "and")
                       for one in tables.split_outside(text, "||"))


def tell_choice(ways, all_cases=False):
    """What there is in each case: "layer 2 when y < 850, layer 3 when y >= 850", or "else layer 3" at the end."""
    parts = []
    for what, conditions in ways.items():
        when = tell_any(conditions)
        parts.append("%s when %s" % (what, when) if when else str(what))
    if all_cases and len(ways) > 1:
        parts[-1] = "else %s" % list(ways)[-1]
    return ", ".join(parts)


def player_layers(methods):
    """The layers that the player is drawn over, each one with when: {layer: [conditions]}."""
    found = {}
    for method in methods:
        for conditions, text in statements(method) if method.name.startswith("playerLayerOfRoom") else ():
            match = re.fullmatch(r"layer->order = (\d+);", text)
            if match:
                found.setdefault(int(match.group(1)), []).append(conditions)
    return found


def player_masks(methods):
    """The chunks that hide a part of the player, each one with when: [(chunk, words)]."""
    chunks, shown, unclear = [], collections.defaultdict(list), ""
    for method in methods:
        for conditions, text in statements(method):
            match = re.fullmatch(r"loadAlphaLayer\(\w+, (\d+), (\d+), \w+\);", text)
            if match:
                conditions = [one for one in conditions if not re.fullmatch(r"\*local_\w+", one)]
                chunks.append((int(match.group(1)), int(match.group(2)), conditions))
            match = re.fullmatch(r"playerMask\[(\d)\]\.visible = (\d);", text)
            if match and method.name.startswith("setMasksOfRoom"):
                unclear = method.name if "goto " in method.text else ""
                shown[int(match.group(1))] += [conditions] * int(match.group(2))
    found = []
    for chunk, mask, loaded in chunks:
        when = tell_any([loaded + conditions for conditions in shown.get(mask, [[]])])
        found.append((chunk, "as %s says" % unclear if unclear and mask in shown else
                      "when " + when if when else "always"))
    return found


def frames_by_story(methods):
    """The frames that the things of a room show at each point of the story: {animation: {frame: [conditions]}}."""
    found = collections.defaultdict(dict)
    for method in methods:
        for conditions, text in statements(method) if method.name.startswith("showObjectsOfRoom") else ():
            match = re.fullmatch(r"(?:_state\.)?(\w+)\.SetFrame\((\d+)\);", text)
            if match:
                conditions = [one for one in conditions if not re.search(r"\bobject\b|loadingGame", one)]
                found[match.group(1)].setdefault(match.group(2), []).append(conditions)
    return found


def ways_in_text(methods, loads, groups):
    """How the code draws the animations of a room: {animation: {(layer, whether the frame before goes): names}}."""
    names, pointers = {name for _, name in loads}, collections.defaultdict(set)

    def named(name, index):
        """The animations that something can be. A group is (address, chunk of number 0, first and last number)."""
        if name != "animation":
            alike = {one for one in names if index and re.sub(r"_\d+$", "", one) == re.sub(r"_\d+$", "", name)}
            return alike or pointers[name] or {name} & names
        place = tables.linear(index) or {}
        first, step = place.pop("", 0), min(place.values(), default=1)
        return {"animation%d" % chunk for _, start, low, high in groups if start + low <= first <= start + high
                for chunk in range(first, start + high + 1, step)}

    for method in methods:
        for pointer, name, index in POINTER_RE.findall(method.text):
            pointers[pointer] |= named(name, index)
    found = collections.defaultdict(lambda: collections.defaultdict(set))
    for method in methods:
        for name, index, layer, erase in DRAW_RE.findall(method.text):
            for one in named(name, index):
                found[one][int(layer), int(erase)].add(method.name)
        for name, index, chunk in REPLACE_RE.findall(method.text):
            for one in named(name, index) if name else {name for number, name in loads if number == int(chunk)}:
                found[one][PLAYER, 1].add(method.name)
    return found


# ----- writing what has been seen


TIMERS = (("sceneTimer40ms", 40), ("timer40ms", 40), ("timer20ms", 20), ("timer30ms", 30), ("timer70ms", 70))
STRATA = "kSceneAnimationBehindActors", "kSceneAnimationInFrontOfActors", "kSceneAnimationScenePlaced"


def words(parts, last="and"):
    """1, 2 and 3."""
    parts = [str(part) for part in parts]
    return parts[0] if len(parts) == 1 else "%s %s %s" % (", ".join(parts[:-1]), last, parts[-1])


def span(first, last):
    return "%d" % first if first == last else "%d to %d" % (first, last)


def name_sound(text):
    """What a line of the diary plays: "sound 50 (D04_Door.wav)"."""
    if text.startswith("playStep"):
        return "step"
    match = re.match(r"(?:SND_Reproducir\((\d+), -?\d+|playSound\(?), *(\d+), .*?\);(?: // (.*))?$",
                     text.replace("playSound(", "playSound(, "))
    if not match:
        return text
    kind, number, name = match.groups()
    kind = kind or "2"
    return "%s %s%s" % ({"1": "music", "2": "sound"}.get(kind, "background"), number, " (%s)" % name if name else "")


def tell_pieces(pieces):
    """The frames of an animation: "1 to 8, then 20 to 24"."""
    different = [span(*piece) for piece in dict.fromkeys(map(tuple, pieces))]
    text = ", then ".join(different[:6] + ["others"] * (len(different) > 6))
    return text + (", again and again" if len(pieces) > 2 * len(different) else "")


def tell_choices(name, ways, usual):
    """The states that come after for the values of a variable."""
    talks = {play.TALKING[0]: "while the player talks", play.TALKING[1]: "while another one talks"}
    changes = {value: state for value, state in ways.items() if state not in usual}
    if name in talks and list(changes) == [1]:
        return "%s %s" % ("stays" if changes[1] is None else changes[1], talks[name])
    if len(changes) == 1:
        (value, state), = changes.items()
        return "%s when %s is %d" % ("stays" if state is None else state, name, value)
    text = ", ".join("%d -> %d" % (value, state) for value, state in ways.items() if state is not None)
    return "by %s: %s%s" % (name, text, ", or it stays" if None in ways.values() else "")


def describe(watcher, thing, number, groups, mouths):
    """The line of the table for a state: the first frame, the last one, the state after it, the rest in words."""
    runs = [run for group in groups for run in group]
    run, usual = groups[0][0], [group[0].after for group in groups]
    notes = []
    if len(run.pieces) > 1 or run.after is None and run.pieces[0][0] != run.pieces[0][1]:
        text = tell_pieces(run.pieces)
        same = len({tuple(piece) for piece in run.pieces}) == 1
        notes.append(("again and again" if run.after is None else "more than once") if same else "frames " + text)
    elif run.pieces[0][0] == run.pieces[0][1] and run.after is not None and max(one.turns for one in runs) > 1:
        notes.append("waits %s turns" % span(min(one.turns for one in runs), max(one.turns for one in runs)))
    if number in mouths:
        notes.append("talks from %d" % mouths[number])
    sounds = collections.defaultdict(list)
    for sound, frame in dict.fromkeys((name_sound(text), frame) for one in runs for frame, text in one.sounds):
        sounds[sound].append("the end" if frame is None else frame)
    for sound, places in sounds.items():
        always = all(any(name_sound(text) == sound for _, text in one.sounds) for one in runs)
        notes.append("%s%s at %s" % ("" if always else "sometimes ", sound, words(places)))
    for name, pieces in run.others.items():
        notes.append("with %s %s" % (name, tell_pieces(pieces)))
    if len(usual) > 1:
        notes.append("by chance also " + words(["to stay" if state is None else state for state in usual[1:]], "or"))
    for place, ways in watcher.see_choices(thing, number, usual).items():
        notes.append(tell_choices(watcher.scenes.name_of(place, thing.setter.address), ways, usual))
    for place, starts in watcher.see_starts(thing, number).items():
        notes.append("frames by %s: %s" % (watcher.scenes.name_of(place, thing.setter.address), ", ".join(
            "%d -> %s" % (value, tell_pieces(pieces)) for value, pieces in starts.items())))
    return run.pieces[0][0], run.pieces[-1][1], number if run.after is None else run.after, "; ".join(notes)


def read_loads(path):
    """The animations that a scene file says that the scene loads: [(chunk, name, how many frames, condition)]."""
    loads = []
    for line in open(path, encoding="utf-8"):
        match = re.match(r"//   chunk (\d+) +(\S+) +(\d+) frames at \S+ - \S+(?:  if (.*))?", line)
        if match:
            chunk, name, frames, condition = match.groups()
            loads.append((int(chunk), name, int(frames), condition or ""))
    return loads


def write_thing(out, watcher, thing, methods):
    """Write the table of something that moves. Return what to say of the animations in it, and the frame of now."""
    scenes, address = watcher.scenes, thing.setter.address
    # "_state.A04_RobotAnim_0" is the first of some robots.
    short = re.sub(r"^_state\.[A-F]\d\d_|Anim(_\d+)?$|_\d+$", "", thing.animation).replace("_", "")
    table = "k%sStates%d" % (short[0].upper() + short[1:], scenes.rooms[address])
    every = next((time for timer, time in TIMERS if thing.mover and timer in thing.mover.text), 80)
    out.write("\n// %s. The state is in %s:\n" % (thing.animation, scenes.name_of(thing.state, address)))
    out.write("// %s sets it%s.\n" % (thing.setter.name, ", %s moves it on every %d ms" % (
        thing.mover.name, every) if thing.mover else ""))
    out.write("static const AnimationState %s[] = {\n" % table)
    mouths = watcher.see_mouths(thing, methods)
    lines, numbers, others = {}, list(thing.numbers), set()
    for number in numbers:
        groups = watcher.see_state(thing, number)
        lines[number] = describe(watcher, thing, number, groups, mouths)
        others.update(name for group in groups for name in group[0].others)
        # A state that only the other function knows.
        numbers += [group[0].after for group in groups if group[0].after not in numbers + [None]]
    for number in range(max(lines) + 1):
        first, last, following, note = lines.get(number, (-1, -1, number, "not used"))
        if number in lines and number not in thing.numbers:
            first, last, note = -1, -1, "; ".join(["keeps the frame"] + [note] * bool(note))
        out.write("\t{%3d, %3d, %2d}%s // %d%s\n" % (
            first, last, following, "," if number < max(lines) else " ", number, ": " + note if note else ""))
    out.write("};\n")
    watcher.go_back()
    now = watcher.game.read(thing.state, 1)
    found = {name: ("with " + table, None) for name in others}
    found[thing.animation] = table, lines[now][0] if now in thing.numbers else None
    return found


def tell_loop(number, pieces, every):
    """How an animation without a state goes on, as the call of the engine that does it: "addLoop(2, 80, 37)"."""
    ways = sorted({tuple(piece) for piece in pieces})
    first, last = min(map(min, ways)), max(map(max, ways))
    if last < 256 and len(ways) == 1 and first < last:
        return "addLoop(%d, %d, %d)" % (number, every, last + 1) if first == 0 else "addRange(%d, %d, %d, %d)" % (
            number, every, first, last)
    if last < 256 and len(ways) == 2 and ways[0][0] < ways[0][1] and ways[1][0] > ways[1][1]:
        return "addPingPong(%d, %d, %d, %d)" % (number, every, first, last)
    if last < 256 and sum(abs(one - other) < 2 for one, other in pieces) * 2 > len(pieces) > 8:
        return "addRandom(%d, %d, %d, %d, true)" % (number, every, first, last)
    return "%s%s, every %d ms" % (tell_pieces(pieces), " again and again" * (len(ways) == 1), every)


def side_of(layers, orders):
    """Where some layers are for the player: the word of the engine for it, and when they are in front."""
    behind = {layer: [layer <= order for order in orders] for layer in layers}
    if not layers:
        return "ActorReplacement", ""
    if all(map(all, behind.values())):
        return "BehindActors", ""
    if not any(map(any, behind.values())):
        return "InFrontOfActors", ""
    changing = [layer for layer in layers if any(behind[layer]) and not all(behind[layer])]
    return "ScenePlaced", "in front of the player " + (
        "when " + tell_any([one for order, when in orders.items() if order < changing[0] for one in when]) if changing
        else "on layer " + words([layer for layer in layers if not any(behind[layer])]))


def tell_move(picture, number, move, story):
    """How an animation moves: the table of its states, a loop, the frames that depend on the story, or who draws it."""
    if move:
        return move(number) if callable(move) else move
    told, functions = tell_choice(story.get(picture.name, {})), picture.functions
    if not told:
        return tell_functions(functions)
    others = [one for one in functions if not one.startswith("showObjectsOfRoom")]
    told = "frame " + told if len(told) < 90 else "frames in " + next(one for one in functions if one not in others)
    return told + "; " + tell_functions(others) if others else told


def write_layers(out, watcher, room, methods, moves):
    """Write the animations of a room, from the back to the front. "moves" tells how some of them move."""
    orders, story = player_layers(methods), frames_by_story(methods)
    drawn, unseen = watcher.pictures(room, methods)
    names = [picture.name for picture in drawn]
    watcher.go_back()
    out.write("static const SceneLayerSpec kLayers%d[] = {\n" % room)
    for number, picture in enumerate(drawn):
        layers = [layer for layer in picture.layers if layer != PLAYER]
        stratum, side = side_of(layers, orders)
        notes = [picture.name, "layer%s %s" % ("s" * (len(layers) > 1), words(layers)) if layers else "",
                 "also in the place of the player" if layers and PLAYER in picture.layers else "", side,
                 "painted" if layers and not picture.erases else "",
                 "not always at the same place" if not picture.still else "",
                 "this chunk when " + tell_any([split(picture.condition)]) if names.count(picture.name) > 1 else ""]
        move, first = moves.get(picture.name, ("", None))
        frame = watcher.shown_frame(picture)
        shown = "true," if frame is not None else "false,"
        frame = 0 if frame is None else frame if first is None else first
        out.write("\t{%-32s %2d, %3d, nullptr, 0, %-6s %2d}%s // %d: %s; %s\n" % (
            "kSceneAnimation%s," % stratum, picture.chunk, picture.frames, shown, frame,
            "," if number < len(drawn) - 1 else " ", number, ", ".join(filter(None, notes)),
            tell_move(picture, number, move, story)))
    out.write("};\n")
    if unseen:
        out.write("// Not seen: %s.\n" % ", ".join("%s (chunk %d)" % (one.name, one.chunk) for one in unseen))


def tell_functions(functions):
    return words(list(functions[:3]) + ["%d more" % (len(functions) - 3)] if len(functions) > 4 else functions)


def write_player(out, watcher, room, methods):
    """Write, as comments, when the player is in front of the layers of a room, what hides it, and the effects."""
    game, names = watcher.game, watcher.scenes.methods
    out.write("// The player is over %s.\n" % tell_choice(
        {"layer %d" % layer: conditions for layer, conditions in player_layers(methods).items()}, True))
    masks = ["chunk %d %s" % one for one in player_masks(methods)]
    if masks:
        out.write("// The masks that hide a part of the player: %s.\n" % ", ".join(masks))
    effects = collections.defaultdict(list)         # {(functions, which layers they change): the layers}
    for (one, layer), values in sorted(game.alphas.items()):
        found = sorted(set(values) - {255})
        if one == room and found:
            which = "that go away" if found == [0] else "with alpha %d" % found[0] if len(found) == 1 else "that fade"
            effects[frozenset(place for value in found for place in values[value]), which].append(layer)
    for method in methods:
        for layer in sorted(set(re.findall(r"roomLayer\[(\d+)\]\.Move\(", method.text))):
            effects[frozenset([method.address]), "that move"].append(int(layer))
    if game.lights[room]:
        effects[frozenset(game.lights[room]), "The light changes"] = []
    for (functions, which), layers in effects.items():
        functions = sorted(names[place].name for place in functions if place in names)
        what = "The player cannot be seen" if PLAYER in layers else (
            "Layers %s: %s," % (which, words(layers)) if layers else which)
        if functions:
            out.write("// %s in %s.\n" % (what, tell_functions(functions)))


def write_room(out, watcher, room):
    """Write the animations of a room: where each one is drawn, and the tables of the ones that have a state."""
    methods = [method for method in watcher.scenes.methods.values() if watcher.scenes.rooms[method.address] == room]
    text, moves = io.StringIO(), {}
    for thing in watcher.find_things(room, methods):
        moves.update(write_thing(text, watcher, thing, methods))
    # "_state.A04_RobotAnim_1" moves like "_state.A04_RobotAnim_0".
    alike = {re.sub(r"_\d+$", "", name): what for name, (what, _) in moves.items() if not what.startswith("with ")}
    for name in watcher.animations(room, methods):
        if re.sub(r"_\d+$", "", name) in alike:
            moves.setdefault(name, (alike[re.sub(r"_\d+$", "", name)], None))
    loops = watcher.see_loops({name: place for name, place in watcher.animations(room, methods).items()
                               if name not in moves})
    for name, (pieces, every) in loops.items():
        moves[name] = (lambda number, pieces=pieces, every=every: tell_loop(number, pieces, every)), pieces[0][0]
    out.write("// The animations of room %d, seen by animations.py in the original: see the README.\n//\n" % room)
    write_player(out, watcher, room, methods)
    out.write("\n")
    write_layers(out, watcher, room, methods, {name.replace("_state.", ""): move for name, move in moves.items()})
    out.write(text.getvalue())


# ----- the work, shared among the processes


def watch_chapters(task):
    """Play some chapters until all the rooms have been seen, then watch what moves there: {file: text}."""
    folder, chapters, rooms = task
    game = Game(lift.load_program(folder), folder)
    player = Player(game, chapters)
    scenes = Scenes(game, compare.SCENES, compare.DRAFTS)
    player.play(chapters[0] * 1000)
    player.alone, game.playing_on = True, False
    watcher, found = Watcher(player, scenes), {}
    for room, start in sorted(player.starts.items()):
        if "drawRoom%d" % room in scenes.named and (not rooms or room in rooms):
            # Where nobody can act there is only the first turn.
            game.restore(player.rests.get(room, start))
            watcher.start = game.keep()
            out = io.StringIO()
            write_room(out, watcher, room)
            found[room] = out.getvalue()
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("rooms", nargs="*", type=int, help="numbers of rooms (all of them when nothing is said)")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", default=os.path.join(play.PLAYED, "animations"),
                        help="folder for the files, when no room is named (played/animations)")
    args = parser.parse_args()
    files.check_game(args.game)
    compare.check_folders()
    parts = [chapters for chapters in compare.PARTS
             if not args.rooms or any(room // 100 in chapters for room in args.rooms)]
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        found = {}
        for part in pool.map(watch_chapters, [(args.game, chapters, args.rooms) for chapters in parts]):
            found.update(part)
    if args.rooms:
        unknown = [str(room) for room in args.rooms if room not in found]
        if unknown:
            print("room %s: there is no such room" % ", ".join(unknown), file=sys.stderr)
        print("\n".join(text for _, text in sorted(found.items())), end="")
        return
    os.makedirs(args.output, exist_ok=True)
    for room, text in found.items():
        path = os.path.join(args.output, "scene_%s.cpp" % tables.scene_name(room))
        with open(path, "w", encoding="utf-8", newline="\n") as out:
            out.write(text)
    print("%s: %d rooms" % (args.output, len(found)), file=sys.stderr)


if __name__ == "__main__":
    main()
