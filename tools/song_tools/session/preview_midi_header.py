
import struct, collections

data = open('/home/dani/Downloads/acordion_test.mid','rb').read()
assert data[:4] == b'MThd'
hlen = struct.unpack('>I', data[4:8])[0]
fmt, ntrk, div = struct.unpack('>HHH', data[8:14])
pos = 8 + hlen
tracks = []
for _ in range(ntrk):
    assert data[pos:pos+4] == b'MTrk'
    ln = struct.unpack('>I', data[pos+4:pos+8])[0]
    tracks.append(data[pos+8:pos+8+ln])
    pos += 8 + ln
print('format', fmt, 'tracks', ntrk, 'division', div)

evs = []   # (tick, kind, ch, a, b)
tempos = []
for ti, tr in enumerate(tracks):
    p = 0; t = 0; running = 0; name = ''
    while p < len(tr):
        # variable length delta
        d = 0
        while True:
            b = tr[p]; p += 1; d = (d << 7) | (b & 0x7f)
            if not b & 0x80: break
        t += d
        st = tr[p]
        if st == 0xFF:
            p += 1; meta = tr[p]; p += 1
            l = 0
            while True:
                b = tr[p]; p += 1; l = (l << 7) | (b & 0x7f)
                if not b & 0x80: break
            payload = tr[p:p+l]; p += l
            if meta == 0x51:
                us = int.from_bytes(payload,'big'); tempos.append((t, us))
                print('tempo', t, us, '->', round(60e6/us,2), 'bpm')
            elif meta == 0x03:
                name = payload.decode('latin1'); print('track name', repr(name))
            elif meta == 0x58:
                print('time sig', payload.hex())
            continue
        if st in (0xF0, 0xF7):
            l = 0
            while True:
                b = tr[p]; p += 1; l = (l << 7) | (b & 0x7f)
                if not b & 0x80: break
            p += l; continue
        if st & 0x80:
            status = st; p += 1
            if 0x80 <= status <= 0xEF: running = status
        else:
            status = running
        typ = status & 0xF0; ch = status & 0x0F
        if typ in (0x80, 0x90, 0xA0, 0xB0, 0xE0):
            a = tr[p]; b = tr[p+1]; p += 2
            evs.append((t, typ, ch, a, b))
        elif typ in (0xC0, 0xD0):
            a = tr[p]; p += 1
            evs.append((t, typ, ch, a, 0))
evs.sort(key=lambda e: e[0])

notes = []   # (on_tick, off_tick, pitch, vel, ch)
active = {}
for t, typ, ch, a, b in evs:
    if typ == 0x90 and b > 0:
        active[(ch,a)] = (t,b)
    elif typ in (0x80, 0x90):
        k = (ch,a)
        if k in active:
            on, vel = active.pop(k)
            notes.append((on, t, a, vel, ch))
notes.sort()
print('notes', len(notes), 'channels', sorted({n[4] for n in notes}))
print('tick range', notes[0][0], max(n[1] for n in notes))
print('pitch min/max', min(n[2] for n in notes), max(n[2] for n in notes))
print('velocity min/max', min(n[3] for n in notes), max(n[3] for n in notes))

# pitch histogram
h = collections.Counter(n[2] for n in notes)
print('pitch hist', sorted(h.items()))
print('below 50:', [p for p in h if p < 50])
bundles = collections.Counter(len(g) for g in [ [n for n in notes if n[0]==t] for t in sorted({n[0] for n in notes}) ])
print('simultaneous group sizes', sorted(bundles.items()))
