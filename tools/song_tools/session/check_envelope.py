
import numpy as np, wave
w = wave.open('/tmp/lh.wav'); n = w.getnframes(); sr = w.getframerate()
d = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float32)/32768
beat = 0.5
def rms(t0, t1):
    a, b = int(t0*sr), int(t1*sr)
    if a >= len(d): return 0.0
    seg = d[a:min(b,len(d))]
    return float(np.sqrt((seg**2).mean())) if len(seg) else 0.0
on, off = [], []
for k in range(4, 20):
    t = k*beat
    on.append(rms(t, t+0.08))
    off.append(rms(t+0.25, t+0.33))
print('beat-start rms', [round(x,3) for x in on[:8]])
print('offbeat rms   ', [round(x,3) for x in off[:8]])
print('mean on/off', round(float(np.mean(on)),3), round(float(np.mean(off)),3))
# low band energy check on a chord hit
import struct
