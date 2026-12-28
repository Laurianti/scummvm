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

"""Write C++-like drafts of the functions of the original program of The Next BIG Thing.

The original program was built without optimizations, so every C++ statement left a regular
trace in the machine code. This tool reads the disassembly made by dumpbin, rebuilds the
expressions and the control flow of a function, and writes a draft that a person can turn
into engine code. The drafts are a reverse engineering aid: they are not meant to be compiled.

    python lift.py scenes                 list the scenes found in the program
    python lift.py scene A01 -o a01.cpp   draft of every function of a room ("A00": the code of chapter 1)
    python lift.py scene all              one draft for each room and each chapter, in the folder out
    python lift.py func 401000 401050     draft of single functions, by address
    python lift.py names                  the saved variables, with their original names
    python lift.py rooms                  what every object of every room does, and its function
    python lift.py api                    engine and library functions that the game code calls
    python lift.py stats                  how much of the game code is understood

Names of functions and variables come from symbols.txt, which is meant to grow by hand.
"""

import argparse
import bisect
import collections
import glob
import os
import re
import struct
import subprocess
import sys

import files


TOOL_FOLDER = os.path.dirname(os.path.abspath(__file__))
CACHE_FOLDER = os.path.join(TOOL_FOLDER, 'cache')
DEFAULT_GAME_FOLDER = r'C:\GOG Games\The Next BIG Thing'

# The code before this address is the engine; the game code, which calls it, comes after.
GAME_CODE_START = 0x41A000

REGISTERS = ('eax', 'ecx', 'edx', 'ebx', 'esi', 'edi', 'ebp', 'esp')
# The 32-bit register that each smaller register is a part of.
PARTIAL_REGISTERS = {'al': 'eax', 'ah': 'eax', 'ax': 'eax', 'cl': 'ecx', 'ch': 'ecx', 'cx': 'ecx',
                     'dl': 'edx', 'dh': 'edx', 'dx': 'edx', 'bl': 'ebx', 'bh': 'ebx', 'bx': 'ebx',
                     'si': 'esi', 'di': 'edi', 'bp': 'ebp', 'sp': 'esp'}
OPERAND_SIZES = {'byte': 1, 'word': 2, 'dword': 4, 'qword': 8, 'tbyte': 10}
# A draft reads the memory at a computed address with B(...), W(...), D(...): the letter tells the size in bytes.
ACCESS_NAMES = {0: 'P', 1: 'B', 2: 'W', 4: 'D', 8: 'Q', 10: 'T'}
# The actions of the player on an object, by their number in RESOURCE.TAB.

REGISTER_RE = re.compile(r'\b(e?[abcd]x|[abcd][lh]|e?[sd]i)\b')
CODE_ADDRESS_RE = re.compile(r'[0-9A-F]{8}')
IMPORT_JUMP_RE = re.compile(r'dword ptr ds:\[0?([0-9A-F]+)h\]')
LISTING_LINE_RE = re.compile(r'  ([0-9A-F]{8}): (\S.*)')
# The size of the objects of PS_GFXLib.dll that the scenes keep in arrays.
OBJECT_SIZES = {'CPSAnim': 48, 'CPSLayer': 948}

POINTER_SET_RE = re.compile(r'dword ptr ds:\[([0-9A-F]+)h\],([0-9A-F]+)h')
FAR_LOCAL_RE = re.compile(r'\[ebp\+(FF[0-9A-F]{6})h\]')

# While a draft is built, control characters mark places in its text. None of them is left in the output.
CALL_TOKEN_RE = re.compile('\x01(\\d+)\x02')      # stands for the result of a call, see the class Call
UNKNOWN = '\x03'                                   # counts as one place that the tool does not understand
CALL_MARK_RE = re.compile('\x04(\\d+)\x05')       # where a call of the original is written, to check that none is lost
STATEMENT_MARK_RE = re.compile('\x06(\\d+)\x07')  # the same for the statements, at the end of each one


def registers_in(text):
    """The 32-bit registers that a piece of a listing names, whole or in part."""
    return {name if name in REGISTERS else PARTIAL_REGISTERS[name] for name in REGISTER_RE.findall(text)}


def parse_number(text):
    """A number as the listing writes it: hexadecimal, with or without the final h."""
    return int(text[:-1], 16) if text.endswith('h') else int(text, 16)


def direct_target(operands):
    """The address that a jump or a call names; None when it goes through a register or the memory."""
    return int(operands, 16) if CODE_ADDRESS_RE.fullmatch(operands) else None


def parse_address(text):
    """Split the inside of [...] into (base register, index register, scale, displacement)."""
    base = index = None
    scale = 1
    displacement = 0
    for sign, term in re.findall(r'([+-]?)([^+-]+)', text):
        term = term.strip()
        name, _, factor = term.partition('*')
        if name in REGISTERS:
            if factor:
                index, scale = name, int(factor)
            elif base is None:
                base = name
            else:
                index = name
        else:
            value = parse_number(term)
            if value >= 0x80000000:
                value -= 1 << 32
            displacement += -value if sign == '-' else value
    return base, index, scale, displacement


def parse_operand(text):
    """One operand of an instruction as a tuple that starts with its kind:

    ('reg', 32-bit register, size in bytes, name as written)
    ('mem', size in bytes or 0, segment or None, base register, index register, scale, displacement)
    ('imm', value)
    ('st', position on the FPU stack)
    ('raw', text) for anything else
    """
    text = text.strip()
    if text in REGISTERS:
        return ('reg', text, 4, text)
    if text in PARTIAL_REGISTERS:
        return ('reg', PARTIAL_REGISTERS[text], 2 if text[-1] in 'xip' else 1, text)
    match = re.fullmatch(r'(?:(byte|word|dword|qword|tbyte) ptr )?(?:([c-gs]s):)?\[([^\]]+)\]', text)
    if match:
        return ('mem', OPERAND_SIZES.get(match.group(1), 0), match.group(2)) + parse_address(match.group(3))
    if re.fullmatch(r'[0-9A-F]+h', text) or re.fullmatch(r'[0-9]', text) or CODE_ADDRESS_RE.fullmatch(text):
        return ('imm', parse_number(text))
    match = re.fullmatch(r'st\((\d)\)', text)
    if match:
        return ('st', int(match.group(1)))
    if text == 'st':
        return ('st', 0)
    return ('raw', text)


# ---------------------------------------------------------------------------------------
# The program file


class Executable:
    """The program file: its sections, and what they hold at a virtual address."""

    def __init__(self, path):
        data = self.data = open(path, 'rb').read()
        # the PE header gives the image base, and the place and the number of the section headers
        header = struct.unpack_from('<I', data, 0x3C)[0]
        self.image_base = struct.unpack_from('<I', data, header + 52)[0]
        offset = header + 24 + struct.unpack_from('<H', data, header + 20)[0]
        # (name, first address, size, offset in the file, size in the file)
        self.sections = []
        for _ in range(struct.unpack_from('<H', data, header + 6)[0]):
            name = data[offset:offset + 8].rstrip(b'\0').decode('latin1')
            virtual_size, address, file_size, file_offset = struct.unpack_from('<4I', data, offset + 8)
            self.sections.append((name, self.image_base + address, max(virtual_size, file_size),
                                  file_offset, file_size))
            offset += 40

    def section_at(self, address):
        """The section that holds an address, or None."""
        for section in self.sections:
            _, start, size, _, _ = section
            if start <= address < start + size:
                return section
        return None

    def section_range(self, name):
        """The first address of a section and the first address after it."""
        _, start, size, _, _ = next(section for section in self.sections if section[0] == name)
        return start, start + size

    def read(self, address, size):
        """The bytes at an address, with zeros for what the file does not hold; None outside the sections."""
        section = self.section_at(address)
        if not section:
            return None
        _, start, _, file_offset, file_size = section
        offset = address - start
        if offset < file_size:
            data = self.data[file_offset + offset:file_offset + min(offset + size, file_size)]
        else:
            data = b''
        return data + bytes(size - len(data))

    def read_value(self, struct_format, address):
        """One value at an address, read with a format of struct; None outside the sections."""
        data = self.read(address, struct.calcsize(struct_format))
        return struct.unpack(struct_format, data)[0] if data else None

    def read_byte(self, address):
        """The byte at an address, or None outside the sections."""
        return self.read_value('<B', address)

    def read_uint32(self, address):
        """The 32-bit number at an address, or None outside the sections."""
        return self.read_value('<I', address)

    def read_string(self, address):
        """The text at an address as a C++ literal, wide or not; None when it does not look like text."""
        data = self.read(address, 400)
        if not data:
            return None
        wide = []
        for i in range(0, len(data) - 1, 2):
            code = data[i] | data[i + 1] << 8
            if code == 0:
                break
            if not 32 <= code < 0x250:
                wide = None
                break
            wide.append(chr(code))
        if wide and len(wide) >= 2:
            return 'L"%s"' % ''.join(wide).replace('\\', '\\\\').replace('"', '\\"')
        text = data.split(b'\0')[0]
        if len(text) >= 3 and all(32 <= byte < 127 for byte in text):
            return '"%s"' % text.decode('latin1').replace('\\', '\\\\').replace('"', '\\"')
        return None


def find_tool(name):
    """The path of a tool of Visual Studio, from its newest version; None when it is not installed."""
    for root in (r'C:\Program Files', r'C:\Program Files (x86)'):
        found = sorted(glob.glob(root + r'\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\x64\\' + name))
        if found:
            return found[-1]
    return None


def near_local(match):
    """[ebp+FFFFFF4Ch], as the listing writes a local variable far from ebp, in the usual form: [ebp-0B4h]."""
    digits = '%X' % ((1 << 32) - int(match.group(1), 16))
    return '[ebp-%s%sh]' % ('0' if digits[0] > '9' else '', digits)


def parse_listing(text, instructions):
    """Add the instructions of a dumpbin listing to a dict: {address: (mnemonic, operands)}.

    A prefix such as rep is part of the mnemonic; the operands are kept as text."""
    for line in text.split('\n'):
        match = LISTING_LINE_RE.match(line)
        if not match:
            continue
        parts = match.group(2).rstrip().split(None, 1)
        mnemonic = parts[0]
        operands = FAR_LOCAL_RE.sub(near_local, parts[1].strip()) if len(parts) > 1 else ''
        if mnemonic in ('rep', 'repe', 'repne', 'lock') and operands:
            more = operands.split(None, 1)
            mnemonic += ' ' + more[0]
            operands = more[1].strip() if len(more) > 1 else ''
        instructions[int(match.group(1), 16)] = (mnemonic, operands)


def run_dumpbin(dumpbin, exe, *options):
    """What dumpbin prints about the program with the given options."""
    return subprocess.run([dumpbin, '/nologo'] + list(options) + [exe], capture_output=True,
                          text=True, errors='replace').stdout


def load_listing(exe, dumpbin, executable):
    """The whole disassembly: {address: (mnemonic, operands)}.

    dumpbin reads the code from start to end, so a table of addresses in the middle of the code
    makes it lose the start of the next function: those functions are read again from their own
    start. Both listings are kept in the cache folder. The second one, fixes.asm, has a line
    "; range START END" before the listing of each range."""
    os.makedirs(CACHE_FOLDER, exist_ok=True)
    path = os.path.join(CACHE_FOLDER, 'code.asm')
    if not os.path.exists(path):
        open(path, 'w', encoding='latin1').write(run_dumpbin(dumpbin, exe, '/disasm:nobytes'))
    instructions = {}
    parse_listing(open(path, encoding='latin1').read(), instructions)
    fixes_path = os.path.join(CACHE_FOLDER, 'fixes.asm')
    if os.path.exists(fixes_path):
        apply_fixes(open(fixes_path, encoding='latin1').read(), instructions)
        return instructions
    code_start, code_end = executable.section_range('.text')
    fixes = []
    # a function that is read again may name others that are missing: a few rounds
    for _ in range(6):
        # what the code calls, or keeps as a pointer, should be the start of a function
        targets = set()
        for mnemonic, operands in instructions.values():
            if mnemonic == 'call' and CODE_ADDRESS_RE.fullmatch(operands):
                targets.add(int(operands, 16))
            elif mnemonic in ('mov', 'push'):
                match = re.search(r'(?:^|,)([0-9A-F]{6,8})h$', operands)
                if match and code_start <= int(match.group(1), 16) < code_end:
                    targets.add(int(match.group(1), 16))
        missing = sorted(target for target in targets
                         if code_start <= target < code_end and target not in instructions)
        if not missing:
            break
        known_starts = sorted(address for address, instruction in instructions.items()
                              if instruction == ('push', 'ebp'))
        fixed = 0
        for target in missing:
            # read up to the next function that is known, 0x6000 bytes at most
            index = bisect.bisect_right(known_starts, target)
            end = min(known_starts[index] if index < len(known_starts) else code_end, target + 0x6000)
            listing = run_dumpbin(dumpbin, exe, '/disasm:nobytes', '/range:0x%X,0x%X' % (target, end - 1))
            found = {}
            parse_listing(listing, found)
            if found.get(target) != ('push', 'ebp'):
                continue
            fixes.append('; range %X %X\n%s' % (target, end, listing))
            apply_fixes(fixes[-1], instructions)
            fixed += 1
        if not fixed:
            break
    open(fixes_path, 'w', encoding='latin1').write('\n'.join(fixes))
    return instructions


def apply_fixes(text, instructions):
    """Replace the instructions of every range of fixes.asm with the listing that follows its "; range" line."""
    for piece in re.split(r'(?m)^; range ', text):
        match = re.match(r'([0-9A-F]+) ([0-9A-F]+)\n', piece)
        if not match:
            continue
        start, end = int(match.group(1), 16), int(match.group(2), 16)
        for address in [address for address in instructions if start <= address < end]:
            del instructions[address]
        parse_listing(piece, instructions)


class Import:
    """A function that the program imports from a DLL.

    Its name, whether it is a method and the class that owns it come from its decorated C++
    name. The number of its arguments comes from the same name as undname explains it, when
    that is available."""

    def __init__(self, decorated):
        self.decorated = decorated
        self.name = decorated
        self.is_method = False
        self.owner = None
        self.argument_count = None
        match = re.match(r'\?\?([01])(\w+?)@@', decorated)
        if match:
            # a constructor or a destructor
            class_name = self.owner = match.group(2)
            self.name = class_name if match.group(1) == '0' else '~' + class_name
            self.is_method = True
        else:
            match = re.match(r'\?(\w+?)@(\w+?)@@(\w)', decorated)
            if match:
                # a member of a class: these letters mark the ones that are not static
                self.name, self.owner = match.group(1), match.group(2)
                self.is_method = match.group(3) in 'AEIMQU'
            elif re.match(r'\?(\w+?)@@Y', decorated):
                self.name = re.match(r'\?(\w+?)@@Y', decorated).group(1)

    def read_signature(self, undecorated):
        """Take the calling convention and the number of arguments from the name as undname explains it."""
        self.is_method = '__thiscall' in undecorated
        match = re.search(r'\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*(const)?$', undecorated)
        if match:
            arguments = match.group(1).strip()
            self.argument_count = 0 if arguments in ('', 'void') else arguments.count(',') + 1


def load_imports(exe, dumpbin, undname):
    """The imported functions: {address of the pointer that the program calls them through: Import}."""
    path = os.path.join(CACHE_FOLDER, 'imports.txt')
    if not os.path.exists(path):
        open(path, 'w', encoding='latin1').write(run_dumpbin(dumpbin, exe, '/imports'))
    imports = {}
    table = None
    for line in open(path, encoding='latin1'):
        match = re.match(r'\s+([0-9A-F]+) Import Address Table', line)
        if match:
            table, count = int(match.group(1), 16), 0
            continue
        match = re.match(r'\s+([0-9A-F]+) +(\S+)\s*$', line)
        if match and table is not None:
            imports[table + 4 * count] = Import(match.group(2))
            count += 1
    names_path = os.path.join(CACHE_FOLDER, 'imports_names.txt')
    if not os.path.exists(names_path) and undname:
        decorated = [entry.decorated for entry in imports.values() if entry.decorated.startswith('?')]
        text = ''
        for first in range(0, len(decorated), 30):
            text += subprocess.run([undname] + decorated[first:first + 30], capture_output=True, text=True).stdout
        open(names_path, 'w', encoding='latin1').write(text)
    if os.path.exists(names_path):
        undecorated = dict(re.findall(r'Undecoration of :- "(.+?)"\s+is :- "(.+?)"',
                                      open(names_path, encoding='latin1').read()))
        for entry in imports.values():
            if entry.decorated in undecorated:
                entry.read_signature(undecorated[entry.decorated])
    return imports


class Structure:
    """An object of the original program, as symbols.txt describes it.

    fields is {offset: (name, how many, size of one, type)}: how many is None when the field
    is not an array, and type is the name of another structure, or None."""

    def __init__(self, size):
        self.size = size
        self.fields = {}


class Symbols:
    """What symbols.txt says about the program; the start of that file explains how to write it.

    names        {address: name}
    variables    {address or name of a saved variable: (name, how many or None, size or None, type or None)}
    pointers     {name of a variable: the type of the object that it points to}
    parameters   {address of a function, or of a pointer to one: [(type or None, name)]}
    results      {address of a function: the type of the object that its result points to}
    structures   {type: Structure}
    flags        {variable of the story: its name}, for tables.py
    in_arrays    {array of the story: [(first index, last index)]}, the ones that have no name"""

    NAME_RE = re.compile(r'([@*]?[\w.]+)(?:\[(\d+)(?:\*(\d+))?\])?(?:\((.*)\))?(?:\s+(\w+))?$')

    def __init__(self, path):
        self.names, self.variables, self.parameters, self.results, self.structures = {}, {}, {}, {}, {}
        self.pointers, self.flags, self.in_arrays = {}, {}, {}
        structure = None
        for number, line in enumerate(open(path, encoding='utf-8') if os.path.exists(path) else (), 1):
            text = line.split('#')[0].rstrip()
            first, _, rest = text.strip().partition(' ')
            if not first:
                continue
            try:
                if first == 'struct':
                    name, size = rest.split()
                    structure = self.structures[name] = Structure(int(size, 0))
                elif text[0].isspace():
                    name, count, size, _, type_name = self.NAME_RE.match(rest.strip()).groups()
                    structure.fields[int(first, 0)] = (name, int(count) if count else None, int(size or 0), type_name)
                elif re.fullmatch(r'[A-F]\d\d_incid\[\d+\]', first):
                    self.flags[first] = re.fullmatch(r'k\w+', rest.strip()).group()
                elif re.fullmatch(r'[A-F]\d\d_incid\[\d+-\d+\]', first):
                    array, *indexes = re.findall(r'\w+', first)
                    self.in_arrays.setdefault(array, []).append(tuple(map(int, indexes)))
                elif re.fullmatch('[0-9A-F]{5,8}', first):
                    self.read_name(int(first, 16), *self.NAME_RE.match(rest.strip()).groups())
                else:
                    name, count, size = self.NAME_RE.match(first).groups()[:3]
                    self.variables[name] = (name, int(count) if count else None, int(size) if size else None,
                                            rest.strip() or None)
            except (AttributeError, ValueError):
                sys.exit('%s, line %d: not understood: %s' % (os.path.basename(path), number, line.strip()))

    def read_name(self, address, name, count, size, parameters, type_name):
        """Keep what a line with an address says: a plain name, an array, an object, a pointer or a function."""
        if name.startswith('*'):
            name = name[1:]
            self.pointers[name], type_name = type_name, None
        if parameters is not None and type_name:
            self.results[address] = type_name
        if (count or type_name) and parameters is None:
            self.variables[address] = (name, int(count) if count else None, int(size) if size else None, type_name)
        else:
            self.names[address] = name
        if parameters is not None:
            self.parameters[address] = [(' '.join(words[:-1]) or None, words[-1])
                                        for words in (one.split() for one in parameters.split(',')) if words]


# ---------------------------------------------------------------------------------------
# Expressions


class Expression:
    """A value of the original program, as the text that a draft shows for it.

    precedence follows the levels of C, to know where parentheses are needed: from 0 for a name
    or a number and 1 for a call or an element, up to 13 for ?:. value is set for a plain
    number only. kind tells the later steps what the expression is, when they need to know,
    and extra holds what goes with it:

    'addr'    the address of a global variable or constant: its address
    'ptr'     the address of a global variable plus an offset: (address, expression of the offset)
    'elem'    the address of an element of a global array: (text of the element, its index, its size)
    'addrl'   the address of a local variable or argument: its name
    'member'  the address of a member of this: its offset
    'func'    the address of a function: its address
    'glob'    a global variable: its address
    'local'   a local variable or an argument
    'this'    the object of a method
    'call'    the result of a call, written as its token
    'bin'     a binary operation: (operator, left, right)
    'cast'    a part of a register: the expression of the whole register
    'neg', 'sbb', 'sign', 'signmask', 'half'   steps of the idioms of the compiler: the value they work on
    'esp', 'seh', 'cw', 'fpsw', 'cookie'       the stack, the exception handlers, the control and status
                                               words of the FPU, the stack check: not shown in a draft
    """

    __slots__ = ('text', 'precedence', 'value', 'kind', 'extra')

    def __init__(self, text, precedence=0, value=None, kind=None, extra=None):
        self.text, self.precedence, self.value, self.kind, self.extra = text, precedence, value, kind, extra


def to_signed(value):
    """A 32-bit value read as a signed number."""
    return value - (1 << 32) if value & 0x80000000 else value


def format_number(value):
    """A number as a draft shows it: decimal when it is small, hexadecimal otherwise."""
    signed = to_signed(value & 0xFFFFFFFF)
    return str(signed) if -0x8000 <= signed < 0x10000 else '0x%X' % (value & 0xFFFFFFFF)


def constant(value):
    """The expression of a plain number."""
    return Expression(format_number(value), 0, value & 0xFFFFFFFF)


def parenthesize(expression, precedence):
    """The text of an expression, in parentheses when it binds less tightly than the place where it goes."""
    return '(%s)' % expression.text if expression.precedence > precedence else expression.text


def as_number(expression):
    """An address used as a number, for example a divisor that looks like one."""
    return constant(expression.extra) if expression.kind == 'addr' else expression


# The operators that are computed at once when both sides are numbers.
FOLDING = {'+': lambda a, b: a + b, '-': lambda a, b: a - b, '*': lambda a, b: a * b,
           '&': lambda a, b: a & b, '|': lambda a, b: a | b, '^': lambda a, b: a ^ b,
           '<<': lambda a, b: a << (b & 31), '>>': lambda a, b: a >> (b & 31)}


def float_text(value, single):
    """The shortest way to write a number with a point: 0.34f for 0.340000004, that is the nearest single one."""
    nearest = struct.unpack('<f', struct.pack('<f', value))[0] if abs(value) < 1e38 else None
    if value != nearest:
        return repr(value)
    text = next(text for text in ('%.*g' % (digits, value) for digits in range(1, 10))
                if struct.unpack('<f', struct.pack('<f', float(text)))[0] == value)
    # repr() writes 100.0 and not 1e+02. A double that the source had as a single one keeps its f
    return repr(float(text)) + ('f' if single or float(text) != value else '')


def binary(operator, left, right, precedence):
    """The expression of a binary operation, computed or simplified when its sides are numbers."""
    # the sign of x is 0 or -1: (x ^ sign) - sign is how the compiler writes its absolute value
    if operator == '-' and right.text == 'sign' and left.text.endswith(' ^ sign'):
        return Expression('abs(%s)' % left.text[:-7], 1)
    if operator not in ('+', '-'):
        left, right = as_number(left), as_number(right)
    if left.value is not None and right.value is not None and operator in FOLDING:
        return constant(FOLDING[operator](left.value, right.value))
    if right.value == 0 and operator in ('+', '-', '|', '^', '<<', '>>'):
        return left
    if left.value == 0 and operator in ('+', '|', '^'):
        return right
    if operator == '*' and right.value == 1:
        return left
    if operator == '*' and left.value == 1:
        return right
    if operator == '+' and right.value is not None and right.value & 0x80000000:
        return binary('-', left, constant(-to_signed(right.value)), precedence)
    if right.precedence > precedence or (right.precedence == precedence and operator in ('-', '/', '%', '<<', '>>')):
        right_text = '(%s)' % right.text
    else:
        right_text = right.text
    return Expression('%s %s %s' % (parenthesize(left, precedence), operator, right_text), precedence,
                      kind='bin', extra=(operator, left, right))


def split_offset(offset):
    """An offset that is not a number, as (the numbers in it, {factor: the text of what it multiplies}).

    None when two of its parts have the same factor: they could not be told apart."""
    number, parts = 0, {}
    work = [offset] if offset is not None else []
    while work:
        part, factor = work.pop(), 1
        if part.value is not None:
            number += to_signed(part.value)
            continue
        if part.kind == 'bin' and part.extra[0] == '+':
            work += part.extra[1:]
            continue
        if part.kind == 'bin' and part.extra[0] in ('*', '<<') and part.extra[2].value is not None:
            factor = part.extra[2].value if part.extra[0] == '*' else 1 << part.extra[2].value
            part = part.extra[1]
        if factor in parts:
            return None
        parts[factor] = part.text
    return number, parts


class Condition:
    """A condition, kept as a tree so that it can be negated.

    The operator is a comparison of two expressions, '&&' or '||' of two conditions, 'not' of
    one condition, 'nz' or 'z' for one expression that is not zero or is zero, and 'raw' for
    an expression whose text is already a condition."""

    OPPOSITE = {'==': '!=', '!=': '==', '<': '>=', '>=': '<', '<=': '>', '>': '<=', 'nz': 'z', 'z': 'nz'}

    def __init__(self, operator, left=None, right=None):
        if operator in ('==', '!=') and right is not None and right.value == 0:
            operator, right = ('z' if operator == '==' else 'nz'), None
        self.operator, self.left, self.right = operator, left, right

    def negated(self):
        """The opposite condition."""
        if self.operator in Condition.OPPOSITE:
            return Condition(Condition.OPPOSITE[self.operator], self.left, self.right)
        if self.operator == '&&':
            return Condition('||', self.left.negated(), self.right.negated())
        if self.operator == '||':
            return Condition('&&', self.left.negated(), self.right.negated())
        if self.operator == 'not':
            return self.left
        return Condition('not', self)

    def as_text(self, outer=13):
        """The text of the condition; outer is the precedence of the place where it goes."""
        if self.operator == 'nz':
            # inside && anything more than a name gets parentheses, which is easier to read
            return parenthesize(self.left, 12 if outer >= 12 else 2)
        if self.operator == 'z':
            return '!' + parenthesize(self.left, 2)
        if self.operator == 'raw':
            return self.left.text
        if self.operator == 'not':
            return '!(%s)' % self.left.as_text()
        if self.operator in ('&&', '||'):
            precedence = 11 if self.operator == '&&' else 12
            text = '%s %s %s' % (self.left.as_text(precedence), self.operator, self.right.as_text(precedence))
            return '(%s)' % text if precedence > outer else text
        return '%s %s %s' % (parenthesize(self.left, 6), self.operator, parenthesize(self.right, 5))


class Call:
    """A call of the original program, with its number in the function.

    While a block is read, the text of the call is kept here and a token stands for its result
    in the expressions that use it. In the end the call is written where its token is, or
    before that as "int rN = call;" when its result has got a name."""

    def __init__(self, number, text, points_to=None):
        self.number, self.text, self.result_name = number, text, None
        self.points_to = points_to      # the type of the object that the result points to, when it is known

    def token(self):
        """The text that stands for the result of the call in an expression."""
        return '\x01%d\x02' % self.number


# ---------------------------------------------------------------------------------------
# The program as a set of functions


class Program:
    """The whole program: its instructions, where its functions start, and the names of things.

    Building it does the work that needs all the code at once:
    - find_functions finds where every function starts, and which methods are always called
      on the same global object;
    - find_saved_variables takes the original names of the variables from the code that
      saves a game;
    - the arrays and the objects that symbols.txt describes are put in order of address, to
      find the one that holds an address.
    The functions are lifted one by one, when function() is asked for them."""

    def __init__(self, executable, instructions, imports, symbols, texts, rooms):
        self.executable = executable
        self.instructions = instructions
        self.imports = imports
        self.symbols = symbols.names
        self.structures = symbols.structures
        self.parameters = dict(symbols.parameters)
        self.results, self.pointers = symbols.results, symbols.pointers
        self.text_records = texts       # as files.load_texts gives them
        self.texts = {text_id: record[0] for text_id, record in texts.items()}
        self.rooms = {room['id']: room for room in rooms}
        self.addresses = sorted(instructions)
        self.index_of = {address: index for index, address in enumerate(self.addresses)}
        # each range is (first address, first address after the section)
        self.code_range = executable.section_range('.text')
        self.rdata_range = executable.section_range('.rdata')
        self.data_range = executable.section_range('.data')
        self.special_functions = {address: name for address, name in self.symbols.items() if name.startswith('@')}
        # {function that only jumps to one of a library: the address of its import}
        self.jumps_to_library = {}
        for address, (mnemonic, operands) in instructions.items():
            match = IMPORT_JUMP_RE.fullmatch(operands) if mnemonic == 'jmp' else None
            if match and int(match.group(1), 16) in imports:
                self.jumps_to_library[address] = int(match.group(1), 16)
        self.find_functions()
        # a function that is kept in a pointer has the parameters of the pointer
        for mnemonic, operands in instructions.values():
            match = POINTER_SET_RE.fullmatch(operands) if mnemonic == 'mov' else None
            if match and int(match.group(1), 16) in symbols.parameters:
                self.parameters.setdefault(int(match.group(2), 16), symbols.parameters[int(match.group(1), 16)])
        self.saved_variables = self.find_saved_variables()
        self.saved_addresses = sorted(self.saved_variables)
        # {address: (name, how many or None, size of one, type or None)}
        self.described = {}
        for address, (_, name, is_object) in self.saved_variables.items():
            if name in symbols.variables:
                self.described[address] = symbols.variables[name]
            elif is_object and 'Animation' in self.structures:
                self.described[address] = (name, None, None, 'Animation')
        self.described.update((address, variable) for address, variable in symbols.variables.items()
                              if isinstance(address, int))
        for address, (name, count, size, type_name) in self.described.items():
            self.described[address] = (name, count, size or self.structures[type_name].size, type_name)
        self.described_addresses = sorted(self.described)
        self._conventions = {}
        self._functions = {}

    def next_address(self, address):
        """The address of the instruction after the one at an address, or None."""
        index = self.index_of.get(address)
        return self.addresses[index + 1] if index is not None and index + 1 < len(self.addresses) else None

    def addresses_between(self, start, end):
        """The addresses of the instructions from one address to before another."""
        return self.addresses[bisect.bisect_left(self.addresses, start):bisect.bisect_left(self.addresses, end)]

    def previous_address(self, address):
        """The address of the instruction before the one at an address, or None."""
        index = self.index_of.get(address)
        return self.addresses[index - 1] if index else None

    def find_functions(self):
        """Find where the functions start, and the object of the methods that have only one.

        A function starts where a call goes, where a stack frame is set up, or where a pointer
        kept by the code leads. A method that every caller calls on the same global object
        gets the address of that object in method_objects, and its draft names the object in
        place of "this"."""
        starts = set()
        pointers = set()
        call_sites = collections.defaultdict(set)   # {function: what its callers put in ecx}
        for index, address in enumerate(self.addresses):
            mnemonic, operands = self.instructions[address]
            if mnemonic == 'call' and CODE_ADDRESS_RE.fullmatch(operands):
                target = int(operands, 16)
                starts.add(target)
                call_sites[target].add(self.object_in_ecx(index))
            elif (mnemonic == 'push' and operands == 'ebp'
                  and self.instructions.get(self.next_address(address)) == ('mov', 'ebp,esp')):
                starts.add(address)
            elif mnemonic in ('mov', 'push'):
                match = re.search(r'(?:^|,)([0-9A-F]{6,8})h$', operands)
                if match and self.code_range[0] <= int(match.group(1), 16) < self.code_range[1]:
                    pointers.add(int(match.group(1), 16))
        pointers = {pointer for pointer in pointers if self.instructions.get(pointer) == ('push', 'ebp')}
        self.function_starts = sorted(start for start in starts | pointers if start in self.instructions)
        self.function_start_set = set(self.function_starts)
        # the local variable where each method keeps its own object
        own_local = {}
        for target in call_sites:
            address = target
            # the first instructions set up the frame, the exception handler and the stack check
            for _ in range(20):
                mnemonic, operands = self.instructions.get(address, ('', ''))
                match = re.fullmatch(r'dword ptr \[ebp-([0-9A-F]+)h?\],ecx', operands) if mnemonic == 'mov' else None
                if match:
                    own_local[target] = parse_number(match.group(1))
                    break
                if mnemonic == 'call' and self.special_functions.get(direct_target(operands)) != '@chkstk':
                    break
                if mnemonic.startswith('j') or operands.startswith('ecx,'):
                    break
                address = self.next_address(address)
                if address is None:
                    break
        # the object of a caller may be known only after another round
        self.method_objects = {}
        for _ in range(12):
            changed = False
            for target, sites in call_sites.items():
                if target in self.method_objects or target not in own_local:
                    continue
                objects = set()
                for site in sites:
                    if site and site[0] == 'const':
                        objects.add(site[1])
                    elif site and site[0] == 'local':
                        _, local, offset, call = site
                        position = bisect.bisect_right(self.function_starts, call) - 1
                        caller = self.function_starts[position] if position >= 0 else None
                        base = self.method_objects.get(caller) if own_local.get(caller) == local else None
                        objects.add(base + offset if base else None)
                    else:
                        objects.add(None)
                if (len(objects) == 1 and None not in objects
                        and self.data_range[0] <= next(iter(objects)) < self.data_range[1]):
                    self.method_objects[target] = next(iter(objects))
                    changed = True
            if not changed:
                break

    def object_in_ecx(self, index):
        """What the three instructions before the call at an index put in ecx.

        ('const', address) for a global object; ('local', local variable, offset, address of
        the call) for the object of the caller, kept in a local variable, plus an offset;
        None for anything else."""
        call = self.addresses[index]
        found = None
        for address in self.addresses[max(0, index - 3):index]:
            mnemonic, operands = self.instructions[address]
            if mnemonic == 'mov' and re.fullmatch(r'ecx,[0-9A-F]+h', operands):
                found = ('const', parse_number(operands[4:]))
            elif mnemonic == 'mov' and re.fullmatch(r'ecx,dword ptr \[ebp-[0-9A-F]+h?\]', operands):
                found = ('local', parse_number(operands[19:-1]), 0, call)
            elif mnemonic == 'add' and re.fullmatch(r'ecx,[0-9A-F]+h', operands) and found and found[0] == 'local':
                found = ('local', found[1], found[2] + parse_number(operands[4:]), call)
            elif mnemonic in ('mov', 'lea', 'add', 'pop', 'movzx', 'xor') and operands.startswith('ecx,'):
                found = None
            elif mnemonic == 'call':
                found = None
        return found

    def next_function(self, address):
        """The start of the first function after an address, or the end of the code."""
        index = bisect.bisect_right(self.function_starts, address)
        return self.function_starts[index] if index < len(self.function_starts) else self.code_range[1]

    def calling_convention(self, start):
        """How the function at an address is called: (bytes of arguments that it removes from the
        stack, or None when it has no return; whether it takes an object in ecx)."""
        if start not in self._conventions:
            argument_bytes = None
            is_method = False
            ecx_changed = False
            address = start
            end = self.next_function(start)
            count = 0
            while address is not None and address < end and count < 20000 and address in self.instructions:
                mnemonic, operands = self.instructions[address]
                # a method saves ecx in its frame at once, before anything changes it
                if count < 14 and not ecx_changed:
                    if mnemonic == 'mov' and re.fullmatch(r'dword ptr \[ebp[-+][0-9A-F]+h?\],ecx', operands):
                        is_method = True
                    elif mnemonic in ('mov', 'lea', 'xor', 'movzx', 'movsx') and re.match(r'(ecx|cx|cl),', operands):
                        ecx_changed = True
                    elif mnemonic == 'call':
                        ecx_changed = True
                if mnemonic == 'ret':
                    argument_bytes = parse_number(operands) if operands else 0
                    break
                address = self.next_address(address)
                count += 1
            self._conventions[start] = (argument_bytes, is_method)
        return self._conventions[start]

    def find_saved_variables(self):
        """The variables that the game saves: {address: (size, name, whether it is an object)}.

        The code that saves a game gives every saved variable its address, its size and its
        original name: three numbers, pushed in the opposite order."""
        found = {}
        for index in range(len(self.addresses) - 3):
            three = [self.instructions[address] for address in self.addresses[index:index + 3]]
            if any(mnemonic != 'push' or not re.fullmatch(r'[0-9A-F]+h?', operands) for mnemonic, operands in three):
                continue
            name_address, size, address = (parse_number(operands) for _, operands in three)
            if not (self.rdata_range[0] <= name_address < self.rdata_range[1]
                    and self.data_range[0] <= address < self.data_range[1] and 0 < size < 0x100000):
                continue
            text = self.executable.read_string(name_address)
            if text and text.startswith('L"') and re.fullmatch(r'[\w.\[\]]+', text[2:-1]):
                found[address] = (size, text[2:-1], False)
        # "Name.iFotogramaActual" is the current frame of an animation object, 46 bytes after
        # its start: when the program uses that start as an object, the object gets the name
        used = set()
        for mnemonic, operands in self.instructions.values():
            match = re.fullmatch(r'(?:ecx,)?([0-9A-F]+)h', operands) if mnemonic in ('mov', 'push') else None
            if match:
                used.add(int(match.group(1), 16))
        for address, (_, name, _) in list(found.items()):
            if name.endswith('.iFotogramaActual') and address - 46 in used and address - 46 not in found:
                found[address - 46] = (48, name[:-17], True)
        return found

    def function_name(self, address):
        """The name of the function at an address: the one of symbols.txt, or sub_ and the address."""
        return self.symbols.get(address) or 'sub_%X' % address

    def saved_variable_at(self, address):
        """The saved variable that holds an address: (name, offset inside it, size, whether it is an object)."""
        index = bisect.bisect_right(self.saved_addresses, address) - 1
        if index >= 0:
            start = self.saved_addresses[index]
            size, name, is_object = self.saved_variables[start]
            if address < start + size:
                return name, address - start, size, is_object
        return None

    def described_name(self, address, offset=None, whole=False):
        """The name that symbols.txt gives to what lies at an address plus an offset: objects[a1].walkX.

        None when nothing there describes it. whole asks for the name of an object, not for the
        one of its first field."""
        parts = split_offset(offset)
        if parts is None:
            return None
        address += parts[0]
        index = bisect.bisect_right(self.described_addresses, address) - 1
        if index < 0:
            return None
        start = self.described_addresses[index]
        name, count, size, type_name = self.described[start]
        if address >= start + size * (count or 1):
            return None
        return self.path_to(name, count, size, type_name, address - start, parts[1], whole)

    def path_to(self, name, count, size, type_name, offset, parts, whole):
        """The name of what lies at an offset in a variable, or None; parts is what split_offset found."""
        if count is not None or size in parts:
            # an index on a single object: the ones that come after it are of the same kind
            element, offset = divmod(offset, size)
            index = parts.get(size)
            parts = {factor: text for factor, text in parts.items() if factor != size}
            name += '[%s]' % (element if index is None else index if element == 0 else '%d + %s' % (element, index))
        structure = self.structures.get(type_name)
        if not parts and offset == 0 and (whole or not structure or 0 not in structure.fields):
            return name
        if not structure:
            return None
        start = max((start for start in structure.fields if start <= offset), default=None)
        if start is not None:
            field, field_count, field_size, field_type = structure.fields[start]
            if field_type or field_size:
                inner = field_size or self.structures[field_type].size
                if offset < start + inner * (field_count or 1):
                    path = self.path_to(field, field_count, inner, field_type, offset - start, parts, whole)
                    return path and '%s.%s' % (name, path)
            elif offset == start and not parts:
                return '%s.%s' % (name, field)
        return None if parts else '%s.m_%X' % (name, offset)

    def object_name(self, address):
        """The name of the object at an address: the whole of it, not its first field."""
        return self.described_name(address, whole=True) or self.global_name(address)

    def global_name(self, address, index=None):
        """The name of the variable at an address, or of one of its elements when an index is given."""
        if index is None and self.described_name(address):
            return self.described_name(address)
        if address in self.symbols:
            return self.symbols[address] if index is None else '%s[%s]' % (self.symbols[address], index)
        saved = self.saved_variable_at(address)
        if not saved:
            return 'g_%X' % address if index is None else 'g_%X[%s]' % (address, index)
        name, offset, size, is_object = saved
        if is_object:
            name = name if offset == 0 else '%s.m_%X' % (name, offset)
            return name if index is None else '%s[%s]' % (name, index)
        if index is None:
            return name if offset == 0 and size <= 4 else '%s[%d]' % (name, offset)
        return '%s[%s]' % (name, index if offset == 0 else '%d + %s' % (offset, index))

    def function(self, start):
        """The function that starts at an address, lifted the first time that it is asked for."""
        if start not in self._functions:
            self._functions[start] = Function(self, start)
        return self._functions[start]


class Block:
    """A run of instructions that is entered at its first one and left at its last one.

    exit tells how the block is left:

    ('end',)                                 nothing known comes after it
    ('fall', next block)                     it goes on into the next block
    ('jmp', target)                          a jump inside the function
    ('tail', target)                         a jump to another function
    ('jcc', condition, target, next block)   a conditional jump
    ('switch', expression, [(target, [values])], default target or None)
    ('ijmp', expression)                     a jump through a register or the memory, without a table
    ('ret',)                                 a return

    return_value is what the block leaves in eax, when that may be what the function returns."""

    def __init__(self, address):
        self.address = address
        self.addresses = []
        self.statements = []
        self.exit = ('end',)
        self.return_value = None


class Function:
    """One function of the program, read into blocks of statements.

    Building it goes through these stages:
    - find_addresses follows the jumps from the start to collect the instructions, and reads
      the tables of the switch statements;
    - find_remainders takes out the idiom of the remainder of a signed division;
    - find_prologue sets apart the instructions that only prepare the stack frame;
    - build_blocks cuts the instructions into blocks and has a BlockLifter read each one;
    - write_calls puts the calls of each block in their place.
    render() then gives the blocks their shape, and adds what it learns to the function:
    returns_value, goto_count and the counts of the self-check."""

    def __init__(self, program, start):
        self.program, self.start = program, start
        self.end = program.next_function(start)
        self.jump_tables = {}
        self.addresses = self.find_addresses()
        self.find_remainders()
        argument_bytes, self.is_method = program.calling_convention(start)
        self.argument_count = (argument_bytes or 0) // 4
        # the parameters that symbols.txt names: [(first byte, byte after the last one, type, name)]
        self.parameters = []
        for type_name, name in program.parameters.get(start, ()):
            position = self.parameters[-1][1] if self.parameters else 0
            by_value = type_name in program.structures and not name.startswith('*')
            size = program.structures[type_name].size if by_value else 4
            self.parameters.append((position, position + (size + 3) // 4 * 4, type_name, name))
        self.locals = {}            # {name: size in bytes}
        self.float_locals = set()
        self.this_copies = {}       # the local variables that only hold a copy of this
        self.calls = {}             # {number: Call}
        self.unknown_places = 0
        self.returns_value = False
        self.has_exception_handler = False
        self.prologue = set()
        self.find_prologue()
        this_address = program.method_objects.get(start) if self.is_method else None
        if this_address:
            self.this = Expression('&' + program.object_name(this_address), 2, kind='addr', extra=this_address)
        else:
            self.this = Expression('this', kind='this')
        self.blocks = {}
        self.build_blocks()

    def argument_name(self, displacement, whole=False):
        """The name of the argument at ebp plus a displacement, or of the part of it that lies there."""
        position = displacement - 8
        for start, end, type_name, name in self.parameters:
            if start <= position < end:
                if end - start == 4:
                    return name.lstrip('*')
                return self.program.path_to(name, None, end - start, type_name, position - start, {}, whole)
        # a structure that is passed by value can have a field in the middle of a slot of the stack
        slot, inside = divmod(position, 4)
        return 'a%d' % (slot + 1) if not inside else 'a%d.m_%X' % (slot + 1, inside)

    def field_of(self, pointer, displacement):
        """The name of a field of the object that a parameter, a variable or the result of a call points to.

        None when the object or its field is not known."""
        type_name = next((type_name for _, _, type_name, name in self.parameters if name == '*' + pointer.text),
                         self.program.pointers.get(pointer.text))
        if pointer.kind == 'call':
            type_name = self.calls[int(CALL_TOKEN_RE.fullmatch(pointer.text).group(1))].points_to
        structure = self.program.structures.get(type_name)
        if structure and displacement in structure.fields:
            return '%s->%s' % (pointer.text, structure.fields[displacement][0])
        return '%s[%d]' % (pointer.text, displacement) if type_name == 'byte' else None

    def heading(self):
        """The parameters of the function, as its first line shows them."""
        shown = ['%s %s' % (type_name or 'int', name) for _, _, type_name, name in self.parameters]
        named = self.parameters[-1][1] // 4 if self.parameters else 0
        return ', '.join(shown + ['int a%d' % (number + 1) for number in range(named, self.argument_count)])

    def find_addresses(self):
        """The addresses of the instructions of the function: the ones that can be reached from its start."""
        instructions = self.program.instructions
        seen = set()
        work = [self.start]
        while work:
            address = work.pop()
            while (address is not None and address not in seen and address in instructions
                   and self.start <= address < self.end):
                seen.add(address)
                mnemonic, operands = instructions[address]
                if mnemonic == 'jmp':
                    target = direct_target(operands)
                    if target is not None:
                        work.append(target)
                    else:
                        table = self.read_jump_table(address, operands)
                        if table:
                            self.jump_tables[address] = table
                            work.extend(table['targets'])
                            if table['default']:
                                work.append(table['default'])
                    break
                if mnemonic == 'ret':
                    break
                if mnemonic[0] == 'j' and direct_target(operands) is not None:
                    work.append(direct_target(operands))
                address = self.program.next_address(address)
        return sorted(seen)

    def find_remainders(self):
        """Find the remainder of a signed division by a power of two: and, jns, dec, or, inc.

        remainders gets the divisor at the address of the and, which is then read as a %.
        The four instructions after it are removed from the function."""
        program = self.program
        self.remainders = {}
        self.removed = set()
        for address in self.addresses:
            mnemonic, operands = program.instructions[address]
            match = re.fullmatch(r'(e\w\w),8([0-9A-F]{7})h', operands) if mnemonic == 'and' else None
            if not match:
                continue
            register, divisor = match.group(1), int(match.group(2), 16) + 1
            # the address of the and, of the four instructions after it, and of what follows them
            sequence = [address]
            for _ in range(5):
                sequence.append(program.next_address(sequence[-1]))
            idiom = [program.instructions.get(item, ('', '')) for item in sequence[1:5]]
            if (divisor & (divisor - 1) == 0 and idiom[0][0] == 'jns' and direct_target(idiom[0][1]) == sequence[5]
                    and idiom[1] == ('dec', register) and idiom[2][0] == 'or'
                    and idiom[2][1].startswith(register + ',') and idiom[3] == ('inc', register)):
                self.remainders[address] = divisor
                self.removed.update(sequence[1:5])
        self.addresses = [address for address in self.addresses if address not in self.removed]

    def following(self, address):
        """The address of the next instruction of the function, past the ones removed with an idiom."""
        after = self.program.next_address(address)
        while after in self.removed:
            after = self.program.next_address(after)
        return after

    def read_jump_table(self, address, jump_operands):
        """The table of a switch, when the jump at an address goes through one; None otherwise.

        The result is a dict: 'targets' the entries of the table, 'cases' {target: [values]} in
        the order of the values, 'default' where the other values go (or None), 'operand' the
        text of the operand that is tested (or None), 'count' the number of values, 'index' the
        address of the table of bytes that gives the entry of each value (or None)."""
        match = re.fullmatch(r'dword ptr \[(\w+)\*4\+([0-9A-F]+)h\]', jump_operands)
        if not match:
            return None
        program = self.program
        base = int(match.group(2), 16)
        entries = []
        while len(entries) < 512:
            entry = program.executable.read_uint32(base + 4 * len(entries))
            if entry is None or not self.start <= entry < self.end or entry not in program.instructions:
                break
            entries.append(entry)
        table = {'targets': entries, 'default': None, 'count': len(entries), 'index': None, 'operand': None}
        # before the jump: a cmp and a ja that send the other values to the default, and maybe
        # a movzx that takes the entry of the value from a table of bytes
        earlier = address
        for _ in range(8):
            earlier = program.previous_address(earlier)
            if earlier is None:
                break
            mnemonic, operands = program.instructions[earlier]
            if mnemonic == 'movzx' and table['index'] is None:
                match = re.search(r'byte ptr \[\w+\+([0-9A-F]+)h\]', operands)
                if match:
                    table['index'] = int(match.group(1), 16)
            if mnemonic == 'ja':
                table['default'] = direct_target(operands)
                compare = program.previous_address(earlier)
                if compare is not None and program.instructions[compare][0] == 'cmp':
                    tested, limit = program.instructions[compare][1].rsplit(',', 1)
                    table['operand'], table['count'] = tested, parse_number(limit) + 1
                break
        cases = collections.OrderedDict()
        for value in range(table['count']):
            position = program.executable.read_byte(table['index'] + value) if table['index'] else value
            if position is None or position >= len(entries) or entries[position] == table['default']:
                continue
            cases.setdefault(entries[position], []).append(value)
        table['cases'] = cases
        return table

    def find_prologue(self):
        """Set apart the instructions at the start that only prepare the stack frame.

        They are not read as statements. On the way, a local variable that only receives ecx
        is noted as a copy of this, and so is a frame with an exception handler."""
        instructions = self.program.instructions
        before = None
        for address in self.addresses:
            mnemonic, operands = instructions[address]
            after = instructions.get(self.program.next_address(address), ('', ''))
            is_setup = False
            if mnemonic == 'push':
                if operands in ('ebp', 'ebx', 'esi', 'edi'):
                    is_setup = True
                elif operands == 'ecx' and before in (('mov', 'ebp,esp'), ('push', 'eax')):
                    is_setup = True
                elif operands == '0FFFFFFFFh' and after[0] == 'push':
                    is_setup = self.has_exception_handler = True
                elif self.has_exception_handler and before == ('push', '0FFFFFFFFh'):
                    is_setup = True
                elif operands == 'eax' and before and (
                        before[1].startswith('eax,dword ptr fs:') or before == ('xor', 'eax,ebp')
                        or (self.has_exception_handler
                            and re.fullmatch(r'dword ptr \[ebp-[0-9A-F]+h?\],eax', before[1]))):
                    is_setup = True
            elif mnemonic == 'mov':
                if (operands == 'ebp,esp' or operands.startswith('eax,dword ptr fs:')
                        or operands == 'dword ptr fs:[00000000h],eax'):
                    is_setup = True
                elif re.fullmatch(r'eax,dword ptr ds:\[[0-9A-F]+h\]', operands) and after == ('xor', 'eax,ebp'):
                    is_setup = True
                elif re.fullmatch(r'dword ptr \[ebp-[0-9A-F]+h?\],eax', operands) and before == ('xor', 'eax,ebp'):
                    is_setup = True
                elif (re.fullmatch(r'eax,[0-9A-F]+h', operands) and after[0] == 'call'
                      and self.special_function(after[1]) == '@chkstk'):
                    is_setup = True
                else:
                    match = re.fullmatch(r'dword ptr \[ebp-([0-9A-F]+)h?\],ecx', operands)
                    if match and self.is_method:
                        self.this_copies['local_%X' % parse_number(match.group(1))] = True
                        is_setup = True
            elif mnemonic == 'sub' and operands.startswith('esp,'):
                is_setup = True
            elif mnemonic == 'xor' and operands == 'eax,ebp':
                is_setup = True
            elif (mnemonic == 'lea' and operands.startswith('eax,[ebp-')
                  and after == ('mov', 'dword ptr fs:[00000000h],eax')):
                is_setup = True
            elif mnemonic == 'call' and self.special_function(operands) == '@chkstk':
                is_setup = True
            if not is_setup:
                break
            self.prologue.add(address)
            before = (mnemonic, operands)

    def special_function(self, operands):
        """The @name of the function of the compiler that a call goes to, or None."""
        target = direct_target(operands)
        return self.program.special_functions.get(target) if target is not None else None

    def build_blocks(self):
        """Cut the instructions into blocks, read every block, then put the calls in their place."""
        program = self.program
        inside = set(self.addresses)
        # a block starts where a jump goes, and after a jump or a return
        leaders = {self.start}
        for address in self.addresses:
            mnemonic, operands = program.instructions[address]
            if mnemonic == 'ret' or mnemonic[0] == 'j':
                target = direct_target(operands)
                if target in inside:
                    leaders.add(target)
                after = program.next_address(address)
                if after in inside:
                    leaders.add(after)
            if address in self.jump_tables:
                leaders.update(self.jump_tables[address]['targets'])
                if self.jump_tables[address]['default']:
                    leaders.add(self.jump_tables[address]['default'])
        block = None
        last = None
        for address in self.addresses:
            if address in leaders or last is None or self.following(last) != address:
                block = self.blocks[address] = Block(address)
            block.addresses.append(address)
            last = address
        for block in self.blocks.values():
            BlockLifter(self, block).run()
        self.write_calls()

    def write_calls(self):
        """Put the calls of every block in their place, then number the statements.

        A call whose result is used more than once in its block gets a name, and a statement
        "int rN = call;" before the first use. The other calls are written where their tokens are."""
        for block in self.blocks.values():
            used = list(block.statements)
            if block.exit[0] == 'jcc':
                used.append(block.exit[1].as_text())
            elif block.exit[0] in ('switch', 'ijmp'):
                used.append(block.exit[1].text)
            if block.return_value is not None:
                used.append(block.return_value.text)
            counts = collections.Counter()
            for text in used:
                self.count_calls(text, counts)
            for number in sorted(number for number, count in counts.items() if count > 1):
                call = self.calls[number]
                first = next((index for index, statement in enumerate(block.statements)
                              if self.count_calls(statement, collections.Counter())[number]), len(block.statements))
                call.result_name = 'r%d' % number
                block.statements.insert(first, 'int %s = \x04%d\x05%s;' % (call.result_name, number, call.text))

        self.statement_count = 0
        for block in self.blocks.values():
            block.statements = [self.expand(statement) for statement in block.statements]
            for index in range(len(block.statements)):
                self.statement_count += 1
                block.statements[index] += '\x06%d\x07' % self.statement_count
            for statement in block.statements:
                self.unknown_places += statement.count(UNKNOWN)
            block.statements = [statement.replace(UNKNOWN, '') for statement in block.statements]

    def expand(self, text, depth=0):
        """Replace the tokens of a text with the names of the results, or with the calls themselves."""
        def replace(match):
            call = self.calls[int(match.group(1))]
            return call.result_name or '\x04%d\x05%s' % (call.number, self.expand(call.text, depth + 1))
        return CALL_TOKEN_RE.sub(replace, text) if depth < 40 else text

    def count_calls(self, text, counts):
        """Add to counts the calls that a text will write: the ones of its tokens, and the ones inside them."""
        for number in CALL_TOKEN_RE.findall(text):
            call = self.calls[int(number)]
            if not call.result_name:
                counts[call.number] += 1
                self.count_calls(call.text, counts)
        return counts

    def final_text(self, expression):
        """An expression, or a text, as the draft shows it: with its calls written out."""
        text = self.expand(expression.text if isinstance(expression, Expression) else expression)
        self.unknown_places += text.count(UNKNOWN)
        return text.replace(UNKNOWN, '')


# ---------------------------------------------------------------------------------------
# One block of instructions, read with symbolic registers

# The comparison that a conditional jump stands for, after a cmp.
JUMP_COMPARISONS = {'je': '==', 'jne': '!=', 'jl': '<', 'jge': '>=', 'jle': '<=', 'jg': '>',
                    'jb': '<', 'jae': '>=', 'jbe': '<=', 'ja': '>'}
SET_COMPARISONS = {'set' + jump[1:]: operator for jump, operator in JUMP_COMPARISONS.items()}
# The operator of an arithmetic instruction, and its precedence.
ARITHMETIC = {'add': ('+', 4), 'sub': ('-', 4), 'and': ('&', 8), 'or': ('|', 10), 'xor': ('^', 9),
              'shl': ('<<', 5), 'sal': ('<<', 5), 'shr': ('>>', 5), 'sar': ('>>', 5)}
# An r after the operator means that the two values are taken in the other order.
FPU_BINARY = {'fadd': '+', 'fsub': '-', 'fmul': '*', 'fdiv': '/', 'fsubr': '-r', 'fdivr': '/r'}
FPU_UNARY = {'fchs': '-%s', 'fabs': 'fabs(%s)', 'fsqrt': 'sqrt(%s)', 'fsin': 'sin(%s)', 'fcos': 'cos(%s)',
             'frndint': 'round(%s)'}
# The instructions that write their first operand without reading it.
WRITE_ONLY = {'mov', 'movzx', 'movsx', 'lea'} | set(SET_COMPARISONS)
# The comparison of two floats, from the bits of the FPU status word that are tested and the jump that follows.
FPU_COMPARISONS = {(0x41, 'ne'): '<=', (0x41, 'e'): '>', (0x41, 'p'): '>', (0x41, 'np'): '<=',
                   (0x05, 'ne'): '<', (0x05, 'e'): '>=', (0x05, 'p'): '>=', (0x05, 'np'): '<',
                   (0x44, 'p'): '!=', (0x44, 'np'): '==', (0x44, 'ne'): '==', (0x44, 'e'): '!=',
                   (0x01, 'ne'): '<', (0x01, 'e'): '>=', (0x40, 'ne'): '==', (0x40, 'e'): '!='}


class BlockLifter:
    """Reads the instructions of one block and writes its statements.

    The registers hold expressions. An instruction that computes something changes the
    expression of a register; only an instruction with an effect, such as a store or a call,
    writes a statement. run() reads the block and step() one instruction. Along the way:
    - pushes holds what was pushed and not taken by a call yet, as [expression, stack slots, whether it is
      only room for a float, that is stored there later];
    - fpu_stack holds the expressions on the stack of the FPU;
    - flags tells what the last comparison was: ('cmp', left, right), ('res', expression) for
      the result of an operation, or ('fcmp', left, right, bits of the status word tested);
    - pending_calls holds the calls whose result is in eax and not used yet."""

    def __init__(self, function, block):
        self.function, self.block, self.program = function, block, function.program
        self.registers = dict.fromkeys(('eax', 'ecx', 'edx', 'ebx', 'esi', 'edi'))
        if block.address == function.start and function.is_method:
            self.registers['ecx'] = function.this
        self.pushes = []
        self.fpu_stack = []
        self.flags = None
        self.pending_calls = []
        self.statements = block.statements
        self.control_word_locals = set()    # the local variables where the control word of the FPU is saved
        self.result_in_eax = False          # whether eax was set on purpose, maybe to return its value
        self.last_call = None

    # ----- values

    def unknown(self, text):
        """An expression for something that the tool does not understand."""
        return Expression(UNKNOWN + text)

    def register_value(self, name, written=None):
        """The expression in a register; written is its name in the listing, which may be a part of it."""
        if name in ('ebp', 'esp'):
            return Expression(name, kind='esp')
        expression = self.registers.get(name)
        if expression is None:
            return self.unknown(written or name)
        if written in PARTIAL_REGISTERS and expression.precedence >= 3:
            return Expression('(%s)(%s)' % ('byte' if written[-1] in 'lh' else 'uint16', expression.text), 2,
                              kind='cast', extra=expression)
        return expression

    def address_of(self, address):
        """The expression of the address of a global variable."""
        return Expression('&' + self.program.object_name(address), 2, kind='addr', extra=address)

    def immediate(self, value, numeric=False):
        """What a number in the code stands for: an address, a string, a function or, if numeric, only a number."""
        program = self.program
        # the id of a text and a round number are numbers, even where an address is possible
        if numeric or value in program.texts or value % 10000 == 0:
            return constant(value)
        if program.data_range[0] <= value < program.data_range[1]:
            return self.address_of(value)
        if program.rdata_range[0] <= value < program.rdata_range[1]:
            if value in program.imports:
                return Expression(program.imports[value].name)
            text = program.executable.read_string(value)
            return Expression(text) if text else Expression('&k_%X' % value, 2, kind='addr', extra=value)
        if program.code_range[0] <= value < program.code_range[1] and value in program.function_start_set:
            return Expression('&' + program.function_name(value), 2, kind='func', extra=value)
        return constant(value)

    def operand_value(self, operand, numeric=False):
        """The expression of an operand, as parse_operand gives it."""
        if operand[0] == 'reg':
            return self.register_value(operand[1], operand[3])
        if operand[0] == 'imm':
            return self.immediate(operand[1], numeric)
        if operand[0] == 'mem':
            return self.memory(operand)
        return self.unknown(str(operand[1]))

    def global_variable(self, address, size, is_float=False):
        """What is at a fixed address: an imported function, a constant of the program or a global variable."""
        program = self.program
        if address in program.imports:
            return Expression(program.imports[address].name)
        if program.rdata_range[0] <= address < program.rdata_range[1]:
            if is_float or size == 8:
                value = program.executable.read_value('<d' if size == 8 else '<f', address)
                return Expression(float_text(value, size == 4))
            return constant(program.executable.read_value({1: '<B', 2: '<H'}.get(size, '<I'), address))
        name = program.global_name(address)
        index = bisect.bisect_right(program.described_addresses, address) - 1
        if index >= 0:
            _, count, element, type_name = program.described[program.described_addresses[index]]
            if count and not type_name and element < size and program.described_name(address):
                # more than one element at once
                return Expression('%s(&%s)' % (ACCESS_NAMES[size], name), 1, kind='glob', extra=address)
        return Expression(name, kind='glob', extra=address)

    def memory(self, operand, is_float=False):
        """The expression of a memory operand: a local variable, an argument, a global variable or
        one of its elements, a member of an object, or an access to a computed address."""
        _, size, segment, base_register, index_register, scale, displacement = operand
        function, program = self.function, self.program
        if segment == 'fs':
            return Expression('fs', kind='seh')
        if base_register == 'esp' or index_register == 'esp':
            return Expression('esp[%d]' % displacement, kind='esp')
        if base_register == 'ebp':
            # the stack frame: the local variables are below ebp, the arguments start at ebp+8
            if displacement < 0:
                name = 'local_%X' % -displacement
            elif displacement >= 8:
                name = function.argument_name(displacement)
                function.argument_count = max(function.argument_count, (displacement - 8) // 4 + 1)
            else:
                name = 'frame_%d' % displacement
            if index_register is None:
                if name in function.this_copies:
                    return function.this
                if name in self.control_word_locals:
                    return Expression('cw', kind='cw')
                if displacement < 0:
                    function.locals[name] = max(function.locals.get(name, 0), size)
                    if is_float:
                        function.float_locals.add(name)
                return Expression(name, kind='local')
            index = self.register_value(index_register)
            if displacement < 0:
                function.locals.setdefault(name, 0)
            if scale == size or (scale == 1 and size == 1):
                return Expression('%s[%s]' % (name, index.text), 1)
            return Expression('%s(&%s + %s)' % (ACCESS_NAMES[size], name,
                                                binary('*', index, constant(scale), 3).text), 1)
        if base_register is None and index_register is None:
            return self.global_variable(displacement & 0xFFFFFFFF, size, is_float)
        base = self.register_value(base_register) if base_register else None
        index = self.register_value(index_register) if index_register else None
        scaled = binary('*', index, constant(scale), 3) if index is not None else None
        # a pointer in the index register, not scaled, is the base
        if index is not None and index.kind == 'ptr' and scale == 1 and (base is None or base.kind != 'ptr'):
            base, index, scaled = index, base, base
        if base is not None and base.kind == 'ptr':
            address, pointer_offset = base.extra
            offset = pointer_offset if scaled is None else binary('+', pointer_offset, scaled, 4)
            described = program.described_name(address + displacement, offset)
            if described:
                return Expression(described, 1)
            if size == 1:
                return Expression(program.global_name(address + displacement, offset.text), 1)
            return Expression('%s(&%s + %s)' % (ACCESS_NAMES[size], program.global_name(address + displacement),
                                                offset.text), 1)
        if base is not None and base.kind == 'addr' and index is None:
            return self.global_variable(base.extra + displacement, size, is_float)
        if base is not None and base.kind == 'member' and index is None:
            return Expression('this->m_%X' % (base.extra + displacement), 1)
        if base is not None and base.kind == 'addr':
            displacement, base = displacement + base.extra, None
        if displacement >= program.rdata_range[0]:
            # the displacement is the address of a global variable, and the registers are an index in it
            offset = scaled if base is None else base if index is None else binary('+', base, scaled, 4)
            described = program.described_name(displacement, offset)
            if described:
                return Expression(described, 1)
            if base is None and scale == size:
                return Expression(program.global_name(displacement, index.text), 1)
            if index is None and base.kind == 'bin' and base.extra[0] == '*' and base.extra[2].value == size:
                return Expression(program.global_name(displacement, base.extra[1].text), 1)
            if size == 1:
                return Expression(program.global_name(displacement, offset.text), 1)
            return Expression('%s(&%s + %s)' % (ACCESS_NAMES[size], program.global_name(displacement), offset.text), 1)
        if base is None:
            return Expression('%s(%s)' % (ACCESS_NAMES[size], binary('+', scaled, constant(displacement), 4).text), 1)
        if index is None:
            if base.kind in ('addrl', 'elem'):
                name = base.extra if base.kind == 'addrl' else base.extra[0]
                return Expression('%s.m_%X' % (name, displacement), 1) if displacement else Expression(name)
            field = function.field_of(base, displacement) if base.kind in ('local', 'call', 'glob') else None
            if field:
                return Expression(field, 1)
            if displacement == 0:
                return Expression('*' + parenthesize(base, 2), 2)
            return Expression('%s->m_%X' % (parenthesize(base, 1), displacement), 1)
        return Expression('%s(%s)' % (ACCESS_NAMES[size],
                                      binary('+', binary('+', base, scaled, 4), constant(displacement), 4).text), 1)

    def pointer(self, address, offset):
        """The expression of the address of a global variable plus an offset that is not a number."""
        if offset is None:
            return self.address_of(address)
        described = self.program.described_name(address, offset, whole=True)
        if described:
            return Expression('&' + described, 2, kind='ptr', extra=(address, offset))
        return Expression('&%s + %s' % (self.program.global_name(address), parenthesize(offset, 4)), 4,
                          kind='ptr', extra=(address, offset))

    def add(self, left, right):
        """The sum of two expressions. An address plus something stays an address: of a global
        variable, of an element of an array, of a member of this, or a pointer inside a variable."""
        for candidate, other in ((left, right), (right, left)):
            if candidate.kind == 'ptr' or (
                    candidate.kind == 'addr' and other.kind not in ('addr', 'ptr') and other.value is None
                    and not (other.kind == 'bin' and other.extra[0] == '*' and other.extra[2].value is not None)):
                address, offset = candidate.extra if candidate.kind == 'ptr' else (candidate.extra, None)
                if other.value is not None:
                    return self.pointer(address + to_signed(other.value), offset)
                if other.kind in ('addr', 'ptr'):
                    break
                return self.pointer(address, other if offset is None else binary('+', offset, other, 4))
        # an index times the size of an element, plus the address of an array
        if right.kind == 'addr' and left.kind == 'bin' and left.extra[0] == '*' and left.extra[2].value is not None:
            # an element of a known array, or of one that does not hold objects of the graphics library
            if (self.program.described_name(right.extra, left, whole=True)
                    or all(left.extra[2].value % size for size in OBJECT_SIZES.values())):
                return self.pointer(right.extra, left)
            # an index that jumps over more than one object is written in objects
            objects = left.extra[2].value // next(size for size in OBJECT_SIZES.values()
                                                  if left.extra[2].value % size == 0)
            index = binary('*', left.extra[1], constant(objects), 3)
            name = self.program.global_name(right.extra, index.text)
            return Expression('&' + name, 2, kind='elem', extra=(name, index, left.extra[2].value))
        if right.value is not None and left.kind == 'addr':
            return self.address_of(left.extra + to_signed(right.value))
        if right.value is not None and left.kind == 'this':
            return Expression('&this->m_%X' % right.value, 2, kind='member', extra=right.value)
        if right.value is not None and left.kind == 'member':
            return Expression('&this->m_%X' % (left.extra + right.value), 2, kind='member',
                              extra=left.extra + right.value)
        return binary('+', left, right, 4)

    # ----- statements and calls

    def calls_in(self, *texts):
        """The numbers of the calls that some texts use: the ones of their tokens, and the ones inside those."""
        found = set()
        work = [text for text in texts if text]
        while work:
            for number in CALL_TOKEN_RE.findall(work.pop()):
                if int(number) not in found:
                    found.add(int(number))
                    work.append(self.function.calls[int(number)].text)
        return found

    def name_pending_calls(self, keep=()):
        """Before something else happens, give a name to the results of the earlier calls.

        The calls in keep are left alone: the statement that comes next uses them."""
        for call in self.pending_calls:
            if call.number not in keep:
                call.result_name = 'r%d' % call.number
                self.statements.append('int %s = \x04%d\x05%s;' % (call.result_name, call.number, call.text))
        self.pending_calls = []

    def add_statement(self, text):
        """Write a statement, after the earlier calls that it does not use."""
        self.name_pending_calls(self.calls_in(text))
        self.statements.append(text)

    def assign(self, variable, value):
        """Write the statement that gives a variable its new value: "x = y;", "x += y;" or "x++;"."""
        if value.kind == 'cw' or variable.kind in ('seh', 'cw'):
            return
        if value.kind == 'cast':
            value = value.extra  # the variable is as narrow as the cast
        if variable.kind == 'esp':
            self.not_understood('store', '%s = %s' % (variable.text, value.text))
            return
        # the operators of FOLDING are the ones that can be written with an assignment
        if value.kind == 'bin' and value.extra[1].text == variable.text and value.extra[0] in FOLDING:
            operator, _, right = value.extra
            if right.value == 1 and operator in '+-':
                self.add_statement('%s%s;' % (variable.text, operator * 2))
            else:
                self.add_statement('%s %s= %s;' % (variable.text, operator, right.text))
        else:
            self.add_statement('%s = %s;' % (variable.text, value.text))

    def not_understood(self, mnemonic, operands):
        """Write an instruction as it is, and count it as a place that is not understood."""
        self.add_statement('asm(%s %s);%s' % (mnemonic, operands, UNKNOWN))

    def take_arguments(self, slots):
        """Take from the pushes the arguments of a call, which fill that many stack slots."""
        arguments = []
        while slots > 0 and self.pushes:
            expression, size, _ = self.pushes.pop()
            arguments.append(expression)
            slots -= size
        while slots > 0:
            arguments.append(self.unknown('?'))
            slots -= 1
        return arguments

    def leaves_slot(self, position, cleanup):
        """Whether the last argument of the call at this position stays on the stack after the call.

        The compiler does so when the first argument of the next call is a float: it stores the float
        there, without a push. Then the caller frees one slot less than the arguments of the call."""
        if len(self.pushes) <= cleanup or self.pushes[-1 - cleanup][2]:
            return False
        for address in self.block.addresses[position + 1:]:
            mnemonic, operands = self.program.instructions[address]
            if mnemonic in ('fst', 'fstp') and operands == 'dword ptr [esp]':
                return True
            if mnemonic in ('push', 'pop', 'call', 'ret', 'sub') or mnemonic[0] == 'j':
                return False
        return False

    def result_is_used(self, position):
        """Whether the result of the call at this position of the block is read later in the block."""
        instructions = self.program.instructions
        for address in self.block.addresses[position + 1:]:
            mnemonic, operands = instructions[address]
            parts = operands.split(',') if operands else []
            if ((mnemonic == 'add' and operands.startswith('esp,')) or mnemonic == 'pop'
                    or address in self.function.prologue):
                continue
            if mnemonic == 'call':
                return 'eax' in registers_in(operands)
            if mnemonic in ('cdq', 'idiv', 'div', 'mul') or mnemonic.startswith('rep'):
                return True
            if mnemonic == 'ret' or mnemonic == 'fnstsw':
                return False
            if mnemonic == 'xor' and len(parts) == 2 and parts[0] == parts[1] and 'eax' in registers_in(parts[0]):
                return False
            if mnemonic in WRITE_ONLY and parts:
                reads = registers_in(','.join(parts[1:])) | (registers_in(parts[0]) if '[' in parts[0] else set())
                if 'eax' in reads:
                    return True
                if '[' not in parts[0] and 'eax' in registers_in(parts[0]):
                    return False
                continue
            if 'eax' in registers_in(operands):
                return True
        return False

    def call(self, position, address, operands):
        """Read a call: find its name, its object and its arguments, then write it or keep it for later."""
        program, function = self.program, self.function
        after = program.instructions.get(program.next_address(address), ('', ''))
        # the stack slots that the caller frees after the call, when it is the caller that does it
        if after[0] == 'add' and after[1].startswith('esp,'):
            cleanup = parse_number(after[1][4:]) // 4
        elif after == ('pop', 'ecx'):
            cleanup = 1
        else:
            cleanup = None
        slot_left = self.leaves_slot(position, cleanup or 0)
        if slot_left:
            cleanup = (cleanup or 0) + 1
        target = direct_target(operands)
        if target in program.jumps_to_library:
            target, operands = None, 'dword ptr ds:[%Xh]' % program.jumps_to_library[target]
        this = None
        argument_count = None
        if target is not None:
            imported = None
            special = program.special_functions.get(target)
            if special in ('@cookie', '@chkstk'):
                return
            if special == '@ftol':
                self.registers['eax'] = Expression('(int)' + parenthesize(self.pop_float(), 2), 2)
                return
            if special in ('@pow', '@acos', '@sqrt'):
                numbers = [self.pop_float() for _ in range(2 if special == '@pow' else 1)]
                text = ', '.join(number.text for number in reversed(numbers))
                self.fpu_stack.append(Expression('%s(%s)' % (special[1:], text), 1))
                return
            argument_bytes, is_method = program.calling_convention(target)
            name = program.function_name(target)
            if is_method:
                this = self.register_value('ecx')
            argument_count = argument_bytes // 4 if argument_bytes else cleanup or 0
        else:
            match = re.fullmatch(r'dword ptr ds:\[([0-9A-F]+)h\]', operands)
            imported = program.imports.get(int(match.group(1), 16)) if match else None
            if imported:
                name = imported.name
                if imported.is_method:
                    this = self.register_value('ecx')
                # the declared number, unless the caller frees the arguments and so tells how many they are
                if imported.argument_count is not None and (imported.is_method or cleanup is None):
                    argument_count = imported.argument_count
                else:
                    argument_count = cleanup
            else:
                name = '(*%s)' % self.operand_value(parse_operand(operands)).text
                argument_count = cleanup
            if argument_count is None:
                argument_count = sum(size for _, size, _ in self.pushes)
        arguments = self.take_arguments(argument_count)
        if slot_left and argument_count == cleanup:
            self.pushes.append([self.unknown('?'), 1, True])
        if this is not None:
            if this.kind == 'addr':
                name = '%s.%s' % (program.object_name(this.extra), name)
            elif this.kind == 'ptr' and program.described_name(*this.extra, whole=True):
                name = '%s.%s' % (program.described_name(*this.extra, whole=True), name)
            elif this.kind == 'addrl':
                name = '%s.%s' % (this.extra, name)
            elif this.kind == 'elem':
                name = '%s.%s' % (this.extra[0], name)
            elif this.kind == 'member':
                name = 'this->m_%X.%s' % (this.extra, name)
            elif this.kind != 'this':
                name = '%s->%s' % (parenthesize(this, 1), name)
        text = '%s(%s)' % (name, ', '.join(argument.text for argument in arguments))
        comment = self.text_comment(arguments)
        self.name_pending_calls(self.calls_in(text))
        call = Call(len(function.calls) + 1, text, program.results.get(target))
        function.calls[call.number] = call
        for register in ('ecx', 'edx'):
            self.registers[register] = None
        if self.result_is_used(position):
            self.pending_calls.append(call)
        else:
            self.statements.append(call.token() + ';' + comment)
        self.registers['eax'] = Expression(call.token(), 1, kind='call')
        self.last_call = call
        self.result_in_eax = False

    def text_comment(self, arguments):
        """The comment with the text of a line, when the numbers of a call make the id of one."""
        texts = self.program.texts
        values = [argument.value for argument in arguments]
        for position in range(len(values)):
            if None not in values[position:position + 3] and len(values[position:position + 3]) == 3:
                room, group, index = values[position:position + 3]
                text_id = room * 100000 + group * 1000 + index * 10
                if 0 < room < 1000 and group < 100 and index < 100 and text_id in texts:
                    return ' // "%s"' % texts[text_id]
            # a smaller number is more often a time than the id of a text
            if values[position] is not None and values[position] >= 90000 and values[position] in texts:
                return ' // "%s"' % texts[values[position]]
        return ''

    # ----- floating point

    def pop_float(self):
        """Take the value on top of the FPU stack; a call that has just returned may have left it there."""
        if self.fpu_stack:
            return self.fpu_stack.pop()
        if (self.last_call is not None and self.registers.get('eax') is not None
                and self.registers['eax'].kind == 'call'):
            result, self.registers['eax'] = self.registers['eax'], None
            return result
        return self.unknown('st0')

    def float_instruction(self, mnemonic, parsed):
        """Read an instruction of the FPU; False when it is not understood."""
        if mnemonic in ('fld', 'fild'):
            if parsed and parsed[0][0] == 'mem':
                value = self.memory(parsed[0], is_float=mnemonic == 'fld')
                if mnemonic == 'fild':
                    value = Expression('(float)' + parenthesize(value, 2), 2)
                self.fpu_stack.append(value)
            elif parsed and parsed[0][0] == 'st' and len(self.fpu_stack) > parsed[0][1]:
                self.fpu_stack.append(self.fpu_stack[-1 - parsed[0][1]])
            else:
                return False
        elif mnemonic in ('fld1', 'fldz'):
            self.fpu_stack.append(Expression('1.0f' if mnemonic == 'fld1' else '0.0f'))
        elif mnemonic in FPU_UNARY:
            value = self.pop_float()
            self.fpu_stack.append(Expression(FPU_UNARY[mnemonic] % parenthesize(value, 2), 2))
        elif mnemonic in ('fiadd', 'fisub', 'fimul', 'fidiv', 'fisubr', 'fidivr') and parsed[0][0] == 'mem':
            operator = FPU_BINARY['f' + mnemonic[2:]]
            left, right = self.pop_float(), Expression('(float)' + parenthesize(self.memory(parsed[0]), 2), 2)
            if operator.endswith('r'):
                left, right, operator = right, left, operator[0]
            self.fpu_stack.append(binary(operator, left, right, 3 if operator in '*/' else 4))
        elif mnemonic.rstrip('p') in FPU_BINARY:
            operator = FPU_BINARY[mnemonic.rstrip('p')]
            if parsed and parsed[0][0] == 'mem':
                left, right = self.pop_float(), self.memory(parsed[0], is_float=True)
            else:
                right, left = self.pop_float(), self.pop_float()
                if not mnemonic.endswith('p') and parsed and parsed[0] == ('st', 0):
                    left, right = right, left
            if operator.endswith('r'):
                left, right, operator = right, left, operator[0]
            self.fpu_stack.append(binary(operator, left, right, 3 if operator in '*/' else 4))
        elif mnemonic in ('fstp', 'fst', 'fistp', 'fist'):
            if not parsed:
                return False
            value = self.pop_float()
            if not mnemonic.endswith('p'):
                self.fpu_stack.append(value)
            if parsed[0][0] == 'st':
                return True
            # a float argument: room was made for it on the stack, and it is stored there
            if parsed[0][3] == 'esp' and self.pushes:
                self.pushes[-1][0], self.pushes[-1][2] = value, False
                return True
            variable = self.memory(parsed[0], is_float=mnemonic in ('fstp', 'fst'))
            if mnemonic.startswith('fi'):
                value = Expression('(int)' + parenthesize(value, 2), 2)
            self.assign(variable, value)
        elif mnemonic == 'fxch' and len(self.fpu_stack) >= 2:
            self.fpu_stack[-1], self.fpu_stack[-2] = self.fpu_stack[-2], self.fpu_stack[-1]
        elif mnemonic in ('fcomp', 'fcom', 'fcompp', 'fucomp', 'fucom', 'fucompp'):
            left = self.pop_float()
            if parsed and parsed[0][0] == 'mem':
                right = self.memory(parsed[0], is_float=True)
            elif mnemonic.endswith('pp'):
                right = self.pop_float()
            elif self.fpu_stack:
                right = self.fpu_stack[-1]
            else:
                right = self.unknown('st1')
            if not mnemonic.endswith('p'):
                self.fpu_stack.append(left)
            self.flags = ('fcmp', left, right, None)
        elif mnemonic == 'fnstsw':
            self.registers['eax'] = Expression('fpsw', kind='fpsw')
        elif mnemonic == 'fnstcw' and parsed and parsed[0][0] == 'mem' and parsed[0][3] == 'ebp':
            self.control_word_locals.add('local_%X' % -parsed[0][6])
        elif mnemonic in ('fldcw', 'wait', 'fwait', 'fninit', 'fnclex'):
            pass
        else:
            return False
        return True

    # ----- conditions

    def condition(self, code):
        """The condition that a jump or a set with this condition code tests, from what set the flags."""
        flags = self.flags
        if flags is None:
            return Condition('raw', self.unknown('flags_%s' % code))
        if flags[0] == 'fcmp':
            operator = FPU_COMPARISONS.get((flags[3], code))
            if operator:
                return Condition(operator, flags[1], flags[2])
            return Condition('raw', self.unknown('fpu_%s_%s' % (flags[3], code)))
        if flags[0] == 'cmp':
            operator = JUMP_COMPARISONS.get('j' + code)
            if operator:
                return Condition(operator, flags[1], flags[2])
            result = binary('-', flags[1], flags[2], 4)
        else:
            result = flags[1]
        if code in ('e', 'ne'):
            return Condition('z' if code == 'e' else 'nz', result)
        if code in ('s', 'ns'):
            return Condition('<' if code == 's' else '>=', result, constant(0))
        if code in ('le', 'g', 'l', 'ge') and flags[0] == 'res':
            return Condition({'le': '<=', 'g': '>', 'l': '<', 'ge': '>='}[code], result, constant(0))
        return Condition('raw', self.unknown('flags_%s' % code))

    # ----- one instruction

    def run(self):
        """Read the instructions of the block, and leave in it its statements, its exit and its return value."""
        program, function, block = self.program, self.function, self.block
        block_exit = None
        for position, address in enumerate(block.addresses):
            if address in function.prologue:
                continue
            mnemonic, operands = program.instructions[address]
            parsed = [parse_operand(text) for text in operands.split(',')] if operands else []
            if mnemonic == 'ret':
                block_exit = ('ret',)
            elif mnemonic == 'jmp':
                target = direct_target(operands)
                if target is not None:
                    block_exit = ('jmp', target) if target in function.blocks else ('tail', target)
                elif address in function.jump_tables:
                    table = function.jump_tables[address]
                    tested = self.memory(parse_operand(table['operand'])) if table['operand'] else self.unknown('index')
                    block_exit = ('switch', tested, list(table['cases'].items()), table['default'])
                else:
                    block_exit = ('ijmp', self.operand_value(parsed[0]))
            elif mnemonic[0] == 'j' and direct_target(operands) is not None:
                block_exit = ('jcc', self.condition(mnemonic[1:]), direct_target(operands),
                              program.next_address(address))
            elif not self.step(position, address, mnemonic, operands, parsed):
                self.not_understood(mnemonic, operands)
            # an explicit value left in eax may be what the function returns
            if mnemonic not in ('ret', 'jmp') and mnemonic[0] != 'j':
                if mnemonic == 'call':
                    pass
                elif (parsed and parsed[0][0] == 'reg' and parsed[0][1] == 'eax'
                      and mnemonic in WRITE_ONLY | set(ARITHMETIC) | {'neg', 'not', 'inc', 'dec', 'imul'}):
                    self.result_in_eax = True
                elif 'eax' in registers_in(operands) and mnemonic not in ('pop',):
                    self.result_in_eax = False
        if block_exit is None:
            after = function.following(block.addresses[-1])
            block_exit = ('fall', after) if after in function.blocks else ('end',)
        used = ''
        if block_exit[0] == 'jcc':
            used = block_exit[1].as_text()
        elif block_exit[0] in ('switch', 'ijmp'):
            used = block_exit[1].text
        result = self.registers['eax']
        if (self.result_in_eax and result is not None and result.kind not in ('fpsw', 'cookie')
                and block_exit[0] in ('ret', 'jmp', 'fall')):
            block.return_value = result
            used += result.text
        self.name_pending_calls(self.calls_in(used))
        block.exit = block_exit

    def step(self, position, address, mnemonic, operands, parsed):
        """Read one instruction that is not a jump; False when it is not understood.

        operands is the text of the listing; parsed holds the same operands as parse_operand
        gives them, so that parsed[0][1] is the register that a 'reg' operand names."""
        registers = self.registers
        if mnemonic in ('nop', 'leave', 'cld', 'std', 'int') or mnemonic == 'pop':
            return True
        if mnemonic == 'push':
            self.pushes.append([self.operand_value(parsed[0]), 1, operands == 'ecx'])
            return True
        if mnemonic == 'call':
            self.call(position, address, operands)
            return True
        if mnemonic in ('mov', 'movzx', 'movsx'):
            destination, source = parsed
            if destination[0] == 'reg':
                if destination[1] in ('ebp', 'esp'):
                    return True
                if source[0] == 'reg' and source[1] == 'esp':
                    registers[destination[1]] = Expression('esp', kind='esp')
                    return True
                expression = self.operand_value(source)
                if mnemonic == 'movsx' and expression.value is None:
                    is_byte = source[1] == 1 or (source[0] == 'reg' and source[2] == 1)
                    expression = Expression('(%s)%s' % ('int8' if is_byte else 'int16', parenthesize(expression, 2)), 2)
                registers[destination[1]] = expression
                return True
            if destination[0] != 'mem':
                return False
            if destination[2] == 'fs':
                return True
            # the state of the exception handler, kept at ebp-4, is not shown
            if (self.function.has_exception_handler and destination[3] == 'ebp' and destination[6] == -4
                    and destination[4] is None and source[0] == 'imm'):
                return True
            self.assign(self.memory(destination), self.operand_value(source))
            return True
        if mnemonic == 'lea':
            destination, source = parsed
            _, _, _, base_register, index_register, scale, displacement = source
            if base_register == 'ebp' and index_register is None:
                name = ('local_%X' % -displacement if displacement < 0
                        else self.function.argument_name(displacement, whole=True))
                if displacement < 0:
                    self.function.locals.setdefault(name, 0)
                registers[destination[1]] = Expression('&' + name, 2, kind='addrl', extra=name)
                return True
            if base_register == 'esp':
                registers[destination[1]] = Expression('esp', kind='esp')
                return True
            expression = self.register_value(base_register) if base_register else None
            if expression is not None and expression.kind == 'addr' and displacement:
                # the register holds the address of an object: the displacement is an offset in it
                expression = self.address_of((expression.extra + displacement) & 0xFFFFFFFF)
                if index_register:
                    scaled = binary('*', self.register_value(index_register), constant(scale), 3)
                    expression = self.add(scaled, expression)
                registers[destination[1]] = expression
                return True
            if index_register:
                scaled = binary('*', self.register_value(index_register), constant(scale), 3)
                expression = scaled if expression is None else binary('+', expression, scaled, 4)
            if expression is None:
                expression = self.immediate(displacement & 0xFFFFFFFF)
            elif displacement >= self.program.rdata_range[0]:
                expression = binary('+', self.address_of(displacement), expression, 4)
            else:
                expression = self.add(expression, constant(displacement))
            registers[destination[1]] = expression
            return True
        if mnemonic in ('cmp', 'test'):
            left, right = self.operand_value(parsed[0], True), self.operand_value(parsed[1], True)
            if (mnemonic == 'test' and left.kind == 'fpsw' and self.flags and self.flags[0] == 'fcmp'
                    and right.value is not None):
                # after a comparison of floats, the bits of the status word that are tested tell which one it is
                self.flags = self.flags[:3] + (right.value,)
            elif mnemonic == 'test':
                self.flags = ('res', left if parsed[0] == parsed[1] else binary('&', left, right, 8))
            else:
                self.flags = ('cmp', as_number(left), as_number(right))
            return True
        if mnemonic in SET_COMPARISONS and parsed[0][0] == 'reg':
            condition = self.condition(mnemonic[3:])
            registers[parsed[0][1]] = Expression(condition.as_text(), 7)
            return True
        if mnemonic == 'xor' and parsed[0] == parsed[1] and parsed[0][0] == 'reg':
            registers[parsed[0][1]] = constant(0)
            return True
        if mnemonic == 'xor' and operands.endswith(',ebp'):
            registers[parsed[0][1]] = Expression('cookie', kind='cookie')
            return True
        if mnemonic == 'and' and address in self.function.remainders:
            registers[parsed[0][1]] = binary('%', self.register_value(parsed[0][1]),
                                             constant(self.function.remainders[address]), 3)
            return True
        if mnemonic in ARITHMETIC:
            operator, precedence = ARITHMETIC[mnemonic]
            destination, source = parsed
            if destination[0] == 'reg' and destination[1] == 'esp':
                # room made on the stack is for an argument passed by value: a draft shows it as stack
                if mnemonic == 'sub' and source[0] == 'imm':
                    self.pushes.append([self.unknown('stack'), source[1] // 4, False])
                return True
            is_pointer = (destination[0] == 'reg' and self.registers.get(destination[1]) is not None
                          and self.registers[destination[1]].kind in ('addr', 'this', 'member'))
            # the number of an add or a sub may be an address, unless it is added to one
            right = self.operand_value(source, source[0] == 'imm' and (mnemonic not in ('add', 'sub') or is_pointer))
            if destination[0] == 'mem':
                variable = self.memory(destination)
                self.assign(variable, binary(operator, variable, right, precedence))
                self.flags = ('res', variable)
                return True
            left = self.register_value(destination[1], destination[3])
            # idioms of the compiler: cdq, then "sub eax,edx" or "and edx,mask" and "add eax,edx",
            # then sar, is a signed division by a power of two; neg and sbb, then add or and,
            # choose a value by whether another one is zero
            if mnemonic == 'sub' and right.kind == 'sign' and right.extra is left:
                expression = Expression(left.text, left.precedence, kind='half', extra=left)
            elif mnemonic == 'and' and left.kind == 'sign' and right.value is not None:
                expression = Expression('sign', kind='signmask', extra=left.extra)
            elif mnemonic == 'add' and right.kind == 'signmask' and right.extra is left:
                expression = Expression(left.text, left.precedence, kind='half', extra=left)
            elif mnemonic == 'sar' and left.kind == 'half' and right.value is not None:
                expression = binary('/', left.extra, constant(1 << right.value), 3)
            elif mnemonic == 'add' and left.kind == 'sbb' and right.value == 1:
                expression = Expression('!' + parenthesize(left.extra, 2), 2)
            elif mnemonic == 'and' and left.kind == 'sbb':
                expression = Expression('%s ? %s : 0' % (parenthesize(left.extra, 12), right.text), 13)
            elif mnemonic == 'or' and right.value == 0xFFFFFFFF:
                expression = constant(0xFFFFFFFF)
            elif mnemonic == 'add':
                expression = self.add(left, right)
            else:
                expression = binary(operator, left, right, precedence)
            registers[destination[1]] = expression
            self.flags = ('res', expression)
            return True
        if mnemonic in ('inc', 'dec'):
            operator = '+' if mnemonic == 'inc' else '-'
            if parsed[0][0] == 'mem':
                variable = self.memory(parsed[0])
                self.assign(variable, binary(operator, variable, constant(1), 4))
                self.flags = ('res', variable)
            else:
                registers[parsed[0][1]] = binary(operator, self.register_value(parsed[0][1]), constant(1), 4)
                self.flags = ('res', registers[parsed[0][1]])
            return True
        if mnemonic == 'neg' and parsed[0][0] == 'reg':
            expression = self.register_value(parsed[0][1])
            if expression.kind == 'sbb':
                registers[parsed[0][1]] = Expression('%s != 0' % parenthesize(expression.extra, 6), 7)
            else:
                registers[parsed[0][1]] = Expression('-' + parenthesize(expression, 2), 2, kind='neg', extra=expression)
            return True
        if (mnemonic == 'sbb' and parsed[0] == parsed[1] and parsed[0][0] == 'reg'
                and self.register_value(parsed[0][1]).kind == 'neg'):
            expression = self.register_value(parsed[0][1]).extra
            registers[parsed[0][1]] = Expression('%s ? -1 : 0' % parenthesize(expression, 12), 13,
                                                 kind='sbb', extra=expression)
            return True
        if mnemonic == 'not' and parsed[0][0] == 'reg':
            registers[parsed[0][1]] = Expression('~' + parenthesize(self.register_value(parsed[0][1]), 2), 2)
            return True
        if mnemonic == 'cdq':
            registers['edx'] = Expression('sign', kind='sign', extra=self.register_value('eax'))
            return True
        if mnemonic in ('idiv', 'div'):
            divisor = as_number(self.operand_value(parsed[-1], True))
            dividend = as_number(self.register_value('eax'))
            registers['eax'], registers['edx'] = binary('/', dividend, divisor, 3), binary('%', dividend, divisor, 3)
            return True
        if mnemonic == 'imul':
            if len(parsed) == 3:
                registers[parsed[0][1]] = binary('*', self.operand_value(parsed[1]), constant(parsed[2][1]), 3)
            elif len(parsed) == 2:
                registers[parsed[0][1]] = binary('*', self.register_value(parsed[0][1]),
                                                 self.operand_value(parsed[1], True), 3)
            else:
                registers['eax'] = binary('*', self.register_value('eax'), self.operand_value(parsed[0]), 3)
            return True
        if mnemonic in ('rep movs', 'rep stos'):
            unit = parsed[0][1] if parsed and parsed[0][0] == 'mem' else 4
            size = binary('*', self.register_value('ecx'), constant(unit), 3)
            if mnemonic == 'rep movs':
                self.add_statement('memcpy(%s, %s, %s);' % (self.register_value('edi').text,
                                                            self.register_value('esi').text, size.text))
            else:
                self.add_statement('memset(%s, %s, %s);' % (self.register_value('edi').text,
                                                            self.register_value('eax').text, size.text))
            return True
        # the bytes that are left after a rep movs or a rep stos belong to the same copy
        if mnemonic in ('movs', 'stos') and self.statements and self.statements[-1].startswith('mem'):
            unit = parsed[0][1] if parsed and parsed[0][0] == 'mem' else 1
            self.statements[-1] = self.statements[-1][:-2] + ' + %d);' % unit
            return True
        if mnemonic == 'xchg' and parsed[0][0] == 'reg' and parsed[1][0] == 'reg':
            registers[parsed[0][1]], registers[parsed[1][1]] = registers[parsed[1][1]], registers[parsed[0][1]]
            return True
        if mnemonic[0] == 'f' or mnemonic == 'wait':
            return self.float_instruction(mnemonic, parsed)
        return False


# ---------------------------------------------------------------------------------------
# From blocks and jumps to if, while, for and switch


class Shape:
    """The shape of a function: turns its blocks and jumps into if, while, for and switch.

    The blocks are written in the order of their addresses. Before that, find_switch_chains
    and merge_conditions join the blocks that make one switch or one condition. write_range
    writes the blocks between two positions of that order, and calls itself for the body of
    every construct that it finds: write_loop, write_for, write_if and write_switch. A jump
    that fits in no construct becomes a return, a break, a continue or, at last, a goto.

    These methods pass along a context, which is a dict:

    'follow'       the block reached when the range ends: a jump to it needs no statement
    'break_to'     the block that a break leads to
    'continue_to'  the block that a continue leads to
    'skip_exit'    the blocks whose exit is written by the construct around them

    output collects (depth, text) for every line, and ('label', address) where a block
    starts; lines() gives the final lines."""

    def __init__(self, function):
        self.function, self.blocks = function, function.blocks
        self.order = sorted(self.blocks)
        self.find_switch_chains()
        self.merge_conditions()
        self.position = {address: index for index, address in enumerate(self.order)}
        self.find_edges()
        self.open_loops = set()                         # the first blocks of the loops that are being written
        self.returns_written = collections.Counter()    # how many jumps to a block were written as a return
        self.labels = set()
        self.output = []
        self.goto_count = 0

    def successors(self, block, explicit=False):
        """The blocks that may come after a block; with explicit, only the ones that it jumps to."""
        block_exit = block.exit
        if block_exit[0] == 'jmp':
            return [block_exit[1]]
        if block_exit[0] == 'jcc':
            return [block_exit[2]] if explicit else [block_exit[2], block_exit[3]]
        if block_exit[0] == 'fall':
            return [] if explicit else [block_exit[1]]
        if block_exit[0] == 'switch':
            return [case[0] for case in block_exit[2]] + ([block_exit[3]] if block_exit[3] else [])
        return []

    def find_edges(self):
        """Note, for every block, the blocks that lead to it and the ones that jump to it."""
        self.predecessors = collections.defaultdict(set)
        self.jump_sources = collections.defaultdict(set)
        for address in self.order:
            for target in self.successors(self.blocks[address]):
                self.predecessors[target].add(address)
            for target in self.successors(self.blocks[address], True):
                self.jump_sources[target].add(address)

    def comparison_at(self, address):
        """(variable, operator, number) when a block ends by comparing a local variable with a number."""
        block = self.blocks[address]
        if block.exit[0] != 'jcc':
            return None
        condition = block.exit[1]
        if (condition.operator in ('==', '!=', '<', '<=', '>', '>=') and condition.right.value is not None
                and condition.left.kind == 'local'):
            return condition.left.text, condition.operator, to_signed(condition.right.value)
        if condition.operator in ('z', 'nz') and condition.left.kind == 'local':
            return condition.left.text, '==' if condition.operator == 'z' else '!=', 0
        return None

    def find_switch_chains(self):
        """Turn the tests of one variable against numbers into a switch.

        Such tests, one after the other or as a tree, are how the compiler writes a small
        switch. The block of the first test gets the exit of a switch, and the other blocks
        of the chain are taken out of the order."""
        incoming = collections.Counter(
            target for address in self.order for target in self.successors(self.blocks[address]))
        holds = {'==': lambda value, number: value == number, '!=': lambda value, number: value != number,
                 '<': lambda value, number: value < number, '<=': lambda value, number: value <= number,
                 '>': lambda value, number: value > number, '>=': lambda value, number: value >= number}
        for start in list(self.order):
            first_test = self.comparison_at(start)
            if first_test is None or start not in self.order:
                continue
            variable = first_test[0]
            members, numbers, seen = set(), set(), set()

            def walk(address, value):
                """Where a value of the variable ends up, in a list; with None the whole tree is
                read, to collect its blocks and its numbers."""
                for _ in range(200):
                    block = self.blocks.get(address)
                    if block is None:
                        return [address]
                    # after the first one, a block of the chain only tests, and one block leads to it
                    inner = address == start or (not block.statements and incoming[address] == 1
                                                 and block.return_value is None)
                    test = self.comparison_at(address) if inner else None
                    if test and test[0] == variable:
                        _, operator, number = test
                        members.add(address)
                        numbers.add(number)
                        if value is None:
                            if address in seen:
                                return [address]
                            seen.add(address)
                            return walk(block.exit[2], None) + walk(block.exit[3], None)
                        address = block.exit[2] if holds[operator](value, number) else block.exit[3]
                    elif inner and address != start and block.exit[0] == 'jmp':
                        members.add(address)
                        address = block.exit[1]
                    else:
                        return [address]
                return [None]

            walk(start, None)
            if len(numbers) < 2 or max(numbers) - min(numbers) > 300:
                continue
            # one value below the numbers and one above them tell where the default is
            where = {value: walk(start, value)[0] for value in range(min(numbers) - 1, max(numbers) + 2)}
            default = where[min(numbers) - 1]
            cases = collections.OrderedDict()
            for value in range(min(numbers), max(numbers) + 1):
                if where[value] != default:
                    cases.setdefault(where[value], []).append(value)
            if where[max(numbers) + 1] != default or len(cases) < 2 or None in where.values():
                continue
            self.blocks[start].exit = ('switch', Expression(variable), list(cases.items()), default)
            self.order = [address for address in self.order if address == start or address not in members]

    def merge_conditions(self):
        """Join the tests that follow each other.

        Two tests in a row become one condition with && or ||, a test that jumps over a jump
        becomes the opposite test, and a range test joins its switch."""
        changed = True
        while changed:
            changed = False
            incoming = collections.Counter(
                target for address in self.order for target in self.successors(self.blocks[address]))
            for index in range(len(self.order) - 1):
                first, second = self.blocks[self.order[index]], self.blocks[self.order[index + 1]]
                # the second block must be empty, and reached from the first one only
                if (first.exit[0] != 'jcc' or first.exit[3] != second.address or second.statements
                        or incoming[second.address] != 1 or second.return_value is not None):
                    continue
                if (second.exit[0] == 'jmp' and index + 2 < len(self.order)
                        and first.exit[2] == self.order[index + 2]):
                    # "if (c) goto A; goto B; A:" is "if (!c) goto B; A:"
                    first.exit = ('jcc', first.exit[1].negated(), second.exit[1], first.exit[2])
                elif second.exit[0] == 'switch' and first.exit[2] == second.exit[3]:
                    first.exit = second.exit
                elif second.exit[0] != 'jcc':
                    continue
                elif second.exit[2] == first.exit[2]:
                    first.exit = ('jcc', Condition('||', first.exit[1], second.exit[1]), first.exit[2], second.exit[3])
                elif first.exit[2] == second.exit[3]:
                    first.exit = ('jcc', Condition('&&', first.exit[1].negated(), second.exit[1]),
                                  second.exit[2], second.exit[3])
                else:
                    continue
                del self.order[index + 1]
                changed = True
                break

    def only_returns(self, address):
        """Whether a block only returns, or only sets the value and then returns."""
        if address not in self.position or self.blocks[address].statements:
            return False
        block_exit = self.blocks[address].exit
        if block_exit[0] in ('fall', 'jmp') and block_exit[1] in self.position:
            block_exit = self.blocks[block_exit[1]].exit if not self.blocks[block_exit[1]].statements else ('',)
        return block_exit[0] == 'ret'

    def add_line(self, depth, text):
        """Add a line to the output, at a depth of indentation."""
        self.output.append((depth, text))

    def write_return(self, depth, source, target=None):
        """Write the return that ends a block; target is the block that only returns, when the block jumps to one."""
        if target:
            self.returns_written[target] += 1
        value = source.return_value or (self.blocks[target].return_value if target else None)
        self.add_line(depth, 'return %s;' % self.function.final_text(value) if value is not None else 'return;')

    def is_closed(self, start, stop, allowed=None):
        """Whether the blocks after the first one are only reached from inside the range.

        allowed is one more block that may lead into the range."""
        for index in range(start + 1, stop):
            for predecessor in self.predecessors[self.order[index]]:
                if not start <= self.position[predecessor] < stop and predecessor != allowed:
                    return False
        return True

    def last_jump_back(self, index, stop):
        """The position of the last block of a range that jumps back to its first block, or None: the end of a loop."""
        found = [self.position[source] for source in self.jump_sources[self.order[index]]
                 if index <= self.position[source] < stop]
        return max(found) if found else None

    def write_jump(self, target, index, stop, depth, context, source):
        """Write what takes a block to a target: nothing when the target comes next anyway, or
        else a return, a break, a continue or a goto. index is the position of the block."""
        if self.only_returns(target) and source.return_value is not None:
            self.write_return(depth, source, target)
            return
        if index + 1 < stop and target == self.order[index + 1]:
            return
        if index + 1 >= stop and target == context['follow']:
            return
        if target == context['break_to']:
            self.add_line(depth, 'break;')
        elif self.only_returns(target):
            self.write_return(depth, source, target)
        elif target == context['continue_to']:
            self.add_line(depth, 'continue;')
        else:
            self.labels.add(target)
            self.goto_count += 1
            self.add_line(depth, 'goto L_%X;' % target)

    def write_range(self, start, stop, depth, context):
        """Write the blocks from a position of the order up to another one, which is left out."""
        index = start
        while index < stop:
            address = self.order[index]
            block = self.blocks[address]
            # a block that leads to a return is left out when every jump to it was written as that return
            if (self.predecessors[address] and self.returns_written[address] >= len(self.predecessors[address])
                    and block.exit[0] != 'ret'):
                index += 1
                continue
            self.output.append(('label', address))
            if address not in self.open_loops:
                last = self.last_jump_back(index, stop)
                if last is not None and self.is_closed(index, last + 1):
                    index = self.write_loop(index, last, depth, context)
                    continue
            for statement in block.statements:
                self.add_line(depth, statement)
            block_exit = block.exit
            if address in context['skip_exit']:
                pass
            elif block_exit[0] == 'fall':
                self.write_jump(block_exit[1], index, stop, depth, context, block)
            elif block_exit[0] == 'jmp':
                resume = self.write_for(index, stop, depth, context)
                if resume:
                    index = resume
                    continue
                self.write_jump(block_exit[1], index, stop, depth, context, block)
            elif block_exit[0] == 'ret':
                self.write_return(depth, block)
            elif block_exit[0] == 'tail':
                self.add_line(depth, '%s(); // jumps there instead of calling'
                              % self.function.program.function_name(block_exit[1]))
                self.add_line(depth, 'return;')
            elif block_exit[0] == 'jcc':
                resume = self.write_if(index, stop, depth, context)
                if resume:
                    index = resume
                    continue
            elif block_exit[0] == 'switch':
                resume = self.write_switch(index, stop, depth, context)
                if resume:
                    index = resume
                    continue
            else:
                self.add_line(depth, 'asm(%s);' % block_exit[0])
                self.function.unknown_places += 1
            index += 1

    def write_if(self, index, stop, depth, context):
        """Write the conditional jump that ends the block at a position.

        When the blocks after it are the body of an if, or of an if and its else, they are
        written too, and the result is the position after them. Otherwise the jump is written
        as an if around a return, a break, a continue or a goto, and the result is None."""
        block = self.blocks[self.order[index]]
        _, condition, target, otherwise = block.exit
        text = self.function.final_text(condition.as_text())
        if not (index + 1 < stop and otherwise == self.order[index + 1]):
            self.add_line(depth, 'if (%s) {' % text)
            self.write_jump(target, stop, stop, depth + 1, dict(context, follow=None), block)
            self.add_line(depth, '}')
            self.write_jump(otherwise, index, stop, depth, context, block)
            return None
        if target == otherwise:
            return None
        if self.only_returns(target):
            self.add_line(depth, 'if (%s) {' % text)
            self.write_return(depth + 1, block, target)
            self.add_line(depth, '}')
            return None
        inside = target in self.position and index < self.position[target] < stop
        if not inside and target in (context['break_to'], context['continue_to']) and target != context['follow']:
            self.add_line(depth, 'if (%s) {' % text)
            self.add_line(depth + 1, 'break;' if target == context['break_to'] else 'continue;')
            self.add_line(depth, '}')
            return None
        negated = self.function.final_text(condition.negated().as_text())
        if inside and self.is_closed(index, self.position[target]):
            # the jump goes over the blocks before its target: they are the body of the if
            middle = self.position[target]
            last = self.blocks[self.order[middle - 1]]
            # when the body ends with a jump further on, the blocks that it jumps over are the else
            join = last.exit[1] if last.exit[0] == 'jmp' and middle - 1 > index else None
            if (join is not None and last.address not in context['skip_exit']
                    and not (self.only_returns(join) and last.return_value is not None)):
                join_inside = join in self.position and middle < self.position[join] < stop
                else_stop = self.position[join] if join_inside else stop
                if join_inside or join == context['follow']:
                    if self.is_closed(middle, else_stop, self.order[index]):
                        self.add_line(depth, 'if (%s) {' % negated)
                        self.write_range(index + 1, middle, depth + 1, dict(context, follow=join))
                        self.add_line(depth, '} else {')
                        self.write_range(middle, else_stop, depth + 1,
                                         dict(context, follow=join if join_inside else context['follow']))
                        self.add_line(depth, '}')
                        return else_stop
            self.add_line(depth, 'if (%s) {' % negated)
            self.write_range(index + 1, middle, depth + 1, dict(context, follow=target))
            self.add_line(depth, '}')
            return middle
        if not inside and target == context['follow'] and self.is_closed(index, stop):
            # the jump goes to what follows the range: the rest of the range is the body of the if
            self.add_line(depth, 'if (%s) {' % negated)
            self.write_range(index + 1, stop, depth + 1, context)
            self.add_line(depth, '}')
            return stop
        self.add_line(depth, 'if (%s) {' % text)
        self.write_jump(target, stop, stop, depth + 1, dict(context, follow=None), block)
        self.add_line(depth, '}')
        return None

    def write_loop(self, index, last, depth, context):
        """Write the loop from the block at a position to the last block that jumps back to it.

        It is a do-while when the last block tests whether to go on, a while when the first
        block does, and a while (true) otherwise. The result is the position after the loop."""
        head = self.order[index]
        head_block, last_block = self.blocks[head], self.blocks[self.order[last]]
        stop = last + 1
        leave = self.order[stop] if stop < len(self.order) else None
        inner = dict(context, break_to=leave, continue_to=head, follow=head, skip_exit=set())
        self.open_loops.add(head)
        if (last_block.exit[0] == 'jcc' and last_block.exit[2] == head
                and not self.ends_in_switch(index, last, leave)):
            self.add_line(depth, 'do {')
            # a continue goes to the test, when the last block holds nothing else
            self.write_range(index, stop, depth + 1, dict(
                inner, continue_to=last_block.address if not last_block.statements else None, follow=None,
                skip_exit={last_block.address}))
            self.add_line(depth, '} while (%s);' % self.function.final_text(last_block.exit[1].as_text()))
            if last_block.exit[3] != leave:
                self.write_jump(last_block.exit[3], stop, stop, depth, dict(context, follow=None), last_block)
        elif (not head_block.statements and head_block.exit[0] == 'jcc' and head_block.exit[2] == leave
              and index < last and head_block.exit[3] == self.order[index + 1]
              and last_block.exit == ('jmp', head)):
            self.add_line(depth, 'while (%s) {' % self.function.final_text(head_block.exit[1].negated().as_text()))
            self.write_range(index + 1, stop, depth + 1, inner)
            self.add_line(depth, '}')
        else:
            self.add_line(depth, 'while (true) {')
            self.write_range(index, stop, depth + 1, inner)
            self.add_line(depth, '}')
        self.open_loops.discard(head)
        return stop

    def ends_in_switch(self, index, last, leave):
        """Whether the last block of a loop is inside a switch: its other cases jump to what comes after the loop.

        A break in those cases leaves the switch, so the test cannot be the one of a do-while."""
        exits = [self.blocks[self.order[position]].exit for position in range(index, last)]
        return any(block_exit[0] == 'switch' and ('jmp', leave) in exits[number + 1:]
                   for number, block_exit in enumerate(exits))

    def write_for(self, index, stop, depth, context):
        """Write a for loop, when the jump that ends the block at a position starts one.

        The compiler writes a for as: the first assignment, a jump to the test, the step, the
        test, the body, a jump back to the step. The result is the position after the loop,
        or None when the jump does not start a for."""
        target = self.blocks[self.order[index]].exit[1]
        if not (index + 1 < stop and target in self.position and self.position[target] > index + 1):
            return None
        step = self.order[index + 1]
        test = self.position[target]
        last = self.last_jump_back(index + 1, stop)
        if last is None or test > last or self.blocks[self.order[last]].exit != ('jmp', step):
            return None
        loop_stop = last + 1
        leave = self.order[loop_stop] if loop_stop < len(self.order) else None
        test_block = self.blocks[target]
        step_blocks = [self.blocks[self.order[position]] for position in range(index + 1, test)]
        if (test_block.statements or test_block.exit[0] != 'jcc' or test_block.exit[2] != leave
                or any(block.exit[0] != 'fall' for block in step_blocks)):
            return None
        if (test + 1 > last or test_block.exit[3] != self.order[test + 1]
                or not self.is_closed(index + 1, loop_stop, self.order[index])):
            return None
        # the assignment that was just written, when there is one, moves into the for;
        # there the statements lose their final ";" and keep their marks
        first = ''
        if (self.output and self.output[-1][0] == depth and self.blocks[self.order[index]].statements
                and re.fullmatch(r'[\w\[\]]+ = [^;]+;\x06\d+\x07', self.output[-1][1])):
            first = self.output.pop()[1].replace(';\x06', '\x06')
        steps = ', '.join(statement.replace(';\x06', '\x06')
                          for block in step_blocks for statement in block.statements)
        self.add_line(depth, 'for (%s; %s; %s) {' % (
            first, self.function.final_text(test_block.exit[1].negated().as_text()), steps))
        self.open_loops.add(step)
        self.write_range(test + 1, loop_stop, depth + 1,
                         dict(context, break_to=leave, continue_to=step, follow=step, skip_exit=set()))
        self.open_loops.discard(step)
        self.add_line(depth, '}')
        return loop_stop

    def write_switch(self, index, stop, depth, context):
        """Write the switch that ends the block at a position.

        When the blocks of its cases come right after it, in order, they are written inside
        the switch, and the result is the position after them. Otherwise every case is
        written as a goto, and the result is None."""
        block = self.blocks[self.order[index]]
        _, expression, cases, default = block.exit
        text = self.function.final_text(expression)
        labels = sorted({target for target, _ in cases} | ({default} if default else set()),
                        key=lambda target: self.position.get(target, -1))
        in_order = (bool(cases)
                    and all(target in self.position and index < self.position[target] <= stop for target in labels)
                    and self.position[labels[0]] == index + 1)
        after = None
        if in_order:
            # the cases leave the switch with a jump past the last label; without such a jump
            # the default, when it comes last, is simply the code after the switch
            last = self.position[labels[-1]]
            exits = collections.Counter()
            for position in range(index + 1, last if default == labels[-1] else stop):
                block_exit = self.blocks[self.order[position]].exit
                if block_exit[0] == 'jmp' and (
                        block_exit[1] not in self.position or self.position[block_exit[1]] > last
                        or block_exit[1] == default == labels[-1]):
                    exits[block_exit[1]] += 1
                    if default != labels[-1]:
                        break
            if default == labels[-1] and exits.get(default, 0) >= max(exits.values(), default=0):
                after, labels = default, labels[:-1]
            elif exits:
                after = max(exits, key=lambda target: exits[target])
            else:
                after = context['follow']
            inside = after in self.position and last <= self.position[after] <= stop
            if not labels or (not inside and after != context['follow']):
                in_order = False
        if in_order:
            # between the labels, a block must be reached from inside the switch only
            body_stop = self.position[after] if inside else stop
            for position in range(index + 1, body_stop):
                if self.order[position] not in labels and not all(
                        index < self.position[predecessor] < body_stop
                        for predecessor in self.predecessors[self.order[position]]):
                    in_order = False
        if not in_order:
            self.add_line(depth, 'switch (%s) {' % text)
            for target, values in cases:
                self.labels.add(target)
                self.add_line(depth, '%s goto L_%X;' % (' '.join('case %d:' % value for value in values), target))
            if default:
                self.labels.add(default)
                self.add_line(depth, 'default: goto L_%X;' % default)
            self.add_line(depth, '}')
            self.goto_count += 1
            return None
        self.add_line(depth, 'switch (%s) {' % text)
        values_of = dict(cases)
        for number, label in enumerate(labels):
            for value in values_of.get(label, ()):
                self.add_line(depth, 'case %d:' % value)
            if label == default:
                self.add_line(depth, 'default:')
            next_position = self.position[labels[number + 1]] if number + 1 < len(labels) else body_stop
            follow = labels[number + 1] if number + 1 < len(labels) else after
            self.write_range(self.position[label], next_position, depth + 1,
                             dict(context, break_to=after, follow=follow, skip_exit=set()))
        self.add_line(depth, '}')
        if body_stop == stop and after != context['follow']:
            self.write_jump(after, stop, stop, depth, context, block)
        return body_stop

    def lines(self):
        """The lines of the body of the function, as (depth, text)."""
        self.write_range(0, len(self.order), 1,
                         {'follow': None, 'break_to': None, 'continue_to': None, 'skip_exit': set()})
        lines = []
        for depth, text in self.output:
            # for a label, text is the address of the block: it is written when a goto leads there
            if depth == 'label':
                if text in self.labels:
                    lines.append((0, 'L_%X:' % text))
            else:
                lines.append((depth, text))
        while lines and lines[-1] == (1, 'return;'):
            lines.pop()
        # "} else { if (...) { ... } }" reads better as "} else if (...) {"
        changed = True
        while changed:
            changed = False
            for index in range(len(lines) - 1):
                depth = lines[index][0]
                if (lines[index][1] != '} else {' or lines[index + 1][0] != depth + 1
                        or not lines[index + 1][1].startswith('if (')):
                    continue
                closing = index + 2
                while closing < len(lines) and not (lines[closing][0] == depth + 1 and lines[closing][1] == '}'):
                    if lines[closing][0] <= depth:
                        break
                    closing += 1
                if (closing + 1 < len(lines) and lines[closing] == (depth + 1, '}')
                        and lines[closing + 1] == (depth, '}')):
                    lines[index] = (depth, '} else ' + lines[index + 1][1])
                    lines[index + 2:closing + 2] = [(inner_depth - 1, text)
                                                    for inner_depth, text in lines[index + 2:closing + 1]]
                    del lines[index + 1]
                    changed = True
                    break
        return lines


def render(function):
    """The draft of a function, as text.

    It also notes in the function what the commands report about it: whether it returns a
    value, how many gotos it needs, and the calls and the statements of the original that
    the draft has lost or written more than once."""
    program = function.program
    shape = Shape(function)
    # a value left in eax counts only where the function returns right after
    for block in function.blocks.values():
        if block.return_value is not None and not (block.exit[0] == 'ret' or shape.only_returns(block.exit[1])):
            block.return_value = None
    function.returns_value = any(function.blocks[address].return_value is not None for address in shape.order)
    lines = shape.lines()
    head = '%s %s(%s)' % ('int' if function.returns_value else 'void', program.function_name(function.start),
                          function.heading())
    notes = []
    if function.is_method:
        notes.append('method of %s' % (function.this.text[1:] if function.this.kind == 'addr' else 'an object'))
    if function.unknown_places:
        notes.append('%d places not understood' % function.unknown_places)
    draft = ['// %08X%s' % (function.start, ('  ' + ', '.join(notes)) if notes else ''), head + ' {']
    by_type = collections.defaultdict(list)
    for name in sorted(function.locals, key=lambda local: int(local[6:], 16)):
        if name not in function.this_copies:
            if name in function.float_locals:
                type_name = 'float'
            else:
                # a cast tells where a word is read with its sign: the variable has none
                type_name = {1: 'byte', 2: 'uint16', 8: 'double'}.get(function.locals[name], 'int')
            by_type[type_name].append(name)
    for type_name, names in by_type.items():
        draft.append('\t%s %s;' % (type_name, ', '.join(names)))
    if by_type:
        draft.append('')
    draft.extend('\t' * depth + text for depth, text in lines)
    draft.append('}')
    function.goto_count = shape.goto_count
    text = '\n'.join(draft)
    # the self-check: the draft must hold every call and every statement once
    written_calls = collections.Counter(int(number) for number in CALL_MARK_RE.findall(text))
    function.lost_calls = [number for number in function.calls if written_calls[number] == 0]
    function.repeated_calls = [number for number in function.calls if written_calls[number] > 1]
    written_statements = collections.Counter(int(number) for number in STATEMENT_MARK_RE.findall(text))
    numbers = range(1, function.statement_count + 1)
    function.lost_statements = sum(1 for number in numbers if written_statements[number] == 0)
    function.repeated_statements = sum(1 for number in numbers if written_statements[number] > 1)
    text = fold_switches(fold_new(fold_copies(STATEMENT_MARK_RE.sub('', CALL_MARK_RE.sub('', text)))))
    return name_fields(fold_arrays(text, function), program)


NEW_RE = re.compile(r'\n(\t*)(local_[0-9A-F]+) = operator_new\(\d+\);\n\1if \(\2\) \{\n'
                    r'\1\t(local_[0-9A-F]+) = \2->(\w+\(.*\));\n\1\} else \{\n\1\t\3 = 0;\n\1\}'
                    r'((?:\n\1local_[0-9A-F]+ = local_[0-9A-F]+;){0,2})')


def fold_new(text):
    """Write "variable = new Class(...)" for the memory, the constructor and the copies that the compiler made of it."""
    dropped = []

    def fold(match):
        indent, memory, result, constructor, copies = match.groups()
        chain = [memory, result]
        copies = re.findall(r'(local_[0-9A-F]+) = (local_[0-9A-F]+);', copies)
        while copies and copies[0][1] == chain[-1]:
            chain.append(copies.pop(0)[0])
        # only the last variable may be used by the rest of the function
        inside = match.group()
        for name in chain[:-1]:
            if len(re.findall(r'\b%s\b' % name, text)) != len(re.findall(r'\b%s\b' % name, inside)) + 1:
                return inside
        dropped.extend(chain[:-1])
        rest = ''.join('\n%s%s = %s;' % (indent, target, source) for target, source in copies)
        return '\n%s%s = new %s;%s' % (indent, chain[-1], constructor, rest)

    result = NEW_RE.sub(fold, text)
    for name in dropped:
        result = undeclare(result, name)
    return result


SWITCH_RE = re.compile(r'(\n\t*)(local_[0-9A-F]+) = (.+);(?:\1\2(--| -= (\d+));)?\1switch \(\2\) \{')


def fold_switches(text):
    """Write "switch (value)" where the original first copies the value to a variable of its own.

    When the first case is not 0 the original also takes its number away from the copy: the cases get it back."""
    position = 0
    while True:
        match = SWITCH_RE.search(text, position)
        if not match:
            return text
        indent, name, value, less, first = match.groups()
        # the declaration, the copy and the switch: nothing else may use the variable
        if len(re.findall(r'\b%s\b' % name, text)) != (4 if less else 3):
            position = match.end()
            continue
        end = text.index(indent + '}', match.end())
        cases = text[match.end():end]
        if less:
            cases = re.sub(r'(%scase )(-?\d+):' % indent,
                           lambda case: '%s%d:' % (case.group(1), int(case.group(2)) + int(first or 1)), cases)
        text = undeclare('%s%sswitch (%s) {%s%s' % (text[:match.start()], indent, value, cases, text[end:]), name)
        position = 0


def undeclare(text, name):
    """Take a variable that is not used any more out of the declarations at the start of a draft."""
    text = re.sub(r'(\n\t\w+ (?:local_[0-9A-F]+, )*)%s, ' % name, r'\1', text, count=1)
    text = re.sub(r'(\n\t\w+ local_[0-9A-F]+(?:, local_[0-9A-F]+)*), %s;' % name, r'\1;', text, count=1)
    text = re.sub(r'\n\t\w+ %s;' % name, '', text, count=1)
    # without declarations the empty line after them goes too
    return re.sub(r'\{\n\n', '{\n', text, count=1)


COPY_RE = re.compile(r'(\t*)(\S+?)(\.|->)m_4 = (.+?)(\.|->)m_4;')


INDEXED_LOCAL_RE = re.compile(r'(byte|word|dword) ptr \[ebp\+e\w\w(?:\*\d)?-([0-9A-F]+)h?\]')
SET_LOCAL_RE = re.compile(r'\n(\t+)local_([0-9A-F]+) = [^;]+;')
LOCAL_SIZES = {'byte': 1, 'uint16': 2, 'int': 4, 'float': 4, 'double': 8}


def filled_in_a_row(text, name):
    """The variables that the statements after the first one that sets a variable set, one after the other."""
    places, match = [], re.compile(r'\n(\t+)local_(%s) = [^;]+;' % name).search(text)
    depth = match and match.group(1)
    while match and match.group(1) == depth:
        places.append(int(match.group(2), 16))
        match = SET_LOCAL_RE.match(text, match.end())
    return places


def find_lists(text, function):
    """The lists that a function keeps on the stack: {how far below ebp the list is: the size of an element}."""
    program, lists = function.program, {}
    for address in program.addresses_between(function.start, program.next_function(function.start)):
        match = INDEXED_LOCAL_RE.search(program.instructions[address][1])
        if match:
            lists[int(match.group(2), 16)] = {'byte': 1, 'word': 2, 'dword': 4}[match.group(1)]
    # a list that is only given to a function has no index: more than three statements in a row fill it. The
    # ones of changeMaps are left as they are: tables.py turns them into the changes that they stand for
    given = '\n'.join(line for line in text.split('\n') if 'changeMaps(' not in line)
    for name in sorted(set(re.findall(r'&local_([0-9A-F]+)\b', given))):
        places = filled_in_a_row(text, name)[:4]
        steps = {one - other for one, other in zip(places, places[1:])}
        if len(places) == 4 and len(steps) == 1 and steps <= {1, 2, 4}:
            lists.setdefault(places[0], steps.pop())
    return lists


def join_lists(lists, types, alone):
    """The lists that are a part of another one, that the function reaches from an element that is not the first.

    types holds the size of each local variable, alone the ones that are also used without an index. The result
    is {how far below ebp the part is: the same for the whole list}."""
    parts = {}
    for offset, element in sorted(lists.items(), reverse=True):
        if offset in alone:
            continue
        near = [one for one in lists if one != offset and abs(one - offset) <= 2 * element and one not in parts]
        if set(near) & alone or any(one > offset for one in near):
            parts[offset] = max(set(near) & alone or near)
        elif any(0 < offset - one <= element for one in types if one not in lists):
            # another variable is in its place: it is a list of bytes that is filled as one number, further on
            parts[offset] = next(one for one in sorted(alone, reverse=True) if one < offset and types[one] > element
                                 and types.get(one - element) == element)
    return parts


def fold_arrays(text, function):
    """Write the lists that a function keeps on the stack as arrays: "byte local_C[8]".

    The original fills a list one element at a time, and each of them looks like a variable of its
    own: local_C, local_B, local_A... The instructions that use an index tell which ones are lists."""
    lists = find_lists(text, function)
    if not lists:
        return text
    types = {int(name[6:], 16): LOCAL_SIZES[line.split()[0]] for line in text.split('\n')
             if re.match(r'\t(?:%s) local_[0-9A-F]+[,;]' % '|'.join(LOCAL_SIZES), line)
             for name in re.findall(r'local_[0-9A-F]+', line)}
    head, body = text[:text.index('{\n') + 1], text[text.index('{\n') + 1:]
    if types:
        head, body = text[:text.index('\n\n')], text[text.index('\n\n'):]
    alone = {offset for offset in types if re.search(r'\blocal_%X\b(?!\[)' % offset, body)}
    parts = join_lists(lists, types, alone)
    for part, whole in parts.items():
        lists.setdefault(whole, lists[part])
    declared = {}
    for offset, element in sorted(lists.items(), reverse=True):
        if offset in parts:
            continue
        # how large it is: as far as the statements that fill it go, or else as far as the next variable
        size, filled = 0, filled_in_a_row(body, '%X' % offset)
        for number, place in enumerate(filled, 1):
            step = place - filled[number] if number < len(filled) else 0
            size += step if step in (1, 2, 4) else types.get(place, element)
            if step not in (1, 2, 4):
                filled = filled[:number]
                break
        if size <= element:
            size = offset - max((one for one in types if one < offset and one not in parts), default=0)
        name = 'local_%X' % offset
        if filled and len(filled) < size // element:
            # it starts with zeros, some of them set together
            zeros = ''.join(r'\n%slocal_%X = 0;' % ('\\1' if number else r'(\t+)', place)
                            for number, place in enumerate(filled))
            body = re.sub(zeros, r'\n\1memset(LIST, 0, %d);' % size, body)

        def member(match, name=name, offset=offset, element=element):
            """An element of the list, for a variable that is one: with its address, its index or a new value."""
            address, place, index, assigned = match.groups()
            number = (offset - int(place, 16)) // element
            if index:
                index = index[1:-1]
                if number:
                    index = '%s %s %d' % (index, '+' if number > 0 else '-', abs(number))
                return '%s%s[%s]' % (address, name, index)
            if address:
                return '&%s[%d]' % (name, number) if number else name
            text_, size = '%s[%d]' % (name, number), types.get(int(place, 16), element)
            if size > element and not assigned:
                text_ = '%s(&%s)' % (ACCESS_NAMES[size], text_)
            return text_ + (assigned or '')

        members = {offset} | {one for one in alone if offset - size < one <= offset}
        members |= {part for part, whole in parts.items() if whole == offset}
        body = re.sub(r'(&?)\blocal_(%s)\b(?:(\[(?:[^\[\]]|\[[^\[\]]*\])*\])|( = (?!=))?)' % '|'.join(
            '%X' % one for one in sorted(members)), member, body).replace('(LIST,', '(%s,' % name)
        for one in members:
            head = undeclare(head + '\n', 'local_%X' % one)[:-1]
        declared.setdefault({1: 'byte', 2: 'uint16', 4: 'int'}[element], []).append(
            '%s[%d]' % (name, size // element))
    lines = ''.join('\n\t%s %s;' % (type_name, ', '.join(names)) for type_name, names in declared.items())
    return head + lines + (body if types else '\n' + body)


def fold_copies(text):
    """Write as one line the copy of a step of the player, that the original copies four bytes at a time.

    When the copy goes to the stack, it is the argument of the call that follows."""
    lines = text.split('\n')
    for index in range(len(lines) - 4, 0, -1):
        match = COPY_RE.fullmatch(lines[index])
        if not match:
            continue
        depth, target, arrow, source, source_arrow = match.groups()
        rest = ['%s%s%sm_%X = %s%sm_%X;' % (depth, target, arrow, offset, source, source_arrow, offset)
                for offset in (8, 12, 16)]
        first = re.fullmatch(r'%s(\S+) = (.+);' % depth, lines[index - 1])
        if lines[index + 1:index + 4] != rest or not first:
            continue
        # the first line copies the first field, or the whole when it has no name
        starts = ('*' + target,) if arrow == '->' else (target, target + '.')
        if not first.group(1).startswith(starts) or source.lstrip('*&') not in first.group(2):
            continue
        source = source if source_arrow == '.' else '*' + source
        call = index + 4
        if target == 'esp' and call < len(lines) and '(stack' in lines[call]:
            lines[call] = lines[call].replace('(stack', '(' + source, 1)
            lines[index - 1:index + 4] = []
        elif target != 'esp':
            lines[index - 1:index + 4] = ['%s%s = %s;' % (depth, target if arrow == '.' else '*' + target, source)]
    return '\n'.join(lines)


def name_fields(text, program):
    """Name the fields that a function reaches through a variable that only holds the address of objects of one kind.

    "local_8->m_24" becomes "local_8->a" after "local_8 = &heightPlanes[local_9];"."""
    types = {name: type_name for name, _, _, type_name in program.described.values() if type_name}
    for pointer in sorted(set(re.findall(r'\b(local_[0-9A-F]+)->m_', text))):
        values = [re.fullmatch(r'&([\w.]+)(?:\[(?:(?!\]\.).)*\])?', value)
                  for value in re.findall(r'\b%s = (.+);' % pointer, text) if value != '0']
        kinds = {types.get(value.group(1)) if value else None for value in values}
        if len(kinds) != 1 or None in kinds:
            continue
        fields = program.structures[kinds.pop()].fields
        text = re.sub(r'\b%s->(m_([0-9A-F]+))\b' % pointer, lambda match: '%s->%s' % (
            pointer, fields.get(int(match.group(2), 16), match.groups())[0]), text)
    return text


# ---------------------------------------------------------------------------------------
# Scenes and commands


def installed_by(program, start):
    """The functions that a function puts in pointers to functions: [(pointer, function)]."""
    found = []
    for address in program.addresses_between(start, program.next_function(start)):
        mnemonic, operands = program.instructions[address]
        match = POINTER_SET_RE.fullmatch(operands) if mnemonic == 'mov' else None
        if match and int(match.group(2), 16) in program.function_start_set:
            found.append((int(match.group(1), 16), int(match.group(2), 16)))
    return found


def archives_of(program, start):
    """The RESOURCE files that a function names, in the order of its code."""
    found = []
    for address in program.addresses_between(start, program.next_function(start)):
        mnemonic, operands = program.instructions[address]
        if mnemonic == 'push' and re.fullmatch(r'[0-9A-F]+h', operands):
            value = parse_number(operands)
            if program.rdata_range[0] <= value < program.rdata_range[1]:
                text = program.executable.read_string(value)
                if text and re.match(r'L?"RESOURCE\.\w+"', text) and text.strip('L"') not in found:
                    found.append(text.strip('L"'))
    return found


def find_scenes(program):
    """The scenes of the game and the code that each chapter shares, in the order of their code.

    The code of a room starts with the function that enters it, the one that loads its archive
    and the one that installs its functions: the only ones that set the pointer sceneDraw. The
    code of a chapter comes before its first room, and starts at the function that symbols.txt
    calls runChapterN; its functions for the items are installed by setUpItemsNNN. Every scene
    is a dict:

    name        "A01" for the room of RESOURCE.A01, "A00" for the code of chapter 1
    start, end  the addresses between which its code lies
    functions   the functions there
    archives    the RESOURCE files that they name
    installed   {number of a room: [(pointer, function)]}"""
    by_name = {name: address for address, name in program.symbols.items()}
    scenes = []
    for index, start in enumerate(program.function_starts):
        installed = installed_by(program, start)
        if index >= 2 and any(pointer == by_name.get('sceneDraw') for pointer, _ in installed):
            name = archives_of(program, program.function_starts[index - 1])[0].split('.')[1]
            scenes.append({'name': name, 'start': program.function_starts[index - 2],
                           'installed': {room_number(name): installed}, 'installer': start})
    for name, address in by_name.items():
        match = re.fullmatch(r'runChapter(\d)', name)
        if match:
            scenes.append({'name': '%c00' % (64 + int(match.group(1))), 'start': address, 'installed': {}})
    scenes.sort(key=lambda scene: scene['start'])
    for number, scene in enumerate(scenes):
        if number + 1 < len(scenes):
            scene['end'] = scenes[number + 1]['start']
        else:
            last = max(start for _, start in scene['installed'][room_number(scene['name'])])
            scene['end'] = program.next_function(last)
        scene['functions'] = [start for start in program.function_starts if scene['start'] <= start < scene['end']]
        scene['archives'] = sorted({archive for start in scene['functions'] for archive in archives_of(program, start)})
        for symbol, address in by_name.items():
            match = re.fullmatch(r'setUpItems(\d+)', symbol)
            if match and address in scene['functions']:
                scene['installed'][int(match.group(1))] = installed_by(program, address)
    return scenes


def room_number(name):
    """The number of a room from the name of its archive: 101 for A01."""
    return (ord(name[0]) - 64) * 100 + int(name[1:])


def player_actions(program, scene):
    """What the player does to get the functions of a scene called: {address: ['look DOOR', ...]}.

    RESOURCE.TAB gives, for the objects of a room, the number of the function of each action.
    The scene puts its functions, by number, in the array that symbols.txt calls "functions".
    The rooms 100, 200... are the inventories: their objects are the items of the chapter."""
    table = next((address for address, variable in program.described.items() if variable[0] == 'functions'), None)
    actions = collections.defaultdict(list)
    for room, installed in scene['installed'].items():
        by_number = {(pointer - table) // 4: function for pointer, function in installed
                     if table is not None and table <= pointer < table + 1200}
        texts, data = program.text_records, program.rooms.get(room, {'actions': (), 'items': ()})
        inventory = room == files.inventory_room(room)

        def owner(number):
            name = files.object_name(texts, room, number) or 'object %d' % number
            return 'the item ' + name if inventory else name

        for thing, verb, number, _ in data['actions']:
            if number in by_number:
                verb = files.VERBS.get(verb, 'action %d on' % verb)
                actions[by_number[number]].append('%s %s' % (verb, owner(thing)))
        for thing, item, number, _ in data['items']:
            if number in by_number:
                name = files.item_name(texts, room, item)
                actions[by_number[number]].append('use the item %s with %s' % (name, owner(thing)))
    return actions


def scene_draft(program, scene):
    """The drafts of the functions of a scene, between a header and a summary, as one text."""
    drafts = lift_functions(program, scene['functions'])
    actions = player_actions(program, scene)
    # a line before a draft tells what the player does to get the function called
    drafts = [(function, text if function is None or function.start not in actions
               else '// %s\n%s' % ('; '.join(actions[function.start]), text)) for function, text in drafts]
    lines = ['// Draft made by lift.py from the original program: scene %s, that reads %s' % (
                 scene['name'], ', '.join(scene['archives']) or 'no archive'),
             '// %d functions from %X to %X' % (len(drafts), scene['start'], scene['end'])]
    for room, installed in scene['installed'].items():
        lines.append('// The functions that it installs for room %d:' % room)
        for pointer, start in installed:
            lines.append('//   %s = %s%s' % (program.global_name(pointer), program.function_name(start),
                                            '  // ' + '; '.join(actions[start]) if start in actions else ''))
    lines.append('')
    for _, text in drafts:
        lines.append(text + '\n')
    lines.append('// %d functions, %d with something not understood, %d with goto' % (
        len(drafts), sum(1 for function, _ in drafts if function is None or function.unknown_places),
        sum(1 for function, _ in drafts if function is not None and function.goto_count)))
    return '\n'.join(lines) + '\n'


def lift_functions(program, starts):
    """The drafts of the functions that start at some addresses: [(Function, text)].

    A function that the tool cannot read gives (None, a line that tells the error)."""
    drafts = []
    for start in starts:
        try:
            function = program.function(start)
            text = render(function)
            drafts.append((function, text))
        except Exception as error:  # a function that the tool cannot read is reported, not hidden
            drafts.append((None, '// %08X  NOT READ: %s: %s' % (start, type(error).__name__, error)))
    return drafts


def saved_variable_lines(program):
    """One line for each variable that the game saves: address, size and original name."""
    lines = []
    for address in program.saved_addresses:
        size, name, is_object = program.saved_variables[address]
        lines.append('%X %6d %s%s' % (address, size, name,
                                      '  (object, name taken from its frame)' if is_object else ''))
    return lines


def load_program(game):
    """Read the program of the game, with its texts, its rooms and the names of symbols.txt."""
    exe = os.path.join(game, 'The Next Big Thing.exe')
    if not os.path.exists(exe):
        sys.exit('%s: The Next BIG Thing is not in this folder. Name its folder with --game' % game)
    dumpbin, undname = find_tool('dumpbin.exe'), find_tool('undname.exe')
    if not os.path.exists(os.path.join(CACHE_FOLDER, 'code.asm')) and not dumpbin:
        sys.exit('dumpbin.exe not found: it comes with the C++ tools of Visual Studio')
    executable = Executable(exe)
    return Program(executable, load_listing(exe, dumpbin, executable), load_imports(exe, dumpbin, undname),
                   Symbols(os.path.join(TOOL_FOLDER, 'symbols.txt')), files.load_texts(game), files.load_rooms(game))


def main():
    """Read the program and run the command of the command line."""
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=('scenes', 'scene', 'func', 'api', 'stats', 'names', 'rooms'))
    parser.add_argument('what', nargs='*',
                        help='a scene (archive name, number or "all"), the addresses of functions, '
                             'or the address where stats starts')
    parser.add_argument('--game', default=DEFAULT_GAME_FOLDER, help='folder of the game')
    parser.add_argument('-o', '--output', help='file to write, or with "scene all" the folder of the drafts')
    args = parser.parse_args()

    program = load_program(args.game)
    lines = []

    if args.command == 'func':
        for _, text in lift_functions(program, [int(word, 16) for word in args.what]):
            lines.append(text + '\n')

    elif args.command == 'scenes':
        for number, scene in enumerate(find_scenes(program), 1):
            lines.append('%2d  %s  %X-%X  %3d functions, %2d installed  %s' % (
                number, scene['name'], scene['start'], scene['end'], len(scene['functions']),
                sum(len(installed) for installed in scene['installed'].values()), ' '.join(scene['archives'])))

    elif args.command == 'scene':
        scenes = find_scenes(program)
        if not args.what:
            sys.exit('scene: give the archive name of a scene, its number, or "all"')
        key = args.what[0]
        if key == 'all':
            folder = args.output or os.path.join(TOOL_FOLDER, 'out')
            os.makedirs(folder, exist_ok=True)
            args.output = None
            total = 0
            for scene in scenes:
                text = scene_draft(program, scene)
                name = 'scene_%s.cpp' % scene['name']
                open(os.path.join(folder, name), 'w', encoding='utf-8', newline='\n').write(text)
                total += text.count('\n')
                # the last line of a draft is its summary
                lines.append('%-22s %5d lines  %s' % (name, text.count('\n'), text.rstrip().split('\n')[-1][3:]))
            before = [start for start in program.function_starts if start < scenes[0]['start']]
            text = '// Draft made by lift.py: the engine and the code shared by the scenes\n\n' + \
                '\n'.join(draft + '\n' for _, draft in lift_functions(program, before))
            open(os.path.join(folder, 'before_scenes.cpp'), 'w', encoding='utf-8', newline='\n').write(text)
            # tables.py reads the saved variables next to the drafts
            names = '\n'.join(saved_variable_lines(program)) + '\n'
            open(os.path.join(folder, 'saved_names.txt'), 'w', encoding='utf-8', newline='\n').write(names)
            lines.append('%-22s %5d lines  %d functions' % ('before_scenes.cpp', text.count('\n'), len(before)))
            lines.append('%d scenes, %d lines in %s' % (len(scenes), total + text.count('\n'), folder))
        else:
            if key.isdigit():
                found = scenes[int(key) - 1:int(key)] if int(key) else []
            else:
                found = [candidate for candidate in scenes if candidate['name'] == key.upper().split('.')[-1]]
            if not found:
                sys.exit('scene %s: not found. "python lift.py scenes" lists them' % key)
            lines.append(scene_draft(program, found[0]).rstrip('\n'))

    elif args.command == 'rooms':
        count = 0
        for scene in find_scenes(program):
            actions = player_actions(program, scene)
            if actions:
                lines.append(scene['name'])
                for start in sorted(actions):
                    count += 1
                    lines.append('  %-12s %s' % (program.function_name(start), '; '.join(actions[start])))
        lines.append('%d functions' % count)

    elif args.command == 'names':
        lines += saved_variable_lines(program)

    elif args.command == 'stats':
        last = find_scenes(program)[-1]['end']
        first = parse_number(args.what[0]) if args.what else GAME_CODE_START
        game = [start for start in program.function_starts if first <= start < last]
        drafts = lift_functions(program, game)
        read = [function for function, _ in drafts if function is not None]
        total = sum(len(function.addresses) for function in read)
        lines.append('functions: %d, not read at all: %d' % (len(drafts), len(drafts) - len(read)))
        lines.append('instructions in them: %d' % total)
        understood = sum(1 for function in read if not function.unknown_places)
        lines.append('functions fully understood: %d (%.1f%%)' % (understood, 100.0 * understood / len(drafts)))
        lines.append('places not understood: %d in %d functions' % (
            sum(function.unknown_places for function in read), sum(1 for function in read if function.unknown_places)))
        lines.append('functions that still need a goto: %d' % sum(1 for function in read if function.goto_count))
        calls = sum(len(function.calls) for function in read)
        lines.append(
            'calls of the original: %d; lost in the drafts: %d; written more than once: %d (in %d functions)' % (
                calls, sum(len(function.lost_calls) for function in read),
                sum(len(function.repeated_calls) for function in read),
                sum(1 for function in read if function.lost_calls or function.repeated_calls)))
        lines.append('statements: %d; lost in the drafts: %d; written more than once: %d' % (
            sum(function.statement_count for function in read), sum(function.lost_statements for function in read),
            sum(function.repeated_statements for function in read)))
        problems = collections.Counter()
        for function, text in drafts:
            for word in re.findall(r'asm\((\w+)', text):
                problems[word] += 1
            if function is None:
                problems[text.split('NOT READ: ')[1][:40]] += 1
        lines.append('most common problems: %s' % ', '.join('%s %d' % item for item in problems.most_common(14)))

    elif args.command == 'api':
        uses = collections.defaultdict(list)
        game = [start for start in program.function_starts if start >= GAME_CODE_START]
        for _, text in lift_functions(program, game):
            for name, arguments in re.findall(r'((?:\w+\.)?sub_[0-9A-F]+|\w+\.\w+|\w+)\(([^()]*)\)', text):
                uses[name].append(arguments)
        rows = []
        for name, calls in uses.items():
            match = re.search(r'sub_([0-9A-F]+)$', name)
            if (match and int(match.group(1), 16) < GAME_CODE_START) or any(
                    name.endswith('.' + imported.name) or name == imported.name
                    for imported in program.imports.values()):
                common = collections.Counter(calls).most_common(2)
                rows.append((len(calls), name, common))
        for count, name, common in sorted(rows, reverse=True):
            lines.append('%5d  %-44s %s' % (count, name, '   '.join(
                '(%s) x%d' % (arguments[:50], times) for arguments, times in common)))

    text = '\n'.join(lines) + '\n'
    if args.output:
        open(args.output, 'w', encoding='utf-8', newline='\n').write(text)
        print('written %s: %d lines' % (args.output, text.count('\n')))
    else:
        sys.stdout.reconfigure(encoding='utf-8', errors='replace')
        sys.stdout.write(text)


if __name__ == '__main__':
    main()
