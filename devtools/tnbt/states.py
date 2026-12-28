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

"""See how the characters and the things of the rooms move, by running the original.

states.py                 all the rooms, in played/states.cpp
states.py 101 104 ...     some rooms, on the screen

Nearly everything that moves in a room has a state, a number. In each state its animation goes from a frame to another
one, sometimes with a sound, and then another state comes. In the scene files this takes two long functions: one gives
the first frame of each state, the other moves the frames on. Here it is a table, with a line for each state.
"""

import argparse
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


class Game(compare.Game):
    """The game of compare.py, where nobody opens the mouth."""

    # The mouth stays shut: what is left is the first of the frames where somebody talks.
    def on_mouthFrame(self):
        return 0

    def on_playerMouthFrame(self):
        return 0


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

    def see_others(self, animations):
        """What moves in the room without a state, while nobody does anything: {name: pieces}."""
        self.go_back()
        found = {name: [] for name in animations}
        for _ in range(400):
            for place in self.game.timers:
                self.game.memory[place] = 2
            if self.call(self.game.read(self.game.names["sceneAnimate"])) is None:
                break
            for name, place in animations.items():
                add_frame(found[name], self.frame_of(place))
        found = {name: pieces for name, pieces in found.items() if len(pieces) > 1 or pieces and
                 pieces[0][0] != pieces[0][1]}
        for pieces in found.values():
            if len(pieces) > 3:
                del pieces[0], pieces[-1]       # these are cut in the middle
        return found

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


# ----- writing what has been seen


HEAD = """// How the characters and the things of the rooms move, seen by states.py in the original.
//
// For each state: the first frame, the last one, and the state that comes after. A state that has itself after it
// goes on until the scene changes it. The comments tell the rest: the sounds, with the frame where they start, the
// other animations that go along, and the other states that can come, by chance or when a variable has another value.
// How many turns a state waits is what has been seen in %d tries.
struct AnimationState {
	int16 first, last;
	byte next;
};
"""
TIMERS = (("sceneTimer40ms", 40), ("timer40ms", 40), ("timer20ms", 20), ("timer30ms", 30), ("timer70ms", 70))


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


def read_chunks(path):
    """The animations that a scene file says that the scene loads: {name: (chunk, archive, how many frames)}."""
    chunks, archive = {}, ""
    for line in open(path, encoding="utf-8"):
        match = re.match(r"// \w+ loads these animations from (\S+):", line)
        archive = match.group(1) if match else archive
        match = re.match(r"//   chunk (\d+) +(\S+) +(\d+) frames", line)
        if match:
            chunks[match.group(2)] = match.group(1), archive, match.group(3)
    return chunks


def write_thing(out, watcher, thing, methods, chunks):
    """Write the table of something that moves. Return the names of the animations that are in it."""
    scenes, address = watcher.scenes, thing.setter.address
    # "_state.A04_RobotAnim_0" is the first of some robots.
    short = re.sub(r"^_state\.[A-F]\d\d_|Anim(_\d+)?$|_\d+$", "", thing.animation).replace("_", "")
    chunk = chunks.get(thing.animation.replace("_state.", ""))
    every = next((time for timer, time in TIMERS if thing.mover and timer in thing.mover.text), 80)
    out.write("\n// %s%s. The state is in %s:\n" % (
        thing.animation, ": chunk %s of %s, %s frames" % chunk if chunk else "", scenes.name_of(thing.state, address)))
    out.write("// %s sets it%s.\n" % (thing.setter.name, ", %s moves it on every %d ms" % (
        thing.mover.name, every) if thing.mover else ""))
    out.write("static const AnimationState k%sStates%d[] = {\n" % (short[0].upper() + short[1:], scenes.rooms[address]))
    mouths = watcher.see_mouths(thing, methods)
    lines, numbers, names = {}, list(thing.numbers), {thing.animation}
    for number in numbers:
        groups = watcher.see_state(thing, number)
        lines[number] = describe(watcher, thing, number, groups, mouths)
        names.update(name for group in groups for name in group[0].others)
        # A state that only the other function knows.
        numbers += [group[0].after for group in groups if group[0].after not in numbers + [None]]
    for number in range(max(lines) + 1):
        first, last, following, note = lines.get(number, (-1, -1, number, "not used"))
        if number in lines and number not in thing.numbers:
            first, last, note = -1, -1, "; ".join(["keeps the frame"] + [note] * bool(note))
        out.write("\t{%3d, %3d, %2d}%s // %d%s\n" % (
            first, last, following, "," if number < max(lines) else " ", number, ": " + note if note else ""))
    out.write("};\n")
    return names


def write_room(out, watcher, room, at_rest):
    """Write the tables of a room, and what moves there without a state."""
    methods = [method for method in watcher.scenes.methods.values() if watcher.scenes.rooms[method.address] == room]
    if not methods:
        return
    chunks = read_chunks(os.path.join(compare.SCENES, methods[0].file))
    text, names = io.StringIO(), set()
    for thing in watcher.find_things(room, methods):
        names |= write_thing(text, watcher, thing, methods, chunks)
    # "_state.A04_RobotAnim_1" moves like "_state.A04_RobotAnim_0".
    alike = {re.sub(r"_\d+$", "", name) for name in names}
    others = watcher.see_others({name: place for name, place in watcher.animations(room, methods).items()
                                 if re.sub(r"_\d+$", "", name) not in alike}) if at_rest else {}
    if not text.getvalue() and not others:
        return
    out.write("\n// ----- room %d\n" % room)
    if others:
        out.write("//\n// These have no state, and move when nobody does anything:\n")
        for name, pieces in others.items():
            chunk = chunks.get(name.replace("_state.", ""))
            out.write("//   %-32s %s%s\n" % (name, "chunk %s: " % chunk[0] if chunk else "", tell_pieces(pieces)))
    out.write(text.getvalue())


# ----- the work, shared among the processes


def watch_chapters(task):
    """Play some chapters until all the rooms have been seen, then watch what moves there: {room: text}."""
    folder, chapters, rooms = task
    game = Game(lift.load_program(folder), folder)
    player = compare.ChapterPlayer(game, chapters)
    scenes = Scenes(game, compare.SCENES, compare.DRAFTS)
    player.play(chapters[0] * 1000)
    player.alone = True
    watcher, found = Watcher(player, scenes), {}
    for room in sorted(set(scenes.rooms.values())):
        if room // 100 not in chapters or rooms and room not in rooms:
            continue
        # Nobody can act in some rooms: another one of the chapter does as well.
        near = [room] * (room in player.rests) + [one for one in player.rests if one // 100 == room // 100]
        if near:
            game.restore(player.rests[near[0]])
            watcher.start = game.keep()
            out = io.StringIO()
            write_room(out, watcher, room, room in player.rests)
            found[room] = out.getvalue()
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("rooms", nargs="*", type=int, help="numbers of rooms (all of them when nothing is said)")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", help="the file to write (played/states.cpp when no room is named)")
    args = parser.parse_args()
    files.check_game(args.game)
    compare.check_folders()
    parts = [chapters for chapters in compare.PARTS
             if not args.rooms or any(room // 100 in chapters for room in args.rooms)]
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        found = {}
        for part in pool.map(watch_chapters, [(args.game, chapters, args.rooms) for chapters in parts]):
            found.update(part)
    unknown = [str(room) for room in args.rooms if not found.get(room)]
    if unknown:
        print("room %s: nothing moves there" % ", ".join(unknown), file=sys.stderr)
    output = args.output or None if args.rooms else args.output or os.path.join(play.PLAYED, "states.cpp")
    if output:
        os.makedirs(os.path.dirname(os.path.abspath(output)), exist_ok=True)
    out = open(output, "w", encoding="utf-8", newline="\n") if output else sys.stdout
    out.write(HEAD % Watcher.SEEDS)
    for _, text in sorted(found.items()):
        out.write(text)


if __name__ == "__main__":
    main()
