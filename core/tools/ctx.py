import sys,struct,pickle,collections
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
OPS={0x07:'conv',0x08:'mul',0x09:'div',0x0A:'rem',0x0B:'mod',0x0C:'add',0x0D:'sub',0x0E:'and',0x0F:'or',0x10:'xor',0x11:'neg',0x12:'not',0x13:'shl',0x14:'shr',0x15:'cmp',0x45:'pop',0x86:'dup',0x9C:'ret',0x9D:'exit',0x9E:'popz',0xB6:'b',0xB7:'bt',0xB8:'bf',0xBA:'pushenv',0xBB:'popenv',0xC0:'push',0xC1:'pushloc',0xC2:'pushglb',0xC3:'pushbltn',0x84:'pushi',0xD9:'call',0xFF:'break'}
SZ={0:8,1:4,2:4,3:8,4:4,5:4,6:4,7:4,0xF:0}; T='dfilbvsx'+'.......e'
co=ch['CODE'][0]; n=u32(co); want=sys.argv[2]; shown=0; kinds=collections.Counter()
for i in range(n):
    p=u32(co+4+4*i); L=u32(p+4); a=p+12+i32(p+12)+u32(p+16); end=a+L; pos=a; hist=[]
    while pos<end:
        w=u32(pos); op=w>>24; t1=(w>>16)&0xF; t2=(w>>20)&0xF; ln=4; extra=''
        if op in (0xC0,0xC1,0xC2,0xC3):
            ln+=SZ[t1]
            if t1==5: extra=' vt=%02x'%(u32(pos+4)>>24)
            elif t1==15: extra=' %d'%(w&0xFFFF if w&0xFFFF<0x8000 else (w&0xFFFF)-0x10000)
        elif op==0x45 and t1!=15: ln+=4; extra=' vt=%02x'%(u32(pos+4)>>24)
        elif op==0xD9: ln+=4
        elif op==0x84: extra=' %d'%((w&0xFFFF) if (w&0xFFFF)<0x8000 else (w&0xFFFF)-0x10000)
        txt='%s.%s.%s inst=%d%s'%(OPS[op],T[t1],T[t2],(w&0xFFFF) if (w&0xFFFF)<0x8000 else (w&0xFFFF)-0x10000,extra)
        hist.append(txt)
        if op==0x45 and want in txt and shown<4: print('---',i); print('\n'.join(hist[-7:])); shown+=1
        if op==0x45: kinds[(T[t1],T[t2],txt.split('vt=')[1] if 'vt=' in txt else '')]+=1
        pos+=ln
print(kinds)
