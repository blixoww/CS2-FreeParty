#include "core.h"

#include <algorithm>
#include <mutex>

#include "characters.h"
#include "anipatch.h"
#include "hook.h"
#include "log.h"
#include "ui.h"

namespace {

// Cost of the mod's own work on the game's thread (Tick), shown in the heartbeat line.
LARGE_INTEGER g_qpf = {};
double g_tickTotalUs = 0.0, g_tickMaxUs = 0.0;
unsigned g_tickCount = 0;

void TimedTick();

constexpr UINT WM_APP_CORE = WM_APP + 0x50;  // posted to the game window: run Tick() now
constexpr UINT_PTR kTimerId = 0xC52F;
constexpr UINT kTickMs = 100;

enum class Pending { None, ApplyMine, RestoreGame, Repair };

std::mutex g_mu;  // guards everything below
Config g_cfg;
Snapshot g_snap;
Pending g_pending = Pending::None;
HWND g_ui = nullptr;
std::wstring g_markerPath;  // exists while the game runs; left behind by a crash
// A fatal exception was seen: the process may still end through ExitProcess (so DllMain's
// detach runs), and the crash marker must then stay for the safe mode of the next launch.
volatile LONG g_fatalSeen = 0;

// Main-thread only.
HWND g_gameWnd = nullptr;
WNDPROC g_origProc = nullptr;
bool g_unicodeWnd = false;
game::Party g_lastSeen;     // party seen at the previous tick
game::Party g_lastWritten;  // party the mod wrote last
game::Party g_gameReserve;  // reserve that came with the story's party

bool SameSet(game::Party a, game::Party b) {
  std::sort(a.begin(), a.end());
  std::sort(b.begin(), b.end());
  return a == b;
}

void NotifyUi() {
  if (g_ui) PostMessageW(g_ui, WM_APP_REFRESH, 0, 0);
}

// --- writes (main thread, g_mu held) ---------------------------------------------------

game::Party BuildTeam() { return game::Sanitize(g_cfg.team); }

// New 3D models stream their textures for a few seconds: opening the formation menu right
// away shows them invisible / white. The window says so until it is done.
DWORD g_modelsReadyAt = 0;
void MarkModelsLoading() {
  g_modelsReadyAt = GetTickCount() + 3000;
  g_snap.modelsLoading = true;
}

// After the player applied a formation: free the actors nobody needs any more (formation
// changed many times in one zone = no pile-up of models).
void ReleaseUnneeded() {
  if (g_cfg.preloadAll) return;
  game::Party keep = game::ReadParty();
  for (auto id : g_snap.gameParty) keep.push_back(id);
  for (auto id : g_cfg.team) keep.push_back(id);
  hook::ReleaseActorsExcept(keep);
}

void WriteMine() {
  game::Party team = BuildTeam();
  if (team.empty()) return;
  for (auto id : team) {
    const CharInfo* c = FindChar(id);
    if (g_cfg.giveStarterKit) {
      const game::Kit kit = KitFor(g_cfg, id);
      game::GiveKitIfUnequipped(id, kit);
      game::GiveMasterQuartzIfNone(id, kit.masterQuartz);
      game::GiveWeaponIfNone(id, kit.weapon);
      if (c && (c->group == kGroupExperimental || c->group == kGroupEnemy))
        game::UnlockCraftsByLevel(id, c->crafts, 8);  // by level, as they are never taught
      else if (c)
        game::GiveCraftsIfNone(id, c->crafts, 8);
      for (const auto& b : kStarterQuartz)
        if (b.id == id) game::GiveQuartzIfNone(id, b.quartz, 8, b.story);
    }
    if (c) game::FixAttackRangeIfZero(id, c->range, c->area);
    game::RebuildArts(id);  // arts of quartz put in by the mod (or by an earlier version)
    // Characters the game never makes playable: brought up to Rean when below his level.
    // Decided from the loaded save itself (an older save puts them back at their low level).
    if (g_cfg.copyReanStats && c && (c->group == kGroupExperimental || c->group == kGroupEnemy))
      game::CopyStatsFromRean(id);
  }
  game::WriteParty(team, game::ReserveOf(team), false);
  g_lastWritten = game::ReadParty();
  g_lastSeen = g_lastWritten;
  g_snap.mineActive = true;
  hook::RefreshFieldActors();  // new members get their 3D actor now, no zone change needed
  hook::EnsureLeaderInParty(g_lastWritten);
  ReleaseUnneeded();
  MarkModelsLoading();
  Log("wrote player party: %ls | reserve: %ls", TeamToString(g_lastWritten).c_str(),
      TeamToString(game::ReadReserve()).c_str());
}

bool WriteGame() {
  if (g_snap.gameParty.empty()) return false;
  game::WriteParty(g_snap.gameParty, g_gameReserve, true);
  g_lastWritten = game::ReadParty();
  g_lastSeen = g_lastWritten;
  g_snap.mineActive = false;
  hook::RefreshFieldActors();
  hook::EnsureLeaderInParty(g_lastWritten);
  ReleaseUnneeded();
  MarkModelsLoading();
  Log("restored game party: %ls | reserve: %ls", IdsToString(g_snap.gameParty).c_str(),
      IdsToString(g_gameReserve).c_str());
  return true;
}

void RememberGameParty(const game::Party& party, const game::Party& reserve) {
  g_snap.gameParty = party;
  g_gameReserve = reserve;
  g_cfg.lastGameParty = party;
  g_cfg.lastGameReserve = reserve;
  ConfigSaveGameParty(party, reserve);
}

// --- main-thread tick -------------------------------------------------------------------

void Tick() {
  std::lock_guard<std::mutex> lock(g_mu);
  if (!g_snap.versionOk || !game::Ready()) return;

  // Characters kept loaded on every map: the story's party (its scenes need them), the
  // player's formation (field switch) and, as an option, everyone playable. Read by the actor hook, on this same thread.
  {
    game::Party preload;
    if (g_cfg.preloadAll)
      for (const auto& c : kChars) preload.push_back(c.id);
    for (auto id : g_snap.gameParty) preload.push_back(id);
    for (auto id : g_cfg.team) preload.push_back(id);
    hook::SetPreload(preload);
  }

  // Characters the game has no battle status for (bosses): link them to a record, once the
  // tables are loaded, and again if the game rebuilds them (checked every 2 s).
  {
    static DWORD s_nextStatus = 0;
    if (static_cast<LONG>(GetTickCount() - s_nextStatus) >= 0) {
      s_nextStatus = GetTickCount() + 2000;
      for (const auto& c : kChars) {
        if (c.battleStatus && c.dataDonor != 0xFFFF) game::EnsureBattleStatus(c.id, c.dataDonor, c.battleStatus);
        if (c.dataDonor != 0xFFFF) game::EnsurePartyData(c.id, c.dataDonor);
      }
      game::EnsureEnemyCrafts();
      // Crafts that a level-up just reached (characters the story never teaches).
      if (g_cfg.giveStarterKit)
        for (auto id : game::ReadParty())
          if (const CharInfo* c = FindChar(id))
            if (c->group == kGroupExperimental || c->group == kGroupEnemy) game::UnlockCraftsByLevel(id, c->crafts, 8);
      game::EnsureEnemyWeapons();
      game::EnsureModelFixes();
    }
  }

  const game::Party cur = game::ReadParty();
  g_snap.altMode = game::AltPartyActive();
  g_snap.inGame = !cur.empty();
  bool changed = false;

  if (cur != g_lastSeen) {
    changed = true;
    if (!g_lastWritten.empty() && cur != g_lastWritten && g_snap.mineActive &&
        SameSet(cur, g_lastWritten)) {
      // Same members, new order: the player used the formation menu. Keep that order for
      // the player's own picks.
      g_lastWritten = cur;
      game::Party picks;
      for (auto id : cur)
        if (std::find(g_cfg.team.begin(), g_cfg.team.end(), id) != g_cfg.team.end()) picks.push_back(id);
      g_cfg.team = picks;
      ConfigSaveGeneral(g_cfg);
      Log("formation reordered in game: %ls", TeamToString(cur).c_str());
    } else if (cur != g_lastWritten && g_snap.inGame && !g_cfg.team.empty() &&
               SameSet(cur, BuildTeam()) && game::Consistent(cur, game::ReadReserve())) {
      // A save made with the player's formation was loaded: it is still "mine", and the
      // story party remembered earlier must not be overwritten by it.
      g_lastWritten = cur;
      g_snap.mineActive = true;
      Log("loaded party is the player's formation: %ls", TeamToString(cur).c_str());
    } else if (cur != g_lastWritten) {
      // The game (script, loaded save, title screen...) set a new party.
      g_snap.mineActive = false;
      if (g_snap.inGame) RememberGameParty(cur, game::ReadReserve());
      Log("game set party: %ls", IdsToString(cur).c_str());
      if (g_snap.priorityMine && !g_snap.safeMode && g_snap.inGame && !g_snap.altMode &&
          !g_cfg.team.empty()) {
        WriteMine();
        g_snap.message = Tr(L"The story changed the party: your formation was put back.", L"L'histoire a changé l'équipe : ta formation a été remise.");
      } else if (g_snap.inGame) {
        g_snap.message = Tr(L"The story changed the party.", L"L'histoire a changé l'équipe.");
      }
    }
    g_lastSeen = game::ReadParty();
  }

  // Safety net: while our party is in place, it must stay consistent (reserve included).
  if (g_snap.mineActive && !g_snap.altMode) {
    game::Party p = game::ReadParty(), r = game::ReadReserve();
    if (!game::Consistent(p, r)) {
      Log("inconsistent party detected (party=%ls reserve=%ls): fixing", IdsToString(p).c_str(),
          IdsToString(r).c_str());
      WriteMine();
      g_snap.message = Tr(L"Inconsistent party detected and repaired automatically.", L"Équipe incohérente détectée et réparée automatiquement.");
      changed = true;
    }
  }

  Pending todo = g_pending;
  g_pending = Pending::None;
  if (todo != Pending::None) {
    changed = true;
    if (!g_snap.inGame) {
      g_snap.message = Tr(L"Load a save first.", L"Charge une partie d'abord.");
    } else if (g_snap.altMode) {
      g_snap.message = Tr(L"Special story mode active: the party cannot be changed right now.", L"Mode spécial de l'histoire actif : modification impossible pour l'instant.");
    } else if (todo == Pending::ApplyMine) {
      if (BuildTeam().empty()) {
        g_snap.message = Tr(L"Tick at least one character.", L"Coche au moins un personnage.");
      } else {
        WriteMine();
        g_snap.message = Tr(L"Your formation is applied.", L"Ta formation est appliquée.");
      }
    } else if (todo == Pending::RestoreGame) {
      if (!g_snap.mineActive)
        g_snap.message = Tr(L"This already is the game's formation.", L"C'est déjà la formation prévue par le jeu.");
      else if (WriteGame())
        g_snap.message = Tr(L"The game's formation is back.", L"Formation prévue par le jeu remise.");
      else
        g_snap.message = Tr(L"No game formation known yet.", L"Aucune formation du jeu connue pour l'instant.");
    } else if (todo == Pending::Repair) {
      if (WriteGame()) {
        g_snap.message = Tr(L"Repaired: story formation back, priority to the game.", L"Réparé : formation de l'histoire remise, priorité au jeu.");
      } else {
        // No story party known: at least make the current one consistent.
        game::Party p = game::Sanitize(game::ReadParty());
        if (p.empty()) p = {0};  // Rean alone is always valid
        game::WriteParty(p, game::ReserveOf(p), false);
        g_lastWritten = g_lastSeen = game::ReadParty();
        hook::RefreshFieldActors();
        g_snap.mineActive = false;
        g_snap.message = Tr(L"Repaired: current party put in order, priority to the game.", L"Réparé : équipe actuelle remise en ordre, priorité au jeu.");
      }
      g_snap.safeMode = false;
    }
  }

  // Leaders without field animations (Altina, Clotilde): load their battle animation pack
  // once per actor, so their field attack has something to play.
  if (g_snap.inGame) {
    static void* s_doneFor = nullptr;   // actor already prepared
    static void* s_lastActor = nullptr;
    static DWORD s_nextTry = 0;
    static DWORD s_nextCheck = 0;
    void* actor = nullptr;
    uint16_t id = game::ControlledCharId(&actor);
    if (actor != s_lastActor) {
      s_lastActor = actor;
      s_doneFor = nullptr;  // prepared again each time it is taken (packages can be unloaded)
      if (actor) Log("controlled character is now %u", id);
    }
    // A battle unloads what was loaded for the field attack (Clotilde's first attack after a
    // battle only played the animation): prepared again half a second after it ends.
    static bool s_wasInBattle = false;
    const bool inBattle = game::InBattle();
    if (s_wasInBattle && !inBattle) {
      s_doneFor = nullptr;
      s_nextTry = GetTickCount() + 500;
      Log("battle over: field attack of char %u to be prepared again", id);
    }
    s_wasInBattle = inBattle;
    const CharInfo* c = id != 0xFFFF && !inBattle ? FindChar(id) : nullptr;
    // The engine can free an actor and reuse its address (map change): the address alone does
    // not prove the preparation is still there, so the script is checked once a second.
    if (actor && actor == s_doneFor && static_cast<LONG>(GetTickCount() - s_nextCheck) >= 0) {
      s_nextCheck = GetTickCount() + 1000;
      if (!anipatch::FieldAttackReady(actor, id)) {
        Log("field attack: char %u lost its preparation (new actor?), preparing again", id);
        s_doneFor = nullptr;
      }
    }
    // Retried (once a second) until it works: the script may not be ready yet.
    if (c && c->battleAnimsOnField && actor && actor != s_doneFor &&
        static_cast<LONG>(GetTickCount() - s_nextTry) >= 0) {
      if (anipatch::PrepareFieldAttack(actor, id)) s_doneFor = actor;
      else s_nextTry = GetTickCount() + 1000;
    }
    if (id == 22 && actor == s_doneFor) anipatch::TickMecha(actor);
    else anipatch::HideMechaIfShown();

    // Field-attack reach, and what each field attack actually targeted (diagnostic).
    static uint16_t s_reachFor = 0xFFFF;
    if (actor && id != s_reachFor) {
      float reach = game::EnsureFieldAttackReach(id);
      if (reach >= 0.0f) {
        s_reachFor = id;
        Log("field attack: reach of char %u = %.2f", id, reach);
      }
    }
    // Altina's and Crow's attack effects (battle effects) have no field collision: the
    // game picks a target but nothing ever hits it. Stun it ourselves when the blow lands.
    static uint16_t s_lastState = 0;
    static void* s_pendingTarget = nullptr;
    static uint16_t s_pendingBy = 0xFFFF;
    static DWORD s_hitAt = 0;
    static bool s_pendingObject = false;  // crates: no target is picked for them
    if (actor) {
      uint16_t state = *reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(actor) + 0x998);
      if (state == 0x66 && s_lastState != 0x66) {
        auto* field = static_cast<uint8_t*>(game::FieldObject());
        auto* target = field ? *reinterpret_cast<uint8_t**>(field + 0x615C) : nullptr;
        if (id == 22 || id == 23 || id == 27 || id == 29) {
          s_pendingTarget = target;
          s_pendingObject = true;
          s_pendingBy = id;
          s_hitAt = GetTickCount() + 450;
        }
      }
      s_lastState = state;
    }
    if ((s_pendingTarget || s_pendingObject) && static_cast<LONG>(GetTickCount() - s_hitAt) >= 0) {
      if (id == s_pendingBy) {
        if (s_pendingTarget) game::HitFieldMonster(s_pendingTarget, s_pendingBy);
        game::HitFieldObject(s_pendingBy);
      }
      s_pendingTarget = nullptr;
      s_pendingObject = false;
    }
  }

  // Heartbeat: proves in the log that this loop keeps running.
  {
    static DWORD s_nextBeat = 0;
    static unsigned s_ticks = 0;
    ++s_ticks;
    if (static_cast<LONG>(GetTickCount() - s_nextBeat) >= 0) {
      s_nextBeat = GetTickCount() + 60000;
      Log("alive: %u ticks, party %ls | mod work: %.0f us avg, %.0f us max per tick | party actors on the map: %d",
          s_ticks, IdsToString(game::ReadParty()).c_str(), g_tickCount ? g_tickTotalUs / g_tickCount : 0.0,
          g_tickMaxUs, game::PartyActorCount());
      g_tickTotalUs = g_tickMaxUs = 0.0;
      g_tickCount = 0;
    }
  }

  // Scenes: the controlled character stays visible during a map event. If it is not one of
  // the characters the story expects, control goes to the story's leader for the scene and
  // comes back afterwards (not during a battle).
  {
    static bool s_inEvent = false;
    static uint16_t s_savedLeader = 0xFFFF;
    const bool ev = g_snap.inGame && game::EventRunning();
    if (ev && !s_inEvent) {
      const uint16_t leader = game::FieldLeader();
      const auto& story = g_snap.gameParty;
      std::string name = game::EventName();
      std::string lower = name;
      for (auto& ch : lower) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
      // Interactions, not cut-scenes: chests (tbox*), items on the ground (LP_dropItem), boxes
      // (LP_mbox00_Get, LP_kbox00_Get)... all "LP_" events. Switching the controlled character
      // in the middle breaks them (chest not opening, item picked up again and again).
      // Same for the controlled character's own actions run as events (AniClimbDown on a ladder:
      // switching in the middle froze the game).
      const bool small = lower.rfind("lp_", 0) == 0 || lower.rfind("_lp_", 0) == 0 ||
                         lower.rfind("ani", 0) == 0 || lower.find("climb") != std::string::npos ||
                         lower.find("tbox") != std::string::npos || lower.find("chest") != std::string::npos ||
                         lower.find("treasure") != std::string::npos || lower.find("dropitem") != std::string::npos;
      Log("event: %s%s", name.c_str(), small ? " (interaction, control kept)" : "");
      if (!small && !story.empty() && leader != 0xFFFF &&
          std::find(story.begin(), story.end(), leader) == story.end() && hook::ChangeLeader(story[0])) {
        s_savedLeader = leader;
        Log("scene: control goes from %u to the story's leader %u", leader, story[0]);
      }
    } else if (!ev && s_inEvent) {
      if (s_savedLeader != 0xFFFF && !game::InBattle()) {
        const game::Party now = game::ReadParty();
        if (std::find(now.begin(), now.end(), s_savedLeader) != now.end() && hook::ChangeLeader(s_savedLeader))
          Log("scene over: control back to %u", s_savedLeader);
        s_savedLeader = 0xFFFF;
      }
    }
    if (ev != s_inEvent && !(!ev && s_savedLeader != 0xFFFF)) s_inEvent = ev;
  }

  // On horseback the controlled actor is the horse (id 64, 65...) and the leader is the rider.
  // McBurn, Duvalie, Crow, Altina and Clotilde have no riding animation: after a scene or a
  // battle the game put them back in the saddle with nothing to play (broken rider). The reins
  // go to the first active member who can ride, as when the player switches by hand.
  if (g_snap.inGame && !game::InBattle() && !game::EventRunning()) {
    static DWORD s_nextHorse = 0;
    static uint16_t s_triedFrom = 0xFFFF;
    if (static_cast<LONG>(GetTickCount() - s_nextHorse) >= 0) {
      s_nextHorse = GetTickCount() + 500;
      const uint16_t mount = game::ControlledCharId(nullptr), rider = game::FieldLeader();
      void* riderActor = rider < 48 ? game::FindFieldActor(rider) : nullptr;
      if (mount != 0xFFFF && mount >= 48 && riderActor && !anipatch::CanRideHorse(riderActor)) {
        if (s_triedFrom != rider) {
          s_triedFrom = rider;
          const game::Party party = game::ReadParty();
          for (size_t i = 0; i < party.size() && i < 4; ++i) {
            void* a = party[i] != rider ? game::FindFieldActor(party[i]) : nullptr;
            if (a && anipatch::CanRideHorse(a) && hook::ChangeLeader(party[i])) {
              Log("horse: %u cannot ride (no riding animation), reins to %u", rider, party[i]);
              break;
            }
          }
        }
      } else {
        s_triedFrom = 0xFFFF;
      }
    }
  }

  if (g_snap.modelsLoading && static_cast<LONG>(GetTickCount() - g_modelsReadyAt) >= 0) {
    g_snap.modelsLoading = false;
    changed = true;
  }

  g_snap.current = game::ReadParty();
  g_snap.team = g_cfg.team;
  // Field check: keep the last answer while there is no field (battle, menus, loading).
  int missing = g_snap.inGame ? game::MissingFieldActors(g_snap.current) : 0;
  bool stale = missing < 0 ? g_snap.fieldStale : missing > 0;
  if (stale != g_snap.fieldStale) {
    g_snap.fieldStale = stale;
    changed = true;
  }
  if (changed) NotifyUi();
}

void TimedTick() {
  if (!g_qpf.QuadPart) QueryPerformanceFrequency(&g_qpf);
  LARGE_INTEGER a, b;
  QueryPerformanceCounter(&a);
  Tick();
  QueryPerformanceCounter(&b);
  const double us = static_cast<double>(b.QuadPart - a.QuadPart) * 1e6 / static_cast<double>(g_qpf.QuadPart);
  g_tickTotalUs += us;
  if (us > g_tickMaxUs) g_tickMaxUs = us;
  ++g_tickCount;
}

LRESULT CALLBACK GameWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_APP_CORE) {
    if (wp == 1) SetTimer(hwnd, kTimerId, kTickMs, nullptr);
    TimedTick();
    return 0;
  }
  if (msg == WM_TIMER && wp == kTimerId) {
    TimedTick();
    return 0;
  }
  return g_unicodeWnd ? CallWindowProcW(g_origProc, hwnd, msg, wp, lp)
                      : CallWindowProcA(g_origProc, hwnd, msg, wp, lp);
}

// --- crash diagnostics --------------------------------------------------------------------

LONG CALLBACK CrashLogger(EXCEPTION_POINTERS* ep) {
  static LONG logged = 0;
  DWORD code = ep->ExceptionRecord->ExceptionCode;
  bool fatal = code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_ILLEGAL_INSTRUCTION ||
               code == EXCEPTION_STACK_OVERFLOW || code == EXCEPTION_INT_DIVIDE_BY_ZERO ||
               code == 0xC0000374 /* heap corruption */;
  if (fatal) InterlockedExchange(&g_fatalSeen, 1);
  if (fatal && InterlockedIncrement(&logged) <= 5) {
    // Only reads plain fields: safe enough inside an exception handler.
    Log("EXCEPTION 0x%08lX at %p (mod party active=%d, party=%ls)", code,
        ep->ExceptionRecord->ExceptionAddress, g_snap.mineActive ? 1 : 0,
        IdsToString(g_lastSeen).c_str());
    const CONTEXT* c = ep->ContextRecord;
    Log("  eax=%08lX ebx=%08lX ecx=%08lX edx=%08lX esi=%08lX edi=%08lX ebp=%08lX esp=%08lX",
        c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    // Return addresses on the stack (callers), for locating the crash.
    const auto* sp = reinterpret_cast<const uint32_t*>(c->Esp);
    char line[256];
    int len = 0, shown = 0;
    for (int i = 0; i < 64 && shown < 10; ++i) {
      uint32_t v = 0;
      SIZE_T got = 0;
      if (!ReadProcessMemory(GetCurrentProcess(), sp + i, &v, 4, &got)) break;
      if (v >= 0x401000 && v < 0x900000) {
        len += wsprintfA(line + len, " %08lX", static_cast<unsigned long>(v));
        ++shown;
      }
    }
    line[len] = 0;
    Log("  stack:%s", line);
  }
  return EXCEPTION_CONTINUE_SEARCH;  // never swallow: the game's own crash reporter runs
}

// --- boot -----------------------------------------------------------------------------------

struct FindCtx {
  DWORD pid;
  HWND found;
};

BOOL CALLBACK FindGameWindow(HWND hwnd, LPARAM lp) {
  auto* ctx = reinterpret_cast<FindCtx*>(lp);
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  if (pid != ctx->pid || !IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
  if (IsUiWindow(hwnd)) return TRUE;
  RECT r;
  GetClientRect(hwnd, &r);
  if (r.right - r.left < 320) return TRUE;  // splash / helper windows
  ctx->found = hwnd;
  return FALSE;
}

void Hook(HWND hwnd) {
  g_gameWnd = hwnd;
  g_unicodeWnd = IsWindowUnicode(hwnd);
  g_origProc = reinterpret_cast<WNDPROC>(
      g_unicodeWnd ? SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(GameWndProc))
                   : SetWindowLongPtrA(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(GameWndProc)));
  PostMessageW(hwnd, WM_APP_CORE, 1, 0);  // starts the timer from the game thread
  Log("hooked game window %p (unicode=%d)", hwnd, g_unicodeWnd);
}

DWORD WINAPI BootThread(LPVOID) {
  std::string why;
  bool ok = game::CheckVersion(&why);
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_snap.versionOk = ok;
    if (!ok) g_snap.message = Tr(L"Unknown game version: the mod is turned off.", L"Version du jeu non reconnue : le mod est désactivé.");
  }
  if (ok) {
    Log("game version OK");
    bool hooked = hook::InstallPartyActorHook();
    hook::InstallScriptLoadHook();
    if (g_cfg.gameDebugLog) hook::InstallGameDebugLog();
    std::lock_guard<std::mutex> lock(g_mu);
    g_snap.actorHook = hooked;
  }
  if (!ok)
    Log("game version NOT recognised (%s): mod disabled", why.c_str());
  UiStart(g_cfg.hotkey);
  if (!ok) return 0;

  // Find the game window, and find it again if the game recreates it (display mode change).
  for (;;) {
    if (!g_gameWnd || !IsWindow(g_gameWnd)) {
      FindCtx ctx{GetCurrentProcessId(), nullptr};
      EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&ctx));
      if (ctx.found) Hook(ctx.found);
    }
    Sleep(1000);
  }
}

void Kick() {
  if (g_gameWnd) PostMessageW(g_gameWnd, WM_APP_CORE, 0, 0);
}

}  // namespace

void CoreStart(HMODULE, const std::wstring& iniPath) {
  ConfigSetPath(iniPath);
  g_cfg = ConfigLoad();
  SetLang(LangFromCode(g_cfg.language));
  if (!g_cfg.enabled) {
    Log("Enabled=0 in the .ini: mod off");
    return;
  }
  AddVectoredExceptionHandler(0, CrashLogger);

  // Crash marker: present at startup means the previous session did not end normally.
  g_markerPath = iniPath.substr(0, iniPath.find_last_of(L'\\') + 1) + L"CS2FreeParty.running";
  bool crashed = GetFileAttributesW(g_markerPath.c_str()) != INVALID_FILE_ATTRIBUTES;
  HANDLE h = CreateFileW(g_markerPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);

  g_snap.priorityMine = g_cfg.priorityMine;
  g_snap.team = g_cfg.team;
  g_snap.gameParty = g_cfg.lastGameParty;
  g_gameReserve = g_cfg.lastGameReserve;
  g_snap.message = Tr(L"Ready.", L"Prêt.");
  if (crashed) {
    g_snap.safeMode = true;
    g_snap.priorityMine = false;  // nothing is applied automatically until the player says so
    g_snap.message =
Tr(L"The game did not close normally last time: safe mode (priority to the game). "
           L"Use \"Repair\" if the party looks wrong.",
           L"Le jeu ne s'est pas fermé normalement la dernière fois : mode sûr (priorité au jeu). "
           L"Utilise « Réparer » si l'équipe semble anormale.");
    Log("previous session did not exit cleanly: safe mode");
  }
  Log("config: hotkey=%ls priority=%s team=%ls presets=%u", HotkeyName(g_cfg.hotkey).c_str(),
      g_cfg.priorityMine ? "mine" : "game", TeamToString(g_cfg.team).c_str(),
      static_cast<unsigned>(g_cfg.presets.size()));
  CloseHandle(CreateThread(nullptr, 0, BootThread, nullptr, 0, nullptr));
}

void CoreShutdown() {
  if (g_fatalSeen) {
    Log("exit after a crash: crash marker kept (safe mode next time)");
    return;
  }
  if (!g_markerPath.empty()) DeleteFileW(g_markerPath.c_str());
  Log("clean exit");
}

Snapshot CoreSnapshot() {
  std::lock_guard<std::mutex> lock(g_mu);
  return g_snap;
}

Config CoreConfig() {
  std::lock_guard<std::mutex> lock(g_mu);
  return g_cfg;
}

void CoreSetTeam(const game::Party& team) {
  std::lock_guard<std::mutex> lock(g_mu);
  g_cfg.team = team;
  g_snap.team = team;
  ConfigSaveGeneral(g_cfg);
}

void CoreSetPriority(bool mine) {
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_cfg.priorityMine = mine;
    g_snap.priorityMine = mine;
    if (mine) g_snap.safeMode = false;  // explicit choice of the player
    ConfigSaveGeneral(g_cfg);
    g_pending = mine ? Pending::ApplyMine : Pending::RestoreGame;
  }
  Kick();
}

void CoreApplyMine() {
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_pending = Pending::ApplyMine;
  }
  Kick();
}

void CoreRestoreGame() {
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_pending = Pending::RestoreGame;
    // Going back to the game's party while "my formation" has priority would be undone at
    // the next story change, so priority goes back to the game as well.
    g_cfg.priorityMine = false;
    g_snap.priorityMine = false;
    ConfigSaveGeneral(g_cfg);
  }
  Kick();
}

void CoreRepair() {
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_pending = Pending::Repair;
    g_cfg.priorityMine = false;
    g_snap.priorityMine = false;
    ConfigSaveGeneral(g_cfg);
  }
  Kick();
}

void CoreSetHideAfterApply(bool on) {
  std::lock_guard<std::mutex> lock(g_mu);
  g_cfg.hideAfterApply = on;
  ConfigSaveGeneral(g_cfg);
}

void CoreSetLanguage(Lang lang) {
  std::lock_guard<std::mutex> lock(g_mu);
  SetLang(lang);
  g_cfg.language = LangCode(lang);
  ConfigSaveGeneral(g_cfg);
}

HWND CoreGameWindow() { return g_gameWnd; }

void CoreSetUiWindow(HWND ui) {
  std::lock_guard<std::mutex> lock(g_mu);
  g_ui = ui;
}

void CoreSavePreset(const std::wstring& name, const game::Party& team) {
  std::lock_guard<std::mutex> lock(g_mu);
  g_cfg.presets[name] = team;
  ConfigSavePreset(name, team);
}

void CoreDeletePreset(const std::wstring& name) {
  std::lock_guard<std::mutex> lock(g_mu);
  g_cfg.presets.erase(name);
  ConfigDeletePreset(name);
}
