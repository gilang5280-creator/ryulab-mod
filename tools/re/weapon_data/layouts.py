# collect weapon decoration layouts (visual component slots) from every weaponinfo
import json,sys,os,collections
sys.path.insert(0,'/tmp/wm2/scripts')
from peek import *
D='/tmp/wm2/raw/wmeta_json/'
def mods_of(o):
    m=o.get('86c3d806')
    if not m: return []
    if 'Mod' in m: return [m['Mod']]
    out=[]
    for x in m.get('d566f590',[]):
        out+= [x['Mod']] if 'Mod' in x else mods_of({'86c3d806':x})
    return out
def layouts():
    res=[]
    for f in sorted(os.listdir(D)):
        if not f.endswith('weaponinfo.json'): continue
        for e in json.load(open(D+f))['b411fa7e']:
            if 'd566f590' in e and '592447f6' in e:
                res.append((f.split('__')[0],e))
    return res
if __name__=='__main__':
    L=layouts(); print(len(L))
    slots=collections.Counter()
    for f,e in L:
        for s in e['d566f590']: slots[(s['Slot'],s['Flags']>>32)]+=1
    print(len(slots))
    json.dump([[k[0],k[1],v] for k,v in slots.items()],open('/tmp/wm2/raw/layout_slots.json','w'))
