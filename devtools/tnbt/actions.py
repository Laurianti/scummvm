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
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

"""The animations that a scene waits for, one frame after the other.

animations.py uses this. While it plays the chapters every function that waits for its own animations runs once more,
with a clock that goes as fast as the real one. What it shows turn after turn becomes a function that gives the engine
the same animations: the frames in the place of the player, the ones on the layers, the sounds.
"""

import bisect
import collections
import itertools
import math
import re
import struct
import textwrap

import compare
import lift
import play
from machine import Endless, MachineError, signed
from scenes import BYTE


ACTOR = "actor"             # in what a turn shows: the animation in the place of the player
LIGHT = "light", None       # there, how much light there is
NOBODY = -1                 # there, when the player cannot be seen and no animation is in that place
PLAYER = 99                 # the layer of what is drawn in the place of the player
# The kinds of the sounds: 0 is for the ones in the background, and a voice says a line of text.
MUSIC, SOUND, VOICE = 1, 2, 3

# How an animation is on a layer.
Look = collections.namedtuple("Look", "chunk frame layer x y")

# Something that happens in an action: when, the text of the scene file, what the engine calls it, with %s for the
# frame, or None when it has no name for it, and some words.
Event = collections.namedtuple("Event", "time text call words")

# Some frames in a row: the animation in the place of the player, or None, how often a frame comes, what is there in
# each frame and before the first one, the frame when the action changes each thing for the first time, the events with
# their frames, whether the last frame stays as long as the others, and how many of the last ones go on again and again
# while somebody talks.
Sequence = collections.namedtuple("Sequence", "actor every shown before first events stays again")


class Game(compare.Game):
    """The game of compare.py. While an action is recorded the time goes on as it does for a real player."""

    STEP = 10               # how many milliseconds a turn lasts then
    LINE = 6000             # and how many a line of text
    # The functions of the engine that take their time: what one sees meanwhile is not up to the action.
    STOPS = """playEnding playVideo showCloseUp showItem showItemStill takeItem waitCloseUpLine waitForLine
        waitForPlayerLine waitForPlayerState waitForPlayerStill waitHelpLine waitItemLine walkTo""".split()

    def __init__(self, program, folder):
        self.recording = None       # the action that is being recorded
        self.hidden = 0             # how many functions that do not belong to it are running
        self.actor = NOBODY         # what is in the place of the player, when an animation takes it
        self.heard = None, ""       # what the engine calls the sound that starts now, and some words
        super().__init__(program, folder)
        for name in self.STOPS:
            self.stop_before(self.names[name])

    def stop_before(self, address):
        block = self.blocks[address]

        def stop(registers):
            if self.seen_now():
                self.recording.stop()
            return block(registers)
        self.blocks[address] = stop

    def seen_now(self):
        """Whether what happens now belongs to an action that is being recorded."""
        return self.recording is not None and not self.hidden

    def caller(self):
        """The function that has called the one that takes the place of the original."""
        starts = self.program.function_starts
        return starts[bisect.bisect_right(starts, self.read(self.registers[4])) - 1]

    def float_argument(self, number):
        return struct.unpack("<f", struct.pack("<I", self.argument(number)))[0]

    # ----- the time

    def on_updateScreen(self):
        if self.recording is None:
            return super().on_updateScreen()
        if not self.hidden:
            self.recording.turn(self.caller())
        self.frames += 1
        self.draws = 0
        self.player.watch()
        self.ticks += self.STEP
        self.recording.time += self.STEP
        for place, every in self.timers.items():
            if self.recording.time % every == 0:
                self.memory[place] = 2
        if self.recording.time % 40 == 0:
            self.move_mouths()
        self.recorder.hide_room()
        return 0

    def library_GetTickCount(self):
        return self.ticks if self.recording else super().library_GetTickCount()

    def library_SND_Status(self):
        if self.recording and self.argument(0, 1) == VOICE and self.ticks < self.recording.line_over:
            return 4
        return super().library_SND_Status()

    def on_startLine(self):
        super().on_startLine()
        if self.recording:
            self.recording.line_over = self.ticks + self.LINE

    # ----- what one sees

    def note(self, kind, text):
        if self.recording is None:
            super().note(kind, text)
        elif not self.hidden and kind != "gesture":
            self.recording.happens(text, *self.heard if kind == "sound" else ())

    def show_frame(self, chunk, frame):
        if self.recording is None:
            super().show_frame(chunk, frame)

    def library_DrawFrame(self):
        if self.seen_now():
            self.recording.drawn.add(self.registers[1])
        return super().library_DrawFrame()

    def library_EraseFrame(self):
        if self.seen_now():
            self.recording.drawn.add(self.registers[1])
        super().library_EraseFrame()

    library_EraseLastFrame = library_EraseFrame

    def when_startPlayerAnimation(self):
        super().when_startPlayerAnimation()
        self.actor = NOBODY

    def on_drawPlayerAnimation(self):
        # Without an animation it only moves the picture that is there.
        self.actor = self.argument(0) or self.actor
        return super().on_drawPlayerAnimation()

    def library_ChangeAlpha(self):
        super().library_ChangeAlpha()
        layer = self.layer_at(self.registers[1])
        if self.seen_now() and layer is not None:
            self.recording.faded.add(layer)

    def library_Move(self):
        layer = self.layer_at(self.registers[1])
        if self.seen_now() and layer not in (None, PLAYER):
            self.recording.moved[layer] = round(self.float_argument(0)), round(self.float_argument(1))

    def on_setLight(self):
        super().on_setLight()
        if self.seen_now():
            self.recording.lit = True

    def layer_at(self, address):
        """The number of a layer of the room, or None."""
        number, inside = divmod(address - self.names["roomLayer"], self.program.structures["Layer"].size)
        return PLAYER if address == self.names["playerLayer"] else number if not inside and 0 <= number < 11 else None

    def look_of(self, animation):
        """How an animation is on its layer, or None when it cannot be seen."""
        if not self.read(animation + 0x28):
            return None
        return Look(self.archives.get(animation), self.read(animation + 0x1A, 2),
                    self.layer_at(self.read(animation + 0x24)), signed(self.read(animation + 0x1C)),
                    signed(self.read(animation + 0x20)))

    # ----- what one hears

    def library_SND_Reproducir(self):
        kind, number, loops = self.argument(0, 1), self.argument(2), self.argument(3)
        volume, longer = round(self.float_argument(10) * 100), signed(self.argument(11))
        words = [self.sound_name(number), "music" if kind == MUSIC else "at %.4g" % self.float_argument(5),
                 "up in %d ms" % longer if longer > 0 else ""]
        self.heard = "%s(%%s, %d%s)" % ("soundAt" if loops == 1 else "loopingSoundAt", number,
                                        ", %d" % volume if volume != 100 else ""), ", ".join(filter(None, words))
        return super().library_SND_Reproducir()

    def library_SND_ReproducirPasoAni(self):
        self.heard = "residentSoundAt(%%s, %d)" % self.argument(0, 1), "a step, at %.4g" % self.float_argument(2)
        super().library_SND_ReproducirPasoAni()

    def library_SND_Detener(self):
        kind = self.argument(0, 1)
        if self.seen_now() and kind != VOICE:
            self.silence(kind, True, "stops")
        super().library_SND_Detener()

    def library_SND_Fade(self):
        if self.seen_now():
            volume, longer = round(self.float_argument(3) * 100), signed(self.argument(4))
            self.silence(self.argument(0, 1), self.argument(5, 1), "goes down to %d%% in %d ms" % (volume, longer))
        self.hidden += 1            # it can call the one above
        super().library_SND_Fade()
        self.hidden -= 1

    def silence(self, kind, over, words):
        """A sound stops, or gets lower. The engine has a call only for the sounds."""
        name = {MUSIC: "the music", SOUND: "the sound", VOICE: "the voice"}.get(kind, "the background")
        call = "stopSoundAt(%s)" if kind == SOUND and over else None
        self.recording.happens("%s %s;" % (name, words), call, "" if words == "stops" else "it " + words)


# ----- recording


class Recording:
    """What an action shows: some parts, and between them the events and the functions that take their time."""

    def __init__(self, game, address):
        self.game, self.address = game, address
        self.wait = game.names["waitFor"]
        self.items, self.part = [], None
        self.talks_from = None      # the first frame where the player talks afterwards
        self.line_over = game.ticks + game.LINE if any(game.get(name, 1) for name in play.TALKING) else 0
        self.start()

    def start(self):
        """Every part starts in the moment when all the timers are due."""
        game = self.game
        self.drawn, self.faded, self.moved, self.lit = set(), set(), {}, False      # what has changed in this part
        self.time, self.before = 0, {ACTOR: self.actor_now()}
        self.before.update({animation: game.look_of(animation) for animation, chunk in game.archives.items()
                            if isinstance(chunk, int)})
        self.before.update({("alpha", layer): self.alpha_of(layer) for layer in range(11)})
        self.before[LIGHT] = self.light_now()
        for place in game.timers:
            game.memory[place] = 2

    def alpha_of(self, layer):
        game = self.game
        return game.read(game.names["roomLayer"] + layer * game.program.structures["Layer"].size + 0x17, 1)

    def light_now(self):
        """How much light there is, in hundredths."""
        return round(self.game.single(self.game.names["light"]) * 100)

    def actor_now(self):
        """The animation in the place of the player with its chunk and its frame, NOBODY, or None for the player."""
        game, actor = self.game, self.game.actor
        if not game.read(game.names["playerIsAnimation"], 1):
            return None
        if actor == NOBODY:
            return NOBODY
        # The original asks for some frames after the last one: then it leaves the one that is there.
        return actor, game.archives.get(actor), game.read(actor + 0x1A, 2)

    def look(self):
        """What the action has changed, as it is now."""
        now = {ACTOR: self.actor_now()}
        now.update({animation: self.game.look_of(animation) for animation in self.drawn})
        now.update({("alpha", layer): self.alpha_of(layer) for layer in self.faded})
        now.update({("place", layer): place for layer, place in self.moved.items()})
        if self.lit:
            now[LIGHT] = self.light_now()
        return now

    def turn(self, caller):
        """A function shows the screen."""
        if caller not in (self.address, self.wait):
            self.stop(caller)
            return
        if self.part is None:
            self.part = Part(self.before)
            # A sound that has just started goes with the first frame.
            while self.items and isinstance(self.items[-1], Event) and self.items[-1].call:
                self.part.events.insert(0, self.items.pop()._replace(time=0))
            self.items.append(self.part)
        self.part.turns.append((self.time, self.look()))
        self.part.talks = self.part.talks or self.game.ticks < self.line_over

    def happens(self, text, call=None, words=""):
        (self.part.events if self.part else self.items).append(Event(self.time, text, call, words))

    def stop(self, caller=None):
        """The action waits for something else, or for a function: the part is over."""
        self.line_over = 0
        if self.part:
            last = self.part.turns[-1][0]
            self.items += [event for event in self.part.events if event.time > last]
            self.part.events = [event for event in self.part.events if event.time <= last]
            self.part = None
        if caller and self.items[-1:] != [caller]:
            self.items.append(caller)
        self.start()


class Part:
    """Some turns that an action shows, one after the other."""

    def __init__(self, before):
        self.before = before        # what there was
        self.turns = []             # [(milliseconds, what there is)]
        self.events = []
        self.talks = False          # whether somebody talks meanwhile

    def filled(self):
        """The turns, where what the action has not changed yet is as it was before, and how it was."""
        known = sorted(set().union(*(shown for _, shown in self.turns)), key=str)
        start = {key: self.before.get(key) for key in known}
        return [(time, {**start, **shown}) for time, shown in self.turns], start

    def drawn_at(self, key):
        """When the action has changed something for the first time."""
        return next(time for time, shown in self.turns if key in shown)

    def sequences(self, every):
        """The sequences of a part: in each one the same animation is in the place of the player, or none."""
        turns, before = self.filled()
        if self.talks:
            # A line is as long as its voice: what stays still until its end is only waiting.
            while len(turns) > 1 and turns[-1][1] == turns[-2][1]:
                turns.pop()
        found = []                  # [(a sequence, when it starts, when it ends)]
        for _, group in itertools.groupby(turns, key=lambda one: actor_of(one[1])):
            run = list(group)
            actor = actor_of(run[0][1])
            changes = [number for number, (_, shown) in enumerate(run)
                       if shown != (run[number - 1][1] if number else before)]
            if actor == NOBODY and all(shown == {**before, ACTOR: NOBODY} for _, shown in run):
                changes = []        # the first frame has not come yet
            elif actor is None and changes:
                # Only the layers: what comes before the first change and after the last one is not of the animation.
                run = run[changes[0]:changes[-1] + 1] if len(run) * Game.STEP >= every / 2 else []
            if changes and run:
                start, end = run[0][0] // every * every, run[-1][0] + Game.STEP
                found.append((self.sample(run, every, before, start, end), start, end))
            before = run[-1][1] if run else before
        # What happens in a turn goes with the sequence that shows it, or with the one after it.
        for event in self.events if found else ():
            sequence, start, _ = next((one for one in found if event.time < one[2]), found[-1])
            number = (event.time - start) // sequence.every
            sequence.events.append((max(0, min(len(sequence.shown) - 1, number)), event))
        return [sequence for sequence, _, _ in found]

    def sample(self, run, every, before, start, end):
        """The sequence for some turns: what there is at each frame."""
        shown = []
        for _, group in itertools.groupby(run, key=lambda one: (one[0] - start) // every):
            # What lasts longer: between two loops there are things that last only one turn.
            group = [look for _, look in group]
            shown.append(max(reversed(group), key=group.count))
        while every < 80 and all(one == other for one, other in zip(shown[::2], shown[1::2])):
            # The faster of two timers moves nothing here.
            shown, every = shown[::2], every * 2
        stays, again = (end - start - 1) % every + 1 > every / 2, 0
        if self.talks:
            loops = [(length, first_of_loop(shown, length)) for length in range(2, len(shown) // 2)]
            again, first = min(((length, first) for length, first in loops if len(shown) - first >= 2 * length),
                               key=sum, default=(0, 0))
        if again:
            shown, stays = shown[:first + again], True
        first = {key: max(0, (self.drawn_at(key) - start) // every) for key in shown[0] if self.drawn_at(key) < end}
        return Sequence(actor_of(run[0][1]), every, shown, before, first, [], stays, again)


def actor_of(shown):
    """The animation in the place of the player: its place in memory and its chunk. None for the player."""
    return shown[ACTOR][:2] if isinstance(shown[ACTOR], tuple) else shown[ACTOR]


def first_of_loop(shown, length):
    """Where some frames start to be the same as the ones that come some frames later, up to the end."""
    first = len(shown) - length
    while first and shown[first - 1] == shown[first - 1 + length]:
        first -= 1
    return first


class Recorder:
    """Records the actions while somebody plays: the functions of the scenes that wait for their own animations."""

    TIMES = 15              # how many times an action is recorded, when something that it looks at is different
    SHOWS_RE = re.compile(r"\b(?:SetFrame|animate|animateLayer|ChangeAlpha|FillTexture|drawPlayerAnimation|setLight)\(")
    LONGEST = 6000          # how many turns an action can take

    def __init__(self, player, scenes):
        self.player, self.game, self.scenes, self.program = player, player.game, scenes, player.game.program
        self.game.recorder = self
        # {function: {what it was called with: two recordings, with different random numbers}}
        self.recordings = collections.defaultdict(dict)
        self.wait = self.game.native(self.game.names["waitFor"])
        self.rooms = {}             # {function of a room that goes on by itself: its original code}
        self.actions = {}           # {function: its original code}
        self.looks = {}             # {function: the variables that it names}
        self.replaced = set(self.game.blocks)
        screen = "call", "%08X" % self.game.names["updateScreen"]
        for address, method in scenes.methods.items():
            if (address not in self.replaced and self.SHOWS_RE.search(method.text)
                    and not method.name.startswith("enterRoom") and screen in self.code_of(address)):
                self.actions[address] = self.game.native(address)
                self.looks[address] = self.variables_of(address)
                self.game.blocks[address] = lambda registers, address=address: self.called(address)
        for address in self.actions:
            self.watch_setters(address)

    def code_of(self, address):
        """The instructions of a function."""
        return [self.program.instructions[one]
                for one in self.program.addresses_between(address, self.program.next_function(address))]

    def variables_of(self, address):
        """The variables of the scenes that a function names, with their sizes: [(address, size)]."""
        words = {int(word, 16) for _, operands in self.code_of(address)
                 for word in re.findall(r"\b01F[EF][0-9A-F]{4}(?=h)", operands)}
        return [(place, (self.scenes.sizes.variable(place) or BYTE).size) for place in sorted(words)]

    def watch_setters(self, action):
        """Write down when an action calls a function that sets the state of something."""
        for mnemonic, operands in self.code_of(action):
            if mnemonic != "call" or not lift.CODE_ADDRESS_RE.fullmatch(operands):
                continue
            method = self.scenes.methods.get(int(operands, 16))
            if method and method.name.startswith("set") and method.address not in self.replaced:
                self.replaced.add(method.address)
                self.game.blocks[method.address] = (
                    lambda registers, address=method.address, native=self.game.native(method.address):
                    self.set_state(address, native))

    def set_state(self, address, native):
        game = self.game
        if game.seen_now() and game.caller() == game.recording.address:
            game.recording.happens(self.words_of(address, self.arguments(address)) + ";")
        return native(game.registers)

    # ----- running

    def to_the_end(self, native):
        """Run a function that has just been called until it returns. Return where it goes back to."""
        game = self.game
        place = game.registers[4] - game.BASE >> 2
        back, game.words[place] = game.words[place], game.STOP
        try:
            game.run(native(game.registers))
        finally:
            game.words[place] = back
        return back

    def run_hidden(self, native):
        """The same, for a function that does not belong to the action that is being recorded."""
        self.game.hidden += 1
        try:
            return self.to_the_end(native)
        finally:
            self.game.hidden -= 1

    def hide_room(self):
        """What the room does by itself does not belong to the action."""
        for name in ("sceneAnimate", "sceneDraw"):
            address = self.game.read(self.game.names[name])
            if address and address not in self.rooms:
                self.rooms[address] = self.game.native(address)
                self.game.blocks[address] = lambda registers, address=address: (
                    self.run_hidden(self.rooms[address]) if self.game.recording else self.rooms[address](registers))

    def called(self, address):
        """The game calls an action: record it, when something is different from the other times."""
        game, player = self.game, self.player
        if game.seen_now():
            # An action calls another one, that has a recording of its own.
            game.recording.stop()
            game.recording.items.append(self.words_of(address, self.arguments(address)))
            back = self.run_hidden(self.actions[address])
            game.recording.start()
            return back
        if not game.recording and not player.alone and len(self.recordings[address]) < self.TIMES:
            situation = self.arguments(address), self.values(address)
            if situation not in self.recordings[address]:
                kept = player.turns, player.throws, player.limit, player.choices[:], game.actor
                before, found = game.keep(), []
                for seed in (0, 1):
                    game.random += seed * 7919
                    found.append(self.record(address))
                    game.put_back(before)
                    player.turns, player.throws, player.limit, player.choices[:], game.actor = kept
                self.recordings[address][situation] = found
        return self.actions[address](game.registers)

    def record(self, address):
        """Run an action once with the real time."""
        game, wait = self.game, self.game.names["waitFor"]
        self.player.limit = game.frames + self.LONGEST
        self.hide_room()
        replaced, game.blocks[wait] = game.blocks[wait], self.wait
        game.recording = recording = Recording(game, address)
        try:
            self.to_the_end(self.actions[address])
            recording.stop()
            recording.talks_from = self.see_talk()
        except (Endless, MachineError, play.Finished):
            recording.stop()        # what it has shown is good
        finally:
            game.recording, game.blocks[wait] = None, replaced
        return recording

    def see_talk(self):
        """The first frame where the player talks, when the action leaves an animation in that place, or None."""
        game, actor = self.game, self.game.actor
        if not isinstance(game.recording.actor_now(), tuple):
            return None
        game.start_talking()
        game.set(play.TALKING[0], 1, 1)
        game.write(actor + 0x2E, 0xFFFF, 2)
        game.recording.line_over = game.ticks + game.LINE
        game.call(game.read(game.names["updateLines"]), 1, 1, 1, 1, 1)
        frame = game.read(actor + 0x2E, 2)
        # 0 is what a state without a mouth of its own gives.
        return frame if frame not in (0, 0xFFFF) else None

    def record_rest(self):
        """Record the actions that the player has not met, each one in its room."""
        for address in self.actions:
            room = self.scenes.rooms[address]
            if not self.recordings[address] and room in self.player.rests:
                self.game.restore(self.player.rests[room])
                self.player.alone = False
                try:
                    self.game.call(address, *[0] * len(self.scenes.methods[address].parameters))
                except (Endless, MachineError, play.Finished):
                    pass
                self.player.alone = True

    # ----- what an action is called with

    def values(self, address):
        """The variables that an action looks at. The last one is the line that the player has chosen in a dialogue."""
        game = self.game
        chosen = game.get("optionOfRow[%d]" % game.get("chosenRow", 1), 1)
        return tuple(game.read(place, size) for place, size in self.looks[address]) + (
            (chosen,) if "chosenRow" in self.scenes.methods[address].text else ())

    def arguments(self, address):
        """The arguments of a function that has just been called."""
        sizes = self.scenes.sizes.in_function(address)[1]
        return tuple(self.game.argument(number, 4 if kind.endswith("*") else sizes.get(8 + 4 * number, 4))
                     for number, (kind, _) in enumerate(self.scenes.methods[address].parameters))

    def words_of(self, address, arguments):
        """The call of a function: "playTalkGesture402(1)"."""
        method = self.scenes.methods[address]
        words = ["&" + self.scenes.name_of(value, address) if kind.endswith("*") else str(signed(value))
                 for (kind, _), value in zip(method.parameters, arguments)]
        return "%s(%s)" % (method.name, ", ".join(words))


# ----- writing them for the engine


class Writer:
    """Writes the actions of a room as functions that the engine can use."""

    WIDTH = 120

    def __init__(self, out, recorder, rows):
        self.out, self.recorder, self.scenes = out, recorder, recorder.scenes
        # {(address, chunk) of an animation: (its row in the table of the layers, how many frames it has, its name)}
        self.rows = rows
        self.hooks = {}             # {what the engine has no name for: its number}

    def write_action(self, method):
        """Write what an action shows: once for every different way in which it goes."""
        recordings = self.recorder.recordings.get(method.address, {})
        # The animations that the action finds hidden, at least sometimes.
        self.unseen = {animation for found in recordings.values() for one in found for part in one.items
                       if isinstance(part, Part) for _, shown in part.turns for animation in shown
                       if part.before.get(animation) is None}
        told = {situation: self.tell(method, found[0]) for situation, found in recordings.items()}
        # Whether something in the sequences depends on random numbers: then one way is enough for each call.
        chance = any(self.tell(method, found[1])[0] != told[situation][0] for situation, found in recordings.items())
        ways, calls = collections.defaultdict(list), set()      # {the sequences: [(situation, what is around them)]}
        for situation, (sequences, around) in told.items():
            if sequences and not (chance and situation[0] in calls):
                ways[sequences].append((situation, around))
                calls.add(situation[0])
        ordered = sorted(ways.items(), key=lambda one: min(situation for situation, _ in one[1]))
        for number, (sequences, found) in enumerate(ordered):
            others = [situation for one, other in ordered if one != sequences for situation, _ in other]
            self.write_way(method.name + ("abcdefghijklmnop"[number] if len(ways) > 1 else ""),
                           self.label(method, [situation for situation, _ in found], others) +
                           ", where something changes by chance" * chance, sequences, [around for _, around in found])

    def write_way(self, name, label, sequences, arounds):
        for number, (title, seconds, body) in enumerate(sequences):
            before = self.tell_around([around[number] for around in arounds])
            part = ", part %d" % (number + 1) if len(sequences) > 1 else ""
            self.comment("%s%s: %s%s" % (label, part, seconds, ", after " + before if before else ""))
            self.out.write("static %s %s%s() {\n%s}\n\n" % (
                title, name, "_%d" % (number + 1) if len(sequences) > 1 else "", body))
        after = self.tell_around([around[-1] for around in arounds])
        if after:
            self.comment("Then %s." % after)
            self.out.write("\n")

    @staticmethod
    def tell_around(texts):
        """What there is before a sequence, when it is not always the same: "say(20, 0) or say(20, 1)"."""
        ways = list(dict.fromkeys(", ".join(one) for one in texts))
        return ("sometimes " if "" in ways and len(ways) > 1 else "") + " or ".join(filter(None, ways))

    def comment(self, text):
        self.out.write("".join("// %s\n" % line for line in textwrap.wrap(
            text, self.WIDTH - 3, break_long_words=False, break_on_hyphens=False)))

    def label(self, method, situations, others):
        """When an action goes in a way: "playTalkGesture402(1)"."""
        address, arguments = method.address, sorted({one for one, _ in situations})
        calls = " or ".join(self.recorder.words_of(address, one) for one in arguments)
        # The other ways of the same calls.
        others = [values for one, values in others if one in arguments]
        for number, (place, _) in enumerate(self.recorder.looks[address] if others else ()):
            mine = {values[number] for _, values in situations}
            name = self.scenes.name_of(place, address)
            # The frame of an animation counts only when the action goes on from there.
            line = next((line for line in method.text.split("\n") if name.partition(".")[0] + "." in line), "")
            if not any(values[number] in mine for values in others) and (
                    not name.endswith(".iFotogramaActual") or name in line):
                type_ = self.scenes.sizes.variable(place)
                if name in self.scenes.program.pointers:
                    mine = {"&" + self.scenes.name_of(value, address) for value in mine}
                elif type_ and type_.real:
                    mine = {"%g" % struct.unpack("<f", struct.pack("<I", value)) for value in mine}
                return "%s when %s is %s" % (calls, name, " or ".join(map(str, sorted(mine))))
        return calls + " sometimes" * bool(others)

    def tell(self, method, recording):
        """What an action shows: its sequences, as (class, seconds, body), and what there is around each of them."""
        sequences, around, every = [], [[]], self.period(method)
        for item in recording.items:
            if isinstance(item, Part):
                for sequence in item.sequences(every):
                    sequences.append(self.tell_sequence(sequence))
                    around.append([])
                continue
            if isinstance(item, Event):
                item = item.text.partition(";")[0]
            elif item in self.scenes.methods:
                # A function of the scene that shows the screen while it waits.
                item = self.scenes.methods[item].name + "()"
            if isinstance(item, str) and around[-1][-1:] != [item]:
                around[-1].append(item)
        if recording.talks_from is not None:
            around[-1].append("the player talks with the frames from %d" % recording.talks_from)
        return tuple(sequences), tuple(map(tuple, around))

    def period(self, method):
        """How many milliseconds a frame of an action lasts: it is in the timers that it looks at."""
        named = [time for name, time in play.Game.TIMERS.items() if re.search(r"\b%s\b" % name, method.text)]
        if "sceneTimers[" in method.text or "animate" in method.text:
            named.append(80)
        return math.gcd(*named) if named else 80

    # ----- a sequence

    def tell_sequence(self, sequence):
        """The class, how long it lasts and the body of the function that gives a sequence to the engine."""
        shown, every = sequence.shown, sequence.every
        self.columns = {key: [sequence.before.get(key)] + [one.get(key) for one in shown] for key in shown[0]}
        self.arrays, self.calls, self.notes = [], [], []
        layers = [key for key in self.columns if isinstance(key, int)]
        if isinstance(sequence.actor, tuple):
            title, frames = "ActionOverlaySpec", [frame for _, _, frame in self.columns[ACTOR][1:]]
        else:
            title, main = "AnimationFrameRange", self.find_main(layers)
            layers = [key for key in layers if key != main]
            frames = [one.frame for one in self.columns[main][1:]] if main else list(range(len(shown)))
            self.notes.append("The frames are the ones of layer %d, %s." % self.row_of(self.columns[main]) if main else
                              "No animation has these frames: they only tell when the calls come.")
            if sequence.actor == NOBODY:
                self.notes.append("The player cannot be seen.")
        steps = {other - one for one, other in itertools.pairwise(frames)}
        ascending = steps <= {1}
        if not ascending:
            self.arrays.append(("kFrames", frames))
        # The number of a frame for the engine: its place in the array, or the frame itself when there is no array.
        self.first = frames[0] if ascending else 0
        for key in layers:
            if key in sequence.first:
                self.tell_layer(key, sequence.first[key])
        for number, event in sequence.events:
            self.tell_event(number, event)
        for key in self.columns:
            if isinstance(key, tuple) and len(set(self.columns[key])) > 1:
                self.tell_effect(key)
        if title == "ActionOverlaySpec":
            count = self.rows[sequence.actor][1]
            start = "ActionOverlaySpec(%d, %d, " % (sequence.actor[1], count)
            if ascending:
                start += "%d)" % every
                start += ".startAt(%d)" % frames[0] if frames[0] else ""
                start += ".endAt(%d)" % (frames[-1] + 1) if frames[-1] + 1 < count else ""
            else:
                start += "kFrames, ARRAYSIZE(kFrames), %d)" % every
        else:
            start = "AnimationFrameRange(%s, %d)" % (
                "%d, %d" % (frames[0], frames[-1]) if ascending else "kFrames", every)
        if not sequence.stays:
            start += ".noFinalFrameDelay()"
        if sequence.again:
            self.notes.append("While somebody talks the last %d frames go on again and again." % sequence.again)
        body = "".join("\t// %s\n" % line for note in self.notes for line in textwrap.wrap(note, self.WIDTH - 7))
        body += "".join(self.tell_array(*one) for one in self.arrays)
        lines = [("\treturn " + start, "")]
        lines += [("\t\t." + call, words) for _, _, call, words in sorted(self.calls, key=lambda one: one[:2])]
        for number, (code, words) in enumerate(lines):
            body += code + ";" * (number == len(lines) - 1) + (" // " + words if words else "") + "\n"
        return title, "%.1f s" % ((len(shown) - (not sequence.stays)) * every / 1000), body

    def find_main(self, layers):
        """The animation that changes more, when the player is not in the sequence, or None."""
        def changes(key):
            return sum(one != other for one, other in itertools.pairwise(self.columns[key]))
        main = max(layers, key=changes, default=None)
        if main and all(self.columns[main][1:]) and len({one.chunk for one in self.columns[main][1:]}) == 1:
            return main
        return None

    def row_of(self, looks):
        """The row of an animation in the table of the layers, and its name."""
        animation = next(key for key, column in self.columns.items() if column is looks)
        row, _, name = self.rows[animation, next(one.chunk for one in reversed(looks) if one)]
        return row, name

    def tell_array(self, name, values):
        text = "\tstatic const byte %s[] = { %s };\n" % (name, ", ".join(map(str, values)))
        if len(text) + 3 <= self.WIDTH:
            return text
        lines = textwrap.wrap(", ".join(map(str, values)), self.WIDTH - 9)
        return "\tstatic const byte %s[] = {\n%s\t};\n" % (name, "".join("\t\t%s\n" % line for line in lines))

    def tell_event(self, number, event):
        """The call of the engine for an event, with some words."""
        frame = self.first + number
        if event.call:
            self.calls.append((number, 1, event.call % frame, event.words))
            return
        words = event.text.replace("; // ", ", ").rstrip(";")
        hook = self.hooks.setdefault(words, len(self.hooks) + 1)
        self.calls.append((number, 1, "hookAt(%d, %d)" % (frame, hook), words))

    def tell_layer(self, animation, first):
        """The calls for an animation on its layer, from the frame when the action draws it for the first time."""
        looks = self.columns[animation]             # how it was before, then how it is at each frame
        if not any(looks):
            return                                  # nobody has seen it
        row, name = self.row_of(looks)
        frames, now = [], None                      # [(when, the frame that comes)]
        for number, look in enumerate(looks[first + 1:], first):
            if (look is None) != (now is None) or number == first:
                if look is None or number > first or animation in self.unseen:
                    self.calls.append((number, 0, "layerVisibleAt(%d, %d, %s)" % (
                        self.first + number, row, "true" if look else "false"), name))
            if look and (now is None or look.frame != now.frame):
                frames.append((number, look.frame))
            now = look
        if len(frames) > 3:
            start, ends = frames[0][0], [number for number, _ in frames[1:]] + [frames[-1][0] + 1]
            values = [frame for (number, frame), end in zip(frames, ends) for _ in range(end - number)]
            array = next((one for one, others in self.arrays if others == values), None)
            if not array:
                array = "kLayer%d" % row
                self.arrays.append((array, values))
            place = ", %d" % (self.first + start) if self.first + start else ""
            self.calls.append((start, 0, "mappedLayerFrames(%d, %s, ARRAYSIZE(%s)%s)" % (
                row, array, array, place), name))
        else:
            self.calls += [(number, 0, "layerFrameAt(%d, %d, %d)" % (self.first + number, row, frame), name)
                           for number, frame in frames]
        there = [(number, one) for number, one in enumerate(looks[1:], self.first) if one]
        for (_, old), (number, new) in itertools.pairwise(there):
            if old.layer != new.layer:
                self.notes.append("In frame %d the original moves %s from its layer %d to its layer %d." % (
                    number, name, old.layer, new.layer))
        places = sorted({(one.x, one.y) for _, one in there} - {(0, 0)})
        if places:
            self.notes.append("%s is drawn at %s." % (name, ", ".join("(%d, %d)" % one for one in places)))

    def tell_effect(self, key):
        """Say how the light changes, or the alpha or the place of a layer: the engine has no call for it."""
        what, layer = key
        values = list(enumerate(self.columns[key][1:], self.first))
        if key == LIGHT:
            self.notes.append("The light, from 0 to 100: %s." % tell_values(values))
            return
        # The original changes a layer: here every animation has its own.
        found = [looks for one, looks in self.columns.items() if isinstance(one, int)
                 and any(look and look.layer == layer for look in looks[1:])]
        for looks in found:
            self.notes.append("The %s of layer %d, %s: %s." % (what, *self.row_of(looks), tell_values(
                [one for one, look in zip(values, looks[1:]) if look and look.layer == layer])))
        if not found:
            self.notes.append("The %s of layer %d of the original: %s." % (what, layer, tell_values(values)))


def tell_values(values):
    """Some values, as [(frame, value)], in a few words: "16 to 240 in frames 0 to 14, 255 in frames 15 to 42"."""
    pieces = []                     # [first frame, last frame, first value, last value]
    for number, value in values:
        if pieces and pieces[-1][1] == number - 1:
            start, stop, one, last = pieces[-1]
            grows = isinstance(value, int) and (stop == start or value - last == (last - one) / (stop - start))
            if value == last == one or grows:
                pieces[-1][1::2] = number, value
                continue
        pieces.append([number, number, value, value])
    return ", ".join("%s in frame%s" % (one if one == last else "%s to %s" % (one, last),
                                        " %d" % start if start == stop else "s %d to %d" % (start, stop))
                     for start, stop, one, last in pieces)


def write_actions(out, recorder, methods, rows):
    """Write the actions of a room."""
    writer = Writer(out, recorder, rows)
    for method in methods:
        writer.write_action(method)
