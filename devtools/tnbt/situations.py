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

"""Find what the original does in the situations that do not come up while play.py plays the game.

situations.py             all the rooms
situations.py 101 104     some rooms; 100 is for the items of chapter 1

One game does not do everything: some actions, and some lines of the code, wait for a story that did not come up. This
script reads in the scene files what they wait for, changes a few variables in the story of the game, and does the
action again on the original. What comes out goes to played/rooms, next to what the game had shown.
"""

import argparse
import collections
import concurrent.futures
import functools
import itertools
import os
import random
import re
import sys

import compare
import files
import lift
import play
import tables
from machine import Endless, MachineError
from scenes import Parser, Scenes, replace_names, walk


# What a story can have besides its variables and its items: the way into the room, as room * 10 + way; whether the
# player is there at once, after a double click on the exit of the other room; whether Escape closes the dialogue; the
# line that the player chooses in it, as a menu and a number.
CODE, SKIP, ESCAPE = "gameEngine.usCodigoPantalla", "skipWalkIn", "escapePressed"
MENU, OPTION = "currentMenu", "optionOfRow[chosenRow]"
CHOSEN = "index", ("name", "optionOfRow"), ("name", "chosenRow")
CHOOSE = "call", ("name", "choose"), []         # it gives 0 after Escape
WAYS = range(8)         # the ways into a room
# The lines of code that the player can notice, now or later.
NOTICED = re.compile(r"\b(?:say|startLine|showItem\w*|takeItem|addItem|removeItem|showCloseUp|playMovie|goToRoom|"
                     r"walkTo|playSound|showNoEffect|setOption|showOption|changeZone|changeObject)\(|"
                     r"_state\.flags\[\w+\] ?(?:[-+|]?=[^=]|\+\+|--)")

# A moment of the game: the way into the room, the story as story_values() gives it, the items of the player, and the
# action that the player did there, or None.
Moment = collections.namedtuple("Moment", "code values items action")
# Something to try: how far it is from a moment of the game, what to do, the moment, the variables of the story that
# matter with the values that they need, and whether the random numbers matter too.
Plan = collections.namedtuple("Plan", "size act moment story chance")


class Act:
    """Something that can happen in a room."""

    def __init__(self, action, name, moments, is_new):
        self.action = action            # (kind, thing, verb or item), or None for what happens on the way in
        self.name = name                # the function of the scene files that it runs
        self.moments = moments          # the moments of the game where it can be done
        self.is_new = is_new            # the game has never done it


# ----- what a line of the code waits for


class Conditions:
    """What the lines of the scene files wait for.

    A condition is an expression, as the Parser of scenes.py gives it, and whether it has to be true. A story is a
    dictionary: {"kUsedLamp101": 1, 3: 1}, where 3 is an item that the player has.
    """

    TRIES = 3000            # how many values it can try before it gives up

    def __init__(self, scenes, story):
        self.scenes = scenes
        self.methods = {**scenes.helpers, **{method.name: method for method in scenes.methods.values()}}
        self.story = story              # the tables.Story, that knows which values a variable can have
        self.known = {}                 # what read() has found
        self.numbers = collections.defaultdict(lambda: {0, 1})      # {variable: the numbers that make a difference}
        self.tries = 0

    def read(self, name):
        """What a function has: {line: its conditions}, the calls to others, [(function, arguments, conditions)], and
        the lines that it offers in a dialogue, [((menu, number, whether it shows it), conditions)]."""
        if name not in self.known:
            method = self.methods[name]
            words = set(re.findall(r"\b[a-zA-Z]\w*", method.text))
            numbers = {word: self.scenes.constant(word, method) for word in words}
            statements = replace_names(Parser(method).body(), {
                word: ("number", str(number)) for word, number in numbers.items() if number is not None})
            statements = replace_names(statements, self.copies(statements))
            self.note_numbers(statements)
            self.known[name] = {}, [], []
            self.follow(statements, [], *self.known[name])
        return self.known[name]

    @staticmethod
    def copies(statements):
        """{variable of the function: its value}, for the ones that get a value only once."""
        values = {name: [value] if value else [] for node in walk(statements) if node[:1] == ("declare",)
                  for name, value, _, _ in node[2]}
        for node in walk(statements):
            if node[:1] in (("set",), ("step",)):
                place, value = node[1:3] if node[0] == "set" else (node[2], None)
                if place[0] == "name" and place[1] in values:
                    values[place[1]].append(value)
        return {name: found[0] for name, found in values.items() if len(found) == 1 and found[0]}

    def note_numbers(self, statements):
        """Note the numbers that the variables are compared with, for the ones that can have many values."""
        for node in walk(statements):
            if node[:1] == ("binary",) and node[1] in ("==", "!=", "<", ">", "<=", ">=") and node[3][0] == "number":
                name, number = self.variable(node[2]), self.value(node[3], {})
                if name is not None and number is not None:
                    self.numbers[name] |= {number, number + 1}
            elif node[:1] == ("switch",) and self.variable(node[1]) is not None:
                self.numbers[self.variable(node[1])] |= {
                    self.value(case, {}) for cases, _ in node[2] for case in cases if case} - {None}

    def follow(self, statements, conditions, lines, calls, offers):
        """Note the conditions of some statements, and of the ones inside them."""
        for _, line, node in statements:
            lines.setdefault(line, conditions)
            kind = node[0]
            if kind == "if":
                inside = [(node[2], [(node[1], True)]), (node[3], [(node[1], False)])]
            elif kind == "switch":
                inside = self.cases(node)
            elif kind in ("while", "do", "for", "block"):
                inside = [(node[-1], [(node[1], True)] if kind == "while" else [])]
            else:
                inside = []
            for one in walk(node[1:2] if inside and kind != "block" else () if inside else node):
                if one[:1] == ("call",) and one[1][1] in self.methods:
                    calls.append((one[1][1], one[2], conditions))
                elif one[:1] == ("call",) and {"setOption", "showOption"} & set(one[1][1:3]):
                    offers.append((tuple(self.value(number, {}) for number in one[2][:3]), conditions))
            for some, more in inside:
                self.follow(some, conditions + more, lines, calls, offers)
            # What comes after an if that ends the function, or the loop, waits for the opposite.
            if kind == "if" and self.is_end(node[2]) != self.is_end(node[3]):
                conditions = conditions + [(node[1], not self.is_end(node[2]))]

    @staticmethod
    def is_end(statements):
        return bool(statements) and statements[-1][2][0] in ("return", "break", "continue", "goto")

    def cases(self, node):
        """The statements of every group of a switch, with the condition that leads there."""
        _, value, groups = node
        found, cases = [], []
        for more, statements in groups:
            cases = cases + more            # a group that does not end goes on into the next one
            others = [case for some, _ in groups for case in some if case not in cases]
            condition = ("number", "0")
            for case in others if None in cases else cases:
                condition = "binary", "||", condition, ("binary", "==", value, case)
            found.append((statements, [(condition, None not in cases)]))
            if self.is_end(statements):
                cases = []
        return found

    # ----- the ways through the code

    def near(self, name):
        """A function and all the ones that it calls."""
        seen, work = [], [name]
        while work:
            one = work.pop()
            if one not in seen:
                seen.append(one)
                work += [called for called, _, _ in self.read(one)[1]]
        return seen

    def paths(self, first, name, most=12):
        """The ways from a function to another one: [(the conditions of the calls, {parameter: argument})]."""
        found, work = [], collections.deque([(first, [], {}, (first,))])
        while work and len(found) < most:
            now, conditions, values, seen = work.popleft()
            if now == name:
                found.append((conditions, values))
                continue
            for called, arguments, more in self.read(now)[1]:
                if called not in seen and len(work) < 500:
                    given = {parameter: replace_names(argument, values) for (_, parameter), argument in zip(
                        self.methods[called].parameters, arguments)}
                    work.append((called, conditions + self.with_values(more, values), given, seen + (called,)))
        return found

    @staticmethod
    def with_values(conditions, values):
        return [(replace_names(node, values), wanted) for node, wanted in conditions]

    def lead_to(self, first, name, line):
        """Yield the conditions of a line of a function, for each way that leads there from the first one."""
        for conditions, values in self.paths(first, name):
            conditions = conditions + self.with_values(self.read(name)[0][line], values)
            chosen = self.find_story(conditions, {})
            offers = []
            if chosen and OPTION in chosen:
                # The player has to find the line in the dialogue.
                offers = [more for one in self.near(first) for offer, more in self.read(one)[2]
                          if offer == (chosen.get(MENU, 0), chosen[OPTION], 1)]
            for more in offers or [[]]:
                yield conditions + more

    # ----- the value of a condition

    @staticmethod
    def variable(node):
        """What a story can change: the name of a variable, or the number of an item. None for everything else."""
        kind = node[0]
        if kind == "index" and node[1][:2] == ("field", ("name", "_state")):
            array, index = node[1][2], node[2][1]
            if node[2][0] in ("name", "number"):
                return index if array == "flags" else "%s[%s]" % (array, index)
        if kind == "field" and node[2] == "taken" and node[1][0] == "index" and node[1][2][0] == "number":
            return int(node[1][2][1])
        if kind == "field" and node[1] == ("name", "gameEngine") and node[2] == "usCodigoPantalla":
            return CODE
        if node in (("name", SKIP), ("name", ESCAPE), ("name", MENU)):
            return node[1]
        return ESCAPE if node == CHOOSE else OPTION if node == CHOSEN else None

    def value(self, node, story):
        """The value of an expression with a story, or None when it depends on something else."""
        kind, name = node[0], self.variable(node)
        if name is not None:
            return story.get(name) if node != CHOOSE else int(not story[name]) if name in story else None
        if kind == "number":
            return int(node[1], 0) if re.fullmatch(r"0x\w+|\d+", node[1]) else None
        if kind == "cast":
            return self.value(node[2], story)
        if kind == "unary":
            one = self.value(node[2], story)
            return None if one is None else {"!": int(not one), "-": -one, "~": ~one}.get(node[1])
        if kind != "binary":
            return None
        sign, one, other = node[1], self.value(node[2], story), self.value(node[3], story)
        if sign in ("&&", "||"):
            enough = sign == "||"           # one that is true is enough, or one that is false
            if any(value is not None and bool(value) == enough for value in (one, other)):
                return int(enough)
            return None if None in (one, other) else int(not enough)
        if None in (one, other) or sign in ("/", "%") and not other:
            return None
        return int({"==": one == other, "!=": one != other, "<": one < other, ">": one > other, "<=": one <= other,
                    ">=": one >= other, "+": one + other, "-": one - other, "*": one * other, "&": one & other,
                    "|": one | other, "/": one // (other or 1), "%": one % (other or 1)}.get(sign, 0))

    # ----- the stories

    def values(self, name, real):
        """The values that a variable can have, starting from the one that it has."""
        if name == CODE:
            found = {real.get(CODE, 0) // 10 * 10 + way for way in WAYS}
        elif name in (SKIP, ESCAPE) or isinstance(name, int):
            found = {0, 1}
        elif name in (MENU, OPTION):
            found = self.numbers[name]
        else:
            flag = self.scenes.game.flags.get(name, name)
            found = self.story.values(flag) if "[" in flag else None
            if found is None or len(found) > 12:
                found = {value for value in self.numbers[name] if found is None or value in found}
        now = real.get(name, 0)
        return [now] + sorted(found - {now})

    def stories(self, conditions, real, story):
        """Yield the stories where no condition is false: the one given, with the values that they need."""
        if not conditions:
            yield story
            return
        (node, wanted), *others = conditions
        for one in self.ways(node, wanted, real, story):
            yield from self.stories(others, real, one)

    def ways(self, node, wanted, real, story):
        """Yield the stories where a condition is true, or false."""
        sign = node[1] if node[0] in ("unary", "binary") else ""
        names = [name for name in dict.fromkeys(self.variable(one) for one in walk(node))
                 if name is not None and name not in story]
        if sign == "!":
            yield from self.ways(node[2], not wanted, real, story)
        elif sign in ("&&", "||") and (sign == "&&") == wanted:
            yield from self.stories([(node[2], wanted), (node[3], wanted)], real, story)
        elif sign in ("&&", "||"):
            # One of the two is enough: perhaps it is so already.
            now = {**story, **{name: real.get(name, 0) for name in names}}
            value = self.value(node, now)
            if value is not None and bool(value) == wanted:
                yield now
            yield from self.ways(node[2], wanted, real, story)
            yield from self.ways(node[3], wanted, real, story)
        else:
            for values in itertools.product(*(self.values(name, real) for name in names)):
                self.tries -= 1
                if self.tries < 0:
                    return
                new = {**story, **dict(zip(names, values))}
                value = self.value(node, new)
                if value is None or bool(value) == wanted:
                    yield new

    def find_story(self, conditions, real):
        """The values that the variables of some conditions need, as near as possible to a real story, or None.

        "real" is the story of a moment of the game, as a dictionary.
        """
        self.tries = self.TRIES
        return next(self.stories(conditions, real, {}), None)


# ----- doing something at a moment of the game


class Prober(play.Visitor):
    """Comes into a room again and again, every time at another moment of the game, and does something there."""

    TIMES = 4               # how many times it repeats an action at most
    FRAMES = 2500           # how many turns of the game an action can take: with a wrong story it can wait for ever
    WAY_IN = 6000           # the same for what happens on the way in

    def __init__(self, game, start):
        super().__init__(game, None, [], None, [])
        self.base, self.moment, self.wanted, self.seed = None, None, {}, 0
        self.limit = game.frames + 60000
        self.play(start)                # until the player can act: see decide()

    def decide(self):
        if not self.base:
            self.base = self.game.snapshot()
            raise play.Finished("ready")
        if not self.entries:
            self.game.random = self.seed
        elif not self.pending and not self.mark:
            raise play.Finished("the player has come in")
        elif not self.mark and self.room() == self.code // 10:
            self.set_story()            # what happens on the way in can change it
        super().decide()

    def watch(self):
        """With a wrong story an action can wait for ever: only the times that it has ended count."""
        if self.game.frames > self.limit:
            raise play.Finished("waits for ever") if self.mark else Endless("waits for ever")

    def set_story(self):
        game = self.game
        for (address, size, _), data in zip(game.story, self.moment.values):
            game.memory[address - game.BASE:address - game.BASE + size] = data
        items = set(self.moment.items)
        for name, value in self.wanted.items():
            if isinstance(name, int):
                items = items | {name} if value else items - {name}
            elif name not in (CODE, ESCAPE, MENU, OPTION):
                game.set(name, value, 1 if name == SKIP else game.size_of(name))
        for item in self.inventory():
            game.call(game.names["removeItem"], item, this=game.names["chapter"])
        self.give(sorted(items))

    def enter(self):
        super().enter()
        self.limit = self.game.frames + self.WAY_IN
        self.close(play.Step(0))

    def pick(self, page, options):
        """The first time all the lines in their order, then by chance: some dialogues go on only without some lines."""
        option = self.wanted.get(OPTION)
        if self.wanted.get(ESCAPE):
            return None
        if self.wanted.get(MENU, 0) == self.game.get(MENU, 1) and option in [number for number, _, _ in options]:
            return option
        return self.dice.choice(options)[0] if self.seed else super().pick(page, options)

    def probe(self, moment, story, action, seed):
        """Do an action at a moment of the game, with some values of the story, or only come in when it is None.

        Return the steps, one for each time that it gives something new: none when it cannot be done.
        """
        self.moment, self.wanted, self.seed, self.dice = moment, story, seed, random.Random(seed)
        self.code = story.get(CODE, moment.code)
        self.pending, self.results = [action] if action else [], []
        self.current, self.mark, self.entries, self.choices, self.steps = None, None, 0, [], []
        try:
            self.resume(self.base)
        except (Endless, MachineError):
            return []
        if action:
            return self.results[0][1] if self.results else []
        step = play.Step(self.code // 10, way=self.code % 10)
        self.close(step)
        return [step]


# ----- one room


@functools.lru_cache(None)
def load_games(folder):
    """Two games, the original and one with the functions of the scene files in its place, and what tells the lines."""
    program = lift.load_program(folder)
    original, game = play.Game(program, folder), play.Game(program, folder)
    scenes = Scenes(game, compare.SCENES, compare.DRAFTS)
    lines = scenes.take_over()
    drafts = tables.read_drafts(compare.DRAFTS)
    return original, game, Conditions(scenes, tables.Story(drafts)), lines, original.snapshot(), game.snapshot(), drafts


class Search:
    """Looks for what the game has not shown of a room, or of the items of a chapter."""

    SEEDS, CHANCE = 3, 12   # how many times it tries a story with other random numbers, and when a line waits for them
    PLANS = 6               # how many stories it tries for a line

    def __init__(self, folder, page, moments, reached):
        """"moments" are the ones that the game has had there, "reached" the lines of the scene files that have run."""
        self.original, self.game, self.conditions, self.lines, *snapshots, self.drafts = load_games(folder)
        self.scenes = self.conditions.scenes
        self.page, self.moments, self.reached = page, moments, set(reached)
        self.steps = []                 # what the original has done
        self.tried = set()
        self.real = {}                  # {moment: its story as a dictionary}
        self.probers = []
        for game, snapshot in zip((self.original, self.game), snapshots):
            game.restore(snapshot)
            self.probers.append(Prober(game, play.prepare_visit(game, moments[0].code, [])[0]))

    def acts(self):
        """Everything that can happen in the room."""
        program, page = self.game.program, self.page
        inventory = page == files.inventory_room(page)
        installed = tables.room_functions(self.drafts, compare.DRAFTS, page)[0]
        names = {method.address: method.name for method in self.scenes.methods.values()}
        done = collections.defaultdict(list)
        for moment in self.moments:
            done[moment.action].append(moment)
        if not inventory:
            # There are rooms where the player only goes through.
            yield Act(None, "enterRoom%d" % page, done[None] or self.moments, len(done[None]) == len(self.moments))
        room = program.rooms.get(page, {"actions": (), "items": ()})
        for kind, rows in (("look at" if inventory else "do", room["actions"]),
                           ("join" if inventory else "with", room["items"])):
            for thing, what, function, _ in rows:
                name = names.get(int(installed.get(function, "0"), 16))
                if function > 100 and name:
                    action = kind, thing, what
                    same = [moment for moment in self.moments if moment.action and moment.action[1] == thing]
                    others = [moment for moment in self.moments if moment.action and moment.action[1] != thing]
                    moments = done[action] or same + others[::len(others) // 20 + 1]
                    yield Act(action, name, moments, not done[action])

    def run(self):
        """Do what the game has not done, then look for the lines that have not run.

        Return all the lines behind what can happen in the room, {line: its function}, and the ones that have not run,
        {line: whether some story has what they wait for}.
        """
        acts = [act for act in self.acts() if act.name in self.conditions.methods]
        for act in acts:
            for moment in act.moments if act.is_new else ():
                if self.attempt(act, moment, {}, 0):
                    break
        near = {act: [name for name in self.conditions.near(act.name) if name in self.lines] for act in acts}
        owners = {line: name for names in near.values() for name in names for line in self.lines[name]}
        hopes, left = {}, {}
        for line in sorted(owners.keys() - self.reached):
            name = owners[line]
            # The lines of a block wait for the same: when the first one does not run the others do not either.
            block = name, id(self.conditions.read(name)[0][line[1]])
            if line not in self.reached and block not in hopes:
                hopes[block] = self.look_for(line, name, [act for act in acts if name in near[act]])
            left[line] = hopes.get(block, True)
        return owners, {line: hope for line, hope in left.items() if line not in self.reached}

    def look_for(self, line, name, acts):
        """Try some stories until a line runs. Return whether there was one to try."""
        plans = self.plans(line, name, acts)
        for plan in plans:
            for seed in range(self.CHANCE if plan.chance else self.SEEDS):
                key = plan.act.action, id(plan.moment), tuple(plan.story.items()), seed
                if key not in self.tried:
                    self.tried.add(key)
                    if not self.attempt(plan.act, plan.moment, plan.story, seed):
                        break
                if line in self.reached:
                    return True
        return bool(plans)

    def plans(self, line, name, acts):
        """The stories that can lead to a line of a function, the nearest to the ones of the game first."""
        found = {}
        for act in acts:
            for conditions in self.conditions.lead_to(act.name, name, line[1]):
                nodes = [one for node, _ in conditions for one in walk(node)]
                names, chance = {self.conditions.variable(one) for one in nodes} - {None}, ("name", "_random") in nodes
                # Many moments are the same for these conditions.
                moments = {tuple(self.story_of(moment).get(one, 0) for one in names): moment for moment in act.moments}
                for moment in moments.values():
                    real = self.story_of(moment)
                    story = self.conditions.find_story(conditions, real)
                    if story is None:
                        continue
                    changed = {one for one, value in story.items() if value != real.get(one, 0)}
                    for less in (0, 1):
                        # A function can count before it looks at a variable.
                        story = {one: value - less if value and one in changed and one in self.game.flags else value
                                 for one, value in story.items()}
                        key = act.action, tuple(sorted(((one, story[one]) for one in changed), key=str))
                        found.setdefault(key, Plan(len(changed) + less, act, moment, story, chance))
        return sorted(found.values(), key=lambda plan: plan.size)[:self.PLANS]

    def story_of(self, moment):
        """The story of a moment as a dictionary."""
        if id(moment) not in self.real:
            game, real = self.game, {CODE: moment.code, **{item: 1 for item in moment.items}}
            for (address, size, _), data in zip(game.story, moment.values):
                if size <= 4:
                    real[game.story_name(address)] = int.from_bytes(data, "little")
                else:
                    real.update((game.story_name(address + place), value) for place, value in enumerate(data) if value)
            self.real[id(moment)] = real
        return self.real[id(moment)]

    def attempt(self, act, moment, story, seed):
        """Do something with the scene files. When some lines run for the first time, see what the original does.

        Return False when it cannot be done, or when it never ends.
        """
        original, other = self.probers
        for lines in self.scenes.reached.values():
            lines.clear()
        done = other.probe(moment, story, act.action, seed)
        new = {(file, line) for file, lines in self.scenes.reached.items() for line in lines} - self.reached
        if done and (new or act.is_new):
            act.is_new = False
            self.reached |= new
            for step in original.probe(moment, story, act.action, seed):
                step.made_up, step.before, step.reads = True, [], frozenset()
                if not act.action:
                    # An action tells by itself what it has looked at.
                    step.state = [one for one in story.items() if one[0] == SKIP or one[0] in self.game.flags]
                self.steps.append(step)
        return bool(done)


# ----- all the rooms


def play_through(task):
    """Play the whole game: runs in a process of its own.

    Return what has happened on the original, or the lines that have run when the scene files are in its place."""
    folder, with_scenes = task
    game = play.Game(lift.load_program(folder), folder)
    scenes = Scenes(game, compare.SCENES, compare.DRAFTS) if with_scenes else None
    if scenes:
        scenes.take_over()
    explorer = play.Explorer(game)
    explorer.play(1000)
    if scenes:
        return {(file, line) for file, lines in scenes.reached.items() for line in lines}
    return explorer.steps


def find_moments(steps):
    """The moments of the game in every room, and with the items of every chapter: {page: [Moment]}."""
    found, gone_through, code = collections.defaultdict(list), collections.defaultdict(list), 0
    for step in steps:
        items = [item for item in step.items if item not in step.gained] + step.lost
        if step.action:
            # The way into the room is where the last step has led.
            code = code if code // 10 == step.room else step.room * 10 + 1
            found[play.page_of(step)].append(Moment(code, step.before, items, step.action[:3]))
        elif step.way is not None:
            found[step.room].append(Moment(step.room * 10 + step.way, step.before, items, None))
        for _, text in step.events:
            passed = re.match(r"goToRoom\(kRoom(\d+), (\d)\)", text)
            if passed:
                room, way = map(int, passed.groups())
                gone_through[room].append(Moment(room * 10 + way, step.before, items, None))
        code = step.leads
    return {**gone_through, **found}


def has_scene(page):
    """Whether there is a scene file for a room, or for the items of a chapter."""
    return page >= 100 and os.path.exists(os.path.join(compare.SCENES, "scene_%s.cpp" % tables.scene_name(page)))


def search_page(task):
    """Look for what the game has not shown of a room: runs in a process of its own."""
    search = Search(*task)
    owners, left = search.run()
    return search.steps, owners, left


def new_results(steps, others):
    """The steps among the others where something comes out that the first ones do not show."""
    known, found = set(), []
    for step in steps + others:
        result = (play.page_of(step), step.action and step.action[:3], step.way, tuple(step.changes),
                  tuple(text for _, text in step.events))
        if step.made_up and result not in known:
            found.append(step)
        known.add(result)
    return found


def write_never(out, left, owners):
    """The lines of the scene files that have not run, for each function."""
    out.write("What the original never does, as far as situations.py has seen: the lines of the scene files that an\n"
              "action or the way into a room leads to, and that have not run with any story. Where it says \"never\"\n"
              "the variables cannot have the values that the line waits for.\n")
    texts, last = {}, None
    for file, line in sorted(left):
        if file not in texts:
            texts[file] = open(os.path.join(compare.SCENES, file), encoding="utf-8").read().split("\n")
        text = texts[file][line - 1].strip()
        if not NOTICED.search(text):
            continue
        if (file, owners[file, line]) != last:
            last = file, owners[file, line]
            out.write("\n%s %s\n" % last)
        out.write("    %5d  %-6s%s\n" % (line, "" if left[file, line] else "never", text))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("rooms", nargs="*", type=int, help="the rooms (all of them when nothing is said)")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", default=play.PLAYED, help="where to write (played, next to this script)")
    args = parser.parse_args()
    files.check_game(args.game)
    compare.check_folders()
    for page in args.rooms:
        if not has_scene(page):
            parser.error("%d: there is no such room" % page)
    made_up, owners, run, left = [], {}, set(), {}
    with concurrent.futures.ProcessPoolExecutor(max(2, (os.cpu_count() or 2) // 2)) as pool:
        print("playing the whole game, on the original and with the scene files", file=sys.stderr)
        steps, reached = pool.map(play_through, [(args.game, False), (args.game, True)])
        moments = find_moments(steps)
        pages = sorted(filter(has_scene, args.rooms or moments), key=lambda page: -len(moments[page]))
        work = [pool.submit(search_page, (args.game, page, moments[page], reached)) for page in pages]
        for number, done in enumerate(concurrent.futures.as_completed(work), 1):
            print("%d of %d rooms are done" % (number, len(work)), end="\r", file=sys.stderr, flush=True)
            found, lines, missing = done.result()
            made_up += found
            owners.update(lines)
            run |= lines.keys() - missing.keys()
            for line, hope in missing.items():
                left[line] = hope or left.get(line, False)
    left = {line: hope for line, hope in left.items() if line not in run}
    made_up = new_results(steps, made_up)
    game = play.Game(lift.load_program(args.game), args.game)
    play.write_rooms(os.path.join(args.output, "rooms"), game,
                     [step for step in steps + made_up if play.page_of(step) in pages])
    if not args.rooms:
        with open(os.path.join(args.output, "never.txt"), "w", encoding="utf-8", newline="\n") as out:
            write_never(out, left, owners)
    print("%d results that the game had not shown" % len(made_up))
    print("%d of the %d lines of code behind them have run, %d in the game" % (
        len(run), len(owners), len(owners.keys() & reached)))


if __name__ == "__main__":
    main()
