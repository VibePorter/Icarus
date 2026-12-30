"""Original archive, unit and output fixtures for tools/level_runs.py."""
import pathlib
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / 'tools'))
import level_runs as runs


def drm(relocations=(), remote=(), size=0x54, before=b''):
    """A unit whose root, after another section, has these relocations."""
    fixups = b''
    if relocations or remote:
        fixups = struct.pack('<5I', len(relocations), len(remote), 0, 0, 0)
        fixups += b''.join(struct.pack('<2I', at, 0) for at in relocations)
        fixups += b''.join(struct.pack('<Q', at << 12 | 1) for at in remote)
    data = bytearray(struct.pack('<8I', 21, 0, 0, 0, 0, 0, 2, 1))
    data += struct.pack('<5I', len(before), 0, 0, 1, 0) + struct.pack('<5I', size, 0, len(fixups) << 8, 2, 0)
    for part in (b'', before, fixups, bytes(size)):
        data += bytes(-len(data) % 16) + part
    return bytes(data)


def unit_list(*names):
    return struct.pack('<I', len(names)) + b''.join(name.encode().ljust(128, b'\0') + bytes(4) for name in names)


class LevelRunChecks(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = pathlib.Path(folder.name) / 'TEST.000'

    def archive(self, files, chunk=0x100000):
        """files are (name, language, data). Each starts on a sector, in parts of `chunk` bytes."""
        hashes, entries, data = b'', b'', b''
        first = (72 + 20 * len(files) + 2047) // 2048
        for name, language, content in files:
            hashes += struct.pack('<I', runs.path_hash('pc-w\\' + name))
            entries += struct.pack('<4I', len(content), first + len(data) // 2048, language, 0)
            data += content + bytes(-len(content) % 2048)
        head = struct.pack('<I', chunk) + b'pc-w'.ljust(64, b'\0') + struct.pack('<I', len(files)) + hashes + entries
        whole = head.ljust(first * 2048, b'\0') + data
        for i in range(0, len(whole), chunk):
            self.path.with_suffix('.%03d' % (i // chunk)).write_bytes(whole[i:i + chunk])
        return runs.Archive(self.path)

    def test_archive(self):
        self.assertEqual(runs.path_hash('123456789'), 0xFC891918)  # CRC-32/BZIP2
        self.assertEqual(runs.path_hash('A\\B'), runs.path_hash('a\\b'))
        archive = self.archive([('a', 0xBFFFFFFE, b'other language'), ('a', 0x7FFFFFFF, b'other renderer'),
                                ('a', 0xFFFFFFFF, b'first'), ('b', 0xBFFFFFFF, b'second')], chunk=4096)
        self.assertEqual((archive.read('a'), archive.read('b'), archive.read('c')), (b'first', b'second', None))

        self.path.with_suffix('.002').write_bytes(b'')  # b is in the third part
        with self.assertRaises(ValueError):
            archive.read('b')
        data = self.path.read_bytes()
        for size in (0, 71, 72, 72 + 79):
            self.path.write_bytes(data[:size])
            with self.assertRaises(ValueError):
                runs.Archive(self.path)

    def test_units(self):
        level = drm([0, 0x50])
        archive = self.archive([(name, 0xFFFFFFFF, data) for name, data in (
            ('objlist.dat', unit_list('town', 'town_masterunit', 'town_background', 'town_fake', 's_story', 'gone', '')),
            ('town.drm', level), ('town_masterunit.drm', level), ('town_background.drm', level),
            ('town_fake.drm', level), ('s_story.drm', drm([0x30])))])
        self.assertEqual(dict(runs.list_units(archive)), {
            'town': 'level', 'town_masterunit': 'master', 'town_background': 'background',
            'town_fake': 'background', 's_story': 'scenario', 'gone': 'missing'})
        with self.assertRaises(ValueError):
            list(runs.list_units(self.archive([])))
        names = unit_list('one', 'two')
        self.assertEqual(runs.unit_names(names), ['one', 'two'])
        with self.assertRaises(ValueError):
            runs.unit_names(names[:-1])

    def test_cells(self):
        self.assertTrue(runs.has_cells(drm([0x50], before=b'first')))
        self.assertTrue(runs.has_cells(drm([0x30], [0x2C, 0x50])))
        self.assertFalse(runs.has_cells(drm([0x4C, 0x54], [0x2C])))
        self.assertFalse(runs.has_cells(drm()))
        whole = drm([0x50])
        for size in range(len(whole)):
            with self.assertRaises(ValueError):
                runs.has_cells(whole[:size])
        with self.assertRaises(ValueError):
            runs.has_cells(drm([0x50], size=0x50))
        for at, value in ((0, 20), (24, 0), (24, 0xFFFFFFFF), (28, 2), (32, 0xFFFFFFFF)):
            broken = bytearray(whole)
            struct.pack_into('<I', broken, at, value)
            with self.assertRaises(ValueError):
                runs.has_cells(bytes(broken))
        broken = bytearray(whole)
        struct.pack_into('<I', broken, 80, 2)  # one relocation more than there is room for
        with self.assertRaises(ValueError):
            runs.has_cells(bytes(broken))

    def test_summary(self):
        text = '\n'.join((
            'Font: x is not implemented',
            'Scene smoke loaded town, unit 5: 7 intros, IMF references with meshes 3/4',
            'Scene smoke scenery drawn: 2/4', 'Scene smoke color range 000000-0a0b0c',
            'Some\tproblem', 'Another', 'Scene smoke unloaded 1: 0 left', ''))
        good = dict(loaded='yes', drew='yes', unloaded='yes', scenery='2 of 3/4', error='Some problem')
        self.assertEqual(runs.summarize(text, 1), good)
        self.assertEqual(runs.summarize(text.replace('0a0b0c', '000000'), 1), dict(good, drew='blank'))
        nothing = dict(loaded='no', drew='no', unloaded='no', scenery='', error='')
        self.assertEqual(runs.summarize('', 1), nothing)
        self.assertEqual(runs.summarize(text, 2), dict(good, loaded='no', drew='no', unloaded='no'))
        row = dict(good, exit='0')
        self.assertTrue(runs.passed(row))
        for key, value in (('exit', 'c0000005'), ('drew', 'blank'), ('unloaded', 'no')):
            self.assertFalse(runs.passed(dict(row, **{key: value})))


if __name__ == '__main__':
    unittest.main()
