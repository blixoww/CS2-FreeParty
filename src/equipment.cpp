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

// Equipment, quartz, crafts and stats given by the mod (docs/CHARACTER-SETUP.md).
namespace game {

using namespace detail;

namespace {
// Craft lists owned by the mod (flagged "not owned": the game never frees them).
alignas(16) uint16_t g_craftBuf[kMaxCharId][2][16];
}  // namespace

bool CopyStatsFromRean(uint16_t id) {
  if (!Ready() || id == 0 || id >= kMaxCharId) return false;
  uint8_t* obj = Obj();
  auto* reanA = reinterpret_cast<uint16_t*>(obj + kOffStatsA);
  auto* selfA = reinterpret_cast<uint16_t*>(obj + kOffStatsA + id * kStatsStride);
  if (selfA[18] >= reanA[18]) return false;  // never lower anyone: at Rean's level or above
  static const int kWords[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 18, 20, 21};
  for (uint32_t block : {kOffStatsA, kOffStatsB}) {
    auto* rean = reinterpret_cast<uint16_t*>(obj + block);
    auto* dst = reinterpret_cast<uint16_t*>(obj + block + id * kStatsStride);
    for (int w : kWords) dst[w] = rean[w];
  }
  auto* a = reinterpret_cast<uint16_t*>(obj + kOffStatsA + id * kStatsStride);
  Log("stats copied from Rean to char %u: level %u, max HP %u", id, a[18],
      static_cast<unsigned>(a[2] | (a[3] << 16)));
  return true;
}

bool FixAttackRangeIfZero(uint16_t id, uint8_t range, uint8_t area) {
  if (!Ready() || id >= kMaxCharId || range == 0) return false;
  uint8_t* obj = Obj();
  auto* a = reinterpret_cast<uint16_t*>(obj + kOffStatsA + id * kStatsStride);
  if (a[16] != 0) return false;
  for (uint32_t block : {kOffStatsA, kOffStatsB}) {
    auto* w = reinterpret_cast<uint16_t*>(obj + block + id * kStatsStride);
    w[16] = range;
    w[17] = area;
  }
  Log("attack range for char %u set to %u (area %u)", id, range, area);
  return true;
}

bool GiveKitIfUnequipped(uint16_t id, const Kit& kit) {
  if (!Ready() || id >= kMaxCharId) return false;
  uint8_t* obj = Obj();
  auto* equip = reinterpret_cast<uint16_t*>(obj + kOffEquip + id * kEquipStride);
  auto* orb = reinterpret_cast<uint16_t*>(obj + kOffOrb + id * kOrbStride);
  // "Never equipped" = no weapon and no master quartz. Anything else is the player's build.
  if (equip[0] != kEmptySlot || orb[0] != kEmptySlot) return false;
  if (kit.weapon != 0xFFFF) equip[0] = kit.weapon;
  if (kit.armor != 0xFFFF && equip[1] == kEmptySlot) equip[1] = kit.armor;
  if (kit.boots != 0xFFFF && equip[2] == kEmptySlot) equip[2] = kit.boots;
  if (kit.masterQuartz != 0xFFFF) orb[0] = kit.masterQuartz;
  Log("starter kit for char %u: weapon=%u armor=%u boots=%u mq=%u", id, kit.weapon, kit.armor,
      kit.boots, kit.masterQuartz);
  return true;
}

bool GiveMasterQuartzIfNone(uint16_t id, uint16_t mq) {
  if (!Ready() || id >= kMaxCharId || mq == 0xFFFF) return false;
  auto* orb = reinterpret_cast<uint16_t*>(Obj() + kOffOrb + id * kOrbStride);
  if (orb[0] != kEmptySlot) return false;
  orb[0] = mq;
  Log("master quartz for char %u: %u", id, mq);
  return true;
}

bool GiveWeaponIfNone(uint16_t id, uint16_t weapon) {
  if (!Ready() || id >= kMaxCharId || weapon == 0xFFFF) return false;
  auto* equip = reinterpret_cast<uint16_t*>(Obj() + kOffEquip + id * kEquipStride);
  if (equip[0] != kEmptySlot) return false;
  equip[0] = weapon;
  Log("weapon for char %u: %u", id, weapon);
  return true;
}

int GiveQuartzIfNone(uint16_t id, const uint16_t* quartz, size_t n, size_t firstNew) {
  constexpr uint16_t kPartial = 2, kDone = 3;  // level of slot 0 once given
  if (!Ready() || id == 0 || id >= kMaxCharId || !quartz) return 0;
  auto* orb = reinterpret_cast<uint16_t*>(Obj() + kOffOrb + id * kOrbStride);
  auto* levels = reinterpret_cast<uint16_t*>(Obj() + 0x183F84) + id * 9;
  if (levels[0] >= kDone) return 0;
  const bool topUp = levels[0] == kPartial;
  if (!topUp)
    for (int s = 1; s <= 8; ++s)
      if (orb[s] != kEmptySlot) return 0;
  // Element restrictions and line order of the slots.
  uint16_t restrict[9] = {};
  int order[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + 0x108328);
  if (table && Readable(table + 0x20, 0x10)) {
    const uint32_t nb = *reinterpret_cast<uint32_t*>(table + 0x20) & 0x7FFFFFFF;
    const uint8_t* base = *reinterpret_cast<uint8_t**>(table + 0x24);
    if (nb && nb < 1024 && Readable(base, nb * 0x14))
      for (uint32_t i = 0; i < nb; ++i)
        if (*reinterpret_cast<const uint16_t*>(base + i * 0x14) == id) {
          memcpy(restrict + 1, base + i * 0x14 + 4, 8 * sizeof(uint16_t));
          break;
        }
    const uint32_t nl = *reinterpret_cast<uint32_t*>(table + 0x28) & 0x7FFFFFFF;
    const uint8_t* lines = *reinterpret_cast<uint8_t**>(table + 0x2C);
    if (nl && nl < 1024 && Readable(lines, nl * 0x14)) {
      int k = 0;
      for (uint16_t line = 0; line < 8 && k < 8; ++line)
        for (uint32_t i = 0; i < nl; ++i) {
          const auto* r = reinterpret_cast<const uint16_t*>(lines + i * 0x14);
          if (r[0] != id || r[1] != line) continue;
          for (int j = 0; j < 8 && k < 8 && r[2 + j] >= 1 && r[2 + j] <= 8; ++j) order[k++] = r[2 + j];
        }
      if (k != 8)  // not a full layout: keep the plain order
        for (int j = 0; j < 8; ++j) order[j] = j + 1;
    }
  }
  auto fits = [&](int s, uint16_t q) {
    return orb[s] == kEmptySlot && levels[s] && (!restrict[s] || QuartzElement(q) == restrict[s]);
  };
  auto equipped = [&](uint16_t q) {
    for (int s = 1; s <= 8; ++s)
      if (orb[s] == q) return true;
    return false;
  };
  bool wanted[8] = {}, used[8] = {};
  for (size_t k = 0; k < n && k < 8; ++k)
    wanted[k] = quartz[k] && (!topUp || (k >= firstNew && !equipped(quartz[k])));
  int placed = 0;
  // Its own slot first (as the game's scenes place it), then any other slot that fits.
  for (size_t k = 0; k < n && k < 8; ++k)
    if (wanted[k] && fits(order[k], quartz[k])) {
      orb[order[k]] = quartz[k];
      used[k] = true;
      ++placed;
    }
  for (size_t k = 0; k < n && k < 8; ++k) {
    if (!wanted[k] || used[k]) continue;
    for (int s = 1; s <= 8; ++s)
      if (fits(s, quartz[k])) {
        orb[s] = quartz[k];
        ++placed;
        break;
      }
  }
  levels[0] = kDone;
  Log("starter quartz for char %u: %d placed%s", id, placed, topUp ? " (completing an earlier version)" : "");
  return placed;
}

bool RebuildArts(uint16_t id) {
  if (!Ready() || id >= kMaxCharId) return false;
  using Getter = void*(__cdecl*)();
  using Rebuild = void(__thiscall*)(void* party, uint32_t id);
  void* party = reinterpret_cast<Getter>(addr::kPartyData)();
  if (!party) return false;
  reinterpret_cast<Rebuild>(addr::kRebuildArts)(party, id);
  return true;
}

bool GiveCraftsIfNone(uint16_t id, const uint16_t* crafts, size_t max) {
  if (!Ready() || id >= kMaxCharId || !crafts || !crafts[0]) return false;
  uint8_t* obj = Obj();
  auto* a = reinterpret_cast<DynArrayU16*>(obj + kOffCraftsA + id * kCraftsStride);
  auto* b = reinterpret_cast<DynArrayU16*>(obj + kOffCraftsB + id * kCraftsStride);
  if ((a->count & ~kNotOwned) || (b->count & ~kNotOwned)) return false;  // keep the player's crafts
  size_t n = 0;
  while (n < max && n < 15 && crafts[n]) ++n;
  for (int list = 0; list < 2; ++list) {
    uint16_t* buf = g_craftBuf[id][list];
    for (size_t i = 0; i < 16; ++i) buf[i] = i < n ? crafts[i] : 0xFFFF;
  }
  a->data = g_craftBuf[id][0];
  a->count = static_cast<uint32_t>(n) | kNotOwned;
  b->data = g_craftBuf[id][1];
  b->count = static_cast<uint32_t>(n) | kNotOwned;
  Log("starter crafts for char %u: %u crafts", id, static_cast<unsigned>(n));
  return true;
}

int UnlockCraftsByLevel(uint16_t id, const uint16_t* crafts, size_t max) {
  if (!Ready() || id >= kMaxCharId || !crafts || !crafts[0]) return 0;
  uint8_t* obj = Obj();
  const uint16_t level = *reinterpret_cast<uint16_t*>(obj + kOffStatsA + id * 0x40 + 18 * 2);
  const std::vector<uint16_t> unlocked = rules::CraftsAtLevel(crafts, max, level);
  auto* lists = reinterpret_cast<DynArrayU16*>(obj + kOffCraftsA + id * kCraftsStride);
  auto* listsB = reinterpret_cast<DynArrayU16*>(obj + kOffCraftsB + id * kCraftsStride);
  int added = 0;
  for (int k = 0; k < 2; ++k) {
    DynArrayU16* a = k == 0 ? lists : listsB;
    const uint32_t n = a->count & ~kNotOwned;
    if (n > 15 || (n && !Readable(a->data, n * 2))) continue;
    std::vector<uint16_t> now(a->data, a->data + n);
    std::vector<uint16_t> missing;
    for (uint16_t c : unlocked)
      if (std::find(now.begin(), now.end(), c) == now.end()) missing.push_back(c);
    if (missing.empty()) continue;
    now.insert(now.end(), missing.begin(), missing.end());
    if (now.size() > 15) now.resize(15);
    uint16_t* buf = g_craftBuf[id][k];
    for (size_t i = 0; i < 16; ++i) buf[i] = i < now.size() ? now[i] : 0xFFFF;
    a->data = buf;
    a->count = static_cast<uint32_t>(now.size()) | kNotOwned;
    if (k == 0) added = static_cast<int>(missing.size());
  }
  if (added) Log("crafts of char %u at level %u: %d learned", id, level, added);
  return added;
}

}  // namespace game
