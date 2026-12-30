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

"""The functions of the scene files as functions of Python, that work on the memory of the machine.

So a function of a scene file can take the place of the original one: compare.py does it to find out whether the two
do the same. A scene file does not say how large a variable is, or where an animation is in memory: this comes from
the code of the original and from the drafts.
"""

import collections
import glob
import math
import os
import re
import struct

import files
import lift
import tables
from machine import MachineError, signed


TOKEN_RE = re.compile(r'''(?P<space>\s+|//[^\n]*|/\*(?:[^*]|\*(?!/))*\*/)|(?P<string>L?"(?:[^"\\]|\\.)*")
    |(?P<name>\?[\w@]+|[A-Za-z_]\w*(?:@\d+)?)|(?P<number>0x[0-9A-Fa-f]+|\d+(?:\.\d+)?(?:e[-+]?\d+)?f?)
    |(?P<sign>->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|[-+*/%&|^~!<>=?:;,.(){}\[\]])''', re.VERBOSE)
METHOD_RE = re.compile(r"^(\w+(?: \*)?) NextBigThingEngine::(\w+)\((.*)\) \{$")
ADDRESS_RE = re.compile(r"^// ([0-9A-F]{6}) in the original")
LOCAL_RE = re.compile(r"local_([0-9A-F]+)")
LEVELS = {"||": 1, "&&": 2, "|": 3, "^": 4, "&": 5, "==": 6, "!=": 6, "<": 7, ">": 7, "<=": 7, ">=": 7,
          "<<": 8, ">>": 8, "+": 9, "-": 9, "*": 10, "/": 10, "%": 10}

# A function of a scene file: "address" is where the original one is, or None for a function that is not in the
# original, "parameters" is [(type, name)], "line" the number of its first line.
Method = collections.namedtuple("Method", "address name result parameters text file line")

# How a variable is in memory. "struct" is the name of its structure, "item" the Type of the elements of an array,
# "target" the Type of what a pointer leads to.
Type = collections.namedtuple("Type", "size signed real struct item target", defaults=(None, None, None))
BYTE, WORD, INT, FLOAT = Type(1, False, False), Type(2, False, False), Type(4, True, False), Type(4, True, True)
DOUBLE = Type(8, True, True)
TYPES = {"int": INT, "int32": INT, "uint": Type(4, False, False), "uint32": Type(4, False, False), "uint16": WORD,
         "int16": Type(2, True, False), "byte": BYTE, "bool": BYTE, "int8": Type(1, True, False),
         "char": Type(1, True, False), "float": FLOAT, "double": DOUBLE}
BY_SIZE = {1: BYTE, 2: WORD, 3: BYTE, 4: INT, 8: DOUBLE}


class NotUnderstood(Exception):
    """Something in a scene file that cannot be run."""


# ----- reading the scene files


def read_scene(path):
    """The functions of a scene file, and the constants of its enums."""
    methods, constants, address, method = [], {}, None, None
    for number, line in enumerate(open(path, encoding="utf-8"), 1):
        if method:
            if line.rstrip() == "}":
                methods.append(method._replace(text="".join(method.text)))
                method = None
            else:
                method.text.append(line)
            continue
        found = ADDRESS_RE.match(line)
        if found or not line.strip():
            address = int(found.group(1), 16) if found else None
        found = METHOD_RE.match(line)
        if found:
            result, name, words = found.groups()
            parameters = [re.fullmatch(r"(.+?(?: \*)?) ?(\w+)", one).groups() for one in words.split(", ") if one]
            method = Method(address, name, result, parameters, [], os.path.basename(path), number)
            address = None
        found = re.match(r"\t(k\w+) = (\d+),", line)
        if found:
            constants[found.group(1)] = int(found.group(2))
    return methods, constants


class Parser:
    """Reads the body of a function: every statement and every expression becomes a tuple.

    ("if", condition, yes, no), ("set", place, value), ("call", function, arguments)... Every statement is inside
    a ("line", number, statement), that tells where it is in the file.
    """

    STRUCTURES = ("Step", "Layer", "Animation", "Object", "Plane")      # the other types of a variable

    def __init__(self, method):
        self.tokens = []        # [(kind, text, line)]
        self.place, start, line = 0, 0, method.line + 1
        while start < len(method.text):
            found = TOKEN_RE.match(method.text, start)
            if not found:
                raise NotUnderstood("line %d: cannot read %r" % (line, method.text[start:start + 20]))
            if found.lastgroup != "space":
                self.tokens.append((found.lastgroup, found.group(), line))
            line += found.group().count("\n")
            start = found.end()
        self.tokens += [("end", "the end of the function", line)] * 3

    def peek(self, offset=0):
        return self.tokens[self.place + offset][1]

    def take(self, wanted=None):
        _, token, line = self.tokens[self.place]
        if wanted and token != wanted:
            raise NotUnderstood("line %d: %s in place of %s" % (line, token, wanted))
        self.place += 1
        return token

    def accept(self, wanted):
        if self.peek() == wanted:
            self.place += 1
            return True
        return False

    # ----- statements

    def body(self):
        """All the statements of the function."""
        return self.statements("the end of the function")

    def statements(self, *ends):
        found = []
        while self.peek() not in ends:
            found += self.one_statement()
        return found

    def one_statement(self):
        return [("line", self.tokens[self.place][2], self.statement())]

    def block(self):
        """The statements between two braces, or a single one."""
        if self.peek() != "{":
            return self.one_statement()
        self.take("{")
        found = self.statements("}")
        self.take("}")
        return found

    def in_brackets(self):
        self.take("(")
        found = self.expression()
        self.take(")")
        return found

    def statement(self):
        token = self.peek()
        if token == "{":
            return "block", self.block()
        if self.accept(";"):
            return "block", []
        if token in ("if", "while", "do", "for", "switch", "return"):
            self.take()
            return getattr(self, "read_" + token)()
        if token in ("break", "continue"):
            self.take()
            self.take(";")
            return (token,)
        if token == "goto":
            self.take()
            name = self.take()
            self.take(";")
            return token, name
        if self.peek(1) == ":":
            self.take()
            self.take(":")
            return "label", token
        if self.is_declaration():
            return self.read_declaration()
        found = self.expression()
        self.take(";")
        return "do it", found

    def is_declaration(self):
        while self.accept("static") or self.accept("const"):
            pass
        return (self.peek() in TYPES or self.peek() in self.STRUCTURES) and (
            self.tokens[self.place + 1][0] == "name" or self.peek(1) == "*")

    def read_if(self):
        condition, yes = self.in_brackets(), self.block()
        return "if", condition, yes, self.block() if self.accept("else") else []

    def read_while(self):
        return "while", self.in_brackets(), self.block()

    def read_do(self):
        body = self.block()
        self.take("while")
        condition = self.in_brackets()
        self.take(";")
        return "do", condition, body

    def read_for(self):
        self.take("(")
        parts = [[self.read_declaration()]] if self.is_declaration() else []
        for end in (";", ";", ")")[len(parts):]:
            parts.append([])
            while self.peek() != end:
                parts[-1].append(self.expression())
                self.accept(",")
            self.take(end)
        return ("for", *parts, self.block())

    def read_switch(self):
        """("switch", value, [(its cases, None for default, statements)])."""
        value, groups = self.in_brackets(), []
        self.take("{")
        while self.peek() != "}":
            values = []
            while self.peek() in ("case", "default"):
                values.append(self.expression() if self.take() == "case" else None)
                self.take(":")
            groups.append((values, self.statements("case", "default", "}")))
        self.take("}")
        return "switch", value, groups

    def read_return(self):
        value = None if self.peek() == ";" else self.expression()
        self.take(";")
        return "return", value

    def read_declaration(self):
        """("declare", type, [(name, first value, how many elements, whether it is a pointer)])."""
        type_name, names = self.take(), []
        while not names or self.accept(","):
            pointer, name, value, count = self.accept("*"), self.take(), None, 0
            if self.accept("["):
                count = int(self.take(), 0) if self.peek() != "]" else 0
                self.take("]")
            if self.accept("="):
                value = ("list", self.arguments("{", "}")) if self.peek() == "{" else self.expression()
                count = count or len(value[1]) if value[0] == "list" else count
            names.append((name, value, count, pointer))
        self.take(";")
        return "declare", type_name, names

    # ----- expressions

    def expression(self):
        left = self.binary(1)
        sign = self.peek()
        if self.accept("?"):
            yes = self.expression()
            self.take(":")
            return "either", left, yes, self.expression()
        if sign == "=" or sign[-1:] == "=" and sign[:-1] in LEVELS and sign not in LEVELS:
            self.take()
            right = self.expression()
            return "set", left, right if sign == "=" else ("binary", sign[:-1], left, right)
        return left

    def binary(self, level):
        left = self.unary()
        while LEVELS.get(self.peek(), 0) >= level:
            sign = self.take()
            left = ("binary", sign, left, self.binary(LEVELS[sign] + 1))
        return left

    def unary(self):
        token = self.peek()
        if token in ("!", "-", "~", "&", "*"):
            self.take()
            return "unary", token, self.unary()
        if token in ("++", "--"):
            self.take()
            return "step", token, self.unary()
        if token == "(" and self.peek(1) in TYPES and self.peek(2) == ")":
            self.take()
            type_name = self.take()
            self.take()
            return "cast", type_name, self.unary()
        if token == "new":
            self.take()
            return "new", self.take(), self.arguments()
        return self.postfix()

    def arguments(self, first="(", last=")"):
        self.take(first)
        found = []
        while not self.accept(last):
            found.append(self.expression())
            if self.peek() != last:
                self.take(",")
        return found

    def postfix(self):
        """A name, a number or a string, with the calls, the indexes and the fields that follow it."""
        kind, _, line = self.tokens[self.place]
        if self.peek() == "(":
            found = self.in_brackets()
        elif kind in ("number", "string", "name"):
            found = kind, self.take()
        else:
            raise NotUnderstood("line %d: %s is not expected" % (line, self.peek()))
        while True:
            if self.peek() == "(":
                found = "call", found, self.arguments()
            elif self.accept("["):
                found = "index", found, self.expression()
                self.take("]")
            elif self.peek() in (".", "->"):
                sign = self.take()
                self.accept("~")
                found = "field", found, self.take(), sign
            elif self.peek() in ("++", "--"):
                found = "step", self.take(), found
            else:
                return found


# ----- what the scene files do not say: how large the variables are


ACCESS_RE = re.compile(r"(byte|word|dword|qword) ptr (?:ds:)?\[([^\]]*)\]")
FIXED_RE = re.compile(r"\b0?([0-9A-F]{6,8})h")
REGISTER_RE = re.compile(r"(e[a-ds][xip])(?:\+([0-9A-F]+)h?)?")
FRAME_RE = re.compile(r"ebp([+-])([0-9A-F]+)h?")


class Sizes:
    """How large the variables are: the instructions of the original that read and write them tell it."""

    def __init__(self, program):
        self.program = program
        # How many times each place is read or written with (size, whether it is a float).
        self.fixed = collections.defaultdict(collections.Counter)       # {address: ...}
        self.library = collections.defaultdict(collections.Counter)     # {(variable of a library, offset): ...}
        self.fields = {}                # what field() has found
        self.kept = {}                  # {structure: the addresses where there is one}
        self.find_accesses()
        for address, (_, count, size, name) in program.described.items():
            for number in range(count or 1) if name else ():
                self.keep(address + number * size, name)
        self.results = self.find_results()

    @staticmethod
    def access(mnemonic, operands):
        """(what is inside the brackets, size, whether it is a float) of an instruction that uses the memory."""
        found = ACCESS_RE.search(operands) if mnemonic != "lea" else None
        if not found:
            return "", 0, False
        real = mnemonic[0] == "f" and not mnemonic.startswith(("fi", "fn", "fldcw"))
        return found.group(2), {"byte": 1, "word": 2, "dword": 4, "qword": 8}[found.group(1)], real

    def follow(self, start, stop, load):
        """Yield the accesses of some instructions: (what is inside the brackets, size, real, what the register holds).

        "load" is an expression for what is worth keeping: a register holds it until something else goes there.
        """
        held = {}
        for address in self.program.addresses_between(start, stop):
            mnemonic, operands = self.program.instructions[address]
            inside, size, real = self.access(mnemonic, operands)
            if inside:
                register = REGISTER_RE.fullmatch(inside)
                yield inside, size, real, register and held.get(register.group(1))
            target, _, source = operands.partition(",")
            if mnemonic == "call":
                held.clear()
            elif mnemonic not in ("cmp", "test", "push"):
                held.pop(target, None)
            found = load.fullmatch(source) if mnemonic == "mov" else None
            if found and target[0] == "e":
                held[target] = found

    def find_accesses(self):
        loaded = re.compile(r"dword ptr ds:\[0?([0-9A-F]+)h\]")
        for inside, size, real, held in self.follow(*self.program.code_range, loaded):
            fixed = FIXED_RE.search(inside)
            if fixed and int(fixed.group(1), 16) >= self.program.code_range[0]:
                self.fixed[int(fixed.group(1), 16)][size, real] += 1
            elif held and int(held.group(1), 16) in self.program.imports:
                offset = REGISTER_RE.fullmatch(inside).group(2)
                self.library[int(held.group(1), 16), int(offset or "0", 16)][size, real] += 1

    def keep(self, address, name):
        """Note where a structure is, and the ones inside it."""
        self.kept.setdefault(name, []).append(address)
        for offset, (_, count, _, inner) in self.program.structures[name].fields.items():
            for number in range(count or 1) if inner else ():
                self.keep(address + offset + number * self.program.structures[inner].size, inner)

    @staticmethod
    def best(accesses):
        """The Type of what is read and written like this most of the times."""
        if not accesses:
            return None
        size, real = max(accesses.items(), key=lambda one: (one[1], one[0]))[0]
        return Type(size, size == 4 or real, real)

    def variable(self, address, size=1):
        """The Type of a variable, or of the elements of an array of some bytes."""
        accesses = collections.Counter()
        for place in range(address, address + size):
            accesses.update(self.fixed.get(place, {}))
        return self.best(accesses)

    def field(self, name, offset):
        """The Type of a field of a structure, from all the variables of that kind."""
        if (name, offset) not in self.fields:
            structure = self.program.structures[name]
            room = min([other for other in structure.fields if other > offset] + [structure.size]) - offset
            accesses = collections.Counter()
            for address in self.kept.get(name, ()):
                # When a whole structure is copied its fields are not read one by one.
                accesses.update({access: count for access, count in self.fixed.get(address + offset, {}).items()
                                 if access[0] <= room})
            self.fields[name, offset] = self.best(accesses) or BY_SIZE.get(room, INT)
        return self.fields[name, offset]

    def in_function(self, start):
        """What a function reads through its own variables: {(place in the frame, offset): Type}, and how large
        these are: {place in the frame: size}."""
        through, own = collections.defaultdict(collections.Counter), {}
        loaded = re.compile(r"dword ptr \[%s\]" % FRAME_RE.pattern)
        for inside, size, real, held in self.follow(start, self.program.next_function(start), loaded):
            frame = FRAME_RE.fullmatch(inside)
            if frame:
                place = int(frame.group(1) + frame.group(2), 16)
                own[place] = min(own.get(place, 8), size)
            elif held:
                offset = REGISTER_RE.fullmatch(inside).group(2)
                through[int(held.group(1) + held.group(2), 16), int(offset or "0", 16)][size, real] += 1
        return {place: self.best(accesses) for place, accesses in through.items()}, own

    def find_results(self):
        """How many bytes of the result of each function its callers look at: {address: size}."""
        found = collections.defaultdict(collections.Counter)
        addresses, instructions = self.program.addresses, self.program.instructions
        for index, address in enumerate(addresses):
            mnemonic, operands = instructions[address]
            if mnemonic != "call" or not lift.CODE_ADDRESS_RE.fullmatch(operands):
                continue
            for following in addresses[index + 1:index + 5]:
                name, words = instructions[following]
                source = words.partition(",")[2] if name != "test" else words
                look = re.search(r"\b(eax|ax|al)\b", source or words)
                if look:
                    found[int(operands, 16)][{"eax": 4, "ax": 2, "al": 1}[look.group(1)]] += 1
                if look or name in ("call", "ret") or name[0] == "j":
                    break
        return {address: counts.most_common(1)[0][0] for address, counts in found.items()}


# ----- writing a function in Python


def array(item, count=1):
    """The Type of some elements in a row."""
    return Type(item.size * count, False, False, None, item)


def walk(node):
    """All the tuples of some statements, from the outside in."""
    if isinstance(node, tuple):
        yield node
    if isinstance(node, (tuple, list)):
        for one in node:
            yield from walk(one)


# What the shorter calls of the scene files stand for in the original. The names in capitals are the arguments.
SHORT_CALLS = {
    "playSound": "SND_Reproducir(2, -1, NUMBER, 1, 0, SIDE, 0.0f, 0.0f, 0.0f, VOLUME, VOLUME, 0, 0, 1);",
    "playStep": "SND_ReproducirPasoAni(GROUND, 0, SIDE, 0.0f);",
    "setOption": "texts.setOption(MENU, OPTION, SHOWN, NEXT, ROOM, ROW, LINE, OTHER_ROOM, OTHER_ROW, OTHER_LINE, "
                 "ONCE, SILENT, DELAY, EVENT);",
    "playMovie": """
        input.clearInput();
        choicesLayer.FillTexture(0, 0);
        videoPlaying = 1;
        videoSlot = 1;
        if (videos.openVideo(videoSlot, FILE)) {
            playVideo(videoSlot, FOLLOWER, 1, 0);
            videos.closeVideo(videoSlot);
        }
        videoPlaying = 0;""",
    "sayHint": "startHelpLine(ROOM, 90, LINE); waitHelpLine();",
    "hint": "setHelpStep(STEP); startHelpLine(ROOM, 90, LINE); waitHelpLine();",
    "hint with a picture": """
        if (!setHelpStep(STEP)) {
            showHelpPicture(PICTURE);
        }
        startHelpLine(ROOM, 90, LINE);
        waitHelpLine();""",
    "hint with two pictures": """
        if (!setHelpStep(STEP)) {
            if (!Help_incid[2]) {
                showHelpPicture(PICTURE);
            } else {
                showHelpPicture(OTHER);
            }
            Help_incid[2] ^= 1;
        }
        startHelpLine(ROOM, 90, LINE);
        waitHelpLine();""",
    "sayChosenLine": "say(texts.chosenOption()->room, texts.chosenOption()->group, texts.chosenOption()->index);",
    "sayAnswer": """
        if (texts.chosenOption()->answerGroup || texts.chosenOption()->answerIndex) {
            say(texts.chosenOption()->answerRoom, texts.chosenOption()->answerGroup, texts.chosenOption()->answerIndex);
        }""",
    "animate": """
        ANIMATION.SetFrame(BEFORE);
        do {
            if (TIMER == 2) {
                ANIMATION.SetFrame((int16)ANIMATION.iFotogramaActual + STEP);
                drawPlayerAnimation(&ANIMATION);
                TIMER = 1;
            }
            sceneAnimate();
            sceneDraw(0, 0);
            updateScreen();
        } while ((int16)ANIMATION.iFotogramaActual * STEP < LAST * STEP);""",
    "animate with another": """
        ANIMATION.SetFrame(BEFORE);
        do {
            if (TIMER == 2) {
                ANIMATION.SetFrame((int16)ANIMATION.iFotogramaActual + STEP);
                drawPlayerAnimation(&ANIMATION);
                OTHER.SetFrame(((int16)ANIMATION.iFotogramaActual - FIRST) * SAME_WAY + START);
                OTHER.DrawFrame(&roomLayer[LAYER], 1, 0, 0);
                TIMER = 1;
            }
            sceneAnimate();
            sceneDraw(0, 0);
            updateScreen();
        } while ((int16)ANIMATION.iFotogramaActual * STEP < LAST * STEP);""",
    "waitForTick": """
        while (TIMER != 2) {
            sceneAnimate();
            sceneDraw(0, 0);
            updateScreen();
        }""",
    "animateLayer": """
        ANIMATION.SetFrame(BEFORE);
        do {
            if (TIMER == 2) {
                ANIMATION.SetFrame((int16)ANIMATION.iFotogramaActual + STEP);
                ANIMATION.DrawFrame(&roomLayer[LAYER], 1, 0, 0);
                TIMER = 1;
            }
            sceneAnimate();
            sceneDraw(0, 0);
            updateScreen();
        } while ((int16)ANIMATION.iFotogramaActual * STEP < LAST * STEP);"""}


# The ones that give a result. WAIT is the function of the room that goes on until the player has chosen.
SHORT_FUNCTIONS = {
    "choose": """
        texts.prepareChoices();
        if (rowCount <= 1) {
            chosenRow = 0;
            return 1;
        }
        input.enableInput();
        previousRow = 255;
        choiceMade = 0;
        gameEngine.Sprite.bPintarTextoSprite = 0;
        gameEngine.textControl.bPintarTextoPerso = 0;
        WAIT();
        event = texts.chosenOption()->event;
        eventDelay = texts.chosenOption()->delay;
        input.disableInput();
        if (escapePressed) {
            escapePressed = 0;
            return 0;
        }
        return 1;""",
    "nextMenu": """
        if (texts.chosenOption()->onlyOnce == 1) {
            texts.chosenOption()->visible = 0;
        }
        if (rowCount == 1 && currentMenu == texts.chosenOption()->nextMenu) {
            texts.chosenOption()->visible = 0;
            currentMenu = 0;
        } else if (texts.chosenOption()->nextMenu == 255) {
            return 0;
        } else {
            currentMenu = texts.chosenOption()->nextMenu;
        }
        return 1;"""}


def replace_names(node, values):
    """The same statements with something else in the place of some names."""
    if isinstance(node, tuple):
        if node[:1] == ("name",) and node[1] in values:
            return values[node[1]]
        return tuple(replace_names(one, values) for one in node)
    return [replace_names(one, values) for one in node] if isinstance(node, list) else node


class Writer:
    """Writes a function of a scene file in Python.

    Its variables are variables of Python, "v_" and their name, unless the function takes the address of one of them.
    Then all of them are in the memory of the machine, as far from E as they are from ebp in the original.
    """

    def __init__(self, scenes, method):
        self.scenes, self.method, self.program, self.sizes = scenes, method, scenes.program, scenes.sizes
        self.room, self.objects = scenes.rooms[method.address], scenes.objects[method.address]
        self.through, self.own = self.sizes.in_function(method.address)
        self.lines, self.depth, self.line = [], 1, method.line
        self.locals = {}            # {name: Type}
        self.targets = {}           # {name: the Type of what it points to}
        self.parameters = {}        # {name: how far from E it is}
        self.around = []            # the loops and the switches around a statement: [(kind, name)]
        self.labels = {}            # {label: (the switch where it is, the number of its group)}
        self.switches = 0
        self.compared = {}          # {place: (size, the numbers that the function compares it with)}
        self.said = collections.Counter()       # {line of text: how many times the function has it}
        self.frame = {}             # {name of a variable: how far below E it is}
        self.copies = {}            # {name of a variable: (what it is a copy of, how much less than it)}

    def write(self):
        statements = Parser(self.method).body()
        self.declared = {one[0] for node in walk(statements) if node[:1] == ("declare",) for one in node[2]}
        place = 8
        for type_name, name in self.method.parameters:
            self.parameters[name] = place
            if type_name == "Step":
                self.locals[name] = self.scenes.structure(type_name)
            elif type_name.endswith(" *"):
                self.locals[name] = INT
                if type_name[:-2] in self.program.structures:
                    self.targets[name] = self.scenes.structure(type_name[:-2])
                elif type_name != "int *":
                    self.targets[name] = TYPES[type_name[:-2]]
            else:
                # The drafts call int all the numbers: the original can look at one byte of them.
                self.locals[name] = BY_SIZE[self.own.get(place, 4)]
            place += self.locals[name].size + 3 & ~3
        self.in_memory = any(one.struct for one in self.locals.values()) or any(
            self.needs_memory(node) for node in walk(statements))
        if not self.in_memory:
            for name, place in self.parameters.items():
                self.add("v_%s = %s" % (name, self.read("E + %d" % place, self.locals[name])[0]))
        try:
            self.body(statements)
        except NotUnderstood as error:
            raise NotUnderstood("line %d: %s" % (self.line, error))
        source = ["def run(E):"] + self.lines + ["COMPARED = ["]
        source += ["    (lambda E: %s, %d, %r)," % (where, size, tuple(sorted(numbers)))
                   for where, (size, numbers) in self.compared.items()]
        return "\n".join(source + ["]", ""])

    def is_own(self, name):
        return bool(LOCAL_RE.fullmatch(name)) or name in self.parameters or name in self.declared

    def needs_memory(self, node):
        """Whether something takes the address of a variable of the function, or uses one as an array."""
        if node[:2] == ("unary", "&"):
            return node[2][0] in ("name", "index") and self.is_own(self.root(node[2]))
        if node[:1] == ("index",):
            return node[1][0] == "name" and self.is_own(node[1][1])
        return node[:1] == ("declare",) and any(count for _, _, count, _ in node[2])

    @staticmethod
    def root(node):
        """The name at the start of something like "objects[3].walkX"."""
        while node[0] in ("index", "field"):
            node = node[1]
        return node[1] if node[0] == "name" else ""

    # ----- statements

    def add(self, text):
        self.lines.append("    " * self.depth + text)

    def body(self, statements):
        before = len(self.lines)
        for _, line, node in statements:
            self.statement(line, node)
        if len(self.lines) == before:
            self.add("pass")

    def inner(self, statements):
        self.depth += 1
        self.body(statements)
        self.depth -= 1

    def statement(self, line, node):
        kind, self.line = node[0], line
        if kind == "declare":
            self.declare(node[1], node[2])
            return
        if kind in ("break", "continue", "goto"):
            self.jump(*node)
            return
        self.add("AT(%d)" % line)
        if kind == "do it" and node[1][0] == "call" and node[1][1][0] == "name" and node[1][1][1] in SHORT_CALLS:
            self.short_call(node[1][1][1], node[1][2])
        elif kind == "do it":
            self.do_it(node[1])
        elif kind == "block":
            self.body(node[1])
        elif kind == "if":
            self.add("if %s:" % self.test(node[1]))
            self.inner(node[2])
            if node[3]:
                self.add("else:")
                self.inner(node[3])
        elif kind == "return":
            self.add("return %s" % self.value(node[1])[0] if node[1] else "return")
        elif kind == "while":
            self.loop(line, self.test(node[1]), node[2])
        elif kind == "do":
            self.loop(line, "True", node[2], lambda: self.add("if not %s: break" % self.test(node[1])))
        elif kind == "for":
            for step in node[1]:
                self.declare(*step[1:]) if step[0] == "declare" else self.do_it(step)
            self.loop(line, self.test(node[2][0]) if node[2] else "True", node[4],
                      lambda: [self.do_it(step) for step in node[3]])
        elif kind == "switch":
            self.switch(node[1], node[2])
        else:
            raise NotUnderstood("a %s" % kind)

    def short_call(self, name, nodes):
        """Write what a shorter call stands for."""
        # Everything is in the line of the call.
        parse = lambda text: Parser(self.method._replace(text=text.replace("\n", " "), line=self.line - 1))
        timer = self.scenes.timers.get(self.method.address, ("name", "playerTimer"))
        if name == "playSound":
            values = {"NUMBER": nodes[0], "SIDE": nodes[1], "VOLUME": (nodes[2:] or [("number", "1.0f")])[0]}
        elif name == "playStep":
            values = {"SIDE": nodes[0], "GROUND": (nodes[1:] or [parse(tables.UNDER_THE_PLAYER).expression()])[0]}
        elif name == "setOption":
            usual = [("number", text) for text in ("0", "0", "1", "0", "0", "0")]
            nodes = nodes + usual[len(nodes) - 6:]
            room = "number", str(self.room)
            values = dict(zip(("MENU", "OPTION", "SHOWN", "NEXT", "ROW", "LINE", "OTHER_ROW", "OTHER_LINE", "ONCE",
                               "SILENT", "DELAY", "EVENT"), nodes))
            values.update(ROOM=room, OTHER_ROOM=usual[0] if nodes[6:8] == usual[:2] else room)
        elif name in ("sayChosenLine", "sayAnswer"):
            values = {}
        elif name in ("hint", "sayHint"):
            values = dict(zip(("STEP", "LINE", "PICTURE", "OTHER")[name == "sayHint":], nodes),
                          ROOM=("number", str(self.room)))
            name += {3: " with a picture", 4: " with two pictures"}.get(len(nodes), "")
        elif name == "playMovie":
            values = {"FILE": ("string", '"DATAV\\\\%s' % nodes[0][1][1:]),
                      "FOLLOWER": (nodes[1:] or [("number", "0")])[0]}
        elif name == "waitForTick":
            values = {"TIMER": timer}
        else:
            # animate(12, 1, 8), animate(12, 1, 8, 13, 4, 11), or animateLayer(13, 1, 8). The number is a chunk.
            number = lambda value: ("number", str(value))
            nodes = [("name", "animation" + node[1]) if place in (0, 3) and node[0] == "number" else node
                     for place, node in enumerate(nodes)]
            nodes += nodes[1:3] if len(nodes) == 4 else []
            first, last, *others = (self.constant(node) for node in nodes[1:3] + nodes[4:])
            step = 1 if first <= last else -1
            values = {"ANIMATION": nodes[0], "BEFORE": number(first - step), "STEP": number(step), "LAST": nodes[2],
                      "TIMER": timer}
            if others:
                name = "animate with another"
                values.update(OTHER=nodes[3], FIRST=nodes[1], START=nodes[4],
                              SAME_WAY=number(step if others[0] <= others[1] else -step))
            if name != "animate":
                values["LAYER"] = number(self.layer_of(nodes[3 if others else 0]))
        text, line = SHORT_CALLS[name], self.line
        if values.get("ANIMATION", ("name", ""))[1] in {**self.program.pointers, **self.targets}:
            text = text.replace("&ANIMATION", "ANIMATION").replace("ANIMATION.", "ANIMATION->")
        for _, _, statement in replace_names(parse(text).body(), values):
            self.statement(line, statement)

    def layer_of(self, node):
        """The layer where the original draws an animation, in this function or else in its room."""
        name = node[-2] if node[0] == "field" else node[1]
        for where in (self.method.address, self.room):
            if name in self.scenes.layers[where]:
                return self.scenes.layers[where][name]
        raise NotUnderstood("%s: the original does not draw it on a layer of this room" % name)

    def declare(self, type_name, names):
        for name, value, count, pointer in names:
            type_ = TYPES.get(type_name) or self.scenes.structure(type_name)
            if pointer:
                self.targets[name], type_ = type_, INT
            self.locals[name] = type_ = array(type_, count) if count else type_
            own = LOCAL_RE.fullmatch(name)
            # "local_1C" is 0x1C bytes below E; the others go further down.
            self.frame[name] = int(own.group(1), 16) if own else max(
                [0x800] + [place for place in self.frame.values() if place >= 0x800]) + type_.size + 3 & ~3
            if value and value[0] == "list":
                for number, one in enumerate(value[1]):
                    self.set(("index", ("name", name), ("number", str(number))), one)
            elif value:
                self.set(("name", name), value)
            elif not self.in_memory:
                self.add("v_%s = 0" % name)

    def loop(self, line, condition, body, tail=None):
        """A loop. "tail" writes what is done at the end of every turn, after a continue too."""
        self.add("while %s:" % condition)
        self.depth += 1
        self.add("AT(%d)" % line)
        if tail and self.has_continue(body):
            # The turn is a loop too, that runs once: a continue goes out of it.
            self.add("leave = False")
            self.add("while True:")
            self.around.append(("turn", None))
            self.inner(body)
            self.around.pop()
            self.add("    break")
            self.add("if leave: break")
        else:
            self.around.append(("loop", None))
            self.body(body)
            self.around.pop()
        if tail:
            tail()
        self.depth -= 1

    @staticmethod
    def has_continue(node):
        """Whether some statements have a continue, that is not the one of a loop inside them."""
        if isinstance(node, tuple) and node[:1] in (("while",), ("do",), ("for",)):
            return False
        return node == ("continue",) or isinstance(node, (tuple, list)) and any(
            Writer.has_continue(one) for one in node)

    def jump(self, kind, label=None):
        around, name = self.around[-1] if self.around else (None, None)
        if kind == "goto":
            if around != "switch" or self.labels.get(label, (None,))[0] != name:
                raise NotUnderstood("a goto that leaves a switch")
            self.add("%s = %d" % self.labels[label])
            self.add("continue")
        elif around == "switch" and kind == "continue":
            self.add("go_on = True")
            self.add("break")
        elif around == "turn":
            if kind == "break":
                self.add("leave = True")
            self.add("break")
        else:
            self.add(kind)

    def switch(self, value, groups):
        """A switch is a loop that runs once: "case_1" is the number of the first group to run."""
        self.switches += 1
        name = "case_%d" % self.switches
        # A label starts a group of its own.
        parts = []
        for values, statements in groups:
            parts.append((values, []))
            for statement in statements:
                if statement[2][0] == "label":
                    self.labels[statement[2][1]] = name, len(parts)
                    parts.append(([], []))
                else:
                    parts[-1][1].append(statement)
        numbers, default = {}, len(parts)
        for index, (values, _) in enumerate(parts):
            for one in values:
                if one is None:
                    default = index
                else:
                    numbers[self.constant(one)] = index
        if None in numbers:
            raise NotUnderstood("a case that is not a number")
        self.look_for(value, set(numbers) | {max(numbers, default=0) + 1})
        self.add("%s = %r.get(%s, %d)" % (name, numbers, self.value(value)[0], default))
        goes_on = self.has_continue(parts)
        if goes_on:
            self.add("go_on = False")
        self.add("while True:")
        self.depth += 1
        self.around.append(("switch", name))
        for index, (_, statements) in enumerate(parts):
            self.add("if %s <= %d:" % (name, index))
            self.inner(statements)
        self.around.pop()
        self.add("break")
        self.depth -= 1
        if goes_on:
            self.add("if go_on:")
            self.depth += 1
            self.jump("continue")
            self.depth -= 1

    def do_it(self, node):
        """An expression that is a statement."""
        if node[0] == "set":
            self.set(node[1], node[2])
        elif node[0] == "step":
            self.set(node[2], ("binary", node[1][0], node[2], ("number", "1")))
        else:
            self.add(self.value(node)[0])

    def set(self, left, right):
        if right[0] == "set":
            self.set(*right[1:])        # a = b = 0;
            right = right[1]
        self.note_copy(left, right)
        found = self.place(left)
        if not found:
            raise NotUnderstood("%s cannot be set" % (self.root(left) or "this"))
        where, type_ = found
        text, given = self.value(right)
        if left[0] == "name" and given.target:
            self.targets[left[1]] = given.target
        if type_.struct:
            self.add("COPY(%s, %s, %d)" % (where, text, type_.size))
        elif where is None:
            self.add("v_%s = %s" % (left[1], self.cut(text, type_, given)))
        elif type_.real:
            self.add("%s(%s, %s)" % ("WF" if type_.size == 4 else "WD", where, text))
        else:
            self.add("W%d(%s, %s)" % (type_.size, where, "int(%s)" % text if given.real else text))

    @staticmethod
    def cut(text, type_, given):
        """A value cut to the size of a variable."""
        if type_.real:
            return "F32(%s)" % text if type_.size == 4 else "float(%s)" % text
        if given.real:
            text = "int(%s)" % text
        if type_.size == 4 and re.fullmatch(r"-?\d+|\w+", text):
            return text
        if type_.signed:
            return "SIGNED(%s, %d)" % (text, type_.size)
        return "%s & %d" % (text, (1 << 8 * type_.size) - 1)

    # ----- what the function looks for

    def note_copy(self, left, right):
        """Keep in mind that a variable is a copy: "local_4 = state; local_4 -= 3; switch (local_4)"."""
        if left[0] != "name":
            return
        source, less = self.copies.pop(left[1], (None, 0))
        if right[0] == "binary" and right[1] in "+-" and right[2] == left and source:
            number = self.constant(right[3])
            if number is not None:
                self.copies[left[1]] = source, less + (number if right[1] == "-" else -number)
        elif right[0] in ("name", "field", "index", "cast") and self.constant(right) is None:
            self.copies[left[1]] = right, 0

    def look_for(self, node, numbers):
        """Note the numbers that the function compares a variable with: compare.py puts them there."""
        while node[0] == "cast" or node[0] == "name" and node[1] in self.copies:
            if node[0] == "name":
                node, less = self.copies[node[1]]
                numbers = {number + less for number in numbers}
            else:
                node = node[2]
        found = self.place(node) if node[0] in ("name", "field", "index") else None
        if not found or found[1].struct or found[1].real:
            return
        where, type_ = found
        if where is None:
            if node[1] not in self.parameters:
                return
            where = "E + %d" % self.parameters[node[1]]
        self.compared.setdefault(where, (type_.size, set()))[1].update(numbers)

    def test(self, node):
        """A value that is only true or false."""
        self.look_for(node, (0, 1))
        return self.value(node)[0]

    def constant(self, node):
        """The value of an expression that is a constant, or None."""
        if node[:2] == ("unary", "-"):
            value = self.constant(node[2])
            return value if value is None else -value
        if node[0] == "number":
            return int(node[1], 0) if re.fullmatch(r"0x\w+|\d+", node[1]) else None
        return self.scenes.constant(node[1], self.method) if node[0] == "name" else None

    # ----- places: (the address as text, or None for a variable of Python; its Type)

    def place(self, node):
        """Where a variable is, or None when this is not a variable."""
        kind = node[0]
        if kind == "name":
            return self.place_of_name(node[1])
        if kind == "field":
            return self.place_of_field(node)
        if kind == "index":
            if node[1] == ("field", ("name", "_state"), "flags", "."):
                if node[2][0] != "name" or node[2][1] not in self.scenes.game.flags:
                    raise NotUnderstood("_state.flags[]: %s does not have this name" % tables.FLAGS)
                return str(self.scenes.game.place(node[2][1])), BYTE
            if node[1] == ("name", "animation"):
                where = "ANIMATION(%d, %s)" % (self.objects.number, self.value(node[2])[0])
                return where, self.scenes.structure("Animation")
            found = self.place(node[1])
            if not found:
                return None
            where, type_ = found
            if node[1][0] == "name" and node[1][1] in self.targets:
                where, type_ = self.value(node[1])[0], self.targets[node[1][1]]
            if where is None:
                raise NotUnderstood("%s[]: this is not an array" % self.root(node))
            item, index = type_.item or type_, self.value(node[2])[0]
            if index.isdigit() and where.isdigit():
                return str(int(where) + int(index) * item.size), item
            return "(%s + %s * %d)" % (where, index, item.size), item
        if node[:2] == ("unary", "*"):
            return self.through_pointer(node[2], "m_0")
        if kind == "call" and node[1][0] == "name" and node[1][1] in ("B", "W", "D"):
            return self.value(node[2][0])[0], {"B": BYTE, "W": WORD, "D": INT}[node[1][1]]
        return None

    def place_of_name(self, name):
        if name not in self.locals:
            found = self.scenes.variable(name, self.objects)
            return found and (str(found[0]), found[1])
        if not self.in_memory or not self.is_own(name):
            return None, self.locals[name]
        if name in self.parameters:
            return "(E + %d)" % self.parameters[name], self.locals[name]
        return "(E - %d)" % self.frame[name], self.locals[name]

    def place_of_field(self, node):
        _, owner, name, sign = node
        # Some variables have a point in their name: gameEngine.Sprite.camAct, whose field is x.
        names, first = [name], owner
        while first[0] == "field" and sign == ".":
            names.insert(0, first[2])
            sign, first = first[3], first[1]
        if first[0] == "name" and sign == "." and first[1] not in self.locals:
            if first[1] != "_state":
                names.insert(0, first[1])
            for count in range(len(names), 0, -1):
                found = self.scenes.variable(".".join(names[:count]), self.objects)
                if found:
                    where, type_ = str(found[0]), found[1]
                    for one in names[count:]:
                        where, type_ = self.field(where, type_, one)
                    return where, type_
            return None
        if node[3] == "->":
            return self.through_pointer(owner, name)
        found = self.place(owner)
        return found and self.field(*found, name)

    def offset_of(self, type_, name):
        """Where a field is inside a structure: the ones without a name are called m_ and their offset."""
        for offset, field in self.program.structures[type_.struct].fields.items() if type_.struct else ():
            if field[0] == name:
                return offset
        if not re.fullmatch(r"m_[0-9A-F]+", name):
            raise NotUnderstood("%s: there is no such field" % name)
        return int(name[2:], 16)

    def field(self, where, type_, name):
        """A field of the structure at an address."""
        offset = self.offset_of(type_, name)
        if type_.struct:
            _, count, _, inner = self.program.structures[type_.struct].fields.get(offset, (name, None, 0, None))
            found = self.scenes.structure(inner) if inner else self.sizes.field(type_.struct, offset)
            found = array(found, count) if count else found
        else:
            found = where.isdigit() and self.sizes.variable(int(where) + offset) or INT
        return str(int(where) + offset) if where.isdigit() else "(%s + %d)" % (where, offset), found

    def through_pointer(self, node, name):
        """What a pointer leads to, or one of its fields."""
        where, type_ = self.value(node)
        target = type_.target or INT
        if name == "m_0" and type_.target and not target.struct:
            return where, target
        where, found = self.field(where, target, name)
        if node[0] == "name" and not found.struct and not found.item:
            # How the original reads it tells its size better than anything else.
            offset, own = self.offset_of(target, name), LOCAL_RE.fullmatch(node[1])
            if node[1] in self.scenes.imports:
                accesses = self.sizes.library.get((self.scenes.imports[node[1]], offset))
                found = self.sizes.best(accesses) or found
            elif own or node[1] in self.parameters:
                place = -int(own.group(1), 16) if own else self.parameters[node[1]]
                found = self.through.get((place, offset), found)
        return where, found

    # ----- values: (text, Type)

    def read(self, where, type_):
        """The value at an address; of a structure or of an array, the address."""
        if type_.struct or type_.item and type_.item.size != type_.size:
            return where, type_
        if type_.real:
            return ("RF(%s)" if type_.size == 4 else "RD(%s)") % where, type_
        text = "R%d(%s)" % (type_.size, where)
        return "SIGNED(%s, %d)" % (text, type_.size) if type_.signed and type_.size < 4 else text, type_

    def value(self, node):
        kind = node[0]
        if kind == "number" and "." in node[1]:
            # 1.8f is the number that is left of it in four bytes.
            single = node[1].endswith("f")
            return repr(struct.unpack("<f", struct.pack("<f", float(node[1][:-1])))[0]) if single else node[1], FLOAT
        if kind == "number":
            return str(int(node[1], 0)), INT
        if kind == "string":
            return "TEXT(%r)" % node[1], INT
        if kind in ("unary", "binary", "call"):
            return getattr(self, "value_of_" + kind)(*node[1:])
        if kind == "cast":
            return self.value_of_cast(TYPES[node[1]], *self.value(node[2]))
        if kind == "either":
            (yes, type_), (no, other) = self.value(node[2]), self.value(node[3])
            return "(%s if %s else %s)" % (yes, self.test(node[1]), no), other if other.real else type_
        if kind == "new":
            return "NEW(%d, %s)" % (self.scenes.functions[node[1]], self.pass_arguments(node[2])), INT
        if kind == "name":
            constant = self.constant(node) if node[1] not in self.locals else None
            if constant is not None:
                return str(constant), INT
            if node[1] in self.scenes.imports:
                return "R4(%d)" % self.scenes.imports[node[1]], INT
        found = self.place(node)
        if not found:
            raise NotUnderstood("%s is not known" % (self.root(node) or "something"))
        where, type_ = found
        if where is None:
            text = "v_" + node[1]
        else:
            text, type_ = self.read(where, type_)
        if kind == "name" and node[1] in self.targets and not type_.struct:
            type_ = type_._replace(target=self.targets[node[1]])
        return text, type_

    def value_of_cast(self, type_, text, given):
        if type_.real:
            return "float(%s)" % text, type_
        if type_.size == 4:
            return "SIGNED(int(%s), 4)" % text if given.real else text, INT
        return "(%s)" % self.cut(text, type_, given), type_

    def value_of_unary(self, sign, node):
        if sign == "*":
            return self.read(*self.through_pointer(node, "m_0"))
        if sign == "!":
            return "(not %s)" % self.test(node), INT
        if sign != "&":
            text, type_ = self.value(node)
            return "(%s%s)" % (sign, text), type_ if type_.real else INT
        if node[0] == "name" and node[1] not in self.locals:
            # The address of a function, or of a constant of the original.
            address = self.scenes.function(node[1]) or (
                int(node[1][2:], 16) if re.fullmatch(r"k_[0-9A-F]+", node[1]) else None)
            if address:
                return str(address), INT
        found = self.place(node)
        if not found or found[0] is None:
            raise NotUnderstood("the address of %s" % (self.root(node) or "something"))
        target = found[1].item or found[1]
        return found[0], INT._replace(target=target if target.struct else None)

    def value_of_binary(self, sign, left, right):
        if sign in ("&&", "||"):
            return "bool(%s %s %s)" % (self.test(left), "and" if sign == "&&" else "or", self.test(right)), INT
        (text, type_), (other, other_type) = self.value(left), self.value(right)
        if sign in ("==", "!=", "<", "<=", ">", ">="):
            for node, number in ((left, self.constant(right)), (right, self.constant(left))):
                if number is not None:
                    self.look_for(node, (0, number) if sign in ("==", "!=") else (number - 1, number, number + 1))
        # The drafts write D() for four bytes at any address, also when they are a float.
        if type_.real != other_type.real:
            if left[:2] == ("call", ("name", "D")) and other_type.real:
                text, type_ = "RF(%s)" % text[3:-1], FLOAT
            if right[:2] == ("call", ("name", "D")) and type_.real:
                other, other_type = "RF(%s)" % other[3:-1], FLOAT
        real = type_.real or other_type.real
        if sign == "%" or sign == "/" and not real:
            return "%s(%s, %s)" % ("DIVIDE" if sign == "/" else "REST", text, other), INT
        return "(%s %s %s)" % (text, sign, other), FLOAT if real and sign in "+-*/" else INT

    # ----- calls

    def pass_arguments(self, nodes):
        """The arguments of a call, as the numbers that go on the stack."""
        parts = []
        for node in nodes:
            text, type_ = self.value(node)
            if type_.struct:
                text = "*WORDS(%s, %d)" % (text, type_.size)
            elif type_.real:
                text = "FLOAT_BITS(%s)" % text
            parts.append(text)
        return ", ".join(parts)

    def value_of_call(self, called, nodes):
        this, type_ = 0, INT
        if called[0] == "name":
            name = called[1]
            if name in ("B", "W", "D"):
                return self.read(*self.place(("call", called, nodes)))
            if name in ("abs", "ABS", "MIN", "MAX"):
                values = [self.value(node) for node in nodes]
                return "%s(%s)" % (name.lower(), ", ".join(text for text, _ in values)), values[0][1]
            if name in ("pow", "acos", "sqrt"):
                return "%s(%s)" % (name.upper(), ", ".join(self.value(node)[0] for node in nodes)), DOUBLE
            if name in SHORT_FUNCTIONS and name not in self.scenes.helpers:
                return "CALL(%d, 0, )" % self.scenes.short_function(name, self.method.address), INT
            shorter = getattr(self, "call_" + name, None)
            text = shorter and shorter(nodes)
            if text:
                return text, INT
        elif called[0] == "field":
            _, owner, name, sign = called
            if owner == ("name", "_random"):
                return "(CALL(%d, 0) %% (%s + 1))" % (
                    self.scenes.functions["randomNumber"], self.value(nodes[0])[0]), INT
            if sign == "->":
                this, type_ = self.value(owner)
                type_ = type_.target or INT
            else:
                found = self.place(owner)
                if not found:
                    raise NotUnderstood("%s is not known" % (self.root(owner) or "something"))
                this, type_ = found
        else:
            raise NotUnderstood("a call through a pointer")
        arguments = self.pass_arguments(nodes)
        address = self.scenes.function(name)
        if address:
            text = "CALL(%d, %s, %s)" % (address, this or self.program.method_objects.get(address, 0), arguments)
            # Only a part of the register holds the result, when the original looks at a part of it.
            size = self.sizes.results.get(address, 4)
            text = "(%s & %d)" % (text, (1 << 8 * size) - 1) if size < 4 else text
            result = self.program.results.get(address)
            return text, INT._replace(target=self.scenes.structure(result) if result else None)
        address = self.scenes.imported(name, len(nodes), type_.struct)
        if address:
            return "CALL(%d, %s, %s)" % (address, this, arguments), INT
        found = self.place(called) if called[0] == "name" else None
        if not found:
            raise NotUnderstood("%s(): there is no such function" % name)
        # A variable that holds the address of a function.
        return "CALL(%s, 0, %s)" % (self.value(called)[0], arguments), INT

    # ----- the calls that the scene files write in a shorter way: see README.md

    def line_of(self, nodes):
        """The room, the group and the index of a line of text, after what tells it apart from the others.

        That is which of the three numbers are written there, and how many lines like it the function has before: the
        same one, or any of its group when the function computes the index."""
        nodes = nodes if len(nodes) == 3 else [("number", str(self.room))] + nodes
        written = [node[0] == "number" for node in nodes]
        like = tuple(node if fixed else None for node, fixed in zip(nodes, written))
        before = self.said[like]
        # The original has two lines in the place of one with nextLine().
        self.said[like] += 2 if nodes[2][:2] == ("call", ("name", "nextLine")) else 1
        return "(%d, %s, %d), %s" % (
            self.method.address, written, before, ", ".join(self.value(node)[0] for node in nodes))

    def call_say(self, nodes):
        return "SAY(%s)" % self.line_of(nodes)

    def call_startLine(self, nodes):
        return "START_LINE(%s)" % self.line_of(nodes)

    def call_nextLine(self, nodes):
        """nextLine(flag, 3, 1): the lines from 1 to 3 in their order, once each, and then any of them."""
        where, type_ = self.place(nodes[0])
        count, first = self.value(nodes[1])[0], self.value(nodes[2])[0] if nodes[2:] else "0"
        self.look_for(nodes[0], range(int(count) + 1))
        return "NEXT_LINE(%s, %d, %s, %s)" % (where, type_.size, count, first)

    def call_nextFrame(self, nodes):
        return "NEXT_FRAME()"

    def call_goToRoom(self, nodes):
        numbers = [self.value(node)[0] for node in nodes]
        if nodes[0][0] == "name" and nodes[0][1].startswith("kRoom"):
            numbers = ["%s * 10 + %s" % tuple(numbers[:2])] + (numbers[2:] or ["0"])
        return "GO_TO_ROOM(%s)" % ", ".join(numbers)

    def spot(self, nodes):
        """walkTo(objects[5]), walkTo(objects[5], 3) or walkTo(630, 890, 3): the place and the direction."""
        if len(nodes) in (1, 2) and nodes[0][0] == "index":
            fields = [("field", nodes[0], name, ".") for name in ("walkX", "walkY", "facing")]
            nodes = fields[:2] + (nodes[1:] or fields[2:])
        return ", ".join(self.value(node)[0] for node in nodes) if len(nodes) == 3 else None

    def call_walkTo(self, nodes):
        where = self.spot(nodes)
        return where and "WALK_TO(%s)" % where

    def call_placePlayer(self, nodes):
        where = self.spot(nodes)
        return where and "PLACE_PLAYER(%s)" % where

    def call_wait(self, nodes):
        return "WAIT(%s)" % self.value(nodes[0])[0] if len(nodes) == 1 else None

    def call_changeZone(self, nodes):
        return "CHANGE_MAP(0, %s)" % self.pass_arguments(nodes)

    def call_changeObject(self, nodes):
        return "CHANGE_MAP(1, %s)" % self.pass_arguments(nodes)

    def item_line(self, name, nodes, rest):
        """takeItem(kKey, 4, 0) says a line of the room; the longer forms have all the numbers of the original."""
        numbers = [self.value(node)[0] for node in nodes]
        if len(numbers) == 3:
            numbers.insert(1, str(self.room))
        if len(numbers) == 4:
            numbers = rest(numbers)
        return "CALL(%d, 0, %s)" % (self.scenes.functions[name], ", ".join(numbers))

    def call_takeItem(self, nodes):
        return self.item_line("takeItem", nodes, lambda one: [one[0], "1"] + one[1:] + ["3", "0", "0", "0"])

    def call_showItem(self, nodes):
        return self.item_line("showItem", nodes, lambda one: one + ["0", "500"])


# ----- the scenes


class Scenes:
    """The functions of the scene files, and what they need to run on the memory of a game."""

    PLAYERS = {1: 3, 2: 4, 3: 4, 4: 3, 5: 3, 6: 4}      # {chapter: the number that the texts give to the player}

    def __init__(self, game, folder, drafts):
        self.game, self.program = game, game.program
        self.sizes = Sizes(self.program)
        start, stop = self.program.code_range
        self.functions = {name: address for address, name in self.program.symbols.items() if start <= address < stop}
        self.imports = {imported.name: address for address, imported in self.program.imports.items()}
        self.libraries = collections.defaultdict(list)
        for address, imported in self.program.imports.items():
            self.libraries[imported.name].append((address, imported))
        self.methods, self.named, self.constants = {}, {}, {"": {}}
        self.helpers = {}           # the functions that are not in the original, by name
        # The names of the variables of the story: a folder with only some scene files can do without them.
        game.name_flags(os.path.join(folder, tables.FLAGS))
        for path in sorted(glob.glob(os.path.join(folder, "*.cpp"))):
            methods, self.constants[os.path.basename(path)] = read_scene(path)
            for method in methods:
                if method.address:
                    self.methods[method.address] = method
                    self.named[method.name] = method.address
                else:
                    self.helpers[method.name] = method
        # The drafts tell the room of each function, and which animation is behind the name "animation12".
        self.rooms, self.objects, self.groups = {}, {}, []
        self.timers = {}            # {function: the timer that its animations of the player wait for}
        self.layers = collections.defaultdict(dict)     # {function, or room: {animation: the layer where it is drawn}}
        self.waits = {}             # {function, or room: what waits there until the player chooses a line}
        self.short = {}             # {(name, what waits): address}, see short_function()
        self.ways = collections.defaultdict(list)               # {function: how it says its lines}
        self.voices = collections.defaultdict(collections.Counter)      # {(room, speaker): how it says its lines}
        scenes = tables.name_methods(tables.read_drafts(drafts), drafts)
        speech = {address: what for scene in scenes.values() for address, what in scene.speech.items()}
        # The functions of the help are the only ones of the engine that have a scene file.
        for address, method in self.methods.items():
            chapter = re.match(r"showHelp$|chapter(\d)Hint", method.name)
            if chapter:
                self.rooms[address], self.objects[address] = 100 * int(chapter.group(1) or 1), scenes["A00"].objects
        for scene in scenes.values():
            scene.objects.number = len(self.groups)
            scene.objects.addresses = {name: int(address[2:], 16) for address, name in scene.objects.names.items()}
            self.groups.append(scene.objects.groups)
            for function in scene.functions:
                address = int(function.address, 16)
                self.named.setdefault(function.method, address)
                self.rooms[address], self.objects[address] = function.room, scene.objects
                found = re.search(r"if \((sceneTimers)\[(\d)\] == 2\)", "\n".join(text for _, text in function.body))
                if found:
                    self.timers[address] = "index", ("name", found.group(1)), ("number", found.group(2))
                for name, layer in re.findall(r"([^\s>]+)(?:\.|->)DrawFrame\(&roomLayer\[(\d+)\], 1, 0, 0\);",
                                              function.text()):
                    self.layers[address][scene.objects.rename(name)] = int(layer)
                    self.layers[function.room].setdefault(scene.objects.rename(name), int(layer))
                found = re.search(r"\.bPintarTextoPerso = 0;\n(sub_\w+)\(\);\nevent = ", function.text())
                if found:
                    self.waits[address] = found.group(1)
                    self.waits.setdefault(function.room, found.group(1))
                for starter, line, wait in tables.spoken_lines(function.body, speech):
                    self.ways[address].append((starter, line, wait))
                    if all(number.isdigit() for number in line):
                        self.voices[function.room, self.speaker(*map(int, line))][starter, wait] += 1
        self.items = {}
        self.texts, self.free = {}, game.END - 0x20000      # where the strings are: far from everything else
        self.trail = []             # [(how many things the game had done, line)] for each statement that has run
        self.reached = collections.defaultdict(set)         # {file: the lines that have run}
        self.scope = self.make_scope()

    def take_over(self, addresses=None):
        """Put the functions of the scene files in the place of the original ones: all of them, or the ones at some
        addresses. Where one cannot be read the original stays. Return {name: its lines, as (file, line)}."""
        lines = {}
        for address in self.methods if addresses is None else addresses:
            method = self.methods[address]
            try:
                function = Function(self, method)
            except NotUnderstood:
                continue
            self.game.replace(address, function, self.program.calling_convention(address)[0] or 0)
            lines[method.name] = {(method.file, line) for line in function.lines}
        return lines

    # ----- names

    def function(self, name):
        """The address of a function of the scenes or of the engine, or None."""
        if re.fullmatch(r"sub_[0-9A-F]{6}", name):
            return int(name[4:], 16)
        if name in self.helpers and name not in self.named:
            self.add_helper(name)
        return self.named.get(name) or self.functions.get(name)

    def add_helper(self, name):
        """Give an address to a function that is not in the original, the first time that another one calls it."""
        method = self.helpers[name]
        address = self.named[name] = 0x1000 + len(self.named)
        near = next(one.address for one in self.methods.values() if one.file == method.file)
        self.rooms[address], self.objects[address] = self.rooms[near], self.objects[near]
        self.game.replace(address, Function(self, method._replace(address=address)))

    def short_function(self, name, near):
        """The address of one of SHORT_FUNCTIONS, for the function at an address."""
        wait = self.waits.get(near) or self.waits.get(self.rooms[near], "")
        if (name, wait) not in self.short:
            address = self.short[name, wait] = self.named[name, wait] = 0x1000 + len(self.named)
            self.rooms[address], self.objects[address] = self.rooms[near], self.objects[near]
            text = SHORT_FUNCTIONS[name].replace("WAIT", wait)
            self.game.replace(address, Function(self, Method(address, name, "int", [], text, "", 0)))
        return self.short[name, wait]

    def imported(self, name, count, structure=None):
        """The function of a library with a name: two classes can have one with the same name."""
        found = self.libraries.get(name)
        if not found:
            return None
        owner = {"Animation": "@CPSAnim@@", "Layer": "@CPSLayer@@"}.get(structure)
        fitting = ([address for address, one in found if owner and owner in one.decorated]
                   or [address for address, one in found if one.argument_count in (count, None)])
        return fitting[0] if fitting else found[0][0]

    def constant(self, name, method):
        """The value of a constant, or None."""
        if name in self.constants[method.file]:
            return self.constants[method.file][name]
        known = {"kLook": 1, "kUse": 2, "kTalk": 3, "kGo": 4, "true": 1, "false": 0, "nullptr": 0,
                 "esp": 0, "cw": 0}         # these two are the leftovers of the compiler: nothing looks at them
        if name in known:
            return known[name]
        if re.fullmatch(r"kRoom\d+", name):
            return int(name[5:])
        if not re.match(r"k[A-Z0-9]", name):
            return None
        room = files.inventory_room(self.rooms[method.address])
        if room not in self.items:
            self.items[room] = {tables.identifier(files.item_name(self.program.text_records, room, item)): item
                                for item in range(31, 0, -1)}
        return self.items[room].get(name)

    def structure(self, name):
        return Type(self.program.structures[name].size, False, False, name)

    def variable(self, name, objects):
        """(address, Type) of a variable, or None. One that has no size may be the first of an array."""
        if re.fullmatch(r"g_[0-9A-F]{5,7}", name):
            address = int(name[2:], 16)
            type_ = self.sizes.variable(address) or INT
            return address, type_._replace(item=type_)
        if name in objects.addresses:
            type_ = self.structure("Animation")
            # "animation12.changed" is a field of animation12.
            return None if "." in name else (objects.addresses[name], type_._replace(item=type_))
        address = self.game.names.get(name)
        if address is None or name in self.functions:
            return None
        if name in self.program.pointers:
            return address, INT._replace(target=self.structure(self.program.pointers[name]))
        described = self.program.described.get(address)
        if described and described[0] == name:
            _, count, size, struct_ = described
            item = self.structure(struct_) if struct_ else BY_SIZE.get(size) or Type(size, False, False)
            return address, array(item, count) if count else item
        size, saved, _ = self.program.saved_variables.get(address, (1, None, False))
        size = size if saved == name else 1
        type_ = self.sizes.variable(address, size) or INT
        return address, array(type_, size // type_.size) if size > type_.size else type_._replace(item=type_)

    def name_of(self, place, address):
        """What a scene file calls the variable at a place, in the function at an address."""
        name = self.program.global_name(place)
        name = self.objects[address].names.get(name, name)
        return self.game.field_name(name) if re.match(r"[A-F]\d\d_", name) else name

    # ----- what the functions of Python call

    def speaker(self, room, group, index):
        """The number of who says a line of text, or None."""
        record = self.program.text_records.get(files.text_id(room, group, index))
        return record[1] if record else None

    def way(self, place, *line):
        """How the original says a line in a function: the function that starts it, "" for say(), and what waits for it.

        For a line that comes from somewhere else it is how that character talks in the room.
        """
        address, written, before = place
        usual = self.voices.get((self.rooms.get(address), self.speaker(*line)))
        usual = [way for way, _ in usual.most_common()] if usual else []
        found = []
        for starter, numbers, wait in self.ways.get(address, ()):
            if all(number == str(one) or not number.isdigit() for number, one in zip(numbers, line)):
                fixed = [number.isdigit() for number in numbers]
                found.append(((fixed == written, sum(fixed), bool(usual) and starter == usual[0][0]), (starter, wait)))
        if found:
            best = max(fit for fit, _ in found)
            ways = [way for fit, way in found if fit == best]
            return ways[min(before, len(ways) - 1)]
        return usual[0] if usual else None

    def text(self, literal):
        """Put a string in memory, always in the same place. Return its address."""
        if literal not in self.texts:
            words = literal[literal.index('"') + 1:-1].encode().decode("unicode_escape")
            data = words.encode("utf-16-le") + b"\0\0" if literal[0] == "L" else words.encode("cp1252") + b"\0"
            self.texts[literal] = self.free, data
            self.free += len(data) + 3 & ~3
        address, data = self.texts[literal]
        self.game.memory[address - self.game.BASE:address - self.game.BASE + len(data)] = data
        return address

    def animation(self, group, chunk):
        """The address of the animation of a chunk of the archive of the room."""
        for address, first, lowest, highest in self.groups[group]:
            if first + lowest <= chunk <= first + highest:
                return address + (chunk - first) * 48
        raise NoAnimation("animation[%d]: there is no such animation" % chunk)

    def make_scope(self):
        """The short names that the functions of Python use."""
        game, functions, names = self.game, self.functions, self.game.names
        memory, base, call, engine = game.memory, game.BASE, game.call, names["engine"]

        def read(address, size):
            return int.from_bytes(memory[address - base:address - base + size], "little")

        def read4(address):
            value = int.from_bytes(memory[address - base:address - base + 4], "little")
            return value - 0x100000000 if value & 0x80000000 else value

        def write(address, value, size):
            memory[address - base:address - base + size] = (value & (1 << 8 * size) - 1).to_bytes(size, "little")

        def copy(target, source, size):
            memory[target - base:target - base + size] = memory[source - base:source - base + size]

        def words(address, size):
            data = memory[address - base:address - base + size] + bytes(-size % 4)
            return struct.unpack("<%dI" % (len(data) // 4), data)

        def float_bits(value):
            return struct.unpack("<I", struct.pack("<f", value))[0]

        def divide(one, other):
            quotient = abs(one) // abs(other)
            return quotient if (one < 0) == (other < 0) else -quotient

        def call_function(address, this, *arguments):
            return signed(call(address & 0xFFFFFFFF, *arguments, this=this))

        def call_pointer(name, *arguments):
            """Call the function that a variable of the engine points to: each scene puts there its own."""
            return call(read(names[name], 4), *arguments)

        def new(function, *arguments):
            place = call(functions["operator_new"], 1024)
            call(function, *arguments, this=place)
            return place

        def start_line(place, *line):
            """Start a line of text. Return what waits for its end."""
            own = self.speaker(*line) in (None, self.PLAYERS.get(memory[names["chapter"] - base]))
            starter, wait = self.way(place, *line) or ("" if own else None, "")
            if starter:
                call(int(starter, 16), *line)
            else:
                call(functions["startOtherLine" if starter is None else "say"], *line, this=engine)
            return wait

        def say(place, *line):
            """Say a line and wait for it as the original does. Where it does not wait, the scene file can."""
            wait = start_line(place, *line)
            if wait.startswith("(*"):
                call_pointer(wait[2:wait.index(")")], 1, 1, 1, 1, 0)
            elif wait.startswith("sub_"):
                call(int(wait[4:10], 16), *[1] * wait.count("1, 1, 1, 1") * 4)
            elif wait:
                call(functions[wait[:-3]])

        def next_frame():
            call_pointer("sceneAnimate")
            call_pointer("sceneDraw", 0, 1)
            call(functions["updateScreen"], this=engine)

        def next_line(flag, size, count, first):
            said = read(flag, size)
            if said < count:
                write(flag, said + 1, size)
                return first + said
            return first + call(functions["randomNumber"]) % count

        def walk_to(x, y, direction):
            place = names["gameEngine.Sprite.camAct"]
            call(functions["walkTo"], read(place + 3, 2), read(place + 5, 2), x, y, direction, 0, 1, this=engine)

        def change_map(kind, old, new_value):
            # The original has a list of changes on the stack.
            place = game.registers[4] - 0x100
            memory[place - base:place - base + 3] = bytes((kind, old & 0xFF, new_value & 0xFF))
            game.registers[4] -= 0x200
            call(functions["changeMaps"], 1, place, this=engine)
            game.registers[4] += 0x200

        return {
            "R1": lambda address: memory[address - base], "R2": lambda address: read(address, 2), "R4": read4,
            "RF": game.single, "RD": game.double,
            "W1": lambda address, value: write(address, value, 1),
            "W2": lambda address, value: write(address, value, 2),
            "W4": lambda address, value: write(address, value, 4),
            "WF": lambda address, value: game.write_float(address, value, 4),
            "WD": lambda address, value: game.write_float(address, value, 8),
            "SIGNED": signed, "F32": lambda value: struct.unpack("<f", struct.pack("<f", value))[0],
            "FLOAT_BITS": float_bits, "COPY": copy, "WORDS": words,
            "DIVIDE": divide, "REST": lambda one, other: one - divide(one, other) * other,
            "min": min, "max": max, "POW": pow, "SQRT": math.sqrt,
            "ACOS": lambda value: math.acos(max(-1.0, min(1.0, value))),
            "CALL": call_function, "NEW": new, "TEXT": self.text, "ANIMATION": self.animation,
            "SAY": say, "START_LINE": start_line, "NEXT_LINE": next_line, "NEXT_FRAME": next_frame, "WALK_TO": walk_to,
            "CHANGE_MAP": change_map, "WAIT": lambda time: call_pointer("wait", time, 0),
            "PLACE_PLAYER": lambda x, y, way: call(functions["placePlayer"], x, y, way, 0, 255, this=engine),
            "GO_TO_ROOM": lambda code, skip: call(functions["goToRoom"], code, skip, this=engine)}


class NoAnimation(MachineError):
    """An index that leads to no animation: the original would take what is there in memory."""


class Function:
    """A function of a scene file, that runs on the machine: game.replace() can put it in the place of the original."""

    def __init__(self, scenes, method):
        writer = Writer(scenes, method)
        self.source = writer.write()
        self.game = scenes.game
        # Nobody follows the ones that are not in a file.
        at = self.follower(scenes.trail, scenes.reached[method.file]) if method.file else lambda line: None
        scope = dict(scenes.scope, AT=at)
        exec(compile(self.source, "%s: %s" % (method.file, method.name), "exec"), scope)
        self.run, self.compared = scope["run"], scope["COMPARED"]
        self.lines = {int(line) for line in re.findall(r" AT\((\d+)\)", self.source)}     # the ones with a statement
        # How much of the stack it needs.
        self.size = max(writer.frame.values(), default=0) + 3 & ~3 if writer.in_memory else 0

    def follower(self, trail, reached):
        """What runs before every statement."""
        game = self.game

        def at(line):
            reached.add(line)
            trail.append((len(game.diary), line))
            if len(trail) > 0xFFFF:
                # Nothing else tells that a loop never ends.
                trail.clear()
                game.check_progress()
        return at

    def __call__(self):
        registers = self.game.registers
        top = registers[4]
        # As in the original: the old ebp, and then the variables.
        registers[4] = top - 4 - self.size
        try:
            return self.run(top - 4)
        finally:
            registers[4] = top
