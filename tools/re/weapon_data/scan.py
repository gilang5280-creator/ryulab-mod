# scan files for u32 occurrences (aligned) of item hashes from sets; print files with hits
import sys,struct,os,json,collections
sys.path.insert(0,'/tmp/wm2/scripts')
from peek import items
sets=collections.defaultdict(set)
for it in items:
    sets['%08X'%it['h16']].add(it['id'])
want={'fin':sets['2740FCEB'],'mod':sets['C38FD3EF'],'wep':sets['E68A4A98']}
ammo_cls=[k for k in sets if k=='A9F2C2E1']
root=sys.argv[1]; res=[]
for dp,dn,fn in os.walk(root):
    for f in fn:
        p=os.path.join(dp,f); d=open(p,'rb').read(); n=len(d)//4
        if n==0: continue
        u=set(struct.unpack('<%dI'%n,d[:n*4]))
        h={k:len(u&v) for k,v in want.items()}
        if any(h.values()): res.append((p[len(root):],len(d),h))
for r in sorted(res,key=lambda r:-sum(r[2].values())): print(r)
