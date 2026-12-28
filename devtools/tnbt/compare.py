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

"""Compare the functions of the scene files with the ones of the original, by running both.

compare.py                      all the functions
compare.py scene_B04 ...        the functions of some files
compare.py lookSword203 ...     some functions, by name or by address

First the chapters are played, as play.py does. When the game calls a function it runs twice from the same point,
first the original and then the one of the scene file: they must say and do the same things, leave the same memory and
take as long. Then every function runs also by itself, in a room of its chapter, with other values in the variables
that it looks at. In the end the chapters are played again with the functions of the scene files in the place of the
original ones, and every action must give the same result.
"""

import argparse
import bisect
import collections
import concurrent.futures
import glob
import os
import random
import re
import struct
import sys

import files
import lift
import play
import tables
from machine import Endless, MachineError
from scenes import Function, NoAnimation, NotUnderstood, Scenes, read_scene


# The chapters that are played together: the last two take turns.
PARTS = ((1,), (2,), (3,), (4,), (6, 5))
SHARE = 450         # how many functions a process takes
SCENES = tables.SCENES
DRAFTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")

# Where a game is: see Game.keep().
State = collections.namedtuple("State", "memory registers floats playing archives seen said heap frames ticks random "
                                        "loaded areas video")


class Event(tuple):
    """Something that the game has done, (kind, text), and the turn when it did it."""

    turn = 0


def by_turn(events):
    """The order in which some events are compared: the sounds that start with a frame of an animation come after it in
    the original, and before it in the scene files, but in the same turn."""
    return sorted(range(len(events)), key=lambda number: (events[number].turn, events[number][0] != "animation"))


class Game(play.Game):
    """The game of play.py, that can quickly go back to where it was a moment ago."""

    # The memory that changes while one plays: the engine, the maps, the videos, the lines on the screen, the chapter,
    # the room, the player and the variables of the scenes. The texts are loaded once for each chapter.
    CHANGING = [(0x52B000, 0x52E000)] + [(start, start + 0x2000) for start in range(0x92D000, 0x9ED000, 0x10000)] + [
        (0xA1C000, 0xA1E000), (0x165F000, 0x1662000), (0x185B000, 0x185C000), (0x1AF4000, 0x1AF7000),
        (0x1F07000, 0x1F0B000)] + [(start, start + 0x2000) for start in range(0x1F1A000, 0x1FAA000, 0x10000)] + [
        (0x1FAA000, 0x1FB0000), (0x1FDD000, 0x1FDE000), (0x1FE7000, 0x1FF3000)]
    BELOW = 0x3000          # how much of the stack below the top one a function can use

    def __init__(self, program, folder):
        super().__init__(program, folder)
        self.spare = self.heap          # some memory for what the pointers passed to a function lead to
        self.heap += 0x2000
        self.first_free = self.heap     # before this there are the variables of the libraries
        self.changing = self.CHANGING + [(self.HEAP, self.first_free)]

    # What the two runs have done is compared one thing after the other: here every frame is on its own.
    def note(self, kind, text):
        event = Event((kind, text))
        event.turn = self.frames
        self.diary.append(event)

    def show_frame(self, chunk, frame):
        self.note("animation", "animate(%d, %d, %d);" % (chunk, frame, frame))

    def note_line(self, call, room, group, index):
        words = super().note_line(call, room, group, index)
        if words is None:
            place = "" if room == self.room() else "%d, " % room
            self.note("say", "%s%s%d, %d); // there is no such text" % (call, place, group, index))
        return words

    def on_beginBlock(self):
        self.note("save", "beginBlock(%d);" % self.argument(1))

    def on_endBlock(self):
        self.note("save", "endBlock();")

    def on_saveVariable(self):
        self.note("save", "saveVariable(%X, %d);" % (self.argument(0), self.argument(1)))

    def keep(self):
        """Where the game is now, for put_back()."""
        top = self.registers[4]
        areas = self.changing + [(top - self.BELOW, min(top + 0x800, self.STACK)), (self.first_free, self.heap)]
        return State([(start, bytes(self.memory[start - self.BASE:stop - self.BASE])) for start, stop in areas],
                     self.registers[:], self.floats[:], dict(self.playing), dict(self.archives), set(self.seen),
                     len(self.diary), self.heap, self.frames, self.ticks, self.random, self.loaded, self.read_areas,
                     self.video)

    def put_back(self, state):
        for start, data in state.memory:
            self.memory[start - self.BASE:start - self.BASE + len(data)] = data
        self.registers[:], self.floats[:] = state.registers, state.floats
        self.playing, self.archives = dict(state.playing), dict(state.archives)
        self.seen.clear()
        self.seen.update(state.seen)
        self.draws = self.stalls = 0
        self.heap, self.frames, self.ticks, self.random, self.loaded, self.read_areas, self.video = state[-7:]
        del self.diary[state.said:]


class ChapterPlayer(play.Explorer):
    """Plays some chapters by trying everything, with random numbers that depend only on how many actions were done.

    With the steps of another run it stops as soon as one of its own has another result."""

    WAIT = 30           # how many turns nobody has to click for, when a function runs by itself

    def __init__(self, game, chapters, model=None):
        super().__init__(game)
        self.chapters = chapters
        self.rests = {}             # {room: a snapshot of the first time that the player could act there}
        self.alone = False          # a function is running by itself: nobody plays
        self.model, self.checked, self.difference = model, 0, None

    def start_chapter(self, code):
        if code // 1000 not in self.chapters:
            raise play.Finished("the end of the chapter")

    def decide(self):
        if self.alone:
            raise play.Finished("waits for the player")
        if self.model is None and self.room() not in self.rests:
            self.rests[self.room()] = self.game.snapshot()
        self.check_steps()
        super().decide()

    def results_of(self, step):
        """What has come out of a step: what the game has done, then the changes of the story."""
        return [step.events[number][1] for number in by_turn(step.events)] + [
            "%s = %d;" % (self.game.story_field(place), value) for place, _, value in step.changes]

    def check_steps(self):
        """Compare what has happened since the last time with what had happened in the other run."""
        for step in self.steps[self.checked:] if self.model is not None else ():
            original = self.model[self.checked] if self.checked < len(self.model) else play.Step(step.room)
            found, wanted = self.results_of(step), self.results_of(original)
            if found != wanted or step.action != original.action:
                words = "between two actions"
                if step.action:
                    words = play.words_for(self.game.program.text_records, step.room, step.action)
                number, one, other = first_difference(wanted, found)
                self.difference = "room %d, %s: %s\n        the original: %s" % (step.room, words, other, one)
                raise play.Finished("does something else")
            self.checked += 1

    def look_around(self):
        if self.alone and self.turns > self.WAIT:
            raise play.Finished("waits for the player")
        super().look_around()

    def choose(self):
        if self.alone and not self.game.get("rowCount", 1):
            raise play.Finished("shows a dialogue without lines")
        super().choose()

    def begin(self, action):
        self.game.random = len(self.steps) * 7919
        super().begin(action)


def first_difference(wanted, found):
    """Where two lists of things that the game has done part: the place, and what is there in both."""
    for number in range(max(len(wanted), len(found))):
        one = wanted[number] if number < len(wanted) else "nothing else"
        other = found[number] if number < len(found) else "nothing else"
        if one != other:
            return number, one, other
    return None, "nothing else", "nothing else"


class Comparison:
    """Runs the functions twice from the same point: the original, and the one of the scene file."""

    TIMES = 15              # how many times a function is compared while the game goes on
    IDLE, MOST = 8, 500     # by itself: how many tries where nothing new runs, and how many in all
    PATIENCE, CARE = 6, 3   # how many times more tries while a statement, or some code of the original, has not run

    def __init__(self, player, scenes, addresses):
        self.player, self.game, self.scenes, self.program = player, player.game, scenes, player.game.program
        self.functions, self.native, self.variables = {}, {}, {}
        self.situations = collections.defaultdict(set)      # {function: where it has been compared}
        self.same = collections.Counter()                   # {function: how many times it has done the same}
        self.different = {}         # {function: the first difference}
        self.unread, self.reasons = {}, {}      # {function: why it cannot be read}, {function: why it stops by itself}
        self.busy = False                       # the second run is going on
        self.made, self.left = None, None       # the choices of the first run, and the ones that the second has to make
        self.game.replace_named("updateChoices", self.choose)
        for address in addresses:
            method = scenes.methods[address]
            try:
                self.functions[address] = Function(scenes, method)
            except NotUnderstood as error:
                self.unread[address] = str(error)
                continue
            self.native[address] = self.game.native(address)
            words = {word for one in self.program.addresses_between(address, self.program.next_function(address))
                     for word in re.findall(r"\b01F[EF][0-9A-F]{4}(?=h)", self.program.instructions[one][1])}
            self.variables[address] = [int(word, 16) - self.game.BASE for word in sorted(words)]
            # What the player does cannot be done twice.
            if "handleClick(" not in method.text and not method.name.startswith("runChapter"):
                self.game.blocks[address] = lambda registers, address=address: self.called(address, registers)

    def choose(self):
        """The game shows the lines of a dialogue. The second run makes the same choices as the first."""
        game, player = self.game, self.player
        if self.left is None:
            before = len(player.choices)
            player.choose()
            if self.made is not None and len(player.choices) > before:
                self.made.append((game.get("chosenRow", 1), game.diary[-1]))
        elif game.get("input", 1) and not game.get("choiceMade", 1):
            if not self.left:
                raise Endless("asks for more choices than the original")
            row, event = self.left.pop(0)
            game.set("chosenRow", row, 1)
            game.set("choiceMade", 1, 1)
            game.diary.append(event)

    # ----- while the game goes on

    def called(self, address, registers):
        """The game calls a function: compare it, when the situation is new."""
        tried = self.situations[address]
        if not self.busy and len(tried) < self.TIMES and address not in self.different:
            # The arguments, and the variables that its code names.
            top, memory = registers[4] - self.game.BASE, self.game.memory
            situation = hash((bytes(memory[top + 4:top + 20]),
                              b"".join(memory[place:place + 2] for place in self.variables[address])))
            if situation not in tried:
                tried.add(situation)
                back = self.game.read(registers[4])
                self.compare(address)
                return back
        return self.native[address](registers)

    def compare(self, address):
        """Run both functions. The game stays where the original has left it."""
        game, player = self.game, self.player
        before, player_before = game.keep(), (player.turns, player.throws, player.limit, player.choices[:])
        choices = self.run_original(address)
        after, player_after = game.keep(), (player.turns, player.throws, player.limit, player.choices[:])
        said = game.diary[before.said:]
        game.put_back(before)
        player.turns, player.throws, _, player.choices[:] = player_before
        # The original has told how long it takes.
        player.limit = game.frames + (after.frames - before.frames) * 2 + 200
        self.busy, self.left = True, list(choices)
        try:
            difference = self.run_other(address, after, said)
            if not difference:
                self.same[address] += 1
            else:
                game.put_back(before)
                self.left = list(choices)
                if self.is_certain(address, after, said):
                    self.different[address] = difference
        finally:
            self.busy, self.left = False, None
        game.put_back(after)
        game.diary[before.said:] = said
        player.turns, player.throws, player.limit, player.choices[:] = player_after

    def run_original(self, address):
        """Run the original function until it returns. Return the choices that were made."""
        game, outer = self.game, self.made
        place = game.registers[4] - game.BASE >> 2
        back, game.words[place] = game.words[place], game.STOP
        self.made = []
        try:
            game.run(self.native[address](game.registers))
        finally:
            game.words[place] = back
            made, self.made = self.made, outer
        if outer is not None:
            outer += made
        return made

    def run_other(self, address, after, said):
        """Run the function of the scene file. Return what is different, or None."""
        game, first = self.game, len(self.game.diary)
        self.scenes.trail.clear()
        try:
            result = self.functions[address]()
        except (Endless, MachineError, ArithmeticError, RecursionError) as error:
            if self.player.alone and isinstance(error, NoAnimation):
                raise
            return "%s: %s" % (self.line_at(len(game.diary)), error)
        game.registers[4] += 4 + (self.program.calling_convention(address)[0] or 0)
        return self.find_difference(address, after, said, first, result)

    def is_certain(self, address, after, said):
        """Whether the original does the same thing again, when the free part of the stack holds something else.

        If it does not, it uses a variable that has no value: then there is nothing to compare."""
        game, first = self.game, len(self.game.diary)
        top = game.registers[4] - game.BASE
        game.memory[top - game.BELOW:top] = b"\x55" * game.BELOW
        try:
            self.run_original(address)
        except (Endless, MachineError):
            return False
        return not self.find_difference(address, after, said, first, game.registers[0])

    def find_difference(self, address, after, said, first, result):
        """What the game has done or left that is not like after the original, or None."""
        game, engine = self.game, self.game.names["engine"]
        events = game.diary[first:]
        order = by_turn(events)
        number, one, other = first_difference([said[index][1] for index in by_turn(said)],
                                              [events[index][1] for index in order])
        if number is not None:
            place = order[number] if number < len(order) else len(order)
            return "%s: %s\n        the original: %s" % (self.line_at(first + place), other, one)
        for (start, stop), (_, data) in zip(game.changing, after.memory):
            now = game.memory[start - game.BASE:stop - game.BASE]
            for place, (one, other) in enumerate(zip(data, now), start) if now != data else ():
                # The scenes do not look at the rectangle where the engine draws the player.
                if one != other and not engine + 2 <= place < engine + 18:
                    return "leaves %d in %s\n        the original: %d" % (
                        other, self.scenes.name_of(place, address), one)
        if self.scenes.methods[address].result != "void":
            mask = (1 << 8 * self.scenes.sizes.results.get(address, 1)) - 1
            one, other = after.registers[0] & mask, int(result or 0) & mask
            if one != other:
                return "returns %d\n        the original: %d" % (other, one)
        if game.frames != after.frames:
            return "lasts %d turns of the game more than the original" % (game.frames - after.frames)
        if game.random != after.random:
            return "does not ask for as many random numbers as the original"
        return None

    def line_at(self, count):
        """The line of the scene file that was running when the game had done some things."""
        trail = self.scenes.trail
        return "line %d" % trail[max(0, bisect.bisect_right(trail, (count, 1 << 30)) - 1)][1] if trail else "at once"

    # ----- one function by itself

    def try_alone(self):
        """Run every function by itself, in its room, or in another one of its chapter when nobody plays there."""
        rooms = collections.defaultdict(list)
        for address in self.functions:
            room, rests = self.scenes.rooms[address], self.player.rests
            near = [one for one in rests if one // 100 == room // 100]
            if room in rests or near:
                rooms[room if room in rests else near[0]].append(address)
        self.player.alone = True
        for room, addresses in rooms.items():
            self.game.restore(self.player.rests[room])
            start = self.game.keep()
            for address in addresses:
                if address not in self.different:
                    self.try_values(address, start)

    def ways_through(self, address):
        """Where the code of the original goes on after each of the jumps that look at something."""
        ways = set()
        for one in self.program.addresses_between(address, self.program.next_function(address)):
            mnemonic, operands = self.program.instructions[one]
            if mnemonic[0] == "j" and mnemonic != "jmp":
                ways |= {int(operands, 16), self.program.next_address(one)}
        return ways

    def try_values(self, address, start):
        """Compare a function again and again, with other values in the variables that it looks at.

        It goes on while some statements, or some code of the original, run for the first time. Half of the tries
        change a few things in one that has got to something new.
        """
        game, function, method = self.game, self.functions[address], self.scenes.methods[address]
        reached, ways = self.scenes.reached[method.file], self.ways_through(address)
        for way in ways:
            game.blocks.pop(way, None)          # the machine puts them there again when they run
        dice, idle, enough, further = random.Random(address), 0, self.IDLE, []
        for number in range(self.MOST):
            before = len(reached), len(ways - game.blocks.keys())
            # The help and others look at the steps of the story one after the other: many must be done.
            done = dice.choice((0, 0, 0.5, 0.95))
            chosen = self.choose_arguments(method, dice) + [
                max(numbers) if dice.random() < done else dice.choice(numbers) for _, _, numbers in function.compared]
            if further and dice.random() < 0.5:
                changes = dice.sample(range(len(chosen)), min(len(chosen), dice.choice((1, 2, 4))))
                chosen = [chosen[place] if place in changes else old for place, old in enumerate(dice.choice(further))]
            self.push(method, chosen[:len(method.parameters)])
            self.player.turns, self.player.limit = 0, game.frames + 2000
            try:
                values = chosen[len(method.parameters):]
                for (where, size, _), value in zip(function.compared if number else (), values):
                    try:
                        game.write(where(game.registers[4] - 4), value, size)
                    except (NameError, MachineError):
                        pass        # an index that only the function knows
                self.compare(address)
                if (len(reached), len(ways - game.blocks.keys())) != before:
                    further.append(chosen)
            except (Endless, MachineError, play.Finished) as error:
                self.reasons[address] = str(error)
                idle += enough // 4         # the next tries will likely stop too
            game.put_back(start)
            missing = ways - game.blocks.keys()
            idle = 0 if (len(reached), len(missing)) != before else idle + 1
            enough = self.IDLE * (self.PATIENCE if function.lines - reached else self.CARE if missing else 1)
            if idle >= enough or address in self.different:
                break

    def choose_arguments(self, method, dice):
        """Some arguments for a function: the words of each one."""
        game, arguments, spare = self.game, [], self.game.spare
        for type_name, _ in method.parameters:
            if type_name == "Step":
                # The zone, the direction, the pose, x and y.
                step = dice.randrange(8), dice.randrange(8), 0, dice.randrange(1500), dice.randrange(900)
                arguments.append(struct.unpack("<5I", struct.pack("<3B2H13x", *step)))
            elif type_name.endswith("*"):
                for place in range(spare, spare + 0x400, 4):
                    game.write(place, dice.randrange(1500))
                arguments.append((spare,))
                spare += 0x400
            else:
                arguments.append((dice.randrange(4),))
        return arguments

    def push(self, method, arguments):
        """Put on the stack the arguments of a function, and the address where the machine stops."""
        game = self.game
        for word in reversed([game.STOP] + [word for words in arguments for word in words]):
            game.registers[4] -= 4
            game.write(game.registers[4], word)
        game.registers[1] = self.program.method_objects.get(method.address, 0)


# ----- the work, shared among the processes


def compare_share(task):
    """Compare some functions while some chapters are played, and then by themselves: runs in a process of its own."""
    folder, scenes_folder, drafts, chapters, addresses = task
    game = Game(lift.load_program(folder), folder)
    player = ChapterPlayer(game, chapters)
    scenes = Scenes(game, scenes_folder, drafts)
    comparison = Comparison(player, scenes, addresses)
    player.play(chapters[0] * 1000)
    comparison.try_alone()
    lines = {address: function.lines for address, function in comparison.functions.items()}
    return (comparison.same, comparison.different, comparison.unread, comparison.reasons, lines,
            dict(scenes.reached))


def play_twice(task):
    """Play some chapters on the original, then with the functions of the scene files in its place.

    Return how many actions there are, the first one that has another result, and the lines that have run."""
    folder, scenes_folder, drafts, chapters, addresses = task
    program = lift.load_program(folder)
    original = ChapterPlayer(Game(program, folder), chapters)
    original.play(chapters[0] * 1000)
    game = Game(program, folder)
    player = ChapterPlayer(game, chapters, original.steps)
    scenes = Scenes(game, scenes_folder, drafts)
    for address in addresses:
        try:
            function = Function(scenes, scenes.methods[address])
        except NotUnderstood:
            continue        # the original stays there
        game.replace(address, function, program.calling_convention(address)[0] or 0)
    try:
        player.play(chapters[0] * 1000)
        player.check_steps()
        if len(player.steps) < len(original.steps):
            player.difference = "%d steps\n        the original: %d" % (len(player.steps), len(original.steps))
    except play.Finished:
        pass
    except (Endless, MachineError) as error:
        player.difference = "room %d: %s" % (player.room(), error)
    return sum(1 for step in player.steps if step.action), player.difference, dict(scenes.reached)


def check_folders(scenes=SCENES, drafts=DRAFTS):
    """Stop when what the other scripts write is not there."""
    for folder, command in ((drafts, "python lift.py scene all"), (scenes, "python tables.py all -o tables")):
        if not os.path.isdir(folder):
            sys.exit("%s is not there. Make it with: %s" % (folder, command))


def chapter_of(method):
    """The chapter of a function: of its file, "scene_A01.cpp", or of a hint, "chapter1Hint"."""
    scene, hint = re.match(r"scene_([A-F])", method.file), re.match(r"chapter(\d)", method.name)
    return ord(scene.group(1)) - ord("A") + 1 if scene else int(hint.group(1)) if hint else 1


def choose_methods(folder, names):
    """The functions of the scene files, or only the ones with some names or in some files."""
    methods = [method for path in sorted(glob.glob(os.path.join(folder, "*.cpp"))) for method in read_scene(path)[0]
               if method.address]
    chosen, unknown = [], {name.removesuffix(".cpp") for name in names}
    for method in methods:
        found = {method.name, method.file.removesuffix(".cpp"), "%X" % method.address} & unknown
        if found or not names:
            chosen.append(method)
            unknown -= found - {method.file.removesuffix(".cpp")}
    unknown -= {method.file.removesuffix(".cpp") for method in chosen}
    if unknown:
        sys.exit("%s: there is no such function or scene file in %s" % (", ".join(sorted(unknown)), folder))
    return chosen


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("names", nargs="*", help="scene files or functions (all of them when nothing is said)")
    parser.add_argument("--scenes", default=SCENES, help="folder of the scene files (tables/scenes)")
    parser.add_argument("--drafts", default=DRAFTS, help="folder of the drafts (out)")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-v", "--verbose", action="store_true", help="tell something of every function")
    args = parser.parse_args()
    files.check_game(args.game)
    check_folders(args.scenes, args.drafts)
    chosen = choose_methods(args.scenes, args.names)
    same, different, unread, reasons, statements = collections.Counter(), {}, {}, {}, {}
    reached = collections.defaultdict(set)
    actions, others = 0, []
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        work = {}
        for chapters in PARTS:
            addresses = [method.address for method in chosen if chapter_of(method) in chapters]
            task = args.game, args.scenes, args.drafts, chapters
            shares = -(-len(addresses) // SHARE)
            for number in range(shares):
                work[pool.submit(compare_share, task + (addresses[number::shares],))] = None
            if addresses:
                work[pool.submit(play_twice, task + (addresses,))] = chapters
        for number, done in enumerate(concurrent.futures.as_completed(work), 1):
            chapters, result = work[done], done.result()
            print("%d of %d parts are done" % (number, len(work)), end="\r", file=sys.stderr, flush=True)
            for name, lines in result[-1].items():
                reached[name] |= lines
            if chapters:
                actions += result[0]
                if result[1]:
                    others.append((chapters, result[1]))
                continue
            for whole, part in zip((same, different, unread, reasons, statements), result):
                whole.update(part)
    print(" " * 40, end="\r", file=sys.stderr, flush=True)
    report(chosen, same, different, unread, reasons, statements, reached, args.verbose or bool(args.names))
    for chapters, text in others:
        print("chapter %s, played with the scene files\n    %s" % (" and ".join(map(str, sorted(chapters))), text))
    print("%d actions with the scene files in the place of the original: %s" % (
        actions, "one has another result" if others else "the same results"))
    sys.exit(1 if different or others else 0)


def report(chosen, same, different, unread, reasons, statements, reached, verbose):
    """Tell what has come out for each function, or only for the ones where something is wrong."""
    count = running = never = silent = 0
    for method in chosen:
        lines = statements.get(method.address, set())
        run = lines & reached[method.file]
        count, running = count + len(lines), running + len(run)
        where = "%s:%d %s" % (method.file, method.line, method.name)
        if method.address in different:
            print("%s\n    %s" % (where, different[method.address]))
        elif method.address in unread:
            never += 1
            print("%s\n    cannot run: %s" % (where, unread[method.address]))
        elif not same[method.address] and not run:
            never += 1
            silent += not verbose
            if verbose:
                print("%s\n    has not run: %s" % (where, reasons.get(method.address, "nothing calls it")))
        elif verbose:
            print("%s\n    the same%s, %d of %d statements have run" % (
                where, ", %d times" % same[method.address] if same[method.address] else " while one plays",
                len(run), len(lines)))
    print("%d functions: %d do what the original does, %d do not, %d have not run%s" % (
        len(chosen), len(chosen) - len(different) - never, len(different), never,
        " (-v tells why)" if silent else ""))
    print("%d statements: %d have run" % (count, running))


if __name__ == "__main__":
    main()
