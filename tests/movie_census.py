"""Original archive/DRM framing fixtures for the offline census tool."""
import importlib.util
import pathlib
import struct
import unittest
import zlib

spec = importlib.util.spec_from_file_location('census', pathlib.Path(__file__).parent.parent / 'tools/movie_census.py')
census = importlib.util.module_from_spec(spec)
spec.loader.exec_module(census)


class CensusChecks(unittest.TestCase):
    def test_chunks(self):
        payload = b'original fixture'
        compressed = zlib.compress(payload)
        header = b'CDRM' + struct.pack('<3I', 0, 1, 0)
        table = struct.pack('<2I', len(payload) << 8 | 2, len(compressed)) + bytes(8)
        self.assertEqual(census.unpack(header + table + compressed), payload)
        for size in range(len(compressed)):
            with self.assertRaises((ValueError, zlib.error)):
                census.unpack(header + table + compressed[:size])

    def test_inflate_bounds(self):
        compressed = zlib.compress(b'12345678')
        for size in (0, 7, 9, census.LIMIT + 1):
            with self.assertRaises(ValueError):
                census.inflate(compressed, size)
        with self.assertRaises(ValueError):
            census.inflate(compressed + b'x', 8)

    def test_sections(self):
        # Discovery tests only; the C++ movie parser checks movie semantics.
        payload = struct.pack('<I', 8) + b'CFX' + bytes(5)
        header = bytearray(32)
        struct.pack_into('<I', header, 24, 1)
        section = struct.pack('<5I', len(payload), 7, 0, 42, 0)
        drm = header + section + bytes(12) + payload
        self.assertEqual(list(census.movie_sections(drm)), [(42, payload)])
        with self.assertRaises(ValueError):
            list(census.movie_sections(drm[:-1]))
        struct.pack_into('<I', drm, 32, 0xffffffff)
        with self.assertRaises(ValueError):
            list(census.movie_sections(drm))


if __name__ == '__main__':
    unittest.main()
