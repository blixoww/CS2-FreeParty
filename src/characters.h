#pragma once
// Playable characters of Trails of Cold Steel II (ids from data/text/dat_us/t_name.tbl,
// starter weapons from t_item.tbl, master quartz from late-game saves; the experimental
// characters have none in the game: arts quartz for Clotilde and Altina, Force (the CP one) for
// Crow, quartz nobody else wears for Lloyd and Rixia).
#include <cstdint>
#include <cwchar>
#include <string>

// kGroupEnemy: bosses of the story with no party data at all in the game.
enum CharGroup { kGroupClassVII = 0, kGroupGuest = 1, kGroupExperimental = 2, kGroupEnemy = 3 };

struct CharInfo {
  uint16_t id;
  const wchar_t* name;  // shown in the window and accepted in the .ini
  uint16_t weapon;      // first CS2-tier weapon of this character
  uint16_t masterQuartz;  // signature master quartz, 0xFFFF = none
  CharGroup group;
  uint16_t crafts[8];  // base crafts + S-craft (t_magic.tbl), 0 = end; given only if the
                       // character has none (Class VII already has theirs in the data)
  uint8_t range, area;  // battle attack range / area (stat words 16/17), set if still 0
  // Animation script whose field attack the mod builds (no field animation pack, HS1: the
  // battle one is loaded when leading). nullptr = the character has its own field attack.
  const char* fieldAttackScript = nullptr;
  // Their attack effect (a battle effect) has no field collision: the mod makes the hit itself.
  bool fieldHitsByMod = false;
};

constexpr uint16_t kNoItem = 0xFFFF;
constexpr uint16_t kDefaultArmor = 400;  // Reinforced Vest
constexpr uint16_t kDefaultBoots = 550;  // Reinforced Boots

inline constexpr CharInfo kChars[] = {
    {0, L"Rean", 1200, 3200, kGroupClassVII, {}, 1, 1},       // Kazekiri Kai / Force
    {1, L"Alisa", 1253, 3203, kGroupClassVII, {}, 6, 1},      // Simple Bow II / Angel
    {2, L"Elliot", 1351, 3201, kGroupClassVII, {}, 4, 3},     // Lambda Rod II / Canon
    {3, L"Laura", 1455, 3204, kGroupClassVII, {}, 2, 1},      // Braver II / Brave
    {4, L"Machias", 1501, 3206, kGroupClassVII, {}, 6, 5},    // Buster Shot II / Iron
    {5, L"Emma", 1405, 3209, kGroupClassVII, {}, 4, 3},       // Belta Rod II / Mirage
    {6, L"Jusis", 1555, 3207, kGroupClassVII, {}, 1, 1},      // Knight's Sword II / Mistral
    {7, L"Fie", 1601, 3208, kGroupClassVII, {}, 1, 1},        // Dual Edge II / Raven
    {8, L"Gaius", 1653, 3202, kGroupClassVII, {}, 3, 1},      // Cross Spear II / Falco
    {9, L"Millium", 1703, 3211, kGroupClassVII, {}, 3, 3},    // Sturdy Arm II / Aegis
    {11, L"Sara", 1756, 3227, kGroupGuest, {400, 401, 402, 416}, 1, 1},         // Diablo & Pain II / Thor
    {12, L"Angelica", 1810, 3226, kGroupGuest, {420, 421, 422, 436}, 1, 1},     // Platinum Fist II / Emblem
    {13, L"Towa", 1863, 3205, kGroupGuest, {540, 541, 542, 556}, 5, 4},         // Etoile / Scepter
    {14, L"Sharon", 1905, 3216, kGroupGuest, {480, 481, 482, 496}, 3, 4},       // Shadow Strings / Juggler
    {15, L"Claire", 1953, 3213, kGroupGuest, {460, 461, 462, 476}, 6, 1},       // Crusader / Moebius
    {16, L"Toval", 2000, 3210, kGroupGuest, {440, 441, 442, 456}, 1, 1},        // Smash Rod / Wing
    {17, L"Elise", 2050, 3212, kGroupGuest, {500, 501, 516}, 1, 1},        // Vierge / Aries
    {18, L"Alfin", 2113, 3218, kGroupGuest, {520, 521, 532, 536}, 4, 3},        // Lydia Rod / Pandora
    {19, L"Clotilde", 2150, 3221, kGroupExperimental, {640, 641, 642, 656}, 4, 3, "npc016"},  // Kerykeion / Magius
    {20, L"Lloyd", 2215, 3220, kGroupExperimental, {560, 561, 562, 576}, 1, 1},     // Pentagon / Chevalier
    {21, L"Rixia", 2265, 3228, kGroupExperimental, {580, 581, 582, 596}, 1, 1},     // Bakuya / Calamity
    {22, L"Altina", 2300, 3215, kGroupExperimental, {600, 601, 602, 616}, 2, 1, "npc070", true},    // Lilith Edge / Criminal
    {23, L"Crow", 2350, 3200, kGroupExperimental, {620, 621, 622, 623, 636}, 3, 1, "npc018", true},      // Ragnarok / Force (as Rean)
    // Enemies: the game has no weapon, master quartz, crafts nor party data for them, the mod
    // builds them in memory from their sheet in kEnemies (docs/ENEMY-CHARACTERS.md).
    {27, L"McBurn", 2401, 3224, kGroupEnemy, {660, 661, 676}, 2, 1, "npc071", true},  // Vermillion
    {29, L"Duvalie", 2400, 3225, kGroupEnemy, {680, 681, 682, 683, 684, 696}, 2, 1, "npc073", true},  // Murakumo
};

// Crafts the game only has as enemy actions (alnpcNNN.dat): made into party crafts in memory,
// from a party craft of the same kind (`base`: flags, category, sound...), with the
// character's own animation function. Names and effects from the enemy actions and from Trails
// into Reverie, where both are playable.
struct CraftDef {
  uint16_t id, chr, base;
  const char* ani;
  const char* name;
  const char* desc;
  uint8_t shape, range, area, kind;  // kind 1 = physical, 2 = magic
  uint16_t power;                    // %
  uint8_t effect, chance, turns;     // effect 45 = none (11 seal, 15 burn, 16 freeze)
  uint16_t cp;
  uint8_t unbalance;  // %, 255 = cannot unbalance
};

// Weapons made for characters the game has none for: a copy of another weapon (its stats and
// effects, `base`), restricted to `chr`, with its own id, name and description.
struct WeaponDef {
  uint16_t id, chr, base;
  const char* name;
  const char* desc;
};

// Story bosses made playable. The game has no party data at all for them: everything the mod
// builds for them is in their sheet (docs/ENEMY-CHARACTERS.md). Adding one = a sheet here, its
// line in kChars (window, kit, crafts list, field attack) and its starter quartz below.
struct EnemyDef {
  uint16_t id;
  // Animation script ("npc071"): model "C_NPC071", battle member record "npc071p".
  const char* script;
  // Character whose party data is copied (battle status, character data, orbment, links).
  uint16_t dataDonor;
  WeaponDef weapon;
  CraftDef crafts[8];  // id 0 = end
  // Link animations (Crow's, copied): their own functions for the two that jump (a copy of
  // Crow's crashed), and unused test functions whose names give room for the new ones.
  const char* linkChase;
  const char* linkRushDamage;
  const char* linkRoom[14];
  // Field model: the first t_name record of the id, when it is not the battle model the clips are
  // made for (it becomes "C_<SCRIPT>"). nullptr = right as it is.
  const char* fieldModelFrom;
  // Portraits (installer, /makepack): Reverie's character number and the face framing of the
  // small faces (zoom, rows skipped at the top).
  const char* reverie;
  double faceZoom;
  int faceSkip;
};

inline constexpr EnemyDef kEnemies[] = {
    {27, "npc071", 23,  // McBurn, data as Crow
     {2401, 27, 1814, "Gehenna Ember",  // as Angelica's Purity Fist
      "[STR+1155/RNG+1/Crit+5%/Causes Faint (5%)]\nThe bare hand of Enforcer No. I, wreathed in flames of Gehenna."},
     {
      // McBurn (27): bases Blue Lullaby (magic, area to place), Ethereal Edge (magic line),
      // Ragna Bringer (S-craft)
      {660, 27, 241, "AniBtlCraft00", "Flames of Judgment",
       "[Magic Attack (Set) - Area (L) - Burn (50%)]\n(Class S) Raises pillars of flame from the depths. Unbalance+20%.",
       10, 8, 8, 2, 140, 15, 50, 3, 40, 20},
      {661, 27, 301, "AniBtlCraft01", "Hellhounds",
       "[Magic Attack (Set) - Line (M) - Burn (25%)]\n(Class S) Summons hounds of blazing flame. Unbalance+20%.",
       11, 100, 3, 2, 150, 15, 25, 3, 50, 20},
      {676, 27, 616, "AniBtlSCraft00", "Incandescent Hellfire",
       "[Attack - All]\n(Class 4S) A giant explosion that reduces all to nothing.",
       12, 100, 100, 1, 450, 45, 0, 0, 100, 255}
     },
     "AniBtlAttack", "AniBtlAttack_Damage",
     {"AniWait_Test1", "AniWait_Test2", "AniWait_Test3", "AniBtlWait_Test1", "AniBtlWait_Test2", "AniBtlWait_Test3",
      "_AniWait_Test1", "_AniWait_Test2", "_AniWait_Test3", "_AniBtlWait_Test1", "_AniBtlWait_Test2",
      "_AniBtlWait_Test3", "Aniippann_Test", "_Aniippann_Test"},
     nullptr, "034", 1.0, 0},
    {29, "npc073", 3,  // Duvalie, data as Laura
     {2400, 29, 2265, "Stahlritter Blade",  // as Rixia's Bakuya
      "[STR+1165/RNG+2/Crit+5%/Causes Faint (5%)]\nThe blade of the Stahlritter's head knight, swift as light."},
     {
      // Duvalie (29): bases Flame Impact (area with an ailment), Arc Slash (line), Armor Breaker (one
      // target), Ragna Bringer (S-craft). The base must have the same shape: a line copied from an
      // area craft had no range.
      {680, 29, 204, "AniBtlCraft00", "Flame Brand",
       "[Attack (Set) - Area (L) - Burn (50%)]\n(Class A) Burns foes with a blazing sword technique. Unbalance+10%.",
       2, 3, 6, 1, 130, 15, 50, 3, 30, 10},
      {681, 29, 204, "AniBtlCraft01", "Glacial Brand",
       "[Attack (Set) - Area (L) - Freeze (50%)]\n(Class A) Encases foes in ice with a sword technique. Unbalance+10%.",
       2, 3, 6, 1, 130, 16, 50, 3, 30, 10},
      {682, 29, 204, "AniBtlCraft02", "Storm Brand",
       "[Attack (Set) - Area (L) - Seal (50%)]\n(Class A) Shocks foes with crackling lightning. Unbalance+10%.",
       2, 3, 6, 1, 130, 11, 50, 3, 30, 10},
      {683, 29, 202, "AniBtlCraft03", "Swift Slash",  // base: Arc Slash (a real line craft)
       "[Attack (Set) - Line (S)]\n(Class B) Closes the gap in an instant. Unbalance+30%.",
       11, 100, 2, 1, 120, 45, 0, 0, 20, 30},
      {684, 29, 260, "AniBtlCraft04", "Bladelord Specter",  // base: Armor Breaker (one target)
       "[Attack - Single]\n(Class S+) A body-split technique learned from the Bladelord. Unbalance+20%.",
       1, 1, 1, 1, 170, 45, 0, 0, 40, 20},
      {696, 29, 616, "AniBtlSCraft00", "Prism Caliber",
       "[Attack - All]\n(Class 4S) Lashes out at unwary foes with divine swiftness.",
       12, 100, 100, 1, 425, 45, 0, 0, 100, 255}
     },
     "AniBtlAttack", "AniBtlCraft03_Damage",
     {"AniWait_Test1", "AniBtlWait_Test1", "AniBtlSCraft00_MotisionTest", "AniBtlSCraft00_MotisionTest2",
      "_AniWait_Test1", "_AniBtlWait_Test1", "_AniBtlSCraft00_MotisionTest", "_AniBtlSCraft00_MotisionTest2"},
     "C_NPC073_C00",  // her casual outfit: her clips are made for her armour, as in battle
     "035", 1.22, 34},  // her helmet and plumes take room: zoomed in a little
};

inline const EnemyDef* FindEnemy(uint16_t id) {
  for (const auto& e : kEnemies)
    if (e.id == id) return &e;
  return nullptr;
}

// Starter quartz, 8 per character, by position along the orbment's lines (t_orb "OrbLineList",
// the numbering of the scenes' "66 03 <char> <quartz> <position> 01"). Story characters: the
// quartz their first joining scene equips (the first `story` ones), completed up to 8 with
// quartz of the same tier fitting the slots' elements. The others (never playable at this
// point): builds of the mod, mostly tier 2, rarer ones for McBurn (Ouroboros' strongest
// Enforcer). Given once (see GiveQuartzIfNone), to an orbment with no quartz at all.
struct QuartzBuild {
  uint16_t id;
  uint8_t story;  // how many come from the story scene
  uint16_t quartz[8];
};
inline constexpr QuartzBuild kStarterQuartz[] = {
    // Alisa (r0820) + Fire Bolt, Mind 1, Hit 1, Action 1
    {1, 4, {3401, 3305, 3562, 3557, 3400, 3609, 3559, 3507}},
    // Elliot (r0040) + Tear, Mind 1, EP Cut 1, EP 1
    {2, 4, {3450, 3360, 3550, 3363, 3355, 3609, 3557, 3607}},
    // Laura (m1010) + Defense 1, Action 1, HP 1, Hit 1
    {3, 4, {3406, 3415, 3363, 3410, 3309, 3507, 3361, 3559}},
    // Machias (t1580) + Attack 1, Action 1, Earth Pulse, Mind 1
    {4, 4, {3607, 3559, 3309, 3314, 3410, 3507, 3305, 3609}},
    // Emma (m1010) + Heatwave, Teara, EP 1, Cast 1
    {5, 4, {3402, 3456, 3609, 3557, 3401, 3356, 3607, 3512}},
    // Jusis (r0205) + Hit 1, Attack 1, Tear, Action 1
    {6, 4, {3551, 3452, 3461, 3610, 3559, 3410, 3355, 3507}},
    // Fie (r0040) + Move 1, Hit 1, Action 1, Impede 1
    {7, 4, {3455, 3500, 3458, 3410, 3460, 3559, 3507, 3510}},
    // Gaius (t4501) + Attack 1, HP 1, Defense 1, Hit 1
    {8, 4, {3451, 3457, 3465, 3507, 3410, 3361, 3309, 3559}},
    // Millium (r0820) + Mind 1, Attack 1, EP 1, Defense 1
    {9, 4, {3306, 3407, 3363, 3460, 3609, 3410, 3607, 3309}},
    // Sara (t4040) + Evade 1, Hit 1, Move 1, Action 1
    {11, 4, {3409, 3515, 3411, 3310, 3458, 3559, 3460, 3507}},
    // Angelica (m3500) + Hit 1, Defense 2, Shining, HP 1
    {12, 4, {3574, 3428, 3509, 3412, 3559, 3310, 3555, 3361}},
    // Towa (m3500) + Defense 1, EP Cut 1
    {13, 6, {3603, 3305, 3308, 3456, 3354, 3304, 3309, 3557}},
    // Sharon (t4040) + EP 1, Hit 1, Action 1, Defense 1
    {14, 4, {3501, 3356, 3511, 3609, 3607, 3559, 3507, 3309}},
    // Claire (t4040) + Tear, Attack 1, EP Cut 1, Action 1
    {15, 4, {3351, 3605, 3368, 3559, 3355, 3410, 3557, 3507}},
    // Toval (t4000) + Hit 1, Attack 1, Evade 1, Defense 1
    {16, 4, {3604, 3504, 3451, 3550, 3559, 3410, 3458, 3309}},
    // Elise (t4000) + Tear, Attack 1, Action 1, Hit 1, HP 1, Defense 1
    {17, 2, {3600, 3358, 3355, 3410, 3507, 3559, 3361, 3309}},
    // Alfin (m3500) + Mind 1, EP 1
    {18, 6, {3556, 3554, 3405, 3555, 3406, 3558, 3609, 3607}},
    // Lloyd (m5000) + Defense 1, Hit 1
    {20, 6, {3332, 3572, 3330, 3383, 3429, 3308, 3309, 3559}},
    // Rixia (m5000) + Mind 1, Action 1
    {21, 6, {3480, 3433, 3625, 3359, 3475, 3570, 3609, 3507}},
    // Clotilde (arts): Cast 1, EP Cut 1, Mind 2, Action 1, Shield 2, Fortuna R, HP 1, EP 2
    {19, 0, {3512, 3557, 3610, 3507, 3364, 3567, 3361, 3608}},
    // Altina (arts, mecha): Cast 1, Mind 2, Action 1, EP 1, Defense 2, Shield 2, HP 1, Earth Pulse R
    {22, 0, {3512, 3610, 3507, 3607, 3310, 3364, 3361, 3320}},
    // Crow (CP, physical): Action 2, Attack 2, Hit 1, Impassion R, HP 1, Defense 1, Impede 1, Evade 1
    {23, 0, {3508, 3411, 3559, 3422, 3361, 3309, 3510, 3458}},
    // McBurn: Mars Gem, Hellfire, Attack 3, Suzaku, HP 2, Shield 3, Action 2, Volcanic Rain R
    {27, 0, {3437, 3433, 3412, 3436, 3362, 3365, 3508, 3419}},
    // Duvalie (swift knight): Attack 2, Action 2, Evade 2, Hit 1, Impede 1, Defense 2, Heatwave R,
    // Chrono Drive R
    {29, 0, {3411, 3508, 3459, 3559, 3510, 3310, 3417, 3520}},
};

// Element of a quartz (t_orb restriction code: 1 earth, 2 water, 3 fire, 4 wind, 5 time,
// 6 space, 7 mirage), from its id range; 0 = unknown.
inline int QuartzElement(uint16_t q) {
  return q >= 3300 && q < 3650 ? 1 + (q - 3300) / 50 : 0;
}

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
