import sys,glob,os
# Ogg page CRC32 (poly 0x04c11db7, no reflection)
T=[]
for i in range(256):
    r=i<<24
    for _ in range(8): r=((r<<1)^0x04c11db7)&0xffffffff if r&0x80000000 else (r<<1)&0xffffffff
    T.append(r)
def crc(b):
    c=0
    for x in b: c=((c<<8)&0xffffffff)^T[((c>>24)^x)&0xff]
    return c
bad=0;tot=0
for f in sorted(glob.glob(sys.argv[1]+'/*.ogg')):
    d=open(f,'rb').read();p=0;ok=True;pages=0
    while p<len(d):
        if d[p:p+4]!=b'OggS': ok=False;break
        ns=d[p+26];segs=d[p+27:p+27+ns];L=27+ns+sum(segs)
        pg=bytearray(d[p:p+L]);want=int.from_bytes(pg[22:26],'little');pg[22:26]=b'\0\0\0\0'
        if crc(pg)!=want: ok=False;break
        p+=L;pages+=1
    tot+=1
    if not ok: bad+=1;print('BAD',os.path.basename(f))
print('ogg files',tot,'bad',bad)
