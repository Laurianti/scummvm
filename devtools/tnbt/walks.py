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

"""Let the player of the original walk, and write down every step, to compare them with the ones of the engine.

walks.py                                 30 walks in every room, in played/walks
walks.py 101 --count 200                 one room, with more walks: played/walks/room101.txt
walks.py 101 --walk 600 800 2 900 860    one walk, on the screen: from a point, facing right, to another point
walks.py 101 --with mine.txt             the first step that is different in each walk of the engine

The original plans a walk at once, from the first step to the last one: here its own code does it. A file has a line for
each walk, "walk x y facing frame x y facing steps", and then a line for each step: "x y facing frame height". A step
takes 80 ms. The directions go from 0, up, to 7, up left, and 255 is the one the player comes from. Lines with # are for
who reads. An engine that writes its steps in the same way for the same walks can be compared with --with.
"""

import argparse
import bisect
import concurrent.futures
import itertools
import os
import random
import struct
import sys

import files
import lift
import picture
import play
import tables
from machine import MachineError, signed

WALKS = os.path.join(play.PLAYED, "walks")
STEP = "gameEngine.Sprite."
COMES_FROM = 255                # the direction of a walk that ends as it comes
SIDES = 2, 6                    # at rest the player never faces these
CROSSINGS = 0x28000             # how long the first part of the routes is, with the points between the zones
# The frames of the player at rest, and in the middle of a walk or of a stop, where another click can find it.
FRAMES = (0,) * 12 + (1, 3, 6, 9, 11, 13, 14, 15, 16, 17, 18)


class Walker:
    """The player of the original in a room."""

    def __init__(self, folder, room, goal=None):
        if room not in files.walked_rooms(folder):
            raise MachineError("the player does not walk here")
        self.game, _, reason = picture.enter_room(folder, room, goal=goal)
        if not self.game:
            raise MachineError("nobody gets there. " + reason)
        game, names = self.game, self.game.names
        # play.py does without these: the routes of the room, and how long the steps of the player are.
        routes = files.read_chunk(folder, files.room_archive(room), files.ROUTES_CHUNK)
        for name, part in ("crossings", routes[:CROSSINGS]), ("paths", routes[CROSSINGS:]):
            game.memory[names[name] - game.BASE:names[name] - game.BASE + len(part)] = part
        archive, game.heap = game.heap, game.heap + 4
        game.call(names["openPlayerSprites"], room // 100, archive, this=names["player"])
        strides = names["strides"] + 8 * game.get("playerIsLiz", 1)
        self.strides = [game.read(strides + direction, 1) for direction in range(8)]
        for direction, stride in enumerate(self.strides):
            game.write(names["playerStrides"] + direction, stride, 1)

    def call(self, name, *arguments):
        game = self.game
        address = game.read(game.names[name]) if name.startswith("scene") else game.names[name]
        return game.call(address, *arguments, this=game.names["engine"])

    def zone(self, x, y):
        return self.call("mapValue", 0, x & 0xFFFF, y & 0xFFFF) & 0xFF

    def step(self, name):
        x, y, facing, frame, height = (self.game.get(STEP + name + "." + field, size) for field, size in
                                       (("x", 2), ("y", 2), ("direction", 1), ("pose", 1), ("height", 2)))
        return signed(x, 2), signed(y, 2), facing, frame, signed(height, 2)

    def walk(self, x, y, facing, frame, to_x, to_y, arrival):
        """The steps of a walk."""
        game = self.game
        here = {"x": (x, 2), "y": (y, 2), "direction": (facing, 1), "pose": (frame, 1), "zone": (self.zone(x, y), 1),
                "height": (self.call("sceneHeight", x, y) & 0xFFFF, 2)}
        for name in "camAct", "tablaCamino[0]":
            for field, (value, size) in here.items():
                game.set(STEP + name + "." + field, value, size)
        for name in "totalCamino", "contCamino", "totalCamino_backup":
            game.set(STEP + name, 0)
        self.call("sceneRoute", x, y, to_x, to_y, arrival, 0)
        return [self.step("tablaCamino[%d]" % number) for number in range(1, game.get(STEP + "totalCamino") + 1)]

    def points(self, dice):
        """Points where the player can stand, by chance."""
        game, runs = self.game, []
        # The room is a row of runs of pixels, each one with the number of its area. Map 0 gives the zones of the areas.
        zones, place = game.names["maps"] - game.BASE, 0
        for area, length in struct.iter_unpack("<HH", files.read_chunk(game.folder, *game.read_areas)):
            if game.memory[zones + area]:
                runs.append((place, length))
            place += length
        ends, width = list(itertools.accumulate(length for _, length in runs)), game.get("room")
        while runs:
            number = dice.randrange(ends[-1])
            run = bisect.bisect_right(ends, number)
            y, x = divmod(runs[run][0] + runs[run][1] - ends[run] + number, width)
            yield x, y


def choose_walks(walker, room, count):
    """Some walks, always the same ones for a room: long and short, from the rest or from the middle of another one."""
    dice = random.Random(room)
    points = walker.points(dice)
    for start, end in itertools.islice(zip(points, points), count):
        length = dice.randrange(10)
        if length < 2:
            near = start[0] + dice.randrange(-60, 61), start[1] + dice.randrange(-20, 21)
            end = near if walker.zone(*near) else end
        elif length == 2:
            end = start         # the player only turns to something
        frame, facing, arrival = dice.choice(FRAMES), dice.randrange(8), dice.choice((COMES_FROM, dice.randrange(8)))
        arrival = COMES_FROM if arrival in SIDES else arrival
        yield (*start, facing + (facing in SIDES and not frame), frame, *end, arrival)


def write_walks(out, walker, room, walks):
    print("# room %d. The steps of the player at full height, from up to up left: %s" % (
        room, " ".join(map(str, walker.strides))), file=out)
    for walk in walks:
        steps = walker.walk(*walk)
        print("walk", *walk, len(steps), file=out)
        for step in steps:
            print(*step, file=out)


def record_room(task):
    """Write the walks of a room in a file. Return what to say about it."""
    folder, room, goal, count, path = task
    try:
        walker = Walker(folder, room, goal)
        walks = list(choose_walks(walker, room, count))
        if not walks:
            return "room %d: the player does not walk here" % room
        with open(path, "w", encoding="utf-8", newline="\n") as out:
            write_walks(out, walker, room, walks)
    except MachineError as error:
        return "room %d: %s" % (room, error)
    return "%s: %d walks" % (path, len(walks))


def read_walks(path):
    """The walks of a file: {what the player has to do: its steps}."""
    walks, steps = {}, None
    with open(path, encoding="utf-8") as lines:
        for number, line in enumerate(lines, 1):
            words = line.split("#")[0].split()
            try:
                if words[:1] == ["walk"]:
                    steps = walks.setdefault(tuple(map(int, words[1:8])), [])
                elif words:
                    steps.append(tuple(map(int, words)))
            except (AttributeError, ValueError):
                sys.exit("%s:%d: this is neither a walk nor a step" % (path, number))
    return walks


def is_same(step, other):
    """Whether two steps are the same. A pixel can be rounded in another way, and the height can be left out."""
    return len(other) >= 4 and step[2:4] == other[2:4] and all(
        abs(step[index] - other[index]) <= 1 for index in (0, 1, 4) if index < len(other))


def compare_walks(theirs, ours):
    """Print the first step that is not the same in each walk."""
    same = 0
    for walk, steps in theirs.items():
        found = ours.get(walk)
        if found is None:
            print("walk %s: it is not in your file" % " ".join(map(str, walk)))
            continue
        wrong = next((number for number, (step, other) in enumerate(zip(steps, found)) if not is_same(step, other)),
                     min(len(steps), len(found)))
        if wrong == len(steps) == len(found):
            same += 1
            continue
        print("walk %s: step %d of %d is %s, yours is %s" % (
            " ".join(map(str, walk)), wrong + 1, len(steps), *(" ".join(map(str, one[wrong])) if wrong < len(one) else
                                                                "not there" for one in (steps, found))))
    print("%d of %d walks are the same" % (same, len(theirs)))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("room", nargs="?", type=int, help="the number of a room")
    parser.add_argument("--count", type=int, default=30, help="how many walks")
    parser.add_argument("--walk", type=int, nargs="+", metavar="NUMBER",
                        help="where the player starts and faces, where it goes and, if it matters, faces there")
    parser.add_argument("--with", dest="mine", metavar="FILE", help="the same walks as your engine does them")
    parser.add_argument("--after", type=int, metavar="GOAL", help="the story as play.py game has left it after a goal")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", default=WALKS, help="folder for the walks (played/walks)")
    args = parser.parse_args()
    files.check_game(args.game)
    program = lift.load_program(args.game)
    rooms = [room for room in (tables.scene_room(scene["name"]) for scene in lift.find_scenes(program))
             if room % 100 and room in program.rooms]
    if args.room and args.room not in rooms:
        parser.error("%d: there is no such room" % args.room)
    if (args.walk or args.mine) and not args.room:
        parser.error("say which room")
    path = os.path.join(args.output, "room%d.txt" % (args.room or 0))
    if args.walk:
        if len(args.walk) not in (5, 6):
            parser.error("--walk takes x, y, facing, then x, y and maybe facing")
        x, y, facing, to_x, to_y, arrival = (*args.walk, COMES_FROM)[:6]
        try:
            write_walks(sys.stdout, Walker(args.game, args.room, args.after), args.room,
                        [(x, y, facing, 0, to_x, to_y, arrival)])
        except MachineError as error:
            sys.exit("room %d: %s" % (args.room, error))
        return
    os.makedirs(args.output, exist_ok=True)
    if args.mine:
        if not os.path.exists(path):
            print(record_room((args.game, args.room, args.after, args.count, path)))
        compare_walks(read_walks(path), read_walks(args.mine))
        return
    tasks = [(args.game, room, args.after, args.count, os.path.join(args.output, "room%d.txt" % room))
             for room in ([args.room] if args.room else rooms)]
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        for text in pool.map(record_room, tasks):
            print(text)


if __name__ == "__main__":
    main()
