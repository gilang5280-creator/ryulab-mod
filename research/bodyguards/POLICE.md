# Police models can't be bodyguards (2026-12-06, game 1.0.2.1, issue #10)

Tested in game on VIctory with 3 SWAT (`s_m_x_aa_armoredswat_00`) and 3 Guardia guards side by side, using the
`bg fight` trace (`lab bg trace on`). Logs: the 15:41 and 15:52 sessions of 2026-12-06.

## What the game does
- SWAT models are created in the `COP` relationship group (`A49E591C`, GTA V's hash for `COP`); Guardia in
  `2B2C5C38`. Kerosene moves both to yours (`PLAYER`, `6F0783F5`) and makes that their home group; that sticks.
- Against gang attackers (`bg enemy 3 armed`), SWAT take the combat task and fight (`in that fight 1`).
- Against police, a SWAT guard's `TASK_COMBAT_PED` is dropped: the game's target stays empty, it never fires, and
  it wanders with its gun out. Guardia take the same order and fight cops.
- When police arrive for a wanted player, the game sets the SWAT guards' current target to the player
  (`GET_CURRENT_TARGET_FOR_PED` == you) and they fire, again and again after every reclaim (clear tasks,
  `_REMOVE_TARGET`, side reset). Guardia never did.

## What didn't change it
- `_SET_PED_LAW_BEHAVIOUR(ped, 0)` (RDR2: the CLawBehavior flag bits) every 2 s.
- `SET_PED_RELATIONSHIP_GROUP_HASH` / `_DEFAULT_HASH` to `PLAYER`.
- `_SET_PED_COMBAT_BEHAVIOUR(ped, joaat("GUARD_PRO"))` (lab `bg profile`, removed).
- `_TASK_FORCE_FIRE_AT_ENTITY_WHILE_AIMING` at a cop (lab `bg force fire`, removed): no target, no fire.
- Combat settings CanArrest / CanExecuteTarget off.

GTA V and RDR2 behave the same way: police status comes with the model (RDR2's NativeDB on `SET_PED_AS_COP`:
toggling it off "has no effect; you must change p0's ped model"). GTA V menus avoid it by creating the ped with a
civilian ped type; GTA VI's `VI_CREATE_PED_ASYNC` has no ped-type cell we know of.

## Decision (0.9.1)
Kerosene doesn't hire or recruit a police model: a ped created in, or recruited from, `COP` (its group or home
group) is removed with a notification. The SWAT (Armored) and SWAT (Light) presets are gone. Gang, security and
the other outfits are unaffected and keep every 0.9.1 fix.

Open: if a ped-type cell is found in `VI_CREATE_PED_ASYNC` (`-15793149` = `0xFF0F0403` in the traced call is a
candidate: bytes 03 04 0F FF, and V's civilian male ped type is 4), a SWAT outfit made as a civilian could work.
