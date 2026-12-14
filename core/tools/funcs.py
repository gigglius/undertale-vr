import sys,struct,pickle,re,collections
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]
def s(o): n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
o=ch['FUNC'][0]; n=u32(o); fn=[]
for i in range(n):
    e=o+4+12*i; fn.append((s(u32(e)),u32(e+4)))
o=ch['SCPT'][0]; sc=set()
for i in range(u32(o)): sc.add(s(u32(u32(o+4+4*i))))
o=ch['CODE'][0]; c=u32(o); total=0
for i in range(c):
    e=u32(o+4+4*i); total+=u32(e+4)
print('FUNC entries',n,'script names',len(sc),'CODE bytecode bytes',total)
b=[(a,k) for a,k in fn if a not in sc]
print('engine built-ins called:',len(b),' calls total',sum(k for a,k in b))
cat=collections.defaultdict(list)
for a,k in sorted(b): cat[a.split('_')[0]].append(f'{a}({k})')
for k in sorted(cat,key=lambda k:-len(cat[k])): print(f'[{k}] '+' '.join(cat[k]))
