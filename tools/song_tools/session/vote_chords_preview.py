
import collections, re
line = [l for l in open('/tmp/acordion_test_song.txt') if l.startswith('Bass:')][0]
toks = line.split()[1:]
print(len(toks))
bars = [toks[i:i+4] for i in range(0, len(toks), 4)]
def norm(t):
    return {'C':'Cmaj','C2':'Cmaj'}.get(t, t)
major = []
for b in bars:
    c = collections.Counter(norm(x) for x in b if x != '-')
    major.append(c.most_common(1)[0][0] if c else '-')
print(' '.join(major))
