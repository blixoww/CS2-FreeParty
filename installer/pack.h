#pragma once
// CS2FreeParty.pak: the mod's data next to its DLL (portraits now, other assets later).
//   "CS2FPAK1", u32 count, then per file: u16 path length, path (UTF-8, '/' separated, relative
//   to the game folder), u32 size, u32 stored size, u8 method (0 stored, 1 LZMS); then the
//   files' data in the same order. LZMS = Windows' own Compression API (cabinet.dll).
#include <cstdint>
#include <string>
#include <vector>

namespace pack {

struct File {
  std::string path;
  std::vector<uint8_t> data;
};

bool Write(const std::wstring& out, const std::vector<File>& files);
bool Read(const uint8_t* data, size_t size, std::vector<File>* files);

}  // namespace pack
