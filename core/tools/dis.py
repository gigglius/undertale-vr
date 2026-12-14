import sys,struct,pickle,collections
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
OPS={0x07:'conv',0x08:'mul',0x09:'div',0x0A:'rem',0x0B:'mod',0x0C:'add',0x0D:'sub',0x0E:'and',0x0F:'or',0x10:'xor',0x11:'neg',0x12:'not',0x13:'shl',0x14:'shr',0x15:'cmp',0x45:'pop',0x86:'dup',0x9C:'ret',0x9D:'exit',0x9E:'popz',0xB6:'b',0xB7:'bt',0xB8:'bf',0xBA:'pushenv',0xBB:'popenv',0xC0:'push',0xC1:'pushloc',0xC2:'pushglb',0xC3:'pushbltn',0x84:'pushi',0xD9:'call',0xFF:'break'}
SZ={0:8,1:4,2:4,3:8,4:4,5:4,6:4,7:4,0xF:0}
co=ch['CODE'][0]; n=u32(co); st=collections.Counter(); bad=0; types=collections.Counter(); misc=collections.Counter()
for i in range(n):
    p=u32(co+4+4*i); L=u32(p+4); a=p+12+i32(p+12)+u32(p+16); end=a+L
    pos=a; starts=set(); brs=[]
    while pos<end:
        w=u32(pos); op=w>>24; starts.add(pos)
        if op not in OPS: bad+=1; print('badop',hex(op),'code',i); break
        st[OPS[op]]+=1; t1=(w>>16)&0xF; t2=(w>>20)&0xF; ln=4
        if op in (0xC0,0xC1,0xC2,0xC3): ln+=SZ[t1]; types[('push',t1)]+=1
        elif op==0x45:
            if t1==0xF: misc['pop_swap']+=1
            else: ln+=4
        elif op==0xD9: ln+=4
        elif op in (0xB6,0xB7,0xB8,0xBA,0xBB):
            off=w&0x7FFFFF
            if off&0x400000: off-=0x800000
            if (w&0xFFFFFF)==0xF00000: misc['popenv_magic']+=1
            else: brs.append((pos,pos+off*4))
        elif op==0xFF: misc[('break',w&0xFFFF)]+=1
        elif op==0x86: misc[('dup',t1,w&0xFF,(w>>8)&0xFF)]+=1
        pos+=ln
    if pos!=end: print('overrun code',i,pos-end)
    for s0,t in brs:
        if t not in starts and t!=end: bad+=1
print('bad',bad); print(st); print(types); print(misc)
