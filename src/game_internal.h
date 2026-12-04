#pragma once
// Shared by game.cpp, equipment.cpp, tables.cpp and fieldcombat.cpp (the code behind game.h):
// the game object and the layout of its data. The rest of the mod only uses game.h.
#include <cstddef>
#include <cstdint>

#include "addresses.h"
#include "rules.h"

namespace game {
namespace detail {

// Offsets inside the game object.
constexpr uint32_t kOffParty = 0x18259C;    // dyn array {u32 count|flag, u16* ids}
constexpr uint32_t kOffReserve = 0x1825A4;  // dyn array, reserve order
constexpr uint32_t kOffAltModeA = 0xFF6;    // byte; alt arrays used when ==0 and B&2
constexpr uint32_t kOffAltModeB = 0x1751;   // byte
// Live character data (the save block at +0x108400 is only a snapshot the game rebuilds from
// these when saving, see 0x56F9F0: writing there has no effect in game).
constexpr uint32_t kOffEquip = 0x183804;  // per char: 8 x u16 (weapon, armor, boots, acc1, acc2, ...)
constexpr uint32_t kEquipStride = 0x10;
constexpr uint32_t kOffOrb = 0x1846A4;  // per char: 9 x u16 (master quartz + 8 quartz)
constexpr uint32_t kOrbStride = 0x12;
// Field ("map") object: actors created at map load (see save code at 0x56F575).
constexpr uint32_t kOffField = 0x9C8;          // pointer in the game object
constexpr uint32_t kFieldActorCount = 0xA90;   // u16
constexpr uint32_t kFieldActorList = 0xA94;    // actor* array
constexpr uint32_t kActorCharId = 0x3C4;       // u16 character id in an actor

// Craft lists: per character a dyn array {count|flag, u16*} (stride 8), copied by the save
// code at 0x56FBC0 (15 entries each). A = crafts shown in battle, B = learned crafts.
constexpr uint32_t kOffCraftsA = 0x183B04;
constexpr uint32_t kOffCraftsB = 0x183C84;
constexpr uint32_t kCraftsStride = 8;

// Stats: per character 0x40 bytes (u16 words): [0-1] HP u32, [2-3] max HP u32, [4] EP,
// [5] max EP, [6] CP, [7] max CP, [8] STR, [9] DEF, [10] ATS, [11] ADF, [12..15] SPD/DEX/AGL/MOV,
// [18] level, [20-21] EXP u32. Two copies, both saved (0x56F9F0).
constexpr uint32_t kOffStatsA = 0x180D9C;
constexpr uint32_t kOffStatsB = 0x18199C;
constexpr uint32_t kStatsStride = 0x40;

constexpr uint16_t kEmptySlot = 9999;
constexpr uint16_t kMaxCharId = rules::kMaxCharId;

// Bit 31 of a dyn array count tells the game "not owned, do not free" (seen at 0x51C55C).
constexpr uint32_t kNotOwned = 0x80000000u;

struct DynArrayU16 {
  uint32_t count;
  uint16_t* data;
};

// The game object (null very early at boot).
inline uint8_t* Obj() { return *reinterpret_cast<uint8_t**>(addr::kGameObjectPtr); }

// Never dereference a pointer that is not committed, readable memory.
// One byte of each page of the range is read through ReadProcessMemory on our own process: it
// fails cleanly on memory that is not readable, without any exception. Not VirtualQuery: on
// the game's large regions it walks the whole region, about 2.7 ms per call (measured), which
// cost 20 to 25 ms of the game's frame time on each tick.
bool Readable(const void* p, size_t n);

}  // namespace detail
}  // namespace game
