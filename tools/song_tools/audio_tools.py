"""Shared audio helpers for the render checks (needs numpy and ffmpeg)."""
import os
import subprocess
import tempfile
import wave

import numpy as np


def read_wav(path):
    handle = wave.open(path)
    frames = handle.getnframes()
    rate = handle.getframerate()
    data = np.frombuffer(handle.readframes(frames), dtype=np.int16).astype(np.float32) / 32768.0
    return data, rate


def load_audio(path):
    """Mono float samples from a WAV file or from the audio track of a video."""
    if path.lower().endswith('.wav'):
        return read_wav(path)
    handle = tempfile.NamedTemporaryFile(suffix='.wav', delete=False)
    handle.close()
    try:
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', path, '-map', '0:a',
                        '-ac', '1', '-ar', '22050', handle.name], check=True)
        return read_wav(handle.name)
    finally:
        os.unlink(handle.name)


def rms(samples):
    return float(np.sqrt((samples ** 2).mean())) if len(samples) else 0.0


def window(data, rate, start_seconds, length_seconds):
    start = int(start_seconds * rate)
    return data[start:start + int(length_seconds * rate)]
