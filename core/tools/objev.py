import sys,struct,pickle
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
def s(o): n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
def plist(o): return [u32(o+4+4*i) for i in range(u32(o))]
objs=[]
for e in plist(ch['OBJT'][0]):
    nv=i32(e+64); lp=e+80+8*nv
    evs=[]
    for t,l in enumerate(plist(lp)):
        for ee in plist(l): evs.append((t,u32(ee)))
    objs.append((s(u32(e)),i32(e+24),evs,u32(e+12)))
o=[i for i,x in enumerate(objs) if x[0]==sys.argv[2]][0]
while o>=0:
    nm,par,evs,solid=objs[o]
    print(nm,'solid',solid,'events',[(t,(objs[sb][0] if t==4 else sb)) for t,sb in evs])
    o=par
