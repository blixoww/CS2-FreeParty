# Code layout

[Version française](ORGANISATION-DU-CODE.md)

Where each part of the mod lives, for anyone who wants to read or change it. Every read and
write of the game's memory happens on the game's main thread (`core.cpp`).

## The mod (`src/`, `xinput9_1_0.dll`)

| File | Role |
|---|---|
| `dllmain.cpp` | Entry point: forwards XInput to the system DLL and starts the mod |
| `core.cpp` / `core.h` | Main loop on the game's thread (`Tick`, every 100 ms), split into named steps; link with the window |
| `ui.cpp` | The F8 window (its own thread, only posts requests) |
| `config.cpp` | `CS2FreeParty.ini` |
| `rules.cpp` / `rules.h` | Decisions that do not touch the game: valid party, kind of map event, crafts by level. Tested |
| `characters.h` | Characters (`kChars`), one sheet per enemy made playable (`kEnemies`: script, donor, weapon, crafts, links, portraits), starter quartz |
| `addresses.h` | Every game function the mod calls or hooks, with its first bytes (checked at start-up) |
| `patch.cpp` / `patch.h` | Patching the game's code: hooks, checks of the original bytes |
| `hook.cpp` | The hooks: actor sync (`0x553830`), script loader (`0x5009A0`), animation packages (`0x4F95E0`), game debug log; leader change, actor release |
| `game.h` | Access to the game's data, for the rest of the mod |
| `game_internal.h` | Game object and data layout, shared by the four files below |
| `game.cpp` | Version check, party, field, actors |
| `equipment.cpp` | What the mod gives: kit, master quartz, weapon, quartz, crafts, stats ([CHARACTER-SETUP.md](CHARACTER-SETUP.md)) |
| `tables.cpp` | Records added to the game's tables for McBurn and Duvalie ([ENEMY-CHARACTERS.md](ENEMY-CHARACTERS.md)) |
| `fieldcombat.cpp` | Field hits the game's collision misses ([FIELD-ATTACKS.md](FIELD-ATTACKS.md)) |
| `anipatch.h` | In-memory rewrite of animation scripts, for the rest of the mod |
| `anifile.cpp` / `anifile.h` | Script format: functions, names, reading from disk, redirecting a function |
| `fieldattack.cpp` | Field attacks (Clotilde, Altina and her mecha, Crow, McBurn, Duvalie) |
| `links.cpp` | Link animations of McBurn and Duvalie |
| `climb.cpp` | Ladder clips for the playable characters that have none (Altina, Crow, McBurn, Duvalie) |
| `log.cpp` | `CS2FreeParty.log` |

## The installer (`installer/`, `CS2FreeParty-Setup.exe`)

| File | Role |
|---|---|
| `installer.cpp` | Window, install, update, uninstall |
| `pack.cpp` | Data pack `CS2FreeParty.pak` (LZMS) |
| `portraits.cpp` | `/makepack`: portraits made from Trails into Reverie (characters from `kEnemies`) |

## Tests (`tests/tests.cpp`)

`build.bat` compiles and runs them before anything else: if one check fails, nothing is built.
They cover the party rules, map events (scenes, interactions, horseback), crafts by level,
character data, the `.ini` and the data pack. With `CS2_GAME_DIR` set to the game's folder, they
also rewrite copies of the game's own animation scripts (field attacks of the 5 characters,
links of McBurn and Duvalie, ladder clips) and check the result; without it, those two are skipped.

## Adding a game function

1. Its address and first bytes in `addresses.h` (`kCode`): the version check covers it.
2. Call it through its name (`addr::k...`), on the main thread.
3. A hook goes through `patch::InstallHook`, which checks the bytes before writing.
