#pragma once
// Portraits of McBurn and Duvalie for Trails of Cold Steel II, made from Trails into Reverie
// (portrait, bust, face sheet, battle faces, name plate, S-craft cut-ins), with Crow's packages
// as templates. Used by "/makepack" to build CS2FreeParty.pak, which the installer embeds and
// unpacks: players do not need Reverie. New packages under new names in CS2's
// data/asset/D3D11; the game's files are never changed.
#include <string>
#include <vector>

namespace portraits {

// Reverie's game folder in one of the Steam libraries, or "".
std::wstring FindReverie(const std::vector<std::wstring>& steamLibraries);

// Writes the packages into `outDir` (CS2's data\asset\D3D11 for a real install). Templates are
// read from `cs2Dir`. Returns the number of packages written, -1 on error (`error` says why).
int Make(const std::wstring& cs2Dir, const std::wstring& reverieDir, const std::wstring& outDir,
         std::wstring* error);

// The package names this module makes (for the pack and the uninstaller).
const std::vector<std::wstring>& Names();

// A package already there and compressed is one of the game's: never replaced.
bool IsGameFile(const std::wstring& path);

}  // namespace portraits
