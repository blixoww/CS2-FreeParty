#include "hook.h"

#include <windows.h>

#include <psapi.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

#include "addresses.h"
#include "anipatch.h"
#include "log.h"
#include "patch.h"

namespace hook {
namespace {

// Field::SyncPartyActors(), thiscall, no stack argument. Prologue:
//   55          push ebp
//   8B EC       mov ebp, esp
//   6A FF       push -1          <- 5 bytes, replaced by a jmp to SyncHook
using addr::kSyncPartyActors;
const uint8_t kPrologue[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};

// thiscall (this in ecx, callee cleans no stack arg) == fastcall with a dummy edx.
using SyncFn = void(__fastcall*)(void* field, void* edx);
SyncFn g_original = nullptr;  // trampoline: the 5 original bytes, then jmp back
bool g_installed = false;
game::Party g_preload;  // main thread only

void __fastcall SyncHook(void* field, void* edx) {
  // Field model fixes (Duvalie's outfit) before the actors are made: loading a save right after
  // the game starts creates them before the mod's first tick.
  game::EnsureModelFixes();
  game::WithPartyExtended(g_preload, [&] { g_original(field, edx); });
  PROCESS_MEMORY_COUNTERS pmc = {sizeof(pmc)};
  K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
  Log("actor sync: %u characters kept loaded, game memory %u MB", static_cast<unsigned>(g_preload.size()),
      static_cast<unsigned>(pmc.PagefileUsage >> 20));
}

}  // namespace

bool InstallPartyActorHook() {
  if (g_installed) return true;
  void* tramp = patch::InstallHook(kSyncPartyActors, kPrologue, reinterpret_cast<void*>(&SyncHook), "actor hook");
  if (!tramp) return false;
  g_original = reinterpret_cast<SyncFn>(tramp);
  g_installed = true;
  return true;
}

void SetPreload(const game::Party& ids) { g_preload = ids; }

namespace {
// Actor::LoadAniScript(name, flag), thiscall, ret 8 (0x5009A0): one copy of the script per
// actor, on the field and in battle. Prologue: 55 / 8B EC / 83 EC 48 (6 bytes) -> jmp + nop.
using addr::kLoadAniScript;
const uint8_t kLoadPrologue[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x48};
using LoadFn = uint32_t(__fastcall*)(void* actor, void* edx, const char* name, uint32_t flag);
LoadFn g_loadOriginal = nullptr;

uint32_t __fastcall LoadHook(void* actor, void* edx, const char* name, uint32_t flag) {
  const uint32_t r = g_loadOriginal(actor, edx, name, flag);
  anipatch::OnScriptLoaded(actor, name);
  return r;
}
}  // namespace

bool InstallScriptLoadHook() {
  if (g_loadOriginal) return true;
  void* tramp = patch::InstallHook(kLoadAniScript, kLoadPrologue, reinterpret_cast<void*>(&LoadHook), "script hook");
  if (!tramp) return false;
  g_loadOriginal = reinterpret_cast<LoadFn>(tramp);
  return true;
}

namespace {
// Actor: loads the packages of its AnimeClipTable (field ones, category 1), thiscall, ret 4
// (0x4F95E0, called by LoadAniScript and on a change of look). Prologue: 55 / 8B EC / 53 / 56.
const uint8_t kPackagesPrologue[5] = {0x55, 0x8B, 0xEC, 0x53, 0x56};
using PackagesFn = void(__fastcall*)(void* actor, void* edx, const char* model);
PackagesFn g_packagesOriginal = nullptr;

void __fastcall PackagesHook(void* actor, void* edx, const char* model) {
  anipatch::BeforeFieldPackages(actor);  // ladder clips first, so that their package is loaded too
  g_packagesOriginal(actor, edx, model);
}
}  // namespace

bool InstallFieldPackagesHook() {
  if (g_packagesOriginal) return true;
  void* tramp = patch::InstallHook(addr::kLoadFieldPackages, kPackagesPrologue, reinterpret_cast<void*>(&PackagesHook),
                                   "field packages hook");
  if (!tramp) return false;
  g_packagesOriginal = reinterpret_cast<PackagesFn>(tramp);
  return true;
}

namespace {
void __cdecl GameDebugPrintf(int level, const char* fmt, ...) {
  static char last[512];
  static int lines = 0;
  if (lines > 5000 || !fmt) return;
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  size_t n = strlen(buf);
  while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
  if (!n || strcmp(buf, last) == 0) return;
  memcpy(last, buf, n + 1);
  ++lines;
  Log("[jeu %d] %s", level, buf);
}
}  // namespace

bool InstallGameDebugLog() {
  static const uint8_t kPrologue[] = {0x55, 0x8B, 0xEC, 0xB8, 0x04, 0x40, 0x00, 0x00};
  return patch::Replace(addr::kDebugPrintf, kPrologue, reinterpret_cast<void*>(&GameDebugPrintf),
                        "game debug log (sent to this file)");
}

bool ChangeLeader(uint16_t id) {
  static const uint8_t kPrologue[] = {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x66, 0x39, 0x81, 0x48, 0x61};
  using ChangeLeaderFn = void(__fastcall*)(void* field, void* edx, uint32_t id);
  if (!g_installed || id >= 48 || !patch::Matches(addr::kChangeLeader, kPrologue)) return false;
  auto* field = static_cast<uint8_t*>(game::FieldObject());
  if (!field) return false;
  // Only to a character that has an actor on this map (otherwise control would be lost).
  uint32_t n = *reinterpret_cast<uint16_t*>(field + 0xA90);
  auto** actors = *reinterpret_cast<uint8_t***>(field + 0xA94);
  bool hasActor = false;
  for (uint32_t i = 0; i < n && i < 0x90 && !hasActor; ++i)
    hasActor = actors[i] && *reinterpret_cast<uint16_t*>(actors[i] + 0x3C4) == id;
  if (!hasActor) return false;
  reinterpret_cast<ChangeLeaderFn>(addr::kChangeLeader)(field, nullptr, id);
  return true;
}

bool EnsureLeaderInParty(const game::Party& party) {
  if (party.empty()) return false;
  const uint16_t leader = game::FieldLeader();
  for (size_t i = 0; i < party.size() && i < 4; ++i)
    if (party[i] == leader) return false;  // already one of the active members
  Log("controlled character %u not in the active members: control goes to %u", leader, party[0]);
  return ChangeLeader(party[0]);
}

int ReleaseActorsExcept(const game::Party& keep) {
  // Field::releaseCharacter(actor): thiscall, 1 stack argument.
  static const uint8_t kReleasePrologue[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x54};
  using ReleaseFn = void(__fastcall*)(void* field, void* edx, void* actor);
  if (!g_installed || !patch::Matches(addr::kReleaseCharacter, kReleasePrologue)) return 0;
  auto* field = static_cast<uint8_t*>(game::FieldObject());
  if (!field) return 0;

  const uint16_t leader = *reinterpret_cast<uint16_t*>(field + 0x6148);
  void* player = *reinterpret_cast<void**>(field + 0xB34);
  void* camera = *reinterpret_cast<void**>(field + 0xB38);

  // Collect first: releasing changes the list.
  std::vector<void*> victims;
  uint32_t n = *reinterpret_cast<uint16_t*>(field + 0xA90);
  auto** actors = *reinterpret_cast<uint8_t***>(field + 0xA94);
  for (uint32_t i = 0; i < n && i < 0x90; ++i) {
    uint8_t* a = actors[i];
    if (!a || a == player || a == camera) continue;
    if (a[0x3C8] != 1) continue;  // not created for the party (scene / NPC actor)
    uint16_t id = *reinterpret_cast<uint16_t*>(a + 0x3C4);
    if (id >= 48 || id == leader) continue;
    bool needed = false;
    for (auto k : keep) needed |= k == id;
    if (!needed) victims.push_back(a);
  }
  int released = 0;
  for (void* a : victims) {
    // Still in the engine's list? Releasing an earlier one may have freed this one.
    bool present = false;
    uint32_t count = *reinterpret_cast<uint16_t*>(field + 0xA90);
    auto** list = *reinterpret_cast<uint8_t***>(field + 0xA94);
    for (uint32_t i = 0; list && i < count && i < 0x90 && !present; ++i) present = list[i] == a;
    if (!present) continue;
    Log("releasing actor of char %u (no longer needed)",
        *reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(a) + 0x3C4));
    reinterpret_cast<ReleaseFn>(addr::kReleaseCharacter)(field, nullptr, a);
    ++released;
  }
  return released;
}

bool RefreshFieldActors() {
  if (!g_installed || !game::Ready()) return false;
  void* field = game::FieldObject();
  if (!field) return false;
  // Through the patched entry, so the preload list applies too.
  reinterpret_cast<SyncFn>(kSyncPartyActors)(field, nullptr);
  return true;
}

}  // namespace hook
