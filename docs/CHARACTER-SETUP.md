# Equipment, quartz, crafts and links given by the mod

[Version française](EQUIPEMENT-DES-PERSONNAGES.md)

A character added to the party outside the story arrives with their stats but often with
nothing else: no weapon, no quartz, no craft, sometimes no range. This document explains what
the mod gives, when, and how it avoids touching what the player has already set up.

## 1. The rule: fill what is empty, never replace

- Everything is given when **you apply your formation** (F8), for the characters in it.
- An item is given **only where the slot is empty**. An equipped character keeps their build.
- What is given **once** is never given again, even if you empty the slots afterwards.
- Everything can be turned off with `GiveStarterKit=0` in the `.ini` (only the attack range
  fix and the arts list update stay, they give nothing).

Order, for each character of the formation (`WriteMine` in `src/core.cpp`): starter kit, master
quartz, weapon, crafts, starter quartz, attack range, arts, stats.

## 2. Starter kit and master quartz

- **Never equipped** (no weapon and no master quartz): their CS2 starting weapon, Reinforced
  Vest, Reinforced Boots and their master quartz. Custom kits: `[Kits]` section of the `.ini`.
- **Empty master quartz slot**, for every character: their master quartz.
- **Empty weapon slot** (McBurn and Duvalie, whose weapons the game does not have): the weapon
  of their kit.

The game gives no master quartz to the characters it never makes playable. I picked one for
each, matching their role:

| Character | Master quartz | Why |
|---|---|---|
| Clotilde | Magius | arts |
| Altina | Criminal | arts |
| Crow | Force | CP, like Rean |
| Lloyd | Chevalier | one nobody else wears |
| Rixia | Calamity | one nobody else wears |
| McBurn | Vermillion | |
| Duvalie | Murakumo | |

## 3. Starter quartz (8 per character)

A character whose **8 quartz slots are all empty** gets 8 quartz, once.

- **Characters of the story** (Lloyd and Rixia included): the quartz the story equips when they
  join for the first time.
  I read them in the scene scripts (`data/scripts/scena/dat_us`): `65 00 item` gives an item,
  `66 03 character quartz position 01` equips a quartz. The story gives between 2 and 6; I
  completed each set up to 8 with common quartz of the same spirit.
- **Others** (Clotilde, Altina, Crow, McBurn, Duvalie): a set I chose for their role, nothing
  too strong (McBurn's is a bit stronger).
- **Position**: the "position" of `66 03` is **not** a slot number but a rank along the orbment's
  lines (`t_orb.tbl`, `OrbLineList`). Read as a slot number, quartz landed in the wrong place.
- **Elements**: some slots only take one element (`t_orb.tbl`, `BaseList`). At first only 6 of 8
  quartz were placed; every set is now checked against each character's slots.
- **Given once**: the level of slot 0 (the master quartz slot, which the game never upgrades)
  serves as a marker. It is 1 for everyone; the mod sets it to 3 once the quartz are given
  (2 = given by an earlier version that only placed some of them, completed then).
- **Arts**: the game only rebuilds a character's arts list when the orbment menu changes it.
  Without that, quartz placed by the mod gave no arts in battle. The mod calls the game's own
  rebuild (`0x5960E0` on `0x533630()`, list at `game + 0x183E04 + id x 8`).

## 4. Crafts

- **Characters taught by the story**: a character with **no craft at all** gets their basic
  crafts and S-craft.
- **Characters never taught** (Clotilde, Lloyd, Rixia, Altina, Crow, McBurn, Duvalie): crafts
  come **with their level**. S-craft from the start, normal crafts at levels 1, 15, 30, 45 and
  60, in the order of their list. A new craft arrives a few seconds after the level-up (check
  every 2 s while they are in the party). Crafts are only added, never removed.
- In New Game+ at a high level, everything is unlocked at once.

Crafts are stored per character in two dynamic arrays (`game + 0x183B04 + id x 8`: shown in
battle; `+ 0x183C84`: learned). The mod gives them its own buffers, marked "not owned" (bit 31
of the count) so the game never frees them.

## 5. Links

- **Link abilities and Link EXP**: the game handles them for every character with a
  `t_linkab.tbl` record. McBurn and Duvalie get a copy; their Link EXP and link levels go up
  like everyone else's.
- **Link animations**: Clotilde, Altina and Crow have their own. McBurn and Duvalie had none:
  see [ENEMY-CHARACTERS.md](ENEMY-CHARACTERS.md), section 2.6.

## 6. Range and stats

- **Attack range**: the game only sets a character's range when they join the story. For those
  added early it is zero (they hit nothing): the mod sets the right one.
- **Stats**: the characters the game never makes playable (Clotilde, Lloyd, Rixia, Altina,
  Crow, McBurn, Duvalie) are brought up to Rean's level, EXP and stats when they are below,
  never lowered (`CopyReanStats=0` to turn it off). Decided from the loaded save each time.

## 7. Where it is in the code

| What | Where |
|---|---|
| Characters, kits, master quartz, crafts, starter quartz | `src/characters.h` (`kChars`, `kStarterQuartz`) |
| Giving functions | `src/equipment.cpp`: `GiveKitIfUnequipped`, `GiveMasterQuartzIfNone`, `GiveWeaponIfNone`, `GiveCraftsIfNone`, `UnlockCraftsByLevel`, `GiveQuartzIfNone`, `RebuildArts`, `FixAttackRangeIfZero`, `CopyStatsFromRean` |
| When | `src/core.cpp`: `WriteMine` (on apply), `EnsureGameData` in `Tick` (crafts by level) |
| Crafts reached at a level | `src/rules.cpp`: `CraftsAtLevel` (tested) |
