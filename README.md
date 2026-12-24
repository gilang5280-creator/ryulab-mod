# RYULAB (fork of Kerosene)

RYULAB is a fork of [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and contributors (MIT License, see LICENSE).
Changes: RYULAB branding/logo and red theme, menu opens with **F3** (F4 stays free), and **Kuras Air**
(World menu / Alt+K) to drain all water (default -300 m maximal; presets -30/-60/-120/-200/-300 m, flood +15 m, restore).

---

# Kerosene v0.14.5-alpha

<p align="center">
  <img src="https://github.com/user-attachments/assets/eb4a60bf-39e7-4843-a749-6da4acd803c0" alt="Kerosene.gg" width="55%">
</p>

<p align="center">
  <img src="https://github.com/user-attachments/assets/0b8eee39-a8b0-4837-94b0-5710f2659249" alt="Kerosene 0.15, coming soon" width="95%">
</p>

<p align="center">
  <img src="https://github.com/user-attachments/assets/aadce566-5bf6-4934-87b0-90f92bcfca14" alt="Kerosene menu: Main Menu, Search All, Favorites, Give Weapons and Item Spawner" width="100%">
</p>

<p align="center">
  <a href="https://www.youtube.com/watch?v=_8GTZNQ_laI"><b>▶ Watch the showcase</b></a>
</p>

<p align="center">A free, open-source story-mode menu for <b>GTA VI</b>, built on <b>ViceHook</b>.</p>

<p align="center">
  <b><a href="https://kerosene.gg/download/">Download</a></b> · <a href="https://kerosene.gg">kerosene.gg</a> · <a href="https://kerosene.gg/docs/">Docs</a> · <b>Source:</b> <a href="https://github.com/ACDevkit/Kerosene">GitHub</a> (mirror: <a href="https://git.kerosene.gg/ACDevKit/Kerosene">git.kerosene.gg</a>)
</p>

<p align="center">
  <b>Community:</b> <a href="https://discord.gg/sDN7XhsYy7">Discord</a> · <a href="https://fluxer.gg/FzUNNmdM">Fluxer</a> · <a href="https://www.youtube.com/@GetKerosene">YouTube</a> · <a href="https://x.com/KEROSENEGG">X</a>
</p>

## Which download

Kerosene runs on GTA VI 1.0.2.1 (the Xbox Series build). Pick the zip for the emulator you play on:

| You play on | Download |
|---|---|
| **larp** and its forks (GIMZZY's build, larp-amd, larp-more-better, Nerr, MiniXS, LarpCity, bandaid), **Vodka**, **vodka-rdna**, **SHADDER** | `Kerosene-<version>-larp.zip` from [kerosene.gg/download](https://kerosene.gg/download/) |
| **VIctory**, **foxhound**, **Ocean Drive**, **darner** | [`Kerosene-<version>-victory-darner.zip`](https://kerosene.gg/download/victory-darner) |

Not sure? Download either one and run `install.bat`: it finds your game and tells you if it's the wrong zip.

## New in 0.14.5

**New**
- **Vehicle Armour:** the game's own bulletproof glass, tyres and body armour on any vehicle, in the Mod Shop
  ([#262](https://github.com/ACDevkit/Kerosene/pull/262) by [D-E-N-U](https://github.com/D-E-N-U); [#240](https://github.com/ACDevkit/Kerosene/issues/240))
- **Name your saved outfits:** Wardrobe > Outfits > Rename an Outfit... ([#372](https://github.com/ACDevkit/Kerosene/pull/372) by [mokkamokacaffe](https://github.com/mokkamokacaffe); [#319](https://github.com/ACDevkit/Kerosene/issues/319))
- **Keyboard-only menu:** `pad_input=0` in `settings.ini` leaves the controller to the game
  ([#341](https://github.com/ACDevkit/Kerosene/pull/341) by [arnaudaprahamian](https://github.com/arnaudaprahamian))

**Fixed**
- **Controller:** a press no longer counts twice, and the d-pad no longer runs to the bottom of a list ([#386](https://github.com/ACDevkit/Kerosene/issues/386))
- **Auto Repair** works with Indestructible on, and keeps the car clean ([#384](https://github.com/ACDevkit/Kerosene/issues/384))
- **Wardrobe:** saved outfits bring back a mesh top ([#364](https://github.com/ACDevkit/Kerosene/issues/364)); arm, leg and torso armour stay on together; hair on a
  Wear Their Look look survives washing your face; Facial Hair goes on
- **ViceHook 0.29.2** in both zips: mods that load as `version.dll`, such as MFG Unlocker, load again
  ([#391](https://github.com/ACDevkit/Kerosene/issues/391))

## New in 0.14.2

- **Every menu text in all 11 languages:** Korean is new ([#360](https://github.com/ACDevkit/Kerosene/pull/360) by [bscyn](https://github.com/bscyn)); French ([#370](https://github.com/ACDevkit/Kerosene/pull/370) by [fraustiz](https://github.com/fraustiz)), Turkish
  ([#352](https://github.com/ACDevkit/Kerosene/pull/352) by [bugycugy](https://github.com/bugycugy); [#199](https://github.com/ACDevkit/Kerosene/pull/199) and [#164](https://github.com/ACDevkit/Kerosene/pull/164) by [akarakalp](https://github.com/akarakalp)) and Chinese ([#259](https://github.com/ACDevkit/Kerosene/pull/259) by [codeApe-7](https://github.com/codeApe-7); [#309](https://github.com/ACDevkit/Kerosene/issues/309)) completed
- **Pictures** of animals, weapons, items and props ([#151](https://github.com/ACDevkit/Kerosene/pull/151) by [afkarxyz](https://github.com/afkarxyz)), and of cars in the ScooterBros app
  ([#257](https://github.com/ACDevkit/Kerosene/pull/257) by [Daniel210191](https://github.com/Daniel210191))
- **New options:** Fill and Infinite Consumables ([#236](https://github.com/ACDevkit/Kerosene/pull/236) by [Gamen0ut](https://github.com/Gamen0ut); [#215](https://github.com/ACDevkit/Kerosene/issues/215)), Add All to Wardrobe
  ([#223](https://github.com/ACDevkit/Kerosene/pull/223) by [ReSerendipity](https://github.com/ReSerendipity)), Lucia's chapter 2 hair ([#350](https://github.com/ACDevkit/Kerosene/pull/350) by [D-E-N-U](https://github.com/D-E-N-U); [#327](https://github.com/ACDevkit/Kerosene/issues/327)), 475 named rims ([#146](https://github.com/ACDevkit/Kerosene/issues/146))
- **Fixed:** clothes stay after a load ([#364](https://github.com/ACDevkit/Kerosene/issues/364)), missed quick presses ([#335](https://github.com/ACDevkit/Kerosene/issues/335)), Random Look and Back to Stock ([#363](https://github.com/ACDevkit/Kerosene/issues/363)),
  freezes ([#368](https://github.com/ACDevkit/Kerosene/issues/368), [#345](https://github.com/ACDevkit/Kerosene/issues/345)), Lock Wanted Level ([#348](https://github.com/ACDevkit/Kerosene/pull/348) by [PhialsBasement](https://github.com/PhialsBasement)), Super Punch ([#355](https://github.com/ACDevkit/Kerosene/pull/355) by [codeApe-7](https://github.com/codeApe-7)), empty
  vehicle pictures ([#371](https://github.com/ACDevkit/Kerosene/pull/371) by [arnaudaprahamian](https://github.com/arnaudaprahamian); [#308](https://github.com/ACDevkit/Kerosene/issues/308)); the installer warns about the Americas Launcher
  ([#359](https://github.com/ACDevkit/Kerosene/issues/359), [#286](https://github.com/ACDevkit/Kerosene/issues/286))

Every change, with credits, and older releases: the [changelog](CHANGELOG.md).

## Install and update

1. Download the zip for your emulator (above) and extract it anywhere, such as Downloads.
2. Double-click **`install.bat`**. Press **1** to let it find your game, or **2** and drag in your emulator's `.exe`
   (`vodka.exe`, `larp.exe`, `victory.exe`, `darner.exe`, `Shadder.exe`...). It backs up anything it replaces and
   needs no admin rights.
3. Start the game and press the menu key:

| Emulator | Menu key |
|---|---|
| larp and its forks, Vodka, vodka-rdna, SHADDER | **F4** |
| Nerr | **F5** |
| darner | **F6** |
| VIctory, foxhound, Ocean Drive | **F7** |
| Any emulator, on a pad | **RB + d-pad left** (R1 + left) |

**To update:** close the game and double-click **`update.bat`** in your `Kerosene` folder. Your settings, saved
outfits, vehicles and weapons are kept.

**On Linux** (Wine, Proton, Steam Deck): use the same zips and run **`bash install.sh`**, and later
**`bash update.sh`**.

Installing by hand, which `.exe` to drag in, and troubleshooting: the [install docs](https://kerosene.gg/docs/#install),
or `INSTALL.txt` in the zip ([release/INSTALL.txt](release/INSTALL.txt); larp and its forks:
[release/INSTALL-larp.txt](release/INSTALL-larp.txt)). Keep only **one** copy of Kerosene in your mods folder. On Vodka,
start the game from Vodka's own launcher, not the Americas Launcher.

## Features

- **Player:** God Mode, health regeneration, armour, consumables, No Ragdoll, No Vehicle Ejection, Run Speed up to 5x,
  Sprint Indoors, Super Jump with Explosive Landing, Unlimited Focus, invisibility, wanted level (up to 6 stars, with a
  lock), Heat, Criminal Profile, Training Levels, Relationship, Swap Character, Noclip, First Person, cash and BuckMe
- **Model Changer:** become any of 2,540 peds, 304 animals among them (with controls to attack, jump, call and fly);
  Wear Their Look, Play as or Copy the Nearest NPC, Saved NPCs, Saved Character Looks, Restore Character
- **Wardrobe:** the game's whole 6,311-piece catalog for Jason, Lucia and any ped, plus 10,001 NPC pieces (police, SWAT
  and military gear, novelty masks, animal costumes); outfits saved 1:1, changes kept in your save, Add All to
  Wardrobe, Character Looks, Take Off Everything, Body Layers, Body Shape (EXP)
- **Weapons:** all 130 weapons and their 130 unique variants, with pictures; Customize Weapons (every part, finish,
  colour and camo, with stats and the game's own builds); Saved Weapons and Loadouts (200 each, saved 1:1); No Spread
  and No Recoil, infinite ammo, Aim Assist, explosive and incendiary rounds, one-hit kills
- **Vehicles:** all 327 models by their real names, each with its picture from the game, every version and preset
  (police, taxi, lifeguard...); a Mod Shop with every slot, part and rim style; Wheels & Tires, Saved Vehicles (up to
  200), Brake Power, repair and performance, custom paint, nitrous, Police Siren, Auto Drive, Grip, Vehicle Jump, fuel
  and keys. **Drivetrain & Sound:** manual gearbox and clutch, launch control, traction and stability control, exhaust
  pops and burble, and a tachometer
- **Spawner:** vehicles, peds and bodyguards who follow and fight for you; Spawn by Hash for anything the game has, by
  hash or name; the Item Spawner's 1,627 items (STAKS cards, treasures, magazines, books, valuables, story items)
- **Teleport:** to the waypoint or 1,414 named places, saved spots, coordinates, and undo; always lands on the ground
- **World:** time and every weather, falling snow (EXP), Fix Game Weather, No Restricted Areas (EXP), Clear Area, Reveal
  Map, traffic and ped density, riots, gravity
- **Director tools:** freecam, Ghost Observer, Clean Recording Mode, slow motion, speedometer, ESP and minimap blips,
  1,424 animations, NPC Inspector
- **Spooner:** place, drag, rotate, freeze and attach objects, vehicles and peds from a free camera, with a searchable
  browser of about 4,800 objects and every vehicle and ped; works on a controller too
- **Sandbox:** 24 toys, from Tornado, Black Hole and Vehicle Gun to Super Punch, Telekinesis, Meteor Shower and Zombie
  Mode
- **Menu:** Search All (type to find anything in the menu), Favorites, Remember Options, Key Bindings, hotkeys on
  keyboard or pad, 11 languages, themes, addons, the Workshop, and Reset Kerosene

Every feature and its status: [docs/FEATURES.md](docs/FEATURES.md) and [kerosene.gg](https://kerosene.gg/#status).
No badge means checked in game; **EXP** means built on game functions not yet confirmed in game (Settings >
Experimental Options can lock them); **N/A** means the game has no function for it yet in 1.0.2.1. *Settings > Advanced
> Diagnostics* checks them live.

## Languages

English, 简体中文, 한국어, Français, Deutsch, Italiano, Polski, Español (Latinoamérica), Português (Brasil), Русский and
Türkçe. Choose one in **Settings > Language**, then reload the plugins. Every menu text is translated in each of them.
Item, weapon, vehicle and clothing names are the game's own in each language where Kerosene has them; people's and
places' names stay in English. To translate or fix a translation: [docs/TRANSLATING.md](docs/TRANSLATING.md).

## Controls

| | Keyboard | Pad (Xbox / PlayStation) |
|---|---|---|
| Open / close | your emulator's key (see Install)* | RB + d-pad left (R1 + left)* |
| Move / change a value | Arrows (or Num 8 2 4 6) | d-pad |
| Select / back | Enter (Num 5) / Backspace or - (Num 0) | A / B (cross / circle) |
| Search All / Favorites | / on any page / = on any row (Shift+= for the page) | Main Menu > Search All / Favorites |
| Noclip and freecam | WASD; Space or E up, Ctrl or Q down; Shift fast, Alt slow | sticks and triggers |
| Hotkeys and Key Bindings | keys you choose* | two buttons you choose* |

\* Change them in **Settings > Hotkeys** (addons' own: **Settings > Hotkeys > Addon Hotkeys**). The default keys avoid
your emulator's own. The full list, and the Spooner's controls: the [hotkey docs](https://kerosene.gg/docs/#hotkeys).
Xbox, PlayStation and Switch Pro pads work over USB or Bluetooth with nothing extra to install, and WASD still drives
while the menu is open.

## Workshop, themes and addons

- **Workshop:** Main Menu > Workshop installs and updates themes and addons from
  [kerosene.gg/workshop](https://kerosene.gg/workshop/). Every file is checked against a list kerosene.gg signs, and
  your addon settings survive updates. To publish something there: [docs/WORKSHOP.md](docs/WORKSHOP.md).
- **Themes:** pick one in Settings > Appearance > Theme, make your own in the Theme Studio, or write a `.ini` by hand
  (the [themes guide](https://kerosene.gg/docs/themes/), also `Kerosene\themes\README.txt`).
- **Addons:** plugins that add pages, spawn things, draw on screen and have hotkeys. Put the addon's `.asi` next to
  `Kerosene.asi`, or install it from the Workshop; only install addons you trust. Making one takes one C header and two
  functions: the [addons guide](https://kerosene.gg/docs/addons/), [docs/ADDONS.md](docs/ADDONS.md) and `examples\`
  (addon API by [NaVAWU](https://github.com/NaVAWU), #30; spawning by [Kyuhl](https://github.com/Kyuhl), #102).

## Building from source

Install Visual Studio 2022 or newer (or the Build Tools) with **Desktop development with C++**, then double-click
`build.bat`: it writes `build\Kerosene.asi` (the ViceHook SDK is in `sdk\vicehook`). `release.bat` makes the two zips
and their SHA-256 list in `dist\`. On Linux or macOS, `make` builds the same `Kerosene.asi` with clang-cl and
[xwin](https://github.com/Jake-Shadle/xwin) (saucecode's #118). The first build downloads the pinned SafetyHook 0.7.0
source zip that Drivetrain & Sound uses (hash-checked; put it in `build\` to build offline). The code layout and research
notes: [docs/DEVELOPING.md](docs/DEVELOPING.md).

## Credits

- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): the script hook Kerosene runs on (the zips include it).
- ScriptHook VI's GTA VI NativeDB (CC BY 4.0): native names. ViceViewerVI / OpenVI-CE name list (MIT): model names.
  vicerpf: the archive tool behind the data scripts.
- [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) by Ahmet Dedeler (MIT OR Apache-2.0): the reader of the
  game's picture store behind Vehicle Pictures (`src/ttpf.cpp` is a C++ port), with Microsoft's
  [silicon-rans](https://github.com/microsoft/silicon-rans) (MIT) rANS tables.
- [GTA VI Landmarks Data](https://map.gtadb.org) (CC BY 4.0) by gtadb.org and contributors: the positions in
  `locations.txt` (reformatted, with regions and categories added).
- [SafetyHook](https://github.com/cursey/safetyhook) by cursey (BSL-1.0), with
  [Zydis](https://github.com/zyantific/zydis) and [Zycore](https://github.com/zyantific/zycore-c) (MIT): Drivetrain &
  Sound's game callbacks.
- [VIper Manual Transmission](https://github.com/viper-mods/mod-manual-transmission) by viper-community
  (GPL-3.0-or-later): the research Drivetrain & Sound's gearbox, clutch, truck equipment and exhaust build on (none of
  its code is in Kerosene); it credits bobinson for the request, tuning and playtesting.
- Everyone who sent code, research, translations and reports: **[docs/CREDITS.md](docs/CREDITS.md)**. Thank you.

`release\THIRD-PARTY.txt` has the details and licences. Kerosene is not affiliated with Rockstar Games or Take-Two. It
is for story mode only and never touches online play. This repository contains no game files: the scripts in `tools/`
read your own copy.

## Licence

Kerosene is MIT-licensed (`LICENSE`), copyright (c) 2026 ACDevkit and the Kerosene contributors. The official source is
[github.com/ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene) (mirrored at
[git.kerosene.gg/ACDevKit/Kerosene](https://git.kerosene.gg/ACDevKit/Kerosene)), and the official site is
[kerosene.gg](https://kerosene.gg). Forks and rebuilds are welcome under the MIT terms: keep the copyright and
permission notice in `LICENSE`, and keep the third-party credits above and in `release\THIRD-PARTY.txt`, which carry
their own terms (the NativeDB and the landmarks data need attribution under CC BY 4.0). Third-party parts keep their own
licences.
