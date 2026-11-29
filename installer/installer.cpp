// CS2FreeParty-Setup.exe: one file, double-click, "Installer".
// Finds Trails of Cold Steel II by itself (Steam libraries, Steam/GOG registry, common folders),
// copies the embedded mod DLL next to the game's exe, and can uninstall it the same way.
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <wincrypt.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../src/lang.h"
#include "pack.h"
#include "portraits.h"
#include "resource.h"

#ifndef RRF_SUBKEY_WOW6464KEY
#define RRF_SUBKEY_WOW6464KEY 0x00010000
#define RRF_SUBKEY_WOW6432KEY 0x00020000
#endif

namespace {

const wchar_t* Title() { return Tr(L"CS2 Free Party - Setup", L"CS2 Free Party - Installation"); }
const wchar_t kGameExe[] = L"ed8_2_PC_US.exe";
const wchar_t kDllName[] = L"xinput9_1_0.dll";
const wchar_t kIniName[] = L"CS2FreeParty.ini";
const char kMarker[] = "CS2FreeParty-mod-marker";
const char kKnownMd5[] = "a970b1eeabfde716156db0dab17d7ef3";
const wchar_t kSteamAppId[] = L"748490";

enum { IDC_PICK = 10, IDC_INSTALL, IDC_UNINSTALL, IDC_LANG };

HWND g_wnd, g_btnInstall, g_btnUninstall, g_btnPick, g_cbLang;

bool g_writeLang = false;  // the language was chosen (window or /lang): store it in the mod settings
std::wstring g_gameDir;  // folder that contains bin\Win32\ed8_2_PC_US.exe
double g_scale = 1.0;

int S(int v) { return static_cast<int>(v * g_scale + 0.5); }

// ---------------------------------------------------------------- files

bool FileExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring Bin(const std::wstring& game) { return game + L"\\bin\\Win32"; }
bool IsGameDir(const std::wstring& d) { return !d.empty() && FileExists(Bin(d) + L"\\" + kGameExe); }

std::string ReadAll(const std::wstring& p) {
  std::ifstream f(p.c_str(), std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

bool IsOurDll(const std::wstring& p) { return ReadAll(p).find(kMarker) != std::string::npos; }

bool InstalledIn(const std::wstring& game) {
  std::wstring dll = Bin(game) + L"\\" + kDllName;
  return FileExists(dll) && IsOurDll(dll);
}

std::wstring Trim(std::wstring s) {
  while (!s.empty() && (s.back() == L'\\' || s.back() == L'/' || iswspace(s.back()))) s.pop_back();
  std::replace(s.begin(), s.end(), L'/', L'\\');
  return s;
}

std::string Md5(const std::wstring& path) {
  std::string data = ReadAll(path), out;
  HCRYPTPROV prov = 0;
  HCRYPTHASH hash = 0;
  if (CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT) &&
      CryptCreateHash(prov, CALG_MD5, 0, 0, &hash) &&
      CryptHashData(hash, reinterpret_cast<const BYTE*>(data.data()), static_cast<DWORD>(data.size()), 0)) {
    BYTE md[16];
    DWORD n = 16;
    if (CryptGetHashParam(hash, HP_HASHVAL, md, &n, 0)) {
      char hex[3];
      for (DWORD i = 0; i < n; ++i) {
        wsprintfA(hex, "%02x", md[i]);
        out += hex;
      }
    }
  }
  if (hash) CryptDestroyHash(hash);
  if (prov) CryptReleaseContext(prov, 0);
  return out;
}

// ---------------------------------------------------------------- detection

std::wstring RegStr(HKEY root, const wchar_t* key, const wchar_t* value, REGSAM view = 0) {
  wchar_t buf[1024];
  DWORD size = sizeof(buf);
  if (RegGetValueW(root, key, value, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | view, nullptr, buf, &size) ==
      ERROR_SUCCESS)
    return buf;
  return L"";
}

std::wstring Utf8ToWide(const std::string& s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
  return w;
}

// All quoted strings of a Valve KeyValues (.vdf/.acf) file, unescaped.
std::vector<std::wstring> VdfStrings(const std::wstring& path) {
  std::string text = ReadAll(path);
  std::vector<std::wstring> out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '"') continue;
    std::string s;
    for (++i; i < text.size() && text[i] != '"'; ++i) {
      if (text[i] == '\\' && i + 1 < text.size()) ++i;
      s += text[i];
    }
    out.push_back(Utf8ToWide(s));
  }
  return out;
}

std::vector<std::wstring> SteamLibraries() {
  std::vector<std::wstring> roots, libs;
  for (auto r : {RegStr(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"),
                 RegStr(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath", RRF_SUBKEY_WOW6432KEY),
                 RegStr(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath", RRF_SUBKEY_WOW6464KEY)})
    if (!r.empty()) roots.push_back(Trim(r));
  for (const auto& root : roots) {
    libs.push_back(root);
    // "path" "G:\\SteamLibrary" (new format) or "1" "G:\\SteamLibrary" (old format)
    auto t = VdfStrings(root + L"\\steamapps\\libraryfolders.vdf");
    for (size_t i = 0; i + 1 < t.size(); ++i) {
      bool key = t[i] == L"path" || (!t[i].empty() && std::all_of(t[i].begin(), t[i].end(), iswdigit));
      if (key && t[i + 1].size() > 2 && t[i + 1][1] == L':') libs.push_back(Trim(t[i + 1]));
    }
  }
  return libs;
}

bool EndsWith(const std::wstring& s, const std::wstring& end) {
  return s.size() >= end.size() && _wcsicmp(s.c_str() + s.size() - end.size(), end.c_str()) == 0;
}

void AddCandidate(std::vector<std::wstring>& c, const std::wstring& d) {
  if (!d.empty()) c.push_back(Trim(d));
}

std::wstring DetectGame() {
  std::vector<std::wstring> c;
  // 1. Steam libraries, using the game's own manifest for its folder name.
  for (const auto& lib : SteamLibraries()) {
    auto t = VdfStrings(lib + L"\\steamapps\\appmanifest_" + kSteamAppId + L".acf");
    for (size_t i = 0; i + 1 < t.size(); ++i)
      if (t[i] == L"installdir") AddCandidate(c, lib + L"\\steamapps\\common\\" + t[i + 1]);
    AddCandidate(c, lib + L"\\steamapps\\common\\Trails of Cold Steel II");
  }
  // 2. Windows "installed programs" entry written by Steam.
  for (REGSAM view : {RRF_SUBKEY_WOW6464KEY, RRF_SUBKEY_WOW6432KEY})
    AddCandidate(c, RegStr(HKEY_LOCAL_MACHINE,
                           L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 748490",
                           L"InstallLocation", view));
  // 3. GOG: any game whose name is "... Cold Steel II".
  HKEY gog;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\GOG.com\\Games", 0, KEY_READ, &gog) ==
      ERROR_SUCCESS) {
    wchar_t sub[256];
    for (DWORD i = 0; RegEnumKeyW(gog, i, sub, 256) == ERROR_SUCCESS; ++i) {
      std::wstring k = std::wstring(L"SOFTWARE\\WOW6432Node\\GOG.com\\Games\\") + sub;
      std::wstring name = RegStr(HKEY_LOCAL_MACHINE, k.c_str(), L"gameName");
      if (EndsWith(name, L"Cold Steel II"))
        AddCandidate(c, RegStr(HKEY_LOCAL_MACHINE, k.c_str(), L"path"));
    }
    RegCloseKey(gog);
  }
  // 4. Usual folders on every drive.
  DWORD drives = GetLogicalDrives();
  for (wchar_t d = L'A'; d <= L'Z'; ++d) {
    if (!(drives & (1u << (d - L'A')))) continue;
    std::wstring r = std::wstring(1, d) + L":";
    for (const wchar_t* sub : {L"\\SteamLibrary", L"\\Steam", L"\\Program Files (x86)\\Steam",
                               L"\\Program Files\\Steam", L"\\Games\\Steam", L"\\Jeux\\Steam"})
      AddCandidate(c, r + sub + L"\\steamapps\\common\\Trails of Cold Steel II");
    AddCandidate(c, r + L"\\GOG Games\\Trails of Cold Steel II");
  }
  for (const auto& d : c)
    if (IsGameDir(d)) return d;
  return L"";
}

// The player may pick the game folder, bin, bin\Win32, or anything inside it.
std::wstring NormalizePick(std::wstring d) {
  d = Trim(d);
  for (int up = 0; up < 4 && !d.empty(); ++up) {
    if (IsGameDir(d)) return d;
    size_t p = d.find_last_of(L'\\');
    if (p == std::wstring::npos) break;
    d = d.substr(0, p);
  }
  return L"";
}

// ---------------------------------------------------------------- install / uninstall

bool GameRunning() {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  PROCESSENTRY32W pe = {sizeof(pe)};
  bool found = false;
  for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe))
    if (_wcsicmp(pe.szExeFile, kGameExe) == 0) found = true;
  CloseHandle(snap);
  return found;
}

bool WriteResource(int id, const std::wstring& dest) {
  HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
  if (!r) return false;
  const void* data = LockResource(LoadResource(nullptr, r));
  DWORD size = SizeofResource(nullptr, r);
  HANDLE f = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  BOOL ok = WriteFile(f, data, size, &written, nullptr);
  CloseHandle(f);
  return ok && written == size;
}

// Error codes for the command-line (elevated) mode.
enum Result { kOk = 0, kFailed = 1, kAccessDenied = 2, kForeignDll = 3 };

// CS2FreeParty.pak (embedded when assets\CS2FreeParty.pak existed at build time): put next to
// the DLL, and its files unpacked into the game folder (portraits of McBurn and Duvalie, new
// names; a game file is never replaced).
const wchar_t kPakName[] = L"CS2FreeParty.pak";
int g_portraits = 0;  // files unpacked by the last install, -1 = error, -2 = no pack in this build

void InstallPack(const std::wstring& game) {
  HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_MOD_PAK), RT_RCDATA);
  if (!r) {
    g_portraits = -2;
    return;
  }
  const auto* data = static_cast<const uint8_t*>(LockResource(LoadResource(nullptr, r)));
  const DWORD size = SizeofResource(nullptr, r);
  std::vector<pack::File> files;
  if (!data || !pack::Read(data, size, &files) || !WriteResource(IDR_MOD_PAK, Bin(game) + L"\\" + kPakName)) {
    g_portraits = -1;
    return;
  }
  g_portraits = 0;
  for (const auto& f : files) {
    std::wstring dest = game + L"\\" + Utf8ToWide(f.path);
    std::replace(dest.begin(), dest.end(), L'/', L'\\');
    if (portraits::IsGameFile(dest)) continue;
    HANDLE h = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
      g_portraits = -1;
      return;
    }
    DWORD put = 0;
    const bool ok = WriteFile(h, f.data.data(), static_cast<DWORD>(f.data.size()), &put, nullptr) && put == f.data.size();
    CloseHandle(h);
    if (!ok) {
      g_portraits = -1;
      return;
    }
    ++g_portraits;
  }
}

// Builds CS2FreeParty.pak from Trails into Reverie (on a machine that has it): "/makepack".
std::wstring ReverieDir(const std::wstring& game) {
  std::vector<std::wstring> libs = SteamLibraries();
  // The library holding the game itself: <library>\steamapps\common\<game>.
  std::wstring lib = game;
  for (int i = 0; i < 3; ++i) {
    const size_t cut = lib.find_last_of(L'\\');
    lib = cut == std::wstring::npos ? L"" : lib.substr(0, cut);
  }
  if (!lib.empty()) libs.insert(libs.begin(), lib);
  return portraits::FindReverie(libs);
}

int MakePack(const std::wstring& game, const std::wstring& out) {
  const std::wstring rev = ReverieDir(game);
  if (rev.empty()) return -2;
  wchar_t tmp[MAX_PATH];
  GetTempPathW(MAX_PATH, tmp);
  const std::wstring dir = std::wstring(tmp) + L"CS2FreeParty-pack";
  CreateDirectoryW(dir.c_str(), nullptr);
  std::wstring error;
  const int made = portraits::Make(game, rev, dir, &error);
  if (made <= 0) return -1;
  std::vector<pack::File> files;
  for (const auto& name : portraits::Names()) {
    const std::wstring path = dir + L"\\" + name + L".pkg";
    std::string data = ReadAll(path);
    DeleteFileW(path.c_str());
    if (data.empty()) continue;
    pack::File f;
    f.path = "data/asset/D3D11/" + std::string(name.begin(), name.end()) + ".pkg";
    f.data.assign(data.begin(), data.end());
    files.push_back(std::move(f));
  }
  RemoveDirectoryW(dir.c_str());
  return pack::Write(out, files) ? static_cast<int>(files.size()) : -1;
}

Result DoInstall(const std::wstring& game) {
  std::wstring bin = Bin(game), dll = bin + L"\\" + kDllName, ini = bin + L"\\" + kIniName;
  if (FileExists(dll) && !IsOurDll(dll)) return kForeignDll;
  if (!WriteResource(IDR_MOD_DLL, dll))
    return GetLastError() == ERROR_ACCESS_DENIED ? kAccessDenied : kFailed;
  if (!FileExists(ini)) WriteResource(IDR_MOD_INI, ini);  // never overwrite the player's presets
  if (g_writeLang) WritePrivateProfileStringW(L"General", L"Language", LangCode(CurrentLang()), ini.c_str());
  DeleteFileW((bin + L"\\CS2FreeParty.running").c_str());
  InstallPack(game);
  return kOk;
}

// Portrait packages made at install time (new names in data/asset/D3D11). Only deleted when
// uncompressed (flags 0 in the first entry): the game's own are all compressed.
void RemoveMadePortraits(const std::wstring& game) {
  for (const std::wstring& name : portraits::Names()) {
    std::wstring path = game + L"\\data\\asset\\D3D11\\" + name + L".pkg";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) continue;
    unsigned char head[8 + 0x50] = {};
    DWORD got = 0;
    const bool ok = ReadFile(f, head, sizeof(head), &got, nullptr) && got == sizeof(head);
    CloseHandle(f);
    DWORD flags = 0;
    memcpy(&flags, head + 8 + 0x4C, sizeof(flags));
    if (ok && flags == 0) DeleteFileW(path.c_str());
  }
}

Result DoUninstall(const std::wstring& game, bool removeSettings) {
  std::wstring bin = Bin(game), dll = bin + L"\\" + kDllName;
  if (FileExists(dll)) {
    if (!IsOurDll(dll)) return kForeignDll;
    if (!DeleteFileW(dll.c_str())) return GetLastError() == ERROR_ACCESS_DENIED ? kAccessDenied : kFailed;
  }
  DeleteFileW((bin + L"\\CS2FreeParty.log").c_str());
  DeleteFileW((bin + L"\\CS2FreeParty.old.log").c_str());
  DeleteFileW((bin + L"\\CS2FreeParty.running").c_str());
  RemoveMadePortraits(game);
  DeleteFileW((bin + L"\\" + kPakName).c_str());
  if (removeSettings) DeleteFileW((bin + L"\\" + kIniName).c_str());
  return kOk;
}

// Same action again with administrator rights (game installed under Program Files).
Result RunElevated(const std::wstring& args) {
  wchar_t self[MAX_PATH];
  GetModuleFileNameW(nullptr, self, MAX_PATH);
  SHELLEXECUTEINFOW sei = {sizeof(sei)};
  sei.fMask = SEE_MASK_NOCLOSEPROCESS;
  sei.hwnd = g_wnd;
  sei.lpVerb = L"runas";
  sei.lpFile = self;
  sei.lpParameters = args.c_str();
  sei.nShow = SW_HIDE;
  if (!ShellExecuteExW(&sei)) return kFailed;  // the player refused the Windows prompt
  WaitForSingleObject(sei.hProcess, INFINITE);
  DWORD code = kFailed;
  GetExitCodeProcess(sei.hProcess, &code);
  CloseHandle(sei.hProcess);
  return static_cast<Result>(code);
}

// ---------------------------------------------------------------- window (themed)
//
// Everything is painted by hand: dark steel background, crimson banner with the emblem,
// gold titles, owner-drawn buttons. Texts live in globals and are drawn in WM_PAINT.

// Two themes. THEME_AZURE is chosen by build.bat when a custom icon (assets\custom.ico) is
// used: azure like Crossbell, soft green and gold to match a KeA portrait. Default: crimson.
#ifdef THEME_AZURE
const COLORREF kBg = RGB(14, 24, 40), kPanel = RGB(22, 38, 60), kPanelHot = RGB(34, 56, 86),
               kPanelPressed = RGB(16, 28, 46), kLine = RGB(40, 62, 92);
const COLORREF kBannerA = RGB(18, 58, 110), kBannerB = RGB(56, 136, 200);
const COLORREF kAccent = RGB(196, 226, 120), kAccentDark = RGB(122, 160, 60);  // KeA's hair
const COLORREF kGoldLine = RGB(236, 204, 96);                                    // KeA's eyes
const COLORREF kTitleColor = RGB(236, 248, 204);
const COLORREF kPrimary = RGB(132, 188, 64), kPrimaryDark = RGB(98, 146, 44), kPrimaryHot = RGB(154, 210, 86),
               kPrimaryText = RGB(14, 34, 60), kPrimaryBorder = RGB(236, 204, 96), kPrimaryOff = RGB(46, 62, 80);
const COLORREF kLogoInset = RGB(232, 244, 252);
const COLORREF kText = RGB(232, 238, 246), kMuted = RGB(140, 162, 190);
const COLORREF kGreen = RGB(160, 226, 120), kErr = RGB(240, 120, 120);
#else
const COLORREF kBg = RGB(21, 24, 31), kPanel = RGB(30, 34, 43), kPanelHot = RGB(48, 54, 66),
               kPanelPressed = RGB(24, 27, 34), kLine = RGB(50, 55, 66);
const COLORREF kBannerA = RGB(70, 8, 18), kBannerB = RGB(150, 20, 38);
const COLORREF kAccent = RGB(214, 176, 92), kAccentDark = RGB(140, 104, 40);
const COLORREF kGoldLine = RGB(214, 176, 92);
const COLORREF kTitleColor = RGB(214, 176, 92);
const COLORREF kPrimary = RGB(150, 20, 38), kPrimaryDark = RGB(70, 8, 18), kPrimaryHot = RGB(185, 30, 52),
               kPrimaryText = RGB(255, 246, 225), kPrimaryBorder = RGB(214, 176, 92), kPrimaryOff = RGB(60, 40, 44);
const COLORREF kLogoInset = RGB(16, 18, 24);
const COLORREF kText = RGB(230, 232, 236), kMuted = RGB(150, 156, 168);
const COLORREF kGreen = RGB(120, 200, 140), kErr = RGB(235, 110, 110);
#endif

HFONT g_title, g_label, g_btnFont, g_small;
HICON g_logo;
std::wstring g_pathText, g_statusText;
COLORREF g_statusColor = kMuted;

HWND g_hover = nullptr;

void Invalidate() { InvalidateRect(g_wnd, nullptr, FALSE); }

void SetStatus(const std::wstring& s, COLORREF c = kMuted) {
  g_statusText = s;
  g_statusColor = c;
  Invalidate();
}

void RefreshUi() {
  bool found = IsGameDir(g_gameDir);
  bool installed = found && InstalledIn(g_gameDir);
  g_pathText = found ? g_gameDir
                     : Tr(L"I could not find the game by myself: click \"Choose the folder…\".",
                          L"Je n'ai pas trouvé le jeu tout seul : clique sur « Choisir le dossier… ».");
  SetWindowTextW(g_btnInstall, installed ? Tr(L"UPDATE", L"METTRE À JOUR") : Tr(L"INSTALL", L"INSTALLER"));
  EnableWindow(g_btnInstall, found);
  EnableWindow(g_btnUninstall, installed);
  if (g_statusText.empty() || g_statusColor == kMuted)
    SetStatus(!found ? L"" : installed ? Tr(L"The mod is installed.", L"Le mod est installé.")
                                       : Tr(L"Ready to install.", L"Prêt à installer."));
  Invalidate();
}

bool WaitGameClosed() {
  while (GameRunning()) {
    if (MessageBoxW(g_wnd, Tr(L"The game is running. Close it, then click OK.", L"Le jeu est ouvert. Ferme-le, puis clique sur OK."), Title(),
                    MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
      return false;
  }
  return true;
}

void Explain(Result r) {
  if (r == kForeignDll)
    MessageBoxW(g_wnd,
                Tr(L"Another mod already uses the file xinput9_1_0.dll in the game folder.\n"
                   L"To avoid breaking anything, I leave it alone.",
                   L"Un autre mod utilise déjà le fichier xinput9_1_0.dll dans le dossier du jeu.\n"
                   L"Pour ne rien casser, je n'y touche pas."),
                Title(), MB_ICONWARNING);
  else if (r != kOk)
    MessageBoxW(g_wnd,
                Tr(L"Cannot write to the game folder.\nTry again and accept the Windows prompt.",
                   L"Impossible d'écrire dans le dossier du jeu.\nRéessaie en acceptant la demande de Windows."),
                Title(), MB_ICONERROR);
}

void OnInstall() {
  if (!WaitGameClosed()) return;
  if (Md5(Bin(g_gameDir) + L"\\" + kGameExe) != kKnownMd5 &&
      MessageBoxW(g_wnd,
                  Tr(L"Your version of the game is not the one the mod was tested with.\n"
                     L"The mod pauses itself if it does not recognize it (no risk).\n\n"
                     L"Install anyway?",
                     L"Ta version du jeu n'est pas celle pour laquelle le mod a été testé.\n"
                     L"Le mod se mettra en pause tout seul s'il ne la reconnaît pas (sans risque).\n\n"
                     L"Installer quand même ?"),
                  Title(), MB_YESNO | MB_ICONQUESTION) != IDYES)
    return;
  Result r = DoInstall(g_gameDir);
  if (r == kAccessDenied)
    r = RunElevated(L"/lang " + std::wstring(LangCode(CurrentLang())) + L" /install \"" + g_gameDir + L"\"");
  if (r == kOk) {
    SetStatus(Tr(L"Installed! Start the game, then press F8.", L"C'est installé ! Lance le jeu, puis touche F8."), kGreen);
    RefreshUi();
    std::wstring msg = Tr(L"Installed!\n\n"
                          L"Start the game as usual (from Steam), load your save,\n"
                          L"then press the F8 key to choose your party.",
                          L"C'est installé !\n\n"
                          L"Lance le jeu comme d'habitude (depuis Steam), charge ta partie,\n"
                          L"puis appuie sur la touche F8 pour choisir ton équipe.");
    if (g_portraits == -1)
      msg += Tr(L"\n\nThe mod's data (CS2FreeParty.pak) could not be unpacked.",
                L"\n\nLes données du mod (CS2FreeParty.pak) n'ont pas pu être décompressées.");
    MessageBoxW(g_wnd, msg.c_str(), Title(), MB_ICONINFORMATION);
  } else {
    SetStatus(Tr(L"The installation did not complete.", L"L'installation n'a pas abouti."), kErr);
    RefreshUi();
    Explain(r);
  }
}

void OnUninstall() {
  if (!WaitGameClosed()) return;
  int keep = MessageBoxW(g_wnd,
                         Tr(L"Keep your saved formations for next time?\n\n"
                            L"Yes: they stay (nothing else of the mod remains).\n"
                            L"No: everything is removed.",
                            L"Garder tes formations enregistrées pour une prochaine fois ?\n\n"
                            L"Oui : elles restent (rien d'autre ne reste du mod).\n"
                            L"Non : tout est supprimé."),
                         Title(), MB_YESNOCANCEL | MB_ICONQUESTION);
  if (keep == IDCANCEL) return;
  bool all = keep == IDNO;
  Result r = DoUninstall(g_gameDir, all);
  if (r == kAccessDenied) r = RunElevated(L"/uninstall \"" + g_gameDir + L"\"" + (all ? L" /all" : L""));
  if (r == kOk) {
    SetStatus(Tr(L"Uninstalled. The game is as it was.", L"Désinstallé. Le jeu est comme avant."), kGreen);
  } else {
    SetStatus(Tr(L"The uninstallation did not complete.", L"La désinstallation n'a pas abouti."), kErr);
    Explain(r);
  }
  RefreshUi();
}

void OnPick() {
  IFileOpenDialog* dlg = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
  DWORD opts = 0;
  dlg->GetOptions(&opts);
  dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
  dlg->SetTitle(Tr(L"Choose the \"Trails of Cold Steel II\" folder", L"Choisis le dossier « Trails of Cold Steel II »"));
  if (SUCCEEDED(dlg->Show(g_wnd))) {
    IShellItem* item = nullptr;
    if (SUCCEEDED(dlg->GetResult(&item))) {
      PWSTR path = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        std::wstring game = NormalizePick(path);
        if (game.empty())
          MessageBoxW(g_wnd,
                      Tr(L"This folder does not contain the game.\n"
                         L"Choose the \"Trails of Cold Steel II\" folder (the one that contains \"bin\" and \"data\").",
                         L"Ce dossier ne contient pas le jeu.\n"
                         L"Choisis le dossier « Trails of Cold Steel II » (celui qui contient « bin » et « data »)."),
                      Title(), MB_ICONWARNING);
        else
          g_gameDir = game;
        CoTaskMemFree(path);
      }
      item->Release();
    }
  }
  dlg->Release();
  RefreshUi();
}

// --- painting helpers

void Fill(HDC dc, int x, int y, int w, int h, COLORREF c) {
  RECT r = {x, y, x + w, y + h};
  HBRUSH b = CreateSolidBrush(c);
  FillRect(dc, &r, b);
  DeleteObject(b);
}

void GradientH(HDC dc, int x, int y, int w, int h, COLORREF a, COLORREF b) {
  TRIVERTEX v[2] = {{x, y, static_cast<COLOR16>(GetRValue(a) << 8), static_cast<COLOR16>(GetGValue(a) << 8),
                     static_cast<COLOR16>(GetBValue(a) << 8), 0xFF00},
                    {x + w, y + h, static_cast<COLOR16>(GetRValue(b) << 8), static_cast<COLOR16>(GetGValue(b) << 8),
                     static_cast<COLOR16>(GetBValue(b) << 8), 0xFF00}};
  GRADIENT_RECT gr = {0, 1};
  GradientFill(dc, v, 2, &gr, 1, GRADIENT_FILL_RECT_H);
}

void Frame(HDC dc, const RECT& r, COLORREF c, int width) {
  HPEN pen = CreatePen(PS_INSIDEFRAME, width, c);
  HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
  Rectangle(dc, r.left, r.top, r.right, r.bottom);
  SelectObject(dc, op);
  SelectObject(dc, ob);
  DeleteObject(pen);
}

void Text(HDC dc, const std::wstring& s, RECT r, HFONT f, COLORREF c, UINT fmt) {
  SelectObject(dc, f);
  SetTextColor(dc, c);
  SetBkMode(dc, TRANSPARENT);
  DrawTextW(dc, s.c_str(), -1, &r, fmt | DT_NOPREFIX);
}

void Paint(HWND hwnd) {
  PAINTSTRUCT ps;
  HDC screen = BeginPaint(hwnd, &ps);
  RECT cr;
  GetClientRect(hwnd, &cr);
  HDC dc = CreateCompatibleDC(screen);
  HBITMAP bmp = CreateCompatibleBitmap(screen, cr.right, cr.bottom);
  HGDIOBJ old = SelectObject(dc, bmp);

  Fill(dc, 0, 0, cr.right, cr.bottom, kBg);
  // Banner.
  GradientH(dc, 0, 0, cr.right, S(118), kBannerA, kBannerB);
  Fill(dc, 0, S(118), cr.right, S(3), kGoldLine);
  Fill(dc, 0, S(121), cr.right, S(1), kAccentDark);
  // Portrait frame: gold border, dark inset, then the icon.
  Fill(dc, S(16), S(9), S(100), S(100), kGoldLine);
  Fill(dc, S(18), S(11), S(96), S(96), kAccentDark);
  Fill(dc, S(19), S(12), S(94), S(94), kLogoInset);
  DrawIconEx(dc, S(20), S(13), g_logo, S(92), S(92), 0, nullptr, DI_NORMAL);
  Text(dc, L"CS2 FREE PARTY", {S(126), S(24), cr.right - S(16), S(64)}, g_title, kTitleColor, DT_LEFT | DT_SINGLELINE);
  Text(dc, Tr(L"Choose your party in Trails of Cold Steel II", L"Choisis ton équipe dans Trails of Cold Steel II"),
       {S(128), S(68), cr.right - S(16), S(94)}, g_label,
       kText, DT_LEFT | DT_SINGLELINE);

  // Game folder panel.
  RECT panel = {S(20), S(142), cr.right - S(20), S(222)};
  Fill(dc, panel.left, panel.top, panel.right - panel.left, panel.bottom - panel.top, kPanel);
  Fill(dc, panel.left, panel.top, S(4), panel.bottom - panel.top, kAccent);
  Text(dc, Tr(L"GAME FOLDER", L"DOSSIER DU JEU"), {S(36), S(150), S(300), S(170)}, g_small, kAccent,
       DT_LEFT | DT_SINGLELINE);
  Text(dc, g_pathText, {S(36), S(172), cr.right - S(36), S(214)}, g_label,
       IsGameDir(g_gameDir) ? kText : kErr, DT_LEFT | DT_WORDBREAK | DT_PATH_ELLIPSIS);

  // Status and footer.
  Text(dc, g_statusText, {S(20), S(352), cr.right - S(20), S(374)}, g_label, g_statusColor,
       DT_CENTER | DT_SINGLELINE);
  Fill(dc, S(20), S(388), cr.right - S(40), S(1), kLine);
  Text(dc, Tr(L"Unofficial mod  ·  no game file is modified", L"Mod non officiel  ·  aucun fichier du jeu n'est modifié"),
       {S(20), S(397), S(396), S(417)}, g_small, kMuted, DT_LEFT | DT_SINGLELINE);

  BitBlt(screen, 0, 0, cr.right, cr.bottom, dc, 0, 0, SRCCOPY);
  SelectObject(dc, old);
  DeleteObject(bmp);
  DeleteDC(dc);
  EndPaint(hwnd, &ps);
}

// Language menu, drawn like the rest: dark panel, light text, accent on the hovered entry.
void DrawLangItem(const DRAWITEMSTRUCT* di) {
  HDC dc = di->hDC;
  RECT r = di->rcItem;
  bool selected = di->itemState & ODS_SELECTED;
  bool field = di->itemState & ODS_COMBOBOXEDIT;  // the closed box itself
  Fill(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, selected && !field ? kPanelHot : kPanel);
  if (di->itemID == static_cast<UINT>(-1)) return;
  wchar_t text[32] = {};
  SendMessageW(di->hwndItem, CB_GETLBTEXT, di->itemID, reinterpret_cast<LPARAM>(text));
  r.left += S(8);
  Text(dc, text, r, g_label, selected && !field ? kAccent : kText, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void ApplyLanguage() {
  SetWindowTextW(g_wnd, Title());
  SetWindowTextW(g_btnPick, Tr(L"Choose the folder…", L"Choisir le dossier…"));
  SetWindowTextW(g_btnUninstall, Tr(L"Uninstall", L"Désinstaller"));
  g_statusText.clear();
  g_statusColor = kMuted;
  RefreshUi();
  InvalidateRect(g_btnPick, nullptr, FALSE);
  InvalidateRect(g_btnUninstall, nullptr, FALSE);
}

void DrawButton(const DRAWITEMSTRUCT* di) {
  HDC dc = di->hDC;
  RECT r = di->rcItem;
  bool primary = di->CtlID == IDC_INSTALL;
  bool disabled = di->itemState & ODS_DISABLED;
  bool pressed = di->itemState & ODS_SELECTED;
  bool hot = g_hover == di->hwndItem && !disabled;

  COLORREF bg, border, fg;
  if (primary) {
    bg = disabled ? kPrimaryOff : pressed ? kPrimaryDark : hot ? kPrimaryHot : kPrimary;
    border = disabled ? kLine : kPrimaryBorder;
    fg = disabled ? kMuted : kPrimaryText;
  } else {
    bg = disabled ? kBg : pressed ? kPanelPressed : hot ? kPanelHot : kPanel;
    border = disabled ? kLine : hot ? kAccent : kAccentDark;
    fg = disabled ? kLine : kText;
  }
  Fill(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, bg);
  if (primary && !disabled) GradientH(dc, r.left, r.top, r.right - r.left, S(3), kGoldLine, kAccent);
  Frame(dc, r, border, primary ? S(2) : 1);
  wchar_t text[64];
  GetWindowTextW(di->hwndItem, text, 64);
  if (pressed) OffsetRect(&r, 0, 1);
  Text(dc, text, r, primary ? g_btnFont : g_label, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  if ((di->itemState & ODS_FOCUS) && !primary) {
    RECT f = di->rcItem;
    InflateRect(&f, -S(4), -S(4));
    DrawFocusRect(dc, &f);
  }
}

// Hover tracking for the owner-drawn buttons.
LRESULT CALLBACK ButtonProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
  if (msg == WM_MOUSEMOVE && g_hover != hwnd) {
    HWND prev = g_hover;
    g_hover = hwnd;
    TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
    TrackMouseEvent(&tme);
    InvalidateRect(hwnd, nullptr, FALSE);
    if (prev) InvalidateRect(prev, nullptr, FALSE);
  } else if (msg == WM_MOUSELEAVE && g_hover == hwnd) {
    g_hover = nullptr;
    InvalidateRect(hwnd, nullptr, FALSE);
  } else if (msg == WM_SETCURSOR) {
    SetCursor(LoadCursorW(nullptr, IsWindowEnabled(hwnd) ? IDC_HAND : IDC_ARROW));
    return TRUE;
  }
  return DefSubclassProc(hwnd, msg, wp, lp);
}

HWND MakeButton(const wchar_t* text, int x, int y, int w, int h, int id) {
  HWND b = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, S(x), S(y), S(w),
                           S(h), g_wnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
  SetWindowSubclass(b, ButtonProc, 1, 0);
  return b;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_COMMAND:
      switch (LOWORD(wp)) {
        case IDC_PICK: OnPick(); break;
        case IDC_INSTALL: OnInstall(); break;
        case IDC_UNINSTALL: OnUninstall(); break;
        case IDC_LANG:
          if (HIWORD(wp) == CBN_SELCHANGE) {
            SetLang(SendMessageW(g_cbLang, CB_GETCURSEL, 0, 0) == 1 ? Lang::Fr : Lang::En);
            ApplyLanguage();
          }
          break;
      }
      return 0;
    case WM_MEASUREITEM: {
      auto* mi = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
      if (mi->CtlType == ODT_COMBOBOX) mi->itemHeight = S(22);
      return TRUE;
    }
    case WM_DRAWITEM: {
      auto* di = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
      if (di->CtlType == ODT_COMBOBOX) DrawLangItem(di);
      else DrawButton(di);
      return TRUE;
    }
    case WM_CTLCOLORLISTBOX: {
      static HBRUSH panel = CreateSolidBrush(kPanel);
      return reinterpret_cast<LRESULT>(panel);
    }
    case WM_ERASEBKGND:
      return 1;  // everything is painted in WM_PAINT (double-buffered)
    case WM_PAINT:
      Paint(hwnd);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

HFONT Font(const wchar_t* face, int px, int weight) {
  return CreateFontW(-S(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
}

void DarkTitleBar(HWND hwnd) {
  // Windows 10/11: dark caption; Windows 11: caption tinted like the banner. Ignored elsewhere.
  BOOL dark = TRUE;
  DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
  COLORREF caption = kBannerA, text = kTitleColor;
  DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
  DwmSetWindowAttribute(hwnd, 36 /* DWMWA_TEXT_COLOR */, &text, sizeof(text));
}

std::wstring ArgAfter(int argc, wchar_t** argv, int i) { return i + 1 < argc ? argv[i + 1] : L""; }

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  // Command-line mode, used for the elevated retry: /install "<game>" | /uninstall "<game>" [/all]
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  for (int i = 1; i + 1 < argc; ++i)
    if (_wcsicmp(argv[i], L"/lang") == 0) {
      SetLang(LangFromCode(argv[i + 1]));
      g_writeLang = true;
    }
  for (int i = 1; i < argc; ++i) {
    if (_wcsicmp(argv[i], L"/detect") == 0) {  // diagnostics: writes the detected folder to a file
      std::wstring found = DetectGame();
      std::ofstream(ArgAfter(argc, argv, i).c_str(), std::ios::binary)
          << std::string(found.begin(), found.end()) << "\n";
      return found.empty() ? kFailed : kOk;
    }
    std::wstring game = NormalizePick(ArgAfter(argc, argv, i));
    if (_wcsicmp(argv[i], L"/install") == 0) return game.empty() ? kFailed : DoInstall(game);
    if (_wcsicmp(argv[i], L"/makepack") == 0) {  // /makepack "<game>" "<out.pak>" (needs Reverie)
      if (game.empty() || argc <= i + 2) return kFailed;
      const int n = MakePack(game, argv[i + 2]);
      return n > 0 ? kOk : kFailed;
    }
    if (_wcsicmp(argv[i], L"/uninstall") == 0) {
      bool all = argc > i + 2 && _wcsicmp(argv[i + 2], L"/all") == 0;
      return game.empty() ? kFailed : DoUninstall(game, all);
    }
  }

  g_writeLang = true;  // window mode: the menu shows the language that will be used
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);
  HDC sdc = GetDC(nullptr);
  g_scale = GetDeviceCaps(sdc, LOGPIXELSY) / 96.0;
  ReleaseDC(nullptr, sdc);

  g_logo = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, S(92), S(92), 0));
  WNDCLASSW wc = {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
  wc.lpszClassName = L"CS2FreePartySetup";
  RegisterClassW(&wc);

  g_title = Font(L"Georgia", 30, FW_BOLD);
  g_label = Font(L"Segoe UI", 15, FW_NORMAL);
  g_btnFont = Font(L"Georgia", 20, FW_BOLD);
  g_small = Font(L"Segoe UI Semibold", 12, FW_SEMIBOLD);

  DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT r = {0, 0, S(520), S(424)};
  AdjustWindowRect(&r, style, FALSE);
  int w = r.right - r.left, h = r.bottom - r.top;
  RECT work;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  g_wnd = CreateWindowExW(0, wc.lpszClassName, Title(), style, work.left + (work.right - work.left - w) / 2,
                          work.top + (work.bottom - work.top - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
  DarkTitleBar(g_wnd);

  g_gameDir = DetectGame();
  // Language: the installed mod's own setting if there is one, else English.
  if (IsGameDir(g_gameDir)) {
    wchar_t code[8] = {};
    GetPrivateProfileStringW(L"General", L"Language", L"en", code, 8, (Bin(g_gameDir) + L"\\" + kIniName).c_str());
    SetLang(LangFromCode(code));
  }

  g_btnPick = MakeButton(L"", 300, 228, 200, 32, IDC_PICK);
  g_btnInstall = MakeButton(L"", 20, 276, 480, 58, IDC_INSTALL);
  g_btnUninstall = MakeButton(L"", 20, 228, 150, 32, IDC_UNINSTALL);
  g_cbLang = CreateWindowExW(0, L"COMBOBOX", L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                             S(404), S(391), S(96), S(120), g_wnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LANG)),
                             nullptr, nullptr);
  SendMessageW(g_cbLang, WM_SETFONT, reinterpret_cast<WPARAM>(g_label), FALSE);
  for (Lang l : {Lang::En, Lang::Fr})
    SendMessageW(g_cbLang, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LangName(l)));
  SendMessageW(g_cbLang, CB_SETCURSEL, static_cast<WPARAM>(CurrentLang()), 0);
  ApplyLanguage();
  ShowWindow(g_wnd, show);
  SetFocus(g_btnInstall);

  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    if (!IsDialogMessageW(g_wnd, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
  CoUninitialize();
  return 0;
}
