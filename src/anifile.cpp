#include "anifile.h"

#include <windows.h>

#include <psapi.h>

#include <cstring>

namespace anipatch {

namespace {
std::wstring g_gameFolder;  // empty: from the running exe
}  // namespace

bool ParseHeader(const uint8_t* base, Script* s) {
  const auto* h = reinterpret_cast<const uint32_t*>(base);
  if (h[0] != 0x20 || h[7] != 0xABCDEF00u || h[5] == 0 || h[5] > 2000) return false;
  s->base = base;
  s->funcTable = h[2];
  s->nameTable = h[4];
  s->count = h[5];
  return true;
}

int FindFunction(const Script& s, const char* name) {
  for (uint32_t i = 0; i < s.count; ++i) {
    uint16_t no = *reinterpret_cast<const uint16_t*>(s.base + s.nameTable + 2 * i);
    if (strcmp(reinterpret_cast<const char*>(s.base + no), name) == 0) return static_cast<int>(i);
  }
  return -1;
}

uint32_t* Entry(const Script& s, int i) {
  return reinterpret_cast<uint32_t*>(const_cast<uint8_t*>(s.base) + s.funcTable + 4 * i);
}

int FunctionIndex(const void* scriptBase, const char* name) {
  Script s;
  if (!scriptBase || !ParseHeader(static_cast<const uint8_t*>(scriptBase), &s)) return -1;
  return FindFunction(s, name);
}

Bytes Body(const Script& s, const char* name) {
  int i = FindFunction(s, name);
  if (i < 0) return {};
  uint32_t start = *Entry(s, i), end = static_cast<uint32_t>(s.size);
  for (uint32_t k = 0; k < s.count; ++k) {
    uint32_t o = *Entry(s, static_cast<int>(k));
    if (o > start && o < end) end = o;
  }
  if (start >= s.size) return {};
  return Bytes(s.base + start, s.base + end);
}

void SetGameFolder(const std::wstring& folder) { g_gameFolder = folder; }

Bytes ReadGameFile(const char* rel) {
  std::wstring root = g_gameFolder;
  if (root.empty()) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    root = exe;  // ...\bin\Win32\ed8_2_PC_US.exe -> game folder
    for (int up = 0; up < 3; ++up) root = root.substr(0, root.find_last_of(L'\\'));
  }
  std::wstring path = root + L"\\" + std::wstring(rel, rel + strlen(rel));
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return {};
  Bytes data(GetFileSize(f, nullptr));
  DWORD got = 0;
  ReadFile(f, data.data(), static_cast<DWORD>(data.size()), &got, nullptr);
  CloseHandle(f);
  data.resize(got);
  return data;
}

bool LoadDiskScript(const char* file, Bytes* storage, Script* s) {
  *storage = ReadGameFile(file);
  if (storage->size() < 64 || !ParseHeader(storage->data(), s)) return false;
  s->size = storage->size();
  return true;
}

void Replace(Bytes* b, const Bytes& from, const Bytes& to) {
  for (size_t i = 0; i + from.size() <= b->size(); ++i)
    if (memcmp(b->data() + i, from.data(), from.size()) == 0) {
      b->erase(b->begin() + i, b->begin() + i + from.size());
      b->insert(b->begin() + i, to.begin(), to.end());
      return;
    }
}

size_t Find(const Bytes& b, const Bytes& what, size_t from) {
  for (size_t i = from; i + what.size() <= b.size(); ++i)
    if (memcmp(b.data() + i, what.data(), what.size()) == 0) return i;
  return std::string::npos;
}

Bytes Str(const char* s) { return Bytes(s, s + strlen(s) + 1); }

bool Redirect(const Script& live, const char* name, const Bytes& code) {
  int i = FindFunction(live, name);
  if (i < 0 || code.empty()) return false;
  auto* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, code.size() + 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!mem) return false;
  memcpy(mem, code.data(), code.size());  // the rest stays zeroed
  *Entry(live, i) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(mem) - reinterpret_cast<uintptr_t>(live.base));
  return true;
}

const void* HolderScript(void* actor) {
  auto* holder = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(actor) + 0x4B4);
  if (!holder || IsBadReadPtr(holder, 0xB8)) return nullptr;
  return *reinterpret_cast<void**>(holder + 0xB4);
}

unsigned GameMemoryMB() {
  PROCESS_MEMORY_COUNTERS pmc = {sizeof(pmc)};
  K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
  return static_cast<unsigned>(pmc.PagefileUsage >> 20);
}

}  // namespace anipatch
