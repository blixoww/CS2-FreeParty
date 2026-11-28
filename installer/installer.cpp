// CS2FreeParty-Setup.exe: one file, double-click, "Installer".
// Finds Trails of Cold Steel II by itself (Steam libraries, Steam/GOG registry, common folders),
// copies the embedded mod DLL next to the game's exe, and can uninstall it the same way.
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <wincrypt.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "resource.h"

#ifndef RRF_SUBKEY_WOW6464KEY
#define RRF_SUBKEY_WOW6464KEY 0x00010000
#define RRF_SUBKEY_WOW6432KEY 0x00020000
#endif

namespace {

const wchar_t kTitle[] = L"CS2 Free Party - Installation";
const wchar_t kGameExe[] = L"ed8_2_PC_US.exe";
const wchar_t kDllName[] = L"xinput9_1_0.dll";
const wchar_t kIniName[] = L"CS2FreeParty.ini";
const char kMarker[] = "CS2FreeParty-mod-marker";
const char kKnownMd5[] = "a970b1eeabfde716156db0dab17d7ef3";
const wchar_t kSteamAppId[] = L"748490";

enum { IDC_PICK = 10, IDC_INSTALL, IDC_UNINSTALL };

HWND g_wnd, g_lblPath, g_lblStatus, g_btnInstall, g_btnUninstall;
HFONT g_font, g_big;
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

Result DoInstall(const std::wstring& game) {
  std::wstring bin = Bin(game), dll = bin + L"\\" + kDllName, ini = bin + L"\\" + kIniName;
  if (FileExists(dll) && !IsOurDll(dll)) return kForeignDll;
  if (!WriteResource(IDR_MOD_DLL, dll))
    return GetLastError() == ERROR_ACCESS_DENIED ? kAccessDenied : kFailed;
  if (!FileExists(ini)) WriteResource(IDR_MOD_INI, ini);  // never overwrite the player's presets
  DeleteFileW((bin + L"\\CS2FreeParty.running").c_str());
  return kOk;
}

Result DoUninstall(const std::wstring& game, bool removeSettings) {
  std::wstring bin = Bin(game), dll = bin + L"\\" + kDllName;
  if (FileExists(dll)) {
    if (!IsOurDll(dll)) return kForeignDll;
    if (!DeleteFileW(dll.c_str())) return GetLastError() == ERROR_ACCESS_DENIED ? kAccessDenied : kFailed;
  }
  DeleteFileW((bin + L"\\CS2FreeParty.log").c_str());
  DeleteFileW((bin + L"\\CS2FreeParty.running").c_str());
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

// ---------------------------------------------------------------- window

void SetStatus(const std::wstring& s) { SetWindowTextW(g_lblStatus, s.c_str()); }

void RefreshUi() {
  bool found = IsGameDir(g_gameDir);
  bool installed = found && InstalledIn(g_gameDir);
  SetWindowTextW(g_lblPath, found ? (L"Jeu trouvé :\n" + g_gameDir).c_str()
                                  : L"Je n'ai pas trouvé le jeu tout seul.\n"
                                    L"Clique sur « Choisir le dossier du jeu… ».");
  SetWindowTextW(g_btnInstall, installed ? L"Mettre à jour" : L"Installer");
  EnableWindow(g_btnInstall, found);
  EnableWindow(g_btnUninstall, installed);
}

bool WaitGameClosed() {
  while (GameRunning()) {
    if (MessageBoxW(g_wnd, L"Le jeu est ouvert. Ferme-le, puis clique sur OK.", kTitle,
                    MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
      return false;
  }
  return true;
}

void Explain(Result r) {
  if (r == kForeignDll)
    MessageBoxW(g_wnd,
                L"Un autre mod utilise déjà le fichier xinput9_1_0.dll dans le dossier du jeu.\n"
                L"Pour ne rien casser, je n'y touche pas.",
                kTitle, MB_ICONWARNING);
  else if (r != kOk)
    MessageBoxW(g_wnd, L"Impossible d'écrire dans le dossier du jeu.\nRéessaie en acceptant la demande de Windows.",
                kTitle, MB_ICONERROR);
}

void OnInstall() {
  if (!WaitGameClosed()) return;
  if (Md5(Bin(g_gameDir) + L"\\" + kGameExe) != kKnownMd5 &&
      MessageBoxW(g_wnd,
                  L"Ta version du jeu n'est pas celle pour laquelle le mod a été testé.\n"
                  L"Le mod se mettra en pause tout seul s'il ne la reconnaît pas (sans risque).\n\n"
                  L"Installer quand même ?",
                  kTitle, MB_YESNO | MB_ICONQUESTION) != IDYES)
    return;
  Result r = DoInstall(g_gameDir);
  if (r == kAccessDenied) r = RunElevated(L"/install \"" + g_gameDir + L"\"");
  RefreshUi();
  if (r == kOk) {
    SetStatus(L"C'est installé !");
    MessageBoxW(g_wnd,
                L"C'est installé !\n\n"
                L"Lance le jeu comme d'habitude (depuis Steam), charge ta partie,\n"
                L"puis appuie sur la touche F8 pour choisir ton équipe.",
                kTitle, MB_ICONINFORMATION);
  } else {
    SetStatus(L"L'installation n'a pas abouti.");
    Explain(r);
  }
}

void OnUninstall() {
  if (!WaitGameClosed()) return;
  int keep = MessageBoxW(g_wnd,
                         L"Garder tes formations enregistrées pour une prochaine fois ?\n\n"
                         L"Oui : elles restent (rien d'autre ne reste du mod).\n"
                         L"Non : tout est supprimé.",
                         kTitle, MB_YESNOCANCEL | MB_ICONQUESTION);
  if (keep == IDCANCEL) return;
  bool all = keep == IDNO;
  Result r = DoUninstall(g_gameDir, all);
  if (r == kAccessDenied) r = RunElevated(L"/uninstall \"" + g_gameDir + L"\"" + (all ? L" /all" : L""));
  RefreshUi();
  if (r == kOk) {
    SetStatus(L"Le mod est désinstallé. Le jeu est comme avant.");
  } else {
    SetStatus(L"La désinstallation n'a pas abouti.");
    Explain(r);
  }
}

void OnPick() {
  IFileOpenDialog* dlg = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
  DWORD opts = 0;
  dlg->GetOptions(&opts);
  dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
  dlg->SetTitle(L"Choisis le dossier « Trails of Cold Steel II »");
  if (SUCCEEDED(dlg->Show(g_wnd))) {
    IShellItem* item = nullptr;
    if (SUCCEEDED(dlg->GetResult(&item))) {
      PWSTR path = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        std::wstring game = NormalizePick(path);
        if (game.empty())
          MessageBoxW(g_wnd,
                      L"Ce dossier ne contient pas le jeu.\n"
                      L"Choisis le dossier « Trails of Cold Steel II » (celui qui contient « bin » et « data »).",
                      kTitle, MB_ICONWARNING);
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

HWND Make(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, HFONT f) {
  HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), g_wnd,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
  SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
  return c;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_COMMAND:
      switch (LOWORD(wp)) {
        case IDC_PICK: OnPick(); break;
        case IDC_INSTALL: OnInstall(); break;
        case IDC_UNINSTALL: OnUninstall(); break;
      }
      return 0;
    case WM_CTLCOLORSTATIC:
      SetBkMode(reinterpret_cast<HDC>(wp), TRANSPARENT);
      return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

std::wstring ArgAfter(int argc, wchar_t** argv, int i) { return i + 1 < argc ? argv[i + 1] : L""; }

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  // Command-line mode, used for the elevated retry: /install "<game>" | /uninstall "<game>" [/all]
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  for (int i = 1; i < argc; ++i) {
    if (_wcsicmp(argv[i], L"/detect") == 0) {  // diagnostics: writes the detected folder to a file
      std::wstring found = DetectGame();
      std::ofstream(ArgAfter(argc, argv, i).c_str(), std::ios::binary)
          << std::string(found.begin(), found.end()) << "\n";
      return found.empty() ? kFailed : kOk;
    }
    std::wstring game = NormalizePick(ArgAfter(argc, argv, i));
    if (_wcsicmp(argv[i], L"/install") == 0) return game.empty() ? kFailed : DoInstall(game);
    if (_wcsicmp(argv[i], L"/uninstall") == 0) {
      bool all = argc > i + 2 && _wcsicmp(argv[i + 2], L"/all") == 0;
      return game.empty() ? kFailed : DoUninstall(game, all);
    }
  }

  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);
  HDC dc = GetDC(nullptr);
  g_scale = GetDeviceCaps(dc, LOGPIXELSY) / 96.0;
  ReleaseDC(nullptr, dc);

  WNDCLASSW wc = {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
  wc.lpszClassName = L"CS2FreePartySetup";
  RegisterClassW(&wc);

  g_font = CreateFontW(-S(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  g_big = CreateFontW(-S(22), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

  DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT r = {0, 0, S(480), S(330)};
  AdjustWindowRect(&r, style, FALSE);
  g_wnd = CreateWindowExW(0, wc.lpszClassName, kTitle, style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                          r.bottom - r.top, nullptr, nullptr, inst, nullptr);

  Make(L"STATIC", L"CS2 Free Party", 0, 24, 18, 432, 32, 0, g_big);
  Make(L"STATIC", L"Joue l'équipe que tu veux dans Trails of Cold Steel II.", 0, 24, 54, 432, 22, 0, g_font);
  g_lblPath = Make(L"STATIC", L"", 0, 24, 90, 432, 60, 0, g_font);
  Make(L"BUTTON", L"Choisir le dossier du jeu…", BS_PUSHBUTTON, 24, 154, 220, 30, IDC_PICK, g_font);
  g_btnInstall = Make(L"BUTTON", L"Installer", BS_DEFPUSHBUTTON, 24, 204, 432, 48, IDC_INSTALL, g_big);
  g_btnUninstall = Make(L"BUTTON", L"Désinstaller", BS_PUSHBUTTON, 24, 262, 140, 30, IDC_UNINSTALL, g_font);
  g_lblStatus = Make(L"STATIC", L"", 0, 176, 268, 280, 40, 0, g_font);

  g_gameDir = DetectGame();
  RefreshUi();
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
