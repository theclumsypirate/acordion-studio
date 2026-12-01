#!/usr/bin/env python3
"""Render an Ode to Joy MP4 with the exact key/bass highlights from the GUI."""
import json, math, os, subprocess, wave
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(HERE, "assets")
OUTDIR = os.path.join(HERE, "images_scratch")
os.makedirs(OUTDIR, exist_ok=True)

base = Image.open(os.path.join(ASSETS, "accordion_front.png")).convert("RGBA")
km = json.load(open(os.path.join(ASSETS, "key_map.json")))
key_poly = {e["name"]: np.array(e["poly"], float) for e in km["keys"]}
bass_poly = {}
for e in km["bass"]:
    bass_poly.setdefault(e["name"], np.array(e["poly"], float))

# Ode to Joy, transposed into the range this accordion actually has
melody = ["E3", "E3", "F3", "G3", "G3", "F3", "E3", "D3",
          "C3", "C3", "D3", "E3", "E3", "D3", "D3",
          "E3", "E3", "F3", "G3", "G3", "F3", "E3", "D3",
          "C3", "C3", "D3", "E3", "D3", "C3", "C3"]
bass = ["Cmaj", "Gmaj"] * 15
BPM = 120
BEAT = 60.0 / BPM
FPS = 8
per_beat = int(FPS * BEAT)
frames_dir = os.path.join(OUTDIR, "ode_frames")
os.makedirs(frames_dir, exist_ok=True)


def highlight(img, poly, scale=(1.0, 1.0), black_polys=None):
    from PIL import ImageFilter
    pts = [(float(p[0] * scale[0]), float(p[1] * scale[1])) for p in poly]
    if len(pts) < 3:
        return img
    ys = [p[1] for p in pts]
    y0, y1 = min(ys), max(ys)
    c = (sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts))

    # subtract black key polygons from the highlight mask
    tight = [(c[0] + (x - c[0]) * 0.95, c[1] + (y - c[1]) * 0.97) for x, y in pts]
    if black_polys:
        # subtract each black key polygon from the tight mask
        pass  # will use mask subtraction instead

    # very subtle outer glow
    glow = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ImageDraw.Draw(glow).polygon(
        [(c[0] + (x - c[0]) * 1.05, c[1] + (y - c[1]) * 1.07) for x, y in pts],
        fill=(170, 210, 255, 20))
    glow = glow.filter(ImageFilter.GaussianBlur(3))
    img = Image.alpha_composite(img, glow)

    # tiny contact shadow
    shadow = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ImageDraw.Draw(shadow).polygon([(x, y + 2) for x, y in pts], fill=(15, 30, 50, 30))
    shadow = shadow.filter(ImageFilter.GaussianBlur(1.5))
    img = Image.alpha_composite(img, shadow)

    # mask slightly inside the key edges, but will subtract black keys later
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).polygon([(c[0] + (x - c[0]) * 0.96, c[1] + (y - c[1]) * 0.98) for x, y in pts], fill=255)
    mask = mask.filter(ImageFilter.GaussianBlur(0.8))

    # subtract black key polygons from mask if provided
    if black_polys:
        for bp in black_polys:
            bp_scaled = [(float(p[0]), float(p[1])) for p in bp]
            if len(bp_scaled) >= 3:
                black_mask = Image.new("L", img.size, 0)
                ImageDraw.Draw(black_mask).polygon(bp_scaled, fill=255)
                black_mask = black_mask.filter(ImageFilter.GaussianBlur(1.0))
                # expand black mask slightly to ensure no spill
                black_mask = black_mask.filter(ImageFilter.MaxFilter(3))
                mask = Image.fromarray(
                    np.clip(np.array(mask, dtype=np.int16) - np.array(black_mask, dtype=np.int16), 0, 255).astype(np.uint8))

    arr = np.zeros((img.height, img.width, 4), np.uint8)
    for y in range(img.height):
        t = min(1.0, max(0.0, (y - y0) / max(y1 - y0, 1)))
        v = 0.45 + 0.55 * t
        arr[y, :, 0] = int(180 + 55 * v)
        arr[y, :, 1] = int(210 + 40 * v)
        arr[y, :, 2] = 255
        arr[y, :, 3] = int(16 + 24 * v)
    gl = Image.fromarray(arr, "RGBA")
    gl.putalpha(mask)
    img = Image.alpha_composite(img, gl)

    # extremely subtle edge catch only on far edge
    edge = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ImageDraw.Draw(edge).line([pts[0], pts[1]], fill=(240, 248, 255, 45), width=1)
    edge = edge.filter(ImageFilter.GaussianBlur(0.5))
    return Image.alpha_composite(img, edge)


frames = []
for i, note in enumerate(melody):
    img = base.copy()
    if note in key_poly:
        black_polys = [e['poly'] for e in km['keys'] if '#' in e['name']]
        img = highlight(img, key_poly[note], black_polys=black_polys)
    bc = bass[min(i, len(bass) - 1)]
    for name, poly in bass_poly.items():
        if name == bc or (bc == "Gmaj" and name == "G7"):
            img = highlight(img, poly)
    for f in range(per_beat):
        path = os.path.join(frames_dir, "f%04d.png" % (len(frames)))
        img.convert("RGB").save(path)
        frames.append(path)

# simple synth audio (sine + 2nd harmonic, soft envelope)
sr = 44100
dur = len(frames) / FPS
audio = np.zeros(int(dur * sr), np.float32)
for i, note in enumerate(melody):
    m = note[:-1]
    semi = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}.get(m, 0)
    freq = 440 * 2 ** ((semi + (int(note[-1]) - 4) * 12 - 9) / 12)
    t = np.arange(int(BEAT * 0.85 * sr)) / sr
    env = np.exp(-t * 3.0)
    audio[i * int(BEAT * sr):i * int(BEAT * sr) + len(t)] += \
        0.28 * env * (np.sin(2 * np.pi * freq * t) + 0.3 * np.sin(4 * np.pi * freq * t))
wav = os.path.join(OUTDIR, "ode_audio.wav")
with wave.open(wav, "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
    w.writeframes((np.clip(audio, -1, 1) * 32767).astype("<i2").tobytes())

out = os.path.join(OUTDIR, "ode_to_joy.mp4")
cmd = ["ffmpeg", "-y", "-framerate", str(FPS), "-i", os.path.join(frames_dir, "f%04d.png"),
       "-i", wav, "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20",
       "-c:a", "aac", "-shortest", out]
r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
if r.returncode != 0:
    print(r.stderr.decode("utf-8", "replace")[-1500:])
    raise SystemExit(1)
print("wrote", out, "frames", len(frames))
