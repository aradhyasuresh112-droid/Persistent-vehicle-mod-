// ============================================================================
// PERSONAL VEHICLES  -  ScriptHookV .asi for GTA V story mode
//
//  * Hold E (1 s) on foot next to a car  -> key fob animation, horn, the car's position and
//    every modification are saved to PersonalVehicles\<id>.dat (next to GTA5.exe).
//    Hold E again next to one of your saved cars to move its saved spot / refresh its parts.
//  * Hold Q (1 s) on foot next to a saved car -> the .dat file is deleted, the car is released.
//  * Sit in a saved car and customise it (LSC / Benny's / any mod menu): the save file is
//    updated automatically a moment after the last change.
//  * Blip colour = the character that saved it (Michael blue, Franklin green, Trevor orange).
//    Only the current character's cars appear. Blip + spawn only within 200 m of the saved spot.
//    The blip disappears while you sit in the car.
//  * Cars left behind stay where you left them for up to 10 in-game hours, then return to their
//    saved spot. A car that no longer exists (destroyed / despawned) respawns at its saved spot.
//  * Never duplicates: a car that already exists is never spawned again.
//  * Death or arrest: your personal cars respawn at their saved spots.
//
// Files: PersonalVehicles\*.dat (one per car, plain text) and PersonalVehicles.log.
// There is no .ini; the settings are the constants in namespace Cfg. Original code, no third-party code.
//
// Safety design (what "no crash" means here, honestly): every game handle is checked with
// DOES_ENTITY_EXIST (and its model) before use; models are validated before they are requested;
// all waits have time limits; save files are parsed strictly and a bad file is skipped, never
// trusted; files are written atomically (temp file + replace); natives added in later game builds
// are not called on older builds. It cannot be proven crash-free without running it in the game.
// ============================================================================
#define NOMINMAX
#include "script.h"
#include "main.h"
#include "natives.h"
#include "nativeCaller.h"
#include "types.h"

#include <windows.h>
#include <winver.h>
#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#ifdef _MSC_VER
#pragma comment(lib, "version.lib")
#endif

// ============================================================================
// SETTINGS (compile-time on purpose)
// ============================================================================
namespace Cfg {
    static const bool     kLog                  = true;
    static const float    kSpawnRadius          = 200.0f;   // blip + spawn distance from the saved spot
    static const float    kReach                = 6.0f;     // how close you stand to a car to save / unsave it
    static const DWORD    kHoldMs               = 1000;     // hold time for E (save) and Q (unsave)
    static const int      kReturnToDefaultHours = 10;       // in-game hours a left-behind car stays where it is
    static const int      kMaxSavedVehicles     = 200;
    static const int      kMaxSpawnedAtOnce     = 16;
    static const float    kOtherCharDeleteDist  = 60.0f;    // another character's car is removed once you are this far
    static const float    kAbandonedWreckDist   = 60.0f;    // a destroyed car is removed (and respawned) once you are this far
    static const DWORD    kCustomiseSettleMs    = 2500;     // wait this long after the last change before saving
    static const int      kBlipSprite           = 225;
    static const int      kBlipMichael = 3, kBlipFranklin = 2, kBlipTrevor = 17, kBlipOther = 0;
}
static const uint32_t kMichael = 0x0D7114C9u, kFranklin = 0x9B22DBAFu, kTrevor = 0x9B810FA2u;

// ============================================================================
// SAFE VECTOR HELPER (ScriptHookV Vector3 has DWORD padding)
// ============================================================================
static inline Vector3 MakeVec3(float x, float y, float z) {
    Vector3 v{};
    v.x = x; v.y = y; v.z = z;
    return v;
}

// ============================================================================
// LOGGING
// ============================================================================
static std::string g_dir;        // ...\PersonalVehicles   (no trailing slash)
static std::string g_logPath;
static size_t      g_logBytes = 0;

static std::string ExeDir() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string s(buf);
    size_t p = s.find_last_of("\\/");
    return (p == std::string::npos) ? std::string() : s.substr(0, p + 1);
}

static void Log(const std::string& msg) {
    if (!Cfg::kLog || g_logPath.empty() || g_logBytes > 262144) return;
    std::ofstream f(g_logPath.c_str(), std::ios::app);
    if (!f.is_open()) return;
    std::string line = "[" + std::to_string((unsigned long)GetTickCount()) + "] " + msg + "\n";
    f << line;
    g_logBytes += line.size();
}

// ============================================================================
// GAME BUILD INFO - natives added in later builds are never called on older ones
// ============================================================================
struct ExeInfo {
    bool ok = false, enhanced = false;
    unsigned major = 0, minor = 0, build = 0, priv = 0;
    std::string file;
};
static ExeInfo g_exe;
static bool g_has505 = false;    // livery2, interior/dashboard colour
static bool g_has1604 = false;   // coloured xenon headlights

static ExeInfo ReadExeInfo() {
    ExeInfo e;
    char path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string full(path);
    size_t p = full.find_last_of("\\/");
    e.file = (p == std::string::npos) ? full : full.substr(p + 1);
    std::string lower = e.file;
    for (size_t i = 0; i < lower.size(); ++i) lower[i] = (char)std::tolower((unsigned char)lower[i]);
    e.enhanced = lower.find("enhanced") != std::string::npos;

    DWORD ignored = 0;
    DWORD size = GetFileVersionInfoSizeA(path, &ignored);
    if (size == 0) return e;
    std::vector<char> data(size);
    if (!GetFileVersionInfoA(path, 0, size, data.data())) return e;
    VS_FIXEDFILEINFO* ffi = nullptr;
    UINT len = 0;
    if (!VerQueryValueA(data.data(), "\\", reinterpret_cast<LPVOID*>(&ffi), &len) || !ffi || len < sizeof(VS_FIXEDFILEINFO)) return e;
    e.major = HIWORD(ffi->dwFileVersionMS);
    e.minor = LOWORD(ffi->dwFileVersionMS);
    e.build = HIWORD(ffi->dwFileVersionLS);
    e.priv  = LOWORD(ffi->dwFileVersionLS);
    e.ok = true;
    return e;
}
static bool BuildAtLeast(unsigned legacyBuild) { return g_exe.ok && (g_exe.enhanced || g_exe.build >= legacyBuild); }
static void InitBuildInfo() {
    g_exe = ReadExeInfo();
    g_has505 = BuildAtLeast(505);
    g_has1604 = BuildAtLeast(1604);
    char b[300];
    std::snprintf(b, sizeof(b), "[Boot] Game: %s %s %u.%u.%u.%u | natives >=505:%d >=1604:%d",
                  g_exe.file.c_str(), g_exe.enhanced ? "(Enhanced)" : "(Legacy)",
                  g_exe.major, g_exe.minor, g_exe.build, g_exe.priv, (int)g_has505, (int)g_has1604);
    Log(b);
}

// ============================================================================
// 64-BIT NATIVE WRAPPERS
// Every hash was checked against the natives.h shipped with the SDK, except the block marked
// "later builds", which was checked against a public native database and is build-gated.
// ============================================================================
namespace N {
    inline Hash GetHashKey(const char* s) { return invoke<Hash>(0xD24D37CC275948CC, s); }
    inline Ped PlayerPedId() { return invoke<Ped>(0xD80958FC74E988A6); }
    inline Player PlayerId() { return invoke<Player>(0x4F8644AF03D0E0D6); }
    inline BOOL IsPlayerPlaying(Player p) { return invoke<BOOL>(0x5E9564D8246B909A, p); }
    inline BOOL GetIsLoadingScreenActive() { return invoke<BOOL>(0x10D0A8F259E93EC9); }
    inline BOOL IsPlayerSwitchInProgress() { return invoke<BOOL>(0xD9D2CFFF49FAB35F); }
    inline BOOL IsPlayerControlOn(Player p) { return invoke<BOOL>(0x49C32D60007AFA47, p); }
    inline BOOL IsPlayerDead(Player p) { return invoke<BOOL>(0x424D4687FA1E5652, p); }
    inline BOOL IsPlayerBeingArrested(Player p, BOOL atArresting) { return invoke<BOOL>(0x388A47C51ABDAC8E, p, atArresting); }
    inline BOOL IsPauseMenuActive() { return invoke<BOOL>(0xB0034A223497FFCB); }
    inline BOOL IsCutsceneActive() { return invoke<BOOL>(0x991251AFC3981F84); }

    inline BOOL DoesEntityExist(Entity e) { return invoke<BOOL>(0x7239B21A38F536BA, e); }
    inline BOOL IsEntityDead(Entity e) { return invoke<BOOL>(0x5F9532F3B5CC2551, e); }
    inline Vector3 GetEntityCoords(Entity e, BOOL alive) { return invoke<Vector3>(0x3FEF770D40960D5A, e, alive); }
    inline float GetEntityHeading(Entity e) { return invoke<float>(0xE83D4F9BA2A38914, e); }
    inline Hash GetEntityModel(Entity e) { return invoke<Hash>(0x9F47B058362C84B5, e); }
    inline void FreezeEntityPosition(Entity e, BOOL toggle) { invoke<Void>(0x428CA6DBD1094446, e, toggle); }
    inline void SetEntityAsMissionEntity(Entity e, BOOL p1, BOOL p2) { invoke<Void>(0xAD738C3085FE7E11, e, p1, p2); }
    inline BOOL IsPedOnFoot(Ped p) { return invoke<BOOL>(0x01FEE67DB37F59B2, p); }
    inline BOOL IsPedInAnyVehicle(Ped p, BOOL atGetIn) { return invoke<BOOL>(0x997ABD671D25CA0B, p, atGetIn); }
    inline Vehicle GetVehiclePedIsIn(Ped p, BOOL last) { return invoke<Vehicle>(0x9A9112A0FE9A4713, p, last); }
    inline BOOL IsVehicleSeatFree(Vehicle v, int seat) { return invoke<BOOL>(0x22AC59A870E6A669, v, seat); }
    inline Vehicle GetClosestVehicle(float x, float y, float z, float radius, Hash model, int flags) {
        return invoke<Vehicle>(0xF73EB622C4F1689B, x, y, z, radius, model, flags);
    }

    inline void RequestModel(Hash m) { invoke<Void>(0x963D27A58DF860AC, m); }
    inline BOOL HasModelLoaded(Hash m) { return invoke<BOOL>(0x98A4EB5D89A0C952, m); }
    inline void SetModelAsNoLongerNeeded(Hash m) { invoke<Void>(0xE532F5D78798DAAB, m); }
    inline BOOL IsModelInCdimage(Hash m) { return invoke<BOOL>(0x35B9E0803292B641, m); }
    inline BOOL IsModelAVehicle(Hash m) { return invoke<BOOL>(0x19AAC8F07BFEC53E, m); }
    inline Vehicle CreateVehicle(Hash m, float x, float y, float z, float h, BOOL net, BOOL mission) {
        return invoke<Vehicle>(0xAF35D0D2583051B0, m, x, y, z, h, net, mission, FALSE);
    }
    inline void DeleteVehicle(Vehicle* v) { invoke<Void>(0xEA386986E786A54F, v); }
    inline void SetVehicleAsNoLongerNeeded(Vehicle* v) { invoke<Void>(0x629BFA74418D6239, v); }
    inline void SetVehicleOnGroundProperly(Vehicle v) { invoke<BOOL>(0x49733E92263139D1, v, 5.0f); }
    inline void SetVehicleHasBeenOwnedByPlayer(Vehicle v, BOOL owned) { invoke<Void>(0x2B5F9D2AF1F1722D, v, owned); }
    inline void SetVehicleNeedsToBeHotwired(Vehicle v, BOOL t) { invoke<Void>(0xFBA550EA44404EE6, v, t); }
    inline void RequestCollisionAtCoord(float x, float y, float z) { invoke<Void>(0x07503F7948F491A7, x, y, z); }
    inline BOOL HasCollisionLoadedAroundEntity(Entity e) { return invoke<BOOL>(0xE9676F61BC0B3321, e); }
    inline int GetVehicleClass(Vehicle v) { return invoke<int>(0x29439776AAA00A62, v); }

    inline int AddBlipForEntity(Entity e) { return invoke<int>(0x5CDE92C702A8FCE7, e); }
    inline void RemoveBlip(Blip* b) { invoke<Void>(0x86A652570E5F25DD, b); }
    inline BOOL DoesBlipExist(Blip b) { return invoke<BOOL>(0xA6DB27D19ECBB7DA, b); }
    inline void SetBlipSprite(Blip b, int s) { invoke<Void>(0xDF735600A4696DAF, b, s); }
    inline void SetBlipColour(Blip b, int c) { invoke<Void>(0x03D7FB09E75D6B7E, b, c); }
    inline void SetBlipAsShortRange(Blip b, BOOL s) { invoke<Void>(0xBE8BE4FE60E27B72, b, s); }
    inline void BeginTextCommandSetBlipName(const char* s) { invoke<Void>(0xF9113A30DE5C6670, s); }
    inline void AddTextComponentString(const char* s) { invoke<Void>(0x6C188BE134E074AA, s); }
    inline void EndTextCommandSetBlipName(Blip b) { invoke<Void>(0xBC38B49BCB83BC9B, b); }
    inline void BeginTextCommandThefeedPost(const char* s) { invoke<Void>(0x202709F4C58A0424, s); }
    inline int EndTextCommandThefeedPostTicker(BOOL isImportant, BOOL bHasTokens) {
        return invoke<int>(0x2ED7843F8F801023, isImportant, bHasTokens);
    }
    inline const char* GetDisplayNameFromVehicleModel(Hash m) { return invoke<const char*>(0xB215AAC32D25D019, m); }
    inline const char* GetLabelText(const char* label) { return invoke<const char*>(0x7B5280EBA9840C72, label); }

    inline BOOL IsControlPressed(int pad, int ctrl) { return invoke<BOOL>(0xF3A21BCD95725A4A, pad, ctrl); }
    inline BOOL IsDisabledControlPressed(int pad, int ctrl) { return invoke<BOOL>(0xE2587F8CBBD87B1D, pad, ctrl); }
    inline void DisableControlAction(int pad, int ctrl, BOOL disable) { invoke<Void>(0xFE99B66D079CF6BC, pad, ctrl, disable); }

    inline int GetClockHours() { return invoke<int>(0x25223CA6B4D20B7F); }
    inline int GetClockMinutes() { return invoke<int>(0x13D2B8ADD79640F2); }
    inline int GetClockDayOfMonth() { return invoke<int>(0x3D10BC92A4DB1D35); }
    inline int GetClockMonth() { return invoke<int>(0xBBC72712E80257A1); }
    inline int GetClockYear() { return invoke<int>(0x961777E64BDAF717); }

    inline void RequestAnimDict(const char* d) { invoke<Void>(0xD3BD40951412FEF6, d); }
    inline BOOL HasAnimDictLoaded(const char* d) { return invoke<BOOL>(0xD031A9162D01088C, d); }
    inline void TaskPlayAnim(Ped p, const char* dict, const char* name, float blendIn, float blendOut, int duration, int flag,
                             float rate, BOOL lx, BOOL ly, BOOL lz) {
        invoke<Void>(0xEA47FE3719165B94, p, dict, name, blendIn, blendOut, duration, flag, rate, lx, ly, lz);
    }
    inline void StartVehicleHorn(Vehicle v, int duration, Hash mode, BOOL p3) { invoke<Void>(0x9C8C6504B5B63D2C, v, duration, mode, p3); }

    // ---- vehicle customisation ----
    inline void SetVehicleModKit(Vehicle v, int kit) { invoke<Void>(0x1F2AA07F00B3217A, v, kit); }
    inline int GetNumVehicleMods(Vehicle v, int modType) { return invoke<int>(0xE38E9162A2500646, v, modType); }
    inline int GetVehicleMod(Vehicle v, int modType) { return invoke<int>(0x772960298DA26FDB, v, modType); }
    inline void SetVehicleMod(Vehicle v, int modType, int modIndex, BOOL customTires) {
        invoke<Void>(0x6AF0636DDEDCB6DD, v, modType, modIndex, customTires);
    }
    inline void ToggleVehicleMod(Vehicle v, int modType, BOOL toggle) { invoke<Void>(0x2A1F4F37F95BAD08, v, modType, toggle); }
    inline BOOL IsToggleModOn(Vehicle v, int modType) { return invoke<BOOL>(0x84B233A8C8FC8AE7, v, modType); }
    inline void SetVehicleWheelType(Vehicle v, int type) { invoke<Void>(0x487EB21CC7295BA1, v, type); }
    inline int GetVehicleWheelType(Vehicle v) { return invoke<int>(0xB3ED1BFB4BE636DC, v); }
    inline BOOL GetVehicleModVariation(Vehicle v, int modType) { return invoke<BOOL>(0xB3924ECD70E095DC, v, modType); }
    inline void SetVehicleTyresCanBurst(Vehicle v, BOOL toggle) { invoke<Void>(0xEB9DC3C7D8596C46, v, toggle); }
    inline BOOL GetVehicleTyresCanBurst(Vehicle v) { return invoke<BOOL>(0x678B9BB8C3F58FEB, v); }
    inline void GetVehicleColours(Vehicle v, int* p, int* s) { invoke<Void>(0xA19435F193E081AC, v, p, s); }
    inline void SetVehicleColours(Vehicle v, int p, int s) { invoke<Void>(0x4F1D4BE3A7F24601, v, p, s); }
    inline void GetVehicleExtraColours(Vehicle v, int* pearl, int* wheel) { invoke<Void>(0x3BC4245933A166F7, v, pearl, wheel); }
    inline void SetVehicleExtraColours(Vehicle v, int pearl, int wheel) { invoke<Void>(0x2036F561ADD12E33, v, pearl, wheel); }
    inline BOOL GetIsVehiclePrimaryColourCustom(Vehicle v) { return invoke<BOOL>(0xF095C0405307B21B, v); }
    inline BOOL GetIsVehicleSecondaryColourCustom(Vehicle v) { return invoke<BOOL>(0x910A32E7AAD2656C, v); }
    inline void GetVehicleCustomPrimaryColour(Vehicle v, int* r, int* g, int* b) { invoke<Void>(0xB64CF2CCA9D95F52, v, r, g, b); }
    inline void GetVehicleCustomSecondaryColour(Vehicle v, int* r, int* g, int* b) { invoke<Void>(0x8389CD56CA8072DC, v, r, g, b); }
    inline void SetVehicleCustomPrimaryColour(Vehicle v, int r, int g, int b) { invoke<Void>(0x7141766F91D15BEA, v, r, g, b); }
    inline void SetVehicleCustomSecondaryColour(Vehicle v, int r, int g, int b) { invoke<Void>(0x36CED73BFED89754, v, r, g, b); }
    inline void SetVehicleWindowTint(Vehicle v, int tint) { invoke<Void>(0x57C51E6BAD752696, v, tint); }
    inline int GetVehicleWindowTint(Vehicle v) { return invoke<int>(0x0EE21293DAD47C95, v); }
    inline void SetVehicleNumberPlateTextIndex(Vehicle v, int idx) { invoke<Void>(0x9088EB5A43FFB0A1, v, idx); }
    inline int GetVehicleNumberPlateTextIndex(Vehicle v) { return invoke<int>(0xF11BC2DD9A3E7195, v); }
    inline const char* GetVehicleNumberPlateText(Vehicle v) { return invoke<const char*>(0x7CE1CCB9B293020E, v); }
    inline void SetVehicleNumberPlateText(Vehicle v, const char* txt) { invoke<Void>(0x95A88F0B409CDA47, v, txt); }
    inline void SetVehicleNeonLightEnabled(Vehicle v, int idx, BOOL toggle) { invoke<Void>(0x2AA720E4287BF269, v, idx, toggle); }
    inline BOOL IsVehicleNeonLightEnabled(Vehicle v, int idx) { return invoke<BOOL>(0x8C4B92553E4766A5, v, idx); }
    inline void SetVehicleNeonLightsColour(Vehicle v, int r, int g, int b) { invoke<Void>(0x8E0A582209A62695, v, r, g, b); }
    inline void GetVehicleNeonLightsColour(Vehicle v, int* r, int* g, int* b) { invoke<Void>(0x7619EEE8C886757F, v, r, g, b); }
    inline void GetVehicleTyreSmokeColor(Vehicle v, int* r, int* g, int* b) { invoke<Void>(0xB635392A4938B3C3, v, r, g, b); }
    inline void SetVehicleTyreSmokeColor(Vehicle v, int r, int g, int b) { invoke<Void>(0xB5BA80F839791C0F, v, r, g, b); }
    inline int GetVehicleLiveryCount(Vehicle v) { return invoke<int>(0x87B63E25A529D526, v); }
    inline int GetVehicleLivery(Vehicle v) { return invoke<int>(0x2BB9230590DA5E8A, v); }
    inline void SetVehicleLivery(Vehicle v, int l) { invoke<Void>(0x60BF608F1B8CD1B6, v, l); }
    inline BOOL DoesExtraExist(Vehicle v, int id) { return invoke<BOOL>(0x1262D55792428154, v, id); }
    inline BOOL IsVehicleExtraTurnedOn(Vehicle v, int id) { return invoke<BOOL>(0xD2E6822DBFD6C8BD, v, id); }
    inline void SetVehicleExtra(Vehicle v, int id, int toggle) { invoke<Void>(0x7EE3A3C5E4A40CC9, v, id, toggle); }

    // ---- later builds (build-gated) ----
    inline int  GetVehicleLivery2Count(Vehicle v) { return g_has505 ? invoke<int>(0x5ECB40269053C0D4, v) : 0; }
    inline int  GetVehicleLivery2(Vehicle v) { return g_has505 ? invoke<int>(0x60190048C0764A26, v) : -1; }
    inline void SetVehicleLivery2(Vehicle v, int l) { if (g_has505) invoke<Void>(0xA6D3A8750DC73270, v, l); }
    inline void GetVehicleExtraColour5(Vehicle v, int* c) { if (g_has505) invoke<Void>(0x7D1464D472D32136, v, c); else if (c) *c = 0; }
    inline void GetVehicleExtraColour6(Vehicle v, int* c) { if (g_has505) invoke<Void>(0xB7635E80A5C31BFF, v, c); else if (c) *c = 0; }
    inline void SetVehicleInteriorColor(Vehicle v, int c) { if (g_has505) invoke<Void>(0xF40DD601A65F7F19, v, c); }
    inline void SetVehicleDashboardColor(Vehicle v, int c) { if (g_has505) invoke<Void>(0x6089CDF6A57F326C, v, c); }
    inline int  GetVehicleXenonLightColorIndex(Vehicle v) { return g_has1604 ? invoke<int>(0x3DFF319A831E0CDB, v) : -1; }
    inline void SetVehicleXenonLightsColor(Vehicle v, int idx) { if (g_has1604) invoke<Void>(0xE41033B25D003A07, v, idx); }
}

// ============================================================================
// SMALL HELPERS
// ============================================================================
static Hash H(const char* s) { return N::GetHashKey(s); }

static void Notify(const char* text) {
    N::BeginTextCommandThefeedPost("STRING");
    N::AddTextComponentString(text);
    N::EndTextCommandThefeedPostTicker(FALSE, TRUE);
}

static float Dist(const Vector3& a, const Vector3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

static bool FiniteCoord(float v) { return v == v && std::fabs(v) < 8000.0f; }

static int ClampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---- in-game time, as absolute minutes (differences are what matter) ----
static int64_t DaysFromCivil(int y, int m, int d) {          // m 1..12
    y -= (m <= 2) ? 1 : 0;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int mp = (m + 9) % 12;                                    // March = 0
    int doy = (153 * mp + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}
static int64_t GameMinutes() {
    int y  = ClampInt(N::GetClockYear(), 1900, 3000);
    int mo = ClampInt(N::GetClockMonth() + 1, 1, 12);         // GTA months are 0-based
    int d  = ClampInt(N::GetClockDayOfMonth(), 1, 31);
    int h  = ClampInt(N::GetClockHours(), 0, 23);
    int mi = ClampInt(N::GetClockMinutes(), 0, 59);
    return DaysFromCivil(y, mo, d) * 1440 + h * 60 + mi;
}

// ============================================================================
// SAVED DATA MODEL + TEXT FORMAT
// ============================================================================
static const int kModSlots = 50;

struct VehData {                                     // everything about the car except where it is
    int  mods[kModSlots];
    bool turbo, smoke, xenon;
    int  wheelType;
    bool customTyres, canBurst;
    int  pCol, sCol, pearl, wheelCol, intCol, dashCol;
    bool primCustom, secCustom;
    int  pc[3], sc[3];
    int  tint, plateIdx;
    char plate[9];
    bool neon[4];
    int  neonRGB[3], smokeRGB[3];
    int  xenonCol;                                   // 0..12, -1 = default
    int  livery, livery2;                            // -1 = none
    int  extrasExist, extrasOn;                      // bit (n-1) for extra n, n = 1..14
    VehData() { Reset(); }
    void Reset() {
        for (int i = 0; i < kModSlots; ++i) mods[i] = -1;
        turbo = smoke = xenon = false;
        wheelType = 0; customTyres = false; canBurst = true;
        pCol = sCol = pearl = wheelCol = intCol = dashCol = 0;
        primCustom = secCustom = false;
        for (int i = 0; i < 3; ++i) { pc[i] = sc[i] = 0; neonRGB[i] = 255; smokeRGB[i] = 254; }
        tint = 0; plateIdx = 0; plate[0] = '\0'; plate[8] = '\0';
        for (int i = 0; i < 4; ++i) neon[i] = false;
        xenonCol = -1; livery = livery2 = -1; extrasExist = extrasOn = 0;
    }
};

struct Rec {
    // ---- saved ----
    std::string id;
    uint32_t owner = 0, model = 0;
    float x = 0, y = 0, z = 0, h = 0;
    VehData d;
    // ---- runtime only ----
    Vehicle veh = 0;
    Blip    blip = 0;
    int     stage = 0;                // 0 idle, 1 model requested, 2 created / waiting for ground
    DWORD   stageDeadline = 0, nextSpawnTry = 0;
    bool    wasInside = false, badModel = false, dirty = false;
    int64_t leftAt = -1;              // in-game minutes when the player last left the car
    DWORD   lastChange = 0;
    std::string lastText;
    VehData pending;
};

static std::string I(long long v) { char b[32]; std::snprintf(b, sizeof(b), "%lld", v); return b; }
static std::string Fl(float v) { char b[40]; std::snprintf(b, sizeof(b), "%.4f", (double)v); return b; }
static std::string Hex8(uint32_t v) { char b[16]; std::snprintf(b, sizeof(b), "%08X", (unsigned)v); return b; }
static std::string List(const int* a, int n) {
    std::string s;
    for (int i = 0; i < n; ++i) { if (i) s += ','; s += I(a[i]); }
    return s;
}
static void KV(std::string& s, const char* k, const std::string& v) { s += k; s += '='; s += v; s += '\n'; }

// Everything about the car's parts (this is what is compared to detect a customisation change).
static std::string ModsToText(const VehData& d) {
    std::string s;
    KV(s, "mods", List(d.mods, kModSlots));
    int t[3] = { d.turbo, d.smoke, d.xenon };               KV(s, "toggles", List(t, 3));
    int w[3] = { d.wheelType, d.customTyres, d.canBurst };  KV(s, "wheel", List(w, 3));
    int c[6] = { d.pCol, d.sCol, d.pearl, d.wheelCol, d.intCol, d.dashCol }; KV(s, "colours", List(c, 6));
    int p[4] = { d.primCustom, d.pc[0], d.pc[1], d.pc[2] }; KV(s, "custom1", List(p, 4));
    int q[4] = { d.secCustom, d.sc[0], d.sc[1], d.sc[2] };  KV(s, "custom2", List(q, 4));
    int pl[2] = { d.tint, d.plateIdx };                     KV(s, "tint_plate", List(pl, 2));
    KV(s, "plate", d.plate);
    int n[4] = { d.neon[0], d.neon[1], d.neon[2], d.neon[3] }; KV(s, "neon", List(n, 4));
    KV(s, "neoncol", List(d.neonRGB, 3));
    KV(s, "smokecol", List(d.smokeRGB, 3));
    KV(s, "xenoncol", I(d.xenonCol));
    int l[2] = { d.livery, d.livery2 };                     KV(s, "livery", List(l, 2));
    int e[2] = { d.extrasExist, d.extrasOn };               KV(s, "extras", List(e, 2));
    return s;
}

static std::string RecToText(const Rec& r) {
    std::string s = "PVSAVE 1\n";
    KV(s, "id", r.id);
    KV(s, "owner", Hex8(r.owner));
    KV(s, "model", Hex8(r.model));
    KV(s, "x", Fl(r.x)); KV(s, "y", Fl(r.y)); KV(s, "z", Fl(r.z)); KV(s, "h", Fl(r.h));
    s += ModsToText(r.d);
    return s;
}

// ---- strict parsing helpers ----
static bool ParseLL(const std::string& v, long long& out) {
    if (v.empty() || v.size() > 20) return false;
    char* end = nullptr;
    errno = 0;
    long long x = std::strtoll(v.c_str(), &end, 10);
    if (end == v.c_str() || *end != '\0') return false;
    out = x;
    return true;
}
static bool ParseF(const std::string& v, float& out) {
    if (v.empty() || v.size() > 32) return false;
    char* end = nullptr;
    double x = std::strtod(v.c_str(), &end);
    if (end == v.c_str() || *end != '\0' || !(x == x) || std::fabs(x) > 1.0e7) return false;
    out = (float)x;
    return true;
}
static bool ParseHex(const std::string& v, uint32_t& out) {
    if (v.empty() || v.size() > 8) return false;
    char* end = nullptr;
    unsigned long x = std::strtoul(v.c_str(), &end, 16);
    if (end == v.c_str() || *end != '\0') return false;
    out = (uint32_t)x;
    return true;
}
// exactly n comma separated integers, each within [lo, hi]
static bool ParseList(const std::string& v, int* out, int n, int lo, int hi) {
    size_t pos = 0;
    for (int i = 0; i < n; ++i) {
        size_t comma = v.find(',', pos);
        std::string tok = v.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        long long x = 0;
        if (!ParseLL(tok, x) || x < lo || x > hi) return false;
        out[i] = (int)x;
        if (comma == std::string::npos) { pos = v.size() + 1; if (i != n - 1) return false; }
        else pos = comma + 1;
    }
    return pos == v.size() + 1;
}
static bool SafeId(const std::string& id) {
    if (id.empty() || id.size() > 40) return false;
    for (size_t i = 0; i < id.size(); ++i) {
        unsigned char c = (unsigned char)id[i];
        if (!(std::isalnum(c) || c == '_' || c == '-')) return false;
    }
    return true;
}

// Returns false for anything that is not a well-formed, plausible save file.
static bool ParseRec(const std::string& text, Rec& r, std::string& why) {
    Rec out;
    bool header = false, haveModel = false, haveOwner = false, haveId = false;
    bool gotX = false, gotY = false, gotZ = false, gotH = false;
    size_t pos = 0;
    int lineNo = 0;
    while (pos <= text.size() && lineNo < 400) {
        size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = (nl == std::string::npos) ? text.size() + 1 : nl + 1;
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        ++lineNo;
        if (line.empty()) continue;
        if (!header) { if (line != "PVSAVE 1") { why = "missing PVSAVE 1 header"; return false; } header = true; continue; }
        size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;                  // unknown junk line: ignore
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        VehData& d = out.d;
        long long x = 0;
        bool ok = true;
        if (k == "id") { out.id = v; haveId = SafeId(v); ok = haveId; }
        else if (k == "owner") { ok = ParseHex(v, out.owner); haveOwner = ok && out.owner != 0; }
        else if (k == "model") { ok = ParseHex(v, out.model); haveModel = ok && out.model != 0; }
        else if (k == "x") { ok = ParseF(v, out.x) && FiniteCoord(out.x); gotX = ok; }
        else if (k == "y") { ok = ParseF(v, out.y) && FiniteCoord(out.y); gotY = ok; }
        else if (k == "z") { ok = ParseF(v, out.z) && FiniteCoord(out.z); gotZ = ok; }
        else if (k == "h") { ok = ParseF(v, out.h) && out.h > -721.0f && out.h < 721.0f; gotH = ok; }
        else if (k == "mods") ok = ParseList(v, d.mods, kModSlots, -1, 4096);
        else if (k == "toggles") { int a[3]; ok = ParseList(v, a, 3, 0, 1); if (ok) { d.turbo = a[0]; d.smoke = a[1]; d.xenon = a[2]; } }
        else if (k == "wheel") { int a[3]; ok = ParseList(v, a, 3, 0, 64) && a[0] <= 12; if (ok) { d.wheelType = a[0]; d.customTyres = a[1] != 0; d.canBurst = a[2] != 0; } }
        else if (k == "colours") { int a[6]; ok = ParseList(v, a, 6, 0, 255); if (ok) { d.pCol = a[0]; d.sCol = a[1]; d.pearl = a[2]; d.wheelCol = a[3]; d.intCol = a[4]; d.dashCol = a[5]; } }
        else if (k == "custom1") { int a[4]; ok = ParseList(v, a, 4, 0, 255) && a[0] <= 1; if (ok) { d.primCustom = a[0] != 0; d.pc[0] = a[1]; d.pc[1] = a[2]; d.pc[2] = a[3]; } }
        else if (k == "custom2") { int a[4]; ok = ParseList(v, a, 4, 0, 255) && a[0] <= 1; if (ok) { d.secCustom = a[0] != 0; d.sc[0] = a[1]; d.sc[1] = a[2]; d.sc[2] = a[3]; } }
        else if (k == "tint_plate") { int a[2]; ok = ParseList(v, a, 2, 0, 16); if (ok) { d.tint = a[0]; d.plateIdx = a[1]; } }
        else if (k == "plate") {
            std::string p;
            for (size_t i = 0; i < v.size() && p.size() < 8; ++i) {
                unsigned char c = (unsigned char)v[i];
                if (std::isalnum(c) || c == ' ') p += (char)c;
            }
            std::strncpy(d.plate, p.c_str(), 8); d.plate[8] = '\0';
        }
        else if (k == "neon") { int a[4]; ok = ParseList(v, a, 4, 0, 1); if (ok) for (int i = 0; i < 4; ++i) d.neon[i] = a[i] != 0; }
        else if (k == "neoncol") ok = ParseList(v, d.neonRGB, 3, 0, 255);
        else if (k == "smokecol") ok = ParseList(v, d.smokeRGB, 3, 0, 255);
        else if (k == "xenoncol") { ok = ParseLL(v, x) && x >= -1 && x <= 12; if (ok) d.xenonCol = (int)x; }
        else if (k == "livery") { int a[2]; ok = ParseList(v, a, 2, -1, 4096); if (ok) { d.livery = a[0]; d.livery2 = a[1]; } }
        else if (k == "extras") { int a[2]; ok = ParseList(v, a, 2, 0, 16383); if (ok) { d.extrasExist = a[0]; d.extrasOn = a[1]; } }
        // unknown keys are ignored (forward compatibility)
        if (!ok) { why = "bad value for '" + k + "'"; return false; }
    }
    if (!header) { why = "empty file"; return false; }
    if (!haveId || !haveOwner || !haveModel || !gotX || !gotY || !gotZ || !gotH) { why = "missing required field"; return false; }
    r = out;
    return true;
}

// ============================================================================
// FILES (one .dat per car)
// ============================================================================
static std::string RecPath(const std::string& id) { return g_dir + "\\" + id + ".dat"; }

static bool EnsureDir() {
    DWORD a = GetFileAttributesA(g_dir.c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) return true;
    return CreateDirectoryA(g_dir.c_str(), nullptr) != 0;
}

static bool ReadWholeFile(const std::string& path, std::string& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f.is_open()) return false;
    char buf[4096];
    out.clear();
    while (f.read(buf, sizeof(buf)) || f.gcount() > 0) {
        out.append(buf, (size_t)f.gcount());
        if (out.size() > 65536) return false;               // far larger than any real save file
    }
    return true;
}

// temp file + replace, so a crash or full disk can never leave a half-written save
static bool WriteAtomic(const std::string& path, const std::string& text) {
    std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp.c_str(), std::ios::binary | std::ios::trunc);
        if (!f.is_open()) return false;
        f.write(text.data(), (std::streamsize)text.size());
        f.flush();
        if (!f.good()) { f.close(); DeleteFileA(tmp.c_str()); return false; }
    }
    if (!MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileA(tmp.c_str());
        return false;
    }
    return true;
}

static std::vector<Rec> g_recs;

static bool SaveRec(const Rec& r) { return WriteAtomic(RecPath(r.id), RecToText(r)); }

static void LoadAll() {
    g_recs.clear();
    if (!EnsureDir()) { Log("[Files] could not create " + g_dir); return; }
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((g_dir + "\\*.dat").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) { Log("[Files] no saved vehicles yet"); return; }
    int files = 0, loaded = 0, bad = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (++files > Cfg::kMaxSavedVehicles * 2) break;
        std::string name = fd.cFileName;
        if (name.size() < 5 || name.substr(name.size() - 4) != ".dat") continue;
        std::string stem = name.substr(0, name.size() - 4);
        std::string text, why;
        Rec r;
        if (!SafeId(stem) || !ReadWholeFile(RecPath(stem), text) || !ParseRec(text, r, why) || r.id != stem) {
            ++bad;
            Log("[Files] skipped " + name + (why.empty() ? "" : " (" + why + ")"));
            continue;
        }
        if ((int)g_recs.size() >= Cfg::kMaxSavedVehicles) break;
        g_recs.push_back(r);
        ++loaded;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    Log("[Files] loaded " + std::to_string(loaded) + " saved vehicle(s), skipped " + std::to_string(bad));
}

static std::string NewId(uint32_t owner, uint32_t model) {
    static unsigned counter = 0;
    for (int tries = 0; tries < 50; ++tries) {
        uint32_t v = (uint32_t)GetTickCount() ^ (++counter * 2654435761u) ^ owner ^ (model * 31u) ^ (uint32_t)(tries * 977);
        std::string id = "pv" + Hex8(v);
        if (GetFileAttributesA(RecPath(id).c_str()) == INVALID_FILE_ATTRIBUTES) return id;
    }
    return "";
}

// ============================================================================
// READING / APPLYING A CAR'S PARTS
// ============================================================================
static int NormXenon(int xc) { return (xc >= 0 && xc <= 12) ? xc : -1; }

static void CaptureVeh(Vehicle v, VehData& d) {
    d.Reset();
    N::SetVehicleModKit(v, 0);
    for (int i = 0; i < kModSlots; ++i) {
        if (i >= 17 && i <= 22) continue;                       // toggle slots
        if (N::GetNumVehicleMods(v, i) > 0) d.mods[i] = N::GetVehicleMod(v, i);
    }
    d.turbo = N::IsToggleModOn(v, 18) != 0;
    d.smoke = N::IsToggleModOn(v, 20) != 0;
    d.xenon = N::IsToggleModOn(v, 22) != 0;
    d.wheelType = ClampInt(N::GetVehicleWheelType(v), 0, 12);
    d.customTyres = N::GetVehicleModVariation(v, 23) != 0;
    d.canBurst = N::GetVehicleTyresCanBurst(v) != 0;
    N::GetVehicleColours(v, &d.pCol, &d.sCol);
    N::GetVehicleExtraColours(v, &d.pearl, &d.wheelCol);
    N::GetVehicleExtraColour5(v, &d.intCol);
    N::GetVehicleExtraColour6(v, &d.dashCol);
    d.pCol = ClampInt(d.pCol, 0, 255); d.sCol = ClampInt(d.sCol, 0, 255);
    d.pearl = ClampInt(d.pearl, 0, 255); d.wheelCol = ClampInt(d.wheelCol, 0, 255);
    d.intCol = ClampInt(d.intCol, 0, 255); d.dashCol = ClampInt(d.dashCol, 0, 255);
    d.primCustom = N::GetIsVehiclePrimaryColourCustom(v) != 0;
    if (d.primCustom) N::GetVehicleCustomPrimaryColour(v, &d.pc[0], &d.pc[1], &d.pc[2]);
    d.secCustom = N::GetIsVehicleSecondaryColourCustom(v) != 0;
    if (d.secCustom) N::GetVehicleCustomSecondaryColour(v, &d.sc[0], &d.sc[1], &d.sc[2]);
    for (int i = 0; i < 3; ++i) { d.pc[i] = ClampInt(d.pc[i], 0, 255); d.sc[i] = ClampInt(d.sc[i], 0, 255); }
    d.tint = ClampInt(N::GetVehicleWindowTint(v), 0, 16);
    d.plateIdx = ClampInt(N::GetVehicleNumberPlateTextIndex(v), 0, 16);
    const char* pt = N::GetVehicleNumberPlateText(v);
    if (pt) {
        size_t n = 0;
        for (; n < 8 && pt[n]; ++n) { unsigned char c = (unsigned char)pt[n]; d.plate[n] = (std::isalnum(c) || c == ' ') ? (char)c : ' '; }
        d.plate[n] = '\0';
    }
    for (int i = 0; i < 4; ++i) d.neon[i] = N::IsVehicleNeonLightEnabled(v, i) != 0;
    N::GetVehicleNeonLightsColour(v, &d.neonRGB[0], &d.neonRGB[1], &d.neonRGB[2]);
    N::GetVehicleTyreSmokeColor(v, &d.smokeRGB[0], &d.smokeRGB[1], &d.smokeRGB[2]);
    for (int i = 0; i < 3; ++i) { d.neonRGB[i] = ClampInt(d.neonRGB[i], 0, 255); d.smokeRGB[i] = ClampInt(d.smokeRGB[i], 0, 255); }
    d.xenonCol = NormXenon(N::GetVehicleXenonLightColorIndex(v));
    if (N::GetVehicleLiveryCount(v) > 0) d.livery = ClampInt(N::GetVehicleLivery(v), -1, 4096);
    if (N::GetVehicleLivery2Count(v) > 0) d.livery2 = ClampInt(N::GetVehicleLivery2(v), -1, 4096);
    for (int i = 1; i <= 14; ++i) {
        if (!N::DoesExtraExist(v, i)) continue;
        d.extrasExist |= 1 << (i - 1);
        if (N::IsVehicleExtraTurnedOn(v, i)) d.extrasOn |= 1 << (i - 1);
    }
}

static void ApplyVeh(Vehicle v, const VehData& d) {
    N::SetVehicleModKit(v, 0);
    N::SetVehicleWheelType(v, d.wheelType);                    // wheel type first, wheel mods after
    for (int i = 0; i < kModSlots; ++i) {
        if (i >= 17 && i <= 22) continue;
        int n = N::GetNumVehicleMods(v, i);
        if (n <= 0) continue;
        int idx = d.mods[i];
        if (idx >= n) idx = -1;
        BOOL var = (i == 23 || i == 24) ? (BOOL)d.customTyres : FALSE;
        N::SetVehicleMod(v, i, idx, var);
    }
    N::ToggleVehicleMod(v, 18, d.turbo);
    N::ToggleVehicleMod(v, 20, d.smoke);
    N::ToggleVehicleMod(v, 22, d.xenon);
    N::SetVehicleTyresCanBurst(v, d.canBurst);
    N::SetVehicleColours(v, d.pCol, d.sCol);
    N::SetVehicleExtraColours(v, d.pearl, d.wheelCol);
    if (d.primCustom) N::SetVehicleCustomPrimaryColour(v, d.pc[0], d.pc[1], d.pc[2]);
    if (d.secCustom) N::SetVehicleCustomSecondaryColour(v, d.sc[0], d.sc[1], d.sc[2]);
    N::SetVehicleInteriorColor(v, d.intCol);
    N::SetVehicleDashboardColor(v, d.dashCol);
    N::SetVehicleWindowTint(v, d.tint);
    N::SetVehicleNumberPlateTextIndex(v, d.plateIdx);
    if (d.plate[0]) N::SetVehicleNumberPlateText(v, d.plate);
    for (int i = 0; i < 4; ++i) N::SetVehicleNeonLightEnabled(v, i, d.neon[i]);
    if (d.neon[0] || d.neon[1] || d.neon[2] || d.neon[3]) N::SetVehicleNeonLightsColour(v, d.neonRGB[0], d.neonRGB[1], d.neonRGB[2]);
    if (d.smoke) N::SetVehicleTyreSmokeColor(v, d.smokeRGB[0], d.smokeRGB[1], d.smokeRGB[2]);
    if (d.xenonCol >= 0) N::SetVehicleXenonLightsColor(v, d.xenonCol);
    int lc = N::GetVehicleLiveryCount(v);
    if (lc > 0 && d.livery >= 0 && d.livery < lc) N::SetVehicleLivery(v, d.livery);
    int lc2 = N::GetVehicleLivery2Count(v);
    if (lc2 > 0 && d.livery2 >= 0 && d.livery2 < lc2) N::SetVehicleLivery2(v, d.livery2);
    for (int i = 1; i <= 14; ++i) {
        int bit = 1 << (i - 1);
        if (!(d.extrasExist & bit) || !N::DoesExtraExist(v, i)) continue;
        N::SetVehicleExtra(v, i, (d.extrasOn & bit) ? 0 : 1);   // the native's flag means "hide"
    }
}

// ============================================================================
// RUNTIME STATE
// ============================================================================
static uint32_t g_curChar = 0;
static bool     g_wasLoading = false, g_deadLatched = false;
static DWORD    g_midTick = 0, g_slowTick = 0;
static DWORD    g_eStart = 0, g_qStart = 0;
static bool     g_eFired = false, g_qFired = false;
static int      g_nearIdx = -1;                       // nearest saved car of the current character, -1 none
static bool     g_saveFailNotified = false;

static bool ValidVeh(const Rec& r) {
    return r.veh != 0 && N::DoesEntityExist(r.veh) && N::GetEntityModel(r.veh) == (Hash)r.model;
}

static bool AnyPedInVehicle(Vehicle v) {
    for (int seat = -1; seat <= 6; ++seat)
        if (!N::IsVehicleSeatFree(v, seat)) return true;
    return false;
}

static int BlipColourFor(uint32_t owner) {
    if (owner == kMichael)  return Cfg::kBlipMichael;
    if (owner == kFranklin) return Cfg::kBlipFranklin;
    if (owner == kTrevor)   return Cfg::kBlipTrevor;
    return Cfg::kBlipOther;
}

static void RemoveBlipOf(Rec& r) {
    if (r.blip) {
        if (N::DoesBlipExist(r.blip)) { Blip b = r.blip; N::RemoveBlip(&b); }
        r.blip = 0;
    }
}

static void EnsureBlipOf(Rec& r) {
    if (r.blip && N::DoesBlipExist(r.blip)) return;
    r.blip = 0;
    if (!ValidVeh(r)) return;
    Blip b = N::AddBlipForEntity(r.veh);
    if (!b) return;
    N::SetBlipSprite(b, Cfg::kBlipSprite);
    N::SetBlipColour(b, BlipColourFor(r.owner));
    N::SetBlipAsShortRange(b, TRUE);
    N::BeginTextCommandSetBlipName("STRING");
    N::AddTextComponentString("Personal Vehicle");
    N::EndTextCommandSetBlipName(b);
    r.blip = b;
}

// Removes the car from the world (it will respawn at its saved spot when you are near it).
static void DeleteVehOf(Rec& r) {
    RemoveBlipOf(r);
    if (r.stage == 1) N::SetModelAsNoLongerNeeded((Hash)r.model);
    if (r.veh && N::DoesEntityExist(r.veh)) {
        Vehicle v = r.veh;
        N::SetEntityAsMissionEntity(v, TRUE, TRUE);
        N::DeleteVehicle(&v);
    }
    r.veh = 0; r.stage = 0; r.leftAt = -1; r.wasInside = false; r.dirty = false; r.lastText.clear();
}

// ============================================================================
// SPAWNING (non-blocking: model request -> create (frozen) -> wait for ground -> release)
// ============================================================================
static int CountSpawned() {
    int n = 0;
    for (size_t i = 0; i < g_recs.size(); ++i) if (g_recs[i].veh) ++n;
    return n;
}

static bool SpawnSpotBlocked(const Rec& r) {
    Vehicle c = N::GetClosestVehicle(r.x, r.y, r.z, 2.5f, 0, 70);
    if (!c) return false;
    for (size_t i = 0; i < g_recs.size(); ++i) if (g_recs[i].veh == c) return false;   // that is one of ours
    return true;                                                                          // somebody else's car is parked there
}

static void StartSpawn(Rec& r, DWORD now) {
    if (r.badModel || r.stage != 0 || now < r.nextSpawnTry) return;
    Hash m = (Hash)r.model;
    if (!N::IsModelInCdimage(m) || !N::IsModelAVehicle(m)) {
        r.badModel = true;
        Log("[Spawn] model " + Hex8(r.model) + " of " + r.id + " is not installed in this game; skipped.");
        return;
    }
    if (SpawnSpotBlocked(r)) { r.nextSpawnTry = now + 4000; return; }
    N::RequestModel(m);
    r.stage = 1;
    r.stageDeadline = now + 6000;
}

static void AdvanceSpawn(Rec& r, DWORD now, const Vector3& pp) {
    if (r.stage == 0) return;
    Vector3 spot = MakeVec3(r.x, r.y, r.z);
    float d = Dist(pp, spot);
    Hash m = (Hash)r.model;

    if (r.stage == 1) {
        if (d > Cfg::kSpawnRadius + 80.0f) { N::SetModelAsNoLongerNeeded(m); r.stage = 0; return; }   // player left meanwhile
        if (N::HasModelLoaded(m)) {
            Vehicle v = N::CreateVehicle(m, r.x, r.y, r.z, r.h, FALSE, FALSE);
            N::SetModelAsNoLongerNeeded(m);
            if (!v) { r.stage = 0; r.nextSpawnTry = now + 10000; Log("[Spawn] CREATE_VEHICLE failed for " + r.id); return; }
            N::SetEntityAsMissionEntity(v, TRUE, TRUE);
            N::SetVehicleHasBeenOwnedByPlayer(v, TRUE);
            N::SetVehicleNeedsToBeHotwired(v, FALSE);
            N::FreezeEntityPosition(v, TRUE);                 // held until the ground below has loaded
            ApplyVeh(v, r.d);
            r.veh = v;
            r.stage = 2;
            r.stageDeadline = now + 5000;
            return;
        }
        if (now > r.stageDeadline) { N::SetModelAsNoLongerNeeded(m); r.stage = 0; r.nextSpawnTry = now + 15000; Log("[Spawn] model load timed out for " + r.id); }
        return;
    }

    // stage 2
    if (!ValidVeh(r)) { r.veh = 0; r.stage = 0; return; }
    if (d > Cfg::kSpawnRadius + 150.0f) { DeleteVehOf(r); return; }          // never reached the ground and you left: try again later
    N::RequestCollisionAtCoord(r.x, r.y, r.z);
    if (N::HasCollisionLoadedAroundEntity(r.veh) || d < 300.0f) {             // within 30 m the ground is always loaded
        N::SetVehicleOnGroundProperly(r.veh);
        N::FreezeEntityPosition(r.veh, FALSE);
        VehData actual;
        CaptureVeh(r.veh, actual);
        r.lastText = ModsToText(actual);                                      // so what the game actually applied is the baseline
        r.stage = 0;
        r.leftAt = -1;
        Log("[Spawn] " + r.id + " spawned.");
    }
}

// ============================================================================
// CUSTOMISATION TRACKING
// ============================================================================
static void FlushDirty(Rec& r) {
    if (!r.dirty) return;
    r.dirty = false;
    r.d = r.pending;
    if (SaveRec(r)) Log("[Save] updated parts of " + r.id);
    else {
        Log("[Save] FAILED to write " + r.id);
        if (!g_saveFailNotified) { g_saveFailNotified = true; Notify("~r~Personal Vehicles:~s~ could not write the save file."); }
    }
}

static void TrackCustomisation(Rec& r, DWORD now) {
    VehData cur;
    CaptureVeh(r.veh, cur);
    std::string t = ModsToText(cur);
    if (t != r.lastText) { r.lastText = t; r.pending = cur; r.dirty = true; r.lastChange = now; }
    if (r.dirty && now - r.lastChange >= Cfg::kCustomiseSettleMs) FlushDirty(r);
}

// ============================================================================
// PERIODIC LOGIC
// ============================================================================
static int NearestManaged(const Vector3& pp, float reach) {
    int best = -1;
    float bestD = reach;
    for (size_t i = 0; i < g_recs.size(); ++i) {
        Rec& r = g_recs[i];
        if (r.owner != g_curChar || !ValidVeh(r)) continue;
        float d = Dist(pp, N::GetEntityCoords(r.veh, TRUE));
        if (d < bestD) { bestD = d; best = (int)i; }
    }
    return best;
}

static void MidTick(DWORD now, const Vector3& pp) {
    for (size_t i = 0; i < g_recs.size(); ++i) {
        Rec& r = g_recs[i];
        if (r.stage != 0 && r.owner == g_curChar) AdvanceSpawn(r, now, pp);
    }
    g_nearIdx = NearestManaged(pp, Cfg::kReach);
}

static void SlowTick(DWORD now, const Vector3& pp, Vehicle playerVeh) {
    int64_t gm = GameMinutes();
    for (size_t i = 0; i < g_recs.size(); ++i) {
        Rec& r = g_recs[i];

        // forget handles that no longer point at our car (despawned, wrong entity, new session)
        if (r.veh && r.stage != 2 && !ValidVeh(r)) { RemoveBlipOf(r); r.veh = 0; r.stage = 0; r.leftAt = -1; r.wasInside = false; r.dirty = false; }

        if (r.owner != g_curChar) {                                    // another character's car
            if (r.stage == 1) { N::SetModelAsNoLongerNeeded((Hash)r.model); r.stage = 0; }
            if (r.veh) {
                RemoveBlipOf(r);
                if (ValidVeh(r) && !AnyPedInVehicle(r.veh) &&
                    Dist(pp, N::GetEntityCoords(r.veh, TRUE)) > Cfg::kOtherCharDeleteDist) DeleteVehOf(r);
                else if (!ValidVeh(r)) { r.veh = 0; r.stage = 0; }
            }
            continue;
        }

        Vector3 spot = MakeVec3(r.x, r.y, r.z);
        float dSpot = Dist(pp, spot);

        if (!r.veh) {                                                  // not in the world: spawn when near its spot
            RemoveBlipOf(r);
            if (dSpot <= Cfg::kSpawnRadius && CountSpawned() < Cfg::kMaxSpawnedAtOnce) StartSpawn(r, now);
            continue;
        }
        if (r.stage != 0) continue;                                    // still being created

        if (!ValidVeh(r)) continue;
        Vector3 vp = N::GetEntityCoords(r.veh, TRUE);
        float dVeh = Dist(pp, vp);

        if (N::IsEntityDead(r.veh)) {                                  // destroyed: remove the wreck once you are away -> it respawns
            RemoveBlipOf(r);
            if (dVeh > Cfg::kAbandonedWreckDist) { Log("[World] wreck of " + r.id + " removed; it will respawn at its saved spot."); DeleteVehOf(r); }
            continue;
        }

        bool inside = (playerVeh != 0 && playerVeh == r.veh);
        if (inside) {
            RemoveBlipOf(r);                                           // no icon needed while you drive it
            r.wasInside = true;
            TrackCustomisation(r, now);
            continue;
        }

        if (r.wasInside) {                                             // you just got out
            r.wasInside = false;
            r.leftAt = gm;
            FlushDirty(r);
        }

        if (dSpot <= Cfg::kSpawnRadius || dVeh <= Cfg::kSpawnRadius) EnsureBlipOf(r); else RemoveBlipOf(r);

        // 10 in-game hours away from its saved spot -> goes back to its default place
        if (Dist(vp, spot) <= 20.0f) {
            r.leftAt = gm;                                             // parked at home: timer stays reset
        } else {
            if (r.leftAt < 0) r.leftAt = gm;
            int64_t away = gm - r.leftAt;
            if (away < 0) { r.leftAt = gm; away = 0; }                 // the clock was set back
            if (away >= (int64_t)Cfg::kReturnToDefaultHours * 60 && dVeh > 100.0f && !AnyPedInVehicle(r.veh)) {
                Log("[World] " + r.id + " returned to its saved spot after " + std::to_string((long long)(away / 60)) + " game hours.");
                DeleteVehOf(r);                                        // respawns at the saved spot when you are near it
            }
        }
    }
}

// Death or arrest: every personal car goes back to its saved spot.
static void OnDeathOrArrest() {
    Log("[World] death/arrest: personal cars return to their saved spots");
    for (size_t i = 0; i < g_recs.size(); ++i) DeleteVehOf(g_recs[i]);
}

static void OnLoadFinished() {
    Log("[World] a loading screen finished: forgetting runtime handles");
    for (size_t i = 0; i < g_recs.size(); ++i) {
        Rec& r = g_recs[i];
        r.veh = 0; r.blip = 0; r.stage = 0; r.leftAt = -1; r.wasInside = false; r.dirty = false;
    }
    g_eStart = g_qStart = 0; g_eFired = g_qFired = false;
}

// ============================================================================
// SAVE / UNSAVE ACTIONS
// ============================================================================
static void PlayKeyFob(Ped ped, Vehicle v) {
    const char* dict = "anim@mp_player_intmenu@key_fob@";
    N::RequestAnimDict(dict);
    DWORD t0 = GetTickCount();
    while (!N::HasAnimDictLoaded(dict) && GetTickCount() - t0 < 1000) WAIT(0);          // bounded wait
    if (N::HasAnimDictLoaded(dict)) N::TaskPlayAnim(ped, dict, "fob_click", 8.0f, -8.0f, 1000, 48, 0.0f, FALSE, FALSE, FALSE);
    if (v && N::DoesEntityExist(v)) N::StartVehicleHorn(v, 200, H("HELDDOWN"), FALSE);
}

static std::string DisplayName(Hash model) {
    const char* dn = N::GetDisplayNameFromVehicleModel(model);
    if (!dn || !dn[0]) return "vehicle";
    const char* t = N::GetLabelText(dn);
    return (t && std::strcmp(t, "NULL") != 0) ? std::string(t) : std::string(dn);
}

static void DoSave(Ped ped, const Vector3& pp) {
    int idx = NearestManaged(pp, Cfg::kReach);
    Vehicle target = 0;
    if (idx >= 0) target = g_recs[idx].veh;
    else target = N::GetClosestVehicle(pp.x, pp.y, pp.z, Cfg::kReach, 0, 70);
    if (!target || !N::DoesEntityExist(target)) { Notify("~y~Personal Vehicles:~s~ no vehicle within reach."); return; }

    for (size_t i = 0; i < g_recs.size(); ++i)
        if (g_recs[i].veh == target && g_recs[i].owner != g_curChar) { Notify("~y~Personal Vehicles:~s~ that car belongs to another character."); return; }

    Hash model = N::GetEntityModel(target);
    if (!N::IsModelInCdimage(model) || !N::IsModelAVehicle(model)) { Notify("~r~Personal Vehicles:~s~ this vehicle can't be saved."); return; }
    if (N::GetVehicleClass(target) == 21) { Notify("~y~Personal Vehicles:~s~ trains can't be saved."); return; }
    if (idx < 0 && !N::IsVehicleSeatFree(target, -1)) { Notify("~y~Personal Vehicles:~s~ someone is driving that vehicle."); return; }
    if (idx < 0 && (int)g_recs.size() >= Cfg::kMaxSavedVehicles) { Notify("~r~Personal Vehicles:~s~ save limit reached."); return; }

    Vector3 vp = N::GetEntityCoords(target, TRUE);
    float hd = N::GetEntityHeading(target);
    if (!FiniteCoord(vp.x) || !FiniteCoord(vp.y) || !FiniteCoord(vp.z)) return;

    PlayKeyFob(ped, target);
    if (!N::DoesEntityExist(target)) return;                                   // (it could vanish during the short animation wait)

    if (idx >= 0) {                                                            // refresh an existing save: new spot + parts
        Rec& r = g_recs[idx];
        r.x = vp.x; r.y = vp.y; r.z = vp.z; r.h = hd;
        CaptureVeh(target, r.d);
        r.lastText = ModsToText(r.d);
        r.dirty = false;
        if (SaveRec(r)) Notify("~g~Personal Vehicle updated:~s~ new spot and parts saved.");
        else Notify("~r~Personal Vehicles:~s~ could not write the save file.");
        return;
    }

    Rec r;
    r.id = NewId(g_curChar, (uint32_t)model);
    if (r.id.empty()) { Notify("~r~Personal Vehicles:~s~ could not create a save file name."); return; }
    r.owner = g_curChar; r.model = (uint32_t)model;
    r.x = vp.x; r.y = vp.y; r.z = vp.z; r.h = hd;
    CaptureVeh(target, r.d);
    r.lastText = ModsToText(r.d);
    if (!EnsureDir() || !SaveRec(r)) {
        Log("[Save] FAILED to create " + r.id);
        Notify("~r~Personal Vehicles:~s~ could not write the save file (is the game folder writable?).");
        return;
    }
    N::SetEntityAsMissionEntity(target, TRUE, TRUE);
    N::SetVehicleHasBeenOwnedByPlayer(target, TRUE);
    r.veh = target;
    g_recs.push_back(r);
    Log("[Save] created " + r.id + " (" + Hex8(r.owner) + ", model " + Hex8(r.model) + ")");
    std::string msg = "~g~Personal Vehicle saved:~s~ " + DisplayName(model);
    Notify(msg.c_str());
}

static void DoUnsave(const Vector3& pp) {
    int idx = NearestManaged(pp, Cfg::kReach);
    if (idx < 0) return;
    Rec& r = g_recs[idx];
    std::string path = RecPath(r.id);
    if (!DeleteFileA(path.c_str()) && GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        Log("[Save] FAILED to delete " + path);
        Notify("~r~Personal Vehicles:~s~ could not delete the save file.");
        return;
    }
    std::string name = DisplayName((Hash)r.model);
    RemoveBlipOf(r);
    if (ValidVeh(r)) { Vehicle v = r.veh; N::SetVehicleAsNoLongerNeeded(&v); }      // it is an ordinary car again
    Log("[Save] removed " + r.id);
    g_recs.erase(g_recs.begin() + idx);
    g_nearIdx = -1;
    std::string msg = "~o~Personal Vehicle removed:~s~ " + name;
    Notify(msg.c_str());
}

// ============================================================================
// INPUT (hold E = save, hold Q = unsave)
// ============================================================================

static void ResetHolds() {
    g_eStart = g_qStart = 0;
    g_eFired = g_qFired = false;
}

static void HandleInput(DWORD now, Ped ped, Player pl) {
    if (!N::IsPlayerControlOn(pl) || !N::IsPedOnFoot(ped) || N::IsPedInAnyVehicle(ped, FALSE) ||
        N::IsPauseMenuActive() || N::IsCutsceneActive()) {
        ResetHolds();
        return;
    }

    if (g_nearIdx >= 0)
        N::DisableControlAction(0, 44, TRUE);

    Vector3 pp = N::GetEntityCoords(ped, TRUE);

    // HOLD E = SAVE / UPDATE
    if (GetAsyncKeyState('E') & 0x8000) {
        if (g_eStart == 0) g_eStart = now;
        else if (!g_eFired && now - g_eStart >= Cfg::kHoldMs) {
            g_eFired = true;
            DoSave(ped, pp);
        }
    } else {
        g_eStart = 0;
        g_eFired = false;
    }

    // HOLD Q = UNSAVE
    if (g_nearIdx >= 0 && (GetAsyncKeyState('Q') & 0x8000)) {
        if (g_qStart == 0) g_qStart = now;
        else if (!g_qFired && now - g_qStart >= Cfg::kHoldMs) {
            g_qFired = true;
            DoUnsave(pp);
        }
    } else {
        g_qStart = 0;
        g_qFired = false;
    }
}

// ============================================================================
// MAIN LOOP
// ============================================================================
static void Tick() {
    DWORD now = GetTickCount();
    Player pl = N::PlayerId();
    Ped ped = N::PlayerPedId();
    if (!N::DoesEntityExist(ped) || !N::IsPlayerPlaying(pl)) { ResetHolds(); return; }

    bool loading = N::GetIsLoadingScreenActive() != 0;
    if (g_wasLoading && !loading) OnLoadFinished();
    g_wasLoading = loading;
    if (loading) return;

    uint32_t model = (uint32_t)N::GetEntityModel(ped);
    if (model != g_curChar) {
        Log("[Char] now playing " + Hex8(model));
        g_curChar = model;
        ResetHolds();
        g_nearIdx = -1;
    }

    bool down = N::IsPlayerDead(pl) || N::IsPlayerBeingArrested(pl, TRUE);
    if (down && !g_deadLatched) { g_deadLatched = true; OnDeathOrArrest(); }
    if (!down) g_deadLatched = false;
    if (down || N::IsPlayerSwitchInProgress()) { ResetHolds(); return; }

    HandleInput(now, ped, pl);

    if (now - g_midTick >= 100) {
        g_midTick = now;
        MidTick(now, N::GetEntityCoords(ped, TRUE));
    }
    if (now - g_slowTick >= 500) {
        g_slowTick = now;
        Vehicle pv = N::IsPedInAnyVehicle(ped, FALSE) ? N::GetVehiclePedIsIn(ped, FALSE) : 0;
        SlowTick(now, N::GetEntityCoords(ped, TRUE), pv);
    }
}

void ScriptMain() {
    std::string base = ExeDir();
    g_dir = base + "PersonalVehicles";
    g_logPath = base + "PersonalVehicles.log";
    if (Cfg::kLog) { std::ofstream clr(g_logPath.c_str(), std::ios::trunc); }
    Log("[Boot] Personal Vehicles started.");
    InitBuildInfo();

    while (N::GetIsLoadingScreenActive() || !N::IsPlayerPlaying(N::PlayerId()) || !N::DoesEntityExist(N::PlayerPedId())) WAIT(250);
    WAIT(1500);
    LoadAll();
    g_wasLoading = false;

    bool errorLogged = false;
    while (true) {
        try {
            Tick();
        } catch (...) {                                           // never let a stray C++ exception end the script
            if (!errorLogged) { errorLogged = true; Log("[Error] an exception was caught in the main loop; continuing."); }
        }
        WAIT(0);
    }
}
