// ============================================================================
// BENNY'S ORIGINAL MOTOR WORKS - SINGLE PLAYER   (ScriptHookV .asi)
//
// Single-file rewrite for the Persistent-vehicle-mod- SDK layout.
// LICENSE: GNU General Public License v3.0.
// The map loader (namespace Lr) is a C++ port of Loader.cs / LegacyWorkshopLoader.cs from
// BennysMotorworksRevamped by Nochala (https://github.com/Nochala/BennysMotorworksRevamped,
// GPL-3.0). That makes this whole file a derivative work under GPL-3.0: if you distribute the
// .asi you must also distribute this source under GPL-3.0 and keep this notice.
// The shop/menu code is original. No images, logos or other assets are used.
//
// MAP LOADING (no .oiv, no extra files) - tiers, tried in order until Benny's interior exists:
//   B  verified-build patch: ONLY on the exact game executables listed in Lr::TryVerifiedBuild.
//      Registers just the Lowriders workshop change-set for story mode (no other Online map).
//      Every code region is SHA-256 checked first; on any mismatch nothing is written.
//   A  IPL requests (native only, Legacy builds >= 350): the author reports this works on older builds.
//   C  ON_ENTER_MP (native only, any build): loads ALL Online map content. Last resort.
//   If the bennys_sp DLC is installed, or Benny's is already registered, no tier runs.
//   Supporting a NEW build in tier B needs per-build addresses that can only be derived from that
//   build's executable; until then that build falls through to tier A / C.
//   F9 restarts the loader, F10 prints a diagnostic (see BennysSP.log).
//
// NO .ini - settings are the constants in namespace Cfg below (edit + rebuild).
// The only file written is BennysSP.log next to GTA5.exe (Cfg::kLog = false stops it).
// F10 = diagnostic near the shop, F9 = request the map again.
// ============================================================================
#define NOMINMAX
#include "script.h"
#include "main.h"
#include "natives.h"
#include "nativeCaller.h"
#include "types.h"

#include <windows.h>
#include <fstream>
#include <vector>
#include <string>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <winver.h>
#include <bcrypt.h>
#ifdef _MSC_VER
#include <intrin.h>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "version.lib")
#endif
#include <algorithm>

// ============================================================================
// SAFE VECTOR HELPER (ScriptHookV Vector3 has DWORD padding)
// ============================================================================
static inline Vector3 MakeVec3(float x, float y, float z) {
    Vector3 v{};
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}

// ============================================================================
// SETTINGS (compile-time on purpose: no .ini file)
// ============================================================================
namespace Cfg {
    static const bool  kLog                  = true;    // BennysSP.log next to GTA5.exe
    static const bool  kUsePrices            = true;
    static const int   kRepairCost           = 500;
    static const int   kConvertCost          = 15000;
    static const bool  kBlockWhenWanted      = true;
    static const bool  kClearWantedOnRepaint = true;
    static const bool  kAllowEmergency       = false;
    static const bool  kAllowOversized       = false;
    static const bool  kShowBlip             = true;
    static const bool  kLoadMapFromGameFiles = true;    // master switch for the map loader (see header)
    static const bool  kUseVerifiedBuildPatch = true;   // tier B: in-memory patch, only on exactly verified builds
    static const bool  kAllowMpMapFallback   = true;    // tier C: ON_ENTER_MP as a last resort
    static const bool  kShowUnavailable      = false;   // true = also list parts this car doesn't support, marked N/A
    static const bool  kRequireBennysMap     = false;   // true = refuse entry unless the Benny's door prop was seen
    static const int   kProbeSeconds         = 15;      // seconds near the shop before warning the map is missing
    static const float kShopHeading          = 0.0f;    // degrees the car faces inside the workshop
}

// ============================================================================
// LOGGING
// ============================================================================
static std::string g_logPath;

static std::string ModDir() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string s(buf);
    size_t p = s.find_last_of("\\/");
    return (p == std::string::npos) ? std::string() : s.substr(0, p + 1);
}

static void Log(const std::string& msg) {
    if (!Cfg::kLog) return;
    std::ofstream f(g_logPath.c_str(), std::ios::app);
    if (f.is_open()) {
        f << "[" << (unsigned long)GetTickCount() << "] " << msg << "\n";
    }
}

// ============================================================================
// GAME BUILD INFO (edition + version of the running executable)
// ============================================================================
struct ExeInfo {
    bool ok = false, enhanced = false;
    unsigned major = 0, minor = 0, build = 0, priv = 0;
    std::string file;
};
static ExeInfo g_exe;
// Natives added in later game builds must never be called on older ones.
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

// Legacy builds are numbered 1.0.<build>.x, so a minimum build compares directly.
// Enhanced has its own numbering and ships every native used here.
static bool BuildAtLeast(unsigned legacyBuild) {
    return g_exe.ok && (g_exe.enhanced || g_exe.build >= legacyBuild);
}

static void InitBuildInfo() {
    g_exe = ReadExeInfo();
    g_has505  = BuildAtLeast(505);
    g_has1604 = BuildAtLeast(1604);
    char b[300];
    std::snprintf(b, sizeof(b), "[Boot] Game: %s %s version %u.%u.%u.%u | natives >=505:%d >=1604:%d",
                  g_exe.file.c_str(), g_exe.enhanced ? "(Enhanced)" : "(Legacy)",
                  g_exe.major, g_exe.minor, g_exe.build, g_exe.priv, (int)g_has505, (int)g_has1604);
    Log(b);
}

// ============================================================================
// 64-BIT NATIVE WRAPPERS
// Everything above the "NEW" marker is from the original file, except GET_IS_LOADING_SCREEN_ACTIVE,
// whose hash was wrong (...E93EC3) and is now the database value (...E93EC9).
// ============================================================================
namespace N {
    inline Hash GetHashKey(const char* s) { return invoke<Hash>(0xD24D37CC275948CC, s); }
    inline Ped PlayerPedId() { return invoke<Ped>(0xD80958FC74E988A6); }
    inline Player PlayerId() { return invoke<Player>(0x4F8644AF03D0E0D6); }
    inline BOOL IsPlayerPlaying(Player p) { return invoke<BOOL>(0x5E9564D8246B909A, p); }
    inline BOOL GetIsLoadingScreenActive() { return invoke<BOOL>(0x10D0A8F259E93EC9); }
    inline BOOL DoesEntityExist(Entity e) { return invoke<BOOL>(0x7239B21A38F536BA, e); }
    inline BOOL IsPedInAnyVehicle(Ped p, BOOL atGetIn) { return invoke<BOOL>(0x997ABD671D25CA0B, p, atGetIn); }
    inline Vehicle GetVehiclePedIsIn(Ped p, BOOL last) { return invoke<Vehicle>(0x9A9112A0FE9A4713, p, last); }
    inline Ped GetPedInVehicleSeat(Vehicle v, int seat) { return invoke<Ped>(0xBB40DD2270B65366, v, seat); }
    inline Vector3 GetEntityCoords(Entity e, BOOL alive) { return invoke<Vector3>(0x3FEF770D40960D5A, e, alive); }
    inline void SetEntityCoords(Entity e, float x, float y, float z, BOOL xA, BOOL yA, BOOL zA, BOOL clear) {
        invoke<Void>(0x06843DA7060A026B, e, x, y, z, xA, yA, zA, clear);
    }
    inline void SetEntityHeading(Entity e, float h) { invoke<Void>(0x8E2530AA8ADA980E, e, h); }
    inline void FreezeEntityPosition(Entity e, BOOL toggle) { invoke<Void>(0x428CA6DBD1094446, e, toggle); }
    inline void SetVehicleOnGroundProperly(Vehicle v) { invoke<BOOL>(0x49733E92263139D1, v, 5.0f); }
    inline void SetVehicleEngineOn(Vehicle v, BOOL val, BOOL inst, BOOL noAuto) { invoke<Void>(0x2497C4717C8B881E, v, val, inst, noAuto); }
    inline void SetVehicleFixed(Vehicle v) { invoke<Void>(0x115722B1B9C14C1C, v); }
    inline void SetVehicleDirtLevel(Vehicle v, float lvl) { invoke<Void>(0x79D3B596FE44EE8B, v, lvl); }
    inline Hash GetEntityModel(Entity e) { return invoke<Hash>(0x9F47B058362C84B5, e); }
    inline void RequestModel(Hash m) { invoke<Void>(0x963D27A58DF860AC, m); }
    inline BOOL HasModelLoaded(Hash m) { return invoke<BOOL>(0x98A4EB5D89A0C952, m); }
    inline void SetModelAsNoLongerNeeded(Hash m) { invoke<Void>(0xE532F5D78798DAAB, m); }
    inline Vehicle CreateVehicle(Hash m, float x, float y, float z, float h, BOOL net, BOOL mission) {
        return invoke<Vehicle>(0xAF35D0D2583051B0, m, x, y, z, h, net, mission, FALSE);
    }
    inline void DeleteVehicle(Vehicle* v) { invoke<Void>(0xEA386986E786A54F, v); }
    inline void SetPedIntoVehicle(Ped p, Vehicle v, int seat) { invoke<Void>(0xF75B0D629E1C063D, p, v, seat); }
    inline void SetEntityAsMissionEntity(Entity e, BOOL p1, BOOL p2) { invoke<Void>(0xAD738C3085FE7E11, e, p1, p2); }

    inline int GetInteriorAtCoords(float x, float y, float z) { return invoke<int>(0xB0F7F8663821D9C3, x, y, z); }
    inline void PinInteriorInMemory(int id) { invoke<Void>(0x2CA429C029CCF247, id); }
    inline Object GetClosestObjectOfType(float x, float y, float z, float r, Hash m, BOOL isMission, BOOL p6, BOOL p7) {
        return invoke<Object>(0xE143FA2249364369, x, y, z, r, m, isMission, p6, p7);
    }

    inline Blip AddBlipForCoord(float x, float y, float z) { return invoke<Blip>(0x5A039BB0BCA604B6, x, y, z); }
    inline void SetBlipSprite(Blip b, int s) { invoke<Void>(0xDF735600A4696DAF, b, s); }
    inline void SetBlipColour(Blip b, int c) { invoke<Void>(0x03D7FB09E75D6B7E, b, c); }
    inline void SetBlipAsShortRange(Blip b, BOOL s) { invoke<Void>(0xBE8BE4FE60E27B72, b, s); }
    inline void BeginTextCommandSetBlipName(const char* s) { invoke<Void>(0xF9113A30DE5C6670, s); }
    inline void AddTextComponentString(const char* s) { invoke<Void>(0x6C188BE134E074AA, s); }
    inline void EndTextCommandSetBlipName(Blip b) { invoke<Void>(0xBC38B49BCB83BC9B, b); }
    inline BOOL DoesBlipExist(Blip b) { return invoke<BOOL>(0xA6DB27D19ECBB7DA, b); }

    inline void BeginTextCommandThefeedPost(const char* s) { invoke<Void>(0x202709F4C58A0424, s); }
    inline int EndTextCommandThefeedPostTicker(BOOL isImportant, BOOL bHasTokens) {
        return invoke<int>(0x2ED7843F8F801023, isImportant, bHasTokens);
    }

    inline void DoScreenFadeOut(int ms) { invoke<Void>(0x891B5B39AC6302AF, ms); }
    inline void DoScreenFadeIn(int ms) { invoke<Void>(0xD4E8E24955024033, ms); }
    inline BOOL IsScreenFadedOut() { return invoke<BOOL>(0xB16FCE9DDC7BA182); }
    inline Cam CreateCam(const char* name, BOOL active) { return invoke<Cam>(0xC3981DCE61D9E13F, name, active); }
    inline void SetCamCoord(Cam c, float x, float y, float z) { invoke<Void>(0x4D41783FB745E42E, c, x, y, z); }
    inline void PointCamAtCoord(Cam c, float x, float y, float z) { invoke<Void>(0xF75497BB865F0803, c, x, y, z); }
    inline void SetCamFov(Cam c, float fov) { invoke<Void>(0xB13C14F66A00D047, c, fov); }
    inline void RenderScriptCams(BOOL render, BOOL ease, int easeTime, BOOL p3, BOOL p4) {
        invoke<Void>(0x07E5B515DB0636FC, render, ease, easeTime, p3, p4, 0);
    }
    inline void DestroyCam(Cam c, BOOL thisScript) { invoke<Void>(0x865908C81A2C22E9, c, thisScript); }
    inline BOOL DoesCamExist(Cam c) { return invoke<BOOL>(0xA7A932170592B50E, c); }

    inline void SetVehicleModKit(Vehicle v, int kit) { invoke<Void>(0x1F2AA07F00B3217A, v, kit); }
    inline int GetNumVehicleMods(Vehicle v, int modType) { return invoke<int>(0xE38E9162A2500646, v, modType); }
    inline int GetVehicleMod(Vehicle v, int modType) { return invoke<int>(0x772960298DA26FDB, v, modType); }
    inline void SetVehicleMod(Vehicle v, int modType, int modIndex, BOOL customTires) {
        invoke<Void>(0x6AF0636DDEDCB6DD, v, modType, modIndex, customTires);
    }
    inline const char* GetModTextLabel(Vehicle v, int modType, int modValue) {
        return invoke<const char*>(0x8935624F8C5592CC, v, modType, modValue);
    }
    inline const char* GetLabelText(const char* label) { return invoke<const char*>(0x7B5280EBA9840C72, label); }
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
    inline void SetVehicleInteriorColor(Vehicle v, int c) { if (g_has505) invoke<Void>(0xF40DD601A65F7F19, v, c); }
    inline void SetVehicleDashboardColor(Vehicle v, int c) { if (g_has505) invoke<Void>(0x6089CDF6A57F326C, v, c); }
    inline void SetVehicleWindowTint(Vehicle v, int tint) { invoke<Void>(0x57C51E6BAD752696, v, tint); }
    inline int GetVehicleWindowTint(Vehicle v) { return invoke<int>(0x0EE21293DAD47C95, v); }
    inline void SetVehicleNumberPlateTextIndex(Vehicle v, int idx) { invoke<Void>(0x9088EB5A43FFB0A1, v, idx); }
    inline int GetVehicleNumberPlateTextIndex(Vehicle v) { return invoke<int>(0xF11BC2DD9A3E7195, v); }
    inline const char* GetVehicleNumberPlateText(Vehicle v) { return invoke<const char*>(0x7CE1CCB9B293020E, v); }
    inline void SetVehicleNumberPlateText(Vehicle v, const char* txt) { invoke<Void>(0x95A88F0B409CDA47, v, txt); }
    inline void SetVehicleNeonLightEnabled(Vehicle v, int idx, BOOL toggle) { invoke<Void>(0x2AA720E4287BF269, v, idx, toggle); }
    inline BOOL IsVehicleNeonLightEnabled(Vehicle v, int idx) { return invoke<BOOL>(0x8C4B92553E4766A5, v, idx); }
    inline void SetVehicleNeonLightsColour(Vehicle v, int r, int g, int b) { invoke<Void>(0x8E0A582209A62695, v, r, g, b); }
    inline void SetVehicleXenonLightsColor(Vehicle v, int idx) { if (g_has1604) invoke<Void>(0xE41033B25D003A07, v, idx); }
    inline void SetVehicleDoorOpen(Vehicle v, int door, BOOL loose, BOOL openInst) { invoke<Void>(0x7C65DAC73C35C862, v, door, loose, openInst); }
    inline void SetVehicleDoorsShut(Vehicle v, BOOL closeInst) { invoke<Void>(0x781B3D62BB013EF5, v, closeInst); }
    inline void SetVehicleLights(Vehicle v, int state) { invoke<Void>(0x34E710FF01247C5A, v, state); }

    inline void DisableAllControlActions(int pad) { invoke<Void>(0x5F4B6931816E599B, pad); }
    inline BOOL IsDisabledControlJustPressed(int pad, int ctrl) { return invoke<BOOL>(0x91AEF906BCA88877, pad, ctrl); }
    inline BOOL IsControlJustPressed(int pad, int ctrl) { return invoke<BOOL>(0x580417101DDB492F, pad, ctrl); }
    inline void PlaySoundFrontend(int id, const char* name, const char* set, BOOL p3) {
        invoke<Void>(0x67C540AA08E4A6F5, id, name, set, p3);
    }
    inline void DrawRect(float x, float y, float w, float h, int r, int g, int b, int a) {
        invoke<Void>(0x3A618A217E5154F0, x, y, w, h, r, g, b, a, FALSE);
    }
    inline void SetTextFont(int f) { invoke<Void>(0x66E0276CC5F6B9DA, f); }
    inline void SetTextScale(float s1, float s2) { invoke<Void>(0x07C837F9A01C34C9, s1, s2); }
    inline void SetTextColour(int r, int g, int b, int a) { invoke<Void>(0xBE6B23FFA53FB442, r, g, b, a); }
    inline void SetTextRightJustify(BOOL toggle) { invoke<Void>(0x6B3C4650BC8BEE47, toggle); }
    inline void SetTextWrap(float start, float end) { invoke<Void>(0x63145D9C883A1A70, start, end); }
    inline void BeginTextCommandDisplayText(const char* txt) { invoke<Void>(0x25FBB336DF1804CB, txt); }
    inline void EndTextCommandDisplayText(float x, float y) { invoke<Void>(0xCD015E5BB0D96A57, x, y, 0); }
    inline void BeginTextCommandDisplayHelp(const char* txt) { invoke<Void>(0x8509B634FBE7DA11, txt); }
    inline void EndTextCommandDisplayHelp(int shape, BOOL loop, BOOL beep, int dur) {
        invoke<Void>(0x238FFE5C7B0498A6, shape, loop, beep, dur);
    }

    // ---------------------------------------------------------------- NEW ----
    // Each hash below was checked against a public native database:
    //   GET_VEHICLE_CLASS, STAT_GET_INT, STAT_SET_INT, GET_DISPLAY_NAME_FROM_VEHICLE_MODEL,
    //   GET_PLAYER_WANTED_LEVEL, SET_PLAYER_WANTED_LEVEL, SET_PLAYER_WANTED_LEVEL_NOW, DISPLAY_RADAR,
    //   GET/SET_VEHICLE_LIVERY, GET/SET_VEHICLE_LIVERY2, GET_VEHICLE_LIVERY(2)_COUNT,
    //   GET_VEHICLE_XENON_LIGHT_COLOR_INDEX, GET_VEHICLE_EXTRA_COLOUR_5 / _6,
    //   ON_ENTER_MP, IS_DLC_PRESENT, GET_IS_LOADING_SCREEN_ACTIVE
    // and, from the SDK's own natives.h (checked mechanically):
    //   IS_PLAYER_SWITCH_IN_PROGRESS, REQUEST_IPL, IS_VALID_INTERIOR, DISABLE_INTERIOR,
    //   SET_INTERIOR_ACTIVE, REFRESH_INTERIOR
    // Natives from later game builds are gated by g_has505 / g_has1604 (see ReadExeInfo).
    inline int GetVehicleClass(Vehicle v) { return invoke<int>(0x29439776AAA00A62, v); }
    inline BOOL StatGetInt(Hash stat, int* out, int p2) { return invoke<BOOL>(0x767FBC2AC802EF3D, stat, out, p2); }
    inline BOOL StatSetInt(Hash stat, int val, BOOL save) { return invoke<BOOL>(0xB3271D7AB655B441, stat, val, save); }
    inline const char* GetDisplayNameFromVehicleModel(Hash m) { return invoke<const char*>(0xB215AAC32D25D019, m); }
    inline int GetPlayerWantedLevel(Player p) { return invoke<int>(0xE28E54788CE8F12D, p); }
    inline void SetPlayerWantedLevel(Player p, int lvl, BOOL noMission) { invoke<Void>(0x39FF19C64EF7DA5B, p, lvl, noMission); }
    inline void SetPlayerWantedLevelNow(Player p, BOOL delay) { invoke<Void>(0xE0A7D1E497FFCD6F, p, delay); }
    inline void DisplayRadar(BOOL toggle) { invoke<Void>(0xA0EBB943C300E693, toggle); }
    inline int  GetVehicleLivery(Vehicle v) { return invoke<int>(0x2BB9230590DA5E8A, v); }
    inline void SetVehicleLivery(Vehicle v, int l) { invoke<Void>(0x60BF608F1B8CD1B6, v, l); }
    inline int  GetVehicleLiveryCount(Vehicle v) { return invoke<int>(0x87B63E25A529D526, v); }
    inline int  GetVehicleLivery2(Vehicle v) { return g_has505 ? invoke<int>(0x60190048C0764A26, v) : -1; }
    inline void SetVehicleLivery2(Vehicle v, int l) { if (g_has505) invoke<Void>(0xA6D3A8750DC73270, v, l); }
    inline int  GetVehicleLivery2Count(Vehicle v) { return g_has505 ? invoke<int>(0x5ECB40269053C0D4, v) : 0; }
    inline int  GetVehicleXenonLightColorIndex(Vehicle v) { return g_has1604 ? invoke<int>(0x3DFF319A831E0CDB, v) : -1; }
    inline void GetVehicleExtraColour5(Vehicle v, int* c) { if (g_has505) invoke<Void>(0x7D1464D472D32136, v, c); else if (c) *c = 0; }
    inline void GetVehicleExtraColour6(Vehicle v, int* c) { if (g_has505) invoke<Void>(0xB7635E80A5C31BFF, v, c); else if (c) *c = 0; }
    inline void OnEnterMp() { invoke<Void>(0x0888C3502DBBEEF5); }
    inline BOOL IsDlcPresent(Hash dlcHash) { return invoke<BOOL>(0x812595A0644CE1DE, dlcHash); }
    inline BOOL IsPlayerSwitchInProgress() { return invoke<BOOL>(0xD9D2CFFF49FAB35F); }
    inline void RequestIpl(const char* name) { invoke<Void>(0x41B4893843BBDB74, name); }
    inline BOOL IsValidInterior(int id) { return invoke<BOOL>(0x26B0E73D7EAAF4D3, id); }
    inline void DisableInterior(int id, BOOL toggle) { invoke<Void>(0x6170941419D7D8EC, id, toggle); }
    inline void SetInteriorActive(int id, BOOL toggle) { invoke<Void>(0xE37B76C387BE28ED, id, toggle); }
    inline void RefreshInterior(int id) { invoke<Void>(0x41F37C3427C75AE0, id); }
}

// ============================================================================
// CONSTANTS & DATA
// ============================================================================
static const Vector3 DOOR_TRIGGER   = MakeVec3(-205.68f, -1310.00f, 31.29f);
static const Vector3 SHOP_ENTER_POS = MakeVec3(-205.68f, -1313.50f, 31.29f);
static const Vector3 WORKSHOP_POS   = MakeVec3(-211.798f, -1324.292f, 30.8904f);
static const Vector3 SHOP_EXIT_POS  = MakeVec3(-205.68f, -1302.50f, 31.29f);
static const Vector3 DOOR_OBJ_POS   = MakeVec3(-205.68f, -1310.68f, 30.29f);
static const float   DOOR_CLOSED_Z  = 30.29f;
static const float   DOOR_OPEN_Z    = 33.40f;
static const char*   BENNYS_DOOR_MODEL = "lr_prop_supermod_door_01";

// Unverified pairs carried over from the original file. A pair whose target
// model is not installed is skipped safely (IS_MODEL_IN_CDIMAGE check).
static const std::map<std::string, std::string> BENNYS_UPGRADES = {
    {"banshee", "banshee2"},     {"buccaneer", "buccaneer2"}, {"chino", "chino2"},
    {"comet2", "comet3"},        {"diablous", "diablous2"},   {"elegy2", "elegy"},
    {"faction", "faction2"},     {"fcr", "fcr2"},             {"italigtb", "italigtb2"},
    {"minivan", "minivan2"},     {"moonbeam", "moonbeam2"},   {"nero", "nero2"},
    {"primo", "primo2"},         {"sabregt", "sabregt2"},     {"slamvan", "slamvan3"},
    {"specter", "specter2"},     {"sultan", "sultanrs"},      {"tornado", "tornado5"},
    {"virgo3", "virgo2"},        {"voodoo2", "voodoo"},       {"yosemite", "yosemite3"},
    {"gauntlet3", "gauntlet5"},  {"peyote", "peyote3"},       {"manana", "manana2"},
    {"glendale", "glendale2"},   {"youga2", "youga3"},        {"brioso2", "brioso3"},
    {"weevil", "weevil2"},       {"sentinel3", "sentinel4"},  {"tenf", "tenf2"}
};

struct ModCategory {
    std::string name;
    int slot;
    int camMode;
};

// slot < 0 are special entries handled by the menu code; -200..-203 open a sub-menu.
static const int GRP_ENGINE_BAY = -200, GRP_INTERIOR = -201, GRP_AUDIO = -202, GRP_LIVERY = -203;
// Pseudo slots (not GTA mod slots) for the two older livery systems.
static const int SLOT_LIVERY1 = 1000, SLOT_LIVERY2 = 1001;

static const std::vector<ModCategory> ALL_CATEGORIES = {
    {"Upgrade to Benny's Custom", -100, 0},
    {"Repair Vehicle",            -101, 0},
    // performance
    {"Engine",                     11,  5},
    {"Brakes",                     12,  3},
    {"Transmission",               13,  0},
    {"Suspension",                 15,  3},
    {"Armor",                      16,  0},
    {"Turbo",                      18,  5},
    {"Engine Bay",         GRP_ENGINE_BAY, 5},   // Engine Block, Air Filter, Struts
    // body
    {"Spoilers",                    0,  2},
    {"Front Bumper",                1,  1},
    {"Rear Bumper",                 2,  2},
    {"Side Skirts",                 3,  0},
    {"Exhaust",                     4,  2},
    {"Roll Cage / Frame",           5,  4},
    {"Grille",                      6,  1},
    {"Hood",                        7,  1},
    {"Fenders",                     8,  0},
    {"Right Fender",                9,  0},
    {"Roof",                       10,  0},
    {"Horn",                       14,  0},
    {"Hydraulics",                 38,  0},
    // look
    {"Wheels & Tires",           -105,  3},
    {"Respray",                  -104,  0},
    {"Liveries",           GRP_LIVERY,  0},
    {"Lights & Neons",           -102,  1},
    {"Plates & Vanity",          -103,  2},
    {"Plate Holder",               25,  2},
    {"Vanity Plates",              26,  1},
    {"Window Tint",              -106,  0},
    // interior + audio
    {"Interior",          GRP_INTERIOR,  4},
    {"Audio",                GRP_AUDIO,  6},
    // the rest of the standard slots
    {"Arch Cover",                 42,  3},
    {"Aerials",                    43,  2},
    {"Trim",                       44,  0},
    {"Tank",                       45,  0},
    {"Windows",                    46,  0},
    {"Toggle Doors / Hood / Trunk",-107, 0},
    {"Exit Benny's Workshop",    -199,  0}
};

static const std::vector<ModCategory> GROUP_ENGINE_BAY_ITEMS = {
    {"Engine Block",               39,  5},
    {"Air Filter",                 40,  5},
    {"Struts",                     41,  5}
};
static const std::vector<ModCategory> GROUP_INTERIOR_ITEMS = {
    {"Interior Trim",              27,  4},
    {"Ornaments",                  28,  4},
    {"Dashboard",                  29,  4},
    {"Dial Design",                30,  4},
    {"Door Speakers",              31,  4},
    {"Seats",                      32,  4},
    {"Steering Wheels",            33,  4},
    {"Shifter Levers",             34,  4},
    {"Plaques",                    35,  4}
};
static const std::vector<ModCategory> GROUP_AUDIO_ITEMS = {
    {"Speakers",                   36,  6},
    {"Trunk Audio / Subwoofers",   37,  6}
};
static const std::vector<ModCategory> GROUP_LIVERY_ITEMS = {
    {"Livery",                     48,  0},            // mod slot 48
    {"Livery (Classic)",  SLOT_LIVERY1, 0},            // SET_VEHICLE_LIVERY
    {"Secondary Livery",  SLOT_LIVERY2, 0}             // SET_VEHICLE_LIVERY2
};

static bool IsGroupSlot(int slot) { return slot <= -200 && slot >= -203; }
static const std::vector<ModCategory>* GroupChildren(int slot) {
    switch (slot) {
    case GRP_ENGINE_BAY: return &GROUP_ENGINE_BAY_ITEMS;
    case GRP_INTERIOR:   return &GROUP_INTERIOR_ITEMS;
    case GRP_AUDIO:      return &GROUP_AUDIO_ITEMS;
    case GRP_LIVERY:     return &GROUP_LIVERY_ITEMS;
    default:             return nullptr;
    }
}

static const char* WHEEL_TYPES[13] = {
    "Sport", "Muscle", "Lowrider", "SUV", "Offroad", "Tuner", "Bike",
    "High End", "Benny's Original", "Benny's Bespoke", "Open Wheel", "Street", "Track"
};
static const char* XENON_NAMES[13] = {
    "White", "Blue", "Electric Blue", "Mint Green", "Lime Green", "Yellow", "Golden Shower",
    "Orange", "Red", "Pony Pink", "Hot Pink", "Purple", "Blacklight"
};
struct NamedRGB { const char* name; int r, g, b; };
static const NamedRGB NEON_PRESETS[7] = {
    {"White", 255, 255, 255}, {"Red", 255, 1, 1}, {"Electric Blue", 3, 83, 255},
    {"Mint Green", 0, 255, 140}, {"Hot Pink", 255, 62, 150}, {"Yellow", 255, 255, 0}, {"Purple", 150, 0, 255}
};
static const char* PLATE_NAMES[6] = { "Blue on White 1", "Yellow on Black", "Yellow on Blue", "Blue on White 2", "Blue on White 3", "Yankton" };
static const char* TINT_NAMES[6]  = { "None", "Pure Black", "Dark Smoke", "Light Smoke", "Stock", "Limo" };

// Placeholder prices - real LSC prices scale with vehicle value. Tune freely.
static const int PRICE_PAINT = 700, PRICE_WHEEL = 1500, PRICE_TYRE_CUSTOM = 300, PRICE_BULLETPROOF = 1000;
static const int PRICE_XENON = 1000, PRICE_XENON_COL = 200, PRICE_NEON = 2000, PRICE_NEON_COL = 200;
static const int PRICE_SMOKE = 1000, PRICE_PLATE = 200, PRICE_TINT = 300;

static int ModPrice(int slot, int idx) {
    if (idx < 0) return 0;
    switch (slot) {
    case 11: return 2000 + idx * 1500;
    case 12: return 1200 + idx * 800;
    case 13: return 1500 + idx * 1000;
    case 15: return 800 + idx * 600;
    case 16: return 1500 + idx * 1500;
    case 18: return 8000;
    case 23: case 24: return 1500 + (idx % 10) * 100;
    case 14: return 500;
    case 48: case SLOT_LIVERY1: case SLOT_LIVERY2: return 3000;
    default: return 500 + idx * 100;
    }
}

// ============================================================================
// STATE
// ============================================================================
enum Screen { SC_MAIN, SC_GROUP, SC_MODS, SC_COLOURS, SC_WHEELS, SC_LIGHTS, SC_PLATES, SC_TINT };

static const int MOD_SLOTS = 50;

// Everything the menu can read back from a vehicle.
struct Snap {
    int  mods[MOD_SLOTS];
    bool turbo = false, smoke = false, xenon = false;
    int  wheelType = 0;
    bool customTyres = false, canBurst = true;
    int  pCol = 0, sCol = 0, pearl = 0, wheelCol = 0;
    int  tint = 0, plate = 0;
    bool neon[4] = { false, false, false, false };
    int  livery = -1, livery2 = -1;          // classic livery systems (-1 = vehicle has none)
    int  intCol = 0, dashCol = 0;            // interior trim / dashboard colour
    int  xenonCol = -1;                      // 0..12, -1 = default
    bool valid = false;
};

// Neon colour has no verified "get" native, so it is never previewed live:
// the row shows a pending choice and the colour is applied only when bought.
static int g_neonPending = -1, g_neonApplied = -1;

static Blip    g_blip = 0;
static bool    g_inShop = false;
static Vehicle g_shopVeh = 0;
static Cam     g_shopCam = 0;
static int     g_camMode = -1;
static bool    g_doorsOpen = false;
static Screen  g_screen = SC_MAIN;
static int     g_mainIdx = 0, g_subIdx = 0, g_activeSlot = -1;
static Snap       g_base;
static std::vector<ModCategory> g_visibleCategories;
static std::vector<std::string> g_modNames;
static std::string g_vehName;
static std::vector<char> g_visibleAvail;                 // parallel to g_visibleCategories
static const std::vector<ModCategory>* g_groupChildren = nullptr;
static std::string g_groupName, g_activeName;
static std::vector<int> g_groupMap, g_groupCounts;       // visible child -> index in group, option count
static bool g_modFromGroup = false;
static int  g_groupSel = 0;
static DWORD g_exitCooldown = 0;

// Map / door state
static Object g_door = 0;
static float  g_doorZ = DOOR_CLOSED_Z;
static DWORD  g_doorFindTick = 0, g_doorMoveTick = 0;
static bool   g_bennysDoorSeen = false;
static DWORD  g_nearSince = 0, g_lastProbe = 0;
static bool   g_probeWarned = false;
static bool   g_mpApplied = false, g_wasLoading = false;
static int    g_loadCycle = 0;

// ============================================================================
// UTILITIES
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

static Vector3 Rel(float ox, float oy, float oz) {
    float r = (float)Cfg::kShopHeading * 3.14159265f / 180.0f;
    float c = std::cos(r), s = std::sin(r);
    return MakeVec3(WORKSHOP_POS.x + ox * c - oy * s, WORKSHOP_POS.y + ox * s + oy * c, WORKSHOP_POS.z + oz);
}

static void Sfx(const char* name, const char* set = "HUD_FRONTEND_DEFAULT_SOUNDSET") {
    N::PlaySoundFrontend(-1, name, set, TRUE);
}

static std::string Money(int v) {
    std::string s = std::to_string(v < 0 ? -v : v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, ",");
    return std::string(v < 0 ? "-$" : "$") + s;
}

static std::string PriceLabel(int price) {
    return (Cfg::kUsePrices && price > 0) ? Money(price) : std::string();
}

static void FadeOutWait(int ms) {
    N::DoScreenFadeOut(ms);
    DWORD t = GetTickCount();
    while (!N::IsScreenFadedOut() && GetTickCount() - t < (DWORD)ms + 1500) WAIT(0);
}

static std::string UpperCopy(std::string s) {
    for (size_t i = 0; i < s.size(); ++i) s[i] = (char)toupper((unsigned char)s[i]);
    return s;
}

// ------------------------------------------------------------------ money ----
static bool MoneyStat(Hash& out) {
    Hash m = N::GetEntityModel(N::PlayerPedId());
    if (m == H("player_zero")) { out = H("SP0_TOTAL_CASH"); return true; }
    if (m == H("player_one"))  { out = H("SP1_TOTAL_CASH"); return true; }
    if (m == H("player_two"))  { out = H("SP2_TOTAL_CASH"); return true; }
    return false;   // unknown ped (addon player etc.) -> everything free
}

static int  g_cashCache = -1;
static DWORD g_cashTick = 0;
static int GetCash() {
    DWORD now = GetTickCount();
    if (now - g_cashTick < 300) return g_cashCache;
    g_cashTick = now;
    Hash st = 0;
    if (!MoneyStat(st)) { g_cashCache = -1; return -1; }
    int c = 0;
    N::StatGetInt(st, &c, -1);
    g_cashCache = c;
    return c;
}

static bool TryCharge(int cost) {
    if (!Cfg::kUsePrices || cost <= 0) return true;
    Hash st = 0;
    if (!MoneyStat(st)) return true;
    int cash = 0;
    N::StatGetInt(st, &cash, -1);
    if (cash < cost) {
        Notify("~r~Not enough cash.");
        Sfx("ERROR");
        return false;
    }
    N::StatSetInt(st, cash - cost, TRUE);
    g_cashTick = 0;
    Sfx("PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET");
    return true;
}

static void Refund(int cost) {
    if (!Cfg::kUsePrices || cost <= 0) return;
    Hash st = 0;
    if (!MoneyStat(st)) return;
    int cash = 0;
    N::StatGetInt(st, &cash, -1);
    N::StatSetInt(st, cash + cost, TRUE);
    g_cashTick = 0;
}

// ---------------------------------------------------------------- vehicle ----
static std::string GetUpgradeTarget(Vehicle v) {
    Hash model = N::GetEntityModel(v);
    for (const auto& kv : BENNYS_UPGRADES) {
        if (H(kv.first.c_str()) == model) return kv.second;
    }
    return "";
}

static void CacheVehicleName(Vehicle v) {
    g_vehName.clear();
    const char* dn = N::GetDisplayNameFromVehicleModel(N::GetEntityModel(v));
    if (!dn || !dn[0]) return;
    const char* t = N::GetLabelText(dn);
    if (t && std::strcmp(t, "NULL") != 0) g_vehName = UpperCopy(t);
    else g_vehName = UpperCopy(dn);
}

static void ApplyMod(Vehicle v, int slot, int idx) {
    BOOL var = (slot == 23 || slot == 24) ? N::GetVehicleModVariation(v, 23) : FALSE;
    N::SetVehicleMod(v, slot, idx, var);
}

static Snap Capture(Vehicle v) {
    Snap s;
    for (int i = 0; i < MOD_SLOTS; ++i) s.mods[i] = -1;
    N::SetVehicleModKit(v, 0);
    for (int i = 0; i < MOD_SLOTS; ++i) {
        if (i >= 17 && i <= 22) continue;   // toggle slots
        if (N::GetNumVehicleMods(v, i) > 0) s.mods[i] = N::GetVehicleMod(v, i);
    }
    s.turbo = N::IsToggleModOn(v, 18) != 0;
    s.smoke = N::IsToggleModOn(v, 20) != 0;
    s.xenon = N::IsToggleModOn(v, 22) != 0;
    s.wheelType = N::GetVehicleWheelType(v);
    s.customTyres = N::GetVehicleModVariation(v, 23) != 0;
    s.canBurst = N::GetVehicleTyresCanBurst(v) != 0;
    N::GetVehicleColours(v, &s.pCol, &s.sCol);
    N::GetVehicleExtraColours(v, &s.pearl, &s.wheelCol);
    s.tint = N::GetVehicleWindowTint(v);
    s.plate = N::GetVehicleNumberPlateTextIndex(v);
    for (int i = 0; i < 4; ++i) s.neon[i] = N::IsVehicleNeonLightEnabled(v, i) != 0;
    if (N::GetVehicleLiveryCount(v) > 0)  s.livery  = N::GetVehicleLivery(v);
    if (N::GetVehicleLivery2Count(v) > 0) s.livery2 = N::GetVehicleLivery2(v);
    N::GetVehicleExtraColour5(v, &s.intCol);
    N::GetVehicleExtraColour6(v, &s.dashCol);
    { int xc = N::GetVehicleXenonLightColorIndex(v); s.xenonCol = (xc >= 0 && xc <= 12) ? xc : -1; }
    s.valid = true;
    return s;
}

static void ApplySnap(Vehicle v, const Snap& s) {
    if (!s.valid) return;
    N::SetVehicleModKit(v, 0);
    N::SetVehicleWheelType(v, s.wheelType);          // wheel type first, wheel mods after
    for (int i = 0; i < MOD_SLOTS; ++i) {
        if (i >= 17 && i <= 22) continue;
        int n = N::GetNumVehicleMods(v, i);
        if (n <= 0) continue;
        int idx = s.mods[i];
        if (idx >= n) idx = -1;
        BOOL var = (i == 23 || i == 24) ? (BOOL)s.customTyres : FALSE;
        N::SetVehicleMod(v, i, idx, var);
    }
    N::ToggleVehicleMod(v, 18, s.turbo);
    N::ToggleVehicleMod(v, 20, s.smoke);
    N::ToggleVehicleMod(v, 22, s.xenon);
    N::SetVehicleTyresCanBurst(v, s.canBurst);
    N::SetVehicleColours(v, s.pCol, s.sCol);
    N::SetVehicleExtraColours(v, s.pearl, s.wheelCol);
    N::SetVehicleWindowTint(v, s.tint);
    N::SetVehicleNumberPlateTextIndex(v, s.plate);
    for (int i = 0; i < 4; ++i) N::SetVehicleNeonLightEnabled(v, i, s.neon[i]);
    { int lc = N::GetVehicleLiveryCount(v);  if (lc > 0 && s.livery  >= 0 && s.livery  < lc) N::SetVehicleLivery(v, s.livery); }
    { int lc = N::GetVehicleLivery2Count(v); if (lc > 0 && s.livery2 >= 0 && s.livery2 < lc) N::SetVehicleLivery2(v, s.livery2); }
    N::SetVehicleInteriorColor(v, s.intCol);
    N::SetVehicleDashboardColor(v, s.dashCol);
    N::SetVehicleXenonLightsColor(v, s.xenonCol < 0 ? 255 : s.xenonCol);
}

static void RevertPreview() {
    if (!g_shopVeh) return;
    ApplySnap(g_shopVeh, g_base);
    g_neonPending = g_neonApplied;
}

// ------------------------------------------------------------ restrictions ---
static bool CanEnterWith(Vehicle v, std::string& why) {
    int cls = N::GetVehicleClass(v);
    switch (cls) {
    case 13: why = "Bicycles can't be modified here."; return false;
    case 14: case 15: case 16: case 21:
        why = "Benny's only works on land vehicles."; return false;
    case 18:
        if (!Cfg::kAllowEmergency) { why = "Benny's won't touch emergency vehicles."; return false; }
        break;
    case 10: case 19: case 20:
        if (!Cfg::kAllowOversized) { why = "That vehicle is too big for the workshop."; return false; }
        break;
    default: break;
    }
    if (Cfg::kBlockWhenWanted && N::GetPlayerWantedLevel(N::PlayerId()) > 0) {
        why = "Lose the cops first."; return false;
    }
    if (Cfg::kRequireBennysMap && !g_bennysDoorSeen) {
        why = "Benny's map data isn't loaded (see BennysSP.log)."; return false;
    }
    return true;
}

// ============================================================================
// MAP LOADING DIAGNOSTICS
// ============================================================================
// ============================================================================
// MAP LOADER  (tiers B -> A -> C, see the header comment)
// namespace Lr is derived from Nochala's Loader.cs / LegacyWorkshopLoader.cs (GPL-3.0).
// Safety rules: every read/write goes through ReadProcessMemory/WriteProcessMemory (a bad
// address returns false instead of faulting); nothing is written until every code region
// matches its SHA-256 and every structure check passes; the temporary table edit is always undone.
// ============================================================================
namespace Lr {

typedef std::vector<uint8_t> Bytes;
enum Result { R_REFUSED, R_FAILED, R_DONE, R_ALREADY };

static const uint32_t kLowriders         = 0x61322A35u;
static const uint32_t kOnlineGroup       = 0xBCC89179u;
static const uint32_t kStoryGroup        = 0x578F99E2u;
static const uint32_t kWorkshopChangeSet = 0x4CDFC843u;
static const uint32_t kWorkshopOverlay   = 0xF9904BBCu;
static const size_t   kDescSize = 0x18;
static const size_t   kPairSize = 8;

static bool MemRead(const void* addr, void* out, size_t len) {
    if (!addr) return false;
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), addr, out, len, &got) && got == len;
}
static bool MemWrite(void* addr, const void* data, size_t len) {
    if (!addr) return false;
    SIZE_T put = 0;
    return WriteProcessMemory(GetCurrentProcess(), addr, data, len, &put) && put == len;
}
static bool Rd(const void* addr, size_t len, Bytes& out) {
    out.assign(len, 0);
    return len == 0 || MemRead(addr, &out[0], len);
}
static uint16_t U16(const Bytes& b, size_t o) { uint16_t v = 0; if (o + 2 <= b.size()) std::memcpy(&v, &b[o], 2); return v; }
static uint32_t U32(const Bytes& b, size_t o) { uint32_t v = 0; if (o + 4 <= b.size()) std::memcpy(&v, &b[o], 4); return v; }
static uint64_t U64(const Bytes& b, size_t o) { uint64_t v = 0; if (o + 8 <= b.size()) std::memcpy(&v, &b[o], 8); return v; }
static uint8_t* P64(const Bytes& b, size_t o) { return reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(U64(b, o))); }
static void PutU16(Bytes& b, size_t o, uint16_t v) { if (o + 2 <= b.size()) std::memcpy(&b[o], &v, 2); }
static void PutU32(Bytes& b, size_t o, uint32_t v) { if (o + 4 <= b.size()) std::memcpy(&b[o], &v, 4); }
static void PutU64(Bytes& b, size_t o, uint64_t v) { if (o + 8 <= b.size()) std::memcpy(&b[o], &v, 8); }

static bool Sha256Hex(const uint8_t* data, size_t len, std::string& out) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    bool ok = false;
    ULONG objLen = 0, got = 0;
    if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen), sizeof(objLen), &got, 0) >= 0 && objLen > 0) {
        std::vector<uint8_t> obj(objLen);
        BCRYPT_HASH_HANDLE h = nullptr;
        uint8_t digest[32] = {};
        if (BCryptCreateHash(alg, &h, obj.data(), objLen, nullptr, 0, 0) >= 0) {
            if (BCryptHashData(h, const_cast<PUCHAR>(data), static_cast<ULONG>(len), 0) >= 0 &&
                BCryptFinishHash(h, digest, 32, 0) >= 0) {
                static const char* hx = "0123456789ABCDEF";
                out.clear();
                for (int i = 0; i < 32; ++i) { out += hx[digest[i] >> 4]; out += hx[digest[i] & 15]; }
                ok = true;
            }
            BCryptDestroyHash(h);
        }
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

static bool VerifyCode(const uint8_t* base, uint32_t rva, uint32_t len, const char* expected, std::string& err) {
    char where[40];
    std::snprintf(where, sizeof(where), "RVA 0x%X", (unsigned)rva);
    Bytes code;
    if (!Rd(base + rva, len, code)) { err = std::string("could not read game code at ") + where; return false; }
    std::string hex;
    if (!Sha256Hex(code.data(), code.size(), hex)) { err = "SHA-256 is unavailable"; return false; }
    if (hex != expected) { err = std::string("game code differs from the verified build at ") + where; return false; }
    return true;
}

static bool FindPack(void* map, size_t packSize, size_t nameOffset, uint8_t*& pack, std::string& err) {
    Bytes hdr;
    if (!Rd(static_cast<uint8_t*>(map) + 0x28, 10, hdr)) { err = "could not read the DLC map pack list"; return false; }
    uint8_t* entries = P64(hdr, 0);
    size_t count = U16(hdr, 8);
    if (!entries || count == 0 || count > 4096) { err = "unexpected DLC map pack count"; return false; }
    Bytes data;
    if (!Rd(entries, count * packSize, data)) { err = "could not read the DLC map packs"; return false; }
    pack = nullptr;
    for (size_t i = 0; i < count; ++i) {
        if (U32(data, i * packSize + nameOffset) == kLowriders) {
            if (pack) { err = "more than one Lowriders map pack was found"; return false; }
            pack = entries + i * packSize;
        }
    }
    if (!pack) { err = "the Lowriders map pack is unavailable"; return false; }
    return true;
}

static bool VerifyDescriptor(const Bytes& rows, std::string& err) {
    int matches = 0;
    for (size_t off = 0; off + kDescSize <= rows.size(); off += kDescSize) {
        uint32_t group = U32(rows, off);
        if (group == kStoryGroup) { err = "the Lowriders pack already has a story-mode descriptor"; return false; }
        if (group != kOnlineGroup) continue;
        size_t count = U16(rows, off + 16);
        if (count == 0 || count > 256) { err = "unexpected Lowriders group size"; return false; }
        Bytes keys;
        if (!Rd(P64(rows, off + 8), count * 4, keys)) { err = "could not read the Lowriders group keys"; return false; }
        for (size_t i = 0; i + 4 <= keys.size(); i += 4)
            if (U32(keys, i) == kWorkshopChangeSet) ++matches;
    }
    if (matches != 1) { err = "expected exactly one stock Lowriders workshop descriptor"; return false; }
    return true;
}

// Temporarily appends "story-mode group -> workshop change-set" to the Lowriders descriptor
// table, runs the game's own dispatcher, then ALWAYS restores the stock table.
template <class Fn>
static bool WithDescriptor(uint8_t* descArr, Fn activate, std::string& err) {
    Bytes original;
    if (!Rd(descArr, 10, original)) { err = "could not read the descriptor table"; return false; }
    size_t count = U16(original, 8);
    if (count == 0 || count >= 64) { err = "unexpected Lowriders descriptor count"; return false; }
    size_t originalSize = count * kDescSize;
    Bytes stock;
    if (!Rd(P64(original, 0), originalSize, stock)) { err = "could not read the stock descriptor rows"; return false; }
    if (!VerifyDescriptor(stock, err)) return false;

    size_t keyOffset = originalSize + kDescSize;
    Bytes* scratch = new Bytes(keyOffset + 4, 0);          // must outlive activate(): the game reads it
    std::memcpy(&(*scratch)[0], &stock[0], originalSize);
    PutU32(*scratch, originalSize, kStoryGroup);
    PutU64(*scratch, originalSize + 8, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&(*scratch)[keyOffset])));
    (*scratch)[originalSize + 16] = 1;
    PutU32(*scratch, keyOffset, kWorkshopChangeSet);

    Bytes temporary(10, 0);
    PutU64(temporary, 0, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&(*scratch)[0])));
    PutU16(temporary, 8, static_cast<uint16_t>(count + 1));

    bool wrote = MemWrite(descArr, &temporary[0], temporary.size());
    if (wrote) activate();
    bool restored = MemWrite(descArr, &original[0], original.size());
    if (!restored) {
        err = "could not restore the descriptor table (scratch memory intentionally kept alive)";
        return false;                                       // never free memory the game may still point at
    }
    delete scratch;
    if (!wrote) { err = "could not update the descriptor table"; return false; }
    return true;
}

// ---- Enhanced 1.0.1158.16 -------------------------------------------------
typedef void* (*EnhBuildFn)(void* mapState, void* pack, uint32_t* group);

static bool CountPairsEnhanced(uint8_t* pack, int& matches, std::string& err) {
    Bytes hdr;
    if (!Rd(pack + 0x108, 10, hdr)) { err = "could not read the active changeset list"; return false; }
    size_t count = U16(hdr, 8);
    if (count == 0 || count > 4096) { err = "unexpected active Lowriders changeset count"; return false; }
    Bytes data;
    if (!Rd(P64(hdr, 0), count * kPairSize, data)) { err = "could not read the active changesets"; return false; }
    matches = 0;
    for (size_t i = 0; i + kPairSize <= data.size(); i += kPairSize)
        if (U32(data, i + 4) == kWorkshopChangeSet) ++matches;
    return true;
}

static Result Enhanced(uint8_t* base, std::string& err) {
    const uint32_t kMapStateRva = 0x029CAFC8, kBuildRva = 0x00C26F00;
    if (!VerifyCode(base, 0x00C25610, 0x9A9, "4923A735381A2104C8F04C8799C99A40CA1246DDEEB6A6A5A79C1A4B7587F05D", err)) return R_REFUSED;
    if (!VerifyCode(base, kBuildRva,  0xE1,  "7F8036A791847FFDAD1F3FA964CF86400F296B4DFCB2E6FD5DF2BF885BE5CAFB", err)) return R_REFUSED;
    if (!VerifyCode(base, 0x00C272A0, 0x204, "1D5C0FB10B6502A3CB7B3C6CE454FAC4C22483943A66B30100CFB4DDBFF00C9D", err)) return R_REFUSED;

    void* map = nullptr;
    if (!MemRead(base + kMapStateRva, &map, sizeof(map)) || !map) { err = "could not read the game map state"; return R_FAILED; }
    uint8_t* pack = nullptr;
    if (!FindPack(map, 0x120, 0x80, pack, err)) return R_FAILED;

    int existing = 0;
    if (!CountPairsEnhanced(pack, existing, err)) return R_FAILED;
    if (existing == 1) return R_ALREADY;
    if (existing > 1) { err = "the workshop changeset is registered more than once"; return R_FAILED; }

    EnhBuildFn build = reinterpret_cast<EnhBuildFn>(base + kBuildRva);
    bool ok = WithDescriptor(pack + 0x98, [&]() {
        uint32_t group = kStoryGroup;
        build(map, pack, &group);
    }, err);
    if (!ok) return R_FAILED;

    int after = 0;
    if (!CountPairsEnhanced(pack, after, err)) return R_FAILED;
    if (after != 1) { err = "the game did not register exactly one workshop changeset"; return R_FAILED; }
    return R_DONE;
}

// ---- Legacy 1.0.3889.0 ----------------------------------------------------
typedef void (*LegDispatchFn)(void* map, void* pack, uint32_t* group);

static bool GetPairsLegacy(uint8_t* pack, Bytes& pairs, std::string& err) {
    Bytes info;
    if (!Rd(pack + 0xD8, 12, info)) { err = "could not read the Lowriders changeset list"; return false; }
    size_t count = U16(info, 8);
    if (count < 2 || count > 32 || count > U16(info, 10)) { err = "unexpected Lowriders changeset count"; return false; }
    if (!Rd(P64(info, 0), count * kPairSize, pairs)) { err = "could not read the Lowriders changesets"; return false; }
    return true;
}
static bool HasWorkshopPair(const Bytes& pairs) {
    for (size_t i = 0; i + kPairSize <= pairs.size(); i += kPairSize)
        if (U32(pairs, i) == kOnlineGroup && U32(pairs, i + 4) == kWorkshopChangeSet) return true;
    return false;
}
static bool SamePairs(const Bytes& pairs, const Bytes& expected, size_t count) {
    return pairs.size() == count * kPairSize && expected.size() >= pairs.size() &&
           std::memcmp(pairs.data(), expected.data(), pairs.size()) == 0;
}
static bool FindOverlay(void* map, uint8_t*& overlay, std::string& err) {
    Bytes reg;
    if (!Rd(static_cast<uint8_t*>(map) + 8, 12, reg)) { err = "could not read the overlay registry"; return false; }
    size_t count = U16(reg, 8);
    if (count == 0 || count > 1024 || count > U16(reg, 10)) { err = "unexpected overlay registry size"; return false; }
    Bytes entries;
    if (!Rd(P64(reg, 0), count * 8, entries)) { err = "could not read the overlay entries"; return false; }
    uint8_t* found = nullptr;
    uint8_t* preferred = nullptr;
    int priority = INT_MIN;
    bool tied = false;
    for (size_t i = 0; i < count; ++i) {
        uint8_t* entry = P64(entries, i * 8);
        Bytes row;
        if (!Rd(entry, 21, row)) { err = "could not read an overlay row"; return false; }
        uint32_t ov = U32(row, 4);
        if (ov == kWorkshopOverlay) {
            int rp = static_cast<int8_t>(row[20]);
            if (rp > priority) { preferred = entry; priority = rp; tied = false; }
            else if (rp == priority) tied = true;
        }
        if (U32(row, 8) != kWorkshopChangeSet) continue;
        if (found || U32(row, 0) != kLowriders || ov != kWorkshopOverlay || U32(row, 12) != kOnlineGroup) {
            err = "unexpected workshop overlay registration"; return false;
        }
        found = entry;
    }
    if (!found || preferred != found || tied) { err = "the workshop overlay could not be resolved uniquely"; return false; }
    overlay = found;
    return true;
}
// The game's map code uses a per-thread allocator. SHV runs this script on the game's own
// thread, so it must already be set up; if it is not, refuse instead of risking a fault.
static bool LegacyAllocatorReady(uint8_t* base, uint32_t tlsIndexRva, std::string& err) {
#ifdef _MSC_VER
    int index = 0;
    if (!MemRead(base + tlsIndexRva, &index, sizeof(index)) || index < 0 || index >= 1088) { err = "unexpected allocator TLS index"; return false; }
    void** tls = reinterpret_cast<void**>(__readgsqword(0x58));
    void* slot = nullptr;
    void* alloc = nullptr;
    void* first = nullptr;
    if (!tls || !MemRead(tls + index, &slot, sizeof(slot)) || !slot ||
        !MemRead(static_cast<uint8_t*>(slot) + 0x22B8, &alloc, sizeof(alloc)) || !alloc ||
        !MemRead(alloc, &first, sizeof(first)) || !first) {
        err = "the game-thread allocator is unavailable on this thread";
        return false;
    }
    return true;
#else
    (void)base; (void)tlsIndexRva;
    err = "not available in this build environment";
    return false;
#endif
}

static Result Legacy(uint8_t* base, std::string& err) {
    const uint32_t kMapStateRva = 0x01EC1EB0, kDispatchRva = 0x0092AA40, kTlsIndexRva = 0x02FC27B0;
    if (!VerifyCode(base, kDispatchRva, 0xBE,  "DB3F880121AD08C622E621A1A00D3FDF651267DF0D5030F3DF75B860A72012F6", err)) return R_REFUSED;
    if (!VerifyCode(base, 0x0092AB00,  0xFE,  "C01B8EE969CBED08FE858D8684ED342504104A8299B5C727FD63B1FDF3FF2E10", err)) return R_REFUSED;
    if (!VerifyCode(base, 0x0092A4B8,  0x4F4, "EBA60087A4DAB77B431E30C6374CAD5A1D3476B700FE6F507496947CF39F167D", err)) return R_REFUSED;
    if (!VerifyCode(base, 0x0095443C,  0xEA,  "C5C2D505517DC934FD656C9B2EB615F21F01E73A6F4864C0208FEC4A69218A49", err)) return R_REFUSED;

    void* map = nullptr;
    if (!MemRead(base + kMapStateRva, &map, sizeof(map)) || !map) { err = "could not read the game map state"; return R_FAILED; }
    uint8_t* pack = nullptr;
    if (!FindPack(map, 0xF0, 0x60, pack, err)) return R_FAILED;
    uint8_t* overlay = nullptr;
    if (!FindOverlay(map, overlay, err)) return R_FAILED;

    uint32_t overlayState = 0;
    if (!MemRead(overlay + 0x10, &overlayState, 4)) { err = "could not read the overlay state"; return R_FAILED; }
    Bytes pairs;
    if (!GetPairsLegacy(pack, pairs, err)) return R_FAILED;
    if (HasWorkshopPair(pairs) && overlayState == 2) return R_ALREADY;

    Bytes expected(3 * kPairSize, 0);
    const uint32_t stockPairs[4] = { 0x5BF6578Fu, 0xA0DF2C6Fu, 0x5BF6578Fu, 0x37B569AAu };
    std::memcpy(&expected[0], stockPairs, sizeof(stockPairs));
    Bytes mapMode;
    if (!Rd(static_cast<uint8_t*>(map) + 0x17C, 6, mapMode)) { err = "could not read the map mode"; return R_FAILED; }
    if (overlayState != 1 || mapMode[5] != 1 || U32(mapMode, 0) != 0 || !SamePairs(pairs, expected, 2)) {
        err = "unexpected map state or Lowriders changesets"; return R_FAILED;
    }
    if (!LegacyAllocatorReady(base, kTlsIndexRva, err)) return R_FAILED;

    LegDispatchFn dispatch = reinterpret_cast<LegDispatchFn>(base + kDispatchRva);
    bool ok = WithDescriptor(pack + 0x78, [&]() {
        uint32_t group = kStoryGroup;
        dispatch(map, pack, &group);
    }, err);
    if (!ok) return R_FAILED;

    PutU32(expected, 16, kOnlineGroup);
    PutU32(expected, 20, kWorkshopChangeSet);
    Bytes after;
    uint32_t stateAfter = 0;
    if (!GetPairsLegacy(pack, after, err) || !MemRead(overlay + 0x10, &stateAfter, 4)) { if (err.empty()) err = "could not re-read the map state"; return R_FAILED; }
    if (!SamePairs(after, expected, 3) || stateAfter != 2) { err = "the game did not register the expected workshop changeset"; return R_FAILED; }
    return R_DONE;
}

// Only executables whose map code was verified byte-for-byte by the original author.
static Result TryVerifiedBuild(const ExeInfo& e, std::string& msg) {
    if (!e.ok) { msg = "the game's version info could not be read"; return R_REFUSED; }
    uint8_t* base = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
    if (!base) { msg = "no module base"; return R_REFUSED; }
    if (e.enhanced) {
        if (e.major == 1 && e.minor == 0 && e.build == 1158 && e.priv == 16) return Enhanced(base, msg);
    } else {
        if (e.major == 1 && e.minor == 0 && e.build == 3889 && e.priv == 0) return Legacy(base, msg);
    }
    char b[120];
    std::snprintf(b, sizeof(b), "%s %u.%u.%u.%u has no verified tier-B entry",
                  e.enhanced ? "Enhanced" : "Legacy", e.major, e.minor, e.build, e.priv);
    msg = b;
    return R_REFUSED;
}

}  // namespace Lr

// ---- loader driver (runs from the main loop, never blocks) -------------------
enum LoaderStage { LS_WAIT_STABLE, LS_ACTIVATE, LS_WAIT_B, LS_WAIT_A, LS_WAIT_C, LS_DONE };
static LoaderStage g_ls = LS_WAIT_STABLE;
static DWORD       g_lsStableSince = 0, g_lsDeadline = 0;
static char        g_lsTier = '-';
static std::string g_lsResult = "loader has not run yet";

static const char* const kBennysIpls[] = {
    "lr_sc1_02", "lr_sc1_02_critical_0", "lr_sc1_02_interior_0_supermod_int_milo_",
    "lr_sc1_02_long_0", "lr_sc1_02_strm_0", "lr_sc1_rd_critical_0", "lr_sc1_rd_long_0"
};

static bool DlcPresent() { return N::IsDlcPresent(H("bennys_sp")) != 0; }

static bool BennysInteriorId(int& id) {
    int a = N::GetInteriorAtCoords(-205.8687f, -1314.41f, 30.47519f);
    int b = N::GetInteriorAtCoords(-211.798f, -1324.292f, 30.37535f);
    id = (a != 0) ? a : b;
    return id != 0 && N::IsValidInterior(id) != 0;
}

static void LoaderFinish(const std::string& msg) {
    g_ls = LS_DONE;
    g_lsResult = msg;
    Log("[Loader] " + msg);
}

static void RestartLoader(const std::string& why) {
    g_lsTier = '-';
    g_lsStableSince = 0;
    if (!Cfg::kLoadMapFromGameFiles) { LoaderFinish("disabled (Cfg::kLoadMapFromGameFiles = false)"); return; }
    g_ls = LS_WAIT_STABLE;
    g_lsResult = "waiting for stable gameplay";
    Log("[Loader] (re)starting: " + why);
}

static void StartTierC(DWORD now) {
    if (!Cfg::kAllowMpMapFallback) {
        LoaderFinish("Benny's did not appear and the ON_ENTER_MP fallback is disabled (Cfg::kAllowMpMapFallback).");
        return;
    }
    N::OnEnterMp();
    g_mpApplied = true;
    g_lsTier = 'C';
    g_ls = LS_WAIT_C;
    g_lsDeadline = now + 10000;
    Log("[Loader] Tier C: ON_ENTER_MP called (loads all Online map content).");
}

static void StartTierA(DWORD now) {
    if (g_exe.enhanced || !BuildAtLeast(350)) { StartTierC(now); return; }
    for (size_t i = 0; i < sizeof(kBennysIpls) / sizeof(kBennysIpls[0]); ++i) N::RequestIpl(kBennysIpls[i]);
    g_lsTier = 'A';
    g_ls = LS_WAIT_A;
    g_lsDeadline = now + 8000;
    Log("[Loader] Tier A: requested the Benny's IPLs.");
}

static void LoaderTick() {
    if (g_ls == LS_DONE) return;
    DWORD now = GetTickCount();
    bool busy = N::GetIsLoadingScreenActive() || N::IsPlayerSwitchInProgress() || !N::IsPlayerPlaying(N::PlayerId());

    if (g_ls == LS_WAIT_STABLE) {
        if (busy) { g_lsStableSince = 0; return; }
        if (g_lsStableSince == 0) g_lsStableSince = now;
        if (now - g_lsStableSince >= 2500) g_ls = LS_ACTIVATE;
        return;
    }

    if (g_ls == LS_ACTIVATE) {
        if (busy) { g_ls = LS_WAIT_STABLE; g_lsStableSince = 0; return; }
        if (DlcPresent()) { LoaderFinish("the bennys_sp DLC is installed and loads the map; nothing to do."); return; }
        int existing = 0;
        if (BennysInteriorId(existing)) { LoaderFinish("Benny's interior is already registered (game, DLC or another mod); nothing to do."); return; }
        if (Cfg::kUseVerifiedBuildPatch) {
            std::string msg;
            Lr::Result r = Lr::TryVerifiedBuild(g_exe, msg);
            if (r == Lr::R_DONE || r == Lr::R_ALREADY) {
                g_lsTier = 'B';
                g_ls = LS_WAIT_B;
                g_lsDeadline = now + 10000;
                Log(std::string("[Loader] Tier B: ") + (r == Lr::R_DONE ? "registered the Lowriders workshop change-set." : "the change-set was already registered."));
                return;
            }
            Log("[Loader] Tier B skipped: " + msg);
        }
        StartTierA(now);
        return;
    }

    // A tier has run: wait for Benny's interior to appear.
    int id = 0;
    if (BennysInteriorId(id)) {
        N::DisableInterior(id, FALSE);
        N::SetInteriorActive(id, TRUE);
        N::RefreshInterior(id);
        char b[160];
        std::snprintf(b, sizeof(b), "Benny's interior registered by tier %c (interior id %d).", g_lsTier, id);
        LoaderFinish(b);
        return;
    }
    if (now < g_lsDeadline) return;
    if (g_ls == LS_WAIT_B)      { Log("[Loader] Tier B ran but the interior did not appear in time."); StartTierA(now); }
    else if (g_ls == LS_WAIT_A) { Log("[Loader] Tier A: no interior after requesting the IPLs."); StartTierC(now); }
    else LoaderFinish("no tier made Benny's interior appear. The Lowriders map pack may be missing from this game build.");
}

static void DumpDiagnostics(bool notify) {
    Vector3 p = N::GetEntityCoords(N::PlayerPedId(), TRUE);
    float d = Dist(p, DOOR_TRIGGER);
    int id = N::GetInteriorAtCoords(WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z);
    Object door = N::GetClosestObjectOfType(DOOR_OBJ_POS.x, DOOR_OBJ_POS.y, DOOR_OBJ_POS.z, 15.0f,
                                            H(BENNYS_DOOR_MODEL), FALSE, FALSE, FALSE);
    char buf[800];
    std::snprintf(buf, sizeof(buf), "[Diag] distance to shop=%.0fm interior id=%d | %s prop near door=%d | door seen earlier=%d | ON_ENTER_MP called=%d | bennys_sp DLC present=%d | loader tier=%c result=%s | game=%s %u.%u.%u.%u %s",
                  d, id, BENNYS_DOOR_MODEL, door ? 1 : 0, (int)g_bennysDoorSeen, (int)g_mpApplied, (int)DlcPresent(), g_lsTier, g_lsResult.c_str(),
                  g_exe.file.c_str(), g_exe.major, g_exe.minor, g_exe.build, g_exe.priv, g_exe.enhanced ? "Enhanced" : "Legacy");
    Log(buf);
    if (!notify) return;
    if (d > 150.0f) {
        Notify("~r~Benny's~s~ diagnostic: drive within ~150 m of the shop, then press ~y~F10~s~ again.");
    } else {
        std::snprintf(buf, sizeof(buf), "~r~Benny's~s~ door prop: ~y~%s~s~ | interior id ~y~%d~s~ | seen ~y~%s",
                      door ? "FOUND" : "missing", id, g_bennysDoorSeen ? "yes" : "no");
        Notify(buf);
    }
}

// Cheap, low-frequency check - never touches the world, only reports.
static void ProbeBennysMap(const Vector3& pos) {
    DWORD now = GetTickCount();
    if (Dist(pos, DOOR_TRIGGER) > 150.0f) { g_nearSince = 0; return; }
    if (g_nearSince == 0) { g_nearSince = now; Log("[Map] player is near Benny's, probing for map data"); }
    if (now - g_lastProbe < 1000) return;
    g_lastProbe = now;
    if (g_bennysDoorSeen || g_probeWarned) return;
    if (now - g_nearSince > (DWORD)(Cfg::kProbeSeconds * 1000)) {
        g_probeWarned = true;
        Log("[Map] Benny's garage door prop was NOT found near the shop. Loader says: " + g_lsResult);
        DumpDiagnostics(false);
        Notify("~r~Benny's~s~ map not detected. Details in BennysSP.log.");
    }
}

static void EnsureBlip() {
    if (!Cfg::kShowBlip) return;
    if (g_blip && N::DoesBlipExist(g_blip)) return;
    g_blip = N::AddBlipForCoord(DOOR_TRIGGER.x, DOOR_TRIGGER.y, DOOR_TRIGGER.z);
    N::SetBlipSprite(g_blip, 446);
    N::SetBlipColour(g_blip, 0);
    N::SetBlipAsShortRange(g_blip, TRUE);
    N::BeginTextCommandSetBlipName("STRING");
    N::AddTextComponentString("Benny's Original Motor Works");
    N::EndTextCommandSetBlipName(g_blip);
}

static void UpdateGarageShutter(const Vector3& pos) {
    if (Dist(pos, DOOR_OBJ_POS) > 60.0f) return;
    DWORD now = GetTickCount();

    if (!g_door || !N::DoesEntityExist(g_door)) {
        if (now - g_doorFindTick < 1000) return;
        g_doorFindTick = now;
        g_door = N::GetClosestObjectOfType(DOOR_OBJ_POS.x, DOOR_OBJ_POS.y, DOOR_OBJ_POS.z, 10.0f,
                                           H(BENNYS_DOOR_MODEL), FALSE, FALSE, FALSE);
        if (!g_door) return;
        g_doorZ = N::GetEntityCoords(g_door, TRUE).z;
        g_doorMoveTick = now;
        if (!g_bennysDoorSeen) {
            g_bennysDoorSeen = true;
            Log("[Map] Benny's garage door prop found - Benny's map data is active.");
        }
    }

    float targetZ = (Dist(pos, DOOR_TRIGGER) < 12.0f && !g_inShop) ? DOOR_OPEN_Z : DOOR_CLOSED_Z;
    float dt = (float)(now - g_doorMoveTick) / 1000.0f;
    g_doorMoveTick = now;
    if (dt > 0.1f) dt = 0.1f;

    float diff = targetZ - g_doorZ;
    if (std::fabs(diff) > 0.01f) {
        float step = 2.5f * dt;
        g_doorZ += (std::fabs(diff) < step) ? diff : (diff > 0 ? step : -step);
        N::FreezeEntityPosition(g_door, TRUE);
        N::SetEntityCoords(g_door, DOOR_OBJ_POS.x, DOOR_OBJ_POS.y, g_doorZ, FALSE, FALSE, FALSE, FALSE);
    }
}

// ============================================================================
// CAMERA
// ============================================================================
static void SetPreviewCamera(int mode) {
    if (!g_inShop || !g_shopVeh || mode == g_camMode) return;
    g_camMode = mode;

    if (!N::DoesCamExist(g_shopCam)) g_shopCam = N::CreateCam("DEFAULT_SCRIPTED_CAMERA", TRUE);

    Vector3 camPos = Rel(-3.6f, 3.2f, 1.1f);
    Vector3 lookAt = Rel(0.0f, 0.0f, 0.2f);

    if (!g_doorsOpen) N::SetVehicleDoorsShut(g_shopVeh, FALSE);

    switch (mode) {
    case 1: camPos = Rel(-1.2f, 4.0f, 0.8f);  lookAt = Rel(0.0f, 1.5f, 0.1f); break;
    case 2: camPos = Rel(1.5f, -4.2f, 0.9f);  lookAt = Rel(0.0f, -1.5f, 0.1f); break;
    case 3: camPos = Rel(-3.0f, 0.5f, 0.35f); lookAt = Rel(-0.8f, 0.8f, -0.1f); break;
    case 4:
        N::SetVehicleDoorOpen(g_shopVeh, 0, FALSE, FALSE);
        camPos = Rel(-1.6f, -0.6f, 0.95f); lookAt = Rel(0.2f, 0.4f, 0.35f); break;
    case 5:
        N::SetVehicleDoorOpen(g_shopVeh, 4, FALSE, FALSE);
        camPos = Rel(-1.4f, 3.2f, 1.45f); lookAt = Rel(0.0f, 1.4f, 0.3f); break;
    case 6:
        N::SetVehicleDoorOpen(g_shopVeh, 5, FALSE, FALSE);
        camPos = Rel(0.8f, -3.6f, 1.35f); lookAt = Rel(0.0f, -1.6f, 0.35f); break;
    default: break;
    }

    N::SetCamCoord(g_shopCam, camPos.x, camPos.y, camPos.z);
    N::PointCamAtCoord(g_shopCam, lookAt.x, lookAt.y, lookAt.z);
    N::SetCamFov(g_shopCam, 45.0f);
    N::RenderScriptCams(TRUE, TRUE, 450, TRUE, FALSE);
}

// ============================================================================
// SHOP FLOW
// ============================================================================
static int SlotCount(Vehicle v, int slot) {
    if (slot == SLOT_LIVERY1) return N::GetVehicleLiveryCount(v);
    if (slot == SLOT_LIVERY2) return N::GetVehicleLivery2Count(v);
    return N::GetNumVehicleMods(v, slot);
}
static bool SlotHasStock(int slot) { return slot < SLOT_LIVERY1; }
static int SlotBase(int slot) {
    if (slot == SLOT_LIVERY1) return g_base.livery;
    if (slot == SLOT_LIVERY2) return g_base.livery2;
    return (slot >= 0 && slot < MOD_SLOTS) ? g_base.mods[slot] : -1;
}
static void SetSlotBase(int slot, int idx) {
    if (slot == SLOT_LIVERY1) g_base.livery = idx;
    else if (slot == SLOT_LIVERY2) g_base.livery2 = idx;
    else if (slot >= 0 && slot < MOD_SLOTS) g_base.mods[slot] = idx;
}
static void SlotApply(Vehicle v, int slot, int idx) {
    if (slot == SLOT_LIVERY1)      { if (idx >= 0) N::SetVehicleLivery(v, idx); }
    else if (slot == SLOT_LIVERY2) { if (idx >= 0) N::SetVehicleLivery2(v, idx); }
    else ApplyMod(v, slot, idx);
}

static bool GroupAvailable(int groupSlot) {
    const std::vector<ModCategory>* kids = GroupChildren(groupSlot);
    if (!kids) return false;
    for (size_t i = 0; i < kids->size(); ++i)
        if (SlotCount(g_shopVeh, (*kids)[i].slot) > 0) return true;
    return false;
}
static bool CategoryAvailable(const ModCategory& c) {
    if (IsGroupSlot(c.slot)) return GroupAvailable(c.slot);
    if (c.slot < 0 || c.slot == 18) return true;      // specials and the turbo toggle are always usable
    return SlotCount(g_shopVeh, c.slot) > 0;
}

static void RebuildVisibleCategories() {
    g_visibleCategories.clear();
    g_visibleAvail.clear();
    if (!g_shopVeh) return;
    N::SetVehicleModKit(g_shopVeh, 0);

    bool hasUpgrade = !GetUpgradeTarget(g_shopVeh).empty();
    for (const auto& cat : ALL_CATEGORIES) {
        if (cat.slot == -100 && !hasUpgrade) continue;
        bool avail = CategoryAvailable(cat);
        if (!avail && !Cfg::kShowUnavailable) continue;
        g_visibleCategories.push_back(cat);
        g_visibleAvail.push_back(avail ? 1 : 0);
    }
    if (g_mainIdx >= (int)g_visibleCategories.size()) g_mainIdx = 0;
}

static void BuildModNames() {
    g_modNames.clear();
    int n = SlotCount(g_shopVeh, g_activeSlot);
    for (int i = 0; i < n; ++i) {
        std::string name;
        if (g_activeSlot < SLOT_LIVERY1) {
            const char* lbl = N::GetModTextLabel(g_shopVeh, g_activeSlot, i);
            if (lbl && lbl[0] != '\0') {
                const char* t = N::GetLabelText(lbl);
                if (t && std::strcmp(t, "NULL") != 0) name = t;
            }
        }
        if (name.empty()) name = std::string(g_activeSlot < SLOT_LIVERY1 ? "Option #" : "Livery ") + std::to_string(i + 1);
        g_modNames.push_back(name);
    }
}

// Writes what this exact vehicle supports to the log, so you can verify every
// category (Interior, Engine Bay, Audio, Liveries, ...) per car.
static void LogAvailability() {
    if (!Cfg::kLog) return;
    std::string have, none;
    auto note = [&](const ModCategory& c) {
        if (c.slot < 0 || c.slot == 18) return;
        int n = SlotCount(g_shopVeh, c.slot);
        std::string e = c.name + "(" + std::to_string(c.slot) + ")=" + std::to_string(n) + "  ";
        if (n > 0) have += e; else none += e;
    };
    for (size_t i = 0; i < ALL_CATEGORIES.size(); ++i) {
        const ModCategory& c = ALL_CATEGORIES[i];
        if (IsGroupSlot(c.slot)) {
            const std::vector<ModCategory>* kids = GroupChildren(c.slot);
            for (size_t k = 0; kids && k < kids->size(); ++k) note((*kids)[k]);
        } else note(c);
    }
    Log("[Avail] " + g_vehName + " HAS: " + have);
    Log("[Avail] " + g_vehName + " NONE: " + none);
}

static void ConvertToBennysCustom() {
    std::string targetName = GetUpgradeTarget(g_shopVeh);
    if (targetName.empty()) return;

    Hash th = H(targetName.c_str());
    if (!TryCharge(Cfg::kConvertCost)) return;

    N::RequestModel(th);
    DWORD t0 = GetTickCount();
    while (!N::HasModelLoaded(th) && GetTickCount() - t0 < 3000) WAIT(10);
    if (!N::HasModelLoaded(th)) {
        Refund(Cfg::kConvertCost);
        Notify("~r~That Benny's model isn't installed in your game.");
        Log("[Convert] model failed to load: " + targetName);
        return;
    }

    std::string plate = N::GetVehicleNumberPlateText(g_shopVeh) ? N::GetVehicleNumberPlateText(g_shopVeh) : "";
    Vehicle oldVeh = g_shopVeh;
    Vehicle nv = N::CreateVehicle(th, WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z, (float)Cfg::kShopHeading, FALSE, TRUE);
    if (!nv) {
        Refund(Cfg::kConvertCost);
        N::SetModelAsNoLongerNeeded(th);
        Notify("~r~Couldn't create the Benny's vehicle.");
        return;
    }

    N::SetEntityAsMissionEntity(nv, TRUE, TRUE);
    N::SetVehicleModKit(nv, 0);
    ApplySnap(nv, g_base);
    if (!plate.empty()) N::SetVehicleNumberPlateText(nv, plate.c_str());
    N::SetVehicleOnGroundProperly(nv);
    N::FreezeEntityPosition(nv, TRUE);
    N::SetVehicleEngineOn(nv, TRUE, TRUE, FALSE);
    N::SetVehicleLights(nv, 2);
    N::SetPedIntoVehicle(N::PlayerPedId(), nv, -1);

    // DELETE_VEHICLE only works on mission entities the script owns.
    N::SetEntityAsMissionEntity(oldVeh, TRUE, TRUE);
    N::DeleteVehicle(&oldVeh);
    N::SetModelAsNoLongerNeeded(th);

    g_shopVeh = nv;
    g_base = Capture(nv);
    CacheVehicleName(nv);
    g_camMode = -1;
    Sfx("CAR_BIKE_UPGRADE", "HUD_AWARDS");
    RebuildVisibleCategories();
    Log("[Convert] converted to " + targetName);
}

static void EnterBennysWorkshop(Vehicle veh) {
    N::SetEntityAsMissionEntity(veh, TRUE, TRUE);   // keep traffic cars from despawning while we use them
    FadeOutWait(500);

    g_shopVeh = veh;
    g_inShop = true;
    g_screen = SC_MAIN;
    g_mainIdx = 0;
    g_subIdx = 0;
    g_doorsOpen = false;
    g_camMode = -1;

    N::SetEntityCoords(veh, WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z, FALSE, FALSE, FALSE, TRUE);
    N::SetEntityHeading(veh, (float)Cfg::kShopHeading);
    N::FreezeEntityPosition(veh, TRUE);

    int id = N::GetInteriorAtCoords(WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z);
    if (id != 0) N::PinInteriorInMemory(id);
    WAIT(600);   // let the interior and collision stream in while the screen is black
    N::SetVehicleOnGroundProperly(veh);
    N::SetVehicleEngineOn(veh, TRUE, TRUE, FALSE);
    N::SetVehicleLights(veh, 2);

    g_base = Capture(veh);
    g_neonPending = g_neonApplied = -1;
    CacheVehicleName(veh);
    RebuildVisibleCategories();
    LogAvailability();
    N::DisplayRadar(FALSE);
    SetPreviewCamera(0);

    WAIT(250);
    N::DoScreenFadeIn(500);
    Log("[Shop] entered, interior id " + std::to_string(id));
}

static void LeaveShopCommon() {
    N::RenderScriptCams(FALSE, FALSE, 0, TRUE, FALSE);
    if (N::DoesCamExist(g_shopCam)) { N::DestroyCam(g_shopCam, FALSE); g_shopCam = 0; }
    N::DisplayRadar(TRUE);
    g_inShop = false;
    g_camMode = -1;
}

static void ExitBennysWorkshop() {
    FadeOutWait(500);
    RevertPreview();
    LeaveShopCommon();

    if (g_shopVeh && N::DoesEntityExist(g_shopVeh)) {
        N::SetVehicleDoorsShut(g_shopVeh, TRUE);
        N::FreezeEntityPosition(g_shopVeh, FALSE);
        N::SetEntityCoords(g_shopVeh, SHOP_EXIT_POS.x, SHOP_EXIT_POS.y, SHOP_EXIT_POS.z, FALSE, FALSE, FALSE, TRUE);
        N::SetEntityHeading(g_shopVeh, 0.0f);
        N::SetVehicleOnGroundProperly(g_shopVeh);
    }
    g_shopVeh = 0;
    g_exitCooldown = GetTickCount() + 2000;
    WAIT(250);
    N::DoScreenFadeIn(500);
    Log("[Shop] exited");
}

// Used if the player dies / the player object vanishes while inside.
static void EmergencyCleanup() {
    LeaveShopCommon();
    if (g_shopVeh && N::DoesEntityExist(g_shopVeh)) N::FreezeEntityPosition(g_shopVeh, FALSE);
    g_shopVeh = 0;
    N::DoScreenFadeIn(300);
    Log("[Shop] emergency cleanup");
}

// ============================================================================
// MENU DRAWING
// ============================================================================
static void DrawMenuText(const std::string& text, float x, float y, float scale, int r, int g, int b, bool rightAlign = false) {
    N::SetTextFont(0);
    N::SetTextScale(scale, scale);
    N::SetTextColour(r, g, b, 255);
    if (rightAlign) {
        N::SetTextRightJustify(TRUE);
        N::SetTextWrap(0.0f, x);
    }
    N::BeginTextCommandDisplayText("STRING");
    N::AddTextComponentString(text.c_str());
    N::EndTextCommandDisplayText(x, y);
}

static void DrawMenuUI(const std::string& title, const std::vector<std::string>& items,
                       const std::vector<std::string>& right, int selected) {
    const float menuX = 0.14f, menuW = 0.24f, headerY = 0.08f, headerH = 0.07f, rowH = 0.034f;
    const int maxVisible = 12;

    N::DrawRect(menuX, headerY, menuW, headerH, 165, 25, 25, 240);
    DrawMenuText("BENNY'S MOTOR WORKS", menuX - 0.11f, headerY - 0.022f, 0.45f, 255, 255, 255);
    DrawMenuText(title, menuX - 0.11f, headerY + 0.008f, 0.28f, 230, 230, 230);
    if (!g_vehName.empty()) DrawMenuText(g_vehName, menuX + 0.112f, headerY + 0.008f, 0.26f, 230, 230, 230, true);

    int total = (int)items.size();
    int start = 0;
    if (selected >= maxVisible) start = selected - maxVisible + 1;
    int end = (std::min)(total, start + maxVisible);

    for (int i = start; i < end; ++i) {
        int row = i - start;
        float y = headerY + (headerH * 0.5f) + (rowH * 0.5f) + (row * rowH);
        bool sel = (i == selected);
        bool hasRight = i < (int)right.size() && !right[i].empty();
        if (sel) {
            N::DrawRect(menuX, y, menuW, rowH, 245, 245, 245, 240);
            DrawMenuText(items[i], menuX - 0.112f, y - 0.012f, 0.30f, 15, 15, 15);
            if (hasRight) DrawMenuText(right[i], menuX + 0.112f, y - 0.012f, 0.28f, 15, 15, 15, true);
        } else {
            N::DrawRect(menuX, y, menuW, rowH, 15, 15, 15, 205);
            DrawMenuText(items[i], menuX - 0.112f, y - 0.012f, 0.30f, 240, 240, 240);
            if (hasRight) DrawMenuText(right[i], menuX + 0.112f, y - 0.012f, 0.28f, 180, 180, 180, true);
        }
    }

    // footer: cash on the left, position on the right, hint underneath
    float fy = headerY + (headerH * 0.5f) + (rowH * 0.5f) + ((end - start) * rowH);
    N::DrawRect(menuX, fy, menuW, rowH, 25, 25, 25, 230);
    int cash = GetCash();
    if (Cfg::kUsePrices && cash >= 0) DrawMenuText(Money(cash), menuX - 0.112f, fy - 0.012f, 0.28f, 114, 204, 114);
    if (total > 0) DrawMenuText(std::to_string(selected + 1) + " / " + std::to_string(total), menuX + 0.112f, fy - 0.012f, 0.26f, 200, 200, 200, true);
    DrawMenuText("UP/DOWN select  LEFT/RIGHT adjust  ENTER buy  BACK return", menuX - 0.112f, fy + rowH * 0.6f, 0.22f, 200, 200, 200);
}

// ============================================================================
// MENU LOGIC
// ============================================================================
struct Input { bool up = false, down = false, left = false, right = false, enter = false, back = false; };

static Input ReadInput() {
    Input in;
    in.up    = N::IsDisabledControlJustPressed(0, 172) != 0;
    in.down  = N::IsDisabledControlJustPressed(0, 173) != 0;
    in.left  = N::IsDisabledControlJustPressed(0, 174) != 0;
    in.right = N::IsDisabledControlJustPressed(0, 175) != 0;
    in.enter = N::IsDisabledControlJustPressed(0, 176) || N::IsDisabledControlJustPressed(0, 201);
    in.back  = N::IsDisabledControlJustPressed(0, 177) || N::IsDisabledControlJustPressed(0, 202);
    return in;
}

// returns true when the selection moved
static bool Nav(const Input& in, int count, int& idx) {
    if (count <= 0) { idx = 0; return false; }
    if (idx >= count) idx = 0;
    if (in.up)   { idx = (idx - 1 + count) % count; Sfx("NAV_UP_DOWN"); return true; }
    if (in.down) { idx = (idx + 1) % count;         Sfx("NAV_UP_DOWN"); return true; }
    return false;
}

static void GoBackToMain() {
    RevertPreview();
    g_screen = SC_MAIN;
    g_subIdx = 0;
    Sfx("BACK");
}

static void ClearWantedAfterPaint() {
    if (!Cfg::kClearWantedOnRepaint) return;
    Player p = N::PlayerId();
    if (N::GetPlayerWantedLevel(p) > 0) {
        N::SetPlayerWantedLevel(p, 0, FALSE);
        N::SetPlayerWantedLevelNow(p, FALSE);
        Notify("Fresh paint - the cops lost you.");
    }
}

static void OpenSlot(const ModCategory& c, bool fromGroup) {
    g_activeSlot = c.slot;
    g_activeName = c.name;
    g_modFromGroup = fromGroup;
    BuildModNames();
    int base = SlotBase(c.slot);
    g_subIdx = SlotHasStock(c.slot) ? base + 1 : (base < 0 ? 0 : base);
    g_screen = SC_MODS;
}

static void OpenGroup(const ModCategory& c) {
    const std::vector<ModCategory>* kids = GroupChildren(c.slot);
    if (!kids) return;
    g_groupChildren = kids;
    g_groupName = c.name;
    g_groupMap.clear();
    g_groupCounts.clear();
    for (size_t i = 0; i < kids->size(); ++i) {
        int n = SlotCount(g_shopVeh, (*kids)[i].slot);
        if (n > 0 || Cfg::kShowUnavailable) { g_groupMap.push_back((int)i); g_groupCounts.push_back(n); }
    }
    // liveries: when the car only has one livery system, skip the extra level
    if (c.slot == GRP_LIVERY && g_groupMap.size() == 1 && g_groupCounts[0] > 0) {
        OpenSlot((*kids)[g_groupMap[0]], false);
        g_activeName = c.name;
        return;
    }
    g_screen = SC_GROUP;
    g_subIdx = 0;
}

static void ScreenMain(const Input& in) {
    std::vector<std::string> items, badges;
    for (size_t i = 0; i < g_visibleCategories.size(); ++i) {
        const ModCategory& c = g_visibleCategories[i];
        bool avail = (i < g_visibleAvail.size()) ? (g_visibleAvail[i] != 0) : true;
        items.push_back(c.name);
        if (!avail)              badges.push_back("N/A");
        else if (c.slot == -100) badges.push_back(Cfg::kUsePrices ? Money(Cfg::kConvertCost) : "UPGRADE");
        else if (c.slot == -101) badges.push_back(PriceLabel(Cfg::kRepairCost));
        else                     badges.push_back("");
    }
    if (items.empty()) { if (in.back) ExitBennysWorkshop(); return; }

    Nav(in, (int)items.size(), g_mainIdx);
    SetPreviewCamera(g_visibleCategories[g_mainIdx].camMode);

    if (in.enter) {
        ModCategory cat = g_visibleCategories[g_mainIdx];      // copy: Rebuild below may reallocate the list
        bool avail = (g_mainIdx < (int)g_visibleAvail.size()) ? (g_visibleAvail[g_mainIdx] != 0) : true;
        int slot = cat.slot;
        g_subIdx = 0;
        if (!avail) {
            Sfx("ERROR");
        } else {
            Sfx("SELECT");
            if (slot == -100)      ConvertToBennysCustom();
            else if (slot == -101) {
                if (TryCharge(Cfg::kRepairCost)) {
                    N::SetVehicleFixed(g_shopVeh);
                    N::SetVehicleDirtLevel(g_shopVeh, 0.0f);
                    g_base = Capture(g_shopVeh);   // SET_VEHICLE_FIXED can reset some state
                }
            }
            else if (slot == -102) g_screen = SC_LIGHTS;
            else if (slot == -103) { g_screen = SC_PLATES; g_subIdx = g_base.plate; }
            else if (slot == -104) g_screen = SC_COLOURS;
            else if (slot == -105) g_screen = SC_WHEELS;
            else if (slot == -106) { g_screen = SC_TINT; g_subIdx = g_base.tint; }
            else if (slot == -107) {
                g_doorsOpen = !g_doorsOpen;
                if (g_doorsOpen) { for (int d = 0; d < 6; ++d) N::SetVehicleDoorOpen(g_shopVeh, d, FALSE, FALSE); }
                else N::SetVehicleDoorsShut(g_shopVeh, FALSE);
            }
            else if (slot == -199) { ExitBennysWorkshop(); return; }
            else if (IsGroupSlot(slot)) OpenGroup(cat);
            else if (slot == 18) {
                bool want = !g_base.turbo;
                if (!want || TryCharge(ModPrice(18, 0))) {
                    N::ToggleVehicleMod(g_shopVeh, 18, want);
                    g_base.turbo = want;
                }
            }
            else OpenSlot(cat, false);
        }
        if (g_screen != SC_MAIN || !g_inShop) return;
    }
    if (in.back) { ExitBennysWorkshop(); return; }
    if (g_inShop) DrawMenuUI("CATEGORIES", items, badges, g_mainIdx);
}

static void ScreenGroup(const Input& in) {
    if (!g_groupChildren || g_groupMap.empty()) { g_screen = SC_MAIN; g_subIdx = 0; return; }

    std::vector<std::string> items, badges;
    for (size_t i = 0; i < g_groupMap.size(); ++i) {
        const ModCategory& k = (*g_groupChildren)[g_groupMap[i]];
        items.push_back(k.name);
        badges.push_back(g_groupCounts[i] > 0 ? std::to_string(g_groupCounts[i]) : std::string("N/A"));
    }

    Nav(in, (int)items.size(), g_subIdx);
    SetPreviewCamera((*g_groupChildren)[g_groupMap[g_subIdx]].camMode);

    if (in.enter) {
        if (g_groupCounts[g_subIdx] <= 0) {
            Sfx("ERROR");
        } else {
            Sfx("SELECT");
            g_groupSel = g_subIdx;
            OpenSlot((*g_groupChildren)[g_groupMap[g_subIdx]], true);
            return;
        }
    }
    if (in.back) { g_screen = SC_MAIN; g_subIdx = 0; Sfx("BACK"); return; }
    DrawMenuUI(g_groupName, items, badges, g_subIdx);
}

static void ScreenMods(const Input& in) {
    bool hasStock = SlotHasStock(g_activeSlot);
    int off = hasStock ? 1 : 0;
    int baseIdx = SlotBase(g_activeSlot);

    std::vector<std::string> items, badges;
    if (hasStock) { items.push_back("Stock"); badges.push_back(baseIdx == -1 ? "[INSTALLED]" : ""); }
    for (int i = 0; i < (int)g_modNames.size(); ++i) {
        items.push_back(g_modNames[i]);
        badges.push_back(baseIdx == i ? "[INSTALLED]" : PriceLabel(ModPrice(g_activeSlot, i)));
    }

    if (Nav(in, (int)items.size(), g_subIdx)) SlotApply(g_shopVeh, g_activeSlot, g_subIdx - off);

    if (in.enter && !items.empty()) {
        int idx = g_subIdx - off;
        if (idx == baseIdx) {
            Sfx("ERROR");
        } else if (TryCharge(ModPrice(g_activeSlot, idx))) {
            SetSlotBase(g_activeSlot, idx);
        } else {
            SlotApply(g_shopVeh, g_activeSlot, baseIdx);   // couldn't afford it - put the old part back
            g_subIdx = (baseIdx + off < 0) ? 0 : baseIdx + off;
        }
    }
    if (in.back) {
        RevertPreview();
        Sfx("BACK");
        if (g_modFromGroup) { g_screen = SC_GROUP; g_subIdx = g_groupSel; }
        else                { g_screen = SC_MAIN;  g_subIdx = 0; }
        return;
    }
    DrawMenuUI(g_activeName, items, badges, g_subIdx);
}

static void ScreenColours(const Input& in) {
    int p = 0, s = 0, pearl = 0, wheel = 0, ic = 0, dc = 0;
    N::GetVehicleColours(g_shopVeh, &p, &s);
    N::GetVehicleExtraColours(g_shopVeh, &pearl, &wheel);
    N::GetVehicleExtraColour5(g_shopVeh, &ic);
    N::GetVehicleExtraColour6(g_shopVeh, &dc);
    if (ic < 0 || ic > 159) ic = 0;
    if (dc < 0 || dc > 159) dc = 0;

    std::vector<std::string> items = { "Primary Colour", "Secondary Colour", "Pearlescent", "Wheel Colour", "Interior Trim Colour", "Dashboard Colour" };
    std::vector<std::string> badges = {
        std::to_string(p), std::to_string(s), std::to_string(pearl), std::to_string(wheel),
        std::to_string(ic), std::to_string(dc)
    };

    Nav(in, (int)items.size(), g_subIdx);
    int delta = in.right ? 1 : (in.left ? -1 : 0);
    if (delta != 0) {
        Sfx("NAV_LEFT_RIGHT");
        switch (g_subIdx) {
        case 0: p = (p + delta + 224) % 224; N::SetVehicleColours(g_shopVeh, p, s); break;
        case 1: s = (s + delta + 224) % 224; N::SetVehicleColours(g_shopVeh, p, s); break;
        case 2: pearl = (pearl + delta + 160) % 160; N::SetVehicleExtraColours(g_shopVeh, pearl, wheel); break;
        case 3: wheel = (wheel + delta + 160) % 160; N::SetVehicleExtraColours(g_shopVeh, pearl, wheel); break;
        case 4: ic = (ic + delta + 160) % 160; N::SetVehicleInteriorColor(g_shopVeh, ic); break;
        case 5: dc = (dc + delta + 160) % 160; N::SetVehicleDashboardColor(g_shopVeh, dc); break;
        default: break;
        }
    }

    if (in.enter) {
        bool changed = false;
        switch (g_subIdx) {
        case 0: changed = (p != g_base.pCol); break;
        case 1: changed = (s != g_base.sCol); break;
        case 2: changed = (pearl != g_base.pearl); break;
        case 3: changed = (wheel != g_base.wheelCol); break;
        case 4: changed = (ic != g_base.intCol); break;
        case 5: changed = (dc != g_base.dashCol); break;
        default: break;
        }
        if (!changed) Sfx("ERROR");
        else if (TryCharge(PRICE_PAINT)) {
            switch (g_subIdx) {
            case 0: g_base.pCol = p; break;
            case 1: g_base.sCol = s; break;
            case 2: g_base.pearl = pearl; break;
            case 3: g_base.wheelCol = wheel; break;
            case 4: g_base.intCol = ic; break;
            case 5: g_base.dashCol = dc; break;
            default: break;
            }
            if (g_subIdx <= 1) ClearWantedAfterPaint();
        }
    }
    if (in.back) { GoBackToMain(); return; }
    DrawMenuUI("RESPRAY  (LEFT/RIGHT, ENTER = BUY)", items, badges, g_subIdx);
}

static void ScreenWheels(const Input& in) {
    int wt = N::GetVehicleWheelType(g_shopVeh);
    if (wt < 0 || wt > 12) wt = 8;
    int cur = N::GetVehicleMod(g_shopVeh, 23);
    int maxW = N::GetNumVehicleMods(g_shopVeh, 23);
    bool custom = N::GetVehicleModVariation(g_shopVeh, 23) != 0;
    bool bullet = !N::GetVehicleTyresCanBurst(g_shopVeh);

    std::vector<std::string> items = { "Wheel Category", "Wheel Style", "Custom / Whitewall Tyres", "Bulletproof Tyres" };
    std::vector<std::string> badges = {
        WHEEL_TYPES[wt], std::to_string(cur + 1) + "/" + std::to_string(maxW),
        custom ? "ON" : (std::string("OFF  ") + PriceLabel(PRICE_TYRE_CUSTOM)),
        bullet ? "ON" : (std::string("OFF  ") + PriceLabel(PRICE_BULLETPROOF))
    };

    Nav(in, (int)items.size(), g_subIdx);
    int delta = in.right ? 1 : (in.left ? -1 : 0);
    if (delta != 0) {
        if (g_subIdx == 0) {
            wt = (wt + delta + 13) % 13;
            N::SetVehicleWheelType(g_shopVeh, wt);
            if (N::GetNumVehicleMods(g_shopVeh, 23) > 0) N::SetVehicleMod(g_shopVeh, 23, 0, custom);
            if (N::GetNumVehicleMods(g_shopVeh, 24) > 0) N::SetVehicleMod(g_shopVeh, 24, 0, custom);
        } else if (g_subIdx == 1 && maxW > 0) {
            int next = (cur + delta + maxW) % maxW;
            N::SetVehicleMod(g_shopVeh, 23, next, custom);
            if (N::GetNumVehicleMods(g_shopVeh, 24) > next) N::SetVehicleMod(g_shopVeh, 24, next, custom);
        }
        Sfx("NAV_LEFT_RIGHT");
    }

    if (in.enter) {
        if (g_subIdx == 0 || g_subIdx == 1) {
            bool changed = (wt != g_base.wheelType) || (cur != g_base.mods[23]);
            if (!changed) Sfx("ERROR");
            else if (TryCharge(PRICE_WHEEL)) {
                g_base.wheelType = wt;
                g_base.mods[23] = N::GetVehicleMod(g_shopVeh, 23);
                g_base.mods[24] = N::GetVehicleMod(g_shopVeh, 24);
            }
        } else if (g_subIdx == 2) {
            bool want = !custom;
            if (!want || TryCharge(PRICE_TYRE_CUSTOM)) {
                if (cur >= 0) N::SetVehicleMod(g_shopVeh, 23, cur, want);
                int rear = N::GetVehicleMod(g_shopVeh, 24);
                if (rear >= 0) N::SetVehicleMod(g_shopVeh, 24, rear, want);
                g_base.customTyres = want;
            }
        } else if (g_subIdx == 3) {
            bool want = !bullet;
            if (!want || TryCharge(PRICE_BULLETPROOF)) {
                N::SetVehicleTyresCanBurst(g_shopVeh, want ? FALSE : TRUE);
                g_base.canBurst = !want;
            }
        }
    }
    if (in.back) { GoBackToMain(); return; }
    DrawMenuUI("WHEELS & TYRES", items, badges, g_subIdx);
}

static int NormXenon(int xc) { return (xc >= 0 && xc <= 12) ? xc : -1; }

static void ScreenLights(const Input& in) {
    bool xenon = N::IsToggleModOn(g_shopVeh, 22) != 0;
    bool neons = N::IsVehicleNeonLightEnabled(g_shopVeh, 0) != 0;
    bool smoke = N::IsToggleModOn(g_shopVeh, 20) != 0;
    int  xc    = NormXenon(N::GetVehicleXenonLightColorIndex(g_shopVeh));

    std::vector<std::string> items = { "Xenon Headlights", "Headlight Colour", "Underglow Neons", "Neon Colour", "Tyre Smoke" };
    std::vector<std::string> badges = {
        xenon ? "ON" : (std::string("OFF  ") + PriceLabel(PRICE_XENON)),
        xc < 0 ? "Default" : XENON_NAMES[xc],
        neons ? "ON" : (std::string("OFF  ") + PriceLabel(PRICE_NEON)),
        g_neonPending < 0 ? "Pick colour" : NEON_PRESETS[g_neonPending].name,
        smoke ? "ON" : (std::string("OFF  ") + PriceLabel(PRICE_SMOKE))
    };

    Nav(in, (int)items.size(), g_subIdx);
    int delta = in.right ? 1 : (in.left ? -1 : 0);
    if (delta != 0) {
        Sfx("NAV_LEFT_RIGHT");
        if (g_subIdx == 1) {
            xc += delta;
            if (xc < -1) xc = 12;
            if (xc > 12) xc = -1;
            N::SetVehicleXenonLightsColor(g_shopVeh, xc < 0 ? 255 : xc);   // live preview, reverted on Back
        } else if (g_subIdx == 3) {
            if (g_neonPending < 0) g_neonPending = (delta > 0) ? 0 : 6;
            else g_neonPending = (g_neonPending + delta + 7) % 7;          // pending only - applied when bought
        }
    }

    if (in.enter) {
        if (g_subIdx == 0) {
            bool want = !xenon;
            if (!want || TryCharge(PRICE_XENON)) { N::ToggleVehicleMod(g_shopVeh, 22, want); g_base.xenon = want; }
        } else if (g_subIdx == 1) {
            if (xc == g_base.xenonCol) Sfx("ERROR");
            else if (TryCharge(PRICE_XENON_COL)) g_base.xenonCol = xc;
        } else if (g_subIdx == 2) {
            bool want = !neons;
            if (!want || TryCharge(PRICE_NEON)) {
                for (int i = 0; i < 4; ++i) { N::SetVehicleNeonLightEnabled(g_shopVeh, i, want); g_base.neon[i] = want; }
            }
        } else if (g_subIdx == 3) {
            if (g_neonPending < 0 || g_neonPending == g_neonApplied) Sfx("ERROR");
            else if (TryCharge(PRICE_NEON_COL)) {
                const NamedRGB& n = NEON_PRESETS[g_neonPending];
                N::SetVehicleNeonLightsColour(g_shopVeh, n.r, n.g, n.b);
                g_neonApplied = g_neonPending;
            }
        } else if (g_subIdx == 4) {
            bool want = !smoke;
            if (!want || TryCharge(PRICE_SMOKE)) { N::ToggleVehicleMod(g_shopVeh, 20, want); g_base.smoke = want; }
        }
    }
    if (in.back) { GoBackToMain(); return; }
    DrawMenuUI("LIGHTS & NEONS", items, badges, g_subIdx);
}

static void ScreenPlates(const Input& in) {
    int cur = N::GetVehicleNumberPlateTextIndex(g_shopVeh);
    std::vector<std::string> items, badges;
    for (int i = 0; i < 6; ++i) {
        items.push_back(PLATE_NAMES[i]);
        badges.push_back(g_base.plate == i ? "[INSTALLED]" : PriceLabel(PRICE_PLATE));
    }
    if (Nav(in, 6, g_subIdx)) N::SetVehicleNumberPlateTextIndex(g_shopVeh, g_subIdx);
    if (in.enter) {
        if (cur == g_base.plate) Sfx("ERROR");
        else if (TryCharge(PRICE_PLATE)) g_base.plate = cur;
        else { N::SetVehicleNumberPlateTextIndex(g_shopVeh, g_base.plate); g_subIdx = g_base.plate; }
    }
    if (in.back) { GoBackToMain(); return; }
    DrawMenuUI("LICENSE PLATES", items, badges, g_subIdx);
}

static void ScreenTint(const Input& in) {
    int cur = N::GetVehicleWindowTint(g_shopVeh);
    std::vector<std::string> items, badges;
    for (int i = 0; i < 6; ++i) {
        items.push_back(TINT_NAMES[i]);
        badges.push_back(g_base.tint == i ? "[INSTALLED]" : PriceLabel(PRICE_TINT));
    }
    if (Nav(in, 6, g_subIdx)) N::SetVehicleWindowTint(g_shopVeh, g_subIdx);
    if (in.enter) {
        if (cur == g_base.tint) Sfx("ERROR");
        else if (TryCharge(PRICE_TINT)) g_base.tint = cur;
        else { N::SetVehicleWindowTint(g_shopVeh, g_base.tint); g_subIdx = g_base.tint; }
    }
    if (in.back) { GoBackToMain(); return; }
    DrawMenuUI("WINDOW TINT", items, badges, g_subIdx);
}

static void ProcessShopMenu() {
    N::DisableAllControlActions(0);
    N::DisplayRadar(FALSE);

    if (!g_shopVeh || !N::DoesEntityExist(g_shopVeh)) { EmergencyCleanup(); return; }

    Input in = ReadInput();
    switch (g_screen) {
    case SC_MAIN:    ScreenMain(in);    break;
    case SC_GROUP:   ScreenGroup(in);   break;
    case SC_MODS:    ScreenMods(in);    break;
    case SC_COLOURS: ScreenColours(in); break;
    case SC_WHEELS:  ScreenWheels(in);  break;
    case SC_LIGHTS:  ScreenLights(in);  break;
    case SC_PLATES:  ScreenPlates(in);  break;
    case SC_TINT:    ScreenTint(in);    break;
    }
}

// ============================================================================
// MAIN SCRIPT ENTRY POINT
// ============================================================================
void ScriptMain() {
    g_logPath = ModDir() + "BennysSP.log";
    if (Cfg::kLog) { std::ofstream clr(g_logPath.c_str(), std::ios::trunc); }
    Log("[Boot] ScriptMain started.");
    InitBuildInfo();
    if (g_exe.ok && !g_exe.enhanced && g_exe.build < 350) {
        Log("[Boot] This game build predates the Lowriders DLC (1.0.350), so Benny's cannot exist. Script disabled.");
        return;
    }

    while (N::GetIsLoadingScreenActive() || !N::IsPlayerPlaying(N::PlayerId()) || !N::DoesEntityExist(N::PlayerPedId())) {
        WAIT(250);
    }
    WAIT(2000);

    Log("[Boot] Story mode ready.");
    RestartLoader("startup");
    Notify("~r~Benny's Original Motor Works~s~ ready. ~y~F10~s~ = map diagnostic, ~y~F9~s~ = restart the map loader.");

    while (true) {
        if (GetAsyncKeyState(VK_F10) & 1) DumpDiagnostics(true);
        if (GetAsyncKeyState(VK_F9) & 1) { RestartLoader("F9 pressed"); Notify("Benny's map loader restarted (see BennysSP.log)."); }

        // A new loading screen means a new session: forget what we saw so the checks run again.
        bool loadingNow = N::GetIsLoadingScreenActive() != 0;
        if (g_wasLoading && !loadingNow) {
            ++g_loadCycle;
            g_bennysDoorSeen = false; g_probeWarned = false; g_nearSince = 0; g_door = 0;
            Log("[Boot] Loading screen finished (load #" + std::to_string(g_loadCycle) + ").");
            RestartLoader("a loading screen finished");
        }
        g_wasLoading = loadingNow;
        LoaderTick();

        EnsureBlip();

        Ped ped = N::PlayerPedId();
        if (g_inShop && !N::IsPlayerPlaying(N::PlayerId())) EmergencyCleanup();

        if (N::DoesEntityExist(ped)) {
            Vector3 pos = N::GetEntityCoords(ped, TRUE);
            UpdateGarageShutter(pos);
            ProbeBennysMap(pos);

            if (g_inShop) {
                ProcessShopMenu();
            } else if (GetTickCount() > g_exitCooldown && N::IsPedInAnyVehicle(ped, FALSE)) {
                Vehicle veh = N::GetVehiclePedIsIn(ped, FALSE);
                if (N::GetPedInVehicleSeat(veh, -1) == ped && Dist(pos, SHOP_ENTER_POS) < 4.5f) {
                    N::BeginTextCommandDisplayHelp("STRING");
                    N::AddTextComponentString("Press ~INPUT_CONTEXT~ to enter ~r~Benny's Original Motor Works~s~.");
                    N::EndTextCommandDisplayHelp(0, FALSE, FALSE, -1);

                    if (N::IsControlJustPressed(0, 51)) {
                        std::string why;
                        if (CanEnterWith(veh, why)) EnterBennysWorkshop(veh);
                        else { Notify(("~r~" + why).c_str()); Sfx("ERROR"); Log("[Entry] refused: " + why); }
                    }
                }
            }
        }

        WAIT(0);
    }
}
