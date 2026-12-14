import sys,struct,pickle
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
def s(o): n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
def plist(o): return [u32(o+4+4*i) for i in range(u32(o))]
fo=ch['FUNC'][0]; nf=u32(fo); ref={}
for i in range(nf):
    e=fo+4+12*i; occ=u32(e+4); a=i32(e+8)
    for k in range(occ): ref[a]='F:'+s(u32(e)); a+=u32(a+4)&0x07FFFFFF
vo,vs=ch['VARI']
for i in range((vs-12)//20):
    e=vo+12+20*i; occ=u32(e+12); a=i32(e+16)
    for k in range(occ): ref[a]=s(u32(e)); a+=u32(a+4)&0x07FFFFFF
objn=[s(u32(e)) for e in plist(ch['OBJT'][0])]
so=ch['STRG'][0]
OPS={0x07:'conv',0x08:'mul',0x09:'div',0x0A:'rem',0x0B:'mod',0x0C:'add',0x0D:'sub',0x0E:'and',0x0F:'or',0x10:'xor',0x11:'neg',0x12:'not',0x13:'shl',0x14:'shr',0x15:'cmp',0x45:'pop',0x86:'dup',0x9C:'ret',0x9D:'exit',0x9E:'popz',0xB6:'b',0xB7:'bt',0xB8:'bf',0xBA:'pushenv',0xBB:'popenv',0xC0:'push',0xC1:'pushloc',0xC2:'pushglb',0xC3:'pushbltn',0x84:'pushi',0xD9:'call',0xFF:'break'}
SZ={0:8,1:4,2:4,3:8,4:4,5:4,6:4,7:4,0xF:0}; CMP={1:'<',2:'<=',3:'==',4:'!=',5:'>=',6:'>'}
co=ch['CODE'][0]
for i in range(u32(co)):
    p=u32(co+4+4*i)
    if s(u32(p))!=sys.argv[2]: continue
    L=u32(p+4); a=p+12+i32(p+12)+u32(p+16); pos=a
    while pos<a+L:
        w=u32(pos); op=w>>24; t1=(w>>16)&0xF; v16=w&0xFFFF; v16=v16-0x10000 if v16>=0x8000 else v16; ln=4; txt=OPS[op]
        if op in (0xC0,0xC1,0xC2,0xC3):
            ln+=SZ[t1]
            if t1==5: txt+=' %s.%s'%(v16 if v16<0 else objn[v16],ref.get(pos,'?'))
            elif t1==6: e=u32(so+4+4*u32(pos+4)); txt+=' "%s"'%d[e+4:e+4+min(u32(e),40)].decode('utf-8','replace')
            elif t1==15: txt+=' %d'%v16
            elif t1==0: txt+=' %g'%struct.unpack_from('<d',d,pos+4)[0]
            elif t1==2: txt+=' %d'%i32(pos+4)
        elif op==0x84: txt+=' %d'%v16
        elif op==0x45 and t1!=15: ln+=4; txt+=' -> %s.%s'%(v16 if v16<0 else objn[v16],ref.get(pos,'?'))
        elif op==0xD9: ln+=4; txt+=' %s(%d)'%(ref.get(pos),v16)
        elif op==0x15: txt+=' '+CMP.get((w>>8)&0xff,'?')
        elif op in (0xB6,0xB7,0xB8,0xBA,0xBB):
            off=w&0x7FFFFF; off=off-0x800000 if off&0x400000 else off; txt+=' ->%d'%((pos-a)//4+off)
        print('%5d %s'%((pos-a)//4,txt)); pos+=ln
