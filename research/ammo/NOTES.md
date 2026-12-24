# Ammo in memory (idea 38, upstream issue #115)

Game build 1.0.2.1, Vodka, 2026-12-12, Girardi ES9 (ammo type 743D4F54).

## What the natives do
- _REMOVE_ALL_PED_AMMO: nothing. SET_PED_AMMO_BY_TYPE 0 / 1: ignored. GET_PED_AMMO_BY_TYPE: stale (25 while the HUD said 26, 11).
- SET_AMMO_IN_CLIP (0x29A34B68232D56CB): faults (0xC0000005), then the game freezes / crashes. Never call it.

## The search (lab memscan / memnext, dwords in writable private memory)
- The HUD shows magazine / spare, but the game keeps the TOTAL (magazine + spare), as GTA V did:
  15/85 = 100, 15/72 = 87, 12/60 = 72, 15/49 = 64, 12/49 = 61, 10/49 = 59.
- Searching the spare (85 -> 72 -> 60) found only UI copies: 264D562C8 (int), 128B9FAD18 (a UI slot: previous
  value, type 4, value; it held 0x48 as an int, later 60.0 / 49.0 as floats). Writing them changed nothing.
- Searching the total: 64 (1,102,135 places) -> 61 (77) -> 59 (5):
  - 12C058A18: ... 743D4F54 00000001 518E5C1C 4F31C2D3 743D4F54 B0117842 [total] 0 FFFFFFD7 FFFFFFFF: a copy keyed by
    the ammo type. Written 59 -> 10: no change in game, the game wrote 49 back.
  - 1322EDB88: ... 00000064 0 743D4F54 0 [total] 0 64356159 0 00000064: a copy (100 = the starting total / max?).
  - 24B07C270, 128B9FAD18: copies.
  - **135577310 = THE MASTER**: -20: 0892EB40 00000024 0892EC30 00000024 00000000 0000000F 00000000 [magazine]
    [total] D0000577 ... Written total 49 -> 15 (magazine 15): **the HUD showed 15 / 0** (00:26, 2026-12-12).
    Magazine at -4 (0x0A while it held 10 rounds, 0x0F full), the magazine size? at -0xC (0x0F).

## Next
- [x] Empty the magazine: reloading fails (0 spare). Refill All Ammo fills it again normally (checked 2026-12-12)
- [ ] Write the magazine (-4) to 0: empty magazine (what SET_AMMO_IN_CLIP should have done)
- [ ] Find the owner: what points to 135577310 - 0x?? (the weapon instance / inventory item), and a path from the
      ped (inventory id, the weapon hash) so Kerosene finds it without a search

## Owner (2026-12-12 00:30, same session, after Refill: total 0x64, magazine 0xF)
- ptrto 135577310: 8 hits. 1A29E6ADB20 points at it exactly, next to pointers to the copies 12C058A18 and 1322EDB88
  (the list the game syncs the copies from). 132039128 points at ADDR-0x160 = 1355771B0.
- dump 1355771B0: not an object start (leftover text "...StatValueDifference"); a packed block of small records:
  (dword, 2/1/8/0x24) pairs, 0x0003xxxx words. Around the ammo:
  +0x138 000030A8 00000024 | 0892EB40 00000024 | 0892EC30 00000024 | 0 0000000F | 0 [magazine 0F] | [total 64] D0000577
- 132039100 = the owner object: +0 vtable larp-image+6317120 (the game image), +0x10 13694FBA0, +0x18 larp-image+61B0B60,
  +0x28 -> 1355771B0 (the block), +0x38 137F9DD10. A second object of the same class at 132039150.
- ptrto 132039100: only heap pointers (137F9F008, 13831C490) and Kerosene's own fiber stack (128B9F...): no global yet.

## Ideas for finding it at run time
- Scan for objects whose vtable is image+0x6317120 (like heat's record search), follow +0x28 to the block, then find
  the weapon's record in it (by a key: the weapon / ammo hash? 0892EB40 / 0892EC30 / D0000577 to identify).
- Or keep climbing pointers (137F9F008, 13831C490) to a global in the image.
- Check the layout with a second weapon (a rifle): does its record look the same (magazine size, magazine, total)?

## Second weapon: a rifle (2026-12-12 01:00, game restarted, so new addresses)
- HUD 30/270 -> memscan 300 (18,576) -> fired 5, 25/270 -> memnext 295: 4 left. **1239DCE80 = the master**, same layout:
  -0xC magazine size (0x1E), -4 magazine (0x19), +0 total. poke32 total 0x127 -> 0x19: **HUD 25 / 0**. Confirmed.
  (lab numbers need 0x: "poke32 1239DCE80" was read as decimal 1239.)
- Dump from -0x28: [larp-image+0x6603B90] [FFFF0000 00000001] [0] [0 1E] [0 19] [total] AFCAB434 6B416D83 92E1B370 ...
  So the record may be an object at ADDR-0x28 with vtable image+0x6603B90 (image base 7FFDE1550000 this run).
  1239DD348 points at ADDR-0x28, and just before it sits image+? 7FFDE7B4CC30 then 1FFFF0000: a neighbour record?
- Other copies holding 295: 132186028 (0x12C = 300 at -0x20), 24B07C390 (near B0117842 as with the pistol), F1F36E57D8 (a sorted list).
- poke32 magazine (-4) 0x19 -> 0: **HUD 0 / 0**: the magazine is emptied too (what SET_AMMO_IN_CLIP should do).
- ptrto ADDR: 32 hits, mostly heap; 2577E8B08 -> ADDR-0x10 holds FFFF01270054 (0x127 = the old total);
  image hits at image+0x76D6D70 .. +0x770A1F8 look like allocator / hash-bucket tables (1, ptr, 100005, ...).

## Where the rifle record lives: a generic data tree (2026-12-12 01:05)
- image+0x6603B90 is NOT an ammo class: ptrto 0x7FFDE7B53B90 0 hit its 64 cap within 754 MB. Around the record sit other
  small nodes, each [vtable][FFFF0000 00000001][fields], mixed with leftover 0B00xxxx words and text: an arena of typed
  value nodes (6603B90, 6603F50 holding 5.0f, 65FCC30, 6644C00, 6643C10, 664BC10 ...). 1239DD350 is a 6603B90 node with
  no numbers (0x18 long), so that class is a generic value / struct node.
- The record node: 1239DCE58 = [6603B90][FFFF0000 1][0][0 magsize][0 mag][total] (the total at +0x28).
- A link node of class image+0x65FCC30 at 1239DD338: [65FCC30][FFFF0000 1][-> 1239DCE58].
- A keyed table points at the link: 12391EB40 = { key 2DAFA2CB, ptr 1239DD338, 80000000 80000000, ptr 123870A50 }, 0x20
  long; the entry before it is { key B35C644E, ptr 1239DD350 }, the one after { key 42F6AF0E / BA1F6AAB ... }.
  So the ammo record is the value under key **0x2DAFA2CB** in a hash-keyed map (12E31EAE8 / 12E0C73C0 point at the link too).
- Hashes are plain joaat: 743D4F54 = joaat("ammo_pistol"). 2DAFA2CB not found yet (tried ammo, clip, magazine, ammo_rifle ...).

## Next
- [ ] Climb: who owns the 12391Exxx table (ptrto 0x12391EB40 / the table's start), up to the weapon / inventory item.
- [ ] Name 2DAFA2CB (it's the same for every weapon? check the pistol's record: is it under the same key?).
- [ ] Runtime idea: walk the tree from a known root by keys, or scan 6603B90 nodes whose link sits under key 2DAFA2CB.

## The pistol again, and a pool that points at BOTH records (2026-12-12 01:10, same run as the rifle)
- Pistol 15/85 -> memscan 100 (265,308) -> fired 3, 12/85 -> memnext 97: 9 left. **133332B60 = the pistol master**:
  -0x20 266C75CC0, 266C49440 (two heap pointers, each { hash hash, 4, 0x64 }), -0xC 0F, -4 0C, +0 total 0x61.
  So the header differs from the rifle's (no 6603B90 node): only {0 magsize}{0 mag}{total} is common.
- Key 0x2DAFA2CB appears in one table entry only (the rifle's); it's not a shared "ammo" key.
- **The lead**: a pool of objects with vtable image+0x65FB960, stride 0x11D0, from 2577D0350 (index 1, 2, 3 ... in each).
  Just before the class pointer V of two of them:
    V-0x38: dword (0x13 pistol / 0x54 rifle), word total copy (0x61 / 0x127 = the OLD rifle total), FFFF
    V-0x28: pointer to the ammo record - 0x10   (133332B50 pistol, 1239DCE70 rifle)
    V-0x20: 00010001
    V-0x10: a heap pointer (257ED5E90 / 257FFF470)
    V-0x08: owner 109CC3630 (vtable image+0x6396DB0), the same for both: the player's inventory / weapon manager?
  A third pool entry (V = 2577FBA00) has total 0, id 0x53, record 1354510C8 - 0x10, owner 0.
  ptrto 109CC3630: only these two, plus 109CC3578..88 (its neighbours). The player is 200036B1C8E0C (state).
  Which object the V-0x38 .. V-0x08 fields belong to (the end of slot i-1 or a header of slot i) is open.

## Runtime plan (to try)
- Scan memory for qwords == image+0x65FB960 (like heat's record search); for each, if [V-8] is the player's owner and
  [V-0x28] reads, record = [V-0x28] + 0x10: total at +0, magazine at -4, magazine size at -0xC.
  Remove All Ammo = total -> 0, magazine -> 0 (both tested by hand: 0 / 0).
- [ ] Tie 109CC3630 to the player (what holds it: 109CC3578 area) so it isn't a guess; check a ped's weapons too.
- [ ] Check after a reload / weapon switch / save-load that the pool entry still points at the live record.
- [ ] Throwables (grenades): do they have entries here too?
- 01:15: after a pistol reload (15/82) and rifle <-> pistol switches, both pool entries still point at the same records,
  and the records are live (pistol mag 0F total 0x61; rifle mag 0x19 total 0x19). The V-0x38 total copy is stale: read the record.
  (Rifle note: writing only the magazine to 0 left total 25, so it auto-reloaded 25 on switch: clear BOTH.)
- 01:16: full Remove All Ammo by hand through the pool's pointers: both weapons total -> 0, magazine -> 0. **Both HUDs 0 / 0.** The method works end to end.

## The owner is the player's (2026-12-12 01:25, same run; image base 7FFDE1550000)
- The weapons' owner 109CC3630 (image+0x6396DB0) is a component at +0x1A0 of a parent object P = 109CC3490
  (vtable image+0x6393B60). P's other components: +0x138 (6396C50), +0x158 (6396F80), +0x190 (6396D00); each holds P at +8.
- **P+0x130 = 256230100 = the player's entity**, the same value as the global image+0xAB56E38 (wallet.cpp kInfoRva,
  "the local player's physical entity"). So owner - 0x70 holds the ped entity it belongs to.
- What points at P: its own components, some heap objects that hold (256230100, P) side by side (25F0300C8, 25BF80240),
  and three image addresses: image+0x7BD56E0, image+0x7BD5770, image+0x98F7948 (globals? not checked across a restart).

## The chain Kerosene can use
  player = [image+0xAB56E38]
  for each V where [V] == image+0x65FB960 (the weapon pool, stride 0x11D0):
      owner = [V-8]; if owner && [owner-0x70] == player:
          rec = [V-0x28] + 0x10;  [rec] = 0 (total), [rec-4] = 0 (magazine)     (magazine size at rec-0xC)
- [ ] Find the pool base without a full scan (what points at 2577D0350; image globals?), or scan like heat.
- [ ] Throwables; an NPC's weapons (their owner-0x70 should be their own entity); a save/load.

## Built: Remove All Ammo through the pool (src/ammo.cpp, 2026-12-12 01:34, Vodka)
- First build searched private memory only (like heat) and missed: the pool is in MAPPED memory. Searching private +
  mapped (not the image): "weapon pool at 2577D0350: 22 slot(s), searched 2787 MB in 6.0 s", pistol 15/100 and rifle
  30/300 -> 0, **HUD 0 / 0 on both**, notification "Ammo removed from 2 weapons".
- The walk stopped at the first unreadable slot (22 slots), though slots at index 39 / 48 were seen earlier: an unreadable
  slot now counts as a miss (64 in a row end the walk).

## Refill broke, and the pool object layout (2026-12-12 01:40-02:03)
- After Remove All Ammo, Refill All Ammo did nothing: SET_PED_AMMO_BY_TYPE didn't raise an emptied weapon (log: pistol
  by-type 0, SET 100 -> still 0; rifle by-type 300 = max: skipped). Zeroing the per-type table (132185F18), the copy
  (24B07C6A8) and the pool count didn't help. (The lab `native` tests used GTA V hashes at first: this game's are in
  sdk natives.h, e.g. GET_PED_AMMO_BY_TYPE 0xAA86B93EC62DDFCE, SET_PED_AMMO_BY_TYPE 0xEE189281A02E1E0F.)
- The fields "before V" belong to the object before it: a pool object O holds the weapon hash at O+0xE90 (362C337E
  Girardi ES9, 298D4E30 Duke 556), the 16-bit total copy at O+0x119A, the record pointer at O+0x11A8, the owner at O+0x11C8.
- The pool mixes classes: 0x65FB960 (pistol) and 0x6650250 (rifle, and the two objects before it). Any object whose first
  qword points into the image is taken; the owner + record checks decide. 44 objects found.
- Refill now also writes the records: total = GET_MAX_AMMO, magazine = its size. **Checked in game 02:03**: refill,
  fire, remove (0 / 0 both), refill (15 / 85 and 30 / 270 both).
- Open: Infinite Ammo still uses SET_PED_AMMO_BY_TYPE only (may not refill an emptied weapon); throwables (grenade 5)
  aren't in these records; a save/load.

## Merged in 0.12.1 (src/ammo.cpp, from #120)
Gamen0ut's method as above, with these changes (checked in the simulator's ammo run, `KEROSENE_SIM_AMMO=1`, with the
pool and records laid out as found here; not yet run in game after the changes):
- The search takes an object of either class seen in the pool (0x65FB960, 0x6650250) and goes on past a find whose pool
  holds none of your weapons (a stray object of the class, or someone else's weapons). #120 stopped at the first object
  of the pistol's class.
- The pool is walked again from the found object on every use, so a weapon picked up since is in it. When the found
  object is gone, or the pool holds none of your weapons, it's searched for again (at most once a minute when you carry none).
- Refill All Ammo, Infinite Ammo and a give with full ammo write the records only of the weapons Remove All Ammo emptied
  (`ammo::refillAll`, `ammo::topUp`), with no search. The natives still refill a weapon you shot empty. This closes the
  open point above: Infinite Ammo now refills an emptied weapon.
- A weapon is written only if IS_WEAPON_VALID says so and it isn't GROUP_THROWN, besides the owner and record checks.
- A record that doesn't look like ammo is logged once per record, not on every use.
