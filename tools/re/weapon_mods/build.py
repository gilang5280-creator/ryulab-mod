from lib import *
import re
M={e['e9806307']:e for e in cs['5b4e9b84']}
STAT={0x0E0EA75B:'handling',0x923A16FE:'accuracy',0x1D7F9A9E:'range'}
# weapon display names from Kerosene's list
disp={}; cat={}
for l in open(os.path.expanduser('~/mnt/Kerosene/data/weapons.txt'),encoding='utf-8'):
    if l.startswith('0x'):
        p=l.rstrip('\n').split('|'); disp[int(p[0],16)]=p[1]; cat[int(p[0],16)]=p[2]
def ttext(h):
    return clean(EN.get(h,''))
def stats(p):
    out={}
    for x in by_id[p]['h80']:
        e=M.get(x)
        if e: out[STAT.get(e['1b60404d'],H(e['1b60404d']))]=out.get(STAT.get(e['1b60404d'],H(e['1b60404d'])),0)+e['1e720953']
    return out
def tagtexts(p):
    req=[];prov=[]
    for t,_ in by_id[p]['tags']:
        s=ttext(t)
        if not s: continue
        if s.lower().startswith('requires compatible'): req.append(s[len('Requires compatible '):])
        else: prov.append(s)
    return req,prov
TAGCAT={0x79FF1C54:'Magazine',0x862FEA23:'Muzzle',0xD8FB41AB:'Optic',0x29C82683:'Light / Laser',0x7B71EFEA:'Foregrip',
        0xA2F2410C:'Barrel',0xBF529E34:'Trigger',0x526DB5AA:'Iron Sights',0x4461AA29:'Stock',0x85B25A13:'Grip'}
PROVCAT={'frame':'Frame','handguard':'Handguard','pistol grip':'Pistol Grip','forend':'Forend','handle':'Handle','stock':'Stock',
         'barrel':'Barrel','iron sight':'Iron Sights','slide':'Slide','optic':'Optic'}
FINTYPE={0x9C86F6B6:'color',0x641BF9A2:'color',0x5357A2C2:'color',0xC387AF9C:'color',0xDE643DF8:'color',0xD188648B:'color',
         0x2F5E5DB8:'material',0xB793F612:'material',0x8BA553A9:'material',0xD97EA54E:'material',0x0FD1B8A0:'coating',0x8FCCB5E2:'coating',
         0xF0EEF9A1:'camo',0xA4BCBFB3:'woodstain'}
FINSLOT={0x45302DEC:'Finish: Primary Frame - Color (inferred region)',0xCB1BAF9F:'Finish: Primary Frame - Coating/Plating (inferred region)',
 0xAA5F82D3:'Finish: Secondary Parts - Color (inferred region)',0x3DAD1679:'Finish: Secondary Parts - Coating/Plating (inferred region)',
 0x02474CD2:'Finish: Metal Region 3 - Color (region unidentified)',0x6C9AA1B6:'Finish: Metal Region 3 - Coating/Plating (region unidentified)',
 0x197D1EB0:'Finish: Details - Color (inferred region)',0x79F7931E:'Finish: Details - Coating/Plating (inferred region)',
 0x9D70DBEB:'Finish: Polymer Furniture - Color',0xC312A58A:'Finish: Polymer Furniture - Coating',
 0x8D89D952:'Finish: Polymer Furniture 2 - Color',0xCF468D2A:'Finish: Polymer Furniture 2 - Coating',
 0x8CF182E6:'Finish: Wood Furniture - Stain',0x06FF21B4:'Finish: Camo / Pattern',
 0xE52C5697:'Finish: Camo option A (unnamed, 3 items)',0xEE5C0DB9:'Finish: Camo option B (unnamed, 54 items)'}
OPTIONAL={'Muzzle','Optic','Light / Laser','Foregrip','Magwell','Shell Holder','Accessory'}
PISTOL=False
def classify(s,ps,PISTOL=False):
    names=[name(p) for p in ps]; tags=collections.Counter(t[0] for p in ps for t in by_id[p]['tags'])
    descs=' '.join(lab(p,L_DESC) for p in ps)
    if ps and (all(by_id[p]['h16']==FIN for p in ps) or (any(by_id[p]['h16']==FIN for p in ps) and not any(name(p) for p in ps))):
        return FINSLOT.get(s,'Finish: weapon-specific (unnamed)'),'finish'
    prov=collections.Counter(pv.lower() for p in ps for pv in tagtexts(p)[1])
    j=' | '.join(names)
    realn=[n for n in names if n]
    if realn and sum(1 for n in realn if re.search(r'\d"',n))*2>=len(realn): return 'Barrel','name'
    if tags[0x79FF1C54] or re.search(r'\d+-Round|Drum',j): return 'Magazine','tag/name'
    if tags[0x862FEA23] or re.search(r'Suppressor|Compensator|Muzzle Brake|Flash Hider|Thread Cap|Choke',j): return 'Muzzle','tag/name'
    for pv,_ in prov.most_common():
        if pv in PROVCAT and pv!='optic': return PROVCAT[pv],'game tag text'
    if tags[0xD8FB41AB] or 'Toggle view' in descs or 'Forced zoom' in descs or re.search(r'Red Dot|Holo|Micro|Zoom|Ranger',j): return 'Optic','tag/name/desc'
    if tags[0x29C82683] or 'Toggle with while aiming' in descs: return 'Light / Laser','tag/desc'
    if tags[0x7B71EFEA] or 'Foregrip' in j: return 'Foregrip','tag/name'
    for t,c in TAGCAT.items():
        if tags[t]: return c,'tag'
    if re.search(r'\d+(\.\d+)?"',j): return 'Barrel','name'
    if 'Slight zoom when aiming without optics' in descs: return 'Iron Sights','desc'
    if 'Compatible with' in descs or 'Adds rail' in descs: return 'Handguard','desc'
    if 'Flared' in j: return 'Magwell','name (guess)'
    if 'Shell Holder' in j: return 'Shell Holder','name'
    if 'Engraved' in j: return 'Engraving','name'
    real=[n for n in names if n]
    if not ps: return 'Empty slot (no catalog parts)','none'
    if not real: return 'Hidden part (unnamed)','none'
    st=set(real)
    if st=={'Standard'} or (len(st)==1 and st<= {'Modular','Wood'}): return 'Fixed part (single option)','none'
    if st & {'Polymer','Wood','Rubber'} and st<= {'Polymer','Wood','Rubber'}: return 'Furniture material (likely stock/handguard)','name (guess)'
    if 'Full Auto' in st: return 'Fire Mode (likely)','name (guess)'
    if st & {'Modern','Tactical','Vented'}:
        return ('Slide (likely)' if PISTOL else 'Receiver / Body (likely)'),'name (guess)'
    return 'Part (unidentified)','none'
def rounds(n):
    m=re.match(r'(\d+)-Round',n); return int(m.group(1)) if m else 999
def pick_default(slotname,ps):
    if slotname=='Muzzle':
        fh=[p for p in ps if 'Flash Hider' in name(p) and not by_id[p]['h80']]
        return fh[0] if len(fh)==1 else None
    if slotname in OPTIONAL or slotname.startswith('Finish') or not ps: return None
    nm={p:name(p) for p in ps}
    c=[p for p in ps if nm[p]=='Standard']
    if not c: c=[p for p in ps if re.search(r'\bStandard\b',nm[p])]
    if slotname=='Magazine':
        nostat=[p for p in ps if not by_id[p]['h80']] or ps
        return min(nostat,key=lambda p:rounds(nm[p]))
    if len(c)>=1:
        nostat=[p for p in c if not by_id[p]['h80']]
        return (nostat or c)[0]
    nostat=[p for p in ps if not by_id[p]['h80']]
    if len(ps)==1: return ps[0]
    if len(nostat)==1: return nostat[0]
    return None
# tree evidence
from tree import rows,par,kids
tree_parts=collections.defaultdict(list)   # gun -> list of (dict slot->set(parts)) per copy
gunset={it['id'] for it in items if it['h16']==WEAPON}
for i,(idx,d,h,s) in enumerate(rows):
    if h in gunset:
        for b in kids[i]:
            if not (rows[b][2] in by_id and children(rows[b][2])): continue
            cp={'_base':rows[b][2],'_baseslot':rows[b][3]}
            for k in kids[b]:
                cp.setdefault(rows[k][3],set()).add(rows[k][2])
                if kids[k]: cp.setdefault('_deeper',[]).append(H(rows[k][2]))
            tree_parts[h].append(cp)
out={}; unplaced_check=set(); agree=collections.Counter(); deeper=[]
guns=[it for it in items if it['h16']==WEAPON and it['id']!=0x5595784F]
for g in guns:
    gid=g['id']; PISTOL=cat.get(gid,'') in ('Pistols','Revolvers'); W={'name':disp.get(gid,name(gid)),'category':cat.get(gid,''),'type':H(g['h12']),'baseSlot':None,'basePart':None,'slots':[]}
    for gs,cnt,_ in children(gid):
        ps=fits_slot.get(gs,[])
        bases=[p for p in ps if children(p)]
        if bases and W['baseSlot'] is None: W['baseSlot']=H(gs); W['basePart']=H(bases[0])
        W['slots'].append({'slot':H(gs),'name':'Base / Variant' if bases or any(name(p) for p in ps) else 'Gun slot (unnamed parts)','parent':'gun','max':cnt,
            'parts':[{'hash':H(p),'name':name(p) or ('(standard base part)' if children(p) else ''),'default':p in bases[:1],'variant':bool(name(p)) and not children(p)} for p in ps]})
        for b in bases[:1]:
            for s,c,_ in children(b):
                ps2=fits_slot.get(s,[])
                sn,how=classify(s,ps2,PISTOL)
                d=pick_default(sn,ps2)
                parts=[]
                for p in ps2:
                    req,prov=tagtexts(p)
                    e={'hash':H(p),'name':name(p),'default':p==d}
                    st=stats(p)
                    if st: e['stats']=st
                    if req: e['requires']=req
                    if prov: e['provides']=prov
                    if by_id[p]['h16']!=MOD: e['class']=H(by_id[p]['h16'])
                    parts.append(e)
                    unplaced_check.add(p)
                W['slots'].append({'slot':H(s),'name':sn,'nameSource':how,'parent':'base','max':c,'kind':'finish' if sn.startswith('Finish') else 'part','parts':parts})
    # tree comparison
    cps=tree_parts.get(gid,[])
    if cps:
        W['treeCopies']=len(cps)
        for sl in W['slots']:
            if sl['parent']!='base' or sl.get('kind')=='finish': continue
            s=int(sl['slot'],16)
            inall=set.intersection(*[cp.get(s,set()) for cp in cps])
            d=[p['hash'] for p in sl['parts'] if p['default']]
            treed=[H(x) for x in inall]
            sl['treeOwnedAllCopies']=treed
            if len(treed)==1 and (not d or d[0]!=treed[0]):
                for p in sl['parts']: p['default']=False
                for p in sl['parts']:
                    if p['hash']==treed[0]: p['default']=True; sl['defaultSource']='tree'
            elif d: sl['defaultSource']='heuristic'
            if d and treed: agree['agree' if d[0] in treed else 'disagree']+=1
            elif d and not treed: agree['heur default, tree empty']+=1
            elif treed and not d: agree['tree has, no heur default']+=1
        for cp in cps:
            if '_deeper' in cp: deeper.append((W['name'],cp['_deeper']))
    out[H(gid)]=W
json.dump(out,open('/tmp/wm/weapon_slots.json','w'),indent=1,ensure_ascii=False)
# counts
mods={it['id'] for it in items if it['h16']==MOD}; fins={it['id'] for it in items if it['h16']==FIN}
placed_gunslot={int(p['hash'],16) for w in out.values() for s in w['slots'] if s['parent']=='gun' for p in s['parts']}
allplaced=unplaced_check|placed_gunslot
print('weapons',len(out),'with base part',sum(1 for w in out.values() if w['basePart']),'with any slot',sum(1 for w in out.values() if w['slots']))
print('part slots total',sum(1 for w in out.values() for s in w['slots'] if s['parent']=='base' and s['kind']=='part'),'finish slots',sum(1 for w in out.values() for s in w['slots'] if s.get('kind')=='finish'))
print('mods placed',len(mods&allplaced),'of',len(mods),'; finishes placed',len(fins&allplaced),'of',len(fins))
print('slot name sources',collections.Counter(s.get('nameSource') for w in out.values() for s in w['slots']))
print('slot names',collections.Counter(s['name'] for w in out.values() for s in w['slots'] if s.get('kind')=='part'))
print('tree agreement',agree); print('deeper nesting in tree',deeper[:5],len(deeper))
json.dump(sorted(H(x) for x in mods-allplaced),open('/tmp/wm/unplaced_mods.json','w'))
