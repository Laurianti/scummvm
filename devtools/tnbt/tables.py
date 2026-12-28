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
import collections
import glob
import os
import re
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

    def label(self):
        return "%s %s" % (self.address, "; ".join(self.notes)) if self.notes else self.address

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
    notes, address, owner, name, body = [], None, "", "", None
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if body is not None:
            if line == "}":
                functions.append(Function(scene, address, notes, body, owner, name))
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
            name = re.search(r"(\w+)\(", line).group(1)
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


def print_graphics(functions, out, game):
    """What every scene loads from the archive of its room, in the order of the original."""
    for function in functions:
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
        if loads:
            out.write("scene %s  %s  loaded by %s\n" % (function.scene, archive, function.address))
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


def print_items(functions, out, game):
    """The inventory items of every chapter, and where the player gets and loses them."""
    texts = files.load_texts(game)
    for chapter in range(1, 7):
        items = {}
        for identifier_, (text, _, _) in texts.items():
            if identifier_ // 1000 == chapter * 10000 + files.HOTSPOT_NAMES and not identifier_ % 10:
                items[identifier_ % 1000 // 10] = text
        if not items:
            continue
        out.write("// Chapter %d\nenum Item%d {\n" % (chapter, chapter))
        for item, name in sorted(items.items()):
            out.write("\t%s = %d, // %s\n" % (identifier(name), item, name))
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
                answer = files.text_id(values[7], values[8], values[9]) if values[7] else None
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
        answer = [files.text_id(*values[3:])] if values[3] else []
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
    targets = {found for text in texts_ for found in re.findall(r"([\w.\[\]]+)\.SetFrame\(", text)}
    if len(targets) == 1 and all(".SetFrame(" in text for text in calls):
        return "sets the frame of %s" % targets.pop()
    loop = [text for depth, text in function.body if text.startswith("while (")]
    drawing = ("(*sceneAnimate)", "(*sceneDraw)", "(*updateLines)", "engine.updateScreen")
    if len(loop) == 1 and calls and all(text.startswith(drawing) for text in calls):
        return "waits %s" % loop[0][:-2].replace("while", "while", 1)
    return ""


def print_calls(functions, out, game, drafts=DRAFTS):
    """Every function of every scene: what it is for, who calls it and what it calls."""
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
        out.write("scene %s\n" % scene)
        for function in by_scene[scene]:
            out.write("  %s  %s\n" % (function.address, role(function, installed)))
            if callers[function.address]:
                out.write("      called by %s\n" % ", ".join(callers[function.address]))
            if callees[function.address]:
                out.write("      calls     %s\n" % ", ".join(callees[function.address]))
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


SAY = re.compile(r'engine\.say\((\d+), (\d+), (\d+)\);( // ".*")?$')
WAIT_PLAYER_LINE = "(*waitPlayerLine)(1, 1, 1, 1);"
WALK = re.compile(r"engine\.walkTo\(gameEngine\.Sprite\.camAct\[3\], gameEngine\.Sprite\.camAct\[5\], "
                  r"(.+), (.+), (.+), 0, 1\);$")
GO = re.compile(r"engine\.goToRoom\((\d+), (.+)\);$")
RANDOM = re.compile(r"randomNumber\(\) % (\d+)")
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


def translate(body, room, texts):
    """Rewrite the calls of a draft that always have the same shape as calls of the engine.

    A line that the player says and waits for becomes say(group, index); so does one that ends
    the function. The other rules only shorten: goToRoom, walkTo, wait, the inventory, the
    random numbers and the saved variables. Everything else stays as lift.py wrote it.
    """
    lines = []
    skip = False
    for index, (depth, text) in enumerate(body):
        if skip:
            skip = False
            continue
        match = SAY.match(text)
        following = body[index + 1][1] if index + 1 < len(body) else ""
        if match and (following == WAIT_PLAYER_LINE or ends_function(body, index)):
            place = "" if int(match.group(1)) == room else match.group(1) + ", "
            text = "say(%s%s, %s);%s" % (place, match.group(2), match.group(3), match.group(4) or "")
            skip = following == WAIT_PLAYER_LINE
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
        text = RANDOM.sub(lambda found: "_random.getRandomNumber(%d)" % (int(found.group(1)) - 1), text)
        comment = text.find(" // \"")
        code_part = text if comment < 0 else text[:comment]
        text = FLAG.sub(lambda m: "_state." + m.group(), code_part) + ("" if comment < 0 else text[comment:])
        lines.append((depth, text))
    return lines


def write_case(out, labels, depth, number, address, lines):
    """Write the labels of a case and the lines of its function, in braces when it declares variables."""
    braces = bool(lines) and re.match(r"(int|int16|byte|float|double|bool)\b[^(]*;$", lines[0][1])
    out.write("\n".join(labels) + (" {\n" if braces else "\n"))
    out.write("%s// function %d, at %s in the original\n" % ("\t" * depth, number, address))
    for line_depth, text in lines:
        out.write("%s%s\n" % ("\t" * (depth + line_depth - 1) if text else "", text))
    out.write("%sbreak;\n" % ("\t" * depth))
    if braces:
        out.write("%s}\n" % ("\t" * (depth - 1)))


def print_skeleton(functions, out, game, drafts=DRAFTS, raw=False):
    """For every room: its Room line, its hotspots, and a switch of the actions with the draft of each one."""
    texts = files.load_texts(game)
    for room in files.load_rooms(game):
        scene, installed, by_address = room_functions(functions, drafts, room["id"])
        actions = [action for action in room_actions(room, texts) if action[5] in installed]
        if not actions:
            continue
        archive = files.room_archive(room["id"])
        chunks = len(files.read_chunk_table(files.game_file(game, "Resource", archive)))
        number = room["id"]
        out.write("// Room %d (%s), scene %s of the original program.\n" % (number, archive, scene))
        out.write("const Room kRoom%d = {kRoom%d, %d, %d, %d, \"%s\", %d, %d, %d};\n\n" % (
            number, number, room["width"], room["height"], chunks, archive,
            files.BACKGROUND_CHUNK, files.AREAS_CHUNK, files.ROUTES_CHUNK))
        spots = collections.OrderedDict((a[0], a[1]) for a in actions)
        out.write("enum Room%dSpot {\n" % number)
        for spot, name in spots.items():
            out.write("\t%s = %d, // %s\n" % (identifier("%s %d" % (name or "spot", number)), spot, name or "no name"))
        out.write("};\n\n")
        out.write("void NextBigThingEngine::room%dAction(byte spot, Verb verb, byte item) {\n" % number)
        out.write("\tswitch (spot) {\n")
        for spot, name in spots.items():
            out.write("\tcase %s:\n\t\tswitch (verb) {\n" % identifier("%s %d" % (name or "spot", number)))
            verbs = collections.OrderedDict()
            for hotspot, _, verb, item, item_name, function in actions:
                if hotspot == spot:
                    verbs.setdefault(verb, []).append((item, item_name, function))
            for verb, uses in verbs.items():
                with_items = any(item for item, _, _ in uses)
                groups = collections.OrderedDict()
                for item, item_name, function in uses:
                    groups.setdefault(function, []).append((item, item_name))
                verb_label = "\t\tcase %s:" % VERB_NAMES.get(verb, str(verb))
                if with_items:
                    out.write(verb_label + "\n\t\t\tswitch (item) {\n")
                for function, items in groups.items():
                    labels = ["\t\t\tcase %s:" % (identifier(name) if item else "0") for item, name in items]
                    original = by_address.get(installed[function])
                    lines = original.body if original else []
                    write_case(out, labels if with_items else [verb_label], 4 if with_items else 3, function,
                               installed[function], lines if raw else translate(lines, number, texts))
                if with_items:
                    out.write("\t\t\t}\n\t\t\tbreak;\n")
            out.write("\t\t}\n\t\tbreak;\n")
        out.write("\t}\n}\n\n")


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
    for chunk in sorted(kinds):
        out.write("chunk %2d  %-22s %s\n" % (chunk, kinds[chunk], "; ".join(dict.fromkeys(loads[chunk]))))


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
    ("calls", print_calls),
    ("state", print_state),
    ("skeleton", print_skeleton),
    ("tests", print_tests),
    ("interface", print_interface),
])
NEED_DRAFTS = (print_state, print_skeleton, print_tests, print_calls)


def run(table, functions, out, args):
    if table in NEED_DRAFTS:
        table(functions, out, args.game, args.drafts)
    else:
        table(functions, out, args.game)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("table", choices=list(TABLES) + ["all"])
    parser.add_argument("--drafts", default=DRAFTS, help="folder of the drafts written by lift.py scene all")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", help="a file, or a folder for all")
    args = parser.parse_args()

    functions = read_drafts(args.drafts)
    if args.table == "all":
        folder = args.output or "tables"
        os.makedirs(folder, exist_ok=True)
        for name, table in TABLES.items():
            extension = {"skeleton": ".cpp", "state": ".cpp", "puzzles": ".dot"}.get(name, ".txt")
            with open(os.path.join(folder, name + extension), "w", encoding="utf-8", newline="\n") as out:
                run(table, functions, out, args)
        return
    out = open(args.output, "w", encoding="utf-8", newline="\n") if args.output else sys.stdout
    run(TABLES[args.table], functions, out, args)


if __name__ == "__main__":
    main()
