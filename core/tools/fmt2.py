import sys,struct,pickle,collections
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
def s(o): n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
vo,vs=ch['VARI']; ref={}
for i in range((vs-12)//20):
    e=vo+12+20*i; occ=u32(e+12); a=i32(e+16)
    for k in range(occ):
        w=u32(a+4); ref[a]=('v',i,w>>24); a+=w&0x07FFFFFF
fo=ch['FUNC'][0]; nf=u32(fo)
for i in range(nf):
    e=fo+4+12*i; occ=u32(e+4); a=i32(e+8)
    for k in range(occ):
        w=u32(a+4); ref[a]=('f',i,w>>24); a+=w&0x07FFFFFF
print('refs',len(ref),collections.Counter((r[0],r[2]) for r in ref.values()))
# check chain endpoint offsets look sane: all refs should be at var/call instruction
ops=collections.Counter(d[a+3] for a in ref); print('ops at refs',{hex(k):v for k,v in ops.items()})
# break context
co=ch['CODE'][0]; n=u32(co); shown=0
SZ={0:8,1:4,2:4,3:8,4:4,5:4,6:4,7:4,0xF:0}
for i in range(n):
    p=u32(co+4+4*i); L=u32(p+4); a=p+12+i32(p+12)+u32(p+16); end=a+L; pos=a; prev=[]
    while pos<end:
        w=u32(pos); op=w>>24; t1=(w>>16)&0xF; ln=4
        if op in (0xC0,0xC1,0xC2,0xC3): ln+=SZ[t1]
        elif op==0x45 and t1!=0xF: ln+=4
        elif op==0xD9: ln+=4
        prev.append(hex(w))
        if op==0xFF and shown<3: print('break ctx',prev[-4:],hex(u32(pos+4)) );shown+=1
        pos+=ln
