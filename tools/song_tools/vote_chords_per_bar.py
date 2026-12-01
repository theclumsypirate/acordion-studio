#!/usr/bin/env python3
"""Print the chord that most beats of each bar agree on.

Usage: python3 tools/song_tools/vote_chords_per_bar.py SONG.txt
"""
import collections
import sys


def read_song(path):
    melody, bass = [], []
    for line in open(path):
        lower = line.lower()
        if lower.startswith('melody:'):
            melody = line.split(':', 1)[1].split()
        elif lower.startswith('bass:'):
            bass = line.split(':', 1)[1].split()
    return melody, bass


def normalise(token):
    return 'Cmaj' if token in ('C', 'C2') else token


def vote(bass, bar_len=4):
    """One chord per bar: the label most beats of the bar already use."""
    bars = [bass[i:i + bar_len] for i in range(0, len(bass), bar_len)]
    chords = []
    for bar in bars:
        counts = collections.Counter(normalise(token) for token in bar if token != '-')
        chords.append(counts.most_common(1)[0][0] if counts else 'Cmaj')
    return chords


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__.strip())
    melody, bass = read_song(sys.argv[1])
    if not bass:
        raise SystemExit('no Bass: line in %s' % sys.argv[1])
    print(' '.join(vote(bass)))


if __name__ == '__main__':
    main()
