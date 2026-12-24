# Decode every weapon_metadata.rpf entry (packs.rpf/83f6a707e655062f.rpf) to named JSON (field names: case-sensitive joaat of known names)
import json,sys,os,collections
sys.path.insert(0,'/tmp/wm2/scripts')
from psdump import dump
from fieldnames import named
P='/tmp/wm2/raw/packs/packs.rpf/83f6a707e655062f.rpf/'
OUT='/tmp/wm2/raw/wmeta_json/'
os.makedirs(OUT,exist_ok=True)
names={}
for l in open('/tmp/vr/wm_named.txt'):
    h,n=l.split(); names[h]=n
for f in sorted(os.listdir(P)):
    h=f.split('.')[0]
    try: r=named(dump(P+f))
    except Exception as e: print('fail',f,e); continue
    json.dump(r,open(OUT+names.get(h,h).replace('/','__')+'.json','w'))
print(len(os.listdir(OUT)))
