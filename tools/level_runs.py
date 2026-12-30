"""Load, draw and unload the levels of the installed game, each in its own process.

Usage: python tools/level_runs.py [--exe dxhr.exe] [--bigfile BIGFILE.000] [--out DIR] [NAME ...]
       python tools/level_runs.py --list [--bigfile BIGFILE.000]

The build and the archive can also come from ICARUS_EXE and BIGFILE. Without names all levels run,
with names only those. The results of the other levels stay in DIR/results.tsv. DIR also gets the output and the
picture of each level (NAME.out, NAME.err, NAME.1.ppm). It must be outside of the repository.
"""
import argparse
import concurrent.futures
import os
import pathlib
import re
import struct
import subprocess
import sys
import threading
import time

from movie_census import unpack, word

LANGUAGE = 0x80000001  # English, DX11. What matches this is what the engine loads
COLUMNS = ('name', 'kind', 'loaded', 'drew', 'unloaded', 'exit', 'seconds', 'peak_mib', 'scenery', 'error')
NOTICES = re.compile(r'not implemented|is not converted|cannot be stored yet')  # known gaps, not errors


def path_hash(path):
    """The CRC of the archive, see cdcFile/ArchiveCrc.h."""
    crc = 0xFFFFFFFF
    for byte in path.lower().encode():
        crc ^= byte << 24
        for _ in range(8):
            crc = (crc << 1 ^ (0x04C11DB7 if crc >> 31 else 0)) & 0xFFFFFFFF
    return crc ^ 0xFFFFFFFF


class Archive:
    def __init__(self, path):
        self.path = pathlib.Path(path)
        with open(self.path, 'rb') as file:
            header = file.read(72)
            if len(header) < 72:
                raise ValueError('short archive')
            self.chunk = word(header, 0) or 0x7FF00000
            self.prefix = header[4:68].split(b'\0')[0].decode()
            count = word(header, 68)
            table = file.read(count * 20)
        if len(table) != count * 20:
            raise ValueError('short archive table')
        self.entries = {}
        for i in range(count):
            size, offset, language, _ = struct.unpack_from('<4I', table, count * 4 + i * 16)
            if language & LANGUAGE == LANGUAGE:
                self.entries.setdefault(word(table, i * 4), (offset * 2048, size))

    def read(self, name):
        """The file, or None if the archive does not have it."""
        entry = self.entries.get(path_hash(self.prefix + '\\' + name))
        if not entry:
            return None
        part = '%s%03d' % (str(self.path)[:-3], entry[0] // self.chunk)
        with open(part, 'rb') as file:
            file.seek(entry[0] % self.chunk)
            data = file.read(entry[1])
        if len(data) != entry[1]:
            raise ValueError('short file ' + name)
        return data


def unit_names(data):
    """objlist.dat, the names of all units that the game knows."""
    count = word(data, 0)
    if count > (len(data) - 4) // 132:
        raise ValueError('unit list bounds')
    names = (data[4 + i * 132:4 + i * 132 + 128].split(b'\0')[0].decode('latin1') for i in range(count))
    return [name for name in names if name]


def has_cells(drm):
    """If the root of a unit (Level) has scene cells at +0x50."""
    if len(drm) < 32 or word(drm, 0) not in (19, 21):
        raise ValueError('not a DRM')
    count, root = word(drm, 24), word(drm, 28)
    if count > (len(drm) - 32) // 20 or root >= count:
        raise ValueError('section table bounds')
    pos = 32 + 20 * count + word(drm, 4) + word(drm, 8)
    for i in range(root + 1):
        size, attributes = word(drm, 32 + 20 * i), word(drm, 40 + 20 * i)
        relocs = pos = (pos + 15) & ~15
        pos = (pos + (attributes >> 8) + 15) & ~15
        if pos + size > len(drm):
            raise ValueError('section bounds')
        if i == root:
            if size < 0x54:
                raise ValueError('short level')
            if not attributes >> 8:
                return False
            local, remote = word(drm, relocs), word(drm, relocs + 4)
            if 20 + (local + remote) * 8 > attributes >> 8:
                raise ValueError('relocation bounds')
            if any(word(drm, relocs + 20 + j * 8) == 0x50 for j in range(local)):
                return True
            return any((struct.unpack_from('<Q', drm, relocs + 20 + (local + j) * 8)[0] >> 12 & 0x3FFFFFC) == 0x50
                       for j in range(remote))
        pos += size


def kind(name, cells):
    """What a unit is. Only levels are places to walk in."""
    if not cells:
        return 'scenario'  # added to a level by the story
    if 'masterunit' in name:  # the engine looks for the same, see STREAM_GetMasterUnitName
        return 'master'
    if 'background' in name or name.endswith('fake'):
        return 'background'
    return 'level'


def list_units(archive):
    """(name, kind) of each unit. The archive lacks some that the list has."""
    data = archive.read('objlist.dat')
    if data is None:
        raise ValueError('no objlist.dat')
    for name in unit_names(data):
        drm = archive.read(name + '.drm')
        yield name, 'missing' if drm is None else kind(name, has_cells(unpack(drm)))


def summarize(text, cycles):
    """The columns that the error output of a run gives."""
    colors = re.findall(r'color range ([0-9a-f]+)-([0-9a-f]+)', text)
    scenery = re.findall(r'scenery drawn: (\d+)/', text)
    meshes = re.findall(r'IMF references with meshes (\d+/\d+)', text)
    errors = [line.strip() for line in text.splitlines()
              if line.strip() and not line.startswith('Scene smoke') and not NOTICES.search(line)]
    return {
        'loaded': 'yes' if len(re.findall(r'^Scene smoke loaded \S+, unit', text, re.M)) == cycles else 'no',
        # A frame with a single color shows nothing
        'drew': 'no' if len(colors) != cycles else 'blank' if any(low == high for low, high in colors) else 'yes',
        'unloaded': 'yes' if len(re.findall(r'^Scene smoke unloaded \d+:', text, re.M)) == cycles else 'no',
        'scenery': '%s of %s' % (scenery[-1], meshes[-1]) if scenery and meshes else '',
        'error': errors[0].replace('\t', ' ')[:200] if errors else '',
    }


def peak_mib(process):
    """The most private memory a finished process had, in MiB."""
    if os.name != 'nt':
        return 0
    import ctypes
    from ctypes import wintypes

    class Counters(ctypes.Structure):
        _fields_ = [('size', wintypes.DWORD), ('faults', wintypes.DWORD)] + [
            (name, ctypes.c_size_t) for name in ('peak_set', 'set', 'a', 'b', 'c', 'd', 'commit', 'peak_commit')]

    counters = Counters(size=ctypes.sizeof(Counters))
    query = ctypes.windll.kernel32.K32GetProcessMemoryInfo
    query.argtypes = wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD
    if not query(int(process._handle), ctypes.byref(counters), counters.size):
        return 0
    return counters.peak_commit >> 20


def run(options, name, sort):
    environment = {key: value for key, value in os.environ.items() if not key.startswith('ICARUS_SCENE_')}
    environment.update(BIGFILE=str(options.bigfile), ICARUS_SCENE_CYCLES=str(options.cycles),
                       ICARUS_SCENE_SCENERY=options.scenery, ICARUS_SCENE_CAPTURE=str(options.out / name))
    environment.setdefault('ICARUS_AUDIO', 'miniaudio')
    if options.view:
        environment['ICARUS_SCENE_VIEW'] = options.view
    startup = None
    if os.name == 'nt':
        startup = subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=0)
    for picture in options.out.glob(name + '.*.ppm'):
        picture.unlink()
    begin, error = time.monotonic(), options.out / (name + '.err')
    with open(options.out / (name + '.out'), 'wb') as out, open(error, 'wb') as err:
        process = subprocess.Popen([str(options.exe), '--scene', name], cwd=options.exe.parent, env=environment,
                                   stdin=subprocess.DEVNULL, stdout=out, stderr=err, startupinfo=startup)
        try:
            code = process.wait(options.timeout)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            code = None
    result = summarize(error.read_text('utf8', 'replace'), options.cycles)
    code = 'timeout' if code is None else str(code) if 0 <= code < 256 else '%08x' % (code & 0xFFFFFFFF)
    return dict(result, name=name, kind=sort, exit=code, seconds='%.1f' % (time.monotonic() - begin),
                peak_mib=str(peak_mib(process)))


def passed(row):
    return (row['loaded'], row['drew'], row['unloaded'], row['exit']) == ('yes', 'yes', 'yes', '0')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('names', nargs='*', metavar='NAME')
    parser.add_argument('--exe', type=pathlib.Path, default=os.environ.get('ICARUS_EXE'))
    parser.add_argument('--bigfile', type=pathlib.Path, default=os.environ.get('BIGFILE'))
    parser.add_argument('--out', type=pathlib.Path)
    parser.add_argument('--list', action='store_true', help='print all units and what they are')
    parser.add_argument('--kinds', default='level,master,background', help='what runs without names (%(default)s)')
    parser.add_argument('--jobs', type=int, default=3)
    parser.add_argument('--timeout', type=float, default=300, help='seconds for each level (%(default)s)')
    parser.add_argument('--cycles', type=int, default=1, help='how often to load each level (%(default)s)')
    parser.add_argument('--scenery', choices=('0', '1', 'all'), default='1', help='see docs/SCENE_RUNS.md')
    parser.add_argument('--view', help='spawn or x,y,z,yaw,pitch, see docs/SCENE_RUNS.md')
    options = parser.parse_args()
    if not options.bigfile:
        parser.error('the archive is missing, use --bigfile or BIGFILE')
    units = dict(list_units(Archive(options.bigfile)))
    if options.list:
        for name, sort in units.items():
            print(name, sort, sep='\t')
        return 0
    if not options.exe or not options.out:
        parser.error('--exe and --out are needed to run levels')
    if options.cycles < 1 or options.jobs < 1:
        parser.error('--cycles and --jobs have to be positive')
    unknown = [name for name in options.names if name not in units]
    if unknown:
        parser.error('the game has no ' + ', '.join(unknown))
    names = options.names or [name for name, sort in units.items() if sort in options.kinds.split(',')]
    options.exe, options.bigfile, options.out = (path.resolve() for path in (options.exe, options.bigfile, options.out))
    options.out.mkdir(parents=True, exist_ok=True)
    results, table, lock = {}, options.out / 'results.tsv', threading.Lock()
    if table.exists():
        for line in table.read_text('utf8').splitlines()[1:]:
            row = dict(zip(COLUMNS, line.split('\t')))
            results[row['name']] = row

    def work(name):
        row = run(options, name, units[name])
        with lock:  # after each level, so that a stopped run keeps what it has
            results[name] = row
            table.write_text('\n'.join('\t'.join(row[column] for column in COLUMNS)
                             for row in [dict(zip(COLUMNS, COLUMNS)), *(results[n] for n in sorted(results))]) + '\n', 'utf8')
            print('\t'.join(row[column] for column in COLUMNS), flush=True)
        return passed(row)

    with concurrent.futures.ThreadPoolExecutor(options.jobs) as pool:
        good = sum(pool.map(work, names))
    print('%u of %u loaded, drew and unloaded' % (good, len(names)))
    return good != len(names)


if __name__ == '__main__':
    sys.exit(main())
