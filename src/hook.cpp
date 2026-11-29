#include "hook.h"

#include <windows.h>

#include <psapi.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

#include "anipatch.h"
#include "log.h"

namespace hook {
namespace {

// Field::SyncPartyActors(), thiscall, no stack argument. Prologue:
//   55          push ebp
//   8B EC       mov ebp, esp
//   6A FF       push -1          <- 5 bytes, replaced by a jmp to SyncHook
constexpr uintptr_t kSyncPartyActors = 0x553830;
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
  auto* target = reinterpret_cast<uint8_t*>(kSyncPartyActors);
  if (g_installed) return true;
  if (memcmp(target, kPrologue, sizeof(kPrologue)) != 0) {
    Log("actor hook: unexpected bytes at 0x%08X, not installed", static_cast<unsigned>(kSyncPartyActors));
    return false;
  }
  auto* tramp = static_cast<uint8_t*>(
      VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (!tramp) return false;
  memcpy(tramp, target, 5);
  tramp[5] = 0xE9;  // jmp target+5
  *reinterpret_cast<int32_t*>(tramp + 6) = static_cast<int32_t>((target + 5) - (tramp + 10));
  FlushInstructionCache(GetCurrentProcess(), tramp, 16);
  g_original = reinterpret_cast<SyncFn>(tramp);

  DWORD old;
  if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
  uint8_t patch[5] = {0xE9};
  *reinterpret_cast<int32_t*>(patch + 1) =
      static_cast<int32_t>(reinterpret_cast<uint8_t*>(&SyncHook) - (target + 5));
  memcpy(target, patch, 5);
  VirtualProtect(target, 5, old, &old);
  FlushInstructionCache(GetCurrentProcess(), target, 5);
  g_installed = true;
  Log("actor hook installed at 0x%08X", static_cast<unsigned>(kSyncPartyActors));
  return true;
}

void SetPreload(const game::Party& ids) { g_preload = ids; }

namespace {
// Actor::LoadAniScript(name, flag), thiscall, ret 8 (0x5009A0): one copy of the script per
// actor, on the field and in battle. Prologue: 55 / 8B EC / 83 EC 48 (6 bytes) -> jmp + nop.
constexpr uintptr_t kLoadAniScript = 0x5009A0;
const uint8_t kLoadPrologue[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x48};
using LoadFn = uint32_t(__fastcall*)(void* actor, void* edx, const char* name, uint32_t flag);
LoadFn g_loadOriginal = nullptr;

uint32_t __fastcall LoadHook(void* actor, void* edx, const char* name, uint32_t flag) {
  const uint32_t r = g_loadOriginal(actor, edx, name, flag);
  anipatch::OnScriptLoaded(actor, name);
  return r;
}
}  // namespace

namespace {
// ScriptHolder::Load(path, a, b), thiscall, ret 0xC (0x5E24A0): reads an animation script file
// into the holder (+0xB4). Prologue: 55 / 8B EC / 6A FF (5 bytes) -> jmp.
constexpr uintptr_t kReadAniScript = 0x5E24A0;
const uint8_t kReadPrologue[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};
using ReadFn = void*(__fastcall*)(void* holder, void* edx, const char* path, uint32_t a, uint32_t b);
ReadFn g_readOriginal = nullptr;

void* __fastcall ReadHook(void* holder, void* edx, const char* path, uint32_t a, uint32_t b) {
  void* data = g_readOriginal(holder, edx, path, a, b);
  return data ? anipatch::OnScriptFileRead(holder, path, data) : data;
}

bool InstallScriptReadHook() {
  auto* target = reinterpret_cast<uint8_t*>(kReadAniScript);
  if (memcmp(target, kReadPrologue, sizeof(kReadPrologue)) != 0) {
    Log("script read hook: unexpected bytes at 0x%08X, not installed", static_cast<unsigned>(kReadAniScript));
    return false;
  }
  auto* tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (!tramp) return false;
  memcpy(tramp, target, 5);
  tramp[5] = 0xE9;  // jmp target+5
  *reinterpret_cast<int32_t*>(tramp + 6) = static_cast<int32_t>((target + 5) - (tramp + 10));
  FlushInstructionCache(GetCurrentProcess(), tramp, 16);
  g_readOriginal = reinterpret_cast<ReadFn>(tramp);
  DWORD old;
  if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
  uint8_t patch[5] = {0xE9, 0, 0, 0, 0};
  *reinterpret_cast<int32_t*>(patch + 1) = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&ReadHook) - (target + 5));
  memcpy(target, patch, 5);
  VirtualProtect(target, 5, old, &old);
  FlushInstructionCache(GetCurrentProcess(), target, 5);
  Log("script read hook installed at 0x%08X", static_cast<unsigned>(kReadAniScript));
  return true;
}
}  // namespace

bool InstallScriptLoadHook() {
  static bool installed = false;
  auto* target = reinterpret_cast<uint8_t*>(kLoadAniScript);
  if (installed) return true;
  if (memcmp(target, kLoadPrologue, sizeof(kLoadPrologue)) != 0) {
    Log("script hook: unexpected bytes at 0x%08X, not installed", static_cast<unsigned>(kLoadAniScript));
    return false;
  }
  auto* tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (!tramp) return false;
  memcpy(tramp, target, 6);
  tramp[6] = 0xE9;  // jmp target+6
  *reinterpret_cast<int32_t*>(tramp + 7) = static_cast<int32_t>((target + 6) - (tramp + 11));
  FlushInstructionCache(GetCurrentProcess(), tramp, 16);
  g_loadOriginal = reinterpret_cast<LoadFn>(tramp);
  DWORD old;
  if (!VirtualProtect(target, 6, PAGE_EXECUTE_READWRITE, &old)) return false;
  uint8_t patch[6] = {0xE9, 0, 0, 0, 0, 0x90};
  *reinterpret_cast<int32_t*>(patch + 1) = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&LoadHook) - (target + 5));
  memcpy(target, patch, 6);
  VirtualProtect(target, 6, old, &old);
  FlushInstructionCache(GetCurrentProcess(), target, 6);
  installed = true;
  Log("script hook installed at 0x%08X", static_cast<unsigned>(kLoadAniScript));
  InstallScriptReadHook();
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
  constexpr uintptr_t kDebugPrintf = 0x6B12A0;  // cdecl (level, fmt, ...)
  static const uint8_t kPrologue[] = {0x55, 0x8B, 0xEC, 0xB8, 0x04, 0x40, 0x00, 0x00};
  auto* target = reinterpret_cast<uint8_t*>(kDebugPrintf);
  if (memcmp(target, kPrologue, sizeof(kPrologue)) != 0) return false;
  DWORD old;
  if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
  uint8_t patch[5] = {0xE9};
  *reinterpret_cast<int32_t*>(patch + 1) =
      static_cast<int32_t>(reinterpret_cast<uint8_t*>(&GameDebugPrintf) - (target + 5));
  memcpy(target, patch, 5);
  VirtualProtect(target, 5, old, &old);
  FlushInstructionCache(GetCurrentProcess(), target, 5);
  Log("game debug log redirected to this file");
  return true;
}

bool ChangeLeader(uint16_t id) {
  constexpr uintptr_t kChangeLeader = 0x555980;  // thiscall(field, u16 id), ret 4
  static const uint8_t kPrologue[] = {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x66, 0x39, 0x81, 0x48, 0x61};
  using ChangeLeaderFn = void(__fastcall*)(void* field, void* edx, uint32_t id);
  if (!g_installed || id >= 48 ||
      memcmp(reinterpret_cast<void*>(kChangeLeader), kPrologue, sizeof(kPrologue)) != 0)
    return false;
  auto* field = static_cast<uint8_t*>(game::FieldObject());
  if (!field) return false;
  // Only to a character that has an actor on this map (otherwise control would be lost).
  uint32_t n = *reinterpret_cast<uint16_t*>(field + 0xA90);
  auto** actors = *reinterpret_cast<uint8_t***>(field + 0xA94);
  bool hasActor = false;
  for (uint32_t i = 0; i < n && i < 0x90 && !hasActor; ++i)
    hasActor = actors[i] && *reinterpret_cast<uint16_t*>(actors[i] + 0x3C4) == id;
  if (!hasActor) return false;
  reinterpret_cast<ChangeLeaderFn>(kChangeLeader)(field, nullptr, id);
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
  constexpr uintptr_t kReleaseCharacter = 0x553640;
  static const uint8_t kReleasePrologue[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x54};
  using ReleaseFn = void(__fastcall*)(void* field, void* edx, void* actor);
  if (!g_installed || memcmp(reinterpret_cast<void*>(kReleaseCharacter), kReleasePrologue, 6) != 0) return 0;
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
    reinterpret_cast<ReleaseFn>(kReleaseCharacter)(field, nullptr, a);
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
