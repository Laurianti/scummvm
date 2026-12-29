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

"""A small processor: it runs the functions of the original program of The Next BIG Thing.

The code is translated to Python, one piece at a time, the first time that it runs. Only the
instructions that the program uses are known. play.py builds the game on it.
"""

import math
import re
import struct
import zlib

import lift


class MachineError(Exception):
    """Something that the machine cannot run."""


class Endless(Exception):
    """The original goes round in circles: a real player would see the game freeze."""


def signed(value, size=4):
    """A number of some bytes read as a signed one."""
    top = 1 << 8 * size - 1
    return (value & (top << 1) - 1 ^ top) - top


def divide(value, other):
    """The quotient and the remainder of a signed division, as the processor gives them: towards zero."""
    quotient = abs(value) // abs(other) * (1 if (value < 0) == (other < 0) else -1)
    return quotient & 0xFFFFFFFF, value - quotient * other & 0xFFFFFFFF


def quotient(value, other):
    """A division of the FPU: by zero it gives something infinite, or that is not a number, and the program goes on."""
    if other:
        return value / other
    return math.copysign(math.inf, value) * math.copysign(1, other) if value else math.nan


def whole(value, size):
    """A number with a point as a whole one. What does not fit, or is not a number, becomes the lowest one."""
    lowest = -1 << 8 * size - 1
    return int(value) if lowest <= value < -lowest else lowest


def order(value, other):
    """The bits of a comparison of the FPU: lower, the same, and all of them for what is not a number."""
    return (value < other) << 8 | (value == other) << 14 | (value != value or other != other) * 0x4500


def split(operands):
    """The operands of an instruction: a comma inside brackets does not divide them."""
    return re.split(r",(?![^\[]*\])", operands) if operands else []


class Machine:
    """Runs the functions of the original program, on a copy of its memory.

    call(address, arguments) runs a function until it returns. replace(address, function) runs a function
    of Python in the place of one of the program: what the engine draws, plays or reads from the disk.
    """

    # Where the memory starts, the top of the stack, where the memory that the program asks for starts, the end.
    BASE, STACK, HEAP, END = 0x400000, 0x2100000, 0x2100000, 0x2400000
    STOP = 0xFFFFFFF0       # the address where the first function returns: the machine stops there
    PAGE = 0x1000           # the snapshots are made of pieces of this size

    def __init__(self, program):
        self.program = program
        self.memory = bytearray(self.END - self.BASE)
        for name, address, _, offset, size in program.executable.sections:
            if name != ".rsrc":
                place = address - self.BASE
                self.memory[place:place + size] = program.executable.data[offset:offset + size]
        self.first = bytes(self.memory)         # the memory before anything runs: snapshots hold what differs from it
        self.words = memoryview(self.memory).cast("I")
        self.registers = [0, 0, 0, 0, self.STACK - 64, self.STACK - 64, 0, 0]    # eax ecx edx ebx esp ebp esi edi
        self.floats = []        # the registers of the FPU, the top one last
        self.blocks = {}        # {address: the function of Python that runs the code from there to the next jump}
        self.heap = self.HEAP
        # The addresses to keep an eye on, and the ones of them that the code has read since the set was emptied.
        self.watched, self.seen = frozenset(), set()
        self.scope = {"M": self.memory, "W": self.words, "F": self.floats, "S": self.seen, "read": self.read,
                      "write": self.write, "single": self.single, "double": self.double,
                      "write_float": self.write_float, "divide": divide, "signed": signed, "quotient": quotient,
                      "whole": whole, "order": order}

    # ----- memory

    def read(self, address, size=4):
        place = address - self.BASE
        if not 0 <= place <= len(self.memory) - size:
            raise MachineError("reads %X, outside the memory" % address)
        return int.from_bytes(self.memory[place:place + size], "little")

    def write(self, address, value, size=4):
        place = address - self.BASE
        if not 0 <= place <= len(self.memory) - size:
            raise MachineError("writes %X, outside the memory" % address)
        self.memory[place:place + size] = (value & (1 << 8 * size) - 1).to_bytes(size, "little")

    def single(self, address):
        return struct.unpack_from("<f", self.memory, address - self.BASE)[0]

    def double(self, address):
        return struct.unpack_from("<d", self.memory, address - self.BASE)[0]

    def write_float(self, address, value, size):
        struct.pack_into("<f" if size == 4 else "<d", self.memory, address - self.BASE, value)

    def text_at(self, address, wide=True):
        """The string at an address."""
        place, step = address - self.BASE, 2 if wide else 1
        end = place
        while any(self.memory[end:end + step]):
            end += step
        return self.memory[place:end].decode("utf-16-le" if wide else "cp1252")

    # ----- running

    def check_progress(self):
        """Called now and then while the code runs: a chance to stop what goes on for ever."""

    def argument(self, number, size=4):
        """An argument of the function that has just been called, counted from 0.

        The bytes above the size of a smaller argument can hold anything.
        """
        return self.words[(self.registers[4] - self.BASE >> 2) + 1 + number] & (1 << 8 * size) - 1

    def replace(self, address, function, size=0):
        """Run a function of Python in place of the one at an address, which takes some bytes off the stack."""
        def block(registers):
            result = function()
            back = self.words[registers[4] - self.BASE >> 2]
            registers[4] += 4 + size
            if result is not None:
                registers[0] = result & 0xFFFFFFFF
            return back
        self.blocks[address] = block

    def native(self, address):
        """The original code at an address up to its first jump, also when something is in its place."""
        return Translator(self, address).translate()

    def tell(self, address, function):
        """Call a function of Python every time that the one at an address is called, then run it as usual."""
        native = self.native(address)

        def block(registers):
            function()
            return native(registers)
        self.blocks[address] = block

    def call(self, address, *arguments, this=0):
        """Run a function until it returns, and give back what it leaves in eax."""
        registers = self.registers
        saved = registers[:]
        for value in reversed(arguments):
            registers[4] -= 4
            self.words[registers[4] - self.BASE >> 2] = value & 0xFFFFFFFF
        registers[4] -= 4
        self.words[registers[4] - self.BASE >> 2] = self.STOP
        registers[1] = this
        self.run(address)
        result = registers[0]
        registers[:] = saved
        return result

    def run(self, address):
        """Run the code from an address until the first function returns."""
        registers, blocks, count = self.registers, self.blocks, 0
        try:
            while address != self.STOP:
                count += 1
                if not count & 0xFFFF:
                    self.check_progress()
                block = blocks.get(address)
                if block is None:
                    block = blocks[address] = Translator(self, address).translate()
                address = block(registers)
        except (MachineError, IndexError, struct.error, ZeroDivisionError) as error:
            if " in the code at " in str(error):
                raise
            raise MachineError("%s, in the code at %X" % (error, address))

    # ----- going back in time

    def snapshot(self):
        """Everything that the machine holds now. Take it from a function that replaces one of the program."""
        places = [place for place in range(0, len(self.memory), self.PAGE)
                  if self.memory[place:place + self.PAGE] != self.first[place:place + self.PAGE]]
        pages = zlib.compress(b"".join(self.memory[place:place + self.PAGE] for place in places), 1)
        return places, pages, self.registers[:], self.floats[:], self.heap

    def restore(self, snapshot):
        """Put back what a snapshot holds."""
        places, pages, self.registers[:], self.floats[:], self.heap = snapshot
        self.memory[:], pages = self.first, zlib.decompress(pages)
        for number, place in enumerate(places):
            self.memory[place:place + self.PAGE] = pages[number * self.PAGE:(number + 1) * self.PAGE]

    def resume(self, size):
        """Go on after restore(), as if the function that took the snapshot returned.

        "size" is how many bytes of arguments that function takes off the stack.
        """
        back = self.words[self.registers[4] - self.BASE >> 2]
        self.registers[4] += 4 + size
        self.run(back)


class Translator:
    """Turns the instructions from an address to the first jump into a function of Python."""

    NAMES = ("eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi")
    # The conditions after a comparison of a with b, signed (s) or not, and after an operation with the result r.
    AFTER_COMPARE = {"e": "a == b", "ne": "a != b", "b": "a < b", "ae": "a >= b", "be": "a <= b", "a": "a > b",
                     "l": "sa < sb", "ge": "sa >= sb", "le": "sa <= sb", "g": "sa > sb",
                     "s": "(a - b) & top", "ns": "not (a - b) & top"}
    AFTER_RESULT = {"e": "not r", "ne": "r", "b": "False", "ae": "True", "be": "not r", "a": "r",
                    "l": "r & top", "ge": "not r & top", "le": "not r or r & top", "g": "r and not r & top",
                    "s": "r & top", "ns": "not r & top",
                    "p": "bin(r & 255).count('1') % 2 == 0", "np": "bin(r & 255).count('1') % 2"}

    def __init__(self, machine, start):
        self.machine, self.program, self.start = machine, machine.program, start
        self.lines = []
        self.flags = None       # ("compare" or "result", size) of the last instruction that sets them
        self.seen = set()       # the watched addresses that this code always reads

    def translate(self):
        """Return the function: it takes the registers, changes them and returns the next address."""
        address = self.start
        instructions = self.program.instructions
        end = None
        while end is None:
            if address not in instructions:
                raise MachineError("no code at %X" % address)
            mnemonic, operands = instructions[address]
            following = self.program.next_address(address)
            try:
                end = self.instruction(mnemonic, [lift.parse_operand(one) for one in split(operands)], following)
            except KeyError:
                end = False
            if end is False:
                raise MachineError("%X: %s %s is not known" % (address, mnemonic, operands))
            address = following
        scope = self.machine.scope
        if self.seen:
            scope["S%X" % self.start] = tuple(self.seen)
            self.lines.append("S.update(S%X)" % self.start)
        names = ", ".join(self.NAMES)
        code = "def block(R):\n %s = R\n %s\n R[:] = (%s)\n return %s\n" % (names, "\n ".join(self.lines), names, end)
        exec(compile(code, "%X" % self.start, "exec"), scope)
        return scope["block"]

    # ----- operands

    def address(self, operand):
        """The address of a memory operand, and whether it is known to be a multiple of four."""
        _, _, segment, base, index, scale, displacement = operand
        if segment == "fs":
            raise KeyError(segment)
        parts = [one for one in (base, "%s * %d" % (index, scale) if index and scale > 1 else index) if one]
        if not parts:
            return str(displacement & 0xFFFFFFFF), displacement % 4 == 0
        text = " + ".join(parts + ["%d" % displacement])
        if parts in (["ebp"], ["esp"]):
            return text, displacement % 4 == 0
        return "(%s & 0xFFFFFFFF)" % text, False

    def value(self, operand, size=4):
        """An operand as an expression without sign."""
        kind = operand[0]
        if kind == "imm":
            return str(operand[1] & (1 << 8 * size) - 1)
        if kind == "reg":
            _, name, size, written = operand
            if size == 4:
                return name
            if size == 2:
                return "(%s & 0xFFFF)" % name
            return "(%s >> 8 & 0xFF)" % name if written[1] == "h" else "(%s & 0xFF)" % name
        if operand[2] == "fs":
            return "0"
        size = operand[1] or size
        address, aligned = self.address(operand)
        if operand[6] & 0xFFFFFFFF in self.machine.watched:
            if operand[3] or operand[4]:
                self.lines.append("S.add(%s)" % address)
            else:
                self.seen.add(operand[6] & 0xFFFFFFFF)
        if aligned and size == 4:
            return "W[%s - %d >> 2]" % (address, Machine.BASE)
        return "read(%s, %d)" % (address, size)

    def store(self, operand, text, size=4):
        """Put an expression, already cut to the size of the operand, in a register or in memory."""
        if operand[0] == "reg":
            _, name, size, written = operand
            if size == 4:
                self.lines.append("%s = %s" % (name, text))
            elif size == 2:
                self.lines.append("%s = %s & 0xFFFF0000 | %s" % (name, name, text))
            elif written[1] == "h":
                self.lines.append("%s = %s & 0xFFFF00FF | (%s) << 8" % (name, name, text))
            else:
                self.lines.append("%s = %s & 0xFFFFFF00 | %s" % (name, name, text))
            return
        if operand[2] == "fs":
            return
        size = operand[1] or size
        address, aligned = self.address(operand)
        if aligned and size == 4:
            self.lines.append("W[%s - %d >> 2] = %s" % (address, Machine.BASE, text))
        else:
            self.lines.append("write(%s, %s, %d)" % (address, text, size))

    def push(self, text):
        self.lines += ["t = %s" % text, "esp -= 4", "W[esp - %d >> 2] = t" % Machine.BASE]

    def float_value(self, operand):
        """A memory operand of the FPU as an expression."""
        if operand[0] == "st":
            return "F[%d]" % (-1 - operand[1])
        return "%s(%s)" % ("single" if operand[1] == 4 else "double", self.address(operand)[0])

    # ----- flags

    def condition(self, name):
        name = {"z": "e", "nz": "ne", "c": "b", "nc": "ae", "nae": "b", "nb": "ae", "na": "be", "nbe": "a",
                "nge": "l", "nl": "ge", "ng": "le", "nle": "g", "pe": "p", "po": "np"}.get(name, name)
        kind, size = self.flags or ("", 0)
        if not kind:
            raise KeyError("flags")
        text = (self.AFTER_COMPARE if kind == "compare" else self.AFTER_RESULT)[name]
        text = text.replace("sa", "signed(a, %d)" % size).replace("sb", "signed(b, %d)" % size)
        return text.replace("top", str(1 << 8 * size - 1))

    def carry(self):
        """The carry of the last operation."""
        return "(a < b)" if self.flags and self.flags[0] == "compare" else "0"

    # ----- instructions

    def instruction(self, mnemonic, operands, following):
        """Translate one instruction. Return the next address, as text, when it ends the block, False when unknown."""
        lines = self.lines
        size = next((one[1] if one[0] == "mem" else one[2] for one in operands if one[0] in ("mem", "reg")
                     and (one[1] if one[0] == "mem" else one[2])), 4)
        mask = (1 << 8 * size) - 1
        if mnemonic == "mov":
            self.store(operands[0], self.value(operands[1], size), size)
        elif mnemonic == "push":
            self.push(self.value(operands[0]))
        elif mnemonic == "pop":
            lines.append("t = W[esp - %d >> 2]; esp += 4" % Machine.BASE)
            self.store(operands[0], "t")
        elif mnemonic == "lea":
            lines.append("%s = %s & 0xFFFFFFFF" % (operands[0][1], self.address(operands[1])[0]))
        elif mnemonic == "movzx":
            self.store(operands[0], self.value(operands[1]))
        elif mnemonic == "movsx":
            source = operands[1][1] if operands[1][0] == "mem" else operands[1][2]
            wide = (1 << 8 * operands[0][2]) - 1
            self.store(operands[0], "signed(%s, %d) & %d" % (self.value(operands[1]), source, wide))
        elif mnemonic in ("add", "and", "or", "xor", "adc"):
            sign = {"add": "+", "adc": "+", "and": "&", "or": "|", "xor": "^"}[mnemonic]
            more = " + %s" % self.carry() if mnemonic == "adc" else ""
            lines.append("r = (%s %s %s%s) & %d" % (
                self.value(operands[0], size), sign, self.value(operands[1], size), more, mask))
            self.store(operands[0], "r", size)
            self.flags = ("result", size)
        elif mnemonic in ("sub", "cmp", "sbb"):
            more = " + %s" % self.carry() if mnemonic == "sbb" else ""
            lines.append("a, b = %s, %s%s" % (self.value(operands[0], size), self.value(operands[1], size), more))
            if mnemonic != "cmp":
                self.store(operands[0], "a - b & %d" % mask, size)
            self.flags = ("compare", size)
        elif mnemonic == "test":
            lines.append("r = %s & %s" % (self.value(operands[0], size), self.value(operands[1], size)))
            self.flags = ("result", size)
        elif mnemonic in ("inc", "dec"):
            lines.append("r = %s %s 1 & %d" % (self.value(operands[0], size), "+" if mnemonic == "inc" else "-", mask))
            self.store(operands[0], "r", size)
            self.flags = ("result", size)
        elif mnemonic == "neg":
            lines.append("a, b = 0, %s" % self.value(operands[0], size))
            self.store(operands[0], "-b & %d" % mask, size)
            self.flags = ("compare", size)
        elif mnemonic == "not":
            self.store(operands[0], "%s ^ %d" % (self.value(operands[0], size), mask), size)
        elif mnemonic == "imul" and len(operands) > 1:
            lines.append("%s = %s * %s & 0xFFFFFFFF" % (
                operands[0][1], self.value(operands[-2]), self.value(operands[-1])))
        elif mnemonic == "cdq":
            lines.append("edx = 0xFFFFFFFF if eax & 0x80000000 else 0")
        elif mnemonic == "idiv":
            lines.append("eax, edx = divide(signed(edx << 32 | eax, 8), signed(%s))" % self.value(operands[-1]))
        elif mnemonic == "div":
            lines.append("t = %s; r = edx << 32 | eax" % self.value(operands[-1]))
            lines.append("eax, edx = r // t & 0xFFFFFFFF, r % t")
        elif mnemonic in ("shl", "shr", "sar"):
            count = "(%s & 31)" % self.value(operands[1])
            source = self.value(operands[0], size)
            if mnemonic == "sar":
                source = "signed(%s, %d)" % (source, size)
            lines.append("r = %s %s %s & %d" % (source, "<<" if mnemonic == "shl" else ">>", count, mask))
            self.store(operands[0], "r", size)
            self.flags = ("result", size)
        elif mnemonic == "xchg":
            lines.append("t, r = %s, %s" % (self.value(operands[0], size), self.value(operands[1], size)))
            self.store(operands[0], "r", size)
            self.store(operands[1], "t", size)
        elif mnemonic in ("rep movs", "movs"):
            count = "ecx" if mnemonic.startswith("rep") else "1"
            lines.append("t = %s * %d" % (count, size))
            lines.append("M[edi - %d:edi - %d + t] = M[esi - %d:esi - %d + t]" % ((Machine.BASE,) * 4))
            lines.append("esi += t; edi += t" + ("; ecx = 0" if count == "ecx" else ""))
        elif mnemonic == "rep stos":
            lines.append("t = ecx * %d; M[edi - %d:edi - %d + t] = (eax & %d).to_bytes(%d, 'little') * ecx" % (
                size, Machine.BASE, Machine.BASE, mask, size))
            lines.append("edi += t; ecx = 0")
        elif mnemonic.startswith("set"):
            self.store(operands[0], "(1 if %s else 0)" % self.condition(mnemonic[3:]), 1)
        elif mnemonic == "nop":
            pass
        elif mnemonic == "leave":
            lines.append("esp = ebp; ebp = W[esp - %d >> 2]; esp += 4" % Machine.BASE)
        elif mnemonic == "ret":
            lines.append("t = W[esp - %d >> 2]; esp += %d" % (Machine.BASE, 4 + (operands[0][1] if operands else 0)))
            return "t"
        elif mnemonic == "jmp":
            return self.target(operands[0])
        elif mnemonic == "call":
            lines.append("t = %s" % self.target(operands[0]))
            lines.append("esp -= 4; W[esp - %d >> 2] = %d" % (Machine.BASE, following))
            return "t"
        elif mnemonic[0] == "j":
            return "%d if %s else %d" % (operands[0][1], self.condition(mnemonic[1:]), following)
        elif mnemonic[0] == "f":
            return self.float_instruction(mnemonic, operands)
        else:
            return False
        return None

    def target(self, operand):
        """Where a jump or a call goes. A function of a library stands for the place that holds its address."""
        if operand[0] == "mem" and not operand[3] and not operand[4] and operand[6] in self.program.imports:
            return str(operand[6])
        return self.value(operand)

    def float_instruction(self, mnemonic, operands):
        """Translate an instruction of the FPU, whose registers are the list F, the top one last."""
        lines = self.lines
        operand = operands[0] if operands else None
        if mnemonic in ("fld1", "fldz"):
            lines.append("F.append(%s)" % ("1.0" if mnemonic == "fld1" else "0.0"))
        elif mnemonic == "fld":
            lines.append("F.append(%s)" % self.float_value(operand))
        elif mnemonic == "fild":
            lines.append("F.append(float(signed(%s, %d)))" % (self.value(operand), operand[1]))
        elif mnemonic in ("fst", "fstp") and operand[0] == "mem":
            lines.append("write_float(%s, F[-1], %d)" % (self.address(operand)[0], operand[1]))
        elif mnemonic in ("fst", "fstp"):
            lines.append("F[%d] = F[-1]" % (-1 - operand[1]))
        elif mnemonic in ("fistp", "fisttp"):
            self.store(operand, "whole(F[-1], %d) & %d" % (operand[1], (1 << 8 * operand[1]) - 1), operand[1])
        elif mnemonic in ("fchs", "fabs", "fsqrt"):
            lines.append("F[-1] = %s" % {"fchs": "-F[-1]", "fabs": "abs(F[-1])", "fsqrt": "F[-1] ** 0.5"}[mnemonic])
        elif mnemonic == "fxch":
            other = -1 - (operand[1] if operand else 1)
            lines.append("F[-1], F[%d] = F[%d], F[-1]" % (other, other))
        elif mnemonic in ("fldcw", "wait"):
            pass
        elif mnemonic == "fnstcw":
            self.store(operand, "639", 2)
        elif mnemonic in ("fcom", "fcomp", "fcompp", "fucom", "fucomp", "fucompp"):
            other = self.float_value(operand) if operand else "F[-2]"
            lines.append("s = order(F[-1], %s)" % other)
        elif mnemonic == "fnstsw":
            lines.append("eax = eax & 0xFFFF0000 | s")
        else:
            match = re.fullmatch(r"f(i?)(add|subr?|mul|divr?)(p?)", mnemonic)
            if not match:
                return False
            is_whole, name, pops = match.groups()
            if pops:
                place, other = "F[%d]" % (-1 - (operand[1] if operand else 1)), "F[-1]"
            else:
                other = ("float(signed(%s, %d))" % (self.value(operand), operand[1]) if is_whole
                         else self.float_value(operands[-1]))
                place = "F[%d]" % (-1 - operands[0][1]) if len(operands) > 1 else "F[-1]"
            left, right = (other, place) if name.endswith("r") else (place, other)
            what = {"add": "%s + %s", "sub": "%s - %s", "mul": "%s * %s", "div": "quotient(%s, %s)"}[name.rstrip("r")]
            lines.append("%s = %s" % (place, what % (left, right)))
            if pops:
                lines.append("F.pop()")
            return None
        if mnemonic in ("fstp", "fistp", "fisttp") or re.fullmatch(r"fu?comp", mnemonic):
            lines.append("F.pop()")
        elif mnemonic in ("fcompp", "fucompp"):
            lines.append("F.pop(); F.pop()")
        return None
