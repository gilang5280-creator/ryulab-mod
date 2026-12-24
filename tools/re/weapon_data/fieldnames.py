# build a field-hash -> name dictionary from candidate names (DurtyFree keys, GTA V/RDR2 weapon field names, exe idents)
import json,sys,os
sys.path.insert(0,'/tmp/wm2/scripts')
def joaat(s):
    h=0
    for c in s.encode():
        h=(h+c)&0xffffffff; h=(h+(h<<10))&0xffffffff; h^=h>>6
    h=(h+(h<<3))&0xffffffff; h^=h>>11; h=(h+(h<<15))&0xffffffff; return h
def keys(x,acc):
    if isinstance(x,dict):
        for k,v in x.items(): acc.add(k); keys(v,acc)
    elif isinstance(x,list):
        for v in x: keys(v,acc)
    return acc
EXTRA='''Name Model Audio Slot DamageType Explosion Default HitCar HitTruck HitBike HitBoat HitPlane FireType WeaponWheelSlot Group AmmoInfo AimingInfo ClipSize
AccuracySpread AccurateModeAccuracyModifier RunAndGunAccuracyModifier RunAndGunAccuracyMinOverride RecoilAccuracyMax RecoilErrorTime RecoilRecoveryRate RecoilAccuracyToAllowHeadShotAI
HeadShotDamageModifierAI HeadShotDamageModifierPlayer Damage DamageTime HitLimbsDamageModifier NetworkHitLimbsDamageModifier LightlyArmouredDamageModifier VehicleDamageModifier
Penetration DropForwardVelocity BulletsInBatch BatchSpread ReloadTimeMP ReloadTimeSP VehicleReloadTime AnimReloadRate BulletsPerAnimLoop TimeBetweenShots
NetworkPlayerDamageModifier NetworkPedDamageModifier NetworkHeadShotPlayerDamageModifier LockOnRange WeaponRange AiSoundRange AiPotentialBlastEventRange
DamageFallOffRangeMin DamageFallOffRangeMax DamageFallOffModifier VehicleWeaponHash DefaultCameraHash AimCameraHash FireCameraHash CoverCameraHash
HudDamage HudSpeed HudCapacity HudAccuracy HudRange HudFireRate HudHandling HudMobility HudReloadSpeed HudStability HudControl HudRecoil
AmmoMax AmmoMax50 AmmoMax100 AmmoMaxMP AmmoMax50MP AmmoMax100MP AmmoFlags AmmoSpecialType AmmoType MaxAmmo Ammo Ammunition AmmoTypes
Components Component AttachBone Default Item Items Infos Info WeaponInfos AmmoInfos Weapons WeaponInfo Tints TintSpecValues Tint Camo
MinDamage MaxDamage DamageMin DamageMax BaseDamage DamageModifier DamageModifiers DamageModifierInfo WeaponDamageModifier HeadShotDamageModifier
TimeBetweenShotsMin TimeBetweenShotsMax ReloadTime FireRate RateOfFire RPM Range Accuracy Handling Mobility Stability Recoil Capacity
ClipInfos ClipInfo Clips Clip Size Type MaxClipSize Magazine Magazines Caliber AmmoName Projectile ProjectileInfo LaunchSpeed LifeTime
WeaponType Hash Flags WeaponFlags Tags Features Feature Mods Mod ModInfo ModInfos ModGroup ModGroups Presets Preset Variants Variant DefaultMods DefaultComponents
Color Colour Colors Colours Texture Textures TextureName Material Materials Palette Index Region Regions Layer Layers Diffuse DiffuseTint Pattern Patterns
Zoom ZoomLevel ZoomLevels ZoomFactor Fov MinFov MaxFov ScopeZoom LaserColour LaserColor LightColour LightColor FlashlightColour Intensity Falloff
'''.split()
def build():
    names=set(EXTRA)
    dd='/tmp/wm2/ext/durtyfree'
    for f in os.listdir(dd):
        if f.endswith('.json'):
            try: keys(json.load(open(os.path.join(dd,f))),names)
            except Exception: pass
    for l in open('/tmp/wm2/raw/exe_idents.txt'): names.add(l.strip())
    D={}
    for n in names:
        for v in (n,n[:1].lower()+n[1:]):
            D.setdefault(joaat(v),v)
    return D
if __name__=='__main__':
    D=build(); json.dump({'%08x'%k:v for k,v in D.items()},open('/tmp/wm2/raw/fieldnames.json','w')); print(len(D))

def rename(x,D):
    if isinstance(x,dict): return {D.get(k,k):rename(v,D) for k,v in x.items()}
    if isinstance(x,list): return [rename(v,D) for v in x]
    return x
def load():
    return {int(k,16):v for k,v in json.load(open('/tmp/wm2/raw/fieldnames.json')).items()}
def named(x):
    D={('%08x'%k):v for k,v in load().items()}
    return rename(x,D)
