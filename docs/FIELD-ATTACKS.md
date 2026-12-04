# Field attacks of the "experimental" characters

**English** · [Français](ATTAQUES-DE-TERRAIN.md)

This document tells how the mod gives a field attack (the strike you land while walking
around, before a battle) to characters who have none in the game: **Clotilde**, **Altina** and
**Crow** (and, since v1.0.0, **McBurn** and **Duvalie**, see the end of section 5). It also covers the dead ends, the false leads, and how I ended up **reproducing
engine behaviors** instead of getting them "for free".

Addresses are those of `ed8_2_PC_US.exe` (Steam version, md5
`a970b1eeabfde716156db0dab17d7ef3`, no ASLR). The rest of the mod's addresses are in
[NOTES-RE.md](NOTES-RE.md).

---

## Contents

1. [The starting problem](#1-the-starting-problem)
2. [How a field attack works in the engine](#2-how-a-field-attack-works-in-the-engine)
3. [Step 1 - Playing an animation (Clotilde)](#3-step-1---playing-an-animation-clotilde)
4. [Step 2 - Altina's mecha](#4-step-2---altinas-mecha)
5. [Step 3 - Crow, who has nothing at all](#5-step-3---crow-who-has-nothing-at-all)
6. [Step 4 - The strike that hits nothing](#6-step-4---the-strike-that-hits-nothing)
7. [Step 5 - Reproducing the engine's decision](#7-step-5---reproducing-the-engines-decision)
8. [Step 6 - The "feel": effects, shake, sound](#8-step-6---the-feel-effects-shake-sound)
9. [What is still approximate](#9-what-is-still-approximate)
10. [Methods and tools that helped](#10-methods-and-tools-that-helped)
11. [Lessons](#11-lessons)
12. [Address table](#12-address-table)

---

## 1. The starting problem

The mod lets you play any character in any chapter. The "experimental" characters
(Clotilde 19, Lloyd 20, Rixia 21, Altina 22, Crow 23) are not meant to be controlled on the
field in Cold Steel II. Once at the controls:

- in **battle**, all is fine: their animations and attacks exist;
- on the **field**, pressing "attack" did **nothing**: no animation, no strike.

My goal: make them attack on the field **like the others**, meaning a believable animation,
a real impact on the monster (stun → battle with an advantage) and the same visual and sound
feedback.

The mod's permanent constraint: **never modify the game's files**. Everything happens in
memory, on the game's main thread (subclassed window, `WM_TIMER` every 100 ms).

---

## 2. How a field attack works in the engine

This is what took me the longest to understand, and most of the document follows from it.
Here is the full picture, as I rebuilt it.

### 2.1 The trigger (C++)

In the field update (`0x548970`), when the player presses attack:

1. the engine checks that the character has **a weapon equipped** (`0x592260(id, 0) != 9999`);
2. it records the request in `field+0x6157` (1 = `AniFieldAttack`, 2 = `AniFieldAttack2`, the
   second strike of a combo, allowed by `field+0x6154`);
3. it calls **`0x556C40`**, which:
   - puts the character in actor state `0x66` ("attack") through `0x501590`;
   - starts the character's **`AniFieldAttack`** script function through `PlayAniFunction`
     (`0x501760`);
   - **picks a target**: the nearest monster **in front of** the character, less than 2 units
     away in height and within the **reach** read from a per-character table
     (`[game+0x108318]`, `0x28`-byte records, float at `+8`);
   - turns the character towards that target and stores it in **`field+0x615C`**.

**Key point, found late:** `0x556C40` **does not strike** the target. It picks it and turns the
character, nothing more.

### 2.2 The animation script

`AniFieldAttack` is a function of the character's animation script
(`data/scripts/ani/dat_us/<model>.dat`). Clotilde's (`npc016`) roughly does:

```
02 0B "ShowEquip"                     ; sub-function: draw the weapon
22 FE FF "FIELD_ATTACK" …            ; play the FIELD_ATTACK animation clip (DF1 package)
62 FE FF 1.2f                         ; speed
33 03 FE FF "6" "0"                   ; (pose / animation parameter)
27 0C FE FF 82 … FE FF 83 …          ; PLAY THE EFFECT of slot 0x82
32 3A FE FF <voice> <voice>           ; random voice
10 F4 01                              ; wait 500 ms
A3 01 01   A3 00 01                   ; reopen the combo, give control back
10 42 00   23 FE FF …   01            ; end
```

### 2.3 The impact: the EFFECT is what strikes

This is the finding that unlocked everything (section 6). The `27 0C` instruction ("play an
effect", handler `0x5F24E0`) creates the effect, then attaches a **collision callback** to it:

```
005f2d33  mov dword ptr [eax + 0x104], 0x538b00
```

Every frame, the engine calls **`0x538B00`** with the effect. If the effect has a collision
area (internal fields of the effect: `+0x1C & 0x100`, `[+0x3EC]+0x34 & 2`, a non-zero scale
`[+0x3EC]+0x64`), it goes through the monsters it overlaps and **decides the outcome**:
stunned, simple hit, defeated…

So Clotilde's three purple orbs hit the monster **as an effect**, about 1 second after the
attack starts. That is also why a single attack from Clotilde can kill a weak monster: the
effect overlaps it for several frames, the first pass stuns it and the next one finishes it.

### 2.4 The monster's state

Monsters are actors with `+0x3C8 == 2`. Their state is the word at `+0x998` (with a "pending"
state at `+0x99A`, applied first by `0x501590`). Observed states:

| State | Meaning |
|---|---|
| 0, 1, 2 | idle / moving |
| 3, 5, 9, 0xB | alert / chasing |
| **6** | **stunned** (duration at `+0x9A8`) |
| 7 | hit (takes it, not stunned) |
| 8 | "short" stun (hit from behind) |

The state 7 handler plays the monster's `AniDamage` function (`0x4F6D30`).

---

## 3. Step 1 - Playing an animation (Clotilde)

### Finding

Clotilde has no `AniFieldAttack` function usable on the field, and her battle animation package
(`C_NPC016_BT1`) is not loaded there.

### What I tried

1. **Calling `0x5007E0`**, thinking it started an animation: wrong, that function only
   **asks** whether an animation is running. Nothing happened.
2. **`PlayAniFunction` (`0x501760`)**, the real starter (thiscall, 9 arguments, `ret 0x24`,
   slot < 4): works.
3. Running the battle loading sequence on the field: game error
   **"effect 130: not effect data"**. The attack's effect (slot `0x82` = 130) was not loaded
   when the animation asked for it.

### Chosen solution: rewriting the script in memory

The animation script is loaded **as is** in memory. Its header
(`{0x20, 0x20, functionTable, ?, nameTable, count, ?, 0xABCDEF00}`) gives a function table in
which every entry is an **offset** from the start of the script.

Redirection technique (`src/anifile.cpp`, `Redirect`):

- build a new function body in `VirtualAlloc` memory;
- write `newAddress − base` in the table (32-bit arithmetic wraps around, so it works even if
  the memory is "before" the script);
- recognize an already patched script: the entry is above `0x200000` (no script is that big).

For Clotilde: `Ani_BT1_Load` is rewritten to load **the effects first**, then the "battle" block
of her `Init`, in **slot 3** (so as not to overwrite the animation running in slot 0).

### Difficulties

- **Retry loop**: the script is not always loaded when the character becomes controlled. I added
  a retry every second, but the first criterion ("slot 0's script pointer is null") triggered
  reloads in a loop that **reset Altina**. The right criterion is the actor's **script holder**
  (`+0x4B4`, data at `+0xB4`), not the slot.

**Result: Clotilde attacks, and stuns (her effect `atk027` has a collision area).**

---

## 4. Step 2 - Altina's mecha

This is the longest part. In battle, Altina's attack is a punch from her mecha (Claíomh Solais,
model `C_NPC079`, actor no. 71 / `0x47`, attached to Altina through `+0x984`). On the field:
**visual effect and voice, but no mecha**.

### 4.1 The mecha does not really exist on the field

The mecha's actor is created on the field as an **empty shell**: no animation script. I had to:

- load its script (`LoadAniScript`, `0x5009A0`, `"npc079"`);
- load its battle package through its `Ani_BT1_Load`, in slot 3;
- with at most 5 attempts, only once per mecha (`PrepareMecha`).

### 4.2 Making it appear: a series of failures

| Attempt | Result |
|---|---|
| Instruction `28 1A` (the engine's field attack with an attached actor) | **Altina frozen**: the mecha's `AniFieldAttack` function starts with a condition that is false on the field |
| Clearing the hiding flags (`+0x3D4`) | nothing visible |
| Opacity, scene pointer `+0x314` | nothing |
| `ShowActor` (`0x4FDDE0`, the game's routine that also shows the model's nodes) | nothing |
| **Copying the appearance sequence of her victory pose** (`AniBtlWin` of `npc070`, from `28 24 51 47` to `28 3C 47 00 FD FF int int`) | **the mecha finally appears** |

A useful remark made while playing during this phase: pressing **sprint** with Altina made the
mecha's appearance effect and sound happen **somewhere else**. That confirmed the mecha did
exist, but was placed anywhere.

### 4.3 Keeping it in the right place

The copied sequence contained a `2E 47 00 …` instruction that puts the mecha at a **fixed
position** (0, 0, −1): it appeared only once, then never again in the right place. I **removed**
it from the copy, and the mod itself places the mecha **one step behind Altina** while it is
hidden.

I measured in game (recording Altina's walk): the `rotation.y` angle (radians) gives the
forward direction `(sin y, 0, cos y)`. So the "behind" formula was right.

### 4.4 The regressions

In one version, I tried to do everything in Altina's script: appearance, the mecha's strike
(`AniBtlAttack_Sub`) **synchronously**, waiting, hiding. Result:

- the mecha no longer disappeared;
- its arm stopped in the middle of the strike;
- Altina **ran on the spot**.

A long, blocking script function on the field breaks the movement logic.
**Solution:** a short script for Altina, and the mecha **driven in parallel by the mod**
(`TickMecha`):

- when one of Altina's attacks starts, the mod puts the mecha back in place and starts its
  `AniBtlAttack` in its own slot;
- it is hidden 1.1 s later (flags `0x80 | 0x20`), or as soon as Altina moves away once the
  attack is over (see 4.6).

### 4.5 Orientation

The mecha was sometimes askew and, above all, **did not turn** with Altina's facing. Two causes:

1. **The wrong field.** The facing the model is drawn with is at **`+0xD0C`** (and `+0xD2C`),
   not only `+0xEC`. I only understood it by reading **`0x540220`**, the engine's real "attached
   actor" attack (the one behind `28 1A`), which writes all three fields.
2. **The wrong moment.** Altina turns towards the enemy **right before** striking. So the mecha
   is placed again at the very moment it appears, and turned towards the target picked by the
   engine (`field+0x615C`) when there is one, as in `0x540220`.

### 4.6 Repeated attacks, sprint and an unloaded package

Three problems showed up while playing, once everything else was in place:

- **The mecha frozen after switching characters.** After switching to another character and
  back to Altina, the mecha appeared but no longer moved. The log still showed its strike being
  started: the game had **unloaded its battle package**, so its strike had no clip to play. The
  mod only prepared it once per mecha; it now prepares it **every time Altina becomes the
  controlled character again**.
- **The mecha "further away" when spamming the attack.** My first detection of a new attack
  looked at Altina's current function (slot 0 `+0x74`), with a 0.4 s delay so as not to cut the
  first strike. But an attack restarted while it is running **stays in the same function**, it
  just starts over: nothing was seen, and the mecha showed up again where Altina stood at the
  previous strike, without striking. The detection now follows the **script position** (slot 0
  `+0x68`, deduced from the instruction handlers' code) during the attack state `0x66`: if it
  goes back, that is a restart. The log confirmed it: one mecha strike per attack, no duplicate.
- **Altina "running on thin air".** Her attack is based on Clotilde's, which plays the
  `FIELD_ATTACK` clip, which Altina does not have (same problem as Crow, section 5). The engine
  does stop the movement, but with no new clip she kept her animation: standing still it did not
  show, while sprinting she ran on the spot. She now plays her battle clip `BTL_ATTACK`. The
  mecha also disappears as soon as she moves more than 2.5 units away once the attack is over,
  so it does not stand in her way.

---

## 5. Step 3 - Crow, who has nothing at all

Crow (`npc018`) has **no** `AniFieldAttack` function, and no `FIELD_ATTACK` clip.

- **No function.** The game looks functions up **by name, linearly**. An unused test function,
  `AniBtl_AttackTest`, is **renamed in place** to `AniFieldAttack` (same name length or
  shorter), then redirected to a new body.
- **No animation, attempt 1.** Reusing the `33 03 FE FF …` of his battle attack: the effect
  shows, but no animation.
- **No animation, attempt 2.** Using the `"6" "2"` form of the other characters: still nothing.
- **Real cause.** The clip is played by **`22 FE FF "FIELD_ATTACK"`**, not by `33 03`. Crow has
  no `FIELD_ATTACK` clip, but he has `BTL_ATTACK` in his battle package. I replace the clip's
  name: **the animation shows up.**
- `Ani_BT1_Load` = the "battle" block of his `Init` (weapon `C_EQU528`, BT1 package, effects).

**McBurn and Duvalie** (`npc071`, `npc073`, see [ENEMY-CHARACTERS.md](ENEMY-CHARACTERS.md)) are
in the same situation as Crow, and get the same treatment (`PatchBattleAttack` in
`src/fieldattack.cpp`): their battle attack played on the field, in place of an unused test
function. One difference: their attack plays effects that their `Init` only loads in battle, so
the `27 0A FE FF` effect loads of their `Init` are put in front of the body; without them the
strike had no visual effect.

---

## 6. Step 4 - The strike that hits nothing

At this point, Altina's and Crow's animations were right, but in game the verdict was simple:
**"it's as if I were hitting thin air"**. No stun, so no advantage in battle. Clotilde, on the
other hand, did stun.

### False leads

1. **`FieldMonsterData`** (index stored at `+0xA00` by `LoadAniScript`): unrelated, Rean does
   not have one either.
2. **The reach.** `0x556C40` reads a per-character reach. Hypothesis: Altina and Crow have no
   record, hence a reach of 0. I prepared the mod to clone one for them, but the log showed that
   they **already had one** (Altina 4.0, Crow 1.5) and that the engine **did pick a target**.
   That wasn't it. (The cloning stays in the code as a safety net.)
3. **The `A3` flags** of the script: they handle control (`field+0x6153`) and the combo
   (`+0x6154`), not the impact.
4. **The player's `0x66` state**: nothing on the monster side tests it.

### The measurement that settled it

Unable to find it by reading the code alone, I made a **live recording** (reading the game's
memory every 30 ms) to compare a strike from Clotilde and a strike from Altina. It logged the
state and flags of every monster, plus a few bytes of the field:

```
 1.74  P19 state 0x66                ← Clotilde attacks, target = monster 2005
 2.78  M2005 state 0x6               ← 1 s later: stunned
 3.09  M2005 flags 0x40004 → 0x400a6
…
14.06  P22 state 0x66                ← Altina attacks, target = monster 2007
14.12  M2007 state 0x9               ← it reacts, but never reaches state 6
```

The target was the right one. What was missing was the **next** step. Looking for what can
write state 6 on a monster, I found **only one** place: `0x538B00`. I also found **only one**
reference to that function, in the `27 0C` handler: the **effect**'s collision callback
(section 2.3).

### Why their effects do not hit

Their attack effects (`atk044`, `atk014`) do not pass `0x538B00`'s collision test. The exact
cause is **not resolved**: Rean's effect (`atk000`) also comes from battle and works on the
field. So it comes down to internal properties of each `.eff` file, which the mod does not
modify (rule: do not touch the game's files).

### Why not call `0x538B00` with a fake effect

It was tempting: it does everything (outcome, effects, sound, rewards). But it reads many fields
of the effect (previous positions `+0x21C…`, scenery objects `field+0xA98`) and makes **virtual
calls** on it. A fake object would most likely have crashed the game.
**So I decided to reproduce its logic.**

---

## 7. Step 5 - Reproducing the engine's decision

My first version: always stun the target 0.45 s after the strike starts. It "worked", but while
playing I noticed the real game is subtler:

> "sometimes hitting it does not stun it because the level gap is too small. On the other
> hand, sometimes one or two hits are enough to kill the monster."

So I read the logic of `0x538B00` again and reproduced it in `game::HitFieldMonster`:

```
weak    = 0x500630(monster, player, 0)  ; level gap ≥ 10 (≥ 5 with some equipment)
special = 0x5005F0(monster)
boss    = the monster's FieldMonsterData is of type 2

if weak and not special and not boss:
    if already stunned (and not flag 0x20000000) → DEFEATED
        (0x6079E0(m, 0xA2), 0x504220(m, 0xFF, 0), 0x54D780(field, player, m) = rewards)
    else → state 6, 3.0 s
otherwise, if the monster is neither in 6 nor in 8:
    state 7 (simple hit), duration = reach record
    if not special and not boss:
        hit from behind → state 8, 1.5 s
        else chance: sub-record (reach + 0x10 + 12 × combo step)
              byte +8 = kind (1 → state 6, 2 → state 8), byte +9 = percentage
```

Applied exactly like the engine: `[m+0x99A] = state`, `0x501590(state, 1)`,
`[m+0x9A8] = duration`.

On the mod side (`core.cpp`): when the character switches to state `0x66`, I remember the target
`field+0x615C`. The strike is applied **0.45 s** later if the monster is still on the map
(pointer validated again through the actor list), awake and within reach (reach + the monster's
radius + 1). Only for Altina and Crow: Clotilde keeps the native mechanism.

### Difficulties

- **The engine's filters.** `0x538B00` ignores monsters whose flags contain `0xA3`. But a
  stunned monster gets `0xA2` about 0.3 s later. With Clotilde, the "second impact that kills"
  happens **before** that, thanks to the effect's successive frames. With a single strike, that
  is not possible. So the mod accepts a monster **already in state 6** despite those flags: it
  takes **two strikes** to finish off a weak monster, like Rean's combo.
- **The "from behind" direction.** The engine compares a dot product with the cosine of −π/2
  (≈ 0). I had to identify `0x81619C` as `cos` (`_libm_sse2_cos_precise`) and not `sin`. The
  exact direction of the compared vector remains a **deduction** (see section 9).

---

## 8. Step 6 - The "feel": effects, shake, sound

Even with the right outcome, it still felt "fake". The engine indeed adds several kinds of
feedback at the moment of impact, all reproduced with **its own functions**:

| Feedback | Call | Detail |
|---|---|---|
| Impact spark | `0x5283E0` (13 arguments, `ret 0x34`) on the manager `0x533600()` | global effect `game+0x1057B8`, scale 0.3, on the monster's side facing the attacker (radius × 0.5, height × 0.5), random offset ±0.1 |
| Stun effect | same | global effect `game+0x1057C8` (states 6 and 8) |
| "Defeated" effect | same | global effect `game+0x1057BC`, scale 1, on the model's node (`[m+0x96C]+0x40`), argument 12 = `0x100` |
| Camera shake | `0x4DB220` on `0x5335F0()` (5 floats, `ret 0x14`, the 4th unused) | (0.05; 0.05; 0.05; 0.1 s) for a hit, (0.1; 0.2; 0.1; 0.2 s) for stunned/defeated |
| Vibration | `0x5828C0(kind, 0)` on the game object | 1 = hit, 3 = stun |
| Sound | `0x57C9D0` (PlaySE, 10 arguments, `ret 0x28`) | `0x36CB` |

To rebuild these calls, I had to **count the `push`es** by hand to recover the order of the
arguments and the local variables (`[esp+0x88]` = `game[0x1057B8]`, etc.). Stack offsets change
with every `push`, so I recomputed each argument from the value of `esp` at the start of the
sequence.

---

## 9. What is still approximate

- **The element choice** (`0x51CC30` on `monster+0x3B4`, compared with the bytes of the player's
  record) is not reproduced. I keep the default value (5), which matches the common case.
- **The "from behind" direction** (state 8) is deduced, not measured. If monsters get stunned
  when you hit them **from the front**, the condition in `HitFieldMonster` just has to be
  inverted.
- **The 0.45 s delay** is tuned by eye on the mecha's strike and Crow's animation. The engine,
  for its part, strikes when the effect overlaps the monster.
- **A single impact per attack** (instead of several collision frames): a weak monster sometimes
  needs two strikes instead of one.
- **The exact cause** of the collision refusal for Altina's and Crow's effects is not known.
- The exact position of the spark (the engine adds a vertical adjustment) is simplified.

---

## 10. Methods and tools that helped

- **Full disassembly** of the executable (capstone), saved once, then queried by Python scripts:
  - cross-references to strings (`"AniFieldAttack"`, `"AniDamage"`…);
  - searching for every writer of a field (`+0x998`, `+0x99A`, `+0x6153`, `+0x615C`);
  - `switch` jump tables;
  - the script instruction handler table, rebuilt from the function that fills it
    (`0x10F78A8 + 8 × opcode`).
- **Community decompiler** [SenScriptsDecompiler](https://github.com/TwnKey/SenScriptsDecompiler)
  for the shape of the script instructions (CS1, very close).
- **Live memory reading** (Python scripts, read only): Altina's walking direction, and above all
  the Clotilde / Altina comparative recording that unlocked section 6.
- **The mod's log** (`CS2FreeParty.log`):
  - "character reach";
  - "target of each attack";
  - "outcome of the strike".

  Plus, as an option (`GameDebugLog=1`), the game's own internal log. It is useful but
  **costly**: it caused lag, so it is off by default.
- **One iteration per in-game test**, with a fixed protocol in every message:
  - mod to update or not (installed then checked by md5);
  - game to close, start or keep open;
  - the exact action to take.

---

## 11. Lessons

1. **Look for who writes the data that changes**, not who reads the input. I followed the
   "button → attack" path (`0x548970` → `0x556C40`) for a long time, and it does not strike.
   It was by looking for "what puts a monster in state 6" that I found `0x538B00`.
2. **Measure before assuming.** The zero-reach hypothesis was elegant and wrong. One log line
   disproved it in a minute.
3. **Comparing a working case and a failing case**, live, shows exactly where they diverge.
4. **Do not write long, blocking script functions** for the field: anything that lasts must be
   driven in parallel by the mod.
5. **Imitate the engine exactly** (same functions, same constants, same order) rather than
   "roughly": that is what removed the "fake" feeling.
6. **When the engine already has the function** (`0x540220` for an attached actor), read it
   fully, even if you do not call it: it gave the right orientation field and the right
   behavior towards the target.

---

## 12. Address table

| Address | Role |
|---|---|
| `0x548970` | field update; triggers the attack (`field+0x6157`) |
| `0x556C40` | starts `AniFieldAttack`, picks the target (`field+0x615C`), does not strike |
| `0x540220` | field attack with an attached actor (instruction `28 1A`): shows, places and turns the actor, starts its `AniFieldAttack` |
| `0x5ECCE0` | handler of `28` (sub-instruction `0x1A` → `0x540220`, `0x1F` → distance to the target) |
| `0x5F24E0` | handler of `27` (`0x0A` load an effect, `0x0C` play it + collision callback) |
| `0x538B00` | **an effect's collision callback**: outcome of the strike on monsters |
| `0x603C50` | handler of `A3` (field flags `0x6153`, `0x6154`, `0x61B8`, `0x6158`) |
| `0x501590` | change an actor's state (`state`, `force`), `ret 8` |
| `0x501760` | `PlayAniFunction` (slot, name, …), `ret 0x24` |
| `0x5009A0` | `LoadAniScript` |
| `0x500630` | "much weaker monster" test (level gap) |
| `0x5005F0` | "special monster" test |
| `0x51CCA0` | lookup in the per-character reach table |
| `0x54E4B0` | "chance to stun" sub-record (`+0x10 + 12 × step`) |
| `0x4F6D30` | monster state 7: plays `AniDamage` |
| `0x6079E0`, `0x504220`, `0x54D780` | defeated monster: flags, disappearance, rewards |
| `0x5283E0` / `0x533600` | play an effect / effect manager |
| `0x4DB220` / `0x5335F0` | shake / camera |
| `0x5828C0` | pad vibration |
| `0x57C9D0` | play a sound (`PlaySE`) |
| `game+0x108318` | reach table (`0x28`-byte records) |
| `game+0x1057B8 / BC / C8` | global effects: spark / defeated / stunned |
| actor `+0x998 / +0x99A / +0x9A8` | state / pending state / duration |
| actor `+0xD0C`, `+0xD2C` | drawn facing (in addition to `+0xEC`) |
| actor `+0x984` | attached actor (Altina's mecha = 71) |
| `field+0x615C` | field attack target |
