#include "anipatch.h"

#include <windows.h>

#include <cstring>
#include <string>
#include <vector>

#include "game.h"
#include "log.h"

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
  // (28 1A, the engine's attached-object field attack, is not used: the mecha's own field
  // attack starts with a condition that is false on the field, and Altina then stays frozen.
  // The mecha is driven from TickMecha instead.)
  Replace(&attack, kPlay0, kPlay2);
  Replace(&attack, kVoiceClotilde, kVoiceAltina);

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

// Done once per mecha actor, at most 5 attempts, never touching Altina's own animations.
void PrepareMecha(void* altina) {
  static void* s_done = nullptr;
  static void* s_tried = nullptr;
  static int s_attempts = 0;
  uint16_t childId = *reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(altina) + 0x984);
  void* mecha = childId != 0xFFFF ? game::FindFieldActor(childId) : nullptr;
  if (!mecha || mecha == s_done) return;
  if (mecha != s_tried) {
    s_tried = mecha;
    s_attempts = 0;
  }
  if (s_attempts >= 5) return;
  ++s_attempts;
  if (!HolderScript(mecha)) game::LoadActorAniScript(mecha, "npc079");
  if (!HolderScript(mecha)) {
    Log("mecha: animation script NOT loaded (attempt %d)", s_attempts);
    return;
  }
  bool ok = game::RunActorAni(mecha, "Ani_BT1_Load", 3);
  Log("mecha: animation script ready, battle pack %s", ok ? "loaded" : "failed");
  s_done = mecha;
}
}  // namespace

int FunctionIndex(const void* scriptBase, const char* name) {
  Script s;
  if (!scriptBase || !ParseHeader(static_cast<const uint8_t*>(scriptBase), &s)) return -1;
  return FindFunction(s, name);
}

void TickMecha(void* altina) {
  PrepareMecha(altina);
  constexpr uint32_t kHidden = 0x01 | 0x20 | 0x80;  // flags the game uses to hide it
  static void* s_shownMecha = nullptr;
  static uint32_t s_savedFlags = 0;
  static DWORD s_hideAt = 0;
  static uint32_t s_lastFn = 0xFFFFFFFF;

  uint16_t childId = *reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(altina) + 0x984);
  void* mecha = childId != 0xFFFF ? game::FindFieldActor(childId) : nullptr;
  auto flags = [](void* a) { return reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(a) + 0x3D4); };

  // Hide again once the attack is over.
  if (s_shownMecha && static_cast<LONG>(GetTickCount() - s_hideAt) >= 0) {
    if (s_shownMecha == mecha) *flags(mecha) |= (s_savedFlags & kHidden);
    s_shownMecha = nullptr;
  }
  if (!mecha || !HolderScript(mecha)) return;

  // Altina's slot 0: current function index (+0x74) and her script (+0x64).
  auto* slot0 = static_cast<uint8_t*>(altina) + 0x4B8;
  uint32_t fn = *reinterpret_cast<uint32_t*>(slot0 + 0x74);
  const void* script = *reinterpret_cast<void**>(slot0 + 0x64);
  bool started = fn != s_lastFn && static_cast<int>(fn) == FunctionIndex(script, "AniFieldAttack");
  s_lastFn = fn;
  if (!started || s_shownMecha) return;

  s_savedFlags = *flags(mecha);
  *flags(mecha) &= ~kHidden;
  bool ok = game::RunActorAni(mecha, "AniBtlAttack", 0);
  s_shownMecha = mecha;
  s_hideAt = GetTickCount() + 1500;
  Log("mecha: field attack %s", ok ? "played" : "failed");
}

bool PrepareFieldAttack(void* actor, uint16_t id) {
  if (id != 19 && id != 22) return false;
  auto* slot0 = static_cast<uint8_t*>(actor) + 0x4B8;
  const uint8_t* base = *reinterpret_cast<const uint8_t**>(slot0 + 0x64);
  if (!base || IsBadReadPtr(base, 0x40)) {
    Log("field attack: script of char %u not loaded yet, retrying", id);
    return false;
  }
  Script live;
  const char* expected = id == 19 ? "npc016" : "npc070";
  if (!ParseHeader(base, &live) || strcmp(reinterpret_cast<const char*>(base + 0x20), expected) != 0) {
    Log("field attack: script of char %u not recognised, left untouched", id);
    return false;
  }
  if (!AlreadyPatched(live)) {
    bool ok = id == 19 ? PatchClotilde(live) : PatchAltina(live);
    Log("field attack: script of char %u %s", id, ok ? "rewritten" : "NOT rewritten (data not found)");
    if (!ok) return false;
  }
  // Slot 3: not interrupted by walking / switching / attacking animations (slot 0).
  bool loaded = game::RunActorAni(actor, "Ani_BT1_Load", 3);
  Log("field attack: battle pack and effects for char %u %s", id, loaded ? "loaded" : "failed");
  return loaded;
}

}  // namespace anipatch
