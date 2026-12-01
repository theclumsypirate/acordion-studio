#!/usr/bin/env python3
"""Second try at one chord per bar: triads only, normalised bar scores.

Kept for reference; it still repeats the same chord for many bars, so the song
tools use the per-bar vote in build_left_hand_song.py instead.

Usage: python3 tools/song_tools/arrange_chords_dp_v2.py FILE.mid
"""
import sys

import midi_tools

CANDIDATES = {'C': (0, 'maj'), 'Dm': (2, 'min'), 'Em': (4, 'min'),
              'F': (5, 'maj'), 'G': (7, 'maj'), 'Am': (9, 'min')}
TEMPLATES = {'maj': (0, 4, 7), 'min': (0, 3, 7)}
LABELS = {'C': 'Cmaj', 'Dm': 'Dmin', 'Em': 'Emin', 'F': 'Fmaj', 'G': 'Gmaj', 'Am': 'Amin'}


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__.strip())
    division, tempos, names, notes = midi_tools.load(sys.argv[1])
    melody = midi_tools.melody_per_beat(notes, division)
    chords = {k: set((v[0] + i) % 12 for i in TEMPLATES[v[1]]) for k, v in CANDIDATES.items()}
    roots = {k: v[0] for k, v in CANDIDATES.items()}
    keys = list(CANDIDATES)

    bars = [[p % 12 for p in melody[b0:b0 + 4] if p is not None]
            for b0 in range(0, len(melody), 4)]
    score = []
    for pcs in bars:
        row = []
        for key in keys:
            if not pcs:
                row.append(0.0)
                continue
            good = sum(1 for pc in pcs if pc in chords[key])
            bad = sum(1 for pc in pcs
                      if (pc - roots[key]) % 12 in (1, 2, 6, 11) and pc not in chords[key])
            value = (good - 0.9 * bad) / len(pcs)
            if pcs[0] == roots[key]:
                value += 0.35
            row.append(value)
        score.append(row)

    negative = -1e9
    transition = [[0.0] * len(keys) for _ in keys]
    for i, a in enumerate(keys):
        for j, b in enumerate(keys):
            if a == b:
                transition[i][j] = 0.55
            else:
                transition[i][j] = 0.35 if (roots[a] - roots[b]) % 12 in (5, 7) else 0.0

    dp = [[negative] * len(keys) for _ in bars]
    back = [[0] * len(keys) for _ in bars]
    for ci in range(len(keys)):
        dp[0][ci] = score[0][ci] + (0.5 if keys[ci] == 'C' else 0.0)
    for bi in range(1, len(bars)):
        for ci in range(len(keys)):
            best, arg = negative, 0
            for pi in range(len(keys)):
                value = dp[bi - 1][pi] + transition[pi][ci]
                if value > best:
                    best, arg = value, pi
            dp[bi][ci] = best + score[bi][ci]
            back[bi][ci] = arg
    end = max(range(len(keys)), key=lambda c: dp[-1][c] + (0.6 if keys[c] in ('C', 'Am') else 0.0))
    picked = [0] * len(bars)
    current = end
    for bi in range(len(bars) - 1, -1, -1):
        picked[bi] = current
        current = back[bi][current]
    print(' '.join(LABELS[keys[c]] for c in picked))


if __name__ == '__main__':
    main()
