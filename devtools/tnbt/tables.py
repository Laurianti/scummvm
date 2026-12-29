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
import lift


# lift.py writes its drafts in the folder "out", next to the scripts.
DRAFTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
# "tables.py all" writes the scene files here, with the names of the variables of the story.
SCENES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tables", "scenes")
FLAGS = "flags.h"
ROLES = {0: "background", 1: "areas", 2: "maps", 3: "routes"}
VERB_NAMES = {1: "kLook", 2: "kUse", 3: "kTalk", 4: "kGo"}
FLAG = re.compile(r"\b[A-F]\d\d_(?!Initialize_)\w+(?:\[\d+\])?")
STORY = re.compile(r"(?<!&)\b[A-F]\d\d_incid\[\d+\]")
CHANGE = re.compile(r"(%s)(?: ([-+|&]?=) |(\+\+|--))(.*);" % STORY.pattern)
VIDEO = re.compile(r'openVideo\([^,]+, "DATAV\\\\(\w+\.000)"')
# An animation that shows a frame: A01_DanAnim, or one of a group, g_1FEE090[C02_incid[28] * 2].
DRAWN = re.compile(r"((?:[\w.]|\[(?:[^\[\]]|\[\w*\])*\])+)\.(Set|Draw)Frame\(")


class Function:
    """A function of a draft: where it is, what the player does to run it, and its lines."""

    def __init__(self, scene, address, notes, body, owner="", name=""):
        self.scene = scene        # "A01", "A00" for the code of chapter 1, or None for the one of the engine
        self.room = 0             # 101; 100 for the code of chapter 1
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

    def text(self):
        """All its lines."""
        return "\n".join(text for _, text in self.body)

    def statements(self):
        """Yield (conditions, text) for every statement: see places()."""
        for _, conditions, text in self.places():
            yield conditions, text

    def places(self):
        """Yield (place in the body, conditions, text) for every statement, with the conditions that lead to it.

        An else branch gets the condition of its if, negated, and so do the statements that follow
        an if that returns. A case gets "value == case".
        """
        # Each block has its depth, its condition, the ones of the branches before it, negated, the
        # value and the case of a switch, what the returns before a statement rule out, and whether
        # all the branches up to this one return.
        stack = [Block(-1)]
        previous_case = False
        last = ""
        for place, (depth, text) in enumerate(self.body):
            if text.startswith("}"):
                closed = stack.pop() if len(stack) > 1 and stack[-1].depth == depth else Block(depth)
                returns = closed.returns and last.startswith("return")
                rest = text[1:].strip()
                if rest.startswith("else"):
                    match = re.match(r"else if \((.*)\) \{$", rest)
                    negated = closed.negated + [closed.condition] if closed.condition else []
                    stack.append(Block(depth, match.group(1) if match else "", negated, returns=returns))
                elif returns and closed.condition:
                    stack[-1].ruled_out += closed.negated + [closed.condition]
                last = ""
                continue
            match = re.match(r"if \((.*)\) \{$", text)
            if match:
                stack.append(Block(depth, match.group(1), returns=True))
            elif re.match(r"switch \((.*)\) \{$", text):
                stack.append(Block(depth, switch=text[8:-3]))
            elif text.endswith("{"):
                stack.append(Block(depth))
            elif re.match(r"(case .*|default):$", text):
                value = text[5:-1] if text.startswith("case") else "other"
                if stack[-1].switch:
                    stack[-1].case = "%s or %s" % (stack[-1].case, value) if previous_case else value
                    stack[-1].ruled_out = []
                previous_case = True
                continue
            else:
                conditions = []
                for block in stack:
                    conditions += [negate(other) for other in block.negated]
                    if block.condition:
                        conditions.append(block.condition)
                    if block.switch and block.case:
                        conditions.append("%s == %s" % (block.switch, block.case))
                    conditions += [negate(other) for other in block.ruled_out]
                yield place, conditions, text
            previous_case = False
            last = text


class Block:
    """A block of a function while its statements are read: see Function.statements."""

    def __init__(self, depth, condition="", negated=(), switch="", returns=False):
        self.depth, self.condition, self.negated, self.switch = depth, condition, list(negated), switch
        self.case, self.ruled_out, self.returns = "", [], returns


def negate(condition):
    """The opposite of a condition, without piling up brackets."""
    match = re.fullmatch(r"([\w.\[\]]+) (==|!=|<|>=|>|<=) ([\w.\[\]-]+)", condition)
    if match:
        opposite = {"==": "!=", "!=": "==", "<": ">=", ">=": "<", ">": "<=", "<=": ">"}
        return "%s %s %s" % (match.group(1), opposite[match.group(2)], match.group(3))
    if re.fullmatch(r"!\(.*\)", condition) and condition.count("(") == 1:
        return condition[2:-1]
    if re.fullmatch(r"![\w.\[\]]+", condition):
        return condition[1:]
    if re.fullmatch(r"[\w.\[\]]+", condition):
        return "!" + condition
    return "!(%s)" % condition


def read_installed(path):
    """Return what a scene installs, from the head of its draft.

    By number, for each room: {101: {201: "436AD0"}}, and by name: {"sceneDraw": "4363C0"}."""
    installed, named = {}, {}
    for line in open(path, encoding="utf-8"):
        if not line.startswith("//"):
            break
        match = re.match(r"// The functions that it installs for room (\d+):", line)
        if match:
            numbered = installed.setdefault(int(match.group(1)), {})
        match = re.match(r"//   functions\[(\d+)\] = sub_([0-9A-F]{6})", line)
        if match:
            numbered[int(match.group(1))] = match.group(2)
        match = re.match(r"//   (\w+) = sub_([0-9A-F]{6})", line)
        if match:
            named[match.group(1)] = match.group(2)
    return installed, named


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
        if not os.path.exists(path):
            continue
        installed = read_installed(path)[0]
        for function in read_draft(path):
            if function.scene:
                function.room = scene_room(function.scene)
                for room, numbered in installed.items():
                    if function.address in numbered.values() or re.search(r"Items(Of)?%d$" % room, function.name):
                        function.room = room
            functions.append(function)
    return functions


def scene_room(scene):
    """The room of a scene: 101 for "A01". The code that a chapter shares is under 100, 200..."""
    return (ord(scene[0]) - ord("A") + 1) * 100 + int(scene[1:])


def scene_name(room):
    """The name of the scene of a room: "A01" for 101. The items of room 510 are in "E00"."""
    room = files.inventory_room(room) // 100 * 100 if room == files.inventory_room(room) else room
    return "%c%02d" % (ord("A") + room // 100 - 1, room % 100)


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


def actions_behind(functions):
    """Return {address: [what the player does]}: the actions that end up in a function, also through others."""
    callers = collections.defaultdict(list)
    for function in functions:
        for address in {address: None for _, text in function.body
                        for address in re.findall(r"\bsub_([0-9A-F]{6})\(", text)}:
            callers[address].append(function)
    found = {}
    for function in functions:
        seen, work, actions = {function.address}, [function], []
        while work:
            one = work.pop(0)
            if one.notes:
                actions += [note for note in one.notes if note not in actions]
            else:
                work += [caller for caller in callers[one.address] if caller.address not in seen]
                seen.update(caller.address for caller in callers[one.address])
        found[function.address] = actions
    return found


def print_map(functions, out, game):
    """The rooms and the ways from one to another, as a graph for Graphviz: what the player does to get there.

    The ways that do not start from an action of the player are dashed: the story moves on by itself.
    """
    behind = actions_behind(functions)
    ways = collections.OrderedDict()
    for function in functions:
        for conditions, text in function.statements() if function.scene else ():
            call = arguments(text, "engine.goToRoom")
            # The codes below 1000 are not rooms: 254 is the end, 255 the menu.
            if call and (number(call[0]) or 0) >= 1000:
                start = scene_room(function.scene)
                actions = ways.setdefault((start, number(call[0]) // 10), [])
                actions += [action for action in behind[function.address] if action not in actions]
    out.write("digraph rooms {\n\trankdir=LR;\n\tnode [shape=box];\n")
    rooms = sorted({room for way in ways for room in way})
    for chapter in sorted({room // 100 for room in rooms}):
        out.write("\tsubgraph cluster_%d {\n\t\tlabel=\"chapter %d\";\n" % (chapter, chapter))
        for room in rooms:
            if room // 100 == chapter:
                name = files.room_archive(room) if room % 100 else "any room of the chapter"
                out.write("\t\t%d [label=\"%d\\n%s\"];\n" % (room, room, name))
        out.write("\t}\n")
    for (start, end), actions in ways.items():
        label = "\\n".join(actions[:4] + (["..."] if len(actions) > 4 else [])).replace('"', "'")
        out.write("\t%d -> %d [label=\"%s\"%s];\n" % (start, end, label, "" if actions else ", style=dashed"))
    out.write("}\n")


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
            chapter = function.room // 100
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
    """Return {(inventory, item): [(picture, first frame, last frame, icon)]} from the calls of chapter.setItem.

    The inventory is the room of RESOURCE.TAB that lists the items: 100, 200... The frames are the ones of the
    close-up of the item in its video. An item that changes has more than one picture.
    """
    frames = collections.defaultdict(list)
    for function in functions:
        for _, text in function.statements():
            call = arguments(text, "chapter.setItem") if function.scene else None
            if call and len(call) == 5 and all(number(part) is not None for part in call):
                values = [number(part) for part in call]
                shown = frames[(files.inventory_room(function.room), values[0])]
                if tuple(values[1:]) not in shown:
                    shown.append(tuple(values[1:]))
    return frames


def item_video(inventory):
    """The video with the close-ups of the items of an inventory: VA00.000, or VE50.000 for the room 510."""
    return "V%c%02d.000" % (ord("A") + inventory // 100 - 1, 50 if inventory == files.SECOND_INVENTORY else 0)


def print_items(functions, out, game):
    """The inventory items of every chapter, and where the player gets and loses them."""
    texts = files.load_texts(game)
    frames = item_frames(functions)
    for room in sorted(files.load_rooms(game), key=lambda room: room["id"]):
        inventory = room["id"]
        if inventory < 100 or inventory != files.inventory_room(inventory):
            continue
        out.write("// The items of %s. The close-ups are frames of %s.\nenum Item%d {\n" % (
            "chapter %d" % (inventory // 100) if inventory != files.SECOND_INVENTORY else "chapter 5 from room 510 on",
            item_video(inventory), inventory))
        for item in sorted(thing["id"] for thing in room["objects"] if thing["id"]):
            name = files.item_name(texts, inventory, item)
            shown = "; ".join("picture %d, frames %d-%d, icon %d" % picture for picture in frames[(inventory, item)])
            out.write("\t%s = %d, // %s%s\n" % (identifier(name), item, name, ": " + shown if shown else ""))
        out.write("};\n\n")
    for function in functions:
        for conditions, text in function.statements():
            for verb in ("addItem", "takeItem", "removeItem"):
                call = arguments(text, verb)
                if call is None or not function.scene:
                    continue
                item = number(call[0])
                name = files.item_name(texts, function.room, item) if item is not None else call[0]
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

    reached = goal_variables(functions)
    for flag in sorted(set(writes) | set(reads), key=order):
        # The variables of the story get their name later: see run().
        original = "  (%s of %s)" % (flag[:-1].split("[")[1], flag.split("[")[0]) if STORY.fullmatch(flag) else ""
        out.write("%s%s%s\n" % (flag, original, "".join("  goal %d is done if %s" % pair
                                                        for pair in reached.get(flag, ()))))
        for label in dict.fromkeys(writes[flag]):
            out.write("    changed by %s\n" % label)
        for label in dict.fromkeys(reads[flag]):
            out.write("    read by    %s\n" % label)
        out.write("\n")


def goals(functions):
    """Return {goal: {1: conditions, 2: conditions}}: when a goal of the summary of the game is to do, and when done."""
    found = collections.defaultdict(dict)
    for function in functions:
        if re.match(r"goalsOfChapter\d$", function.name):
            for conditions, text in function.statements():
                match = re.match(r"goals\[(\d+)\] = ([12]);$", text)
                if match:
                    found[int(match.group(1))][int(match.group(2))] = (function.name[-1], conditions)
    return found


def goal_variables(functions):
    """Return {variable: [(goal, condition)]}: the variables that tell that a goal of the summary has been reached."""
    found = collections.defaultdict(list)
    for goal, states in sorted(goals(functions).items()):
        if 2 in states:
            for condition in states[2][1]:
                match = re.fullmatch(r"!?(%s)( [=!<>]+ \d+)?" % FLAG.pattern, condition)
                if match and condition not in states.get(1, ("", ()))[1]:
                    found[match.group(1)].append((goal, condition))
    return found


def reaches(condition, value):
    """True when a value of the variable of a condition makes it true."""
    match = re.fullmatch(r"(!?)[\w\[\]]+(?: (==|!=|<|<=|>|>=) (\d+))?", condition)
    if not match:
        return False
    if not match.group(2):
        return bool(value) != bool(match.group(1))
    other = int(match.group(3))
    return {"==": value == other, "!=": value != other, "<": value < other, "<=": value <= other,
            ">": value > other, ">=": value >= other}[match.group(2)]


def split_outside(text, sign):
    """Split a condition at a sign, "&&" or "||", but not inside brackets."""
    parts = [""]
    for part in text.split(sign):
        whole = parts[-1].count("(") == parts[-1].count(")")
        parts = parts + [part] if whole else parts[:-1] + [parts[-1] + sign + part]
    return [part.strip() for part in parts[1:]]


def truth(condition, flag, value):
    """Return (it can be true, it can be false) for a condition: a variable has this value, the others have any."""
    for sign, true, false in (("||", any, all), ("&&", all, any)):
        parts = split_outside(condition, sign)
        if len(parts) > 1:
            found = [truth(part, flag, value) for part in parts]
            return true(one for one, _ in found), false(other for _, other in found)
    if condition.startswith("!"):
        return truth(condition[1:], flag, value)[::-1]
    if condition.startswith("("):
        return truth(condition[1:-1], flag, value)
    match = re.fullmatch(re.escape(flag) + r"(?: == (\d+(?: or \d+)*)| [=!<>]+ \d+)?", condition)
    if not match:
        return True, True
    good = str(value) in match.group(1).split(" or ") if match.group(1) else reaches(condition, value)
    return good, not good


class Story:
    """The values that the variables of the story can have: they start from 0, then the functions change them."""

    def __init__(self, functions):
        self.changes = collections.defaultdict(list)  # {variable: [(conditions, sign, value)]}
        # The ones that a computed number can reach, {array: [(first index, last index)]}, are in symbols.txt.
        self.computed = dict(lift.Symbols(os.path.join(lift.TOOL_FOLDER, "symbols.txt")).in_arrays)
        self.known = {}
        for function in functions:
            for conditions, text in function.statements():
                match = CHANGE.match(text)
                if match:
                    self.changes[match.group(1)].append((conditions, match.group(2) or match.group(3), match.group(4)))
                match = re.match(r"(\w+_incid)\[(?:(\d+) \+ )?[a-z].*\] [-+|&]?= ", text)
                if match:
                    self.computed.setdefault(match.group(1), [(int(match.group(2) or 0), 0xFFFF)])

    def is_computed(self, flag):
        """Whether a function can reach a variable with a computed number."""
        array, index = flag[:-1].split("[")
        return any(first <= int(index) <= last for first, last in self.computed.get(array, ()))

    def values(self, flag):
        """Return the values that a variable can have, or None when the functions do not tell them."""
        if flag not in self.known:
            self.known[flag] = None
            if not self.is_computed(flag):
                self.known[flag] = self.follow(flag)
        return self.known[flag]

    def follow(self, flag):
        """Start from 0 and make every change whose conditions can be true, until there is no new value."""
        found, new = {0}, {0}
        while new:
            last, new = new, set()
            for conditions, sign, value in self.changes[flag]:
                own = [condition for condition in conditions if flag in condition]
                before = [one for one in last if all(truth(condition, flag, one)[0] for condition in own)]
                if not before:
                    continue
                if sign in ("++", "--"):
                    new.update((one + (1 if sign == "++" else -1)) & 0xFF for one in before)
                elif sign == "=" and value.isdigit():
                    new.add(int(value))
                elif sign == "=" and STORY.fullmatch(value) and self.values(value):
                    new |= self.values(value)
                else:
                    return None
            new -= found
            found |= new
        return found


def print_goals(functions, out, game):
    """The goals of the summary that the game shows to the player: when each one is found and when it is reached.

    The words are the ones of the game, and they tell what the player has done: read in order they
    are a walkthrough.
    """
    texts = files.load_texts(game)
    for goal, states in sorted(goals(functions).items()):
        chapter = next(iter(states.values()))[0]
        out.write("goal %d, in the summary of chapter %s\n" % (goal, chapter))
        for state, name in ((1, "to do"), (2, "done")):
            if state in states:
                conditions = states[state][1]
                out.write("    %-6s%s\n" % (name, join(conditions) if conditions else "  always"))
        parts = [texts[files.text_id(0, 90, goal, part)][0] for part in range(10)
                 if files.text_id(0, 90, goal, part) in texts]
        for part in parts:
            out.write("        %s\n" % part)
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


def object_point(function, x, y, rooms):
    """Return (object, x, y) when a point is where the player stands to use an object: objects[2].walkX."""
    match = re.fullmatch(r"objects\[(\d+)\]\.walkX", x)
    if match and y == "objects[%s].walkY" % match.group(1):
        for thing in rooms.get(function.room, {"objects": ()})["objects"]:
            if thing["id"] == int(match.group(1)):
                return thing, thing["walk"][0], thing["walk"][1]
    return None


def print_moves(functions, out, game):
    """Where the player walks and is placed, and how long the scenes wait."""
    texts = files.load_texts(game)
    rooms = {room["id"]: room for room in files.load_rooms(game)}
    for function in functions:
        if not function.scene:
            continue
        for conditions, text in function.statements():
            for name, words in (("engine.walkTo", "walk to"), ("engine.placePlayer", "place at")):
                call = arguments(text, name)
                if call:
                    x, y, facing = call[2:5] if name == "engine.walkTo" else call[:3]
                    found = object_point(function, x, y, rooms)
                    if found:
                        thing, x, y = found
                        name_ = files.object_name(texts, function.room, thing["id"]) or "no name"
                        y = "%s (object %d, %s)" % (y, thing["id"], name_)
                        facing = str(thing["facing"]) if facing == "objects[%d].facing" % thing["id"] else facing
                    if facing.isdigit() and int(facing) < len(files.DIRECTIONS):
                        facing = files.DIRECTIONS[int(facing)]
                    out.write("%-8s %-44s %-9s %s, %s facing %s%s\n" % (
                        function.scene, function.label()[:44], words, x, y, facing, join(conditions)))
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
                    name = files.object_name(texts, function.room, old) or "no name"
                    what = "object %d (%s) becomes %d" % (old, name, new)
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


def print_speakers(functions, out, game, drafts=DRAFTS):
    """Who says the lines: for every speaker number, the animations that talk, the effect that the sound library puts on
    the voice, and the objects the player talks to when it speaks.

    The player is the speaker that turns up with every object. The colours are the ones that the
    original sets with texts.setLineColor(number, red, green, blue).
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
    scenes = name_methods(functions, drafts)
    speech = {address: what for parts in scenes.values() for address, what in parts.speech.items()}
    bodies = {function.address: function for function in functions if function.scene}
    drawn, effects = collections.defaultdict(collections.Counter), collections.defaultdict(collections.Counter)

    def talking_animations(text):
        """The animations that the functions named in a statement draw while they talk."""
        found = set()
        for address in re.findall(r"\bsub_([0-9A-F]{6})\b", text):
            function = bodies.get(address)
            match = re.fullmatch(r"draws (.+) while it talks", role(function, {})) if function else None
            if match:
                name = scenes[function.scene].objects.rename(match.group(1))
                found.add(name if re.match(r"[A-F]\d\d_", name) else "%s of room %d" % (name, function.room))
        return found

    for function in bodies.values():
        for starter, line, wait in spoken_lines(function.body, speech):
            if not starter or not all(part.isdigit() for part in line):
                continue
            speaker = texts[files.text_id(*map(int, line))][1]
            for effect in re.findall(r"\*\?bAudioFX(\w+?)@@\w+ = 1;", bodies[starter].text()):
                effects[speaker][effect] += 1
            # What waits for the line draws who is saying it. In a dialogue it can be one of two.
            waiting = re.search(r"^sub_([0-9A-F]{6})", wait)
            found = talking_animations(bodies[waiting.group(1)].text() if waiting else wait)
            if len(found) == 1:
                drawn[speaker][found.pop()] += 1
    for speaker in sorted(totals):
        colour = "  colour (red, green, blue) %d, %d, %d" % colours[speaker] if speaker in colours else ""
        out.write("speaker %2d  %4d texts%s\n" % (speaker, totals[speaker], colour))
        for title, found in (("is", drawn), ("voice effect", effects), ("heard with", heard)):
            names = ", ".join("%s (%d)" % pair for pair in found[speaker].most_common(6))
            if names:
                out.write("    %-13s %s\n" % (title, names))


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
    close-up of an item must be inside the video of the items. Something must change a variable of the
    story that a scene looks at, and a condition on it must be true at some time.
    """
    texts = files.load_texts(game)
    rooms = {room["id"]: room for room in files.load_rooms(game)}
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
        room = scene_room(scene)
        path = files.game_file(game, "Resource", files.room_archive(room) or "")
        if room not in zones:
            # A room has its areas in runs of four bytes and nine maps of 65536 bytes.
            sizes = [size for _, size in files.read_chunk_table(path)] if os.path.exists(path) else []
            real = room in room_sizes(game) and len(sizes) > 3 and not sizes[1] % 4 and sizes[2] == 9 * 0x10000
            zones[room] = Zones(game, room) if real else None
        return bool(zones[room] and zones[room].at(x, y))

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
                call = arguments(text, name) if function.scene else None
                if not call:
                    continue
                x, y = number(call[first]), number(call[first + 1])
                point = object_point(function, call[first], call[first + 1], rooms)
                if point:
                    _, x, y = point
                if x is not None and y is not None:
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
                if call and function.scene and number(call[0]) is not None:
                    named = not files.item_name(texts, function.room, number(call[0])).startswith("item ")
                    expect("item", named, function, "item %s has no name" % call[0])
            call = arguments(text, "SND_Reproducir")
            effect = call and call[0] == "2" and number(call[2]) is not None
            if effect and function.scene:
                chapter, slot = function.room // 100, number(call[2])
                if chapter not in banks:
                    path = files.game_file(game, "Resource", "RESOURCE.S%02d" % chapter)
                    banks[chapter] = files.load_named(path) if os.path.exists(path) else []
                good = 0 <= slot < len(banks[chapter]) and banks[chapter][slot][0] != "null.wav"
                expect("sound", good, function, "slot %d of RESOURCE.S%02d is empty" % (slot, chapter))
    # The close-up of an item must be inside the video of the items. One without a close-up has frames 0-0.
    for (inventory, item), pictures in sorted(item_frames(functions).items()):
        with open(files.game_file(game, "Datav", item_video(inventory)), "rb") as opened:
            length = struct.unpack_from("<I", opened.read(12), 8)[0]
        for _, first, last, _ in pictures:
            if first or last:
                counts["close-up"] += 1
                # The frames of a video are counted from 1.
                if not 1 <= first <= last <= length:
                    problems.append("%-10s room %d item %d: frames %d-%d, but %s has %d" % (
                        "close-up", inventory, item, first, last, item_video(inventory), length))
    # Where these do not match, the original counts with a variable and looks at another one, or waits for a wrong
    # number: there is something that the player never sees.
    story = Story(functions)
    for function in functions:
        seen = set()
        for conditions, text in function.statements() if function.scene else ():
            change = CHANGE.match(text)
            for flag in STORY.findall(" ".join(conditions + [text[change.end(1):] if change else text])):
                if flag not in seen:
                    seen.add(flag)
                    expect("variable", story.values(flag) != {0}, function, "nothing changes %s" % flag)
            for condition in conditions:
                for flag in STORY.findall(condition):
                    values = story.values(flag)
                    if values and values != {0} and condition not in seen:
                        seen.add(condition)
                        expect("condition", any(truth(condition, flag, value)[0] for value in values), function,
                               "%s, but it can only be %s" % (condition, ", ".join(map(str, sorted(values)))))
    # The program names the items of the second inventory of chapter 5: files.py has a copy of that list.
    for function in functions:
        for conditions, text in function.statements() if function.name == "nameItemsOf510" else ():
            match = re.match(r"itemObjects\[(\d+)\]\.nameIndex = (\d+);$", text)
            if match and conditions == ["item == 255"]:
                item, index = map(int, match.groups())
                counts["name"] += 1
                if files.SECOND_ITEM_NAMES.get(item) != index:
                    problems.append("%-10s item %d of room 510 has name %d" % ("name", item, index))
    for kind in sorted(counts):
        wrong = sum(1 for problem in problems if problem.startswith(kind))
        out.write("%-10s %5d checked, %d do not match\n" % (kind, counts[kind], wrong))
    out.write("\n")
    for problem in problems:
        out.write(problem + "\n")


def is_player_line(texts_):
    """True for the statements of a function that takes one step of a line of the player."""
    return any(text.startswith("engine.updateLine(0, ") for text in texts_)


def state_set(function):
    """The variable where a function puts the state that it gets, and the animation that shows it, or None.

    Nearly everything that moves has a state: see states.py. In a group the function also gets which one."""
    state, shown = None, collections.Counter()
    wanted = {"int a1": [("", "a1")], "int a1, int a2": [("[a1]", "a2"), ("[a2]", "a1")]}.get(function.parameters, ())
    for _, text in function.statements():
        match = re.fullmatch(r"([A-F]\d\d_\w+|g_\w+)(\[a[12]\]|) = (a[12]);", text)
        if match and match.group(2, 3) in wanted:
            state = match.group(1)
        shown.update(found for found, what in DRAWN.findall(text) if what == "Set")
    return (state, max(shown, key=shown.get, default="")) if state and (shown or "State" in state) else None


def state_moved(function, states):
    """The state, among some variables, that a function moves on: it looks at it, changes it, shows the next frame."""
    text = function.text()
    if function.parameters in ("", "int a1") and re.search(r"SetFrame\(.* [+-] 1\)|iFotogramaActual(\+\+|--);", text):
        for state, setter in states.items():
            name = r"\b%s(?:\[a1\])?" % re.escape(state)
            looks = re.search(r"(?:switch|if) \(!?%s|= (?:\(\w+\))?%s(?: - 1)?;" % (name, name), text)
            if looks and ("sub_%s(" % setter in text or re.search(name + " = ", text)):
                return state
    return None


def state_tested(function, states):
    """The state, among some variables, that a function only compares with some numbers: is that thing still?"""
    lines = [text for _, text in function.body if text and not re.fullmatch(r"\w+ local_\w+;", text)]
    match = re.fullmatch(r"(local_\w+) = (\w+);", lines[0]) if lines and not function.parameters else None
    rest = r"%s -= \d+;|if \(.*\b%s\b.*\) \{|switch \(%s\) \{|case \d+:|default:|return [01];|\}"
    if match and match.group(2) in states and all(
            re.fullmatch(rest % ((match.group(1),) * 3), text) for text in lines[1:]):
        return match.group(2)
    return None


def sound_roles(functions):
    """{address: role} for the functions that start the sounds and the music of the rooms of a chapter.

    A function calls two others, that look at the room where the player comes from: the sounds first."""
    texts, roles = {function.address: function.text() for function in functions}, {}
    for address, text in texts.items():
        match = re.fullmatch(r"sub_(\w+)\(\);\nsub_(\w+)\(\);", text)
        if match and "previousRoom / 10" in texts.get(match.group(1), ""):
            roles[address] = "starts the sounds and the music of a room"
            roles[match.group(1)] = "starts the sounds of a room"
            roles[match.group(2)] = "starts the music of a room"
    return roles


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
    # Sometimes the other character has to stop before.
    if calls and "texts.startLine(" in calls[-1] and (
            len(calls) == 1 or len(calls) == 2 and calls[0].startswith("sub_") and "(1, a1, a2, a3, " in calls[1]):
        return "a line of another character"
    if any(".map_insert(" in text for text in texts_):
        return "gives the saved games the names of its variables"
    if calls and all(text.startswith("saveFile.saveVariable(") for text in calls):
        return "saves its variables"
    if any(text == "if (soundTimer != 2) {" for _, text in function.body[:6]):
        return "plays a sound now and then"
    if calls and all(text.startswith("chapter.setItem(") for text in calls):
        return "shows the items in their state"
    if len(texts_) == 1 and texts_[0].startswith("(*waitLine)("):
        return "waits for the line of another character"
    if any("texts.prepareChoices(" in text for text in texts_):
        return "runs a dialogue"
    if any(text.startswith(("texts.setOption(", "texts.resetDialogue(")) for text in texts_):
        return "sets up a dialogue"
    if any(text.startswith("texts.runChoice(") for text in texts_) and "engine.updateChoices();" in texts_:
        return "goes on with a dialogue until somebody has to choose"
    mouths = [name for name in ("playerMouthFrame", "mouthFrame")
              for text in texts_ if text.startswith("return ") and re.search(r"\b%s\(" % name, text)]
    if mouths and len(calls) == len(mouths):
        return "gives the frame of the mouth of %s" % ("the player" if mouths[0] == "playerMouthFrame" else "the other")
    if state_set(function):
        return "sets the state %s of %s" % state_set(function)
    # A condition is not a statement: this looks at every line of the function.
    lines = [text for _, text in function.body]
    targets = {found for text in texts_ for found, what in DRAWN.findall(text) if what == "Set"}
    if len(targets) == 1 and any("randomBlink(" in text for text in lines):
        return "moves the mouth of %s" % targets.pop()
    if len(targets) == 1 and all(".SetFrame(" in text for text in calls):
        return "sets the frame of %s" % targets.pop()
    loop = [text for _, text in function.body if text.startswith("while (")]
    drawing = ("(*sceneAnimate)", "(*sceneDraw)", "(*updateLines)", "engine.updateScreen")
    if len(loop) == 1 and calls and all(text.startswith(drawing) for text in calls):
        return "waits %s" % loop[0][:-2].replace("while", "while", 1)
    videos = {match.group(1) for text in lines for match in VIDEO.finditer(text)}
    if len(videos) == 1 and any("engine.playVideo(" in text for text in texts_) and len(texts_) <= 12:
        return "plays the video %s" % videos.pop()
    if len(calls) == 2 and calls[0].startswith("engine.say(") and calls[1] == "waitItemLine();":
        return "says a line over the close-up of an item"
    drawn = {found for text in texts_ for found, what in DRAWN.findall(text) if what == "Draw"}
    if len(drawn) == 1 and any(text.startswith("engine.updateLine(") for text in texts_) and len(texts_) <= 6:
        return "draws %s while it talks" % drawn.pop()
    gestures = set()
    for text in texts_:
        call = arguments(text, "engine.drawPlayerAnimation")
        if call:
            gestures.add(call[0].lstrip("&"))
    if len(gestures) == 1 and is_player_line(texts_) and len(texts_) <= 6:
        return "draws the player as %s, talking" % gestures.pop()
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


def saved_fields(symbols, name):
    """What symbols.txt knows of the inside of a saved variable: ": 1 Step of 17 bytes: 0 zone, 1 direction..."."""
    if name not in symbols.variables:
        return ""
    _, count, _, type_name = symbols.variables[name]
    if not type_name:
        return ""
    structure = symbols.structures[type_name]
    fields = ", ".join("%d %s" % (offset, field[0]) for offset, field in sorted(structure.fields.items()))
    return ": %s %s of %d bytes: %s" % (count or 1, type_name, structure.size, fields)


def print_state(functions, out, game, drafts=DRAFTS):
    """The variables that the original saves, as a C++ structure."""
    path = os.path.join(drafts, "saved_names.txt")
    if not os.path.exists(path):
        sys.exit("%s: not found. Make it with: python lift.py scene all" % path)
    symbols = lift.Symbols(os.path.join(lift.TOOL_FOLDER, "symbols.txt"))
    out.write("// The variables that the original saves, sorted by address.\nstruct State {\n")
    out.write("\t%-40s // the story: A00_incid, A01_incid... are in scenes/%s\n" % ("byte flags[kFlagCount];", FLAGS))
    computed = Story(functions).computed
    used = collections.Counter()
    for line in open(path, encoding="utf-8"):
        match = re.match(r"([0-9A-F]+) +(\d+) +(\S+)", line)
        if not match:
            continue
        size, name = int(match.group(2)), match.group(3)
        if re.fullmatch(r"[A-F]\d\d_incid", name) and name not in computed:
            continue
        short = re.sub(r"\W", "_", name.split(".")[-1])
        used[short] += 1
        if used[short] > 1:
            short = re.sub(r"\W", "_", name)
        # An array of numbers larger than a byte is in symbols.txt.
        element = symbols.variables.get(name, (name, None, None, None))[2] or 1
        kind = {1: "byte", 2: "uint16", 4: "uint32"}.get(size) or {1: "byte", 2: "uint16", 4: "uint32"}[element]
        kind += " %s;" % short if size in (1, 2, 4) else " %s[%d];" % (short, size // element)
        rest = ", only %s: the others are flags" % " and ".join("%d to %d" % pair for pair in computed[name]) if (
            name in computed) else ""
        out.write("\t%-40s // %s%s%s\n" % (kind, name, rest, saved_fields(symbols, name)))
    out.write("};\n")


def room_functions(functions, drafts, room):
    """Return the functions that a room installs, by number, and all the functions of its scene, by address."""
    path = os.path.join(drafts, "scene_%s.cpp" % scene_name(room)) if room >= 100 else ""
    if not os.path.exists(path):
        return {}, {}
    return read_installed(path)[0].get(room, {}), {f.address: f for f in functions if f.scene == scene_name(room)}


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


# What waits for the end of a line: of the player, of another character, or of both of them in a dialogue.
WAITS = {"waitPlayerLine": "player", "waitItemLine": "player", "waitLine": "other"}
WAIT = re.compile(r"\(?\*?(?:sub_)?(\w+?)\)?\((?:1, 1, 1, 1(?:, &\w+)?)?\);")
WALK = re.compile(r"engine\.walkTo\(gameEngine\.Sprite\.camAct\.x, gameEngine\.Sprite\.camAct\.y, "
                  r"(.+), (.+), (.+), 0, 1\);$")
PLACE = re.compile(r"engine\.placePlayer\((.+), (.+), (.+), 0, 255\);$")
TO_OBJECT = re.compile(r"(walkTo|placePlayer)\(objects\[(\d+)\]\.walkX, objects\[\2\]\.walkY, (.+)\);$")
GO = re.compile(r"engine\.goToRoom\((\d+), (.+)\);$")
# The sounds, and the steps of an animation: from which side they come, and how loud. What sounds under the feet of the
# player is in map 6.
SOUND = re.compile(r"SND_Reproducir\(2, -1, (.+), 1, 0, ([^,]+), 0\.0f, 0\.0f, 0\.0f, ([^,]+), \3, 0, 0, 1\);")
STEP = re.compile(r"SND_ReproducirPasoAni\((.+), 0, ([^,]+), 0\.0f\);")
UNDER_THE_PLAYER = "mapValue(6, gameEngine.Sprite.camAct.x, gameEngine.Sprite.camAct.y)"
# A line that starts, before it gets its last name, and a variable of the game that changes.
START = re.compile(r"start(Line|Other)\(")
CHANGED = re.compile(r"((?:_state\.)?[A-F]\d\d_[\w\[\]]+|g_[0-9A-F]+)(?:\+\+| = [\w.\[\]]+);(?: // .*)?")
RANDOM = re.compile(r"randomNumber\(\) % (\d+)")
NEXT_FRAME = ["(*sceneAnimate)();", "(*sceneDraw)(0, 1);", "engine.updateScreen();"]
LOOPS = ("while", "for", "do", "switch")


def next_statement(body, index):
    """The place of the statement that runs after another one: len(body) at the end, or None when a loop goes on."""
    depth, position = body[index][0], index + 1

    def opening(level):
        """Where the block at a depth starts, around the statement."""
        return next(number for number in range(position - 1, -1, -1)
                    if body[number][0] == level and body[number][1].endswith("{"))

    while position < len(body):
        level, text = body[position]
        if text == "break;":
            # Out of the switch: the first block around that is one, or a loop.
            level -= 1
            while not body[opening(level)][1].startswith(LOOPS):
                level -= 1
            if not body[opening(level)][1].startswith("switch"):
                return None
            position = body.index((level, "}"), position) + 1
            depth = level
        elif text.startswith("}") and level < depth:
            if text.startswith("} while") or body[opening(level)][1].startswith(("while", "for", "do")):
                return None
            # The other branches do not run.
            position = body.index((level, "}"), position) + 1
            depth = level
        elif text.startswith("case ") or text == "default:":
            position += 1
        else:
            return position
    return position


def ends_function(body, index):
    """True when nothing runs after a statement."""
    after = next_statement(body, index)
    return after == len(body) or after is not None and body[after][1] == "return;"


def fold_changes(body):
    """Write changeMaps, and the list that it gets on the stack, as changeZone(4, 0) and changeObject(2, 0).

    Twice the original counts more changes than it lists, and takes the others from what is left on the
    stack: a mistake, that becomes a comment.
    """
    sets = collections.defaultdict(list)        # {place of a local variable: the values that the function gives it}
    for _, text in body:
        match = re.match(r"local_([0-9A-F]+) = ([^;]+);$", text)
        if match:
            sets[int(match.group(1), 16)].append(match.group(2))
    result, folded = [], set()
    for depth, text in body:
        call = re.match(r"engine\.changeMaps\((\w+), &local_([0-9A-F]+)\);$", text)
        if not call:
            result.append((depth, text))
            continue
        # What fills the list: the statements just before the call, or the ones before it in the blocks around it
        # that set a variable once and for all.
        known, near, level = {}, True, depth
        for before, other in reversed(result):
            match = re.match(r"local_([0-9A-F]+) = ([^;]+);$", other)
            near, level = near and bool(match) and before == depth, min(level, before)
            if match and before == level and (near or len(sets[int(match.group(1), 16)]) == 1):
                known.setdefault(int(match.group(1), 16), match.group(2))
        count, counter = number(call.group(1)), None
        if count is None:
            counter = int(call.group(1)[6:], 16)
            count = number(known.get(counter) or (sets[counter][0] if len(sets[counter]) == 1 else "")) or 0
        # The list has three bytes for each change: the map, the old value and the new one.
        first = int(call.group(2), 16)
        places = [[first - 3 * one - offset for offset in range(3)] for one in range(count)]
        listed = [one for one in places if set(one) <= set(known) and known[one[0]] in ("0", "1")]
        if not listed or any(sets.get(one[0]) for one in places if one not in listed):
            result.append((depth, text))
            continue
        note = "" if len(listed) == count else (
            " // the original counts %d changes here, and lists only %d" % (count, len(listed)))
        for kind, old, new in listed:
            change = "changeZone" if known[kind] == "0" else "changeObject"
            result.append((depth, "%s(%s, %s);%s" % (change, known[old], known[new], note)))
            folded.update("local_%X" % place for place in (kind, old, new))
        folded.add(call.group(1))
    return drop_unread(result, folded)


def drop_unread(body, names):
    """Take out the statements that set some local variables, when nothing reads them any more, and the ones that
    only keep the place of the stack."""
    text = "\n".join(one for _, one in body)
    uses = collections.Counter(re.findall(r"\blocal_[0-9A-F]+\b", text))
    declared = collections.Counter(name for line in re.findall(r"^(?:int|byte|uint16) local_.*;$", text, re.MULTILINE)
                                   for name in re.findall(r"local_[0-9A-F]+", line))
    sets = collections.Counter(re.findall(r"^(local_[0-9A-F]+) = [^;()]+;$", text, re.MULTILINE))
    unread = {name for name in sets if uses[name] == sets[name] + declared[name]}
    return [(depth, one) for depth, one in body
            if not (re.match(r"local_[0-9A-F]+ = [^;()]+;$", one) and one.split(" ")[0] in unread
                    and (one.split(" ")[0] in names or one.endswith("= esp;")))]


def short_option(numbers, room):
    """The numbers of an option of a dialogue without the ones that nearly always are the same, or None.

    They are the room of the line and of the answer, the answer when there is none, and the last four.
    """
    line, answer, last = numbers[5:7], numbers[8:10], numbers[10:]
    if numbers[4] != str(room) or numbers[7] != ("0" if answer == ["0", "0"] else str(room)):
        return None
    last = [] if last == ["1", "0", "0", "0"] else last
    return numbers[:4] + line + (answer if last or answer != ["0", "0"] else []) + last


def match_lines(lines, start, patterns):
    """Whether some lines in a row are like some (depth from the first one, expression) pairs."""
    return start + len(patterns) <= len(lines) and all(
        depth == lines[start][0] + offset and re.fullmatch(pattern, text.split(" // ")[0])
        for (offset, pattern), (depth, text) in zip(patterns, lines[start:start + len(patterns)]))


def turn_of_lines(lines, index, counters):
    """The three ways to say some lines in their order, once each, and then any of them.

    Return the flag that counts them, how many lines there are, where the two calls and the step of the flag are,
    and how many statements this takes, or None. With a switch nothing is said when the flag has gone further than
    the last line: this happens when something else changes it too, so "counters" holds the ones that only count.
    """
    depth, text = lines[index]
    rest = [(1, r".*"), (1, r".*"), (0, r"\} else \{"), (1, r".*"), (0, r"\}")]
    match = re.fullmatch(r"if \((\S+) < (\d+)\) \{", text)
    if match and match_lines(lines, index, [(0, r".*")] + rest):
        return match.group(1), int(match.group(2)), index + 1, index + 2, index + 4, 6
    match = re.fullmatch(r"(local_\w+) = (\S+);", text)
    test = r"if \(%s >= 0 && %s <= \d+\) \{" % ((match.group(1),) * 2) if match else ""
    if match and match_lines(lines, index, [(0, r".*"), (0, test)] + rest):
        count = int(re.search(r"<= (\d+)", lines[index + 1][1]).group(1)) + 1
        return match.group(2), count, index + 2, index + 3, index + 5, 7
    match, count = re.fullmatch(r"switch \((\S+)\) \{", text), 0
    while match and lines[index + count + 1:index + count + 2] == [(depth, "case %d:" % count)]:
        count += 1
    rest = [(0, r"case .*"), (1, r".*"), (1, r".*"), (1, r"break;"), (0, r"case %d:|default:" % count), (1, r".*"),
            (0, r"\}")]
    if count and match_lines(lines, index + count, rest) and match.group(1).replace("_state.", "") in counters:
        return match.group(1), count, index + count + 1, index + count + 2, index + count + 5, count + 7
    return None


def find_counters(functions):
    """The variables that start from 0 and that only one statement changes, one step at a time."""
    changes = collections.defaultdict(list)
    for function in functions:
        for _, text in function.body:
            match = re.match(r"(\S+?)(\+\+|--| [-+*/|&^]?= .+);", text)
            if match:
                changes[match.group(1)].append(match.group(2))
    return {name for name, found in changes.items() if found == ["++"]}


def fold_next_lines(lines, counters):
    """Write as nextLine(flag, count) the way to say some lines in their order, once each, and then any of them.

    "if (flag < 2) { startLine(3, flag); flag++; } else { say(3, _random.getRandomNumber(1)); }" becomes
    "say(3, nextLine(flag, 2));".
    """
    result, index = [], 0
    while index < len(lines):
        turn = turn_of_lines(lines, index, counters)
        if turn:
            flag, count, first, step, again, size = turn
            one = re.fullmatch(r"(\w+)\((.+), %s(?: \+ (\d+))?\);" % re.escape(flag), lines[first][1])
            two = re.fullmatch(r"(\w+)\((.+), _random\.getRandomNumber\(%d\)(?: \+ (\d+))?\);" % (count - 1),
                               lines[again][1])
            if (one and two and lines[step][1] == flag + "++;" and one.group(1, 2, 3) == two.group(1, 2, 3)
                    and one.group(1) in ("say", "startLine", "startOther", "showItem")):
                more = ", " + one.group(3) if one.group(3) else ""
                result.append((lines[index][0], "%s(%s, nextLine(%s, %d%s));" % (
                    one.group(1), one.group(2), flag, count, more)))
                index += size
                continue
        result.append(lines[index])
        index += 1
    return result


def read_start(text, speech, count=3):
    """The function that starts a line of text, "" for the one of the player, and its room, group and index."""
    match = re.match(r"(engine\.say|sub_([0-9A-F]{6}))\(", text)
    call = arguments(text, match.group(1)) if match and speech.get(match.group(2), "start") == "start" else None
    return (match.group(2) or "", call) if call and len(call) == count and (
        match.group(2) is None or match.group(2) in speech) else ("", None)


def last_lines(lines, end, depth):
    """The places of the lines of text that start at the end of a block, one for each way through it, or None.

    Some variables can change after a line."""
    place = end - 1
    while place >= 0 and lines[place][0] == depth and CHANGED.fullmatch(lines[place][1]):
        place -= 1
    if place < 0 or lines[place][0] != depth:
        return None
    if START.match(lines[place][1]):
        return [place]
    if place != end - 1 or lines[place][1] != "}":
        return None
    found, close = [], place
    while True:
        head = next(number for number in range(close - 1, -1, -1)
                    if lines[number][0] == depth and lines[number][1].endswith("{"))
        branch = last_lines(lines, close, depth + 1)
        # Without an else there is a way with no line. The rest are loops and switches.
        if branch is None or close == place and lines[head][1] != "} else {":
            return None
        found += branch
        if lines[head][1].startswith("if ("):
            return found
        close = head


def fold_waits(lines, waits, last=False):
    """Write as say(3, 0) a line that starts and the statement that waits for its end.

    The last line that a function starts is a say() too: nothing else happens until its end. This, startLine() for the
    lines of everybody that nobody waits for, and the waits after an if, are for the end, when "last" is set.
    """
    def waiting(text, start):
        """Whether a statement waits for the line of somebody."""
        wait = WAIT.fullmatch(text)
        return wait and waits.get(wait.group(1)) in ("both", {"Line": "player", "Other": "other"}[start])

    def changes(place):
        """Where the changes that come just after a line end."""
        depth, after = result[place][0], place + 1
        while last and after < len(result) and result[after][0] == depth and CHANGED.fullmatch(result[after][1]):
            after += 1
        return after

    def finish(place, after, name):
        """Give its name to a line. What changes after a say() goes before it, or it would only change at its end."""
        depth, text = result[place]
        after = after if name == "say" else place + 1
        result[place:after] = result[place + 1:after] + [(depth, name + text[text.index("("):])]

    result = list(lines)
    for place in range(len(result) - 1, -1, -1):
        depth, text = result[place]
        start = START.match(text)
        if last and not start and text != "}" and place and result[place - 1] == (depth, "}"):
            before = last_lines(result, place, depth) if WAIT.fullmatch(text) else None
            if before and all(waiting(text, START.match(result[one][1]).group(1)) and not is_looked_at(result, one)
                              for one in before):
                del result[place]
                for one in before:
                    finish(one, changes(one), "say")
        if not start:
            continue
        after = changes(place)
        if after < len(result) and result[after][0] == depth and waiting(result[after][1], start.group(1)) and not (
                last and is_looked_at(result, place)):
            del result[after]
            finish(place, after, "say")
        elif last:
            ends = ends_function(result, after - 1) and not is_looked_at(result, place)
            finish(place, after, "say" if ends else "startLine")
    return result


def is_looked_at(lines, place):
    """Whether what changes just after a line is in the line too: "startLine(3, flag); flag++;"."""
    text = lines[place][1].split(" // ")[0]
    for _, after in lines[place + 1:]:
        match = CHANGED.fullmatch(after)
        if not match:
            return False
        if match.group(1) in text:
            return True
    return False


def spoken_lines(body, speech):
    """Yield the lines that a draft starts: what starts each one, its room, group and index, what waits for it or ""."""
    waits = dict(WAITS, **speech)
    for index, (_, text) in enumerate(body):
        starter, call = read_start(text, speech)
        if not call:
            # A function can also take which one of two characters speaks, before the text, or something else after it.
            starter, call = read_start(text, speech, 4)
            call = call and (call[:3] if call[0].isdigit() and int(call[0]) >= 100 else call[1:])
        if call:
            after = next_statement(body, index)
            while after is not None and after < len(body) and CHANGED.fullmatch(body[after][1]):
                after = next_statement(body, after)
            wait = WAIT.fullmatch(body[after][1]) if after is not None and after < len(body) else None
            yield starter, call, wait.group() if wait and waits.get(wait.group(1), "start") != "start" else ""


def fold_movies(lines, silent):
    """Write as playMovie("VA02.000", &function) what the original does to play a video from the start to the end.

    "silent" holds the functions that a video calls at each frame, and that do nothing."""
    result = list(lines)
    for index in range(len(result) - 1, -1, -1):
        if not match_lines(result, index, [
                (0, r'if \(videos\.openVideo\(videoSlot, "DATAV\\\\[^"]+"\)\) \{'),
                (1, r"playVideo\(videoSlot, &\w+, 1, 0\);"), (1, r"videos\.closeVideo\(videoSlot\);"), (0, r"\}")]):
            continue
        depth = result[index][0]
        around = [(depth, text) for text in ("input.clearInput();", "choicesLayer.FillTexture(0, 0);",
                                             "videoPlaying = 1;", "videoSlot = 1;")]
        if not all(line in result[:index] for line in around) or (depth, "videoPlaying = 0;") not in result[index:]:
            continue
        movie = re.search(r'DATAV\\\\([^"]+)', result[index][1]).group(1)
        follower = re.search(r"&(\w+)", result[index + 1][1]).group(1)
        result[index:index + 4] = [(depth, 'playMovie("%s"%s);' % (
            movie, "" if follower in silent else ", &" + follower))]
        result.reverse()
        result.remove((depth, "videoPlaying = 0;"))
        for line in around:
            result.remove(line)
        result.reverse()
    return result


def fold_hints(lines, room):
    """Write as hint(step, line, picture) what the help says at a point of the story: the picture is for the next times.

    With two pictures they take turns. sayHint(line) is for a line that goes with another one."""
    result = list(lines)
    # Help_incid[2] tells which one of the two pictures comes next.
    turn, one_picture = r"Help_incid\[2\]", r"showHelpPicture\((\d+)\);"
    alternate = [r"showHelpPicture\(%s(?: \* (\d+))? \+ (\d+)\);" % turn, turn + r" \^= 1;"]
    either = [r"if \(!%s\) \{" % turn, one_picture, r"\} else \{", one_picture, r"\}", turn + r" \^= 1;"]

    def matches(place, patterns):
        """The numbers in some lines in a row, or None."""
        texts = [text for _, text in result[max(place, 0):place + len(patterns)]]
        found = [re.fullmatch(pattern, text) for pattern, text in zip(patterns, texts)]
        return [group for one in found for group in one.groups()] if place >= 0 and all(found) else None

    index = len(result) - 1
    while index > 0:
        index -= 1
        depth, text = result[index]
        line = re.fullmatch(r'startHelpLine\(%d, 90, (\d+)\);( // ".*")?' % room, text)
        if not line or result[index + 1] != (depth, "waitHelpLine();"):
            continue
        start, step, pictures, between = index, None, [], []
        if re.fullmatch(r"setHelpGesture\(\d\);", result[index - 1][1]) and result[index - 1][0] == depth:
            start, between = index - 1, [result[index - 1]]
        for patterns in ([one_picture], alternate, either):
            place = start - len(patterns) - 2
            found = matches(place, [r"if \(!setHelpStep\((\d+)\)\) \{"] + patterns + [r"\}"])
            if found and result[place][0] == depth:
                step, *pictures = found
                if patterns is alternate:
                    pictures = [pictures[1], str(int(pictures[1]) + int(pictures[0] or 1))]
                start = place
                break
        found = matches(start - 1, [r"setHelpStep\((\d+)\);"])
        if step is None and found and result[start - 1][0] == depth:
            step, start = found[0], start - 1
        if step is None:
            start, between = index, []
        call = "hint(%s)" % ", ".join([step, line.group(1)] + pictures) if step else "sayHint(%s)" % line.group(1)
        result[start:index + 2] = between + [(depth, call + ";" + (line.group(2) or ""))]
        index = start
    return result


def lines_like(text):
    """Some lines of code for match_lines(): a star is any name."""
    lines = [line for line in text.split("\n") if line.strip()]
    return [(len(line) - len(line.lstrip("\t")), re.escape(line.strip()).replace(r"\*", r"\w+")) for line in lines]


# The parts of the loop that is in all the dialogues: the player chooses a line, says it and gets the answer; then
# comes the next menu.
CHOOSE = lines_like("""
texts.prepareChoices();
if (rowCount > 1) {
	input.enableInput();
	previousRow = 255;
	choiceMade = 0;
	gameEngine.Sprite.bPintarTextoSprite = 0;
	gameEngine.textControl.bPintarTextoPerso = 0;
	*();
	event = texts.chosenOption()->event;
	eventDelay = texts.chosenOption()->delay;
	input.disableInput();
	if (escapePressed) {
		escapePressed = 0;
""")
CHOSEN_LINE = lines_like("""
int * = texts.chosenOption();
int * = texts.chosenOption();
say(texts.chosenOption()->room, *->group, *->index);
""")
ANSWER = lines_like("""
if (texts.chosenOption()->answerGroup || texts.chosenOption()->answerIndex) {
	int * = texts.chosenOption();
	int * = texts.chosenOption();
	say(texts.chosenOption()->answerRoom, *->answerGroup, *->answerIndex);
}
""")
NEXT_MENU = lines_like("""
if (texts.chosenOption()->onlyOnce == 1) {
	texts.chosenOption()->visible = 0;
}
if (rowCount == 1 && currentMenu == texts.chosenOption()->nextMenu) {
	texts.chosenOption()->visible = 0;
	currentMenu = 0;
} else if (texts.chosenOption()->nextMenu == 255) {
	* = 1;
} else {
	currentMenu = texts.chosenOption()->nextMenu;
}
""")


def fold_dialogue(lines):
    """Write the parts of the loop of a dialogue as choose(), sayChosenLine(), sayAnswer() and nextMenu()."""
    result = list(lines)
    for index in range(len(result) - 1, -1, -1):
        depth = result[index][0]
        if match_lines(result, index, CHOOSE):
            start = index + len(CHOOSE)
            end = result.index((depth + 1, "}"), start)
            if result[end + 1:end + 4] == [(depth, "} else {"), (depth + 1, "chosenRow = 0;"), (depth, "}")]:
                # What is said when the player leaves with Escape.
                leaving = [(level - 1, text) for level, text in result[start:end]]
                result[index:end + 4] = [(depth, "if (!choose()) {")] + leaving + [(depth, "}")]
        elif match_lines(result, index, CHOSEN_LINE):
            result[index:index + len(CHOSEN_LINE)] = [(depth, "sayChosenLine();")]
        elif match_lines(result, index, ANSWER):
            result[index:index + len(ANSWER)] = [(depth, "sayAnswer();")]
        elif match_lines(result, index, NEXT_MENU):
            after = index + len(NEXT_MENU)
            over = next(text.split(" ")[0] for _, text in result[index:after] if text.endswith(" = 1;"))
            start = (depth - 1, "%s = 0;" % over)
            uses = sum(over in text for _, text in result if not re.match(r"\w+ local_", text))
            if uses == 3 and start in result and result[after:after + 1] == [(depth - 1, "} while (!%s);" % over)]:
                result[index:after + 1] = [(depth - 1, "} while (nextMenu());")]
                result.remove(start)
            else:
                result[index:after] = [(depth, "if (!nextMenu()) {"), (depth + 1, "%s = 1;" % over), (depth, "}")]
    return result


def tell_choices(lines, chosen, texts):
    """Write next to each case of a dialogue the words that the player has chosen."""
    result, menu, menus, choices = [], 0, None, None
    for depth, text in lines:
        case = re.fullmatch(r"case (\d+):", text)
        if text == "switch (currentMenu) {":
            menus = depth
        elif text == "switch (optionOfRow[chosenRow]) {":
            choices = depth
        elif depth == menus and case:
            menu = int(case.group(1))
        elif depth == choices and case and (menu, int(case.group(1))) in chosen:
            words = texts.get(files.text_id(*chosen[menu, int(case.group(1))]))
            text += ' // "%s"' % words[0] if words else ""
        elif text == "}":
            menus, choices = menus if depth != menus else None, choices if depth != choices else None
        result.append((depth, text))
    return result


class NotFolded(Exception):
    """A loop does something that the numbers of some frames do not tell."""


# An animation, "animation12", "_state.A01_DanAnim" or "animation[13 + a1]", or a pointer to one, "talk104".
SHOWN = r"([\w.]+(?:\[[^\[\]]*\])?)"
SHOWS_RE = re.compile(r"drawPlayerAnimation\(&?%s\);|%s(?:\.|->)DrawFrame\(&roomLayer\[(\d+)\], 1, 0, 0\);" % (
    SHOWN, SHOWN))
NEXT_TURN = ["sceneAnimate();", "sceneDraw(0, 0);", "updateScreen();"]


def block_end(lines, start):
    """The line that closes the block that a line opens."""
    return next(index for index in range(start + 1, len(lines)) if lines[index][0] == lines[start][0]
                and lines[index][1].startswith("}"))


def frame_value(text, frames):
    """The value of an expression where only the frames of some animations change."""
    text = re.sub(SHOWN + r"(?:\.|->)iFotogramaActual", lambda found: str(frames.get(found.group(1))),
                  text.replace("(int16)", ""))
    if re.search(r"[A-Za-z_\[]", text):
        raise NotFolded(text)
    text = re.sub(r"!(?!=)", " not ", text.replace("&&", " and ").replace("||", " or ")).replace("/", "//")
    return int(eval(text))


def run_turn(lines, frames):
    """Run some lines of a loop. Return the animations that they show, as [(name, frame, layer or None for the place of
    the player)], and the lines that do something else, with how much deeper they are."""
    shown, others, index = [], [], 0
    while index < len(lines):
        depth, text = lines[index]
        sets, shows = re.fullmatch(SHOWN + r"(?:\.|->)SetFrame\((.+)\);", text), SHOWS_RE.fullmatch(text)
        if sets:
            frames[sets.group(1)] = frame_value(sets.group(2), frames)
        elif shows:
            name = shows.group(1) or shows.group(2)
            if name not in frames:
                raise NotFolded(name)
            shown.append((name, frames[name], shows.group(3)))
        elif text.startswith("if (") and "iFotogramaActual" in text:
            # Only one of its branches runs.
            start, done = index, False
            while lines[start][1] != "}":
                end = block_end(lines, start)
                condition = re.fullmatch(r"(?:\} else )?if \((.+)\) \{", lines[start][1])
                if not done and (not condition or frame_value(condition.group(1), frames)):
                    done, (more, rest) = True, run_turn(lines[start + 1:end], frames)
                    shown, others = shown + more, others + rest
                start = end
            index = start
        else:
            end = index
            while lines[end][1].endswith("{"):
                end = block_end(lines, end)
            for level, line in lines[index:end + 1]:
                if re.search(r"iFotogramaActual|\.changed|SetFrame|DrawFrame|EraseFrame|drawPlayer", line) or re.match(
                        r"(break|return|continue|goto)\b|do \{|while |for ", line):
                    raise NotFolded(line)
                others.append((level - depth, line))
            index = end
        index += 1
    return shown, others


def frame_before(lines, name, depth):
    """The frame of an animation after some lines, or None when it is not sure."""
    chunk = re.sub(r"^animation(\d+)$", r"\1", name)
    for level, text in reversed(lines):
        if level < depth and re.match(r"(do|while|for)\b", text):
            return None
        depth = min(depth, level)
        call = re.fullmatch(r"(?:animate|animateLayer)\((.+)\);", text)
        numbers = call.group(1).split(", ") if call else []
        if chunk in numbers[:1] + numbers[3:4]:
            return int(numbers[5 if chunk in numbers[3:4] and numbers[5:] else 2]) if level == depth else None
        if not call and re.search(r"(?<![\w.])%s(?!\w)" % re.escape(name), text) and not SHOWS_RE.fullmatch(text):
            sets = re.fullmatch(re.escape(name) + r"(?:\.|->)SetFrame\((\d+)\);", text)
            return int(sets.group(1)) if sets and level == depth else None
    return None


def read_loop(lines, index, before):
    """What the loop that starts at a line shows, turn by turn: [(what run_turn() gives)], or None.

    Every turn must wait for the same timer, and be decided by the frames alone. "before" are the lines before it."""
    end = block_end(lines, index)
    until, body = re.fullmatch(r"\} while \((.+)\);", lines[end][1]), lines[index + 1:end]
    timer = re.fullmatch(r"if \((sceneTimers\[\d\]|playerTimer) == 2\) \{", body[0][1]) if body else None
    if not until or not timer:
        return None
    close = block_end(body, 0)
    if body[close - 1][1] != timer.group(1) + " = 1;" or [text for _, text in body[close + 1:]] != NEXT_TURN:
        return None
    names = set(re.findall(SHOWN + r"(?:\.|->)iFotogramaActual", "\n".join(text for _, text in lines[index:end + 1])))
    frames = {name: frame_before(before, name, lines[index][0]) for name in names}
    frames = {name: frame for name, frame in frames.items() if frame is not None}
    turns = []
    try:
        while len(turns) < 1000:
            turns.append(run_turn(body[1:close - 1], frames))
            if not frame_value(until.group(1), frames):
                return turns
    except (NotFolded, SyntaxError):
        pass
    return None


def tell_turns(turns):
    """The turns of a loop as calls of animate() and animateLayer(), with the rest between them, or None.

    Each piece is [first frame, last frame] of what is in the place of the player and of what is on a layer."""
    pieces = []
    for shown, others in turns:
        player = [(name, frame) for name, frame, layer in shown if layer is None]
        layer = [(name, frame) for name, frame, layer in shown if layer is not None]
        if len(player) > 1 or len(layer) > 1 or not shown:
            return None
        now = [one[0] if one else None for one in (player, layer)]
        last = pieces[-1][0] if pieces and not others else [()] * 2
        if all(one == old or one and old and one[0] == old[0] and one[1] - old[2] in (1, -1) and (
                old[1] == old[2] or (one[1] > old[2]) == (old[2] > old[1])) for one, old in zip(now, last)):
            for one, old in zip(now, last):
                if one:
                    old[2] = one[1]
        else:
            pieces.append(([one and [one[0], one[1], one[1]] for one in now], others))
    if len(pieces) > 5 + sum(1 for _, others in turns if others):
        return None
    result = []
    for (player, layer), others in pieces:
        numbers = [[re.sub(r"^animation(\d+)$", r"\1", name), str(first), str(last)]
                   for name, first, last in filter(None, (player, layer))]
        if player and layer and player[1:] == layer[1:]:
            numbers[1:] = [numbers[1][:1]]
        call = "%s(%s);" % ("animate" if player else "animateLayer", ", ".join(sum(numbers, [])))
        result += others + [(0, call)]
    return result


def fold_animations(lines):
    """Write as animate(12, 1, 18) the loops that show some frames of an animation in the place of the player: 12 is its
    chunk. animate(12, 1, 18, 13) shows the same ones of another animation, on its layer; animateLayer(13, 1, 18) only
    has that one. What a loop does at one of the frames goes before the call that starts with it."""
    result, index = [], 0
    while index < len(lines):
        depth, text = lines[index]
        turns = read_loop(lines, index, result) if text == "do {" else None
        calls = tell_turns(turns) if turns else None
        if not calls:
            result.append(lines[index])
            index += 1
            continue
        # The calls say from which frame to start.
        for name in {name for shown, _ in turns for name, _, _ in shown}:
            for place in range(len(result) - 1, -1, -1):
                if result[place][0] == depth and re.fullmatch(
                        re.escape(name) + r"(\.|->)SetFrame\(\d+\);", result[place][1]):
                    del result[place]
                    break
                if result[place][0] != depth or re.search(r"(?<![\w.])%s(?!\w)" % re.escape(name), result[place][1]):
                    break
        # The lines that go with the first frame wait for it: just after another animation it is already time.
        if not any(re.match(r"animate(Layer)?\(", one[-1][1]) for one in (calls[:1], result) if one):
            result.append((depth, "waitForTick();"))
        result += [(depth + deeper, line) for deeper, line in calls]
        index = block_end(lines, index) + 1
    return result


def drop_unused(lines):
    """Take out of the declarations of a function the variables that its translation does not use any more."""
    used = collections.Counter(name for _, text in lines for name in re.findall(r"\blocal_[0-9A-F]+\b", text))
    result = []
    for depth, text in lines:
        match = re.match(r"(int|byte|uint16|float|double) (local_[0-9A-F]+(?:, local_[0-9A-F]+)*);$", text)
        if match and depth == 1:
            kept = [name for name in match.group(2).split(", ") if used[name] > 1]
            if not kept:
                continue
            text = "%s %s;" % (match.group(1), ", ".join(kept))
        if text or result:    # no empty line at the start
            result.append((depth, text))
    return result


def translate(body, room, texts, names=None, speech=None, sounds=None, objects=None, spots=None, reached=None,
              silent=(), counters=()):
    """Rewrite the calls of a draft that always have the same shape as calls of the engine.

    A line that is said and waited for becomes say(group, index), whoever says it; one that the
    function does not wait for becomes startLine(group, index), unless it ends the function. The
    other rules only shorten or name: nextFrame, goToRoom, walkTo, wait, the
    items, the sounds, the random numbers, the saved variables, and the names given to the
    functions of the scene. Then come the habits of the original that take many lines: nextLine,
    playMovie, animate. Everything else stays as lift.py wrote it.
    """
    names = names or {}
    speech = speech or {}
    sounds = sounds or {}
    lines = []
    skip = 0
    body = fold_changes(body)
    for index, (depth, text) in enumerate(body):
        if skip:
            skip -= 1
            continue
        change = re.match(r"(%s)(?:\+\+| = (\w+));$" % FLAG.pattern, text)
        if change and change.group(1) in (reached or {}):
            value = number(change.group(2) or "")
            done = [goal for goal, condition in reached[change.group(1)]
                    if value is None or reaches(condition, value) and not reaches(condition, value - 1)]
            words = "a step towards goal %s" if value is None else "the player has reached goal %s"
            text += " // " + words % " and ".join(map(str, done)) if done else ""
        starter, call = read_start(text, speech)
        if call:
            # These names are for fold_waits(), that writes the last ones.
            name = "startOther" if starter else "startLine"
            words = text[text.find(' // "'):] if ' // "' in text else ""
            if words and starter:
                words = " // %d: %s" % (texts[files.text_id(*map(int, call))][1], words[4:])
            text = "%s(%s);%s" % (name, ", ".join(call[1:] if call[0] == str(room) else call), words)
        if [line for _, line in body[index:index + 3]] == NEXT_FRAME:
            text = "nextFrame();"
            skip = 2
        match = WALK.match(text)
        if match:
            text = "walkTo(%s, %s, %s);" % match.groups()
        match = PLACE.match(text)
        if match:
            text = "placePlayer(%s, %s, %s);" % match.groups()
        match = TO_OBJECT.match(text)
        if match:
            # The place where the player stands to use an object, facing the way that the object says.
            verb, thing, facing = match.groups()
            text = "%s(objects[%s]%s);" % (verb, thing, "" if facing == "objects[%s].facing" % thing else ", " + facing)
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
            # The usual numbers say nothing: one line, with a sound, and half a second when there is no line.
            text = re.sub(r"^(takeItem\(\w+), 1(, \d+, .+), 3, 0, 0, 0\);", r"\1\2);", text)
            text = re.sub(r"^(showItem\(\w+, \d+, .+), 0, 500\);", r"\1);", text)
            text = re.sub(r"^((?:take|show)Item\(\w+), %d(, [^,]+, [^,]+\);)" % room, r"\1\2", text)
        call = arguments(text, "SND_Reproducir") if text.startswith("SND_Reproducir(") else None
        if call and call[0] == "2" and sounds.get(number(call[2])):
            text += " // %s" % sounds[number(call[2])]
        comment = text.find(" // ")
        code_part = text if comment < 0 else text[:comment]
        code_part = RANDOM.sub(lambda found: "_random.getRandomNumber(%d)" % (int(found.group(1)) - 1), code_part)
        code_part = FLAG.sub(lambda found: "_state." + found.group(), code_part)
        code_part = re.sub(r"\bsub_([0-9A-F]{6})\b", lambda found: names.get(found.group(1), found.group()), code_part)
        code_part = objects.rename(code_part) if objects else code_part
        code_part = re.sub(r"\bobjects\[(\d+)\]", lambda found: "objects[%s]" % (
            (spots or {}).get(int(found.group(1)), found.group(1))), code_part)
        code_part = re.sub(r"\b(items|tablaInfoObjetos)\[(\d+)\]", lambda found: "%s[%s]" % (
            found.group(1), identifier(files.item_name(texts, room, int(found.group(2))))), code_part)
        code_part = re.sub(r"\.actions\[([1-4])\]", lambda found: ".actions[%s]" % (
            VERB_NAMES[int(found.group(1))]), code_part)
        # The functions of the engine are methods of the same object, and its callbacks are called by name.
        code_part = re.sub(r"\(\*(\w+)\)\(", r"\1(", code_part.replace("engine.", ""))
        code_part = SOUND.sub(lambda found: "playSound(%s, %s%s);" % (
            found.group(1), found.group(2), "" if found.group(3) == "1.0f" else ", " + found.group(3)), code_part)
        code_part = STEP.sub(lambda found: "playStep(%s%s);" % (
            found.group(2), "" if found.group(1) == UNDER_THE_PLAYER else ", " + found.group(1)), code_part)
        option = short_option(arguments(code_part, "texts.setOption") or [""] * 14, room)
        if option:
            code_part = "setOption(%s);" % ", ".join(option)
        lines.append((depth, code_part + ("" if comment < 0 else text[comment:])))
    waits = dict(WAITS, **{names.get(address, address): who for address, who in speech.items()})
    lines = fold_waits(fold_next_lines(fold_waits(lines, waits), counters), waits, True)
    return drop_unused(fold_animations(fold_movies(fold_dialogue(lines), silent)))


def camel(words):
    """Words as the name of a function: "look DAN" becomes lookDan."""
    parts = re.findall(r"[A-Za-z0-9]+", words)
    # A word in capitals is lowered; a word that already mixes them, like DanAnim, is kept.
    plain = [part.capitalize() if part.isupper() or part.islower() else part[:1].upper() + part[1:] for part in parts]
    name = "".join(plain)
    return name[:1].lower() + name[1:] if name else "unnamed"


def titled(variable, room):
    """A variable inside the name of a function of a room: "A01_DanAnim" is DanAnim, "talk104" in room 104 is Talk."""
    word = camel(re.sub(r"^([A-F]\d\d_|g_)", "", variable)).removesuffix(str(room))
    return word[:1].upper() + word[1:]


def thing_name(state, animation):
    """The name of something that has a state: "Dan" for A01_ucDanState. Without one, the name of its animation."""
    match = re.match(r"[A-F]\d\d_(?:uc|us|i|b)?(?=[A-Z])([A-Za-z_]+?)(?:_\d)?$", state)
    word = match.group(1).replace("State", "") if match else re.sub(r"^[A-F]\d\d_|Anim(?:_\d)?$", "", animation)
    word = camel(re.sub(r"\[(\d*).*", r"\1", word).replace("_", " "))
    return word[:1].upper() + word[1:]


def action_name(note):
    """The name of the function of an action of the player, from the note of lift.py."""
    note = note.replace("the item ", "")
    match = re.match(r"use (.+) with (.+)$", note)
    if match:
        return camel("use %s with %s" % match.groups())
    verb, _, thing = note.partition(" ")
    return camel({"talk": "talk to", "go": "go to"}.get(verb, verb) + " " + thing)


def method_names(functions, installed, numbered, objects, uses):
    """Return {address: name} for the functions of a scene, and {address: what it does} for the ones of the lines.

    What it does is "start" for the line of another character, or who the function waits for, "other" or "both".

    An action of the player gives its name to its function; the functions that the scene installs, the
    ones whose shape tells their purpose and the ones that others use for a known purpose (uses) get a
    name too; the others keep their address.
    """
    callbacks = {"sceneDraw": "drawRoom%d", "sceneAnimate": "animateRoom%d", "sceneObjects": "showObjectsOfRoom%d",
                 "sceneWalkable": "nearestWalkableInRoom%d", "sceneRoute": "findRouteInRoom%d",
                 "sceneHeight": "heightInRoom%d", "sceneTilt": "tiltInRoom%d", "sceneScroll": "scrollRoom%d",
                 "sceneMasks": "setMasksOfRoom%d", "scenePlayerLayer": "playerLayerOfRoom%d",
                 "updateLines": "updateLinesOfRoom%d"}
    names, used, speech = {}, collections.Counter(), {}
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
    fixed = {"gives the saved games the names of its variables": "nameVariablesOfRoom%d",
             "saves its variables": "saveRoom%d", "clears its variables": "resetRoom%d",
             "waits for the line of another character": "waitOtherLine%d",
             "runs a dialogue": "runDialogue%d", "sets up a dialogue": "setUpDialogue%d",
             "goes on with a dialogue until somebody has to choose": "waitChoice%d",
             "starts the sounds and the music of a room": "updateRoomAudio%d",
             "starts the sounds of a room": "updateAmbience%d", "starts the music of a room": "updateMusic%d",
             "plays a sound now and then": "playRandomSound%d", "shows the items in their state": "updateItems%d",
             "gives the frame of the mouth of the player": "playerMouthFrame%d",
             "gives the frame of the mouth of the other": "otherMouthFrame%d",
             "loads the room": "loadRoom%d", "installs the functions of the scene": "installRoom%d"}
    # What has a state: {its variable: the function that sets it}, and the names that these functions give it.
    states = {state_set(function)[0]: function.address for function in functions if state_set(function)}
    things = {state: thing_name(state, objects.rename(animation)) for function in functions if state_set(function)
              for state, animation in [state_set(function)]}
    awaited = {function.address: match.group(1) for function in functions if function.parameters == "int a1"
               for match in [re.search(r"^while \((\w+) != a1\) \{$", function.text(), re.M)] if match}
    sounds = sound_roles(functions)
    for function in functions:
        number = function.room
        purpose = role(function, installed) or uses.get(function.address, "") or sounds.get(function.address, "")
        # The purpose names an animation by its address: use the name of the scene files.
        purpose = objects.rename(purpose)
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
        elif function.address in numbered.get(number, {}).values():
            # Installed with a number that no object of the room uses.
            slot = min(slot for slot, address in numbered[number].items() if address == function.address)
            name = "room%dFunction%d" % (number, slot)
        elif purpose in fixed:
            name = fixed[purpose] % number
            if name.startswith("wait"):
                speech[function.address] = "both" if name.startswith("waitChoice") else "other"
        elif purpose.startswith("draws the player as "):
            name = "draw%sAsTalkingPlayer%d" % (titled(purpose.split()[4], number), number)
        elif purpose == "a line of another character":
            name = "otherLine%d" % number
            speech[function.address] = "start"
        elif purpose.startswith("sets the state "):
            name = "set%sState%d" % (things[purpose.split()[3]], number)
        elif not purpose and state_moved(function, states):
            name = "advance%sState%d" % (things[state_moved(function, states)], number)
        elif not purpose and state_tested(function, states):
            name = "is%sStill%d" % (things[state_tested(function, states)], number)
        elif not purpose and awaited.get(function.address) in things:
            name = "waitFor%sState%d" % (things[awaited[function.address]], number)
        elif purpose.startswith("sets the frame of "):
            name = "set%sFrame%d" % (titled(purpose[18:], number), number)
        elif purpose.startswith("waits "):
            target = re.search(r"\((.+?) (?:!=|==|<|>)", purpose)
            # "g_1FF1064[a2]" is the state of one of a group.
            shown = target.group(1).split("[")[0] if target else ""
            state = next((state for state in things if objects.rename(state) == shown), None)
            target = things[state] + "State" if state else titled(target.group(1), number) if target else ""
            name = "waitFor%s%d" % (target, number)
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
            pattern = {"moves": "move%sMouth%d", "draws": "draw%sTalking%d", "plays": "play%sGesture%d"}[kind]
            name = pattern % (titled(target, number), number)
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
    return names, speech


class Animations:
    """The animations of a scene that have no name of their own, named after the chunk they come from.

    names holds the ones that are loaded one by one: {"g_1FEC380": "animation12"}. groups holds the ones
    that are loaded in a loop: (address and chunk of number 0, first and last number that the loop loads). One
    of a group is animation19 when its number is known, and animation[19 + a1] when it is not.
    """

    SIZE = 48
    # The fields of the object, as symbols.txt calls them.
    FIELDS = {0x18: "frames", 0x1A: "drawnFrame", 0x2C: "changed", 0x2E: "iFotogramaActual"}

    def __init__(self, functions):
        self.names, self.groups = {}, []
        used = set()
        for function in functions:
            for chunk, kind, target, _ in room_loads(function)[1]:
                if kind != "animation" or not target.startswith("g_"):
                    continue
                if re.fullmatch(r"g_[0-9A-F]+", target) and number(chunk) is not None:
                    name = "animation%d" % number(chunk)
                    if target not in self.names and name not in used:
                        self.names[target] = name
                        used.add(name)
                elif number(chunk) is None:
                    group = self.find_group(function, chunk, target)
                    if group and group not in self.groups:
                        self.groups.append(group)
        for target, name in list(self.names.items()):
            for offset, field in self.FIELDS.items():
                self.names["g_%X" % (int(target[2:], 16) + offset)] = "%s.%s" % (name, field)
        for address, first, lowest, highest in self.groups:
            for element in range(lowest, highest + 1):
                name, place = "animation%d" % (first + element), address + element * self.SIZE
                if name not in used:
                    self.names.setdefault("g_%X" % place, name)
                    for offset, field in self.FIELDS.items():
                        self.names.setdefault("g_%X" % (place + offset), "%s.%s" % (name, field))

    def find_group(self, function, chunk, target):
        """Work out which animations a loop loads: chunk "local_20 + 19" into "g_1FEE4E0[local_20]"."""
        match = re.fullmatch(r"g_([0-9A-F]+)\[(.+)\]", target)
        if match:
            address, element = int(match.group(1), 16), linear(match.group(2))
        else:
            # "g_1FEE090 + local_18 * 96 + local_1C * 48": the distances are in bytes
            address, _, offset = target.partition(" + ")
            address, element = int(address[2:], 16), linear(offset)
            if not element or any(factor % self.SIZE for factor in element.values()):
                return None
            element = {name: factor // self.SIZE for name, factor in element.items()}
        source = linear(chunk)
        if not source or not element:
            return None
        first = source.pop("", 0) - element.get("", 0)
        lowest = highest = element.pop("", 0)
        if source != element:
            return None
        for _, text in function.body:
            loop = re.match(r"for \((\w+) = (\d+); \1 (<|<=) (\d+); \1\+\+\) \{", text)
            if loop and loop.group(1) in element:
                lowest += element[loop.group(1)] * int(loop.group(2))
                highest += element[loop.group(1)] * (int(loop.group(4)) - (loop.group(3) == "<"))
        return address, first, lowest, highest

    def loads(self, function):
        """The animations that a function loads, one by one: [(chunk, name, conditions)]."""
        found = []
        for chunk, kind, target, conditions in room_loads(function)[1]:
            if kind == "animation" and number(chunk) is not None:
                found.append((number(chunk), self.names.get(target, target), conditions))
            elif kind == "animation" and target.startswith("g_"):
                address, first, lowest, highest = self.find_group(function, chunk, target)
                found += [(first + element, self.names["g_%X" % (address + element * self.SIZE)], conditions)
                          for element in range(lowest, highest + 1)]
        return found

    def element_at(self, address):
        """Return (chunk of the animation, offset inside it) for an address of a group, or None."""
        for start, first, _, highest in self.groups:
            if start <= address < start + (highest + 1) * self.SIZE:
                element, offset = divmod(address - start, self.SIZE)
                return first + element, offset
        return None

    def rename(self, text):
        """The text with the names of the animations in place of their addresses."""
        def indexed(found):
            chunk, offset = self.element_at(int(found.group(1), 16)) or (0, 1)
            if offset and offset not in self.FIELDS:
                return found.group()
            name = "animation[%s]" % plus(chunk, found.group(2))
            return "%s.%s" % (name, self.FIELDS[offset]) if offset else name

        def byte_field(found):
            # "g_1FEE0CC[a1 * 96]" is a byte: the field of an animation, that takes 48 of them.
            steps, step = linear(found.group(2)), 0
            chunk, offset = self.element_at(int(found.group(1), 16)) or (0, 0)
            if steps and len(steps) == 1:
                (index, step), = steps.items()
            if offset not in self.FIELDS or not step or step % self.SIZE:
                return found.group()
            index = index if step == self.SIZE else "%s * %d" % (index, step // self.SIZE)
            return "animation[%s].%s" % (plus(chunk, index), self.FIELDS[offset])

        def field(found):
            index, step = found.group(2), int(found.group(3))
            chunk, offset = self.element_at(int(found.group(1), 16)) or (0, 0)
            if offset not in self.FIELDS or step % self.SIZE:
                return found.group()
            index = index if step == self.SIZE else "%s * %d" % (index, step // self.SIZE)
            return "animation[%s].%s" % (plus(chunk, index), self.FIELDS[offset])

        if self.groups:
            text = re.sub(r"\bW\(&g_([0-9A-F]+) \+ ([\w.\[\]]+) \* (\d+)\)", field, text)
            text = re.sub(r"\bg_([0-9A-F]+)\[([\w.]+(?:\[\d+\])? \* \d+)\]", byte_field, text)
            text = re.sub(r"\bg_([0-9A-F]+)\[([^\[\]]+(?:\[\d+\][^\[\]]*)?)\]", indexed, text)
        return re.sub(r"\bg_[0-9A-F]+\b", lambda found: self.names.get(found.group(), found.group()), text)


def plus(first, index):
    """A number plus an index, as text: "19 + a1"."""
    return "%d + %s" % (first, index) if first else index


def linear(text):
    """A sum as {variable: factor}, with its number under "": "local_18 * 2 + 9" is {"local_18": 2, "": 9}.

    None when the text is something else.
    """
    parts = collections.Counter()
    for sign, term in re.findall(r"(^| [+-] )([^+-]+?)(?= [+-] |$)", text):
        match = re.fullmatch(r"([\w.]+(?:\[\w+\])?)(?: \* (\d+))?", term.strip())
        if not match:
            return None
        factor = -1 if "-" in sign else 1
        if match.group(1).isdigit():
            parts[""] += factor * int(match.group(1))
        else:
            parts[match.group(1)] += factor * int(match.group(2) or 1)
    return dict(parts)


Scene = collections.namedtuple("Scene", "functions names speech installed objects")


def name_methods(functions, drafts):
    """Give every function of every scene the name it has in the scene files.

    Return, for each scene, its functions, their names, the ones that start a line or wait for it, what
    the scene installs by number, and the names of its animations.
    """
    by_scene = collections.OrderedDict()
    for function in functions:
        if function.scene:
            by_scene.setdefault(function.scene, []).append(function)
    # What a chapter calls to clear its variables: a function for each scene.
    uses = {address: "clears its variables" for function in functions if re.match(r"resetChapter\d$", function.name)
            for _, text in function.body for address in re.findall(r"\bsub_([0-9A-F]{6})\(\);", text)}
    scenes = collections.OrderedDict()
    for scene, scene_functions in by_scene.items():
        numbered, named = read_installed(os.path.join(drafts, "scene_%s.cpp" % scene))
        objects = Animations(scene_functions)
        names, speech = method_names(scene_functions, named, numbered, objects, uses)
        for function in scene_functions:
            function.method = names[function.address]
        scenes[scene] = Scene(scene_functions, names, speech, numbered, objects)
    return scenes


# ----- the names of the variables of the story

DONE = {"look": "Seen", "use": "Used", "talkTo": "TalkedTo", "goTo": "WentTo"}


def chosen_lines(functions):
    """The lines of the dialogues, for the functions that look at the one that the player has chosen.

    Return {address: {(menu, option): (room, group, index)}}."""
    inside = {function.address: function for function in functions if function.scene}
    found = {}
    for function in inside.values():
        if "texts.prepareChoices(" not in function.text():
            continue
        parts = [function] + [inside[address] for address in re.findall(r"\bsub_([0-9A-F]{6})\(", function.text())
                              if address in inside]
        lines = {}
        for part in parts:
            for _, text in part.statements():
                call = arguments(text, "texts.setOption") or []
                if len(call) > 6 and all(one.isdigit() for one in call[:2] + call[4:7]):
                    lines.setdefault((int(call[0]), int(call[1])), tuple(map(int, call[4:7])))
        for part in parts:
            if "optionOfRow[chosenRow]" in part.text():
                found[part.address] = lines
    return found


def choices_in(function):
    """Yield (place, text, menu, option) for every statement: which line of a dialogue leads to it, or None, None."""
    copies = {"currentMenu": ("menu", 0), "optionOfRow[chosenRow]": ("option", 0)}
    for place, conditions, text in function.places():
        match = re.fullmatch(r"(local_\w+) = (?:\(\w+\))?(currentMenu|optionOfRow\[chosenRow\]);", text)
        if match:
            copies[match.group(1)] = copies[match.group(2)]
        match = re.fullmatch(r"(local_\w+)(?:--| -= (\d+));", text)
        if match and match.group(1) in copies:
            what, less = copies[match.group(1)]
            copies[match.group(1)] = what, less + int(match.group(2) or 1)
        chosen = {}
        for condition in conditions:
            match = re.fullmatch(r"(!?)([\w\[\]]+)(?: == (\d+)(?: or .*)?)?", condition)
            if match and match.group(2) in copies and bool(match.group(1)) != bool(match.group(3)):
                what, less = copies[match.group(2)]
                chosen[what] = int(match.group(3) or 0) + less
        yield place, text, chosen.get("menu", 0), chosen.get("option")


def item_taken(function, place):
    """The item that the player gets in the same block as a statement, or None."""
    body, depth = function.body, function.body[place][0]
    for step in (-1, 1):
        near = place
        while 0 <= near < len(body) and body[near][0] >= depth:
            text = body[near][1]
            if body[near][0] == depth:
                if re.match(r"case |default:|break;", text):
                    break
                call = arguments(text, "takeItem") or arguments(text, "chapter.addItem")
                if call and call[0].isdigit():
                    return int(call[0])
            near += step
    return None


def hints(functions):
    """{variable: the hint that the help gives until it changes}, from the functions of the help of each chapter."""
    found = {}
    for function in functions:
        for conditions, text in function.statements() if "startHelpLine(" in function.text() else ():
            words = re.match(r'startHelpLine\(.*\); // (".*")$', text)
            match = re.fullmatch(r"(?:!(%s)|(%s) (?:<|!=) \d+)" % ((STORY.pattern,) * 2), conditions[-1]) if (
                words and conditions) else None
            if match:
                found.setdefault(match.group(1) or match.group(2), words.group(1))
    return found


def name_flags(functions, texts):
    """Name the variables of the story: {"A01_incid[3]": ("kTookCan101", "use TRUNK")}, in the order of the original.

    The name is what the player has done when the variable changes for the first time, the text is what the game shows.
    The ones that a function reaches with a computed number have no name: they stay in their array.
    """
    story, lines = Story(functions), chosen_lines(functions)
    inside = {function.address: function for function in functions if function.scene}
    users = collections.defaultdict(list)
    for function in inside.values():
        for address in dict.fromkeys(re.findall(r"\bsub_([0-9A-F]{6})\b", function.text())):
            if address != function.address:
                users[address].append(function)

    def deed(function, after=()):
        """What the player does to run a function: "SeenTrunk101", ("look TRUNK"), or None."""
        match = re.match(r"(look|use|talkTo|goTo)(?=[A-Z0-9])(.*?)(?:Helper\d+)?(?:_[0-9A-F]{6})?$", function.method)
        if match:
            item = function.notes and function.notes[0].startswith("look the item ")
            what = function.notes[0] if function.notes else "after %s" % function.method.split("Helper")[0]
            return ("Examined" if item else DONE[match.group(1)]) + match.group(2), what
        match = re.match(r"(?:room|enterRoom)(\d+)(?:WayIn|Helper|$)", function.method)
        if match:
            return "VisitedRoom" + match.group(1), "the player comes in"
        above = [one for one in users[function.address] if one not in after]
        # A dialogue can start from more than one place.
        if above and len(after) < 3 and (len(above) == 1 or function.method.startswith("runDialogue")):
            return deed(min(above, key=lambda one: (not one.notes, one.address)), after + (function,))
        return None

    changed, read = collections.defaultdict(list), collections.defaultdict(set)
    for function in functions:
        for place, text, menu, option in choices_in(function):
            match = CHANGE.match(text)
            if match and function.scene and (match.group(2), match.group(4)) != ("=", "0"):
                line = lines.get(function.address, {}).get((menu, option))
                changed[match.group(1)].append((function, place, match.group(4), line))
        for conditions, text in function.statements():
            for flag in STORY.findall(" ".join(conditions) + " " + text):
                read[flag].add(function.address)

    def place_of(flag):
        return flag.split("[")[0], int(flag[:-1].split("[")[1])

    named, used = collections.OrderedDict(), collections.Counter()
    symbols = lift.Symbols(os.path.join(lift.TOOL_FOLDER, "symbols.txt")).flags
    for flag in sorted(read, key=place_of):
        array, index = place_of(flag)
        if story.is_computed(flag):
            continue
        ways = sorted(changed[flag], key=lambda way: (not way[0].notes, way[0].address, way[1]))
        name, what = "Flag%s_%d" % (array[:3], index), "nothing changes it"
        if ways:
            function, place, _, line = ways[0]
            item = item_taken(function, place)
            found = deed(function)
            what = found[1] if found else function.method
            if item is not None:
                item = files.item_name(texts, function.room, item)
                what += ", that gives %s" % item
                name = "Took%s%s%d" % (identifier(item)[1:], "In" if item[-1].isdigit() else "", function.room)
            elif line:
                name, what = "Asked%d_%d_%d" % line, '"%s"' % texts.get(files.text_id(*line), ("",))[0]
            elif found:
                name = found[0]
        # How far a chapter is: many functions look at it, and more than one changes it.
        steps = {(way[0].address, way[2]) for way in ways if way[2].isdigit()}
        if array[1:3] == "00" and len(read[flag]) > 20 and len({one for one, _ in steps}) > 1:
            name = "Chapter%dPhase" % (scene_room(array[:3]) // 100)
        used[name] += 1
        name = symbols.get(flag, "k" + name + ("_%d" % used[name] if used[name] > 1 else ""))
        named[flag] = name, what
    return named


def write_flags(out, functions, named):
    """The enum of the variables of the story, with what the original calls them and what changes them."""
    reached, helps = goal_variables(functions), hints(functions)
    out.write("// The variables of the story, made by tables.py from the drafts of lift.py: _state.flags[kTheirName].\n"
              "// A name tells what the player does to change the variable. After it there are the name in the\n"
              "// original, what changes it, the goal that it closes, and the hint that the game gives until then.\n\n"
              "enum Flag {\n")
    array = None
    for flag, (name, what) in named.items():
        if flag[:3] != array:
            array = flag[:3]
            room = scene_room(array)
            title = "Room %d" % room if room % 100 else "Chapter %d" % (room // 100)
            out.write("%s\t// %s\n" % ("\n" if array != next(iter(named))[:3] else "", title))
        goals = "".join(". Goal %d" % goal for goal, _ in reached.get(flag, ()))
        hint = ". Hint: %s" % helps[flag] if flag in helps else ""
        out.write("\t%s, // %s: %s%s%s\n" % (name, flag, what, goals, hint))
    out.write("\n\tkFlagCount\n};\n")


def read_flags(path):
    """{name: variable of the original}, from the file with the enum."""
    lines = open(path, encoding="utf-8") if os.path.exists(path) else ()
    return {match.group(1): match.group(2) for line in lines
            for match in [re.match(r"\t(k\w+), // (%s)" % STORY.pattern, line)] if match}


def with_flag_names(text, named):
    """Write the variables of the story with their names: _state.flags[kTookCan101] in the code, kTookCan101 alone."""
    def rename(found):
        name = named.get(found.group(1) or found.group(2))
        return found.group() if name is None else ("_state.flags[%s]" if found.group(1) else "%s") % name[0]
    # "&A01_incid[0]" is the whole array.
    flag = r"[A-F]\d\d_incid\[\d+\]"
    return re.sub(r"(?<!&)_state\.(%s)|(?<![&.])\b(%s)" % (flag, flag), rename, text)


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


def write_actions(out, room, spots, actions, installed, names):
    """Write the switch that runs the function of each action of a room: hotspot, verb and item."""
    number_ = room["id"]
    if number_ != files.inventory_room(number_):
        out.write("enum Room%dSpot {\n" % number_)
        for spot, constant in spots.items():
            name = next((action[1] for action in actions if action[0] == spot), "")
            out.write("\t%s = %d, // %s\n" % (constant, spot, name or "no name"))
        out.write("};\n\n")
    else:
        out.write("// What the player does with the items: they are in tables/items.txt, enum Item%d.\n" % number_)
    out.write("void NextBigThingEngine::room%dAction(byte spot, Verb verb, byte item) {\n" % number_)
    out.write("\tswitch (spot) {\n")
    for spot, constant in spots.items():
        if not any(action[0] == spot for action in actions):
            continue
        out.write("\tcase %s:\n\t\tswitch (verb) {\n" % constant)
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
        archive, animations = room_loads(function)[0], objects.loads(function)
        path = files.game_file(game, "Resource", archive or "")
        if not animations or not os.path.exists(path):
            continue
        chunks = files.read_chunk_table(path)
        out.write("// %s loads these animations from %s:\n" % (function.method, archive))
        with open(path, "rb") as opened:
            for chunk, name, conditions in animations:
                frames = []
                if chunk < len(chunks):
                    opened.seek(chunks[chunk][0])
                    frames = files.read_frames(opened.read(min(chunks[chunk][1], 2 + 14 * 4096))) or []
                drawn = [frame for frame in frames if frame[0] <= frame[1]]
                where = ""
                if drawn:
                    where = "%3d frames at %d,%d - %d,%d" % (
                        len(frames), min(f[0] for f in drawn), min(f[2] for f in drawn),
                        max(f[1] for f in drawn), max(f[3] for f in drawn))
                out.write("//   chunk %-3d %-26s %s%s\n" % (chunk, name, where, join(conditions)))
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
    alike, _ = find_shapes(functions)
    scenes = name_methods(functions, drafts)
    # A scene can call a function that sits in the file of another one.
    everywhere = {function.address: function.method for function in functions if function.scene}
    speech = {address: what for parts in scenes.values() for address, what in parts.speech.items()}
    everything = "\n".join(text for function in functions for _, text in function.body if "playVideo(" in text)
    reached = goal_variables(functions)
    # What a video calls at each of its frames: most of these functions do nothing.
    silent = {function.method for function in functions if [text for _, text in function.body] == ["return 0;"]
              and re.search(r"playVideo\(\w+, &sub_%s," % function.address, everything)}
    counters = find_counters(functions)
    named, chosen = name_flags(functions, texts), chosen_lines(functions)
    with open(os.path.join(folder, FLAGS), "w", encoding="utf-8", newline="\n") as out:
        write_flags(out, functions, named)
    with io.StringIO() as out, open(
            os.path.join(folder, "hints.cpp"), "w", encoding="utf-8", newline="\n") as hint_file:
        print_hints(out, functions, everywhere, texts)
        hint_file.write(with_flag_names(out.getvalue(), named))
    for scene, parts in scenes.items():
        room, chapter = scene_room(scene), scene_room(scene) // 100
        with io.StringIO() as out:
            if room % 100:
                out.write("// The scene of room %d, made by tables.py from the drafts of lift.py.\n" % room)
            else:
                out.write("// What the rooms of chapter %d share, made by tables.py from the drafts of lift.py.\n"
                          % chapter)
            out.write("// The functions are drafts to rewrite: see the README.\n\n")
            archive = files.room_archive(room)
            path = files.game_file(game, "Resource", archive)
            if room % 100 and os.path.exists(path) and rooms.get(room, {"width": 0})["width"]:
                out.write("const Room kRoom%d = {kRoom%d, %d, %d, %d, \"%s\", %d, %d, %d};\n\n" % (
                    room, room, rooms[room]["width"], rooms[room]["height"], len(files.read_chunk_table(path)),
                    archive, files.BACKGROUND_CHUNK, files.AREAS_CHUNK, files.ROUTES_CHUNK))
            write_summary(out, game, parts.functions, parts.objects)
            path = files.game_file(game, "Resource", "RESOURCE.S%02d" % chapter)
            entries = files.load_named(path) if os.path.exists(path) else []
            sounds = {slot: entry[0] for slot, entry in enumerate(entries) if entry[0] and entry[0] != "null.wav"}
            for function in parts.functions:
                if parts.names[function.address].startswith("nameVariablesOf"):
                    out.write("// %s in the original: only gives the saved games the names of the variables, "
                              "that are in tables/state.cpp\n\n" % function.address)
                    continue
                if function.method in silent:
                    out.write("// %s in the original: a video calls it at every frame, and it does nothing\n\n"
                              % function.address)
                    continue
                spots = spot_names(rooms.get(function.room), texts)
                lines = translate(function.body, function.room, texts, everywhere, speech, sounds, parts.objects,
                                  spots, reached, silent, counters)
                lines = tell_choices(lines, chosen.get(function.address, {}), texts)
                write_function(out, function, parts.names[function.address], lines, alike.get(function.address, 1))
            for number_, installed in parts.installed.items():
                data = rooms.get(number_)
                actions = [action for action in room_actions(data, texts) if action[5] in installed] if data else []
                if actions:
                    write_actions(out, data, spot_names(data, texts), actions, installed, parts.names)
            with open(os.path.join(folder, "scene_%s.cpp" % scene), "w", encoding="utf-8", newline="\n") as scene_file:
                scene_file.write(with_flag_names(out.getvalue(), named))


def print_hints(out, functions, everywhere, texts):
    """The functions of the help, that are in the engine of the original: which hint comes when."""
    out.write("// The hints that the help gives in each chapter, made by tables.py from the drafts of lift.py.\n"
              "// The functions are drafts to rewrite: see the README.\n\n")
    for function in functions:
        if re.match(r"showHelp$|chapter\dHint", function.name):
            room = 100 * int((re.findall(r"\d", function.name) or ["1"])[0])
            write_function(out, function, function.name,
                           fold_hints(translate(function.body, room, texts, everywhere), room))


def spot_names(room, texts):
    """Return {number: constant} for the objects of a room, as the scene files name them: {5: "kHood101"}.

    The objects of an inventory are its items, that have the names of tables/items.txt.
    """
    if not room:
        return {}
    number_ = room["id"]
    names = {thing["id"]: files.object_name(texts, number_, thing["id"]) for thing in room["objects"] if thing["id"]}
    if number_ == files.inventory_room(number_):
        return {spot: identifier(name) for spot, name in names.items()}
    used = collections.Counter(names.values())
    # Objects with the same name, or without one, are told apart by their number.
    return {spot: identifier("%s %d" % (name if name and used[name] == 1 else "%s spot %d" % (name, spot), number_))
            for spot, name in names.items()}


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
            by_room, named = read_installed(os.path.join(drafts, "scene_%s.cpp" % function.scene))
            installed[function.scene] = set(named.values()).union(*(numbered.values() for numbered in by_room.values()))
        if function.scene and not function.notes and function.address not in referred:
            # The first function of a scene is the one that the engine calls to enter it.
            enters = function.method.startswith("enterRoom") or not function.name.startswith("sub_")
            if function.address not in installed[function.scene] and not enters:
                out.write("%-12s %s  %4d lines\n" % (function.scene, function.label(), len(function.body)))


def print_tests(functions, out, game, drafts=DRAFTS):
    """A sheet for the testers: every action of every room, with the lines it can say."""
    texts = files.load_texts(game)
    for room in files.load_rooms(game):
        installed, by_address = room_functions(functions, drafts, room["id"])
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
# Two pictures come in five sizes, like the cursors.
PAUSE_PICTURES = {59: 52, 60: 64, 61: 72, 62: 84, 63: 96}
LOADING_WHEELS = {64: 52, 65: 64, 66: 72, 67: 84, 68: 96}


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
    # What the callers of a function pass to it, when it is a number.
    passed = collections.defaultdict(set)
    for function in functions:
        for _, text in function.statements():
            for address, value in re.findall(r"\bsub_([0-9A-F]{6})\((\d+)\)", text):
                passed[address].add(int(value))
    for function in functions:
        opened = False
        for _, text in function.statements():
            opened = opened or "RESOURCE.IFZ" in text
            if not opened:
                continue
            for name, target in (("loadAnimation", 3), ("readChunk", 1)):
                call = arguments(text, name)
                if call and number(call[0]) is not None:
                    where = call[target].lstrip("&")
                    loads[number(call[0])].append("%s by %s into %s" % (name, function.address, where))
                # A chunk counted from a number is one of a group: the loop, or the callers, tell how many.
                group = re.fullmatch(r"(\w+) \+ (\d+)", call[0]) if call else None
                if group:
                    loop = r"for \(%s = 0; %s < (\d+);" % (group.group(1), group.group(1))
                    counts = [int(re.match(loop, line).group(1)) for _, line in function.body if re.match(loop, line)]
                    members = range(counts[0]) if counts else sorted(passed[function.address]) or [0]
                    for member in members:
                        loads[int(group.group(2)) + member].append(
                            "%s by %s, number %d of a group" % (name, function.address, member))
    for chunk in sorted(kinds):
        known = []
        if chunk in CURSOR_SHEETS:
            known.append("the cursors, 16 in a row, in cells of %d pixels" % CURSOR_SHEETS[chunk])
        if chunk in FONTS:
            known.append("the font of %d pixels: 7 bytes for each character" % FONTS[chunk])
        if chunk - 1 in FONTS:
            known.append("the font of %d pixels: its pixels" % FONTS[chunk - 1])
        if chunk in PAUSE_PICTURES:
            known.append("the picture of the pause, for the cursors of %d pixels" % PAUSE_PICTURES[chunk])
        if chunk in LOADING_WHEELS:
            known.append("the wheel of the loading, 24 frames, 4 in a row, for the cursors of %d pixels"
                         % LOADING_WHEELS[chunk])
        out.write("chunk %2d  %-22s %s\n" % (chunk, kinds[chunk], "; ".join(known + list(dict.fromkeys(loads[chunk])))))


TABLES = collections.OrderedDict([
    ("graphics", print_graphics),
    ("exits", print_exits),
    ("map", print_map),
    ("videos", print_videos),
    ("sounds", print_sounds),
    ("items", print_items),
    ("flags", print_flags),
    ("goals", print_goals),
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
NEED_DRAFTS = (print_state, print_tests, print_calls, print_unreached, print_speakers)


SCENE_AT_START = re.compile(r"(?:scene +|\w[\w-]* +)?([A-F]\d\d)(?= )")


def with_animation_names(text, objects):
    """Write the animations of a table with the names they have in the scene files.

    A line that starts with a scene sets the scene of the lines that follow it.
    """
    lines = []
    animations = None
    for line in text.split("\n"):
        scene = SCENE_AT_START.match(line)
        if scene and scene.group(1) in objects:
            animations = objects[scene.group(1)]
        elif line and not line.startswith(" "):
            animations = None
        lines.append(animations.rename(line) if animations else line)
    return "\n".join(lines)


def run(table, functions, out, args):
    text = io.StringIO()
    if table in NEED_DRAFTS:
        table(functions, text, args.game, args.drafts)
    else:
        table(functions, text, args.game)
    out.write(with_flag_names(with_animation_names(text.getvalue(), args.objects), args.flags))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("table", choices=list(TABLES) + ["all"])
    parser.add_argument("--drafts", default=DRAFTS, help="folder of the drafts written by lift.py scene all")
    parser.add_argument("--game", default=files.GAME, help="folder of the game")
    parser.add_argument("-o", "--output", help="a file, or a folder for all and for skeleton")
    args = parser.parse_args()

    files.check_game(args.game)
    functions = read_drafts(args.drafts)
    scenes = name_methods(functions, args.drafts)
    args.objects = {scene: parts.objects for scene, parts in scenes.items()}
    args.flags = name_flags(functions, files.load_texts(args.game))
    if args.table == "all":
        folder = args.output or "tables"
        os.makedirs(folder, exist_ok=True)
        for name, table in TABLES.items():
            if table is print_skeleton:
                print_skeleton(functions, os.path.join(folder, "scenes"), args.game, args.drafts)
                continue
            extension = {"state": ".cpp", "api": ".h", "map": ".dot", "puzzles": ".dot"}.get(name, ".txt")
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
