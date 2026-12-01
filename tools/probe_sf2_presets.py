#!/usr/bin/env python3
"""List bank/preset entries of a SoundFont (SF2 or SF3).

Usage: python3 tools/probe_sf2_presets.py FILE.sf2 [FILE.sf3 ...]
"""
import struct
import sys


def walk(data, pos, end, found):
    """Collect chunks recursively: the preset header sits inside LIST 'pdta'."""
    while pos + 8 <= end:
        chunk = data[pos:pos + 4]
        length = struct.unpack('<I', data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + length]
        if chunk == b'phdr':
            found['phdr'] = body
        elif chunk in (b'RIFF', b'LIST'):
            walk(data, pos + 12, pos + 8 + length, found)
        pos += 8 + length + (length % 2)


def parse(path):
    data = open(path, 'rb').read()
    if data[:4] != b'RIFF':
        raise SystemExit('%s is not a RIFF file' % path)
    found = {}
    walk(data, 12, len(data), found)
    phdr = found.get('phdr')
    if phdr is None:
        raise SystemExit('%s has no preset header chunk' % path)
    presets = []
    for i in range(len(phdr) // 38):
        entry = phdr[i * 38:(i + 1) * 38]
        name = entry[:20].split(b'\x00')[0].decode('latin1')
        preset, bank = struct.unpack('<HH', entry[20:24])
        presets.append((bank, preset, name))
    return presets


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__.strip())
    for path in sys.argv[1:]:
        print('==', path)
        for bank, preset, name in parse(path):
            print('  bank %d prog %d | %s' % (bank, preset, name))


if __name__ == '__main__':
    main()
