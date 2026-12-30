"""Inspect locally owned UI movies. Temporary payloads are deleted on exit.

Usage: python tools/movie_census.py BIGFILE.000 bigfile.filelist movie_inspect.exe [--frame|--mesh]
The file list is supplied by the user; no assets or external tools are downloaded.
Only non-s_ DRM entries are scanned, matching the UI brief's census scope.
"""
import bisect
import hashlib
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

LIMIT = 256 * 1024 * 1024


def word(data, offset):
    return struct.unpack_from('<I', data, offset)[0]


def inflate(data, expected):
    if expected > LIMIT:
        raise ValueError('decompression limit')
    stream = zlib.decompressobj()
    output = stream.decompress(data, expected + 1)
    if not stream.eof or stream.unused_data or stream.unconsumed_tail or len(output) != expected:
        raise ValueError('invalid compressed block')
    return output


def unpack(data):
    if data[:4] != b'CDRM':
        return data
    count = word(data, 8)
    if not count or count > (len(data) - 16) // 8:
        raise ValueError('invalid chunk table')
    pos = 16 + 8 * count
    output = bytearray()
    for i in range(count):
        meta, packed = struct.unpack_from('<II', data, 16 + i * 8)
        kind, size = meta & 255, meta >> 8
        pos = (pos + 15) & ~15
        if packed > len(data) - pos or len(output) + size + 15 > LIMIT:
            raise ValueError('chunk bounds')
        block = data[pos:pos + packed]
        pos += packed
        if kind == 2:
            block = inflate(block, size)
        elif kind != 1 or packed != size:
            raise ValueError('chunk encoding')
        output.extend(block)
        output.extend(bytes((-size) % 16))
    return output


def movie_sections(data):
    if len(data) < 32:
        raise ValueError('short DRM')
    count = word(data, 24)
    if count > (len(data) - 32) // 20:
        raise ValueError('section table bounds')
    pos = 32 + 20 * count + word(data, 4) + word(data, 8)
    for i in range(count):
        size, meta, attributes, dtp, language = struct.unpack_from('<5I', data, 32 + 20 * i)
        pos = (((pos + 15) & ~15) + (attributes >> 8) + 15) & ~15
        if pos > len(data) or size > len(data) - pos:
            raise ValueError('section bounds')
        if meta & 255 == 7 and size >= 12 and data[pos + 4:pos + 7] in (b'CFX', b'GFX', b'CWS', b'FWS'):
            yield dtp, bytes(data[pos:pos + size])
        pos += size


def main():
    if len(sys.argv) not in (4,5) or (len(sys.argv)==5 and sys.argv[4] not in ('--frame','--mesh')):
        print(__doc__, file=sys.stderr)
        return 2
    base, filelist, inspector = map(pathlib.Path, sys.argv[1:4])
    table = []
    for i in range(256):
        value = i << 24
        for _ in range(8):
            value = ((value << 1) ^ (0x04c11db7 if value & 0x80000000 else 0)) & 0xffffffff
        table.append(value)

    def crc(path):
        value = 0xffffffff
        for byte in path.lower().encode('ascii'):
            value = ((value << 8) & 0xffffffff) ^ table[(value >> 24) ^ byte]
        return value ^ 0xffffffff

    with base.open('rb') as index:
        header = index.read(72)
        chunk, count = word(header, 0) or 0x7ff00000, word(header, 68)
        if count > min(LIMIT // 20, (base.stat().st_size - 72) // 20):
            raise ValueError('archive index bounds')
        keys = struct.unpack('<%dI' % count, index.read(count * 4))
        if any(keys[i] > keys[i + 1] for i in range(len(keys) - 1)):
            raise ValueError('unsorted archive keys')
        entries = index.read(count * 16)
    if filelist.stat().st_size > 16 * 1024 * 1024:
        raise ValueError('file list size limit')
    paths = [line.strip() for line in filelist.read_text(encoding='utf-8-sig').splitlines()
             if line.lower().endswith('.drm') and not line.replace('/', '\\').split('\\')[-1].startswith('s_')]
    unique, missing, failures, scanned = {}, 0, 0, 0
    with tempfile.TemporaryDirectory(prefix='icarus-movie-census-') as folder:
        folder = pathlib.Path(folder)
        for path in paths:
            try:
                key = crc(path)
                for i in range(bisect.bisect_left(keys, key), bisect.bisect_right(keys, key)):
                    size, offset, language, packed = struct.unpack_from('<4I', entries, i * 16)
                    if language & 0xbfff0001 != 0xbfff0001:
                        continue
                    if size > LIMIT or packed > LIMIT:
                        raise ValueError('archive entry limit')
                    part, offset = divmod(offset << 11, chunk)
                    with base.with_suffix('.%03d' % part).open('rb') as source:
                        source.seek(offset)
                        data = source.read(packed or size)
                    if len(data) != (packed or size):
                        raise ValueError('truncated archive entry')
                    if packed:
                        data = inflate(data, size)
                    scanned += 1
                    for dtp, payload in movie_sections(unpack(data)):
                        digest = hashlib.sha256(payload).hexdigest()
                        if digest not in unique:
                            output = folder / ('%d-%s.movie' % (dtp, digest[:12]))
                            output.write_bytes(payload)
                            unique[digest] = output
                    break
                else:
                    missing += 1
            except (ValueError, OSError, struct.error, zlib.error) as error:
                failures += 1
                print(path, error, file=sys.stderr)
        print('CENSUS listed=%d scanned=%d missing=%d errors=%d unique_payloads=%d' %
              (len(paths), scanned, missing, failures, len(unique)), flush=True)
        manifest = folder / 'paths.txt'
        manifest.write_text('\n'.join(str(p) for p in unique.values()), encoding='utf-8')
        args = [str(inspector.resolve()), '--summary', '--list', str(manifest)]
        if len(sys.argv)==5: args.append(sys.argv[4])
        result = subprocess.run(args, check=False)
        return result.returncode or bool(failures or missing)


if __name__ == '__main__':
    sys.exit(main())
