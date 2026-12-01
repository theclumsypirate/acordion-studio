
lines = open('/tmp/acordion_test_real.txt').read().splitlines()
mel = [l for l in lines if l.startswith('Melody:')][0].split()[1:]
bas = [l for l in lines if l.startswith('Bass:')][0].split()[1:]
open('/tmp/seg_head.txt','w').write('Melody: ' + ' '.join(mel[:20]) + '\nBass: ' + ' '.join(bas[:20]) + '\n')
open('/tmp/seg_mid.txt','w').write('Melody: ' + ' '.join(mel[60:80]) + '\nBass: ' + ' '.join(bas[60:80]) + '\n')
print('head:', ' '.join(bas[:20]))
print('mid :', ' '.join(bas[60:80]))
