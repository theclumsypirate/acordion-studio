
import numpy as np, wave, subprocess, collections
names = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B']
subprocess.run(['ffmpeg','-v','error','-y','-i','/tmp/seg_bass.mp4','-map','0:a','-ac','1','-ar','44100','/tmp/seg_bass.wav'], check=True)
w = wave.open('/tmp/seg_bass.wav'); n = w.getnframes(); sr = w.getframerate()
d = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float32)/32768
beat = 0.6
hist = collections.Counter()
for k in range(20):
    seg = d[int(k*beat*sr):int(k*beat*sr)+int(0.28*sr)]
    seg = seg - seg.mean()
    sp = np.abs(np.fft.rfft(seg*np.hanning(len(seg))))
    fr = np.fft.rfftfreq(len(seg), 1/sr)
    band = (fr > 60) & (fr < 420)
    idx = np.argsort(sp[band])[::-1][:3]
    for i in idx:
        f = fr[band][i]
        midi = int(round(69 + 12*np.log2(f/440)))
        hist[names[midi % 12]] += 1
print('dominant pitch classes:', dict(hist.most_common()))
