import sys,struct,pickle,collections
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
u16=lambda o:struct.unpack_from('<H',d,o)[0]
def plist(o): return [u32(o+4+4*i) for i in range(u32(o))]
tp=set(plist(ch['TPAG'][0])); sp=plist(ch['SPRT'][0]); okm=0; special=0
for e in sp:
    w,h=u32(e+4),u32(e+8)
    if i32(e+56)==-1: special+=1; continue
    texs=plist(e+56); assert all(t in tp for t in texs)
    m=e+60+4*len(texs); nm=u32(m); rowb=(w+7)//8
    nxt=m+4+nm*rowb*h
    okm+=1
print('sprites',len(sp),'special-format',special,'plain parsed',okm)
# TPAG fields and page ids
pages=collections.Counter(u16(t+20) for t in tp); print('tpag pages used',len(pages),'max page',max(pages))
tx=plist(ch['TXTR'][0]); print('TXTR first entry raw',[hex(u32(tx[0]+4*k)) for k in range(3)])
a=u32(tx[0]+4); print('png sig ok',d[a:a+8]==b'\x89PNG\r\n\x1a\n')
for t in tx[:2]:
    a=u32(t+4); print(' page size',struct.unpack('>II',d[a+16:a+24]))
# BGND: name,transparent,smooth,preload,tpag
bg=plist(ch['BGND'][0]); print('bg tpag ok',all(u32(b+16) in tp or u32(b+16)==0 for b in bg))
# FONT
fo=ch['FONT'][0]; fl=plist(fo); f=fl[0]
print('font raw',[hex(u32(f+4*k)) for k in range(12)])
