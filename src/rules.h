#pragma once
// The mod's decisions that do not touch the game: which party is valid, what a map event is,
// which crafts a level reaches. Pure functions, checked by tests/tests.cpp at every build.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rules {

using Party = std::vector<uint16_t>;

constexpr size_t kMaxParty = 7;      // 4 active + 3 reserve: the formation menu has 7 slots
constexpr uint16_t kMaxCharId = 48;  // the save code loops over 0x30 characters
constexpr uint16_t kNone = 0xFFFF;   // no character

// The game treats the reserve list as "members not fighting": an empty reserve with 7
// members means 7 fighters. The canonical reserve is everyone after the 4th slot.
Party ReserveOf(const Party& party);

// Valid character id (< 48, the game's character table size), no duplicate, at most kMaxParty.
Party Sanitize(const Party& party);

// True if party/reserve are consistent with what the mod would write.
bool Consistent(const Party& party, const Party& reserve);

// Same members, in any order.
bool SameSet(Party a, Party b);

// What a map event (field + 0xE28, e.g. "TU_00_BTL4_WIN") is, for the scene control switch.
enum class EventKind {
  Scene,        // cut-scene: control may go to the story's leader for its duration
  Interaction,  // chest, item, ladder, mounting a horse...: control is kept
  Horseback,    // any event while riding (controlled actor = the horse): control is kept
};

// `controlledId`: character id of the controlled actor (kNone if none; 48 and up = not a
// party member, e.g. the horse, ids 64 to 69).
EventKind ClassifyEvent(const std::string& name, uint16_t controlledId);

// Crafts of a character the story never teaches, reached at `level` (in list order: normal
// crafts at levels 1, 15, 30, 45, 60, 75, 90, 105; S-crafts, t_magic ids ending in 16 to 19 of
// their block of 20, from the start). `crafts` is 0-terminated, at most `max` (and 15) read.
std::vector<uint16_t> CraftsAtLevel(const uint16_t* crafts, size_t max, uint16_t level);

}  // namespace rules
