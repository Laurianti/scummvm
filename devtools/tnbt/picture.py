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

The original says what is on each layer and where the player is, with its size, its light and what hides it. The pixels
come from the archives. The room is as it is when the player can act there, or at once where nobody can.
"""

import argparse
import concurrent.futures
import math
import os
import re
import struct
import subprocess
import sys
import tempfile

import files
import lift
import play
import tables
from machine import signed


PICTURES = os.path.join(play.PLAYED, "pictures")
SCREEN = 1920, 1080
FEET = 541, 890             # the point of the pictures of the player that goes where the player is
TALL = 1080                 # how tall they are
SHADOW = 160                # how dark the shadow of the player can be, out of 255
# Windows reads the backgrounds, that are JPEG pictures.
READ_JPEG = """Add-Type -AssemblyName System.Drawing
$picture = [System.Drawing.Bitmap]::new('%s')
$area = [System.Drawing.Rectangle]::new(0, 0, $picture.Width, $picture.Height)
$bits = $picture.LockBits($area, 'ReadOnly', 'Format32bppArgb')
$bytes = [byte[]]::new($bits.Stride * $picture.Height)
[System.Runtime.InteropServices.Marshal]::Copy($bits.Scan0, $bytes, 0, $bytes.Length)
[System.IO.File]::WriteAllBytes('%s', $bytes)
"$($picture.Width) $($picture.Height)\""""


class Game(play.Game):
    """The game of play.py, that keeps in mind how the layers are shown."""

    def __init__(self, program, folder):
        self.alphas, self.moves = {}, {}        # {address of a layer: how much one sees it}, {the same: how far it is}
        self.light = 1.0                        # of the whole room
        self.gesture = 0                        # the last animation that was in the place of the player
        self.character = None                   # the chapter and the numbers of the sprites of the player
        self.masks = {}                         # {number of an alpha layer: (archive, chunk)}
        self.sources, self.images = {}, {}      # {address of an animation, or of a layer: (archive, chunk)}
        self.last_read = None                   # the last (archive, chunk) that was read
        super().__init__(program, folder)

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

    def on_loadAlphaLayer(self):
        chunk, number = self.argument(1), self.argument(2)
        self.masks[number] = self.archives[self.argument(0)], chunk
        self.write(self.names["playerMask"] + number * self.program.structures["Layer"].size + 0x14, 1, 1)

    def library_CreateLayer(self):
        layer = self.argument(0)
        if layer == self.names["roomLayer"]:
            self.masks = {}
        for kept in self.alphas, self.moves, self.images:
            kept.pop(layer, None)
        self.write(layer + 0x14, 1, 1)
        return super().library_CreateLayer()

    def library_ChangeAlpha(self):
        super().library_ChangeAlpha()
        self.alphas[self.registers[1]] = self.argument(0, 1)

    def library_Move(self):
        self.moves[self.registers[1]] = int(self.number(0)), int(self.number(1))

    def on_setLight(self):
        self.light = self.number(0)

    def on_drawPlayerAnimation(self):
        self.gesture = self.argument(0)
        return super().on_drawPlayerAnimation()


class Viewer(play.Visitor):
    """Goes into a room, and stops when the player can act there or, when it must be at once, as soon as one sees it."""

    def __init__(self, game, code, story, items, at_once=False):
        super().__init__(game, code, story, items, [])
        self.at_once = at_once

    def is_there(self):
        """Whether what is on the layers comes from the archive of the room."""
        archive = files.room_archive(self.code // 10)
        return self.room() == self.code // 10 and any(name == archive for name, _ in self.game.images.values())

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

    def write(self, path, left=0, top=0, width=None, height=None):
        width, height = min(width or self.width, self.width), min(height or self.height, self.height)
        files.write_png(path, width, height, [
            bytes(self.pixels[at:at + width * 4])
            for at in range((top * self.width + left) * 4, ((top + height) * self.width + left) * 4, self.width * 4)])


def read_picture(data):
    """A JPEG picture of an archive, that fills a layer, as a Canvas."""
    with tempfile.TemporaryDirectory() as folder:
        source, target = os.path.join(folder, "picture.jpg"), os.path.join(folder, "pixels")
        with open(source, "wb") as out:
            out.write(data)
        paths = tuple(path.replace("'", "''") for path in (source, target))
        done = subprocess.run(["powershell", "-NoProfile", "-Command", READ_JPEG % paths],
                              capture_output=True, text=True)
        if done.returncode or not os.path.exists(target):
            sys.exit("Windows could not read a picture:\n" + done.stderr)
        width, height = map(int, done.stdout.split())
        pixels = bytearray(open(target, "rb").read())
    pixels[0::4], pixels[2::4] = pixels[2::4], pixels[0::4]         # it was blue, green, red
    return Canvas(width, height, pixels)


class Room:
    """A room of the original, at the point where a Viewer has left it."""

    def __init__(self, game, player):
        self.game, self.number = game, player.room()
        self.lights = game.program.rooms.get(self.number, {}).get("lights", [])
        self.layers = {game.names["roomLayer"] + number * game.program.structures["Layer"].size: number
                       for number in range(game.get("roomLayers", 1) + 1)}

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

    def draw(self):
        """The whole room, as a Canvas."""
        game = self.game
        order = game.read(game.names["playerLayer"] + 0x16, 1)
        canvas = Canvas(*SCREEN, bytearray(b"\0\0\0\xff" * (SCREEN[0] * SCREEN[1])))
        for layer, number in self.layers.items():
            if not game.read(layer + 0x14, 1):
                continue
            if layer in game.images:
                canvas = read_picture(files.read_chunk(game.folder, *game.images[layer]))
            for animation in game.sources:
                if game.read(animation + 0x24) == layer and game.read(animation + 0x28):
                    self.draw_animation(canvas, animation, layer)
            if number == order and game.character and game.alphas.get(game.names["playerLayer"], 255):
                self.draw_player(canvas)
        if game.light != 1:
            canvas.darken(game.light)
        return canvas

    def draw_animation(self, canvas, animation, layer=None):
        data = files.read_chunk(self.game.folder, *self.game.sources[animation])
        frame = self.game.read(animation + 0x1A, 2)
        left, top = self.game.moves.get(layer, (0, 0))
        start, count = struct.unpack_from("<I8xH", data, 2 + 14 * frame)
        canvas.draw_spans(data, start, count, left + signed(self.game.read(animation + 0x1C)),
                          top + signed(self.game.read(animation + 0x20)), self.game.alphas.get(layer, 255))

    def draw_player(self, canvas):
        game = self.game
        if game.read(game.names["playerIsAnimation"], 1):
            if game.gesture in game.sources:
                self.draw_animation(canvas, game.gesture)
            return
        x, y, height = (game.get("gameEngine.Sprite.camAct." + field) for field in ("x", "y", "height"))
        body, shadow, (left, top, wide, tall) = self.read_sprite()
        corners, colour, strength = self.light_at(x, y)
        scale, masks = height / 1000, self.masks()
        # The feet stay in their place when the player leans.
        lean = math.tan(self.tilt)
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
                           for value, one in zip(pixel, corners)]
                    canvas.blend(at * 4, *lit, int(alpha) * seen // 255)

    def read_sprite(self):
        """The body and the shadow of the player as RGBA pixels, and their rectangle: left, top, width and height."""
        game, player = self.game, "gameEngine.Sprite.camAct."
        chapter, character, variant = game.character
        name, bank = "RESOURCE.SP%d" % chapter, (character * 2 + variant) * files.SPRITE_BANK
        direction = game.get(player + "direction", 1)
        start, body, shadow, *edges = struct.unpack_from(
            "<11I", files.read_chunk(game.folder, name, bank), direction * files.SPRITE_FRAMES * files.SPRITE_FRAME)
        data = files.read_chunk(game.folder, name, bank + 1 + direction)
        left, top = min(edges[0], edges[4]), min(edges[1], edges[5])
        wide, tall = max(edges[2], edges[6]) - left + 1, max(edges[3], edges[7]) - top + 1
        pictures = bytearray(wide * tall * 4), bytearray(wide * tall * 4)
        for picture, count in zip(pictures, (body, shadow)):
            start = files.draw_spans(data, start, count, picture, wide, left, top)
        return *pictures, (left, top, wide, tall)

    def light_at(self, x, y):
        """The light on the player: how strong red, green and blue are on each corner; the colour of the shadow, and how
        dark it is. Maps 2 to 5 tell which one of each group of lights there is at a point."""
        here = [lights.get(self.call("mapValue", group + 2, x, y) & 0xFF, (0,) * 16)
                for group, lights in enumerate(self.lights)]
        corners = [[math.prod(light[corner * 3 + channel] / 255 for light in here if any(light[:12]))
                    for corner in range(4)] for channel in range(3)]
        shadows = [light[12:] for light in here[1:] if any(light[:12])] or [(0, 0, 0, 0)]
        *colour, strength = (sum(one) / len(shadows) for one in zip(*shadows))
        # files.draw_spans() has already made the shadow half as dark.
        return corners, [int(one) for one in colour], strength / 100 * SHADOW / 255 * 2

    def masks(self):
        """The chunks that hide the player where something is in front, one byte for each pixel."""
        game, found = self.game, []
        for number, source in game.masks.items():
            if game.read(game.names["playerMask"] + number * game.program.structures["Layer"].size + 0x14, 1):
                found.append(files.read_chunk(game.folder, *source)[128:])
        return found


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


def draw_room(task):
    """Draw a room in a file. Return what to say about it."""
    folder, code, story, goal, place, screen, output = task
    program, reason = lift.load_program(folder), ""
    # Some ways in only lead somewhere else, and in some rooms there is nothing to do.
    codes = [code] if code > 999 else [code * 10 + way for way in (1, 0, 2, 3, 4, 5, 6, 7, 8)]
    room = program.rooms.get(codes[0] // 10, {})
    for at_once, way in [(False, one) for one in codes if room.get("objects")] + [(True, one) for one in codes]:
        game = Game(program, folder)
        start, way, usual, items = play.prepare_visit(game, way, story, goal)
        viewer = Viewer(game, way, usual, items, at_once)
        reason = viewer.visit(start)
        if (viewer.mark or at_once) and viewer.is_there():
            break
    else:
        return "room %d: nobody gets there. %s" % (way // 10, reason)
    room = Room(game, viewer)
    x, y, facing = place or [game.get("gameEngine.Sprite.camAct." + field, size)
                             for field, size in (("x", 2), ("y", 2), ("direction", 1))]
    room.place_player(x, y, facing)
    canvas = room.draw()
    canvas.write(output, *((*room.corner, *SCREEN) if screen else ()))
    return "%s: by the way in %d, the player is at %d, %d" % (output, way % 10, x, y)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", nargs="*", help="the number of a room, or of a way in, and variables of the story")
    parser.add_argument("--after", type=int, metavar="GOAL", help="the story as play.py game has left it after a goal")
    parser.add_argument("--at", type=int, nargs=3, metavar=("X", "Y", "FACING"), help="where to put the player")
    parser.add_argument("--screen", action="store_true", help="only the part of the room that is on the screen")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", default=PICTURES, help="folder for the pictures (played/pictures)")
    args = parser.parse_intermixed_args()
    files.check_game(args.game)
    codes = [int(word) for word in args.what if word.isdigit()]
    story = [re.fullmatch(r"([\w.\[\]]+)=(\d+)", word) for word in args.what if not word.isdigit()]
    if not all(story):
        parser.error("a variable is set like this: kTookKey104=1")
    rooms = [tables.scene_room(scene["name"]) for scene in lift.find_scenes(lift.load_program(args.game))
             if not scene["name"].endswith("00")]
    for code in codes:
        if (code if code < 1000 else code // 10) not in rooms:
            parser.error("%d: there is no such room" % code)
    os.makedirs(args.output, exist_ok=True)
    tasks = [(args.game, code, [(one.group(1), int(one.group(2))) for one in story], args.after, args.at, args.screen,
              os.path.join(args.output, "room%d.png" % code)) for code in codes or rooms]
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        for text in pool.map(draw_room, tasks):
            print(text)


if __name__ == "__main__":
    main()
