#pragma once
// Every address of ed8_2_PC_US.exe the mod relies on, in one place.
// Steam build, md5 a970b1eeabfde716156db0dab17d7ef3, no ASLR: the addresses are absolute.
// Offsets inside the game's objects stay next to the code that reads them (and in
// docs/NOTES-RE.md); here are the global pointer and the game functions the mod calls or hooks.
//
// Each function is in kCode with its first bytes: CheckVersion (game.cpp) compares them all at
// start-up, and if any differs the mod touches nothing (another build of the exe would crash).
// A new game function must be added here AND in kCode.
#include <cstddef>
#include <cstdint>

namespace addr {

constexpr uintptr_t kGameObjectPtr = 0xA7D454;  // global pointer to the game object

// --- party and field actors ---------------------------------------------------------------
constexpr uintptr_t kSyncPartyActors = 0x553830;   // Field::SyncPartyActors(), thiscall (hooked)
constexpr uintptr_t kReleaseCharacter = 0x553640;  // Field::releaseCharacter(actor), thiscall
constexpr uintptr_t kChangeLeader = 0x555980;      // Field::ChangeLeader(u16 id), thiscall, ret 4
constexpr uintptr_t kPartyData = 0x533630;         // party data getter (arts rebuild argument)
constexpr uintptr_t kRebuildArts = 0x5960E0;       // rebuild a character's arts list

// --- actors and animation scripts ---------------------------------------------------------
constexpr uintptr_t kLoadAniScript = 0x5009A0;  // Actor::LoadAniScript(name, flag), thiscall, ret 8 (hooked)
constexpr uintptr_t kLoadFieldPackages = 0x4F95E0;  // Actor: loads the AnimeClipTable packages, thiscall, ret 4 (hooked)
constexpr uintptr_t kPlayAniFunction = 0x501760;  // Actor::PlayAniFunction, thiscall, ret 0x24
constexpr uintptr_t kShowActor = 0x4FDDE0;       // thiscall, no argument
constexpr uintptr_t kHideActor = 0x4FDC80;       // thiscall, no argument
constexpr uintptr_t kSetActorState = 0x501590;   // thiscall(state, flag)

// --- field attacks: monsters, objects, feedback --------------------------------------------
constexpr uintptr_t kSpecialMonster = 0x5005F0;     // "special monster" test, thiscall
constexpr uintptr_t kMuchWeaker = 0x500630;         // level-gap test
constexpr uintptr_t kMonsterFlags = 0x6079E0;       // defeated monster flags, cdecl
constexpr uintptr_t kMonsterDisappears = 0x504220;  // defeated monster disappears
constexpr uintptr_t kMonsterRewards = 0x54D780;     // defeated monster rewards
constexpr uintptr_t kObjectRadius = 0x444A00;
constexpr uintptr_t kLineOfSight = 0x541F10;
constexpr uintptr_t kBreakObject = 0x552430;  // break a field object (effect, sound, loot)
constexpr uintptr_t kEffectManager = 0x533600;  // effect manager getter
constexpr uintptr_t kPlayEffect = 0x5283E0;
constexpr uintptr_t kShakeTarget = 0x5335F0;  // camera shake target getter
constexpr uintptr_t kCameraShake = 0x4DB220;
constexpr uintptr_t kPadVibration = 0x5828C0;
constexpr uintptr_t kPlaySound = 0x57C9D0;

// --- diagnostics --------------------------------------------------------------------------
constexpr uintptr_t kDebugPrintf = 0x6B12A0;  // cdecl (level, fmt, ...), replaced if GameDebugLog=1

struct Signature {
  uintptr_t address;
  const char* bytes;
  size_t size;
};

// Code the mod relies on; if any of it differs, the exe is not the expected build.
inline constexpr Signature kCode[] = {
    // Data layout the party code relies on.
    {0x57A9F0, "\x55\x8B\xEC\x8B\x91\x9C\x25\x18\x00", 9},  // IsInParty: [ecx+0x18259C]
    {0x60AF20, "\x8B\x0D\x54\xD4\xA7\x00", 6},              // mov ecx, [kGameObjectPtr]
    {0x56FDB2, "\x66\x89\x84\x4F\x6A\x04\x00\x00", 8},      // save: party -> block+0x46A
    // Start of every game function above.
    {kSyncPartyActors, "\x55\x8B\xEC\x6A\xFF\x68\xBB\x8C\x89\x00", 10},
    {kReleaseCharacter, "\x55\x8B\xEC\x83\xEC\x54\xA1\x30\x06\x9F", 10},
    {kChangeLeader, "\x55\x8B\xEC\x8B\x45\x08\x66\x39\x81\x48", 10},
    {kPartyData, "\xA1\x54\xD4\xA7\x00\x05\xE8\x37\x18\x00", 10},
    {kRebuildArts, "\x55\x8B\xEC\x83\xEC\x18\x53\x56\x8B\x75", 10},
    {kLoadAniScript, "\x55\x8B\xEC\x83\xEC\x48\xA1\x30\x06\x9F", 10},
    {kLoadFieldPackages, "\x55\x8B\xEC\x53\x56\x57\x6A\x00\x6A\x00", 10},
    {kPlayAniFunction, "\x55\x8B\xEC\x51\x8B\x45\x08\x53\x56\x8B", 10},
    {kShowActor, "\x56\x8B\xF1\xE8\x18\x00\x00\x00\x81\xA6", 10},
    {kHideActor, "\x56\x8B\xF1\xE8\x18\x00\x00\x00\x81\x8E", 10},
    {kSetActorState, "\x55\x8B\xEC\x56\x8B\xF1\x0F\xB7\x86\x9A", 10},
    {kSpecialMonster, "\x8B\x81\x90\x09\x00\x00\x85\xC0\x74\x0F", 10},
    {kMuchWeaker, "\x55\x8B\xEC\x83\xEC\x44\xA1\x30\x06\x9F", 10},
    {kMonsterFlags, "\x55\x8B\xEC\x56\x8B\x75\x08\x85\xF6\x74", 10},
    {kMonsterDisappears, "\x55\x8B\xEC\x8B\x89\xFC\x09\x00\x00\x85", 10},
    {kMonsterRewards, "\x55\x8B\xEC\x83\xEC\x54\xA1\x30\x06\x9F", 10},
    {kObjectRadius, "\x55\x8B\xEC\x83\xEC\x14\x56\x8B\xF1\x8D", 10},
    {kLineOfSight, "\x55\x8B\xEC\x83\xEC\x40\x53\x57\x8B\x7D", 10},
    {kBreakObject, "\x55\x8B\xEC\x83\xEC\x60\x53\x56\x57\x68", 10},
    {kEffectManager, "\xA1\x54\xD4\xA7\x00\x05\xF0\x26\x00\x00", 10},
    {kPlayEffect, "\x55\x8B\xEC\x53\x57\x8B\x7D\x1C\x8B\xD9", 10},
    {kShakeTarget, "\xA1\x54\xD4\xA7\x00\x8B\x80\xC8\x09\x00", 10},
    {kCameraShake, "\x55\x8B\xEC\xF3\x0F\x10\x45\x08\xF3\x0F", 10},
    {kPadVibration, "\x55\x8B\xEC\x8B\x45\x08\x83\xF8\x01\x75", 10},
    {kPlaySound, "\x55\x8B\xEC\x56\x8B\x75\x08\xB8\xFF\xFF", 10},
    {kDebugPrintf, "\x55\x8B\xEC\xB8\x04\x40\x00\x00", 8},
};

}  // namespace addr
