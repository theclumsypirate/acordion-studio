import struct, sys
def parse(path):
    f=open(path,'rb'); d=f.read()
    assert d[:4]==b'RIFF'
    pos=12; phdr=None
    while pos+8<=len(d):
        cid=d[pos:pos+4]; ln=struct.unpack('<I', d[pos+4:pos+8])[0]; body=d[pos+8:pos+8+ln]
        if cid==b'phdr': phdr=body
        pos+=8+ln+(ln%2)
    n=len(phdr)//38
    out=[]
    for i in range(n):
        e=phdr[i*38:(i+1)*38]
        name=e[:20].split(b'\x00')[0].decode('latin1')
        preset,bank=struct.unpack('<HH', e[20:24])
        out.append((bank,preset,name))
    return out
for p in sys.argv[1:]:
    print('==',p)
    for bank,preset,name in parse(p):
        print('  bank',bank,'prog',preset,'|',name)