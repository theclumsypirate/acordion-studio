
lines = open('/tmp/acordion_test_real.txt').read().splitlines()
mel = [l for l in lines if l.startswith('Melody:')][0].split()[1:]
bas = [l for l in lines if l.startswith('Bass:')][0].split()[1:]
for tag, a in (('head', 0), ('mid', 64), ('end', 113)):
    b = a + 16
    open(f'/tmp/ac_{tag}.txt','w').write('Melody: ' + ' '.join(mel[a:b]) + '\nBass: ' + ' '.join(bas[a:b]) + '\n')
    print(tag, ' '.join(bas[a:b]))
