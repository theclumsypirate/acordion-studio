
import subprocess, numpy as np, wave
for tag in ('head','mid','end'):
    mp4 = f'/tmp/ac_{tag}.mp4'
    out = subprocess.run(['ffprobe','-v','error','-show_entries','format=duration','-of','csv=p=0',mp4], capture_output=True, text=True).stdout.strip()
    subprocess.run(['ffmpeg','-v','error','-y','-i',mp4,'-map','0:a','-ac','1','-ar','22050',f'/tmp/ac_{tag}.wav'], check=True)
    w = wave.open(f'/tmp/ac_{tag}.wav'); n = w.getnframes(); sr = w.getframerate()
    d = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float32)/32768
    beat = 0.6
    on = [float(np.sqrt((d[int(k*beat*sr):int(k*beat*sr)+int(0.1*sr)]**2).mean())) for k in range(16)]
    print(tag, 'dur', out, 'rms', round(float(np.sqrt((d**2).mean())),4))
    print('   per-beat rms:', ' '.join(f'{x:.2f}' for x in on))
