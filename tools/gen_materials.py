"""Generate subtle PBR base-colour textures for the downloaded accordion GLB."""
import os, numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'assets', 'textures')
os.makedirs(OUT, exist_ok=True)
N = 1024
rng = np.random.default_rng(7)
noise = rng.random((N, N)).astype(np.float32)

def save(name, rgb):
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(os.path.join(OUT, name + '.png'))

# white/cream bellows fabric with fine vertical weave
v = np.sin(np.linspace(0, 260 * np.pi, N)) * 0.5 + 0.5
weave = v[None, :] * 0.5 + noise * 0.5
t = np.clip(weave, 0, 1)[..., None]
save('bellows', np.array([0.80, 0.81, 0.83]) * (1 - t) + np.array([0.99, 0.99, 1.0]) * t)

# matte black case plastic
t = np.clip(noise * 0.6 + 0.15, 0, 1)[..., None]
save('case', np.array([0.012, 0.013, 0.016]) * (1 - t) + np.array([0.055, 0.057, 0.065]) * t)

# brushed gold grille
streak = np.sin(np.linspace(0, 600 * np.pi, N))[None, :] * 0.03
t = np.clip(noise * 0.5 + streak + 0.3, 0, 1)[..., None]
save('gold', np.array([0.42, 0.25, 0.05]) * (1 - t) + np.array([0.95, 0.72, 0.22]) * t)

# ivory / ebony keys
t = np.clip(noise * 0.35 + 0.55, 0, 1)[..., None]
save('ivory', np.array([0.82, 0.78, 0.68]) * (1 - t) + np.array([0.99, 0.97, 0.9]) * t)
save('ebony', np.array([0.01, 0.01, 0.014]) * (1 - t) + np.array([0.05, 0.048, 0.06]) * t)
print('materials written to', OUT)
