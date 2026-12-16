// ============================================================================
// SEATS  -  sit on benches, walls, ledges and more, ScriptHookV .asi for GTA V
//
// A native C++ re-creation of the behaviour described on the "Seats" page by GTAxPRO
// (gta5-mods.com/scripts/seats). That mod is closed source and its hand-tuned seat list is not
// public, so none of its code or data is used here: this version gets its seats and its
// sit-down -> idle -> stand-up animation sequence from the GAME'S OWN sitting scenario points
// (the ones ambient peds use on benches, ledges, walls, steps and chairs).
//
//   F  (INPUT_ENTER: F on keyboard, Y / Triangle on a pad)
//        near a seat      -> walk to it, sit down, idle
//        while sitting    -> stand up
//   B  (INPUT_SPECIAL_ABILITY_SECONDARY: B on keyboard)  -> show / hide the seat blips
//
//   * Blips (small dots on the minimap) mark bench props within 150 m.
//   * F is ignored when a vehicle is within 4 m, so you can still get into cars.
//   * While seated you can look around freely; movement is locked until you stand.
//   * You stand up automatically if you are hurt, ragdolled, die, enter a cutscene or switch character.
//
// There is no .ini; the keys and options are the constants in namespace Cfg below.
// Nothing is written to disk unless Cfg::kDebug is turned on.
//
// Honest limits (nothing here could be run in the game while writing it): whether the game offers a
// sitting scenario at a given spot, and exactly how the animation lines up, is decided by the game's
// own data and cannot be verified from outside. Benches are found by prop model name; names that do
// not exist in your game are simply never matched.
// ============================================================================
#define NOMINMAX
#include "script.h"
#include "main.h"
#include "natives.h"
#include "nativeCaller.h"
#include "types.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

// ============================================================================
// SETTINGS (compile-time on purpose: no .ini file)
// ============================================================================
namespace Cfg {
    static const int   kSitControl         = 23;      // INPUT_ENTER   (F / Y)
    static const int   kBlipControl        = 29;      // INPUT_SPECIAL_ABILITY_SECONDARY (B)
    static const bool  kBlipsOnAtStart     = true;
    static const float kBlipRadius         = 150.0f;  // seat blips within this distance
    static const int   kMaxBlips           = 48;
    static const float kBenchReach         = 1.9f;    // how near a bench prop counts as "a seat is here"
    static const float kSeatReach          = 1.6f;    // how near a sitting scenario point counts
    static const float kUseRadius          = 2.0f;    // radius handed to the game when asking for the nearest seat
    static const float kVehicleBlock       = 4.0f;    // a vehicle this close means F is left for getting in
    static const DWORD kApproachTimeoutMs  = 7000;    // give up if the game never starts the sit scenario
    static const DWORD kStandAnimMs        = 1500;    // controls stay locked this long while standing up
    static const bool  kDebug              = false;   // true: log + on-screen messages (SeatsLog.txt next to GTA5.exe)
}

// ============================================================================
// DEBUG OUTPUT (off by default)
// ============================================================================
static std::string g_logPath;
static void Log(const std::string& msg) {
    if (!Cfg::kDebug || g_logPath.empty()) return;
    std::ofstream f(g_logPath.c_str(), std::ios::app);
    if (f.is_open()) f << "[" << (unsigned long)GetTickCount() << "] " << msg << "\n";
}

// ============================================================================
// 64-BIT NATIVE WRAPPERS (every hash below is present in the SDK's own natives.h)
// ============================================================================
namespace N {
    inline Ped PlayerPedId() { return invoke<Ped>(0xD80958FC74E988A6); }
    inline Player PlayerId() { return invoke<Player>(0x4F8644AF03D0E0D6); }
    inline BOOL IsPlayerPlaying(Player p) { return invoke<BOOL>(0x5E9564D8246B909A, p); }
    inline BOOL GetIsLoadingScreenActive() { return invoke<BOOL>(0x10D0A8F259E93EC9); }
    inline BOOL IsPlayerSwitchInProgress() { return invoke<BOOL>(0xD9D2CFFF49FAB35F); }
    inline BOOL IsPlayerControlOn(Player p) { return invoke<BOOL>(0x49C32D60007AFA47, p); }
    inline BOOL IsPauseMenuActive() { return invoke<BOOL>(0xB0034A223497FFCB); }
    inline BOOL IsCutsceneActive() { return invoke<BOOL>(0x991251AFC3981F84); }

    inline BOOL DoesEntityExist(Entity e) { return invoke<BOOL>(0x7239B21A38F536BA, e); }
    inline Vector3 GetEntityCoords(Entity e, BOOL alive) { return invoke<Vector3>(0x3FEF770D40960D5A, e, alive); }
    inline Hash GetEntityModel(Entity e) { return invoke<Hash>(0x9F47B058362C84B5, e); }
    inline BOOL HasEntityBeenDamagedByAnyPed(Entity e) { return invoke<BOOL>(0x605F5A140F202491, e); }
    inline void ClearEntityLastDamageEntity(Entity e) { invoke<Void>(0xA72CD9CA74A5ECBA, e); }

    inline BOOL IsPedOnFoot(Ped p) { return invoke<BOOL>(0x01FEE67DB37F59B2, p); }
    inline BOOL IsPedInAnyVehicle(Ped p, BOOL atGetIn) { return invoke<BOOL>(0x997ABD671D25CA0B, p, atGetIn); }
    inline BOOL IsPedRagdoll(Ped p) { return invoke<BOOL>(0x47E4E977581C5B55, p); }
    inline BOOL IsPedDeadOrDying(Ped p, BOOL p1) { return invoke<BOOL>(0x3317DEDB88C95038, p, p1); }
    inline BOOL IsPedFalling(Ped p) { return invoke<BOOL>(0xFB92A102F1C4DFA3, p); }
    inline BOOL IsPedJumping(Ped p) { return invoke<BOOL>(0xCEDABC5900A0BF97, p); }
    inline BOOL IsPedClimbing(Ped p) { return invoke<BOOL>(0x53E8CB4F48BFE623, p); }
    inline BOOL IsPedSwimming(Ped p) { return invoke<BOOL>(0x9DE327631295B4C2, p); }
    inline Vehicle GetClosestVehicle(float x, float y, float z, float radius, Hash model, int flags) {
        return invoke<Vehicle>(0xF73EB622C4F1689B, x, y, z, radius, model, flags);
    }

    // scenarios: the game's own seat points (sit down -> idle -> stand up)
    inline void TaskUseNearestScenarioToCoord(Ped p, float x, float y, float z, float radius, int duration) {
        invoke<Void>(0x277F471BA9DB000B, p, x, y, z, radius, duration);
    }
    inline BOOL DoesScenarioOfTypeExistInArea(float x, float y, float z, const char* name, float radius, BOOL mustBeFree) {
        return invoke<BOOL>(0x0A9D0C2A3BBC86C1, x, y, z, name, radius, mustBeFree);
    }
    inline BOOL IsPedUsingAnyScenario(Ped p) { return invoke<BOOL>(0x57AB4A3080F85143, p); }
    inline void ClearPedTasks(Ped p) { invoke<Void>(0xE1EF3C1216AFF2CD, p); }

    // controls
    inline BOOL IsControlJustPressed(int pad, int ctrl) { return invoke<BOOL>(0x580417101DDB492F, pad, ctrl); }
    inline void DisableAllControlActions(int pad) { invoke<Void>(0x5F4B6931816E599B, pad); }
    inline void EnableControlAction(int pad, int ctrl, BOOL enable) { invoke<Void>(0x351220255D64C155, pad, ctrl, enable); }

    // help text + notifications
    inline void BeginTextCommandDisplayHelp(const char* txt) { invoke<Void>(0x8509B634FBE7DA11, txt); }
    inline void EndTextCommandDisplayHelp(int shape, BOOL loop, BOOL beep, int dur) { invoke<Void>(0x238FFE5C7B0498A6, shape, loop, beep, dur); }
    inline void AddTextComponentString(const char* s) { invoke<Void>(0x6C188BE134E074AA, s); }
    inline void BeginTextCommandThefeedPost(const char* s) { invoke<Void>(0x202709F4C58A0424, s); }
    inline int EndTextCommandThefeedPostTicker(BOOL isImportant, BOOL bHasTokens) { return invoke<int>(0x2ED7843F8F801023, isImportant, bHasTokens); }

    // blips
    inline Blip AddBlipForCoord(float x, float y, float z) { return invoke<Blip>(0x5A039BB0BCA604B6, x, y, z); }
    inline void SetBlipSprite(Blip b, int s) { invoke<Void>(0xDF735600A4696DAF, b, s); }
    inline void SetBlipColour(Blip b, int c) { invoke<Void>(0x03D7FB09E75D6B7E, b, c); }
    inline void SetBlipScale(Blip b, float s) { invoke<Void>(0xD38744167B2FA257, b, s); }
    inline void SetBlipAsShortRange(Blip b, BOOL s) { invoke<Void>(0xBE8BE4FE60E27B72, b, s); }
    inline void BeginTextCommandSetBlipName(const char* s) { invoke<Void>(0xF9113A30DE5C6670, s); }
    inline void EndTextCommandSetBlipName(Blip b) { invoke<Void>(0xBC38B49BCB83BC9B, b); }
    inline void RemoveBlip(Blip* b) { invoke<Void>(0x86A652570E5F25DD, b); }
    inline BOOL DoesBlipExist(Blip b) { return invoke<BOOL>(0xA6DB27D19ECBB7DA, b); }
}

// ============================================================================
// HELPERS
// ============================================================================
static void Notify(const char* text) {
    if (!Cfg::kDebug) return;
    N::BeginTextCommandThefeedPost("STRING");
    N::AddTextComponentString(text);
    N::EndTextCommandThefeedPostTicker(FALSE, TRUE);
}

static void ShowHelp(const char* text) {
    N::BeginTextCommandDisplayHelp("STRING");
    N::AddTextComponentString(text);
    N::EndTextCommandDisplayHelp(0, FALSE, FALSE, -1);
}

static inline Vector3 MakeVec3(float x, float y, float z) {
    Vector3 v{};
    v.x = x; v.y = y; v.z = z;
    return v;
}

static float Dist(const Vector3& a, const Vector3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

static bool FiniteCoord(float v) { return v == v && std::fabs(v) < 10000.0f; }

// Jenkins one-at-a-time, the same hash the game uses for model names (so no native call is needed).
static uint32_t Joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        h += (uint32_t)(unsigned char)std::tolower((unsigned char)*s);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

// ============================================================================
// SEAT DATA
// ============================================================================
// Bench-like props (blips + "a seat is here"). Names that do not exist in your game are harmless.
static const char* const kBenchModels[] = {
    "prop_bench_01a", "prop_bench_01b", "prop_bench_01c", "prop_bench_02", "prop_bench_03",
    "prop_bench_04", "prop_bench_05", "prop_bench_06", "prop_bench_07", "prop_bench_08",
    "prop_bench_09", "prop_bench_10", "prop_bench_11", "prop_wait_bench_01"
};
static const int kBenchModelCount = (int)(sizeof(kBenchModels) / sizeof(kBenchModels[0]));
static uint32_t g_benchHash[sizeof(kBenchModels) / sizeof(kBenchModels[0])];

// The game's own sitting scenarios (benches, bus stops, ledges, walls, steps, chairs).
static const char* const kSeatScenarios[] = {
    "PROP_HUMAN_SEAT_BENCH", "PROP_HUMAN_SEAT_BUS_STOP_WAIT", "WORLD_HUMAN_SEAT_LEDGE", "WORLD_HUMAN_SEAT_WALL",
    "WORLD_HUMAN_SEAT_STEPS", "PROP_HUMAN_SEAT_CHAIR", "PROP_HUMAN_SEAT_ARMCHAIR", "PROP_HUMAN_SEAT_DECKCHAIR"
};
static const int kSeatScenarioCount = (int)(sizeof(kSeatScenarios) / sizeof(kSeatScenarios[0]));

static bool IsBenchModel(uint32_t m) {
    for (int i = 0; i < kBenchModelCount; ++i) if (g_benchHash[i] == m) return true;
    return false;
}

struct Bench { int obj; float x, y, z; float d; };
static std::vector<Bench> g_benches;                      // nearest first, refreshed once a second

struct SeatBlip { int obj; Blip blip; };
static std::vector<SeatBlip> g_blips;
static bool g_showBlips = Cfg::kBlipsOnAtStart;

// ============================================================================
// BENCH SCAN + BLIPS
// ============================================================================
static void ScanBenches(const Vector3& pp) {
    static int pool[4096];
    int n = worldGetAllObjects(pool, 4096);
    if (n < 0) n = 0;
    if (n > 4096) n = 4096;
    g_benches.clear();
    for (int i = 0; i < n; ++i) {
        int obj = pool[i];
        if (!obj || !N::DoesEntityExist(obj)) continue;
        if (!IsBenchModel((uint32_t)N::GetEntityModel(obj))) continue;
        Vector3 p = N::GetEntityCoords(obj, TRUE);
        if (!FiniteCoord(p.x) || !FiniteCoord(p.y) || !FiniteCoord(p.z)) continue;
        float d = Dist(pp, p);
        if (d > Cfg::kBlipRadius) continue;
        Bench b; b.obj = obj; b.x = p.x; b.y = p.y; b.z = p.z; b.d = d;
        g_benches.push_back(b);
    }
    std::sort(g_benches.begin(), g_benches.end(), [](const Bench& a, const Bench& b) { return a.d < b.d; });
    if ((int)g_benches.size() > Cfg::kMaxBlips * 2) g_benches.resize((size_t)Cfg::kMaxBlips * 2);
}

static void RemoveAllBlips() {
    for (size_t i = 0; i < g_blips.size(); ++i) {
        if (g_blips[i].blip && N::DoesBlipExist(g_blips[i].blip)) { Blip b = g_blips[i].blip; N::RemoveBlip(&b); }
    }
    g_blips.clear();
}

static void SyncBlips() {
    if (!g_showBlips) { RemoveAllBlips(); return; }
    // drop blips whose bench is no longer in the list (out of range / streamed out)
    for (size_t i = 0; i < g_blips.size();) {
        bool keep = false;
        for (size_t k = 0; k < g_benches.size() && (int)k < Cfg::kMaxBlips; ++k) if (g_benches[k].obj == g_blips[i].obj) { keep = true; break; }
        if (keep && g_blips[i].blip && N::DoesBlipExist(g_blips[i].blip)) { ++i; continue; }
        if (g_blips[i].blip && N::DoesBlipExist(g_blips[i].blip)) { Blip b = g_blips[i].blip; N::RemoveBlip(&b); }
        g_blips.erase(g_blips.begin() + (long)i);
    }
    // add blips for new benches
    for (size_t k = 0; k < g_benches.size() && (int)k < Cfg::kMaxBlips; ++k) {
        const Bench& b = g_benches[k];
        bool have = false;
        for (size_t i = 0; i < g_blips.size(); ++i) if (g_blips[i].obj == b.obj) { have = true; break; }
        if (have || (int)g_blips.size() >= Cfg::kMaxBlips) continue;
        Blip bl = N::AddBlipForCoord(b.x, b.y, b.z);
        if (!bl) continue;
        N::SetBlipSprite(bl, 1);
        N::SetBlipColour(bl, 3);
        N::SetBlipScale(bl, 0.55f);
        N::SetBlipAsShortRange(bl, TRUE);
        N::BeginTextCommandSetBlipName("STRING");
        N::AddTextComponentString("Seat");
        N::EndTextCommandSetBlipName(bl);
        SeatBlip sb; sb.obj = b.obj; sb.blip = bl;
        g_blips.push_back(sb);
    }
}

// ============================================================================
// SITTING STATE MACHINE
// ============================================================================
enum State { ST_IDLE, ST_GOING, ST_SEATED, ST_STANDING };
static State  g_state = ST_IDLE;
static DWORD  g_stateSince = 0, g_usingSince = 0, g_notUsingSince = 0;
static Ped    g_ped = 0;
static bool   g_seatHere = false;                         // a seat is within reach right now (updated 4x a second)

static void SetState(State s, DWORD now) {
    g_state = s;
    g_stateSince = now;
    g_usingSince = 0;
    g_notUsingSince = 0;
}

// Movement and actions are locked while sitting; looking around, F, B, pause and the character wheel stay available.
static void LockControls() {
    N::DisableAllControlActions(0);
    static const int allowed[] = { 1, 2, 19, 23, 29, 199, 200 };
    for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); ++i) N::EnableControlAction(0, allowed[i], TRUE);
}

static bool SeatNearby(const Vector3& pp) {
    for (size_t i = 0; i < g_benches.size(); ++i) {
        const Bench& b = g_benches[i];
        if (b.d > Cfg::kBenchReach + 3.0f) break;                       // sorted by (older) distance: the rest are far
        float dx = b.x - pp.x, dy = b.y - pp.y, dz = b.z - pp.z;
        if (std::sqrt(dx * dx + dy * dy) <= Cfg::kBenchReach && std::fabs(dz) < 1.6f) return true;
    }
    for (int i = 0; i < kSeatScenarioCount; ++i)
        if (N::DoesScenarioOfTypeExistInArea(pp.x, pp.y, pp.z, kSeatScenarios[i], Cfg::kSeatReach, TRUE)) return true;
    return false;
}

static bool CanSitNow(Ped ped, Player pl) {
    if (!N::IsPlayerControlOn(pl) || N::IsPauseMenuActive() || N::IsCutsceneActive()) return false;
    if (!N::IsPedOnFoot(ped) || N::IsPedInAnyVehicle(ped, FALSE) || N::IsPedRagdoll(ped) || N::IsPedDeadOrDying(ped, TRUE)) return false;
    if (N::IsPedFalling(ped) || N::IsPedJumping(ped) || N::IsPedClimbing(ped) || N::IsPedSwimming(ped)) return false;
    return true;
}

// Something happened that should end the sit (hurt, ragdoll, dead, cutscene ...).
static bool ShouldAbort(Ped ped, Player pl) {
    if (!N::DoesEntityExist(ped) || N::IsPedDeadOrDying(ped, TRUE) || N::IsPedRagdoll(ped) || N::IsPedInAnyVehicle(ped, FALSE)) return true;
    if (!N::IsPlayerControlOn(pl) || N::IsCutsceneActive()) return true;
    if (N::HasEntityBeenDamagedByAnyPed(ped)) { N::ClearEntityLastDamageEntity(ped); return true; }
    return false;
}

static void StartSit(Ped ped, const Vector3& pp, DWORD now) {
    Log("[Sit] requested");
    N::TaskUseNearestScenarioToCoord(ped, pp.x, pp.y, pp.z, Cfg::kUseRadius, -1);      // walk + sit down + idle (no time limit)
    SetState(ST_GOING, now);
}

static void StartStandUp(Ped ped, DWORD now) {
    Log("[Sit] standing up");
    if (N::DoesEntityExist(ped)) N::ClearPedTasks(ped);                                 // the game plays the stand-up
    SetState(ST_STANDING, now);
}

static void ResetToIdle(DWORD now) {
    if (g_state != ST_IDLE) Log("[Sit] reset");
    SetState(ST_IDLE, now);
    g_seatHere = false;
}

static void Tick() {
    DWORD now = GetTickCount();
    Player pl = N::PlayerId();
    Ped ped = N::PlayerPedId();

    if (!N::DoesEntityExist(ped) || !N::IsPlayerPlaying(pl) || N::GetIsLoadingScreenActive() || N::IsPlayerSwitchInProgress()) {
        ResetToIdle(now);
        g_ped = 0;
        return;
    }
    if (ped != g_ped) {                                                   // new character / respawn: start clean
        if (g_ped != 0) Log("[Sit] player ped changed");
        g_ped = ped;
        ResetToIdle(now);
    }

    static DWORD lastScan = 0, lastSeat = 0;
    Vector3 pp = N::GetEntityCoords(ped, TRUE);
    if (!FiniteCoord(pp.x) || !FiniteCoord(pp.y) || !FiniteCoord(pp.z)) return;

    if (now - lastScan >= 1000) { lastScan = now; ScanBenches(pp); SyncBlips(); }

    if (N::IsControlJustPressed(0, Cfg::kBlipControl)) {                  // B
        g_showBlips = !g_showBlips;
        SyncBlips();
        Notify(g_showBlips ? "Seat blips: on" : "Seat blips: off");
    }

    switch (g_state) {
    case ST_IDLE: {
        if (!CanSitNow(ped, pl)) { g_seatHere = false; return; }
        if (now - lastSeat >= 250) {
            lastSeat = now;
            g_seatHere = SeatNearby(pp) && N::GetClosestVehicle(pp.x, pp.y, pp.z, Cfg::kVehicleBlock, 0, 70) == 0;
        }
        if (!g_seatHere) return;
        ShowHelp("Press ~INPUT_ENTER~ to sit down.");
        if (N::IsControlJustPressed(0, Cfg::kSitControl)) StartSit(ped, pp, now);
        return;
    }

    case ST_GOING: {                                                      // walking to the seat / sitting down
        LockControls();
        if (ShouldAbort(ped, pl)) { StartStandUp(ped, now); return; }
        if (N::IsControlJustPressed(0, Cfg::kSitControl)) { StartStandUp(ped, now); return; }     // changed your mind
        if (N::IsPedUsingAnyScenario(ped)) {
            if (g_usingSince == 0) g_usingSince = now;
            g_notUsingSince = 0;
            if (now - g_usingSince >= 1500) { SetState(ST_SEATED, now); Log("[Sit] seated"); }
        } else {
            if (g_notUsingSince == 0) g_notUsingSince = now;
            if (g_usingSince == 0 && now - g_stateSince >= Cfg::kApproachTimeoutMs) {          // the game never started a seat scenario here
                Log("[Sit] no seat scenario started; giving up");
                Notify("Couldn't sit here.");
                StartStandUp(ped, now);
            } else if (g_usingSince != 0 && now - g_notUsingSince >= 2000) {
                SetState(ST_STANDING, now);
            }
        }
        return;
    }

    case ST_SEATED: {
        LockControls();
        if (ShouldAbort(ped, pl)) { StartStandUp(ped, now); return; }
        ShowHelp("Press ~INPUT_ENTER~ to stand up.");
        if (N::IsControlJustPressed(0, Cfg::kSitControl)) { StartStandUp(ped, now); return; }
        if (!N::IsPedUsingAnyScenario(ped)) {                              // the scenario ended on its own
            if (g_notUsingSince == 0) g_notUsingSince = now;
            if (now - g_notUsingSince >= 1000) { Log("[Sit] scenario ended"); SetState(ST_STANDING, now); }
        } else g_notUsingSince = 0;
        return;
    }

    case ST_STANDING: {
        LockControls();
        if (now - g_stateSince >= Cfg::kStandAnimMs) { ResetToIdle(now); }
        return;
    }
    }
}

void ScriptMain() {
    if (Cfg::kDebug) {
        char buf[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, buf, MAX_PATH);
        std::string s(buf);
        size_t p = s.find_last_of("\\/");
        g_logPath = ((p == std::string::npos) ? std::string() : s.substr(0, p + 1)) + "SeatsLog.txt";
        std::ofstream clr(g_logPath.c_str(), std::ios::trunc);
        Log("[Boot] Seats started.");
    }
    for (int i = 0; i < kBenchModelCount; ++i) g_benchHash[i] = Joaat(kBenchModels[i]);

    bool errorLogged = false;
    while (true) {
        try {
            Tick();
        } catch (...) {                                                    // never let a stray C++ exception end the script
            if (!errorLogged) { errorLogged = true; Log("[Error] exception caught in the main loop; continuing."); }
        }
        WAIT(0);
    }
}
