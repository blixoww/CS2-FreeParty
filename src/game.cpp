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
#include "patch.h"

namespace game {
namespace detail {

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

}  // namespace detail

using namespace detail;

namespace {

alignas(16) uint16_t g_partyBuf[16];
alignas(16) uint16_t g_reserveBuf[16];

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

bool CallActorNoArg(uintptr_t fn, void* actor) {
  // Both start with: push esi; mov esi, ecx; call +0x18 (show) / call 0x4FDCA0 (hide).
  static const uint8_t kPrologue[] = {0x56, 0x8B, 0xF1, 0xE8, 0x18, 0x00, 0x00, 0x00};
  if (!actor || !patch::Matches(fn, kPrologue)) return false;
  using Fn = void(__fastcall*)(void* actor, void* edx);
  reinterpret_cast<Fn>(fn)(actor, nullptr);
  return true;
}

}  // namespace

bool CheckVersion(std::string* why) {
  for (const auto& s : addr::kCode) {
    if (IsBadReadPtr(reinterpret_cast<void*>(s.address), s.size) ||
        !patch::Matches(s.address, reinterpret_cast<const uint8_t*>(s.bytes), s.size)) {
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
  Party p = rules::Sanitize(party);
  if (p.empty()) {
    Log("WriteParty refused: empty/invalid party");
    return;
  }
  Party r;
  for (auto id : reserve)
    for (auto q : p)
      if (q == id) r.push_back(id);
  if (!rules::Consistent(p, r)) r = rules::ReserveOf(p);
  WriteArray(kOffParty, g_partyBuf, p);
  WriteArray(kOffReserve, g_reserveBuf, r);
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
  static const uint8_t kPrologue[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x48, 0xA1, 0x30, 0x06, 0x9F};
  if (!actor || !patch::Matches(addr::kLoadAniScript, kPrologue)) return false;
  using LoadAniFn = void(__fastcall*)(void* actor, void* edx, const char* name, int flag);
  reinterpret_cast<LoadAniFn>(addr::kLoadAniScript)(actor, nullptr, name, 0);
  return true;
}

bool RunActorAni(void* actor, const char* function, int slot) {
  // Actor::PlayAniFunction: thiscall, 9 stack arguments (ret 0x24). Called exactly like the
  // game starts "AniFieldAttack" (0x556D5E): (slot 0, name, 0, 1, 1, 0, -1.0f, 1.0f, 0).
  static const uint8_t kPrologue[] = {0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x45, 0x08, 0x53, 0x56, 0x8B};
  if (!actor || !patch::Matches(addr::kPlayAniFunction, kPrologue)) return false;
  using PlayAniFn = char(__fastcall*)(void* actor, void* edx, int slot, const char* name, int a3, int a4,
                                      int a5, int a6, float f7, float f8, int a9);
  return reinterpret_cast<PlayAniFn>(addr::kPlayAniFunction)(actor, nullptr, slot, function, 0, 1, 1, 0, -1.0f, 1.0f, 0) != 0;
}

bool ShowActor(void* actor) { return CallActorNoArg(addr::kShowActor, actor); }
bool HideActor(void* actor) { return CallActorNoArg(addr::kHideActor, actor); }

}  // namespace game
