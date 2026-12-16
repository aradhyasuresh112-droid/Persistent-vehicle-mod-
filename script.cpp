// ============================================================================
// PARKOUR  -  GTA IV style ledge grab, ScriptHookV .asi for GTA V
//
// Inspired by "ParkourIV" by jedijosh920 (gta5-mods.com/scripts/parkouriv). This is a fresh,
// native C++ implementation of the described behaviour; no code from that mod is used.
//
//   While you are in the air (jumping or falling), press JUMP again:
//   the script looks for the nearest climbable ledge within reach (in front of you and slightly
//   to the sides), turns you toward it and starts the game's own climb. Keyboard (Space) and
//   controller (A / X) both work because it listens to the game's JUMP control.
//
// There is no .ini and no extra key. The reach and height limits are the constants in
// namespace Cfg below. Nothing is written to disk unless Cfg::kDebug is turned on.
//
// How it decides (so you can tune it): from your body it fires horizontal rays at 9 heights
// (0.3 m ... 2.7 m above your feet) in a few directions. A wall is "climbable" when the rays from
// the bottom up hit it and a ray above them misses; a short ray straight down just past the wall
// face then finds the ledge top, which must be flat, between kMinLedge and kMaxLedge above your
// feet, with head room above it. The game's own climb task does the actual climbing, so whether
// it accepts a given ledge is up to the game.
// ============================================================================
#define NOMINMAX
#include "script.h"
#include "main.h"
#include "natives.h"
#include "nativeCaller.h"
#include "types.h"

#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>

// ============================================================================
// SETTINGS (compile-time on purpose: no .ini file)
// ============================================================================
namespace Cfg {
    static const float kReachLength  = 1.6f;    // how far from your body a ledge can be grabbed (metres)
    static const float kMinLedge     = 0.45f;   // lowest ledge worth grabbing, above your feet
    static const float kMaxLedge     = 2.80f;   // highest ledge you can reach, above your feet
    static const float kHeadroom     = 1.70f;   // free space needed above the ledge
    static const DWORD kCooldownMs   = 700;     // after a grab attempt
    static const DWORD kRetryMs      = 120;     // after an attempt that found nothing
    static const bool  kDebug        = false;   // true: on-screen messages + ParkourLog.txt next to GTA5.exe
}

// ============================================================================
// SAFE VECTOR HELPER (ScriptHookV Vector3 has DWORD padding)
// ============================================================================
static inline Vector3 MakeVec3(float x, float y, float z) {
    Vector3 v{};
    v.x = x; v.y = y; v.z = z;
    return v;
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
    inline BOOL IsControlJustPressed(int pad, int ctrl) { return invoke<BOOL>(0x580417101DDB492F, pad, ctrl); }

    inline BOOL DoesEntityExist(Entity e) { return invoke<BOOL>(0x7239B21A38F536BA, e); }
    inline Vector3 GetEntityCoords(Entity e, BOOL alive) { return invoke<Vector3>(0x3FEF770D40960D5A, e, alive); }
    inline Vector3 GetEntityForwardVector(Entity e) { return invoke<Vector3>(0x0A794A5A57F8DF91, e); }
    inline float GetEntityHeading(Entity e) { return invoke<float>(0xE83D4F9BA2A38914, e); }
    inline void SetEntityHeading(Entity e, float h) { invoke<Void>(0x8E2530AA8ADA980E, e, h); }
    inline float GetHeadingFromVector2D(float dx, float dy) { return invoke<float>(0x2FFB6B224F4B2926, dx, dy); }

    inline BOOL IsPedJumping(Ped p) { return invoke<BOOL>(0xCEDABC5900A0BF97, p); }
    inline BOOL IsPedFalling(Ped p) { return invoke<BOOL>(0xFB92A102F1C4DFA3, p); }
    inline BOOL IsPedClimbing(Ped p) { return invoke<BOOL>(0x53E8CB4F48BFE623, p); }
    inline BOOL IsPedVaulting(Ped p) { return invoke<BOOL>(0x117C70D1F5730B5E, p); }
    inline BOOL IsPedRagdoll(Ped p) { return invoke<BOOL>(0x47E4E977581C5B55, p); }
    inline BOOL IsPedSwimming(Ped p) { return invoke<BOOL>(0x9DE327631295B4C2, p); }
    inline BOOL IsPedInAnyVehicle(Ped p, BOOL atGetIn) { return invoke<BOOL>(0x997ABD671D25CA0B, p, atGetIn); }
    inline BOOL IsPedDeadOrDying(Ped p, BOOL p1) { return invoke<BOOL>(0x3317DEDB88C95038, p, p1); }
    inline BOOL IsPedInParachuteFreeFall(Ped p) { return invoke<BOOL>(0x7DCE8BDA0F1C1200, p); }
    inline int GetPedParachuteState(Ped p) { return invoke<int>(0x79CFD9827CC979B6, p); }
    inline BOOL IsPedInCover(Ped p, BOOL p1) { return invoke<BOOL>(0x60DFD0691A170B88, p, p1); }
    inline void TaskClimb(Ped p, BOOL unused) { invoke<Void>(0x89D9FCC2435112F1, p, unused); }

    // ray casts (the SDK's names: _CAST_RAY_POINT_TO_POINT / _GET_RAYCAST_RESULT)
    inline int CastRay(float x1, float y1, float z1, float x2, float y2, float z2, int flags, Entity ignore, int p8) {
        return invoke<int>(0x377906D8A31E5586, x1, y1, z1, x2, y2, z2, flags, ignore, p8);
    }
    inline int GetRaycastResult(int handle, BOOL* hit, Vector3* endCoords, Vector3* normal, Entity* entityHit) {
        return invoke<int>(0x3D87450E15D98694, handle, hit, endCoords, normal, entityHit);
    }

    // debug notifications
    inline void BeginTextCommandThefeedPost(const char* s) { invoke<Void>(0x202709F4C58A0424, s); }
    inline void AddTextComponentString(const char* s) { invoke<Void>(0x6C188BE134E074AA, s); }
    inline int EndTextCommandThefeedPostTicker(BOOL isImportant, BOOL bHasTokens) {
        return invoke<int>(0x2ED7843F8F801023, isImportant, bHasTokens);
    }
}

static void Notify(const char* text) {
    if (!Cfg::kDebug) return;
    N::BeginTextCommandThefeedPost("STRING");
    N::AddTextComponentString(text);
    N::EndTextCommandThefeedPostTicker(FALSE, TRUE);
}

// ============================================================================
// LEDGE DETECTION
// ============================================================================
static const int kJumpControl = 22;                      // INPUT_JUMP: Space on keyboard, A / X on a controller
static const int kRayFlags    = 1 | 2 | 16;              // map + vehicles + objects (not peds)
static const int kRayCount    = 9;                       // 0.3 m ... 2.7 m above the feet
static const float kRayStep   = 0.3f;

struct Hit {
    bool hit = false;
    float x = 0, y = 0, z = 0;           // where the ray stopped
    float nx = 0, ny = 0, nz = 0;        // surface normal there
};

// One ray cast. Returns false only if the game could not give a result; "no hit" is a valid result (hit == false).
static bool CastRay(Ped ignore, float x1, float y1, float z1, float x2, float y2, float z2, Hit& out) {
    out = Hit();
    int handle = N::CastRay(x1, y1, z1, x2, y2, z2, kRayFlags, ignore, 7);
    if (handle == 0) return false;
    for (int tries = 0; tries < 3; ++tries) {            // bounded wait in case the result is not ready this frame
        BOOL hit = FALSE;
        Vector3 end = MakeVec3(0, 0, 0), nrm = MakeVec3(0, 0, 0);
        Entity ent = 0;
        int state = N::GetRaycastResult(handle, &hit, &end, &nrm, &ent);
        if (state == 2) {
            out.hit = hit != 0;
            if (out.hit) { out.x = end.x; out.y = end.y; out.z = end.z; out.nx = nrm.x; out.ny = nrm.y; out.nz = nrm.z; }
            return true;
        }
        if (state != 1) return false;
        WAIT(0);
    }
    return false;
}

struct Ledge {
    float dist = 0;                       // from the body to the wall along the probe direction
    float wx = 0, wy = 0;                 // point on the wall face
    float nx = 0, ny = 0;                 // wall normal (horizontal, unit)
    float topZ = 0;
};

// Looks for a climbable ledge in one horizontal direction (dx, dy must be a unit vector).
static bool ProbeDirection(Ped ped, float px, float py, float feetZ, float dx, float dy, Ledge& out) {
    Hit rays[kRayCount];
    for (int i = 0; i < kRayCount; ++i) {
        float z = feetZ + kRayStep * (float)(i + 1);
        if (!CastRay(ped, px, py, z, px + dx * Cfg::kReachLength, py + dy * Cfg::kReachLength, z, rays[i])) return false;
    }

    // the wall must start low (one of the three lowest rays), then continue upward without a gap...
    int first = -1;
    for (int i = 0; i < 3; ++i) if (rays[i].hit) { first = i; break; }
    if (first < 0) return false;
    int last = first;
    while (last + 1 < kRayCount && rays[last + 1].hit) ++last;
    if (last + 1 >= kRayCount) return false;             // ...and must end below the top ray, otherwise it is too tall

    const Hit& w = rays[last];
    if (std::fabs(w.nz) > 0.5f) return false;            // not a wall (floor / slope)
    float nl = std::sqrt(w.nx * w.nx + w.ny * w.ny);
    if (nl < 0.3f) return false;
    float nx = w.nx / nl, ny = w.ny / nl;

    // find the ledge top: a short ray straight down just inside the wall face
    float hk = kRayStep * (float)(last + 1);             // height of the highest ray that hit
    float sx = w.x - nx * 0.10f, sy = w.y - ny * 0.10f;
    Hit top;
    if (!CastRay(ped, sx, sy, feetZ + hk + kRayStep + 0.15f, sx, sy, feetZ + hk - 0.10f, top)) return false;
    if (!top.hit || top.nz < 0.6f) return false;         // nothing flat to stand on
    float ledgeH = top.z - feetZ;
    if (ledgeH < Cfg::kMinLedge || ledgeH > Cfg::kMaxLedge) return false;

    // head room above the ledge
    Hit up;
    if (!CastRay(ped, sx, sy, top.z + 0.05f, sx, sy, top.z + Cfg::kHeadroom, up)) return false;
    if (up.hit) return false;

    float ddx = w.x - px, ddy = w.y - py;
    out.dist = std::sqrt(ddx * ddx + ddy * ddy);
    out.wx = w.x; out.wy = w.y; out.nx = nx; out.ny = ny; out.topZ = top.z;
    return true;
}

// ============================================================================
// THE GRAB
// ============================================================================
static DWORD g_nextTry = 0;

static bool CanAttempt(Ped ped) {
    if (N::IsPedInAnyVehicle(ped, FALSE) || N::IsPedRagdoll(ped) || N::IsPedSwimming(ped)) return false;
    if (N::IsPedClimbing(ped) || N::IsPedVaulting(ped) || N::IsPedDeadOrDying(ped, TRUE)) return false;
    if (N::IsPedInCover(ped, FALSE) || N::IsPedInParachuteFreeFall(ped)) return false;
    if (N::GetPedParachuteState(ped) != -1) return false;                  // skydiving / parachuting: jump means something else
    return N::IsPedJumping(ped) || N::IsPedFalling(ped);                   // only while airborne
}

static void TryLedgeGrab(Ped ped, DWORD now) {
    Vector3 p = N::GetEntityCoords(ped, TRUE);
    Vector3 f = N::GetEntityForwardVector(ped);
    float fl = std::sqrt(f.x * f.x + f.y * f.y);
    if (!(fl > 0.01f) || !(std::fabs(p.x) < 10000.0f) || !(std::fabs(p.y) < 10000.0f) || !(std::fabs(p.z) < 10000.0f)) return;
    float fx = f.x / fl, fy = f.y / fl;
    float feetZ = p.z - 1.0f;                                              // the ped's origin is about 1 m above the soles

    // nearest ledge: straight ahead first, then to either side
    static const float kAngles[5] = { 0.0f, 35.0f, -35.0f, 70.0f, -70.0f };
    bool found = false;
    Ledge best;
    for (int a = 0; a < 5; ++a) {
        float r = kAngles[a] * 3.14159265f / 180.0f;
        float c = std::cos(r), s = std::sin(r);
        float dx = fx * c - fy * s, dy = fx * s + fy * c;
        Ledge l;
        if (!ProbeDirection(ped, p.x, p.y, feetZ, dx, dy, l)) continue;
        if (!found || l.dist < best.dist) { best = l; found = true; }
        if (a == 0) break;                                                 // a ledge straight ahead is always the one you meant
    }

    if (!found) { g_nextTry = now + Cfg::kRetryMs; return; }

    // face the wall, then let the game's own climb do the work
    N::SetEntityHeading(ped, N::GetHeadingFromVector2D(-best.nx, -best.ny));
    N::TaskClimb(ped, TRUE);
    g_nextTry = now + Cfg::kCooldownMs;

    char b[160];
    std::snprintf(b, sizeof(b), "ledge %.2f m away, %.2f m above your feet", (double)best.dist, (double)(best.topZ - feetZ));
    Log(std::string("[Grab] ") + b);
    Notify((std::string("~g~Parkour:~s~ ") + b).c_str());
}

static void Tick() {
    Player pl = N::PlayerId();
    Ped ped = N::PlayerPedId();
    if (!N::DoesEntityExist(ped) || !N::IsPlayerPlaying(pl)) return;
    if (N::GetIsLoadingScreenActive() || N::IsPlayerSwitchInProgress()) return;
    if (!N::IsControlJustPressed(0, kJumpControl)) return;                 // act only on the press itself
    DWORD now = GetTickCount();
    if (now < g_nextTry) return;
    if (!N::IsPlayerControlOn(pl) || N::IsPauseMenuActive() || N::IsCutsceneActive()) return;
    if (!CanAttempt(ped)) return;
    TryLedgeGrab(ped, now);
}

void ScriptMain() {
    if (Cfg::kDebug) {
        char buf[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, buf, MAX_PATH);
        std::string s(buf);
        size_t p = s.find_last_of("\\/");
        g_logPath = ((p == std::string::npos) ? std::string() : s.substr(0, p + 1)) + "ParkourLog.txt";
        std::ofstream clr(g_logPath.c_str(), std::ios::trunc);
        Log("[Boot] Parkour started.");
    }

    while (true) {
        try {
            Tick();
        } catch (...) {                                       // never let a stray C++ exception end the script
        }
        WAIT(0);
    }
}
