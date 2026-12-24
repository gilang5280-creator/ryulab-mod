from lib import *
o=json.load(open('/tmp/wm/weapon_slots.json'))
slotw=collections.defaultdict(list); slotname={}
for g,w in o.items():
    for s in w['slots']:
        if s.get('kind')=='finish' or any(p.get('class')=='2740FCEB' for p in s['parts']):
            slotw[s['slot']].append(w['name']); slotname[s['slot']]=s['name']
KIND={'9C86F6B6':'color','641BF9A2':'color','5357A2C2':'color','C387AF9C':'color','DE643DF8':'color (polymer)','D188648B':'color (polymer 2)',
 '2F5E5DB8':'coating/plating','B793F612':'coating/plating','8BA553A9':'coating/plating','D97EA54E':'coating/plating','0FD1B8A0':'polymer coating','8FCCB5E2':'polymer coating',
 'F0EEF9A1':'camo / pattern','A4BCBFB3':'wood stain','E576E3C4':'unnamed (camo-related?)','FA892906':'unnamed (camo-related?)'}
fin=[it for it in items if it['h16']==FIN]
bt=collections.defaultdict(list)
for it in fin: bt[it['h12']].append(it)
types=[]
for t,its in sorted(bt.items(),key=lambda kv:-len(kv[1])):
    sl=[H(s) for s in slot_of.get(t,[])]
    types.append({'type':H(t),'kind':KIND.get(H(t),'weapon-specific unnamed'),'slots':sl,'slotName':[slotname.get(s,'') for s in sl],
        'count':len(its),'named':sum(1 for it in its if name(it['id'])),
        'weapons':sorted({w for s in sl for w in slotw.get(s,[])}),
        'items':[{'hash':H(it['id']),'name':name(it['id']),'variant':lab(it['id'],L_MODEL)} for it in its]})
regions=[
 {'region':'Primary Frame (inferred)','color':'45302DEC','material':'CB1BAF9F'},
 {'region':'Secondary Parts & Attachments (inferred)','color':'AA5F82D3','material':'3DAD1679'},
 {'region':'Metal region 3 (unidentified; on 42 bases)','color':'02474CD2','material':'6C9AA1B6'},
 {'region':'Details: screws, adapters (inferred)','color':'197D1EB0','material':'79F7931E'},
 {'region':'Polymer Furniture','color':'9D70DBEB','material':'C312A58A'},
 {'region':'Polymer Furniture 2 (24 bases)','color':'8D89D952','material':'CF468D2A'},
 {'region':'Wood Furniture','stain':'8CF182E6'},
 {'region':'Camo / Pattern overlay','pattern':'06FF21B4','extra':['E52C5697','EE5C0DB9']}]
out={'class':'2740FCEB','attach':'single-count (max 1) child slots of the gun base part (same level as parts); one finish item per slot',
 'regions':regions,'types':types,
 'notClass89AAD2B0':'89AAD2B0 = phone cases (model labels "Plain Color/Camo/Patterned/Branded Phone Case"), fitted to the phone item A211D786 (slots 851847C4, 02CE3956, 848F6EBB, D22A3D23); not weapons'}
json.dump(out,open('/tmp/wm/finishes.json','w'),indent=1,ensure_ascii=False)
for t in types[:16]: print(t['type'],t['kind'],t['count'],t['named'],t['slots'],len(t['weapons']))
print('unnamed weapon-specific types',sum(1 for t in types if t['kind']=='weapon-specific unnamed'),sum(t['count'] for t in types if t['kind']=='weapon-specific unnamed'))
named=sorted({i['name'] for t in types for i in t['items'] if i['name'] and t['kind'].startswith('color')}); print(len(named),named)
cam=sorted({i['name'] for t in types for i in t['items'] if t['kind']=='camo / pattern'}); print(len(cam))
pl=sorted({(i['name'],i['variant']) for t in types for i in t['items'] if t['kind']=='coating/plating' and i['name']}); print(len(pl),pl)
