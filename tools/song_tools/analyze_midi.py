#!/usr/bin/env python3
"""Print the structure of a MIDI file: tracks, tempo, notes and chords.

Usage: python3 tools/song_tools/analyze_midi.py FILE.mid
"""
import collections
import struct
import sys


def read_tracks(path):
    data = open(path, 'rb').read()
    if data[:4] != b'MThd':
        raise SystemExit('%s is not a MIDI file' % path)
    header_len = struct.unpack('>I', data[4:8])[0]
    fmt, ntracks, division = struct.unpack('>HHH', data[8:14])
    pos = 8 + header_len
    tracks = []
    for _ in range(ntracks):
        if data[pos:pos + 4] != b'MTrk':
            raise SystemExit('broken track chunk at %d' % pos)
        length = struct.unpack('>I', data[pos + 4:pos + 8])[0]
        tracks.append(data[pos + 8:pos + 8 + length])
        pos += 8 + length
    return fmt, ntracks, division, tracks


def parse_track(track, tempos, names):
    pos = 0
    tick = 0
    running = 0
    events = []
    while pos < len(track):
        delta = 0
        while True:
            byte = track[pos]
            pos += 1
            delta = (delta << 7) | (byte & 0x7f)
            if not byte & 0x80:
                break
        tick += delta
        status = track[pos]
        if status == 0xFF:
            pos += 1
            meta = track[pos]
            pos += 1
            length = 0
            while True:
                byte = track[pos]
                pos += 1
                length = (length << 7) | (byte & 0x7f)
                if not byte & 0x80:
                    break
            payload = track[pos:pos + length]
            pos += length
            if meta == 0x51:
                tempos.append((tick, int.from_bytes(payload, 'big')))
            elif meta == 0x03:
                names.append(payload.decode('latin1'))
            elif meta == 0x58:
                names.append('time signature %s' % payload.hex())
            continue
        if status in (0xF0, 0xF7):
            length = 0
            while True:
                byte = track[pos]
                pos += 1
                length = (length << 7) | (byte & 0x7f)
                if not byte & 0x80:
                    break
            pos += length
            continue
        if status & 0x80:
            running = status
            pos += 1
        else:
            status = running
        kind = status & 0xF0
        if kind in (0x80, 0x90, 0xA0, 0xB0, 0xE0):
            channel = status & 0x0F
            events.append((tick, kind, channel, track[pos], track[pos + 1]))
            pos += 2
        elif kind in (0xC0, 0xD0):
            pos += 1
    return events


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__.strip())
    fmt, ntracks, division, tracks = read_tracks(sys.argv[1])
    print('format', fmt, 'tracks', ntracks, 'division', division)

    tempos = []
    names = []
    events = []
    for track in tracks:
        events.extend(parse_track(track, tempos, names))
    for tick, usec in tempos:
        print('tempo at', tick, '=', round(60e6 / usec, 2), 'bpm')
    for name in names:
        print('meta:', name)

    events.sort(key=lambda e: e[0])
    notes = []
    active = {}
    for tick, kind, channel, a, b in events:
        if kind == 0x90 and b > 0:
            active[(channel, a)] = (tick, b)
        elif kind in (0x80, 0x90) and (channel, a) in active:
            on, velocity = active.pop((channel, a))
            notes.append((on, tick, a, velocity, channel))
    notes.sort()
    print('notes', len(notes), 'channels', sorted({n[4] for n in notes}))
    if not notes:
        return
    print('ticks', notes[0][0], '-', max(n[1] for n in notes))
    print('pitch range', min(n[2] for n in notes), '-', max(n[2] for n in notes))
    print('velocity range', min(n[3] for n in notes), '-', max(n[3] for n in notes))
    histogram = collections.Counter(n[2] for n in notes)
    print('pitch histogram:', sorted(histogram.items()))
    groups = collections.Counter(len([n for n in notes if n[0] == tick])
                                 for tick in sorted({n[0] for n in notes}))
    print('simultaneous group sizes:', sorted(groups.items()))


if __name__ == '__main__':
    main()
