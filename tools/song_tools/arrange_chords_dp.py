#!/usr/bin/env python3
"""Pick one chord per bar with a dynamic program over the melody.

First attempt, kept for reference: it parks on a single chord when the melody is
ambiguous.  build_left_hand_song.py uses the per-bar vote instead.

Usage: python3 tools/song_tools/arrange_chords_dp.py FILE.mid
"""
import sys

import midi_tools

DIATONIC = {
    'C': (0, 'maj'), 'Dm': (2, 'min'), 'Em': (4, 'min'), 'F': (5, 'maj'),
    'G': (7, 'maj'), 'Am': (9, 'min'), 'E7': (4, '7'), 'G7': (7, '7'), 'A7': (9, '7'),
}
TEMPLATES = {'maj': (0, 4, 7), 'min': (0, 3, 7), '7': (0, 4, 7, 10)}
LABELS = {'C': 'Cmaj', 'Dm': 'Dmin', 'Em': 'Emin', 'F': 'Fmaj', 'G': 'Gmaj',
          'Am': 'Amin', 'E7': 'E7', 'G7': 'G7', 'A7': 'A7'}


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__.strip())
    division, tempos, names, notes = midi_tools.load(sys.argv[1])
    melody = midi_tools.melody_per_beat(notes, division)
    chords = {k: set((v[0] + i) % 12 for i in TEMPLATES[v[1]]) for k, v in DIATONIC.items()}
    roots = {k: v[0] for k, v in DIATONIC.items()}
    keys = list(DIATONIC)

    bars = [[p % 12 for p in melody[b0:b0 + 4] if p is not None]
            for b0 in range(0, len(melody), 4)]
    score = []
    for pcs in bars:
        row = []
        for key in keys:
            s = 0.0
            for pc in pcs:
                s += 1.0 if pc in chords[key] else 0.0
            if pcs and pcs[0] == roots[key]:
                s += 0.6
            row.append(s + 0.15)
        score.append(row)

    negative = -1e9
    transition = [[0.0] * len(keys) for _ in keys]
    for i, a in enumerate(keys):
        for j, b in enumerate(keys):
            if a == b:
                transition[i][j] = 1.3
            else:
                distance = (roots[a] - roots[b]) % 12
                transition[i][j] = 0.45 if distance in (5, 7) else 0.0

    dp = [[negative] * len(keys) for _ in bars]
    back = [[0] * len(keys) for _ in bars]
    for ci in range(len(keys)):
        dp[0][ci] = score[0][ci] + (0.8 if keys[ci] == 'C' else 0.0)
    for bi in range(1, len(bars)):
        for ci in range(len(keys)):
            best, arg = negative, 0
            for pi in range(len(keys)):
                value = dp[bi - 1][pi] + transition[pi][ci]
                if value > best:
                    best, arg = value, pi
            dp[bi][ci] = best + score[bi][ci]
            back[bi][ci] = arg
    end = max(range(len(keys)), key=lambda c: dp[-1][c] + (0.9 if keys[c] in ('C', 'Am') else 0.0))
    picked = [0] * len(bars)
    current = end
    for bi in range(len(bars) - 1, -1, -1):
        picked[bi] = current
        current = back[bi][current]
    print(' '.join(LABELS[keys[c]] for c in picked))


if __name__ == '__main__':
    main()
