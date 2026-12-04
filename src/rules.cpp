#include "rules.h"

#include <algorithm>
#include <cctype>

namespace rules {

Party ReserveOf(const Party& party) {
  return party.size() > 4 ? Party(party.begin() + 4, party.end()) : Party{};
}

Party Sanitize(const Party& party) {
  Party out;
  for (auto id : party) {
    if (id >= kMaxCharId) continue;
    bool dup = false;
    for (auto o : out) dup |= o == id;
    if (!dup && out.size() < kMaxParty) out.push_back(id);
  }
  return out;
}

bool Consistent(const Party& party, const Party& reserve) {
  if (party.empty() || party.size() > kMaxParty || Sanitize(party) != party) return false;
  // Exactly the members after slot 4 must be in reserve (in any order).
  Party expected = ReserveOf(party);
  if (reserve.size() != expected.size()) return false;
  for (auto id : reserve) {
    bool found = false;
    for (auto e : expected) found |= e == id;
    if (!found) return false;
  }
  return true;
}

bool SameSet(Party a, Party b) {
  std::sort(a.begin(), a.end());
  std::sort(b.begin(), b.end());
  return a == b;
}

EventKind ClassifyEvent(const std::string& name, uint16_t controlledId) {
  // Horseback: getting on the horse is itself an event (TK_horse), and quest scenes start while
  // riding. Switching then (and back in the middle of mounting) left a rider with no horse,
  // running on foot: on a mount control is always kept.
  if (controlledId != kNone && controlledId >= kMaxCharId) return EventKind::Horseback;
  std::string lower = name;
  for (auto& ch : lower) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
  auto has = [&](const char* s) { return lower.find(s) != std::string::npos; };
  auto starts = [&](const char* s) { return lower.rfind(s, 0) == 0; };
  // Interactions, not cut-scenes: chests (tbox*), items on the ground (LP_dropItem), boxes
  // (LP_mbox00_Get, LP_kbox00_Get)... all "LP_" events. Switching the controlled character in
  // the middle breaks them (chest not opening, item picked up again and again). Same for the
  // controlled character's own actions run as events (AniClimbDown on a ladder: switching in
  // the middle froze the game) and for mounting a horse.
  if (has("horse") || starts("lp_") || starts("_lp_") || starts("ani") || has("climb") || has("tbox") ||
      has("chest") || has("treasure") || has("dropitem"))
    return EventKind::Interaction;
  return EventKind::Scene;
}

std::vector<uint16_t> CraftsAtLevel(const uint16_t* crafts, size_t max, uint16_t level) {
  static const uint16_t kLevels[] = {1, 15, 30, 45, 60, 75, 90, 105};
  std::vector<uint16_t> out;
  if (!crafts) return out;
  size_t normal = 0;
  for (size_t i = 0; i < max && i < 15 && crafts[i]; ++i) {
    const bool sCraft = crafts[i] % 20 >= 16;
    const uint16_t need = sCraft ? 1 : kLevels[std::min<size_t>(normal++, 7)];
    if (level >= need) out.push_back(crafts[i]);
  }
  return out;
}

}  // namespace rules
