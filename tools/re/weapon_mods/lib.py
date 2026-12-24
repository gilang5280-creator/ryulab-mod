import json,glob,os,re,collections,pickle,sys
C='/tmp/wm/cache.pkl'
def texts(dirs):
    t={}
    for d in dirs:
        for f in glob.glob(os.path.join(d,'**','*.json'),recursive=True):
            try:
                for k,v in json.load(open(f,encoding='utf-8')).items():
                    if k.lower().startswith('0x') and isinstance(v,str): t[int(k,16)]=v
            except Exception: pass
    return t
if os.path.exists(C):
    items,cs,EN=pickle.load(open(C,'rb'))
else:
    items=json.load(open('/tmp/wc/items.json')); cs=json.load(open('/tmp/wc/cat_sp.json')); EN=texts(['/tmp/wc/en_base','/tmp/wc/en_story'])
    pickle.dump((items,cs,EN),open(C,'wb'))
by_id={it['id']:it for it in items}
labels={}
for e in cs['50b297c8']:
    labels[e['6098a50e']]={f['3165b05d']:f['33429e55'] for f in e['063fa3f2']['c9b8217d']}
def clean(s):
    s=re.sub(r"~[A-Za-z_0-9]+~","",s or ""); return re.sub(r"\s+"," ",s).strip()
def lab(i,k):
    hs=labels.get(i,{}).get(k) or []
    return clean(EN.get(hs[0],'')) if hs else ''
L_SHORT,L_NAME,L_MODEL,L_CLASS,L_MAKER,L_CALIBER,L_GROUP,L_DESC,L_FIRE=(0x73186832,0x1E32A1BB,0x00DCA6E6,0x6226C767,0x5AE7CC58,0x15E1EF00,0x52024954,0x6BB4C3BC,0xB1359FD7)
def name(i): return lab(i,L_SHORT) or lab(i,L_NAME) or lab(i,L_MODEL)
def joaat(s):
    h=0
    for c in s.lower().encode():
        h=(h+c)&0xffffffff; h=(h+(h<<10))&0xffffffff; h^=h>>6
    h=(h+(h<<3))&0xffffffff; h^=h>>11; h=(h+(h<<15))&0xffffffff; return h
slot_of={e['e9806307']:[x['e9806307'] for x in e['8ea5d8a6']] for e in cs['2de9c089'] if '8ea5d8a6' in e}
gun_slot={}
for e in cs['30ef6f16']:
    for x in e['063fa3f2']['ad8a7ab5']:
        gun_slot.setdefault(x['ac2f285c'],set()).add(x['d3b360c4'])
WEAPON,MOD,FIN,F2=0xE68A4A98,0xC38FD3EF,0x2740FCEB,0x89AAD2B0
H=lambda x:f"{x:08X}"
T={e['e9806307']:e for e in cs['2de9c089']}
def children(i):
    e=T.get(by_id[i]['h12']) if i in by_id else None
    return [(x['e9806307'],x['a0562f2c'],x['79520b8f']) for x in e['e1b6daa6']] if e else []
fits_slot=collections.defaultdict(list)
for it in items:
    for s in slot_of.get(it['h12'],[]): fits_slot[s].append(it['id'])
