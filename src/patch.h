#pragma once
// Patching the game's code. ed8_2_PC_US.exe has no ASLR: every address is absolute. Before
// touching (or calling) game code, its first bytes are compared to the expected ones, so a
// different build of the exe is left alone instead of crashing.
#include <cstddef>
#include <cstdint>

namespace patch {

// True if the `n` bytes at `address` are exactly `expected`, as the game's code was before the
// mod's own patches (a hooked function still matches its original prologue). Main thread, or
// before any hook is installed.
bool Matches(uintptr_t address, const uint8_t* expected, size_t n);

template <size_t N>
bool Matches(uintptr_t address, const uint8_t (&expected)[N]) {
  return Matches(address, expected, N);
}

// Detour of a game function: its first `size` bytes (5 to 16, whole instructions, none of them
// relative) must be `prologue`; they are replaced by a jmp to `detour` (the rest filled with
// nop). Returns the trampoline that calls the original function (those bytes, then a jmp back),
// or null if nothing was patched. `name` is for the log.
void* InstallHook(uintptr_t address, const uint8_t* prologue, size_t size, void* detour, const char* name);

template <size_t N>
void* InstallHook(uintptr_t address, const uint8_t (&prologue)[N], void* detour, const char* name) {
  return InstallHook(address, prologue, N, detour, name);
}

// Sends every call of a game function to `replacement` for good (the original is never called
// again). The function must start with `expected` (at least 5 bytes).
bool Replace(uintptr_t address, const uint8_t* expected, size_t n, void* replacement, const char* name);

template <size_t N>
bool Replace(uintptr_t address, const uint8_t (&expected)[N], void* replacement, const char* name) {
  return Replace(address, expected, N, replacement, name);
}

}  // namespace patch
