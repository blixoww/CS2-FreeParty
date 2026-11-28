#pragma once
// Playable characters of Trails of Cold Steel II (ids from data/text/dat_us/t_name.tbl,
// starter weapons from t_item.tbl, master quartz from late-game saves).
#include <cstdint>
#include <cwchar>
#include <string>

enum CharGroup { kGroupClassVII = 0, kGroupGuest = 1, kGroupExperimental = 2 };

struct CharInfo {
  uint16_t id;
  const wchar_t* name;  // shown in the window and accepted in the .ini
  uint16_t weapon;      // first CS2-tier weapon of this character
  uint16_t masterQuartz;  // signature master quartz, 0xFFFF = none
  CharGroup group;
  uint16_t crafts[5];  // base crafts + S-craft (t_magic.tbl), 0 = end; given only if the
                       // character has none (Class VII already has theirs in the data)
};

constexpr uint16_t kNoItem = 0xFFFF;
constexpr uint16_t kDefaultArmor = 400;  // Reinforced Vest
constexpr uint16_t kDefaultBoots = 550;  // Reinforced Boots

inline constexpr CharInfo kChars[] = {
    {0, L"Rean", 1200, 3200, kGroupClassVII, {}},       // Kazekiri Kai / Force
    {1, L"Alisa", 1253, 3203, kGroupClassVII, {}},      // Simple Bow II / Angel
    {2, L"Elliot", 1351, 3201, kGroupClassVII, {}},     // Lambda Rod II / Canon
    {3, L"Laura", 1455, 3204, kGroupClassVII, {}},      // Braver II / Brave
    {4, L"Machias", 1501, 3206, kGroupClassVII, {}},    // Buster Shot II / Iron
    {5, L"Emma", 1405, 3209, kGroupClassVII, {}},       // Belta Rod II / Mirage
    {6, L"Jusis", 1555, 3207, kGroupClassVII, {}},      // Knight's Sword II / Mistral
    {7, L"Fie", 1601, 3208, kGroupClassVII, {}},        // Dual Edge II / Raven
    {8, L"Gaius", 1653, 3202, kGroupClassVII, {}},      // Cross Spear II / Falco
    {9, L"Millium", 1703, 3211, kGroupClassVII, {}},    // Sturdy Arm II / Aegis
    {11, L"Sara", 1756, 3227, kGroupGuest, {400, 401, 402, 416}},         // Diablo & Pain II / Thor
    {12, L"Angelica", 1810, 3226, kGroupGuest, {420, 421, 422, 436}},     // Platinum Fist II / Emblem
    {13, L"Towa", 1863, 3205, kGroupGuest, {540, 541, 542, 556}},         // Etoile / Scepter
    {14, L"Sharon", 1905, 3216, kGroupGuest, {480, 481, 482, 496}},       // Shadow Strings / Juggler
    {15, L"Claire", 1953, 3213, kGroupGuest, {460, 461, 462, 476}},       // Crusader / Moebius
    {16, L"Toval", 2000, 3210, kGroupGuest, {440, 441, 442, 456}},        // Smash Rod / Wing
    {17, L"Elise", 2050, 3212, kGroupGuest, {500, 501, 516}},        // Vierge / Aries
    {18, L"Alfin", 2113, 3218, kGroupGuest, {520, 521, 532, 536}},        // Lydia Rod / Pandora
    {19, L"Clotilde", 2150, kNoItem, kGroupExperimental, {640, 641, 642, 656}},  // Kerykeion
    {20, L"Lloyd", 2215, kNoItem, kGroupExperimental, {560, 561, 562, 576}},     // Pentagon
    {21, L"Rixia", 2265, kNoItem, kGroupExperimental, {580, 581, 582, 596}},     // Bakuya
    {22, L"Altina", 2300, kNoItem, kGroupExperimental, {600, 601, 602, 616}},    // Lilith Edge
    {23, L"Crow", 2350, kNoItem, kGroupExperimental, {620, 621, 622, 623, 636}},      // Ragnarok
};

inline const CharInfo* FindChar(uint16_t id) {
  for (const auto& c : kChars)
    if (c.id == id) return &c;
  return nullptr;
}

inline const CharInfo* FindCharByName(const std::wstring& name) {
  for (const auto& c : kChars)
    if (_wcsicmp(c.name, name.c_str()) == 0) return &c;
  return nullptr;
}

inline std::wstring CharName(uint16_t id) {
  if (const CharInfo* c = FindChar(id)) return c->name;
  return L"#" + std::to_wstring(id);
}
