"""Regenerate the three PNG textures embedded in the accordion GLBs."""
from PIL import Image
import numpy as np
base = '/home/dani/Downloads/Accordion/accordion/tex/'
brown = np.asarray(Image.open(base + 'Leather0071_1_S.jpg').convert('RGB')).astype(np.float32) / 255
tan = np.asarray(Image.open(base + 'Leather0016_4_S.jpg').convert('RGB')).astype(np.float32) / 255
bel = np.clip(tan + 0.8, 0, 1)                       # bellows: brightened leather
Image.fromarray((bel * 255).astype(np.uint8)).save('/tmp/bellows_base.png')
g = brown.mean(axis=2)
v = np.clip(0.42 + 0.55 * g, 0, 1)                   # strap: light warm grey
Image.fromarray((np.stack([v, v * 0.97, v * 0.90], axis=2) * 255).astype(np.uint8)).save('/tmp/belt_base.png')
v2 = np.clip(0.40 + 0.55 * g, 0, 1)                  # rim frames: light warm grey
Image.fromarray((np.stack([v2, v2 * 0.96, v2 * 0.88], axis=2) * 255).astype(np.uint8)).save('/tmp/rim_base.png')
print('textures written')
