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

"""Make tables from the drafts of lift.py: what every scene of The Next BIG Thing loads, says and changes."""

import argparse
import bisect
import collections
import glob
import io
import os
import re
import struct
import sys

import files


# lift.py writes its drafts in the folder "out", next to the scripts.
DRAFTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
ROLES = {0: "background", 1: "areas", 2: "maps", 3: "routes"}
VERB_NAMES = {1: "kLook", 2: "kUse", 3: "kTalk", 4: "kGo"}
FLAG = re.compile(r"\b[A-F]\d\d_\w+(?:\[\d+\])?")
VIDEO = re.compile(r'openVideo\([^,]+, "DATAV\\\\(\w+\.000)"')


class Function:
    """A function of a draft: where it is, what the player does to run it, and its lines."""

    def __init__(self, scene, address, notes, body, owner="", name=""):
        self.scene = scene        # "A01", or None for the code that comes before the scenes
        self.address = address    # "436AD0"
        self.notes = notes        # ["go MANSION"]
        self.body = body          # [(depth, text)]
        self.owner = owner        # "engine" for a method of the engine object
        self.name = name          # "say", or "sub_436AD0" when it has no name yet
        self.result = "void"      # the type that the function returns
        self.parameters = ""      # "int a1, int a2"
        self.method = ""          # the name it has in the scene files: "lookLamp101"

    def label(self):
        """The address and what the function is: the action of the player, or the name of the scene files."""
        if self.notes:
            return "%s %s" % (self.address, "; ".join(self.notes))
        known = self.method and not self.method.endswith(self.address)
        return "%s %s" % (self.address, self.method) if known else self.address

    def statements(self):
        """Yield (conditions, text) for every statement, with the conditions that lead to it.

        An else branch gets the condition of its if, negated. A case gets "value == case".
        """
        stack = []    # [depth, condition, negated conditions, switch value, case]
        previous_case = False
        for depth, text in self.body:
            if text.startswith("}"):
                closed = stack.pop() if stack and stack[-1][0] == depth else None
                rest = text[1:].strip()
                if rest.startswith("else"):
                    negated = closed[2] + [closed[1]] if closed and closed[1] else []
                    match = re.match(r"else if \((.*)\) \{$", rest)
                    stack.append([depth, match.group(1) if match else "", negated, None, None])
                continue
            match = re.match(r"if \((.*)\) \{$", text)
            if match:
                stack.append([depth, match.group(1), [], None, None])
            elif re.match(r"switch \((.*)\) \{$", text):
                stack.append([depth, None, [], text[8:-3], None])
            elif text.endswith("{"):
                stack.append([depth, None, [], None, None])
            elif re.match(r"(case .*|default):$", text):
                value = text[5:-1] if text.startswith("case") else "other"
                if stack and stack[-1][3]:
                    stack[-1][4] = "%s or %s" % (stack[-1][4], value) if previous_case else value
                previous_case = True
                continue
            else:
                conditions = []
                for _, condition, negated, switch, case in stack:
                    conditions += [negate(other) for other in negated]
                    if condition:
                        conditions.append(condition)
                    if switch and case:
                        conditions.append("%s == %s" % (switch, case))
                yield conditions, text
            previous_case = False


def negate(condition):
    """The opposite of a condition, without piling up brackets."""
    if re.fullmatch(r"!\(.*\)", condition) and condition.count("(") == 1:
        return condition[2:-1]
    if re.fullmatch(r"![\w.\[\]]+", condition):
        return condition[1:]
    if re.fullmatch(r"[\w.\[\]]+", condition):
        return "!" + condition
    return "!(%s)" % condition


def read_installed(path):
    """Return what a scene installs, from the head of its draft: {201: "436AD0"} and {"sceneDraw": "4363C0"}."""
    numbered, named = {}, {}
    for line in open(path, encoding="utf-8"):
        if not line.startswith("//"):
            break
        match = re.match(r"//   functions\[(\d+)\] = sub_([0-9A-F]{6})", line)
        if match:
            numbered[int(match.group(1))] = match.group(2)
        match = re.match(r"//   (\w+) = sub_([0-9A-F]{6})", line)
        if match:
            named[match.group(1)] = match.group(2)
    return numbered, named


def read_draft(path):
    """Return the functions of one file written by lift.py."""
    name = os.path.basename(path)
    scene = name[6:-4] if name.startswith("scene_") else None
    functions = []
    notes, address, owner, name, signature, body = [], None, "", "", ("void", ""), None
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if body is not None:
            if line == "}":
                functions.append(Function(scene, address, notes, body, owner, name))
                functions[-1].result, functions[-1].parameters = signature
                notes, address, owner, body = [], None, "", None
            else:
                body.append((len(line) - len(line.lstrip("\t")), line.strip()))
        elif re.match(r"// [0-9A-F]{8}\b", line):
            address = line[5:11]
            match = re.search(r"method of (\w+)$", line)
            owner = match.group(1) if match else "an object" if "method of" in line else ""
        elif line.startswith("// ") and not line.startswith("//  "):
            notes = [note for note in line[3:].split("; ") if not note.startswith("Draft made")]
        elif address and line.endswith("{") and not line.startswith("\t"):
            match = re.match(r"(.*?)\s*(\w+)\((.*)\) \{$", line)
            name, signature = match.group(2), (match.group(1) or "void", match.group(3))
            body = []
        elif not line.strip():
            notes, address = [], None
    return functions


def read_drafts(folder):
    """Return the functions of every draft of a folder, the scenes first."""
    paths = sorted(glob.glob(os.path.join(folder, "scene_*.cpp")))
    if not paths:
        sys.exit("%s: no drafts here. Make them with: python lift.py scene all" % folder)
    functions = []
    for path in paths + [os.path.join(folder, "before_scenes.cpp")]:
        if os.path.exists(path):
            functions += read_draft(path)
    return functions


def scene_rooms(scene):
    """The rooms of a scene: "B00_B01" holds rooms 200 and 201."""
    archives = [part for part in scene.split("_") if re.fullmatch(r"[A-F]\d\d", part)]
    return [(ord(part[0]) - ord("A") + 1) * 100 + int(part[1:]) for part in archives]


def join(conditions):
    return "  if " + " && ".join(conditions) if conditions else ""


def number(text):
    """An argument of a call as a number, or None when it is not a constant."""
    text = text.strip()
    if re.fullmatch(r"-?\d+", text):
        return int(text)
    if re.fullmatch(r"0x[0-9A-Fa-f]+", text):
        return int(text, 16)
    return None


def arguments(text, name):
    """The arguments of the first call of a name in a statement, or None."""
    start = text.find(name + "(")
    if start < 0:
        return None
    depth, parts, current = 0, [], ""
    for character in text[start + len(name) + 1:]:
        if character == "(":
            depth += 1
        elif character == ")":
            if not depth:
                break
            depth -= 1
        if character == "," and not depth:
            parts.append(current.strip())
            current = ""
        else:
            current += character
    return parts + [current.strip()] if current.strip() or parts else []


def said(text):
    """The words of a line, which lift.py writes as a comment after the call that says it."""
    match = re.search(r'// "(.*)"$', text)
    return match.group(1) if match else None


def room_loads(function):
    """Return the archive that a function opens and what it loads from it: (chunk, kind, object, conditions)."""
    archive, loads = None, []
    for conditions, text in function.statements():
        match = re.search(r'ResourceFile\(L"(RESOURCE\.[A-F]\d\d)"', text)
        if match:
            archive = match.group(1)
        if not archive:
            continue
        # The first condition only says that the archive was opened.
        conditions = [c for c in conditions if not re.fullmatch(r"\*local_\w+", c)]
        call = arguments(text, "readChunk") or arguments(text, "readChunkInTwo")
        if call and number(call[0]) is not None:
            loads.append((call[0], ROLES.get(number(call[0]), "data"), "", conditions))
        call = arguments(text, "loadAlphaLayer")
        if call:
            loads.append((call[1], "alpha layer %s" % call[2], "", conditions))
        call = arguments(text, "loadAnimation")
        if call:
            loads.append((call[0], "animation", call[3].lstrip("&"), conditions))
    return archive, loads


def print_graphics(functions, out, game):
    """What every scene loads from the archive of its room, in the order of the original."""
    for function in functions:
        archive, loads = room_loads(function)
        if loads:
            out.write("scene %s  %s  loaded by %s\n" % (function.scene, archive, function.label()))
            for chunk, role, target, conditions in loads:
                out.write("  chunk %-4s %-14s %-24s%s\n" % (chunk, role, target, join(conditions)))
            out.write("\n")


def print_exits(functions, out, game):
    """Where the scenes send the player: the room and the way in."""
    for function in functions:
        for conditions, text in function.statements():
            call = arguments(text, "engine.goToRoom")
            if call is None:
                continue
            code = number(call[0])
            where = "room %d way in %d" % (code // 10, code % 10) if code is not None else call[0]
            out.write("%-8s %-44s -> %s%s\n" % (function.scene or "", function.label()[:44], where, join(conditions)))


def video_functions(functions):
    """Return {address: file} for the functions that play one video."""
    videos = {}
    for function in functions:
        names = {match.group(1) for _, text in function.statements() for match in VIDEO.finditer(text)}
        if len(names) == 1:
            videos[function.address] = names.pop()
    return videos


def print_videos(functions, out, game):
    """The videos that every scene opens, and the frames it plays: engine.playVideo(slot, ?, first, last)."""
    videos = video_functions(functions)
    for function in functions:
        if not function.scene:
            continue
        opened = ""
        for conditions, text in function.statements():
            match = VIDEO.search(text)
            called = [address for address in re.findall(r"\bsub_([0-9A-F]{6})\(", text) if address in videos]
            if match:
                opened = match.group(1)
            for video in [match.group(1)] if match else [videos[address] for address in called]:
                out.write("%-8s %-44s %s%s\n" % (function.scene, function.label()[:44], video, join(conditions)))
            call = arguments(text, "engine.playVideo")
            if call:
                # The video is often opened in the condition around the call.
                inside = [VIDEO.search(condition) for condition in conditions]
                video = ([found.group(1) for found in inside if found] + [opened or "(already open)"])[0]
                others = [condition for condition, found in zip(conditions, inside) if not found]
                frames = "from frame %s to %s" % (call[2], "the end" if call[3] == "0" else call[3])
                out.write("%-8s %-44s %-9s %s%s\n" % (
                    function.scene, function.label()[:44], video, frames, join(others)))


def print_sounds(functions, out, game):
    """The sounds that every scene plays: SND_Reproducir(kind, ?, slot, ...)."""
    banks = {}
    for function in functions:
        if not function.scene:
            continue
        for conditions, text in function.statements():
            call = arguments(text, "SND_Reproducir")
            if not call or number(call[2]) is None:
                continue
            chapter = scene_rooms(function.scene)[0] // 100 if scene_rooms(function.scene) else 0
            if chapter not in banks:
                path = files.game_file(game, "Resource", "RESOURCE.S%02d" % chapter)
                banks[chapter] = files.load_named(path) if os.path.exists(path) else []
            slot = number(call[2])
            name = banks[chapter][slot][0] if 0 <= slot < len(banks[chapter]) else ""
            out.write("%-8s %-44s kind %s  channel %2s  slot %3d  %s%s\n" % (
                function.scene, function.label()[:44], call[0], call[1], slot, name or "(no name)", join(conditions)))


def identifier(name):
    """A name of the game as a C++ constant: "TAPE RECORDER" becomes kTapeRecorder."""
    words = re.findall(r"[A-Za-z0-9]+", name)
    return "k" + "".join(word.capitalize() for word in words) if words else "kNoName"


def item_frames(functions):
    """Return {(chapter, item): (picture, first frame, last frame, icon)} from the calls of chapter.setItem.

    Each chapter sets its items when it starts. The frames are the ones of the close-up of the
    item in the video of the items of the chapter (VA00.000, VB00.000...).
    """
    frames = {}
    # The code of a chapter starts at the function that the log calls X00_Initialize_Chapter_NN.
    starts = sorted((int(function.address, 16), int(match.group(1))) for function in functions
                    for match in [re.match(r"[A-F]00_Initialize_Chapter_(\d+)", function.name)] if match)
    for function in functions:
        before = [chapter for address, chapter in starts if address <= int(function.address, 16)]
        chapter = before[-1] if before else 1
        for _, text in function.statements():
            call = arguments(text, "chapter.setItem")
            if call and len(call) == 5 and all(number(part) is not None for part in call):
                values = [number(part) for part in call]
                frames[(chapter, values[0])] = tuple(values[1:])
    return frames


def print_items(functions, out, game):
    """The inventory items of every chapter, and where the player gets and loses them."""
    texts = files.load_texts(game)
    frames = item_frames(functions)
    for chapter in range(1, 7):
        items = {}
        for identifier_, (text, _, _) in texts.items():
            if identifier_ // 1000 == chapter * 10000 + files.HOTSPOT_NAMES and not identifier_ % 10:
                items[identifier_ % 1000 // 10] = text
        if not items:
            continue
        video = "V%c00.000" % (ord("A") + chapter - 1)
        out.write("// Chapter %d. The close-ups are frames of %s.\nenum Item%d {\n" % (chapter, video, chapter))
        for item, name in sorted(items.items()):
            shown = ""
            if (chapter, item) in frames:
                shown = ": picture %d, close-up in frames %d-%d, icon %d" % frames[(chapter, item)]
            out.write("\t%s = %d, // %s%s\n" % (identifier(name), item, name, shown))
        out.write("};\n\n")
    for function in functions:
        for conditions, text in function.statements():
            for verb in ("addItem", "removeItem"):
                call = arguments(text, verb)
                if call is None or not function.scene or not scene_rooms(function.scene):
                    continue
                room = scene_rooms(function.scene)[0]
                name = files.item_name(texts, room, number(call[0])) if number(call[0]) is not None else call[0]
                out.write("%-8s %-44s %-10s %s%s\n" % (
                    function.scene, function.label()[:44], verb, name, join(conditions)))


def print_flags(functions, out, game):
    """Every variable of a scene: the functions that change it and the ones that read it."""
    writes = collections.defaultdict(list)
    reads = collections.defaultdict(list)
    for function in functions:
        for conditions, text in function.statements():
            target = re.match(r"(%s)(?: [-+|&]?= |\+\+|--)" % FLAG.pattern, text)
            if target:
                rest = text[target.end():] if "=" in target.group() else text[len(target.group(1)):]
                value = rest.rstrip(";")
                writes[target.group(1)].append("%s (= %s)" % (function.label(), value))
            for flag in set(FLAG.findall(text[target.end():] if target else text)):
                reads[flag].append(function.label())
            for condition in conditions:
                for flag in set(FLAG.findall(condition)):
                    if function.label() not in reads[flag]:
                        reads[flag].append(function.label())

    def order(flag):
        return [int(part) if part.isdigit() else part for part in re.split(r"(\d+)", flag)]

    for flag in sorted(set(writes) | set(reads), key=order):
        out.write("%s\n" % flag)
        for label in dict.fromkeys(writes[flag]):
            out.write("    changed by %s\n" % label)
        for label in dict.fromkeys(reads[flag]):
            out.write("    read by    %s\n" % label)
        out.write("\n")


def print_choices(functions, out, game):
    """The lines the player can choose from: texts.setOption(?, slot, shown, place, line, answer, ...)."""
    texts = files.load_texts(game)
    for function in functions:
        options = []
        for conditions, text in function.statements():
            call = arguments(text, "texts.setOption")
            if call and len(call) >= 10 and all(number(part) is not None for part in call[:10]):
                values = [number(part) for part in call[:10]]
                line = files.text_id(values[4], values[5], values[6])
                answer = files.text_id(values[7], values[8], values[9]) if values[8] or values[9] else None
                options.append((values[1], line, answer, conditions))
        if options:
            out.write("scene %s  menu filled by %s\n" % (function.scene, function.label()))
            for slot, line, answer, conditions in options:
                out.write("  option %2d  %8d  %s%s\n" % (slot, line, texts.get(line, ("?",))[0], join(conditions)))
                if answer:
                    out.write("             %8d  -> %s\n" % (answer, texts.get(answer, ("?",))[0]))
            out.write("\n")


def print_moves(functions, out, game):
    """Where the player walks and is placed, and how long the scenes wait."""
    for function in functions:
        if not function.scene:
            continue
        for conditions, text in function.statements():
            for name, words in (("engine.walkTo", "walk to"), ("engine.placePlayer", "place at")):
                call = arguments(text, name)
                if call:
                    point = call[2:5] if name == "engine.walkTo" else call[:3]
                    out.write("%-8s %-44s %-9s %s, %s facing %s%s\n" % (
                        function.scene, function.label()[:44], words, point[0], point[1], point[2], join(conditions)))
            call = arguments(text, "(*wait)")
            if call:
                out.write("%-8s %-44s %-9s %s ms%s\n" % (
                    function.scene, function.label()[:44], "wait", call[0], join(conditions)))


def print_frames(functions, out, game):
    """The frames that the scenes show of every animation, function by function."""
    frames = collections.defaultdict(lambda: collections.defaultdict(list))
    for function in functions:
        if not function.scene:
            continue
        for _, text in function.statements():
            for target, value in re.findall(r"([\w.\[\]]+)\.SetFrame\((.*)\);", text):
                if value not in frames[(function.scene, target)][function.label()]:
                    frames[(function.scene, target)][function.label()].append(value)
    for (scene, target), users in sorted(frames.items()):
        out.write("%s  %s\n" % (scene, target))
        for label, values in users.items():
            numbers = sorted(int(value) for value in values if value.isdigit())
            others = [value for value in values if not value.isdigit()]
            out.write("    %-44s %s\n" % (label[:44], ", ".join([str(n) for n in numbers] + others)))
        out.write("\n")


def print_zones(functions, out, game):
    """When the scenes change the walking zones or the objects of a room: engine.changeMaps(count, list)."""
    texts = files.load_texts(game)
    for function in functions:
        values = {}
        for conditions, text in function.statements():
            match = re.match(r"local_([0-9A-F]+) = (\d+);$", text)
            if match:
                values[int(match.group(1), 16)] = int(match.group(2))
                continue
            call = arguments(text, "engine.changeMaps")
            if not call or not function.scene:
                continue
            count = re.match(r"local_([0-9A-F]+)$", call[0])
            first = re.match(r"&local_([0-9A-F]+)$", call[1])
            count = values.get(int(count.group(1), 16)) if count else number(call[0])
            if count is None or not first:
                out.write("%-8s %-44s %s%s\n" % (function.scene, function.label()[:44], text, join(conditions)))
                continue
            # The list is on the stack: the map, the old value and the new one, a byte each.
            start = int(first.group(1), 16)
            for entry in range(count):
                kind, old, new = (values.get(start - entry * 3 - offset) for offset in range(3))
                if None in (kind, old, new):
                    what = "?"
                elif kind:
                    room = scene_rooms(function.scene)[0] if scene_rooms(function.scene) else 0
                    what = "object %d (%s) becomes %d" % (old, files.object_name(texts, room, old) or "no name", new)
                else:
                    what = "zone %d becomes %d" % (old, new)
                out.write("%-8s %-44s %s%s\n" % (function.scene, function.label()[:44], what, join(conditions)))


def print_gestures(functions, out, game):
    """The animations that take the place of the player: engine.drawPlayerAnimation(animation)."""
    for function in functions:
        if not function.scene:
            continue
        drawn = []
        for _, text in function.statements():
            call = arguments(text, "engine.drawPlayerAnimation")
            if call and call[0].lstrip("&") not in drawn:
                drawn.append(call[0].lstrip("&"))
        if drawn:
            out.write("%-8s %-44s %s\n" % (function.scene, function.label()[:44], ", ".join(drawn)))


def print_statistics(functions, out, game):
    """The counters of the game (PS_iStatisticsTable) and the functions that change them."""
    changes = collections.defaultdict(list)
    for function in functions:
        for conditions, text in function.statements():
            match = re.match(r"PS_iStatisticsTable\[(\d+)\](.*);$", text)
            if match:
                where = "%s %s" % (function.scene or "engine", function.label())
                change = "%-54s %s%s" % (where[:54], match.group(2).strip(), join(conditions))
                changes[int(match.group(1))].append(change)
    for slot in sorted(changes):
        out.write("counter %d\n" % slot)
        for change in changes[slot]:
            out.write("    %s\n" % change)
        out.write("\n")


def named_texts(text, texts):
    """The ids of the texts that a statement names with numbers.

    They are the text of its comment and, for an option of a menu, its answer.
    """
    call = arguments(text, "texts.setOption")
    if call and len(call) >= 10 and all(number(part) is not None for part in call[4:10]):
        values = [number(part) for part in call[4:10]]
        answer = [files.text_id(*values[3:])] if values[4] or values[5] else []
        return [files.text_id(*values[:3])] + answer
    words = said(text)
    if words is None:
        return []
    numbers = [int(found) for found in re.findall(r"(?<![\w.])\d+(?![\w.])", text[:text.rfind(' // "')])]
    for index in range(len(numbers) - 2):
        identifier_ = files.text_id(*numbers[index:index + 3])
        if texts.get(identifier_, ("",))[0] == words:
            return [identifier_]
    return []


def lines_index(functions, texts):
    """Return {text id: [functions that name it]} and the (room, group) pairs whose index is computed."""
    index = collections.defaultdict(list)
    computed = set()
    groups = {identifier_ // 1000 for identifier_ in texts}
    for function in functions:
        where = "%s %s" % (function.scene or "engine", function.label())
        for _, text in function.statements():
            for identifier_ in named_texts(text, texts):
                if where not in index[identifier_]:
                    index[identifier_].append(where)
            # A room and a group followed by something that is not a number: any line of the group can be said.
            for found in re.finditer(r"\((?:[^()]*, )?(\d+), (\d+), (?!\d+[,)])", text):
                if int(found.group(1)) * 100 + int(found.group(2)) in groups:
                    computed.add(int(found.group(1)) * 100 + int(found.group(2)))
    return index, computed


def voiced_texts(game):
    """The ids of the texts that have a voice."""
    voiced = set()
    for path in glob.glob(files.game_file(game, "Dataa", "DATAA*.000")):
        voiced |= {int(name[:8]) for name, _, _, _ in files.load_named(path) if re.fullmatch(r"\d{8}\.mp3", name)}
    return voiced


def print_lines(functions, out, game):
    """Every text that a function names, with the functions that say it."""
    texts = files.load_texts(game)
    index, _ = lines_index(functions, texts)
    for identifier_ in sorted(index):
        out.write("%8d  %s\n" % (identifier_, texts.get(identifier_, ("?",))[0]))
        for where in index[identifier_]:
            out.write("              %s\n" % where)


def print_unused(functions, out, game):
    """The texts that no function names: cut content, or lines that are said through a computed number.

    Left out: the names of the objects, the lines of the videos, the other variants of a line that
    is named, and the groups that some call reaches with a computed index.
    """
    texts = files.load_texts(game)
    index, computed = lines_index(functions, texts)
    named = {identifier_ // 10 for identifier_ in index}
    for path in glob.glob(files.game_file(game, "Datav", "*.001")):
        named |= {identifier_ // 10 for _, identifier_, _ in files.load_subtitles(path)}
    voiced = voiced_texts(game)
    for identifier_ in sorted(texts):
        group = identifier_ % 100000 // 1000
        if group == files.HOTSPOT_NAMES or identifier_ // 10 in named or identifier_ // 1000 in computed:
            continue
        out.write("%8d  %-5s  %s\n" % (identifier_, "voice" if identifier_ in voiced else "", texts[identifier_][0]))


def print_unvoiced(functions, out, game):
    """The lines that a function says but that have no voice."""
    texts = files.load_texts(game)
    index, _ = lines_index(functions, texts)
    voiced = voiced_texts(game)
    for identifier_ in sorted(index):
        if identifier_ not in voiced and identifier_ in texts:
            out.write("%8d  %-52s %s\n" % (identifier_, index[identifier_][0][:52], texts[identifier_][0]))


def print_speakers(functions, out, game):
    """Who says the lines: for every speaker number, the objects the player talks to when it speaks.

    The player is the speaker that turns up with every object. The colours are the ones that the
    original sets with texts.setLineColor(number, blue, green, red).
    """
    texts = files.load_texts(game)
    totals = collections.Counter(speaker for _, speaker, _ in texts.values())
    heard = collections.defaultdict(collections.Counter)
    colours = {}
    for function in functions:
        talking = [note[5:] for note in function.notes if note.startswith("talk ")]
        for _, text in function.statements():
            call = arguments(text, "texts.setLineColor")
            if call and all(number(part) is not None for part in call[:4]):
                colours[number(call[0])] = tuple(number(part) for part in call[1:4])
            for identifier_ in named_texts(text, texts) if talking else []:
                for name in talking:
                    heard[texts[identifier_][1]][name] += 1
    for speaker in sorted(totals):
        names = ", ".join("%s (%d)" % pair for pair in heard[speaker].most_common(4))
        colour = "  colour (blue, green, red) %d, %d, %d" % colours[speaker] if speaker in colours else ""
        out.write("speaker %2d  %4d texts%s  %s\n" % (speaker, totals[speaker], colour, names))


def print_puzzles(functions, out, game):
    """What opens what, as a graph for Graphviz: an action changes a variable that another action reads."""
    writers = collections.defaultdict(set)
    readers = collections.defaultdict(set)
    for function in functions:
        if not function.scene:
            continue
        node = "%s %s" % (function.scene, "; ".join(function.notes) or function.address)
        for conditions, text in function.statements():
            target = re.match(r"(%s)(?: [-+|&]?= |\+\+|--)" % FLAG.pattern, text)
            if target:
                writers[target.group(1)].add(node)
            for condition in conditions:
                for flag in FLAG.findall(condition):
                    readers[flag].add(node)
    out.write("digraph puzzles {\n\trankdir=LR;\n\tnode [shape=box];\n")
    edges = set()
    for flag in sorted(writers):
        for writer in sorted(writers[flag]):
            for reader in sorted(readers[flag] - {writer}):
                edges.add((writer, reader, flag))
    for writer, reader, flag in sorted(edges):
        out.write('\t"%s" -> "%s" [label="%s"];\n' % (writer.replace('"', "'"), reader.replace('"', "'"), flag))
    out.write("}\n")


def call_counts(functions):
    """How many times every function is called, by name."""
    counts = collections.Counter()
    for function in functions:
        for _, text in function.statements():
            counts.update(re.findall(r"(\w+)\(", text))
    return counts


def print_engine(functions, out, game):
    """The functions of the original engine, object by object: name, size and how often they are called."""
    counts = call_counts(functions)
    owners = collections.defaultdict(list)
    for function in functions:
        if not function.scene:
            owners[function.owner or "functions without an object"].append(function)
    for owner in sorted(owners, key=lambda name: -len(owners[name])):
        named = sum(1 for function in owners[owner] if not function.name.startswith("sub_"))
        out.write("%s: %d functions, %d with a name\n" % (owner, len(owners[owner]), named))
        for function in sorted(owners[owner], key=lambda f: -counts[f.name]):
            out.write("    %-28s %s  %4d lines  called %4d times\n" % (
                function.name, function.address, len(function.body), counts[function.name]))
        out.write("\n")


def read_notes():
    """Return {name: note} from symbols.txt, the file of names that lift.py reads."""
    notes = {}
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "symbols.txt")
    for line in open(path, encoding="utf-8") if os.path.exists(path) else []:
        match = re.match(r"[0-9A-F]+ +(\S+)\s*(?:#\s*(.*))?$", line)
        if match and match.group(2):
            notes[match.group(1)] = match.group(2)
    return notes


def print_api(functions, out, game):
    """The functions of the original engine that the scenes call, as C++ declarations, most used first.

    It is the list of what an engine needs for the scenes; the comment gives the address, the
    number of calls from the scenes and the note of symbols.txt.
    """
    counts = collections.Counter()
    for function in functions:
        if function.scene:
            for _, text in function.statements():
                counts.update(re.findall(r"(\w+)\(", text))
    notes = read_notes()
    owners = collections.defaultdict(list)
    for function in functions:
        if not function.scene and counts[function.name]:
            owners[function.owner or "functions without an object"].append(function)
    for owner in sorted(owners, key=lambda name: -sum(counts[f.name] for f in owners[name])):
        out.write("// %s\n" % owner)
        for function in sorted(owners[owner], key=lambda f: -counts[f.name]):
            declaration = "%s %s(%s);" % (function.result, function.name, function.parameters)
            note = notes.get(function.name, "")
            out.write("%-58s // %s, %d calls%s\n" % (
                declaration, function.address, counts[function.name], ": " + note if note else ""))
        out.write("\n")


def print_strings(functions, out, game):
    """The functions of the original engine that have no name yet, with the strings they use: hints for a name."""
    for function in functions:
        if function.scene or not function.name.startswith("sub_"):
            continue
        strings = []
        for _, text in function.statements():
            for found in re.findall(r'L?"((?:[^"\\]|\\.)+)"', text.split(' // "')[0]):
                if found not in strings:
                    strings.append(found)
        if strings:
            out.write("%s  %s\n" % (function.address, "  |  ".join(strings)[:200]))


class Zones:
    """The walking zone of every point of a room, read from the areas and the maps of its archive."""

    def __init__(self, game, room):
        path = files.game_file(game, "Resource", files.room_archive(room))
        chunks = files.read_chunk_table(path)
        with open(path, "rb") as archive:
            archive.seek(chunks[files.AREAS_CHUNK][0])
            areas = archive.read(chunks[files.AREAS_CHUNK][1])
            archive.seek(chunks[files.AREAS_CHUNK + 1][0])
            self.maps = archive.read(0x10000)
        self.width = room_sizes(game)[room][0]
        self.ends, self.areas = [], []
        end = 0
        for area, length in struct.iter_unpack("<HH", areas):
            end += length
            self.ends.append(end)
            self.areas.append(area)

    def at(self, x, y):
        """The zone of a point, or None when the point is outside the room."""
        index = bisect.bisect_right(self.ends, y * self.width + x)
        if not 0 <= x < self.width or y < 0 or index >= len(self.areas):
            return None
        return self.maps[self.areas[index]]


def room_sizes(game, cache={}):
    """Return {room: (width, height)} from RESOURCE.TAB."""
    if game not in cache:
        cache[game] = {room["id"]: (room["width"], room["height"]) for room in files.load_rooms(game)}
    return cache[game]


def print_check(functions, out, game):
    """Compare what the scenes do with the files of the game, and list what does not match.

    An animation must be an animation chunk and an alpha layer a DDS chunk; a room, a line, an
    item, a sound and a video that a scene names must exist; a frame must be one of the frames
    of its animation; a point where the player is sent or placed must be in a walking zone; the
    close-up of an item must be inside the video of the items.
    """
    texts = files.load_texts(game)
    rooms = {room["id"] for room in files.load_rooms(game)}
    tables_, kinds, banks, zones = {}, {}, {}, {}
    counts = collections.Counter()
    problems = []
    # The animations of every scene: the chunk that each object was loaded from.
    loaded = {}
    for function in functions:
        archive = None
        for _, text in function.statements():
            match = re.search(r'ResourceFile\(L"(RESOURCE\.[A-F]\d\d)"', text)
            archive = match.group(1) if match else archive
            call = arguments(text, "loadAnimation")
            if call and archive and number(call[0]) is not None:
                loaded.setdefault((function.scene, call[3].lstrip("&")), set()).add((archive, number(call[0])))

    def frame_count(archive, number_):
        """The number of frames of an animation chunk."""
        offset, size = tables_[archive][number_]
        with open(files.game_file(game, "Resource", archive), "rb") as opened:
            opened.seek(offset)
            return len(files.read_frames(opened.read(min(size, 2 + 14 * 4096))) or [])

    def walkable(scene, x, y):
        """True when a point is in a walking zone of a room of the scene."""
        for room in scene_rooms(scene):
            path = files.game_file(game, "Resource", files.room_archive(room) or "")
            if room not in zones:
                # A room has its areas in runs of four bytes and nine maps of 65536 bytes.
                sizes = [size for _, size in files.read_chunk_table(path)] if os.path.exists(path) else []
                real = room in room_sizes(game) and len(sizes) > 3 and not sizes[1] % 4 and sizes[2] == 9 * 0x10000
                zones[room] = Zones(game, room) if real else None
            if zones[room] and zones[room].at(x, y):
                return True
        return False

    def chunk(archive, number_):
        """What a chunk of a room archive is: "animation", or the kind that files.py gives."""
        if archive not in tables_:
            path = files.game_file(game, "Resource", archive)
            tables_[archive] = files.read_chunk_table(path) if os.path.exists(path) else []
        if number_ >= len(tables_[archive]):
            return "missing"
        if (archive, number_) not in kinds:
            offset, size = tables_[archive][number_]
            with open(files.game_file(game, "Resource", archive), "rb") as opened:
                opened.seek(offset)
                head = opened.read(min(size, 2 + 14 * 4096))
            kinds[(archive, number_)] = "animation" if files.read_frames(head) else files.chunk_kind(head[:4])
        return kinds[(archive, number_)]

    def expect(kind, good, function, what):
        counts[kind] += 1
        if not good:
            problems.append("%-10s %-8s %-44s %s" % (kind, function.scene or "engine", function.label()[:44], what))

    for function in functions:
        archive = None
        for _, text in function.statements():
            match = re.search(r'ResourceFile\(L"(RESOURCE\.[A-F]\d\d)"', text)
            archive = match.group(1) if match else archive
            call = arguments(text, "loadAnimation")
            if call and archive and number(call[0]) is not None:
                found = chunk(archive, number(call[0]))
                expect("animation", found == "animation", function, "%s chunk %s is %s" % (archive, call[0], found))
            call = arguments(text, "loadAlphaLayer")
            if call and archive and number(call[1]) is not None:
                found = chunk(archive, number(call[1]))
                expect("layer", found == "DDS texture", function, "%s chunk %s is %s" % (archive, call[1], found))
            for target, value in re.findall(r"([\w.\[\]]+)\.SetFrame\((\d+)\);", text):
                # A scene can load an object from one chunk or another: the longest one counts.
                sources = loaded.get((function.scene, target), ())
                sources = [source for source in sources if chunk(*source) == "animation"]
                if sources:
                    frames = max(frame_count(*source) for source in sources)
                    problem = "%s has %d frames, not %s" % (target, frames, value)
                    expect("frame", int(value) < frames, function, problem)
            for name, first in (("engine.walkTo", 2), ("engine.placePlayer", 0)):
                call = arguments(text, name)
                if call and function.scene and number(call[first]) is not None and number(call[first + 1]) is not None:
                    x, y = number(call[first]), number(call[first + 1])
                    kind = "walk" if first else "place"
                    expect(kind, walkable(function.scene, x, y), function, "%d, %d is not in a walking zone" % (x, y))
            match = VIDEO.search(text)
            if match:
                found = os.path.exists(files.game_file(game, "Datav", match.group(1)))
                expect("video", found, function, "%s is not in Datav" % match.group(1))
            call = arguments(text, "engine.goToRoom")
            if call and number(call[0]) is not None:
                room = number(call[0]) // 10
                archive_ = files.room_archive(room)
                known = room in rooms or bool(archive_ and os.path.exists(files.game_file(game, "Resource", archive_)))
                expect("exit", known, function, "room %d has no archive and is not in RESOURCE.TAB" % room)
            call = arguments(text, "texts.setOption")
            if call and len(call) >= 10 and all(number(part) is not None for part in call[4:10]):
                values = [number(part) for part in call[4:10]]
                # An answer of group 0 and index 0 means that the line has no answer.
                ids = [files.text_id(*values[:3])] + ([files.text_id(*values[3:])] if values[4] or values[5] else [])
                for identifier_ in ids:
                    expect("option", identifier_ in texts, function, "text %d does not exist" % identifier_)
            call = arguments(text, "engine.say") if text.startswith("engine.say(") else None
            if call and len(call) == 3 and all(number(part) is not None for part in call):
                room, group, index = [number(part) for part in call]
                identifier_ = files.text_id(room, group, index)
                # The original shows nothing when the text does not exist. A room from 1 to 6 often
                # stands for the lines of that chapter, which are under room 100, 200...
                other = files.text_id(room * 100, group, index) if 0 < room < 10 else 0
                hint = '; %d is "%s"' % (other, texts[other][0][:60]) if other in texts else ""
                expect("line", identifier_ in texts, function, "text %d does not exist%s" % (identifier_, hint))
            for verb in ("addItem", "removeItem"):
                call = arguments(text, "chapter." + verb)
                if call and function.scene and scene_rooms(function.scene) and number(call[0]) is not None:
                    room = scene_rooms(function.scene)[0]
                    named = files.text_id(room // 100 * 100, files.HOTSPOT_NAMES, number(call[0])) in texts
                    expect("item", named, function, "item %s has no name" % call[0])
            call = arguments(text, "SND_Reproducir")
            effect = call and call[0] == "2" and number(call[2]) is not None
            if effect and function.scene and scene_rooms(function.scene):
                # A scene with rooms of two chapters can use the sounds of either.
                chapters = sorted({room // 100 for room in scene_rooms(function.scene)})
                slot = number(call[2])
                good = False
                for chapter in chapters:
                    if chapter not in banks:
                        path = files.game_file(game, "Resource", "RESOURCE.S%02d" % chapter)
                        banks[chapter] = files.load_named(path) if os.path.exists(path) else []
                    good = good or (0 <= slot < len(banks[chapter]) and banks[chapter][slot][0] != "null.wav")
                archives = " or ".join("RESOURCE.S%02d" % chapter for chapter in chapters)
                expect("sound", good, function, "slot %d of %s is empty" % (slot, archives))
    # The close-up of an item must be inside a video of the items of its chapter: the ones that
    # the original opens in slot 0. An item without a close-up has frames 0-0.
    videos = collections.defaultdict(dict)
    for function in functions:
        for _, text in function.statements():
            match = re.search(r'openVideo\(0, "DATAV\\\\(V([A-F])\d\d\.000)"', text)
            path = files.game_file(game, "Datav", match.group(1)) if match else ""
            if os.path.exists(path):
                with open(path, "rb") as opened:
                    length = struct.unpack_from("<I", opened.read(12), 8)[0]
                videos[ord(match.group(2)) - ord("A") + 1][match.group(1)] = length
    for (chapter, item), (_, first, last, _) in sorted(item_frames(functions).items()):
        if not first and not last:
            continue
        counts["close-up"] += 1
        # The frames of a video are counted from 1.
        if not any(1 <= first <= last <= length for length in videos[chapter].values()):
            have = ", ".join("%s has %d" % pair for pair in sorted(videos[chapter].items()))
            problems.append("%-10s chapter %d item %d: frames %d-%d, but %s" % (
                "close-up", chapter, item, first, last, have or "the chapter has no video of the items"))
    for kind in sorted(counts):
        wrong = sum(1 for problem in problems if problem.startswith(kind))
        out.write("%-10s %5d checked, %d do not match\n" % (kind, counts[kind], wrong))
    out.write("\n")
    for problem in problems:
        out.write(problem + "\n")


def role(function, installed):
    """What a function of a scene is for, when its shape tells it."""
    if function.notes:
        return "; ".join(function.notes)
    for name, address in installed.items():
        if address == function.address:
            return name
    texts_ = [text for _, text in function.statements()]
    calls = [text for text in texts_ if "(" in text]
    if any("ResourceFile(" in text for text in texts_):
        return "loads the room"
    if any("functions[" in text and "= &sub_" in text for text in texts_):
        return "installs the functions of the scene"
    if len(calls) == 1 and "texts.startLine(" in calls[0]:
        return "a line of another character"
    # A condition is not a statement: this looks at every line of the function.
    lines = [text for _, text in function.body]
    targets = {found for text in texts_ for found in re.findall(r"([\w.\[\]]+)\.SetFrame\(", text)}
    if len(targets) == 1 and any("randomBlink(" in text for text in lines):
        return "moves the mouth of %s" % targets.pop()
    if len(targets) == 1 and all(".SetFrame(" in text for text in calls):
        return "sets the frame of %s" % targets.pop()
    loop = [text for depth, text in function.body if text.startswith("while (")]
    drawing = ("(*sceneAnimate)", "(*sceneDraw)", "(*updateLines)", "engine.updateScreen")
    if len(loop) == 1 and calls and all(text.startswith(drawing) for text in calls):
        return "waits %s" % loop[0][:-2].replace("while", "while", 1)
    videos = {match.group(1) for text in lines for match in VIDEO.finditer(text)}
    if len(videos) == 1 and any("engine.playVideo(" in text for text in texts_) and len(texts_) <= 12:
        return "plays the video %s" % videos.pop()
    if len(calls) == 2 and calls[0].startswith("engine.say(") and calls[1] == "waitItemLine();":
        return "says a line over the close-up of an item"
    drawn = {found for text in texts_ for found in re.findall(r"([\w.\[\]]+)\.DrawFrame\(", text)}
    if len(drawn) == 1 and any(text.startswith("engine.updateLine(") for text in texts_) and len(texts_) <= 6:
        return "draws %s while it talks" % drawn.pop()
    gestures = set()
    for text in texts_:
        call = arguments(text, "engine.drawPlayerAnimation")
        if call:
            gestures.add(call[0].lstrip("&"))
    starts = any(text == "player.startPlayerAnimation();" for text in texts_)
    if len(gestures) == 1 and starts and not any(said(text) for text in texts_):
        return "plays the gesture %s of the player" % gestures.pop()
    return ""


def print_calls(functions, out, game, drafts=DRAFTS):
    """Every function of every scene: its name in the scene files, its purpose, who calls it and what it calls."""
    by_scene = collections.defaultdict(list)
    for function in functions:
        if function.scene:
            by_scene[function.scene].append(function)
    for scene in sorted(by_scene):
        installed = read_installed(os.path.join(drafts, "scene_%s.cpp" % scene))[1]
        local = {function.address for function in by_scene[scene]}
        callees = {}
        callers = collections.defaultdict(list)
        for function in by_scene[scene]:
            found = []
            for _, text in function.statements():
                for address in re.findall(r"\bsub_([0-9A-F]{6})\(", text):
                    if address in local and address not in found:
                        found.append(address)
            callees[function.address] = found
            for address in found:
                callers[address].append(function.address)
        names = {function.address: function.method or function.address for function in by_scene[scene]}
        out.write("scene %s\n" % scene)
        for function in by_scene[scene]:
            purpose = role(function, installed)
            out.write("  %s  %s%s\n" % (function.address, names[function.address], ": " + purpose if purpose else ""))
            if callers[function.address]:
                out.write("      called by %s\n" % ", ".join(names[address] for address in callers[function.address]))
            if callees[function.address]:
                out.write("      calls     %s\n" % ", ".join(names[address] for address in callees[function.address]))
        out.write("\n")


def print_state(functions, out, game, drafts=DRAFTS):
    """The variables that the original saves, as a C++ structure."""
    path = os.path.join(drafts, "saved_names.txt")
    if not os.path.exists(path):
        sys.exit("%s: not found. Make it with: python lift.py scene all" % path)
    out.write("// The variables that the original saves, sorted by address.\nstruct State {\n")
    used = collections.Counter()
    for line in open(path, encoding="utf-8"):
        match = re.match(r"([0-9A-F]+) +(\d+) +(\S+)", line)
        if not match:
            continue
        size, name = int(match.group(2)), match.group(3)
        short = re.sub(r"\W", "_", name.split(".")[-1])
        used[short] += 1
        if used[short] > 1:
            short = re.sub(r"\W", "_", name)
        kind = {1: "byte %s;", 2: "uint16 %s;", 4: "uint32 %s;"}.get(size, "byte %%s[%d];" % size) % short
        out.write("\t%-40s // %s\n" % (kind, name))
    out.write("};\n")


def room_functions(functions, drafts, room):
    """Return the scene of a room, the functions it installs by number, and all its functions by address."""
    for path in sorted(glob.glob(os.path.join(drafts, "scene_*.cpp"))):
        scene = os.path.basename(path)[6:-4]
        if room in scene_rooms(scene):
            return scene, read_installed(path)[0], {f.address: f for f in functions if f.scene == scene}
    return None, {}, {}


def room_actions(room, texts):
    """Yield (hotspot, hotspot name, verb, item, item name, function number) for a room of RESOURCE.TAB."""
    for thing in room["objects"]:
        name = files.object_name(texts, room["id"], thing["id"])
        for hotspot, verb, function, _ in room["actions"]:
            if hotspot == thing["id"]:
                yield thing["id"], name, verb, 0, "", function
        for hotspot, item, function, _ in room["items"]:
            if hotspot == thing["id"]:
                yield thing["id"], name, 2, item, files.item_name(texts, room["id"], item), function


OTHER_SAY = re.compile(r'(\w+)\((\d+), (\d+), (\d+)\);( // ".*")?$')
WAIT_PLAYER_LINE = "(*waitPlayerLine)(1, 1, 1, 1);"
WAIT_LINE = re.compile(r"\(\*waitLine\)\(1, 1, 1, 1, &\w+\);$")
WALK = re.compile(r"engine\.walkTo\(gameEngine\.Sprite\.camAct\[3\], gameEngine\.Sprite\.camAct\[5\], "
                  r"(.+), (.+), (.+), 0, 1\);$")
GO = re.compile(r"engine\.goToRoom\((\d+), (.+)\);$")
RANDOM = re.compile(r"randomNumber\(\) % (\d+)")
NEXT_FRAME = ["(*sceneAnimate)();", "(*sceneDraw)(0, 1);", "engine.updateScreen();"]
LOOPS = ("while", "for", "do", "switch")


def ends_function(body, index):
    """True when nothing runs after a statement: it is the last one of its block and of the blocks around it."""
    depth = body[index][0]
    # A statement inside a loop or a switch can be followed by another turn or another case.
    level = depth
    for before in range(index - 1, -1, -1):
        if body[before][0] < level and body[before][1].endswith("{"):
            level = body[before][0]
            if body[before][1].lstrip("} ").startswith(LOOPS):
                return False
    position = index + 1
    while position < len(body):
        level, text = body[position]
        if level >= depth or not text.startswith("}") or text.startswith("} while"):
            return False
        position += 1
        if text == "}":
            depth = level
        else:
            # An else: skip the other branch, up to the line that closes it.
            while position < len(body) and body[position][0] > level:
                position += 1
            depth = level + 1
    return True


def translate(body, room, texts, names=None, other_lines=(), sounds=None, objects=None):
    """Rewrite the calls of a draft that always have the same shape as calls of the engine.

    A line that is said and waited for becomes say(group, index), whoever says it; a line of the
    player that the function does not wait for becomes startLine(group, index), unless it ends
    the function. The other rules only shorten or name: nextFrame, goToRoom, walkTo, wait, the
    items, the sounds, the random numbers, the saved variables, and the names given to the
    functions of the scene. Everything else stays as lift.py wrote it.
    """
    names = names or {}
    sounds = sounds or {}
    objects = objects or {}
    lines = []
    skip = 0
    for index, (depth, text) in enumerate(body):
        if skip:
            skip -= 1
            continue
        following = body[index + 1][1] if index + 1 < len(body) else ""
        call = arguments(text, "engine.say") if text.startswith("engine.say(") else None
        if call and len(call) == 3:
            place = "" if call[0] == str(room) else call[0] + ", "
            waited = following == WAIT_PLAYER_LINE
            name = "say" if waited or ends_function(body, index) else "startLine"
            words = text[text.find(' // "'):] if ' // "' in text else ""
            text = "%s(%s%s, %s);%s" % (name, place, call[1], call[2], words)
            skip = 1 if waited else 0
        match = OTHER_SAY.match(text)
        if match and match.group(1)[4:] in other_lines and WAIT_LINE.match(following):
            place = "" if int(match.group(2)) == room else match.group(2) + ", "
            text = "say(%s%s, %s);%s" % (place, match.group(3), match.group(4), match.group(5) or "")
            skip = 1
        if [line for _, line in body[index:index + 3]] == NEXT_FRAME:
            text = "nextFrame();"
            skip = 2
        match = WALK.match(text)
        if match:
            text = "walkTo(%s, %s, %s);" % match.groups()
        match = GO.match(text)
        if match:
            code = int(match.group(1))
            other = "" if match.group(2) == "0" else ", " + match.group(2)
            text = "goToRoom(kRoom%d, %d%s);" % (code // 10, code % 10, other)
        match = re.match(r"\(\*wait\)\((.+), 0\);$", text)
        if match:
            text = "wait(%s);" % match.group(1)
        match = re.match(r"chapter\.(addItem|removeItem)\((\d+)\);$", text)
        if match:
            text = "%s(%s);" % (match.group(1), identifier(files.item_name(texts, room, int(match.group(2)))))
        match = re.match(r"(showItem|takeItem)\((\d+), ", text)
        if match:
            item = identifier(files.item_name(texts, room, int(match.group(2))))
            text = "%s(%s, %s" % (match.group(1), item, text[match.end():])
        call = arguments(text, "SND_Reproducir") if text.startswith("SND_Reproducir(") else None
        if call and call[0] == "2" and sounds.get(number(call[2])):
            text += " // %s" % sounds[number(call[2])]
        comment = text.find(" // ")
        code_part = text if comment < 0 else text[:comment]
        code_part = RANDOM.sub(lambda found: "_random.getRandomNumber(%d)" % (int(found.group(1)) - 1), code_part)
        code_part = FLAG.sub(lambda found: "_state." + found.group(), code_part)
        code_part = re.sub(r"\bsub_([0-9A-F]{6})\b", lambda found: names.get(found.group(1), found.group()), code_part)
        code_part = re.sub(r"\bg_[0-9A-F]+\b", lambda found: objects.get(found.group(), found.group()), code_part)
        # The functions of the engine are methods of the same object, and its callbacks are called by name.
        code_part = re.sub(r"\(\*(\w+)\)\(", r"\1(", code_part.replace("engine.", ""))
        lines.append((depth, code_part + ("" if comment < 0 else text[comment:])))
    return lines


def camel(words):
    """Words as the name of a function: "look DAN" becomes lookDan."""
    parts = re.findall(r"[A-Za-z0-9]+", words)
    # A word in capitals is lowered; a word that already mixes them, like DanAnim, is kept.
    plain = [part.capitalize() if part.isupper() or part.islower() else part[:1].upper() + part[1:] for part in parts]
    name = "".join(plain)
    return name[:1].lower() + name[1:] if name else "unnamed"


def action_name(note):
    """The name of the function of an action of the player, from the note of lift.py."""
    match = re.match(r"use the item (.+) with (.+)$", note)
    if match:
        return camel("use %s with %s" % match.groups())
    verb, _, thing = note.partition(" ")
    return camel({"talk": "talk to", "go": "go to"}.get(verb, verb) + " " + thing)


def method_names(functions, installed, number, numbered=None, objects=None):
    """Return {address: name} for the functions of a scene, and the addresses that say a line of another character.

    An action of the player gives its name to its function; the functions that the scene installs
    and the ones whose shape tells their purpose get a name too; the others keep their address.
    """
    callbacks = {"sceneDraw": "drawRoom%d", "sceneAnimate": "animateRoom%d", "sceneObjects": "showObjectsOfRoom%d"}
    names, used, others = {}, collections.Counter(), set()
    loaders = {function.address for function in functions if role(function, installed) == "loads the room"}
    # The function that enters a room calls one function for each way in: the code of the place
    # where the player is, which it compares, is the room times ten plus the way in.
    ways = {}
    for function in functions:
        statements = list(function.statements())
        if loaders & {found for _, text in statements for found in re.findall(r"\bsub_([0-9A-F]{6})\(", text)}:
            for conditions, text in statements:
                arrival = re.fullmatch(r"sub_([0-9A-F]{6})\(\);", text)
                codes = [re.search(r"== (\d{4})$", condition) for condition in conditions]
                if arrival and codes and codes[-1]:
                    ways.setdefault(arrival.group(1), int(codes[-1].group(1)))
    for function in functions:
        purpose = role(function, installed)
        # The purpose names an animation by its address: use the name of the scene files.
        purpose = re.sub(r"\bg_[0-9A-F]+\b", lambda found: (objects or {}).get(found.group(), found.group()), purpose)
        called = {found for _, text in function.statements() for found in re.findall(r"\bsub_([0-9A-F]{6})\(", text)}
        if not function.name.startswith("sub_"):
            name = function.name    # the name it has in symbols.txt
        elif function.notes:
            name = action_name(function.notes[0]) + str(number)
        elif function.address in ways:
            name = "room%dWayIn%d" % (ways[function.address] // 10, ways[function.address] % 10)
        elif not purpose and any(text == "engine.endRoom();" for _, text in function.statements()):
            name = "leaveRoom%d" % number
        elif purpose in installed:
            name = callbacks.get(purpose, "room%%d_%s" % purpose) % number
        elif not purpose and called & loaders:
            name = "enterRoom%d" % number
        elif function.address in (numbered or {}).values():
            # Installed with a number that no object of the room uses.
            slot = min(slot for slot, address in numbered.items() if address == function.address)
            name = "room%dFunction%d" % (number, slot)
        elif purpose == "loads the room":
            name = "loadRoom%d" % number
        elif purpose == "installs the functions of the scene":
            name = "installRoom%d" % number
        elif purpose == "a line of another character":
            name = "otherLine%d" % number
            others.add(function.address)
        elif purpose.startswith("sets the frame of "):
            target = camel(re.sub(r"^([A-F]\d\d_|g_)", "", purpose[18:]))
            name = "set%sFrame%d" % (target[:1].upper() + target[1:], number)
        elif purpose.startswith("waits "):
            target = re.search(r"\((.+?) (?:!=|==|<|>)", purpose)
            target = camel(re.sub(r"^([A-F]\d\d_|g_)", "", target.group(1))) if target else ""
            name = "waitFor%s%d" % (target[:1].upper() + target[1:], number)
        elif purpose.startswith("plays the video "):
            name = "playVideo%s" % purpose[16:].split(".")[0]
        elif purpose == "says a line over the close-up of an item":
            said_ = next(text for _, text in function.statements() if text.startswith("engine.say("))
            parts = [re.sub(r"\W+", "", part) for part in arguments(said_, "engine.say")]
            name = "sayOverCloseUp%s" % "_".join(parts)
        elif purpose.startswith(("moves the mouth of ", "draws ", "plays the gesture ")):
            # The object is the fifth word of "moves the mouth of X", the second of "draws X while it
            # talks" and the fourth of "plays the gesture X of the player".
            kind = purpose.split()[0]
            target = purpose.split()[{"moves": 4, "draws": 1, "plays": 3}[kind]]
            target = camel(re.sub(r"^([A-F]\d\d_|g_)", "", target))
            pattern = {"moves": "move%sMouth%d", "draws": "draw%sTalking%d", "plays": "play%sGesture%d"}[kind]
            name = pattern % (target[:1].upper() + target[1:], number)
        else:
            name = "room%d_%s" % (number, function.address)
        used[name] += 1
        names[function.address] = name if used[name] == 1 else "%s_%s" % (name, function.address)
    # A function that still has no name, and that only one named function uses, is its helper.
    users = collections.defaultdict(set)
    for function in functions:
        if role(function, installed) == "installs the functions of the scene":
            continue
        for _, text in function.body:
            for found in re.findall(r"\bsub_([0-9A-F]{6})\b", text):
                if found in names and found != function.address:
                    users[found].add(function.address)
    helpers = collections.Counter()
    for function in functions:
        nameless = names[function.address].endswith(function.address)
        if nameless and len(users[function.address]) == 1:
            user = names[next(iter(users[function.address]))]
            if not user.endswith(tuple(names)) and "Helper" not in user:
                helpers[user] += 1
                names[function.address] = "%sHelper%d" % (user, helpers[user])
    return names, others


# In an animation object of the original, the frame it shows is this many bytes from the start.
FRAME_FIELD = 0x2E


def animation_names(functions):
    """Return {"g_1FEC380": "animation12"} for the animations of a scene that only have an address.

    An animation is named after the chunk it is loaded from. The variable that holds its frame,
    which sits inside the object, becomes "animation12.iFotogramaActual", the name that the
    original gives to the same field of the animations it saves.
    """
    names, used = {}, set()
    for function in functions:
        for chunk, kind, target, _ in room_loads(function)[1]:
            if kind == "animation" and re.fullmatch(r"g_[0-9A-F]+", target) and number(chunk) is not None:
                name = "animation%d" % number(chunk)
                if target not in names and name not in used:
                    names[target] = name
                    used.add(name)
    for target, name in list(names.items()):
        names["g_%X" % (int(target[2:], 16) + FRAME_FIELD)] = name + ".iFotogramaActual"
    return names


def name_methods(functions, game, drafts):
    """Give every function of every scene the name it has in the scene files.

    Return, for each scene, its functions, the room that numbers its names, the functions that
    say the line of another character, and what the scene installs by number.
    """
    rooms = {room["id"] for room in files.load_rooms(game)}
    by_scene = collections.OrderedDict()
    for function in functions:
        if function.scene:
            by_scene.setdefault(function.scene, []).append(function)
    scenes = collections.OrderedDict()
    taken = set()
    for scene, scene_functions in by_scene.items():
        numbered, named = read_installed(os.path.join(drafts, "scene_%s.cpp" % scene))
        numbers = [number_ for number_ in scene_rooms(scene) if number_ in rooms]
        # Scenes that share their first room take the next one, so that the names stay different.
        first = ([number_ for number_ in numbers if number_ not in taken] + numbers + [0])[0]
        taken.add(first)
        objects = animation_names(scene_functions)
        names, others = method_names(scene_functions, named, first, numbered, objects)
        for function in scene_functions:
            function.method = names[function.address]
        scenes[scene] = (scene_functions, numbers, first, names, others, numbered, objects)
    return scenes


def write_function(out, function, name, lines, alike=1):
    """Write a function of a scene as a method of the engine."""
    purpose = "; ".join(function.notes)
    out.write("// %s in the original%s\n" % (function.address, ": " + purpose if purpose else ""))
    if alike > 2:
        out.write("// %d functions of the game have this shape: see tables/shapes.txt\n" % alike)
    out.write("%s NextBigThingEngine::%s(%s) {\n" % (function.result, name, function.parameters))
    for depth, text in lines:
        out.write("%s%s\n" % ("\t" * depth if text else "", text))
    out.write("}\n\n")


def write_actions(out, number, actions, installed, names, name):
    """Write the switch that runs the function of each action of a room: hotspot, verb and item."""
    spots = collections.OrderedDict((action[0], action[1]) for action in actions)
    out.write("enum Room%dSpot {\n" % number)
    for spot, spot_name in spots.items():
        constant = identifier("%s %d" % (spot_name or "spot", number))
        out.write("\t%s = %d, // %s\n" % (constant, spot, spot_name or "no name"))
    out.write("};\n\n")
    out.write("void NextBigThingEngine::%s(byte spot, Verb verb, byte item) {\n" % name)
    out.write("\tswitch (spot) {\n")
    for spot, spot_name in spots.items():
        out.write("\tcase %s:\n\t\tswitch (verb) {\n" % identifier("%s %d" % (spot_name or "spot", number)))
        verbs = collections.OrderedDict()
        for hotspot, _, verb, item, item_name, function in actions:
            if hotspot == spot:
                verbs.setdefault(verb, []).append((item, item_name, function))
        for verb, uses in verbs.items():
            with_items = any(item for item, _, _ in uses)
            groups = collections.OrderedDict()
            for item, item_name, function in uses:
                groups.setdefault(function, []).append((item, item_name))
            out.write("\t\tcase %s:\n" % VERB_NAMES.get(verb, str(verb)))
            depth = 3
            if with_items:
                out.write("\t\t\tswitch (item) {\n")
                depth = 4
            for function, items in groups.items():
                if with_items:
                    for item, item_name in items:
                        out.write("\t\t\tcase %s:\n" % (identifier(item_name) if item else "0"))
                out.write("%s%s();\n" % ("\t" * depth, names.get(installed[function], "sub_" + installed[function])))
                if with_items:
                    out.write("\t\t\t\tbreak;\n")
            if with_items:
                out.write("\t\t\t}\n")
            out.write("\t\t\tbreak;\n")
        out.write("\t\t}\n\t\tbreak;\n")
    out.write("\t}\n}\n\n")


def write_summary(out, game, scene_functions, objects):
    """Write, as comments, what the scene loads and where it sends the player."""
    for function in scene_functions:
        archive, loads = room_loads(function)
        animations = [load for load in loads if load[1] == "animation" and number(load[0]) is not None]
        path = files.game_file(game, "Resource", archive or "")
        if not animations or not os.path.exists(path):
            continue
        chunks = files.read_chunk_table(path)
        out.write("// %s loads these animations from %s:\n" % (function.method, archive))
        with open(path, "rb") as opened:
            for chunk, _, target, conditions in animations:
                frames = []
                if number(chunk) < len(chunks):
                    opened.seek(chunks[number(chunk)][0])
                    frames = files.read_frames(opened.read(min(chunks[number(chunk)][1], 2 + 14 * 4096))) or []
                drawn = [frame for frame in frames if frame[0] <= frame[1]]
                where = ""
                if drawn:
                    where = "%3d frames at %d,%d - %d,%d" % (
                        len(frames), min(f[0] for f in drawn), min(f[2] for f in drawn),
                        max(f[1] for f in drawn), max(f[3] for f in drawn))
                name = objects.get(target, target)
                out.write("//   chunk %-3s %-26s %s%s\n" % (chunk, name, where, join(conditions)))
    exits = []
    for function in scene_functions:
        for _, text in function.statements():
            call = arguments(text, "engine.goToRoom")
            if call and number(call[0]) is not None and number(call[0]) // 10 not in exits:
                exits.append(number(call[0]) // 10)
    if exits:
        out.write("// It sends the player to: %s.\n" % ", ".join("room %d" % room for room in sorted(exits)))
    out.write("\n")


def print_skeleton(functions, folder, game, drafts=DRAFTS):
    """One file for each scene, in the layout of the Runaway 3 code.

    It holds the Room line and the hotspots of its rooms, what the scene loads, every function
    of the scene as a method of the engine, with a name and with the calls that could be
    translated, and the switch that runs the function of each action of the player.
    """
    texts = files.load_texts(game)
    rooms = {room["id"]: room for room in files.load_rooms(game)}
    os.makedirs(folder, exist_ok=True)
    taken = set()
    alike, _ = find_shapes(functions)
    scenes = name_methods(functions, game, drafts)
    # A scene can call a function that sits in the file of another one.
    everywhere = {function.address: function.method for function in functions if function.scene}
    for scene, parts in scenes.items():
        scene_functions, numbers, number_, names, others, numbered, objects = parts
        with open(os.path.join(folder, "scene_%s.cpp" % scene), "w", encoding="utf-8", newline="\n") as out:
            out.write("// Scene %s of the original program, made by tables.py from the drafts of lift.py.\n" % scene)
            out.write("// The functions are drafts to rewrite: see the README.\n\n")
            for room in numbers:
                archive = files.room_archive(room)
                path = files.game_file(game, "Resource", archive)
                if os.path.exists(path) and rooms[room]["width"]:
                    out.write("const Room kRoom%d = {kRoom%d, %d, %d, %d, \"%s\", %d, %d, %d};\n" % (
                        room, room, rooms[room]["width"], rooms[room]["height"], len(files.read_chunk_table(path)),
                        archive, files.BACKGROUND_CHUNK, files.AREAS_CHUNK, files.ROUTES_CHUNK))
            out.write("\n")
            write_summary(out, game, scene_functions, objects)
            sounds = {}
            for chapter in sorted({room // 100 for room in numbers}, reverse=True):
                path = files.game_file(game, "Resource", "RESOURCE.S%02d" % chapter)
                for slot, entry in enumerate(files.load_named(path) if os.path.exists(path) else []):
                    if entry[0] and entry[0] != "null.wav":
                        sounds[slot] = entry[0]
            for function in scene_functions:
                lines = translate(function.body, number_, texts, everywhere, others, sounds, objects)
                write_function(out, function, names[function.address], lines, alike.get(function.address, 1))
            for room in numbers:
                actions = [action for action in room_actions(rooms[room], texts) if action[5] in numbered]
                if actions:
                    # A room with two scenes gets two switches: the second one is named after its scene.
                    name = "room%dAction" % room
                    name = name if name not in taken else "%sOfScene%s" % (name, scene.replace("_", ""))
                    taken.add(name)
                    write_actions(out, room, actions, numbered, names, name)


def shape(function):
    """The lines of a function without what changes from a scene to another: numbers, names and texts."""
    lines = []
    for _, text in function.body:
        text = text.split(" // ")[0]
        text = re.sub(r'L?"(?:[^"\\]|\\.)*"', "S", text)
        text = re.sub(r"\b(sub_[0-9A-F]{6}|g_[0-9A-F]+|local_[0-9A-F]+|[A-F]\d\d_\w+)\b", "V", text)
        lines.append(re.sub(r"\b\d+(\.\d+f?)?\b", "N", text))
    return "\n".join(lines)


def find_shapes(functions):
    """Return {address: how many functions of the scenes have the same shape}, counting itself."""
    groups = collections.defaultdict(list)
    for function in functions:
        if function.scene and len(function.body) > 1:
            groups[shape(function)].append(function)
    return {function.address: len(group) for group in groups.values() for function in group}, groups


def print_shapes(functions, out, game):
    """The functions that have the same shape in many scenes: write them once, in the engine.

    Two functions have the same shape when they only differ in numbers, names and texts.
    """
    _, groups = find_shapes(functions)
    for group in sorted(groups.values(), key=lambda members: -len(members)):
        if len(group) < 3:
            break
        scenes = len({function.scene for function in group})
        out.write("%d functions in %d scenes, %d lines each, like %s %s:\n" % (
            len(group), scenes, len(group[0].body), group[0].scene, group[0].label()))
        for _, text in group[0].body[:12]:
            out.write("    %s\n" % text.split(' // "')[0])
        if len(group[0].body) > 12:
            out.write("    ...\n")
        out.write("\n")


def print_needs(functions, out, game):
    """What each scene needs from the engine: the functions it calls, most used first."""
    engine = {function.name for function in functions if not function.scene}
    by_scene = collections.OrderedDict()
    for function in functions:
        if function.scene:
            calls = by_scene.setdefault(function.scene, collections.Counter())
            for _, text in function.statements():
                calls.update(name for name in re.findall(r"(\w+)\(", text) if name in engine)
    for scene, calls in by_scene.items():
        out.write("scene %s: %d functions of the engine\n" % (scene, len(calls)))
        out.write("    %s\n\n" % ", ".join("%s (%d)" % pair for pair in calls.most_common()))


def print_unreached(functions, out, game, drafts=DRAFTS):
    """The functions of the scenes that nothing calls, installs or points to: likely left over.

    Before writing one of these, look for its address in the drafts: a table of pointers that
    the tools do not follow would also keep it out of sight.
    """
    referred = set()
    for function in functions:
        for _, text in function.body:
            referred.update(found for found in re.findall(r"\bsub_([0-9A-F]{6})\b", text) if found != function.address)
    installed = {}
    for function in functions:
        if function.scene and function.scene not in installed:
            numbered, named = read_installed(os.path.join(drafts, "scene_%s.cpp" % function.scene))
            installed[function.scene] = set(numbered.values()) | set(named.values())
        if function.scene and not function.notes and function.address not in referred:
            # The first function of a scene is the one that the engine calls to enter it.
            enters = function.method.startswith("enterRoom") or not function.name.startswith("sub_")
            if function.address not in installed[function.scene] and not enters:
                out.write("%-12s %s  %4d lines\n" % (function.scene, function.label(), len(function.body)))


def print_tests(functions, out, game, drafts=DRAFTS):
    """A sheet for the testers: every action of every room, with the lines it can say."""
    texts = files.load_texts(game)
    for room in files.load_rooms(game):
        scene, installed, by_address = room_functions(functions, drafts, room["id"])
        actions = [action for action in room_actions(room, texts) if action[5] in installed]
        if not actions:
            continue
        out.write("room %d  %s\n" % (room["id"], files.room_archive(room["id"])))
        for _, name, verb, item, item_name, function in actions:
            what = "use %s with %s" % (item_name, name) if item else "%s %s" % (files.VERBS.get(verb, verb), name)
            out.write("  [ ] %-58s %s\n" % (what, installed[function]))
            body = by_address.get(installed[function])
            for conditions, text in body.statements() if body else []:
                if said(text):
                    out.write("        \"%s\"%s\n" % (said(text), join(conditions)))
        out.write("\n")


# What is known of the chunks of RESOURCE.IFZ from the code of the original.
CURSOR_SHEETS = {0: 52, 1: 64, 2: 72, 3: 84, 4: 96}
FONTS = {57: 16, 5: 20, 7: 26, 9: 32, 11: 36, 13: 42, 15: 48}


def print_interface(functions, out, game):
    """What the original loads from RESOURCE.IFZ, the archive of the interface, chunk by chunk."""
    path = files.game_file(game, "Resource", "RESOURCE.IFZ")
    kinds = {}
    with open(path, "rb") as archive:
        for chunk, (offset, size) in enumerate(files.read_chunk_table(path)):
            archive.seek(offset)
            head = archive.read(24) if size else b""
            kinds[chunk] = files.chunk_kind(head[:4])
            if head[:4] == b"\x89PNG":
                kinds[chunk] += " %dx%d" % (int.from_bytes(head[16:20], "big"), int.from_bytes(head[20:24], "big"))
    loads = collections.defaultdict(list)
    for function in functions:
        opened = False
        for conditions, text in function.statements():
            opened = opened or "RESOURCE.IFZ" in text
            if not opened:
                continue
            for name, target in (("loadAnimation", 3), ("readChunk", 1)):
                call = arguments(text, name)
                if call and number(call[0]) is not None:
                    where = call[target].lstrip("&")
                    loads[number(call[0])].append("%s by %s into %s" % (name, function.address, where))
                # A chunk counted from a number is the first of a group: one for each size or part.
                group = re.fullmatch(r"(.+) \+ (\d+)", call[0]) if call else None
                if group:
                    first = "%s by %s as %s: the first of a group" % (name, function.address, call[0])
                    loads[int(group.group(2))].append(first)
    for chunk in sorted(kinds):
        known = []
        if chunk in CURSOR_SHEETS:
            known.append("the cursors, 16 in a row, in cells of %d pixels" % CURSOR_SHEETS[chunk])
        if chunk in FONTS:
            known.append("the font of %d pixels: 7 bytes for each character" % FONTS[chunk])
        if chunk - 1 in FONTS:
            known.append("the font of %d pixels: its pixels" % FONTS[chunk - 1])
        out.write("chunk %2d  %-22s %s\n" % (chunk, kinds[chunk], "; ".join(known + list(dict.fromkeys(loads[chunk])))))


TABLES = collections.OrderedDict([
    ("graphics", print_graphics),
    ("exits", print_exits),
    ("videos", print_videos),
    ("sounds", print_sounds),
    ("items", print_items),
    ("flags", print_flags),
    ("choices", print_choices),
    ("moves", print_moves),
    ("frames", print_frames),
    ("zones", print_zones),
    ("gestures", print_gestures),
    ("statistics", print_statistics),
    ("lines", print_lines),
    ("unused", print_unused),
    ("unvoiced", print_unvoiced),
    ("speakers", print_speakers),
    ("puzzles", print_puzzles),
    ("engine", print_engine),
    ("api", print_api),
    ("strings", print_strings),
    ("calls", print_calls),
    ("unreached", print_unreached),
    ("shapes", print_shapes),
    ("needs", print_needs),
    ("check", print_check),
    ("state", print_state),
    ("skeleton", print_skeleton),
    ("tests", print_tests),
    ("interface", print_interface),
])
NEED_DRAFTS = (print_state, print_tests, print_calls, print_unreached)


SCENE_AT_START = re.compile(r"(?:scene +|\w[\w-]* +)?([A-F]\d\d(?:_[A-F]\d\d|_IFZ)*)(?= )")


def with_animation_names(text, objects):
    """Write the animations of a table with the names they have in the scene files.

    A line that starts with a scene sets the scene of the lines that follow it.
    """
    lines = []
    names = {}
    for line in text.split("\n"):
        scene = SCENE_AT_START.match(line)
        if scene and scene.group(1) in objects:
            names = objects[scene.group(1)]
        elif line and not line.startswith(" "):
            names = {}
        lines.append(re.sub(r"\bg_[0-9A-F]+\b", lambda found: names.get(found.group(), found.group()), line))
    return "\n".join(lines)


def run(table, functions, out, args):
    text = io.StringIO()
    if table in NEED_DRAFTS:
        table(functions, text, args.game, args.drafts)
    else:
        table(functions, text, args.game)
    out.write(with_animation_names(text.getvalue(), args.objects))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("table", choices=list(TABLES) + ["all"])
    parser.add_argument("--drafts", default=DRAFTS, help="folder of the drafts written by lift.py scene all")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", help="a file, or a folder for all and for skeleton")
    args = parser.parse_args()

    files.check_game(args.game)
    functions = read_drafts(args.drafts)
    scenes = name_methods(functions, args.game, args.drafts)
    args.objects = {scene: parts[6] for scene, parts in scenes.items()}
    if args.table == "all":
        folder = args.output or "tables"
        os.makedirs(folder, exist_ok=True)
        for name, table in TABLES.items():
            if table is print_skeleton:
                print_skeleton(functions, os.path.join(folder, "scenes"), args.game, args.drafts)
                continue
            extension = {"state": ".cpp", "api": ".h", "puzzles": ".dot"}.get(name, ".txt")
            with open(os.path.join(folder, name + extension), "w", encoding="utf-8", newline="\n") as out:
                run(table, functions, out, args)
        return
    if args.table == "skeleton":
        print_skeleton(functions, args.output or "scenes", args.game, args.drafts)
        return
    out = open(args.output, "w", encoding="utf-8", newline="\n") if args.output else sys.stdout
    run(TABLES[args.table], functions, out, args)


if __name__ == "__main__":
    main()
