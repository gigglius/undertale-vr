import sys,struct,pickle,collections
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
u16=lambda o:struct.unpack_from('<H',d,o)[0]
def s(o): n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
vo,vs=ch['VARI']; print('VARI hdr',u32(vo),u32(vo+4),u32(vo+8), 'entries',(vs-12)/20)
ent=[(s(u32(vo+12+20*i)),i32(vo+16+20*i),i32(vo+20+20*i),u32(vo+24+20*i),i32(vo+28+20*i)) for i in range((vs-12)//20)]
print('by insttype',collections.Counter(e[1] for e in ent))
print('varid -6 (builtin):',sorted(set(e[0] for e in ent if e[2]==-6)))
print('max id self',max(e[2] for e in ent if e[1]==-1),'global',max(e[2] for e in ent if e[1]==-5),'local',max(e[2] for e in ent if e[1]==-7))
# CODE entry layout
co=ch['CODE'][0]; n=u32(co); ptrs=[u32(co+4+4*i) for i in range(n)]
for p in ptrs[:3]:
    print('code entry raw',[hex(u32(p+4*k)) for k in range(6)], 'len',u32(p+4))
print('entry spacing',ptrs[1]-ptrs[0],ptrs[2]-ptrs[1])
fo,fs=ch['FUNC']; nf=u32(fo); lo=fo+4+12*nf; print('FUNC n',nf,'locals section count',u32(lo))
