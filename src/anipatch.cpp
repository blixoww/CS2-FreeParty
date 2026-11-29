#include "anipatch.h"

#include <windows.h>

#include <psapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "game.h"
#include "log.h"

namespace {
unsigned GameMemoryMB() {
  PROCESS_MEMORY_COUNTERS pmc = {sizeof(pmc)};
  K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
  return static_cast<unsigned>(pmc.PagefileUsage >> 20);
}
}  // namespace

namespace anipatch {
namespace {

using Bytes = std::vector<uint8_t>;

// Animation script (data/scripts/ani/dat_us/*.dat, loaded as-is in memory, pointed to by
// actor + 0x4B8 + 0x64). Header: u32[8] = {0x20, 0x20, funcTableOff, ?, nameTableOff,
// funcCount, ?, 0xABCDEF00}, then the script name at +0x20. Function i: body at
// base + u32 funcTable[i], name at base + u16 nameTable[i]. Jumps inside bodies are absolute
// offsets, so new code is placed elsewhere and the table entry is redirected (base + entry
// is computed in 32 bits, any address works).
struct Script {
  const uint8_t* base = nullptr;
  size_t size = 0;  // only known for files read from disk
  uint32_t funcTable = 0, nameTable = 0, count = 0;
};

bool ParseHeader(const uint8_t* base, Script* s) {
  const auto* h = reinterpret_cast<const uint32_t*>(base);
  if (h[0] != 0x20 || h[7] != 0xABCDEF00u || h[5] == 0 || h[5] > 2000) return false;
  s->base = base;
  s->funcTable = h[2];
  s->nameTable = h[4];
  s->count = h[5];
  return true;
}

int FindFunction(const Script& s, const char* name) {
  for (uint32_t i = 0; i < s.count; ++i) {
    uint16_t no = *reinterpret_cast<const uint16_t*>(s.base + s.nameTable + 2 * i);
    if (strcmp(reinterpret_cast<const char*>(s.base + no), name) == 0) return static_cast<int>(i);
  }
  return -1;
}

uint32_t* Entry(const Script& s, int i) {
  return reinterpret_cast<uint32_t*>(const_cast<uint8_t*>(s.base) + s.funcTable + 4 * i);
}

// Body of function `name` in a script read from disk (ends at the next function start).
Bytes Body(const Script& s, const char* name) {
  int i = FindFunction(s, name);
  if (i < 0) return {};
  uint32_t start = *Entry(s, i), end = static_cast<uint32_t>(s.size);
  for (uint32_t k = 0; k < s.count; ++k) {
    uint32_t o = *Entry(s, static_cast<int>(k));
    if (o > start && o < end) end = o;
  }
  if (start >= s.size) return {};
  return Bytes(s.base + start, s.base + end);
}

Bytes ReadGameFile(const char* rel) {
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  std::wstring root = exe;  // ...\bin\Win32\ed8_2_PC_US.exe -> game folder
  for (int up = 0; up < 3; ++up) root = root.substr(0, root.find_last_of(L'\\'));
  std::wstring path = root + L"\\" + std::wstring(rel, rel + strlen(rel));
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return {};
  Bytes data(GetFileSize(f, nullptr));
  DWORD got = 0;
  ReadFile(f, data.data(), static_cast<DWORD>(data.size()), &got, nullptr);
  CloseHandle(f);
  data.resize(got);
  return data;
}

bool LoadDiskScript(const char* file, Bytes* storage, Script* s) {
  *storage = ReadGameFile(file);
  if (storage->size() < 64 || !ParseHeader(storage->data(), s)) return false;
  s->size = storage->size();
  return true;
}

void Replace(Bytes* b, const Bytes& from, const Bytes& to) {
  for (size_t i = 0; i + from.size() <= b->size(); ++i)
    if (memcmp(b->data() + i, from.data(), from.size()) == 0) {
      b->erase(b->begin() + i, b->begin() + i + from.size());
      b->insert(b->begin() + i, to.begin(), to.end());
      return;
    }
}

size_t Find(const Bytes& b, const Bytes& what, size_t from = 0) {
  for (size_t i = from; i + what.size() <= b.size(); ++i)
    if (memcmp(b.data() + i, what.data(), what.size()) == 0) return i;
  return std::string::npos;
}

Bytes Str(const char* s) { return Bytes(s, s + strlen(s) + 1); }  // with its terminating 0

// Points function `name` of the loaded script at a permanent copy of `code`.
bool Redirect(const Script& live, const char* name, const Bytes& code) {
  int i = FindFunction(live, name);
  if (i < 0 || code.empty()) return false;
  auto* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, code.size() + 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!mem) return false;
  memcpy(mem, code.data(), code.size());  // the rest stays zeroed
  *Entry(live, i) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(mem) - reinterpret_cast<uintptr_t>(live.base));
  return true;
}

// --- recipes -----------------------------------------------------------------------------

const Bytes kPlay0 = {0x33, 0x03, 0xFE, 0xFF, 0x36, 0x00, 0x30, 0x00};  // play animation "0"
const Bytes kPlay2 = {0x33, 0x03, 0xFE, 0xFF, 0x36, 0x00, 0x32, 0x00};  // play animation "2"
// "22 FE FF <clip>": the clip itself. Clotilde's attack plays FIELD_ATTACK (field package);
// Altina and Crow have no such clip, but their battle package (loaded by Ani_BT1_Load) has
// BTL_ATTACK. Without a clip, the animation they had kept playing: running in place when the
// attack started during a sprint.
const Bytes kFieldClip = {0x22, 0xFE, 0xFF, 'F', 'I', 'E', 'L', 'D', '_', 'A', 'T', 'T', 'A', 'C', 'K', 0x00};
const Bytes kBattleClip = {0x22, 0xFE, 0xFF, 'B', 'T', 'L', '_', 'A', 'T', 'T', 'A', 'C', 'K', 0x00};
const Bytes kVoiceClotilde = {0x4A, 0x71, 0x4B, 0x71};
const Bytes kVoiceAltina = {0x33, 0x75, 0x34, 0x75};

// Clotilde: her Init loads her battle pack, weapon and attack effects (n°130, 129) only in
// battle; on the field the attack then fails on "play_effect(130): not effect data".
// Ani_BT1_Load becomes that battle-only block.
bool PatchClotilde(const Script& live) {
  Bytes disk;
  Script s;
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc016.dat", &disk, &s)) return false;
  Bytes init = Body(s, "Init");
  size_t a = Find(init, {0x24, 0x04, 0xFE, 0xFF});
  Bytes tail = Str("battle/useitem.eff");
  size_t b = Find(init, tail, a == std::string::npos ? 0 : a);
  if (a == std::string::npos || b == std::string::npos) return false;
  Bytes block(init.begin() + a, init.begin() + b + tail.size());
  // Effect loads first (instant), then pack and weapon: an attack or a character switch
  // right after must not find the effects missing.
  Bytes load;
  const Bytes effOp = {0x27, 0x0A, 0xFE, 0xFF};
  for (size_t p = Find(block, effOp); p != std::string::npos; p = Find(block, effOp, p + 1)) {
    size_t end = p + 5;
    while (end < block.size() && block[end] != 0) ++end;
    load.insert(load.end(), block.begin() + p, block.begin() + end + 1);
  }
  load.insert(load.end(), block.begin(), block.end());
  load.push_back(0x01);  // return
  return Redirect(live, "Ani_BT1_Load", load);
}

// Altina: no field attack animation at all. Ani_BT1_Load also loads her attack effect into
// slot 130, and AniFieldAttack becomes Clotilde's (complete) one with Altina's battle
// attack animation "2" and her voices, plus the mecha's field attack (see PrepareMecha).
bool PatchAltina(const Script& live) {
  Bytes disk;
  Script s;
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc016.dat", &disk, &s)) return false;
  Bytes attack = Body(s, "AniFieldAttack");
  if (Find(attack, kPlay0) == std::string::npos || Find(attack, kVoiceClotilde) == std::string::npos) return false;

  // Altina's own script: how her victory pose makes the mecha (chr 0x47) appear and placed,
  // and how her S-craft hides it again.
  Bytes altDisk;
  Script alt;
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc070.dat", &altDisk, &alt)) return false;
  Bytes win = Body(alt, "AniBtlWin");
  size_t a = Find(win, {0x28, 0x24, 0x51, 0x47});
  size_t b = Find(win, {0x28, 0x3C, 0x47, 0x00, 0xFD, 0xFF});
  Bytes scraft = Body(alt, "AniBtlSCraft00");
  const Bytes hide = {0x2B, 0x47, 0x00, 0x80, 0x00, 0x00, 0x00, 0x2B, 0x47, 0x00, 0x20, 0x00, 0x00, 0x00};
  if (a == std::string::npos || b == std::string::npos || b < a || Find(scraft, hide) == std::string::npos) {
    Log("mecha: appearance sequence not found in npc070.dat");
    return false;
  }
  Bytes appear(win.begin() + a, win.begin() + b + 14);  // ... 28 3C 47 00 FD FF int int
  // Drop "2E 47 00 + 4 floats" (fixed position (0,0,-1)): on the field it put the mecha at
  // the map origin after the first attack. TickMecha keeps it on Altina instead.
  size_t pos = Find(appear, {0x2E, 0x47, 0x00});
  if (pos != std::string::npos && pos + 19 <= appear.size()) appear.erase(appear.begin() + pos, appear.begin() + pos + 19);
  // Mecha: appear (victory-pose sequence), attack (her battle helper AniBtlAttack_Sub), then
  // Altina's battle pose "2". Hidden again at the end.
  // Kept short like any field attack (a long script gets cancelled by the game: no hit,
  // running on the spot). The mecha's blow and its hiding are handled by TickMecha.
  Bytes seq = appear;
  seq.insert(seq.end(), kPlay2.begin(), kPlay2.end());
  Replace(&attack, kPlay0, seq);
  if (attack.empty() || attack.back() != 0x01) return false;
  Replace(&attack, kVoiceClotilde, kVoiceAltina);
  Replace(&attack, kFieldClip, kBattleClip);  // her own attack gesture (see kBattleClip)

  Bytes load = {0x27, 0x0A, 0xFE, 0xFF, 0x82};  // load effect into slot 130 (first: instant)
  Bytes eff = Str("battle/atk044.eff");
  load.insert(load.end(), eff.begin(), eff.end());
  const Bytes packOp = {0x24, 0x04, 0xFE, 0xFF};
  load.insert(load.end(), packOp.begin(), packOp.end());
  Bytes pack = Str("C_NPC070_BT1");
  load.insert(load.end(), pack.begin(), pack.end());
  load.push_back(0x00);
  load.push_back(0x01);
  return Redirect(live, "Ani_BT1_Load", load) && Redirect(live, "AniFieldAttack", attack);
}

// Crow: no AniFieldAttack at all. His unused test function "AniBtl_AttackTest" is renamed in
// place (the game finds functions by name, linearly) and becomes his field attack, built on
// Clotilde's with his battle attack animation and voices. Ani_BT1_Load = the battle-only
// block of his Init (weapon C_EQU528, BT1 pack, effect 129); his attack effect (slot 130) is
// already loaded on the field.
// Characters with no field attack but a battle attack and an unused AniBtl_AttackTest slot
// (Crow, McBurn, Duvalie): Clotilde's field attack with their battle
// clip and voice, and the battle part of their Init as Ani_BT1_Load.
bool PatchBattleAttack(const Script& live, const char* script) {
  Bytes disk, crowDisk;
  Script s, crow;
  char path[64];
  wsprintfA(path, "data\\scripts\\ani\\dat_us\\%s.dat", script);
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc016.dat", &disk, &s) ||
      !LoadDiskScript(path, &crowDisk, &crow))
    return false;
  Bytes attack = Body(s, "AniFieldAttack");
  Bytes battle = Body(crow, "AniBtlAttack");
  Bytes init = Body(crow, "Init");
  // His attack animation: the first "33 03 FE FF xx 00 <n> 00" of his battle attack.
  size_t p = Find(battle, {0x33, 0x03, 0xFE, 0xFF});
  size_t v = Find(battle, {0x32, 0x3A, 0xFE, 0xFF});
  if (p == std::string::npos || v == std::string::npos || p + 8 > battle.size() || v + 8 > battle.size() ||
      Find(attack, kPlay0) == std::string::npos || Find(attack, kVoiceClotilde) == std::string::npos)
    return false;
  // The clip itself is played by "22 FE FF <clip name>": Clotilde's FIELD_ATTACK does not
  // exist for Crow, his battle clip BTL_ATTACK (BT1 pack, loaded by Ani_BT1_Load) does.
  Bytes voice(battle.begin() + v + 4, battle.begin() + v + 8);
  if (Find(attack, kFieldClip) == std::string::npos) return false;
  Replace(&attack, kFieldClip, kBattleClip);
  Replace(&attack, kVoiceClotilde, voice);

  // Battle-only block of the Init: from the weapon attach (or the pack load) to useitem.eff
  // (Crow), or else to the end of the pack load "24 04 FE FF <pack>\0 <byte>" (McBurn, Duvalie).
  size_t w = Find(init, {0x26, 0x00, 'C', '_', 'E', 'Q', 'U'});
  size_t k = Find(init, {0x24, 0x04, 0xFE, 0xFF});
  size_t a = std::min(w, k);
  if (a == std::string::npos || k == std::string::npos) return false;
  Bytes tail = Str("battle/useitem.eff");
  size_t b = Find(init, tail, a);
  size_t end;
  if (b != std::string::npos) {
    end = b + tail.size();
  } else {
    size_t z = Find(init, {0x00}, k + 4);
    if (z == std::string::npos || z + 2 > init.size()) return false;
    end = z + 2;
  }
  Bytes load;
  // McBurn and Duvalie load their attack effects ("27 0A FE FF <slot> <file>", 130 = the one
  // the field attack plays) at the start of their Init, which the field does not run: copied
  // in front (only the loads, not McBurn's aura that follows). Crow's block is left as it was.
  if (strcmp(script, "npc018") != 0) {
    for (size_t e = Find(init, {0x27, 0x0A, 0xFE, 0xFF}); e != std::string::npos && e < a;
         e = Find(init, {0x27, 0x0A, 0xFE, 0xFF}, e + 1)) {
      size_t z = Find(init, {0x00}, e + 5);
      if (z == std::string::npos || z > a) break;
      load.insert(load.end(), init.begin() + e, init.begin() + z + 1);
    }
  }
  load.insert(load.end(), init.begin() + a, init.begin() + end);
  load.push_back(0x01);

  // Rename the unused test function in the loaded script, then point it at the new code.
  int i = FindFunction(live, "AniBtl_AttackTest");
  if (i < 0 || FindFunction(live, "AniFieldAttack") >= 0) return false;
  uint16_t no = *reinterpret_cast<const uint16_t*>(live.base + live.nameTable + 2 * i);
  memcpy(const_cast<uint8_t*>(live.base) + no, "AniFieldAttack", 15);
  return Redirect(live, "Ani_BT1_Load", load) && Redirect(live, "AniFieldAttack", attack);
}

// A rewritten entry points outside the file (scripts are well under 2 MB).
bool AlreadyPatched(const Script& live) {
  int i = FindFunction(live, "Ani_BT1_Load");
  return i >= 0 && *Entry(live, i) >= 0x200000;
}

}  // namespace

namespace {
// Altina's mecha (C_NPC079, attached through actor + 0x984) is created on the field as an
// empty shell: no animation script. Give it its script and its battle pack.
// The loaded script lives in the actor's animation holder (actor + 0x4B4, data at +0xB4);
// the slots only point to it once something is played.
const void* HolderScript(void* actor) {
  auto* holder = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(actor) + 0x4B4);
  if (!holder || IsBadReadPtr(holder, 0xB8)) return nullptr;
  return *reinterpret_cast<void**>(holder + 0xB4);
}

// Done once each time Altina becomes the controlled character (at most 5 attempts), never
// touching Altina's own animations. Switching characters can unload the mecha's battle
// package (it then appears but stays still, its blow having no clip to play): so the
// preparation is forgotten whenever she stops being controlled (HideMechaIfShown).
void* g_mechaDone = nullptr;
void* g_mechaTried = nullptr;
int g_mechaAttempts = 0;

void PrepareMecha(void* altina) {
  uint16_t childId = *reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(altina) + 0x984);
  void* mecha = childId != 0xFFFF ? game::FindFieldActor(childId) : nullptr;
  if (!mecha || mecha == g_mechaDone) return;
  if (mecha != g_mechaTried) {
    g_mechaTried = mecha;
    g_mechaAttempts = 0;
  }
  if (g_mechaAttempts >= 5) return;
  const int s_attempts = ++g_mechaAttempts;
  if (!HolderScript(mecha)) game::LoadActorAniScript(mecha, "npc079");
  if (!HolderScript(mecha)) {
    Log("mecha: animation script NOT loaded (attempt %d)", s_attempts);
    return;
  }
  bool ok = game::RunActorAni(mecha, "Ani_BT1_Load", 3);
  Log("mecha: animation script ready, battle pack %s (game memory %u MB)", ok ? "loaded" : "failed",
      GameMemoryMB());
  g_mechaDone = mecha;
}
}  // namespace

namespace {

// --- riding (McBurn, Duvalie) ----------------------------------------------------------------
// Their scripts have no riding function and their clip table no RIDE_HORSE clip: after a scene
// or a battle on horseback, the game put them back in the saddle with nothing to play. A clip
// is looked up in the script's AnimeClipTable (records of 0x44 bytes: u32 kind, package[32],
// clip[32], ended by kind 0), and the package holds clips named "<package model>_CLIP_<clip>"
// that play on any skeleton (McBurn already uses generic packages such as C_NPCX98_EV0): Rean's
// riding package for McBurn, Laura's for Duvalie, their riding functions copied (none jumps;
// AniStopHorse's voice line removed).
// There is no room in the loaded script for new functions, so the script is given a larger copy
// as soon as the game has read it, before anything runs or points into it: function table and
// name table moved to the end, the new names written where the old tables were (names are
// 16-bit offsets: Duvalie's script is 65537 bytes, only its start can hold them).
struct HorseRecipe {
  const char* script;
  const char* donor;
  const char* package;
};
const HorseRecipe kHorse[] = {
    {"npc071", "ply000", "C_PLY000_HS1"},  // McBurn: Rean's riding
    {"npc073", "ply003", "C_PLY003_HS1"},  // Duvalie: Laura's
};
const char* const kHorseCopied[] = {"AniRideHorse",          "AniWalkHorse",           "AniRunHorse",
                                    "AniDushHorse",          "AniStopHorse",           "AniEvRideHorseWait",
                                    "AniEvRideHorseWalk",    "AniEvRideHorseRun",      "AniEvRideHorseStop",
                                    "AniEvRideHorseTurnRight", "AniEvRideHorseTurnLeft", "AniEvRideHorseRun1"};
const char* const kHorseClips[] = {"RIDE_HORSE",      "RIDE_HORSE_WALK",      "RIDE_HORSE_RUN",       "RIDE_HORSE_RUN1",
                                   "RIDE_HORSE_STOP", "RIDE_HORSE_TURN_LEFT", "RIDE_HORSE_TURN_RIGHT"};
constexpr uintptr_t kGameAlloc = 0x6B14A0;  // cdecl (size, alignment): what the loader uses
constexpr uintptr_t kGameFree = 0x6B1430;   // cdecl (pointer): what the holder frees it with

Bytes CallTo(const char* fn) {
  Bytes b = {0x02, 0x0B};
  const Bytes s = Str(fn);
  b.insert(b.end(), s.begin(), s.end());
  return b;
}

struct Extended {
  bool ok = false;
  Bytes original, larger;
};

Extended BuildHorse(const HorseRecipe& r) {
  Extended out;
  Bytes donorBytes;
  Script own, donor;
  char path[64];
  wsprintfA(path, "data\\scripts\\ani\\dat_us\\%s.dat", r.script);
  if (!LoadDiskScript(path, &out.original, &own)) return out;
  wsprintfA(path, "data\\scripts\\ani\\dat_us\\%s.dat", r.donor);
  if (!LoadDiskScript(path, &donorBytes, &donor)) return out;
  const auto* h = reinterpret_cast<const uint32_t*>(out.original.data());
  // The old tables, side by side, become the room for the new names.
  const uint32_t room0 = h[2], room1 = h[4] + 2 * h[5];
  if (h[2] + h[3] != h[4] || h[3] != 4 * h[5] || room1 > 0xFFFF || room0 < 0x21) return out;
  if (FindFunction(own, "AniRideHorse") >= 0) return out;  // already able to ride

  std::vector<std::pair<std::string, Bytes>> added;  // new functions
  for (const char* fn : kHorseCopied) {
    Bytes b = Body(donor, fn);
    if (b.empty()) return out;
    if (b.size() > 40 && b[0] == 0x32 && b[1] == 0x32) {  // voice line first (39 bytes): not theirs
      if (b[39] != 0x76) return out;
      b.erase(b.begin(), b.begin() + 39);
    }
    added.push_back({fn, b});
  }
  Bytes load = {0x24, 0x04, 0xFE, 0xFF};  // load package
  const Bytes pkg = Str(r.package);
  load.insert(load.end(), pkg.begin(), pkg.end());
  load.insert(load.end(), {0x00, 0x01, 0x00});
  added.push_back({"Ani_HS1_Load", load});
  // OnChangeSkin (run by the game when the actor gets its look) loads the riding package, as
  // Rean's does; their own one, if any, still runs after it under another name.
  Bytes skin = CallTo("Ani_HS1_Load");
  const int ownSkin = FindFunction(own, "OnChangeSkin");
  if (ownSkin >= 0) {
    const Bytes next = CallTo("_fpOnChangeSkin");
    skin.insert(skin.end(), next.begin(), next.end());
  }
  skin.insert(skin.end(), {0x01, 0x00});
  // AnimeClipTable with the riding clips.
  Bytes clips = Body(own, "AnimeClipTable");
  size_t end = 0;
  while (end + 0x44 <= clips.size() && *reinterpret_cast<const uint32_t*>(clips.data() + end) != 0) end += 0x44;
  if (clips.empty() || end + 4 > clips.size()) return out;
  Bytes records;
  for (const char* clip : kHorseClips) {
    uint8_t rec[0x44] = {4};
    memcpy(rec + 4, r.package, strlen(r.package));
    memcpy(rec + 0x24, clip, strlen(clip));
    records.insert(records.end(), rec, rec + sizeof(rec));
  }
  clips.insert(clips.begin() + end, records.begin(), records.end());

  // Layout: [original][function table][name table][bodies]
  const uint32_t n = h[5];
  std::vector<std::string> newNames;
  for (const auto& a : added) newNames.push_back(a.first);
  if (ownSkin >= 0) newNames.push_back("_fpOnChangeSkin");
  else newNames.push_back("OnChangeSkin");
  const uint32_t total = n + static_cast<uint32_t>(newNames.size());
  Bytes& big = out.larger;
  big = out.original;
  big.resize((big.size() + 3) & ~size_t{3}, 0);
  const uint32_t funcOff = static_cast<uint32_t>(big.size());
  const uint32_t nameOff = funcOff + 4 * total;
  big.resize(nameOff + 2 * total, 0);
  memcpy(big.data() + funcOff, out.original.data() + h[2], 4 * n);
  memcpy(big.data() + nameOff, out.original.data() + h[4], 2 * n);
  auto entry = [&](uint32_t i) { return reinterpret_cast<uint32_t*>(big.data() + funcOff + 4 * i); };
  auto nameAt = [&](uint32_t i) { return reinterpret_cast<uint16_t*>(big.data() + nameOff + 2 * i); };
  auto append = [&](const Bytes& body) {
    while (big.size() % 4) big.push_back(0);
    const uint32_t at = static_cast<uint32_t>(big.size());
    big.insert(big.end(), body.begin(), body.end());
    big.insert(big.end(), 8, 0);
    return at;
  };
  // New names in the old tables' room.
  memset(big.data() + room0, 0, room1 - room0);
  uint32_t cursor = room0;
  for (uint32_t k = 0; k < newNames.size(); ++k) {
    const std::string& s = newNames[k];
    if (cursor + s.size() + 1 > room1) {
      out.larger.clear();
      return out;
    }
    memcpy(big.data() + cursor, s.c_str(), s.size() + 1);
    *nameAt(n + k) = static_cast<uint16_t>(cursor);
    cursor += static_cast<uint32_t>(s.size() + 1);
  }
  for (uint32_t k = 0; k < added.size(); ++k) *entry(n + k) = append(added[k].second);
  const uint32_t skinIndex = n + static_cast<uint32_t>(added.size());
  if (ownSkin >= 0) {
    *entry(skinIndex) = *entry(static_cast<uint32_t>(ownSkin));  // _fpOnChangeSkin = the old one
    *entry(static_cast<uint32_t>(ownSkin)) = append(skin);
  } else {
    *entry(skinIndex) = append(skin);
  }
  const int clipIndex = FindFunction(own, "AnimeClipTable");
  *entry(static_cast<uint32_t>(clipIndex)) = append(clips);
  auto* nh = reinterpret_cast<uint32_t*>(big.data());
  nh[2] = funcOff;
  nh[3] = 4 * total;
  nh[4] = nameOff;
  nh[5] = total;
  out.ok = true;
  return out;
}

}  // namespace

void* OnScriptFileRead(void* holder, const char* path, void* data) {
  if (!holder || !path || !data) return data;
  const HorseRecipe* r = nullptr;
  const size_t lp = strlen(path);
  for (const auto& h : kHorse) {
    char tail[24];
    wsprintfA(tail, "/%s.dat", h.script);
    const size_t lt = strlen(tail);
    if (lp >= lt && _stricmp(path + lp - lt, tail) == 0) r = &h;
  }
  if (!r) return data;
  static std::mutex lock;
  static std::map<std::string, Extended> built;
  std::lock_guard<std::mutex> guard(lock);
  auto it = built.find(r->script);
  if (it == built.end()) {
    it = built.emplace(r->script, BuildHorse(*r)).first;
    Log("riding: %s %s", r->script, it->second.ok ? "copy with riding animations ready" : "NOT prepared (layout not as expected)");
  }
  const Extended& e = it->second;
  // Only a script that is exactly the file (nothing has run yet).
  if (!e.ok || memcmp(data, e.original.data(), e.original.size()) != 0) return data;
  auto* holderBytes = static_cast<uint8_t*>(holder);
  auto** slotData = reinterpret_cast<void**>(holderBytes + 0xB4);
  auto** slotData2 = reinterpret_cast<void**>(holderBytes + 0xB8);
  if (*slotData != data) return data;
  using AllocFn = void*(__cdecl*)(uint32_t, uint32_t);
  using FreeFn = void(__cdecl*)(void*);
  void* bigger = reinterpret_cast<AllocFn>(kGameAlloc)(static_cast<uint32_t>(e.larger.size()), 1);
  if (!bigger) return data;
  memcpy(bigger, e.larger.data(), e.larger.size());
  *slotData = bigger;
  if (*slotData2 == data) *slotData2 = bigger;
  reinterpret_cast<FreeFn>(kGameFree)(data);
  return bigger;
}

int FunctionIndex(const void* scriptBase, const char* name) {
  Script s;
  if (!scriptBase || !ParseHeader(static_cast<const uint8_t*>(scriptBase), &s)) return -1;
  return FindFunction(s, name);
}

namespace {
uint8_t* g_lastMecha = nullptr;
}

void HideMechaIfShown() {
  // Altina no longer controlled: prepare her mecha again next time, and never leave it
  // standing somewhere.
  g_mechaDone = nullptr;
  g_mechaTried = nullptr;
  if (!g_lastMecha || game::FindFieldActor(71) != g_lastMecha) return;
  auto* flags = reinterpret_cast<uint32_t*>(g_lastMecha + 0x3D4);
  if (!(*flags & 0x80)) *flags |= 0x80 | 0x20;
}

void TickMecha(void* altina) {
  PrepareMecha(altina);
  static void* s_mecha = nullptr;
  static DWORD s_visibleSince = 0;
  uint16_t childId = *reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(altina) + 0x984);
  auto* mecha = static_cast<uint8_t*>(childId != 0xFFFF ? game::FindFieldActor(childId) : nullptr);
  if (!mecha || !HolderScript(mecha)) return;
  g_lastMecha = mecha;
  if (mecha != s_mecha) {
    s_mecha = mecha;
    s_visibleSince = 0;
  }
  auto* flags = reinterpret_cast<uint32_t*>(mecha + 0x3D4);

  // One unit behind Altina, facing like her, as in battle. Yaw = rotation.y in radians, measured
  // in game: forward = (sin yaw, 0, cos yaw).
  // The facing the model is drawn with is +0xD0C (and +0xD2C), not only +0xEC: the game's own
  // attached-actor field attack (0x540220) writes all three, and faces the target it picked
  // (field + 0x615C) when there is one. Same here.
  auto placeBehind = [&] {
    const auto* a = reinterpret_cast<const float*>(static_cast<uint8_t*>(altina) + 0xDC);
    float r[3];
    memcpy(r, static_cast<uint8_t*>(altina) + 0xD0C, sizeof(r));
    auto* field = static_cast<uint8_t*>(game::FieldObject());
    auto* target = field ? *reinterpret_cast<uint8_t**>(field + 0x615C) : nullptr;
    if (target && !IsBadReadPtr(target + 0xDC, 12)) {
      const auto* t = reinterpret_cast<const float*>(target + 0xDC);
      r[1] = atan2f(t[0] - a[0], t[2] - a[2]);
    }
    auto* m = reinterpret_cast<float*>(mecha + 0xDC);
    m[0] = a[0] - sinf(r[1]);
    m[1] = a[1];
    m[2] = a[2] - cosf(r[1]);
    for (int off : {0xEC, 0xD0C, 0xD2C}) memcpy(mecha + off, r, sizeof(r));
  };
  // Attack start and restart. Spamming the attack restarts AniFieldAttack while it runs: the
  // function index does not change, but the script position (slot 0 + 0x68) goes back. While
  // Altina is in the attack state (0x66), a smaller position than the last one = new attack.
  // (Calls such as ShowEquip leave the function for a moment: only positions read while in
  // AniFieldAttack are compared, and the record is reset only when the attack state ends.)
  constexpr uint32_t kNone = 0xFFFFFFFF;
  static uint32_t s_attackPc = kNone;
  static bool s_pending = false;
  static float s_blowPos[3] = {};
  auto* alt = static_cast<uint8_t*>(altina);
  auto* slot0 = alt + 0x4B8;
  const uint16_t state = *reinterpret_cast<uint16_t*>(alt + 0x998);
  const uint32_t fn = *reinterpret_cast<uint32_t*>(slot0 + 0x74);
  const uint32_t pc = *reinterpret_cast<uint32_t*>(slot0 + 0x68);
  const bool attacking =
      static_cast<int>(fn) == FunctionIndex(*reinterpret_cast<void**>(slot0 + 0x64), "AniFieldAttack");
  if (state != 0x66) {
    s_attackPc = kNone;
    s_pending = false;
  } else if (attacking) {
    if (s_attackPc == kNone || pc < s_attackPc) s_pending = true;
    s_attackPc = pc;
  }

  if (*flags & 0x80) {
    s_visibleSince = 0;
    placeBehind();
    return;
  }
  const auto* a = reinterpret_cast<const float*>(alt + 0xDC);
  if (s_pending) {
    // Made visible by the attack (or the attack restarted while it was visible): back behind
    // Altina, facing the target, and its own blow in its own animation slot.
    s_pending = false;
    placeBehind();
    memcpy(s_blowPos, a, sizeof(s_blowPos));
    s_visibleSince = GetTickCount() | 1;
    bool ok = game::RunActorAni(mecha, "AniBtlAttack", 0);
    Log("mecha: blow %s", ok ? "played" : "failed");
  } else if (!s_visibleSince) {
    s_visibleSince = GetTickCount() | 1;  // shown without an attack seen: just hidden later
    memcpy(s_blowPos, a, sizeof(s_blowPos));
  } else {
    // Hidden 1.1 s after its blow, or as soon as Altina runs off once the attack is over (it
    // would otherwise stand in her way).
    const float dx = a[0] - s_blowPos[0], dz = a[2] - s_blowPos[2];
    const bool leftIt = state != 0x66 && dx * dx + dz * dz > 2.5f * 2.5f;
    if (leftIt || GetTickCount() - s_visibleSince > 1100) {
      *flags |= 0x80 | 0x20;
      s_visibleSince = 0;
    }
  }
}

// "Lost" only when an unpatched copy of the character's own script is actually seen (a new
// actor at the same address). Slot 0 is empty whenever the character is idle (after an
// attack, for instance): that is no proof of anything, and treating it as lost reloaded the
// battle pack, the effects and the mecha every few seconds (frame drops).
namespace {

// --- links (McBurn, Duvalie) ---------------------------------------------------------------
// Their scripts (boss scripts) have no link animation, so links had nothing to play. Crow's
// only use common things (BTL_ATTACK / BTL_MOVE / BTL_WAIT clips, generic effects and nodes,
// other link functions called by name): copied, with their own attack voice. But jumps in
// these scripts are absolute offsets in their own file: Crow's Chase and RushDamage, which
// jump, crashed once copied (call to address 1 in a rush). Those two point instead to the
// character's own code (its attack, and the damage function of an attack), whose jumps are
// valid in its script. The names go in the place of unused test functions (name strings
// rewritten, name table entries moved; 16-bit offsets: names must stay inside the script).
struct LinkTarget {
  const char* script;
  const char* chase;       // own function used as AniBtlLinkChase
  const char* rushDamage;  // own function used as AniBtlLinkRushDamage
  const char* tests[14];
};
const LinkTarget kLinkTargets[] = {
    {"npc071", "AniBtlAttack", "AniBtlAttack_Damage",
     {"AniWait_Test1", "AniWait_Test2", "AniWait_Test3", "AniBtlWait_Test1", "AniBtlWait_Test2", "AniBtlWait_Test3",
      "_AniWait_Test1", "_AniWait_Test2", "_AniWait_Test3", "_AniBtlWait_Test1", "_AniBtlWait_Test2",
      "_AniBtlWait_Test3", "Aniippann_Test", "_Aniippann_Test"}},
    {"npc073", "AniBtlAttack", "AniBtlCraft03_Damage",
     {"AniWait_Test1", "AniBtlWait_Test1", "AniBtlSCraft00_MotisionTest", "AniBtlSCraft00_MotisionTest2",
      "_AniWait_Test1", "_AniBtlWait_Test1", "_AniBtlSCraft00_MotisionTest", "_AniBtlSCraft00_MotisionTest2"}},
};
const char* const kLinkFunctions[] = {"AniBtlLinkAttackVoice", "AniBtlLinkLastAttack", "AniBtlLinkRushDamage",
                                      "AniBtlLinkRushStart",   "AniBtlLinkChase",      "AniBtlLinkBurst",
                                      "AniBtlLinkRush"};  // longest first (packing)

bool PatchLinks(const Script& live, const LinkTarget& t) {
  Bytes crowDisk, ownDisk;
  Script crow, own;
  char path[64];
  wsprintfA(path, "data\\scripts\\ani\\dat_us\\%s.dat", t.script);
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc018.dat", &crowDisk, &crow) ||
      !LoadDiskScript(path, &ownDisk, &own))
    return false;
  // Their attack voice ("32 3A FE FF <voice> <voice>") replaces Crow's in the copied code.
  const Bytes voiceOp = {0x32, 0x3A, 0xFE, 0xFF};
  Bytes ownAttack = Body(own, "AniBtlAttack");
  size_t v = Find(ownAttack, voiceOp);
  if (v == std::string::npos || v + 8 > ownAttack.size()) return false;
  const Bytes voice(ownAttack.begin() + v + 4, ownAttack.begin() + v + 8);
  auto aliasOf = [&](const char* fn) -> const char* {
    if (strcmp(fn, "AniBtlLinkChase") == 0) return t.chase;
    if (strcmp(fn, "AniBtlLinkRushDamage") == 0) return t.rushDamage;
    return nullptr;
  };
  for (const char* fn : kLinkFunctions)
    if (aliasOf(fn) && FindFunction(live, aliasOf(fn)) < 0) return false;
  std::vector<Bytes> bodies;
  for (const char* fn : kLinkFunctions) {
    if (aliasOf(fn)) {
      bodies.emplace_back();  // not copied: see aliasOf
      continue;
    }
    Bytes b = Body(crow, fn);
    if (b.empty()) return false;
    for (size_t i = Find(b, voiceOp); i != std::string::npos && i + 8 <= b.size(); i = Find(b, voiceOp, i + 8))
      memcpy(b.data() + i + 4, voice.data(), 4);
    bodies.push_back(std::move(b));
  }

  // Test functions whose names give the room: their name strings, merged when adjacent.
  struct Slot {
    int index;
    uint16_t off, len;
  };
  std::vector<Slot> slots;
  for (const char* name : t.tests) {
    if (!name) break;
    const int i = FindFunction(live, name);
    if (i < 0) return false;
    const uint16_t off = *reinterpret_cast<const uint16_t*>(live.base + live.nameTable + 2 * i);
    slots.push_back({i, off, static_cast<uint16_t>(strlen(name) + 1)});
  }
  std::sort(slots.begin(), slots.end(), [](const Slot& a, const Slot& b) { return a.off < b.off; });
  struct Region {
    uint16_t start, end, used;
  };
  std::vector<Region> regions;
  for (const auto& s : slots) {
    if (!regions.empty() && regions.back().end == s.off)
      regions.back().end = static_cast<uint16_t>(s.off + s.len);
    else
      regions.push_back({s.off, static_cast<uint16_t>(s.off + s.len), s.off});
  }
  auto place = [&](const char* text) -> int {  // first fit; offset or -1
    const uint16_t need = static_cast<uint16_t>(strlen(text) + 1);
    for (auto& r : regions)
      if (r.end - r.used >= need) {
        const uint16_t at = r.used;
        r.used = static_cast<uint16_t>(r.used + need);
        return at;
      }
    return -1;
  };
  const size_t n = sizeof(kLinkFunctions) / sizeof(kLinkFunctions[0]);
  if (slots.size() < n) return false;
  std::vector<int> nameAt(n);
  for (size_t k = 0; k < n; ++k)
    if ((nameAt[k] = place(kLinkFunctions[k])) < 0) return false;
  // The other test slots get short unique names, their strings being overwritten.
  std::vector<int> spareAt(slots.size() - n);
  char spare[8];
  for (size_t k = 0; k < spareAt.size(); ++k) {
    wsprintfA(spare, "_fp%u", static_cast<unsigned>(k));
    if ((spareAt[k] = place(spare)) < 0) return false;
  }
  // Everything fits: write.
  auto* base = const_cast<uint8_t*>(live.base);
  auto setName = [&](int index, int at, const char* text) {
    memcpy(base + at, text, strlen(text) + 1);
    *reinterpret_cast<uint16_t*>(base + live.nameTable + 2 * index) = static_cast<uint16_t>(at);
  };
  for (size_t k = 0; k < n; ++k) setName(slots[k].index, nameAt[k], kLinkFunctions[k]);
  for (size_t k = 0; k < spareAt.size(); ++k) {
    wsprintfA(spare, "_fp%u", static_cast<unsigned>(k));
    setName(slots[n + k].index, spareAt[k], spare);
  }
  for (size_t k = 0; k < n; ++k) {
    if (const char* own = aliasOf(kLinkFunctions[k])) {
      *Entry(live, FindFunction(live, kLinkFunctions[k])) = *Entry(live, FindFunction(live, own));
    } else if (!Redirect(live, kLinkFunctions[k], bodies[k])) {
      return false;
    }
  }
  return true;
}

}  // namespace

void OnScriptLoaded(void* actor, const char* name) {
  if (!actor || !name) return;
  for (const auto& t : kLinkTargets) {
    if (strcmp(name, t.script) != 0) continue;
    const auto* base = static_cast<const uint8_t*>(HolderScript(actor));
    Script live;
    if (!base || !ParseHeader(base, &live) || strcmp(reinterpret_cast<const char*>(base + 0x20), t.script) != 0)
      return;
    if (FindFunction(live, "AniBtlLinkChase") >= 0) return;  // already done
    const bool ok = PatchLinks(live, t);
    Log("links: %s %s", t.script, ok ? "given link animations (Crow's, chase and rush damage its own)"
                                         : "NOT patched (layout not as expected)");
    return;
  }
}

// Animation script of each character the mod gives a field attack to.
const char* FieldAttackScript(uint16_t id) {
  switch (id) {
    case 19: return "npc016";  // Clotilde
    case 22: return "npc070";  // Altina
    case 23: return "npc018";  // Crow
    case 27: return "npc071";  // McBurn
    case 29: return "npc073";  // Duvalie
  }
  return nullptr;
}

bool FieldAttackReady(void* actor, uint16_t id) {
  if (!FieldAttackScript(id)) return true;
  const uint8_t* base = *reinterpret_cast<const uint8_t**>(static_cast<uint8_t*>(actor) + 0x4B8 + 0x64);
  if (!base || IsBadReadPtr(base, 0x40)) base = static_cast<const uint8_t*>(HolderScript(actor));
  if (!base || IsBadReadPtr(base, 0x40)) return true;  // nothing to look at: unknown, not lost
  const char* expected = FieldAttackScript(id);
  Script live;
  if (!ParseHeader(base, &live) || strcmp(reinterpret_cast<const char*>(base + 0x20), expected) != 0)
    return true;  // not the character's script: unknown, not lost
  return AlreadyPatched(live);
}

bool PrepareFieldAttack(void* actor, uint16_t id) {
  if (!FieldAttackScript(id)) return false;
  auto* slot0 = static_cast<uint8_t*>(actor) + 0x4B8;
  const uint8_t* base = *reinterpret_cast<const uint8_t**>(slot0 + 0x64);
  if (!base || IsBadReadPtr(base, 0x40)) {
    Log("field attack: script of char %u not loaded yet, retrying", id);
    return false;
  }
  Script live;
  const char* expected = FieldAttackScript(id);
  if (!ParseHeader(base, &live) || strcmp(reinterpret_cast<const char*>(base + 0x20), expected) != 0) {
    Log("field attack: script of char %u not recognised, left untouched", id);
    return false;
  }
  if (!AlreadyPatched(live)) {
    bool ok = id == 19 ? PatchClotilde(live) : id == 22 ? PatchAltina(live) : PatchBattleAttack(live, expected);
    Log("field attack: script of char %u %s", id, ok ? "rewritten" : "NOT rewritten (data not found)");
    if (!ok) return false;
  }
  // Slot 3: not interrupted by walking / switching / attacking animations (slot 0).
  bool loaded = game::RunActorAni(actor, "Ani_BT1_Load", 3);
  Log("field attack: battle pack and effects for char %u %s (game memory %u MB)", id,
      loaded ? "loaded" : "failed", GameMemoryMB());
  return loaded;
}

}  // namespace anipatch
