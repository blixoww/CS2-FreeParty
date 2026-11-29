#pragma once
// CS2FreeParty.ini, stored next to the DLL. Edited by the window, readable by hand.
#include <map>
#include <string>
#include <vector>

#include "game.h"

struct Config {
  bool enabled = true;        // [General] Enabled=0 turns the whole mod off
  unsigned hotkey = 0x77;     // VK_F8
  bool priorityMine = false;  // false: the game decides the party (default)
  bool giveStarterKit = true;
  bool hideAfterApply = true;
  bool gameDebugLog = false;  // diagnostics: the game's own debug messages go to the log  // the window hides and the game comes back after "Appliquer"
  // Characters kept loaded (3D actor) on every map: always the formation and the story's
  // party; preloadAll adds every playable character (heavy: lag, late textures).
  bool preloadAll = false;
  bool copyReanStats = true;  // never-playable characters below Rean's level get his stats
  std::wstring language = L"en";  // interface: "en" (default) or "fr"
  game::Party team;                                // the player's current selection
  std::map<std::wstring, game::Party> presets;     // name -> team
  std::map<unsigned short, game::Kit> kitOverrides;  // char id -> kit
  // Last party/reserve chosen by the story, kept across crashes for the "Réparer" button.
  game::Party lastGameParty, lastGameReserve;
};

void ConfigSetPath(const std::wstring& iniPath);
Config ConfigLoad();
void ConfigSaveGeneral(const Config& c);  // hotkey, priority, team
void ConfigSaveGameParty(const game::Party& party, const game::Party& reserve);
void ConfigSavePreset(const std::wstring& name, const game::Party& team);
void ConfigDeletePreset(const std::wstring& name);

game::Kit KitFor(const Config& c, unsigned short id);
std::wstring TeamToString(const game::Party& team);  // "Rean, Alisa, Laura"
game::Party TeamFromString(const std::wstring& s);
std::wstring IdsToString(const game::Party& ids);  // "0,17,16": raw ids, no filtering
game::Party IdsFromString(const std::wstring& s);
std::wstring HotkeyName(unsigned vk);
