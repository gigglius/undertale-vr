import sys,struct,pickle,collections
d=open(sys.argv[1],'rb').read();ch=pickle.load(open('/home/claude/work/chunks.pkl','rb'))
u32=lambda o:struct.unpack_from('<I',d,o)[0]; i32=lambda o:struct.unpack_from('<i',d,o)[0]
def s(o): n=u32(o-4); return d[o:o+n].decode('utf-8','replace')
def plist(o): return [u32(o+4+4*i) for i in range(u32(o))]
objs=[]
for e in plist(ch['OBJT'][0]):
    objs.append(dict(name=s(u32(e)),spr=i32(e+4),vis=u32(e+8),solid=u32(e+12),depth=i32(e+16),parent=i32(e+24)))
def anc(i):
    out=[];seen=set()
    while i>=0 and i not in seen: seen.add(i);out.append(i);i=objs[i]['parent']
    return out
# candidate collision roots: objects whose name has 'solid' and that many others inherit
kids=collections.Counter()
for i,o in enumerate(objs):
    for a in anc(i)[1:]: kids[a]+=1
cand=[i for i,o in enumerate(objs) if 'solid' in o['name'].lower()]
print('objects',len(objs),'with solid flag',sum(o['solid'] for o in objs),'name-contains-solid',len(cand))
roots=[i for i in cand if objs[i]['parent']<0 or 'solid' not in objs[objs[i]['parent']]['name'].lower()]
for r in roots: print('  solid-family root #',r,'descendants',kids[r],'visible',objs[r]['vis'],'has sprite',objs[r]['spr']>=0)
solidset=set(i for i in range(len(objs)) if any(a in roots for a in anc(i)))
print('objects in solid families',len(solidset),' of which invisible',sum(1 for i in solidset if not objs[i]['vis']))
rooms=plist(ch['ROOM'][0])
st=collections.Counter(); per=[]
for r in rooms:
    w,h=u32(r+8),u32(r+12)
    bgs=plist(u32(r+40)); vb=[b for b in bgs if u32(b)]  # enabled
    bgimg=[b for b in vb if i32(b+12)>=0]
    ins=plist(u32(r+48)); tiles=plist(u32(r+52))
    ns=sum(1 for p in ins if i32(p+8) in solidset)
    per.append((w,h,len(bgimg),len(tiles),len(ins),ns))
    st['rooms']+=1; st['with_bg_image']+=bool(bgimg); st['with_tiles']+=bool(tiles); st['with_solids']+=ns>0
    st['tiles']+=len(tiles); st['instances']+=len(ins); st['solid_instances']+=ns
    st['tiles_and_solids']+= bool(tiles) and ns>0
    st['bg_only_no_tiles']+= bool(bgimg) and not tiles
print(dict(st))
import statistics
print('room size median',statistics.median(p[0] for p in per),'x',statistics.median(p[1] for p in per),' max',max(p[0] for p in per),max(p[1] for p in per))
print('solid instances per room (rooms that have them): median',statistics.median([p[5] for p in per if p[5]]))
# tile depth layers
dep=collections.Counter()
for r in rooms:
    for t in plist(u32(r+52)): dep[i32(t+28)]+=1
print('distinct tile depths',len(dep),'top',dep.most_common(8))
# shapes: which solid objects have a sprite (collision mask shape), scale usage, area coverage
withspr=[i for i in solidset if objs[i]['spr']>=0]
print('solid objects with a sprite (shaped masks)',len(withspr),' plain (no sprite)',len(solidset)-len(withspr))
use=collections.Counter(); scaled=0; cov=[]
for r in rooms:
    w,h=u32(r+8),u32(r+12); ins=plist(u32(r+48)); a=0
    for p in ins:
        o=i32(p+8)
        if o in solidset:
            use['spr' if objs[o]['spr']>=0 else 'plain']+=1
            sx,sy=struct.unpack_from('<ff',d,p+20)
            if sx!=1 or sy!=1: scaled+=1
    tiles=plist(u32(r+52))
print('solid instances by kind',dict(use),' stretched (scaled) instances',scaled)
