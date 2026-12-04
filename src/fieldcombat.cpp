#include "game.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "characters.h"
#include "game_internal.h"
#include "log.h"

// Field attacks the game's own collision misses (docs/FIELD-ATTACKS.md).
namespace game {

using namespace detail;

namespace {
const uint8_t* ReachRecord(uint16_t id) {
  auto* table = *reinterpret_cast<uint8_t**>(Obj() + 0x108318);
  if (!table || !Readable(table + 0x28, 8)) return nullptr;
  const uint32_t n = *reinterpret_cast<uint32_t*>(table + 0x28) & 0x7FFFFFFF;
  const uint8_t* data = *reinterpret_cast<uint8_t**>(table + 0x2C);
  if (!data || n > 512 || !Readable(data, n * 0x28)) return nullptr;
  for (uint32_t i = 0; i < n; ++i)
    if (*reinterpret_cast<const uint16_t*>(data + i * 0x28) == id) return data + i * 0x28;
  return nullptr;
}

// What the game adds when an attack lands (0x538B00, after the state change): a hit spark on
// the monster's side facing the attacker, the stun effect when stunned, a camera shake and
// the pad vibration.
void HitFeedback(uint8_t* m, const float* attacker, int state, bool strong) {
  auto* game = Obj();
  const auto* q = reinterpret_cast<const float*>(m + 0xDC);
  const float radius = *reinterpret_cast<const float*>(m + 0x2AC);
  const float height = *reinterpret_cast<const float*>(m + 0x2A8);
  float dx = attacker[0] - q[0], dz = attacker[2] - q[2];
  const float len = sqrtf(dx * dx + dz * dz);
  if (len > 0.001f) { dx /= len; dz /= len; }
  auto jitter = [] { return (static_cast<float>(rand() % 201) - 100.0f) / 1000.0f; };  // +-0.1
  float pos[3] = {q[0] + dx * radius * 0.5f + jitter(), q[1] + height * 0.5f + jitter(),
                  q[2] + dz * radius * 0.5f + jitter()};
  float scale[3] = {0.3f, 0.3f, 0.3f};

  using Getter = void*(__cdecl*)();
  using PlayEffect = void*(__thiscall*)(void* mgr, void*, void*, float* pos, void*, float* scale, void* effect,
                                        void*, void*, void*, void*, void*, void*, void*);
  using Shake = void(__thiscall*)(void* camera, float, float, float, float, float);
  using Vibrate = void(__thiscall*)(void* game, int kind, int);
  void* effects = reinterpret_cast<Getter>(addr::kEffectManager)();
  void* spark = *reinterpret_cast<void**>(game + 0x1057B8);
  void* stunned = *reinterpret_cast<void**>(game + 0x1057C8);
  if (effects && spark)
    reinterpret_cast<PlayEffect>(addr::kPlayEffect)(effects, nullptr, nullptr, pos, nullptr, scale, spark, nullptr, nullptr,
                                          nullptr, nullptr, nullptr, nullptr, nullptr);
  if (effects && stunned && (state == 6 || state == 8))
    reinterpret_cast<PlayEffect>(addr::kPlayEffect)(effects, nullptr, nullptr, pos, nullptr, nullptr, stunned, nullptr,
                                          nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
  if (void* camera = reinterpret_cast<Getter>(addr::kShakeTarget)()) {
    if (strong) reinterpret_cast<Shake>(addr::kCameraShake)(camera, 0.1f, 0.2f, 0.1f, 0.0f, 0.2f);
    else reinterpret_cast<Shake>(addr::kCameraShake)(camera, 0.05f, 0.05f, 0.05f, 0.0f, 0.1f);
  }
  reinterpret_cast<Vibrate>(addr::kPadVibration)(game, strong ? 3 : 1, 0);
}

// What the game plays when a field attack defeats a monster: its "defeated" effect at full
// size on the monster's body (model matrix at [+0x96C] + 0x10, else its position), and the
// strong camera shake.
void DefeatFeedback(uint8_t* m) {
  auto* game = Obj();
  float pos[3];
  auto* model = *reinterpret_cast<uint8_t**>(m + 0x96C);
  memcpy(pos, model && Readable(model + 0x40, 12) ? model + 0x40 : m + 0xDC, sizeof(pos));
  float scale[3] = {1.0f, 1.0f, 1.0f};
  using Getter = void*(__cdecl*)();
  using PlayEffect = void*(__thiscall*)(void* mgr, void*, void*, float* pos, void*, float* scale, void* effect,
                                        void*, void*, void*, void*, void*, uintptr_t, void*);
  using Shake = void(__thiscall*)(void* camera, float, float, float, float, float);
  void* effects = reinterpret_cast<Getter>(addr::kEffectManager)();
  void* defeated = *reinterpret_cast<void**>(game + 0x1057BC);
  if (effects && defeated)
    reinterpret_cast<PlayEffect>(addr::kPlayEffect)(effects, nullptr, nullptr, pos, nullptr, scale, defeated, nullptr,
                                          nullptr, nullptr, nullptr, nullptr, 0x100, nullptr);
  if (void* camera = reinterpret_cast<Getter>(addr::kShakeTarget)())
    reinterpret_cast<Shake>(addr::kCameraShake)(camera, 0.1f, 0.2f, 0.1f, 0.0f, 0.2f);
}
}  // namespace

bool HitFieldMonster(void* monster, uint16_t attackerId) {
  auto* m = static_cast<uint8_t*>(monster);
  auto* field = static_cast<uint8_t*>(FieldObject());
  const uint8_t* rec = ReachRecord(attackerId);
  if (!m || !field || !rec || !Readable(m, 0xA10)) return false;
  // Still on the map (the pointer may be stale) and a monster symbol the game would test.
  const uint16_t mid = *reinterpret_cast<uint16_t*>(m + kActorCharId);
  if (FindFieldActor(mid) != m || m[0x3C8] != 2) return false;
  const uint32_t flags = *reinterpret_cast<uint32_t*>(m + 0x3D4);
  const uint16_t st = *reinterpret_cast<uint16_t*>(m + 0x998);
  if (!(flags & 4) || (flags & 1)) return false;
  if (st != 6 && (flags & 0xA3)) return false;
  auto* player = *reinterpret_cast<uint8_t**>(field + 0xB34);
  if (!player) return false;
  const auto* p = reinterpret_cast<const float*>(player + 0xDC);
  const auto* q = reinterpret_cast<const float*>(m + 0xDC);
  const float reach = *reinterpret_cast<const float*>(rec + 8);
  const float radius = *reinterpret_cast<const float*>(m + 0x2AC);
  const float dx = q[0] - p[0], dz = q[2] - p[2];
  const float limit = reach + radius + 1.0f;
  if (fabsf(q[1] - p[1]) > 2.0f || dx * dx + dz * dz > limit * limit) return false;

  using Thiscall0 = bool(__thiscall*)(void*);
  using WeakTest = bool(__thiscall*)(void* monster, void* player, int);
  using SetState = void(__thiscall*)(void* actor, int state, int force);
  const bool weak = reinterpret_cast<WeakTest>(addr::kMuchWeaker)(m, player, 0);   // big level gap
  const bool special = reinterpret_cast<Thiscall0>(addr::kSpecialMonster)(m);
  auto* data = *reinterpret_cast<int**>(m + 0xA00);
  const bool boss = data && *data == 2;
  const uint8_t step = field[0x6158] < 2 ? field[0x6158] : 0;
  const uint8_t* chance = rec + 0x10 + 12 * step;

  int state = 0;
  float time = *reinterpret_cast<const float*>(chance + 4);
  const char* what = "";
  if (weak && !special && !boss) {
    if (st == 6 && !(flags & 0x20000000)) {
      // Already stunned and far weaker: defeated on the spot, with its rewards.
      DefeatFeedback(m);
      using Cdecl2 = void(__cdecl*)(void*, int);
      using Remove = void(__thiscall*)(void* actor, int, int);
      using Defeat = void(__thiscall*)(void* field, void* player, void* monster);
      reinterpret_cast<Cdecl2>(addr::kMonsterFlags)(m, 0xA2);
      reinterpret_cast<Remove>(addr::kMonsterDisappears)(m, 0xFF, 0);
      reinterpret_cast<Defeat>(addr::kMonsterRewards)(field, player, m);
      what = "defeated";
    } else if (st != 6) {
      state = 6;
      time = 3.0f;
      what = "stunned (level gap)";
    }
  } else if (st != 6 && st != 8) {
    state = (flags & 0x40000000) ? 0 : 7;
    what = "hit";
    if (!special && !boss) {
      // Hit from behind: the attacker is on the far side of the monster's facing.
      const float yaw = *reinterpret_cast<const float*>(m + 0xF0);
      const float len = sqrtf(dx * dx + dz * dz);
      const float dot = len > 0.001f ? (sinf(yaw) * -dx + cosf(yaw) * -dz) / len : 1.0f;
      if (dot < 0.0f) {
        state = 8;
        time = 1.5f;
        what = "stunned (from behind)";
      } else {
        state = 7;
        const uint8_t kind = chance[8], percent = chance[9];
        if (static_cast<uint32_t>(rand()) % 100 < percent) {
          if (kind == 1) { state = 6; time = 3.0f; what = "stunned (chance)"; }
          else if (kind == 2) { state = 8; time = 1.5f; what = "stunned (chance)"; }
        }
      }
    }
  }
  if (!*what) return false;
  if (state) HitFeedback(m, p, state, state == 6 || state == 8);
  if (state) {
    *reinterpret_cast<uint16_t*>(m + 0x99A) = static_cast<uint16_t>(state);
    reinterpret_cast<SetState>(addr::kSetActorState)(m, state, 1);
    *reinterpret_cast<float*>(m + 0x9A8) = time;
  }
  // The blow's sound (the game plays it from the hit; the stun has its own).
  using PlaySe = void(__thiscall*)(void* game, int id, float volume, float, float, float, int, int, int, int, int);
  reinterpret_cast<PlaySe>(addr::kPlaySound)(Obj(), 0x36CB, 1.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, 0);
  Log("field attack: char %u -> monster %u %s (state %d, %.1f s)", attackerId, mid, what, state, time);
  return true;
}

bool HitFieldObject(uint16_t attackerId) {
  auto* field = static_cast<uint8_t*>(FieldObject());
  const uint8_t* rec = ReachRecord(attackerId);
  if (!field || !rec || !Readable(field + 0xA98, 8)) return false;
  auto* player = *reinterpret_cast<uint8_t**>(field + 0xB34);
  if (!player || !Readable(player, 0x100)) return false;
  const uint32_t n = *reinterpret_cast<uint32_t*>(field + 0xA98) & 0x7FFFFFFF;
  auto** objs = *reinterpret_cast<uint8_t***>(field + 0xA9C);
  if (!n || n > 0x400 || !Readable(objs, n * sizeof(void*))) return false;

  using Radius = float(__thiscall*)(void* obj);
  using InSight = bool(__thiscall*)(void* field, void* from, void* to);
  using Break = void(__thiscall*)(void* field, void* obj, int bonus, float x, float y, float z, float w);
  using Name = const char*(__thiscall*)(void* obj);

  const auto* p = reinterpret_cast<const float*>(player + 0xDC);
  const float yaw = *reinterpret_cast<const float*>(player + 0xF0);
  const float fx = sinf(yaw), fz = cosf(yaw);  // facing
  const float reach = *reinterpret_cast<const float*>(rec + 8);
  uint8_t* best = nullptr;
  float bestD2 = 0.0f, bestRadius = 0.0f;
  for (uint32_t i = 0; i < n; ++i) {
    uint8_t* o = objs[i];
    if (!o || !Readable(o, 0x2D0)) continue;
    const uint32_t flags = *reinterpret_cast<uint32_t*>(o + 0x2B4);
    const uint16_t kind = *reinterpret_cast<uint16_t*>(o + 0x2C4);
    if (*reinterpret_cast<int*>(o + 0x110) != 2 || !(flags & 1) || !(flags & 0x800) || (flags & 0x1000))
      continue;
    if (kind == 5 || kind == 6) continue;  // special shapes, tested differently by the game
    const auto* q = reinterpret_cast<const float*>(o + 0xDC);
    const float dx = q[0] - p[0], dz = q[2] - p[2];
    const float d2 = dx * dx + dz * dz;
    const float radius = reinterpret_cast<Radius>(addr::kObjectRadius)(o);
    const float limit = reach + radius + 0.5f;
    if (fabsf(q[1] - p[1]) > 1.5f || d2 > limit * limit) continue;
    if (d2 > 0.25f && dx * fx + dz * fz < 0.0f) continue;  // behind the player
    if (best && d2 >= bestD2) continue;
    if (!reinterpret_cast<InSight>(addr::kLineOfSight)(field, player, o)) continue;
    best = o;
    bestD2 = d2;
    bestRadius = radius;
  }
  if (!best) return false;

  // Bonus from the object's material (last letter of its name after '_') and the attacker's
  // weapon attribute bytes (reach record + 2), as the game computes it.
  int bonus = 0;
  void** vtable = *reinterpret_cast<void***>(best);
  const char* name = Readable(vtable, 0x20) ? reinterpret_cast<Name>(vtable[7])(best) : nullptr;
  const size_t len = name && Readable(name, 1) ? strlen(name) : 0;
  int material = 5;
  if (len > 2 && name[len - 2] == '_') {
    switch (name[len - 1]) {
      case 'Z': material = 0; break;
      case 'T': material = 1; break;
      case 'S': material = 2; break;
      case 'G': material = 3; break;
    }
  }
  if (material < 4) {
    const uint8_t v = rec[2 + material];
    bonus = v == 10 ? 0x14 : v == 15 ? 0x23 : v == 25 ? 0x64 : 0;
  }
  // Hit point: on the object's side facing the player.
  const auto* q = reinterpret_cast<const float*>(best + 0xDC);
  float dx = p[0] - q[0], dz = p[2] - q[2];
  const float len2 = sqrtf(dx * dx + dz * dz);
  if (len2 > 0.001f) { dx /= len2; dz /= len2; }
  reinterpret_cast<Break>(addr::kBreakObject)(field, best, bonus, q[0] + dx * bestRadius * 0.5f, q[1],
                                    q[2] + dz * bestRadius * 0.5f, 0.0f);
  Log("field attack: char %u broke object %s (bonus %d)", attackerId, name && len ? name : "?", bonus);
  return true;
}

}  // namespace game
