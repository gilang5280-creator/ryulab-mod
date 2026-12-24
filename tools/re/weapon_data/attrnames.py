import json,sys,os,itertools
sys.path.insert(0,'/tmp/wm2/scripts')
def joaat(s,lower=True):
    h=0
    for c in (s.lower() if lower else s).encode():
        h=(h+c)&0xffffffff; h=(h+(h<<10))&0xffffffff; h^=h>>6
    h=(h+(h<<3))&0xffffffff; h^=h>>11; h=(h+(h<<15))&0xffffffff; return h
ATTR=[0xBBBADB98,0x6D777EC8,0xD17D7506,0xD65CF44F,0x1FDB623F,0x45505782,0xF2E05687,0xDE83B1ED,0xA8DFFE2B,0x1C6D3AF6,0x4E3EBBD2,0xE9B01B48,0xAE0517E3,0x621B30ED,0x607FD49E,0xA1212952,0x2F069B94,0x9C0E774C,0x291047F1,0x655715C4,0x26B4B306,0x725AA96D,0x95D036F0,0xFA1898E8,0xE729B3BE,0xE54E0F69,0x3F6A3A5D,0xC8CA7497,0xFA693E75,0x95383976,0x25FA8167,0x76D2E476,0x3BE4C868,0x6D62224B,0xC0E353AD,0xBDF214B8,0xB60A5655,0xF8AE8664,0x10402412,0x98BDE8F9,0x706C839D,0x00C67C37,0xB2CD2A48,0xFE4F6A6A,0xC6C638BA,0x0E1F2E07,0x4345CBA4,0xDF045541,0xA8DCF2DA,0xD28E2BE0,0x274FD2E4,0x0E0EA75B,0x923A16FE,0x1D7F9A9E,0xE4DF46D5,0x9624a3b6,0x3839837909]
words='''clip clipsize clip_size magazine magazinesize mag ammo capacity zoom zoomlevel zoom_level zoomfactor fov scope scopezoom reticle reticule crosshair recoil recoilmultiplier recoil_multiplier spread accuracy accuracymodifier handling range rangemodifier damage damagemultiplier damage_multiplier weight mobility movespeed move_speed speed aimspeed aim_speed adsspeed sway swaymultiplier stability firerate fire_rate rateoffire reload reloadspeed reload_speed reloadtime noise noiserange silenced suppressed suppressor laser light flashlight lightcolor laser_color lasercolour muzzleflash muzzle_flash flash tracer penetration falloff damagefalloff choke spreadmultiplier pellets pelletspread headshot critical stealth audio sound soundrange loudness visibility hud hudrange huddamage hudaccuracy hudhandling hudfirerate bullets bulletsinbatch batchspread timebetweenshots cockingspeed cocking pullweight trigger burst firemode fire_mode automatic semiauto ammotype ammo_type model scale texture camo tint color colour reticletype reticle_type optic optictype sight sights ironsight'''.split()
pref=['','weapon_','weaponattr_','attr_','attribute_','wa_','mod_','weapon_attr_','weaponattribute_','WEAPON_ATTRIBUTE_','WA_','ATTR_','stat_','weaponstat_','WEAPON_STAT_']
found={}
S=set(ATTR)
for w in words:
    for p in pref:
        for s in (p+w,):
            for lower in (True,False):
                for v in (s,s.upper(),s.title().replace('_',''),s.capitalize()):
                    h=joaat(v,lower)
                    if h in S: found[hex(h)]=v
print(found)

base='''Clip Size Damage Range Accuracy Recoil Spread Zoom Reload Aim Aiming Sway Weight Speed Move Movement Fire Rate Time Shots Handling Mobility Stability Noise Sound Audio Loudness Suppressed Silenced Suppressor Muzzle Flash Laser Light Flashlight Torch Colour Color Tint Optic Optics Scope Sight Reticle Reticule Crosshair Batch Pellet Pellets Penetration Falloff FallOff Headshot HeadShot Critical Crit Ammo Magazine Mag Capacity Cocking Pull Trigger Burst Mode Auto Automatic Bullet Bullets Tracer Choke Barrel Length Hud HUD Camera Fov FOV Level Factor Lock LockOn Ads ADS Hip Fire Recovery Kick Bloom Stealth Visibility Detection Explosive Incendiary Fire Type Category Group Slot Stock Grip Foregrip Weapon Attachment Mod Model Texture Material Pattern Camo Durability Quality Value Price Cost Rarity Tier Icon Name Desc Label Text Effect Vfx VFX Sfx Max Min Base Bonus Modifier Multiplier Mult Scale Offset Override Count Num Amount Rounds Round Shot Shots Per Second Minute RPM Distance Radius Angle Degrees Steady Breath Hold Inspect Equip Draw Holster Swap Switch Melee Block Knockback Force Impulse Ragdoll Stagger Stun Bleed Health Armour Armor Vehicle Ped Player AI NPC'''.split()
suff=['','Modifier','Multiplier','Mult','Scale','Bonus','Offset','Override','Type','Hash','Level','Amount','Value','Time','Speed','Rate','Size','Count','Range','Max','Min']
cands=set()
for a in base:
    for s in suff:
        cands.add(a+s)
    for b in base:
        cands.add(a+b)
        for s in suff[:8]: cands.add(a+b+s)
print(len(cands))
for c in cands:
    for v in (c,c.lower(),'m_'+c,c.upper(),'_'.join([c])):
        for lower in (False,True):
            h=joaat(v,lower)
            if h in S and hex(h) not in found: found[hex(h)]=(v,lower)
print(found)
