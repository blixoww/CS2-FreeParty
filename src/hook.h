#pragma once
// Hook on the game's "create the party's 3D actors on the map" routine (0x553830).
// Each time the game runs it (map load, party menus, scripts) it sees the party extended
// with a preload list, so every playable character always has an actor on the map:
// story scenes find the characters they expect, and the field character switch finds
// the player's members. The real party is restored right after.
#include "game.h"

namespace hook {

// Patches the game code. False (and nothing patched) if the bytes are not the expected ones.
bool InstallPartyActorHook();

// Diagnostics: the game's internal debug printf (0x6B12A0, ~1000 call sites, normally sent
// nowhere) goes to CS2FreeParty.log. Duplicates are skipped, total capped.
bool InstallGameDebugLog();

// Characters to keep loaded on every map. Main thread only.
void SetPreload(const game::Party& ids);

// Runs the game's actor sync now (main thread only), e.g. right after the party changed.
// Returns false when there is no field (title screen, loading...).
bool RefreshFieldActors();

// If the controlled character is not one of the active members (first 4), hands control to
// the first member, with the game's own ChangeLeader (0x555980, used by its party menus).
// Without this the field switch key does nothing (it looks for the leader in the party).
bool EnsureLeaderInParty(const game::Party& party);

// Hands field control to character `id` with the game's ChangeLeader (0x555980). The
// character must have an actor on the map. Main thread only.
bool ChangeLeader(uint16_t id);

// Releases (game's own releaseCharacter, 0x553640) the party actors of characters not in
// `keep`. Never touches scene actors, the controlled character or the camera targets.
// Main thread only, call it right after the player applied a formation. Returns the count.
int ReleaseActorsExcept(const game::Party& keep);

// Hooks the game's animation script loader (0x5009A0) to patch scripts as they are loaded
// (anipatch::OnScriptLoaded): McBurn's and Duvalie's link animations. Main thread calls.
bool InstallScriptLoadHook();

// Hooks the loading of an actor's animation packages (0x4F95E0) to add ladder clips first
// (anipatch::BeforeFieldPackages). Main thread calls.
bool InstallFieldPackagesHook();

}  // namespace hook
