#!/usr/bin/env python3
"""Cut a song file into short excerpts, each written to OUT_PREFIX_<start>.txt.

Usage: python3 tools/song_tools/make_segments.py SONG.txt OUT_PREFIX BEATS START [START ...]
"""
import sys


def main():
    if len(sys.argv) < 5:
        raise SystemExit(__doc__.strip())
    path, prefix, beats = sys.argv[1], sys.argv[2], int(sys.argv[3])
    melody, bass = [], []
    for line in open(path):
        lower = line.lower()
        if lower.startswith('melody:'):
            melody = line.split(':', 1)[1].split()
        elif lower.startswith('bass:'):
            bass = line.split(':', 1)[1].split()
    if not melody or not bass:
        raise SystemExit('%s needs both a Melody: and a Bass: line' % path)
    for start in [int(value) for value in sys.argv[4:]]:
        end = min(start + beats, len(bass))
        out = '%s_%d.txt' % (prefix, start)
        open(out, 'w').write('Melody: ' + ' '.join(melody[start:end]) +
                             '\nBass: ' + ' '.join(bass[start:end]) + '\n')
        print(out)


if __name__ == '__main__':
    main()
