# Lists every model's presets from vehicle_metadata.rpf (extract_vehicle_metadata.cmd): for each preset its kit,
# label and exact part list (entry +0x20/+0x30 = (offset<<20)|n into the part-hash pool; see NOTES.md) and its
# kind (Police, Taxi...) from the part names. Needs names.txt.gz (the public name list) beside it. Writes classified.json.
# Usage: python classify_presets.py [path to vehicle_metadata.rpf folder]
import struct,os,gzip,re,json,collections,sys
def joaat(s):
    h=0
    for c in s.lower().encode():
        h=(h+c)&0xffffffff; h=(h+(h<<10))&0xffffffff; h^=h>>6
    h=(h+(h<<3))&0xffffffff; h^=h>>11; h=(h+(h<<15))&0xffffffff; return h
words=set()
for line in gzip.open('names.txt.gz','rt',errors='replace'):
    p=line.split('\t')[0]; b=p.rsplit('/',1)[-1].split('.')[0]
    if b and not '@' in b and len(b)<60: words.add(b)
words|={'police','taxi','clean','final','sheriff','ambulance','fire','news','military','army','security','coastguard','livery'}
d={joaat(w):w for w in words}
ROOT=os.path.expanduser(sys.argv[1] if len(sys.argv)>1 else "~/mnt/Kerosene/research/vehicles/meta/raw/packs.rpf/packs/base/data/vehicles/vehicle_metadata.rpf")
TAGS=[('Police',re.compile(r'serv911|lightbar|bullbar_light|siren|pushbar|push_bar|_pol_|police')),
      ('Taxi',re.compile(r'taxi')),('Ambulance',re.compile(r'ambul|paramed')),('Fire',re.compile(r'_fire|fire_')),
      ('Security',re.compile(r'secur|gruppe')),('News',re.compile(r'weazel|news')),('Military',re.compile(r'army|militar|camo'))]
IGN=('caliper','brakedisc','tyre_')
out={}; stats=collections.Counter()
for m in sorted(os.listdir(ROOT)):
    f=os.path.join(ROOT,m,'vehicleinfo.zmt')
    if not os.path.isfile(f): continue
    b=open(f,'rb').read(); W=lambda o: struct.unpack_from('<I',b,o)[0]; Q=lambda o: struct.unpack_from('<Q',b,o)[0]
    jm=joaat(m)
    base=None
    for o in range(0,len(b)-16,8):
        if W(o)==0x4a and 0x50000000<=Q(o+8)<0x50000000+len(b): base=Q(o+8)-0x50000000; break
    if base is None: stats['nobase']+=1; continue
    ents=[]
    for o in range(12,len(b)-0x90,4):
        if W(o)==jm and W(o-8)==0 and W(o-4) not in (0,1,0x101,jm) and W(o-12) and Q(o-12+0x20)&0xfff00000 and Q(o-12+0x20)&0xfffff==Q(o-12+0x30)&0xfffff and Q(o-12+0x20)&0xfffff<0x100:
            ents.append(o-12)
    if not ents: stats['noents']+=1; continue
    res=[]
    for e in ents:
        s=(Q(e+0x20)>>20)+base; en=(Q(e+0x30)>>20)+base
        if not (0<s<en<=len(b)) or (en-s)//4!=W(e+0x18): stats['badrange']+=1; stats['bad:'+m]+=1; continue
        names=[d[W(x)] for x in range(s,en,4) if W(x) in d]
        names=[n for n in names if not n.startswith(IGN)]
        tag=d.get(W(s-4),'%08x'%W(s-4))
        kind=[]
        for t,rx in TAGS:
            if any(rx.search(x) for x in names): kind.append(t)
        res.append(dict(preset='%08X'%W(e),kit='%08X'%W(e+8),n=W(e+0x18),span=(en-s)//4,label=tag,kind=kind,parts=names))
    stats['ok']+=1
    out[m]=res
json.dump(out,open('classified.json','w'),indent=1)
print(stats)
