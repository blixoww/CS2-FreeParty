// See portraits.h. Formats (docs/PERSONNAGES-ENNEMIS.md):
// - .pkg: u32 0, u32 n, n entries of 0x50 bytes (name[0x40], size, stored size, offset, flags);
//   flag 1 = Falcom LZ, 2 = 4-byte checksum first. Written uncompressed (flags 0): the game's own
//   packages are all compressed, which tells them apart from the ones made here.
// - .phyre texture: header, then pixels bottom-up (RGBA8, ARGB8 = BGRA in memory, DXT5, BC7).
// - Reverie assets.pka: package directory -> files by SHA-256 -> {offset, sizes, 4 = LZ4}.
#include "portraits.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../src/characters.h"
#include "bc7_tables.h"

namespace portraits {
namespace {

using Bytes = std::vector<uint8_t>;

// --- files -------------------------------------------------------------------------------

bool ReadFileAll(const std::wstring& path, Bytes* out) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER size;
  bool ok = GetFileSizeEx(f, &size) && size.QuadPart < (512LL << 20);
  if (ok) {
    out->resize(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    ok = out->empty() || (ReadFile(f, out->data(), static_cast<DWORD>(out->size()), &got, nullptr) && got == out->size());
  }
  CloseHandle(f);
  return ok;
}

bool WriteFileAll(const std::wstring& path, const Bytes& data) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD put = 0;
  bool ok = WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &put, nullptr) && put == data.size();
  CloseHandle(f);
  return ok;
}

uint32_t U32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

// --- decompression -----------------------------------------------------------------------

// Falcom LZ (0x41AA50): u32 final size, u32 compressed size, u32 marker; a byte other than the
// marker is copied; "marker marker" = the marker; "marker d n" = n bytes from d back (d - 1 if
// above the marker).
bool FalcomDecompress(const uint8_t* src, size_t len, Bytes* out) {
  if (len < 12) return false;
  const uint32_t usize = U32(src), csize = U32(src + 4), marker = U32(src + 8);
  if (csize > len) return false;
  out->clear();
  out->reserve(usize);
  for (size_t i = 12; i < csize;) {
    const uint8_t b = src[i];
    if (b != marker) {
      out->push_back(b);
      ++i;
      continue;
    }
    if (i + 1 >= csize) return false;
    uint32_t o = src[i + 1];
    if (o == marker) {
      out->push_back(static_cast<uint8_t>(marker));
      i += 2;
      continue;
    }
    if (i + 2 >= csize) return false;
    if (o > marker) --o;
    const uint32_t n = src[i + 2];
    i += 3;
    if (o == 0 || o > out->size()) return false;
    const size_t start = out->size() - o;
    for (uint32_t k = 0; k < n; ++k) out->push_back((*out)[start + k]);
  }
  return out->size() == usize;
}

bool Lz4Decompress(const uint8_t* src, size_t len, size_t usize, Bytes* out) {
  out->assign(usize, 0);
  size_t ip = 0, op = 0;
  while (ip < len) {
    const uint8_t token = src[ip++];
    size_t lit = token >> 4;
    if (lit == 15)
      for (uint8_t b = 255; b == 255 && ip < len;) lit += (b = src[ip++]);
    if (ip + lit > len || op + lit > usize) return false;
    memcpy(out->data() + op, src + ip, lit);
    ip += lit;
    op += lit;
    if (ip >= len) break;
    if (ip + 2 > len) return false;
    const size_t off = src[ip] | (src[ip + 1] << 8);
    ip += 2;
    size_t ml = token & 15;
    if (ml == 15)
      for (uint8_t b = 255; b == 255 && ip < len;) ml += (b = src[ip++]);
    ml += 4;
    if (off == 0 || off > op || op + ml > usize) return false;
    for (size_t k = 0; k < ml; ++k, ++op) (*out)[op] = (*out)[op - off];
  }
  return op == usize;
}

// --- packages ----------------------------------------------------------------------------

struct Entry {
  std::string name;
  Bytes data;
};

bool ReadPkg(const std::wstring& path, std::vector<Entry>* out) {
  Bytes d;
  if (!ReadFileAll(path, &d) || d.size() < 8) return false;
  const uint32_t n = U32(d.data() + 4);
  if (n > 64 || d.size() < 8 + n * 0x50ull) return false;
  for (uint32_t k = 0; k < n; ++k) {
    const uint8_t* e = d.data() + 8 + k * 0x50;
    Entry en;
    en.name.assign(reinterpret_cast<const char*>(e), strnlen(reinterpret_cast<const char*>(e), 0x40));
    const uint32_t csize = U32(e + 0x44), off = U32(e + 0x48), flags = U32(e + 0x4C);
    if (off + static_cast<uint64_t>(csize) > d.size()) return false;
    const uint8_t* raw = d.data() + off;
    size_t rlen = csize;
    if (flags & 2) {
      raw += 4;
      rlen -= 4;
    }
    if (flags & 1) {
      if (!FalcomDecompress(raw, rlen, &en.data)) return false;
    } else {
      en.data.assign(raw, raw + rlen);
    }
    out->push_back(std::move(en));
  }
  return true;
}

bool WritePkg(const std::wstring& path, const std::vector<Entry>& files) {
  Bytes out(8 + 0x50 * files.size());
  uint32_t n = static_cast<uint32_t>(files.size());
  memcpy(out.data() + 4, &n, 4);
  for (size_t k = 0; k < files.size(); ++k) {
    uint8_t* e = out.data() + 8 + k * 0x50;
    memcpy(e, files[k].name.c_str(), std::min<size_t>(files[k].name.size(), 0x3F));
    uint32_t size = static_cast<uint32_t>(files[k].data.size()), off = static_cast<uint32_t>(out.size()), flags = 0;
    memcpy(e + 0x40, &size, 4);
    memcpy(e + 0x44, &size, 4);
    memcpy(e + 0x48, &off, 4);
    memcpy(e + 0x4C, &flags, 4);
    out.insert(out.end(), files[k].data.begin(), files[k].data.end());
  }
  return WriteFileAll(path, out);
}

}  // namespace

bool IsGameFile(const std::wstring& path) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  uint8_t head[8 + 0x50] = {};
  DWORD got = 0;
  const bool ok = ReadFile(f, head, sizeof(head), &got, nullptr) && got == sizeof(head);
  CloseHandle(f);
  return !ok || U32(head + 8 + 0x4C) != 0;
}

namespace {

// --- images ------------------------------------------------------------------------------

struct Img {
  int w = 0, h = 0;
  std::vector<uint8_t> px;  // RGBA, top-down
  Img() = default;
  Img(int width, int height) : w(width), h(height), px(static_cast<size_t>(width) * height * 4, 0) {}
  uint8_t* at(int x, int y) { return px.data() + (static_cast<size_t>(y) * w + x) * 4; }
  const uint8_t* at(int x, int y) const { return px.data() + (static_cast<size_t>(y) * w + x) * 4; }
};

void FlipV(Img* im) {
  const size_t row = static_cast<size_t>(im->w) * 4;
  std::vector<uint8_t> tmp(row);
  for (int y = 0; y < im->h / 2; ++y) {
    uint8_t* a = im->at(0, y);
    uint8_t* b = im->at(0, im->h - 1 - y);
    memcpy(tmp.data(), a, row);
    memcpy(a, b, row);
    memcpy(b, tmp.data(), row);
  }
}

Img Crop(const Img& src, int x0, int y0, int x1, int y1) {  // outside = transparent
  Img out(x1 - x0, y1 - y0);
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x)
      if (x >= 0 && y >= 0 && x < src.w && y < src.h) memcpy(out.at(x - x0, y - y0), src.at(x, y), 4);
  return out;
}

// Separable resampling, triangle filter widened when shrinking, on premultiplied alpha.
Img Resize(const Img& src, int nw, int nh) {
  if (nw == src.w && nh == src.h) return src;
  auto pass = [](const std::vector<float>& in, int w, int h, int nw, bool horizontal, std::vector<float>* out) {
    const int n = horizontal ? w : h, m = horizontal ? h : w;
    const float scale = static_cast<float>(nw) / n;
    const float support = scale < 1.0f ? 1.0f / scale : 1.0f;
    out->assign(static_cast<size_t>(nw) * m * 4, 0.0f);
    for (int i = 0; i < nw; ++i) {
      const float center = (i + 0.5f) / scale;
      const int lo = std::max(0, static_cast<int>(std::floor(center - support)));
      const int hi = std::min(n - 1, static_cast<int>(std::ceil(center + support)));
      std::vector<float> wts;
      float sum = 0.0f;
      for (int j = lo; j <= hi; ++j) {
        const float wt = std::max(0.0f, 1.0f - std::fabs((j + 0.5f - center) / support));
        wts.push_back(wt);
        sum += wt;
      }
      if (sum <= 0.0f) continue;
      for (int k = 0; k < m; ++k) {
        float acc[4] = {};
        for (int j = lo; j <= hi; ++j) {
          const float wt = wts[j - lo] / sum;
          const size_t idx = horizontal ? (static_cast<size_t>(k) * w + j) * 4 : (static_cast<size_t>(j) * w + k) * 4;
          for (int c = 0; c < 4; ++c) acc[c] += in[idx + c] * wt;
        }
        const size_t o = horizontal ? (static_cast<size_t>(k) * nw + i) * 4 : (static_cast<size_t>(i) * w + k) * 4;
        for (int c = 0; c < 4; ++c) (*out)[o + c] = acc[c];
      }
    }
  };
  std::vector<float> a(src.px.size());
  for (size_t i = 0; i < src.px.size(); i += 4) {
    const float al = src.px[i + 3] / 255.0f;
    a[i] = src.px[i] * al;
    a[i + 1] = src.px[i + 1] * al;
    a[i + 2] = src.px[i + 2] * al;
    a[i + 3] = src.px[i + 3];
  }
  std::vector<float> b, c;
  pass(a, src.w, src.h, nw, true, &b);    // nw x h
  pass(b, nw, src.h, nh, false, &c);      // nw x nh
  Img out(nw, nh);
  for (size_t i = 0; i < out.px.size(); i += 4) {
    const float al = c[i + 3];
    const float k = al > 0.01f ? 255.0f / al : 0.0f;
    for (int ch = 0; ch < 3; ++ch) out.px[i + ch] = static_cast<uint8_t>(std::clamp(c[i + ch] * k + 0.5f, 0.0f, 255.0f));
    out.px[i + 3] = static_cast<uint8_t>(std::clamp(al + 0.5f, 0.0f, 255.0f));
  }
  return out;
}

void Over(Img* dst, const Img& src, int ox, int oy) {  // alpha composite, src over dst
  for (int y = 0; y < src.h; ++y) {
    const int dy = y + oy;
    if (dy < 0 || dy >= dst->h) continue;
    for (int x = 0; x < src.w; ++x) {
      const int dx = x + ox;
      if (dx < 0 || dx >= dst->w) continue;
      const uint8_t* s = src.at(x, y);
      uint8_t* d = dst->at(dx, dy);
      const float sa = s[3] / 255.0f, da = d[3] / 255.0f;
      const float oa = sa + da * (1.0f - sa);
      if (oa <= 0.0f) {
        memset(d, 0, 4);
        continue;
      }
      for (int c = 0; c < 3; ++c) d[c] = static_cast<uint8_t>((s[c] * sa + d[c] * da * (1.0f - sa)) / oa + 0.5f);
      d[3] = static_cast<uint8_t>(oa * 255.0f + 0.5f);
    }
  }
}

bool AlphaBox(const Img& im, int thr, int* x0, int* y0, int* x1, int* y1) {
  *x0 = im.w; *y0 = im.h; *x1 = -1; *y1 = -1;
  for (int y = 0; y < im.h; ++y)
    for (int x = 0; x < im.w; ++x)
      if (im.at(x, y)[3] > thr) {
        *x0 = std::min(*x0, x); *x1 = std::max(*x1, x);
        *y0 = std::min(*y0, y); *y1 = std::max(*y1, y);
      }
  ++*x1;
  ++*y1;
  return *x1 > 0;
}

// Top of the head and its horizontal centre (from the silhouette).
void Head(const Img& im, int* top, int* hx) {
  int x0, y0, x1, y1;
  if (!AlphaBox(im, 32, &x0, &y0, &x1, &y1)) { *top = 0; *hx = im.w / 2; return; }
  const int band = std::max(8, (y1 - y0) / 10);
  int bx0 = im.w, bx1 = -1;
  for (int y = y0; y < std::min(im.h, y0 + band); ++y)
    for (int x = 0; x < im.w; ++x)
      if (im.at(x, y)[3] > 32) { bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); }
  *top = y0;
  *hx = bx1 >= 0 ? (bx0 + bx1 + 1) / 2 : (x0 + x1) / 2;
}

Img Fit(const Img& src, int bw, int bh, bool cover) {
  const double s = cover ? std::max(static_cast<double>(bw) / src.w, static_cast<double>(bh) / src.h)
                         : std::min(static_cast<double>(bw) / src.w, static_cast<double>(bh) / src.h);
  return Resize(src, std::max(1, static_cast<int>(std::lround(src.w * s))), std::max(1, static_cast<int>(std::lround(src.h * s))));
}

void PasteCenter(Img* dst, const Img& src, int x0, int y0, int x1, int y1) {
  Img im = Fit(src, x1 - x0, y1 - y0, false);
  Over(dst, im, x0 + (x1 - x0 - im.w) / 2, y0 + (y1 - y0 - im.h) / 2);
}

// A face as the game's face sheets have it (Crow's as the reference): head about headPx tall,
// hair at the top of the box, cut from the full-size status art. Reverie's small face icons,
// used before, were framed too tight (the head too big in the field's party display) and soft.
// The measures are for the status art brought to 1024 x 1024 (head about 140 px tall there);
// zoom and skip (px of that scale cut above the head: Duvalie's plumes) adjust per character.
// A light unsharp mask gives back the crispness of the game's own small faces.
Img Sharpen(const Img& src, float amount) {
  Img out = src;
  for (int y = 1; y + 1 < src.h; ++y)
    for (int x = 1; x + 1 < src.w; ++x) {
      const uint8_t* c = src.at(x, y);
      if (c[3] == 0) continue;
      uint8_t* o = out.at(x, y);
      for (int ch = 0; ch < 3; ++ch) {
        float blur = 0.0f, wsum = 0.0f;
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx) {
            const uint8_t* n = src.at(x + dx, y + dy);
            const float w = static_cast<float>((dx ? 1 : 2) * (dy ? 1 : 2)) * (n[3] / 255.0f);
            blur += n[ch] * w;
            wsum += w;
          }
        if (wsum <= 0.0f) continue;
        const float v = c[ch] + amount * (c[ch] - blur / wsum);
        o[ch] = static_cast<uint8_t>(std::min(255.0f, std::max(0.0f, v + 0.5f)));
      }
    }
  return out;
}

// The game draws the face of the sheet's box (136, 174)-(206, 242) inside a circle (the equipment
// menu's tabs, among others): its faces are cut round at the bottom. Bottom edge of that cut,
// per column from x = 136, in tenths of a pixel (rows under it are cut, the row it crosses
// partly), measured as the union of the 23 party characters' sheets.
const uint16_t kRoundFaceBottom[70] = {
    2262, 2301, 2311, 2330, 2332, 2341, 2351, 2360, 2361, 2371, 2372, 2381, 2382, 2391,
    2392, 2400, 2401, 2401, 2402, 2403, 2410, 2411, 2411, 2412, 2412, 2412, 2413, 2413,
    2413, 2413, 2413, 2413, 2413, 2413, 2413, 2412, 2412, 2412, 2411, 2411, 2411, 2410,
    2402, 2402, 2401, 2401, 2401, 2393, 2392, 2391, 2390, 2382, 2381, 2372, 2371, 2370,
    2361, 2360, 2351, 2350, 2342, 2341, 2331, 2321, 2320, 2311, 2302, 2300, 2291, 2281,
};

void CutRoundFace(Img* sheet) {
  for (int i = 0; i < 70; ++i) {
    const float edge = kRoundFaceBottom[i] / 10.0f;
    for (int y = 200; y < sheet->h; ++y) {
      const float keep = std::min(1.0f, std::max(0.0f, edge - y));
      uint8_t* px = sheet->at(136 + i, y);
      px[3] = static_cast<uint8_t>(px[3] * keep + 0.5f);
    }
  }
}

Img FaceFrom(const Img& st, int bw, int bh, double headPx, double zoom, int skip) {
  int x0, y0, x1, y1;
  if (!AlphaBox(st, 32, &x0, &y0, &x1, &y1)) return Img(bw, bh);
  const double kx = st.w / 1024.0, ky = st.h / 1024.0, s = headPx * zoom / 140.0;
  int bx0 = st.w, bx1 = -1;  // head's centre: the band 40 to 80 px under the top
  for (int y = y0 + static_cast<int>(40 * ky); y < std::min(st.h, y0 + static_cast<int>(80 * ky)); ++y)
    for (int x = 0; x < st.w; ++x)
      if (st.at(x, y)[3] > 32) { bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); }
  const int hx = bx1 >= 0 ? (bx0 + bx1 + 1) / 2 : (x0 + x1) / 2;
  const int cw = static_cast<int>(bw / s * kx + 0.5), ch = static_cast<int>(bh / s * ky + 0.5);
  const int cy = y0 + static_cast<int>(skip * ky) - static_cast<int>(0.03 * ch);
  return Sharpen(Resize(Crop(st, hx - cw / 2, cy, hx - cw / 2 + cw, cy + ch), bw, bh), 0.8f);
}

// src covering the box on a dark background, cut to an ellipse or a rounded rectangle.
Img Masked(const Img& src, int w, int h, bool ellipse) {
  Img im = Fit(src, w, h, true);
  im = Crop(im, (im.w - w) / 2, 0, (im.w - w) / 2 + w, h);
  Img back(w, h);
  for (size_t i = 0; i < back.px.size(); i += 4) {
    back.px[i] = 36; back.px[i + 1] = 34; back.px[i + 2] = 40; back.px[i + 3] = 235;
  }
  Over(&back, im, 0, 0);
  const int r = std::min(w, h) / 4;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      bool in;
      if (ellipse) {
        const double ex = (x + 0.5 - w / 2.0) / (w / 2.0), ey = (y + 0.5 - h / 2.0) / (h / 2.0);
        in = ex * ex + ey * ey <= 1.0;
      } else {
        const int cx = x < r ? r : x >= w - r ? w - 1 - r : x, cy = y < r ? r : y >= h - r ? h - 1 - r : y;
        in = (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
      }
      if (!in) back.at(x, y)[3] = 0;
    }
  return back;
}

// Text in Georgia (bold, italic as asked), vertical gradient, outline, cut to its box.
Img TextImage(const std::wstring& text, int size, const uint8_t top[3], const uint8_t bottom[3],
              const uint8_t outline[3], bool italic, int stroke) {
  HDC dc = CreateCompatibleDC(nullptr);
  HFONT font = CreateFontW(-size, 0, 0, 0, FW_BOLD, italic, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0,
                           ANTIALIASED_QUALITY, 0, L"Georgia");
  HGDIOBJ old = SelectObject(dc, font);
  SIZE ext{};
  GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &ext);
  const int pad = stroke + size / 3 + 2;
  const int w = ext.cx + 2 * pad, h = ext.cy + 2 * pad;
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
  bi.bmiHeader.biWidth = w;
  bi.bmiHeader.biHeight = -h;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  auto render = [&](int radius, std::vector<uint8_t>* cover) {
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ ob = SelectObject(dc, bmp);
    memset(bits, 0, static_cast<size_t>(w) * h * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    for (int dy = -radius; dy <= radius; ++dy)
      for (int dx = -radius; dx <= radius; ++dx)
        if (dx * dx + dy * dy <= radius * radius)
          TextOutW(dc, pad + dx, pad + dy, text.c_str(), static_cast<int>(text.size()));
    GdiFlush();
    cover->resize(static_cast<size_t>(w) * h);
    for (size_t i = 0; i < cover->size(); ++i) (*cover)[i] = static_cast<const uint8_t*>(bits)[i * 4 + 1];
    SelectObject(dc, ob);
    DeleteObject(bmp);
  };
  std::vector<uint8_t> fill, edge;
  render(0, &fill);
  render(stroke, &edge);
  SelectObject(dc, old);
  DeleteObject(font);
  DeleteDC(dc);
  Img out(w, h);
  for (int y = 0; y < h; ++y) {
    const float k = static_cast<float>(y) / std::max(1, h - 1);
    for (int x = 0; x < w; ++x) {
      uint8_t* p = out.at(x, y);
      const float f = fill[static_cast<size_t>(y) * w + x] / 255.0f, e = edge[static_cast<size_t>(y) * w + x] / 255.0f;
      for (int c = 0; c < 3; ++c) {
        const float g = top[c] + (bottom[c] - top[c]) * k;
        p[c] = static_cast<uint8_t>(outline[c] * (1.0f - f) + g * f + 0.5f);
      }
      p[3] = static_cast<uint8_t>(std::max(e, f) * 255.0f + 0.5f);
    }
  }
  int x0, y0, x1, y1;
  if (AlphaBox(out, 8, &x0, &y0, &x1, &y1)) out = Crop(out, x0 - 1, y0 - 1, x1 + 1, y1 + 1);
  return out;
}

Img RotateCW(const Img& src) {
  Img out(src.h, src.w);
  for (int y = 0; y < src.h; ++y)
    for (int x = 0; x < src.w; ++x) memcpy(out.at(src.h - 1 - y, x), src.at(x, y), 4);
  return out;
}

// --- textures ----------------------------------------------------------------------------

struct TexInfo {
  std::string fmt;
  int w = 0, h = 0, mips = 0;
  size_t header = 0;
};

size_t LevelSize(const std::string& fmt, int w, int h) {
  if (fmt == "RGBA8" || fmt == "ARGB8") return static_cast<size_t>(w) * h * 4;
  const size_t blocks = static_cast<size_t>(std::max(1, (w + 3) / 4)) * std::max(1, (h + 3) / 4);
  if (fmt == "DXT1") return blocks * 8;
  return blocks * 16;  // DXT5, BC5, BC7
}

size_t Chain(const std::string& fmt, int w, int h, int mips) {
  size_t total = 0;
  for (int i = 0; i < mips; ++i) {
    total += LevelSize(fmt, w, h);
    w = std::max(1, w / 2);
    h = std::max(1, h / 2);
  }
  return total;
}

size_t RFind(const Bytes& d, const char* s, size_t n) {
  if (d.size() < n) return std::string::npos;
  for (size_t i = d.size() - n + 1; i-- > 0;)
    if (memcmp(d.data() + i, s, n) == 0) return i;
  return std::string::npos;
}

bool TexInfoOf(const Bytes& tex, TexInfo* t) {
  const size_t p = RFind(tex, "PTexture2D", 11);
  if (p == std::string::npos) return false;
  t->fmt.assign(reinterpret_cast<const char*>(tex.data() + p + 11), strnlen(reinterpret_cast<const char*>(tex.data() + p + 11), 16));
  const size_t q1 = RFind(tex, ".dds", 5), q2 = RFind(tex, ".png", 5);
  size_t q = std::string::npos;
  if (q1 != std::string::npos) q = q1;
  if (q2 != std::string::npos && (q == std::string::npos || q2 > q)) q = q2;
  std::vector<size_t> starts;
  if (q != std::string::npos)
    for (size_t o = q; o < std::min(p, q + 200); ++o) starts.push_back(o);
  for (size_t o = 0x200; o < p; ++o) starts.push_back(o);
  for (size_t o : starts) {
    if (o + 8 > tex.size()) continue;
    const uint32_t w = U32(tex.data() + o), h = U32(tex.data() + o + 4);
    if (w < 4 || w > 4096 || h < 4 || h > 4096 || (w & (w - 1)) || (h & (h - 1))) continue;
    for (int mips = 1; mips < 14; ++mips) {
      const size_t c = Chain(t->fmt, static_cast<int>(w), static_cast<int>(h), mips);
      if (c >= tex.size()) break;
      const size_t hl = tex.size() - c;
      if (hl >= 2000 && hl <= 3000) {
        t->w = static_cast<int>(w);
        t->h = static_cast<int>(h);
        t->mips = mips;
        t->header = hl;
        return true;
      }
    }
  }
  return false;
}

// BC7 (D3D11): 8 modes, partitions of 2 or 3 subsets, optional rotation and index selection.
struct Bc7Mode {
  int ns, pb, rb, isb, cb, ab, epb, spb, ib, ib2;
};
const Bc7Mode kBc7[8] = {
    {3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 0, 2, 0},
    {2, 6, 0, 0, 7, 0, 1, 0, 2, 0}, {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2},
    {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};
const uint8_t kW2[4] = {0, 21, 43, 64};
const uint8_t kW3[8] = {0, 9, 18, 27, 37, 46, 55, 64};
const uint8_t kW4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

const uint8_t* Weights(int bits) { return bits == 2 ? kW2 : bits == 3 ? kW3 : kW4; }

void Bc7Block(const uint8_t* b, uint8_t out[16][4]) {
  uint64_t lo = 0, hi = 0;
  memcpy(&lo, b, 8);
  memcpy(&hi, b + 8, 8);
  int pos = 0;
  auto read = [&](int n) -> uint32_t {
    uint32_t v = 0;
    for (int i = 0; i < n; ++i, ++pos) {
      const uint64_t word = pos < 64 ? lo : hi;
      v |= static_cast<uint32_t>((word >> (pos & 63)) & 1) << i;
    }
    return v;
  };
  int mode = 0;
  while (mode < 8 && !(b[0] & (1 << mode))) ++mode;
  if (mode == 8) {
    memset(out, 0, 64);
    return;
  }
  read(mode + 1);
  const Bc7Mode& m = kBc7[mode];
  const int part = static_cast<int>(read(m.pb)), rot = static_cast<int>(read(m.rb)), isb = static_cast<int>(read(m.isb));
  int ep[6][4] = {};
  for (int c = 0; c < 3; ++c)
    for (int e = 0; e < m.ns * 2; ++e) ep[e][c] = static_cast<int>(read(m.cb));
  if (m.ab)
    for (int e = 0; e < m.ns * 2; ++e) ep[e][3] = static_cast<int>(read(m.ab));
  int pbit[6] = {};
  bool hasP = m.epb || m.spb;
  if (m.epb)
    for (int e = 0; e < m.ns * 2; ++e) pbit[e] = static_cast<int>(read(1));
  if (m.spb)
    for (int s = 0; s < m.ns; ++s) pbit[2 * s] = pbit[2 * s + 1] = static_cast<int>(read(1));
  for (int e = 0; e < m.ns * 2; ++e)
    for (int c = 0; c < 4; ++c) {
      int bits = c < 3 ? m.cb : m.ab;
      if (bits == 0) {
        ep[e][c] = 255;
        continue;
      }
      int v = ep[e][c];
      if (hasP) {
        v = (v << 1) | pbit[e];
        ++bits;
      }
      v <<= 8 - bits;
      v |= v >> bits;
      ep[e][c] = v & 255;
    }
  auto subset = [&](int i) -> int {
    return m.ns == 2 ? kPartition2[part][i] : m.ns == 3 ? kPartition3[part][i] : 0;
  };
  auto anchor = [&](int i) -> bool {
    if (i == 0) return true;
    if (m.ns == 2) return i == kAnchor2[part];
    if (m.ns == 3) return i == kAnchor3a[part] || i == kAnchor3b[part];
    return false;
  };
  int idx1[16], idx2[16] = {};
  for (int i = 0; i < 16; ++i) idx1[i] = static_cast<int>(read(m.ib - (anchor(i) ? 1 : 0)));
  if (m.ib2)
    for (int i = 0; i < 16; ++i) idx2[i] = static_cast<int>(read(m.ib2 - (i == 0 ? 1 : 0)));
  for (int i = 0; i < 16; ++i) {
    const int s = subset(i);
    const int* e0 = ep[2 * s];
    const int* e1 = ep[2 * s + 1];
    int cw, aw;
    if (!m.ib2) {
      cw = aw = Weights(m.ib)[idx1[i]];
    } else if (!isb) {
      cw = Weights(m.ib)[idx1[i]];
      aw = Weights(m.ib2)[idx2[i]];
    } else {
      cw = Weights(m.ib2)[idx2[i]];
      aw = Weights(m.ib)[idx1[i]];
    }
    for (int c = 0; c < 3; ++c) out[i][c] = static_cast<uint8_t>(((64 - cw) * e0[c] + cw * e1[c] + 32) >> 6);
    out[i][3] = static_cast<uint8_t>(((64 - aw) * e0[3] + aw * e1[3] + 32) >> 6);
    if (rot) std::swap(out[i][3], out[i][rot - 1]);
  }
}

bool DecodeTexture(const Bytes& tex, Img* out) {
  TexInfo t;
  if (!TexInfoOf(tex, &t)) return false;
  *out = Img(t.w, t.h);
  const uint8_t* d = tex.data() + t.header;
  if (t.fmt == "RGBA8" || t.fmt == "ARGB8") {
    memcpy(out->px.data(), d, out->px.size());
    if (t.fmt == "ARGB8")
      for (size_t i = 0; i < out->px.size(); i += 4) std::swap(out->px[i], out->px[i + 2]);
  } else if (t.fmt == "BC7") {
    const int bw = (t.w + 3) / 4, bh = (t.h + 3) / 4;
    uint8_t blk[16][4];
    for (int by = 0; by < bh; ++by)
      for (int bx = 0; bx < bw; ++bx) {
        Bc7Block(d + (static_cast<size_t>(by) * bw + bx) * 16, blk);
        for (int i = 0; i < 16; ++i) {
          const int x = bx * 4 + i % 4, y = by * 4 + i / 4;
          if (x < t.w && y < t.h) memcpy(out->at(x, y), blk[i], 4);
        }
      }
  } else {
    return false;
  }
  FlipV(out);  // stored bottom-up
  return true;
}

// DXT5 block from 16 RGBA pixels (simple range fit).
void Dxt5Block(const uint8_t px[16][4], uint8_t* o) {
  int a0 = 0, a1 = 255;
  for (int i = 0; i < 16; ++i) { a0 = std::max(a0, static_cast<int>(px[i][3])); a1 = std::min(a1, static_cast<int>(px[i][3])); }
  uint64_t abits = 0;
  if (a0 != a1) {
    int pal[8] = {a0, a1};
    for (int k = 1; k < 7; ++k) pal[k + 1] = ((7 - k) * a0 + k * a1) / 7;
    for (int i = 0; i < 16; ++i) {
      int best = 0;
      for (int k = 1; k < 8; ++k)
        if (std::abs(pal[k] - px[i][3]) < std::abs(pal[best] - px[i][3])) best = k;
      abits |= static_cast<uint64_t>(best) << (3 * i);
    }
  }
  o[0] = static_cast<uint8_t>(a0);
  o[1] = static_cast<uint8_t>(a1);
  for (int k = 0; k < 6; ++k) o[2 + k] = static_cast<uint8_t>(abits >> (8 * k));
  int hi = 0, lo = 0;
  auto lum = [&](int i) { return px[i][0] * 3 + px[i][1] * 6 + px[i][2]; };
  for (int i = 1; i < 16; ++i) { if (lum(i) > lum(hi)) hi = i; if (lum(i) < lum(lo)) lo = i; }
  auto c565 = [](const uint8_t* c) { return static_cast<uint16_t>(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)); };
  uint16_t c0 = c565(px[hi]), c1 = c565(px[lo]);
  if (c0 < c1) std::swap(c0, c1);
  uint32_t cbits = 0;
  if (c0 != c1) {
    auto rgb = [](uint16_t v, int* c) { c[0] = (v >> 11) * 255 / 31; c[1] = ((v >> 5) & 63) * 255 / 63; c[2] = (v & 31) * 255 / 31; };
    int p[4][3];
    rgb(c0, p[0]);
    rgb(c1, p[1]);
    for (int c = 0; c < 3; ++c) { p[2][c] = (2 * p[0][c] + p[1][c]) / 3; p[3][c] = (p[0][c] + 2 * p[1][c]) / 3; }
    for (int i = 0; i < 16; ++i) {
      int best = 0, bd = INT32_MAX;
      for (int k = 0; k < 4; ++k) {
        int dist = 0;
        for (int c = 0; c < 3; ++c) dist += (p[k][c] - px[i][c]) * (p[k][c] - px[i][c]);
        if (dist < bd) { bd = dist; best = k; }
      }
      cbits |= static_cast<uint32_t>(best) << (2 * i);
    }
  }
  memcpy(o + 8, &c0, 2);
  memcpy(o + 10, &c1, 2);
  memcpy(o + 12, &cbits, 4);
}

void EncodeLevel(const Img& src, const std::string& fmt, Bytes* out) {
  Img im = src;
  FlipV(&im);  // stored bottom-up
  if (fmt == "RGBA8" || fmt == "ARGB8") {
    if (fmt == "ARGB8")
      for (size_t i = 0; i < im.px.size(); i += 4) std::swap(im.px[i], im.px[i + 2]);
    out->insert(out->end(), im.px.begin(), im.px.end());
    return;
  }
  // DXT5
  uint8_t blk[16][4], o[16];
  for (int by = 0; by < std::max(4, im.h); by += 4)
    for (int bx = 0; bx < std::max(4, im.w); bx += 4) {
      for (int i = 0; i < 16; ++i)
        memcpy(blk[i], im.at(std::min(im.w - 1, bx + i % 4), std::min(im.h - 1, by + i / 4)), 4);
      Dxt5Block(blk, o);
      out->insert(out->end(), o, o + 16);
    }
}

void ReplaceAll(std::string* s, const std::string& a, const std::string& b) {
  for (size_t p = s->find(a); p != std::string::npos; p = s->find(a, p + b.size())) s->replace(p, a.size(), b);
}

void ReplaceAll(Bytes* d, const std::string& a, const std::string& b) {
  for (size_t i = 0; i + a.size() <= d->size(); ++i)
    if (memcmp(d->data() + i, a.data(), a.size()) == 0) {
      memcpy(d->data() + i, b.data(), b.size());
      i += a.size() - 1;
    }
}

// Template package (Crow's) -> new package: names swapped (same length), pixels replaced.
bool Build(const std::wstring& tmpl, const std::vector<std::pair<std::string, std::string>>& tokens, const Img& image,
           const std::wstring& outPath) {
  std::vector<Entry> files;
  if (!ReadPkg(tmpl, &files)) return false;
  for (auto& f : files) {
    for (const auto& t : tokens) {
      if (t.first.size() != t.second.size()) return false;
      ReplaceAll(&f.name, t.first, t.second);
      ReplaceAll(&f.data, t.first, t.second);
    }
    if (f.name.size() > 6 && f.name.compare(f.name.size() - 6, 6, ".phyre") == 0) {
      TexInfo t;
      if (!TexInfoOf(f.data, &t)) return false;
      Bytes pixels;
      Img level = (image.w == t.w && image.h == t.h) ? image : Resize(image, t.w, t.h);
      for (int k = 0; k < t.mips; ++k) {
        EncodeLevel(level, t.fmt, &pixels);
        level = Resize(level, std::max(1, level.w / 2), std::max(1, level.h / 2));
      }
      if (pixels.size() != f.data.size() - t.header) return false;
      f.data.resize(t.header);
      f.data.insert(f.data.end(), pixels.begin(), pixels.end());
    }
  }
  return WritePkg(outPath, files);
}

// --- Reverie -----------------------------------------------------------------------------

class Pka {
 public:
  bool Open(const std::wstring& path, const std::vector<std::string>& wanted) {
    f_ = _wfopen(path.c_str(), L"rb");
    if (!f_) return false;
    setvbuf(f_, nullptr, _IOFBF, 1 << 20);
    uint32_t magic = 0, npk = 0;
    if (!Get(&magic, 4) || !Get(&npk, 4) || magic != 0x7FF7CF0D || npk > 200000) return false;
    char name[64];
    uint8_t sha[32];
    for (uint32_t i = 0; i < npk; ++i) {
      uint32_t n = 0;
      if (!Get(name, 32) || !Get(&n, 4) || n > 1000) return false;
      std::string pkg(name, strnlen(name, 32));
      const bool keep = std::find(wanted.begin(), wanted.end(), pkg) != wanted.end();
      for (uint32_t k = 0; k < n; ++k) {
        if (!Get(name, 64) || !Get(sha, 32)) return false;
        std::string file(name, strnlen(name, 64));
        if (keep && file.size() > 6 && file.compare(file.size() - 6, 6, ".phyre") == 0)
          files_[pkg] = std::string(reinterpret_cast<char*>(sha), 32);
      }
    }
    uint32_t n = 0;
    if (!Get(&n, 4) || n > 2000000) return false;
    std::map<std::string, std::string> bySha;
    for (const auto& kv : files_) bySha[kv.second] = kv.first;
    for (uint32_t i = 0; i < n; ++i) {
      uint8_t rec[52];
      if (!Get(rec, 52)) return false;
      std::string key(reinterpret_cast<char*>(rec), 32);
      auto it = bySha.find(key);
      if (it == bySha.end()) continue;
      Loc loc;
      memcpy(&loc.off, rec + 32, 8);
      memcpy(&loc.csize, rec + 40, 4);
      memcpy(&loc.usize, rec + 44, 4);
      memcpy(&loc.type, rec + 48, 4);
      locs_[it->second] = loc;
    }
    return true;
  }
  ~Pka() {
    if (f_) fclose(f_);
  }
  bool Texture(const std::string& pkg, Img* out) {
    auto it = locs_.find(pkg);
    if (it == locs_.end() || it->second.csize > (64u << 20) || it->second.usize > (128u << 20)) return false;
    Bytes raw(it->second.csize), data;
    if (_fseeki64(f_, static_cast<__int64>(it->second.off), SEEK_SET) != 0 || !Get(raw.data(), raw.size())) return false;
    if (it->second.type == 4) {
      if (!Lz4Decompress(raw.data(), raw.size(), it->second.usize, &data)) return false;
    } else if (it->second.type == 0) {
      data.swap(raw);
    } else {
      return false;
    }
    return DecodeTexture(data, out);
  }

 private:
  struct Loc {
    uint64_t off = 0;
    uint32_t csize = 0, usize = 0, type = 0;
  };
  bool Get(void* p, size_t n) { return fread(p, 1, n, f_) == n; }
  FILE* f_ = nullptr;
  std::map<std::string, std::string> files_;  // package -> texture sha
  std::map<std::string, Loc> locs_;           // package -> location
};

// The characters come from kEnemies (src/characters.h): id, battle model number (their script
// "npc071" -> "071"), Reverie character number and face framing.
const char kCrowId[] = "023", kCrowModel[] = "018";

}  // namespace

std::wstring FindReverie(const std::vector<std::wstring>& steamLibraries) {
  for (const auto& lib : steamLibraries) {
    std::wstring dir = lib + L"\\steamapps\\common\\The Legend of Heroes Trails into Reverie";
    if (GetFileAttributesW((dir + L"\\data\\asset\\D3D11\\assets.pka").c_str()) != INVALID_FILE_ATTRIBUTES) return dir;
  }
  return L"";
}

const std::vector<std::wstring>& Names() {
  static const std::vector<std::wstring> names = [] {
    std::vector<std::wstring> out;
    for (const auto& e : kEnemies) {
      wchar_t id[8];
      wsprintfW(id, L"%03u", e.id);
      const std::string m = e.script + 3;  // "npc071" -> "071"
      const std::wstring model(m.begin(), m.end());
      for (const wchar_t* p : {L"I_CHR_", L"I_CHR_BU_", L"I_CHR_F_"}) out.push_back(p + std::wstring(id));
      for (const wchar_t* p : {L"I_BTLFN", L"I_BTLNN", L"I_BTLCBN", L"I_BTLCEN"}) out.push_back(p + model);
    }
    return out;
  }();
  return names;
}

int Make(const std::wstring& cs2Dir, const std::wstring& reverieDir, const std::wstring& outDir, std::wstring* error) {
  auto fail = [&](const wchar_t* why) {
    if (error) *error = why;
    return -1;
  };
  const std::wstring assets = cs2Dir + L"\\data\\asset\\D3D11\\";
  std::vector<std::string> wanted;
  for (const auto& c : kEnemies)
    for (const char* p : {"I_ST_C", "I_FC_C", "I_BTLFC", "I_BTLCBC", "I_BTLCEC"})
      wanted.push_back(std::string(p) + c.reverie + ".pkg");
  Pka pka;
  if (!pka.Open(reverieDir + L"\\data\\asset\\D3D11\\assets.pka", wanted)) return fail(L"Reverie's assets.pka not readable");

  int made = 0;
  for (const auto& c : kEnemies) {
    Img st, fc, btlfc, cb, ce;
    const std::string r = c.reverie;
    if (!pka.Texture("I_ST_C" + r + ".pkg", &st) || !pka.Texture("I_FC_C" + r + ".pkg", &fc) ||
        !pka.Texture("I_BTLFC" + r + ".pkg", &btlfc) || !pka.Texture("I_BTLCBC" + r + ".pkg", &cb) ||
        !pka.Texture("I_BTLCEC" + r + ".pkg", &ce))
      return fail(L"a Reverie portrait could not be decoded");
    std::map<std::string, Img> img;
    const std::wstring name = CharName(c.id);

    img["CHR"] = Resize(st, 1024, 1024);

    int top, hx;
    Head(st, &top, &hx);
    Img bust(1024, 1024);
    Over(&bust, st, 532 - hx, static_cast<int>(0.36 * 1024) - top);
    const uint8_t white[3] = {255, 255, 255}, pale[3] = {225, 225, 235}, dark[3] = {30, 30, 40};
    Img label = TextImage(name, 58, white, pale, dark, true, 3);
    const int lx = (1024 - label.w) / 2, ly = static_cast<int>(0.80 * 1024);
    Img line(label.w + 60, 3);
    for (size_t i = 0; i < line.px.size(); i += 4) { line.px[i] = 235; line.px[i + 1] = 235; line.px[i + 2] = 245; line.px[i + 3] = 220; }
    Over(&bust, line, lx - 30, ly + label.h + 2);
    Over(&bust, label, lx, ly);
    img["CHR_BU"] = bust;

    Img sheet(256, 256);
    Img big = Crop(fc, 817, 2, 1019, 159), small = Crop(fc, 414, 86, 500, 138);
    const int ut = std::max(0, top - 40);
    Img upper = Crop(st, hx - 260, ut, hx + 260, ut + 1040);
    Over(&sheet, Masked(big, 174, 127, true), 4, 30);
    Over(&sheet, Masked(upper, 59, 119, false), 194, 5);
    PasteCenter(&sheet, small, 193, 129, 223, 159);
    const uint8_t gold1[3] = {245, 232, 190}, gold2[3] = {190, 160, 100}, brown[3] = {40, 35, 30};
    PasteCenter(&sheet, RotateCW(TextImage(name, 22, gold1, gold2, brown, false, 2)), 228, 132, 254, 254);
    Over(&sheet, FaceFrom(st, 107, 92, 70, c.faceZoom, c.faceSkip), 2, 163);
    Over(&sheet, FaceFrom(st, 70, 68, 45, c.faceZoom, c.faceSkip), 136, 174);
    CutRoundFace(&sheet);
    for (int y = 252; y < 256; ++y)  // the large face stops at row 251, as the game's
      for (int x = 0; x < 112; ++x) sheet.at(x, y)[3] = 0;
    img["CHR_F"] = sheet;

    img["BTLFN"] = btlfc;
    Img plate(128, 32);
    const uint8_t p1[3] = {248, 238, 205}, p2[3] = {200, 170, 110}, p3[3] = {30, 25, 20};
    Img pname = Fit(TextImage(name, 19, p1, p2, p3, false, 2), 110, 28, false);
    Over(&plate, pname, 14, (32 - pname.h) / 2);
    img["BTLNN"] = plate;
    int t2, x2;
    Head(cb, &t2, &x2);
    const int left = std::max(0, std::min(cb.w - 1024, x2 - 512));
    img["BTLCBN"] = Resize(Crop(cb, left, 0, left + 1024, cb.h), 512, 1024);
    img["BTLCEN"] = Crop(ce, 0, ce.h / 4, ce.w, ce.h / 4 + 256);

    char cid[4];
    snprintf(cid, sizeof(cid), "%03d", c.id);
    const std::string id3 = cid, id2 = id3.substr(1), crow3 = kCrowId, crow2 = crow3.substr(1), m = c.script + 3,
                      cm = kCrowModel;
    struct Target {
      const char* kind;
      std::string tmpl;
      std::vector<std::pair<std::string, std::string>> tokens;
    };
    std::vector<Target> targets = {
        {"CHR", "I_CHR_" + crow3, {{"I_CHR_" + crow3, "I_CHR_" + id3}, {"ch" + crow2 + ".png", "ch" + id2 + ".png"}}},
        {"CHR_BU", "I_CHR_BU_" + crow3, {{"I_CHR_BU_" + crow3, "I_CHR_BU_" + id3}, {"chbu" + crow2, "chbu" + id2}}},
        {"CHR_F", "I_CHR_F_" + crow3, {{"I_CHR_F_" + crow3, "I_CHR_F_" + id3}, {"chf_" + crow2, "chf_" + id2}}},
    };
    for (const char* kind : {"BTLFN", "BTLNN", "BTLCBN", "BTLCEN"}) {
      std::string k = kind, lower = k;
      for (auto& ch : lower) ch = static_cast<char>(tolower(ch));
      targets.push_back({kind, "I_" + k + cm, {{"I_" + k + cm, "I_" + k + m}, {lower + cm, lower + m}}});
    }
    for (const auto& t : targets) {
      const std::string symbol = t.tokens[0].second;
      const std::wstring out = outDir + L"\\" + std::wstring(symbol.begin(), symbol.end()) + L".pkg";
      if (IsGameFile(out)) continue;
      const std::wstring tmpl = assets + std::wstring(t.tmpl.begin(), t.tmpl.end()) + L".pkg";
      if (!Build(tmpl, t.tokens, img[t.kind], out)) return fail(L"a portrait package could not be written");
      ++made;
    }
  }
  return made;
}

}  // namespace portraits
