#pragma once
// Portraits of McBurn and Duvalie for Trails of Cold Steel II, made at install time from the
// player's own Trails into Reverie (same as scripts/make_portraits.py): no image is stored in
// the mod. New packages under new names in CS2's data/asset/D3D11; the game's files are never
// changed.
#include <string>
#include <vector>

namespace portraits {

// Reverie's game folder in one of the Steam libraries, or "".
std::wstring FindReverie(const std::vector<std::wstring>& steamLibraries);

// Writes the packages into `outDir` (CS2's data\asset\D3D11 for a real install). Templates are
// read from `cs2Dir`. Returns the number of packages written, -1 on error (`error` says why).
int Make(const std::wstring& cs2Dir, const std::wstring& reverieDir, const std::wstring& outDir,
         std::wstring* error);

// The package names this module makes (for the uninstaller).
const std::vector<std::wstring>& Names();

}  // namespace portraits
