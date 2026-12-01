#!/usr/bin/env python3
"""Print the dominant pitch classes of a left-hand-only render.

Render a song whose Melody: line is all dashes, then run this to see which notes
the bass and chord rows actually produced.

Usage: python3 tools/song_tools/check_bass_notes.py FILE.mp4 [BEAT_SECONDS]
"""
import collections
import sys

import numpy as np

import audio_tools

NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__.strip())
    path = sys.argv[1]
    beat = float(sys.argv[2]) if len(sys.argv) > 2 else 0.6
    data, rate = audio_tools.load_audio(path)
    beats = int(len(data) / rate / beat)
    histogram = collections.Counter()
    for k in range(beats):
        segment = audio_tools.window(data, rate, k * beat, 0.28)
        if not len(segment):
            continue
        segment = segment - segment.mean()
        spectrum = np.abs(np.fft.rfft(segment * np.hanning(len(segment))))
        freqs = np.fft.rfftfreq(len(segment), 1.0 / rate)
        band = (freqs > 60) & (freqs < 420)
        for index in np.argsort(spectrum[band])[::-1][:3]:
            frequency = freqs[band][index]
            if frequency <= 0:
                continue
            midi = int(round(69 + 12 * np.log2(frequency / 440.0)))
            histogram[NOTE_NAMES[midi % 12]] += 1
    print('dominant pitch classes:', dict(histogram.most_common()))


if __name__ == '__main__':
    main()
