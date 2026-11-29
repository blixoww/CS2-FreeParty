#include "game.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "characters.h"
#include "log.h"

namespace game {
namespace {

// --- ed8_2_PC_US.exe (Steam, md5 a970b1eeabfde716156db0dab17d7ef3), no ASLR ---------
constexpr uintptr_t kGameObjectPtr = 0xA7D454;  // global pointer to the game object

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
constexpr uint16_t kMaxCharId = 48;  // the save code loops over 0x30 characters

// Bit 31 of a dyn array count tells the game "not owned, do not free" (seen at 0x51C55C).
constexpr uint32_t kNotOwned = 0x80000000u;

struct DynArrayU16 {
  uint32_t count;
  uint16_t* data;
};

struct Signature {
  uintptr_t address;
  const char* bytes;
  size_t size;
};

// Code we rely on; if any of it differs, the exe is not the expected build.
const Signature kSignatures[] = {
    {0x57A9F0, "\x55\x8B\xEC\x8B\x91\x9C\x25\x18\x00", 9},  // IsInParty: [ecx+0x18259C]
    {0x60AF20, "\x8B\x0D\x54\xD4\xA7\x00", 6},              // mov ecx, [0xA7D454]
    {0x56FDB2, "\x66\x89\x84\x4F\x6A\x04\x00\x00", 8},      // save: party -> block+0x46A
    // Start of every engine function the mod calls (field attacks, actors, effects...).
    {0x4DB220, "\x55\x8B\xEC\xF3\x0F\x10\x45\x08\xF3\x0F", 10},  // camera shake
    {0x4FDC80, "\x56\x8B\xF1\xE8\x18\x00\x00\x00\x81\x8E", 10},  // HideActor
    {0x4FDDE0, "\x56\x8B\xF1\xE8\x18\x00\x00\x00\x81\xA6", 10},  // ShowActor
    {0x5005F0, "\x8B\x81\x90\x09\x00\x00\x85\xC0\x74\x0F", 10},  // "special monster" test
    {0x500630, "\x55\x8B\xEC\x83\xEC\x44\xA1\x30\x06\x9F", 10},  // "much weaker monster" test
    {0x5009A0, "\x55\x8B\xEC\x83\xEC\x48\xA1\x30\x06\x9F", 10},  // LoadAniScript
    {0x501590, "\x55\x8B\xEC\x56\x8B\xF1\x0F\xB7\x86\x9A", 10},  // set actor state
    {0x501760, "\x55\x8B\xEC\x51\x8B\x45\x08\x53\x56\x8B", 10},  // PlayAniFunction
    {0x504220, "\x55\x8B\xEC\x8B\x89\xFC\x09\x00\x00\x85", 10},  // defeated monster disappears
    {0x5283E0, "\x55\x8B\xEC\x53\x57\x8B\x7D\x1C\x8B\xD9", 10},  // play an effect
    {0x5335F0, "\xA1\x54\xD4\xA7\x00\x8B\x80\xC8\x09\x00", 10},  // shake target getter
    {0x533600, "\xA1\x54\xD4\xA7\x00\x05\xF0\x26\x00\x00", 10},  // effect manager getter
    {0x54D780, "\x55\x8B\xEC\x83\xEC\x54\xA1\x30\x06\x9F", 10},  // defeated monster rewards
    {0x555980, "\x55\x8B\xEC\x8B\x45\x08\x66\x39\x81\x48", 10},  // ChangeLeader
    {0x57C9D0, "\x55\x8B\xEC\x56\x8B\x75\x08\xB8\xFF\xFF", 10},  // play a sound
    {0x5828C0, "\x55\x8B\xEC\x8B\x45\x08\x83\xF8\x01\x75", 10},  // pad vibration
    {0x6079E0, "\x55\x8B\xEC\x56\x8B\x75\x08\x85\xF6\x74", 10},  // defeated monster flags
    {0x444A00, "\x55\x8B\xEC\x83\xEC\x14\x56\x8B\xF1\x8D", 10},  // object radius
    {0x541F10, "\x55\x8B\xEC\x83\xEC\x40\x53\x57\x8B\x7D", 10},  // line of sight
    {0x552430, "\x55\x8B\xEC\x83\xEC\x60\x53\x56\x57\x68", 10},  // break a field object
    {0x5960E0, "\x55\x8B\xEC\x83\xEC\x18\x53\x56\x8B\x75", 10},  // rebuild a character's arts
    {0x533630, "\xA1\x54\xD4\xA7\x00\x05\xE8\x37\x18\x00", 10},  // party data getter
};

alignas(16) uint16_t g_partyBuf[16];
alignas(16) uint16_t g_reserveBuf[16];
alignas(16) uint16_t g_craftBuf[kMaxCharId][2][16];

uint8_t* Obj() { return *reinterpret_cast<uint8_t**>(kGameObjectPtr); }

// Never dereference a pointer that is not committed, readable memory.
// One byte of each page of the range is read through ReadProcessMemory on our own process: it
// fails cleanly on memory that is not readable, without any exception. Not VirtualQuery: on
// the game's large regions it walks the whole region, about 2.7 ms per call (measured), which
// cost 20 to 25 ms of the game's frame time on each tick.
bool Readable(const void* p, size_t n) {
  if (!p) return false;
  const uintptr_t first = reinterpret_cast<uintptr_t>(p);
  const uintptr_t last = first + (n ? n - 1 : 0);
  if (last < first) return false;
  char byte;
  SIZE_T got = 0;
  for (uintptr_t page = first;; page = (page | 0xFFF) + 1) {
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(page), &byte, 1, &got) || got != 1)
      return false;
    if ((page | 0xFFF) >= last) return true;
  }
}

Party ReadArray(uint32_t off) {
  Party out;
  uint8_t* obj = Obj();
  if (!obj) return out;
  auto* arr = reinterpret_cast<DynArrayU16*>(obj + off);
  uint32_t n = arr->count & ~kNotOwned;
  if (!arr->data || n > 16 || !Readable(arr->data, n * 2)) return out;
  out.assign(arr->data, arr->data + n);
  return out;
}

void WriteArray(uint32_t off, uint16_t* buf, const Party& ids) {
  auto* arr = reinterpret_cast<DynArrayU16*>(Obj() + off);
  size_t n = ids.size() < 16 ? ids.size() : 16;
  for (size_t i = 0; i < 16; ++i) buf[i] = i < n ? ids[i] : 0xFFFF;
  if (n == 0) {
    arr->count = 0;
    arr->data = nullptr;  // an empty array is {0, null} in the game too
    return;
  }
  arr->data = buf;
  arr->count = static_cast<uint32_t>(n) | kNotOwned;
}

}  // namespace

bool CheckVersion(std::string* why) {
  for (const auto& s : kSignatures) {
    if (IsBadReadPtr(reinterpret_cast<void*>(s.address), s.size) ||
        memcmp(reinterpret_cast<void*>(s.address), s.bytes, s.size) != 0) {
      char msg[128];
      wsprintfA(msg, "signature mismatch at 0x%08X", static_cast<unsigned>(s.address));
      if (why) *why = msg;
      return false;
    }
  }
  return true;
}

bool Ready() { return Obj() != nullptr; }

bool AltPartyActive() {
  uint8_t* obj = Obj();
  return obj && obj[kOffAltModeA] == 0 && (obj[kOffAltModeB] & 2) != 0;
}

Party ReadParty() { return ReadArray(kOffParty); }
Party ReadReserve() { return ReadArray(kOffReserve); }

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

void WriteParty(const Party& party, const Party& reserve, bool fromGame) {
  if (!Ready()) return;
  if (fromGame) {
    // Putting back exactly what the game itself had: no filtering.
    if (party.empty() || party.size() > 16 || reserve.size() > 16) return;
    WriteArray(kOffParty, g_partyBuf, party);
    WriteArray(kOffReserve, g_reserveBuf, reserve);
    return;
  }
  // Refuse anything that would put the game in a state it never produces itself.
  Party p = Sanitize(party);
  if (p.empty()) {
    Log("WriteParty refused: empty/invalid party");
    return;
  }
  Party r;
  for (auto id : reserve)
    for (auto q : p)
      if (q == id) r.push_back(id);
  if (!Consistent(p, r)) r = ReserveOf(p);
  WriteArray(kOffParty, g_partyBuf, p);
  WriteArray(kOffReserve, g_reserveBuf, r);
}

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

uint16_t ControlledCharId(void** actorOut) {
  auto* field = static_cast<uint8_t*>(FieldObject());
  if (actorOut) *actorOut = nullptr;
  if (!field) return 0xFFFF;
  uint8_t* actor = *reinterpret_cast<uint8_t**>(field + 0xB34);
  if (!Readable(actor + kActorCharId, 2)) return 0xFFFF;
  if (actorOut) *actorOut = actor;
  return *reinterpret_cast<uint16_t*>(actor + kActorCharId);
}

void* FindFieldActor(uint16_t id) {
  auto* field = static_cast<uint8_t*>(FieldObject());
  if (!field) return nullptr;
  uint32_t n = *reinterpret_cast<uint16_t*>(field + kFieldActorCount);
  auto** actors = *reinterpret_cast<uint8_t***>(field + kFieldActorList);
  if (n > 0x90 || !Readable(actors, n * sizeof(void*))) return nullptr;
  for (uint32_t i = 0; i < n; ++i)
    if (Readable(actors[i] + kActorCharId, 2) && *reinterpret_cast<uint16_t*>(actors[i] + kActorCharId) == id)
      return actors[i];
  return nullptr;
}

bool LoadActorAniScript(void* actor, const char* name) {
  constexpr uintptr_t kLoadAni = 0x5009A0;  // thiscall(actor, const char* name, int), ret 8
  static const uint8_t kPrologue[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x48, 0xA1, 0x30, 0x06, 0x9F};
  if (!actor || memcmp(reinterpret_cast<void*>(kLoadAni), kPrologue, sizeof(kPrologue)) != 0) return false;
  using LoadAniFn = void(__fastcall*)(void* actor, void* edx, const char* name, int flag);
  reinterpret_cast<LoadAniFn>(kLoadAni)(actor, nullptr, name, 0);
  return true;
}

namespace {
bool CallActorNoArg(uintptr_t fn, void* actor) {
  // Both start with: push esi; mov esi, ecx; call +0x18 (show) / call 0x4FDCA0 (hide).
  static const uint8_t kPrologue[] = {0x56, 0x8B, 0xF1, 0xE8, 0x18, 0x00, 0x00, 0x00};
  if (!actor || memcmp(reinterpret_cast<void*>(fn), kPrologue, sizeof(kPrologue)) != 0) return false;
  using Fn = void(__fastcall*)(void* actor, void* edx);
  reinterpret_cast<Fn>(fn)(actor, nullptr);
  return true;
}
}  // namespace

bool ShowActor(void* actor) { return CallActorNoArg(0x4FDDE0, actor); }
bool HideActor(void* actor) { return CallActorNoArg(0x4FDC80, actor); }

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
}  // namespace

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

namespace {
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
  for (const auto& c : kEnemyCrafts)
    if (!find(c.id) && find(c.base)) todo.push_back(&c);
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
  for (const auto& w : kEnemyWeapons) {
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
  for (const auto& f : kModelFixes) {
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
  void* party = reinterpret_cast<Getter>(0x533630)();
  if (!party) return false;
  reinterpret_cast<Rebuild>(0x5960E0)(party, id);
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

namespace {
const uint8_t* ReachRecord(uint16_t id) {
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + 0x108318);
  if (!table || !Readable(table + 0x28, 8)) return nullptr;
  const uint32_t n = *reinterpret_cast<uint32_t*>(table + 0x28) & 0x7FFFFFFF;
  const uint8_t* data = *reinterpret_cast<uint8_t**>(table + 0x2C);
  if (!data || n > 512 || !Readable(data, n * 0x28)) return nullptr;
  for (uint32_t i = 0; i < n; ++i)
    if (*reinterpret_cast<const uint16_t*>(data + i * 0x28) == id) return data + i * 0x28;
  return nullptr;
}
}  // namespace

namespace {
// What the game adds when an attack lands (0x538B00, after the state change): a hit spark on
// the monster's side facing the attacker, the stun effect when stunned, a camera shake and
// the pad vibration.
void HitFeedback(uint8_t* m, const float* attacker, int state, bool strong) {
  auto* game = Obj();
  const auto* q = reinterpret_cast<const float*>(m + 0xDC);
  const float radius = *reinterpret_cast<const float*>(m + 0x2AC);
  const float height = *reinterpret_cast<const float*>(m + 0x2A8);
  float dx = attacker[0] - q[0], dz = attacker[2] - q[2];
  const float len = sqrtf(dx * dx + dz * dz);
  if (len > 0.001f) { dx /= len; dz /= len; }
  auto jitter = [] { return (static_cast<float>(rand() % 201) - 100.0f) / 1000.0f; };  // +-0.1
  float pos[3] = {q[0] + dx * radius * 0.5f + jitter(), q[1] + height * 0.5f + jitter(),
                  q[2] + dz * radius * 0.5f + jitter()};
  float scale[3] = {0.3f, 0.3f, 0.3f};

  using Getter = void*(__cdecl*)();
  using PlayEffect = void*(__thiscall*)(void* mgr, void*, void*, float* pos, void*, float* scale, void* effect,
                                        void*, void*, void*, void*, void*, void*, void*);
  using Shake = void(__thiscall*)(void* camera, float, float, float, float, float);
  using Vibrate = void(__thiscall*)(void* game, int kind, int);
  void* effects = reinterpret_cast<Getter>(0x533600)();
  void* spark = *reinterpret_cast<void**>(game + 0x1057B8);
  void* stunned = *reinterpret_cast<void**>(game + 0x1057C8);
  if (effects && spark)
    reinterpret_cast<PlayEffect>(0x5283E0)(effects, nullptr, nullptr, pos, nullptr, scale, spark, nullptr, nullptr,
                                          nullptr, nullptr, nullptr, nullptr, nullptr);
  if (effects && stunned && (state == 6 || state == 8))
    reinterpret_cast<PlayEffect>(0x5283E0)(effects, nullptr, nullptr, pos, nullptr, nullptr, stunned, nullptr,
                                          nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
  if (void* camera = reinterpret_cast<Getter>(0x5335F0)()) {
    if (strong) reinterpret_cast<Shake>(0x4DB220)(camera, 0.1f, 0.2f, 0.1f, 0.0f, 0.2f);
    else reinterpret_cast<Shake>(0x4DB220)(camera, 0.05f, 0.05f, 0.05f, 0.0f, 0.1f);
  }
  reinterpret_cast<Vibrate>(0x5828C0)(game, strong ? 3 : 1, 0);
}

// What the game plays when a field attack defeats a monster: its "defeated" effect at full
// size on the monster's body (model matrix at [+0x96C] + 0x10, else its position), and the
// strong camera shake.
void DefeatFeedback(uint8_t* m) {
  auto* game = Obj();
  float pos[3];
  auto* model = *reinterpret_cast<uint8_t**>(m + 0x96C);
  memcpy(pos, model && Readable(model + 0x40, 12) ? model + 0x40 : m + 0xDC, sizeof(pos));
  float scale[3] = {1.0f, 1.0f, 1.0f};
  using Getter = void*(__cdecl*)();
  using PlayEffect = void*(__thiscall*)(void* mgr, void*, void*, float* pos, void*, float* scale, void* effect,
                                        void*, void*, void*, void*, void*, uintptr_t, void*);
  using Shake = void(__thiscall*)(void* camera, float, float, float, float, float);
  void* effects = reinterpret_cast<Getter>(0x533600)();
  void* defeated = *reinterpret_cast<void**>(game + 0x1057BC);
  if (effects && defeated)
    reinterpret_cast<PlayEffect>(0x5283E0)(effects, nullptr, nullptr, pos, nullptr, scale, defeated, nullptr,
                                          nullptr, nullptr, nullptr, nullptr, 0x100, nullptr);
  if (void* camera = reinterpret_cast<Getter>(0x5335F0)())
    reinterpret_cast<Shake>(0x4DB220)(camera, 0.1f, 0.2f, 0.1f, 0.0f, 0.2f);
}
}  // namespace

bool HitFieldMonster(void* monster, uint16_t attackerId) {
  auto* m = static_cast<uint8_t*>(monster);
  auto* field = static_cast<uint8_t*>(FieldObject());
  const uint8_t* rec = ReachRecord(attackerId);
  if (!m || !field || !rec || !Readable(m, 0xA10)) return false;
  // Still on the map (the pointer may be stale) and a monster symbol the game would test.
  const uint16_t mid = *reinterpret_cast<uint16_t*>(m + kActorCharId);
  if (FindFieldActor(mid) != m || m[0x3C8] != 2) return false;
  const uint32_t flags = *reinterpret_cast<uint32_t*>(m + 0x3D4);
  const uint16_t st = *reinterpret_cast<uint16_t*>(m + 0x998);
  if (!(flags & 4) || (flags & 1)) return false;
  if (st != 6 && (flags & 0xA3)) return false;
  auto* player = *reinterpret_cast<uint8_t**>(field + 0xB34);
  if (!player) return false;
  const auto* p = reinterpret_cast<const float*>(player + 0xDC);
  const auto* q = reinterpret_cast<const float*>(m + 0xDC);
  const float reach = *reinterpret_cast<const float*>(rec + 8);
  const float radius = *reinterpret_cast<const float*>(m + 0x2AC);
  const float dx = q[0] - p[0], dz = q[2] - p[2];
  const float limit = reach + radius + 1.0f;
  if (fabsf(q[1] - p[1]) > 2.0f || dx * dx + dz * dz > limit * limit) return false;

  using Thiscall0 = bool(__thiscall*)(void*);
  using WeakTest = bool(__thiscall*)(void* monster, void* player, int);
  using SetState = void(__thiscall*)(void* actor, int state, int force);
  const bool weak = reinterpret_cast<WeakTest>(0x500630)(m, player, 0);   // big level gap
  const bool special = reinterpret_cast<Thiscall0>(0x5005F0)(m);
  auto* data = *reinterpret_cast<int**>(m + 0xA00);
  const bool boss = data && *data == 2;
  const uint8_t step = field[0x6158] < 2 ? field[0x6158] : 0;
  const uint8_t* chance = rec + 0x10 + 12 * step;

  int state = 0;
  float time = *reinterpret_cast<const float*>(chance + 4);
  const char* what = "";
  if (weak && !special && !boss) {
    if (st == 6 && !(flags & 0x20000000)) {
      // Already stunned and far weaker: defeated on the spot, with its rewards.
      DefeatFeedback(m);
      using Cdecl2 = void(__cdecl*)(void*, int);
      using Remove = void(__thiscall*)(void* actor, int, int);
      using Defeat = void(__thiscall*)(void* field, void* player, void* monster);
      reinterpret_cast<Cdecl2>(0x6079E0)(m, 0xA2);
      reinterpret_cast<Remove>(0x504220)(m, 0xFF, 0);
      reinterpret_cast<Defeat>(0x54D780)(field, player, m);
      what = "defeated";
    } else if (st != 6) {
      state = 6;
      time = 3.0f;
      what = "stunned (level gap)";
    }
  } else if (st != 6 && st != 8) {
    state = (flags & 0x40000000) ? 0 : 7;
    what = "hit";
    if (!special && !boss) {
      // Hit from behind: the attacker is on the far side of the monster's facing.
      const float yaw = *reinterpret_cast<const float*>(m + 0xF0);
      const float len = sqrtf(dx * dx + dz * dz);
      const float dot = len > 0.001f ? (sinf(yaw) * -dx + cosf(yaw) * -dz) / len : 1.0f;
      if (dot < 0.0f) {
        state = 8;
        time = 1.5f;
        what = "stunned (from behind)";
      } else {
        state = 7;
        const uint8_t kind = chance[8], percent = chance[9];
        if (static_cast<uint32_t>(rand()) % 100 < percent) {
          if (kind == 1) { state = 6; time = 3.0f; what = "stunned (chance)"; }
          else if (kind == 2) { state = 8; time = 1.5f; what = "stunned (chance)"; }
        }
      }
    }
  }
  if (!*what) return false;
  if (state) HitFeedback(m, p, state, state == 6 || state == 8);
  if (state) {
    *reinterpret_cast<uint16_t*>(m + 0x99A) = static_cast<uint16_t>(state);
    reinterpret_cast<SetState>(0x501590)(m, state, 1);
    *reinterpret_cast<float*>(m + 0x9A8) = time;
  }
  // The blow's sound (the game plays it from the hit; the stun has its own).
  using PlaySe = void(__thiscall*)(void* game, int id, float volume, float, float, float, int, int, int, int, int);
  reinterpret_cast<PlaySe>(0x57C9D0)(Obj(), 0x36CB, 1.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, 0);
  Log("field attack: char %u -> monster %u %s (state %d, %.1f s)", attackerId, mid, what, state, time);
  return true;
}

bool RunActorAni(void* actor, const char* function, int slot) {
  // Actor::PlayAniFunction: thiscall, 9 stack arguments (ret 0x24). Called exactly like the
  // game starts "AniFieldAttack" (0x556D5E): (slot 0, name, 0, 1, 1, 0, -1.0f, 1.0f, 0).
  constexpr uintptr_t kPlayAni = 0x501760;
  static const uint8_t kPrologue[] = {0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x45, 0x08, 0x53, 0x56, 0x8B};
  if (!actor || memcmp(reinterpret_cast<void*>(kPlayAni), kPrologue, sizeof(kPrologue)) != 0) return false;
  using PlayAniFn = char(__fastcall*)(void* actor, void* edx, int slot, const char* name, int a3, int a4,
                                      int a5, int a6, float f7, float f8, int a9);
  return reinterpret_cast<PlayAniFn>(kPlayAni)(actor, nullptr, slot, function, 0, 1, 1, 0, -1.0f, 1.0f, 0) != 0;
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
  static const uint16_t kLevels[] = {1, 15, 30, 45, 60, 75, 90, 105};
  if (!Ready() || id >= kMaxCharId || !crafts || !crafts[0]) return 0;
  uint8_t* obj = Obj();
  const uint16_t level = *reinterpret_cast<uint16_t*>(obj + kOffStatsA + id * 0x40 + 18 * 2);
  std::vector<uint16_t> unlocked;
  size_t normal = 0;
  for (size_t i = 0; i < max && i < 15 && crafts[i]; ++i) {
    const bool sCraft = crafts[i] % 20 >= 16;
    const uint16_t need = sCraft ? 1 : kLevels[std::min<size_t>(normal++, 7)];
    if (level >= need) unlocked.push_back(crafts[i]);
  }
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

int PartyActorCount() {
  auto* field = static_cast<uint8_t*>(FieldObject());
  if (!field || !Readable(field + kFieldActorCount, 8)) return -1;
  uint32_t n = *reinterpret_cast<uint16_t*>(field + kFieldActorCount);
  auto** actors = *reinterpret_cast<uint8_t***>(field + kFieldActorList);
  if (n > 0x90 || (n && !Readable(actors, n * sizeof(void*)))) return -1;
  int count = 0;
  for (uint32_t i = 0; i < n; ++i)
    count += actors[i] && Readable(actors[i] + 0x3C8, 1) && actors[i][0x3C8] == 1;
  return count;
}

bool HitFieldObject(uint16_t attackerId) {
  auto* field = static_cast<uint8_t*>(FieldObject());
  const uint8_t* rec = ReachRecord(attackerId);
  if (!field || !rec || !Readable(field + 0xA98, 8)) return false;
  auto* player = *reinterpret_cast<uint8_t**>(field + 0xB34);
  if (!player || !Readable(player, 0x100)) return false;
  const uint32_t n = *reinterpret_cast<uint32_t*>(field + 0xA98) & 0x7FFFFFFF;
  auto** objs = *reinterpret_cast<uint8_t***>(field + 0xA9C);
  if (!n || n > 0x400 || !Readable(objs, n * sizeof(void*))) return false;

  using Radius = float(__thiscall*)(void* obj);
  using InSight = bool(__thiscall*)(void* field, void* from, void* to);
  using Break = void(__thiscall*)(void* field, void* obj, int bonus, float x, float y, float z, float w);
  using Name = const char*(__thiscall*)(void* obj);

  const auto* p = reinterpret_cast<const float*>(player + 0xDC);
  const float yaw = *reinterpret_cast<const float*>(player + 0xF0);
  const float fx = sinf(yaw), fz = cosf(yaw);  // facing
  const float reach = *reinterpret_cast<const float*>(rec + 8);
  uint8_t* best = nullptr;
  float bestD2 = 0.0f, bestRadius = 0.0f;
  for (uint32_t i = 0; i < n; ++i) {
    uint8_t* o = objs[i];
    if (!o || !Readable(o, 0x2D0)) continue;
    const uint32_t flags = *reinterpret_cast<uint32_t*>(o + 0x2B4);
    const uint16_t kind = *reinterpret_cast<uint16_t*>(o + 0x2C4);
    if (*reinterpret_cast<int*>(o + 0x110) != 2 || !(flags & 1) || !(flags & 0x800) || (flags & 0x1000))
      continue;
    if (kind == 5 || kind == 6) continue;  // special shapes, tested differently by the game
    const auto* q = reinterpret_cast<const float*>(o + 0xDC);
    const float dx = q[0] - p[0], dz = q[2] - p[2];
    const float d2 = dx * dx + dz * dz;
    const float radius = reinterpret_cast<Radius>(0x444A00)(o);
    const float limit = reach + radius + 0.5f;
    if (fabsf(q[1] - p[1]) > 1.5f || d2 > limit * limit) continue;
    if (d2 > 0.25f && dx * fx + dz * fz < 0.0f) continue;  // behind the player
    if (best && d2 >= bestD2) continue;
    if (!reinterpret_cast<InSight>(0x541F10)(field, player, o)) continue;
    best = o;
    bestD2 = d2;
    bestRadius = radius;
  }
  if (!best) return false;

  // Bonus from the object's material (last letter of its name after '_') and the attacker's
  // weapon attribute bytes (reach record + 2), as the game computes it.
  int bonus = 0;
  void** vtable = *reinterpret_cast<void***>(best);
  const char* name = Readable(vtable, 0x20) ? reinterpret_cast<Name>(vtable[7])(best) : nullptr;
  const size_t len = name && Readable(name, 1) ? strlen(name) : 0;
  int material = 5;
  if (len > 2 && name[len - 2] == '_') {
    switch (name[len - 1]) {
      case 'Z': material = 0; break;
      case 'T': material = 1; break;
      case 'S': material = 2; break;
      case 'G': material = 3; break;
    }
  }
  if (material < 4) {
    const uint8_t v = rec[2 + material];
    bonus = v == 10 ? 0x14 : v == 15 ? 0x23 : v == 25 ? 0x64 : 0;
  }
  // Hit point: on the object's side facing the player.
  const auto* q = reinterpret_cast<const float*>(best + 0xDC);
  float dx = p[0] - q[0], dz = p[2] - q[2];
  const float len2 = sqrtf(dx * dx + dz * dz);
  if (len2 > 0.001f) { dx /= len2; dz /= len2; }
  reinterpret_cast<Break>(0x552430)(field, best, bonus, q[0] + dx * bestRadius * 0.5f, q[1],
                                    q[2] + dz * bestRadius * 0.5f, 0.0f);
  Log("field attack: char %u broke object %s (bonus %d)", attackerId, name && len ? name : "?", bonus);
  return true;
}

void* FieldObject() {
  uint8_t* obj = Obj();
  if (!obj) return nullptr;
  uint8_t* field = *reinterpret_cast<uint8_t**>(obj + kOffField);
  return Readable(field + kFieldActorCount, 8) ? field : nullptr;
}

bool EventRunning() {
  auto* field = static_cast<uint8_t*>(FieldObject());
  if (!field || !Readable(field + 0xE28, 0x34)) return false;
  return field[0xE28] != 0 || field[0xE58] != 0;
}

std::string EventName() {
  auto* field = static_cast<uint8_t*>(FieldObject());
  if (!field || !Readable(field + 0xE28, 0x30)) return {};
  const char* p = reinterpret_cast<const char*>(field + 0xE28);
  return std::string(p, strnlen(p, 0x30));
}

bool InBattle() {
  auto* field = static_cast<uint8_t*>(FieldObject());
  return field && *reinterpret_cast<void**>(field + 0x61EC) != nullptr;
}

uint16_t FieldLeader() {
  auto* field = static_cast<uint8_t*>(FieldObject());
  return field ? *reinterpret_cast<uint16_t*>(field + 0x6148) : 0xFFFF;
}

void WithPartyExtended(const Party& extras, const std::function<void()>& fn) {
  static uint16_t buf[32];
  uint8_t* obj = Obj();
  if (!obj) return fn();
  auto* arr = reinterpret_cast<DynArrayU16*>(obj + kOffParty);
  const DynArrayU16 saved = *arr;
  Party all = ReadParty();
  if (all.empty()) return fn();  // title screen / no save: nothing to extend
  const size_t before = all.size();
  for (auto id : extras) {
    if (id >= kMaxCharId || all.size() >= 30) continue;
    bool dup = false;
    for (auto a : all) dup |= a == id;
    if (!dup) all.push_back(id);
  }
  if (all.size() == before) return fn();
  for (size_t i = 0; i < 32; ++i) buf[i] = i < all.size() ? all[i] : 0xFFFF;
  arr->data = buf;
  arr->count = static_cast<uint32_t>(all.size()) | kNotOwned;
  fn();
  *arr = saved;  // the sync only reads the party: the exact previous array goes back
}

int MissingFieldActors(const Party& party) {
  uint8_t* obj = Obj();
  if (!obj) return -1;
  uint8_t* field = *reinterpret_cast<uint8_t**>(obj + kOffField);
  if (!Readable(field + kFieldActorCount, 8)) return -1;
  uint32_t n = *reinterpret_cast<uint16_t*>(field + kFieldActorCount);
  auto** actors = *reinterpret_cast<uint8_t***>(field + kFieldActorList);
  if (n == 0 || n > 0x90 || !Readable(actors, n * sizeof(void*))) return -1;
  int missing = 0;
  for (size_t i = 0; i < party.size() && i < 4; ++i) {
    bool found = false;
    for (uint32_t a = 0; a < n && !found; ++a)
      found = Readable(actors[a] + kActorCharId, 2) &&
              *reinterpret_cast<uint16_t*>(actors[a] + kActorCharId) == party[i];
    missing += !found;
  }
  return missing;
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

}  // namespace game
