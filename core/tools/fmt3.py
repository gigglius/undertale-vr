import sys,struct,pickle,collections
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
f32=lambda o:struct.unpack_from('<f',d,o)[0]
def s(o): n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
def plist(o): return [u32(o+4+4*i) for i in range(u32(o))]
# OBJT: find events list position: after 20 u32 fields + vertices
ev=collections.Counter(); acts=collections.Counter(); ncode=u32(ch['CODE'][0]); badc=0
for e in plist(ch['OBJT'][0]):
    nv=i32(e+64); p=e+80+8*nv
    lists=plist(p)
    assert len(lists)==13
    for t,lp in enumerate(lists):
        for ee in plist(lp):
            sub=u32(ee); al=plist(ee+4); ev[(t, sub if t not in (4,) else 'obj')]+=1
            for a in al:
                acts[(u32(a),u32(a+4),u32(a+8))]+=1; cid=i32(a+32)
                if not (0<=cid<ncode): badc+=1
print('event kinds',sorted(ev.items(),key=lambda x:str(x[0]))); print('action lib/id/kind',acts,'bad code ids',badc)
g=ch['GEN8'][0]; p=g+0x80
# find room order: count then u32s; search where count==336 after GEN8 fixed part
for off in range(0x40,0x200,4):
    if u32(g+off)==336: print('room order count at GEN8+',hex(off), 'first rooms',[u32(g+off+4+4*i) for i in range(5)]); break
