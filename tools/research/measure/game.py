"""Reads the player of the running DXHRDC.exe. Only reads: nothing is written into the game, and no key is pressed or watched.

Addresses are those of Ghidra, for the Director's Cut of 2013. The exe is moved in memory at each start, which is added here.
"""
import ctypes
import math
import re
import struct
import sys

BASE, END = 0x400000, 0x2000000  # where the exe believes to be
METRE = 316.056  # units
PER_SECOND = 30 / METRE  # from units per frame of 1/30 s to m/s

# Places that --also can start from, and that the columns below use
PLACES = {
    'player': '[[0x1A07B1C]]',  # what belongs to the player
    'instance': '[player+4]',
    'object': '[instance+0x4C]',  # data of the object
    'actor': '[[instance+0x58]+0x14]',  # as 0x788070 finds it
    'controller': '[actor+0x44]',  # NsPlayerController
    'physics': '[actor+0x5C]',
    'info': '[0x1CADF3C]',  # GlobalPlayerInfo
}
COLUMNS = (  # of each frame
    ('clock', 'controller+0x94:f'),  # seconds since the last jump. Goes on by the time of the frame
    ('x', 'instance+0x20:f'), ('y', 'instance+0x24:f'), ('z', 'instance+0x28:f'),
    ('yaw', 'instance+0x38:f'),
    ('vx', 'instance+0x2B0:f'), ('vy', 'instance+0x2B4:f'),  # only in the air
    ('side', '[player+0x40]:f'), ('back', '[player+0x40]+4:f'),  # input, whatever the keys are: -1 to 1
    ('crouched', 'actor+0xC0:i'),  # 2, or 1 standing
    ('air', 'physics+0xC:i'),  # 0 on the ground
    ('gravity', 'physics+0x78:f'),
    ('used', 'controller+0x374:f'),  # part of the sprint, 0 to 1
    ('request', 'controller+0x384:f'),  # seconds for which a press of the sprint key still waits
)
# Values that the game has loaded, as m, s and degrees. Shown next to what was measured
LOADED = (
    ('walk', 'info+0xC:f', 1 / METRE), ('speed up', 'info+0x10:f', 1 / METRE), ('slow down', 'info+0x14:f', 1 / METRE),
    ('sprint', 'info+0x50:f', 1 / METRE), ('sprint side', 'info+0x70:f', 1 / METRE),
    ('air crouched', 'object+0x64:f', 1 / METRE), ('air', 'object+0x74:f', 1 / METRE), ('air sprint', 'object+0x78:f', 1 / METRE),
    ('air rest', 'info+0xC68:f', 1), ('jump', 'info+0xC80:f', 1 / METRE),
    ('rise', '0xAA69B8:f', -30 * PER_SECOND), ('fall', 'object+0x728:f', -30 * PER_SECOND), ('slope', 'object+0x7A0:f', 1),
)
SIZES = {'f': 4, 'i': 4, 'h': 2, 'b': 1}


class Gone(Exception):
    """Memory that cannot be read: no level yet, a level that changes, or the game has ended."""


class Place:
    """An address such as [[0x1A07B1C]]+4, with [..] for what a pointer leads to, and names of PLACES."""

    def __init__(self, text):
        self.tokens = re.findall(r'0[xX][0-9a-fA-F]+|\d+|[a-z]+|\S', text)
        self.text, self.at = text, 0
        self.tree = self.sum()
        if self.at != len(self.tokens):
            self.fail()

    def fail(self):
        raise ValueError(f'{self.text!r} is not an address. Examples: 0x1CADF3C, info+0xC, [[instance+0x58]+0x14]')

    def next(self):
        self.at += 1
        return self.tokens[self.at - 1] if self.at <= len(self.tokens) else ''

    def sum(self):
        parts = [self.part()]
        while self.at < len(self.tokens) and self.tokens[self.at] == '+':
            self.at += 1
            parts.append(self.part())
        return parts

    def part(self):
        token = self.next()
        if token == '[':
            inner = self.sum()
            if self.next() != ']':
                self.fail()
            return inner
        if token in PLACES:
            return Place(PLACES[token]).tree[0]
        if not token[:1].isdigit():
            self.fail()
        return int(token, 0)

    def find(self, memory, tree=None):
        address = 0
        for i, part in enumerate(self.tree if tree is None else tree):
            if isinstance(part, list):
                pointer = struct.unpack('<I', memory.read(self.find(memory, part), 4))[0]
                if pointer < 0x10000:
                    raise Gone(self.text)
                address += pointer
            else:
                address += part + (memory.moved if i == 0 and BASE <= part < END else 0)  # what follows is an offset
        return address


class Value:
    """A Place and how to read it: f float, i, h and b whole numbers of 4, 2 and 1 bytes."""

    def __init__(self, text):
        place, colon, kind = text.rpartition(':')
        if not colon or kind not in SIZES:
            raise ValueError(f'{text!r} needs its kind at the end, such as :f. Kinds: {", ".join(SIZES)}')
        self.place, self.kind = Place(place), kind

    def read(self, memory):
        return struct.unpack('<' + self.kind, memory.read(self.place.find(memory), SIZES[self.kind]))[0]


class Player:
    def __init__(self, memory, also=()):
        """also: (name, text of a Value) for more columns"""
        self.memory = memory
        self.names = [name for name, _ in COLUMNS] + [name for name, _ in also]
        self.values = [Value(text) for _, text in (*COLUMNS, *also)]
        self.addresses = self.owner = None

    def clock(self):
        return struct.unpack('<f', self.memory.read(self.addresses[0], 4))[0]

    def loaded(self):
        return {name: Value(text).read(self.memory) * factor for name, text, factor in LOADED}

    def sample(self):
        """All columns. Their addresses are looked up again whenever the player is another one."""
        owner = [Place(name).find(self.memory) for name in ('instance', 'controller')]
        if owner != self.owner:
            self.addresses = [value.place.find(self.memory) for value in self.values]
            self.owner = owner
        row = []
        for value, address in zip(self.values, self.addresses):
            row.append(struct.unpack('<' + value.kind, self.memory.read(address, SIZES[value.kind]))[0])
        if not all(map(math.isfinite, row)):
            raise Gone('not a number')
        return row


class Process:
    """The memory of DXHRDC.exe."""

    def __init__(self, pid, base):
        self.pid, self.moved = pid, base - BASE
        self.handle = kernel().OpenProcess(0x1010, False, pid)  # only to read, and to ask whether it still runs
        if not self.handle:
            sys.exit('Windows does not let this script read the game. If the game runs as administrator, this has to as well')

    def read(self, address, size):
        buffer, done = ctypes.create_string_buffer(size), ctypes.c_size_t()
        if not kernel().ReadProcessMemory(self.handle, address, buffer, size, ctypes.byref(done)) or done.value != size:
            raise Gone(hex(address))
        return buffer.raw

    def expected(self):
        """Whether it is the exe that the addresses are for: a virtual function of the keyboard, and the start of another."""
        try:
            return (struct.unpack('<I', self.read(0xA91750 + self.moved, 4))[0] == 0x4B10B0 + self.moved
                    and self.read(0x4A5220 + self.moved, 1) == b'\x51')
        except Gone:
            return False

    def close(self):
        kernel().CloseHandle(self.handle)


def kernel():
    if sys.platform != 'win32':
        sys.exit('Recording needs Windows. Reports work everywhere')
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.OpenProcess.restype = k.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
    k.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
    k.CreateToolhelp32Snapshot.argtypes = [ctypes.c_uint32, ctypes.c_uint32]
    k.CloseHandle.argtypes = [ctypes.c_void_p]
    k.ReadProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p]
    for name in ('Process32FirstW', 'Process32NextW', 'Module32FirstW', 'Module32NextW'):
        getattr(k, name).argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    globals()['kernel'] = lambda: k  # once is enough
    return k


class ProcessEntry(ctypes.Structure):
    _fields_ = [('size', ctypes.c_uint32), ('usage', ctypes.c_uint32), ('pid', ctypes.c_uint32), ('heap', ctypes.c_size_t),
                ('module', ctypes.c_uint32), ('threads', ctypes.c_uint32), ('parent', ctypes.c_uint32),
                ('priority', ctypes.c_int32), ('flags', ctypes.c_uint32), ('name', ctypes.c_wchar * 260)]


class ModuleEntry(ctypes.Structure):
    _fields_ = [('size', ctypes.c_uint32), ('id', ctypes.c_uint32), ('pid', ctypes.c_uint32), ('usage', ctypes.c_uint32),
                ('usage2', ctypes.c_uint32), ('base', ctypes.c_void_p), ('bytes', ctypes.c_uint32), ('module', ctypes.c_void_p),
                ('name', ctypes.c_wchar * 256), ('path', ctypes.c_wchar * 260)]


def entries(flags, pid, kind, first, following):
    snapshot = kernel().CreateToolhelp32Snapshot(flags, pid)
    if snapshot in (None, ctypes.c_void_p(-1).value):
        return
    entry = kind()
    entry.size = ctypes.sizeof(kind)
    more = getattr(kernel(), first)(snapshot, ctypes.byref(entry))
    while more:
        yield entry
        more = getattr(kernel(), following)(snapshot, ctypes.byref(entry))
    kernel().CloseHandle(snapshot)


def find():
    """(process id, where the exe is in its memory), or None if the game does not run."""
    for process in entries(2, 0, ProcessEntry, 'Process32FirstW', 'Process32NextW'):
        if process.name.lower() == 'dxhrdc.exe':
            for module in entries(0x18, process.pid, ModuleEntry, 'Module32FirstW', 'Module32NextW'):
                if module.name.lower() == 'dxhrdc.exe':
                    return process.pid, module.base
