import sys,struct,pickle
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]
o=ch['STRG'][0]; S=set()
for i in range(u32(o)):
    e=u32(o+4+4*i); n=u32(e); S.add(d[e+4:e+4+n].decode('utf-8','replace'))
for k in ['file0','file1','file8','file9','undertale.ini','config.ini','system_information_962','system_information_963','dr.ini']:
    print(k, k in S)
