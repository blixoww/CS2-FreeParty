# Making enemy characters playable (McBurn, Duvalie…)

[Version française](PERSONNAGES-ENNEMIS.md)

Work in progress on the `dev` branch. This document gathers what I found in the data and in
the executable, what is missing, and the order I plan to go in.

## 1. Who has what in the data

I looked up each requested character in `t_name.tbl` (id and model), in
`data/scripts/ani/dat_us` (animation script) and in `data/scripts/battle/dat_us` (battle AI,
`alnpcNNN.dat`).

| Character | Id | Model | Battle animations | Verdict |
|---|---|---|---|---|
| Xeno | 24 | `C_NPC023` | yes | possible |
| Leonidas | 25 | `C_NPC024` | yes | possible |
| Rufus | 26 | `C_NPC010` | yes | possible |
| **McBurn** | **27** | `C_NPC071` | yes | **possible** |
| Bleublanc | 28 | `C_NPC048` | yes | possible |
| **Duvalie** | **29** | `C_NPC073` | yes | **possible** |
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

## 2. What a playable character has, and what McBurn and Duvalie lack

Every "party" table stops at Crow (id 23):

| Data | File | McBurn / Duvalie |
|---|---|---|
| Member battle status (model, script, growth) | `t_status.tbl` `status_p` | missing, but their **boss** status exists (`t_mons.tbl` `status`) |
| Character data | `t_chrdata.tbl` `CharData` | missing |
| Orbment (slots, cost) | `t_slot.tbl` | missing |
| Links (link abilities) | `t_linkab.tbl` | missing |
| Crafts | `t_magic.tbl` | missing: their crafts only exist as enemy actions |
| Weapon | `t_item.tbl` | no weapon planned |
| Menu portraits | `I_CHR_0NN`, `I_CHR_BU_0NN`, `I_CHR_F_0NN` | missing |
| Battle plates and faces | `I_BTLFN`, `I_BTLNN`, `I_BTLCBN`, `I_BTLCEN` | missing |
| Action bar icon | `I_BTLSM071`, `I_BTLSM073` | present |

### 2.1 The battle status

The game loads `t_status.tbl` then `t_mons.tbl` with the same loader (`0x51EDB0`, called twice
by `0x515450`) into one object, `[game + 0x108318]` (the same one as the field-attack reach
table):

| Offset | Content |
|---|---|
| `+0x20` / `+0x24` | count / array of records, `0xE4` bytes each, looked up **by name** (`0x51C760`) |
| `+0x28` / `+0x2C` | `weapon_attribute`, `0x28` bytes (the field attack reach) |
| `+0x40` / `+0x44` | **character id → record name** map, 8-byte `{u16 id, name}` pairs |

Member records end with a `p` (`npc070p` for Altina, `ply000p` for Rean), boss records do not
(`npc070` for Altina as an enemy). `0x51C700` looks the id up in the map, then the record by its
name. Its **7 callers all check for "missing"**: without a record the character is skipped
(message `0x8EF13C` in the internal log), the game does not crash there.

The game's strings are pointers whose bit 0 means "not mine, do not free" (readers use
`p - (p & 1)`). The mod uses it to add its own names without the game trying to free them.

### 2.2 Crafts

McBurn's and Duvalie's crafts are in their AI's action table:

- McBurn (`alnpc071.dat`): `AniBtlCraft00` Flames of Judgment, `AniBtlCraft01` Hellhounds,
  `AniBtlSCraft00` Incandescent Hellfire;
- Duvalie (`alnpc073.dat`): `AniBtlCraft00` Flame Brand, `AniBtlCraft01` Ice Brand,
  `AniBtlCraft02` Lightning Brand.

These are **the same function names** as the party crafts of `t_magic.tbl` (Altina's Maser Arm
= `AniBtlCraft00`). So `t_magic` records will have to be created in memory for them, filled from
their enemy actions.

### 2.3 Portraits (seen in game, test 1)

McBurn and Duvalie show up in the party, but with no image in the formation menu nor in the
column of the 4 fighters. What happens:

- package names are built from the id: `I_CHR_%03d` (`0x4DFE80`, portrait), `I_CHR_BU_%03d`
  (`0x4DFDB0`, bust), `I_CHR_F_%03d` (`0x578C50`, face). `I_CHR_027` and `I_CHR_029` do not
  exist;
- each package holds one image with an internal name (`ch22.png`, `chbu22.png`, `chf_22.png`);
- the interface declares these images one by one in a large init function (`0x698260`):
  `chf_00` to `chf_47` at 256 x 256, hard-coded, **without 27 or 29**;
- the `avfNNNV` dialogue faces are "character id + variant" (`avf0071` = Fie, variant 1), not
  model numbers: McBurn and Duvalie have none.

**No image of McBurn or Duvalie exists in the menus' format.** Their only images in the game:
`I_NOTE_NPC071` / `I_NOTE_NPC073` (notebook portrait), `I_SVIS071` / `I_SVIS073` (large
artwork), `I_BTLSM071` / `I_BTLSM073` (action bar icon).

Options, from the simplest to the most complete:

1. borrow another character's portrait (simple, but the wrong face);
2. their notebook portrait: load `I_NOTE_NPC071` instead of `I_CHR_027` and declare the
   matching image in the interface's registry (in memory), with a possibly imperfect framing;
3. purpose-made images, shipped with the mod and loaded instead (Falcom's compressed `.phyre`
   format to produce).

### 2.4 Making images (option 3)

- **`.pkg` package**: `u32 0`, `u32 n`, then `n` entries of `0x50` bytes (name on `0x40`, final
  size, stored size, offset, flags). Flag 1 = compressed, 2 = 4-byte checksum first. The reader
  (`0x41AD80`) accepts an **uncompressed** entry (flag 0): no compressor needed.
- **Compression** (`0x41AA50`): header `u32 final size, u32 compressed size, u32 marker`. A byte
  other than the marker is copied; `marker, marker` gives the marker; `marker, d, n` copies `n`
  bytes from `d` bytes back (`d - 1` if `d` is above the marker).
- **Texture** (`.phyre`, PhyreEngine): a header (2657 bytes for `ch23`) then raw pixels,
  **bottom-up**. Width and height (`u32`, unaligned) follow the image path. `I_CHR` and
  `I_CHR_BU`: 1024 x 1024 RGBA, no mipmap; `I_CHR_F`: 256 x 256 RGBA, a **sheet** of sprites
  (faces at several sizes, name, icons); notebook portraits: 256 x 256 ARGB with mipmaps.
- Crow's internal names (`ch23`, `chbu23`, `chf_23`) are as long as McBurn's (`ch27`...): his
  files serve as templates, renamed at equal length, pixels replaced.
- McBurn's and Duvalie's only images are their notebook portrait (256 px bust on a hexagon
  background); `I_SVIS071` is a scenery, not a portrait. A good result needs source images
  supplied separately.
- These images come from the game or elsewhere: **never in the public repository** (see 2.5
  for the data pack). Packages
  are built on the player's machine, from their own files.

### 2.5 What is done (`dev` branch)

- **Battle status**: id linked to their boss record (`npc071`, `npc073`).
- **Orbment, character data, links**: copies of Crow's (McBurn) and Laura's (Duvalie) records,
  with a unique order number.
- **Master quartz**: Vermillion (McBurn), Murakumo (Duvalie).
- **Crafts**: made in the craft table from party crafts of the same kind, with their own
  animation. McBurn: Flames of Judgment, Hellhounds, S-craft Incandescent Hellfire. Duvalie:
  Flame / Glacial / Storm Brand, Swift Slash, Bladelord Specter, S-craft Prism Caliber. Names
  and effects from their boss actions and Trails into Reverie. Effect codes: 11 seal, 14 sleep,
  15 burn, 16 freeze, 17 petrify, 45 none.
- **Weapons**: `t_item` is read through a direct index (`[table + 0x28 + id x 4]`, `0x519A10`).
  A copied record (0x64 bytes: `+0x14` id, `+0x16` character, `+0x24` name, `+0x28`
  description) is added to it: Stahlritter Blade (2400, as Rixia's Bakuya) for Duvalie, Gehenna
  Ember (2401, as Angelica's Purity Fist) for McBurn. An empty weapon slot gets the kit's one.
- **Images**: 14 packages made from Trails into Reverie (McBurn = `C034`, Duvalie = `C035`:
  status portrait, face sheet, faces, battle busts and eyes, BC7 in `assets.pka`, LZ4) with
  Crow's packages as templates (`installer/portraits.cpp`: a BC7 decoder whose partition tables
  were measured on a reference decoder).
- **Data pack** `CS2FreeParty.pak` (`installer/pack.h`): LZMS-compressed files (Windows'
  Compression API, `cabinet.dll`, loaded at run time), each with its path in the game. Built
  once by `CS2FreeParty-Setup.exe /makepack "<game>" "<output>"` on a machine that has Reverie,
  put in `assets/CS2FreeParty.pak` (not versioned) and embedded by `build.bat` when present. On
  install it goes next to the DLL and its files are unpacked into the game, under new names:
  players do not need Reverie. Uninstalling removes the pack and the packages (only when
  uncompressed, the game's own all being compressed).
- **Saves**: a game saved with their weapons or crafts holds ids only the `dev` branch knows.

## 3. Planned steps

1. **(this build)** McBurn and Duvalie selectable in F8 ("Enemies" group), stats copied from
   Rean, and their id linked to their **boss record** (`npc071`, `npc073`). The point is to see
   what the game does: model on the field, menus, entering a battle.
2. A real member record (`npc071p`): a copy of Crow's with their model and script, so they do
   not inherit boss settings.
3. Their crafts, added to the `t_magic` table in memory.
4. Orbment, character data and links: copies of existing records.
5. Missing images: redirect to existing ones, without touching the game's files.
6. A field attack, as for Altina and Crow.

## 4. Test protocol

- **Copy your save** before starting, and do not save over it during the tests: a save with
  McBurn in the party might no longer load with `main`.
- `GameDebugLog=1` in the `.ini` during the tests (the game's internal log, useful here).
- In order: selection in F8, field, formation menu, status menu, one battle.
- After a crash: `CS2FreeParty.log` holds the address, that is what I need.
