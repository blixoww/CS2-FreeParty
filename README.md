# CS2 Free Party

**English** · [Français](README.fr.md)

A mod for **The Legend of Heroes: Trails of Cold Steel II** (PC, Steam) that lets you play the
party of your choice, in any chapter and in any battle.

- A window (**F8** in game) to tick up to **7 characters** (4 active + 3 in reserve).
- You then reorder them in the **game's formation menu**, as usual. The mod remembers the order.
- **Presets**: save several formations and load them whenever you want.
- **Priority**: by default **the game** decides (the story can change the party).
  Switch the priority to **My formation** and your formation is put back automatically as soon
  as the story changes the party. Can be changed on the fly, without restarting the game.
- **Back to the game's formation** at any time.
- **Models on the map**: the game only creates 3D models for the party, when the map loads. The
  mod also keeps loaded the characters planned by the story (scenes always find them) and those
  of your formation (switching character on the field works right away, without changing area).
  Models that are no longer needed are released when you apply another formation, to avoid lag.
- **Controlled character**: if the one you control is no longer among the 4 active members,
  control goes to the first one of your formation (otherwise the character switch key stops
  working).
- **Scenes**: during a cutscene, if you control a character the story does not expect, control
  goes to the leader planned by the story (only the right characters are shown), then comes back
  to you when the scene ends.
- **Starter equipment**: a character that was **never equipped** (no weapon, no master quartz)
  gets a basic kit (their CS2 starting weapon, Reinforced Vest, Reinforced Boots and their master
  quartz). A character already equipped **keeps their build**, except an **empty master quartz
  slot**, which gets their master quartz. Same for **crafts**: a character with no craft at all
  gets their basic crafts and S-craft.
- **Attack range**: the game only sets a character's range when they join the story; the mod
  fixes it for those added early (otherwise they hit nothing).
- **Never-playable characters** (Clotilde, Altina…): brought up to Rean's level (level, EXP,
  stats) if they are below it, never lowered.
- **Field attacks** for Clotilde, Altina (with her mecha) and Crow, who have none in the game:
  animation, impact, stun and defeated monster just like the other characters.
- **English or French interface**: a drop-down menu in the F8 window and in the installer
  (English by default).
- **Safety**: everything written is validated, automatic repair if the party becomes
  inconsistent, a **Repair** button, automatic **safe mode** after a crash, a
  `CS2FreeParty.log` log file that cleans itself up (2 MB at most).

No game file is modified: the mod is a DLL placed next to the game's executable.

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

You can delete `CS2FreeParty-Setup.exe` after installing, or keep it to uninstall.

In **exclusive full screen** the game may minimize when the mod window opens: pick windowed or
borderless windowed mode in the game options.

### Update / uninstall

Run `CS2FreeParty-Setup.exe` again:
- **Update** replaces the mod and keeps your formations;
- **Uninstall** removes the mod (it asks whether to keep your saved formations).

The game must be closed; the installer reminds you if it is running. To turn the mod off
without uninstalling it: `Enabled=0` in `bin\Win32\CS2FreeParty.ini`.

### What the installer does

- It looks for the game in your Steam libraries (on every drive), in the Windows registry
  (Steam and GOG), then in the usual folders.
- It copies two files into the game's `bin\Win32`: `xinput9_1_0.dll` (the mod) and
  `CS2FreeParty.ini` (your settings, never overwritten; only the chosen language is updated in
  it). No game file is modified.
- If another mod already uses `xinput9_1_0.dll`, it leaves it alone and tells you.
- If your version of the game is not the tested one, it warns you (the mod then pauses itself,
  with no risk).

> A save made while your formation is active contains that party (it is a valid party for the
> game). Without the mod, the story will replace it at the next scripted party change.

## The window

| Item | Effect |
|---|---|
| Language menu (top right) | English / Français, applied at once and remembered. |
| Check boxes | Your formation, in the order you tick them (the first 4 are active). |
| Take the party in game | Ticks the members currently in the party. |
| Presets: Load / Save / Delete | Type a name then Save; pick one then Load. |
| Priority: The game / My formation | Who wins when the story changes the party. Choosing "My formation" applies it at once; "The game" puts the game's one back. |
| Apply my formation | Puts your formation in place now. |
| Back to the game's formation | Puts back the party planned by the story (and the priority to the game). |
| Hide this window after "Apply" | Ticked by default: the window hides and the game gets the focus back. |
| Repair (safety) | Puts back the story's party (remembered even after a crash) or, failing that, puts the current party in order. Priority to the game. |

Tip: apply your formation **outside battle with menus closed**, then open the game's formation
menu to choose who is active. Right after "Apply", the window shows "Loading models…" for a few
seconds: wait until it is gone before opening the formation menu (otherwise the new characters
show up white in it).

## `.ini` options

`bin\Win32\CS2FreeParty.ini` (changed by the window, editable by hand with the game closed):

| Option | Default | Effect |
|---|---|---|
| `Enabled` | `1` | `0` turns the mod fully off. |
| `Language` | `en` | Interface language: `en` or `fr` (also set from the window). |
| `Hotkey` | `F8` | Window key (`F1`…`F12` or a hex code). |
| `Priority` | `Game` | `Mine`: your formation is put back after every story change. |
| `GiveStarterKit` | `1` | Starter kit and crafts for characters that were never equipped. |
| `CopyReanStats` | `1` | Never-playable characters brought up to Rean's level. |
| `PreloadAll` | `0` | `1` keeps **all** characters loaded on every map (heavy: lag, white textures). |
| `HideAfterApply` | `1` | Hide the window after "Apply". |
| `GameDebugLog` | `0` | Diagnostics: copies the game's own messages into the log (can lag). |

`[Preset.Name]`: your saved formations. `[Kits]`: custom starter kits (ids from
`t_item.tbl`). `[State]`: the mod's internal memory (the story's party), do not edit.

## Safety and troubleshooting

- **Safe mode**: if the game did not close normally, at the next start the priority is forced to
  "The game" and nothing is applied automatically (shown as `[SAFE MODE]`). Safe mode ends as
  soon as you choose "My formation" yourself or use "Repair".
- **Automatic repair**: while your formation is in place, the mod checks that it stays
  consistent (known characters, no duplicate, 7 at most, reserve = members 5 to 7) and repairs
  it otherwise.
- **Special story mode**: some sequences use an alternative party; the mod writes nothing
  during them.
- **Game version**: at startup, the mod checks the executable. If it does not recognize the
  version, it turns itself off (nothing is written) and says so in the window.
- **Log**: `bin\Win32\CS2FreeParty.log` (mod actions, party changes, and the address of a crash
  if any). It never grows past 2 MB: older lines, and the previous session's log, go to
  `CS2FreeParty.old.log`. Attach both if you report a problem.

## Characters

- **Class VII**: Rean, Alisa, Elliot, Laura, Machias, Emma, Jusis, Fie, Gaius, Millium.
- **Guests**: Sara, Angelica, Towa, Sharon, Claire, Toval, Elise, Alfin.
- **Experimental**: Clotilde, Lloyd, Rixia, Altina, Crow. The game gives them no master quartz:
  the mod gives Clotilde Magius and Altina Criminal (arts), Crow Force (CP, like Rean), Lloyd
  Chevalier and Rixia Calamity.
  On the field, the game does not plan for them to be controlled; the mod gives three of them a
  field attack:
  - **Clotilde**: her attack (the three electric orbs), which stuns like everyone else's;
  - **Altina**: her mecha appears behind her, facing the enemy, and strikes. Getting that
    mecha to show up, stay in place, face the right way and actually swing its arm on the
    field was a real pain in the ass;
  - **Crow**: his battle attack played on the field.

  For Altina and Crow, the mod also reproduces the **impact** the way the game does: depending
  on the level gap, the monster is stunned, simply hit or defeated (with its rewards), with the
  game's spark, camera shake, vibration and sound.

  To do so, the mod rewrites **in memory** (never on disk) a few functions of their animation
  script, based on the game's files. The detailed story (dead ends included) is in
  [docs/FIELD-ATTACKS.md](docs/FIELD-ATTACKS.md).

Starter kits can be customized in the `[Kits]` section of the `.ini` (item ids from
`t_item.tbl`).

## Building

Requirement: [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (`ucrt-x86_64` variant)
unpacked into `tools\llvm-mingw` (ignored by git).

```
build.bat
```

Produces `dist\CS2FreeParty-Setup.exe`: the installer, which contains the mod
(`build\xinput9_1_0.dll`, 32-bit) and the default `.ini`. It is the only file to distribute.

Custom icon (optional, never versioned): put an `assets\custom.ico`; the installer then uses it,
with an azure theme, instead of the project's emblem (`assets/make_logo.py`).

Installer command-line options (elevated retry, tests):
`/install "<game folder>"`, `/uninstall "<game folder>" [/all]`, `/detect <file>` (writes the
detected folder), `/lang en|fr` (installer language, also written to the `.ini`). Exit codes:
0 OK, 1 failure, 2 access denied, 3 another mod's DLL is present.

## How it works

The game loads `XINPUT9_1_0.dll` from its own folder before the Windows one: the mod's DLL
forwards the XInput calls to the real system DLL and starts the mod. Every read and write of the
game's memory happens on the game's main thread (through its window), never in parallel.
Technical details and addresses: [docs/NOTES-RE.md](docs/NOTES-RE.md).
How the field attacks of Clotilde, Altina and Crow were rebuilt (dead ends, engine mechanics,
reproducing the impact): [docs/FIELD-ATTACKS.md](docs/FIELD-ATTACKS.md).

Supported version: Steam `ed8_2_PC_US.exe`, md5 `a970b1eeabfde716156db0dab17d7ef3`.
