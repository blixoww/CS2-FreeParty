#include "anipatch.h"

#include <windows.h>

#include <cstring>

#include "anifile.h"
#include "characters.h"
#include "log.h"

// Ladder clips (docs/ENEMY-CHARACTERS.md, section 2.7). The game climbs a ladder with the scenes
// AniClimbUp / AniClimbDown (scena system.dat), which play the clips FIELD_CLIMB_UP_START,
// FIELD_CLIMB_UP and FIELD_CLIMB_UP_END on the controlled character. Each playable character has
// them in its own field package (C_PLY000_DF1...); Altina, Crow, McBurn and Duvalie do not, and
// climbed standing still. They get the records of a character of the same skeleton family: a
// clip is "<package model>_CLIP_<clip>" inside its package (0x4F8460), so it plays on any
// skeleton of that family, as the shared event packages (C_NPCX98_EV0...) already do.
//
// The records must be there before the game loads the actor's field packages (category 1),
// which LoadAniScript does itself before returning (0x5009A0 -> 0x4F95E0 -> 0x4F8460): the mod
// hooks 0x4F95E0 and redirects AnimeClipTable to a longer copy first.
namespace anipatch {
namespace {

constexpr size_t kRec = 0x44;          // u32 category, package[32], clip[32]; category 0 = end
constexpr uint32_t kFieldCategory = 1;  // field packages, loaded with the actor (like DF1)
const char* const kClimbClips[] = {"FIELD_CLIMB_UP_START", "FIELD_CLIMB_UP", "FIELD_CLIMB_UP_END"};

// Field package whose ladder clips character `id` borrows: the closest build of the same
// skeleton family (the shared packages its table uses: C_NPCX98_* male, C_NPCX99_* female).
const char* ClimbDonor(uint16_t id, const uint8_t* table, size_t n) {
  if (id == 22) return "C_PLY009_DF1";  // Altina: Millium's, the same size
  for (size_t i = 0; i < n; ++i) {
    const char* package = reinterpret_cast<const char*>(table + i * kRec + 4);
    if (strncmp(package, "C_NPCX98_", 9) == 0) return "C_PLY000_DF1";  // Rean's
    if (strncmp(package, "C_NPCX99_", 9) == 0) return "C_PLY003_DF1";  // Laura's
  }
  return nullptr;
}

// 1 = added, 0 = nothing to do (has its own, or not a playable character), -1 = not possible.
int AddClimb(uint8_t* base, uint16_t id, const char** donorOut) {
  if (!base || id >= 48 || !FindChar(id)) return 0;
  Script live;
  if (!ParseHeader(base, &live)) return -1;
  const int fi = FindFunction(live, "AnimeClipTable");
  if (fi < 0) return -1;
  const auto* table = reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(base) + *Entry(live, fi));
  size_t n = 0;
  for (; n < 4096 && *reinterpret_cast<const uint32_t*>(table + n * kRec) != 0; ++n)
    if (strncmp(reinterpret_cast<const char*>(table + n * kRec + 0x24), "FIELD_CLIMB_UP", 32) == 0) return 0;
  if (n >= 4096) return -1;
  const char* donor = ClimbDonor(id, table, n);
  if (!donor) return -1;
  Bytes copy(table, table + n * kRec);
  for (const char* clip : kClimbClips) {
    uint8_t rec[kRec] = {};
    *reinterpret_cast<uint32_t*>(rec) = kFieldCategory;
    memcpy(rec + 4, donor, strlen(donor));
    memcpy(rec + 0x24, clip, strlen(clip));
    copy.insert(copy.end(), rec, rec + kRec);
  }
  copy.insert(copy.end(), kRec, 0);  // end of the table
  if (!Redirect(live, "AnimeClipTable", copy)) return -1;
  if (donorOut) *donorOut = donor;
  return 1;
}

}  // namespace

bool AddClimbClips(uint8_t* base, uint16_t id) { return AddClimb(base, id, nullptr) >= 0; }

void BeforeFieldPackages(void* actor) {
  if (!actor) return;
  const uint16_t id = *reinterpret_cast<const uint16_t*>(static_cast<const uint8_t*>(actor) + 0x3C4);
  if (id >= 48 || !FindChar(id)) return;
  auto* base = static_cast<uint8_t*>(const_cast<void*>(HolderScript(actor)));
  if (!base || IsBadReadPtr(base, 0x40)) return;
  const char* donor = nullptr;
  const int r = AddClimb(base, id, &donor);
  static bool s_logged[48] = {};
  if (r != 0 && !s_logged[id]) {
    s_logged[id] = true;
    if (r > 0) Log("ladder: char %u given the climbing clips of %s", id, donor);
    else Log("ladder: char %u has no climbing clips and could not be given any", id);
  }
}

}  // namespace anipatch
