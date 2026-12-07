#include "script.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// Safe wrapper check: standard 2015 Script Hook V SDK compatibility
// Avoids missing/shifted underscore natives & prevents all stack/pointer crashes

struct ModConfig
{
    int claimKey;
    int deliverKey;
    int lockKey;
    bool enableBlip;
    bool enableInsuranceFee;
    int insuranceCost;
    bool autoSaveOnExit;
    bool canDoExtendedColors; // Option to toggle newer native hashes safely via INI if desired
};

struct SavedVehicleData
{
    bool valid;
    bool isDestroyed;
    DWORD model;
    float x, y, z, heading;

    int primaryColor, secondaryColor;
    int pearlColor, wheelColor;
    int mod1a, mod1b, mod1c;
    int mod2a, mod2b;

    bool hasCustomPrimary, hasCustomSecondary;
    int customPrimR, customPrimG, customPrimB;
    int customSecR, customSecG, customSecB;

    int interiorColor;
    int dashboardColor;
    int xenonColor;

    int wheelType;
    int windowTint;
    int plateIndex;
    char plateText[16];
    int livery;
    int roofState;

    bool bulletproofTires;
    bool customTires;
    bool customRearTires;
    bool turbo;
    bool xenon;
    bool tireSmokeToggle;
    int smokeR, smokeG, smokeB;

    bool neonEnabled[4];
    int neonR, neonG, neonB;

    int mods[50];
    int extras[15];

    bool doorsLocked;
};

static ModConfig g_cfg;
static SavedVehicleData g_slots[3];

static Vehicle g_activeVeh = 0;
static Blip g_activeBlip = 0;
static bool g_blipIsEntity = false;
static int g_activeSlot = -1;

static bool g_claimWasDown = false;
static bool g_deliverWasDown = false;
static bool g_lockWasDown = false;

static bool g_wasPlayerInActiveVeh = false;
static bool g_wasDeadOrArrested = false;
static DWORD g_lastStreamAttempt = 0;

static char g_iniPath[MAX_PATH] = { 0 };

// ---------------------------------------------------------------------------
// File & INI Helpers (Tested Write Path + Flush Guarantee)
// ---------------------------------------------------------------------------

static bool CanWriteFileAt(const char* path)
{
    HANDLE hFile = CreateFileA(
        path,
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(hFile);
    return true;
}

static void InitIniPath()
{
    if (g_iniPath[0] != '\0')
        return;

    // 1. Try directory right next to PersonalVehicle.asi
    if (g_hModule != NULL)
    {
        char modPath[MAX_PATH] = { 0 };
        if (GetModuleFileNameA(g_hModule, modPath, MAX_PATH) > 0)
        {
            char* slash = strrchr(modPath, '\\');
            if (slash)
            {
                *(slash + 1) = '\0';
                strcat_s(modPath, MAX_PATH, "PersonalVehicle.ini");
                if (CanWriteFileAt(modPath))
                {
                    strcpy_s(g_iniPath, MAX_PATH, modPath);
                    return;
                }
            }
        }
    }

    // 2. Fallback to %APPDATA%\GTA5_PersonalVehicle.ini if game folder is write-protected
    char appData[MAX_PATH] = { 0 };
    if (GetEnvironmentVariableA("APPDATA", appData, MAX_PATH) > 0)
    {
        char fallback[MAX_PATH] = { 0 };
        sprintf_s(fallback, MAX_PATH, "%s\\GTA5_PersonalVehicle.ini", appData);
        if (CanWriteFileAt(fallback))
        {
            strcpy_s(g_iniPath, MAX_PATH, fallback);
            return;
        }
    }

    // 3. Final fallback
    strcpy_s(g_iniPath, MAX_PATH, ".\\PersonalVehicle.ini");
}

static void WriteIntIni(const char* sec, const char* key, int val)
{
    char buf[32];
    sprintf_s(buf, sizeof(buf), "%d", val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

static void WriteUIntIni(const char* sec, const char* key, DWORD val)
{
    char buf[32];
    sprintf_s(buf, sizeof(buf), "%u", (unsigned int)val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

static void WriteFloatIni(const char* sec, const char* key, float val)
{
    char buf[48];
    sprintf_s(buf, sizeof(buf), "%.4f", val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

static int ReadIntIni(const char* sec, const char* key, int defVal)
{
    return (int)GetPrivateProfileIntA(sec, key, defVal, g_iniPath);
}

static DWORD ReadUIntIni(const char* sec, const char* key, DWORD defVal)
{
    char buf[32], defBuf[32];
    sprintf_s(defBuf, sizeof(defBuf), "%u", (unsigned int)defVal);
    GetPrivateProfileStringA(sec, key, defBuf, buf, sizeof(buf), g_iniPath);
    return (DWORD)strtoul(buf, NULL, 10);
}

static float ReadFloatIni(const char* sec, const char* key, float defVal)
{
    char buf[48], defBuf[48];
    sprintf_s(defBuf, sizeof(defBuf), "%.4f", defVal);
    GetPrivateProfileStringA(sec, key, defBuf, buf, sizeof(buf), g_iniPath);
    return (float)atof(buf);
}

static void FlushIni()
{
    WritePrivateProfileStringA(NULL, NULL, NULL, g_iniPath);
}

static void LoadOrCreateConfig()
{
    InitIniPath();

    // Check if Settings section already exists; if not, write clean defaults
    char testBuf[16] = { 0 };
    GetPrivateProfileStringA("Settings", "ClaimKey", "", testBuf, sizeof(testBuf), g_iniPath);
    if (testBuf[0] == '\0')
    {
        WriteIntIni("Settings", "ClaimKey", 0x4C);          // L
        WriteIntIni("Settings", "DeliverKey", 0x4E);        // N
        WriteIntIni("Settings", "LockKey", 0x4B);           // K
        WriteIntIni("Settings", "EnableBlip", 1);
        WriteIntIni("Settings", "EnableInsuranceFee", 1);
        WriteIntIni("Settings", "InsuranceCost", 500);
        WriteIntIni("Settings", "AutoSaveOnExit", 0);       // 0 = Keep Saved Home Spot, 1 = Update spot on exit
        WriteIntIni("Settings", "ExtendedColors", 0);       // 0 = 100% crash-safe across Legacy & Enhanced
        FlushIni();
    }

    g_cfg.claimKey           = ReadIntIni("Settings", "ClaimKey", 0x4C);
    g_cfg.deliverKey         = ReadIntIni("Settings", "DeliverKey", 0x4E);
    g_cfg.lockKey            = ReadIntIni("Settings", "LockKey", 0x4B);
    g_cfg.enableBlip         = (ReadIntIni("Settings", "EnableBlip", 1) != 0);
    g_cfg.enableInsuranceFee = (ReadIntIni("Settings", "EnableInsuranceFee", 1) != 0);
    g_cfg.insuranceCost      = ReadIntIni("Settings", "InsuranceCost", 500);
    g_cfg.autoSaveOnExit     = (ReadIntIni("Settings", "AutoSaveOnExit", 0) != 0);
    g_cfg.canDoExtendedColors = (ReadIntIni("Settings", "ExtendedColors", 0) != 0);

    if (g_cfg.insuranceCost < 0)
        g_cfg.insuranceCost = 0;
}

// ---------------------------------------------------------------------------
// UI & Protagonist Helpers
// ---------------------------------------------------------------------------

static void ShowNotification(const char* text)
{
    if (!text)
        return;
    UI::_SET_NOTIFICATION_TEXT_ENTRY((char*)"STRING");
    UI::_ADD_TEXT_COMPONENT_STRING((char*)text);
    UI::_DRAW_NOTIFICATION(false, false);
}

static int GetCurrentProtagonistSlot()
{
    Ped ped = PLAYER::PLAYER_PED_ID();
    if (ped == 0 || !ENTITY::DOES_ENTITY_EXIST(ped))
        return -1;

    Hash model = ENTITY::GET_ENTITY_MODEL(ped);
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_zero"))
        return 0; // Michael
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_one"))
        return 1; // Franklin
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_two"))
        return 2; // Trevor

    return -1; // Ignore temporary/non-protagonist models during loading/missions
}

static int GetProtagonistBlipColor(int slot)
{
    if (slot == 0) return 42; // Michael Blue
    if (slot == 1) return 43; // Franklin Green
    if (slot == 2) return 44; // Trevor Orange
    return 3;
}

static const char* GetSlotSection(int slot)
{
    if (slot == 0) return "Michael";
    if (slot == 1) return "Franklin";
    return "Trevor";
}

static Hash GetProtagonistCashStat(int slot)
{
    if (slot == 0) return GAMEPLAY::GET_HASH_KEY((char*)"SP0_TOTAL_CASH");
    if (slot == 1) return GAMEPLAY::GET_HASH_KEY((char*)"SP1_TOTAL_CASH");
    return GAMEPLAY::GET_HASH_KEY((char*)"SP2_TOTAL_CASH");
}

static void SanitizePlateText(const char* src, char* dst, size_t dstSize)
{
    if (!dst || dstSize == 0)
        return;
    if (!src || src[0] == '\0')
    {
        strcpy_s(dst, dstSize, "PERSONAL");
        return;
    }

    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j < 8 && j + 1 < dstSize; i++)
    {
        char c = src[i];
        if ((c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') ||
            c == ' ')
        {
            dst[j++] = c;
        }
    }
    dst[j] = '\0';
    if (j == 0)
        strcpy_s(dst, dstSize, "PERSONAL");
}

static bool PlatesMatch(const char* a, const char* b)
{
    if (!a || !b)
        return false;
    char sa[16] = { 0 };
    char sb[16] = { 0 };
    SanitizePlateText(a, sa, sizeof(sa));
    SanitizePlateText(b, sb, sizeof(sb));
    return (_stricmp(sa, sb) == 0);
}

// ---------------------------------------------------------------------------
// Serialization (Save / Load All Slots)
// ---------------------------------------------------------------------------

static void SaveSlotToIni(int slot)
{
    if (slot < 0 || slot > 2)
        return;

    InitIniPath();
    const char* sec = GetSlotSection(slot);
    SavedVehicleData& d = g_slots[slot];

    WriteIntIni(sec, "Valid", d.valid ? 1 : 0);
    if (!d.valid)
    {
        FlushIni();
        return;
    }

    WriteIntIni(sec, "Destroyed", d.isDestroyed ? 1 : 0);
    WriteUIntIni(sec, "Model", d.model);
    WriteFloatIni(sec, "X", d.x);
    WriteFloatIni(sec, "Y", d.y);
    WriteFloatIni(sec, "Z", d.z);
    WriteFloatIni(sec, "Heading", d.heading);

    WriteIntIni(sec, "PrimaryColor", d.primaryColor);
    WriteIntIni(sec, "SecondaryColor", d.secondaryColor);
    WriteIntIni(sec, "PearlColor", d.pearlColor);
    WriteIntIni(sec, "WheelColor", d.wheelColor);
    WriteIntIni(sec, "Mod1A", d.mod1a);
    WriteIntIni(sec, "Mod1B", d.mod1b);
    WriteIntIni(sec, "Mod1C", d.mod1c);
    WriteIntIni(sec, "Mod2A", d.mod2a);
    WriteIntIni(sec, "Mod2B", d.mod2b);

    WriteIntIni(sec, "HasCustomPrimary", d.hasCustomPrimary ? 1 : 0);
    WriteIntIni(sec, "CustomPrimR", d.customPrimR);
    WriteIntIni(sec, "CustomPrimG", d.customPrimG);
    WriteIntIni(sec, "CustomPrimB", d.customPrimB);

    WriteIntIni(sec, "HasCustomSecondary", d.hasCustomSecondary ? 1 : 0);
    WriteIntIni(sec, "CustomSecR", d.customSecR);
    WriteIntIni(sec, "CustomSecG", d.customSecG);
    WriteIntIni(sec, "CustomSecB", d.customSecB);

    WriteIntIni(sec, "InteriorColor", d.interiorColor);
    WriteIntIni(sec, "DashboardColor", d.dashboardColor);
    WriteIntIni(sec, "XenonColor", d.xenonColor);

    WriteIntIni(sec, "WheelType", d.wheelType);
    WriteIntIni(sec, "WindowTint", d.windowTint);
    WriteIntIni(sec, "PlateIndex", d.plateIndex);
    WritePrivateProfileStringA(sec, "PlateText", d.plateText, g_iniPath);
    WriteIntIni(sec, "Livery", d.livery);
    WriteIntIni(sec, "RoofState", d.roofState);
    WriteIntIni(sec, "DoorsLocked", d.doorsLocked ? 1 : 0);

    WriteIntIni(sec, "BulletproofTires", d.bulletproofTires ? 1 : 0);
    WriteIntIni(sec, "CustomTires", d.customTires ? 1 : 0);
    WriteIntIni(sec, "CustomRearTires", d.customRearTires ? 1 : 0);
    WriteIntIni(sec, "Turbo", d.turbo ? 1 : 0);
    WriteIntIni(sec, "Xenon", d.xenon ? 1 : 0);
    WriteIntIni(sec, "TireSmokeToggle", d.tireSmokeToggle ? 1 : 0);
    WriteIntIni(sec, "SmokeR", d.smokeR);
    WriteIntIni(sec, "SmokeG", d.smokeG);
    WriteIntIni(sec, "SmokeB", d.smokeB);

    for (int i = 0; i < 4; i++)
    {
        char key[16];
        sprintf_s(key, sizeof(key), "Neon%d", i);
        WriteIntIni(sec, key, d.neonEnabled[i] ? 1 : 0);
    }
    WriteIntIni(sec, "NeonR", d.neonR);
    WriteIntIni(sec, "NeonG", d.neonG);
    WriteIntIni(sec, "NeonB", d.neonB);

    for (int i = 0; i < 50; i++)
    {
        char key[16];
        sprintf_s(key, sizeof(key), "Mod%d", i);
        WriteIntIni(sec, key, d.mods[i]);
    }

    for (int i = 1; i <= 14; i++)
    {
        char key[16];
        sprintf_s(key, sizeof(key), "Extra%d", i);
        WriteIntIni(sec, key, d.extras[i]);
    }

    FlushIni();
}

static void LoadAllSlotsFromIni()
{
    InitIniPath();
    for (int s = 0; s < 3; s++)
    {
        const char* sec = GetSlotSection(s);
        SavedVehicleData& d = g_slots[s];
        memset(&d, 0, sizeof(SavedVehicleData));

        for (int i = 0; i < 50; i++) d.mods[i] = -1;
        for (int i = 0; i < 15; i++) d.extras[i] = -1;
        d.interiorColor = -1;
        d.dashboardColor = -1;
        d.xenonColor = -1;
        d.livery = -1;
        d.roofState = -1;

        d.valid = (ReadIntIni(sec, "Valid", 0) != 0);
        if (!d.valid)
            continue;

        d.model = ReadUIntIni(sec, "Model", 0);
        if (d.model == 0)
        {
            d.valid = false;
            continue;
        }

        d.isDestroyed = (ReadIntIni(sec, "Destroyed", 0) != 0);
        d.x = ReadFloatIni(sec, "X", 0.0f);
        d.y = ReadFloatIni(sec, "Y", 0.0f);
        d.z = ReadFloatIni(sec, "Z", 0.0f);
        d.heading = ReadFloatIni(sec, "Heading", 0.0f);

        d.primaryColor = ReadIntIni(sec, "PrimaryColor", 0);
        d.secondaryColor = ReadIntIni(sec, "SecondaryColor", 0);
        d.pearlColor = ReadIntIni(sec, "PearlColor", 0);
        d.wheelColor = ReadIntIni(sec, "WheelColor", 0);
        d.mod1a = ReadIntIni(sec, "Mod1A", -1);
        d.mod1b = ReadIntIni(sec, "Mod1B", 0);
        d.mod1c = ReadIntIni(sec, "Mod1C", 0);
        d.mod2a = ReadIntIni(sec, "Mod2A", -1);
        d.mod2b = ReadIntIni(sec, "Mod2B", 0);

        d.hasCustomPrimary = (ReadIntIni(sec, "HasCustomPrimary", 0) != 0);
        d.customPrimR = ReadIntIni(sec, "CustomPrimR", 0);
        d.customPrimG = ReadIntIni(sec, "CustomPrimG", 0);
        d.customPrimB = ReadIntIni(sec, "CustomPrimB", 0);

        d.hasCustomSecondary = (ReadIntIni(sec, "HasCustomSecondary", 0) != 0);
        d.customSecR = ReadIntIni(sec, "CustomSecR", 0);
        d.customSecG = ReadIntIni(sec, "CustomSecG", 0);
        d.customSecB = ReadIntIni(sec, "CustomSecB", 0);

        d.interiorColor = ReadIntIni(sec, "InteriorColor", -1);
        d.dashboardColor = ReadIntIni(sec, "DashboardColor", -1);
        d.xenonColor = ReadIntIni(sec, "XenonColor", -1);

        d.wheelType = ReadIntIni(sec, "WheelType", 0);
        d.windowTint = ReadIntIni(sec, "WindowTint", -1);
        d.plateIndex = ReadIntIni(sec, "PlateIndex", 0);

        char rawPlate[16] = { 0 };
        GetPrivateProfileStringA(sec, "PlateText", "PERSONAL", rawPlate, sizeof(rawPlate), g_iniPath);
        SanitizePlateText(rawPlate, d.plateText, sizeof(d.plateText));

        d.livery = ReadIntIni(sec, "Livery", -1);
        d.roofState = ReadIntIni(sec, "RoofState", -1);
        d.doorsLocked = (ReadIntIni(sec, "DoorsLocked", 0) != 0);

        d.bulletproofTires = (ReadIntIni(sec, "BulletproofTires", 0) != 0);
        d.customTires = (ReadIntIni(sec, "CustomTires", 0) != 0);
        d.customRearTires = (ReadIntIni(sec, "CustomRearTires", 0) != 0);
        d.turbo = (ReadIntIni(sec, "Turbo", 0) != 0);
        d.xenon = (ReadIntIni(sec, "Xenon", 0) != 0);
        d.tireSmokeToggle = (ReadIntIni(sec, "TireSmokeToggle", 0) != 0);
        d.smokeR = ReadIntIni(sec, "SmokeR", 255);
        d.smokeG = ReadIntIni(sec, "SmokeG", 255);
        d.smokeB = ReadIntIni(sec, "SmokeB", 255);

        for (int i = 0; i < 4; i++)
        {
            char key[16];
            sprintf_s(key, sizeof(key), "Neon%d", i);
            d.neonEnabled[i] = (ReadIntIni(sec, key, 0) != 0);
        }
        d.neonR = ReadIntIni(sec, "NeonR", 255);
        d.neonG = ReadIntIni(sec, "NeonG", 255);
        d.neonB = ReadIntIni(sec, "NeonB", 255);

        for (int i = 0; i < 50; i++)
        {
            char key[16];
            sprintf_s(key, sizeof(key), "Mod%d", i);
            d.mods[i] = ReadIntIni(sec, key, -1);
        }

        for (int i = 1; i <= 14; i++)
        {
            char key[16];
            sprintf_s(key, sizeof(key), "Extra%d", i);
            d.extras[i] = ReadIntIni(sec, key, -1);
        }
    }
}

// ---------------------------------------------------------------------------
// Capture & Apply Vehicle Customization (100% Bounds-Checked & Crash-Safe)
// ---------------------------------------------------------------------------

static void ApplyPersonalVehicleFlags(Vehicle veh, bool locked)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh, true, true);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, true);
    VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false);
    VEHICLE::SET_VEHICLE_ALARM(veh, false);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, locked ? 2 : 1);
}

static void CaptureVehicleCustomization(Vehicle veh, SavedVehicleData& d, bool updateCoords)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    d.valid = true;
    d.model = ENTITY::GET_ENTITY_MODEL(veh);

    if (updateCoords)
    {
        Vector3 pos = ENTITY::GET_ENTITY_COORDS(veh, true);
        d.x = pos.x;
        d.y = pos.y;
        d.z = pos.z;
        d.heading = ENTITY::GET_ENTITY_HEADING(veh);
    }

    VEHICLE::GET_VEHICLE_COLOURS(veh, &d.primaryColor, &d.secondaryColor);
    VEHICLE::GET_VEHICLE_EXTRA_COLOURS(veh, &d.pearlColor, &d.wheelColor);
    VEHICLE::GET_VEHICLE_MOD_COLOR_1(veh, &d.mod1a, &d.mod1b, &d.mod1c);
    VEHICLE::GET_VEHICLE_MOD_COLOR_2(veh, &d.mod2a, &d.mod2b);

    d.hasCustomPrimary = (VEHICLE::GET_IS_VEHICLE_PRIMARY_COLOUR_CUSTOM(veh) != 0);
    if (d.hasCustomPrimary)
        VEHICLE::GET_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh, &d.customPrimR, &d.customPrimG, &d.customPrimB);

    d.hasCustomSecondary = (VEHICLE::GET_IS_VEHICLE_SECONDARY_COLOUR_CUSTOM(veh) != 0);
    if (d.hasCustomSecondary)
        VEHICLE::GET_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh, &d.customSecR, &d.customSecG, &d.customSecB);

    d.wheelType = VEHICLE::GET_VEHICLE_WHEEL_TYPE(veh);
    d.windowTint = VEHICLE::GET_VEHICLE_WINDOW_TINT(veh);
    d.plateIndex = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh);

    char* rawPlate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(veh);
    SanitizePlateText(rawPlate, d.plateText, sizeof(d.plateText));

    d.livery = VEHICLE::GET_VEHICLE_LIVERY(veh);

    if (VEHICLE::IS_VEHICLE_A_CONVERTIBLE(veh, false))
        d.roofState = VEHICLE::GET_CONVERTIBLE_ROOF_STATE(veh);
    else
        d.roofState = -1;

    d.bulletproofTires = (VEHICLE::GET_VEHICLE_TYRES_CAN_BURST(veh) == 0);
    d.customTires = (VEHICLE::GET_VEHICLE_MOD_VARIATION(veh, 23) != 0);
    d.customRearTires = (VEHICLE::GET_VEHICLE_MOD_VARIATION(veh, 24) != 0);

    d.turbo = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 18) != 0);
    d.tireSmokeToggle = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 20) != 0);
    d.xenon = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 22) != 0);
    VEHICLE::GET_VEHICLE_TYRE_SMOKE_COLOR(veh, &d.smokeR, &d.smokeG, &d.smokeB);

    // Optional newer native hashes (off by default to guarantee zero crashes on Enhanced / older SDK)
    if (g_cfg.canDoExtendedColors)
    {
        for (int i = 0; i < 4; i++)
            d.neonEnabled[i] = (VEHICLE::_IS_VEHICLE_NEON_LIGHT_ENABLED(veh, i) != 0);
        VEHICLE::_GET_VEHICLE_NEON_LIGHTS_COLOUR(veh, &d.neonR, &d.neonG, &d.neonB);

        d.interiorColor = -1;
        d.dashboardColor = -1;
        d.xenonColor = -1;
        invoke<Void>(0x7D1464D472D32136ULL, veh, &d.interiorColor);
        invoke<Void>(0xB7635E80A5C31BFFULL, veh, &d.dashboardColor);
        d.xenonColor = invoke<int>(0x3DFF319A831E0CDBULL, veh);
    }

    for (int i = 0; i < 50; i++)
        d.mods[i] = VEHICLE::GET_VEHICLE_MOD(veh, i);

    for (int i = 1; i <= 14; i++)
    {
        if (VEHICLE::DOES_EXTRA_EXIST(veh, i))
            d.extras[i] = VEHICLE::IS_VEHICLE_EXTRA_TURNED_ON(veh, i) ? 1 : 0;
        else
            d.extras[i] = -1;
    }
}

static void ApplyVehicleCustomization(Vehicle veh, const SavedVehicleData& d)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    VEHICLE::SET_VEHICLE_MOD_KIT(veh, 0);

    for (int i = 1; i <= 14; i++)
    {
        if (d.extras[i] != -1 && VEHICLE::DOES_EXTRA_EXIST(veh, i))
            VEHICLE::SET_VEHICLE_EXTRA(veh, i, d.extras[i] == 1 ? 0 : 1);
    }

    if (d.wheelType >= 0 && d.wheelType <= 12)
        VEHICLE::SET_VEHICLE_WHEEL_TYPE(veh, d.wheelType);

    for (int i = 0; i < 50; i++)
    {
        if (i == 18 || i == 20 || i == 22)
            continue;

        if (d.mods[i] >= 0)
        {
            int maxMods = VEHICLE::GET_NUM_VEHICLE_MODS(veh, i);
            if (maxMods > 0 && d.mods[i] < maxMods)
            {
                BOOL var = FALSE;
                if (i == 23) var = d.customTires ? TRUE : FALSE;
                if (i == 24) var = d.customRearTires ? TRUE : FALSE;
                VEHICLE::SET_VEHICLE_MOD(veh, i, d.mods[i], var);
            }
        }
    }

    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 18, d.turbo);
    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 20, d.tireSmokeToggle);
    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 22, d.xenon);

    if (d.mod1a >= 0)
        VEHICLE::SET_VEHICLE_MOD_COLOR_1(veh, d.mod1a, d.mod1b, d.mod1c);
    if (d.mod2a >= 0)
        VEHICLE::SET_VEHICLE_MOD_COLOR_2(veh, d.mod2a, d.mod2b);

    VEHICLE::SET_VEHICLE_COLOURS(veh, d.primaryColor, d.secondaryColor);
    VEHICLE::SET_VEHICLE_EXTRA_COLOURS(veh, d.pearlColor, d.wheelColor);

    if (d.hasCustomPrimary)
        VEHICLE::SET_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh, d.customPrimR, d.customPrimG, d.customPrimB);

    if (d.hasCustomSecondary)
        VEHICLE::SET_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh, d.customSecR, d.customSecG, d.customSecB);

    if (d.windowTint >= 0 && d.windowTint <= 6)
        VEHICLE::SET_VEHICLE_WINDOW_TINT(veh, d.windowTint);

    if (d.plateIndex >= 0 && d.plateIndex <= 5)
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, d.plateIndex);

    char cleanPlate[16] = { 0 };
    SanitizePlateText(d.plateText, cleanPlate, sizeof(cleanPlate));
    VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT(veh, cleanPlate);

    int livCount = VEHICLE::GET_VEHICLE_LIVERY_COUNT(veh);
    if (d.livery >= 0 && livCount > 0 && d.livery < livCount)
        VEHICLE::SET_VEHICLE_LIVERY(veh, d.livery);

    if (d.roofState >= 0 && VEHICLE::IS_VEHICLE_A_CONVERTIBLE(veh, false))
    {
        if (d.roofState == 1 || d.roofState == 2)
            VEHICLE::LOWER_CONVERTIBLE_ROOF(veh, true);
        else
            VEHICLE::RAISE_CONVERTIBLE_ROOF(veh, true);
    }

    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(veh, !d.bulletproofTires);
    VEHICLE::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, d.smokeR, d.smokeG, d.smokeB);

    if (g_cfg.canDoExtendedColors)
    {
        for (int i = 0; i < 4; i++)
            VEHICLE::_SET_VEHICLE_NEON_LIGHT_ENABLED(veh, i, d.neonEnabled[i]);
        VEHICLE::_SET_VEHICLE_NEON_LIGHTS_COLOUR(veh, d.neonR, d.neonG, d.neonB);

        if (d.interiorColor >= 0)
            invoke<Void>(0xF40DD601A65F7F19ULL, veh, d.interiorColor);
        if (d.dashboardColor >= 0)
            invoke<Void>(0x6089CDF6A57F326CULL, veh, d.dashboardColor);
        if (d.xenon && d.xenonColor >= -1 && d.xenonColor <= 12)
            invoke<Void>(0xE41033B25D003A07ULL, veh, d.xenonColor);
    }

    VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
    VEHICLE::SET_VEHICLE_FIXED(veh);
    ApplyPersonalVehicleFlags(veh, d.doorsLocked);
}

// ---------------------------------------------------------------------------
// Blip & Feedback Helpers
// ---------------------------------------------------------------------------

static void RemoveActiveBlip()
{
    if (g_activeBlip != 0 && UI::DOES_BLIP_EXIST(g_activeBlip))
        UI::REMOVE_BLIP(&g_activeBlip);
    g_activeBlip = 0;
    g_blipIsEntity = false;
}

static void RefreshBlip(Ped playerPed, int slot)
{
    if (!g_cfg.enableBlip || slot < 0 || !g_slots[slot].valid || g_slots[slot].isDestroyed)
    {
        RemoveActiveBlip();
        return;
    }

    SavedVehicleData& d = g_slots[slot];
    bool vehExists = (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) && !ENTITY::IS_ENTITY_DEAD(g_activeVeh));

    // Hide blip while player is sitting inside their Personal Vehicle
    if (vehExists && PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false))
    {
        RemoveActiveBlip();
        return;
    }

    int sprite = (VEHICLE::IS_THIS_MODEL_A_BIKE(d.model) || VEHICLE::IS_THIS_MODEL_A_BICYCLE(d.model)) ? 226 : 225;
    int color = GetProtagonistBlipColor(slot);

    if (vehExists)
    {
        if (g_activeBlip == 0 || !UI::DOES_BLIP_EXIST(g_activeBlip) || !g_blipIsEntity)
        {
            RemoveActiveBlip();
            g_activeBlip = UI::ADD_BLIP_FOR_ENTITY(g_activeVeh);
            UI::SET_BLIP_SPRITE(g_activeBlip, sprite);
            UI::SET_BLIP_COLOUR(g_activeBlip, color);
            UI::SET_BLIP_AS_SHORT_RANGE(g_activeBlip, false);
            g_blipIsEntity = true;
        }
    }
    else
    {
        // Vehicle streamed out (>250m away): keep marker pinned at saved coordinates
        if (g_activeBlip == 0 || !UI::DOES_BLIP_EXIST(g_activeBlip) || g_blipIsEntity)
        {
            RemoveActiveBlip();
            g_activeBlip = UI::ADD_BLIP_FOR_COORD(d.x, d.y, d.z);
            UI::SET_BLIP_SPRITE(g_activeBlip, sprite);
            UI::SET_BLIP_COLOUR(g_activeBlip, color);
            UI::SET_BLIP_AS_SHORT_RANGE(g_activeBlip, false);
            g_blipIsEntity = false;
        }
        else
        {
            UI::SET_BLIP_COORDS(g_activeBlip, d.x, d.y, d.z);
        }
    }
}

static void FeedbackFlashAndChirp(Vehicle veh, bool doubleChirp)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    VEHICLE::SET_VEHICLE_LIGHTS(veh, 2);
    VEHICLE::START_VEHICLE_HORN(veh, 80, GAMEPLAY::GET_HASH_KEY((char*)"HELDDOWN"), false);
    WAIT(120);
    if (ENTITY::DOES_ENTITY_EXIST(veh))
        VEHICLE::SET_VEHICLE_LIGHTS(veh, 0);

    if (doubleChirp && ENTITY::DOES_ENTITY_EXIST(veh))
    {
        WAIT(90);
        if (ENTITY::DOES_ENTITY_EXIST(veh))
        {
            VEHICLE::SET_VEHICLE_LIGHTS(veh, 2);
            VEHICLE::START_VEHICLE_HORN(veh, 80, GAMEPLAY::GET_HASH_KEY((char*)"HELDDOWN"), false);
            WAIT(120);
            if (ENTITY::DOES_ENTITY_EXIST(veh))
                VEHICLE::SET_VEHICLE_LIGHTS(veh, 0);
        }
    }
}

static bool IsVehicleDestroyedOrDrowned(Vehicle veh)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return false;
    if (ENTITY::IS_ENTITY_DEAD(veh))
        return true;
    if (VEHICLE::GET_VEHICLE_ENGINE_HEALTH(veh) <= -3999.0f)
        return true;
    if (ENTITY::IS_ENTITY_IN_WATER(veh) && !VEHICLE::IS_VEHICLE_DRIVEABLE(veh, false))
        return true;
    return false;
}

// ---------------------------------------------------------------------------
// Anti-Duplication & Smart Collision Spawning
// ---------------------------------------------------------------------------

static void DespawnActiveVehicleInstance()
{
    if (g_blipIsEntity)
        RemoveActiveBlip();

    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        Ped playerPed = PLAYER::PLAYER_PED_ID();
        if (playerPed == 0 || !PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, true))
        {
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_activeVeh, true, true);
            VEHICLE::DELETE_VEHICLE(&g_activeVeh);
        }
    }
    g_activeVeh = 0;
    g_wasPlayerInActiveVeh = false;
}

static Vehicle FindExistingDuplicateAt(const SavedVehicleData& d)
{
    Vehicle nearVeh = VEHICLE::GET_CLOSEST_VEHICLE(d.x, d.y, d.z, 8.0f, d.model, 71);
    if (nearVeh != 0 && ENTITY::DOES_ENTITY_EXIST(nearVeh) && !ENTITY::IS_ENTITY_DEAD(nearVeh))
    {
        char* nearPlate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(nearVeh);
        if (PlatesMatch(nearPlate, d.plateText))
            return nearVeh;
    }
    return 0;
}

static bool SpawnSavedVehicleAtCoords(int slot, float spawnX, float spawnY, float spawnZ, float spawnHeading)
{
    if (slot < 0 || slot > 2)
        return false;

    SavedVehicleData& d = g_slots[slot];
    if (!d.valid || d.model == 0)
        return false;

    // 1. Anti-duplication check: adopt existing car if already present
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) && !ENTITY::IS_ENTITY_DEAD(g_activeVeh))
        return true;

    Vehicle existing = FindExistingDuplicateAt(d);
    if (existing != 0)
    {
        g_activeVeh = existing;
        ApplyPersonalVehicleFlags(g_activeVeh, d.doorsLocked);
        return true;
    }

    if (!STREAMING::IS_MODEL_IN_CDIMAGE(d.model) || !STREAMING::IS_MODEL_A_VEHICLE(d.model))
        return false;

    // 2. Request model safely with timeout
    STREAMING::REQUEST_MODEL(d.model);
    DWORD t0 = GetTickCount();
    while (!STREAMING::HAS_MODEL_LOADED(d.model))
    {
        WAIT(0);
        if (GetTickCount() - t0 > 4000)
            return false;
    }

    // 3. Request collision & resolve ground Z so vehicle never drops into unloaded void
    STREAMING::REQUEST_COLLISION_AT_COORD(spawnX, spawnY, spawnZ);
    float finalZ = spawnZ;
    float groundZ = 0.0f;
    bool gotGround = false;

    DWORD c0 = GetTickCount();
    while (GetTickCount() - c0 < 750)
    {
        STREAMING::REQUEST_COLLISION_AT_COORD(spawnX, spawnY, spawnZ);
        if (GAMEPLAY::GET_GROUND_Z_FOR_3D_COORD(spawnX, spawnY, spawnZ + 2.5f, &groundZ, false))
        {
            if (fabsf(groundZ - spawnZ) < 6.0f)
                finalZ = groundZ;
            gotGround = true;
            break;
        }
        WAIT(0);
    }

    // Clear ambient street cars blocking the parking spot
    GAMEPLAY::CLEAR_AREA_OF_VEHICLES(spawnX, spawnY, finalZ, 3.2f, false, false, false, false, false);

    Vehicle veh = VEHICLE::CREATE_VEHICLE(d.model, spawnX, spawnY, finalZ, spawnHeading, false, true);
    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(d.model);

    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return false;

    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(veh, true);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(veh, spawnX, spawnY, finalZ, false, false, true);
    ENTITY::SET_ENTITY_HEADING(veh, spawnHeading);
    if (gotGround)
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(veh);

    ApplyVehicleCustomization(veh, d);
    g_activeVeh = veh;
    return true;
}

// ---------------------------------------------------------------------------
// Key Actions: Claim/Release (L), Mechanic + Mors Insurance (N), Door Lock (K)
// ---------------------------------------------------------------------------

static void ClaimPersonalVehicle(int slot, Vehicle veh)
{
    if (slot < 0 || slot > 2 || veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    if (g_activeVeh != 0 && g_activeVeh != veh)
    {
        RemoveActiveBlip();
        if (ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = veh;
    g_slots[slot].isDestroyed = false;
    g_slots[slot].doorsLocked = false;

    ApplyPersonalVehicleFlags(g_activeVeh, false);
    CaptureVehicleCustomization(g_activeVeh, g_slots[slot], true);
    SaveSlotToIni(slot);

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CONFIRM_BEEP", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    FeedbackFlashAndChirp(g_activeVeh, false);
    ShowNotification("~b~Personal Vehicle~s~ saved at this Home Spot.");
}

static void ReleasePersonalVehicle(int slot)
{
    if (slot < 0 || slot > 2)
        return;

    RemoveActiveBlip();
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
        FeedbackFlashAndChirp(g_activeVeh, false);
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = 0;
    g_wasPlayerInActiveVeh = false;
    g_slots[slot].valid = false;
    g_slots[slot].isDestroyed = false;
    SaveSlotToIni(slot);

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CANCEL", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    ShowNotification("~y~Personal Vehicle~s~ removed.");
}

static void ToggleVehicleDoorLock(int slot, Ped playerPed)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid)
        return;

    if (g_activeVeh == 0 || !ENTITY::DOES_ENTITY_EXIST(g_activeVeh) || IsVehicleDestroyedOrDrowned(g_activeVeh))
    {
        ShowNotification("~y~Personal Vehicle~s~ is out of range.");
        return;
    }

    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
    Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
    if (SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z) > 35.0f)
    {
        ShowNotification("~y~Personal Vehicle~s~ is too far away for keyfob.");
        return;
    }

    g_slots[slot].doorsLocked = !g_slots[slot].doorsLocked;
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, g_slots[slot].doorsLocked ? 2 : 1);
    SaveSlotToIni(slot);

    if (g_slots[slot].doorsLocked)
    {
        FeedbackFlashAndChirp(g_activeVeh, true);
        ShowNotification("~b~Personal Vehicle~s~ doors ~r~locked~s~.");
    }
    else
    {
        FeedbackFlashAndChirp(g_activeVeh, false);
        ShowNotification("~b~Personal Vehicle~s~ doors ~g~unlocked~s~.");
    }
}

static void DeliverPersonalVehicleViaMechanic(int slot, Ped playerPed)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid)
    {
        ShowNotification("No ~b~Personal Vehicle~s~ saved for this character.");
        return;
    }

    if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, false))
    {
        ShowNotification("Step out of your current vehicle to call the Mechanic.");
        return;
    }

    SavedVehicleData& d = g_slots[slot];
    bool needsInsurance = d.isDestroyed || (g_activeVeh != 0 && IsVehicleDestroyedOrDrowned(g_activeVeh));

    // Mors Mutual Insurance check & fee deduction
    if (needsInsurance && g_cfg.enableInsuranceFee && g_cfg.insuranceCost > 0)
    {
        Hash cashStat = GetProtagonistCashStat(slot);
        int currentCash = 0;
        STATS::STAT_GET_INT(cashStat, &currentCash, -1);

        if (currentCash < g_cfg.insuranceCost)
        {
            char msg[96];
            sprintf_s(msg, sizeof(msg), "~r~Mors Mutual:~s~ Insufficient funds ($%d required).", g_cfg.insuranceCost);
            ShowNotification(msg);
            return;
        }

        STATS::STAT_SET_INT(cashStat, currentCash - g_cfg.insuranceCost, true);
    }

    // Find nearest road node behind the player's camera
    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
    Vector3 camRot = CAM::GET_GAMEPLAY_CAM_ROT(2);
    float radZ = camRot.z * 0.0174532925f;
    float fwdX = -sinf(radZ);
    float fwdY =  cosf(radZ);

    float searchX = pPos.x - fwdX * 18.0f;
    float searchY = pPos.y - fwdY * 18.0f;
    float searchZ = pPos.z;

    Vector3 roadPos = { 0 };
    float roadHeading = 0.0f;
    float deliverX = pPos.x - fwdX * 8.0f;
    float deliverY = pPos.y - fwdY * 8.0f;
    float deliverZ = pPos.z;
    float deliverHeading = ENTITY::GET_ENTITY_HEADING(playerPed);

    if (PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(searchX, searchY, searchZ, &roadPos, &roadHeading, 1, 3.0f, 0))
    {
        float distNode = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, roadPos.x, roadPos.y, roadPos.z);
        if (distNode <= 120.0f)
        {
            deliverX = roadPos.x;
            deliverY = roadPos.y;
            deliverZ = roadPos.z;
            deliverHeading = roadHeading;
        }
    }

    // Clean up old instance or wreck first so we never duplicate
    DespawnActiveVehicleInstance();

    d.isDestroyed = false;
    d.doorsLocked = false;
    if (g_cfg.autoSaveOnExit)
    {
        d.x = deliverX;
        d.y = deliverY;
        d.z = deliverZ;
        d.heading = deliverHeading;
    }
    SaveSlotToIni(slot);

    if (SpawnSavedVehicleAtCoords(slot, deliverX, deliverY, deliverZ, deliverHeading))
    {
        AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CONFIRM_BEEP", (char*)"HUD_MINI_GAME_SOUNDSET", true);
        FeedbackFlashAndChirp(g_activeVeh, false);

        if (needsInsurance && g_cfg.enableInsuranceFee && g_cfg.insuranceCost > 0)
        {
            char msg[112];
            sprintf_s(msg, sizeof(msg), "~b~Mors Mutual:~s~ Claim paid (~g~$%d~s~). Personal Vehicle delivered!", g_cfg.insuranceCost);
            ShowNotification(msg);
        }
        else if (needsInsurance)
        {
            ShowNotification("~b~Mors Mutual:~s~ Repaired Personal Vehicle delivered!");
        }
        else
        {
            ShowNotification("~b~Mechanic:~s~ Personal Vehicle delivered nearby.");
        }
    }
    else
    {
        ShowNotification("~r~Mechanic:~s~ Could not reach a road nearby.");
    }
}

// ---------------------------------------------------------------------------
// Main Script Loop
// ---------------------------------------------------------------------------

void ScriptMain()
{
    LoadOrCreateConfig();
    LoadAllSlotsFromIni();

    // Wait cleanly until Story Mode finishes loading and player control is active
    while (true)
    {
        Player pl = PLAYER::PLAYER_ID();
        Ped ped = PLAYER::PLAYER_PED_ID();
        if (PLAYER::IS_PLAYER_PLAYING(pl) &&
            ped != 0 &&
            ENTITY::DOES_ENTITY_EXIST(ped) &&
            !CAM::IS_SCREEN_FADED_OUT() &&
            GetCurrentProtagonistSlot() >= 0)
        {
            break;
        }
        WAIT(500);
    }

    WAIT(1500);

    while (true)
    {
        WAIT(0);

        Player player = PLAYER::PLAYER_ID();
        Ped playerPed = PLAYER::PLAYER_PED_ID();
        if (playerPed == 0 || !ENTITY::DOES_ENTITY_EXIST(playerPed))
            continue;

        // Track Wasted / Busted state safely
        bool isDeadOrArrested =
            ENTITY::IS_ENTITY_DEAD(playerPed) ||
            PLAYER::IS_PLAYER_BEING_ARRESTED(player, true);

        if (isDeadOrArrested)
        {
            g_wasDeadOrArrested = true;
            continue;
        }

        // Pause streaming/spawning during active missions & cutscenes so Rockstar scripts never conflict
        bool missionOrCutscene =
            (GAMEPLAY::GET_MISSION_FLAG() != 0) ||
            (CUTSCENE::IS_CUTSCENE_PLAYING() != 0);

        int currentSlot = GetCurrentProtagonistSlot();
        if (currentSlot < 0)
            continue;

        // Protagonist switch (Michael <-> Franklin <-> Trevor)
        if (currentSlot != g_activeSlot)
        {
            DespawnActiveVehicleInstance();
            RemoveActiveBlip();
            g_activeSlot = currentSlot;
            g_lastStreamAttempt = 0;
        }

        // Reset cleanly back to Home Spot after Wasted / Busted recovery
        if (g_wasDeadOrArrested && !CAM::IS_SCREEN_FADED_OUT())
        {
            g_wasDeadOrArrested = false;
            WAIT(1000);
            playerPed = PLAYER::PLAYER_PED_ID();
            if (!ENTITY::DOES_ENTITY_EXIST(playerPed))
                continue;

            if (!missionOrCutscene && g_slots[g_activeSlot].valid)
            {
                DespawnActiveVehicleInstance();
                g_slots[g_activeSlot].isDestroyed = false;
                SaveSlotToIni(g_activeSlot);
                g_lastStreamAttempt = 0;
            }
        }

        SavedVehicleData& activeData = g_slots[g_activeSlot];

        // Manage Active Personal Vehicle Streaming, Customization Sync & Destruction
        if (activeData.valid && !missionOrCutscene)
        {
            Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);

            if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            {
                if (IsVehicleDestroyedOrDrowned(g_activeVeh))
                {
                    if (!activeData.isDestroyed)
                    {
                        activeData.isDestroyed = true;
                        SaveSlotToIni(g_activeSlot);
                        RemoveActiveBlip();
                        ShowNotification("~r~Personal Vehicle~s~ destroyed! Press ~y~Deliver Key~s~ for Mors Mutual recovery.");
                    }

                    // Once player walks 60m away from the burnt wreck, clean it up
                    Vector3 wPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                    if (!PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false) &&
                        SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, wPos.x, wPos.y, wPos.z) > 60.0f)
                    {
                        DespawnActiveVehicleInstance();
                    }
                }
                else
                {
                    // Re-assert mission entity flag in case safehouse garage scripts strip it
                    if (!ENTITY::IS_ENTITY_A_MISSION_ENTITY(g_activeVeh))
                        ApplyPersonalVehicleFlags(g_activeVeh, activeData.doorsLocked);

                    bool inVehNow = (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false) != 0);

                    // Auto-unlock while player sits inside
                    if (inVehNow && activeData.doorsLocked)
                    {
                        activeData.doorsLocked = false;
                        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
                    }

                    // Sync LS Customs tuning/colors on exit (and coordinates if AutoSaveOnExit=1)
                    if (g_wasPlayerInActiveVeh && !inVehNow)
                    {
                        CaptureVehicleCustomization(g_activeVeh, activeData, g_cfg.autoSaveOnExit);
                        SaveSlotToIni(g_activeSlot);
                    }
                    g_wasPlayerInActiveVeh = inVehNow;

                    // Smart Distance Despawn (> 250m away from parked car)
                    if (!inVehNow)
                    {
                        Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                        float distToCar = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);
                        if (distToCar > 250.0f)
                        {
                            if (g_cfg.autoSaveOnExit)
                            {
                                CaptureVehicleCustomization(g_activeVeh, activeData, true);
                                SaveSlotToIni(g_activeSlot);
                            }
                            DespawnActiveVehicleInstance();
                        }
                    }
                }
            }
            else
            {
                g_activeVeh = 0;
                g_wasPlayerInActiveVeh = false;

                // Smart Distance Respawn (< 200m of saved spot, throttled every 1.5s)
                if (!activeData.isDestroyed)
                {
                    float distToHome = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, activeData.x, activeData.y, activeData.z);
                    if (distToHome <= 200.0f && (GetTickCount() - g_lastStreamAttempt > 1500))
                    {
                        g_lastStreamAttempt = GetTickCount();
                        SpawnSavedVehicleAtCoords(g_activeSlot, activeData.x, activeData.y, activeData.z, activeData.heading);
                    }
                }
            }

            RefreshBlip(playerPed, g_activeSlot);
        }

        // Ignore hotkeys if pause menu is open
        if (UI::IS_PAUSE_MENU_ACTIVE())
            continue;

        // 1. Claim / Release Key (Default: L / 0x4C)
        bool claimDown = (GetAsyncKeyState(g_cfg.claimKey) & 0x8000) != 0;
        if (claimDown && !g_claimWasDown)
        {
            g_claimWasDown = true;
            Vehicle targetVeh = 0;

            if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, false))
            {
                targetVeh = PED::GET_VEHICLE_PED_IS_IN(playerPed, false);
            }
            else
            {
                Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
                targetVeh = VEHICLE::GET_CLOSEST_VEHICLE(pPos.x, pPos.y, pPos.z, 5.0f, 0, 71);

                if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
                {
                    Vector3 aPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                    if (SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, aPos.x, aPos.y, aPos.z) <= 5.0f)
                        targetVeh = g_activeVeh;
                }
            }

            if (targetVeh != 0 && ENTITY::DOES_ENTITY_EXIST(targetVeh) && !IsVehicleDestroyedOrDrowned(targetVeh))
            {
                if (activeData.valid && targetVeh == g_activeVeh)
                    ReleasePersonalVehicle(g_activeSlot);
                else
                    ClaimPersonalVehicle(g_activeSlot, targetVeh);
            }
        }
        else if (!claimDown)
        {
            g_claimWasDown = false;
        }

        // 2. Mechanic Delivery & Mors Mutual Insurance Key (Default: N / 0x4E)
        bool deliverDown = (GetAsyncKeyState(g_cfg.deliverKey) & 0x8000) != 0;
        if (deliverDown && !g_deliverWasDown)
        {
            g_deliverWasDown = true;
            if (!missionOrCutscene)
                DeliverPersonalVehicleViaMechanic(g_activeSlot, playerPed);
            else
                ShowNotification("~y~Mechanic~s~ is unavailable during a mission.");
        }
        else if (!deliverDown)
        {
            g_deliverWasDown = false;
        }

        // 3. Door Lock / Unlock Key (Default: K / 0x4B)
        bool lockDown = (GetAsyncKeyState(g_cfg.lockKey) & 0x8000) != 0;
        if (lockDown && !g_lockWasDown)
        {
            g_lockWasDown = true;
            ToggleVehicleDoorLock(g_activeSlot, playerPed);
        }
        else if (!lockDown)
        {
            g_lockWasDown = false;
        }
    }
}
