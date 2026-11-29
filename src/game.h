#pragma once
// Direct access to the party / equipment data of ed8_2_PC_US.exe.
// Every function here must run on the game's main thread (see core.cpp).
// Addresses and layouts are documented in docs/NOTES-RE.md.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace game {

using Party = std::vector<uint16_t>;

constexpr size_t kMaxParty = 7;  // 4 active + 3 reserve: the formation menu has 7 slots

// Checks that the running exe is the one the addresses were taken from.
bool CheckVersion(std::string* why);

// False before the game object exists (very early boot).
bool Ready();

// True when the game is using its "alternate" party arrays (special story modes).
// The mod does not write anything while this is on.
bool AltPartyActive();

Party ReadParty();
Party ReadReserve();

// The game treats the reserve list as "members not fighting": an empty reserve with 7
// members means 7 fighters. The canonical reserve is everyone after the 4th slot.
Party ReserveOf(const Party& party);

// Valid character id (< 48, the game's character table size), no duplicate, at most kMaxParty.
Party Sanitize(const Party& party);

// True if party/reserve are consistent with what the mod would write.
bool Consistent(const Party& party, const Party& reserve);

// Replaces the party (and reserve list). The ids are copied into buffers owned by the
// mod and flagged so that the game never frees them. A player party is sanitized and
// its reserve forced consistent; a party that came from the game (fromGame) is put back as-is.
void WriteParty(const Party& party, const Party& reserve, bool fromGame);

// The walking character and the members you can switch to on the field are 3D "actors"
// created when a map loads. Returns how many of the active members (first 4) have no actor
// on the current map, or -1 if there is no field right now (battle, menu, loading...).
int MissingFieldActors(const Party& party);

// The field ("map") object, or null when there is none / it is not readable.
void* FieldObject();

// A map event (cut-scene, story dialogue...) is running: field+0xE28 holds its function
// name (e.g. "TU_00_BTL4_WIN") and field+0xE58 is non-zero, both empty on free roam.
bool EventRunning();

// Name of the running map event (field+0xE28), empty if none.
std::string EventName();

// A battle is in progress (field+0x61EC = battle object, used all over the battle code).
bool InBattle();

// Character id the player controls on the field (field+0x6148), 0xFFFF if no field.
uint16_t FieldLeader();

// Runs `fn` while the party array temporarily also contains `extras` (appended, max 30
// members in total), then puts the exact previous array back. Used around the game's
// actor sync so that extra characters get a 3D actor. No-op extension if no save is loaded.
void WithPartyExtended(const Party& extras, const std::function<void()>& fn);

struct Kit {
  uint16_t weapon, armor, boots, masterQuartz;
};

// Gives `kit` to character `id` only if they have neither a weapon nor a master quartz
// (i.e. they were never equipped). Returns true if something was written.
bool GiveKitIfUnequipped(uint16_t id, const Kit& kit);

// Puts master quartz `mq` in character `id`'s empty master quartz slot (a character equipped
// before they had one in the kit). Does nothing if the slot holds anything.
bool GiveMasterQuartzIfNone(uint16_t id, uint16_t mq);

// Copies Rean's level, EXP and stats (HP..MOV) onto character `id` if they are below Rean's
// level (never lowers anyone). Returns true if something was copied.
bool CopyStatsFromRean(uint16_t id);

// Sets the battle attack range/area (stat words 16/17) if still 0: the game only fills
// them when the story makes the character join, so early members could not hit anything.
bool FixAttackRangeIfZero(uint16_t id, uint8_t range, uint8_t area);

// Character id of the actor the player controls on the field, 0xFFFF if none.
uint16_t ControlledCharId(void** actorOut);

// Field actor of character / object `id` (e.g. 71 = Altina's mecha), or null.
void* FindFieldActor(uint16_t id);

// Loads data/scripts/ani/dat_us/<name>.dat into `actor` (0x5009A0, what the game does right
// after creating a party member's actor). Main thread only.
bool LoadActorAniScript(void* actor, const char* name);

// The game's own show / hide of an actor (0x4FDDE0 / 0x4FDC80): besides the flags, they make
// the model node (+0x4B0) and its attached parts (+0x428..) visible or not. Main thread only.
bool ShowActor(void* actor);
bool HideActor(void* actor);

// Runs an animation-script function (e.g. "Ani_BT1_Load") on a field actor, slot 0, the
// way the game starts "AniFieldAttack" (0x501760). Main thread only.
bool RunActorAni(void* actor, const char* function, int slot = 0);

// Gives `crafts` (0-terminated, max 15) to character `id` only if they have no craft at all.
// Field-attack reach ([game + 0x108318]: 0x28-byte records keyed by character id, reach at
// +8). When the player attacks on the field, the game picks the nearest monster in front of
// them within that reach (0x556C40); a character with no record never hits anything. Adds a
// copy of Clotilde's record (or the first one) for `id` if it has none. Returns the reach, or
// a negative value if the table is not there. Main thread only.
float EnsureFieldAttackReach(uint16_t id);

// Battle status lookup by character (0x51C700): [game+0x108318] +0x40 count / +0x44 array of
// {u16 id, name} pairs, the name being a status record (t_status "status_p" or t_mons
// "status", +0x20 count / +0x24 array of 0xE4 bytes: +0 name, +4 model, +8 animation script).
// Gives `id` a member record "<script>p" copied from `donor`'s, with model "C_<SCRIPT>" and
// animation script `script`. Returns 1 if added, 0 if already there, -1 if not possible.
// Main thread only.
int EnsureBattleStatus(uint16_t id, uint16_t donor, const char* script);

// Party data the game only has for ids 0-23, copied from `donor` for `id` when missing:
//  - orbment slots, t_slot "SlotEp": [game+0x108360] +0x20/+0x24, 0x16 bytes, (u16 id, u16
//    slot) looked up by 0x519C40;
//  - character data, t_chrdata "CharData": [game+0x108314] +0x20/+0x24, 0x18 bytes, u16 id at
//    +0 and a unique u16 order at +2 (a new one is given);
//  - link abilities, t_linkab "LinkAbList": [game+0x108330] +0x20/+0x24, 0x10 bytes, (u16 id,
//    u16 level) looked up by 0x51BAF0;
//  - orbment layout, t_orb: [game+0x108328] "BaseList" +0x20/+0x24 and "OrbLineList"
//    +0x28/+0x2C, 0x14 bytes each, u16 id at +0 (the copy's slots get no element restriction).
// Returns the number of tables changed, -1 if they are not there yet. Main thread only.
int EnsurePartyData(uint16_t id, uint16_t donor);

// Puts the starter quartz in character `id`'s orbment, once. `quartz` lists them by position
// along the orbment's lines (t_orb "OrbLineList": [game+0x108328] +0x28/+0x2C, 0x14 bytes:
// id, line, slots... 0xFFFF), as the game's scenes number them. Each goes to its slot if that
// slot fits its element (t_orb "BaseList": +0x20/+0x24, 0x14 bytes: id, line count, the 8
// slots' element restriction, 0 = any), otherwise to another one that fits.
// Saved with the game in the level of slot 0 (the master quartz slot, never upgraded, 1 for
// everyone): 2 = an earlier, partial version gave some (only the missing ones from position
// `firstNew` on are added, into empty slots), 3 = done. A fresh character (1) gets all of them
// only if it holds no quartz at all. Slot levels: game + 0x183F84 + (id * 9 + slot) * 2.
// Returns the number placed.
int GiveQuartzIfNone(uint16_t id, const uint16_t* quartz, size_t n, size_t firstNew);

// The game's arts list of a character (game + 0x183E04 + id * 8, magic ids) is only rebuilt
// when its orbment changes in the menu: rebuilt here (0x5960E0 on 0x533630(), as the game does)
// after quartz are put in by the mod.
bool RebuildArts(uint16_t id);

// Adds the crafts of kEnemyCrafts to the craft table, t_magic "magic": [game+0x1082EC]
// +0x20/+0x24, 0x50 bytes, looked up by id (0x519A80). Layout (loader 0x50E670): +0 id, +2
// character, +4 order, +0x10 name, +0x14 description, +0x18 flags, +0x1C category (30 craft,
// 31 S-craft), +0x20 power, +0x2C chance, +0x30 turns, +0x38 shape, range, area, kind, +0x3C
// effect, +0x40 CP, +0x44 animation function, +0x49 unbalance. Main thread only.
int EnsureEnemyCrafts();

// Adds the weapons of kEnemyWeapons to the item table, t_item: [game+0x1082E8], records of
// 0x64 bytes (+0x14 id, +0x16 character, +0x24 name, +0x28 description), found through the
// object's own index, +0x28 + id * 4 (0x519A10, ids up to 4999). A copy of the base weapon's
// record, outside the game's array, is put in the index. Main thread only.
int EnsureEnemyWeapons();

// Applies kModelFixes to the name table, t_name: [game+0x108308] +0x20/+0x24, 0x34 bytes, u16
// id at +0, model at +8; the lookup by id (0x51B3C0) returns the first record of the id. Only
// changes a model that is exactly `from`. Main thread only.
int EnsureModelFixes();

// Puts weapon `weapon` in character `id`'s empty weapon slot. Does nothing if it holds one.
bool GiveWeaponIfNone(uint16_t id, uint16_t weapon);

// A field monster hit by `attackerId`'s field attack, decided as the game does when an attack
// effect touches one (0x538B00), for the characters whose attack effect has no field
// collision (Altina, Crow):
//  - much weaker monster (the game's level-gap test 0x500630): stunned 3 s, or killed (with
//    its rewards) if already stunned;
//  - otherwise a plain hit (state 7), stunned 1.5 s if hit from behind, or stunned by the
//    attacker's own chance (reach record, +0x10 + 12 * combo step: duration, kind, percent);
//  - hit sound 0x36CB.
// Checks that the monster is still on the map and within reach. Main thread only.
bool HitFieldMonster(void* monster, uint16_t attackerId);

// A breakable field object (crate...) hit by `attackerId`'s field attack, as the effect
// collision does it (0x538B00, first loop): among the field objects ([field+0xA98] count,
// +0xA9C list) of kind 2 with flags 1 and 0x800 but not 0x1000, the nearest one within reach
// in front of the player, in sight (0x541F10), is broken by 0x552430 (effect, sound, loot).
// Returns true if one was broken. Main thread only.
bool HitFieldObject(uint16_t attackerId);

// Actors on the current map created for the party (actor + 0x3C8 == 1), -1 without a field.
int PartyActorCount();

bool GiveCraftsIfNone(uint16_t id, const uint16_t* crafts, size_t max);

// Characters the story never teaches crafts to (Clotilde, Lloyd, Rixia, Altina, Crow, McBurn,
// Duvalie): their crafts come with their level. Normal crafts at levels 1, 15, 30, 45, 60 (in
// list order), S-crafts (t_magic ids ending in 16-19 of their block of 20) from the start.
// Adds the ones their level reaches and they do not have yet; never removes any. Returns the
// number added.
int UnlockCraftsByLevel(uint16_t id, const uint16_t* crafts, size_t max);

}  // namespace game
