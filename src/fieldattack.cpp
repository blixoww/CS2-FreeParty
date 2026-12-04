#include "anipatch.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "anifile.h"
#include "game.h"
#include "log.h"

// Field attacks of the characters the game never lets you walk with (docs/FIELD-ATTACKS.md):
// Clotilde, Altina (and her mecha), Crow, McBurn, Duvalie.
namespace anipatch {
namespace {

// --- recipes -----------------------------------------------------------------------------

const Bytes kPlay0 = {0x33, 0x03, 0xFE, 0xFF, 0x36, 0x00, 0x30, 0x00};  // play animation "0"
const Bytes kPlay2 = {0x33, 0x03, 0xFE, 0xFF, 0x36, 0x00, 0x32, 0x00};  // play animation "2"
// "22 FE FF <clip>": the clip itself. Clotilde's attack plays FIELD_ATTACK (field package);
// Altina and Crow have no such clip, but their battle package (loaded by Ani_BT1_Load) has
// BTL_ATTACK. Without a clip, the animation they had kept playing: running in place when the
// attack started during a sprint.
const Bytes kFieldClip = {0x22, 0xFE, 0xFF, 'F', 'I', 'E', 'L', 'D', '_', 'A', 'T', 'T', 'A', 'C', 'K', 0x00};
const Bytes kBattleClip = {0x22, 0xFE, 0xFF, 'B', 'T', 'L', '_', 'A', 'T', 'T', 'A', 'C', 'K', 0x00};
const Bytes kVoiceClotilde = {0x4A, 0x71, 0x4B, 0x71};
const Bytes kVoiceAltina = {0x33, 0x75, 0x34, 0x75};

// Clotilde: her Init loads her battle pack, weapon and attack effects (n°130, 129) only in
// battle; on the field the attack then fails on "play_effect(130): not effect data".
// Ani_BT1_Load becomes that battle-only block.
bool PatchClotilde(const Script& live) {
  Bytes disk;
  Script s;
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc016.dat", &disk, &s)) return false;
  Bytes init = Body(s, "Init");
  size_t a = Find(init, {0x24, 0x04, 0xFE, 0xFF});
  Bytes tail = Str("battle/useitem.eff");
  size_t b = Find(init, tail, a == std::string::npos ? 0 : a);
  if (a == std::string::npos || b == std::string::npos) return false;
  Bytes block(init.begin() + a, init.begin() + b + tail.size());
  // Effect loads first (instant), then pack and weapon: an attack or a character switch
  // right after must not find the effects missing.
  Bytes load;
  const Bytes effOp = {0x27, 0x0A, 0xFE, 0xFF};
  for (size_t p = Find(block, effOp); p != std::string::npos; p = Find(block, effOp, p + 1)) {
    size_t end = p + 5;
    while (end < block.size() && block[end] != 0) ++end;
    load.insert(load.end(), block.begin() + p, block.begin() + end + 1);
  }
  load.insert(load.end(), block.begin(), block.end());
  load.push_back(0x01);  // return
  return Redirect(live, "Ani_BT1_Load", load);
}

// Altina: no field attack animation at all. Ani_BT1_Load also loads her attack effect into
// slot 130, and AniFieldAttack becomes Clotilde's (complete) one with Altina's battle
// attack animation "2" and her voices, plus the mecha's field attack (see PrepareMecha).
bool PatchAltina(const Script& live) {
  Bytes disk;
  Script s;
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc016.dat", &disk, &s)) return false;
  Bytes attack = Body(s, "AniFieldAttack");
  if (Find(attack, kPlay0) == std::string::npos || Find(attack, kVoiceClotilde) == std::string::npos) return false;

  // Altina's own script: how her victory pose makes the mecha (chr 0x47) appear and placed,
  // and how her S-craft hides it again.
  Bytes altDisk;
  Script alt;
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc070.dat", &altDisk, &alt)) return false;
  Bytes win = Body(alt, "AniBtlWin");
  size_t a = Find(win, {0x28, 0x24, 0x51, 0x47});
  size_t b = Find(win, {0x28, 0x3C, 0x47, 0x00, 0xFD, 0xFF});
  Bytes scraft = Body(alt, "AniBtlSCraft00");
  const Bytes hide = {0x2B, 0x47, 0x00, 0x80, 0x00, 0x00, 0x00, 0x2B, 0x47, 0x00, 0x20, 0x00, 0x00, 0x00};
  if (a == std::string::npos || b == std::string::npos || b < a || Find(scraft, hide) == std::string::npos) {
    Log("mecha: appearance sequence not found in npc070.dat");
    return false;
  }
  Bytes appear(win.begin() + a, win.begin() + b + 14);  // ... 28 3C 47 00 FD FF int int
  // Drop "2E 47 00 + 4 floats" (fixed position (0,0,-1)): on the field it put the mecha at
  // the map origin after the first attack. TickMecha keeps it on Altina instead.
  size_t pos = Find(appear, {0x2E, 0x47, 0x00});
  if (pos != std::string::npos && pos + 19 <= appear.size()) appear.erase(appear.begin() + pos, appear.begin() + pos + 19);
  // Mecha: appear (victory-pose sequence), attack (her battle helper AniBtlAttack_Sub), then
  // Altina's battle pose "2". Hidden again at the end.
  // Kept short like any field attack (a long script gets cancelled by the game: no hit,
  // running on the spot). The mecha's blow and its hiding are handled by TickMecha.
  Bytes seq = appear;
  seq.insert(seq.end(), kPlay2.begin(), kPlay2.end());
  Replace(&attack, kPlay0, seq);
  if (attack.empty() || attack.back() != 0x01) return false;
  Replace(&attack, kVoiceClotilde, kVoiceAltina);
  Replace(&attack, kFieldClip, kBattleClip);  // her own attack gesture (see kBattleClip)

  Bytes load = {0x27, 0x0A, 0xFE, 0xFF, 0x82};  // load effect into slot 130 (first: instant)
  Bytes eff = Str("battle/atk044.eff");
  load.insert(load.end(), eff.begin(), eff.end());
  const Bytes packOp = {0x24, 0x04, 0xFE, 0xFF};
  load.insert(load.end(), packOp.begin(), packOp.end());
  Bytes pack = Str("C_NPC070_BT1");
  load.insert(load.end(), pack.begin(), pack.end());
  load.push_back(0x00);
  load.push_back(0x01);
  return Redirect(live, "Ani_BT1_Load", load) && Redirect(live, "AniFieldAttack", attack);
}

// Characters with no AniFieldAttack at all but a battle attack (Crow, McBurn, Duvalie). Their
// unused test function "AniBtl_AttackTest" is renamed in place (the game finds functions by
// name, linearly) and becomes their field attack: Clotilde's, with their battle clip and attack
// voice. Ani_BT1_Load = the battle-only block of their Init (Crow: weapon C_EQU528, BT1 pack,
// effect 129, his attack effect in slot 130 being already loaded on the field).
bool PatchBattleAttack(const Script& live, const char* script) {
  Bytes disk, crowDisk;
  Script s, crow;
  char path[64];
  wsprintfA(path, "data\\scripts\\ani\\dat_us\\%s.dat", script);
  if (!LoadDiskScript("data\\scripts\\ani\\dat_us\\npc016.dat", &disk, &s) ||
      !LoadDiskScript(path, &crowDisk, &crow))
    return false;
  Bytes attack = Body(s, "AniFieldAttack");
  Bytes battle = Body(crow, "AniBtlAttack");
  Bytes init = Body(crow, "Init");
  // His attack animation: the first "33 03 FE FF xx 00 <n> 00" of his battle attack.
  size_t p = Find(battle, {0x33, 0x03, 0xFE, 0xFF});
  size_t v = Find(battle, {0x32, 0x3A, 0xFE, 0xFF});
  if (p == std::string::npos || v == std::string::npos || p + 8 > battle.size() || v + 8 > battle.size() ||
      Find(attack, kPlay0) == std::string::npos || Find(attack, kVoiceClotilde) == std::string::npos)
    return false;
  // The clip itself is played by "22 FE FF <clip name>": Clotilde's FIELD_ATTACK does not
  // exist for Crow, his battle clip BTL_ATTACK (BT1 pack, loaded by Ani_BT1_Load) does.
  Bytes voice(battle.begin() + v + 4, battle.begin() + v + 8);
  if (Find(attack, kFieldClip) == std::string::npos) return false;
  Replace(&attack, kFieldClip, kBattleClip);
  Replace(&attack, kVoiceClotilde, voice);

  // Battle-only block of the Init: from the weapon attach (or the pack load) to useitem.eff
  // (Crow), or else to the end of the pack load "24 04 FE FF <pack>\0 <byte>" (McBurn, Duvalie).
  size_t w = Find(init, {0x26, 0x00, 'C', '_', 'E', 'Q', 'U'});
  size_t k = Find(init, {0x24, 0x04, 0xFE, 0xFF});
  size_t a = std::min(w, k);
  if (a == std::string::npos || k == std::string::npos) return false;
  Bytes tail = Str("battle/useitem.eff");
  size_t b = Find(init, tail, a);
  size_t end;
  if (b != std::string::npos) {
    end = b + tail.size();
  } else {
    size_t z = Find(init, {0x00}, k + 4);
    if (z == std::string::npos || z + 2 > init.size()) return false;
    end = z + 2;
  }
  Bytes load;
  // McBurn and Duvalie load their attack effects ("27 0A FE FF <slot> <file>", 130 = the one
  // the field attack plays) at the start of their Init, which the field does not run: copied
  // in front (only the loads, not McBurn's aura that follows). Crow's block is left as it was.
  if (strcmp(script, "npc018") != 0) {
    for (size_t e = Find(init, {0x27, 0x0A, 0xFE, 0xFF}); e != std::string::npos && e < a;
         e = Find(init, {0x27, 0x0A, 0xFE, 0xFF}, e + 1)) {
      size_t z = Find(init, {0x00}, e + 5);
      if (z == std::string::npos || z > a) break;
      load.insert(load.end(), init.begin() + e, init.begin() + z + 1);
    }
  }
  load.insert(load.end(), init.begin() + a, init.begin() + end);
  load.push_back(0x01);

  // Rename the unused test function in the loaded script, then point it at the new code.
  int i = FindFunction(live, "AniBtl_AttackTest");
  if (i < 0 || FindFunction(live, "AniFieldAttack") >= 0) return false;
  uint16_t no = *reinterpret_cast<const uint16_t*>(live.base + live.nameTable + 2 * i);
  memcpy(const_cast<uint8_t*>(live.base) + no, "AniFieldAttack", 15);
  return Redirect(live, "Ani_BT1_Load", load) && Redirect(live, "AniFieldAttack", attack);
}

// A rewritten entry points outside the file (scripts are well under 2 MB).
bool AlreadyPatched(const Script& live) {
  int i = FindFunction(live, "Ani_BT1_Load");
  return i >= 0 && *Entry(live, i) >= 0x200000;
}

// Animation script of each character the mod gives a field attack to.
const char* FieldAttackScript(uint16_t id) {
  switch (id) {
    case 19: return "npc016";  // Clotilde
    case 22: return "npc070";  // Altina
    case 23: return "npc018";  // Crow
    case 27: return "npc071";  // McBurn
    case 29: return "npc073";  // Duvalie
  }
  return nullptr;
}

// The rewrite of character `id`'s loaded script.
bool Rewrite(const Script& live, uint16_t id, const char* script) {
  return id == 19 ? PatchClotilde(live) : id == 22 ? PatchAltina(live) : PatchBattleAttack(live, script);
}

// --- Altina's mecha ------------------------------------------------------------------------

// Altina's mecha (C_NPC079, attached through actor + 0x984) is created on the field as an
// empty shell: no animation script. Give it its script and its battle pack.
// Done once each time Altina becomes the controlled character (at most 5 attempts), never
// touching Altina's own animations. Switching characters can unload the mecha's battle
// package (it then appears but stays still, its blow having no clip to play): so the
// preparation is forgotten whenever she stops being controlled (HideMechaIfShown).
void* g_mechaDone = nullptr;
void* g_mechaTried = nullptr;
int g_mechaAttempts = 0;

void PrepareMecha(void* altina) {
  uint16_t childId = *reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(altina) + 0x984);
  void* mecha = childId != 0xFFFF ? game::FindFieldActor(childId) : nullptr;
  if (!mecha || mecha == g_mechaDone) return;
  if (mecha != g_mechaTried) {
    g_mechaTried = mecha;
    g_mechaAttempts = 0;
  }
  if (g_mechaAttempts >= 5) return;
  const int s_attempts = ++g_mechaAttempts;
  if (!HolderScript(mecha)) game::LoadActorAniScript(mecha, "npc079");
  if (!HolderScript(mecha)) {
    Log("mecha: animation script NOT loaded (attempt %d)", s_attempts);
    return;
  }
  bool ok = game::RunActorAni(mecha, "Ani_BT1_Load", 3);
  Log("mecha: animation script ready, battle pack %s (game memory %u MB)", ok ? "loaded" : "failed",
      GameMemoryMB());
  g_mechaDone = mecha;
}

uint8_t* g_lastMecha = nullptr;

}  // namespace

void HideMechaIfShown() {
  // Altina no longer controlled: prepare her mecha again next time, and never leave it
  // standing somewhere.
  g_mechaDone = nullptr;
  g_mechaTried = nullptr;
  if (!g_lastMecha || game::FindFieldActor(71) != g_lastMecha) return;
  auto* flags = reinterpret_cast<uint32_t*>(g_lastMecha + 0x3D4);
  if (!(*flags & 0x80)) *flags |= 0x80 | 0x20;
}

void TickMecha(void* altina) {
  PrepareMecha(altina);
  static void* s_mecha = nullptr;
  static DWORD s_visibleSince = 0;
  uint16_t childId = *reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(altina) + 0x984);
  auto* mecha = static_cast<uint8_t*>(childId != 0xFFFF ? game::FindFieldActor(childId) : nullptr);
  if (!mecha || !HolderScript(mecha)) return;
  g_lastMecha = mecha;
  if (mecha != s_mecha) {
    s_mecha = mecha;
    s_visibleSince = 0;
  }
  auto* flags = reinterpret_cast<uint32_t*>(mecha + 0x3D4);

  // One unit behind Altina, facing like her, as in battle. Yaw = rotation.y in radians, measured
  // in game: forward = (sin yaw, 0, cos yaw).
  // The facing the model is drawn with is +0xD0C (and +0xD2C), not only +0xEC: the game's own
  // attached-actor field attack (0x540220) writes all three, and faces the target it picked
  // (field + 0x615C) when there is one. Same here.
  auto placeBehind = [&] {
    const auto* a = reinterpret_cast<const float*>(static_cast<uint8_t*>(altina) + 0xDC);
    float r[3];
    memcpy(r, static_cast<uint8_t*>(altina) + 0xD0C, sizeof(r));
    auto* field = static_cast<uint8_t*>(game::FieldObject());
    auto* target = field ? *reinterpret_cast<uint8_t**>(field + 0x615C) : nullptr;
    if (target && !IsBadReadPtr(target + 0xDC, 12)) {
      const auto* t = reinterpret_cast<const float*>(target + 0xDC);
      r[1] = atan2f(t[0] - a[0], t[2] - a[2]);
    }
    auto* m = reinterpret_cast<float*>(mecha + 0xDC);
    m[0] = a[0] - sinf(r[1]);
    m[1] = a[1];
    m[2] = a[2] - cosf(r[1]);
    for (int off : {0xEC, 0xD0C, 0xD2C}) memcpy(mecha + off, r, sizeof(r));
  };
  // Attack start and restart. Spamming the attack restarts AniFieldAttack while it runs: the
  // function index does not change, but the script position (slot 0 + 0x68) goes back. While
  // Altina is in the attack state (0x66), a smaller position than the last one = new attack.
  // (Calls such as ShowEquip leave the function for a moment: only positions read while in
  // AniFieldAttack are compared, and the record is reset only when the attack state ends.)
  constexpr uint32_t kNone = 0xFFFFFFFF;
  static uint32_t s_attackPc = kNone;
  static bool s_pending = false;
  static float s_blowPos[3] = {};
  auto* alt = static_cast<uint8_t*>(altina);
  auto* slot0 = alt + 0x4B8;
  const uint16_t state = *reinterpret_cast<uint16_t*>(alt + 0x998);
  const uint32_t fn = *reinterpret_cast<uint32_t*>(slot0 + 0x74);
  const uint32_t pc = *reinterpret_cast<uint32_t*>(slot0 + 0x68);
  const bool attacking =
      static_cast<int>(fn) == FunctionIndex(*reinterpret_cast<void**>(slot0 + 0x64), "AniFieldAttack");
  if (state != 0x66) {
    s_attackPc = kNone;
    s_pending = false;
  } else if (attacking) {
    if (s_attackPc == kNone || pc < s_attackPc) s_pending = true;
    s_attackPc = pc;
  }

  if (*flags & 0x80) {
    s_visibleSince = 0;
    placeBehind();
    return;
  }
  const auto* a = reinterpret_cast<const float*>(alt + 0xDC);
  if (s_pending) {
    // Made visible by the attack (or the attack restarted while it was visible): back behind
    // Altina, facing the target, and its own blow in its own animation slot.
    s_pending = false;
    placeBehind();
    memcpy(s_blowPos, a, sizeof(s_blowPos));
    s_visibleSince = GetTickCount() | 1;
    bool ok = game::RunActorAni(mecha, "AniBtlAttack", 0);
    Log("mecha: blow %s", ok ? "played" : "failed");
  } else if (!s_visibleSince) {
    s_visibleSince = GetTickCount() | 1;  // shown without an attack seen: just hidden later
    memcpy(s_blowPos, a, sizeof(s_blowPos));
  } else {
    // Hidden 1.1 s after its blow, or as soon as Altina runs off once the attack is over (it
    // would otherwise stand in her way).
    const float dx = a[0] - s_blowPos[0], dz = a[2] - s_blowPos[2];
    const bool leftIt = state != 0x66 && dx * dx + dz * dz > 2.5f * 2.5f;
    if (leftIt || GetTickCount() - s_visibleSince > 1100) {
      *flags |= 0x80 | 0x20;
      s_visibleSince = 0;
    }
  }
}

bool RewriteFieldAttack(uint8_t* base, uint16_t id) {
  const char* script = FieldAttackScript(id);
  Script live;
  if (!script || !base || !ParseHeader(base, &live) || strcmp(reinterpret_cast<const char*>(base + 0x20), script) != 0)
    return false;
  return AlreadyPatched(live) || Rewrite(live, id, script);
}

// "Lost" only when an unpatched copy of the character's own script is actually seen (a new
// actor at the same address). Slot 0 is empty whenever the character is idle (after an
// attack, for instance): that is no proof of anything, and treating it as lost reloaded the
// battle pack, the effects and the mecha every few seconds (frame drops).
bool FieldAttackReady(void* actor, uint16_t id) {
  if (!FieldAttackScript(id)) return true;
  const uint8_t* base = *reinterpret_cast<const uint8_t**>(static_cast<uint8_t*>(actor) + 0x4B8 + 0x64);
  if (!base || IsBadReadPtr(base, 0x40)) base = static_cast<const uint8_t*>(HolderScript(actor));
  if (!base || IsBadReadPtr(base, 0x40)) return true;  // nothing to look at: unknown, not lost
  const char* expected = FieldAttackScript(id);
  Script live;
  if (!ParseHeader(base, &live) || strcmp(reinterpret_cast<const char*>(base + 0x20), expected) != 0)
    return true;  // not the character's script: unknown, not lost
  return AlreadyPatched(live);
}

bool PrepareFieldAttack(void* actor, uint16_t id) {
  if (!FieldAttackScript(id)) return false;
  auto* slot0 = static_cast<uint8_t*>(actor) + 0x4B8;
  const uint8_t* base = *reinterpret_cast<const uint8_t**>(slot0 + 0x64);
  if (!base || IsBadReadPtr(base, 0x40)) {
    Log("field attack: script of char %u not loaded yet, retrying", id);
    return false;
  }
  Script live;
  const char* expected = FieldAttackScript(id);
  if (!ParseHeader(base, &live) || strcmp(reinterpret_cast<const char*>(base + 0x20), expected) != 0) {
    Log("field attack: script of char %u not recognised, left untouched", id);
    return false;
  }
  if (!AlreadyPatched(live)) {
    bool ok = Rewrite(live, id, expected);
    Log("field attack: script of char %u %s", id, ok ? "rewritten" : "NOT rewritten (data not found)");
    if (!ok) return false;
  }
  // Slot 3: not interrupted by walking / switching / attacking animations (slot 0).
  bool loaded = game::RunActorAni(actor, "Ani_BT1_Load", 3);
  Log("field attack: battle pack and effects for char %u %s (game memory %u MB)", id,
      loaded ? "loaded" : "failed", GameMemoryMB());
  return loaded;
}

}  // namespace anipatch
