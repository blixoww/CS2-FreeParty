#include "ui.h"

#include <algorithm>
#include <string>
#include <vector>

#include "characters.h"
#include "core.h"
#include "log.h"

namespace {

const wchar_t kClass[] = L"CS2FreePartyWindow";
constexpr UINT_PTR kHotkeyTimer = 1;

enum : int {
  IDC_CHAR_BASE = 1000,  // + character id
  IDC_FROM_GAME = 2001,
  IDC_PRESET = 2002,
  IDC_PRESET_LOAD,
  IDC_PRESET_SAVE,
  IDC_PRESET_DELETE,
  IDC_PRIO_GAME,
  IDC_PRIO_MINE,
  IDC_APPLY,
  IDC_RESTORE,
  IDC_REPAIR,
  IDC_PROTECT,
};

HWND g_wnd = nullptr;
HFONT g_font = nullptr, g_bold = nullptr;
unsigned g_hotkey = VK_F8;
bool g_hotkeyDown = false;
game::Party g_sel;  // checked characters, in the order they were checked

HWND g_lblCurrent, g_lblGame, g_lblTeam, g_lblMsg, g_cbPreset;

HWND Make(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h,
          int id = 0, HFONT font = nullptr) {
  HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, g_wnd,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
  SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : g_font), TRUE);
  return c;
}

void SetText(HWND h, const std::wstring& s) { SetWindowTextW(h, s.c_str()); }

std::wstring OrNone(const game::Party& p) {
  return p.empty() ? L"(aucune)" : TeamToString(p);
}

void SyncChecks() {
  for (const auto& c : kChars) {
    bool on = std::find(g_sel.begin(), g_sel.end(), c.id) != g_sel.end();
    CheckDlgButton(g_wnd, IDC_CHAR_BASE + c.id, on ? BST_CHECKED : BST_UNCHECKED);
  }
  SetText(g_lblTeam, L"Ma formation (" + std::to_wstring(g_sel.size()) + L"/7) : " + OrNone(g_sel));
}

void FillPresets(const std::wstring& select = L"") {
  SendMessageW(g_cbPreset, CB_RESETCONTENT, 0, 0);
  for (const auto& kv : CoreConfig().presets)
    SendMessageW(g_cbPreset, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kv.first.c_str()));
  SetText(g_cbPreset, select);
}

std::wstring PresetText() {
  wchar_t buf[128] = {};
  GetWindowTextW(g_cbPreset, buf, 128);
  std::wstring s = buf;
  s.erase(std::remove_if(s.begin(), s.end(), [](wchar_t ch) { return ch == L'[' || ch == L']'; }),
          s.end());
  while (!s.empty() && iswspace(s.back())) s.pop_back();
  while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
  return s;
}

void Refresh() {
  Snapshot s = CoreSnapshot();
  if (s.team != g_sel) {
    g_sel = s.team;
    SyncChecks();
  }
  CheckRadioButton(g_wnd, IDC_PRIO_GAME, IDC_PRIO_MINE, s.priorityMine ? IDC_PRIO_MINE : IDC_PRIO_GAME);
  CheckDlgButton(g_wnd, IDC_PROTECT, s.protectStory ? BST_CHECKED : BST_UNCHECKED);
  std::wstring cur = L"Équipe en jeu : " + OrNone(s.current);
  if (s.inGame) cur += s.mineActive ? L"   [ta formation]" : L"   [formation du jeu]";
  if (s.safeMode) cur += L"   [MODE SÛR]";
  SetText(g_lblCurrent, cur);
  SetText(g_lblGame, L"Prévue par le jeu : " + OrNone(s.gameParty));

  // Story members missing from the party in memory: scenes that use them can fail
  // ("Specified character does not exist").
  game::Party absent;
  if (s.mineActive && !s.protectStory && !s.actorHook)
    for (auto id : s.gameParty)
      if (std::find(s.current.begin(), s.current.end(), id) == s.current.end()) absent.push_back(id);
  std::wstring msg = s.message;
  if (s.fieldStale)
    msg = L"➜ Change de zone (porte, sortie de carte) pour que ton équipe apparaisse sur le terrain.";
  if (s.mineActive && s.protectStory && !s.kept.empty())
    msg += L"\nGardés pour l'histoire (en réserve) : " + TeamToString(s.kept) + L".";
  if (!absent.empty())
    msg += L"\n⚠ L'histoire attend " + TeamToString(absent) +
           L" ici : une scène avec eux peut afficher une erreur. Garde-les ou reviens à la formation du jeu.";
  SetText(g_lblMsg, msg);
}

void OnCharClicked(uint16_t id) {
  bool on = IsDlgButtonChecked(g_wnd, IDC_CHAR_BASE + id) == BST_CHECKED;
  auto it = std::find(g_sel.begin(), g_sel.end(), id);
  if (on && it == g_sel.end()) {
    if (g_sel.size() >= game::kMaxParty) {
      CheckDlgButton(g_wnd, IDC_CHAR_BASE + id, BST_UNCHECKED);
      SetText(g_lblMsg, L"7 personnages maximum (4 actifs + 3 en réserve).");
      MessageBeep(MB_ICONWARNING);
      return;
    }
    g_sel.push_back(id);
  } else if (!on && it != g_sel.end()) {
    g_sel.erase(it);
  }
  CoreSetTeam(g_sel);
  SyncChecks();
}

void OnCommand(int id) {
  if (id >= IDC_CHAR_BASE && id < IDC_CHAR_BASE + 64) {
    OnCharClicked(static_cast<uint16_t>(id - IDC_CHAR_BASE));
    return;
  }
  switch (id) {
    case IDC_FROM_GAME: {
      game::Party cur;
      for (auto c : CoreSnapshot().current)
        if (FindChar(c) && cur.size() < game::kMaxParty) cur.push_back(c);
      g_sel = cur;
      CoreSetTeam(g_sel);
      SyncChecks();
      break;
    }
    case IDC_PRESET_LOAD: {
      auto presets = CoreConfig().presets;
      auto it = presets.find(PresetText());
      if (it == presets.end()) {
        SetText(g_lblMsg, L"Choisis un preset dans la liste.");
        break;
      }
      g_sel = it->second;
      CoreSetTeam(g_sel);
      SyncChecks();
      SetText(g_lblMsg, L"Preset « " + it->first + L" » chargé. Clique sur Appliquer pour l'utiliser.");
      break;
    }
    case IDC_PRESET_SAVE: {
      std::wstring name = PresetText();
      if (name.empty() || g_sel.empty()) {
        SetText(g_lblMsg, L"Écris un nom de preset et coche des personnages.");
        break;
      }
      CoreSavePreset(name, g_sel);
      FillPresets(name);
      SetText(g_lblMsg, L"Preset « " + name + L" » enregistré.");
      break;
    }
    case IDC_PRESET_DELETE: {
      std::wstring name = PresetText();
      if (!CoreConfig().presets.count(name)) break;
      CoreDeletePreset(name);
      FillPresets();
      SetText(g_lblMsg, L"Preset « " + name + L" » supprimé.");
      break;
    }
    case IDC_PRIO_GAME: CoreSetPriority(false); break;
    case IDC_PRIO_MINE: CoreSetPriority(true); break;
    case IDC_APPLY: CoreApplyMine(); break;
    case IDC_RESTORE: CoreRestoreGame(); break;
    case IDC_PROTECT: {
      bool on = IsDlgButtonChecked(g_wnd, IDC_PROTECT) == BST_CHECKED;
      if (!on && MessageBoxW(g_wnd,
                             L"Sans protection, les personnages attendus par l'histoire peuvent manquer sur la carte : "
                             L"une scène qui les utilise peut alors bloquer le jeu.\n\nDésactiver quand même ?",
                             L"CS2 Free Party", MB_YESNO | MB_ICONWARNING) != IDYES) {
        CheckDlgButton(g_wnd, IDC_PROTECT, BST_CHECKED);
        break;
      }
      CoreSetProtectStory(on);
      break;
    }
    case IDC_REPAIR:
      if (MessageBoxW(g_wnd,
                      L"Remettre l'équipe prévue par l'histoire (et repasser la priorité au jeu) ?\n\n"
                      L"À utiliser si l'équipe semble anormale ou après un crash.",
                      L"CS2 Free Party - Réparer", MB_YESNO | MB_ICONQUESTION) == IDYES)
        CoreRepair();
      break;
  }
}

void BuildControls() {
  const int W = 440;
  int y = 10;
  g_lblCurrent = Make(L"STATIC", L"", 0, 12, y, W, 18, 0, g_bold);
  y += 20;
  g_lblGame = Make(L"STATIC", L"", 0, 12, y, W, 18);
  y += 26;

  const struct { CharGroup g; const wchar_t* title; int cols; } groups[] = {
      {kGroupClassVII, L"Classe VII", 3},
      {kGroupGuest, L"Invités", 3},
      {kGroupExperimental, L"Expérimental (stats parfois absentes)", 3},
  };
  for (const auto& grp : groups) {
    int n = 0;
    for (const auto& c : kChars) n += c.group == grp.g;
    int rows = (n + grp.cols - 1) / grp.cols;
    int h = 22 + rows * 22 + 4;
    Make(L"BUTTON", grp.title, BS_GROUPBOX, 8, y, W + 4, h);
    int i = 0;
    for (const auto& c : kChars) {
      if (c.group != grp.g) continue;
      int col = i % grp.cols, row = i / grp.cols;
      Make(L"BUTTON", c.name, BS_AUTOCHECKBOX | WS_TABSTOP, 20 + col * 145, y + 20 + row * 22, 140, 20,
           IDC_CHAR_BASE + c.id);
      ++i;
    }
    y += h + 6;
  }

  g_lblTeam = Make(L"STATIC", L"", 0, 12, y, W, 34);
  y += 36;
  Make(L"BUTTON", L"Reprendre l'équipe en jeu", BS_PUSHBUTTON | WS_TABSTOP, 12, y, 200, 26, IDC_FROM_GAME);
  y += 36;

  Make(L"BUTTON", L"Presets", BS_GROUPBOX, 8, y, W + 4, 58);
  g_cbPreset = Make(L"COMBOBOX", L"", CBS_DROPDOWN | CBS_SORT | WS_VSCROLL | WS_TABSTOP, 20, y + 22, 170, 200,
                    IDC_PRESET);
  Make(L"BUTTON", L"Charger", BS_PUSHBUTTON | WS_TABSTOP, 198, y + 21, 75, 26, IDC_PRESET_LOAD);
  Make(L"BUTTON", L"Enregistrer", BS_PUSHBUTTON | WS_TABSTOP, 278, y + 21, 85, 26, IDC_PRESET_SAVE);
  Make(L"BUTTON", L"Supprimer", BS_PUSHBUTTON | WS_TABSTOP, 368, y + 21, 72, 26, IDC_PRESET_DELETE);
  y += 66;

  Make(L"BUTTON", L"Protéger l'histoire (recommandé) : garde en réserve les personnages qu'elle attend",
       BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP, 12, y, W, 34, IDC_PROTECT);
  y += 40;
  Make(L"BUTTON", L"Priorité quand l'histoire change l'équipe", BS_GROUPBOX, 8, y, W + 4, 50);
  Make(L"BUTTON", L"Le jeu (défaut)", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 20, y + 22, 150, 20,
       IDC_PRIO_GAME);
  Make(L"BUTTON", L"Ma formation", BS_AUTORADIOBUTTON, 200, y + 22, 150, 20, IDC_PRIO_MINE);
  y += 58;

  Make(L"BUTTON", L"Appliquer ma formation", BS_PUSHBUTTON | WS_TABSTOP, 12, y, 210, 32, IDC_APPLY, g_bold);
  Make(L"BUTTON", L"Revenir à la formation du jeu", BS_PUSHBUTTON | WS_TABSTOP, 230, y, 210, 32, IDC_RESTORE);
  y += 38;
  Make(L"BUTTON", L"Réparer (sécurité)", BS_PUSHBUTTON | WS_TABSTOP, 12, y, 210, 26, IDC_REPAIR);
  y += 32;
  g_lblMsg = Make(L"STATIC", L"", 0, 12, y, W, 72);
  y += 74;
  Make(L"STATIC",
       (HotkeyName(g_hotkey) + L" : afficher / masquer   ·   réorganise ensuite dans le menu formation du jeu")
           .c_str(),
       0, 12, y, W, 18);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_COMMAND:
      if (HIWORD(wp) == BN_CLICKED) OnCommand(LOWORD(wp));
      return 0;
    case WM_APP_REFRESH:
      Refresh();
      return 0;
    case WM_TIMER:
      if (wp == kHotkeyTimer) {
        bool down = (GetAsyncKeyState(g_hotkey) & 0x8000) != 0;
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (down && !g_hotkeyDown && pid == GetCurrentProcessId()) {
          if (IsWindowVisible(hwnd)) {
            ShowWindow(hwnd, SW_HIDE);
          } else {
            Refresh();
            ShowWindow(hwnd, SW_SHOW);
            SetForegroundWindow(hwnd);
          }
        }
        g_hotkeyDown = down;
        if (IsWindowVisible(hwnd)) Refresh();
      }
      return 0;
    case WM_CTLCOLORSTATIC:
      SetBkMode(reinterpret_cast<HDC>(wp), TRANSPARENT);
      return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    case WM_CLOSE:
      ShowWindow(hwnd, SW_HIDE);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

DWORD WINAPI UiThread(LPVOID) {
  WNDCLASSW wc = {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
  wc.lpszClassName = kClass;
  RegisterClassW(&wc);

  g_font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  g_bold = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

  DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT r = {0, 0, 460, 700};
  AdjustWindowRect(&r, style, FALSE);
  g_wnd = CreateWindowExW(WS_EX_TOPMOST, kClass, L"CS2 Free Party", style, 60, 60, r.right - r.left,
                          r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
  BuildControls();
  // Shrink the window to its content.
  RECT last;
  GetWindowRect(GetWindow(g_wnd, GW_CHILD), &last);
  HWND c = GetWindow(g_wnd, GW_CHILD);
  int bottom = 0;
  for (; c; c = GetWindow(c, GW_HWNDNEXT)) {
    RECT cr;
    GetWindowRect(c, &cr);
    MapWindowPoints(nullptr, g_wnd, reinterpret_cast<POINT*>(&cr), 2);
    bottom = std::max<int>(bottom, cr.bottom);
  }
  r = {0, 0, 460, bottom + 10};
  AdjustWindowRect(&r, style, FALSE);
  SetWindowPos(g_wnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);

  g_sel = CoreConfig().team;
  SyncChecks();
  FillPresets();
  Refresh();
  CoreSetUiWindow(g_wnd);
  SetTimer(g_wnd, kHotkeyTimer, 50, nullptr);
  Log("window ready, hotkey %ls", HotkeyName(g_hotkey).c_str());

  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    if (!IsDialogMessageW(g_wnd, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
  return 0;
}

}  // namespace

void UiStart(unsigned hotkey) {
  g_hotkey = hotkey;
  CloseHandle(CreateThread(nullptr, 0, UiThread, nullptr, 0, nullptr));
}

bool IsUiWindow(HWND hwnd) { return hwnd && hwnd == g_wnd; }
