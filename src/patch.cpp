#include "patch.h"

#include <windows.h>

#include <cstring>

#include "log.h"

namespace patch {
namespace {

// Bytes overwritten by the mod's own patches, so that checks still see the game's code.
struct Saved {
  uintptr_t address;
  size_t size;
  uint8_t bytes[16];
};
Saved g_saved[16];
size_t g_savedCount = 0;

void Remember(uintptr_t address, size_t size) {
  if (g_savedCount >= sizeof(g_saved) / sizeof(g_saved[0]) || size > 16) return;
  Saved& s = g_saved[g_savedCount];
  s.address = address;
  s.size = size;
  memcpy(s.bytes, reinterpret_cast<const void*>(address), size);
  ++g_savedCount;  // after the copy: a check on the main thread never sees a half-filled entry
}

// Writes "jmp to" at `at` (5 bytes), then `size - 5` nop.
bool WriteJump(uint8_t* at, size_t size, const void* to) {
  uint8_t code[16];
  memset(code, 0x90, sizeof(code));
  code[0] = 0xE9;
  const int32_t rel = static_cast<int32_t>(static_cast<const uint8_t*>(to) - (at + 5));
  memcpy(code + 1, &rel, 4);
  DWORD old;
  if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) return false;
  memcpy(at, code, size);
  VirtualProtect(at, size, old, &old);
  FlushInstructionCache(GetCurrentProcess(), at, size);
  return true;
}

bool Check(uintptr_t address, const uint8_t* expected, size_t n, const char* name) {
  if (Matches(address, expected, n)) return true;
  Log("%s: unexpected bytes at 0x%08X, not installed", name, static_cast<unsigned>(address));
  return false;
}

}  // namespace

bool Matches(uintptr_t address, const uint8_t* expected, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    const uintptr_t at = address + i;
    uint8_t b = *reinterpret_cast<const uint8_t*>(at);
    for (size_t k = 0; k < g_savedCount; ++k)
      if (at >= g_saved[k].address && at < g_saved[k].address + g_saved[k].size) b = g_saved[k].bytes[at - g_saved[k].address];
    if (b != expected[i]) return false;
  }
  return true;
}

void* InstallHook(uintptr_t address, const uint8_t* prologue, size_t size, void* detour, const char* name) {
  if (size < 5 || size > 16 || !Check(address, prologue, size, name)) return nullptr;
  auto* target = reinterpret_cast<uint8_t*>(address);
  auto* tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (!tramp) return nullptr;
  memcpy(tramp, target, size);
  tramp[size] = 0xE9;  // jmp target + size
  const int32_t back = static_cast<int32_t>((target + size) - (tramp + size + 5));
  memcpy(tramp + size + 1, &back, 4);
  FlushInstructionCache(GetCurrentProcess(), tramp, 32);
  Remember(address, size);
  if (!WriteJump(target, size, detour)) {
    --g_savedCount;
    VirtualFree(tramp, 0, MEM_RELEASE);
    return nullptr;
  }
  Log("%s installed at 0x%08X", name, static_cast<unsigned>(address));
  return tramp;
}

bool Replace(uintptr_t address, const uint8_t* expected, size_t n, void* replacement, const char* name) {
  if (n < 5 || !Check(address, expected, n, name)) return false;
  Remember(address, 5);
  if (!WriteJump(reinterpret_cast<uint8_t*>(address), 5, replacement)) {
    --g_savedCount;
    return false;
  }
  Log("%s installed at 0x%08X", name, static_cast<unsigned>(address));
  return true;
}

}  // namespace patch
