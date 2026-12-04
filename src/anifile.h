#pragma once
// Animation scripts (data/scripts/ani/dat_us/*.dat): reading them, from disk or as loaded in an
// actor, and pointing a function at new code. Shared by fieldattack.cpp and links.cpp (the code
// behind anipatch.h).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace anipatch {

using Bytes = std::vector<uint8_t>;

// Animation script (loaded as-is in memory, pointed to by actor + 0x4B8 + 0x64). Header:
// u32[8] = {0x20, 0x20, funcTableOff, ?, nameTableOff, funcCount, ?, 0xABCDEF00}, then the
// script name at +0x20. Function i: body at base + u32 funcTable[i], name at base + u16
// nameTable[i]. Jumps inside bodies are absolute offsets, so new code is placed elsewhere and
// the table entry is redirected (base + entry is computed in 32 bits, any address works).
struct Script {
  const uint8_t* base = nullptr;
  size_t size = 0;  // only known for files read from disk
  uint32_t funcTable = 0, nameTable = 0, count = 0;
};

bool ParseHeader(const uint8_t* base, Script* s);
int FindFunction(const Script& s, const char* name);  // index, or -1
uint32_t* Entry(const Script& s, int i);              // function table entry i
// Index of function `name` in the script at `scriptBase`, -1 if none (or not a script).
int FunctionIndex(const void* scriptBase, const char* name);

// Body of function `name` in a script read from disk (ends at the next function start).
Bytes Body(const Script& s, const char* name);

// The game's folder: from the running exe (...\bin\Win32\ed8_2_PC_US.exe), or as set here
// (tests).
void SetGameFolder(const std::wstring& folder);
Bytes ReadGameFile(const char* rel);  // path relative to the game folder, empty if not found
bool LoadDiskScript(const char* file, Bytes* storage, Script* s);

// Byte search and replace (first occurrence).
void Replace(Bytes* b, const Bytes& from, const Bytes& to);
size_t Find(const Bytes& b, const Bytes& what, size_t from = 0);  // std::string::npos if none
Bytes Str(const char* s);  // with its terminating 0

// Points function `name` of the loaded script at a permanent copy of `code`.
bool Redirect(const Script& live, const char* name, const Bytes& code);

// The script loaded in an actor's animation holder (actor + 0x4B4, data at +0xB4), or null.
// The slots only point to it once something is played.
const void* HolderScript(void* actor);

// The game's memory use, for the log.
unsigned GameMemoryMB();

}  // namespace anipatch
