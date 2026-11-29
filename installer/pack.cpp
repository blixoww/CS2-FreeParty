#include "pack.h"

#include <windows.h>

#include <cstring>

namespace pack {
namespace {

// Windows Compression API (cabinet.dll, Windows 8+), loaded at run time so that the installer
// still starts on Windows 7 (where only the pack cannot be unpacked).
using Handle = void*;
using CreateFn = BOOL(WINAPI*)(DWORD algorithm, void* routines, Handle* handle);
using RunFn = BOOL(WINAPI*)(Handle, const void* in, SIZE_T inSize, void* out, SIZE_T outSize, SIZE_T* done);
using CloseFn = BOOL(WINAPI*)(Handle);
constexpr DWORD kLzms = 5;  // COMPRESS_ALGORITHM_LZMS

struct Api {
  CreateFn createCompressor = nullptr, createDecompressor = nullptr;
  RunFn compress = nullptr, decompress = nullptr;
  CloseFn closeCompressor = nullptr, closeDecompressor = nullptr;
  bool ok = false;
};

const Api& Cabinet() {
  static Api api = [] {
    Api a;
    HMODULE m = LoadLibraryW(L"cabinet.dll");
    if (!m) return a;
    a.createCompressor = reinterpret_cast<CreateFn>(GetProcAddress(m, "CreateCompressor"));
    a.createDecompressor = reinterpret_cast<CreateFn>(GetProcAddress(m, "CreateDecompressor"));
    a.compress = reinterpret_cast<RunFn>(GetProcAddress(m, "Compress"));
    a.decompress = reinterpret_cast<RunFn>(GetProcAddress(m, "Decompress"));
    a.closeCompressor = reinterpret_cast<CloseFn>(GetProcAddress(m, "CloseCompressor"));
    a.closeDecompressor = reinterpret_cast<CloseFn>(GetProcAddress(m, "CloseDecompressor"));
    a.ok = a.createCompressor && a.createDecompressor && a.compress && a.decompress && a.closeCompressor &&
           a.closeDecompressor;
    return a;
  }();
  return api;
}

const char kMagic[8] = {'C', 'S', '2', 'F', 'P', 'A', 'K', '1'};

template <typename T>
void Put(std::vector<uint8_t>* b, T v) {
  const auto* p = reinterpret_cast<const uint8_t*>(&v);
  b->insert(b->end(), p, p + sizeof(T));
}

template <typename T>
bool Get(const uint8_t* data, size_t size, size_t* pos, T* v) {
  if (*pos + sizeof(T) > size) return false;
  memcpy(v, data + *pos, sizeof(T));
  *pos += sizeof(T);
  return true;
}

bool Lzms(const std::vector<uint8_t>& in, std::vector<uint8_t>* out) {
  const Api& api = Cabinet();
  Handle c = nullptr;
  if (!api.ok || !api.createCompressor(kLzms, nullptr, &c)) return false;
  SIZE_T need = 0;
  api.compress(c, in.data(), in.size(), nullptr, 0, &need);
  out->resize(need);
  const bool ok = need && api.compress(c, in.data(), in.size(), out->data(), out->size(), &need);
  out->resize(ok ? need : 0);
  api.closeCompressor(c);
  return ok;
}

bool Unlzms(const uint8_t* in, size_t n, size_t usize, std::vector<uint8_t>* out) {
  const Api& api = Cabinet();
  Handle d = nullptr;
  if (!api.ok || !api.createDecompressor(kLzms, nullptr, &d)) return false;
  out->resize(usize);
  SIZE_T got = 0;
  const bool ok = api.decompress(d, in, n, out->data(), out->size(), &got) && got == usize;
  api.closeDecompressor(d);
  return ok;
}

}  // namespace

bool Write(const std::wstring& out, const std::vector<File>& files) {
  std::vector<uint8_t> head(kMagic, kMagic + 8), body;
  Put<uint32_t>(&head, static_cast<uint32_t>(files.size()));
  for (const auto& f : files) {
    std::vector<uint8_t> packed;
    const bool compressed = f.data.size() > 64 && Lzms(f.data, &packed) && packed.size() < f.data.size();
    const std::vector<uint8_t>& stored = compressed ? packed : f.data;
    Put<uint16_t>(&head, static_cast<uint16_t>(f.path.size()));
    head.insert(head.end(), f.path.begin(), f.path.end());
    Put<uint32_t>(&head, static_cast<uint32_t>(f.data.size()));
    Put<uint32_t>(&head, static_cast<uint32_t>(stored.size()));
    Put<uint8_t>(&head, compressed ? 1 : 0);
    body.insert(body.end(), stored.begin(), stored.end());
  }
  head.insert(head.end(), body.begin(), body.end());
  HANDLE h = CreateFileW(out.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  DWORD put = 0;
  const bool ok = WriteFile(h, head.data(), static_cast<DWORD>(head.size()), &put, nullptr) && put == head.size();
  CloseHandle(h);
  return ok;
}

bool Read(const uint8_t* data, size_t size, std::vector<File>* files) {
  size_t pos = 8;
  uint32_t n = 0;
  if (size < 12 || memcmp(data, kMagic, 8) != 0 || !Get(data, size, &pos, &n) || n > 4096) return false;
  struct Meta {
    std::string path;
    uint32_t usize, csize;
    uint8_t method;
  };
  std::vector<Meta> metas(n);
  for (auto& m : metas) {
    uint16_t len = 0;
    if (!Get(data, size, &pos, &len) || pos + len > size) return false;
    m.path.assign(reinterpret_cast<const char*>(data + pos), len);
    pos += len;
    if (!Get(data, size, &pos, &m.usize) || !Get(data, size, &pos, &m.csize) || !Get(data, size, &pos, &m.method))
      return false;
  }
  for (const auto& m : metas) {
    if (pos + m.csize > size || m.usize > (256u << 20)) return false;
    File f;
    f.path = m.path;
    if (m.method == 0) {
      if (m.csize != m.usize) return false;
      f.data.assign(data + pos, data + pos + m.csize);
    } else if (m.method != 1 || !Unlzms(data + pos, m.csize, m.usize, &f.data)) {
      return false;
    }
    pos += m.csize;
    files->push_back(std::move(f));
  }
  return true;
}

}  // namespace pack
