// ============================================================================
// BENNY'S ORIGINAL MOTOR WORKS - SINGLE PLAYER   (ScriptHookV .asi)
//
// Single-file rewrite for the Persistent-vehicle-mod- SDK layout.
// Written from scratch against the public feature list of the SHVDN mods;
// no code or assets from other mods are used.
//
// Config + log files are created next to GTA5.exe:
//     BennysSP.ini   (auto-created on first run)
//     BennysSP.log
//
// IMPORTANT - what this file can and cannot do:
//   * It runs the shop (entry rules, menus, cameras, pricing, conversions).
//   * It CANNOT create Benny's map data. The Benny's interior/props are Online
//     map content. Either enable [Map] EnableMpMap=1 in the INI, or provide the
//     map through a DLC pack / other loader. Press F10 near the shop to get a
//     diagnostic in the log telling you whether the Benny's props were found.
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
// PATHS, LOGGING, CONFIG
// ============================================================================
static std::string g_logPath;
static std::string g_iniPath;
static bool        g_debug = true;

static std::string ModDir() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string s(buf);
    size_t p = s.find_last_of("\\/");
    return (p == std::string::npos) ? std::string() : s.substr(0, p + 1);
}

static void Log(const std::string& msg) {
    if (!g_debug) return;
    std::ofstream f(g_logPath.c_str(), std::ios::app);
    if (f.is_open()) {
        f << "[" << (unsigned long)GetTickCount() << "] " << msg << "\n";
    }
}

struct Config {
    bool usePrices            = true;
    bool blockWhenWanted      = true;
    bool clearWantedOnRepaint = true;
    bool allowEmergency       = false;
    bool allowOversized       = false;
    bool showBlip             = true;
    bool enableMpMap          = false;
    bool requireBennysMap     = false;
    int  repairCost           = 500;
    int  convertCost          = 15000;
    int  probeSeconds         = 15;
    int  shopHeading          = 0;
};
static Config g_cfg;

static int IniInt(const char* section, const char* key, int def) {
    return (int)GetPrivateProfileIntA(section, key, def, g_iniPath.c_str());
}

static void WriteDefaultIni() {
    { std::ifstream t(g_iniPath.c_str()); if (t.good()) return; }
    std::ofstream f(g_iniPath.c_str());
    if (!f.is_open()) return;
    f << "; BennysSP.ini - place next to GTA5.exe. 1 = on, 0 = off.\n"
         "[General]\n"
         "UsePrices=1\n"
         "RepairCost=500\n"
         "ConvertCost=15000\n"
         "BlockWhenWanted=1\n"
         "ClearWantedOnRepaint=1\n"
         "AllowEmergency=0\n"
         "AllowOversized=0\n"
         "ShowBlip=1\n"
         "; Heading (degrees) the car faces inside the workshop\n"
         "ShopHeading=0\n"
         "\n"
         "[Map]\n"
         "; 1 = call the game's ON_ENTER_MP once at startup (loads Online map content in story mode)\n"
         "EnableMpMap=0\n"
         "; 1 = refuse entry unless the Benny's garage door prop was detected near the shop\n"
         "RequireBennysMap=0\n"
         "; seconds near the shop before warning that Benny's props are missing\n"
         "ProbeSeconds=15\n"
         "\n"
         "[Debug]\n"
         "Log=1\n";
}

static void LoadConfig() {
    g_cfg.usePrices            = IniInt("General", "UsePrices", 1) != 0;
    g_cfg.repairCost           = IniInt("General", "RepairCost", 500);
    g_cfg.convertCost          = IniInt("General", "ConvertCost", 15000);
    g_cfg.blockWhenWanted      = IniInt("General", "BlockWhenWanted", 1) != 0;
    g_cfg.clearWantedOnRepaint = IniInt("General", "ClearWantedOnRepaint", 1) != 0;
    g_cfg.allowEmergency       = IniInt("General", "AllowEmergency", 0) != 0;
    g_cfg.allowOversized       = IniInt("General", "AllowOversized", 0) != 0;
    g_cfg.showBlip             = IniInt("General", "ShowBlip", 1) != 0;
    g_cfg.shopHeading          = IniInt("General", "ShopHeading", 0);
    g_cfg.enableMpMap          = IniInt("Map", "EnableMpMap", 0) != 0;
    g_cfg.requireBennysMap     = IniInt("Map", "RequireBennysMap", 0) != 0;
    g_cfg.probeSeconds         = IniInt("Map", "ProbeSeconds", 15);
    g_debug                    = IniInt("Debug", "Log", 1) != 0;
}

// ============================================================================
// 64-BIT NATIVE WRAPPERS
// Everything above the "NEW" marker is unchanged from the original file.
// ============================================================================
namespace N {
    inline Hash GetHashKey(const char* s) { return invoke<Hash>(0xD24D37CC275948CC, s); }
    inline Ped PlayerPedId() { return invoke<Ped>(0xD80958FC74E988A6); }
    inline Player PlayerId() { return invoke<Player>(0x4F8644AF03D0E0D6); }
    inline BOOL IsPlayerPlaying(Player p) { return invoke<BOOL>(0x5E9564D8246B909A, p); }
    inline BOOL GetIsLoadingScreenActive() { return invoke<BOOL>(0x10D0A8F259E93EC3); }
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
    inline BOOL IsScreenFadedIn() { return invoke<BOOL>(0x5A859503B0C08678); }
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
    inline void SetVehicleInteriorColor(Vehicle v, int c) { invoke<Void>(0xF40DD601A65F7F19, v, c); }
    inline void SetVehicleDashboardColor(Vehicle v, int c) { invoke<Void>(0x6089CDF6A57F326C, v, c); }
    inline void SetVehicleWindowTint(Vehicle v, int tint) { invoke<Void>(0x57C51E6BAD752696, v, tint); }
    inline int GetVehicleWindowTint(Vehicle v) { return invoke<int>(0x0EE21293DAD47C95, v); }
    inline void SetVehicleNumberPlateTextIndex(Vehicle v, int idx) { invoke<Void>(0x9088EB5A43FFB0A1, v, idx); }
    inline int GetVehicleNumberPlateTextIndex(Vehicle v) { return invoke<int>(0xF11BC2DD9A3E7195, v); }
    inline const char* GetVehicleNumberPlateText(Vehicle v) { return invoke<const char*>(0x7CE1CCB9B293020E, v); }
    inline void SetVehicleNumberPlateText(Vehicle v, const char* txt) { invoke<Void>(0x95A88F0B409CDA47, v, txt); }
    inline void SetVehicleNeonLightEnabled(Vehicle v, int idx, BOOL toggle) { invoke<Void>(0x2AA720E4287BF269, v, idx, toggle); }
    inline BOOL IsVehicleNeonLightEnabled(Vehicle v, int idx) { return invoke<BOOL>(0x8C4B92553E4766A5, v, idx); }
    inline void SetVehicleNeonLightsColour(Vehicle v, int r, int g, int b) { invoke<Void>(0x8E0A582209A62695, v, r, g, b); }
    inline void SetVehicleXenonLightsColor(Vehicle v, int idx) { invoke<Void>(0xE41033B25D003A07, v, idx); }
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
    // Verified against a public native database:
    //   GET_VEHICLE_CLASS, STAT_GET_INT, STAT_SET_INT, GET_DISPLAY_NAME_FROM_VEHICLE_MODEL
    // Added from memory - confirm each name in your natives.h before trusting it:
    //   IS_MODEL_IN_CDIMAGE, IS_MODEL_A_VEHICLE, GET_PLAYER_WANTED_LEVEL,
    //   SET_PLAYER_WANTED_LEVEL(_NOW), IS_VALID_INTERIOR, IS_INTERIOR_READY,
    //   ON_ENTER_MP, ON_ENTER_SP, SET_VEHICLE_TYRE_SMOKE_COLOR, DISPLAY_RADAR,
    //   IS_SCREEN_FADED_IN
    inline int GetVehicleClass(Vehicle v) { return invoke<int>(0x29439776AAA00A62, v); }
    inline BOOL StatGetInt(Hash stat, int* out, int p2) { return invoke<BOOL>(0x767FBC2AC802EF3D, stat, out, p2); }
    inline BOOL StatSetInt(Hash stat, int val, BOOL save) { return invoke<BOOL>(0xB3271D7AB655B441, stat, val, save); }
    inline const char* GetDisplayNameFromVehicleModel(Hash m) { return invoke<const char*>(0xB215AAC32D25D019, m); }
    inline BOOL IsModelInCdimage(Hash m) { return invoke<BOOL>(0x35EDD5B2E3FF01C0, m); }
    inline BOOL IsModelAVehicle(Hash m) { return invoke<BOOL>(0x19AAC8F07BFEC53E, m); }
    inline int GetPlayerWantedLevel(Player p) { return invoke<int>(0xE28E54FFC2D6D1D3, p); }
    inline void SetPlayerWantedLevel(Player p, int lvl, BOOL delay) { invoke<Void>(0x39FF19C64EF7DA5B, p, lvl, delay); }
    inline void SetPlayerWantedLevelNow(Player p, BOOL delay) { invoke<Void>(0xE0A7D1E497FFCD6F, p, delay); }
    inline BOOL IsValidInterior(int id) { return invoke<BOOL>(0x26B0E73D7EAAF4D3, id); }
    inline BOOL IsInteriorReady(int id) { return invoke<BOOL>(0x6726BDCCC1932F0E, id); }
    inline void OnEnterMp() { invoke<Void>(0x0888C3502DBBEEF5); }
    inline void OnEnterSp() { invoke<Void>(0xD7C10C4A637992C9); }
    inline void SetVehicleTyreSmokeColor(Vehicle v, int r, int g, int b) { invoke<Void>(0xB5BA80F839791C0F, v, r, g, b); }
    inline void DisplayRadar(BOOL toggle) { invoke<Void>(0xA0EBB943C300E693, toggle); }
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

// slot < 0 are special entries handled by the menu code.
static const std::vector<ModCategory> ALL_CATEGORIES = {
    {"Upgrade to Benny's Custom", -100, 0},
    {"Repair Vehicle",            -101, 0},
    {"Engine",                     11,  5},
    {"Brakes",                     12,  3},
    {"Transmission",               13,  0},
    {"Suspension",                 15,  3},
    {"Armor",                      16,  0},
    {"Turbo",                      18,  5},
    {"Engine Block",               39,  5},
    {"Air Filter",                 40,  5},
    {"Struts",                     41,  5},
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
    {"Wheels & Tires",           -105,  3},
    {"Respray",                  -104,  0},
    {"Livery",                     48,  0},
    {"Lights & Neons",           -102,  1},
    {"Plates & Vanity",          -103,  2},
    {"Plate Holder",               25,  2},
    {"Vanity Plates",              26,  1},
    {"Window Tint",              -106,  0},
    {"Interior - Trim Design",     27,  4},
    {"Interior - Ornaments",       28,  4},
    {"Interior - Dashboard",       29,  4},
    {"Interior - Dials",           30,  4},
    {"Interior - Door Speakers",   31,  4},
    {"Interior - Seats",           32,  4},
    {"Interior - Steering Wheel",  33,  4},
    {"Interior - Shifter Leavers", 34,  4},
    {"Interior - Plaques",         35,  4},
    {"Audio - Speakers",           36,  6},
    {"Trunk",                      37,  6},
    {"Arch Cover",                 42,  3},
    {"Aerials",                    43,  2},
    {"Trim",                       44,  0},
    {"Tank",                       45,  0},
    {"Toggle Doors / Hood / Trunk",-107, 0},
    {"Exit Benny's Workshop",    -199,  0}
};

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
static const NamedRGB SMOKE_PRESETS[7] = {
    {"White", 254, 254, 254}, {"Black", 1, 1, 1}, {"Red", 255, 1, 1}, {"Blue", 0, 120, 255},
    {"Green", 0, 255, 80}, {"Orange", 255, 128, 0}, {"Purple", 150, 0, 255}
};
static const char* PLATE_NAMES[6] = { "Blue on White 1", "Yellow on Black", "Yellow on Blue", "Blue on White 2", "Blue on White 3", "Yankton" };
static const char* TINT_NAMES[6]  = { "None", "Pure Black", "Dark Smoke", "Light Smoke", "Stock", "Limo" };

// Placeholder prices - real LSC prices scale with vehicle value. Tune freely.
static const int PRICE_PAINT = 700, PRICE_WHEEL = 1500, PRICE_TYRE_CUSTOM = 300, PRICE_BULLETPROOF = 1000;
static const int PRICE_XENON = 1000, PRICE_XENON_COL = 200, PRICE_NEON = 2000, PRICE_NEON_COL = 200;
static const int PRICE_SMOKE = 1000, PRICE_SMOKE_COL = 200, PRICE_PLATE = 200, PRICE_TINT = 300;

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
    case 48: return 3000;
    default: return 500 + idx * 100;
    }
}

// ============================================================================
// STATE
// ============================================================================
enum Screen { SC_MAIN, SC_MODS, SC_COLOURS, SC_WHEELS, SC_LIGHTS, SC_PLATES, SC_TINT };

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
    bool valid = false;
};

// Menu state with no matching "get" native, tracked locally.
struct LocalState { int intCol; int dashCol; int xenonIdx; int neonPreset; int smokePreset; };

static Blip    g_blip = 0;
static bool    g_inShop = false;
static Vehicle g_shopVeh = 0;
static Cam     g_shopCam = 0;
static int     g_camMode = -1;
static bool    g_doorsOpen = false;
static Screen  g_screen = SC_MAIN;
static int     g_mainIdx = 0, g_subIdx = 0, g_activeSlot = -1;
static Snap       g_base;
static LocalState g_local     = { -1, -1, -1, 0, 0 };
static LocalState g_baseLocal = { -1, -1, -1, 0, 0 };
static std::vector<ModCategory> g_visibleCategories;
static std::vector<std::string> g_modNames;
static std::string g_vehName;
static DWORD g_exitCooldown = 0;

// Map / door state
static Object g_door = 0;
static float  g_doorZ = DOOR_CLOSED_Z;
static DWORD  g_doorFindTick = 0, g_doorMoveTick = 0;
static bool   g_bennysDoorSeen = false;
static DWORD  g_nearSince = 0, g_lastProbe = 0;
static bool   g_probeWarned = false;
static bool   g_mpEntered = false;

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
    float r = (float)g_cfg.shopHeading * 3.14159265f / 180.0f;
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
    return (g_cfg.usePrices && price > 0) ? Money(price) : std::string();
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
    if (!g_cfg.usePrices || cost <= 0) return true;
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
    if (!g_cfg.usePrices || cost <= 0) return;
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
}

static void ApplyLocal(Vehicle v, const LocalState& l) {
    if (l.intCol >= 0)  N::SetVehicleInteriorColor(v, l.intCol);
    if (l.dashCol >= 0) N::SetVehicleDashboardColor(v, l.dashCol);
    N::SetVehicleXenonLightsColor(v, l.xenonIdx < 0 ? 255 : l.xenonIdx);
    const NamedRGB& n = NEON_PRESETS[l.neonPreset];
    N::SetVehicleNeonLightsColour(v, n.r, n.g, n.b);
    const NamedRGB& s = SMOKE_PRESETS[l.smokePreset];
    N::SetVehicleTyreSmokeColor(v, s.r, s.g, s.b);
}

static void RevertPreview() {
    if (!g_shopVeh) return;
    ApplySnap(g_shopVeh, g_base);
    g_local = g_baseLocal;
    ApplyLocal(g_shopVeh, g_local);
}

// ------------------------------------------------------------ restrictions ---
static bool CanEnterWith(Vehicle v, std::string& why) {
    int cls = N::GetVehicleClass(v);
    switch (cls) {
    case 13: why = "Bicycles can't be modified here."; return false;
    case 14: case 15: case 16: case 21:
        why = "Benny's only works on land vehicles."; return false;
    case 18:
        if (!g_cfg.allowEmergency) { why = "Benny's won't touch emergency vehicles."; return false; }
        break;
    case 10: case 19: case 20:
        if (!g_cfg.allowOversized) { why = "That vehicle is too big for the workshop."; return false; }
        break;
    default: break;
    }
    if (g_cfg.blockWhenWanted && N::GetPlayerWantedLevel(N::PlayerId()) > 0) {
        why = "Lose the cops first."; return false;
    }
    if (g_cfg.requireBennysMap && !g_bennysDoorSeen) {
        why = "Benny's map data isn't loaded (see BennysSP.log)."; return false;
    }
    return true;
}

// ============================================================================
// MAP LOADING DIAGNOSTICS
// ============================================================================
static void DumpDiagnostics(bool notify) {
    int id = N::GetInteriorAtCoords(WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z);
    bool valid = (id != 0) && N::IsValidInterior(id);
    bool ready = valid && N::IsInteriorReady(id);
    Hash dm = H(BENNYS_DOOR_MODEL);
    bool modelKnown = N::IsModelInCdimage(dm) != 0;
    Object door = N::GetClosestObjectOfType(DOOR_OBJ_POS.x, DOOR_OBJ_POS.y, DOOR_OBJ_POS.z, 15.0f, dm, FALSE, FALSE, FALSE);

    char buf[300];
    std::snprintf(buf, sizeof(buf),
        "[Diag] interior=%d valid=%d ready=%d | %s model known=%d | door prop near shop=%d | mpmap requested by us=%d",
        id, (int)valid, (int)ready, BENNYS_DOOR_MODEL, (int)modelKnown, door ? 1 : 0, (int)g_mpEntered);
    Log(buf);
    if (notify) {
        std::snprintf(buf, sizeof(buf), "~r~Benny's~s~ interior ~y~%d~s~ ready ~y~%d~s~ | door prop ~y~%d~s~ | model ~y~%d",
            id, (int)ready, door ? 1 : 0, (int)modelKnown);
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
    if (now - g_nearSince > (DWORD)(g_cfg.probeSeconds * 1000)) {
        g_probeWarned = true;
        Log("[Map] Benny's garage door prop was NOT found. Benny's map data is not active.");
        DumpDiagnostics(false);
        Notify("~r~Benny's~s~ map data not detected. Set ~y~EnableMpMap=1~s~ in BennysSP.ini or load it another way. See BennysSP.log.");
    }
}

static void EnsureBlip() {
    if (!g_cfg.showBlip) return;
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
static void RebuildVisibleCategories() {
    g_visibleCategories.clear();
    if (!g_shopVeh) return;
    N::SetVehicleModKit(g_shopVeh, 0);

    std::string target = GetUpgradeTarget(g_shopVeh);
    bool hasUpgrade = !target.empty() && N::IsModelInCdimage(H(target.c_str())) && N::IsModelAVehicle(H(target.c_str()));

    for (const auto& cat : ALL_CATEGORIES) {
        if (cat.slot == -100)      { if (hasUpgrade) g_visibleCategories.push_back(cat); }
        else if (cat.slot < 0)     g_visibleCategories.push_back(cat);
        else if (cat.slot == 18)   g_visibleCategories.push_back(cat);
        else if (N::GetNumVehicleMods(g_shopVeh, cat.slot) > 0) g_visibleCategories.push_back(cat);
    }
    if (g_mainIdx >= (int)g_visibleCategories.size()) g_mainIdx = 0;
}

static void BuildModNames() {
    g_modNames.clear();
    int n = N::GetNumVehicleMods(g_shopVeh, g_activeSlot);
    for (int i = 0; i < n; ++i) {
        const char* lbl = N::GetModTextLabel(g_shopVeh, g_activeSlot, i);
        std::string name;
        if (lbl && lbl[0] != '\0') {
            const char* t = N::GetLabelText(lbl);
            if (t && std::strcmp(t, "NULL") != 0) name = t;
        }
        if (name.empty()) name = "Option #" + std::to_string(i + 1);
        g_modNames.push_back(name);
    }
}

static void ConvertToBennysCustom() {
    std::string targetName = GetUpgradeTarget(g_shopVeh);
    if (targetName.empty()) return;

    Hash th = H(targetName.c_str());
    if (!N::IsModelInCdimage(th) || !N::IsModelAVehicle(th)) {
        Notify("~r~That Benny's model isn't installed in your game.");
        Log("[Convert] target model not in CD image: " + targetName);
        return;
    }
    if (!TryCharge(g_cfg.convertCost)) return;

    N::RequestModel(th);
    DWORD t0 = GetTickCount();
    while (!N::HasModelLoaded(th) && GetTickCount() - t0 < 3000) WAIT(10);
    if (!N::HasModelLoaded(th)) {
        Refund(g_cfg.convertCost);
        Notify("~r~Couldn't load the Benny's model.");
        Log("[Convert] model failed to load: " + targetName);
        return;
    }

    std::string plate = N::GetVehicleNumberPlateText(g_shopVeh) ? N::GetVehicleNumberPlateText(g_shopVeh) : "";
    Vehicle oldVeh = g_shopVeh;
    Vehicle nv = N::CreateVehicle(th, WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z, (float)g_cfg.shopHeading, FALSE, TRUE);
    if (!nv) {
        Refund(g_cfg.convertCost);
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
    N::SetEntityHeading(veh, (float)g_cfg.shopHeading);
    N::FreezeEntityPosition(veh, TRUE);

    int id = N::GetInteriorAtCoords(WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z);
    if (id != 0) {
        N::PinInteriorInMemory(id);
        DWORD t0 = GetTickCount();
        while (!(N::IsValidInterior(id) && N::IsInteriorReady(id)) && GetTickCount() - t0 < 2000) WAIT(50);
    }
    N::SetVehicleOnGroundProperly(veh);
    N::SetVehicleEngineOn(veh, TRUE, TRUE, FALSE);
    N::SetVehicleLights(veh, 2);

    g_base = Capture(veh);
    g_local = g_baseLocal = LocalState{ -1, -1, -1, 0, 0 };
    CacheVehicleName(veh);
    RebuildVisibleCategories();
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
    if (g_cfg.usePrices && cash >= 0) DrawMenuText(Money(cash), menuX - 0.112f, fy - 0.012f, 0.28f, 114, 204, 114);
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
    if (!g_cfg.clearWantedOnRepaint) return;
    Player p = N::PlayerId();
    if (N::GetPlayerWantedLevel(p) > 0) {
        N::SetPlayerWantedLevel(p, 0, FALSE);
        N::SetPlayerWantedLevelNow(p, FALSE);
        Notify("Fresh paint - the cops lost you.");
    }
}

static void ScreenMain(const Input& in) {
    std::vector<std::string> items, badges;
    for (size_t i = 0; i < g_visibleCategories.size(); ++i) {
        const ModCategory& c = g_visibleCategories[i];
        items.push_back(c.name);
        if (c.slot == -100)      badges.push_back(g_cfg.usePrices ? Money(g_cfg.convertCost) : "UPGRADE");
        else if (c.slot == -101) badges.push_back(PriceLabel(g_cfg.repairCost));
        else                     badges.push_back("");
    }
    if (items.empty()) { if (in.back) ExitBennysWorkshop(); return; }

    Nav(in, (int)items.size(), g_mainIdx);
    SetPreviewCamera(g_visibleCategories[g_mainIdx].camMode);

    if (in.enter) {
        Sfx("SELECT");
        int slot = g_visibleCategories[g_mainIdx].slot;
        g_subIdx = 0;
        if (slot == -100)      ConvertToBennysCustom();
        else if (slot == -101) {
            if (TryCharge(g_cfg.repairCost)) {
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
        else if (slot == 18) {
            bool want = !g_base.turbo;
            if (!want || TryCharge(ModPrice(18, 0))) {
                N::ToggleVehicleMod(g_shopVeh, 18, want);
                g_base.turbo = want;
            }
        }
        else {
            g_activeSlot = slot;
            BuildModNames();
            g_subIdx = g_base.mods[slot] + 1;
            g_screen = SC_MODS;
        }
    }
    if (in.back) { ExitBennysWorkshop(); return; }
    if (g_inShop) DrawMenuUI("CATEGORIES", items, badges, g_mainIdx);
}

static void ScreenMods(const Input& in) {
    int count = (int)g_modNames.size();
    int baseIdx = g_base.mods[g_activeSlot];
    std::vector<std::string> items, badges;
    items.push_back("Stock");
    badges.push_back(baseIdx == -1 ? "[INSTALLED]" : "");
    for (int i = 0; i < count; ++i) {
        items.push_back(g_modNames[i]);
        badges.push_back(baseIdx == i ? "[INSTALLED]" : PriceLabel(ModPrice(g_activeSlot, i)));
    }

    if (Nav(in, (int)items.size(), g_subIdx)) {
        ApplyMod(g_shopVeh, g_activeSlot, g_subIdx - 1);
        if (g_activeSlot == 23) ApplyMod(g_shopVeh, 24, g_subIdx - 1);
    }

    if (in.enter) {
        int idx = g_subIdx - 1;
        if (idx == baseIdx) {
            Sfx("ERROR");
        } else if (TryCharge(ModPrice(g_activeSlot, idx))) {
            g_base.mods[g_activeSlot] = idx;
        } else {
            ApplyMod(g_shopVeh, g_activeSlot, baseIdx);   // couldn't afford it - put the old part back
            g_subIdx = baseIdx + 1;
        }
    }
    if (in.back) { GoBackToMain(); return; }
    DrawMenuUI(g_visibleCategories[g_mainIdx].name, items, badges, g_subIdx);
}

static void ScreenColours(const Input& in) {
    int p = 0, s = 0, pearl = 0, wheel = 0;
    N::GetVehicleColours(g_shopVeh, &p, &s);
    N::GetVehicleExtraColours(g_shopVeh, &pearl, &wheel);

    std::vector<std::string> items = { "Primary Colour", "Secondary Colour", "Pearlescent", "Wheel Colour", "Interior Trim Colour", "Dashboard Colour" };
    std::vector<std::string> badges = {
        std::to_string(p), std::to_string(s), std::to_string(pearl), std::to_string(wheel),
        g_local.intCol < 0 ? "-" : std::to_string(g_local.intCol),
        g_local.dashCol < 0 ? "-" : std::to_string(g_local.dashCol)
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
        case 4: g_local.intCol = ((g_local.intCol < 0 ? 0 : g_local.intCol) + delta + 160) % 160; N::SetVehicleInteriorColor(g_shopVeh, g_local.intCol); break;
        case 5: g_local.dashCol = ((g_local.dashCol < 0 ? 0 : g_local.dashCol) + delta + 160) % 160; N::SetVehicleDashboardColor(g_shopVeh, g_local.dashCol); break;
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
        case 4: changed = (g_local.intCol >= 0 && g_local.intCol != g_baseLocal.intCol); break;
        case 5: changed = (g_local.dashCol >= 0 && g_local.dashCol != g_baseLocal.dashCol); break;
        default: break;
        }
        if (!changed) Sfx("ERROR");
        else if (TryCharge(PRICE_PAINT)) {
            switch (g_subIdx) {
            case 0: g_base.pCol = p; break;
            case 1: g_base.sCol = s; break;
            case 2: g_base.pearl = pearl; break;
            case 3: g_base.wheelCol = wheel; break;
            case 4: g_baseLocal.intCol = g_local.intCol; break;
            case 5: g_baseLocal.dashCol = g_local.dashCol; break;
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

static void ScreenLights(const Input& in) {
    bool xenon = N::IsToggleModOn(g_shopVeh, 22) != 0;
    bool neons = N::IsVehicleNeonLightEnabled(g_shopVeh, 0) != 0;
    bool smoke = N::IsToggleModOn(g_shopVeh, 20) != 0;

    std::vector<std::string> items = { "Xenon Headlights", "Headlight Colour", "Underglow Neons", "Neon Colour", "Tyre Smoke", "Smoke Colour" };
    std::vector<std::string> badges = {
        xenon ? "ON" : (std::string("OFF  ") + PriceLabel(PRICE_XENON)),
        g_local.xenonIdx < 0 ? "Default" : XENON_NAMES[g_local.xenonIdx],
        neons ? "ON" : (std::string("OFF  ") + PriceLabel(PRICE_NEON)),
        NEON_PRESETS[g_local.neonPreset].name,
        smoke ? "ON" : (std::string("OFF  ") + PriceLabel(PRICE_SMOKE)),
        SMOKE_PRESETS[g_local.smokePreset].name
    };

    Nav(in, (int)items.size(), g_subIdx);
    int delta = in.right ? 1 : (in.left ? -1 : 0);
    if (delta != 0) {
        Sfx("NAV_LEFT_RIGHT");
        if (g_subIdx == 1) {
            g_local.xenonIdx += delta;
            if (g_local.xenonIdx < -1) g_local.xenonIdx = 12;
            if (g_local.xenonIdx > 12) g_local.xenonIdx = -1;
            N::SetVehicleXenonLightsColor(g_shopVeh, g_local.xenonIdx < 0 ? 255 : g_local.xenonIdx);
        } else if (g_subIdx == 3) {
            g_local.neonPreset = (g_local.neonPreset + delta + 7) % 7;
            const NamedRGB& n = NEON_PRESETS[g_local.neonPreset];
            N::SetVehicleNeonLightsColour(g_shopVeh, n.r, n.g, n.b);
        } else if (g_subIdx == 5) {
            g_local.smokePreset = (g_local.smokePreset + delta + 7) % 7;
            const NamedRGB& n = SMOKE_PRESETS[g_local.smokePreset];
            N::SetVehicleTyreSmokeColor(g_shopVeh, n.r, n.g, n.b);
        }
    }

    if (in.enter) {
        if (g_subIdx == 0) {
            bool want = !xenon;
            if (!want || TryCharge(PRICE_XENON)) { N::ToggleVehicleMod(g_shopVeh, 22, want); g_base.xenon = want; }
        } else if (g_subIdx == 1) {
            if (g_local.xenonIdx == g_baseLocal.xenonIdx) Sfx("ERROR");
            else if (TryCharge(PRICE_XENON_COL)) g_baseLocal.xenonIdx = g_local.xenonIdx;
        } else if (g_subIdx == 2) {
            bool want = !neons;
            if (!want || TryCharge(PRICE_NEON)) {
                for (int i = 0; i < 4; ++i) { N::SetVehicleNeonLightEnabled(g_shopVeh, i, want); g_base.neon[i] = want; }
            }
        } else if (g_subIdx == 3) {
            if (g_local.neonPreset == g_baseLocal.neonPreset) Sfx("ERROR");
            else if (TryCharge(PRICE_NEON_COL)) g_baseLocal.neonPreset = g_local.neonPreset;
        } else if (g_subIdx == 4) {
            bool want = !smoke;
            if (!want || TryCharge(PRICE_SMOKE)) { N::ToggleVehicleMod(g_shopVeh, 20, want); g_base.smoke = want; }
        } else if (g_subIdx == 5) {
            if (g_local.smokePreset == g_baseLocal.smokePreset) Sfx("ERROR");
            else if (TryCharge(PRICE_SMOKE_COL)) g_baseLocal.smokePreset = g_local.smokePreset;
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
    std::string dir = ModDir();
    g_logPath = dir + "BennysSP.log";
    g_iniPath = dir + "BennysSP.ini";
    { std::ofstream clr(g_logPath.c_str(), std::ios::trunc); }
    WriteDefaultIni();
    LoadConfig();
    Log("[Boot] ScriptMain started. EnableMpMap=" + std::to_string((int)g_cfg.enableMpMap) +
        " UsePrices=" + std::to_string((int)g_cfg.usePrices));

    while (N::GetIsLoadingScreenActive() || !N::IsPlayerPlaying(N::PlayerId()) || !N::DoesEntityExist(N::PlayerPedId())) {
        WAIT(250);
    }
    WAIT(2000);

    if (g_cfg.enableMpMap && !g_mpEntered) {
        N::OnEnterMp();
        g_mpEntered = true;
        Log("[Map] ON_ENTER_MP called once.");
        WAIT(1500);
    }
    Log("[Boot] Story mode ready.");
    Notify("~r~Benny's Original Motor Works~s~ ready. Press ~y~F10~s~ near the shop for a map diagnostic.");

    while (true) {
        if (GetAsyncKeyState(VK_F10) & 1) DumpDiagnostics(true);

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
