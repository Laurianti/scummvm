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

"""See what one hears in each room, by running the original: the noises in the background, the music, the sounds.

audio.py                 all the rooms, in played/audio.txt
audio.py 101 104 ...     some rooms, on the screen

Each chapter has two functions for this: one starts, stops or changes what is playing when the player comes into a room,
the other one starts a music after some silence, and a sound now and then. Here they run for every room. The sounds of
the steps come from the table that the chapter gives to the library.
"""

import argparse
import collections
import concurrent.futures
import io
import os
import re
import struct

import compare
import files
import lift
import play
from scenes import Function, Scenes


BACKGROUND, MUSIC, SOUND = 0, 1, 2          # what the library plays: the first two have channels that go on
# Where the chapters start. The rooms of chapter 5 from 510 on are a part of their own, with other sounds for the steps.
STARTS = 1000, 2000, 3000, 4000, 5000, 5111, 6000
SECOND_PART = 510
# Map 6 of a room tells the ground under the player. Each ground has three sounds for the steps, and one for the last.
ZONES, GROUNDS = 0, 6
MAP_SIZE = 0x10000
KINDS_OF_GROUND, STEPS = 8, 4

# What the library is asked to do. "what" is start, volume, fade, stop, leave (a music that will go on from there), or
# next (the music that comes when the channel has been silent for a while).
Asked = collections.namedtuple("Asked", "what kind channel number volume side", defaults=(None, None, None))
LEAVES = "fades out, to go on from there another time"


class Game(compare.Game):
    """The game of compare.py, that writes down what the library of the sounds is asked to do."""

    def __init__(self, program, folder):
        self.busy, self.asked = False, []       # whether all the channels are playing, and what has been asked
        self.steps = b""                        # the sounds of the steps
        super().__init__(program, folder)

    def number(self, place):
        """An argument that is a number with a point."""
        return round(struct.unpack("<f", struct.pack("<I", self.argument(place)))[0], 2)

    def ask(self, what, kind, **more):
        self.asked.append(Asked(what, kind, self.argument(kind != MUSIC or what not in ("leave", "next"), 1), **more))

    def library_SND_InicializarCapitulo(self):
        self.steps = bytes(self.read(self.argument(2) + place, 1) for place in range(KINDS_OF_GROUND * STEPS))

    def library_SND_Status(self):
        return 4 if self.busy else 2

    def library_SND_Reproducir(self):
        self.ask("start", self.argument(0, 1), number=self.argument(2), volume=self.number(10), side=self.number(5))

    def library_SND_SetVolumePan(self):
        # 2 leaves things as they are.
        volume, side = (None if one == 2 else one for one in (self.number(4), self.number(2)))
        self.ask("volume", self.argument(0, 1), volume=volume, side=side)

    def library_SND_Fade(self):
        self.ask("fade", self.argument(0, 1), volume=self.number(3))

    def library_SND_Detener(self):
        self.ask("stop", self.argument(0, 1))

    def library_SND_SavePosition(self):
        self.ask("leave", MUSIC)

    def library_SND_CheckAndPlay(self):
        self.ask("next", MUSIC, number=self.argument(1), volume=self.number(9), side=self.number(4))
        return self.argument(1)


class Player(compare.ChapterPlayer):
    """Starts a chapter, and stops as soon as the player can act."""

    def decide(self):
        raise play.Finished("the start of the chapter")


class Listener:
    """Runs the functions of a chapter for the sounds."""

    TRIES = 300         # how many times the function of the sounds that come now and then runs
    POSITION = 0x18     # where a channel keeps the point where its music goes on
    CHANNELS = 9

    def __init__(self, game, scenes, chapter):
        self.game, self.scenes, self.start = game, scenes, game.keep()
        self.enter, self.meanwhile = "updateRoomAudio%d00" % chapter, "playRandomSound%d00" % chapter
        self.walked = files.walked_rooms(game.folder)
        # The variables of the story that these functions look at: {place: numbers}.
        self.variables = collections.defaultdict(set)
        for address, method in scenes.methods.items():
            if re.match(r"(updateAmbience|updateMusic|playRandomSound)%d00" % chapter, method.name):
                for where, _, numbers in Function(scenes, method).compared:
                    if where(0) in game.watched:
                        self.variables[where(0)].update(number for number in numbers if 0 <= number < 256)

    def run(self, name, code, story, previous=0, busy=False, waiting=False):
        """What a function asks for in a room. "waiting" is for the music that stopped somewhere, and can go on."""
        game = self.game
        game.busy, game.asked = busy, []
        game.set(play.ROOM, code)
        game.set("previousRoom", previous)
        for channel in range(self.CHANNELS):
            game.write(game.music + channel * 60 + self.POSITION, 1000 if waiting else 0)
        for place in self.variables:
            game.write(place, story.get(place, 0), 1)
        game.memory[game.names["soundTimer"] - game.BASE] = 2
        game.call(self.scenes.named[name])
        return game.asked

    def listen(self, room, story):
        """What one hears in a room, with some values in the variables of the story: {channel: words}."""
        code, heard = room * 10, {}
        self.game.put_back(self.start)
        new, back, changed = (self.run(self.enter, code, story, busy=busy, waiting=waiting)
                              for busy, waiting in ((False, False), (False, True), (True, True)))
        leaving = self.run(self.enter, 0, story, previous=code, busy=True)
        later = [one for busy in (False, True) for _ in range(self.TRIES)
                 for one in self.run(self.meanwhile, code, story, busy=busy) if one.what in ("start", "next")]
        for kind, word in ((BACKGROUND, "background"), (MUSIC, "music")):
            for channel in range(self.CHANNELS):
                parts = self.tell_channel(*([one for one in asked if one[1:3] == (kind, channel)]
                                            for asked in (new, back, changed, later, leaving)))
                if parts:
                    heard["%s %d" % (word, channel)] = "; ".join(parts)
        sounds = [one for one in later if one.kind == SOUND]
        if sounds:
            heard["now and then"] = self.tell_numbers(sounds)
        return heard

    def tell_steps(self, room):
        """The sounds of the steps on each ground of a room: they are in the archive of all the chapters."""
        folder, archive = self.game.folder, files.room_archive(room)
        if room not in self.walked:
            return
        areas, maps = (files.read_chunk(folder, archive, files.AREAS_CHUNK + number) for number in range(2))
        grounds = {maps[GROUNDS * MAP_SIZE + area] for area, _ in struct.iter_unpack("<HH", areas)
                   if maps[ZONES * MAP_SIZE + area]}
        names = [entry[0] for entry in files.load_named(files.game_file(folder, "Resource", "RESOURCE.S00"))]
        for ground in sorted(grounds):
            place = STEPS * (ground if ground < KINDS_OF_GROUND else 0)
            sounds = ["%d%s" % (number, " (%s)" % names[number] if names[number] else "")
                      for number in self.game.steps[place:place + STEPS]]
            yield "steps on %d" % ground, "%s, %s or %s, and %s for the last one" % tuple(sounds)

    def tell_channel(self, new, back, changed, later, leaving):
        """What happens to a channel, in words."""
        started, again = ([one for one in asked if one.what == "start"] for asked in (new, back))
        parts = [self.tell_numbers(started)] if started else []
        if later:
            silence = "after a silence, " if later[0].what == "next" else ""
            parts.append(silence + self.tell_numbers(later))
        if again and not started:
            parts.append("goes on from where it had stopped, volume %g" % again[-1].volume)
        if changed and changed[-1].what != "start":
            last = changed[-1]
            loud = ", ".join((["volume %g" % last.volume] if last.volume is not None else []) + self.tell_side(last))
            what = {"volume": loud, "fade": "fades out", "stop": "stops", "leave": LEAVES}[last.what]
            if what and not any(part.endswith(what) for part in parts):
                parts.append("if it is playing: " + what)
        if any(one.what == "leave" for one in leaving):
            parts.append("when the player leaves: " + LEAVES)
        return parts

    def tell_numbers(self, asked):
        """The numbers of some sounds, with their names, and how loud they are."""
        names = {one.number: self.game.sound_name(one.number) for one in asked}
        volumes = sorted({one.volume for one in asked})
        numbers = ["%d%s" % (number, " (%s)" % name if name else "") for number, name in sorted(names.items())]
        loud = "volume " + " to ".join("%g" % one for one in sorted({volumes[0], volumes[-1]}))
        side = self.tell_side(asked[0]) if len({one.side for one in asked}) == 1 else []
        return ", ".join([" or ".join([", ".join(numbers[:-1])] * (len(numbers) > 1) + numbers[-1:]), loud] + side)

    @staticmethod
    def tell_side(one):
        """Where a sound comes from, when it is not from the middle: 0 is the left, 1 the right."""
        return ["side %g" % one.side] if one.side not in (None, 0.5) else []

    def write_room(self, out, room):
        usual, told = self.listen(room, {}), set()
        out.write("room %d\n" % room)
        for channel, what in (usual or {"nothing": ""}).items():
            out.write(("    %-13s %s" % (channel, what)).rstrip() + "\n")
        for steps in self.tell_steps(room):
            out.write("    %-13s %s\n" % steps)
        for place, numbers in sorted(self.variables.items()):
            for value in sorted(numbers - {0}):
                heard = self.listen(room, {place: value})
                different = tuple((channel, heard.get(channel, "nothing")) for channel in {**usual, **heard}
                                  if heard.get(channel) != usual.get(channel))
                if different and (place, different) not in told:
                    told.add((place, different))
                    out.write("  when %s is %d\n" % (self.game.story_name(place), value))
                    for channel, what in different:
                        out.write("    %-13s %s\n" % (channel, what))
        out.write("\n")


def hear_chapter(task):
    """What one hears in the rooms of a chapter: {room: text}. It runs in a process of its own."""
    folder, start, rooms = task
    chapter = start // 1000
    game = Game(lift.load_program(folder), folder)
    Player(game, (chapter,)).play(start)
    scenes, found = Scenes(game, compare.SCENES, compare.DRAFTS), {}
    listener = Listener(game, scenes, chapter)
    for room in sorted(set(scenes.rooms.values())):
        if room // 100 != chapter or (room >= SECOND_PART) != (start // 10 >= SECOND_PART):
            continue
        if "drawRoom%d" % room in scenes.named and (not rooms or room in rooms):
            out = io.StringIO()
            listener.write_room(out, room)
            found[room] = out.getvalue()
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("rooms", nargs="*", type=int, help="numbers of rooms (all of them when nothing is said)")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", default=os.path.join(play.PLAYED, "audio.txt"),
                        help="the file to write, when no room is named (played/audio.txt)")
    args = parser.parse_args()
    files.check_game(args.game)
    compare.check_folders()
    starts = [start for start in STARTS if not args.rooms or start // 1000 in {room // 100 for room in args.rooms}]
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        found = {}
        for part in pool.map(hear_chapter, [(args.game, start, args.rooms) for start in starts]):
            found.update(part)
    text = "".join(text for _, text in sorted(found.items()))
    if args.rooms:
        print(text, end="")
        return
    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
    with open(args.output, "w", encoding="utf-8", newline="\n") as out:
        out.write(text)


if __name__ == "__main__":
    main()
