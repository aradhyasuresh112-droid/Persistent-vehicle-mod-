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
#include <algorithm>

// ============================================================================
// SAFE VECTOR HELPER (Fixes C2397 ScriptHookV Vector3 DWORD padding error)
// ============================================================================
static inline Vector3 MakeVec3(float x, float y, float z) {
    Vector3 v{};
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}

// ============================================================================
// DEBUG LOGGER (Creates bennys_debug.txt in GTA V root folder)
// ============================================================================
static void LogDebug(const std::string& msg) {
    std::ofstream log("bennys_debug.txt", std::ios::app);
    if (log.is_open()) {
        log << msg << "\n";
        log.close();
    }
}

// ============================================================================
// 64-BIT NATIVE WRAPPERS (Ensures compatibility across all ScriptHookV SDKs)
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
    inline float GetEntityHeading(Entity e) { return invoke<float>(0xE83D4F9BA2A38914, e); }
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

    // IPL & Interior (Isolated — does NOT enable full MP maps)
    inline void RequestIpl(const char* ipl) { invoke<Void>(0x41B4893843BBDB74, ipl); }
    inline void RemoveIpl(const char* ipl) { invoke<Void>(0xEE6C5AD3ECE0A82D, ipl); }
    inline BOOL IsIplActive(const char* ipl) { return invoke<BOOL>(0x88A741E44A2B3495, ipl); }
    inline int GetInteriorAtCoords(float x, float y, float z) { return invoke<int>(0xB0F7F8663821D9C3, x, y, z); }
    inline void PinInteriorInMemory(int id) { invoke<Void>(0x2CA429C029CCF247, id); }
    inline void RefreshInterior(int id) { invoke<Void>(0x41F37C3427C75AE0, id); }
    inline Object GetClosestObjectOfType(float x, float y, float z, float r, Hash m, BOOL isMission, BOOL p6, BOOL p7) {
        return invoke<Object>(0xE143FA2249364369, x, y, z, r, m, isMission, p6, p7);
    }

    // Blip
    inline Blip AddBlipForCoord(float x, float y, float z) { return invoke<Blip>(0x5A039BB0BCA604B6, x, y, z); }
    inline void SetBlipSprite(Blip b, int s) { invoke<Void>(0xDF735600A4696DAF, b, s); }
    inline void SetBlipColour(Blip b, int c) { invoke<Void>(0x03D7FB09E75D6B7E, b, c); }
    inline void SetBlipAsShortRange(Blip b, BOOL s) { invoke<Void>(0xBE8BE4FE60E27B72, b, s); }
    inline void BeginTextCommandSetBlipName(const char* s) { invoke<Void>(0xF9113A30DE5C6670, s); }
    inline void AddTextComponentString(const char* s) { invoke<Void>(0x6C188BE134E074AA, s); }
    inline void EndTextCommandSetBlipName(Blip b) { invoke<Void>(0xBC38B49BCB83BC9B, b); }
    inline BOOL DoesBlipExist(Blip b) { return invoke<BOOL>(0xA6DB27D19ECBB7DA, b); }

    // Notifications
    inline void BeginTextCommandThefeedPost(const char* s) { invoke<Void>(0x202709F4C58A0424, s); }
    inline int EndTextCommandThefeedPostTicker(BOOL isImportant, BOOL bHasTokens) {
        return invoke<int>(0x2ED7843F8F801023, isImportant, bHasTokens);
    }

    // Screen & Camera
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

    // Vehicle Mods & Appearance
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

    // Controls, Sound & Drawing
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
}

// ============================================================================
// CONSTANTS & BENNY'S DATA
// ============================================================================
static const Vector3 DOOR_TRIGGER   = MakeVec3(-205.68f, -1310.00f, 31.29f);
static const Vector3 SHOP_ENTER_POS = MakeVec3(-205.68f, -1313.50f, 31.29f);
static const Vector3 WORKSHOP_POS   = MakeVec3(-211.798f, -1324.292f, 30.8904f);
static const Vector3 SHOP_EXIT_POS  = MakeVec3(-205.68f, -1302.50f, 31.29f);
static const Vector3 DOOR_OBJ_POS   = MakeVec3(-205.68f, -1310.68f, 30.29f);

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

static const std::vector<ModCategory> ALL_CATEGORIES = {
    {"Upgrade to Benny's Custom", -100, 0},
    {"Repair Vehicle",            -101, 0},
    {"Hydraulics",                 38,  0},
    {"Armor",                      16,  0},
    {"Brakes",                     12,  3},
    {"Front Bumper",                1,  1},
    {"Rear Bumper",                 2,  2},
    {"Engine",                     11,  5},
    {"Engine Block",               39,  5},
    {"Air Filter",                 40,  5},
    {"Struts",                     41,  5},
    {"Exhaust",                     4,  2},
    {"Grille",                      6,  1},
    {"Hood",                        7,  1},
    {"Horn",                       14,  0},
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
    {"Lights & Neons",           -102,  1},
    {"Livery",                     48,  0},
    {"Plates & Vanity",          -103,  2},
    {"Plate Holder",               25,  2},
    {"Vanity Plates",              26,  1},
    {"Respray (Incl. Chameleon)",-104,  0},
    {"Roll Cage / Frame",           5,  4},
    {"Roof",                       10,  0},
    {"Side Skirts",                 3,  0},
    {"Fenders",                     8,  0},
    {"Right Fender",                9,  0},
    {"Arch Cover",                 42,  3},
    {"Aerials",                    43,  2},
    {"Trim",                       44,  0},
    {"Tank",                       45,  0},
    {"Spoilers",                    0,  2},
    {"Suspension",                 15,  3},
    {"Transmission",               13,  0},
    {"Turbo",                      18,  5},
    {"Wheels & Tires",           -105,  3},
    {"Window Tint",              -106,  0},
    {"Toggle Doors / Hood / Trunk",-107, 0},
    {"Exit Benny's Workshop",    -199,  0}
};

// ============================================================================
// STATE VARIABLES
// ============================================================================
static Blip g_bennysBlip = 0;
static bool g_inShop = false;
static Vehicle g_shopVeh = 0;
static Cam g_shopCam = 0;
static int g_currentCamMode = -1;
static bool g_doorsOpen = false;
static float g_doorOpenZ = 30.29f;

enum MenuLevel { LEVEL_MAIN, LEVEL_MOD_SLOT, LEVEL_RESPRAY, LEVEL_WHEELS, LEVEL_LIGHTS, LEVEL_PLATES, LEVEL_TINT };
static MenuLevel g_menuLevel = LEVEL_MAIN;
static int g_mainIdx = 0;
static int g_subIdx = 0;
static int g_activeSlot = -1;
static int g_activeWheelType = 8;

static std::vector<ModCategory> g_visibleCategories;

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================
static void ShowNotification(const char* text) {
    N::BeginTextCommandThefeedPost("STRING");
    N::AddTextComponentString(text);
    N::EndTextCommandThefeedPostTicker(FALSE, TRUE);
}

static float Dist(const Vector3& a, const Vector3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

static std::string GetUpgradeTarget(Vehicle v) {
    Hash model = N::GetEntityModel(v);
    for (const auto& kv : BENNYS_UPGRADES) {
        if (N::GetHashKey(kv.first.c_str()) == model) return kv.second;
    }
    return "";
}

static void EnsureBennysLoaded(bool forceRefresh = false) {
    // 1. Always ensure Benny's real interior IPL is active (without enabling full MP maps)
    if (forceRefresh || !N::IsIplActive("sp1_10_real_interior")) {
        N::RemoveIpl("sp1_10_fake_interior");
        N::RemoveIpl("sp1_10_fake_interior_lod");
        N::RequestIpl("sp1_10_real_interior");
        N::RequestIpl("sp1_10_real_interior_lod");

        int interiorId = N::GetInteriorAtCoords(WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z);
        if (interiorId != 0) {
            N::PinInteriorInMemory(interiorId);
            N::RefreshInterior(interiorId);
        }
        LogDebug("[Benny's] Requested sp1_10_real_interior (Interior ID: " + std::to_string(interiorId) + ")");
    }

    // 2. Always ensure the white Benny's blip exists (recreates after save loads/missions)
    if (forceRefresh || !N::DoesBlipExist(g_bennysBlip)) {
        g_bennysBlip = N::AddBlipForCoord(DOOR_TRIGGER.x, DOOR_TRIGGER.y, DOOR_TRIGGER.z);
        N::SetBlipSprite(g_bennysBlip, 446);
        N::SetBlipColour(g_bennysBlip, 0); // White Benny's icon
        N::SetBlipAsShortRange(g_bennysBlip, TRUE);
        N::BeginTextCommandSetBlipName("STRING");
        N::AddTextComponentString("Benny's Original Motor Works");
        N::EndTextCommandSetBlipName(g_bennysBlip);
        LogDebug("[Benny's] Created map blip (Handle: " + std::to_string(g_bennysBlip) + ")");
    }
}

static void UpdateGarageShutter(const Vector3& playerPos) {
    Hash doorHash = N::GetHashKey("lr_prop_supermod_door_01");
    Object door = N::GetClosestObjectOfType(DOOR_OBJ_POS.x, DOOR_OBJ_POS.y, DOOR_OBJ_POS.z, 8.0f, doorHash, FALSE, FALSE, FALSE);
    if (!door) return;

    float d = Dist(playerPos, DOOR_TRIGGER);
    float targetZ = (d < 12.0f && !g_inShop) ? 33.40f : 30.29f;
    if (std::abs(g_doorOpenZ - targetZ) > 0.02f) {
        g_doorOpenZ += (targetZ > g_doorOpenZ) ? 0.08f : -0.08f;
        N::FreezeEntityPosition(door, TRUE);
        N::SetEntityCoords(door, DOOR_OBJ_POS.x, DOOR_OBJ_POS.y, g_doorOpenZ, FALSE, FALSE, FALSE, FALSE);
    }
}

static void SetPreviewCamera(int mode) {
    if (!g_inShop || !g_shopVeh || mode == g_currentCamMode) return;
    g_currentCamMode = mode;

    if (!N::DoesCamExist(g_shopCam)) {
        g_shopCam = N::CreateCam("DEFAULT_SCRIPTED_CAMERA", TRUE);
    }

    Vector3 v = WORKSHOP_POS;
    Vector3 camPos = MakeVec3(v.x - 3.6f, v.y + 3.2f, v.z + 1.1f);
    Vector3 lookAt = MakeVec3(v.x, v.y, v.z + 0.2f);

    if (!g_doorsOpen) N::SetVehicleDoorsShut(g_shopVeh, FALSE);

    switch (mode) {
    case 1:
        camPos = MakeVec3(v.x - 1.2f, v.y + 4.0f, v.z + 0.8f);
        lookAt = MakeVec3(v.x, v.y + 1.5f, v.z + 0.1f);
        break;
    case 2:
        camPos = MakeVec3(v.x + 1.5f, v.y - 4.2f, v.z + 0.9f);
        lookAt = MakeVec3(v.x, v.y - 1.5f, v.z + 0.1f);
        break;
    case 3:
        camPos = MakeVec3(v.x - 3.0f, v.y + 0.5f, v.z + 0.35f);
        lookAt = MakeVec3(v.x - 0.8f, v.y + 0.8f, v.z - 0.1f);
        break;
    case 4:
        N::SetVehicleDoorOpen(g_shopVeh, 0, FALSE, FALSE);
        camPos = MakeVec3(v.x - 1.6f, v.y - 0.6f, v.z + 0.95f);
        lookAt = MakeVec3(v.x + 0.2f, v.y + 0.4f, v.z + 0.35f);
        break;
    case 5:
        N::SetVehicleDoorOpen(g_shopVeh, 4, FALSE, FALSE);
        camPos = MakeVec3(v.x - 1.4f, v.y + 3.2f, v.z + 1.45f);
        lookAt = MakeVec3(v.x, v.y + 1.4f, v.z + 0.3f);
        break;
    case 6:
        N::SetVehicleDoorOpen(g_shopVeh, 5, FALSE, FALSE);
        camPos = MakeVec3(v.x + 0.8f, v.y - 3.6f, v.z + 1.35f);
        lookAt = MakeVec3(v.x, v.y - 1.6f, v.z + 0.35f);
        break;
    default:
        break;
    }

    N::SetCamCoord(g_shopCam, camPos.x, camPos.y, camPos.z);
    N::PointCamAtCoord(g_shopCam, lookAt.x, lookAt.y, lookAt.z);
    N::SetCamFov(g_shopCam, 45.0f);
    N::RenderScriptCams(TRUE, TRUE, 450, TRUE, FALSE);
}

static void RebuildVisibleCategories() {
    g_visibleCategories.clear();
    if (!g_shopVeh) return;
    N::SetVehicleModKit(g_shopVeh, 0);

    bool hasUpgrade = !GetUpgradeTarget(g_shopVeh).empty();
    for (const auto& cat : ALL_CATEGORIES) {
        if (cat.slot == -100) {
            if (hasUpgrade) g_visibleCategories.push_back(cat);
        } else if (cat.slot < 0) {
            g_visibleCategories.push_back(cat);
        } else if (cat.slot == 18) {
            g_visibleCategories.push_back(cat);
        } else {
            if (N::GetNumVehicleMods(g_shopVeh, cat.slot) > 0) {
                g_visibleCategories.push_back(cat);
            }
        }
    }
    if (g_mainIdx >= (int)g_visibleCategories.size()) g_mainIdx = 0;
}

static void ConvertToBennysCustom() {
    std::string targetName = GetUpgradeTarget(g_shopVeh);
    if (targetName.empty()) return;

    Hash targetHash = N::GetHashKey(targetName.c_str());
    N::RequestModel(targetHash);
    int tries = 0;
    while (!N::HasModelLoaded(targetHash) && tries++ < 100) WAIT(10);
    if (!N::HasModelLoaded(targetHash)) return;

    int pCol = 0, sCol = 0, pearl = 0, wheel = 0;
    N::GetVehicleColours(g_shopVeh, &pCol, &sCol);
    N::GetVehicleExtraColours(g_shopVeh, &pearl, &wheel);
    std::string plate = N::GetVehicleNumberPlateText(g_shopVeh);

    Vehicle oldVeh = g_shopVeh;
    Vehicle newVeh = N::CreateVehicle(targetHash, WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z, 0.0f, FALSE, TRUE);
    N::SetEntityAsMissionEntity(newVeh, TRUE, TRUE);
    N::SetVehicleModKit(newVeh, 0);
    N::SetVehicleColours(newVeh, pCol, sCol);
    N::SetVehicleExtraColours(newVeh, pearl, wheel);
    N::SetVehicleNumberPlateText(newVeh, plate.c_str());
    N::SetVehicleOnGroundProperly(newVeh);
    N::FreezeEntityPosition(newVeh, TRUE);
    N::SetPedIntoVehicle(N::PlayerPedId(), newVeh, -1);

    N::DeleteVehicle(&oldVeh);
    N::SetModelAsNoLongerNeeded(targetHash);

    g_shopVeh = newVeh;
    N::PlaySoundFrontend(-1, "CAR_BIKE_UPGRADE", "HUD_AWARDS", TRUE);
    RebuildVisibleCategories();
}

static void EnterBennysWorkshop(Vehicle veh) {
    N::DoScreenFadeOut(500);
    while (!N::IsScreenFadedOut()) WAIT(0);

    g_shopVeh = veh;
    g_inShop = true;
    g_menuLevel = LEVEL_MAIN;
    g_mainIdx = 0;
    g_subIdx = 0;
    g_doorsOpen = false;
    g_currentCamMode = -1;

    N::SetEntityCoords(g_shopVeh, WORKSHOP_POS.x, WORKSHOP_POS.y, WORKSHOP_POS.z, FALSE, FALSE, FALSE, TRUE);
    N::SetEntityHeading(g_shopVeh, 0.0f);
    N::SetVehicleOnGroundProperly(g_shopVeh);
    N::FreezeEntityPosition(g_shopVeh, TRUE);
    N::SetVehicleEngineOn(g_shopVeh, TRUE, TRUE, FALSE);
    N::SetVehicleLights(g_shopVeh, 2);

    RebuildVisibleCategories();
    SetPreviewCamera(0);

    WAIT(250);
    N::DoScreenFadeIn(500);
}

static void ExitBennysWorkshop() {
    N::DoScreenFadeOut(500);
    while (!N::IsScreenFadedOut()) WAIT(0);

    N::RenderScriptCams(FALSE, FALSE, 0, TRUE, FALSE);
    if (N::DoesCamExist(g_shopCam)) {
        N::DestroyCam(g_shopCam, FALSE);
        g_shopCam = 0;
    }

    if (g_shopVeh) {
        N::SetVehicleDoorsShut(g_shopVeh, TRUE);
        N::FreezeEntityPosition(g_shopVeh, FALSE);
        N::SetEntityCoords(g_shopVeh, SHOP_EXIT_POS.x, SHOP_EXIT_POS.y, SHOP_EXIT_POS.z, FALSE, FALSE, FALSE, TRUE);
        N::SetEntityHeading(g_shopVeh, 0.0f);
        N::SetVehicleOnGroundProperly(g_shopVeh);
    }

    g_inShop = false;
    g_shopVeh = 0;
    WAIT(250);
    N::DoScreenFadeIn(500);
}

// ============================================================================
// NATIVE UI DRAWING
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

static void DrawMenuUI(const std::string& title, const std::vector<std::string>& items, const std::vector<std::string>& rightLabels, int selected) {
    const float menuX = 0.14f;
    const float menuW = 0.24f;
    const float headerY = 0.08f;
    const float headerH = 0.07f;
    const float rowH = 0.034f;
    const int maxVisible = 12;

    N::DrawRect(menuX, headerY, menuW, headerH, 165, 25, 25, 240);
    DrawMenuText("BENNY'S MOTOR WORKS", menuX - 0.11f, headerY - 0.022f, 0.45f, 255, 255, 255);
    DrawMenuText(title, menuX - 0.11f, headerY + 0.008f, 0.28f, 230, 230, 230);

    int total = (int)items.size();
    int start = 0;
    if (selected >= maxVisible) start = selected - maxVisible + 1;
    int end = (std::min)(total, start + maxVisible);

    for (int i = start; i < end; ++i) {
        int row = i - start;
        float y = headerY + (headerH * 0.5f) + (rowH * 0.5f) + (row * rowH);
        bool isSel = (i == selected);

        if (isSel) {
            N::DrawRect(menuX, y, menuW, rowH, 245, 245, 245, 240);
            DrawMenuText(items[i], menuX - 0.112f, y - 0.012f, 0.30f, 15, 15, 15);
            if (i < (int)rightLabels.size() && !rightLabels[i].empty())
                DrawMenuText(rightLabels[i], menuX + 0.112f, y - 0.012f, 0.28f, 15, 15, 15, true);
        } else {
            N::DrawRect(menuX, y, menuW, rowH, 15, 15, 15, 205);
            DrawMenuText(items[i], menuX - 0.112f, y - 0.012f, 0.30f, 240, 240, 240);
            if (i < (int)rightLabels.size() && !rightLabels[i].empty())
                DrawMenuText(rightLabels[i], menuX + 0.112f, y - 0.012f, 0.28f, 180, 180, 180, true);
        }
    }
}

// ============================================================================
// MENU LOGIC & CONTROLS
// ============================================================================
static void ProcessShopMenu() {
    N::DisableAllControlActions(0);

    bool up    = N::IsDisabledControlJustPressed(0, 172);
    bool down  = N::IsDisabledControlJustPressed(0, 173);
    bool left  = N::IsDisabledControlJustPressed(0, 174);
    bool right = N::IsDisabledControlJustPressed(0, 175);
    bool enter = N::IsDisabledControlJustPressed(0, 176);
    bool back  = N::IsDisabledControlJustPressed(0, 177);

    std::string title = "CATEGORIES";
    std::vector<std::string> items;
    std::vector<std::string> badges;

    if (g_menuLevel == LEVEL_MAIN) {
        for (const auto& c : g_visibleCategories) {
            items.push_back(c.name);
            badges.push_back(c.slot == -100 ? "UPGRADE" : "");
        }
        if (up)   { g_mainIdx = (g_mainIdx - 1 + (int)items.size()) % (int)items.size(); N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        if (down) { g_mainIdx = (g_mainIdx + 1) % (int)items.size(); N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }

        SetPreviewCamera(g_visibleCategories[g_mainIdx].camMode);

        if (enter) {
            N::PlaySoundFrontend(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
            int slot = g_visibleCategories[g_mainIdx].slot;
            g_subIdx = 0;
            if (slot == -100)      ConvertToBennysCustom();
            else if (slot == -101) { N::SetVehicleFixed(g_shopVeh); N::SetVehicleDirtLevel(g_shopVeh, 0.0f); }
            else if (slot == -102) g_menuLevel = LEVEL_LIGHTS;
            else if (slot == -103) g_menuLevel = LEVEL_PLATES;
            else if (slot == -104) g_menuLevel = LEVEL_RESPRAY;
            else if (slot == -105) g_menuLevel = LEVEL_WHEELS;
            else if (slot == -106) g_menuLevel = LEVEL_TINT;
            else if (slot == -107) {
                g_doorsOpen = !g_doorsOpen;
                if (g_doorsOpen) { for (int d = 0; d < 6; ++d) N::SetVehicleDoorOpen(g_shopVeh, d, FALSE, FALSE); }
                else N::SetVehicleDoorsShut(g_shopVeh, FALSE);
            }
            else if (slot == -199) { ExitBennysWorkshop(); return; }
            else if (slot == 18)   { N::ToggleVehicleMod(g_shopVeh, 18, !N::IsToggleModOn(g_shopVeh, 18)); }
            else {
                g_activeSlot = slot;
                g_subIdx = N::GetVehicleMod(g_shopVeh, slot) + 1;
                g_menuLevel = LEVEL_MOD_SLOT;
            }
        }
        if (back) { ExitBennysWorkshop(); return; }
        DrawMenuUI(title, items, badges, g_mainIdx);
    }
    else if (g_menuLevel == LEVEL_MOD_SLOT) {
        title = g_visibleCategories[g_mainIdx].name;
        int count = N::GetNumVehicleMods(g_shopVeh, g_activeSlot);
        int equipped = N::GetVehicleMod(g_shopVeh, g_activeSlot);

        items.push_back("Stock");
        badges.push_back(equipped == -1 ? "[EQUIPPED]" : "");

        for (int i = 0; i < count; ++i) {
            const char* lbl = N::GetModTextLabel(g_shopVeh, g_activeSlot, i);
            const char* txt = (lbl && lbl[0] != '\0') ? N::GetLabelText(lbl) : nullptr;
            std::string name = (txt && std::string(txt) != "NULL") ? txt : ("Option #" + std::to_string(i + 1));
            items.push_back(name);
            badges.push_back(equipped == i ? "[EQUIPPED]" : "");
        }

        if (up)   { g_subIdx = (g_subIdx - 1 + (int)items.size()) % (int)items.size(); N::SetVehicleMod(g_shopVeh, g_activeSlot, g_subIdx - 1, N::GetVehicleModVariation(g_shopVeh, 23)); N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        if (down) { g_subIdx = (g_subIdx + 1) % (int)items.size(); N::SetVehicleMod(g_shopVeh, g_activeSlot, g_subIdx - 1, N::GetVehicleModVariation(g_shopVeh, 23)); N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        if (enter){ N::SetVehicleMod(g_shopVeh, g_activeSlot, g_subIdx - 1, N::GetVehicleModVariation(g_shopVeh, 23)); N::PlaySoundFrontend(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE); }
        if (back) { g_menuLevel = LEVEL_MAIN; N::PlaySoundFrontend(-1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        DrawMenuUI(title, items, badges, g_subIdx);
    }
    else if (g_menuLevel == LEVEL_RESPRAY) {
        title = "RESPRAY (LEFT/RIGHT TO CYCLE)";
        static int pCol = 0, sCol = 0, pearl = 0, wheelCol = 0, intCol = 0, dashCol = 0;
        N::GetVehicleColours(g_shopVeh, &pCol, &sCol);
        N::GetVehicleExtraColours(g_shopVeh, &pearl, &wheelCol);

        items = { "Primary Color (0-223 / Chameleon)", "Secondary Color (0-223 / Chameleon)", "Pearlescent", "Wheel Color", "Interior Trim Color", "Dashboard Color" };
        badges = { std::to_string(pCol), std::to_string(sCol), std::to_string(pearl), std::to_string(wheelCol), std::to_string(intCol), std::to_string(dashCol) };

        if (up)   { g_subIdx = (g_subIdx - 1 + (int)items.size()) % (int)items.size(); N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        if (down) { g_subIdx = (g_subIdx + 1) % (int)items.size(); N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        int delta = right ? 1 : (left ? -1 : 0);
        if (delta != 0) {
            if (g_subIdx == 0) { pCol = (pCol + delta + 224) % 224; N::SetVehicleColours(g_shopVeh, pCol, sCol); }
            if (g_subIdx == 1) { sCol = (sCol + delta + 224) % 224; N::SetVehicleColours(g_shopVeh, pCol, sCol); }
            if (g_subIdx == 2) { pearl = (pearl + delta + 160) % 160; N::SetVehicleExtraColours(g_shopVeh, pearl, wheelCol); }
            if (g_subIdx == 3) { wheelCol = (wheelCol + delta + 160) % 160; N::SetVehicleExtraColours(g_shopVeh, pearl, wheelCol); }
            if (g_subIdx == 4) { intCol = (intCol + delta + 160) % 160; N::SetVehicleInteriorColor(g_shopVeh, intCol); }
            if (g_subIdx == 5) { dashCol = (dashCol + delta + 160) % 160; N::SetVehicleDashboardColor(g_shopVeh, dashCol); }
        }
        if (back) { g_menuLevel = LEVEL_MAIN; N::PlaySoundFrontend(-1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        DrawMenuUI(title, items, badges, g_subIdx);
    }
    else if (g_menuLevel == LEVEL_WHEELS) {
        title = "WHEELS & TIRES (LEFT/RIGHT)";
        static const char* wheelTypes[] = { "Sport", "Muscle", "Lowrider", "SUV", "Offroad", "Tuner", "Bike", "High End", "Benny's Original", "Benny's Bespoke", "Open Wheel", "Street", "Track" };
        g_activeWheelType = N::GetVehicleWheelType(g_shopVeh);
        if (g_activeWheelType < 0 || g_activeWheelType > 12) g_activeWheelType = 8;
        int curWheel = N::GetVehicleMod(g_shopVeh, 23);
        int maxWheels = N::GetNumVehicleMods(g_shopVeh, 23);
        bool customTires = N::GetVehicleModVariation(g_shopVeh, 23);
        bool bulletproof = !N::GetVehicleTyresCanBurst(g_shopVeh);

        items = { "Wheel Category", "Wheel Style", "Custom / Whitewall Tires", "Bulletproof Tires" };
        badges = { wheelTypes[g_activeWheelType], std::to_string(curWheel + 1) + "/" + std::to_string(maxWheels), customTires ? "ON" : "OFF", bulletproof ? "ON" : "OFF" };

        if (up)   { g_subIdx = (g_subIdx - 1 + (int)items.size()) % (int)items.size(); N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        if (down) { g_subIdx = (g_subIdx + 1) % (int)items.size(); N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        int delta = right ? 1 : (left ? -1 : 0);
        if (delta != 0) {
            if (g_subIdx == 0) { g_activeWheelType = (g_activeWheelType + delta + 13) % 13; N::SetVehicleWheelType(g_shopVeh, g_activeWheelType); N::SetVehicleMod(g_shopVeh, 23, 0, customTires); }
            if (g_subIdx == 1 && maxWheels > 0) { int next = (curWheel + delta + maxWheels) % maxWheels; N::SetVehicleMod(g_shopVeh, 23, next, customTires); }
        }
        if (enter) {
            if (g_subIdx == 2) N::SetVehicleMod(g_shopVeh, 23, curWheel, !customTires);
            if (g_subIdx == 3) N::SetVehicleTyresCanBurst(g_shopVeh, bulletproof);
            N::PlaySoundFrontend(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
        }
        if (back) { g_menuLevel = LEVEL_MAIN; N::PlaySoundFrontend(-1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE); }
        DrawMenuUI(title, items, badges, g_subIdx);
    }
    else if (g_menuLevel == LEVEL_LIGHTS) {
        title = "LIGHTS & NEONS";
        static int xenonCol = 0;
        static int neonPreset = 0;
        static const int neonRGB[6][3] = { {255,255,255}, {255,0,0}, {0,120,255}, {0,255,80}, {255,0,255}, {255,200,0} };
        bool xenonOn = N::IsToggleModOn(g_shopVeh, 22);
        bool neonsOn = N::IsVehicleNeonLightEnabled(g_shopVeh, 0);

        items = { "Xenon Headlights", "Headlight Color (Left/Right)", "All-Around Neons", "Neon Color (Left/Right)" };
        badges = { xenonOn ? "ON" : "OFF", std::to_string(xenonCol), neonsOn ? "ON" : "OFF", "Preset " + std::to_string(neonPreset + 1) };

        if (up)   { g_subIdx = (g_subIdx - 1 + (int)items.size()) % (int)items.size(); }
        if (down) { g_subIdx = (g_subIdx + 1) % (int)items.size(); }
        int delta = right ? 1 : (left ? -1 : 0);
        if (delta != 0) {
            if (g_subIdx == 1) { xenonCol = (xenonCol + delta + 13) % 13; N::SetVehicleXenonLightsColor(g_shopVeh, xenonCol); }
            if (g_subIdx == 3) { neonPreset = (neonPreset + delta + 6) % 6; N::SetVehicleNeonLightsColour(g_shopVeh, neonRGB[neonPreset][0], neonRGB[neonPreset][1], neonRGB[neonPreset][2]); }
        }
        if (enter) {
            if (g_subIdx == 0) N::ToggleVehicleMod(g_shopVeh, 22, !xenonOn);
            if (g_subIdx == 2) { for (int i = 0; i < 4; ++i) N::SetVehicleNeonLightEnabled(g_shopVeh, i, !neonsOn); }
        }
        if (back) { g_menuLevel = LEVEL_MAIN; }
        DrawMenuUI(title, items, badges, g_subIdx);
    }
    else if (g_menuLevel == LEVEL_PLATES) {
        title = "LICENSE PLATES";
        int cur = N::GetVehicleNumberPlateTextIndex(g_shopVeh);
        items = { "Blue on White 1", "Yellow on Black", "Yellow on Blue", "Blue on White 2", "Blue on White 3", "Yankton" };
        for (int i = 0; i < (int)items.size(); ++i) badges.push_back(cur == i ? "[EQUIPPED]" : "");
        if (up)   { g_subIdx = (g_subIdx - 1 + (int)items.size()) % (int)items.size(); N::SetVehicleNumberPlateTextIndex(g_shopVeh, g_subIdx); }
        if (down) { g_subIdx = (g_subIdx + 1) % (int)items.size(); N::SetVehicleNumberPlateTextIndex(g_shopVeh, g_subIdx); }
        if (back) { g_menuLevel = LEVEL_MAIN; }
        DrawMenuUI(title, items, badges, g_subIdx);
    }
    else if (g_menuLevel == LEVEL_TINT) {
        title = "WINDOW TINT";
        int cur = N::GetVehicleWindowTint(g_shopVeh);
        items = { "None", "Pure Black", "Dark Smoke", "Light Smoke", "Stock", "Limo" };
        for (int i = 0; i < (int)items.size(); ++i) badges.push_back(cur == i ? "[EQUIPPED]" : "");
        if (up)   { g_subIdx = (g_subIdx - 1 + (int)items.size()) % (int)items.size(); N::SetVehicleWindowTint(g_shopVeh, g_subIdx); }
        if (down) { g_subIdx = (g_subIdx + 1) % (int)items.size(); N::SetVehicleWindowTint(g_shopVeh, g_subIdx); }
        if (back) { g_menuLevel = LEVEL_MAIN; }
        DrawMenuUI(title, items, badges, g_subIdx);
    }
}

// ============================================================================
// MAIN SCRIPT ENTRY POINT
// ============================================================================
void ScriptMain() {
    // Clear old log on startup
    { std::ofstream clr("bennys_debug.txt", std::ios::trunc); }
    LogDebug("[Benny's] ScriptMain started. Waiting for Story Mode to finish loading...");

    // Wait until loading screen is completely gone and player is actively in-game
    while (N::GetIsLoadingScreenActive() || !N::IsPlayerPlaying(N::PlayerId()) || !N::DoesEntityExist(N::PlayerPedId())) {
        WAIT(250);
    }
    WAIT(2000); // Extra safety buffer after fade-in

    LogDebug("[Benny's] Story Mode ready! Loading interior and blip...");
    EnsureBennysLoaded(true);
    ShowNotification("~r~Benny's Original Motor Works~s~ loaded! Press ~y~F10~s~ anytime to refresh.");

    while (true) {
        // Press F10 to force-reload interior & blip anytime
        if (GetAsyncKeyState(VK_F10) & 1) {
            EnsureBennysLoaded(true);
            ShowNotification("~r~Benny's Motor Works:~s~ Refreshed blip & interior!");
        }

        // Automatically keep blip and interior active (handles save loads/missions)
        EnsureBennysLoaded(false);

        Ped playerPed = N::PlayerPedId();
        if (N::DoesEntityExist(playerPed)) {
            Vector3 pos = N::GetEntityCoords(playerPed, TRUE);
            UpdateGarageShutter(pos);

            if (g_inShop) {
                ProcessShopMenu();
            } else if (N::IsPedInAnyVehicle(playerPed, FALSE)) {
                Vehicle veh = N::GetVehiclePedIsIn(playerPed, FALSE);
                if (N::GetPedInVehicleSeat(veh, -1) == playerPed) {
                    float d = Dist(pos, SHOP_ENTER_POS);
                    if (d < 4.5f) {
                        N::BeginTextCommandDisplayHelp("STRING");
                        N::AddTextComponentString("Press ~INPUT_CONTEXT~ (E) to enter ~r~Benny's Original Motor Works~s~.");
                        N::EndTextCommandDisplayHelp(0, FALSE, TRUE, -1);

                        if (N::IsControlJustPressed(0, 51) || N::IsDisabledControlJustPressed(0, 51)) {
                            EnterBennysWorkshop(veh);
                        }
                    }
                }
            }
        }

        WAIT(0);
    }
}
