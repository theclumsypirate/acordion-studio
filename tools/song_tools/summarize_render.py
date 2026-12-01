#!/usr/bin/env python3
"""Print duration and per-beat RMS for one or more rendered excerpts.

Usage: python3 tools/song_tools/summarize_render.py FILE.mp4 [FILE.mp4 ...] [--beat 0.6]
"""
import sys

import audio_tools


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__.strip())
    beat = 0.6
    paths = []
    arguments = sys.argv[1:]
    if '--beat' in arguments:
        index = arguments.index('--beat')
        beat = float(arguments[index + 1])
        del arguments[index:index + 2]
    paths = arguments
    for path in paths:
        data, rate = audio_tools.load_audio(path)
        beats = int(len(data) / rate / beat)
        levels = [audio_tools.rms(audio_tools.window(data, rate, k * beat, 0.1)) for k in range(beats)]
        print(path, 'duration %.2f s' % (len(data) / rate),
              'rms %.4f' % audio_tools.rms(data))
        print('  per-beat rms:', ' '.join('%.2f' % value for value in levels))


if __name__ == '__main__':
    main()
