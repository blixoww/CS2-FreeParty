# CS2 Free Party

**English** · [Français](README.fr.md)

A mod for **The Legend of Heroes: Trails of Cold Steel II** (PC, Steam) that lets you play the
party of your choice, in any chapter and in any battle.

- A window (**F8** in game) to tick up to **7 characters** (4 active + 3 in reserve). You then
  reorder them in the **game's formation menu**, as usual: the mod remembers the order.
- **Presets**: save several formations and load them whenever you want.
- **Priority**: by default **the game** decides (the story can change the party). Switch it to
  **My formation** and your formation is put back as soon as the story changes the party.
  **Back to the game's formation** at any time.
- **Models on the map**: the mod keeps loaded the characters of your formation and those planned
  by the story, so switching character and cutscenes work right away. During a cutscene,
  control goes to the leader the story expects, then comes back to you.
- **Characters ready to fight**: a character added early gets what they lack, **only where the
  slot is empty**: starter weapon and armour, master quartz, 8 starter quartz (those the story
  gives them), crafts, attack range. Characters the story never teaches get their crafts **as
  they level up**. Details: [docs/CHARACTER-SETUP.md](docs/CHARACTER-SETUP.md).
- **Never-playable characters** (Clotilde, Lloyd, Rixia, Altina, Crow) brought up to Rean's
  level, never lowered, with a master quartz chosen for them.
- **McBurn and Duvalie (experimental)**: playable, with their crafts and S-craft, a weapon,
  master quartz, quartz, arts, links, portraits and a field attack. Details:
  [docs/ENEMY-CHARACTERS.md](docs/ENEMY-CHARACTERS.md).
- **Field attacks** for Clotilde, Altina (with her mecha), Crow, McBurn and Duvalie, who have
  none in the game: animation, impact, stun and defeated monster like everyone else.
- **English or French interface** (English by default).
- **Safety**: everything written is validated, automatic repair, a **Repair** button, automatic
  **safe mode** after a crash, a `CS2FreeParty.log` log file (2 MB at most).

No game file is modified: the mod is a DLL placed next to the game's executable, plus a few new
files (McBurn's and Duvalie's portraits) that the uninstaller removes.

## Installation (2 minutes)

1. Download **`CS2FreeParty-Setup.exe`** (it is the only file).
2. Double-click it.
   - If Windows shows "Windows protected your PC": click **More info**, then **Run anyway**.
     The file is not digitally signed, which is normal for a mod.
3. The window finds the game by itself. Pick your language in the menu at the bottom right if
   you want (the mod will use the same one), then click **Install**.
   - If the game is not found, click **Choose the folder…** and point to the
     "Trails of Cold Steel II" folder.
   - If Windows asks for permission (game installed under "Program Files"), click **Yes**.
4. Start the game as usual from Steam, load your save and press **F8**.

In **exclusive full screen** the game may minimize when the mod window opens: pick windowed or
borderless windowed mode in the game options.

### Update / uninstall

Run `CS2FreeParty-Setup.exe` again: **Update** replaces the mod and keeps your formations;
**Uninstall** removes it (it asks whether to keep your saved formations). The game must be
closed. To turn the mod off without uninstalling it: `Enabled=0` in
`bin\Win32\CS2FreeParty.ini`.

After an update, apply your formation again (F8) so that the changes reach the characters
already on the map.

### What the installer does

- It looks for the game in your Steam libraries, in the Windows registry (Steam and GOG), then
  in the usual folders.
- It copies into the game's `bin\Win32`: `xinput9_1_0.dll` (the mod), `CS2FreeParty.ini` (your
  settings, never overwritten) and `CS2FreeParty.pak` (data pack). The pack's images (McBurn's
  and Duvalie's portraits) are unpacked into the game's folders **under new names**: no game
  file is replaced.
- If another mod already uses `xinput9_1_0.dll`, it leaves it alone and tells you.
- If your version of the game is not the tested one, it warns you (the mod then pauses itself).

> A save made while your formation is active contains that party (a valid party for the game).
> A save holding McBurn's or Duvalie's weapons or crafts contains ids that only the mod knows:
> keep an older save if you plan to uninstall.

## The window

| Item | Effect |
|---|---|
| Language menu (top right) | English / Français, applied at once and remembered. |
| Check boxes | Your formation, in the order you tick them (the first 4 are active). |
| Take the party in game | Ticks the members currently in the party. |
| Presets: Load / Save / Delete | Type a name then Save; pick one then Load. |
| Priority: The game / My formation | Who wins when the story changes the party. |
| Apply my formation | Puts your formation in place now. |
| Back to the game's formation | Puts back the party planned by the story (and the priority to the game). |
| Hide this window after "Apply" | Ticked by default: the window hides and the game gets the focus back. |
| Repair (safety) | Puts back the story's party (remembered even after a crash) or puts the current party in order. |

Tip: apply your formation **outside battle with menus closed**. Right after "Apply", wait until
"Loading models…" is gone before opening the formation menu (otherwise the new characters show
up white in it).

## `.ini` options

`bin\Win32\CS2FreeParty.ini` (changed by the window, editable by hand with the game closed):

| Option | Default | Effect |
|---|---|---|
| `Enabled` | `1` | `0` turns the mod fully off. |
| `Language` | `en` | Interface language: `en` or `fr`. |
| `Hotkey` | `F8` | Window key (`F1`…`F12` or a hex code). |
| `Priority` | `Game` | `Mine`: your formation is put back after every story change. |
| `GiveStarterKit` | `1` | Equipment, master quartz, quartz and crafts for empty slots. |
| `CopyReanStats` | `1` | Never-playable characters brought up to Rean's level. |
| `PreloadAll` | `0` | `1` keeps **all** characters loaded on every map (heavy: lag, white textures). |
| `HideAfterApply` | `1` | Hide the window after "Apply". |
| `GameDebugLog` | `0` | Diagnostics: copies the game's own messages into the log (can lag). |

`[Preset.Name]`: your saved formations. `[Kits]`: custom starter kits (ids from
`t_item.tbl`). `[State]`: the mod's internal memory, do not edit.

## Safety and troubleshooting

- **Safe mode**: if the game did not close normally, at the next start the priority is forced to
  "The game" and nothing is applied automatically (`[SAFE MODE]`). It ends as soon as you choose
  "My formation" yourself or use "Repair".
- **Automatic repair**: while your formation is in place, the mod checks that it stays
  consistent (known characters, no duplicate, 7 at most, reserve = members 5 to 7).
- **Special story mode**: some sequences use an alternative party; the mod writes nothing then.
- **Game version**: if the mod does not recognize the executable, it turns itself off.
- **Log**: `bin\Win32\CS2FreeParty.log` (mod actions, party changes, address of a crash). Older
  lines and the previous session go to `CS2FreeParty.old.log`. Attach both to a bug report.

## Characters

- **Class VII**: Rean, Alisa, Elliot, Laura, Machias, Emma, Jusis, Fie, Gaius, Millium.
- **Guests**: Sara, Angelica, Towa, Sharon, Claire, Toval, Elise, Alfin.
- **Experimental**: Clotilde, Lloyd, Rixia, Altina, Crow. Made for battles; on the field the
  game does not plan for them to be controlled. Getting Altina's mecha to show up, stay in
  place, face the right way and actually swing its arm on the field was a real pain in the ass.
- **Enemies (experimental)**: McBurn, Duvalie. Bosses in CS2: the mod builds everything they
  lack in memory. The newest and least tested part of the mod.

## Documentation

| Document | Content |
|---|---|
| [CHARACTER-SETUP.md](docs/CHARACTER-SETUP.md) | Equipment, quartz, crafts and links given by the mod |
| [ENEMY-CHARACTERS.md](docs/ENEMY-CHARACTERS.md) | McBurn and Duvalie: what was missing and how it is built |
| [FIELD-ATTACKS.md](docs/FIELD-ATTACKS.md) | How the field attacks were rebuilt (dead ends included) |
| [NOTES-RE.md](docs/NOTES-RE.md) | Technical notes and addresses of the executable |
| [CODE-LAYOUT.md](docs/CODE-LAYOUT.md) | Where each part of the code lives, tests |

## Building

Requirement: [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (`ucrt-x86_64` variant)
unpacked into `tools\llvm-mingw` (ignored by git).

```
build.bat
```

Produces `dist\CS2FreeParty-Setup.exe`: the installer, which contains the mod
(`build\xinput9_1_0.dll`, 32-bit), the default `.ini` and, when present, the data pack
`assets\CS2FreeParty.pak`. The pack holds images derived from Falcom's games: it is never in
the repository. It is built once with `CS2FreeParty-Setup.exe /makepack "<game>" "<out.pak>"`
on a machine that also has Trails into Reverie.

Before building, `build.bat` compiles and runs `tests\tests.cpp`, without running the game: party
rules, map events (scenes, interactions, horseback), crafts by level, character data, `.ini`
and data pack (and, with `CS2_GAME_DIR` set to the game folder, the animation script
rewrites). If one check fails, nothing is built.

Custom icon (optional, never versioned): `assets\custom.ico`.

Installer options: `/install "<game folder>"`, `/uninstall "<game folder>" [/all]`,
`/detect <file>`, `/lang en|fr`, `/makepack`. Exit codes: 0 OK, 1 failure, 2 access denied,
3 another mod's DLL is present.

## How it works

The game loads `XINPUT9_1_0.dll` from its own folder before the Windows one: the mod's DLL
forwards the XInput calls to the real system DLL and starts the mod. Every read and write of the
game's memory happens on the game's main thread, never in parallel. Game data (tables, animation
scripts) is only changed **in memory**.

Supported version: Steam `ed8_2_PC_US.exe`, md5 `a970b1eeabfde716156db0dab17d7ef3`.
