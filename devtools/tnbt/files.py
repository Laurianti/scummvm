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
# along with this program. If not, see <http://www.gnu.org/licenses/>.

"""Read the data files of The Next BIG Thing: rooms, texts, voices, sounds, video subtitles, archives."""

import argparse
import concurrent.futures
import glob
import os
import re
import struct
import sys
import zlib


GAME = r"C:\GOG Games\The Next BIG Thing"

TEXT_RECORD = 403    # 401 bytes of text, the speaker and the channel of the voice
TEXT_SIZE = 401
NAMED_ENTRY = 49     # offset, size, kind and a name of 20 UTF-16 characters
HOTSPOT_NAMES = 99   # the group of the texts that holds the names of the objects
VERBS = {1: "look", 2: "use", 3: "talk", 4: "go"}
# The two icons of an object, that the right button swaps; the other values stand for one icon only.
ICONS = {1: (1, 2), 2: (1, 3), 3: (2, 3), 4: (1, 4), 5: (2, 4)}
# The directions of the player and of the arrow over an exit.
DIRECTIONS = ("up", "up right", "right", "down right", "down", "down left", "left", "up left")
# What the player does before the function of an action runs.
APPROACHES = {0: "turns to it", 1: "walks there", 2: "walks there, facing any way", 3: "walks there without stopping",
              255: "stays as it is"}

# From this room on, chapter 5 has other items, numbered from 1 again. The program, not the data, says which
# texts name them: function 49E3E0 of the original. Item 6 is the apple, then the magnetized apple (21).
SECOND_INVENTORY = 510
SECOND_ITEM_NAMES = {1: 15, 2: 16, 3: 17, 4: 18, 5: 19, 6: 20, 7: 22, 8: 23, 9: 24, 10: 25, 11: 26, 12: 27, 13: 28}

# The sheets of the animations: the longest side of a frame and the width of the picture, in pixels.
SHEET_CELL, SHEET_WIDTH = 160, 1600

# The colours of the objects in the pictures of the rooms.
OBJECT_COLOURS = [bytes(c) for c in ((230, 25, 75), (60, 180, 75), (255, 225, 25), (0, 130, 200), (245, 130, 48),
                                      (145, 30, 180), (70, 240, 240), (240, 50, 230), (210, 245, 60), (250, 190, 212),
                                      (0, 128, 128), (220, 190, 255), (170, 110, 40), (128, 0, 0), (170, 255, 195),
                                      (128, 128, 0))]

# The sprites of the player: banks of a table and one chunk for each direction.
SPRITE_BANK = 9
SPRITE_DIRECTIONS = 8
SPRITE_FRAMES = 123
SPRITE_FRAME = 44

# How many bytes each pixel of a span takes, by the mode of the span.
SPAN_BYTES = {0: 2, 1: 3, 4: 1, 5: 4, 6: 3, 7: 4, 8: 0}

# The walking routes of a room are tables for this many zones.
ROUTE_ZONES = 32

# The chunks that every room archive starts with.
BACKGROUND_CHUNK = 0
AREAS_CHUNK = 1
ROUTES_CHUNK = 3


class Reader:
    """Reads little-endian numbers from a byte string, one after the other."""

    def __init__(self, data, position=0):
        self.data = data
        self.position = position

    def take(self, layout):
        values = struct.unpack_from("<" + layout, self.data, self.position)
        self.position += struct.calcsize("<" + layout)
        return values

    def byte(self):
        return self.take("B")[0]

    def skip(self, size):
        self.position += size


def game_file(game, folder, name):
    return os.path.join(game, folder, name)


def text_id(room, group, index, variant=0):
    """The number that identifies a text: 10199040 is room 101, group 99, index 4, variant 0."""
    return room * 100000 + group * 1000 + index * 10 + variant


def load_texts(game):
    """Return {id: (text, speaker, channel of the voice)} from RESOURCE.003.

    The file is a count, the sorted ids, and one record of 403 bytes for each text. Every byte of
    a text is xored with the byte before it; the first one with the low byte of the record number.
    """
    data = open(game_file(game, "Resource", "RESOURCE.003"), "rb").read()
    count = struct.unpack_from("<I", data)[0]
    ids = struct.unpack_from("<%dI" % count, data, 4)
    start = 4 + 4 * count
    if start + count * TEXT_RECORD != len(data):
        sys.exit("RESOURCE.003: unexpected size")
    texts = {}
    for number, identifier in enumerate(ids):
        record = data[start + number * TEXT_RECORD:start + (number + 1) * TEXT_RECORD]
        key = number & 0xFF
        plain = bytearray()
        for coded in record[:TEXT_SIZE]:
            if coded == key:
                break
            plain.append(coded ^ key)
            key = coded
        texts[identifier] = (plain.decode("cp1252"), record[TEXT_SIZE], record[TEXT_SIZE + 1])
    return texts


def load_mouths(game):
    """Return the mouth frames of every text from RESOURCE.004, in the order of the texts.

    The file is a table of (offset, size) pairs, one for each record of RESOURCE.003, then the
    frames: one byte for each step of the animation of the mouth while the line is said.
    """
    data = open(game_file(game, "Resource", "RESOURCE.004"), "rb").read()
    count = struct.unpack_from("<I", data)[0] // 8
    mouths = []
    for number in range(count):
        offset, size = struct.unpack_from("<II", data, number * 8)
        mouths.append(data[offset:offset + size])
    return mouths


def room_archive(room):
    """Room 101 is in RESOURCE.A01 and room 507 in RESOURCE.E07."""
    if not 100 <= room < 700:
        return None
    return "RESOURCE.%c%02d" % (ord("A") + room // 100 - 1, room % 100)


def load_rooms(game):
    """Return the rooms of RESOURCE.TAB, in the order of the file.

    The file is a count, the ids, the offsets, and for each room: its size, the limits of the
    scrolling and of the player, two tables for the height of the player, the lights, the objects,
    what each action on an object runs, and what each inventory item used on an object runs.
    """
    data = open(game_file(game, "Resource", "RESOURCE.TAB"), "rb").read()
    count = data[0]
    ids = struct.unpack_from("<%dH" % count, data, 1)
    offsets = struct.unpack_from("<%dI" % count, data, 1 + 2 * count)
    rooms = []
    for room, offset in zip(ids, offsets):
        reader = Reader(data, offset)
        width, height = reader.take("2H")
        scroll = reader.take("4H")
        player = reader.take("4H")
        # For the height of the player and for its tilt: a number and three points, that make a plane.
        planes = [[reader.take("B9f") for _ in range(reader.byte())] for _ in range(2)]
        # Four groups of lights: red, green and blue on each corner of the player, then its shadow.
        lights = [{number: values for number, *values in (reader.take("B12H4B") for _ in range(reader.byte()))}
                  for _ in range(reader.byte())]
        objects = []
        for _ in range(reader.byte()):
            hotspot, icons, cursor, arrow, arrow_direction = reader.take("5B")
            points = reader.take("9H")
            _, facing, leaves_at_once, _ = reader.take("4B")
            objects.append({"id": hotspot, "icons": icons, "cursor": cursor,
                            "arrow": arrow, "arrow direction": arrow_direction,
                            "walk": (points[0], points[1]), "turn": (points[2], points[3]),
                            "icon": (points[4], points[5]), "name": (points[6], points[7]),
                            "facing": facing, "leaves at once": leaves_at_once})
        actions = [reader.take("BBHB") for _ in range(reader.byte())]
        items = [reader.take("BBHB") for _ in range(reader.byte())]
        rooms.append({"id": room, "width": width, "height": height, "scroll": scroll, "player": player,
                      "planes": planes, "lights": lights, "objects": objects, "actions": actions, "items": items,
                      "end": reader.position})
    return rooms


def read_chunk_table(path):
    """Return the (offset, size) of every chunk of an archive: a table size, the offsets, the sizes."""
    with open(path, "rb") as archive:
        count = struct.unpack("<I", archive.read(4))[0] // 4
        table = archive.read(8 * count)
    offsets = struct.unpack_from("<%dI" % count, table)
    sizes = struct.unpack_from("<%dI" % count, table, 4 * count)
    return list(zip(offsets, sizes))


def chunk_kind(head):
    """Guess what a chunk is from its first bytes."""
    if not head:
        return "empty"
    if head[:2] == b"\xff\xd8":
        return "JPEG picture"
    if head[:4] == b"\x89PNG":
        return "PNG picture"
    if head[:4] == b"DDS ":
        return "DDS texture"
    return "data"


def read_frames(data):
    """Return the (left, right, top, bottom) of every frame of an animation chunk, or None for other chunks.

    An animation is a count of frames, a table with the offset, the rectangle and the number of
    spans of each frame, and then the spans. An empty frame has its rectangle inside out.
    """
    if len(data) < 16:
        return None
    count = struct.unpack_from("<H", data)[0]
    start = 2 + 14 * count
    if not count or start > len(data) or struct.unpack_from("<I", data, 2)[0] != start:
        return None
    return [struct.unpack_from("<4H", data, 6 + 14 * frame) for frame in range(count)]


def load_named(path):
    """Return the (name, offset, size, kind) of a voice or sound archive: a count and its entries.

    The kind is 1 for MP3 and 0 for WAV. Empty slots hold a WAV of 44 bytes called null.wav.
    """
    with open(path, "rb") as archive:
        count = struct.unpack("<I", archive.read(4))[0]
        entries = []
        for _ in range(count):
            entry = archive.read(NAMED_ENTRY)
            offset, size, kind = struct.unpack_from("<IIB", entry)
            name = entry[9:].decode("utf-16-le").split("\0")[0]
            entries.append((name, offset, size, kind))
    return entries


def load_subtitles(path):
    """Return the (frame, text id, comment) of a .001 file, which goes with the video of the same name.

    The file is text: for each line a comment with the Spanish words, "B" and the frame where the
    line starts, "F" and the room, the group and the index of the text.
    """
    cues = []
    for block in open(path, "rb").read().decode("cp1252").split("\r\n\r\n"):
        lines = block.strip().split("\r\n")
        if len(lines) >= 7 and lines[1] == "B" and lines[3] == "F":
            cues.append((int(lines[2]), text_id(int(lines[4]), int(lines[5]), int(lines[6])), lines[0][2:]))
    return cues


def object_name(texts, room, hotspot):
    if room > 0 and room == inventory_room(room):
        return item_name(texts, room, hotspot)
    return texts.get(text_id(room, HOTSPOT_NAMES, hotspot), ("",))[0]


def inventory_room(room):
    """The room of RESOURCE.TAB that lists the items the player has in a room: 100, 200... or 510."""
    return SECOND_INVENTORY if SECOND_INVENTORY <= room < 600 else room // 100 * 100


def item_name(texts, room, item, known={}):
    """The inventory items of a chapter are named in the texts of its first room: 100, 200...

    Items with the same name are told apart by their number: "BUTTON 2".
    """
    inventory = inventory_room(room)
    if inventory not in known:
        names = {}
        for number in SECOND_ITEM_NAMES if inventory == SECOND_INVENTORY else range(1, 32):
            index = SECOND_ITEM_NAMES[number] if inventory == SECOND_INVENTORY else number
            # A name that only exists in another variant is the one of an item that changes.
            variants = (texts.get(text_id(room // 100 * 100, HOTSPOT_NAMES, index, variant), ("",))[0]
                        for variant in range(10))
            names[number] = next(filter(None, variants), "")
        shared = [name for name in names.values() if list(names.values()).count(name) > 1]
        known[inventory] = {number: "%s %d" % (name, number) if name in shared else name
                            for number, name in names.items() if name}
    return known[inventory].get(item) or "item %d" % item


def icons(thing):
    """The icons that the cursor takes over an object, the first one first: "look, use"."""
    if not thing["cursor"]:
        return "no icon"
    others = [VERBS[icon] for icon in ICONS.get(thing["icons"], ()) if icon != thing["cursor"]]
    return ", ".join([VERBS[thing["cursor"]]] + others)


def exit_notes(thing):
    """What only the exits have: where the arrow of the cursor points, and what a double click does."""
    if thing["cursor"] != 4:
        return ""
    return ", arrow %s%s" % (DIRECTIONS[thing["arrow direction"]],
                             ", a double click leaves at once" if thing["leaves at once"] else "")


def print_rooms(game, out):
    texts = load_texts(game)
    for room in load_rooms(game):
        archive = room_archive(room["id"])
        if archive and not os.path.exists(game_file(game, "Resource", archive)):
            archive = None
        out.write("room %d  %s  %dx%d\n" % (room["id"], archive or "no archive", room["width"], room["height"]))
        if any(room["scroll"]) or any(room["player"]):
            out.write("  scrolling %d,%d - %d,%d   player %d,%d - %d,%d\n" % (room["scroll"] + room["player"]))
        # Object 0 is the floor: a click on it only makes the player walk.
        if any(hotspot == 0 and approach == 255 for hotspot, _, _, approach in room["actions"]):
            out.write("  the player does not walk here\n")
        for thing in room["objects"]:
            if not thing["id"]:
                continue
            out.write("  object %2d  %-34s %-10s walk to %d,%d facing %s, turn to %d,%d, name at %d,%d%s\n" % (
                thing["id"], object_name(texts, room["id"], thing["id"]) or "(no name)", icons(thing),
                thing["walk"][0], thing["walk"][1], DIRECTIONS[thing["facing"]],
                thing["turn"][0], thing["turn"][1], thing["name"][0], thing["name"][1], exit_notes(thing)))
            for hotspot, verb, function, approach in room["actions"]:
                if hotspot == thing["id"]:
                    out.write("      %-36s function %d  %s\n" % (
                        VERBS.get(verb, "action %d" % verb), function, APPROACHES[approach]))
            for hotspot, item, function, approach in room["items"]:
                if hotspot == thing["id"]:
                    out.write("      %-36s function %d  %s\n" % (
                        "use " + item_name(texts, room["id"], item), function, APPROACHES[approach]))
        out.write("\n")


def print_rooms_cpp(game, out):
    """One line for each room, as the Room structure of the Runaway 3 code takes them."""
    out.write("// id, width, height, chunks, archive, background chunk, mask chunk, route chunk\n")
    for room in load_rooms(game):
        archive = room_archive(room["id"])
        path = game_file(game, "Resource", archive) if archive else None
        if not path or not os.path.exists(path):
            continue
        chunks = read_chunk_table(path)
        with open(path, "rb") as opened:
            opened.seek(chunks[BACKGROUND_CHUNK][0])
            background = chunk_kind(opened.read(4))
        # The archives of the chapters (RESOURCE.A00...) hold other pictures, not a room.
        if len(chunks) <= ROUTES_CHUNK or background != "JPEG picture":
            continue
        out.write("const Room kRoom%d = {kRoom%d, %d, %d, %d, \"%s\", %d, %d, %d};\n" % (
            room["id"], room["id"], room["width"], room["height"], len(chunks), archive,
            BACKGROUND_CHUNK, AREAS_CHUNK, ROUTES_CHUNK))


def print_texts(game, out, rooms):
    for identifier, (text, speaker, channel) in sorted(load_texts(game).items()):
        if not rooms or identifier // 100000 in rooms:
            out.write("%8d  speaker %2d  channel %d  %s\n" % (identifier, speaker, channel, text))


def print_voices(game, out):
    texts = load_texts(game)
    for path in sorted(glob.glob(game_file(game, "Dataa", "DATAA*.000"))):
        for name, offset, size, _ in load_named(path):
            match = re.fullmatch(r"(\d{8})\.mp3", name)
            text = texts.get(int(match.group(1)), ("",))[0] if match else ""
            out.write("%s  %-14s offset %9d  size %7d  %s\n" % (os.path.basename(path), name, offset, size, text))


def print_sounds(game, out):
    for path in sorted(glob.glob(game_file(game, "Resource", "RESOURCE.S0*"))):
        for slot, (name, offset, size, kind) in enumerate(load_named(path)):
            if name != "null.wav":
                out.write("%s  slot %3d  %-44s %s  offset %9d  size %8d\n" % (
                    os.path.basename(path), slot, name or "(no name)", "MP3" if kind else "WAV", offset, size))


def print_subtitles(game, out):
    texts = load_texts(game)
    for path in sorted(glob.glob(game_file(game, "Datav", "*.001"))):
        video = os.path.basename(path)[:-4] + ".000"
        for frame, identifier, comment in load_subtitles(path):
            text = texts.get(identifier, (comment,))[0]
            out.write("%s  frame %5d  text %8d  %s\n" % (video, frame, identifier, text))


def print_mouths(game, out):
    mouths = load_mouths(game)
    for number, (identifier, (text, _, _)) in enumerate(sorted(load_texts(game).items())):
        frames = mouths[number]
        if frames:
            out.write("%8d  %3d frames  %s  %s\n" % (identifier, len(frames), frames.hex(), text))


def check_game(game):
    """Stop with a clear message when the folder of the game is not the right one."""
    if not os.path.exists(game_file(game, "Resource", "RESOURCE.TAB")):
        sys.exit("%s: The Next BIG Thing is not in this folder. Name its folder with --game" % game)


def read_chunk(game, name, number):
    """Return the bytes of a chunk of an archive of the game."""
    path = find_archive(game, name)
    chunks = read_chunk_table(path)
    if not 0 <= number < len(chunks):
        sys.exit("%s has the chunks from 0 to %d, not %d" % (name, len(chunks) - 1, number))
    with open(path, "rb") as archive:
        archive.seek(chunks[number][0])
        return archive.read(chunks[number][1])


def find_archive(game, name):
    for folder in ("Resource", "Dataa", "Datav", ""):
        path = game_file(game, folder, name)
        if os.path.exists(path):
            return path
    sys.exit("%s: not found in the game" % name)


def print_chunks(game, out, name):
    path = find_archive(game, name)
    with open(path, "rb") as archive:
        for number, (offset, size) in enumerate(read_chunk_table(path)):
            archive.seek(offset)
            kind = chunk_kind(archive.read(4) if size else b"")
            out.write("chunk %3d  offset %9d  size %9d  %s\n" % (number, offset, size, kind))


def print_animations(game, out, names):
    """The animations of the room archives: how many frames, and the part of the room they cover."""
    rooms = game_file(game, "Resource", "RESOURCE.[A-F][0-9][0-9]")
    paths = [find_archive(game, name) for name in names] or sorted(glob.glob(rooms))
    for path in paths:
        with open(path, "rb") as archive:
            for number, (offset, size) in enumerate(read_chunk_table(path)):
                archive.seek(offset)
                # The table of the frames is at the start: no need to read the pictures.
                frames = read_frames(archive.read(min(size, 2 + 14 * 4096)))
                drawn = [frame for frame in frames or [] if frame[0] <= frame[1]]
                if not drawn:
                    continue
                left, top = min(f[0] for f in drawn), min(f[2] for f in drawn)
                right, bottom = max(f[1] for f in drawn), max(f[3] for f in drawn)
                empty = "  %d empty" % (len(frames) - len(drawn)) if len(drawn) < len(frames) else ""
                out.write("%s  chunk %2d  %4d frames  %4d,%-4d - %4d,%-4d%s\n" % (
                    os.path.basename(path), number, len(frames), left, top, right, bottom, empty))


def load_routes(path):
    """Return the walking routes of a room archive: the crossings and the paths between its zones.

    Chunk 3 holds two tables for 32 zones. The first gives, for a zone and the one next to it, up
    to 20 points (x and y as 32-bit numbers, the list ends at x = 65535) where the player can
    cross from one to the other: the original takes the nearest. The second gives, for any two
    zones, up to 30 bytes: the zones to go through, in order, the last one being the goal.
    """
    chunks = read_chunk_table(path)
    if len(chunks) <= ROUTES_CHUNK or chunks[ROUTES_CHUNK][1] != ROUTE_ZONES * ROUTE_ZONES * (160 + 30):
        return None, None
    with open(path, "rb") as archive:
        archive.seek(chunks[ROUTES_CHUNK][0])
        data = archive.read(chunks[ROUTES_CHUNK][1])
    crossings, paths = {}, {}
    for start in range(ROUTE_ZONES):
        for goal in range(ROUTE_ZONES):
            points = []
            for point in range(20):
                x, y = struct.unpack_from("<ii", data, (start * ROUTE_ZONES + goal) * 160 + point * 8)
                if x == 65535:
                    break
                points.append((x, y))
            if points and any(x or y for x, y in points):
                crossings[(start, goal)] = points
            steps = data[ROUTE_ZONES * ROUTE_ZONES * 160 + (start * ROUTE_ZONES + goal) * 30:][:30]
            # Zone 0 is where the player cannot walk, and it fills the unused steps.
            if start and goal and start != goal and goal in steps:
                paths[(start, goal)] = list(steps[:steps.index(goal) + 1])
    return crossings, paths


def walked_rooms(game):
    """The rooms where the player walks. The others have no routes, or no planes for its height."""
    return {room["id"] for room in load_rooms(game)
            if room["planes"][0] and load_routes(find_archive(game, room_archive(room["id"])))[0] is not None}


def print_routes(game, out, names):
    """The walking routes of the room archives: where the zones touch, and the way from each zone to the others."""
    rooms = game_file(game, "Resource", "RESOURCE.[A-F][0-9][0-9]")
    for path in [find_archive(game, name) for name in names] or sorted(glob.glob(rooms)):
        crossings, paths = load_routes(path)
        if not crossings and not paths:
            continue
        out.write("%s\n" % os.path.basename(path))
        for (start, goal), points in sorted(crossings.items()):
            where = "  ".join("%d,%d" % point for point in points)
            out.write("  zone %2d to %2d next to it: cross at %s\n" % (start, goal, where))
        for (start, goal), steps in sorted(paths.items()):
            if len(steps) > 1:
                out.write("  zone %2d to %2d: through %s\n" % (start, goal, " ".join(str(zone) for zone in steps[:-1])))
        out.write("\n")


def print_sprites(game, out):
    """The sprites of the player in the RESOURCE.SPn archives, one archive for each chapter.

    An archive holds four banks of nine chunks: a table of 8 directions by 123 frames, with 44
    bytes for each frame (offset, spans of the body, spans of the shadow and two rectangles),
    and one chunk of spans for each direction.
    """
    for path in sorted(glob.glob(game_file(game, "Resource", "RESOURCE.SP[0-9]"))):
        chunks = read_chunk_table(path)
        with open(path, "rb") as archive:
            for bank in range(len(chunks) // SPRITE_BANK):
                offset, size = chunks[bank * SPRITE_BANK]
                if size != SPRITE_DIRECTIONS * SPRITE_FRAMES * SPRITE_FRAME:
                    continue
                archive.seek(offset)
                table = archive.read(size)
                frames = []
                for direction in range(SPRITE_DIRECTIONS):
                    start = direction * SPRITE_FRAMES * SPRITE_FRAME
                    drawn = 0
                    for frame in range(SPRITE_FRAMES):
                        drawn += bool(struct.unpack_from("<I", table, start + frame * SPRITE_FRAME + 4)[0])
                    frames.append(drawn)
                pixels = sum(size for _, size in chunks[bank * SPRITE_BANK + 1:(bank + 1) * SPRITE_BANK])
                out.write("%s  bank %d  chunks %2d-%-2d  frames in each direction %s  %d bytes\n" % (
                    os.path.basename(path), bank, bank * SPRITE_BANK, (bank + 1) * SPRITE_BANK - 1,
                    " ".join("%3d" % count for count in frames), pixels))


def write_png(path, width, height, rows):
    """Write rows of RGBA pixels as a PNG picture."""
    def block(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    pixels = b"".join(b"\0" + row for row in rows)
    with open(path, "wb") as picture:
        picture.write(b"\x89PNG\r\n\x1a\n" + block(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)))
        picture.write(block(b"IDAT", zlib.compress(pixels, 6)) + block(b"IEND", b""))


# How dark a shadow is for each of its values: the light of the room decides it, and it is seldom more than half.
SHADOW = bytes(value // 2 for value in range(256))


def draw_spans(data, position, count, pixels, width, left, top, step=1):
    """Draw spans on a picture of RGBA pixels and return the position after them.

    A span is x, y, a mode, a count and its pixels: mode 6 is blue, green, red; mode 7 adds the
    alpha; mode 8 has no pixels and is the inside of a shadow; mode 4 is its edge, one byte of alpha.
    A step of 4 draws one pixel out of 4, in both directions: a small picture.
    """
    for _ in range(count):
        x, y, mode, length = struct.unpack_from("<HHBH", data, position)
        position += 7
        size = SPAN_BYTES[mode]
        first = (left - x) % step
        drawn = len(range(first, length, step))
        at = ((y - top) // step * width + (x - left + first) // step) * 4
        if drawn and (y - top) % step == 0 and 0 <= at <= len(pixels) - 4 * drawn:
            here, end = position + first * size, position + length * size
            alpha = SHADOW[-1:] * drawn if mode == 8 else b"\xff" * drawn
            if mode in (6, 7):
                for channel, place in ((0, 2), (1, 1), (2, 0)):
                    pixels[at + channel:at + 4 * drawn:4] = data[here + place:end:size * step]
                if mode == 7:
                    alpha = data[here + 3:end:size * step]
            else:
                for channel in range(3):
                    pixels[at + channel:at + 4 * drawn:4] = bytes(drawn)
                if size:
                    alpha = data[here:end:size * step].translate(SHADOW)
            pixels[at + 3:at + 4 * drawn:4] = alpha
        position += length * size
    return position


# The digits of the sheets, 3 pixels by 5: one number for each row, the bits are the pixels.
DIGITS = ((7, 5, 5, 5, 7), (2, 6, 2, 2, 7), (7, 1, 7, 4, 7), (7, 1, 7, 1, 7), (5, 5, 7, 1, 1),
          (7, 4, 7, 1, 7), (7, 4, 7, 5, 7), (7, 1, 1, 1, 1), (7, 5, 7, 5, 7), (7, 5, 7, 1, 7))
LABEL = 14    # the height of the strip with the number of a frame


def draw_label(pixels, width, left, top, length, value):
    """Draw the strip with the number of a frame, white on dark, with digits twice their size."""
    for y in range(LABEL):
        at = ((top + y) * width + left) * 4
        pixels[at:at + length * 4] = b"\x30\x30\x30\xff" * length
    for place, digit in enumerate(str(value)):
        for y, row in enumerate(DIGITS[int(digit)]):
            for x in range(3):
                if row >> (2 - x) & 1 and 2 + place * 8 + x * 2 + 2 <= length:
                    for line in (0, 1):
                        at = ((top + 2 + y * 2 + line) * width + left + 2 + place * 8 + x * 2) * 4
                        pixels[at:at + 8] = b"\xff" * 8


def write_sheet(output, frames):
    """Write many frames in one PNG picture, small, in order and with their numbers.

    A frame is its rectangle (left, right, top, bottom) and a function that draws it, or None when it is empty:
    the empty ones are left out. Every frame is cut to the rectangle that holds them all, so that what moves
    is seen moving. Return how many times smaller the frames are.
    """
    drawn = [(number, *frame) for number, frame in enumerate(frames) if frame]
    left, top = min(edges[0] for _, edges, _ in drawn), min(edges[2] for _, edges, _ in drawn)
    width = max(edges[1] for _, edges, _ in drawn) - left + 1
    height = max(edges[3] for _, edges, _ in drawn) - top + 1
    step = max(1, -(-max(width, height) // SHEET_CELL))
    # The strip needs 28 pixels for a number of three digits.
    cell = max(-(-width // step), 28)
    tall = -(-height // step)
    columns = max(1, min(len(drawn), SHEET_WIDTH // (cell + 4)))
    total, rows = columns * (cell + 4), -(-len(drawn) // columns) * (LABEL + tall + 4)
    pixels = bytearray(total * rows * 4)
    for place, (number, _, draw) in enumerate(drawn):
        across, down = place % columns * (cell + 4), place // columns * (LABEL + tall + 4)
        draw_label(pixels, total, across, down, cell, number)
        picture = bytearray(cell * tall * 4)
        draw(picture, cell, left, top, step)
        for y in range(tall):
            at = ((down + LABEL + y) * total + across) * 4
            pixels[at:at + cell * 4] = picture[y * cell * 4:(y + 1) * cell * 4]
    write_png(output, total, rows, [bytes(pixels[y * total * 4:(y + 1) * total * 4]) for y in range(rows)])
    return step


def animation_drawings(data):
    """Return the frames of an animation chunk as write_sheet takes them; None for another chunk."""
    def drawing(number):
        start, spans = struct.unpack_from("<I8xH", data, 2 + 14 * number)
        return lambda *picture: draw_spans(data, start, spans, *picture)

    frames = read_frames(data)
    return frames and [(edges, drawing(number)) if edges[0] <= edges[1] else None
                       for number, edges in enumerate(frames)]


def sprite_drawings(game, name, bank, direction):
    """Return the frames of the player in one direction, as write_sheet takes them."""
    table, data = read_chunk(game, name, bank * SPRITE_BANK), read_chunk(game, name, bank * SPRITE_BANK + 1 + direction)
    frames = []
    for number in range(SPRITE_FRAMES):
        start, body, shadow, *edges = struct.unpack_from(
            "<11I", table, (direction * SPRITE_FRAMES + number) * SPRITE_FRAME)
        rectangle = (min(edges[0], edges[4]), max(edges[2], edges[6]), min(edges[1], edges[5]), max(edges[3], edges[7]))

        def draw(pixels, *place, start=start, body=body, shadow=shadow):
            draw_sprite(data, start, body, shadow, pixels, *place)

        frames.append((rectangle, draw) if body else None)
    return frames


def draw_sprite(data, start, body, shadow, pixels, *place):
    """Draw a frame of the player. The spans of the shadow come after the ones of the body, but it goes under it."""
    after_body = draw_spans(data, start, body, bytearray(len(pixels)), *place)
    draw_spans(data, after_body, shadow, pixels, *place)
    draw_spans(data, start, body, pixels, *place)


def sheets_of(game, name, folder):
    """Write the sheets of one archive, one for each animation or direction of the player; return a line for each."""
    path = find_archive(game, name)
    name = os.path.basename(path)
    lines = []
    if ".SP" in name:
        sheets = [("%d_%d" % (bank, direction), sprite_drawings(game, name, bank, direction))
                  for bank in sprite_banks(path) for direction in range(SPRITE_DIRECTIONS)]
    else:
        sheets = ((str(chunk), animation_drawings(read_chunk(game, name, chunk)))
                  for chunk in range(len(read_chunk_table(path))))
    for number, frames in sheets:
        if frames and any(frames):
            output = os.path.join(folder, "%s_%s.png" % (name, number))
            step = write_sheet(output, frames)
            size = "full size" if step == 1 else "%d times smaller" % step
            lines.append("%s  %3d frames, %s\n" % (output, sum(1 for frame in frames if frame), size))
    return lines


def write_sheets(game, out, names, folder):
    """Write a sheet for every animation of some archives, or of every room."""
    folder = folder or "sheets"
    os.makedirs(folder, exist_ok=True)
    names = names or [room_archive(room["id"]) for room in load_rooms(game) if room["id"] > 100 and room["id"] % 100]
    with concurrent.futures.ProcessPoolExecutor() as pool:
        for lines in pool.map(sheets_of, [game] * len(names), names, [folder] * len(names)):
            out.write("".join(lines))


def sprite_banks(path):
    """The banks of sprites that an archive of the player really has."""
    chunks = read_chunk_table(path)
    return [number for number in range(len(chunks) // SPRITE_BANK)
            if chunks[number * SPRITE_BANK][1] == SPRITE_DIRECTIONS * SPRITE_FRAMES * SPRITE_FRAME]


def write_frame(game, name, chunk, frame, output):
    """Write one frame of an animation of a room archive as a PNG picture, cut to its rectangle."""
    data = read_chunk(game, name, chunk)
    frames = read_frames(data)
    if not frames or frame >= len(frames) or frames[frame][0] > frames[frame][1]:
        sys.exit("%s chunk %d frame %d: not a frame of an animation, or an empty one" % (name, chunk, frame))
    left, right, top, bottom = frames[frame]
    width, height = right - left + 1, bottom - top + 1
    start, spans = struct.unpack_from("<I8xH", data, 2 + 14 * frame)
    pixels = bytearray(width * height * 4)
    draw_spans(data, start, spans, pixels, width, left, top)
    rows = [bytes(pixels[y * width * 4:(y + 1) * width * 4]) for y in range(height)]
    write_png(output or "%s_%d_%d.png" % (name, chunk, frame), width, height, rows)
    return left, top, width, height


def write_sprite(game, name, bank, direction, frame, output):
    """Write one frame of the player as a PNG picture: the body and, under it, the shadow."""
    path = find_archive(game, name)
    chunks = read_chunk_table(path)
    banks = sprite_banks(path)
    if bank not in banks or not 0 <= direction < SPRITE_DIRECTIONS or not 0 <= frame < SPRITE_FRAMES:
        sys.exit("%s has the banks %s, with the directions 0-%d and the frames 0-%d" % (
            name, ", ".join(str(number) for number in banks) or "none", SPRITE_DIRECTIONS - 1, SPRITE_FRAMES - 1))
    with open(path, "rb") as archive:
        archive.seek(chunks[bank * SPRITE_BANK][0] + (direction * SPRITE_FRAMES + frame) * SPRITE_FRAME)
        start, body, shadow, *edges = struct.unpack("<11I", archive.read(SPRITE_FRAME))
        if not body:
            sys.exit("%s bank %d direction %d frame %d: empty" % (name, bank, direction, frame))
        offset, size = chunks[bank * SPRITE_BANK + 1 + direction]
        archive.seek(offset)
        data = archive.read(size)
    # The table gives the rectangle of the body and the one of the shadow: left, top, right, bottom.
    left, top = min(edges[0], edges[4]), min(edges[1], edges[5])
    width, height = max(edges[2], edges[6]) - left + 1, max(edges[3], edges[7]) - top + 1
    pixels = bytearray(width * height * 4)
    draw_sprite(data, start, body, shadow, pixels, width, left, top)
    rows = [bytes(pixels[y * width * 4:(y + 1) * width * 4]) for y in range(height)]
    write_png(output or "%s_%d_%d_%d.png" % (name, bank, direction, frame), width, height, rows)
    return width, height


def write_picture(game, out, room, output):
    """Write a see-through picture of a room: each object in its colour, the walking zones in white.

    Put it over the background (chunk 0 of the archive) to see where the player can click and walk.
    """
    path = game_file(game, "Resource", room_archive(room) or "")
    info = [r for r in load_rooms(game) if r["id"] == room]
    if not info or not os.path.exists(path):
        sys.exit("room %d: not found" % room)
    width, height = info[0]["width"], info[0]["height"]
    chunks = read_chunk_table(path)
    with open(path, "rb") as archive:
        archive.seek(chunks[AREAS_CHUNK][0])
        areas = archive.read(chunks[AREAS_CHUNK][1])
        archive.seek(chunks[AREAS_CHUNK + 1][0])
        maps = archive.read(chunks[AREAS_CHUNK + 1][1])
    # The areas are runs of (area, length); the maps give the zone and the object of each area.
    pixels = bytearray()
    for area, length in struct.iter_unpack("<HH", areas):
        thing, zone = maps[0x10000 + area], maps[area]
        if thing:
            colour = OBJECT_COLOURS[thing % len(OBJECT_COLOURS)] + b"\xa0"
        else:
            colour = b"\xff\xff\xff\x50" if zone else b"\0\0\0\0"
        pixels += colour * length
        if len(pixels) >= width * height * 4:
            break
    rows = [bytes(pixels[y * width * 4:(y + 1) * width * 4]) for y in range(height)]
    write_png(output or "room%d.png" % room, width, height, rows)
    texts = load_texts(game)
    for thing in sorted({maps[0x10000 + area] for area, _ in struct.iter_unpack("<HH", areas)} - {0}):
        red, green, blue = OBJECT_COLOURS[thing % len(OBJECT_COLOURS)]
        name = object_name(texts, room, thing) or "(no name)"
        out.write("object %2d  colour %3d,%3d,%3d  %s\n" % (thing, red, green, blue, name))
    out.write("walking zones: white\n")


def extract_chunk(game, name, number, output):
    open(output or "%s.%d" % (name, number), "wb").write(read_chunk(game, name, number))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command",
                        choices=("rooms", "texts", "voices", "mouths", "sounds", "subtitles", "animations", "frame",
                                 "sheets", "routes", "sprites", "sprite", "picture", "chunks", "extract"))
    parser.add_argument("what", nargs="*",
                        help="rooms for texts; archives for animations, sheets and routes; a room for picture; "
                             "an archive for chunks; an archive and a chunk for extract; an archive, a chunk "
                             "and a frame for frame; an archive, a bank, a direction and a frame for sprite")
    parser.add_argument("--game", default=GAME, help="folder of the game")
    parser.add_argument("--cpp", action="store_true", help="with rooms: write them as lines of C++")
    parser.add_argument("-o", "--output")
    args = parser.parse_args()
    check_game(args.game)
    # The words of a command are numbers, but for the archive that some commands start with.
    if args.command in ("animations", "sheets", "routes", "chunks"):
        numbers = []
    elif args.command in ("texts", "picture"):
        numbers = args.what
    else:
        numbers = args.what[1:]
    if not all(word.isdigit() for word in numbers):
        parser.error("%s: these must be numbers: %s" % (args.command, " ".join(numbers)))

    if args.command == "extract":
        if len(args.what) != 2:
            parser.error("extract takes an archive and a chunk number")
        extract_chunk(args.game, args.what[0], int(args.what[1]), args.output)
        return
    if args.command == "frame":
        if len(args.what) != 3:
            parser.error("frame takes an archive, a chunk and a frame")
        numbers = [int(value) for value in args.what[1:]]
        left, top, width, height = write_frame(args.game, args.what[0], numbers[0], numbers[1], args.output)
        print("%d x %d pixels, at %d, %d in the room" % (width, height, left, top))
        return
    if args.command == "sheets":
        write_sheets(args.game, sys.stdout, args.what, args.output)
        return
    if args.command == "sprite":
        if len(args.what) != 4:
            parser.error("sprite takes an archive, a bank, a direction and a frame")
        numbers = [int(value) for value in args.what[1:]]
        width, height = write_sprite(args.game, args.what[0], numbers[0], numbers[1], numbers[2], args.output)
        print("%d x %d pixels" % (width, height))
        return
    if args.command == "picture":
        if len(args.what) != 1:
            parser.error("picture takes the number of a room")
        write_picture(args.game, sys.stdout, int(args.what[0]), args.output)
        return
    out = open(args.output, "w", encoding="utf-8", newline="\n") if args.output else sys.stdout
    if args.command == "rooms":
        (print_rooms_cpp if args.cpp else print_rooms)(args.game, out)
    elif args.command == "texts":
        print_texts(args.game, out, [int(room) for room in args.what])
    elif args.command == "voices":
        print_voices(args.game, out)
    elif args.command == "mouths":
        print_mouths(args.game, out)
    elif args.command == "sounds":
        print_sounds(args.game, out)
    elif args.command == "subtitles":
        print_subtitles(args.game, out)
    elif args.command == "routes":
        print_routes(args.game, out, args.what)
    elif args.command == "sprites":
        print_sprites(args.game, out)
    elif args.command == "animations":
        print_animations(args.game, out, args.what)
    elif args.command == "chunks":
        if len(args.what) != 1:
            parser.error("chunks takes the name of an archive")
        print_chunks(args.game, out, args.what[0])


if __name__ == "__main__":
    main()
