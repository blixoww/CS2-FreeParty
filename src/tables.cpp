#include "game.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "characters.h"
#include "game_internal.h"
#include "log.h"

// Records the game has no data for (McBurn, Duvalie...), added to its tables in memory
// (docs/ENEMY-CHARACTERS.md).
namespace game {

using namespace detail;

namespace {
// The game's strings are pointers whose low bit says "not mine, never free" (readers use
// p - (p & 1)). Copies `s` into memory that is never freed and returns it tagged that way.
uint32_t ForeignString(const char* s) {
  // Small pool in one 64 KB block (never freed), even addresses so that bit 0 is free.
  static char* pool = nullptr;
  static size_t used = 0;
  constexpr size_t kPool = 0x10000;
  const size_t n = strlen(s) + 1;
  if (!pool || used + n + 1 > kPool) {
    pool = static_cast<char*>(VirtualAlloc(nullptr, kPool, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    used = 0;
    if (!pool || n + 1 > kPool) return 0;
  }
  char* p = pool + used;
  memcpy(p, s, n);
  used = (used + n + 1) & ~static_cast<size_t>(1);
  return reinterpret_cast<uint32_t>(p) | 1;
}

const char* GameString(uint32_t tagged) {
  return reinterpret_cast<const char*>(tagged - (tagged & 1));
}

// Adds copies of `donor`'s records (u16 id at +0) under `id`, in a new array that the game
// does not own (high bit of the count). 1 = added, 0 = `id` already has records, -1 = no
// table or no donor record. `fix` adjusts each copy.
template <typename Fix>
int CloneRecords(uint32_t tableOff, uint32_t countOff, size_t recSize, uint16_t donor, uint16_t id,
                 const char* what, Fix fix) {
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + tableOff);
  if (!table || !Readable(table + countOff, 8)) return -1;
  auto* count = reinterpret_cast<uint32_t*>(table + countOff);
  auto** data = reinterpret_cast<uint8_t**>(table + countOff + 4);
  const uint32_t n = *count & 0x7FFFFFFF;
  if (!n || n > 4096 || !Readable(*data, n * recSize)) return -1;
  uint32_t copies = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const uint16_t rid = *reinterpret_cast<const uint16_t*>(*data + i * recSize);
    if (rid == id) return 0;
    copies += rid == donor;
  }
  if (!copies) return -1;
  auto* grown = static_cast<uint8_t*>(
      VirtualAlloc(nullptr, (n + copies) * recSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!grown) return -1;
  memcpy(grown, *data, n * recSize);
  uint8_t* out = grown + n * recSize;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* r = *data + i * recSize;
    if (*reinterpret_cast<const uint16_t*>(r) != donor) continue;
    memcpy(out, r, recSize);
    *reinterpret_cast<uint16_t*>(out) = id;
    fix(out, grown, n);
    out += recSize;
  }
  *data = grown;
  *count = (n + copies) | 0x80000000;
  Log("party data: %s of char %u copied for char %u (%u records)", what, donor, id, copies);
  return 1;
}
}  // namespace

float EnsureFieldAttackReach(uint16_t id) {
  constexpr size_t kRec = 0x28;
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + 0x108318);
  if (!table || !Readable(table + 0x28, 8)) return -1.0f;
  auto* count = reinterpret_cast<uint32_t*>(table + 0x28);
  auto** data = reinterpret_cast<uint8_t**>(table + 0x2C);
  const uint32_t n = *count & 0x7FFFFFFF;
  if (!n || n > 512 || !*data || !Readable(*data, n * kRec)) return -1.0f;
  const uint8_t* source = *data;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* r = *data + i * kRec;
    const uint16_t rid = *reinterpret_cast<const uint16_t*>(r);
    if (rid == id) return *reinterpret_cast<const float*>(r + 8);
    if (rid == 19) source = r;
  }
  // New array (never freed; the high bit of the count tells the game it does not own it).
  auto* grown = static_cast<uint8_t*>(VirtualAlloc(nullptr, (n + 1) * kRec, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!grown) return -1.0f;
  memcpy(grown, *data, n * kRec);
  memcpy(grown + n * kRec, source, kRec);
  *reinterpret_cast<uint16_t*>(grown + n * kRec) = id;
  *data = grown;
  *count = (n + 1) | 0x80000000;
  const float reach = *reinterpret_cast<const float*>(grown + n * kRec + 8);
  Log("field attack: char %u had no reach record, copied char %u's (reach %.2f)", id,
      *reinterpret_cast<const uint16_t*>(source), reach);
  return reach;
}

int EnsureBattleStatus(uint16_t id, uint16_t donor, const char* script) {
  constexpr size_t kStatusRec = 0xE4, kPair = 8;
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + 0x108318);
  if (!table || !Readable(table + 0x20, 0x28)) return -1;
  auto* pairCount = reinterpret_cast<uint32_t*>(table + 0x40);
  auto** pairs = reinterpret_cast<uint8_t**>(table + 0x44);
  const uint32_t np = *pairCount & 0x7FFFFFFF;
  if (!np || np > 256 || !Readable(*pairs, np * kPair)) return -1;
  const char* donorKey = nullptr;
  for (uint32_t i = 0; i < np; ++i) {
    const uint8_t* pr = *pairs + i * kPair;
    const uint16_t pid = *reinterpret_cast<const uint16_t*>(pr);
    if (pid == id) return 0;
    if (pid == donor) donorKey = GameString(*reinterpret_cast<const uint32_t*>(pr + 4));
  }
  auto* count = reinterpret_cast<uint32_t*>(table + 0x20);
  auto** recs = reinterpret_cast<uint8_t**>(table + 0x24);
  const uint32_t nr = *count & 0x7FFFFFFF;
  if (!donorKey || !Readable(donorKey, 1) || !nr || nr > 4096 || !Readable(*recs, nr * kStatusRec)) return -1;
  const uint8_t* source = nullptr;
  for (uint32_t i = 0; i < nr && !source; ++i) {
    const uint32_t name = *reinterpret_cast<const uint32_t*>(*recs + i * kStatusRec);
    const char* s = GameString(name);
    if (name && Readable(s, 1) && strcmp(s, donorKey) == 0) source = *recs + i * kStatusRec;
  }
  if (!source) {
    Log("battle status: no record '%s' (char %u) to copy for char %u", donorKey, donor, id);
    return -1;
  }
  // A member record ("npc071p", side 1 = ally), as the donor's, with this character's model
  // and animation script. Their boss record ("npc071", side 2) made the battle create them as
  // an enemy without an actor in an ally slot (crash at 0x447E8C).
  char key[32], model[32];
  wsprintfA(key, "%sp", script);
  wsprintfA(model, "C_%s", script);
  for (char* c = model; *c; ++c) *c = static_cast<char>(toupper(static_cast<unsigned char>(*c)));
  const uint32_t tKey = ForeignString(key), tModel = ForeignString(model), tScript = ForeignString(script);
  auto* grownRecs = static_cast<uint8_t*>(
      VirtualAlloc(nullptr, (nr + 1) * kStatusRec, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  auto* grownPairs = static_cast<uint8_t*>(
      VirtualAlloc(nullptr, (np + 1) * kPair, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!tKey || !tModel || !tScript || !grownRecs || !grownPairs) return -1;
  memcpy(grownRecs, *recs, nr * kStatusRec);
  uint8_t* r = grownRecs + nr * kStatusRec;
  memcpy(r, source, kStatusRec);
  *reinterpret_cast<uint32_t*>(r + 0) = tKey;
  *reinterpret_cast<uint32_t*>(r + 4) = tModel;
  *reinterpret_cast<uint32_t*>(r + 8) = tScript;
  memcpy(grownPairs, *pairs, np * kPair);
  *reinterpret_cast<uint16_t*>(grownPairs + np * kPair) = id;
  *reinterpret_cast<uint32_t*>(grownPairs + np * kPair + 4) = tKey;
  // Records first: the pair must never point to a record that is not there yet.
  *recs = grownRecs;
  *count = (nr + 1) | 0x80000000;
  *pairs = grownPairs;
  *pairCount = (np + 1) | 0x80000000;
  Log("battle status: member record '%s' (%s, %s) for char %u, copied from '%s'", key, model, script, id,
      donorKey);
  return 1;
}

int EnsurePartyData(uint16_t id, uint16_t donor) {
  if (!Ready() || id >= kMaxCharId || donor >= kMaxCharId) return -1;
  auto none = [](uint8_t*, const uint8_t*, uint32_t) {};
  int changed = 0, missing = 0;
  auto add = [&](int r) { changed += r > 0; missing += r < 0; };
  add(CloneRecords(0x108360, 0x20, 0x16, donor, id, "orbment slots", none));
  add(CloneRecords(0x108330, 0x20, 0x10, donor, id, "link abilities", none));
  add(CloneRecords(0x108328, 0x20, 0x14, donor, id, "orbment base",
                   [](uint8_t* rec, const uint8_t*, uint32_t) { memset(rec + 4, 0, 0x10); }));
  add(CloneRecords(0x108328, 0x28, 0x14, donor, id, "orbment lines", none));
  // Character data: the order at +2 must stay unique (the game also looks characters up by it).
  add(CloneRecords(0x108314, 0x20, 0x18, donor, id, "character data",
                   [](uint8_t* rec, const uint8_t* all, uint32_t n) {
                     uint16_t top = 0;
                     for (uint32_t i = 0; i < n; ++i)
                       top = std::max<uint16_t>(top, *reinterpret_cast<const uint16_t*>(all + i * 0x18 + 2));
                     // Copies made earlier in this array (other new characters) count too.
                     for (const uint8_t* r = all + n * 0x18; r < rec; r += 0x18)
                       top = std::max<uint16_t>(top, *reinterpret_cast<const uint16_t*>(r + 2));
                     *reinterpret_cast<uint16_t*>(rec + 2) = static_cast<uint16_t>(top + 1);
                   }));
  return missing ? -1 : changed;
}

int EnsureEnemyCrafts() {
  constexpr size_t kRec = 0x50;
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + 0x1082EC);
  if (!table || !Readable(table + 0x20, 8)) return -1;
  auto* count = reinterpret_cast<uint32_t*>(table + 0x20);
  auto** data = reinterpret_cast<uint8_t**>(table + 0x24);
  const uint32_t n = *count & 0x7FFFFFFF;
  if (!n || n > 4096 || !Readable(*data, n * kRec)) return -1;
  auto find = [&](uint16_t id) -> const uint8_t* {
    for (uint32_t i = 0; i < n; ++i)
      if (*reinterpret_cast<const uint16_t*>(*data + i * kRec) == id) return *data + i * kRec;
    return nullptr;
  };
  std::vector<const CraftDef*> todo;
  for (const auto& e : kEnemies)
    for (const auto& c : e.crafts)
      if (c.id && !find(c.id) && find(c.base)) todo.push_back(&c);
  if (todo.empty()) return 0;

  auto* grown = static_cast<uint8_t*>(
      VirtualAlloc(nullptr, (n + todo.size()) * kRec, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!grown) return -1;
  memcpy(grown, *data, n * kRec);
  uint8_t* r = grown + n * kRec;
  for (const CraftDef* c : todo) {
    memcpy(r, find(c->base), kRec);
    auto u16 = [&](size_t off, uint16_t v) { *reinterpret_cast<uint16_t*>(r + off) = v; };
    auto u32 = [&](size_t off, uint32_t v) { *reinterpret_cast<uint32_t*>(r + off) = v; };
    u16(0x00, c->id);
    u16(0x02, c->chr);
    u16(0x04, static_cast<uint16_t>(c->id % 20));  // order in the craft list
    u32(0x10, ForeignString(c->name));
    u32(0x14, ForeignString(c->desc));
    u32(0x20, c->power);
    u32(0x2C, c->chance);
    u32(0x30, c->turns);
    r[0x38] = c->shape;
    r[0x39] = c->range;
    r[0x3A] = c->area;
    r[0x3B] = c->kind;
    r[0x3C] = c->effect;
    u16(0x40, c->cp);
    u32(0x44, ForeignString(c->ani));
    r[0x49] = c->unbalance;
    Log("crafts: %s (%u) added for char %u, from craft %u", c->name, c->id, c->chr, c->base);
    r += kRec;
  }
  *data = grown;
  *count = static_cast<uint32_t>(n + todo.size()) | 0x80000000;
  return static_cast<int>(todo.size());
}

int EnsureEnemyWeapons() {
  constexpr size_t kRec = 0x64;
  constexpr uint32_t kMaxItem = 0x1387;
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + 0x1082E8);
  if (!table || !Readable(table + 0x28, (kMaxItem + 1) * 4)) return -1;
  auto** index = reinterpret_cast<uint8_t**>(table + 0x28);
  int added = 0;
  for (const auto& e : kEnemies) {
    const WeaponDef& w = e.weapon;
    if (w.id > kMaxItem || w.base > kMaxItem || index[w.id]) continue;
    const uint8_t* base = index[w.base];
    if (!base || !Readable(base, kRec)) continue;
    auto* r = static_cast<uint8_t*>(VirtualAlloc(nullptr, kRec, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!r) return -1;
    memcpy(r, base, kRec);
    *reinterpret_cast<uint16_t*>(r + 0x14) = w.id;
    *reinterpret_cast<uint16_t*>(r + 0x16) = w.chr;
    *reinterpret_cast<uint32_t*>(r + 0x24) = ForeignString(w.name);
    *reinterpret_cast<uint32_t*>(r + 0x28) = ForeignString(w.desc);
    index[w.id] = r;
    ++added;
    Log("weapons: %s (%u) added for char %u, from item %u", w.name, w.id, w.chr, w.base);
  }
  return added;
}

int EnsureModelFixes() {
  constexpr size_t kRec = 0x34;
  if (!Ready() || !Readable(Obj() + 0x108308, 4)) return -1;
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + 0x108308);
  if (!table || !Readable(table + 0x20, 8)) return -1;
  const uint32_t n = *reinterpret_cast<uint32_t*>(table + 0x20) & 0x7FFFFFFF;
  uint8_t* recs = *reinterpret_cast<uint8_t**>(table + 0x24);
  if (!n || n > 8192 || !Readable(recs, n * kRec)) return -1;
  int changed = 0;
  for (const auto& e : kEnemies) {
    if (!e.fieldModelFrom) continue;
    char to[32];  // "C_<SCRIPT>", the battle model
    wsprintfA(to, "C_%s", e.script);
    for (char* c = to; *c; ++c) *c = static_cast<char>(toupper(static_cast<unsigned char>(*c)));
    const struct {
      uint16_t id;
      const char* from;
      const char* to;
    } f = {e.id, e.fieldModelFrom, to};
    for (uint32_t i = 0; i < n; ++i) {
      uint8_t* r = recs + i * kRec;
      if (*reinterpret_cast<uint16_t*>(r) != f.id) continue;
      auto* model = reinterpret_cast<uint32_t*>(r + 8);
      const char* s = GameString(*model);
      if (*model && Readable(s, 1) && strcmp(s, f.from) == 0) {
        *model = ForeignString(f.to);
        ++changed;
        Log("field model of char %u: %s -> %s", f.id, f.from, f.to);
      }
      break;  // only the first record of the id is used
    }
  }
  return changed;
}

}  // namespace game
