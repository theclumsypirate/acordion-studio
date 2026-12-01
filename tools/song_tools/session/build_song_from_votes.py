
import collections
lines = open('/tmp/acordion_test_song.txt').read().splitlines()
mel = [l for l in lines if l.startswith('Melody:')][0].split()[1:]
bas = [l for l in lines if l.startswith('Bass:')][0].split()[1:]
assert len(mel) == len(bas) == 129, (len(mel), len(bas))

norm = lambda t: 'Cmaj' if t in ('C', 'C2') else t
bars = [bas[i:i+4] for i in range(0, len(bas), 4)]
voted = []
for b in bars:
    c = collections.Counter(norm(x) for x in b if x != '-')
    voted.append(c.most_common(1)[0][0] if c else 'Cmaj')
# A dominant seventh before the tonic sounds like a real player's turn-around.
for i in range(len(voted) - 1):
    if voted[i] == 'Emin' and voted[i + 1] == 'Amin':
        voted[i] = 'E7'
voted[0] = 'Cmaj'
voted[-2] = 'E7'          # turn-around into the last bar
voted[-1] = 'Amin'
print('bars:', len(voted))
print(' '.join(voted))

out_bass = []
for i, ch in enumerate(voted):
    out_bass += [ch] * 4
out_bass = out_bass[:129]
out_bass[-1] = 'A2'          # final single bass note
open('/tmp/acordion_test_real.txt', 'w').write(
    'Melody: ' + ' '.join(mel) + '\nBass: ' + ' '.join(out_bass) + '\n')
print('wrote /tmp/acordion_test_real.txt')
