#include "config.h"

#include "lang.h"

#include <windows.h>

#include <cwctype>
#include <sstream>

#include "characters.h"

namespace {

std::wstring g_ini;
const wchar_t kPresetPrefix[] = L"Preset.";

std::wstring Trim(const std::wstring& s) {
  size_t a = 0, b = s.size();
  while (a < b && iswspace(s[a])) ++a;
  while (b > a && iswspace(s[b - 1])) --b;
  return s.substr(a, b - a);
}

std::vector<std::wstring> Split(const std::wstring& s, wchar_t sep) {
  std::vector<std::wstring> out;
  std::wstringstream ss(s);
  std::wstring item;
  while (std::getline(ss, item, sep)) {
    item = Trim(item);
    if (!item.empty()) out.push_back(item);
  }
  return out;
}

std::wstring Read(const wchar_t* section, const wchar_t* key, const wchar_t* def = L"") {
  wchar_t buf[2048];
  GetPrivateProfileStringW(section, key, def, buf, 2048, g_ini.c_str());
  return buf;
}

void Write(const wchar_t* section, const wchar_t* key, const std::wstring& value) {
  WritePrivateProfileStringW(section, key, value.c_str(), g_ini.c_str());
}

unsigned ParseHotkey(const std::wstring& s) {
  if (s.size() >= 2 && (s[0] == L'F' || s[0] == L'f')) {
    int n = _wtoi(s.c_str() + 1);
    if (n >= 1 && n <= 24) return VK_F1 + n - 1;
  }
  if (s.size() > 2 && s[0] == L'0' && (s[1] == L'x' || s[1] == L'X'))
    return wcstoul(s.c_str() + 2, nullptr, 16);
  return VK_F8;
}

}  // namespace

void ConfigSetPath(const std::wstring& iniPath) { g_ini = iniPath; }

std::wstring HotkeyName(unsigned vk) {
  if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
  wchar_t buf[16];
  wsprintfW(buf, L"0x%02X", vk);
  return buf;
}

std::wstring TeamToString(const game::Party& team) {
  std::wstring s;
  for (size_t i = 0; i < team.size(); ++i) {
    if (i) s += L", ";
    s += CharName(team[i]);
  }
  return s;
}

game::Party TeamFromString(const std::wstring& s) {
  game::Party team;
  for (const auto& tok : Split(s, L',')) {
    int id = -1;
    if (const CharInfo* c = FindCharByName(tok)) id = c->id;
    else if (iswdigit(tok[0])) id = _wtoi(tok.c_str());
    if (id < 0 || !FindChar(static_cast<uint16_t>(id))) continue;
    bool dup = false;
    for (auto t : team) dup |= (t == id);
    if (!dup && team.size() < game::kMaxParty) team.push_back(static_cast<uint16_t>(id));
  }
  return team;
}

std::wstring IdsToString(const game::Party& ids) {
  std::wstring s;
  for (size_t i = 0; i < ids.size(); ++i) s += (i ? L"," : L"") + std::to_wstring(ids[i]);
  return s;
}

game::Party IdsFromString(const std::wstring& s) {
  game::Party out;
  for (const auto& tok : Split(s, L','))
    if (iswdigit(tok[0]) && out.size() < 16) out.push_back(static_cast<uint16_t>(_wtoi(tok.c_str())));
  return out;
}

void ConfigSaveGameParty(const game::Party& party, const game::Party& reserve) {
  Write(L"State", L"GameParty", IdsToString(party));
  Write(L"State", L"GameReserve", IdsToString(reserve));
}

Config ConfigLoad() {
  Config c;
  c.enabled = Read(L"General", L"Enabled", L"1") != L"0";
  c.lastGameParty = IdsFromString(Read(L"State", L"GameParty"));
  c.lastGameReserve = IdsFromString(Read(L"State", L"GameReserve"));
  c.hotkey = ParseHotkey(Read(L"General", L"Hotkey", L"F8"));
  c.priorityMine = _wcsicmp(Read(L"General", L"Priority", L"Game").c_str(), L"Mine") == 0;
  c.giveStarterKit = Read(L"General", L"GiveStarterKit", L"1") != L"0";
  c.hideAfterApply = Read(L"General", L"HideAfterApply", L"1") != L"0";
  c.gameDebugLog = Read(L"General", L"GameDebugLog", L"0") != L"0";
  c.preloadAll = Read(L"General", L"PreloadAll", L"0") != L"0";
  c.copyReanStats = Read(L"General", L"CopyReanStats", L"1") != L"0";
  c.team = TeamFromString(Read(L"General", L"Team"));
  c.language = LangCode(LangFromCode(Read(L"General", L"Language", L"en")));

  // Presets: every section named "Preset.<name>".
  std::vector<wchar_t> names(32768);
  DWORD n = GetPrivateProfileSectionNamesW(names.data(), static_cast<DWORD>(names.size()), g_ini.c_str());
  for (const wchar_t* p = names.data(); p < names.data() + n && *p; p += wcslen(p) + 1) {
    if (wcsncmp(p, kPresetPrefix, wcslen(kPresetPrefix)) != 0) continue;
    std::wstring name = p + wcslen(kPresetPrefix);
    c.presets[name] = TeamFromString(Read(p, L"Team"));
  }

  // [Kits] Alisa = weapon, armor, boots, masterQuartz  (ids from t_item.tbl; -1 = none)
  for (const auto& ch : kChars) {
    std::wstring v = Read(L"Kits", ch.name);
    if (v.empty()) continue;
    auto parts = Split(v, L',');
    if (parts.size() != 4) continue;
    auto num = [](const std::wstring& t) { return static_cast<uint16_t>(_wtoi(t.c_str())); };
    c.kitOverrides[ch.id] = {num(parts[0]), num(parts[1]), num(parts[2]), num(parts[3])};
  }
  return c;
}

void ConfigSaveGeneral(const Config& c) {
  Write(L"General", L"Enabled", c.enabled ? L"1" : L"0");
  Write(L"General", L"Hotkey", HotkeyName(c.hotkey));
  Write(L"General", L"Priority", c.priorityMine ? L"Mine" : L"Game");
  Write(L"General", L"GiveStarterKit", c.giveStarterKit ? L"1" : L"0");
  Write(L"General", L"HideAfterApply", c.hideAfterApply ? L"1" : L"0");
  WritePrivateProfileStringW(L"General", L"ProtectStory", nullptr, g_ini.c_str());  // removed option
  Write(L"General", L"PreloadAll", c.preloadAll ? L"1" : L"0");
  Write(L"General", L"CopyReanStats", c.copyReanStats ? L"1" : L"0");
  WritePrivateProfileStringW(L"General", L"FieldAttackFix", nullptr, g_ini.c_str());  // removed option
  WritePrivateProfileStringW(L"State", L"StatsFromRean", nullptr, g_ini.c_str());  // removed
  Write(L"General", L"Language", c.language);
  Write(L"General", L"Team", TeamToString(c.team));
}

void ConfigSavePreset(const std::wstring& name, const game::Party& team) {
  std::wstring section = kPresetPrefix + name;
  Write(section.c_str(), L"Team", TeamToString(team));
}

void ConfigDeletePreset(const std::wstring& name) {
  std::wstring section = kPresetPrefix + name;
  WritePrivateProfileStringW(section.c_str(), nullptr, nullptr, g_ini.c_str());
}

game::Kit KitFor(const Config& c, unsigned short id) {
  auto it = c.kitOverrides.find(id);
  if (it != c.kitOverrides.end()) return it->second;
  const CharInfo* ch = FindChar(id);
  if (!ch) return {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
  return {ch->weapon, kDefaultArmor, kDefaultBoots, ch->masterQuartz};
}
