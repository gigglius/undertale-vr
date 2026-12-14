import sys,struct,collections,hashlib
d=open(sys.argv[1],'rb').read()
u32=lambda o:struct.unpack_from('<I',d,o)[0]
i32=lambda o:struct.unpack_from('<i',d,o)[0]
def s(o):  # GM string pointer -> points at chars, length at o-4
    n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
print('file bytes',len(d),'md5',hashlib.md5(d).hexdigest())
assert d[:4]==b'FORM'; print('FORM size',u32(4))
ch={};p=8
while p<len(d):
    name=d[p:p+4].decode();sz=u32(p+4);ch[name]=(p+8,sz);p+=8+sz
for k,(o,sz) in ch.items(): print(f'  {k} off={o} size={sz}')
g=ch['GEN8'][0]
print('GEN8 debug',d[g],'bytecode',d[g+1])
print('GEN8 version', [u32(g+44+4*i) for i in range(4)], 'window',u32(g+60),u32(g+64))
print('GEN8 steamappid?',u32(g+0x70) if True else '')
def plist(n):
    o=ch[n][0]; c=u32(o); return [u32(o+4+4*i) for i in range(c)]
for n in ['SOND','AGRP','SPRT','BGND','PATH','SCPT','SHDR','FONT','TMLN','OBJT','ROOM','TPAG','CODE','STRG','TXTR','AUDO','EXTN','DAFL','LANG','GLOB']:
    if n in ch and ch[n][1]>=4:
        try: print(n,'count',u32(ch[n][0]))
        except Exception as e: print(n,'?',e)
    elif n in ch: print(n,'empty')
import pickle; pickle.dump({k:v for k,v in ch.items()},open('/home/claude/work/chunks.pkl','wb'))
