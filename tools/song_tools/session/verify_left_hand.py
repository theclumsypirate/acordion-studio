
import numpy as np, wave, subprocess, collections
names = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B']
def load(path):
    w = wave.open(path); n = w.getnframes(); sr = w.getframerate()
    d = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float32)/32768
    return d, sr
def bass_pc(seg, sr):
    seg = seg - seg.mean()
    win = np.hanning(len(seg))
    sp = np.abs(np.fft.rfft(seg*win))
    freqs = np.fft.rfftfreq(len(seg), 1/sr)
    band = (freqs > 60) & (freqs < 260)
    if not band.any(): return None, 0.0
    i = np.argmax(sp[band])
    f = freqs[band][i]
    if f <= 0: return None, 0.0
    midi = int(round(69 + 12*np.log2(f/440)))
    return names[midi % 12], float(sp[band][i])
for tag in ('head','mid'):
    subprocess.run(['ffmpeg','-v','error','-y','-i',f'/tmp/seg_{tag}.mp4','-map','0:a','-ac','1','-ar','22050',f'/tmp/seg_{tag}.wav'], check=True)
    d, sr = load(f'/tmp/seg_{tag}.wav')
    print(tag, 'rms', round(float(np.sqrt((d**2).mean())),4), 'dur', round(len(d)/sr,2))
    beat = 60/100
    seq = []
    for k in range(4, 20):
        t = k*beat
        seg = d[int(t*sr):int(t*sr)+int(0.12*sr)]
        pc, strength = bass_pc(seg, sr)
        seq.append(pc)
    print('  bass pitch class per beat:', ' '.join(x or '?' for x in seq))
    on = [float(np.sqrt((d[int(k*beat*sr):int(k*beat*sr)+int(0.09*sr)]**2).mean())) for k in range(4,20)]
    off = [float(np.sqrt((d[int((k*beat+0.3)*sr):int((k*beat+0.3)*sr)+int(0.09*sr)]**2).mean())) for k in range(4,20)]
    print('  onbeat rms', round(float(np.mean(on)),3), 'offbeat rms', round(float(np.mean(off)),3))
