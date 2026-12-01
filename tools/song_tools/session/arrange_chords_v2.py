
import struct, collections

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
tpq = div
beat_of = lambda tk: tk / tpq
note_name = lambda m: names[m % 12] + str(m // 12 - 1)
beats = collections.defaultdict(list)
for on, off, pitch, vel in notes:
    beats[int(beat_of(on))].append(pitch)
total_beats = int(max(beat_of(off) for on, off, p_, v in notes)) + 1
mel = [ (sorted(beats[i])[-1] if beats.get(i) else None) for i in range(total_beats) ]

cands = {'C': (0,'maj'), 'Dm': (2,'min'), 'Em': (4,'min'), 'F': (5,'maj'),
         'G': (7,'maj'), 'Am': (9,'min')}
tmpl = {'maj': (0,4,7), 'min': (0,3,7)}
chset = {k: set((v[0]+i) % 12 for i in tmpl[v[1]]) for k,v in cands.items()}
roots = {k: v[0] for k,v in cands.items()}
ks = list(cands)

bars = [[p_ % 12 for p_ in mel[b0:b0+4] if p_ is not None] for b0 in range(0, total_beats, 4)]
score = []
for pcs in bars:
    row = []
    for k in ks:
        if not pcs: row.append(0.0); continue
        good = sum(1 for pc in pcs if pc in chset[k])
        bad  = sum(1 for pc in pcs if (pc - roots[k]) % 12 in (1, 2, 6, 11) and pc not in chset[k])
        s = (good - 0.9*bad) / len(pcs)
        if pcs[0] == roots[k]: s += 0.35
        row.append(s)
    score.append(row)

NEG = -1e9
trans = [[0.0]*len(ks) for _ in ks]
for i,a in enumerate(ks):
    for j,b in enumerate(ks):
        if a == b: trans[i][j] = 0.55
        else:
            d = (roots[a]-roots[b]) % 12
            trans[i][j] = 0.35 if d in (5,7) else 0.0
dp = [[NEG]*len(ks) for _ in bars]; back = [[0]*len(ks) for _ in bars]
for ci,k in enumerate(ks):
    dp[0][ci] = score[0][ci] + (0.5 if k == 'C' else 0.0)
for bi in range(1,len(bars)):
    for ci in range(len(ks)):
        best, arg = NEG, 0
        for pi in range(len(ks)):
            v = dp[bi-1][pi] + trans[pi][ci]
            if v > best: best, arg = v, pi
        dp[bi][ci] = best + score[bi][ci]; back[bi][ci] = arg
end = max(range(len(ks)), key=lambda c: dp[-1][c] + (0.6 if ks[c] in ('C','Am') else 0.0))
seq = [0]*len(bars); cur = end
for bi in range(len(bars)-1,-1,-1):
    seq[bi] = cur; cur = back[bi][cur]
lab = {'C':'Cmaj','Dm':'Dmin','Em':'Emin','F':'Fmaj','G':'Gmaj','Am':'Amin'}
prog = [lab[ks[c]] for c in seq]
print('progression:', ' '.join(prog))
# per-bar fit report
for bi, pcs in enumerate(bars):
    k = ks[seq[bi]]
    print(bi, prog[bi], 'pcs', [names[x] for x in pcs], 'fit', round(score[bi][seq[bi]],2))
