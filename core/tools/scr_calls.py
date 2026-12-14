import sys,struct,pickle
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
def s(o): n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
fo=ch['FUNC'][0]; nf=u32(fo); fmap={}
for i in range(nf):
    e=fo+4+12*i; occ=u32(e+4); a=i32(e+8)
    for k in range(occ): fmap[a]=s(u32(e)); a+=u32(a+4)&0x07FFFFFF
so=ch['SCPT'][0]; co=ch['CODE'][0]
for i in range(u32(so)):
    e=u32(so+4+4*i); nm=s(u32(e)); cid=i32(e+4)
    if not nm.startswith(sys.argv[2]): continue
    p=u32(co+4+4*cid); L=u32(p+4); a=p+12+i32(p+12)+u32(p+16)
    calls=[fmap[x] for x in range(a,a+L,4) if x in fmap]
    print(nm, calls)
