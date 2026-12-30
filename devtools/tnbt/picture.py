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

"""Draw a room as the original does: the background, the animations of each layer, and the player.

picture.py                          every room at the start of its chapter, in played/pictures
picture.py 104                      one room, by the way in 1: played/pictures/room104.png
picture.py 1043 kTookKey104=1       by the way in 3, with this value in the story
picture.py 104 --after 2            with the story as it is after goal 2
picture.py 104 --at 600 800 2       with the player at this point, facing right
picture.py 104 --with mine.png      where a screenshot of the engine is different
picture.py useLampWithDoor101       a film of an action: played/pictures/useLampWithDoor101.png

The original says what is on each layer and where the player is, with its size, its light and what hides it. The pixels
come from the archives. The room is as it is when the player can act there, or at once where nobody can. The film of an
action is a PNG picture that moves, for a browser. It shows the action as it goes when one tries everything in its
chapter, with the times of the original.
"""

import argparse
import array
import collections
import concurrent.futures
import functools
import itertools
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib

import actions
import compare
import files
import lift
import play
import tables
from machine import signed
from scenes import Scenes


PICTURES = os.path.join(play.PLAYED, "pictures")
SCREEN = 1920, 1080
FEET = 541, 890             # the point of the pictures of the player that goes where the player is
TALL = 1080                 # how tall they are
SHADOW = 160                # how dark the shadow of the player can be, out of 255
# Each program rounds the colours in its own way: smaller differences do not count.
SAME = 8
CELL = 40                   # the differences are put together in squares of these pixels
# Windows reads the backgrounds, that are JPEG pictures, and the screenshots.
READ_PICTURE = """Add-Type -AssemblyName System.Drawing
$picture = [System.Drawing.Bitmap]::new('%s')
$area = [System.Drawing.Rectangle]::new(0, 0, $picture.Width, $picture.Height)
$bits = $picture.LockBits($area, 'ReadOnly', 'Format32bppArgb')
$bytes = [byte[]]::new($bits.Stride * $picture.Height)
[System.Runtime.InteropServices.Marshal]::Copy($bits.Scan0, $bytes, 0, $bytes.Length)
[System.IO.File]::WriteAllBytes('%s', $bytes)
"$($picture.Width) $($picture.Height)\""""


# How a room looks. The layers are [(its picture or None, its drawings)], where a picture is (archive, chunk), and a
# drawing is an animation that is there: (archive, chunk, frame, left, top, alpha). The player comes after one of the
# layers: it is a drawing, a Player, or None. The light is for the whole room.
Look = collections.namedtuple("Look", "layers order player light")

# The player: the archive and the chunk of its pictures, its direction, where it is, how tall it is, how much it leans,
# the light on each corner, the colour of the shadow and how dark it is, and the chunks that hide a part of it.
Player = collections.namedtuple("Player", "archive bank direction x y height tilt corners shadow masks")


class Game(actions.Game):
    """The game of actions.py, that keeps in mind how the layers are shown."""

    KEPT = "alphas moves gesture character masks sources images last_read painted".split()

    def __init__(self, program, folder):
        self.alphas, self.moves = {}, {}        # {address of a layer: how much one sees it}, {the same: how far it is}
        self.gesture = 0                        # the last animation that was in the place of the player
        self.character = None                   # the chapter and the numbers of the sprites of the player
        self.masks = {}                         # {number of an alpha layer: (archive, chunk)}
        self.sources, self.images = {}, {}      # {address of an animation, or of a layer: (archive, chunk)}
        self.last_read = None                   # the last (archive, chunk) that was read
        # {address of a layer: what stays under the next frames: ((animation, frame, left, top), ...)}
        self.painted = {}
        self.paints = False                     # while a new frame takes the place of the last one
        super().__init__(program, folder)

    def layers_now(self):
        return [value.copy() if isinstance(value, dict) else value for value in map(self.__getattribute__, self.KEPT)]

    def put_layers(self, values):
        for name, value in zip(self.KEPT, values):
            setattr(self, name, value.copy() if isinstance(value, dict) else value)

    def snapshot(self):
        return super().snapshot(), self.layers_now()

    def restore(self, snapshot):
        super().restore(snapshot[0])
        self.put_layers(snapshot[1])

    def keep(self):
        return super().keep(), self.layers_now()

    def put_back(self, state):
        super().put_back(state[0])
        self.put_layers(state[1])

    def number(self, place):
        """An argument that is a number with a point."""
        return struct.unpack("<f", struct.pack("<I", self.argument(place)))[0]

    def on_loadPlayerSprites(self):
        chapter, character, variant = (self.argument(number, 1) for number in range(3))
        # Room 108 asks for some that are not in the archive: then the player keeps the ones it had.
        if character * 2 + variant in files.sprite_banks(files.find_archive(self.folder, "RESOURCE.SP%d" % chapter)):
            self.character = chapter, character, variant
        super().on_loadPlayerSprites()

    def on_loadAnimation(self):
        self.sources[self.argument(3)] = self.archives[self.registers[1]], self.argument(0, 1)
        return super().on_loadAnimation()

    def on_readChunk(self):
        self.last_read = self.archives[self.registers[1]], self.argument(0, 1)
        return super().on_readChunk()

    def library_LoadImage2LayerFromFileInMemory(self):
        self.images[self.registers[1]] = self.last_read
        return 0

    def library_FillTexture(self):
        """A layer gets empty: also the picture that filled it goes away."""
        self.images.pop(self.registers[1], None)
        self.painted.pop(self.registers[1], None)
        return super().library_FillTexture()

    def library_DrawFrame(self):
        """An animation can also paint more frames, one over the other."""
        this, layer = self.registers[1], self.argument(0)
        if self.read(this + 0x2C, 1) and not self.argument(1, 1) and self.read(this + 0x28) and (
                self.read(this + 0x24) == layer):
            self.painted[layer] = *self.painted.get(layer, ()), (
                this, self.read(this + 0x1A, 2), signed(self.read(this + 0x1C)), signed(self.read(this + 0x20)))
        self.paints = True
        super().library_DrawFrame()
        self.paints = False
        return 0

    def library_EraseFrame(self):
        """The last frame goes away, or one of the others."""
        this, layer, frame = self.registers[1], self.argument(0), self.argument(1, 2)
        under = self.painted.get(layer, ())
        left = tuple(one for one in under if one[:2] != (this, frame))
        if self.paints or len(left) == len(under):
            super().library_EraseFrame()
        else:
            self.painted[layer] = left

    def on_loadAlphaLayer(self):
        chunk, number = self.argument(1), self.argument(2)
        self.masks[number] = self.archives[self.argument(0)], chunk
        self.write(self.names["playerMask"] + number * self.program.structures["Layer"].size + 0x14, 1, 1)

    def library_CreateLayer(self):
        layer = self.argument(0)
        if layer == self.names["roomLayer"]:
            self.masks = {}
        for kept in self.alphas, self.moves, self.images, self.painted:
            kept.pop(layer, None)
        self.write(layer + 0x14, 1, 1)
        return super().library_CreateLayer()

    def library_ChangeAlpha(self):
        super().library_ChangeAlpha()
        self.alphas[self.registers[1]] = self.argument(0, 1)

    def library_Move(self):
        super().library_Move()
        self.moves[self.registers[1]] = int(self.number(0)), int(self.number(1))

    def on_drawPlayerAnimation(self):
        self.gesture = self.argument(0)
        return super().on_drawPlayerAnimation()


class Viewer(play.Visitor):
    """Goes into a room, and stops when the player can act there or, when it must be at once, as soon as one sees it."""

    def __init__(self, game, code, story, items, at_once=False):
        super().__init__(game, code, story, items, [])
        self.at_once, self.drawn = at_once, False

    def is_there(self):
        """Whether what is on the layers comes from the archive of the room."""
        archive = files.room_archive(self.code // 10)
        return self.room() == self.code // 10 and any(name == archive for name, _ in self.game.images.values())

    def decide(self):
        # When a scene waits for the first click, it has not drawn yet all that moves in the room.
        if self.entries and not self.drawn and self.room() == self.code // 10:
            self.drawn = True
        else:
            super().decide()

    def look_around(self):
        if self.at_once and self.is_there():
            raise play.Finished("the room is on the screen")
        super().look_around()


class Canvas:
    """The picture, a list of RGBA pixels: everything goes over what is already there."""

    def __init__(self, width, height, pixels):
        self.width, self.height, self.pixels = width, height, pixels

    def draw_spans(self, data, position, count, left, top, alpha=255):
        """Draw a frame of an animation. See files.draw_spans()."""
        width, pixels = self.width, self.pixels
        for _ in range(count):
            x, y, mode, length = struct.unpack_from("<HHBH", data, position)
            position += 7
            x, y, size = x + left, y + top, files.SPAN_BYTES[mode]
            first, last = max(0, -x), min(length, width - x)
            if first < last and 0 <= y < self.height:
                at, here = (y * width + x + first) * 4, position + first * size
                if mode == 6 and alpha == 255:
                    for channel in range(3):
                        pixels[at + channel:at + 4 * (last - first):4] = data[
                            here + 2 - channel:position + last * size:3]
                else:
                    for place in range(here, position + last * size, size):
                        strength = data[place + 3] * alpha // 255 if mode == 7 else alpha
                        if strength:
                            self.blend(at, data[place + 2], data[place + 1], data[place], strength)
                        at += 4
            position += length * size

    def blend(self, at, red, green, blue, alpha):
        pixels = self.pixels
        for place, colour in enumerate((red, green, blue), at):
            pixels[place] += (colour - pixels[place]) * alpha // 255

    def darken(self, light):
        """The light of the whole room, from 0 to 1."""
        self.pixels[:] = self.pixels.translate(bytes(min(255, int(value * light)) for value in range(256)))
        self.pixels[3::4] = b"\xff" * (self.width * self.height)

    def part(self, left, top, width, height):
        width, height = min(width, self.width), min(height, self.height)
        # A scene can change its background for one that is as large as the screen.
        left, top = min(left, self.width - width), min(top, self.height - height)
        return Canvas(width, height, bytearray(b"".join(
            self.pixels[at:at + width * 4]
            for at in range((top * self.width + left) * 4, ((top + height) * self.width + left) * 4, self.width * 4))))

    def write(self, path):
        size = self.width * 4
        files.write_png(path, self.width, self.height,
                        [bytes(self.pixels[at:at + size]) for at in range(0, len(self.pixels), size)])


def read_file(path):
    """A picture of any kind that Windows knows, as a Canvas."""
    with tempfile.TemporaryDirectory() as work:
        target = os.path.join(work, "pixels")
        paths = tuple(os.path.abspath(one).replace("'", "''") for one in (path, target))
        done = subprocess.run(["powershell", "-NoProfile", "-Command", READ_PICTURE % paths],
                              capture_output=True, text=True)
        if done.returncode or not os.path.exists(target):
            sys.exit("Windows could not read a picture:\n" + done.stderr)
        width, height = map(int, done.stdout.split())
        with open(target, "rb") as pixels:
            pixels = bytearray(pixels.read())
    pixels[0::4], pixels[2::4] = pixels[2::4], pixels[0::4]         # it was blue, green, red
    return Canvas(width, height, pixels)


@functools.lru_cache(4)
def read_picture(folder, archive, chunk):
    """A JPEG picture of an archive, that fills a layer, as a Canvas."""
    with tempfile.TemporaryDirectory() as work:
        source = os.path.join(work, "picture.jpg")
        with open(source, "wb") as out:
            out.write(files.read_chunk(folder, archive, chunk))
        return read_file(source)


@functools.lru_cache(64)
def read_chunk(folder, archive, chunk):
    return files.read_chunk(folder, archive, chunk)


# ----- what there is to draw


class Room:
    """A room of the original, at the point where the game is now."""

    def __init__(self, game):
        self.game = game
        self.lights = game.program.rooms.get(game.room(), {}).get("lights", [])
        self.seen = {}              # {a point: what light_at() has said}
        self.layers = [game.names["roomLayer"] + number * game.program.structures["Layer"].size
                       for number in range(game.get("roomLayers", 1) + 1)]

    def call(self, name, *arguments):
        """Run a function of the engine, or the one of the scene that a variable points to."""
        address = self.game.names[name]
        if name.startswith("scene"):
            address = self.game.read(address)
        return self.game.call(address, *arguments, this=self.game.names["engine"]) if address else None

    def place_player(self, x, y, facing):
        """Fill in what the original keeps about the player, that play.py does without: zone, height and leaning."""
        game, player = self.game, "gameEngine.Sprite.camAct."
        for field, value, size in (("x", x, 2), ("y", y, 2), ("direction", facing, 1), ("pose", 0, 1),
                                   ("zone", self.call("mapValue", 0, x, y), 1),
                                   ("height", self.call("sceneHeight", x, y), 2)):
            game.set(player + field, value & (1 << 8 * size) - 1, size)
        self.call("sceneTilt", x, y)
        self.tilt = game.floats.pop()
        step = game.names["gameEngine.Sprite.camAct"] - game.BASE
        self.step = struct.unpack("<5I", bytes(game.memory[step:step + 17]) + bytes(3))
        for name, *more in ("scenePlayerLayer", game.names["playerLayer"]), ("sceneMasks",):
            self.call(name, *self.step, *more)
        # What is on the screen, and the layers of room 203 that go along with it.
        corner = game.heap
        game.heap += 8
        game.call(game.names["scrollFor"], *self.step, corner, corner + 4, this=game.names["room"])
        self.corner = game.read(corner, 2), game.read(corner + 4, 2)
        self.call("sceneScroll", *self.corner)

    def place_player_again(self):
        """The player is where the game has left it."""
        player = "gameEngine.Sprite.camAct."
        place = [self.game.get(player + field, size) for field, size in (("x", 2), ("y", 2), ("direction", 1))]
        self.place_player(*place)
        return place

    def look(self):
        """How the room looks now."""
        game, layers = self.game, []
        for layer in self.layers:
            drawings = [self.drawing(animation, layer) for animation in game.sources
                        if game.read(animation + 0x24) == layer and game.read(animation + 0x28)]
            drawings = [self.drawing(animation, layer, *more) for animation, *more in game.painted.get(layer, ())
                        if animation in game.sources] + drawings
            layers.append((game.images.get(layer), tuple(drawings)) if game.read(layer + 0x14, 1) else (None, ()))
        player = None
        if game.character and game.alphas.get(game.names["playerLayer"], 255):
            player = self.player_now()
        return Look(tuple(layers), game.read(game.names["playerLayer"] + 0x16, 1), player,
                    game.single(game.names["light"]))

    def drawing(self, animation, layer=None, *painted):
        """What there is to draw for an animation: the frame, and where it is."""
        game = self.game
        left, top = game.moves.get(layer, (0, 0))
        frame, x, y = painted or (game.read(animation + 0x1A, 2), signed(game.read(animation + 0x1C)),
                                  signed(game.read(animation + 0x20)))
        return (*game.sources[animation], frame, left + x, top + y, game.alphas.get(layer, 255))

    def player_now(self):
        game = self.game
        x, y, height = (game.get("gameEngine.Sprite.camAct." + field) for field in ("x", "y", "height"))
        # In some rooms nobody walks: there the player is only an animation of the room, if there is one.
        archive = game.images.get(self.layers[0], (None,))[0]
        stands = not (x or y) and game.sources.get(game.gesture, (None,))[0] == archive
        if game.read(game.names["playerIsAnimation"], 1) or stands:
            return self.drawing(game.gesture) if game.gesture in game.sources else None
        chapter, character, variant = game.character
        bank = (character * 2 + variant) * files.SPRITE_BANK
        return Player("RESOURCE.SP%d" % chapter, bank, game.get("gameEngine.Sprite.camAct.direction", 1), x, y, height,
                      self.tilt, *(self.seen.get((x, y)) or self.light_at(x, y)), self.masks())

    def light_at(self, x, y):
        """The light on the player: how strong red, green and blue are on each corner; the colour of the shadow, and how
        dark it is. Maps 2 to 5 tell which one of each group of lights there is at a point."""
        here = [lights.get(self.call("mapValue", group + 2, x, y) & 0xFF, (0,) * 16)
                for group, lights in enumerate(self.lights)]
        corners = tuple(tuple(math.prod(light[corner * 3 + channel] / 255 for light in here if any(light[:12]))
                              for corner in range(4)) for channel in range(3))
        shadows = [light[12:] for light in here[1:] if any(light[:12])] or [(0, 0, 0, 0)]
        *colour, strength = (sum(one) / len(shadows) for one in zip(*shadows))
        # files.draw_spans() has already made the shadow half as dark.
        self.seen[x, y] = corners, (*map(int, colour), strength / 100 * SHADOW / 255 * 2)
        return self.seen[x, y]

    def masks(self):
        """The chunks that hide the player where something is in front."""
        game = self.game
        return tuple(source for number, source in game.masks.items() if game.read(
            game.names["playerMask"] + number * game.program.structures["Layer"].size + 0x14, 1))


# ----- drawing


def draw(folder, look):
    """A room as it looks, as a Canvas."""
    canvas = Canvas(*SCREEN, bytearray(b"\0\0\0\xff" * (SCREEN[0] * SCREEN[1])))
    for number, (picture, drawings) in enumerate(look.layers):
        if picture:
            canvas = read_picture(folder, *picture)
            canvas = Canvas(canvas.width, canvas.height, canvas.pixels[:])
        for drawing in drawings:
            draw_animation(folder, canvas, *drawing)
        if number == look.order and look.player:
            if isinstance(look.player, Player):
                draw_player(folder, canvas, look.player)
            else:
                draw_animation(folder, canvas, *look.player)
    if look.light != 1:
        canvas.darken(look.light)
    return canvas


def draw_animation(folder, canvas, archive, chunk, frame, left, top, alpha):
    data = read_chunk(folder, archive, chunk)
    start, count = struct.unpack_from("<I8xH", data, 2 + 14 * frame)
    canvas.draw_spans(data, start, count, left, top, alpha)


def draw_player(folder, canvas, player):
    body, shadow, (left, top, wide, tall) = read_sprite(folder, player.archive, player.bank, player.direction)
    *colour, strength = player.shadow
    x, y, scale = player.x, player.y, player.height / 1000
    masks = [read_chunk(folder, *source)[128:] for source in player.masks]          # one byte for each pixel
    # The feet stay in their place when the player leans.
    lean = math.tan(player.tilt)
    for line in range(max(0, int(y + (top - FEET[1]) * scale)),
                      min(canvas.height, int(y + (top + tall - FEET[1]) * scale) + 1) if scale else 0):
        across = (line + 0.5 - y) / scale + FEET[1] - 0.5
        shift = FEET[0] - lean * (FEET[1] - across)
        for column in range(max(0, int(x + (left - shift) * scale)),
                            min(canvas.width, int(x + (left + wide - shift) * scale) + 1)):
            place = (column + 0.5 - x) / scale + shift - 0.5
            at = line * canvas.width + column
            seen = 255
            for mask in masks:
                seen = seen * (255 - mask[at]) // 255
            if not seen:
                continue
            *_, dark = sample(shadow, wide, tall, place - left, across - top)
            if dark:
                canvas.blend(at * 4, *colour, int(dark * strength) * seen // 255)
            *pixel, alpha = sample(body, wide, tall, place - left, across - top)
            if alpha:
                # The light goes from a corner of the picture of the player to the others.
                side, down = place / TALL, across / TALL
                lit = [min(255, int(value * ((one[0] * (1 - side) + one[1] * side) * (1 - down)
                                             + (one[2] * (1 - side) + one[3] * side) * down)))
                       for value, one in zip(pixel, player.corners)]
                canvas.blend(at * 4, *lit, int(alpha) * seen // 255)


@functools.lru_cache(8)
def read_sprite(folder, archive, bank, direction):
    """The body and the shadow of the player as RGBA pixels, and their rectangle: left, top, width and height."""
    start, body, shadow, *edges = struct.unpack_from(
        "<11I", read_chunk(folder, archive, bank), direction * files.SPRITE_FRAMES * files.SPRITE_FRAME)
    data = read_chunk(folder, archive, bank + 1 + direction)
    left, top = min(edges[0], edges[4]), min(edges[1], edges[5])
    wide, tall = max(edges[2], edges[6]) - left + 1, max(edges[3], edges[7]) - top + 1
    pictures = bytearray(wide * tall * 4), bytearray(wide * tall * 4)
    for picture, count in zip(pictures, (body, shadow)):
        start = files.draw_spans(data, start, count, picture, wide, left, top)
    return *pictures, (left, top, wide, tall)


def sample(pixels, width, height, x, y):
    """The colour of a picture between four of its pixels."""
    left, top = math.floor(x), math.floor(y)
    across, down = x - left, y - top
    result = [0.0] * 4
    for line, part in ((top, 1 - down), (top + 1, down)):
        for column, share in ((left, 1 - across), (left + 1, across)):
            if 0 <= line < height and 0 <= column < width and part * share:
                at = (line * width + column) * 4
                if pixels[at + 3]:
                    for channel in range(4):
                        result[channel] += pixels[at + channel] * part * share
    return result


def enter_room(folder, code, story=(), goal=None):
    """Go into a room, by a way in or by the first one that gets there: (game, way in, why it could not).

    The game is None when nobody gets there."""
    program, reason = lift.load_program(folder), ""
    # Some ways in only lead somewhere else, and in some rooms there is nothing to do.
    codes = [code] if code > 999 else [code * 10 + way for way in (1, 0, 2, 3, 4, 5, 6, 7, 8)]
    room = program.rooms.get(codes[0] // 10, {})
    for at_once, way in [(False, one) for one in codes if room.get("objects")] + [(True, one) for one in codes]:
        game = Game(program, folder)
        start, way, usual, items = play.prepare_visit(game, way, list(story), goal)
        viewer = Viewer(game, way, usual, items, at_once)
        reason = viewer.visit(start)
        if (viewer.mark or at_once) and viewer.is_there():
            return game, way, ""
    return None, way, reason


def draw_room(task):
    """Draw a room in a file. Return what to say about it."""
    folder, code, story, goal, place, screen, mine, output = task
    game, way, reason = enter_room(folder, code, story, goal)
    if not game:
        return "room %d: nobody gets there. %s" % (way // 10, reason)
    room = Room(game)
    if place:
        room.place_player(*place)
    else:
        place = room.place_player_again()
    canvas = draw(folder, room.look())
    if screen:
        canvas = canvas.part(*room.corner, *SCREEN)
    canvas.write(output)
    text = "%s: by the way in %d, the player is at %d, %d" % (output, way % 10, *place[:2])
    return text + "\n" + find_differences(canvas, read_file(mine), output[:-4] + "_with.png") if mine else text


def find_differences(canvas, other, output):
    """Write a picture of what is not the same in two pictures, black where they are. Return what to say about it."""
    if (canvas.width, canvas.height) != (other.width, other.height):
        return "the other picture is %d x %d, this one %d x %d: see --screen" % (
            other.width, other.height, canvas.width, canvas.height)
    result = Canvas(canvas.width, canvas.height, bytearray(b"\0\0\0\xff" * (canvas.width * canvas.height)))
    size, cells = canvas.width * 4, collections.Counter()
    for y in range(canvas.height):
        row = y * size
        gaps = [abs(one - two) for one, two in zip(canvas.pixels[row:row + size], other.pixels[row:row + size])]
        for x in range(canvas.width):
            gap = gaps[x * 4:x * 4 + 3]
            if max(gap) > SAME:
                result.pixels[row + x * 4:row + x * 4 + 3] = bytes(min(255, 64 + 2 * value) for value in gap)
                cells[x // CELL, y // CELL] += 1
    result.write(output)
    lines = ["%s: %d of %d pixels are different" % (output, sum(cells.values()), canvas.width * canvas.height)]
    # The squares that touch each other are one place.
    places = []
    while cells:
        todo, group = [next(iter(cells))], {}
        while todo:
            x, y = todo.pop()
            if (x, y) in cells:
                group[x, y] = cells.pop((x, y))
                todo += [(x + across, y + down) for across in (-1, 0, 1) for down in (-1, 0, 1)]
        columns, rows = zip(*group)
        places.append((sum(group.values()), min(columns), min(rows), max(columns) + 1, max(rows) + 1))
    for count, *box in sorted(places, reverse=True)[:8]:
        lines.append("    %d pixels between %d, %d and %d, %d" % (count, *(value * CELL for value in box)))
    return "\n".join(lines)


# ----- the films


class Filmer(actions.Recorder):
    """Records one action every time that something is different, and keeps the time when there is more to see."""

    def __init__(self, player, scenes, address):
        super().__init__(player, scenes)
        self.address, self.view, self.place, self.turns = address, None, None, []
        self.film = []              # [(how the room looks, for how many milliseconds)]
        if address not in self.actions:
            self.actions[address] = self.game.native(address)
            self.looks[address] = self.variables_of(address)
            self.game.blocks[address] = lambda registers: self.called(address)

    def called(self, address):
        if address != self.address and not self.game.recording:
            return self.actions[address](self.game.registers)
        return super().called(address)

    def record(self, address):
        self.view, self.place, self.turns = Room(self.game), None, []
        recording = super().record(address)
        film = [(look, len(list(group)) * Game.STEP) for look, group in itertools.groupby(self.turns)]
        self.film = max(self.film, film, key=len)
        return recording

    def hide_room(self):
        """This is called at every turn of the action: look at the room."""
        super().hide_room()
        if self.game.recording:
            place = [self.game.get("gameEngine.Sprite.camAct." + field) for field in ("x", "y", "direction")]
            if place != self.place:
                self.view.place_player_again()
                self.place = place
            self.turns.append(self.view.look())


def film_action(folder, name, output):
    """Make the film of an action. Return what to say about it."""
    game = Game(lift.load_program(folder), folder)
    scenes = Scenes(game, compare.SCENES, compare.DRAFTS)
    address = scenes.named.get(name)
    if address not in scenes.methods:
        return "%s: there is no such function in the scene files" % name
    chapters = next(part for part in compare.PARTS if scenes.rooms[address] // 100 in part)
    player = compare.ChapterPlayer(game, chapters)
    filmer = Filmer(player, scenes, address)
    player.play(chapters[0] * 1000)
    if not filmer.film:
        return "%s: %s" % (name, "it shows nothing" if filmer.recordings[address] else "nobody calls it")
    looks, times = zip(*filmer.film)
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        # A few at a time: a picture takes eight megabytes.
        pictures = (picture for start in range(0, len(looks), 32) for picture in pool.map(
            draw, itertools.repeat(folder), looks[start:start + 32]))
        write_film(output, zip(pictures, times), len(looks))
    return "%s: %d pictures, %.1f s" % (output, len(looks), sum(times) / 1000)


def write_film(path, pictures, count):
    """Write a PNG picture that moves. "pictures" gives [(Canvas, milliseconds)]: after the first one only what changes
    is written."""
    with open(path, "wb") as out:
        def chunk(kind, data):
            out.write(struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data)))

        before, number = None, 0
        for canvas, time in pictures:
            width, height = canvas.width, canvas.height
            pixels = memoryview(canvas.pixels).cast("I")
            rows = [pixels[line * width:(line + 1) * width] for line in range(height)]
            if before is None:
                out.write(b"\x89PNG\r\n\x1a\n")
                chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
                chunk(b"acTL", struct.pack(">II", count, 0))
                area, lines = (width, height, 0, 0), [row.tobytes() for row in rows]
            else:
                area, lines = changes(before, rows, width)
            # Its number, where it is, how long it stays, and that what has not changed is transparent.
            chunk(b"fcTL", struct.pack(">IIIIIHHBB", number, *area, time, 1000, 0, 1))
            data = zlib.compress(b"".join(b"\0" + line for line in lines), 6)
            chunk(*((b"IDAT", data) if before is None else (b"fdAT", struct.pack(">I", number + 1) + data)))
            number += 1 if before is None else 2
            before = rows
        chunk(b"IEND", b"")


def changes(before, rows, width):
    """The rectangle where a picture is not like the one before, (width, height, left, top), and its lines."""
    different = [line for line, (one, other) in enumerate(zip(before, rows)) if one != other] or [0]
    lines = {line: array.array("I", [new if new != old else 0 for old, new in zip(before[line], rows[line])])
             for line in different}
    seen = [[place for place in (next((place for place, pixel in enumerate(line) if pixel), None),
                                 next((width - place for place, pixel in enumerate(reversed(line)) if pixel), None))
             if place is not None] for line in lines.values()]
    left, right = min((one[0] for one in seen if one), default=0), max((one[1] for one in seen if one), default=1)
    top, empty = different[0], bytes((right - left) * 4)
    return (right - left, different[-1] + 1 - top, left, top), [
        lines[line][left:right].tobytes() if line in lines else empty for line in range(top, different[-1] + 1)]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", nargs="*", help="the number of a room, or of a way in, and variables of the story; "
                                                "or the name of an action")
    parser.add_argument("--after", type=int, metavar="GOAL", help="the story as play.py game has left it after a goal")
    parser.add_argument("--at", type=int, nargs=3, metavar=("X", "Y", "FACING"), help="where to put the player")
    parser.add_argument("--screen", action="store_true", help="only the part of the room that is on the screen")
    parser.add_argument("--with", dest="mine", metavar="FILE", help="a screenshot of your engine, to find the differences")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", default=PICTURES, help="folder for the pictures (played/pictures)")
    args = parser.parse_intermixed_args()
    files.check_game(args.game)
    codes = [int(word) for word in args.what if word.isdigit()]
    story = [re.fullmatch(r"([\w.\[\]]+)=(\d+)", word) for word in args.what if "=" in word]
    names = [word for word in args.what if not word.isdigit() and "=" not in word]
    if not all(story):
        parser.error("a variable is set like this: kTookKey104=1")
    os.makedirs(args.output, exist_ok=True)
    if names:
        compare.check_folders()
        for name in names:
            print(film_action(args.game, name, os.path.join(args.output, name + ".png")))
        return
    rooms = [tables.scene_room(scene["name"]) for scene in lift.find_scenes(lift.load_program(args.game))
             if not scene["name"].endswith("00")]
    for code in codes:
        if (code if code < 1000 else code // 10) not in rooms:
            parser.error("%d: there is no such room" % code)
    if args.mine and len(codes) != 1:
        parser.error("say which room is in the screenshot")
    tasks = [(args.game, code, [(one.group(1), int(one.group(2))) for one in story], args.after, args.at, args.screen,
              args.mine, os.path.join(args.output, "room%d.png" % code)) for code in codes or rooms]
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        for text in pool.map(draw_room, tasks):
            print(text)


if __name__ == "__main__":
    main()
