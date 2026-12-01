"""Minimal MIDI (SMF) reader shared by the tools in this folder."""
import collections
import struct

NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']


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


def _parse_track(track, tempos, names):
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


def load(path):
    """Return (division, tempos, names, notes); notes are (on, off, pitch, velocity, channel)."""
    fmt, ntracks, division, tracks = read_tracks(path)
    tempos = []
    names = []
    events = []
    for track in tracks:
        events.extend(_parse_track(track, tempos, names))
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
    return division, tempos, names, notes


def beat(tick, division):
    return tick / division


def note_name(midi):
    return NOTE_NAMES[midi % 12] + str(midi // 12 - 1)


def melody_per_beat(notes, division):
    """Top note of every beat, the way the song format stores one token per beat."""
    hits = collections.defaultdict(list)
    for on, off, pitch, velocity, channel in notes:
        hits[int(beat(on, division))].append(pitch)
    total = int(max(beat(off, division) for on, off, pitch, velocity, channel in notes)) + 1
    return [max(hits[i]) if hits.get(i) else None for i in range(total)]
