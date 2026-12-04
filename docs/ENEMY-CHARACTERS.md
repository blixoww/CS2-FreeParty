# Making enemy characters playable (McBurn, Duvalie)

[Version française](PERSONNAGES-ENNEMIS.md)

McBurn and Duvalie are bosses in CS2: the game has no party data at all for them. Since
v1.0.0 they are playable (group "Enemies (experimental)" in the F8 window). This document
explains what was missing, what the mod builds in memory to fill the gap, and what is still
fragile. How their equipment, quartz, crafts and links are given is in
[CHARACTER-SETUP.md](CHARACTER-SETUP.md).

## 1. Who has what in the data

I looked up each requested character in `t_name.tbl` (id and model), in
`data/scripts/ani/dat_us` (animation script) and in `data/scripts/battle/dat_us` (battle AI,
`alnpcNNN.dat`).

| Character | Id | Model | Battle animations | Verdict |
|---|---|---|---|---|
| Xeno | 24 | `C_NPC023` | yes | possible |
| Leonidas | 25 | `C_NPC024` | yes | possible |
| Rufus | 26 | `C_NPC010` | yes | possible |
| **McBurn** | **27** | `C_NPC071` | yes | **done** |
| Bleublanc | 28 | `C_NPC048` | yes | possible |
| **Duvalie** | **29** | `C_NPC073` | yes | **done** |
| Victor | 31 | `C_NPC029` | yes | possible |
| Olivert | 33 | `C_NPC043` | no | field only |
| Scarlet | 7002 | `C_NPC020` | yes | possible, needs a free id (34 to 43) |
| Vulcan | 7003 | `C_NPC021` | yes | possible, needs a free id |
| Osborne | 7004 | `C_NPC042` | no | field only |
| Cedric | 7012 | `C_NPC013` | no | field only |
| Celine | 122 | `C_NPC052` | no | field only |
| George | 80 | `C_NPC004` | no | field only |
| Arianrhod | - | - | - | not in CS2 |

Ids 24 to 33 are in the party member range (the save code handles 48 characters), like Altina
(22) and Crow (23). Ids 34 to 43 are free.

Everything the mod builds for one of them is in **one sheet**, `kEnemies` in
`src/characters.h`: animation script, data donor, weapon, crafts, link functions, field model
and portrait framing. Adding another boss starts with a new sheet, its line in `kChars` and its
starter quartz; the tests (`tests/tests.cpp`) check that they agree.

## 2. What was missing, and what the mod does

Every "party" table of the game stops at Crow (id 23). The mod adds the missing records **in
memory**, at every start, by copying an existing record and changing what must change. No game
file is modified.

| Data | File | Missing for them | What the mod does |
|---|---|---|---|
| Member battle status | `t_status.tbl` `status_p` | yes (only a **boss** record) | copy of a member record (Crow for McBurn, Laura for Duvalie) with their model and script, key `npc071p` / `npc073p` |
| Character data | `t_chrdata.tbl` | yes | copy (same donors), unique order number |
| Orbment (slots) | `t_slot.tbl`, `t_orb.tbl` | yes | copy, element restrictions removed |
| Link abilities | `t_linkab.tbl` | yes | copy |
| Crafts | `t_magic.tbl` | yes (enemy actions only) | 9 crafts built (section 2.2) |
| Weapon | `t_item.tbl` | yes | 2 weapons built (section 2.3) |
| Menu and battle portraits | `I_CHR_0NN`… | yes | images shipped in the data pack (section 2.5) |
| Link animations | their animation script | yes | added on load (section 2.6) |
| Ladder animations | their animation script | yes | borrowed from a character of the same build (section 2.7) |
| Field attack | their animation script | yes | their battle attack played on the field |

### 2.1 The battle status

The game loads `t_status.tbl` then `t_mons.tbl` with the same loader (`0x51EDB0`, called twice
by `0x515450`) into one object, `[game + 0x108318]`:

| Offset | Content |
|---|---|
| `+0x20` / `+0x24` | count / array of records, `0xE4` bytes each, looked up **by name** (`0x51C760`) |
| `+0x28` / `+0x2C` | `weapon_attribute`, `0x28` bytes (the field attack reach) |
| `+0x40` / `+0x44` | **character id → record name** map, 8-byte `{u16 id, name}` pairs |

Member records end with a `p` (`ply000p` for Rean), boss records do not. `0x51C700` looks the
id up in the map, then the record by its name.

My first test linked their id to their **boss** record: the battle crashed (`0x447E8C`), because
a boss record is on side 2 (enemies). A copy of a member record (side 1) with their model
(`C_NPC071`) and script (`npc071`) fixed it.

The game's strings are pointers whose bit 0 means "not mine, do not free" (readers use
`p - (p & 1)`). The mod uses it to add its own names without the game trying to free them.

### 2.2 Crafts

Their boss actions use **the same function names** as party crafts (`AniBtlCraft00`…), so a
`t_magic` record that names their animation is enough. Each craft is a copy of a party craft
**of the same shape**, then renamed and adjusted (power, CP, effect, unbalance). Names and
effects come from their boss actions and from Trails into Reverie.

| Character | Crafts | Base records |
|---|---|---|
| McBurn | Flames of Judgment, Hellhounds, S-craft Incandescent Hellfire | Blue Lullaby (area to place), Ethereal Edge (line), Ragna Bringer |
| Duvalie | Flame / Glacial / Storm Brand, Swift Slash, Bladelord Specter, S-craft Prism Caliber | Flame Impact (area), Arc Slash (line), Armor Breaker (one target), Ragna Bringer |

A lesson I learned twice (Hellhounds, then Swift Slash): a line copied from an area craft **has
no range** in battle. Writing the shape fields is not enough, other fields of the record depend
on it. The base must already have the right shape.

Record layout (`0x50` bytes): `+0` id, `+2` character, `+0x10` name, `+0x14` description,
`+0x1C` category (30 craft, 31 S-craft), `+0x20` power, `+0x2C` chance, `+0x30` turns,
`+0x38` shape / range / area, `+0x3C` effect, `+0x40` CP, `+0x44` animation function,
`+0x49` unbalance. Effect codes: 11 seal, 14 sleep, 15 burn, 16 freeze, 17 petrify, 45 none.

### 2.3 Weapons

`t_item` is read through a direct index (`[table + 0x28 + id x 4]`, `0x519A10`). A copied
record (`0x64` bytes: `+0x14` id, `+0x16` character, `+0x24` name, `+0x28` description) is
added to it: **Stahlritter Blade** (2400, as Rixia's Bakuya) for Duvalie, **Gehenna Ember**
(2401, as Angelica's Purity Fist) for McBurn.

### 2.4 Field model and field attack

- **Duvalie's outfit**: the field uses the **first** `t_name` record of an id, which gives
  Duvalie her casual outfit (`C_NPC073_C00`) while her clips are made for her armour. The mod
  points that record to `C_NPC073`, as in battle. It applies when the actor is created, so the
  mod also does it right before the game creates the party's actors (`0x553830`): a save loaded
  as soon as the game starts used to show her casual outfit.
- **Field attack**: like Crow's (see [FIELD-ATTACKS.md](FIELD-ATTACKS.md)), their battle attack
  is played on the field, with the effect loads of their `Init` added in front.

### 2.5 Portraits: the data pack

No image of McBurn or Duvalie exists in the menus' format (`I_CHR_0NN`, `I_CHR_BU_0NN`,
`I_CHR_F_0NN`, battle plates and faces). I made 14 packages from Trails into Reverie (McBurn =
`C034`, Duvalie = `C035`, BC7 textures in `assets.pka`, LZ4), with Crow's packages as
templates.

- **`.pkg` package**: `u32 0`, `u32 n`, then `n` entries of `0x50` bytes (name, final size,
  stored size, offset, flags). The reader (`0x41AD80`) accepts an **uncompressed** entry.
- **Texture** (`.phyre`): a header then raw pixels, bottom-up. `I_CHR` and `I_CHR_BU`: 1024 x
  1024; `I_CHR_F`: 256 x 256, a sheet of faces at several sizes. Its two faces used outside the
  menus (the field's party display among others) are cut from the large status art, the head
  the size of Crow's (Duvalie zoomed in a little, her helmet and plumes taking room), then lightly
  sharpened: Reverie's small face icons, framed too tight, gave a head too big and soft. The
  medium face is drawn inside a circle (equipment menu tabs): the game's faces are cut round
  at the bottom, so the mod cuts theirs along the same edge, measured on the 23 party sheets.
- **Data pack** `CS2FreeParty.pak` (`installer/pack.h`): LZMS-compressed files (Windows'
  Compression API, `cabinet.dll` loaded at run time, so the installer still starts on Windows
  7), each with its path in the game. Built once by
  `CS2FreeParty-Setup.exe /makepack "<game>" "<output>"` on a machine that has Reverie
  (`installer/portraits.cpp`: Reverie reader and a BC7 decoder in C++), put in
  `assets/CS2FreeParty.pak` (not versioned) and embedded by `build.bat` when present.
- **On install** the pack goes next to the DLL and its files are unpacked into the game under
  **new names**: players do not need Reverie. Uninstalling removes them.

These images come from Falcom's games: they are never in the public repository, only in the
installer of the releases.

### 2.6 Link animations

Their scripts (boss scripts) have no link animation (`AniBtlLinkChase`, `AniBtlLinkRush`…):
links worked (Link EXP is earned) but had nothing to play. The mod hooks the game's animation
script loader (`0x5009A0`, `LoadAniScript`, thiscall, `ret 8`), used on the field and in battle,
one copy per actor. On each copy of `npc071` or `npc073`:

- the names of unused test functions (`AniWait_Test1`, `AniBtlSCraft00_MotisionTest`…) are
  rewritten in place: the name table holds 16-bit offsets, so new names must fit in the old
  strings (packed first fit, longest first);
- the 5 link functions of Crow that **do not jump** (rush start, rush, burst, last attack,
  voice) are copied, with their own attack voice;
- **chase** and **rush damage** point to their own code (their attack; McBurn's attack damage,
  Duvalie's Swift Slash damage). Crow's versions contain jumps, and jumps are **absolute
  offsets in their own file**: copied as is, they sent Duvalie's script to address 1 during a
  rush (crash).

### 2.7 Ladders

They climbed ladders standing still. The game climbs with the scenes `AniClimbUp` /
`AniClimbDown` (`system.dat`), which play the clips `FIELD_CLIMB_UP_START`, `FIELD_CLIMB_UP` and
`FIELD_CLIMB_UP_END` on the controlled character. Each playable character has them in its field
package (`C_PLY000_DF1` for Rean); Altina, Crow, McBurn and Duvalie do not.

- A clip is looked up in the script's `AnimeClipTable` (records of `0x44` bytes: category,
  package, clip; category 0 ends it), then played as `<package model>_CLIP_<clip>` from that
  package (`0x4F8460`). The package's name gives the symbol, not the actor's: a clip plays on
  any skeleton of the same family, as the shared event packages (`C_NPCX98_EV0` male,
  `C_NPCX99_EV0` female) already do.
- The mod adds the 3 records, category 1 (field), from Rean's package for McBurn and Crow,
  Laura's for Duvalie and Millium's for Altina (the same size). Any other playable character
  without ladder clips would get Rean's or Laura's, after its skeleton family.
- **When**: `LoadAniScript` (`0x5009A0`) loads the field packages itself before returning
  (`0x4F95E0`, then `0x4F8460` with category 1). Records added after it are never loaded:
  the mod hooks `0x4F95E0` and points `AnimeClipTable` at a longer copy just before.

## 3. Known limits

- **New, little tested**: battles, crafts, arts, links and the field attack were checked one
  by one, not over a whole playthrough. The last two fixes (rush crash, Swift Slash range) are
  the least tested.
- **Saves**: a save holding their weapons (2400, 2401) or crafts (660 and up) contains ids that
  only the mod knows. Keep a save made before adding them if you plan to uninstall.
- **Horse**: getting on a horse is a game event (`TK_horse`) and quest scenes start while
  riding. The mod used to hand control to the story's leader there and back in the middle of
  mounting, which left a rider running on foot with no horse: on horseback and during horse
  events, control is now always kept. Their scripts have no riding animation, so there is no
  rider pose for them. I tried giving them Rean's and Laura's (a copy of the script with the
  riding functions and the `RIDE_HORSE` clips): nothing showed, so I removed that code. Crow,
  Altina and Clotilde are in the same case.
- **Cutscenes**: the story never expects them. As for every character, the mod hands control
  to the story's leader during scenes.

## 4. If you test them

- **Copy your save** first.
- `GameDebugLog=1` in the `.ini` (the game's internal log) helps a lot.
- After a crash: `CS2FreeParty.log` holds the address and the registers, that is what I need.
