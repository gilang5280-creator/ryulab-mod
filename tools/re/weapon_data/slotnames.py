import json,itertools,sys
def joaat(s):
    h=0
    for c in s.encode():
        h=(h+c)&0xffffffff; h=(h+(h<<10))&0xffffffff; h^=h>>6
    h=(h+(h<<3))&0xffffffff; h^=h>>11; h=(h+(h<<15))&0xffffffff; return h
if __name__!="__main__": raise SystemExit
S={x[0] for x in json.load(open('/tmp/wm2/raw/layout_slots.json'))}
words='''frame receiver upper lower body barrel magazine mag clip muzzle suppressor silencer optic optics scope sight sights ironsight ironsights iron front rear stock buttstock grip pistolgrip handguard foregrip forend fore underbarrel rail rails light laser flashlight trigger triggerguard slide hammer cylinder bolt boltcarrier bolthandle chamber charging chargehandle handle magwell accessory accessories attachment base main default misc misc1 misc2 misc3 mount scopemount adapter cover dustcover ejection port tube pump action lever loading gate choke shell holder shellholder sling strap bayonet blade guard pommel handlecover scales liner tip head shaft wrap tape finish camo skin livery decal sticker engraving engraved variant unique trim inlay barrelshroud shroud heatshield launcher bipod gasblock gas block piston buffer spring ammo round rounds drum box belt feed tray strap carry carryhandle ear wing tail fin nose cap capping endcap butt pad buttpad recoilpad cheek riser comb'''.split()
pre=['','slot_','weapon_','wpn_','w_','comp_','component_','slot','mod_','attach_','cs_','SLOT_','ws_','layout_']
suf=['','_slot','slot','_01','_1','1','2','_02','_2','_a','_b','_main','s']
found={}
for w in words:
    for p in pre:
        for s in suf:
            for v in (p+w+s,(p+w+s).upper(),(p+w+s).capitalize(),(p+w+s).title()):
                h=joaat(v)
                if h in S: found.setdefault(h,set()).add(v)
for a,b in itertools.product(words,repeat=2):
    for sep in ('','_'):
        for v in (a+sep+b,(a+sep+b).upper(),a.capitalize()+sep+b.capitalize()):
            h=joaat(v)
            if h in S: found.setdefault(h,set()).add(v)
print(len(S),len(found))
for h,v in found.items(): print('%08X'%h,sorted(v))
json.dump({'%08X'%h:sorted(v) for h,v in found.items()},open('/tmp/wm2/raw/layout_slot_names.json','w'))
