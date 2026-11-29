#pragma once
// Glue between the window (its own thread) and the game (main thread).
// The window only posts requests; all reads/writes of game memory happen in the
// game's main thread, inside a subclassed window procedure (WM_TIMER / WM_APP).
#include <windows.h>

#include <string>

#include "config.h"
#include "lang.h"
#include "game.h"

struct Snapshot {
  bool versionOk = false;
  bool inGame = false;     // a save is loaded (party not empty)
  bool altMode = false;    // special story mode: the mod stays passive
  bool mineActive = false;  // the party in memory is the one the mod wrote
  bool priorityMine = false;
  bool actorHook = false;  // the formation and the story's party are kept loaded on the map
  bool fieldStale = false;
  bool modelsLoading = false;  // just applied: textures still streaming (menu would show white) // active members not on the current map yet: change zone
  bool safeMode = false;   // previous session crashed: nothing automatic until the player acts
  game::Party current;     // party as it is in memory right now
  game::Party gameParty;   // last party chosen by the game itself
  game::Party team;        // the player's selection (may be reordered by the formation menu)
  std::wstring message;    // last event, shown in the window
};

void CoreStart(HMODULE self, const std::wstring& iniPath);
void CoreShutdown();  // clean exit: removes the crash marker

// --- thread-safe, called from the window ---
Snapshot CoreSnapshot();
Config CoreConfig();
void CoreSetTeam(const game::Party& team);   // selection changed in the window
void CoreSetPriority(bool mine);             // also applies/restores right away
void CoreApplyMine();
void CoreRestoreGame();
void CoreRepair();                  // story party back (or current one made consistent), priority to the game
void CoreSetUiWindow(HWND ui);
void CoreSetHideAfterApply(bool on);
void CoreSetLanguage(Lang lang);  // interface language, saved in the .ini
HWND CoreGameWindow();  // the game's main window (to give it the focus back)               // receives WM_APP_REFRESH on changes
void CoreSavePreset(const std::wstring& name, const game::Party& team);
void CoreDeletePreset(const std::wstring& name);

constexpr UINT WM_APP_REFRESH = WM_APP + 0x51;
