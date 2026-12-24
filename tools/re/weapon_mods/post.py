import json,sys
sys.path.insert(0,'/tmp/wm')
from lib import *
o=json.load(open('/tmp/wm/weapon_slots.json'))
for w in o.values():
    for s in w['slots']:
        if s.get('kind')=='finish' and len(s['parts'])>=30:
            t=collections.Counter(H(by_id[int(p['hash'],16)]['h12']) for p in s['parts']).most_common(1)[0][0]
            s['finishType']=t; s['partCount']=len(s['parts']); s['parts']=[]; s['partsIn']='finishes.json types[type=%s]'%t
json.dump(o,open('/tmp/wm/weapon_slots.json','w'),indent=1,ensure_ascii=False)
L=['# GTA VI 1.0.2.1 weapon customization (from catalog_sp: 2de9c089 type->child slots e1b6daa6 / fits 8ea5d8a6; tree dump for defaults). stats: inferred names of 5b4e9b84 stat ids']
for g,w in sorted(o.items(),key=lambda kv:(kv[1]['category'],kv[1]['name'])):
    L.append(f"\n== 0x{g} {w['name']} [{w['category']}] base slot {w['baseSlot']} base part {w['basePart']}")
    for s in w['slots']:
        if s['parent']=='gun':
            vs=[p['name'] for p in s['parts'] if p.get('variant')]
            L.append(f"  [gun] {s['slot']} {s['name']}: base part {[p['hash'] for p in s['parts'] if p['default']]}; {len(vs)} variants: {', '.join(vs)}"); continue
        if s.get('kind')=='finish':
            L.append(f"  {s['slot']} {s['name']} ({s.get('partCount',len(s['parts']))} items{', type '+s['finishType'] if s.get('finishType') else ''})"); continue
        ps=[]
        for p in s['parts']:
            x=f"{p['hash']} {p['name'] or '(unnamed)'}"+(' *DEFAULT*' if p['default'] else '')
            if p.get('stats'): x+=' '+','.join(f"{k}{v:+d}" for k,v in p['stats'].items())
            if p.get('requires'): x+=' needs '+'/'.join(sorted(set(p['requires'])))
            ps.append(x)
        L.append(f"  {s['slot']} {s['name']} (max {s['max']}, default via {s.get('defaultSource') or '-'}): "+'; '.join(ps))
open('/tmp/wm/weapon_slots.txt','w').write('\n'.join(L)+'\n')
