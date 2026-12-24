# Build /tmp/wm2/*.json from: the item catalog (catalog_sp.zmt, via /tmp/wm lib + dec2 for templates),
# weapon_metadata.rpf (/tmp/wm2/raw/wmeta_json, from wmeta.py), weaponfeatureinfos / weaponmodinfo / weaponmodgroupinfos,
# shop_swatches.zmt (swatches.py) and Kerosene's /tmp/wm/weapon_slots.json + finishes.json.
import json,sys,os,collections,colorsys,re
sys.path.insert(0,'/tmp/wm2/scripts'); sys.path.insert(0,'/tmp/wm')
from lib import items,cs,EN,by_id,name,lab,clean,H,slot_of,MOD,FIN,WEAPON,L_DESC,L_CALIBER,L_FIRE,L_GROUP,L_CLASS,L_MAKER,L_MODEL
from hashes import joaat
OUT='/tmp/wm2/'
RAW='/tmp/wm2/raw/'
WJ=RAW+'wmeta_json/'
AMMO_CLS=0x125B4637
ws=json.load(open('/tmp/wm/weapon_slots.json'))
finj=json.load(open('/tmp/wm/finishes.json'))
cat2=json.load(open(RAW+'cat_sp2.json'))
sw=json.load(open(RAW+'shop_swatches.json'))['items']
LSN=json.load(open(RAW+'layout_slot_names.json'))
TP={e['6098a50e']:e['063fa3f2']['c53812ff'] for e in cat2['5b78db8f']}
def hx(x): return '%08X'%x
def nm(i): return name(i) if i in by_id else ''
def abgr(c):
    if c is None: return None
    a=(c>>24)&255; b=(c>>16)&255; g=(c>>8)&255; r=c&255
    return '#%02X%02X%02X'%(r,g,b)
# ---------- part -> catalog slot, per weapon
partslot={}; slotname={}; weapon_of_slot={}
for w,d in ws.items():
    for s in d['slots']:
        slotname[s['slot']]=s['name']; weapon_of_slot.setdefault(s['slot'],set()).add(w)
        for p in s['parts']: partslot.setdefault(p['hash'],s['slot'])
fintype={i['hash']:t for t in finj['types'] for i in t['items']}
for t in finj['types']:
    for s in t['slots']: pass
def slot_of_item(h):
    if h in partslot: return partslot[h]
    it=by_id.get(int(h,16))
    if it:
        sl=slot_of.get(it['h12'],[])
        if sl: return hx(sl[0])
    return None
# ---------- weapon metadata files
recs={}      # file -> list
byname=collections.defaultdict(list)  # name -> [(file, rec)]
for f in sorted(os.listdir(WJ)):
    L=json.load(open(WJ+f)).get('b411fa7e',[])
    k=f.replace('__weaponinfo.json','').replace('.json','')
    recs[k]=L
    for e in L:
        n=e.get('Name')
        if isinstance(n,int): byname[n].append((k,e))
def kind(e):
    if 'ClipInfos' in e: return 'weaponinfo'
    if 'WeaponType' in e and '43ab621f' in e: return 'weaponitem'
    if 'Damage' in e and '4e0ca903' in e: return 'damagemode'
    if 'HeadShotDamageModifierAI' in e: return 'damagemodifiers'
    if '1a782082' in e: return 'falloffcurve'
    if '2feea5d2' in e: return 'preset_random'
    if 'ba466b50' in e and isinstance(e.get('Mods'),list) and '8dcda3b5' in e: return 'preset_loadout'
    if 'Mods' in e and isinstance(e.get('Mods'),list) and 'Elements' in e: return 'modset'
    if '72f3252e' in e and 'Features' in e: return 'modrecord'
    if 'd566f590' in e and '592447f6' in e: return 'layout'
    if 'AttachBone' in e: return 'component'
    if 'CollectionRadius' in e: return 'pickup'
    if '802d70d3' in e: return 'feature_preset_ref'
    return 'other'
DF=json.load(open('/tmp/wm2/ext/durtyfree/weapons.json'))
DFby={e['Hash']&0xffffffff:e for e in DF}
typefile={}
for k,L in recs.items():
    for e in L:
        if kind(e)=='weaponinfo': typefile[e['Name']]=k
# ---------- attribute names (case-sensitive joaat of lower-case names found by brute force, see REPORT)
ATTR={0xDE83B1ED:'clipsize',0x9C0E774C:'weight',0xFE4F6A6A:'batchspread',0x6D777EC8:'optictype',0xC6C638BA:'recoilshake',
      0xF2E05687:'recoilrecoveryrate (3-word brute-force match, medium)',0xF8AE8664:'recoilaccuracymin (3-word brute-force match, medium)',
      0xD28E2BE0:'damage_falloff_multiplier (3-word brute-force match, medium)'}
ATTR_GUESS={0xBBBADB98:'(unnamed) small additive 0.005-0.035 on nearly every part and weapon: likely a per-part handling/ADS-time or sway cost',
 0xD17D7506:'(unnamed) optics only, 0.7-2.7: zoom magnification',0x1FDB623F:'(unnamed) optics only, 0.2',0x45505782:'(unnamed) multiplier 0.5-1.2 on weapons, barrels, chokes',
 0x1C6D3AF6:'(unnamed) suppressors 0.75-0.87 (10.0 once): likely damage/range or noise multiplier',0x4E3EBBD2:'(unnamed) -2 (add) on many parts, 3-7 on others',
 0xA1212952:'(unnamed) stocks, 0.87-1.2',0x2F069B94:'(unnamed) stocks, same values as A1212952',0xBDF214B8:'(unnamed) scopes 0.8-1.5',0x00C67C37:'(unnamed) chokes 0.7-0.8',
 0x706C839D:'(unnamed) weapons 0.8-1.1',0x4345CBA4:'(unnamed)',0xDF045541:'(unnamed)',0x67366C80:'(unnamed) Sawed Off +0.25',0xA8DCF2DA:'(unnamed) int 2 (double barrel)'}
def attrs(lst):
    out=[]
    for a in lst or []:
        v=a.get('Value',a.get('f27bb065'))
        out.append({'id':hx(a['Name']),'name':ATTR.get(a['Name']) or ATTR_GUESS.get(a['Name']),'op':{0:'set',1:'multiply',2:'add'}.get(a['3c7da44f'],a['3c7da44f']),'value':(hx(v) if isinstance(v,int) and v>100000 else v)})
    return out
# ---------- feature / color data
FEAT={e['Name']:e for e in json.load(open(WJ+'_common__weaponfeatureinfos.json'))['b411fa7e'] if isinstance(e.get('Name'),int)}
MODINFO={e['Name']:e for e in json.load(open(WJ+'_common__weaponmodinfo.json'))['b411fa7e'] if isinstance(e.get('Name'),int)}
GROUPS={e['Name']:e['Mods'] for e in json.load(open(WJ+'_common__weaponmodgroupinfos.json'))['b411fa7e']}
REGION_GROUP={}
for g,ms in GROUPS.items():
    for i,m in enumerate(ms): REGION_GROUP[m]=(g,i)
# region index -> slots
FINSLOT_BY_TYPE={}
for t in finj['types']: FINSLOT_BY_TYPE[t['type']]=t['slots']
GROUP_REGION={0x7E517C46:0,0xB7AD7FF8:1,0x698F0DF3:2,0xED3187B3:3,0x91850354:4,0x57A8AA18:5,0x67735E6F:6,0xDEBE7E51:8,0xC30B0AB2:'combo'}
REGION_INFO={
 0:{'colorType':'9C86F6B6','coatingType':'2F5E5DB8','colorSlot':'02474CD2','coatingSlot':'6C9AA1B6','modGroup':'7E517C46','keroseneName':'Accent Metal / Metal Region 3 (unidentified)'},
 1:{'colorType':'641BF9A2','coatingType':'D97EA54E','colorSlot':'45302DEC','coatingSlot':'CB1BAF9F','modGroup':'B7AD7FF8','keroseneName':'Primary Frame (inferred)'},
 2:{'colorType':'5357A2C2','coatingType':'8BA553A9','colorSlot':'AA5F82D3','coatingSlot':'3DAD1679','modGroup':'698F0DF3','keroseneName':'Secondary Parts (inferred)'},
 3:{'colorType':'C387AF9C','coatingType':'B793F612','colorSlot':'197D1EB0','coatingSlot':'79F7931E','modGroup':'ED3187B3','keroseneName':'Details (inferred)'},
 4:{'colorType':'D188648B','coatingType':'8FCCB5E2','colorSlot':'8D89D952','coatingSlot':'CF468D2A','modGroup':'91850354','keroseneName':'Polymer Furniture 2'},
 5:{'colorType':'DE643DF8','coatingType':'0FD1B8A0','colorSlot':'9D70DBEB','coatingSlot':'C312A58A','modGroup':'57A8AA18','keroseneName':'Polymer Furniture'},
 6:{'colorType':'A4BCBFB3','colorSlot':'8CF182E6','modGroup':'67735E6F','keroseneName':'Wood Furniture'},
 8:{'colorType':'F0EEF9A1','extraType':'FA892906','colorSlot':'06FF21B4','modGroup':'DEBE7E51','keroseneName':'Camo / Pattern'},
 'combo':{'colorType':'E576E3C4','colorSlot':'EE5C0DB9','modGroup':'C30B0AB2','keroseneName':'Camo option B (54 unnamed)'}}
# ---------- simple colour namer for unnamed colours (generated, not game text)
BASIC=[('Black',(20,20,20)),('Charcoal',(54,54,54)),('Dark Gray',(85,85,85)),('Gray',(128,128,128)),('Silver',(192,192,192)),('Light Gray',(211,211,211)),('White',(245,245,245)),
('Maroon',(110,20,20)),('Red',(200,30,30)),('Crimson',(170,10,50)),('Pink',(240,140,170)),('Hot Pink',(230,60,150)),('Rose',(200,90,110)),('Orange',(240,120,20)),('Burnt Orange',(190,85,20)),
('Amber',(250,180,20)),('Gold',(210,170,50)),('Yellow',(240,220,40)),('Khaki',(190,175,120)),('Tan',(205,170,125)),('Beige',(220,205,170)),('Brown',(110,70,35)),('Dark Brown',(70,45,25)),('Bronze',(140,105,60)),('Copper',(185,110,60)),
('Olive',(110,110,40)),('Olive Drab',(85,90,55)),('Lime',(150,210,40)),('Green',(40,140,50)),('Dark Green',(25,70,35)),('Forest Green',(35,90,45)),('Sage',(140,160,125)),('Mint',(150,220,180)),('Teal',(20,130,130)),('Turquoise',(50,200,190)),
('Cyan',(40,200,230)),('Sky Blue',(120,180,230)),('Steel Blue',(80,120,160)),('Blue',(30,80,200)),('Navy',(25,35,85)),('Royal Blue',(50,70,180)),('Slate',(90,100,120)),('Indigo',(70,40,130)),('Purple',(120,50,160)),('Violet',(150,90,200)),
('Lavender',(185,165,220)),('Magenta',(200,40,190)),('Plum',(110,50,90))]
def colour_name(hexc):
    r,g,b=int(hexc[1:3],16),int(hexc[3:5],16),int(hexc[5:7],16)
    best=min(BASIC,key=lambda kv:(kv[1][0]-r)**2*0.3+(kv[1][1]-g)**2*0.59+(kv[1][2]-b)**2*0.11)
    return best[0]
# ---------- finishes
finish_items=[it for it in items if it['h16']==FIN]
variant_fin_use=collections.defaultdict(list)   # filled by presets
def fin_features(fid):
    rec=None
    for k,e in byname.get(fid,[]):
        if kind(e)=='modrecord': rec=e; break
    if rec is None: rec=MODINFO.get(fid)
    return rec
def feature_detail(f):
    e=FEAT.get(f)
    if e is not None:
        d={'feature':hx(f)}
        if '7efea5a0' in e: d['region']=e['7efea5a0']
        if 'decd4abc' in e: d['color']=abgr(e['decd4abc']); d['color2']=abgr(e['90a377ee'])
        if 'ff12f380' in e: d['material']=hx(e['ff12f380'])
        if 'cadf108f' in e: d['patternTexture']=hx(e['cadf108f']); d['patternMode']=e['d4f84097']
        if '9accf747' in e: d['region2']=e['9accf747']
        return d
    for k,e2 in byname.get(f,[]):
        if 'c763edb4' in e2 and '14b064c2' in e2:
            return {'feature':hx(f),'local':k,'componentSlot':hx(e2['c763edb4']),'swapTo':hx(e2['14b064c2'])}
        if 'c763edb4' in e2:
            return {'feature':hx(f),'local':k,'componentSlot':hx(e2['c763edb4']),'raw':{kk:(hx(v) if isinstance(v,int) and v>65535 else v) for kk,v in e2.items() if kk not in('Name','Elements')}}
    return {'feature':hx(f),'unresolved':True}
def build_finishes():
    out=[]
    for it in finish_items:
        fid=it['id']; h=hx(fid); t=fintype.get(h)
        rec=fin_features(fid)
        feats=[feature_detail(f) for f in (rec or {}).get('Features',[])]
        s=sw.get(h)
        d={'hash':h,'name':nm(fid),'type':hx(it['h12']),'kind':t['kind'] if t else None,'slots':t['slots'] if t else [],
           'tags':[hx(a) for a,_ in it['tags']]}
        g=REGION_GROUP.get(fid)
        if g: d['modGroup']=hx(g[0]); d['shopIndex']=g[1]; d['region']=GROUP_REGION.get(g[0])
        if rec: d['modInfo72f3252e']=hx(rec['72f3252e'])
        cols=[f for f in feats if 'color' in f]
        if cols: d['color']=cols[0]['color']; 
        if cols and cols[0]['color2']!=cols[0]['color']: d['color2']=cols[0]['color2']
        mats=[f['material'] for f in feats if 'material' in f]
        if mats: d['material']=mats[0]
        pats=[f['patternTexture'] for f in feats if 'patternTexture' in f]
        if pats: d['patternTexture']=pats[0]
        if s:
            d['swatch']={'color':abgr(s['fba9fc9e']),'colorRaw':'%08X'%s['fba9fc9e'],'texture':('%016X'%s['3fb6f8a9']) if s['3fb6f8a9'] else None}
            p=s.get('fe9cffba')
            if p:
                d['swatch']['patternTextures']=['%016X'%x for x in p['13e0df5e'] if x]
                d['swatch']['patternColorsRaw']=['%08X'%x for x in p['6f32ee3d'] if x]
                d['swatch']['mode']=p['fb8c84af']
        if not d['name'] and 'color' in d:
            d['generatedName']=colour_name(d['color'])
        d['features']=feats
        out.append(d)
    return out
# ---------- presets
def part_entry(m, weapon=None):
    h=hx(m); it=by_id.get(m)
    sl=slot_of_item(h)
    d={'hash':h,'name':nm(m)}
    if it: d['class']={MOD:'part',FIN:'finish'}.get(it['h16'],hx(it['h16']))
    else: d['class']='not-in-catalog'
    if sl: d['slot']=sl; d['slotName']=slotname.get(sl)
    return d
def tmpl_flat(lst, out, parent=None):
    for c in lst:
        out.append({'hash':hx(c['e9806307']),'name':nm(c['e9806307']),'slot':hx(c['ac2f285c']),'slotName':slotname.get(hx(c['ac2f285c'])),
                    'parent':parent,'count':c['eacc67fd']})
        tmpl_flat(c['c53812ff'],out,hx(c['e9806307']))
    return out
def weapon_item_rec(item):
    for k,e in byname.get(item,[]):
        if kind(e)=='weaponitem': return k,e
    return None,None
def build_presets():
    P={'defaultFit':{},'uniqueVariants':{},'loadoutPresets':{},'randomPresets':{},'modSets':{},'unusedCatalogTemplates':{}}
    used=set()
    for w,d in ws.items():
        item=int(w,16); it=by_id[item]
        if it['h20']:
            P['defaultFit'][w]={'weapon':d['name'],'template':hx(it['h20']),'source':'catalog item h20 -> table 5b78db8f','parts':tmpl_flat(TP[it['h20']],[])}
            used.add(it['h20'])
        elif d.get('basePart') and by_id[int(d['basePart'],16)]['h20']:
            t=by_id[int(d['basePart'],16)]['h20']; used.add(t)
            P['defaultFit'][w]={'weapon':d['name'],'template':hx(t),'source':'base part h20 -> table 5b78db8f','parts':[{'hash':d['basePart'],'name':'(base part)','slot':d['baseSlot'],'parent':None,'count':1}]+tmpl_flat(TP[t],[],d['basePart'])}
        if d.get('basePart'):
            bt=by_id[int(d['basePart'],16)]['h20']
            if bt: used.add(bt)
    for it in items:
        if it['h20']: used.add(it['h20'])
    for t,l in TP.items():
        if t not in used and any(by_id.get(c['e9806307'],{}).get('h16') in (MOD,FIN) for c in l):
            P['unusedCatalogTemplates'][hx(t)]=tmpl_flat(l,[])
    # metadata presets
    for k,L in recs.items():
        if not k.startswith('weapon_') and not k.startswith('vehicle_'): continue
        for e in L:
            kd=kind(e)
            if kd=='preset_loadout':
                P['loadoutPresets'][hx(e['Name'])]={'file':k,'weapon':hx(e['ba466b50']),'weaponName':nm(e['ba466b50']),'pickup':hx(e['PickupHash']) if e['PickupHash'] else None,
                   'params':e['8dcda3b5'],'mods':[part_entry(m) for m in e['Mods']]}
            elif kd=='preset_random':
                P['randomPresets'][hx(e['Name'])]={'file':k,'weapon':hx(e['ba466b50']) if e['ba466b50'] else None,'weaponName':nm(e['ba466b50']),'params':e['8dcda3b5'],
                   '1098d544':e['1098d544'],'rules':e['2feea5d2'],'modsRaw':e.get('Mods'),'tagsRaw':e.get('Tags')}
            elif kd=='modset':
                P['modSets'][hx(e['Name'])]={'file':k,'weapon':hx(e['ba466b50']) if e.get('ba466b50') else None,'weaponName':nm(e.get('ba466b50') or 0),'mods':[part_entry(m) for m in e['Mods']]}
    # unique variants: variant mod record -> Features -> modset
    for w,d in ws.items():
        for s in d['slots']:
            for p in s['parts']:
                if not p.get('variant'): continue
                vid=int(p['hash'],16)
                rec=None
                for k,e in byname.get(vid,[]):
                    if kind(e)=='modrecord': rec=(k,e)
                ent={'weapon':w,'weaponName':d['name'],'variant':p['hash'],'name':p['name'],'slot':s['slot']}
                if rec:
                    k,e=rec; ent['file']=k; ent['features']=[hx(f) for f in e['Features']]
                    ent['attributes']=attrs(e['112f8d30'])
                    mods=[]
                    for f in e['Features']:
                        if hx(f) in P['modSets']: mods+=P['modSets'][hx(f)]['mods']
                    ent['mods']=mods
                    for m in mods:
                        if m['class']=='finish': variant_fin_use[m['hash']].append(p['name'])
                P['uniqueVariants'][p['hash']]=ent
    return P
# ---------- weapon stats
CATSTAT={0x923A16FE:'accuracy',0x0E0EA75B:'handling',0x1D7F9A9E:'range',0x274FD2E4:'damage'}
STATROWS={e['e9806307']:e for e in cs['5b4e9b84']}
DAMAGETYPE={0:'unknown/none',1:'none',2:'melee',3:'bullet',4:'bullet',5:'bullet rubber / less-lethal',6:'explosive',7:'fire',8:'?'}
def cat_bars(item):
    out={}
    for x in by_id[item]['h80']:
        e=STATROWS.get(x)
        if e: out[CATSTAT.get(e['1b60404d'],hx(e['1b60404d']))]=e['1e720953']
    return out
def rec_in(k,h,want):
    for kk,e in byname.get(h,[]):
        if kd_ok(e,want) and (k is None or kk==k or kk.startswith('_common')): return e
    for kk,e in byname.get(h,[]):
        if kd_ok(e,want): return e
def kd_ok(e,want): return kind(e)==want
def falloff(h,k):
    e=rec_in(k,h,'falloffcurve')
    if not e: return None
    return {'id':hx(h),'points':[{'range':p['75b2cea8'],'damageMult':p['Damage']} for p in e['1a782082']]}
def dmods(h,k):
    e=rec_in(k,h,'damagemodifiers')
    if not e: return None
    return {kk:v for kk,v in e.items() if kk!='Name' and not re.match(r'^[0-9a-f]{8}$',kk)} | {'id':hx(h)}
def ammo_of_items():
    A={}
    for it in items:
        if it['h16']==AMMO_CLS:
            mx=[c for c,s in it['comp'] if s==0xB0117842]
            A[it['id']]={'hash':hx(it['id']),'name':nm(it['id']),'type':hx(it['h12']),'max':mx[0] if mx else None,
                         'maxPerContainer':{hx(s):c for c,s in it['comp'] if c},'tags':[hx(a) for a,_ in it['tags']]}
    return A
AMMO=ammo_of_items()
def build_stats():
    out={}
    for w,d in ws.items():
        item=int(w,16); it=by_id[item]
        e={'weapon':d['name'],'category':d.get('category'),'catalogType':hx(it['h12'])}
        e['labels']={'caliber':lab(item,L_CALIBER),'firingMode':lab(item,L_FIRE),'class':lab(item,L_CLASS),'maker':lab(item,L_MAKER),'group':lab(item,L_GROUP)}
        e['shopBars']=cat_bars(item)
        k,wr=weapon_item_rec(item)
        if wr:
            e['metaFile']=k; e['weaponType']=hx(wr['WeaponType'])
            e['basePartMeta']=hx(wr['b5fbecab']) if wr.get('b5fbecab') else None
            e['allowedMods']=len(wr['43ab621f'])
            e['finishGroupsInShopOrder']=[{'group':hx(g),'region':GROUP_REGION.get(g)} for g in wr['60a48e2d']]
            e['attributes']=attrs(wr.get('Attributes'))
            e['itemFlags']=hex(wr['Flags']); e['itemWeaponFlags']=hex(wr['WeaponFlags'])
            e['2b3bb8da']=wr.get('2b3bb8da')
            wi=None
            for kk,x in byname.get(wr['WeaponType'],[]):
                if kind(x)=='weaponinfo': wi=x; k2=kk
            if wi:
                df=DFby.get(wr['WeaponType'])
                e['typeName']=df['Name'] if df else k2
                ci=wi['ClipInfos']
                e['clips']=[{'size':c['Size'],'bulletsPerAnimLoop':c['BulletsPerAnimLoop'],'type':c['Type'],'b87cf852':c['b87cf852'],'883d551b':c['883d551b']} for c in ci]
                tb=wi['WeaponTimeBetweenShots']
                e['timeBetweenShots']={'min':tb['TimeBetweenShotsMin'],'max':tb['TimeBetweenShotsMax'],'spinUp':tb['SpinUpTime']}
                t=tb['TimeBetweenShotsMin'] or tb['TimeBetweenShotsMax']
                e['fireRateRPM']=round(60.0/t) if t and t>0 else None
                e['reload']={'reloadTime':wi['WeaponReload']['ReloadTime'],'vehicleReloadTime':wi['WeaponReload']['VehicleReloadTime'],'animReloadRate':wi['WeaponReload']['AnimReloadRate']}
                r=wi['WeaponRanges']
                e['ranges']={'weaponRange':r['WeaponRange'],'lockOnRange':r['LockOnRange'],'desiredRange':r['DesiredRange'],'aiSoundRange':r['AiSoundRange']}
                e['fireType']=wi['FireType']; e['group']=hx(wi['Group']); e['caliber']=wi['Caliber']; e['score']=wi['Score']
                e['speed']=wi['Speed']; e['batchSpread']=wi['BatchSpread']; e['fragImpulse']=wi['FragImpulse']
                e['force']={'force':wi['WeaponForce']['Force'],'hitPed':wi['WeaponForce']['ForceHitPed']}
                e['accuracyInfo']=hx(wi['AccuracyInfo'])
                e['headShotDistance']=wi['WeaponHeadShotDistance']
                e['weaponInfoDamageModifiers']=dmods(wi.get('335ed816',0),k2)
                modes=[]
                for dm in wi['DamageModes']:
                    x=rec_in(k2,dm,'damagemode')
                    if not x: modes.append({'id':hx(dm),'unresolved':True}); continue
                    am=x['4e0ca903']
                    modes.append({'id':hx(dm),'ammo':hx(am) if am else None,'ammoName':nm(am) if am else '','ammoMax':AMMO.get(am,{}).get('max'),
                        'damage':x['Damage'],'damageType':x['DamageType'],'penetration':x['Penetration'],'fireType':x['FireType'],
                        'falloff':falloff(x['5ee7c3f9'],k2),'falloff2':falloff(x['8f14fbbc'],k2),
                        'damageModifiers':dmods(x['335ed816'],k2),'12012690':x['12012690'],'e31fde6b':x['e31fde6b'],
                        'attributes':attrs(x.get('Attributes')),
                        'penetrationTable':x.get('d4b546c2')})
                e['damageModes']=modes
        out[w]=e
    return out
# ---------- ammo
def build_ammo(stats):
    L=recs['_common__weaponammoinfos']
    R={e['Name']:e for e in L if 'c452eba2' in e}
    proj={e['Name']:e for e in L if 'LaunchSpeed' in e}
    info={e['Name']:e for e in L if 'AmmoFlags' in e}
    users=collections.defaultdict(list)
    for w,s in stats.items():
        for m in s.get('damageModes',[]):
            if m.get('ammo'): users[m['ammo']].append({'weapon':w,'name':s['weapon'],'damage':m['damage'],'damageType':m['damageType'],'mode':m['id']})
    dfa=json.load(open('/tmp/wm2/ext/durtyfree/ammo.json'))
    dfa={e['Hash']&0xffffffff:e for e in dfa}
    out=[]
    for aid,a in sorted(AMMO.items(),key=lambda kv:kv[1]['name'] or 'zz'):
        d=dict(a)
        i=info.get(aid)
        if i:
            d['ammoFlagsLow']=i['AmmoFlags']&0xffffffff; d['projectileType']=hx(i['WeaponType'])
            r=R.get(i['RewardHash'])
            if r: d['pickupAmount']={'min':r['7af7bce1']['1073c929'],'max':r['7af7bce1']['1caf6a74']}
            p=[e for e in L if 'LaunchSpeed' in e and e.get('WeaponType')==i['WeaponType']]
            if p:
                q=p[0]; d['projectile']={k:q[k] for k in ('Penetration','SkinPenetration','NumPedImpacts','BulletsInBatch','LaunchSpeed','LifeTime','GravityFactor') if k in q}
        df=dfa.get(aid)
        if df: d['durtyfreeName']=df.get('Name')
        d['usedBy']=users.get(a['hash'],[])
        out.append(d)
    return out
def feat_summary(f):
    e=FEAT.get(f)
    if e is None:
        for k,x in byname.get(f,[]):
            e=x; break
    if e is None: return None
    d={'feature':hx(f)}
    if 'd9895da2' in e:
        try: d['handlingCost_c479a0c0']=e['d9895da2'][0]['984979c4'][0]['c479a0c0']
        except Exception: pass
    if '4817bd79' in e:
        d.update({'scopeZoom4817bd79':e['4817bd79'],'4f1e18df':e['4f1e18df'],'7c81936c':e['7c81936c'],'8d875a52':e['8d875a52'],'recoilShakeAmplitude':e.get('RecoilShakeAmplitude'),
                  'reticle693f0da6':hx(e['693f0da6']),'6aafa957':hx(e['6aafa957']),'cameras':[{'71afbec1':hx(c['71afbec1']),'02aa8d0b':hx(c['02aa8d0b'])} for c in e.get('d2d84c6f',[])]})
    elif 'd2d84c6f' in e and e['d2d84c6f']:
        d['cameras']=[{'71afbec1':hx(c['71afbec1']),'02aa8d0b':hx(c['02aa8d0b'])} for c in e['d2d84c6f']]
    if 'Archetype' in e:
        d['archetype']='%016X'%e['Archetype']; d['light']={'default':hx(e['68714572']['Default']),'20aaf772':hx(e['68714572']['20aaf772'])}; d['1bdbcf43']=hx(e['1bdbcf43'])
    if 'c763edb4' in e: d['componentSlot']=hx(e['c763edb4'])
    if '14b064c2' in e: d['swapTo']=hx(e['14b064c2'])
    if '802d70d3' in e: d['presetRef']=hx(e['802d70d3'])
    return d if len(d)>1 else None
# ---------- per-part attributes (clip size, zoom, optic type...) from each weapon's mod records
def build_part_attrs():
    out={}
    for it in items:
        if it['h16']!=MOD: continue
        for k,e in byname.get(it['id'],[]):
            if kind(e)=='modrecord':
                a=attrs(e['112f8d30'])
                if a or e['Features']:
                    out[hx(it['id'])]={'name':nm(it['id']),'file':k,'slot':partslot.get(hx(it['id'])),'slotName':slotname.get(partslot.get(hx(it['id']))),
                                      'attributes':a,'features':[hx(f) for f in e['Features']]}
                    fd=[feat_summary(f) for f in e['Features']]
                    out[hx(it['id'])]['featureData']=[x for x in fd if x]
                    sc=[x for x in fd if x and 'scopeZoom4817bd79' in x]
                    if sc: out[hx(it['id'])]['scopeZoom']=sc[0]['scopeZoom4817bd79']
    return out
# ---------- names
def build_names():
    N={}
    N['layoutSlotNames']={'source':'case-sensitive joaat of lower-case names; matched against the Slot hashes of the 113 weapon decoration layouts (weaponinfo records with d566f590)','names':{k:v[0] for k,v in LSN.items()}}
    # catalog slot -> layout slot name via shared parts
    from layouts import layouts, mods_of
    votes=collections.defaultdict(collections.Counter)
    for f,e in layouts():
        for s in e['d566f590']:
            nmv=LSN.get(hx(s['Slot']),[None])[0] or hx(s['Slot'])
            for o in s['c87176c1']:
                ms=mods_of(o)
                if ms:
                    cs_=partslot.get(hx(ms[0]))
                    if cs_: votes[cs_][nmv]+=1
    cat={}
    for w,d in ws.items():
        for s in d['slots']:
            if s.get('kind')=='finish': continue
            v=votes.get(s['slot'])
            cat[s['slot']]={'weapon':d['name'],'keroseneName':s['name'],'gameLayoutSlot':v.most_common(1)[0][0] if v else None,'votes':dict(v) if v else {}}
    N['catalogPartSlots']=cat
    N['finishRegions']={str(k):v for k,v in REGION_INFO.items()}
    N['finishRegionNote']=('region index = weaponfeatureinfos field 7efea5a0 of every colour/coating feature; shop order of regions per weapon = '
        'weapon item record 60a48e2d (R0 R1 R2 R3 combo Poly2 Poly Wood Camo). Shop text (data.rpf text table 5d9e90b6d1695111): '
        '"Primary Frame" / "The main body, receiver, or frame."; "Secondary Parts & Attachments" / "Large metal parts attached to the frame."; '
        '"Bolts and barrels within the frame." (no title found); "Minor Parts & Fixings" / "Screws, adapters, and other details."; '
        '"Polymer Furniture" / "Stocks, grips, and other plastic parts."; "Wood Furniture"; "Camo"/"Patterns" / "Adds a patterned cosmetic skin."; '
        '"Colored Combos" / "Applies popular color combinations."; "Coatings and platings."')
    txt={}
    for l in open(RAW+'shoptext_weaponish.txt'):
        if l.startswith('0x'):
            k,v=l.rstrip('\n').split(' ',1); txt[k]=eval(v)
    N['shopText']=txt
    N['attributes']={hx(k):v for k,v in list(ATTR.items())+list(ATTR_GUESS.items())}
    N['itemClasses']={'E68A4A98':'weapon','C38FD3EF':'weapon_mod','125B4637':'ammo','2740FCEB':'(weapon finish; name not found)'}
    N['catalogStats']={hx(k):v for k,v in CATSTAT.items()}
    N['modGroups']={hx(g):{'region':GROUP_REGION.get(g),'count':len(m)} for g,m in GROUPS.items()}
    return N
def main():
    stats=build_stats()
    P=build_presets()
    F=build_finishes()
    for f in F:
        if f['hash'] in variant_fin_use: f['usedByVariants']=sorted(set(variant_fin_use[f['hash']]))
    A=build_ammo(stats)
    PA=build_part_attrs()
    N=build_names()
    def dump(n,o): json.dump(o,open(OUT+n,'w'),indent=1,ensure_ascii=False)
    dump('weapon_stats.json',stats); dump('presets.json',P); dump('finish_colors.json',F); dump('ammo.json',A); dump('part_attributes.json',PA); dump('names.json',N)
    print('stats',len(stats),'presets',{k:len(v) for k,v in P.items()},'finishes',len(F),'ammo',len(A),'partattrs',len(PA))
if __name__=='__main__': main()
