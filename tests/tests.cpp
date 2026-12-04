// Checks run by build.bat before anything is built: the mod's rules and data, without running
// the game. A failure stops the build. Run by hand: build\tests.exe
// With CS2_GAME_DIR set to the game's folder, the script rewrites (field attacks, links) are
// also run on copies of the game's own animation scripts; without it they are skipped.
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../installer/pack.h"
#include "../installer/portraits.h"
#include "../src/anifile.h"
#include "../src/anipatch.h"
#include "../src/characters.h"
#include "../src/config.h"
#include "../src/rules.h"

namespace {

int g_failed = 0, g_checks = 0;

void Check(bool ok, const char* what, int line) {
  ++g_checks;
  if (ok) return;
  ++g_failed;
  printf("  FAILED line %d: %s\n", line, what);
}
#define CHECK(x) Check((x), #x, __LINE__)

using rules::Party;

const CharInfo* Char(const wchar_t* name) {
  for (const auto& c : kChars)
    if (wcscmp(c.name, name) == 0) return &c;
  return nullptr;
}

void PartyRules() {
  // Sanitize: ids under 48, no duplicate, at most 7.
  CHECK((rules::Sanitize({0, 1, 1, 48, 64, 2}) == Party{0, 1, 2}));
  CHECK((rules::Sanitize({0, 1, 2, 3, 4, 5, 6, 7, 8}) == Party{0, 1, 2, 3, 4, 5, 6}));
  CHECK(rules::Sanitize({}).empty());
  // Reserve: everyone after the 4th.
  CHECK(rules::ReserveOf({0, 1, 2, 3}).empty());
  CHECK((rules::ReserveOf({0, 1, 2, 3, 27, 29}) == Party{27, 29}));
  // Consistent: valid party and exactly its reserve, in any order.
  CHECK(rules::Consistent({0, 1, 2, 3, 27, 29}, {29, 27}));
  CHECK(!rules::Consistent({0, 1, 2, 3, 27, 29}, {27}));
  CHECK(!rules::Consistent({0, 1, 2, 3, 27, 29}, {}));  // 6 fighters: what the game never does
  CHECK(rules::Consistent({0, 1, 2}, {}));
  CHECK(!rules::Consistent({0, 0, 1}, {}));
  CHECK(!rules::Consistent({}, {}));
  CHECK(rules::SameSet({0, 27, 3}, {3, 0, 27}));
  CHECK(!rules::SameSet({0, 27, 3}, {3, 0}));
}

void Events() {
  using rules::EventKind;
  const uint16_t rean = 0, none = rules::kNone, horse = 65;
  // Cut-scenes: control may go to the story's leader.
  CHECK(rules::ClassifyEvent("TU_00_BTL4_WIN", rean) == EventKind::Scene);
  CHECK(rules::ClassifyEvent("QS_1203_02_A", rean) == EventKind::Scene);
  CHECK(rules::ClassifyEvent("QS_1203_02_A", none) == EventKind::Scene);
  // On horseback: always kept (the bug of a rider running on foot).
  CHECK(rules::ClassifyEvent("QS_1203_02_A", horse) == EventKind::Horseback);
  CHECK(rules::ClassifyEvent("TU_00_BTL4_WIN", 64) == EventKind::Horseback);
  // Interactions: kept (chests, items, ladders, mounting).
  CHECK(rules::ClassifyEvent("TK_horse", rean) == EventKind::Interaction);
  CHECK(rules::ClassifyEvent("AniClimbDown", rean) == EventKind::Interaction);
  CHECK(rules::ClassifyEvent("LP_dropItem", rean) == EventKind::Interaction);
  CHECK(rules::ClassifyEvent("_LP_mbox00_Get", rean) == EventKind::Interaction);
  CHECK(rules::ClassifyEvent("LP_kbox00_Get", rean) == EventKind::Interaction);
  CHECK(rules::ClassifyEvent("tbox03", rean) == EventKind::Interaction);
  CHECK(rules::ClassifyEvent("Open_Chest", rean) == EventKind::Interaction);
}

void Crafts() {
  const CharInfo* mcburn = Char(L"McBurn");
  const CharInfo* duvalie = Char(L"Duvalie");
  CHECK(mcburn && duvalie);
  if (!mcburn || !duvalie) return;
  // S-craft from the start, normal crafts at 1, 15, 30...
  CHECK((rules::CraftsAtLevel(mcburn->crafts, 8, 1) == std::vector<uint16_t>{660, 676}));
  CHECK((rules::CraftsAtLevel(mcburn->crafts, 8, 15) == std::vector<uint16_t>{660, 661, 676}));
  CHECK((rules::CraftsAtLevel(duvalie->crafts, 8, 29) == std::vector<uint16_t>{680, 681, 696}));
  CHECK((rules::CraftsAtLevel(duvalie->crafts, 8, 60) == std::vector<uint16_t>{680, 681, 682, 683, 684, 696}));
  CHECK(rules::CraftsAtLevel(nullptr, 8, 99).empty());
}

void CharacterData() {
  std::set<uint16_t> ids, crafts;
  for (const auto& c : kChars) {
    CHECK(c.id < rules::kMaxCharId);
    CHECK(ids.insert(c.id).second);  // no duplicate
    CHECK(FindChar(c.id) == &c);
    CHECK(!c.fieldHitsByMod || c.fieldAttackScript);  // the mod's hits come with its field attack
  }
  for (const auto& q : kStarterQuartz) CHECK(FindChar(q.id) != nullptr);
  // Enemies: everything the game does not have for them is in their sheet, consistent with
  // their line in kChars.
  for (const auto& c : kChars) CHECK((c.group == kGroupEnemy) == (FindEnemy(c.id) != nullptr));
  for (const auto& e : kEnemies) {
    const CharInfo* c = FindChar(e.id);
    CHECK(c != nullptr);
    if (!c) continue;
    CHECK(c->fieldAttackScript && strcmp(c->fieldAttackScript, e.script) == 0);
    CHECK(FindChar(e.dataDonor) != nullptr && FindEnemy(e.dataDonor) == nullptr);
    CHECK(e.weapon.id == c->weapon && e.weapon.chr == e.id && e.weapon.base != e.weapon.id);
    std::vector<uint16_t> defined;
    for (const auto& d : e.crafts) {
      if (!d.id) break;
      CHECK(crafts.insert(d.id).second);
      CHECK(d.chr == e.id && d.base != d.id && d.ani && d.name && d.desc);
      defined.push_back(d.id);
    }
    std::vector<uint16_t> listed;
    for (size_t i = 0; i < 8 && c->crafts[i]; ++i) listed.push_back(c->crafts[i]);
    CHECK(listed == defined);  // the crafts given are exactly the crafts built
    CHECK(e.linkChase && e.linkRushDamage && e.linkRoom[0]);
    CHECK(e.reverie && e.faceZoom > 0.5 && e.faceZoom < 2.0);
  }
  CHECK(FindEnemy(27) && FindEnemy(29) && !FindEnemy(23));
  // Portrait files the installer unpacks and removes: the same names as before the sheets.
  const std::vector<std::wstring> portraits = {
      L"I_CHR_027", L"I_CHR_BU_027", L"I_CHR_F_027", L"I_BTLFN071", L"I_BTLNN071", L"I_BTLCBN071", L"I_BTLCEN071",
      L"I_CHR_029", L"I_CHR_BU_029", L"I_CHR_F_029", L"I_BTLFN073", L"I_BTLNN073", L"I_BTLCBN073", L"I_BTLCEN073"};
  CHECK(portraits::Names() == portraits);
}

std::wstring TempPath(const wchar_t* name) {
  wchar_t dir[MAX_PATH];
  GetTempPathW(MAX_PATH, dir);
  return std::wstring(dir) + name;
}

void ConfigFile() {
  const std::wstring ini = TempPath(L"cs2fp-test.ini");
  FILE* f = _wfopen(ini.c_str(), L"w");
  CHECK(f != nullptr);
  if (!f) return;
  fputs("[General]\nTeam = Rean, McBurn, Duvalie, Nobody, Rean, 3\nLanguage = fr\nPriority = Mine\n"
        "[Preset.Boss]\nTeam = McBurn, Duvalie\n[State]\nGameParty = 0,1,2,3\n", f);
  fclose(f);
  ConfigSetPath(ini);
  const Config c = ConfigLoad();
  CHECK((c.team == Party{0, 27, 29, 3}));  // unknown names and duplicates dropped
  CHECK(c.language == L"fr");
  CHECK(c.priorityMine);
  CHECK(c.presets.count(L"Boss") == 1 && (c.presets.at(L"Boss") == Party{27, 29}));
  CHECK((c.lastGameParty == Party{0, 1, 2, 3}));
  CHECK(c.giveStarterKit && c.copyReanStats && !c.preloadAll);  // defaults
  CHECK(TeamToString({0, 27}) == L"Rean, McBurn");
  CHECK((IdsFromString(IdsToString({0, 17, 16})) == Party{0, 17, 16}));
  DeleteFileW(ini.c_str());
}

void Pack() {
  std::vector<pack::File> in(2);
  in[0].path = "data/images/I_CHR_027.pkg";
  for (int i = 0; i < 20000; ++i) in[0].data.push_back(static_cast<uint8_t>(i % 7));  // compressible
  in[1].path = "small.bin";
  in[1].data = {1, 2, 3};
  const std::wstring file = TempPath(L"cs2fp-test.pak");
  CHECK(pack::Write(file, in));
  std::vector<uint8_t> bytes;
  if (FILE* f = _wfopen(file.c_str(), L"rb")) {
    uint8_t buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) bytes.insert(bytes.end(), buf, buf + n);
    fclose(f);
  }
  DeleteFileW(file.c_str());
  CHECK(bytes.size() < 20000);  // the first file was compressed
  std::vector<pack::File> out;
  CHECK(pack::Read(bytes.data(), bytes.size(), &out));
  CHECK(out.size() == 2);
  if (out.size() == 2) {
    CHECK(out[0].path == in[0].path && out[0].data == in[0].data);
    CHECK(out[1].path == in[1].path && out[1].data == in[1].data);
  }
  bytes[0] = 'X';
  out.clear();
  CHECK(!pack::Read(bytes.data(), bytes.size(), &out));  // not a pack
}

// --- animation scripts (needs the game's files) ------------------------------------------

bool g_haveGame = false;

std::vector<uint8_t> GameScript(const char* name) {
  char path[64];
  wsprintfA(path, "data\\scripts\\ani\\dat_us\\%s.dat", name);
  return anipatch::ReadGameFile(path);
}

const uint8_t* Code(const anipatch::Script& s, const char* fn) {
  const int i = anipatch::FindFunction(s, fn);
  if (i < 0) return nullptr;
  return reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(s.base) + *anipatch::Entry(s, i));
}

void FieldAttackScripts() {
  if (!g_haveGame) return;
  const struct {
    uint16_t id;
    const char* script;
  } chars[] = {{19, "npc016"}, {22, "npc070"}, {23, "npc018"}, {27, "npc071"}, {29, "npc073"}};
  for (const auto& c : chars) {
    std::vector<uint8_t> data = GameScript(c.script);
    CHECK(data.size() > 64);
    if (data.size() <= 64) continue;
    CHECK(!anipatch::RewriteFieldAttack(data.data(), c.id == 19 ? 23 : 19));  // not that character's script
    CHECK(anipatch::RewriteFieldAttack(data.data(), c.id));
    anipatch::Script s;
    CHECK(anipatch::ParseHeader(data.data(), &s));
    // The field attack and the battle pack load exist and point to the new code (ending with 01).
    const uint8_t* attack = Code(s, "AniFieldAttack");
    const uint8_t* load = Code(s, "Ani_BT1_Load");
    CHECK(attack && load);
    CHECK(*anipatch::Entry(s, anipatch::FindFunction(s, "Ani_BT1_Load")) >= 0x200000);
    if (load) {
      size_t n = 0;
      while (n < 4096 && !(load[n] == 0x01 && load[n + 1] == 0)) ++n;
      CHECK(n < 4096);
    }
    CHECK(anipatch::RewriteFieldAttack(data.data(), c.id));  // a second time: already done
  }
}

void LinkScripts() {
  if (!g_haveGame) return;
  const char* const links[] = {"AniBtlLinkAttackVoice", "AniBtlLinkLastAttack", "AniBtlLinkRushDamage",
                               "AniBtlLinkRushStart",   "AniBtlLinkChase",      "AniBtlLinkBurst",
                               "AniBtlLinkRush"};
  const struct {
    const char* script;
    const char* rushDamage;  // own function used as AniBtlLinkRushDamage
  } chars[] = {{"npc071", "AniBtlAttack_Damage"}, {"npc073", "AniBtlCraft03_Damage"}};
  for (const auto& c : chars) {
    std::vector<uint8_t> data = GameScript(c.script);
    CHECK(data.size() > 64);
    if (data.size() <= 64) continue;
    anipatch::Script s;
    CHECK(anipatch::ParseHeader(data.data(), &s));
    // Every function name the script had, except the test functions whose names give the room.
    std::vector<std::string> before;
    for (uint32_t i = 0; i < s.count; ++i) {
      const char* name = reinterpret_cast<const char*>(
          data.data() + *reinterpret_cast<const uint16_t*>(data.data() + s.nameTable + 2 * i));
      before.push_back(strstr(name, "Test") ? std::string() : std::string(name));
    }
    CHECK(anipatch::RewriteLinks(data.data()));
    for (const char* fn : links) CHECK(anipatch::FindFunction(s, fn) >= 0);
    // Chase and rush damage are the character's own code (Crow's jump: crash in a rush).
    CHECK(Code(s, "AniBtlLinkChase") == Code(s, "AniBtlAttack"));
    CHECK(Code(s, "AniBtlLinkRushDamage") == Code(s, c.rushDamage));
    // The other names are untouched, at the same index.
    for (uint32_t i = 0; i < before.size(); ++i)
      if (!before[i].empty()) CHECK(anipatch::FindFunction(s, before[i].c_str()) == static_cast<int>(i));
    CHECK(anipatch::RewriteLinks(data.data()));  // a second time: already done
  }
  std::vector<uint8_t> crow = GameScript("npc018");
  CHECK(crow.size() > 64 && !anipatch::RewriteLinks(crow.data()));  // Crow has his own
}

// AnimeClipTable records (0x44 bytes: category, package, clip), up to the end record.
std::vector<std::pair<std::string, std::string>> ClipTable(const anipatch::Script& s, std::vector<uint32_t>* kinds) {
  std::vector<std::pair<std::string, std::string>> out;
  const uint8_t* t = Code(s, "AnimeClipTable");
  for (size_t i = 0; t && i < 4096 && *reinterpret_cast<const uint32_t*>(t + i * 0x44); ++i) {
    if (kinds) kinds->push_back(*reinterpret_cast<const uint32_t*>(t + i * 0x44));
    out.push_back({std::string(reinterpret_cast<const char*>(t + i * 0x44 + 4)),
                   std::string(reinterpret_cast<const char*>(t + i * 0x44 + 0x24))});
  }
  return out;
}

void LadderScripts() {
  if (!g_haveGame) return;
  const struct {
    uint16_t id;
    const char* script;
    const char* donor;  // nullptr: has its own ladder clips
  } chars[] = {{22, "npc070", "C_PLY009_DF1"}, {23, "npc018", "C_PLY000_DF1"}, {27, "npc071", "C_PLY000_DF1"},
               {29, "npc073", "C_PLY003_DF1"}, {0, "ply000", nullptr},        {3, "ply003", nullptr},
               {19, "npc016", nullptr}};
  for (const auto& c : chars) {
    std::vector<uint8_t> data = GameScript(c.script);
    CHECK(data.size() > 64);
    if (data.size() <= 64) continue;
    anipatch::Script s;
    CHECK(anipatch::ParseHeader(data.data(), &s));
    const auto before = ClipTable(s, nullptr);
    CHECK(anipatch::AddClimbClips(data.data(), 100));  // not a playable character: untouched
    CHECK(ClipTable(s, nullptr) == before);
    CHECK(anipatch::AddClimbClips(data.data(), c.id));
    std::vector<uint32_t> kinds;
    const auto after = ClipTable(s, &kinds);
    if (!c.donor) {
      CHECK(after == before);
      continue;
    }
    // Every record kept, in order, then the 3 ladder clips from the donor's field package.
    CHECK(after.size() == before.size() + 3);
    if (after.size() != before.size() + 3) continue;
    CHECK(std::equal(before.begin(), before.end(), after.begin()));
    const char* const clips[] = {"FIELD_CLIMB_UP_START", "FIELD_CLIMB_UP", "FIELD_CLIMB_UP_END"};
    for (size_t k = 0; k < 3; ++k) {
      CHECK(after[before.size() + k].first == c.donor);
      CHECK(after[before.size() + k].second == clips[k]);
      CHECK(kinds[before.size() + k] == 1);  // field category: loaded with the actor
    }
    CHECK(anipatch::AddClimbClips(data.data(), c.id));  // a second time: nothing more
    CHECK(ClipTable(s, nullptr).size() == after.size());
  }
}

}  // namespace

int main() {
  wchar_t game[MAX_PATH];
  const DWORD n = GetEnvironmentVariableW(L"CS2_GAME_DIR", game, MAX_PATH);
  if (n && n < MAX_PATH) {
    anipatch::SetGameFolder(game);
    g_haveGame = !GameScript("npc016").empty();
  }
  struct {
    const char* name;
    void (*run)();
    bool needsGame;
  } const suites[] = {{"party rules", PartyRules, false},
                      {"map events", Events, false},
                      {"crafts by level", Crafts, false},
                      {"character data", CharacterData, false},
                      {"config file", ConfigFile, false},
                      {"data pack", Pack, false},
                      {"field attacks", FieldAttackScripts, true},
                      {"link animations", LinkScripts, true},
                      {"ladder clips", LadderScripts, true}};
  for (const auto& s : suites) {
    if (s.needsGame && !g_haveGame) {
      printf("  %-16s skipped (CS2_GAME_DIR: game folder not set or not found)\n", s.name);
      continue;
    }
    const int before = g_failed;
    s.run();
    printf("  %-16s %s\n", s.name, g_failed == before ? "ok" : "FAILED");
  }
  printf("  %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
