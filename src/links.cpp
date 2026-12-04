#include "anipatch.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "anifile.h"
#include "log.h"

// Link animations of McBurn and Duvalie (docs/ENEMY-CHARACTERS.md, section 2.6).
namespace anipatch {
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

bool RewriteLinks(uint8_t* base) {
  Script live;
  if (!base || !ParseHeader(base, &live)) return false;
  for (const auto& t : kLinkTargets)
    if (strcmp(reinterpret_cast<const char*>(base + 0x20), t.script) == 0)
      return FindFunction(live, "AniBtlLinkChase") >= 0 || PatchLinks(live, t);
  return false;
}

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

}  // namespace anipatch
