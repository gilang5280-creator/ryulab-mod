# Training Levels (game 1.0.2.1)

Player > Jason & Lucia > Training Levels (`src/training_data.cpp`, `src/training_menu.cpp`). Credits:

- EgoHeroic, issue #168: asked for strength, stamina and focus level modifiers that stay fixed.
- Daniel210191, pull request #134: the record, its writer, levels, workouts, points and locks.
- codeApe-7, pull request #160: max health (30), max stamina (31), the reward items and +10 per level, the owner and
  event-list checks, and the 1.0.2.1 Game Modes / Shared field map (its notes, below in short).
- Syarx, pull request #100 (Fitness, not merged): muscle (29) and weight (14), the character keys (joaat("jason") /
  joaat("lucia")) and the setter 0xC9441974E6FA0BD7, found for Kerosene; the reader and the stat numbers after
  worldsmith by worldsmithh (GPL-3.0-or-later, research only; core/src/body.rs).
- The Game Modes and Shared script listings on leonidapedia.wiki, which #160 checked its field map against.

## The record (#134)

`ScriptCharacterPhysique` in the Xbox 1.0.2.1 story VM, the record the phone's Fitness app shows. The game image holds
the VM arena (base at image + 0xABCE178, size at image + 0xABCE1B0, at most 64 MiB) and the map type (image +
0xABC4750). A character map links each lead's key to a scoped owner (key at +0x0C, index at +0x10, scope at +0x14:
0x25350E5C Jason, 0xB3634B85 Lucia) and the owner to its physique (+0x50). After the physique's 8-byte header:

| Offset | Field |
|---|---|
| +0x00 | character hash (0x072B3FF4 Jason, 0xD058819F Lucia) |
| +0x04 | body type: 4 x strength + weight (0..15); Lucia's special strength is type 16 at any weight |
| +0x08 | weight tier 0..3 |
| +0x14 | strength {level, points, completed workouts} |
| +0x20 | cardio {level, points, completed workouts} |
| +0x2C | focus {level, points} |

Levels count from 0 (the app shows 1). Strength and cardio go to 3 (4 in the app); Lucia's strength has a fifth,
special level, index 4, with one body (muscle 100, weight 40 in the profile). Workouts are 0..3: three completed
workouts promote. Every write compares the bytes it replaces; a level change also sets the CurrentLevel statistic and,
for strength, the muscle attribute. Checked in game: Lucia's strength and body after a save and reload.

## Character attributes and rewards (#160, #100)

The unnamed natives 0x0CDE8ACB5D22736D (character hash -> character id), 0x5BEA2E0B99571F5A (get a base rank) and
0xC9441974E6FA0BD7 (set one) sit beside GET_ATTRIBUTE_RANK / SET_ATTRIBUTE_BASE_RANK in the executable and take the
same attribute numbers, for a character instead of a ped:

| Attribute | |
|---|---|
| 0, 1 | health, stamina (the game keeps the deficit when a maximum moves) |
| 14 | weight (40 / 60 / 80 / 100 for the four tiers) |
| 29 | muscle: Jason 40 / 60 / 80 / 100, Lucia 40 / 60 / 80 / 90, and 100 at her special level |
| 30 | max health |
| 31 | max stamina |

The story profile (story000.rpf entry 715) lists an award item per level: a regular strength gain / loss is
901F1EC7 / E327A79D, cardio D7EDE5EB / EF46A57B. Shared 3DCECF moves the maximum by the item's value, +10 or -10, on
attribute 30 (strength) or 31 (cardio). A level written straight into the record skips that settlement, so Kerosene
applies the difference itself: +10 per regular level gained, -10 per level lost, nothing for Lucia's special level,
on the character and, for the lead you play, on the live ped. A lock that puts back a level the game moved nets out
the same way. Not yet checked in game (0.12.0): whether the ped's maximum health follows rank 30 at once or at the
next spawn.

## Search cost

The record is searched for only while a Training Levels page is open or a lock is on: up to 64 MiB of the arena, 1 MiB
a step, at most every 30 ms, then two seconds between full passes when nothing was found. Once found, it's re-checked
through the map (a few small reads) every 0.75 s. Before 0.12.0 the search also ran with every page closed and no lock.

## Simulator

`tests/sim/training_test.cpp` builds a fake arena (map, owners, records, an ambiguous second owner) and runs two
sessions on one Kerosene folder (`KEROSENE_SIM_TRAINING=1`, then `=2`): levels, workouts, points, locks kept across a
restart, Lucia's special body, the rewards on the character and the ped, Max Out Training, and an idle search.
