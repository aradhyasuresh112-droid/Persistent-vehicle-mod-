#include "inc\main.h"
#include "inc\natives.h"
#include "inc\types.h"
#include "inc\enums.h"
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <unordered_map>

#pragma warning(disable : 4244 4305)

// ============================================================================
// SAFE 64-BIT NATIVE WRAPPERS (Works across all ScriptHookV SDK versions)
// ============================================================================
namespace N {
    inline Ped PlayerPedId() { return invoke<Ped>(0xD80958FC74E988A6); }
    inline BOOL IsPedInAnyVehicle(Ped ped, BOOL atGetIn) { return invoke<BOOL>(0x997ABD671D25CA0B, ped, atGetIn); }
    inline Vehicle GetVehiclePedIsIn(Ped ped, BOOL lastVehicle) { return invoke<Vehicle>(0x9A9112A0FE9A4713, ped, lastVehicle); }
    inline Ped GetPedInVehicleSeat(Vehicle veh, int index) { return invoke<Ped>(0xBB40DD2270B65366, veh, index); }
    inline BOOL DoesEntityExist(Entity e) { return invoke<BOOL>(0x7239B21A38F536BA, e); }
    inline Vector3 GetEntityCoords(Entity e, BOOL alive) { return invoke<Vector3>(0x3FEF770D40960D5A, e, alive); }
    inline void SetEntityCoords(Entity e, float x, float y, float z, BOOL xAxis, BOOL yAxis, BOOL zAxis, BOOL clearArea) {
        invoke<Void>(0x06843DA7060A026B, e, x, y, z, xAxis, yAxis, zAxis, clearArea);
    }
    inline void SetEntityHeading(Entity e, float h) { invoke<Void>(0x8E2530AA8ADA980E, e, h); }
    inline void FreezeEntityPosition(Entity e, BOOL toggle) { invoke<Void>(0x428CA6DBD1094446, e, toggle); }
    inline void ApplyForceToEntity(Entity e, int forceType, float x, float y, float z, float offX, float offY, float offZ, int boneIndex, BOOL isDirectionRel, BOOL ignoreUpVec, BOOL isForceRel, BOOL p12, BOOL p13) {
        invoke<Void>(0xC5F68BE9613E2D12, e, forceType, x, y, z, offX, offY, offZ, boneIndex, isDirectionRel, ignoreUpVec, isForceRel, p12, p13);
    }
    inline BOOL IsEntityInAir(Entity e) { return invoke<BOOL>(0x886E37EC497200B6, e); }
    inline void SetVehicleOnGroundProperly(Vehicle v) { invoke<BOOL>(0x49733E92263139D1, v, 5.0f); }
    inline void SetVehicleFixed(Vehicle v) { invoke<Void>(0x115722B1B9C14C1C, v); }
    inline void SetVehicleDirtLevel(Vehicle v, float dirt) { invoke<Void>(0x79D3B596FE44EE8B, v, dirt); }
    inline void SetVehicleLights(Vehicle v, int state) { invoke<Void>(0x34E710FF01247C5A, v, state); }
    inline void SetVehicleModKit(Vehicle v, int modKit) { invoke<Void>(0x1F2AA07F00B3217A, v, modKit); }
    inline int GetNumVehicleMods(Vehicle v, int modType) { return invoke<int>(0xE38E9162A2500646, v, modType); }
    inline int GetVehicleMod(Vehicle v, int modType) { return invoke<int>(0x772960298DA26FDB, v, modType); }
    inline void SetVehicleMod(Vehicle v, int modType, int modIndex, BOOL customTires) {
        invoke<Void>(0x6AF0636DDEDCB6DD, v, modType, modIndex, customTires);
    }
    inline void ToggleVehicleMod(Vehicle v, int modType, BOOL toggle) { invoke<Void>(0x2A1F4F37F95BAD08, v, modType, toggle); }
    inline BOOL IsToggleModOn(Vehicle v, int modType) { return invoke<BOOL>(0x84B233A8C8FC8AE7, v, modType); }
    inline void SetVehicleXenonLightsColor(Vehicle v, int colorIndex) { invoke<Void>(0xE41033B25D003A07, v, colorIndex); }
    inline void SetVehicleWheelType(Vehicle v, int type) { invoke<Void>(0x487EB21CC7295BA1, v, type); }
    inline int GetVehicleWheelType(Vehicle v) { return invoke<int>(0xB3ED15530965CE9E, v); }
    inline void SetVehicleColours(Vehicle v, int primary, int secondary) { invoke<Void>(0x4F1D4BE3A7F24601, v, primary, secondary); }
    inline void GetVehicleColours(Vehicle v, int* primary, int* secondary) { invoke<Void>(0xA19435F193E081AC, v, primary, secondary); }
    inline void SetVehicleExtraColours(Vehicle v, int pearl, int wheel) { invoke<Void>(0x2036F561ADD12E33, v, pearl, wheel); }
    inline void GetVehicleExtraColours(Vehicle v, int* pearl, int* wheel) { invoke<Void>(0x3BC4245933A166F7, v, pearl, wheel); }
    inline void SetVehicleTyreSmokeColor(Vehicle v, int r, int g, int b) { invoke<Void>(0xB5BA80F839791C0F, v, r, g, b); }
    inline void SetVehicleWindowTint(Vehicle v, int tint) { invoke<Void>(0x57C51E6BAD752696, v, tint); }
    inline int GetVehicleWindowTint(Vehicle v) { return invoke<int>(0x0EE21293DAD47C95, v); }
    inline void SetVehicleNumberPlateTextIndex(Vehicle v, int idx) { invoke<Void>(0x9088EB5A43FFB0A1, v, idx); }
    inline int GetVehicleNumberPlateTextIndex(Vehicle v) { return invoke<int>(0xF11BC2DD9A3E7195, v); }
    inline const char* GetVehicleNumberPlateText(Vehicle v) { return invoke<const char*>(0x7CE1CCB9B293020E, v); }
    inline void SetVehicleNumberPlateText(Vehicle v, const char* text) { invoke<Void>(0x95A88F0B409CDA47, v, text); }
    inline void SetVehicleNeonLightEnabled(Vehicle v, int idx, BOOL toggle) { invoke<Void>(0x2AA720E4287BF269, v, idx, toggle); }
    inline BOOL IsVehicleNeonLightEnabled(Vehicle v, int idx) { return invoke<BOOL>(0x8C4B92553E4766A5, v, idx); }
    inline void SetVehicleNeonLightsColour(Vehicle v, int r, int g, int b) { invoke<Void>(0x8E0A582209A62695, v, r, g, b); }
    inline void SetVehicleDoorOpen(Vehicle v, int doorIndex, BOOL loose, BOOL openInstantly) {
        invoke<Void>(0x7C65DAC73C35C862, v, doorIndex, loose, openInstantly);
    }
    inline void SetVehicleDoorsShut(Vehicle v, BOOL closeInstantly) { invoke<Void>(0x781B3D62BB013EF5, v, closeInstantly); }
    inline float GetVehicleDoorAngleRatio(Vehicle v, int door) { return invoke<float>(0xFE3F9C29F7B32BD5, v, door); }
    inline Hash GetEntityModel(Entity e) { return invoke<Hash>(0x9F47B058362C84B5, e); }
    inline Hash GetHashKey(const char* str) { return invoke<Hash>(0xD24D37CC275948CC, str); }
    inline BOOL IsThisModelABike(Hash model) { return invoke<BOOL>(0xB50C0B0CEDC6CE84, model); }
    inline void RequestModel(Hash model) { invoke<Void>(0x963D27A58DF860AC, model); }
    inline BOOL HasModelLoaded(Hash model) { return invoke<BOOL>(0x98A4EB5D89A0C952, model); }
    inline void SetModelAsNoLongerNeeded(Hash model) { invoke<Void>(0xE532F5D78798DAAB, model); }
    inline Vehicle CreateVehicle(Hash model, float x, float y, float z, float heading, BOOL isNetwork, BOOL netMissionEntity) {
        return invoke<Vehicle>(0xAF35D0D2583051B0, model, x, y, z, heading, isNetwork, netMissionEntity, FALSE);
    }
    inline void DeleteVehicle(Vehicle* v) { invoke<Void>(0xEA386986E786A54F, v); }
    inline void SetPedIntoVehicle(Ped ped, Vehicle veh, int seatIndex) { invoke<Void>(0xF75B0D629E1C063D, ped, veh, seatIndex); }
    inline void RequestIpl(const char* iplName) { invoke<Void>(0x41B4893843BBDB74, iplName); }
    inline int GetInteriorAtCoords(float x, float y, float z) { return invoke<int>(0xB0F7F8663821D9C3, x, y, z); }
    inline void PinInteriorInMemory(int interior) { invoke<Void>(0x2CA429C029CCF247, interior); }
    inline void RefreshInterior(int interior) { invoke<Void>(0x41F37C3427C75AE0, interior); }
    inline Object GetClosestObjectOfType(float x, float y, float z, float radius, Hash modelHash, BOOL isMission, BOOL p6, BOOL p7) {
        return invoke<Object>(0xE143FA2249364369, x, y, z, radius, modelHash, isMission, p6, p7);
    }
    inline Blip AddBlipForCoord(float x, float y, float z) { return invoke<Blip>(0x5A039BB0BCA604B6, x, y, z); }
    inline void SetBlipSprite(Blip b, int spriteId) { invoke<Void>(0xDF735600A4696DAF, b, spriteId); }
    inline void SetBlipColour(Blip b, int color) { invoke<Void>(0x03D7FB09E75D6B7E, b, color); }
    inline void SetBlipAsShortRange(Blip b, BOOL toggle) { invoke<Void>(0xBE8BE4FE60E27B72, b, toggle); }
    inline void BeginTextCommandSetBlipName(const char* text) { invoke<Void>(0xF9113A30DE5C6670, text); }
    inline void AddTextComponentSubstringPlayerName(const char* text) { invoke<Void>(0x6C188BE134E074AA, text); }
    inline void EndTextCommandSetBlipName(Blip b) { invoke<Void>(0xBC38B45FFB83A07C, b); }
    inline void RemoveBlip(Blip* b) { invoke<Void>(0x86A652570E5F25DD, b); }
    inline void DoScreenFadeOut(int duration) { invoke<Void>(0x891B5B39AC6302AF, duration); }
    inline void DoScreenFadeIn(int duration) { invoke<Void>(0xD4E8E24955024033, duration); }
    inline BOOL IsScreenFadedOut() { return invoke<BOOL>(0xB16FCE9DDC7BA182); }
    inline Cam CreateCam(const char* camName, BOOL p1) { return invoke<Cam>(0xC3981DCE61D9E13F, camName, p1); }
    inline void SetCamCoord(Cam cam, float x, float y, float z) { invoke<Void>(0x4D41783FB745E42E, cam, x, y, z); }
    inline void PointCamAtCoord(Cam cam, float x, float y, float z) { invoke<Void>(0xF75497BB865F0803, cam, x, y, z); }
    inline void SetCamFov(Cam cam, float fov) { invoke<Void>(0xB13C14F66A00D047, cam, fov); }
    inline void SetCamActive(Cam cam, BOOL active) { invoke<Void>(0x026FB97D0A425F84, cam, active); }
    inline void RenderScriptCams(BOOL render, BOOL ease, int easeTime, BOOL p3, BOOL p4) {
        invoke<Void>(0x07E5B515DB0636FC, render, ease, easeTime, p3, p4, 0);
    }
    inline void DestroyCam(Cam cam, BOOL thisScriptCheck) { invoke<Void>(0x865908C81A2C22E9, cam, thisScriptCheck); }
    inline void DisableAllControlActions(int padIndex) { invoke<Void>(0x5F4B6931816E599B, padIndex); }
    inline void EnableControlAction(int padIndex, int control, BOOL enable) { invoke<Void>(0x351220255D64C155, padIndex, control, enable); }
    inline BOOL IsDisabledControlJustPressed(int padIndex, int control) { return invoke<BOOL>(0x91AEF906BCA88877, padIndex, control); }
    inline void PlaySoundFrontend(int soundId, const char* audioName, const char* audioRef, BOOL p3) {
        invoke<Void>(0x67C540AA08E4A6F5, soundId, audioName, audioRef, p3);
    }
    inline void DrawRect(float x, float y, float w, float h, int r, int g, int b, int a) {
        invoke<Void>(0x3A618A217E5154F0, x, y, w, h, r, g, b, a, 0);
    }
inline void SetTextFont(int font) { invoke(0x66E0276CC5F6B9DA, font); }
inline void SetTextScale(float p0, float size) { invoke(0x07C837F9A01C34C9, p0, size); }
inline void SetTextColour(int r, int g, int b, int a) { invoke(0xBE6B23FFA53FB442, r, g, b, a); }
inline void SetTextRightJustify(BOOL toggle) { invoke(0x6B3C4650BC8BEE47, toggle); }
inline void SetTextWrap(float start, float end) { invoke(0x632B2940C68F4479, start, end); }
inline void BeginTextCommandDisplayText(const char* text) { invoke(0x25FBB336DF1804CB, text); }
inline void EndTextCommandDisplayText(float x, float y) { invoke(0xCD015E5BB0D96A57, x, y, 0); }
inline const char* GetLabelText(const char* labelName) { return invoke<const char*>(0x7B5280EBA9840C72, labelName); }
inline const char* GetModTextLabel(Vehicle v, int modType, int modValue) {
return invoke<const char*>(0x8935624F8C5592CC, v, modType, modValue);
}
inline void DisplayHelpTextThisFrame(const char* text, BOOL beep) {
invoke(0x8509B634FBE7DA11, "STRING");
AddTextComponentSubstringPlayerName(text);
invoke(0x238FFE5C7B0498A6, 0, 0, beep, -1);
}
inline void ShowNotification(const char* text) {
invoke(0x202709F4C58A0424, "STRING");
AddTextComponentSubstringPlayerName(text);
invoke(0x2ED7843F8F801023, FALSE, TRUE);
}
inline void StatGetInt(Hash statHash, int* outValue, int p2) { invoke(0x767FBC2AC802EF3D, statHash, outValue, p2); }
inline void StatSetInt(Hash statHash, int value, BOOL save) { invoke(0xB3271D7AB655B441, statHash, value, save); }
}
// ============================================================================
// COORDINATES & BENNY'S VEHICLE CONVERSION DATABASE
// ============================================================================
static const float ENTRANCE_X = -205.68f, ENTRANCE_Y = -1310.68f, ENTRANCE_Z = 30.29f;
static const float DOOR_X     = -205.68f, DOOR_Y     = -1310.68f, DOOR_Z     = 30.29f;
static const float LIFT_X     = -211.79f, LIFT_Y     = -1324.29f, LIFT_Z     = 30.89f, LIFT_H = 180.0f;
static const float EXIT_X     = -205.68f, EXIT_Y     = -1304.50f, EXIT_Z     = 31.25f, EXIT_H = 0.0f;
struct BennyUpgrade {
    const char* baseModel;
    const char* customModel;
    const char* displayName;
    int price;
};
static const std::vector<BennyUpgrade> g_BennyConversions = {
    { "sultan",     "sultanrs",   "Karin Sultan RS",              795000 },
    { "banshee",    "banshee2",   "Bravado Banshee 900R",         565000 },
    { "elegy2",     "elegy",      "Annis Elegy Retro Custom",     904000 },
    { "comet2",     "comet3",     "Pfister Comet Retro Custom",   645000 },
    { "nero",       "nero2",      "Truffade Nero Custom",         605000 },
    { "italigtb",   "italigtb2",  "Progen Itali GTB Custom",      495000 },
    { "specter",    "specter2",   "Dewbauchee Specter Custom",    252000 },
    { "fcr",        "fcr2",       "Pegassi FCR 1000 Custom",      196000 },
    { "diablous",   "diablous2",  "Principe Diabolus Custom",     245000 },
    { "buccaneer",  "buccaneer2", "Albany Buccaneer Custom",      390000 },
    { "chino",      "chino2",     "Vapid Chino Custom",           180000 },
    { "faction",   "faction2",   "Willard Faction Custom",       335000 },
    { "faction2",  "faction3",   "Willard Faction Donk",          695000 },
    { "moonbeam",  "moonbeam2",  "Declasse Moonbeam Custom",      370000 },
    { "primo",     "primo2",     "Albany Primo Custom",           400000 },
    { "voodoo2",   "voodoo",     "Declasse Voodoo Custom",        420000 },
    { "sabregt",   "sabregt2",   "Declasse Sabre Turbo Custom",   490000 },
    { "tornado",   "tornado5",   "Declasse Tornado Custom",       375000 },
    { "tornado2",  "tornado5",   "Declasse Tornado Custom",       375000 },
    { "virgo3",    "virgo2",     "Dundreary Virgo Classic Cust",  240000 },
    { "minivan",   "minivan2",   "Vapid Minivan Custom",          330000 },
    { "slamvan",   "slamvan3",   "Vapid Slamvan Custom",          395000 },
    { "youga2",    "youga4",     "Bravado Youga Custom",         1288000 },
    { "gauntlet",  "gauntlet5",  "Bravado Gauntlet Classic Cust",  815000 },
    { "peyote",    "peyote3",    "Vapid Peyote Custom",           620000 },
    { "manana",    "manana2",    "Albany Manana Custom",          925000 },
    { "glendale",  "glendale2",  "Benefactor Glendale Custom",    520000 },
    { "dukes",     "dukes3",     "Imponte Beater Dukes",          378000 }
};
// ============================================================================
// CASH HELPERS (Michael, Franklin, and Trevor)
// ============================================================================
Hash GetPlayerCashStat() {
    Hash model = N::GetEntityModel(N::PlayerPedId());
    if (model == N::GetHashKey("player_zero")) return N::GetHashKey("SP0_TOTAL_CASH");
    if (model == N::GetHashKey("player_one"))  return N::GetHashKey("SP1_TOTAL_CASH");
    return N::GetHashKey("SP2_TOTAL_CASH");
}
int GetPlayerCash() {
    int cash = 0;
    N::StatGetInt(GetPlayerCashStat(), &cash, -1);
    return cash;
}
bool TrySpendCash(int amount) {
    if (amount <= 0) return true;
    int cash = GetPlayerCash();
    if (cash < amount) {
        N::PlaySoundFrontend(-1, "ERROR", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
        N::ShowNotification("~r~Insufficient funds for this Benny's modification.");
        return false;
    }
    N::StatSetInt(GetPlayerCashStat(), cash - amount, TRUE);
    N::PlaySoundFrontend(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
    return true;
}
// ============================================================================
// UNIVERSAL MENU ARCHITECTURE (Works for ALL Vehicles)
// ============================================================================
enum MenuScreen {
    MENU_MAIN = 0,
    MENU_MOD_LIST,
    MENU_RESPRAY,
    MENU_WHEEL_CATS,
    MENU_WHEEL_LIST,
    MENU_LIGHTS_NEON,
    MENU_PLATES_TINT,
    MENU_HYDRAULICS,
    MENU_DOORS
};
struct ModCategory {
    std::string label;
    int modSlot;
    int basePrice;
    int camMode; // 0=Overview, 1=Front, 2=Rear, 3=Interior, 4=Wheels, 5=Engine, 6=Trunk
    bool forceUniversal; // True = always show even if vehicle has 0 native visual variants
};
static const std::vector<ModCategory> g_Categories = {
    { "Armor",                   16, 15000, 0, true  },
    { "Brakes",                  12, 12000, 4, true  },
    { "Engine Tune",             11, 18000, 5, true  },
    { "Transmission",            13, 14000, 0, true  },
    { "Suspension",              15,  8000, 4, true  },
    { "Turbo Tuning",            18, 25000, 5, true  },
    { "Front Bumper",             1,  4500, 1, false },
    { "Rear Bumper",              2,  4500, 2, false },
    { "Side Skirts",              3,  4200, 0, false },
    { "Exhaust",                  4,  4200, 2, false },
    { "Chassis / Roll Cage",      5,  6000, 3, false },
    { "Grille",                   6,  3500, 1, false },
    { "Hood",                     7,  5000, 5, false },
    { "Fenders",                  8,  4000, 4, false },
    { "Right Fender",             9,  4000, 4, false },
    { "Roof",                    10,  4800, 0, false },
    { "Spoiler",                  0,  6500, 2, false },
    { "Horns",                   14,  2500, 1, true  },
    { "Trim Design",             27,  7500, 3, false },
    { "Ornaments / Bobbleheads", 28,  2200, 3, false },
    { "Dashboard",               29,  6500, 3, false },
    { "Dials",                   30,  3000, 3, false },
    { "Door Speakers",           31,  4500, 3, false },
    { "Seats",                   32,  5500, 3, false },
    { "Steering Wheels",         33,  3800, 3, false },
    { "Shifter Levers",          34,  2600, 3, false },
    { "Plaques",                 35,  2400, 3, false },
    { "Trunk Audio",             36, 12000, 6, false },
    { "Engine Block",            39,  5500, 5, false },
    { "Air Filter",              40,  3200, 5, false },
    { "Struts",                  41,  2800, 5, false },
    { "Arch Covers",             42,  3800, 4, false },
    { "Aerials",                 43,  1800, 2, false },
    { "Trim B",                  44,  3200, 0, false },
    { "Fuel Tank",               45,  3500, 0, false },
    { "Livery",                  48, 15000, 0, false }
};
struct WheelTypeEntry { const char* name; int typeId; };
static const std::vector<WheelTypeEntry> g_WheelTypes = {
    { "Benny's Originals", 8 },
    { "Benny's Bespoke",   9 },
    { "Sport",             0 },
    { "Muscle",            1 },
    { "Lowrider",          2 },
    { "SUV",               3 },
    { "Offroad",           4 },
    { "Tuner",             5 },
    { "Bike Wheels",       6 },
    { "High End",          7 },
    { "Street",           11 },
    { "Track",            12 }
};
struct ColorEntry { const char* name; int id; };
static const std::vector<ColorEntry> g_Colors = {
    { "Black", 0 }, { "Graphite", 1 }, { "Silver", 4 }, { "Bluish Silver", 5 },
    { "Ice White", 111 }, { "Frost White", 112 }, { "Torino Red", 28 }, { "Formula Red", 29 },
    { "Lava Red", 150 }, { "Cabernet Red", 34 }, { "Candy Red", 35 }, { "Sunrise Orange", 36 },
    { "Race Yellow", 89 }, { "Dew Yellow", 91 }, { "Racing Green", 50 }, { "Lime Green", 92 },
    { "Midnight Blue", 141 }, { "Galaxy Blue", 61 }, { "Ultra Blue", 70 }, { "Schafter Purple", 71 },
    { "Spinnaker Purple", 72 }, { "Hot Pink", 135 }, { "Brushed Gold", 158 }, { "Pure Gold", 159 },
    { "Chrome", 120 }
};
struct NeonColor { const char* name; int r, g, b; };
static const std::vector<NeonColor> g_NeonColors = {
    { "White",        222, 222, 255 },
    { "Blue",           2,  21, 255 },
    { "Electric Blue",  3,  83, 255 },
    { "Mint Green",     0, 255, 140 },
    { "Lime Green",    94, 255,   1 },
    { "Yellow",       255, 255,   0 },
    { "Golden Shower",255, 150,   5 },
    { "Orange",       255,  62,   0 },
    { "Red",          255,   1,   1 },
    { "Pony Pink",    255,  50, 100 },
    { "Hot Pink",     255,   5, 190 },
    { "Purple",        35,   1, 255 }
};
// ============================================================================
// SCRIPT STATE & UNIVERSAL HYDRAULICS TRACKING
// ============================================================================
static Blip g_BennyBlip = 0;
static bool g_InShop = false;
static Vehicle g_CurrentVeh = 0;
static Cam g_ShopCam = 0;
static int g_CurrentCamMode = -1;
static float g_DoorSlide = 0.0f;
static MenuScreen g_MenuScreen = MENU_MAIN;
static int g_SelectedIndex = 0;
static int g_ScrollOffset = 0;
static int g_ActiveCatIdx = -1;
static int g_SelectedWheelType = 8;
// Preview snapshots
static int g_SavedModVal = -1;
static bool g_SavedTurbo = false;
static int g_SavedPrimCol = 0, g_SavedSecCol = 0, g_SavedPearlCol = 0, g_SavedWheelCol = 0;
static int g_SavedWheelType = 0, g_SavedWheelIdx = -1;
static int g_SavedTint = 0, g_SavedPlateIdx = 0;
static std::vector<ModCategory> g_AvailableCats;
static int g_UpgradeOptionIdx = -1;
// Tracks vehicles equipped with Universal Benny's Hydraulics (works on ANY car)
static std::unordered_map<Vehicle, int> g_UniversalHydraulics; // 0=None, 1=Street, 2=Competition
// ============================================================================
// INTERIOR, IPL & GARAGE DOOR MANAGEMENT
// ============================================================================
void EnsureBennysInteriorLoaded() {
    N::RequestIpl("lr_cs6_08_critical_0");
    N::RequestIpl("lr_cs6_08_graveyard_lod");
    int interior = N::GetInteriorAtCoords(LIFT_X, LIFT_Y, LIFT_Z);
    if (interior != 0) {
        N::PinInteriorInMemory(interior);
        N::RefreshInterior(interior);
    }
    if (g_BennyBlip == 0) {
        g_BennyBlip = N::AddBlipForCoord(ENTRANCE_X, ENTRANCE_Y, ENTRANCE_Z);
        N::SetBlipSprite(g_BennyBlip, 446);
        N::SetBlipColour(g_BennyBlip, 5);
        N::SetBlipAsShortRange(g_BennyBlip, TRUE);
        N::BeginTextCommandSetBlipName("STRING");
        N::AddTextComponentSubstringPlayerName("Benny's Original Motor Works");
        N::EndTextCommandSetBlipName(g_BennyBlip);
    }
}
void UpdateGarageDoor(float distToDoor) {
    Hash doorHash = N::GetHashKey("lr_prop_supermod_door_01");
    Object doorObj = N::GetClosestObjectOfType(DOOR_X, DOOR_Y, DOOR_Z, 12.0f, doorHash, FALSE, FALSE, FALSE);
    if (N::DoesEntityExist(doorObj)) {
        float targetSlide = (distToDoor < 14.0f || g_InShop) ? 4.2f : 0.0f;
        if (g_DoorSlide < targetSlide) g_DoorSlide = (std::min)(targetSlide, g_DoorSlide + 0.08f);
        else if (g_DoorSlide > targetSlide) g_DoorSlide = (std::max)(targetSlide, g_DoorSlide - 0.08f);
        N::FreezeEntityPosition(doorObj, TRUE);
        N::SetEntityCoords(doorObj, -205.68f, -1310.68f, 30.29f + g_DoorSlide, FALSE, FALSE, FALSE, FALSE);
    }
}
// ============================================================================
// UNIVERSAL HYDRAULICS CONTROLLER (Works on ANY vehicle outside shop)
// ============================================================================
void ProcessUniversalHydraulics(Ped ped) {
    if (g_InShop || !N::IsPedInAnyVehicle(ped, FALSE)) return;
    Vehicle veh = N::GetVehiclePedIsIn(ped, FALSE);
    if (N::GetPedInVehicleSeat(veh, -1) != ped) return;
    auto it = g_UniversalHydraulics.find(veh);
    if (it == g_UniversalHydraulics.end() || it->second <= 0) return;
    // If vehicle has native Benny's hydraulics (modSlot 38), GTA handles it automatically.
    // Otherwise, apply physics-based hydraulic hop & tilt so ANY car/truck/SUV bounces!
    if (N::GetNumVehicleMods(veh, 38) == 0 && !N::IsEntityInAir(veh)) {
        float power = (it->second == 2) ? 4.8f : 3.2f;
        static DWORD lastHop = 0;
        DWORD now = GetTickCount();
        // Press X (Control 73) to bounce/hop
        if ((GetAsyncKeyState('X') & 0x8000) && (now - lastHop > 320)) {
            lastHop = now;
            N::ApplyForceToEntity(veh, 1, 0.0f, 0.0f, power, 0.0f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
            N::PlaySoundFrontend(-1, "Hydraulics_Up", "Lowrider_Super_Mod_Garage_Sounds", TRUE);
        }
        // Hold Left Shift + A/D/W/S for corner three-wheel tilt
        if (GetAsyncKeyState(VK_LSHIFT) & 0x8000) {
            if (GetAsyncKeyState('A') & 0x8000)
                N::ApplyForceToEntity(veh, 1, 0.0f, 0.0f, 0.45f, -1.2f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
            if (GetAsyncKeyState('D') & 0x8000)
                N::ApplyForceToEntity(veh, 1, 0.0f, 0.0f, 0.45f, 1.2f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
            if (GetAsyncKeyState('W') & 0x8000)
                N::ApplyForceToEntity(veh, 1, 0.0f, 0.0f, 0.45f, 0.0f, 1.8f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
            if (GetAsyncKeyState('S') & 0x8000)
                N::ApplyForceToEntity(veh, 1, 0.0f, 0.0f, 0.45f, 0.0f, -1.8f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
        }
    }
}
// ============================================================================
// CAMERA CONTROLLER
// ============================================================================
void SetShopCamera(int mode) {
    if (g_CurrentCamMode == mode && g_ShopCam != 0) return;
    g_CurrentCamMode = mode;
    if (g_ShopCam == 0) {
        g_ShopCam = N::CreateCam("DEFAULT_SCRIPTED_CAMERA", TRUE);
    }
    float cx = LIFT_X - 3.6f, cy = LIFT_Y - 4.2f, cz = LIFT_Z + 1.15f;
    float px = LIFT_X,        py = LIFT_Y,        pz = LIFT_Z + 0.35f;
    float fov = 45.0f;
    switch (mode) {
    case 1: cx = LIFT_X - 1.8f; cy = LIFT_Y - 4.0f; cz = LIFT_Z + 0.55f; py = LIFT_Y - 1.5f; pz = LIFT_Z + 0.25f; break;
    case 2: cx = LIFT_X + 2.0f; cy = LIFT_Y + 4.1f; cz = LIFT_Z + 0.75f; py = LIFT_Y + 1.5f; pz = LIFT_Z + 0.35f; break;
    case 3: cx = LIFT_X - 1.4f; cy = LIFT_Y - 0.6f; cz = LIFT_Z + 1.05f; py = LIFT_Y - 0.1f; pz = LIFT_Z + 0.45f; fov = 50.0f; break;
    case 4: cx = LIFT_X - 2.6f; cy = LIFT_Y - 1.4f; cz = LIFT_Z + 0.35f; py = LIFT_Y - 1.2f; pz = LIFT_Z + 0.10f; break;
    case 5: cx = LIFT_X - 1.5f; cy = LIFT_Y - 3.2f; cz = LIFT_Z + 1.35f; py = LIFT_Y - 1.3f; pz = LIFT_Z + 0.45f; break;
    case 6: cx = LIFT_X + 1.6f; cy = LIFT_Y + 3.4f; cz = LIFT_Z + 1.25f; py = LIFT_Y + 1.3f; pz = LIFT_Z + 0.45f; break;
    default: break;
    }
    N::SetCamCoord(g_ShopCam, cx, cy, cz);
    N::PointCamAtCoord(g_ShopCam, px, py, pz);
    N::SetCamFov(g_ShopCam, fov);
    N::SetCamActive(g_ShopCam, TRUE);
    N::RenderScriptCams(TRUE, TRUE, 450, TRUE, FALSE);
}
// ============================================================================
// UNIVERSAL VEHICLE SCANNING & CONVERSION
// ============================================================================
int GetEffectiveModCount(Vehicle veh, const ModCategory& cat) {
    int nativeCount = N::GetNumVehicleMods(veh, cat.modSlot);
    if (nativeCount > 0) return nativeCount;
    // Fallback levels for vehicles that lack native modkit definitions
    if (cat.modSlot == 16) return 5;  // Armor 20% -> 100%
    if (cat.modSlot == 11) return 4;  // EMS Upgrade 1 -> 4
    if (cat.modSlot == 12) return 3;  // Street / Sport / Race Brakes
    if (cat.modSlot == 13) return 3;  // Street / Sport / Race Transmission
    if (cat.modSlot == 15) return 4;  // Lowered -> Competition Suspension
    if (cat.modSlot == 14) return 35; // All GTA Horns
    return 0;
}
void BuildVehicleCategories(Vehicle veh) {
    N::SetVehicleModKit(veh, 0);
    g_AvailableCats.clear();
    g_UpgradeOptionIdx = -1;
    Hash curModel = N::GetEntityModel(veh);
    for (int i = 0; i < (int)g_BennyConversions.size(); ++i) {
        if (curModel == N::GetHashKey(g_BennyConversions[i].baseModel)) {
            g_UpgradeOptionIdx = i;
            break;
        }
    }
    for (const auto& cat : g_Categories) {
        if (cat.modSlot == 18 || cat.forceUniversal || GetEffectiveModCount(veh, cat) > 0) {
            g_AvailableCats.push_back(cat);
        }
    }
}
void PerformBennyConversion(const BennyUpgrade& upg) {
    if (!TrySpendCash(upg.price)) return;
    Hash newHash = N::GetHashKey(upg.customModel);
    N::RequestModel(newHash);
    int timeout = 0;
    while (!N::HasModelLoaded(newHash) && timeout < 200) {
        WAIT(10);
        timeout++;
    }
    if (!N::HasModelLoaded(newHash)) return;
    int prim = 0, sec = 0, pearl = 0, wheelCol = 0;
    N::GetVehicleColours(g_CurrentVeh, &prim, &sec);
    N::GetVehicleExtraColours(g_CurrentVeh, &pearl, &wheelCol);
    int plateIdx = N::GetVehicleNumberPlateTextIndex(g_CurrentVeh);
    std::string plateTxt = N::GetVehicleNumberPlateText(g_CurrentVeh);
    N::DoScreenFadeOut(250);
    while (!N::IsScreenFadedOut()) WAIT(0);
    Ped ped = N::PlayerPedId();
    Vehicle oldVeh = g_CurrentVeh;
    N::DeleteVehicle(&oldVeh);
    g_CurrentVeh = N::CreateVehicle(newHash, LIFT_X, LIFT_Y, LIFT_Z, LIFT_H, FALSE, FALSE);
    N::SetModelAsNoLongerNeeded(newHash);
    N::SetVehicleOnGroundProperly(g_CurrentVeh);
    N::FreezeEntityPosition(g_CurrentVeh, TRUE);
    N::SetVehicleModKit(g_CurrentVeh, 0);
    N::SetVehicleColours(g_CurrentVeh, prim, sec);
    N::SetVehicleExtraColours(g_CurrentVeh, pearl, wheelCol);
    N::SetVehicleNumberPlateTextIndex(g_CurrentVeh, plateIdx);
    N::SetVehicleNumberPlateText(g_CurrentVeh, plateTxt.c_str());
    N::SetPedIntoVehicle(ped, g_CurrentVeh, -1);
    BuildVehicleCategories(g_CurrentVeh);
    g_SelectedIndex = 0;
    g_ScrollOffset = 0;
    N::DoScreenFadeIn(350);
    N::PlaySoundFrontend(-1, "CHECKPOINT_PERFECT", "HUD_MINI_GAME_SOUNDSET", TRUE);
    char msg[128];
    sprintf_s(msg, "~y~Upgraded to %s!~s~ Exclusive Benny's parts unlocked.", upg.displayName);
    N::ShowNotification(msg);
}
// ============================================================================
// ENTER / EXIT WORKSHOP
// ============================================================================
void EnterBennysShop(Vehicle veh) {
    g_InShop = true;
    g_CurrentVeh = veh;
    g_MenuScreen = MENU_MAIN;
    g_SelectedIndex = 0;
    g_ScrollOffset = 0;
    N::DoScreenFadeOut(300);
    while (!N::IsScreenFadedOut()) WAIT(0);
    N::SetEntityCoords(veh, LIFT_X, LIFT_Y, LIFT_Z, FALSE, FALSE, FALSE, TRUE);
    N::SetEntityHeading(veh, LIFT_H);
    N::SetVehicleOnGroundProperly(veh);
    N::FreezeEntityPosition(veh, TRUE);
    N::SetVehicleFixed(veh);
    N::SetVehicleDirtLevel(veh, 0.0f);
    N::SetVehicleLights(veh, 2);
    BuildVehicleCategories(veh);
    SetShopCamera(0);
    N::DoScreenFadeIn(400);
    N::PlaySoundFrontend(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
}
void ExitBennysShop() {
    N::DoScreenFadeOut(300);
    while (!N::IsScreenFadedOut()) WAIT(0);
    if (g_ShopCam != 0) {
        N::RenderScriptCams(FALSE, FALSE, 0, TRUE, FALSE);
        N::DestroyCam(g_ShopCam, FALSE);
        g_ShopCam = 0;
        g_CurrentCamMode = -1;
    }
    if (N::DoesEntityExist(g_CurrentVeh)) {
        N::SetVehicleDoorsShut(g_CurrentVeh, TRUE);
        N::FreezeEntityPosition(g_CurrentVeh, FALSE);
        N::SetEntityCoords(g_CurrentVeh, EXIT_X, EXIT_Y, EXIT_Z, FALSE, FALSE, FALSE, TRUE);
        N::SetEntityHeading(g_CurrentVeh, EXIT_H);
        N::SetVehicleOnGroundProperly(g_CurrentVeh);
    }
    g_InShop = false;
    g_CurrentVeh = 0;
    N::DoScreenFadeIn(400);
}
// ============================================================================
// UI RENDERING (Benny's Gold & Black Native Banner)
// ============================================================================
void DrawText2D(const char* text, float x, float y, float scale, int r, int g, int b, int a, bool rightAlign = false, float wrapEnd = 0.95f) {
    N::SetTextFont(0);
    N::SetTextScale(0.0f, scale);
    N::SetTextColour(r, g, b, a);
    if (rightAlign) {
        N::SetTextRightJustify(TRUE);
        N::SetTextWrap(0.0f, wrapEnd);
    }
    N::BeginTextCommandDisplayText("STRING");
    N::AddTextComponentSubstringPlayerName(text);
    N::EndTextCommandDisplayText(x, y);
}
struct MenuRow {
    std::string left;
    std::string right;
    bool equipped;
};
void RenderBennysUI(const std::string& subtitle, const std::vector<MenuRow>& rows) {
    const float panelX = 0.145f;
    const float panelW = 0.235f;
    const float headerY = 0.085f;
    const float headerH = 0.075f;
    N::DrawRect(panelX, headerY, panelW, headerH, 212, 160, 23, 240);
    DrawText2D("BENNY'S", panelX - 0.108f, headerY - 0.025f, 0.58f, 15, 15, 15, 255);
    DrawText2D("ORIGINAL MOTOR WORKS", panelX - 0.107f, headerY + 0.012f, 0.24f, 20, 20, 20, 255);
    float subY = headerY + (headerH * 0.5f) + 0.016f;
    N::DrawRect(panelX, subY, panelW, 0.032f, 12, 12, 12, 245);
    DrawText2D(subtitle.c_str(), panelX - 0.110f, subY - 0.011f, 0.28f, 240, 200, 60, 255);
    char counterBuf[32];
    sprintf_s(counterBuf, "%d / %d", (rows.empty() ? 0 : g_SelectedIndex + 1), (int)rows.size());
    DrawText2D(counterBuf, panelX + 0.110f, subY - 0.011f, 0.28f, 255, 255, 255, 255, true, panelX + 0.110f);
    const int maxVisible = 11;
    if (g_SelectedIndex < g_ScrollOffset) g_ScrollOffset = g_SelectedIndex;
    if (g_SelectedIndex >= g_ScrollOffset + maxVisible) g_ScrollOffset = g_SelectedIndex - maxVisible + 1;
    float rowY = subY + 0.032f;
    int endIdx = (std::min)((int)rows.size(), g_ScrollOffset + maxVisible);
    for (int i = g_ScrollOffset; i < endIdx; ++i) {
        bool sel = (i == g_SelectedIndex);
        if (sel) N::DrawRect(panelX, rowY, panelW, 0.032f, 245, 245, 245, 245);
        else     N::DrawRect(panelX, rowY, panelW, 0.032f, 18, 18, 18, 215);
        int tr = sel ? 10 : 240;
        int tg = sel ? 10 : 240;
        int tb = sel ? 10 : 240;
        DrawText2D(rows[i].left.c_str(), panelX - 0.110f, rowY - 0.011f, 0.28f, tr, tg, tb, 255);
        std::string rightTxt = rows[i].equipped ? "[INSTALLED]" : rows[i].right;
        int rr = rows[i].equipped ? (sel ? 20 : 120) : tr;
        int rg = rows[i].equipped ? (sel ? 140 : 220) : tg;
        int rb = rows[i].equipped ? (sel ? 20 : 120) : tb;
        DrawText2D(rightTxt.c_str(), panelX + 0.110f, rowY - 0.011f, 0.27f, rr, rg, rb, 255, true, panelX + 0.110f);
        rowY += 0.032f;
    }
    N::DrawRect(panelX, rowY + 0.002f, panelW, 0.028f, 10, 10, 10, 235);
    DrawText2D("ENTER: Buy/Select   BACKSPACE: Back/Exit   Q/E: Camera", panelX - 0.110f, rowY - 0.008f, 0.23f, 200, 200, 200, 255);
}
// ============================================================================
// MAIN SHOP TICK & INPUT HANDLING
// ============================================================================
void ProcessShopMenu() {
    if (!N::DoesEntityExist(g_CurrentVeh)) {
        ExitBennysShop();
        return;
    }
    N::DisableAllControlActions(0);
    N::EnableControlAction(0, 1, TRUE);
    N::EnableControlAction(0, 2, TRUE);
    bool upPressed   = N::IsDisabledControlJustPressed(0, 172) || N::IsDisabledControlJustPressed(0, 188);
    bool downPressed = N::IsDisabledControlJustPressed(0, 173) || N::IsDisabledControlJustPressed(0, 187);
    bool acceptPress = N::IsDisabledControlJustPressed(0, 176) || N::IsDisabledControlJustPressed(0, 201);
    bool backPress   = N::IsDisabledControlJustPressed(0, 177) || N::IsDisabledControlJustPressed(0, 202);
    bool camCycle    = N::IsDisabledControlJustPressed(0, 44)  || N::IsDisabledControlJustPressed(0, 38);
    if (camCycle) {
        SetShopCamera((g_CurrentCamMode + 1) % 7);
        N::PlaySoundFrontend(-1, "NAV_LEFT_RIGHT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
    }
    std::vector<MenuRow> rows;
    std::string subtitle = "CATEGORIES";
    // Build rows
    if (g_MenuScreen == MENU_MAIN) {
        if (g_UpgradeOptionIdx != -1) {
            char priceStr[32];
            sprintf_s(priceStr, "$%d", g_BennyConversions[g_UpgradeOptionIdx].price);
            rows.push_back({ "~y~Upgrade: " + std::string(g_BennyConversions[g_UpgradeOptionIdx].displayName), priceStr, false });
        }
        rows.push_back({ "Hydraulics (Universal All Vehicles)", ">", false });
        for (const auto& cat : g_AvailableCats) {
            rows.push_back({ cat.label, ">", false });
        }
        rows.push_back({ "Respray (Primary / Secondary / Pearl)", ">", false });
        rows.push_back({ "Wheels & Tires (All Categories)", ">", false });
        rows.push_back({ "Lights & Neon Underglow", ">", false });
        rows.push_back({ "License Plates & Window Tint", ">", false });
        rows.push_back({ "Open / Close Vehicle Doors", ">", false });
        rows.push_back({ "~r~Exit Benny's Workshop", "", false });
    }
    else if (g_MenuScreen == MENU_HYDRAULICS) {
        subtitle = "HYDRAULICS (ALL VEHICLES)";
        int curHyd = g_UniversalHydraulics[g_CurrentVeh];
        int nativeCount = N::GetNumVehicleMods(g_CurrentVeh, 38);
        if (nativeCount > 0) {
            rows.push_back({ "Stock Suspension", "$0", g_SavedModVal == -1 });
            for (int m = 0; m < nativeCount; ++m) {
                char nameBuf[64], priceBuf[32];
                sprintf_s(nameBuf, "Benny's Hydraulic Pump #%d", m + 1);
                sprintf_s(priceBuf, "$%d", 45000 + m * 15000);
                rows.push_back({ nameBuf, priceBuf, g_SavedModVal == m });
            }
        } else {
            rows.push_back({ "None (Stock)", "$0", curHyd == 0 });
            rows.push_back({ "Street Hydraulics (Press X to Hop)", "$45,000", curHyd == 1 });
            rows.push_back({ "Competition Hydraulics (High Bounce + Tilt)", "$75,000", curHyd == 2 });
        }
    }
    else if (g_MenuScreen == MENU_MOD_LIST) {
        const auto& cat = g_AvailableCats[g_ActiveCatIdx];
        subtitle = cat.label;
        if (cat.modSlot == 18) {
            bool on = N::IsToggleModOn(g_CurrentVeh, 18);
            rows.push_back({ "None", "$0", !on });
            char p[32]; sprintf_s(p, "$%d", cat.basePrice);
            rows.push_back({ "Turbo Tuning", p, on });
        } else {
            int count = GetEffectiveModCount(g_CurrentVeh, cat);
            rows.push_back({ "Stock " + cat.label, "$0", (g_SavedModVal == -1) });
            for (int m = 0; m < count; ++m) {
                const char* lbl = N::GetModTextLabel(g_CurrentVeh, cat.modSlot, m);
                const char* txt = (lbl && lbl[0]) ? N::GetLabelText(lbl) : nullptr;
                char nameBuf[64];
                if (txt && strcmp(txt, "NULL") != 0) sprintf_s(nameBuf, "%s", txt);
                else sprintf_s(nameBuf, "%s Stage %d", cat.label.c_str(), m + 1);
                char priceBuf[32];
                sprintf_s(priceBuf, "$%d", cat.basePrice + (m * 2500));
                rows.push_back({ nameBuf, priceBuf, (g_SavedModVal == m) });
            }
        }
    }
    else if (g_MenuScreen == MENU_RESPRAY) {
        subtitle = "RESPRAY";
        for (const auto& c : g_Colors) rows.push_back({ std::string("Primary: ") + c.name, "$1,500", g_SavedPrimCol == c.id });
        for (const auto& c : g_Colors) rows.push_back({ std::string("Secondary: ") + c.name, "$1,200", g_SavedSecCol == c.id });
        for (const auto& c : g_Colors) rows.push_back({ std::string("Pearlescent: ") + c.name, "$2,000", g_SavedPearlCol == c.id });
    }
    else if (g_MenuScreen == MENU_WHEEL_CATS) {
        subtitle = "WHEEL CATEGORIES";
        for (const auto& wt : g_WheelTypes) {
            rows.push_back({ wt.name, ">", false });
        }
        for (const auto& c : g_Colors) {
            rows.push_back({ std::string("Wheel Color: ") + c.name, "$1,000", g_SavedWheelCol == c.id });
        }
    }
    else if (g_MenuScreen == MENU_WHEEL_LIST) {
        subtitle = "SELECT RIMS";
        N::SetVehicleWheelType(g_CurrentVeh, g_SelectedWheelType);
        int wCount = N::GetNumVehicleMods(g_CurrentVeh, 23);
        rows.push_back({ "Stock Rims", "$0", g_SavedWheelIdx == -1 });
        for (int w = 0; w < wCount; ++w) {
            const char* lbl = N::GetModTextLabel(g_CurrentVeh, 23, w);
            const char* txt = (lbl && lbl[0]) ? N::GetLabelText(lbl) : nullptr;
            char nameBuf[64];
            if (txt && strcmp(txt, "NULL") != 0) sprintf_s(nameBuf, "%s", txt);
            else sprintf_s(nameBuf, "Custom Rim #%d", w + 1);
            char priceBuf[32];
            sprintf_s(priceBuf, "$%d", 6500 + (w * 300));
            rows.push_back({ nameBuf, priceBuf, g_SavedWheelIdx == w });
        }
    }
    else if (g_MenuScreen == MENU_LIGHTS_NEON) {
        subtitle = "LIGHTS & NEON KIT";
        bool xenon = N::IsToggleModOn(g_CurrentVeh, 22);
        rows.push_back({ "Xenon Headlights", "$3,500", xenon });
        bool neonOn = N::IsVehicleNeonLightEnabled(g_CurrentVeh, 0);
        rows.push_back({ "Full Neon Underglow Kit (All 4 Sides)", "$8,500", neonOn });
        for (const auto& nc : g_NeonColors) {
            rows.push_back({ std::string("Neon Color: ") + nc.name, "$2,500", false });
        }
    }
    else if (g_MenuScreen == MENU_PLATES_TINT) {
        subtitle = "PLATES & WINDOW TINT";
        const char* plates[6] = { "Blue on White 1", "Yellow on Black", "Yellow on Blue", "Blue on White 2", "Blue on White 3", "Yankton" };
        for (int p = 0; p < 6; ++p) rows.push_back({ std::string("Plate: ") + plates[p], "$800", g_SavedPlateIdx == p });
        const char* tints[5] = { "Tint: None", "Tint: Pure Black", "Tint: Dark Smoke", "Tint: Light Smoke", "Tint: Limo" };
        for (int t = 0; t < 5; ++t) rows.push_back({ tints[t], "$1,500", g_SavedTint == t });
    }
    else if (g_MenuScreen == MENU_DOORS) {
        subtitle = "VEHICLE DOORS";
        rows.push_back({ "Front Left Door",  "Toggle", false });
        rows.push_back({ "Front Right Door", "Toggle", false });
        rows.push_back({ "Rear Left Door",   "Toggle", false });
        rows.push_back({ "Rear Right Door",  "Toggle", false });
        rows.push_back({ "Hood",             "Toggle", false });
        rows.push_back({ "Trunk",            "Toggle", false });
        rows.push_back({ "Close All Doors",  "",       false });
    }
    int totalRows = (int)rows.size();
    if (totalRows > 0 && g_SelectedIndex >= totalRows) g_SelectedIndex = totalRows - 1;
    if (upPressed && totalRows > 0) {
        g_SelectedIndex = (g_SelectedIndex - 1 + totalRows) % totalRows;
        N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
    }
    if (downPressed && totalRows > 0) {
        g_SelectedIndex = (g_SelectedIndex + 1) % totalRows;
        N::PlaySoundFrontend(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
    }
    // Live Preview
    if ((upPressed || downPressed) && totalRows > 0) {
        if (g_MenuScreen == MENU_MOD_LIST) {
            const auto& cat = g_AvailableCats[g_ActiveCatIdx];
            if (cat.modSlot == 18) N::ToggleVehicleMod(g_CurrentVeh, 18, g_SelectedIndex == 1);
            else N::SetVehicleMod(g_CurrentVeh, cat.modSlot, g_SelectedIndex - 1, FALSE);
        }
        else if (g_MenuScreen == MENU_RESPRAY) {
            int n = (int)g_Colors.size();
            if (g_SelectedIndex < n) N::SetVehicleColours(g_CurrentVeh, g_Colors[g_SelectedIndex].id, g_SavedSecCol);
            else if (g_SelectedIndex < n * 2) N::SetVehicleColours(g_CurrentVeh, g_SavedPrimCol, g_Colors[g_SelectedIndex - n].id);
            else N::SetVehicleExtraColours(g_CurrentVeh, g_Colors[g_SelectedIndex - n * 2].id, g_SavedWheelCol);
        }
        else if (g_MenuScreen == MENU_WHEEL_LIST) {
            N::SetVehicleWheelType(g_CurrentVeh, g_SelectedWheelType);
            N::SetVehicleMod(g_CurrentVeh, 23, g_SelectedIndex - 1, TRUE);
            if (N::IsThisModelABike(N::GetEntityModel(g_CurrentVeh))) {
                N::SetVehicleMod(g_CurrentVeh, 24, g_SelectedIndex - 1, TRUE);
            }
        }
        else if (g_MenuScreen == MENU_PLATES_TINT) {
            if (g_SelectedIndex < 6) N::SetVehicleNumberPlateTextIndex(g_CurrentVeh, g_SelectedIndex);
            else N::SetVehicleWindowTint(g_CurrentVeh, g_SelectedIndex - 6);
        }
    }
    // Handle Selection / Purchase
    if (acceptPress && totalRows > 0) {
        if (g_MenuScreen == MENU_MAIN) {
            int idx = 0;
            if (g_UpgradeOptionIdx != -1) {
                if (g_SelectedIndex == idx++) {
                    PerformBennyConversion(g_BennyConversions[g_UpgradeOptionIdx]);
                    RenderBennysUI(subtitle, rows);
                    return;
                }
            }
            if (g_SelectedIndex == idx++) {
                g_SavedModVal = N::GetVehicleMod(g_CurrentVeh, 38);
                SetShopCamera(0);
                g_MenuScreen = MENU_HYDRAULICS;
                g_SelectedIndex = 0; g_ScrollOffset = 0;
                N::PlaySoundFrontend(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
            }
            else if (g_SelectedIndex < idx + (int)g_AvailableCats.size()) {
                g_ActiveCatIdx = g_SelectedIndex - idx;
                const auto& cat = g_AvailableCats[g_ActiveCatIdx];
                g_SavedModVal = N::GetVehicleMod(g_CurrentVeh, cat.modSlot);
                g_SavedTurbo = N::IsToggleModOn(g_CurrentVeh, 18) != 0;
                SetShopCamera(cat.camMode);
                g_MenuScreen = MENU_MOD_LIST;
                g_SelectedIndex = 0; g_ScrollOffset = 0;
                N::PlaySoundFrontend(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
            }
            else {
                int extraIdx = g_SelectedIndex - (idx + (int)g_AvailableCats.size());
                if (extraIdx == 0) {
                    N::GetVehicleColours(g_CurrentVeh, &g_SavedPrimCol, &g_SavedSecCol);
                    N::GetVehicleExtraColours(g_CurrentVeh, &g_SavedPearlCol, &g_SavedWheelCol);
                    SetShopCamera(0);
                    g_MenuScreen = MENU_RESPRAY;
                } else if (extraIdx == 1) {
                    g_SavedWheelType = N::GetVehicleWheelType(g_CurrentVeh);
                    g_SavedWheelIdx = N::GetVehicleMod(g_CurrentVeh, 23);
                    N::GetVehicleExtraColours(g_CurrentVeh, &g_SavedPearlCol, &g_SavedWheelCol);
                    SetShopCamera(4);
                    g_MenuScreen = MENU_WHEEL_CATS;
                } else if (extraIdx == 2) {
                    SetShopCamera(1);
                    g_MenuScreen = MENU_LIGHTS_NEON;
                } else if (extraIdx == 3) {
                    g_SavedPlateIdx = N::GetVehicleNumberPlateTextIndex(g_CurrentVeh);
                    g_SavedTint = N::GetVehicleWindowTint(g_CurrentVeh);
                    SetShopCamera(2);
                    g_MenuScreen = MENU_PLATES_TINT;
                } else if (extraIdx == 4) {
                    SetShopCamera(0);
                    g_MenuScreen = MENU_DOORS;
                } else {
                    ExitBennysShop();
                    return;
                }
                g_SelectedIndex = 0; g_ScrollOffset = 0;
                N::PlaySoundFrontend(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
            }
        }
        else if (g_MenuScreen == MENU_HYDRAULICS) {
            int nativeCount = N::GetNumVehicleMods(g_CurrentVeh, 38);
            if (nativeCount > 0) {
                int modVal = g_SelectedIndex - 1;
                int cost = (modVal == -1) ? 0 : (45000 + modVal * 15000);
                if (TrySpendCash(cost)) {
                    g_SavedModVal = modVal;
                    N::SetVehicleMod(g_CurrentVeh, 38, modVal, FALSE);
                }
            } else {
                int cost = (g_SelectedIndex == 0) ? 0 : (g_SelectedIndex == 1 ? 45000 : 75000);
                if (TrySpendCash(cost)) {
                    g_UniversalHydraulics[g_CurrentVeh] = g_SelectedIndex;
                    if (g_SelectedIndex > 0) {
                        N::ShowNotification("~y~Hydraulics Installed!~s~ Press ~b~X~s~ to hop, or ~b~Left Shift + WASD~s~ to tilt.");
                    }
                }
            }
        }
        else if (g_MenuScreen == MENU_MOD_LIST) {
            const auto& cat = g_AvailableCats[g_ActiveCatIdx];
            if (cat.modSlot == 18) {
                int cost = (g_SelectedIndex == 1 && !g_SavedTurbo) ? cat.basePrice : 0;
                if (TrySpendCash(cost)) {
                    g_SavedTurbo = (g_SelectedIndex == 1);
                    N::ToggleVehicleMod(g_CurrentVeh, 18, g_SavedTurbo);
                }
            } else {
                int modVal = g_SelectedIndex - 1;
                int cost = (modVal == -1 || modVal == g_SavedModVal) ? 0 : (cat.basePrice + (modVal * 2500));
                if (TrySpendCash(cost)) {
                    g_SavedModVal = modVal;
                    N::SetVehicleMod(g_CurrentVeh, cat.modSlot, modVal, FALSE);
                }
            }
        }
        else if (g_MenuScreen == MENU_RESPRAY) {
            int n = (int)g_Colors.size();
            if (g_SelectedIndex < n && TrySpendCash(1500)) {
                g_SavedPrimCol = g_Colors[g_SelectedIndex].id;
                N::SetVehicleColours(g_CurrentVeh, g_SavedPrimCol, g_SavedSecCol);
            } else if (g_SelectedIndex < n * 2 && TrySpendCash(1200)) {
                g_SavedSecCol = g_Colors[g_SelectedIndex - n].id;
                N::SetVehicleColours(g_CurrentVeh, g_SavedPrimCol, g_SavedSecCol);
            } else if (g_SelectedIndex >= n * 2 && TrySpendCash(2000)) {
                g_SavedPearlCol = g_Colors[g_SelectedIndex - n * 2].id;
                N::SetVehicleExtraColours(g_CurrentVeh, g_SavedPearlCol, g_SavedWheelCol);
            }
        }
        else if (g_MenuScreen == MENU_WHEEL_CATS) {
            int wtCount = (int)g_WheelTypes.size();
            if (g_SelectedIndex < wtCount) {
                g_SelectedWheelType = g_WheelTypes[g_SelectedIndex].typeId;
                g_MenuScreen = MENU_WHEEL_LIST;
                g_SelectedIndex = 0; g_ScrollOffset = 0;
                N::PlaySoundFrontend(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
            } else {
                int colIdx = g_SelectedIndex - wtCount;
                if (TrySpendCash(1000)) {
                    g_SavedWheelCol = g_Colors[colIdx].id;
                    N::SetVehicleExtraColours(g_CurrentVeh, g_SavedPearlCol, g_SavedWheelCol);
                }
            }
        }
        else if (g_MenuScreen == MENU_WHEEL_LIST) {
            int wVal = g_SelectedIndex - 1;
            int cost = (wVal == -1 || wVal == g_SavedWheelIdx) ? 0 : (6500 + (wVal * 300));
            if (TrySpendCash(cost)) {
                g_SavedWheelType = g_SelectedWheelType;
                g_SavedWheelIdx = wVal;
                N::SetVehicleWheelType(g_CurrentVeh, g_SelectedWheelType);
                N::SetVehicleMod(g_CurrentVeh, 23, wVal, TRUE);
                if (N::IsThisModelABike(N::GetEntityModel(g_CurrentVeh))) {
                    N::SetVehicleMod(g_CurrentVeh, 24, wVal, TRUE);
                }
            }
        }
        else if (g_MenuScreen == MENU_LIGHTS_NEON) {
            if (g_SelectedIndex == 0) {
                bool cur = N::IsToggleModOn(g_CurrentVeh, 22) != 0;
                if (TrySpendCash(cur ? 0 : 3500)) N::ToggleVehicleMod(g_CurrentVeh, 22, !cur);
            } else if (g_SelectedIndex == 1) {
                bool cur = N::IsVehicleNeonLightEnabled(g_CurrentVeh, 0) != 0;
                if (TrySpendCash(cur ? 0 : 8500)) {
                    for (int side = 0; side < 4; ++side) N::SetVehicleNeonLightEnabled(g_CurrentVeh, side, !cur);
                }
            } else {
                const auto& nc = g_NeonColors[g_SelectedIndex - 2];
                if (TrySpendCash(2500)) {
                    for (int side = 0; side < 4; ++side) N::SetVehicleNeonLightEnabled(g_CurrentVeh, side, TRUE);
                    N::SetVehicleNeonLightsColour(g_CurrentVeh, nc.r, nc.g, nc.b);
                }
            }
        }
        else if (g_MenuScreen == MENU_PLATES_TINT) {
            if (g_SelectedIndex < 6 && TrySpendCash(800)) {
                g_SavedPlateIdx = g_SelectedIndex;
                N::SetVehicleNumberPlateTextIndex(g_CurrentVeh, g_SavedPlateIdx);
            } else if (g_SelectedIndex >= 6 && TrySpendCash(1500)) {
                g_SavedTint = g_SelectedIndex - 6;
                N::SetVehicleWindowTint(g_CurrentVeh, g_SavedTint);
            }
        }
        else if (g_MenuScreen == MENU_DOORS) {
            if (g_SelectedIndex == 6) N::SetVehicleDoorsShut(g_CurrentVeh, FALSE);
            else if (N::GetVehicleDoorAngleRatio(g_CurrentVeh, g_SelectedIndex) > 0.1f) N::SetVehicleDoorsShut(g_CurrentVeh, FALSE);
            else N::SetVehicleDoorOpen(g_CurrentVeh, g_SelectedIndex, FALSE, FALSE);
            N::PlaySoundFrontend(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
        }
    }
    // Handle Back / Revert Preview
    if (backPress) {
        N::PlaySoundFrontend(-1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
        if (g_MenuScreen == MENU_MAIN) {
            ExitBennysShop();
            return;
        }
        if (g_MenuScreen == MENU_MOD_LIST) {
            const auto& cat = g_AvailableCats[g_ActiveCatIdx];
            if (cat.modSlot == 18) N::ToggleVehicleMod(g_CurrentVeh, 18, g_SavedTurbo);
            else N::SetVehicleMod(g_CurrentVeh, cat.modSlot, g_SavedModVal, FALSE);
        }
        else if (g_MenuScreen == MENU_RESPRAY) {
            N::SetVehicleColours(g_CurrentVeh, g_SavedPrimCol, g_SavedSecCol);
            N::SetVehicleExtraColours(g_CurrentVeh, g_SavedPearlCol, g_SavedWheelCol);
        }
        else if (g_MenuScreen == MENU_WHEEL_LIST) {
            N::SetVehicleWheelType(g_CurrentVeh, g_SavedWheelType);
            N::SetVehicleMod(g_CurrentVeh, 23, g_SavedWheelIdx, FALSE);
            g_MenuScreen = MENU_WHEEL_CATS;
            g_SelectedIndex = 0; g_ScrollOffset = 0;
            RenderBennysUI(subtitle, rows);
            return;
        }
        else if (g_MenuScreen == MENU_PLATES_TINT) {
            N::SetVehicleNumberPlateTextIndex(g_CurrentVeh, g_SavedPlateIdx);
            N::SetVehicleWindowTint(g_CurrentVeh, g_SavedTint);
        }
        SetShopCamera(0);
        g_MenuScreen = MENU_MAIN;
        g_SelectedIndex = 0; g_ScrollOffset = 0;
    }
    RenderBennysUI(subtitle, rows);
}
// ============================================================================
// ENTRY POINT
// ============================================================================
void ScriptMain() {
    while (true) {
        EnsureBennysInteriorLoaded();
        Ped ped = N::PlayerPedId();
        if (N::DoesEntityExist(ped)) {
            Vector3 pPos = N::GetEntityCoords(ped, TRUE);
            float dx = pPos.x - ENTRANCE_X;
            float dy = pPos.y - ENTRANCE_Y;
            float dz = pPos.z - ENTRANCE_Z;
            float dist = sqrtf(dx * dx + dy * dy + dz * dz);
            UpdateGarageDoor(dist);
            ProcessUniversalHydraulics(ped);
            if (g_InShop) {
                ProcessShopMenu();
            } else if (N::IsPedInAnyVehicle(ped, FALSE)) {
                Vehicle veh = N::GetVehiclePedIsIn(ped, FALSE);
                if (N::GetPedInVehicleSeat(veh, -1) == ped && dist < 5.5f) {
                    N::DisplayHelpTextThisFrame("Press ~INPUT_CONTEXT~ to enter ~y~Benny's Original Motor Works~s~.", TRUE);
                    if (N::IsDisabledControlJustPressed(0, 51) || (GetAsyncKeyState('E') & 0x8000)) {
                        EnterBennysShop(veh);
                    }
                }
            }
        }
        WAIT(0);
    }
}
BOOL APIENTRY DllMain(HMODULE hInstance, DWORD reason, LPVOID lpReserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        scriptRegister(hInstance, ScriptMain);
        break;
    case DLL_PROCESS_DETACH:
        if (g_BennyBlip != 0) N::RemoveBlip(&g_BennyBlip);
        scriptUnregister(hInstance);
        break;
    }
    return TRUE;
}
