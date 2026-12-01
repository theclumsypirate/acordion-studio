
import numpy as np, wave
w = wave.open('/tmp/ac_head.wav'); n = w.getnframes(); sr = w.getframerate()
d = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float32)/32768
hop = int(sr*0.05)
env = [float(np.sqrt((d[i:i+hop]**2).mean())) for i in range(0, int(2.6*sr), hop)]
print(' '.join(f'{x:.3f}' for x in env))
