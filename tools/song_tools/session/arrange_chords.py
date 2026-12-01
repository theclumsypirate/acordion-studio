
import struct, collections, re

# ---- parse the MIDI to beats (division 120, 100 bpm, 4/4) ----
data = open('/home/dani/Downloads/acordion_test.mid','rb').read()
hlen = struct.unpack('>I', data[4:8])[0]
fmt, ntrk, div = struct.unpack('>HHH', data[8:14])
pos = 8 + hlen
tr = data[pos+8:pos+8+struct.unpack('>I', data[pos+4:pos+8])[0]]
p = 0; t = 0; running = 0; evs = []
while p < len(tr):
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
        p += l; continue
    if st & 0x80:
        status = st; p += 1
        if 0x80 <= status <= 0xEF: running = status
    else:
        status = running
    typ = status & 0xF0
    if typ in (0x80, 0x90, 0xA0, 0xB0, 0xE0):
        a = tr[p]; b = tr[p+1]; p += 2; evs.append((t, typ, a, b))
    elif typ in (0xC0, 0xD0):
        p += 1
evs.sort()

notes = []; active = {}
for t, typ, a, b in evs:
    if typ == 0x90 and b > 0: active[a] = (t, b)
    elif typ in (0x80, 0x90) and a in active:
        on, vel = active.pop(a); notes.append((on, t, a, vel))
notes.sort()

names = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B']
tpq = div  # 120 ticks per quarter
def beat_of(tick): return tick / tpq
def note_name(m):
    return names[m % 12] + str(m // 12 - 1)

# beat -> melody notes (top note only, like the app)
beats = collections.defaultdict(list)
for on, off, pitch, vel in notes:
    b = beat_of(on)
    beats[int(b)].append(pitch)
total_beats = int(max(beat_of(off) for on, off, p_, v in notes)) + 1
mel = []
for i in range(total_beats):
    ps = sorted(beats.get(i, []))
    mel.append(ps[-1] if ps else None)

# ---- harmony: pick one chord per 4-beat bar ----
diatonic = {
    'C': (0, 'maj'), 'Dm': (2, 'min'), 'Em': (4, 'min'), 'F': (5, 'maj'),
    'G': (7, 'maj'), 'Am': (9, 'min'), 'E7': (4, '7'), 'G7': (7, '7'), 'A7': (9, '7'),
}
templates = {'maj': (0,4,7), 'min': (0,3,7), '7': (0,4,7,10)}
chords = {k: set((v[0] + i) % 12 for i in templates[v[1]]) for k, v in diatonic.items()}
roots = {k: v[0] for k, v in diatonic.items()}

bars = []
for b0 in range(0, total_beats, 4):
    pcs = [p_ % 12 for p_ in mel[b0:b0+4] if p_ is not None]
    bars.append(pcs)

NEG = -1e9
names_k = list(chords)
score = [[0.0]*len(names_k) for _ in bars]
for bi, pcs in enumerate(bars):
    for ci, k in enumerate(names_k):
        s = 0.0
        for pc in pcs:
            s += 1.0 if pc in chords[k] else 0.0
        if pcs and pcs[0] == roots[k]: s += 0.6
        s += 0.15                       # key prior: all candidates are in C major
        score[bi][ci] = s

# Viterbi with transition preferences
trans = [[0.0]*len(names_k) for _ in names_k]
for i, a in enumerate(names_k):
    for j, b in enumerate(names_k):
        if a == b: trans[i][j] = 1.3
        else:
            d = (roots[a] - roots[b]) % 12
            trans[i][j] = 0.45 if d in (5, 7) else 0.0
dp = [[NEG]*len(names_k) for _ in bars]
back = [[0]*len(names_k) for _ in bars]
for ci in range(len(names_k)):
    dp[0][ci] = score[0][ci] + (0.8 if names_k[ci] == 'C' else 0.0)
for bi in range(1, len(bars)):
    for ci in range(len(names_k)):
        best, arg = NEG, 0
        for pi in range(len(names_k)):
            v = dp[bi-1][pi] + trans[pi][ci]
            if v > best: best, arg = v, pi
        dp[bi][ci] = best + score[bi][ci]
        back[bi][ci] = arg
end = max(range(len(names_k)), key=lambda c: dp[-1][c] + (0.9 if names_k[c] in ('C','Am') else 0.0))
seq = [0]*len(bars)
cur = end
for bi in range(len(bars)-1, -1, -1):
    seq[bi] = cur
    cur = back[bi][cur]

# labels in the song grammar
label = {'C':'Cmaj','Dm':'Dmin','Em':'Emin','F':'Fmaj','G':'Gmaj','Am':'Amin',
         'E7':'E7','G7':'G7','A7':'A7'}
prog = [label[names_k[c]] for c in seq]
print('bars', len(bars))
print('progression:', ' '.join(prog))

# ---- write the song: melody as before, bass = the bar chord on every beat ----
mel_tokens = []
for i in range(total_beats):
    mel_tokens.append('-' if mel[i] is None else note_name(mel[i]))
bass_tokens = []
for bi in range(len(bars)):
    for _ in range(4):
        bass_tokens.append(prog[bi])
bass_tokens = bass_tokens[:total_beats]
bass_tokens[-1] = 'A2'  # close on a single bass note, the way the take ends
open('/tmp/acordion_test_song2.txt','w').write(
    'Melody: ' + ' '.join(mel_tokens) + '\nBass: ' + ' '.join(bass_tokens) + '\n')
print('wrote /tmp/acordion_test_song2.txt', total_beats, 'beats')
