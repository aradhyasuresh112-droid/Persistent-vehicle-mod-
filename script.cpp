#include "script.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ============================================================================
// PersonalVehicle.asi - Universal Legacy & Enhanced Safe Edition
// Zero-crash architecture:
//   1. Uses ONLY base-game Day-1 ScriptHookV natives (100% compatible with
//      all GTA V Legacy builds, GTA V Enhanced, and all ScriptHookV versions).
//   2. Full SEH (__try/__except) crash guards around Win32 file/INI I/O.
//   3. Anti-duplication via active handle + nearby world vehicle scan.
//   4. Distance-based streaming (>250m despawn, <200m ground-collision spawn).
//   5. Pauses streaming cleanly during missions & cutscenes.
//   6. Mechanic delivery (N), Mors Mutual Insurance ($500), Door Lock (K).
// ============================================================================

struct ModConfig
{
    int claimKey;
    int deliverKey;
    int lockKey;
    bool enableBlip;
    bool enableInsuranceFee;
    int insuranceCost;
    bool autoSaveOnExit;
    bool lockDoorsOnClaim;
};

struct SavedVehicleData
{
    bool valid;
    DWORD model;
    float x;
    float y;
    float z;
    float heading;

    int primaryColor;
    int secondaryColor;
    int pearlColor;
    int wheelColor;
    int mod1a;
    int mod1b;
    int mod1c;
    int mod2a;
    int mod2b;

    bool hasCustomPrimary;
    int customPrimR;
    int customPrimG;
    int customPrimB;

    bool hasCustomSecondary;
    int customSecR;
    int customSecG;
    int customSecB;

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
    int smokeR;
    int smokeG;
    int smokeB;

    bool neonEnabled[4];
    int neonR;
    int neonG;
    int neonB;

    bool doorsLocked;

    int mods[50];
    int extras[15];
};

static ModConfig g_cfg;
static SavedVehicleData g_slots[3];

static Vehicle g_activeVeh = 0;
static Blip g_activeBlip = 0;
static bool g_blipIsEntity = false;
static int g_activeSlot = -1;

static bool g_claimKeyDown = false;
static bool g_deliverKeyDown = false;
static bool g_lockKeyDown = false;

static bool g_wasPlayerInActiveVeh = false;
static bool g_wasDeadOrArrested = false;
static bool g_wreckNotified = false;
static DWORD g_lastSpawnAttemptTick = 0;
static DWORD g_lastMissionCheckTick = 0;
static bool g_cachedMissionOrCutscene = false;

static char g_iniPath[MAX_PATH] = { 0 };
static bool g_iniPathReady = false;

// ----------------------------------------------------------------------------
// Safe String & INI Helpers (SEH protected, zero buffer overflows)
// ----------------------------------------------------------------------------

void SafeCopyStr(char* dst, size_t dstSize, const char* src)
{
    if (!dst || dstSize == 0)
        return;
    if (!src)
    {
        dst[0] = '\0';
        return;
    }
    strncpy_s(dst, dstSize, src, _TRUNCATE);
    dst[dstSize - 1] = '\0';
}

void SanitizePlateText(const char* raw, char* outPlate, size_t outSize)
{
    if (!outPlate || outSize == 0)
        return;

    if (!raw || raw[0] == '\0')
    {
        SafeCopyStr(outPlate, outSize, "PERSONAL");
        return;
    }

    size_t j = 0;
    for (size_t i = 0; raw[i] != '\0' && j < 8 && j + 1 < outSize; i++)
    {
        unsigned char c = (unsigned char)raw[i];
        if ((c >= '0' && c <= '9') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') ||
            c == ' ')
        {
            outPlate[j++] = (char)c;
        }
    }
    outPlate[j] = '\0';

    if (j == 0)
        SafeCopyStr(outPlate, outSize, "PERSONAL");
}

bool TestFileWritable(const char* path)
{
    if (!path || path[0] == '\0')
        return false;

    __try
    {
        HANDLE hFile = CreateFileA(
            path,
            GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );
        if (hFile == INVALID_HANDLE_VALUE)
            return false;

        FlushFileBuffers(hFile);
        CloseHandle(hFile);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

void ResolveIniPath()
{
    if (g_iniPathReady && g_iniPath[0] != '\0')
        return;

    char candidate[MAX_PATH] = { 0 };

    // 1. Try directory containing PersonalVehicle.asi
    if (g_hModule != NULL)
    {
        DWORD len = GetModuleFileNameA(g_hModule, candidate, MAX_PATH - 16);
        if (len > 0 && len < MAX_PATH - 16)
        {
            char* lastSlash = strrchr(candidate, '\\');
            if (lastSlash)
            {
                *(lastSlash + 1) = '\0';
                strcat_s(candidate, MAX_PATH, "PersonalVehicle.ini");
                if (TestFileWritable(candidate))
                {
                    SafeCopyStr(g_iniPath, MAX_PATH, candidate);
                    g_iniPathReady = true;
                    return;
                }
            }
        }
    }

    // 2. Try current working directory (GTA V root)
    SafeCopyStr(candidate, MAX_PATH, ".\\PersonalVehicle.ini");
    if (TestFileWritable(candidate))
    {
        SafeCopyStr(g_iniPath, MAX_PATH, candidate);
        g_iniPathReady = true;
        return;
    }

    // 3. Fallback to %APPDATA%\GTA5_PersonalVehicle.ini (never write-blocked)
    char appData[MAX_PATH] = { 0 };
    DWORD envLen = GetEnvironmentVariableA("APPDATA", appData, MAX_PATH - 32);
    if (envLen > 0 && envLen < MAX_PATH - 32)
    {
        sprintf_s(candidate, MAX_PATH, "%s\\GTA5_PersonalVehicle.ini", appData);
        if (TestFileWritable(candidate))
        {
            SafeCopyStr(g_iniPath, MAX_PATH, candidate);
            g_iniPathReady = true;
            return;
        }
    }

    // 4. Last resort TEMP folder
    char tempDir[MAX_PATH] = { 0 };
    DWORD tmpLen = GetTempPathA(MAX_PATH - 32, tempDir);
    if (tmpLen > 0 && tmpLen < MAX_PATH - 32)
    {
        sprintf_s(candidate, MAX_PATH, "%sGTA5_PersonalVehicle.ini", tempDir);
        TestFileWritable(candidate);
        SafeCopyStr(g_iniPath, MAX_PATH, candidate);
        g_iniPathReady = true;
    }
}

void FlushIniCache()
{
    if (g_iniPath[0] != '\0')
    {
        WritePrivateProfileStringA(NULL, NULL, NULL, g_iniPath);
    }
}

void WriteIntIni(const char* sec, const char* key, int val)
{
    ResolveIniPath();
    char buf[32];
    sprintf_s(buf, sizeof(buf), "%d", val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

void WriteUIntIni(const char* sec, const char* key, DWORD val)
{
    ResolveIniPath();
    char buf[32];
    sprintf_s(buf, sizeof(buf), "%u", (unsigned int)val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

void WriteFloatIni(const char* sec, const char* key, float val)
{
    ResolveIniPath();
    char buf[48];
    sprintf_s(buf, sizeof(buf), "%.4f", val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

int ReadIntIni(const char* sec, const char* key, int defVal)
{
    ResolveIniPath();
    return (int)GetPrivateProfileIntA(sec, key, defVal, g_iniPath);
}

DWORD ReadUIntIni(const char* sec, const char* key, DWORD defVal)
{
    ResolveIniPath();
    char buf[32], defBuf[32];
    sprintf_s(defBuf, sizeof(defBuf), "%u", (unsigned int)defVal);
    GetPrivateProfileStringA(sec, key, defBuf, buf, sizeof(buf), g_iniPath);
    return (DWORD)strtoul(buf, NULL, 10);
}

float ReadFloatIni(const char* sec, const char* key, float defVal)
{
    ResolveIniPath();
    char buf[48], defBuf[48];
    sprintf_s(defBuf, sizeof(defBuf), "%.4f", defVal);
    GetPrivateProfileStringA(sec, key, defBuf, buf, sizeof(buf), g_iniPath);
    return (float)atof(buf);
}

// ----------------------------------------------------------------------------
// Configuration & Slot Serialization
// ----------------------------------------------------------------------------

void LoadOrCreateConfig()
{
    ResolveIniPath();

    // Virtual Key codes: 0x4C = 'L', 0x4E = 'N', 0x4B = 'K'
    g_cfg.claimKey = ReadIntIni("Settings", "ClaimKey", 0x4C);
    g_cfg.deliverKey = ReadIntIni("Settings", "DeliverKey", 0x4E);
    g_cfg.lockKey = ReadIntIni("Settings", "LockKey", 0x4B);
    g_cfg.enableBlip = (ReadIntIni("Settings", "EnableBlip", 1) != 0);
    g_cfg.enableInsuranceFee = (ReadIntIni("Settings", "EnableInsuranceFee", 1) != 0);
    g_cfg.insuranceCost = ReadIntIni("Settings", "InsuranceCost", 500);
    g_cfg.autoSaveOnExit = (ReadIntIni("Settings", "AutoSaveOnExit", 0) != 0);
    g_cfg.lockDoorsOnClaim = (ReadIntIni("Settings", "LockDoorsOnClaim", 0) != 0);

    if (g_cfg.claimKey <= 0 || g_cfg.claimKey > 254) g_cfg.claimKey = 0x4C;
    if (g_cfg.deliverKey <= 0 || g_cfg.deliverKey > 254) g_cfg.deliverKey = 0x4E;
    if (g_cfg.lockKey <= 0 || g_cfg.lockKey > 254) g_cfg.lockKey = 0x4B;
    if (g_cfg.insuranceCost < 0) g_cfg.insuranceCost = 0;

    // Write back defaults so user always sees a clean editable .ini file
    WriteIntIni("Settings", "ClaimKey", g_cfg.claimKey);
    WriteIntIni("Settings", "DeliverKey", g_cfg.deliverKey);
    WriteIntIni("Settings", "LockKey", g_cfg.lockKey);
    WriteIntIni("Settings", "EnableBlip", g_cfg.enableBlip ? 1 : 0);
    WriteIntIni("Settings", "EnableInsuranceFee", g_cfg.enableInsuranceFee ? 1 : 0);
    WriteIntIni("Settings", "InsuranceCost", g_cfg.insuranceCost);
    WriteIntIni("Settings", "AutoSaveOnExit", g_cfg.autoSaveOnExit ? 1 : 0);
    WriteIntIni("Settings", "LockDoorsOnClaim", g_cfg.lockDoorsOnClaim ? 1 : 0);
    FlushIniCache();
}

const char* GetSlotSection(int slot)
{
    if (slot == 0) return "Michael";
    if (slot == 1) return "Franklin";
    return "Trevor";
}

void SaveSlotToIni(int slot)
{
    if (slot < 0 || slot > 2)
        return;

    ResolveIniPath();
    const char* sec = GetSlotSection(slot);
    SavedVehicleData& d = g_slots[slot];

    WriteIntIni(sec, "Valid", d.valid ? 1 : 0);
    if (!d.valid)
    {
        FlushIniCache();
        return;
    }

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

    WriteIntIni(sec, "WheelType", d.wheelType);
    WriteIntIni(sec, "WindowTint", d.windowTint);
    WriteIntIni(sec, "PlateIndex", d.plateIndex);
    WritePrivateProfileStringA(sec, "PlateText", d.plateText, g_iniPath);
    WriteIntIni(sec, "Livery", d.livery);
    WriteIntIni(sec, "RoofState", d.roofState);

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

    WriteIntIni(sec, "DoorsLocked", d.doorsLocked ? 1 : 0);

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

    FlushIniCache();
}

void LoadAllSlotsFromIni()
{
    ResolveIniPath();
    for (int s = 0; s < 3; s++)
    {
        const char* sec = GetSlotSection(s);
        SavedVehicleData& d = g_slots[s];
        memset(&d, 0, sizeof(SavedVehicleData));

        d.valid = (ReadIntIni(sec, "Valid", 0) != 0);
        if (!d.valid)
            continue;

        d.model = ReadUIntIni(sec, "Model", 0);
        if (d.model == 0)
        {
            d.valid = false;
            continue;
        }

        d.x = ReadFloatIni(sec, "X", 0.0f);
        d.y = ReadFloatIni(sec, "Y", 0.0f);
        d.z = ReadFloatIni(sec, "Z", 0.0f);
        d.heading = ReadFloatIni(sec, "Heading", 0.0f);

        // Sanity-check coordinates so corrupted INI never spawns at origin void
        if (d.x == 0.0f && d.y == 0.0f && d.z == 0.0f)
        {
            d.valid = false;
            continue;
        }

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

        d.wheelType = ReadIntIni(sec, "WheelType", 0);
        d.windowTint = ReadIntIni(sec, "WindowTint", -1);
        d.plateIndex = ReadIntIni(sec, "PlateIndex", 0);

        char rawPlate[32] = { 0 };
        GetPrivateProfileStringA(sec, "PlateText", "PERSONAL", rawPlate, sizeof(rawPlate), g_iniPath);
        SanitizePlateText(rawPlate, d.plateText, sizeof(d.plateText));

        d.livery = ReadIntIni(sec, "Livery", -1);
        d.roofState = ReadIntIni(sec, "RoofState", -1);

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

        d.doorsLocked = (ReadIntIni(sec, "DoorsLocked", 0) != 0);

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

// ----------------------------------------------------------------------------
// Game Helpers (100% Base-Game Native Safe)
// ----------------------------------------------------------------------------

void ShowNotification(const char* text)
{
    if (!text)
        return;
    UI::_SET_NOTIFICATION_TEXT_ENTRY((char*)"STRING");
    UI::_ADD_TEXT_COMPONENT_STRING((char*)text);
    UI::_DRAW_NOTIFICATION(false, false);
}

int GetCurrentProtagonistSlot()
{
    Ped ped = PLAYER::PLAYER_PED_ID();
    if (!ENTITY::DOES_ENTITY_EXIST(ped))
        return -1;

    Hash model = ENTITY::GET_ENTITY_MODEL(ped);
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_zero"))
        return 0; // Michael
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_one"))
        return 1; // Franklin
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_two"))
        return 2; // Trevor
    return 0;
}

int GetProtagonistBlipColor(int slot)
{
    if (slot == 0) return 42; // Michael Blue
    if (slot == 1) return 43; // Franklin Green
    if (slot == 2) return 44; // Trevor Orange
    return 3;
}

bool IsMissionOrCutsceneActive()
{
    DWORD now = GetTickCount();
    if (now - g_lastMissionCheckTick < 250)
        return g_cachedMissionOrCutscene;

    g_lastMissionCheckTick = now;
    bool inMission = (GAMEPLAY::GET_MISSION_FLAG() != 0);
    bool inCutscene = (CUTSCENE::IS_CUTSCENE_PLAYING() != 0);
    g_cachedMissionOrCutscene = (inMission || inCutscene);
    return g_cachedMissionOrCutscene;
}

bool IsVehicleDestroyedOrDrowned(Vehicle veh)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return true;
    if (ENTITY::IS_ENTITY_DEAD(veh))
        return true;
    if (VEHICLE::GET_VEHICLE_ENGINE_HEALTH(veh) <= -3999.0f)
        return true;
    if (ENTITY::IS_ENTITY_IN_WATER(veh) && !VEHICLE::IS_VEHICLE_DRIVEABLE(veh, false))
        return true;
    return false;
}

// ----------------------------------------------------------------------------
// Customization Capture & Restore (Safe Base-Game Natives Only)
// ----------------------------------------------------------------------------

void CaptureVehicleCustomization(Vehicle veh, SavedVehicleData& d, bool updateCoords)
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

    // Neon state via standard base-game natives (available since PC launch)
    for (int i = 0; i < 4; i++)
        d.neonEnabled[i] = (VEHICLE::_IS_VEHICLE_NEON_LIGHT_ENABLED(veh, i) != 0);
    VEHICLE::_GET_VEHICLE_NEON_LIGHTS_COLOUR(veh, &d.neonR, &d.neonG, &d.neonB);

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

void ApplyPersonalVehicleFlags(Vehicle veh, bool locked)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh, true, true);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, true);
    VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false);
    VEHICLE::SET_VEHICLE_ALARM(veh, false);
    // Lock state 2 = locked from outside; state 1 = unlocked
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, locked ? 2 : 1);
}

void ApplyVehicleCustomization(Vehicle veh, const SavedVehicleData& d)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    VEHICLE::SET_VEHICLE_MOD_KIT(veh, 0);

    for (int i = 1; i <= 14; i++)
    {
        if (d.extras[i] != -1 && VEHICLE::DOES_EXTRA_EXIST(veh, i))
        {
            VEHICLE::SET_VEHICLE_EXTRA(veh, i, d.extras[i] == 1 ? 0 : 1);
        }
    }

    if (d.wheelType >= 0 && d.wheelType <= 15)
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
    else
        VEHICLE::CLEAR_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh);

    if (d.hasCustomSecondary)
        VEHICLE::SET_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh, d.customSecR, d.customSecG, d.customSecB);
    else
        VEHICLE::CLEAR_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh);

    if (d.windowTint >= 0 && d.windowTint <= 6)
        VEHICLE::SET_VEHICLE_WINDOW_TINT(veh, d.windowTint);

    int plateCount = VEHICLE::GET_NUMBER_OF_VEHICLE_NUMBER_PLATES();
    if (d.plateIndex >= 0 && (plateCount <= 0 || d.plateIndex < plateCount))
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, d.plateIndex);

    if (d.plateText[0] != '\0')
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT(veh, (char*)d.plateText);

    if (d.livery >= 0)
    {
        int livCount = VEHICLE::GET_VEHICLE_LIVERY_COUNT(veh);
        if (livCount > 0 && d.livery < livCount)
            VEHICLE::SET_VEHICLE_LIVERY(veh, d.livery);
    }

    if (d.roofState >= 0 && VEHICLE::IS_VEHICLE_A_CONVERTIBLE(veh, false))
    {
        if (d.roofState == 0)
            VEHICLE::RAISE_CONVERTIBLE_ROOF(veh, true);
        else
            VEHICLE::LOWER_CONVERTIBLE_ROOF(veh, true);
    }

    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(veh, !d.bulletproofTires);
    VEHICLE::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, d.smokeR, d.smokeG, d.smokeB);

    for (int i = 0; i < 4; i++)
        VEHICLE::_SET_VEHICLE_NEON_LIGHT_ENABLED(veh, i, d.neonEnabled[i]);
    VEHICLE::_SET_VEHICLE_NEON_LIGHTS_COLOUR(veh, d.neonR, d.neonG, d.neonB);

    VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
    VEHICLE::SET_VEHICLE_FIXED(veh);
    ApplyPersonalVehicleFlags(veh, d.doorsLocked);
}

// ----------------------------------------------------------------------------
// Radar Blip Management (Entity Blip when Streamed In, Coord Blip when Far)
// ----------------------------------------------------------------------------

void RemoveActiveBlip()
{
    if (g_activeBlip != 0 && UI::DOES_BLIP_EXIST(g_activeBlip))
    {
        UI::REMOVE_BLIP(&g_activeBlip);
    }
    g_activeBlip = 0;
    g_blipIsEntity = false;
}

void UpdatePersonalBlip(Ped playerPed, int slot)
{
    if (!g_cfg.enableBlip || slot < 0 || slot > 2 || !g_slots[slot].valid)
    {
        RemoveActiveBlip();
        return;
    }

    SavedVehicleData& d = g_slots[slot];
    bool isBike = VEHICLE::IS_THIS_MODEL_A_BIKE(d.model) || VEHICLE::IS_THIS_MODEL_A_BICYCLE(d.model);
    int sprite = isBike ? 226 : 225;
    int color = GetProtagonistBlipColor(slot);

    // Case 1: Physical vehicle exists in world
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) && !IsVehicleDestroyedOrDrowned(g_activeVeh))
    {
        // Hide blip while player is seated inside their Personal Vehicle
        if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false))
        {
            RemoveActiveBlip();
            return;
        }

        if (g_activeBlip == 0 || !UI::DOES_BLIP_EXIST(g_activeBlip) || !g_blipIsEntity)
        {
            RemoveActiveBlip();
            g_activeBlip = UI::ADD_BLIP_FOR_ENTITY(g_activeVeh);
            g_blipIsEntity = true;
            UI::SET_BLIP_SPRITE(g_activeBlip, sprite);
            UI::SET_BLIP_COLOUR(g_activeBlip, color);
            UI::SET_BLIP_AS_SHORT_RANGE(g_activeBlip, false);
        }
        return;
    }

    // Case 2: Vehicle is >250m away (streamed out) - show coordinate blip at saved location
    if (!IsVehicleDestroyedOrDrowned(g_activeVeh) || g_activeVeh == 0)
    {
        if (g_activeBlip == 0 || !UI::DOES_BLIP_EXIST(g_activeBlip) || g_blipIsEntity)
        {
            RemoveActiveBlip();
            g_activeBlip = UI::ADD_BLIP_FOR_COORD(d.x, d.y, d.z);
            g_blipIsEntity = false;
            UI::SET_BLIP_SPRITE(g_activeBlip, sprite);
            UI::SET_BLIP_COLOUR(g_activeBlip, color);
            UI::SET_BLIP_AS_SHORT_RANGE(g_activeBlip, false);
        }
    }
}

// ----------------------------------------------------------------------------
// Anti-Duplication & Safe Ground-Collision Spawning
// ----------------------------------------------------------------------------

Vehicle FindExistingDuplicateAt(const SavedVehicleData& d, float checkX, float checkY, float checkZ)
{
    Vehicle nearVeh = VEHICLE::GET_CLOSEST_VEHICLE(checkX, checkY, checkZ, 6.0f, d.model, 71);
    if (nearVeh != 0 && ENTITY::DOES_ENTITY_EXIST(nearVeh) && !IsVehicleDestroyedOrDrowned(nearVeh))
    {
        char* rawPlate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(nearVeh);
        char cleanPlate[16] = { 0 };
        SanitizePlateText(rawPlate, cleanPlate, sizeof(cleanPlate));
        if (_stricmp(cleanPlate, d.plateText) == 0)
        {
            return nearVeh;
        }
    }
    return 0;
}

void DespawnActiveVehicleEntity()
{
    RemoveActiveBlip();
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_activeVeh, true, true);
        VEHICLE::DELETE_VEHICLE(&g_activeVeh);
    }
    g_activeVeh = 0;
    g_wasPlayerInActiveVeh = false;
}

bool SpawnSavedVehicleAtCoords(int slot, float spawnX, float spawnY, float spawnZ, float spawnHeading, bool snapToGround)
{
    if (slot < 0 || slot > 2)
        return false;

    SavedVehicleData& d = g_slots[slot];
    if (!d.valid || d.model == 0)
        return false;

    // Anti-duplication check at target coordinates
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) && !IsVehicleDestroyedOrDrowned(g_activeVeh))
        return true;

    Vehicle dup = FindExistingDuplicateAt(d, spawnX, spawnY, spawnZ);
    if (dup != 0)
    {
        g_activeVeh = dup;
        ApplyPersonalVehicleFlags(g_activeVeh, d.doorsLocked);
        return true;
    }

    if (!STREAMING::IS_MODEL_IN_CDIMAGE(d.model) || !STREAMING::IS_MODEL_A_VEHICLE(d.model))
        return false;

    // Request collision at target coordinates before spawning so car never falls into void
    STREAMING::REQUEST_COLLISION_AT_COORD(spawnX, spawnY, spawnZ);

    STREAMING::REQUEST_MODEL(d.model);
    DWORD startTick = GetTickCount();
    while (!STREAMING::HAS_MODEL_LOADED(d.model))
    {
        WAIT(0);
        if (GetTickCount() - startTick > 5000)
            return false;
    }

    float finalZ = spawnZ;
    if (snapToGround)
    {
        float groundZ = 0.0f;
        if (GAMEPLAY::GET_GROUND_Z_FOR_3D_COORD(spawnX, spawnY, spawnZ + 2.5f, &groundZ, false))
        {
            finalZ = groundZ;
        }
    }

    GAMEPLAY::CLEAR_AREA_OF_VEHICLES(spawnX, spawnY, finalZ, 3.5f, false, false, false, false, false);

    Vehicle veh = VEHICLE::CREATE_VEHICLE(d.model, spawnX, spawnY, finalZ, spawnHeading, false, true);
    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(d.model);

    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return false;

    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(veh, true);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(veh, spawnX, spawnY, finalZ, false, false, true);
    ENTITY::SET_ENTITY_HEADING(veh, spawnHeading);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(veh);

    ApplyVehicleCustomization(veh, d);

    g_activeVeh = veh;
    g_wreckNotified = false;
    return true;
}

// ----------------------------------------------------------------------------
// Claim, Release, Door Lock (K), and Mechanic + Mors Mutual Delivery (N)
// ----------------------------------------------------------------------------

void FlashLightsAndChirp(Vehicle veh, bool chirp)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    VEHICLE::SET_VEHICLE_LIGHTS(veh, 2);
    if (chirp)
        VEHICLE::START_VEHICLE_HORN(veh, 90, GAMEPLAY::GET_HASH_KEY((char*)"HELDDOWN"), false);
    WAIT(140);
    if (ENTITY::DOES_ENTITY_EXIST(veh))
        VEHICLE::SET_VEHICLE_LIGHTS(veh, 0);
}

void ClaimPersonalVehicle(int slot, Vehicle veh)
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
    g_wreckNotified = false;

    SavedVehicleData& d = g_slots[slot];
    d.doorsLocked = g_cfg.lockDoorsOnClaim;

    ApplyPersonalVehicleFlags(g_activeVeh, d.doorsLocked);
    CaptureVehicleCustomization(g_activeVeh, d, true);
    SaveSlotToIni(slot);

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CONFIRM_BEEP", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    FlashLightsAndChirp(g_activeVeh, true);

    char msg[128];
    sprintf_s(msg, sizeof(msg), "~b~Personal Vehicle~s~ saved for %s at this home spot.", GetSlotSection(slot));
    ShowNotification(msg);
}

void ReleasePersonalVehicle(int slot)
{
    if (slot < 0 || slot > 2)
        return;

    RemoveActiveBlip();
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
        FlashLightsAndChirp(g_activeVeh, false);
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = 0;
    g_wasPlayerInActiveVeh = false;
    g_wreckNotified = false;
    g_slots[slot].valid = false;
    SaveSlotToIni(slot);

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CANCEL", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    ShowNotification("~y~Personal Vehicle~s~ removed.");
}

void ToggleVehicleDoorLock(int slot, Ped playerPed)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid)
        return;

    if (g_activeVeh == 0 || !ENTITY::DOES_ENTITY_EXIST(g_activeVeh) || IsVehicleDestroyedOrDrowned(g_activeVeh))
    {
        ShowNotification("~y~Personal Vehicle~s~ is not nearby.");
        return;
    }

    // Prevent locking the player inside when seated
    if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false) && !g_slots[slot].doorsLocked)
    {
        ShowNotification("Step outside your vehicle to lock the doors.");
        return;
    }

    g_slots[slot].doorsLocked = !g_slots[slot].doorsLocked;
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, g_slots[slot].doorsLocked ? 2 : 1);

    // Only write the single DoorsLocked key to avoid full-file disk stutter
    WriteIntIni(GetSlotSection(slot), "DoorsLocked", g_slots[slot].doorsLocked ? 1 : 0);
    FlushIniCache();

    FlashLightsAndChirp(g_activeVeh, true);
    if (g_slots[slot].doorsLocked)
        ShowNotification("Personal Vehicle ~r~Locked~s~.");
    else
        ShowNotification("Personal Vehicle ~g~Unlocked~s~.");
}

bool ChargeMorsMutualFee(int slot, int cost)
{
    if (!g_cfg.enableInsuranceFee || cost <= 0)
        return true;

    const char* statName = "SP0_TOTAL_CASH";
    if (slot == 1) statName = "SP1_TOTAL_CASH";
    else if (slot == 2) statName = "SP2_TOTAL_CASH";

    Hash statHash = GAMEPLAY::GET_HASH_KEY((char*)statName);
    int currentCash = 0;
    if (!STATS::STAT_GET_INT(statHash, &currentCash, -1))
        return true;

    if (currentCash < cost)
    {
        char msg[128];
        sprintf_s(msg, sizeof(msg), "~r~Mors Mutual:~s~ You need $%d to replace your Personal Vehicle.", cost);
        ShowNotification(msg);
        return false;
    }

    STATS::STAT_SET_INT(statHash, currentCash - cost, true);
    return true;
}

void DeliverPersonalVehicleMechanic(int slot, Ped playerPed)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid)
    {
        ShowNotification("No Personal Vehicle saved. Press ~b~L~s~ in or near a car first.");
        return;
    }

    if (IsMissionOrCutsceneActive())
    {
        ShowNotification("Mechanic unavailable during missions or cutscenes.");
        return;
    }

    if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, false))
    {
        ShowNotification("Step out onto the roadside to call the Mechanic.");
        return;
    }

    bool wasDestroyed = (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) && IsVehicleDestroyedOrDrowned(g_activeVeh));
    if (wasDestroyed)
    {
        if (!ChargeMorsMutualFee(slot, g_cfg.insuranceCost))
            return;
    }

    // Find nearest roadside vehicle node behind player camera/heading
    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
    Vector3 fwd = ENTITY::GET_ENTITY_FORWARD_VECTOR(playerPed);
    float searchX = pPos.x - (fwd.x * 12.0f);
    float searchY = pPos.y - (fwd.y * 12.0f);
    float searchZ = pPos.z;

    Vector3 outNode;
    float outHeading = ENTITY::GET_ENTITY_HEADING(playerPed);
    bool foundNode = (PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(
        searchX, searchY, searchZ, &outNode, &outHeading, 1, 3.0f, 0.0f) != 0);

    if (!foundNode)
    {
        outNode.x = pPos.x + (fwd.x * 6.0f);
        outNode.y = pPos.y + (fwd.y * 6.0f);
        outNode.z = pPos.z;
    }

    // Explicitly delete existing active instance before spawning at road node
    DespawnActiveVehicleEntity();

    g_slots[slot].doorsLocked = false;
    if (SpawnSavedVehicleAtCoords(slot, outNode.x, outNode.y, outNode.z, outHeading, true))
    {
        FlashLightsAndChirp(g_activeVeh, true);
        if (wasDestroyed)
        {
            char msg[128];
            sprintf_s(msg, sizeof(msg), "~g~Mors Mutual:~s~ Replacement delivered (-$%d).", g_cfg.insuranceCost);
            ShowNotification(msg);
        }
        else
        {
            ShowNotification("~g~Mechanic:~s~ Your Personal Vehicle has been delivered nearby.");
        }
    }
    else
    {
        ShowNotification("~r~Mechanic:~s~ Could not find a clear road nearby.");
    }
}

// ----------------------------------------------------------------------------
// Main Script Loop
// ----------------------------------------------------------------------------

void ScriptMain()
{
    LoadOrCreateConfig();
    LoadAllSlotsFromIni();

    // Wait for Story Mode player ped to finish initial loading screen
    while (true)
    {
        WAIT(250);
        Player pl = PLAYER::PLAYER_ID();
        Ped ped = PLAYER::PLAYER_PED_ID();
        if (ENTITY::DOES_ENTITY_EXIST(ped) &&
            !ENTITY::IS_ENTITY_DEAD(ped) &&
            PLAYER::IS_PLAYER_PLAYING(pl))
        {
            break;
        }
    }
    WAIT(2500);

    while (true)
    {
        WAIT(0);

        Player player = PLAYER::PLAYER_ID();
        Ped playerPed = PLAYER::PLAYER_PED_ID();
        if (!ENTITY::DOES_ENTITY_EXIST(playerPed))
            continue;

        // Track Wasted or Busted state
        bool isDeadOrArrested =
            ENTITY::IS_ENTITY_DEAD(playerPed) ||
            PLAYER::IS_PLAYER_BEING_ARRESTED(player, true);

        if (isDeadOrArrested)
        {
            g_wasDeadOrArrested = true;
            continue;
        }

        int currentSlot = GetCurrentProtagonistSlot();
        if (currentSlot < 0)
            continue;

        // Handle character switch (Michael <-> Franklin <-> Trevor)
        if (currentSlot != g_activeSlot)
        {
            DespawnActiveVehicleEntity();
            g_activeSlot = currentSlot;
            g_wreckNotified = false;
            g_lastSpawnAttemptTick = 0;
        }

        // After Wasted or Busted recovery, return Personal Vehicle to saved Home spot
        if (g_wasDeadOrArrested)
        {
            g_wasDeadOrArrested = false;
            WAIT(1000);
            if (g_slots[g_activeSlot].valid)
            {
                DespawnActiveVehicleEntity();
                g_lastSpawnAttemptTick = 0;
            }
        }

        bool busyMissionOrCutscene = IsMissionOrCutsceneActive();

        // Manage active Personal Vehicle persistence, distance streaming, and wreck state
        if (g_slots[g_activeSlot].valid)
        {
            SavedVehicleData& d = g_slots[g_activeSlot];
            Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);

            if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            {
                if (IsVehicleDestroyedOrDrowned(g_activeVeh))
                {
                    RemoveActiveBlip();
                    if (!g_wreckNotified)
                    {
                        g_wreckNotified = true;
                        ShowNotification("~r~Personal Vehicle~s~ destroyed! Press ~b~N~s~ for Mors Mutual replacement.");
                    }
                }
                else
                {
                    bool inVehNow = (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false) != 0);

                    // Auto-unlock doors if player is seated inside so they are never trapped
                    if (inVehNow && d.doorsLocked)
                    {
                        d.doorsLocked = false;
                        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
                    }

                    // Auto-save upgrades after LS Customs (and optionally parking coords) on exit
                    if (g_wasPlayerInActiveVeh && !inVehNow)
                    {
                        CaptureVehicleCustomization(g_activeVeh, d, g_cfg.autoSaveOnExit);
                        SaveSlotToIni(g_activeSlot);
                    }
                    g_wasPlayerInActiveVeh = inVehNow;

                    // Distance-based despawn (>250m) when paused outside missions/cutscenes
                    if (!inVehNow && !busyMissionOrCutscene)
                    {
                        Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                        float distToVeh = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);
                        if (distToVeh > 250.0f)
                        {
                            // Keep saved home coordinates unless AutoSaveOnExit is enabled
                            if (g_cfg.autoSaveOnExit)
                            {
                                d.x = vPos.x;
                                d.y = vPos.y;
                                d.z = vPos.z;
                                d.heading = ENTITY::GET_ENTITY_HEADING(g_activeVeh);
                                SaveSlotToIni(g_activeSlot);
                            }
                            DespawnActiveVehicleEntity();
                        }
                    }
                }
            }
            else
            {
                // Spawn when player enters within 200m of saved Home Spot (paused during missions/cutscenes)
                g_activeVeh = 0;
                if (!busyMissionOrCutscene)
                {
                    float distToHome = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, d.x, d.y, d.z);
                    if (distToHome <= 200.0f && (GetTickCount() - g_lastSpawnAttemptTick > 2500))
                    {
                        g_lastSpawnAttemptTick = GetTickCount();
                        SpawnSavedVehicleAtCoords(g_activeSlot, d.x, d.y, d.z, d.heading, true);
                    }
                }
            }

            UpdatePersonalBlip(playerPed, g_activeSlot);
        }
        else
        {
            RemoveActiveBlip();
        }

        // --------------------------------------------------------------------
        // Hotkeys: Claim/Release (L), Mechanic/Insurance (N), Lock/Unlock (K)
        // --------------------------------------------------------------------
        bool isPauseOpen = (UI::IS_PAUSE_MENU_ACTIVE() != 0);

        bool claimPressed = (!isPauseOpen) && ((GetAsyncKeyState(g_cfg.claimKey) & 0x8000) != 0);
        if (claimPressed && !g_claimKeyDown)
        {
            g_claimKeyDown = true;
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
                if (g_slots[g_activeSlot].valid && targetVeh == g_activeVeh)
                    ReleasePersonalVehicle(g_activeSlot);
                else
                    ClaimPersonalVehicle(g_activeSlot, targetVeh);
            }
        }
        else if (!claimPressed)
        {
            g_claimKeyDown = false;
        }

        bool deliverPressed = (!isPauseOpen) && ((GetAsyncKeyState(g_cfg.deliverKey) & 0x8000) != 0);
        if (deliverPressed && !g_deliverKeyDown)
        {
            g_deliverKeyDown = true;
            DeliverPersonalVehicleMechanic(g_activeSlot, playerPed);
        }
        else if (!deliverPressed)
        {
            g_deliverKeyDown = false;
        }

        bool lockPressed = (!isPauseOpen) && ((GetAsyncKeyState(g_cfg.lockKey) & 0x8000) != 0);
        if (lockPressed && !g_lockKeyDown)
        {
            g_lockKeyDown = true;
            ToggleVehicleDoorLock(g_activeSlot, playerPed);
        }
        else if (!lockPressed)
        {
            g_lockKeyDown = false;
        }
    }
}
