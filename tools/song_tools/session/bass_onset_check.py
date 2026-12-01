
import numpy as np, wave, subprocess
names = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B']
subprocess.run(['ffmpeg','-v','error','-y','-i','/tmp/seg_bass.mp4','-map','0:a','-ac','1','-ar','22050','/tmp/seg_bass.wav'], check=True)
w = wave.open('/tmp/seg_bass.wav'); n = w.getnframes(); sr = w.getframerate()
d = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float32)/32768
beat = 0.6
res = []
for k in range(20):
    seg = d[int(k*beat*sr):int(k*beat*sr)+int(0.15*sr)]
    seg = seg - seg.mean()
    sp = np.abs(np.fft.rfft(seg*np.hanning(len(seg))))
    fr = np.fft.rfftfreq(len(seg), 1/sr)
    band = (fr > 50) & (fr < 400)
    f = fr[band][np.argmax(sp[band])]
    midi = int(round(69 + 12*np.log2(f/440)))
    res.append((names[midi%12], midi))
print(' '.join(f'{p}{m}' for p,m in res))
