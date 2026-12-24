import sys
sys.path.insert(0,'/tmp/wm2/scripts')
exec(open('attrnames.py').read().split("found={}")[0])
S=set(ATTR)
base=[w.lower() for w in '''Clip Size Damage Range Accuracy Recoil Spread Zoom Reload Aim Aiming Sway Weight Speed Move Movement Fire Rate Time Shots Handling Mobility Stability Noise Sound Audio Loudness Suppressed Silenced Suppressor Muzzle Flash Laser Light Flashlight Torch Colour Color Tint Optic Optics Scope Sight Reticle Reticule Crosshair Batch Pellet Pellets Penetration Falloff Headshot Critical Ammo Magazine Mag Capacity Cocking Pull Trigger Burst Mode Auto Automatic Bullet Bullets Tracer Choke Barrel Length Hud Camera Fov Level Factor Lock Lockon Ads Hip Recovery Kick Bloom Stealth Visibility Detection Explosive Incendiary Type Category Group Slot Stock Grip Foregrip Weapon Attachment Mod Model Texture Material Pattern Camo Value Icon Name Effect Vfx Max Min Base Bonus Modifier Multiplier Mult Scale Offset Override Count Num Amount Rounds Round Shot Per Second Distance Radius Angle Steady Breath Hold Equip Draw Holster Swap Melee Force Impulse Ragdoll Stagger Stun Bleed Health Armour Vehicle Ped Player Ai Spin Up Down Charge Heat Overheat Cooldown Projectile Launch Gravity Drop Velocity Shell Eject Casing Smoke Glint Glare Night Vision Thermal Laser Beam Dot Holo Red Iron Front Rear Sound Volume Tail Echo Pitch Animation Anim Clipset Set Idle Shake Intensity Amplitude Duration Delay Window Input Assist Aimassist Snap Friction Magnetism Soft Hard Target Targeting Lock Track Homing Seek Arm Arming Fuse Timer Sticky Bounce'''.split()]
base=list(dict.fromkeys(base))
found={}
import itertools
for n in (1,2,3):
    for combo in itertools.product(base,repeat=n):
        for sep in ('_','') if n>1 else ('',):
            s=sep.join(combo)
            h=joaat(s,False)
            if h in S: found.setdefault(hex(h),[]).append(s)
print(found)
