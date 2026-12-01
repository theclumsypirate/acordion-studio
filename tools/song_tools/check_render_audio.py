#!/usr/bin/env python3
"""Report overall level, per-beat level and the attack envelope of a render.

Usage: python3 tools/song_tools/check_render_audio.py FILE.mp4 BEAT_SECONDS [SECONDS]
"""
import sys

import audio_tools


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__.strip())
    path = sys.argv[1]
    beat = float(sys.argv[2])
    seconds = float(sys.argv[3]) if len(sys.argv) > 3 else 3.0
    data, rate = audio_tools.load_audio(path)
    print('duration %.2f s, overall rms %.4f' % (len(data) / rate, audio_tools.rms(data)))

    beats = int(len(data) / rate / beat)
    levels = [audio_tools.rms(audio_tools.window(data, rate, k * beat, 0.1)) for k in range(beats)]
    print('per-beat rms:', ' '.join('%.2f' % value for value in levels))

    hop = 0.05
    steps = int(min(seconds, len(data) / rate) / hop)
    envelope = [audio_tools.rms(audio_tools.window(data, rate, i * hop, hop)) for i in range(steps)]
    print('50 ms envelope:', ' '.join('%.3f' % value for value in envelope))


if __name__ == '__main__':
    main()
