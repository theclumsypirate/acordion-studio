#!/usr/bin/env python3
"""Turn a rough per-beat bass line into a bar-based left-hand chart.

The melody is kept as written; the bass is replaced by the chord each bar votes
for, leading dominants become seventh chords and the piece closes on a single
bass note.  The actual left hand (bass, counterbass, chord) is played by
leftHandPattern() in src/theory.h.

Usage: python3 tools/song_tools/build_left_hand_song.py IN.txt OUT.txt
"""
import sys

from vote_chords_per_bar import read_song, vote


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__.strip())
    melody, bass = read_song(sys.argv[1])
    if not melody or not bass:
        raise SystemExit('%s needs both a Melody: and a Bass: line' % sys.argv[1])
    beats = len(bass)
    chords = vote(bass, 4)

    # A dominant seventh before the tonic is what a player's turn-around does.
    for i in range(len(chords) - 1):
        if chords[i] == 'Emin' and chords[i + 1] == 'Amin':
            chords[i] = 'E7'
    chords[0] = 'Cmaj'
    chords[-2] = 'E7'
    chords[-1] = 'Amin'

    new_bass = []
    for chord in chords:
        new_bass.extend([chord] * 4)
    new_bass = new_bass[:beats]
    new_bass[-1] = 'A2'          # final single bass note
    out = 'Melody: ' + ' '.join(melody) + '\nBass: ' + ' '.join(new_bass) + '\n'
    open(sys.argv[2], 'w').write(out)
    print('wrote %s (%d beats)' % (sys.argv[2], beats))


if __name__ == '__main__':
    main()
