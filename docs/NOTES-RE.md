# Reverse-engineering notes - ed8_2_PC_US.exe

**English** · [Français](NOTES-RE.fr.md)

Steam executable, md5 `a970b1eeabfde716156db0dab17d7ef3`, 32-bit, **no ASLR**
(`DllCharacteristics = 0x8100`): addresses are fixed. `Sen2Launcher.exe` starts
`bin\Win32\ed8_2_PC_US.exe`.

## Main object

- `[0x00A7D454]` → pointer to the game's main object (observed value `0x00A7DD98`).
- Dynamic arrays: `{ u32 count | flag, T* data }`. Bit 31 of `count` means "memory not owned,
  do not free" (see `0x0051C55C`). The mod uses it to provide its own buffers without the game
  trying to `free` them.

| Offset (object) | Content |
|---|---|
| `+0x18259C` | Party: `u16` character ids, formation order (7 max in practice) |
| `+0x1825A4` | Reserve: ids of the members **out of battle** (= members 5 to 7, replacement order) |
| `+0x1825AC` / `+0x1825B4` | "Alternative" party/reserve, used when `byte[+0xFF6]==0 && byte[+0x1751]&2` |
| `+0x108400` | Save block: a **snapshot** rebuilt at every save (size `0x78998`); writing there has no effect in game |
| `+0x183804 + id×0x10` | **Live** equipment: weapon, armor, boots, accessory 1, accessory 2, … (`9999` = empty) |
| `+0x1846A4 + id×0x12` | **Live** orbment: master quartz + 8 quartz |
| `+0x9C8` | → "field" object: controlled character at `+0x6148`, map actors at `+0xA90` (u16 count) / `+0xA94` (pointers, character id at `actor+0x3C4`) |
| `+0x18520C` | `PartySelectMenu` groups (5 × 0x20, id `0x270F` = empty) |

An empty reserve with 7 members = **7 fighters** and 7 playable characters on the field: the
reserve must always be written together with the party.

Functions found:

- `0x0057A9F0` `IsInParty(id)` (signature used to check the version).
- `0x0057A6D0`, `0x0057A8A0`, `0x0057A930`: variants that switch to the alternative arrays.
- `0x0056F440`: writes the save (party → block `+0x46C`, reserve → `+0x47C`).
- `0x0060AE70`: `PartySelectMenu` (party selection in part 2).
- `0x00540FC0`: `setLeader(mode, id)` on the field object (debug message "setLeader %d %d").

Every game function the mod calls or hooks is listed in `src/addresses.h` with its first
bytes. They are all compared at start-up: if one differs (another build of the exe), the mod
touches nothing.

## Save block (offsets relative to `+0x108400`, the same in `saveNNN.dat`)

Copy made by `0x56F440` from the live data (loop `0x56F9F0`, 48 characters).

| Offset | Content |
|---|---|
| `0x046C` | Party, 8 × u16 (`0xFFFF` = empty) |
| `0x047C` | Reserve, 4 × u16 |
| `0x1C84 + id×0x10` | Equipment: weapon, armor, boots, accessory 1, accessory 2, … (`9999` = empty) |
| `0x26A4 + id×0x12` | Orbment: master quartz + 8 quartz (`9999` = empty) |
| `0x78580` | Saved alternative party |

## Identifiers

Characters (`t_name.tbl`): 0 Rean, 1 Alisa, 2 Elliot, 3 Laura, 4 Machias, 5 Emma, 6 Jusis,
7 Fie, 8 Gaius, 9 Millium, 11 Sara, 12 Angelica, 13 Towa, 14 Sharon, 15 Claire, 16 Toval,
17 Elise, 18 Alfin, 19 Clotilde, 20 Lloyd, 21 Rixia, 22 Altina, 23 Crow, 27 McBurn, 29 Duvalie
(bosses: the mod builds their party data, see [ENEMY-CHARACTERS.md](ENEMY-CHARACTERS.md)).

Items (`t_item.tbl`): weapons per character in categories `0x8C`-`0xA3` (the item's
"character" field = id above), armors `0xBE` (400 = Reinforced Vest), boots `0xBF`
(550 = Reinforced Boots), master quartz `0xC9` (3200-3230; 3240-3244 = event variants).

## In-game observations

- The formation menu has **7 slots**; an 8th entry crashes the game when it is selected.
- Characters added outside the story have their stats (level, HP) but no equipment.
- The game processes its messages with `PeekMessageA`/`DispatchMessageA` every frame: the game
  window is subclassed and the mod works in `WM_TIMER` / `WM_APP` on the main thread.

## 3D models on the map, stats, crafts (additions)

| Address / offset | Role |
|---|---|
| `0x00553830` | `Field::SyncPartyActors()` (thiscall, no argument): creates with `createChara` (`0x0054A930`) the model of every party member missing from the map, marks the actor `+0x3C8 = 1`. Called when a map loads, by the party menus and by scripts. **Hooked by the mod.** |
| `0x00553640` | `Field::releaseCharacter(actor)` (thiscall, 1 argument): cleanly releases a model (children, list `+0xA90`, camera, `+0xB34`/`+0xB38`). |
| `0x00543990` | Updates the per-character data `+0x1891B8 + id×0x20` for every member. |
| `0x00600050` | Script instruction `popup`: "Specified character does not exist" when the model is missing (the scene then gets stuck). |
| object + `0x180D9C + id×0x40` | Stats (u16 words): HP u32, max HP u32, EP, max EP, CP, max CP, STR, DEF, ATS, ADF, SPD, DEX, AGL, MOV, …, **level (word 18)**, **EXP u32 (words 20-21)**. Second copy at `+0x18199C`. |
| object + `0x183B04 + id×8` | Crafts shown in battle (dynamic array). `+0x183C84`: learned crafts. `+0x183E04`: arts. |

Field animations: playable characters have a `C_xxx_HS1.pkg` package loaded by `Ani_HS1_Load` in
`data/scripts/ani/dat_us/<character>.dat`. Clotilde (`npc016`) has an `AniFieldAttack` function
but no HS1 package; Crow (`npc018`) has neither a field-attack function nor a field-attack clip.
How field attacks fully work (target choice, impact carried by the effect, monster states) is
in [FIELD-ATTACKS.md](FIELD-ATTACKS.md).

## Events (scenes)

| Offset (field object) | Role |
|---|---|
| `+0xE28` | Name of the running event function (text, e.g. `TU_00_BTL4_WIN`), empty on the field |
| `+0xE58` | Non-zero during an event (2 observed) |
| `+0x61EC` | Current battle object (null outside battle) |
| `+0x6148` | Controlled character; `0x555980` `ChangeLeader(id)` changes it cleanly |

The controlled character's model stays shown during scenes: when needed, the mod gives control
to the story's leader when an event starts, then gives it back when it ends.

## Animation scripts (`data/scripts/ani/dat_us/*.dat`)

Loaded as is in memory; an actor points to one through `actor + 0x4B8 + 0x64` (slot 0).
Header `u32[8]`: `{0x20, 0x20, functionTable, ?, nameTable, functionCount, ?, 0xABCDEF00}`,
script name at `+0x20`. Function i: body at `base + u32 functionTable[i]`, name at
`base + u16 nameTable[i]`. Jumps (`05 …`) are absolute offsets in the file.

Instructions found: `01` end · `02 0B "name"` call · `05` conditional jump · `10 u16` wait ·
`22 chr "CLIP" …` play an animation clip (e.g. `FIELD_ATTACK`, `BTL_ATTACK`) · `24 04 chr "PACKAGE"`
load a package · `27 0A chr n "x.eff"` load effect n · `27 0C chr n …` play effect n (and attach
the collision callback `0x538B00` to it) · `28 1A` field attack of the attached object
(→ `0x540220`) · `2B`/`2C chr u32` set/clear flags (`0x80`, `0x20`, `0x01` = hidden) ·
`32 3A chr u16…` voice · `33 03 chr "6" "n"` pose parameter (exact role not established) ·
`A3 kind value` field flags (control `+0x6153`, combo `+0x6154`).

Handlers: table `0x10F78A8 + 8 × opcode`, filled by the start-up code around `0x8BDA00`
(e.g. `0x27` → `0x5F24E0`, `0xA3` → `0x603C50`). The sub-codes of `0x28` are handled by
`0x5ECCE0` (`0x1A` → `0x540220`, `0x1F` → distance to the target).
`0x501760` starts an animation function (9 arguments); `0x5007E0` only tests whether one is
running.

Clotilde: her `Init` only loads her battle package, weapon and effects 130/129 in battle; on the
field the attack fails with "play_effect(130): not effect data". Altina: `AniFieldAttack` with
no animation; her mecha (`C_NPC079`, actor id 71 attached through `+0x984`) has no script loaded
on the field (`slot+0x64 = 0`). What the mod does about it: see [FIELD-ATTACKS.md](FIELD-ATTACKS.md).

## Data tables in memory (v1.0.0)

The game loads its `.tbl` files into objects whose pointers follow each other in the main
object. The mod adds records to them in memory (McBurn, Duvalie), never on disk.

| Pointer (object) | Table | Content |
|---|---|---|
| `+0x1082E8` | `t_item` | direct index `[+0x28 + id x 4]` (`0x519A10`); `0x64`-byte records: `+0x14` id, `+0x16` character, `+0x24` name, `+0x28` description |
| `+0x1082EC` | `t_magic` | `+0x20` / `+0x24`, `0x50`-byte records (layout in [ENEMY-CHARACTERS.md](ENEMY-CHARACTERS.md)) |
| `+0x108308` | `t_name` | `0x34`-byte records: `+4` name, `+8` model, `+0x10` animation script; the **first** record of an id is the one used |
| `+0x108314` | `t_chrdata` | `0x18`-byte records |
| `+0x108318` | `t_status` + `t_mons` | battle records by name, reach, id → name map |
| `+0x108328` | `t_orb` | `BaseList` at `+0x20` (`0x14` bytes: id, line count, 8 element restrictions, 1 earth to 7 mirage), `OrbLineList` at `+0x28` (id, line, slots, ended by `0xFFFF`) |
| `+0x108330` | `t_linkab` | `0x10`-byte records |
| `+0x108360` | `t_slot` | `0x16`-byte records |

## Per-character data (v1.0.0)

| Offset (object) | Content |
|---|---|
| `+0x183804 + id×0x10` | equipment |
| `+0x1846A4 + id×0x12` | orbment: master quartz + 8 quartz (`9999` = empty) |
| `+0x183B04 + id×8` / `+0x183C84 + id×8` | crafts shown in battle / learned (dynamic arrays) |
| `+0x183E04 + id×8` | arts list, rebuilt by `0x5960E0(id)` (thiscall on `0x533630()` = object `+0x1837E8`) |
| `+0x183F84 + (id×9 + slot)×2` | slot levels (slot 0 = master quartz; the mod's "quartz given" marker) |

Scene instructions (`data/scripts/scena/dat_us`): `65 00 u32` add an item, `66 03 character
quartz position 01` equip a quartz (position = rank along `OrbLineList`, not a slot number),
`66 06` slot level, `5C 00 character craft` learn a craft.

## Animation script loader (v1.0.0)

`0x5009A0` `LoadAniScript(name, flag)`: thiscall on the actor, `ret 8`, prologue
`55 8B EC 83 EC 48`. One copy of the script per actor, in the holder at `actor + 0x4B4`
(data at `+0xB4`); 19 callers, battle included. **Hooked by the mod** (6 bytes moved to a
trampoline) to add link animations to McBurn's and Duvalie's copies after loading.

Before returning it loads the actor's packages (`0x4F95E0`, thiscall, `ret 4`: model, then
`0x4F8460` with category 1, the field packages of the `AnimeClipTable`). **Hooked by the mod**
too, to add ladder clips before that load. `0x4F8460(name, ?, list, category, flag)` builds the
clip symbols as `<package name up to its last '_'>_CLIP_<clip>` (format at `0x8F7560`).

Name table entries are 16-bit offsets into the script: a function can be renamed only within
the script's own strings (unused test function names give the room).
