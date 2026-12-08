#include "script.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// ============================================================================
// PERSONAL VEHICLE MOD - UNIVERSAL CRASH-SAFE & MULTI-PATH PERSISTENT BUILD
// Compatible with ALL GTA V Legacy & Enhanced builds and ALL ScriptHookV SDKs.
// Zero raw native hashes, SEH-guarded native execution, atomic direct file I/O.
// ============================================================================

#define PV_MAGIC 0x50564D35 // 'PVM5'
#define PV_VERSION 5
#define MAX_SAVE_PATHS 4

#pragma pack(push, 1)
struct SavedVehicleData
{
    int valid;
    DWORD model;
    float x, y, z, heading;

    int primaryColor, secondaryColor;
    int pearlColor, wheelColor;
    int mod1a, mod1b, mod1c;
    int mod2a, mod2b;

    int hasCustomPrimary, hasCustomSecondary;
    int customPrimR, customPrimG, customPrimB;
    int customSecR, customSecG, customSecB;

    int wheelType;
    int windowTint;
    int plateIndex;
    char plateText[16];
    int livery;

    int bulletproofTires;
    int customTires;
    int customRearTires;
    int turbo;
    int xenon;
    int tireSmokeToggle;
    int smokeR, smokeG, smokeB;

    int convertibleState; // -1 = not convertible, 0 = raised, 2 = lowered
    int doorsLocked;      // 0 = unlocked, 1 = locked

    int mods[50];
    int extras[15];       // index 1..14 (-1 = N/A, 0 = off, 1 = on)
};

struct SaveFilePayload
{
    DWORD magic;
    DWORD version;
    SavedVehicleData slots[3];
    DWORD checksum;
};
#pragma pack(pop)

struct ModConfig
{
    int claimKey;
    int deliverKey;
    int lockKey;
    int enableBlip;
    int enableInsuranceFee;
    int insuranceCost;
    int autoSaveOnExit;
};

static SavedVehicleData g_slots[3];
static ModConfig g_cfg = { 0x4C, 0x4E, 0x4B, 1, 1, 500, 0 }; // L, N, K; AutoSaveOnExit=0 keeps Home Spot fixed by default

static Vehicle g_activeVeh = 0;
static Blip g_entityBlip = 0;
static Blip g_coordBlip = 0;
static int g_activeSlot = -1;

static bool g_claimWasDown = false;
static bool g_deliverWasDown = false;
static bool g_lockWasDown = false;
static bool g_wasInActiveVeh = false;
static bool g_wasDeadOrArrested = false;
static bool g_isDestroyedState = false;
static DWORD g_wreckTime = 0;
static DWORD g_lastStreamCheck = 0;
static DWORD g_lastDiskVerify = 0;

static char g_savePaths[MAX_SAVE_PATHS][MAX_PATH];
static int g_numSavePaths = 0;
static char g_cfgPath[MAX_PATH] = { 0 };

// ----------------------------------------------------------------------------
// Checksum & Safe Helpers
// ----------------------------------------------------------------------------
static DWORD ComputeChecksum(const SavedVehicleData* slots)
{
    const unsigned char* bytes = (const unsigned char*)slots;
    size_t len = sizeof(SavedVehicleData) * 3;
    DWORD hash = 2166136261u;
    for (size_t i = 0; i < len; i++)
    {
        hash ^= (DWORD)bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

static bool IsFiniteCoord(float v)
{
    return (v > -20000.0f && v < 20000.0f);
}

static float CalcDist3D(float x1, float y1, float z1, float x2, float y2, float z2)
{
    float dx = x1 - x2;
    float dy = y1 - y2;
    float dz = z1 - z2;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static void SanitizePlate(const char* src, char* dst)
{
    memset(dst, 0, 16);
    if (!src)
    {
        strcpy_s(dst, 16, "PERSONAL");
        return;
    }
    int j = 0;
    for (int i = 0; i < 8 && src[i] != '\0'; i++)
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
    if (j == 0)
        strcpy_s(dst, 16, "PERSONAL");
}

// ----------------------------------------------------------------------------
// Multi-Path Permanent Disk Storage (Survives PC, Program Files, & Emulators)
// Writes direct binary files via CreateFileA + FlushFileBuffers (bypasses broken
// Wine/Emulator INI caching and Program Files UAC blocks).
// ----------------------------------------------------------------------------
static void AddCandidateSaveDir(const char* dir)
{
    if (!dir || dir[0] == '\0' || g_numSavePaths >= MAX_SAVE_PATHS)
        return;

    CreateDirectoryA(dir, NULL);

    char fullPath[MAX_PATH] = { 0 };
    sprintf_s(fullPath, "%s\\PersonalVehicle_SaveV5.bin", dir);

    for (int i = 0; i < g_numSavePaths; i++)
    {
        if (_stricmp(g_savePaths[i], fullPath) == 0)
            return;
    }

    strcpy_s(g_savePaths[g_numSavePaths], MAX_PATH, fullPath);
    g_numSavePaths++;
}

static void InitStoragePaths()
{
    if (g_numSavePaths > 0)
        return;

    // Path 1: Exact folder where PersonalVehicle.asi lives (Main GTA V directory)
    if (g_hModule != NULL)
    {
        char modPath[MAX_PATH] = { 0 };
        if (GetModuleFileNameA(g_hModule, modPath, MAX_PATH) > 0)
        {
            char* slash = strrchr(modPath, '\\');
            if (slash)
            {
                *slash = '\0';
                AddCandidateSaveDir(modPath);
                sprintf_s(g_cfgPath, "%s\\PersonalVehicle.ini", modPath);
            }
        }
    }

    // Path 2: GTA5.exe directory
    {
        char exePath[MAX_PATH] = { 0 };
        if (GetModuleFileNameA(NULL, exePath, MAX_PATH) > 0)
        {
            char* slash = strrchr(exePath, '\\');
            if (slash)
            {
                *slash = '\0';
                AddCandidateSaveDir(exePath);
                if (g_cfgPath[0] == '\0')
                    sprintf_s(g_cfgPath, "%s\\PersonalVehicle.ini", exePath);
            }
        }
    }

    // Path 3: %USERPROFILE%\Documents\Rockstar Games\GTA V (Persistent across PC & Winlator/GameHub)
    {
        char userProf[MAX_PATH] = { 0 };
        if (GetEnvironmentVariableA("USERPROFILE", userProf, MAX_PATH) > 0)
        {
            char docDir[MAX_PATH] = { 0 };
            sprintf_s(docDir, "%s\\Documents", userProf);
            CreateDirectoryA(docDir, NULL);
            sprintf_s(docDir, "%s\\Documents\\Rockstar Games", userProf);
            CreateDirectoryA(docDir, NULL);
            sprintf_s(docDir, "%s\\Documents\\Rockstar Games\\GTA V", userProf);
            AddCandidateSaveDir(docDir);
        }
    }

    // Path 4: %PUBLIC%\GTA5_PersonalVehicle (Never blocked by UAC or Defender Controlled Folders)
    {
        char pubDir[MAX_PATH] = { 0 };
        if (GetEnvironmentVariableA("PUBLIC", pubDir, MAX_PATH) > 0)
        {
            char sharedDir[MAX_PATH] = { 0 };
            sprintf_s(sharedDir, "%s\\GTA5_PersonalVehicle", pubDir);
            AddCandidateSaveDir(sharedDir);
            if (g_cfgPath[0] == '\0')
                sprintf_s(g_cfgPath, "%s\\PersonalVehicle.ini", sharedDir);
        }
        else
        {
            AddCandidateSaveDir("C:\\GTA5_PersonalVehicle");
            if (g_cfgPath[0] == '\0')
                strcpy_s(g_cfgPath, MAX_PATH, "C:\\GTA5_PersonalVehicle\\PersonalVehicle.ini");
        }
    }
}

static bool WritePayloadToFile(const char* path, const SaveFilePayload* payload)
{
    char tmpPath[MAX_PATH] = { 0 };
    sprintf_s(tmpPath, "%s.tmp", path);

    HANDLE hFile = CreateFileA(
        tmpPath,
        GENERIC_WRITE,
        0,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
        NULL
    );

    if (hFile == INVALID_HANDLE_VALUE)
    {
        // Direct overwrite fallback
        hFile = CreateFileA(
            path,
            GENERIC_WRITE,
            0,
            NULL,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
            NULL
        );
        if (hFile == INVALID_HANDLE_VALUE)
            return false;

        DWORD written = 0;
        BOOL ok = WriteFile(hFile, payload, (DWORD)sizeof(SaveFilePayload), &written, NULL);
        FlushFileBuffers(hFile);
        CloseHandle(hFile);
        return (ok && written == (DWORD)sizeof(SaveFilePayload));
    }

    DWORD written = 0;
    BOOL ok = WriteFile(hFile, payload, (DWORD)sizeof(SaveFilePayload), &written, NULL);
    FlushFileBuffers(hFile);
    CloseHandle(hFile);

    if (!ok || written != (DWORD)sizeof(SaveFilePayload))
    {
        DeleteFileA(tmpPath);
        return false;
    }

    if (!MoveFileExA(tmpPath, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        CopyFileA(tmpPath, path, FALSE);
        DeleteFileA(tmpPath);
    }
    return true;
}

static bool ReadPayloadFromFile(const char* path, SaveFilePayload* outPayload)
{
    HANDLE hFile = CreateFileA(
        path,
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (hFile == INVALID_HANDLE_VALUE)
        return false;

    DWORD bytesRead = 0;
    BOOL ok = ReadFile(hFile, outPayload, (DWORD)sizeof(SaveFilePayload), &bytesRead, NULL);
    CloseHandle(hFile);

    if (!ok || bytesRead != (DWORD)sizeof(SaveFilePayload))
        return false;

    if (outPayload->magic != PV_MAGIC || outPayload->version != PV_VERSION)
        return false;

    if (outPayload->checksum != ComputeChecksum(outPayload->slots))
        return false;

    return true;
}

static bool SaveAllSlotsToDisk()
{
    InitStoragePaths();

    SaveFilePayload payload;
    memset(&payload, 0, sizeof(payload));
    payload.magic = PV_MAGIC;
    payload.version = PV_VERSION;
    memcpy(payload.slots, g_slots, sizeof(g_slots));
    payload.checksum = ComputeChecksum(payload.slots);

    bool anySaved = false;
    for (int i = 0; i < g_numSavePaths; i++)
    {
        if (WritePayloadToFile(g_savePaths[i], &payload))
            anySaved = true;
    }
    return anySaved;
}

static bool LoadAllSlotsFromDisk()
{
    InitStoragePaths();

    for (int i = 0; i < g_numSavePaths; i++)
    {
        SaveFilePayload payload;
        memset(&payload, 0, sizeof(payload));
        if (ReadPayloadFromFile(g_savePaths[i], &payload))
        {
            memcpy(g_slots, payload.slots, sizeof(g_slots));
            for (int s = 0; s < 3; s++)
            {
                g_slots[s].plateText[15] = '\0';
                if (g_slots[s].valid &&
                    (g_slots[s].model == 0 ||
                     !IsFiniteCoord(g_slots[s].x) ||
                     !IsFiniteCoord(g_slots[s].y) ||
                     !IsFiniteCoord(g_slots[s].z)))
                {
                    g_slots[s].valid = 0;
                }
            }
            return true;
        }
    }
    return false;
}

// ----------------------------------------------------------------------------
// Simple Optional PersonalVehicle.ini Reader (Zero WritePrivateProfile Stutter)
// ----------------------------------------------------------------------------
static void LoadOptionalConfigIni()
{
    InitStoragePaths();
    if (g_cfgPath[0] == '\0')
        return;

    HANDLE hCheck = CreateFileA(g_cfgPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hCheck == INVALID_HANDLE_VALUE)
    {
        const char* defaultIni =
            "[Settings]\r\n"
            "; Virtual-Key Codes: L = 76 (0x4C), N = 78 (0x4E), K = 75 (0x4B)\r\n"
            "ClaimKey=76\r\n"
            "DeliverKey=78\r\n"
            "LockKey=75\r\n"
            "EnableBlip=1\r\n"
            "EnableInsuranceFee=1\r\n"
            "InsuranceCost=500\r\n"
            "; AutoSaveOnExit: 0 = Always respawn at saved L Home Spot, 1 = Update spot when exiting car\r\n"
            "AutoSaveOnExit=0\r\n";

        HANDLE hNew = CreateFileA(g_cfgPath, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hNew != INVALID_HANDLE_VALUE)
        {
            DWORD w = 0;
            WriteFile(hNew, defaultIni, (DWORD)strlen(defaultIni), &w, NULL);
            CloseHandle(hNew);
        }
        return;
    }
    CloseHandle(hCheck);

    g_cfg.claimKey = (int)GetPrivateProfileIntA("Settings", "ClaimKey", 0x4C, g_cfgPath);
    g_cfg.deliverKey = (int)GetPrivateProfileIntA("Settings", "DeliverKey", 0x4E, g_cfgPath);
    g_cfg.lockKey = (int)GetPrivateProfileIntA("Settings", "LockKey", 0x4B, g_cfgPath);
    g_cfg.enableBlip = (int)GetPrivateProfileIntA("Settings", "EnableBlip", 1, g_cfgPath);
    g_cfg.enableInsuranceFee = (int)GetPrivateProfileIntA("Settings", "EnableInsuranceFee", 1, g_cfgPath);
    g_cfg.insuranceCost = (int)GetPrivateProfileIntA("Settings", "InsuranceCost", 500, g_cfgPath);
    g_cfg.autoSaveOnExit = (int)GetPrivateProfileIntA("Settings", "AutoSaveOnExit", 0, g_cfgPath);
}

// ----------------------------------------------------------------------------
// Crash-Guarded GTA V Native Helpers (SEH Protects Against Version Mismatches)
// ----------------------------------------------------------------------------
static void ShowNotification(const char* msg)
{
    if (!msg) return;
    __try
    {
        UI::_SET_NOTIFICATION_TEXT_ENTRY((char*)"STRING");
        UI::_ADD_TEXT_COMPONENT_STRING((char*)msg);
        UI::_DRAW_NOTIFICATION(FALSE, FALSE);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void SafePlaySound(const char* soundName, const char* soundSet)
{
    __try
    {
        AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)soundName, (char*)soundSet, TRUE);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static bool SafeIsMissionOrCutsceneActive()
{
    __try
    {
        if (GAMEPLAY::GET_MISSION_FLAG())
            return true;
        if (CUTSCENE::IS_CUTSCENE_PLAYING())
            return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

static int GetCurrentProtagonistSlot()
{
    __try
    {
        Ped ped = PLAYER::PLAYER_PED_ID();
        if (ped == 0 || !ENTITY::DOES_ENTITY_EXIST(ped))
            return -1;

        Hash model = ENTITY::GET_ENTITY_MODEL(ped);
        if (model == 0xD7114C9)  return 0; // player_zero (Michael)
        if (model == 0x9B22DBAF) return 1; // player_one  (Franklin)
        if (model == 0x9B810FA2) return 2; // player_two  (Trevor)
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return -1; // Wait until real protagonist ped is loaded!
}

static int GetProtagonistBlipColor(int slot)
{
    if (slot == 0) return 42; // Michael Blue
    if (slot == 1) return 43; // Franklin Green
    if (slot == 2) return 44; // Trevor Orange
    return 3;
}

// ----------------------------------------------------------------------------
// Blip Management (Entity Blip When Streamed In, Coordinate Blip When Far Away)
// ----------------------------------------------------------------------------
static void RemoveEntityBlip()
{
    __try
    {
        if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
            UI::REMOVE_BLIP(&g_entityBlip);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_entityBlip = 0;
}

static void RemoveCoordBlip()
{
    __try
    {
        if (g_coordBlip != 0 && UI::DOES_BLIP_EXIST(g_coordBlip))
            UI::REMOVE_BLIP(&g_coordBlip);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_coordBlip = 0;
}

static void RemoveAllBlips()
{
    RemoveEntityBlip();
    RemoveCoordBlip();
}

static int GetBlipSpriteForModel(DWORD model)
{
    __try
    {
        if (VEHICLE::IS_THIS_MODEL_A_BIKE(model) || VEHICLE::IS_THIS_MODEL_A_BICYCLE(model))
            return 226;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 225;
}

static void UpdateBlips(Ped playerPed, int slot)
{
    if (!g_cfg.enableBlip || slot < 0 || slot > 2 || !g_slots[slot].valid || g_isDestroyedState)
    {
        RemoveAllBlips();
        return;
    }

    SavedVehicleData& d = g_slots[slot];

    __try
    {
        if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
        {
            RemoveCoordBlip();

            // Hide blip while sitting inside Personal Vehicle (Native Story Mode behavior)
            if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, FALSE))
            {
                RemoveEntityBlip();
                return;
            }

            if (g_entityBlip == 0 || !UI::DOES_BLIP_EXIST(g_entityBlip))
            {
                g_entityBlip = UI::ADD_BLIP_FOR_ENTITY(g_activeVeh);
                if (g_entityBlip != 0)
                {
                    UI::SET_BLIP_SPRITE(g_entityBlip, GetBlipSpriteForModel(d.model));
                    UI::SET_BLIP_COLOUR(g_entityBlip, GetProtagonistBlipColor(slot));
                    UI::SET_BLIP_AS_SHORT_RANGE(g_entityBlip, FALSE);
                }
            }
        }
        else
        {
            RemoveEntityBlip();

            if (g_coordBlip == 0 || !UI::DOES_BLIP_EXIST(g_coordBlip))
            {
                g_coordBlip = UI::ADD_BLIP_FOR_COORD(d.x, d.y, d.z);
                if (g_coordBlip != 0)
                {
                    UI::SET_BLIP_SPRITE(g_coordBlip, GetBlipSpriteForModel(d.model));
                    UI::SET_BLIP_COLOUR(g_coordBlip, GetProtagonistBlipColor(slot));
                    UI::SET_BLIP_AS_SHORT_RANGE(g_coordBlip, FALSE);
                }
            }
            else
            {
                UI::SET_BLIP_COORDS(g_coordBlip, d.x, d.y, d.z);
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// ----------------------------------------------------------------------------
// Complete Visual & Performance Capture / Restore (100% SEH Crash-Guarded)
// ----------------------------------------------------------------------------
static void ApplyPersonalVehicleFlags(Vehicle veh, int doorsLocked)
{
    __try
    {
        if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
            return;

        if (!ENTITY::IS_ENTITY_A_MISSION_ENTITY(veh))
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh, TRUE, TRUE);

        VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, TRUE);
        VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, FALSE);
        VEHICLE::SET_VEHICLE_ALARM(veh, FALSE);

        // Lock state 1 = unlocked, 2 = locked (only locked when player is outside)
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, doorsLocked ? 2 : 1);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void CaptureVehicleData(Vehicle veh, SavedVehicleData& d, bool updateCoords)
{
    __try
    {
        if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
            return;

        d.valid = 1;
        d.model = ENTITY::GET_ENTITY_MODEL(veh);

        if (updateCoords)
        {
            Vector3 pos = ENTITY::GET_ENTITY_COORDS(veh, TRUE);
            if (IsFiniteCoord(pos.x) && IsFiniteCoord(pos.y) && IsFiniteCoord(pos.z))
            {
                d.x = pos.x;
                d.y = pos.y;
                d.z = pos.z;
                d.heading = ENTITY::GET_ENTITY_HEADING(veh);
            }
        }

        VEHICLE::GET_VEHICLE_COLOURS(veh, &d.primaryColor, &d.secondaryColor);
        VEHICLE::GET_VEHICLE_EXTRA_COLOURS(veh, &d.pearlColor, &d.wheelColor);

        d.mod1a = -1; d.mod1b = 0; d.mod1c = 0;
        d.mod2a = -1; d.mod2b = 0;
        __try
        {
            VEHICLE::GET_VEHICLE_MOD_COLOR_1(veh, &d.mod1a, &d.mod1b, &d.mod1c);
            VEHICLE::GET_VEHICLE_MOD_COLOR_2(veh, &d.mod2a, &d.mod2b);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}

        d.hasCustomPrimary = (VEHICLE::GET_IS_VEHICLE_PRIMARY_COLOUR_CUSTOM(veh) != 0) ? 1 : 0;
        if (d.hasCustomPrimary)
            VEHICLE::GET_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh, &d.customPrimR, &d.customPrimG, &d.customPrimB);

        d.hasCustomSecondary = (VEHICLE::GET_IS_VEHICLE_SECONDARY_COLOUR_CUSTOM(veh) != 0) ? 1 : 0;
        if (d.hasCustomSecondary)
            VEHICLE::GET_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh, &d.customSecR, &d.customSecG, &d.customSecB);

        d.wheelType = VEHICLE::GET_VEHICLE_WHEEL_TYPE(veh);
        d.windowTint = VEHICLE::GET_VEHICLE_WINDOW_TINT(veh);
        d.plateIndex = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh);

        const char* rawPlate = NULL;
        __try { rawPlate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(veh); }
        __except (EXCEPTION_EXECUTE_HANDLER) { rawPlate = NULL; }
        SanitizePlate(rawPlate, d.plateText);

        d.livery = -1;
        __try { d.livery = VEHICLE::GET_VEHICLE_LIVERY(veh); }
        __except (EXCEPTION_EXECUTE_HANDLER) { d.livery = -1; }

        d.bulletproofTires = (VEHICLE::GET_VEHICLE_TYRES_CAN_BURST(veh) == 0) ? 1 : 0;
        d.customTires = (VEHICLE::GET_VEHICLE_MOD_VARIATION(veh, 23) != 0) ? 1 : 0;
        d.customRearTires = (VEHICLE::GET_VEHICLE_MOD_VARIATION(veh, 24) != 0) ? 1 : 0;

        d.turbo = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 18) != 0) ? 1 : 0;
        d.tireSmokeToggle = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 20) != 0) ? 1 : 0;
        d.xenon = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 22) != 0) ? 1 : 0;
        VEHICLE::GET_VEHICLE_TYRE_SMOKE_COLOR(veh, &d.smokeR, &d.smokeG, &d.smokeB);

        for (int i = 0; i < 50; i++)
            d.mods[i] = VEHICLE::GET_VEHICLE_MOD(veh, i);

        for (int i = 1; i <= 14; i++)
        {
            if (VEHICLE::DOES_EXTRA_EXIST(veh, i))
                d.extras[i] = VEHICLE::IS_VEHICLE_EXTRA_TURNED_ON(veh, i) ? 1 : 0;
            else
                d.extras[i] = -1;
        }

        d.convertibleState = -1;
        __try
        {
            if (VEHICLE::IS_VEHICLE_A_CONVERTIBLE(veh, FALSE))
                d.convertibleState = VEHICLE::GET_CONVERTIBLE_ROOF_STATE(veh);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { d.convertibleState = -1; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void ApplyVehicleData(Vehicle veh, const SavedVehicleData& d)
{
    __try
    {
        if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
            return;

        VEHICLE::SET_VEHICLE_MOD_KIT(veh, 0);

        // Extras first before body mods
        for (int i = 1; i <= 14; i++)
        {
            if (d.extras[i] != -1 && VEHICLE::DOES_EXTRA_EXIST(veh, i))
                VEHICLE::SET_VEHICLE_EXTRA(veh, i, (d.extras[i] == 1) ? 0 : 1);
        }

        // Wheel type MUST be applied before slots 23 & 24
        if (d.wheelType >= 0 && d.wheelType <= 15)
            VEHICLE::SET_VEHICLE_WHEEL_TYPE(veh, d.wheelType);

        // Apply all 50 mod slots with strict bounds checking
        for (int i = 0; i < 50; i++)
        {
            if (i == 18 || i == 20 || i == 22)
                continue;

            if (d.mods[i] >= 0)
            {
                int maxMods = VEHICLE::GET_NUM_VEHICLE_MODS(veh, i);
                if (maxMods > 0 && d.mods[i] < maxMods)
                {
                    BOOL customVar = FALSE;
                    if (i == 23) customVar = d.customTires ? TRUE : FALSE;
                    if (i == 24) customVar = d.customRearTires ? TRUE : FALSE;
                    VEHICLE::SET_VEHICLE_MOD(veh, i, d.mods[i], customVar);
                }
            }
        }

        VEHICLE::TOGGLE_VEHICLE_MOD(veh, 18, d.turbo ? TRUE : FALSE);
        VEHICLE::TOGGLE_VEHICLE_MOD(veh, 20, d.tireSmokeToggle ? TRUE : FALSE);
        VEHICLE::TOGGLE_VEHICLE_MOD(veh, 22, d.xenon ? TRUE : FALSE);

        // Apply paint finishes & colors in exact order so custom RGB & pearlescent stick
        __try
        {
            if (d.mod1a >= 0 && d.mod1a <= 6)
                VEHICLE::SET_VEHICLE_MOD_COLOR_1(veh, d.mod1a, d.mod1b, d.mod1c);
            if (d.mod2a >= 0 && d.mod2a <= 6)
                VEHICLE::SET_VEHICLE_MOD_COLOR_2(veh, d.mod2a, d.mod2b);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}

        VEHICLE::SET_VEHICLE_COLOURS(veh, d.primaryColor, d.secondaryColor);

        if (d.hasCustomPrimary)
            VEHICLE::SET_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh, d.customPrimR, d.customPrimG, d.customPrimB);

        if (d.hasCustomSecondary)
            VEHICLE::SET_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh, d.customSecR, d.customSecG, d.customSecB);

        // Re-apply pearlescent & wheel color LAST because SET_VEHICLE_COLOURS/MOD_COLOR resets pearl!
        VEHICLE::SET_VEHICLE_EXTRA_COLOURS(veh, d.pearlColor, d.wheelColor);

        if (d.windowTint >= 0 && d.windowTint <= 6)
            VEHICLE::SET_VEHICLE_WINDOW_TINT(veh, d.windowTint);

        if (d.plateIndex >= 0 && d.plateIndex <= 5)
            VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, d.plateIndex);

        char cleanPlate[16];
        SanitizePlate(d.plateText, cleanPlate);
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT(veh, cleanPlate);

        __try
        {
            int livCount = VEHICLE::GET_VEHICLE_LIVERY_COUNT(veh);
            if (livCount > 0 && d.livery >= 0 && d.livery < livCount)
                VEHICLE::SET_VEHICLE_LIVERY(veh, d.livery);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}

        VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(veh, d.bulletproofTires ? FALSE : TRUE);
        VEHICLE::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, d.smokeR, d.smokeG, d.smokeB);

        __try
        {
            if (d.convertibleState == 1 || d.convertibleState == 2)
            {
                if (VEHICLE::IS_VEHICLE_A_CONVERTIBLE(veh, FALSE))
                    VEHICLE::LOWER_CONVERTIBLE_ROOF(veh, TRUE);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}

        VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
        VEHICLE::SET_VEHICLE_FIXED(veh);
        ApplyPersonalVehicleFlags(veh, d.doorsLocked);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// ----------------------------------------------------------------------------
// Anti-Duplication, Safe Despawn, and Ground-Collision Verified Spawning
// ----------------------------------------------------------------------------
static void SafeDeleteActiveVehicle()
{
    RemoveEntityBlip();
    __try
    {
        if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
        {
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_activeVeh, TRUE, TRUE);
            VEHICLE::DELETE_VEHICLE(&g_activeVeh);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_activeVeh = 0;
    g_wasInActiveVeh = false;
}

static Vehicle FindExistingMatchingVehicleNear(DWORD model, const char* expectedPlate, float x, float y, float z)
{
    Vehicle found = 0;
    __try
    {
        Vehicle nearVeh = VEHICLE::GET_CLOSEST_VEHICLE(x, y, z, 6.0f, model, 71);
        if (nearVeh != 0 && ENTITY::DOES_ENTITY_EXIST(nearVeh) && !ENTITY::IS_ENTITY_DEAD(nearVeh))
        {
            const char* p = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(nearVeh);
            char cleanP[16], cleanExp[16];
            SanitizePlate(p, cleanP);
            SanitizePlate(expectedPlate, cleanExp);
            if (_stricmp(cleanP, cleanExp) == 0)
                found = nearVeh;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { found = 0; }
    return found;
}

static bool RequestModelSafely(DWORD model)
{
    bool valid = false;
    __try
    {
        valid = (STREAMING::IS_MODEL_IN_CDIMAGE(model) != 0 && STREAMING::IS_MODEL_A_VEHICLE(model) != 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { valid = false; }

    if (!valid)
        return false;

    __try { STREAMING::REQUEST_MODEL(model); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }

    DWORD start = GetTickCount();
    while (true)
    {
        bool loaded = false;
        __try { loaded = (STREAMING::HAS_MODEL_LOADED(model) != 0); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }

        if (loaded)
            return true;

        if (GetTickCount() - start > 4500)
            return false;

        WAIT(0);
    }
}

static bool SpawnSavedVehicleAt(int slot, float spawnX, float spawnY, float spawnZ, float spawnHeading, bool checkDuplicate)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid)
        return false;

    SavedVehicleData& d = g_slots[slot];
    if (d.model == 0 || !IsFiniteCoord(spawnX) || !IsFiniteCoord(spawnY) || !IsFiniteCoord(spawnZ))
        return false;

    // Anti-duplication check at target coordinates
    if (checkDuplicate)
    {
        Vehicle dup = FindExistingMatchingVehicleNear(d.model, d.plateText, spawnX, spawnY, spawnZ);
        if (dup != 0)
        {
            g_activeVeh = dup;
            ApplyVehicleData(g_activeVeh, d);
            return true;
        }
    }

    if (!RequestModelSafely(d.model))
        return false;

    // Request collision at target coordinates and wait briefly so roads/garages load
    __try { STREAMING::REQUEST_COLLISION_AT_COORD(spawnX, spawnY, spawnZ); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}

    float finalZ = spawnZ;
    for (int attempt = 0; attempt < 15; attempt++)
    {
        float groundZ = 0.0f;
        BOOL foundGround = FALSE;
        __try
        {
            foundGround = GAMEPLAY::GET_GROUND_Z_FOR_3D_COORD(spawnX, spawnY, spawnZ + 2.5f, &groundZ, FALSE);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { foundGround = FALSE; }

        if (foundGround && fabs(groundZ - spawnZ) < 6.0f)
        {
            finalZ = groundZ + 0.15f;
            break;
        }
        WAIT(0);
    }

    Vehicle veh = 0;
    __try
    {
        GAMEPLAY::CLEAR_AREA_OF_VEHICLES(spawnX, spawnY, finalZ, 3.2f, FALSE, FALSE, FALSE, FALSE, FALSE);
        veh = VEHICLE::CREATE_VEHICLE(d.model, spawnX, spawnY, finalZ, spawnHeading, TRUE, TRUE);
        STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(d.model);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { veh = 0; }

    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return false;

    __try
    {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(veh, spawnX, spawnY, finalZ, FALSE, FALSE, TRUE);
        ENTITY::SET_ENTITY_HEADING(veh, spawnHeading);
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(veh);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}

    ApplyVehicleData(veh, d);
    g_activeVeh = veh;
    g_isDestroyedState = false;
    g_wreckTime = 0;
    return true;
}

// ----------------------------------------------------------------------------
// Visual Feedback, Claim/Release, Door Lock, & Mechanic / Mors Mutual Delivery
// ----------------------------------------------------------------------------
static void FlashLightsAndChirp(Vehicle veh, bool chirpHorn)
{
    __try
    {
        if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
            return;
        VEHICLE::SET_VEHICLE_LIGHTS(veh, 2);
        if (chirpHorn)
            VEHICLE::START_VEHICLE_HORN(veh, 120, GAMEPLAY::GET_HASH_KEY((char*)"HELDDOWN"), FALSE);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}

    WAIT(140);

    __try
    {
        if (veh != 0 && ENTITY::DOES_ENTITY_EXIST(veh))
            VEHICLE::SET_VEHICLE_LIGHTS(veh, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static bool IsVehicleDestroyedOrSunk(Vehicle veh)
{
    __try
    {
        if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
            return false;
        if (ENTITY::IS_ENTITY_DEAD(veh))
            return true;
        if (VEHICLE::GET_VEHICLE_ENGINE_HEALTH(veh) <= -3990.0f)
            return true;
        if (ENTITY::IS_ENTITY_IN_WATER(veh) && !VEHICLE::IS_VEHICLE_DRIVEABLE(veh, FALSE))
            return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

static void ClaimVehicleForSlot(int slot, Vehicle veh)
{
    if (slot < 0 || slot > 2 || veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    if (g_activeVeh != 0 && g_activeVeh != veh)
    {
        RemoveEntityBlip();
        __try
        {
            if (ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            {
                VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
                ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    g_activeVeh = veh;
    g_isDestroyedState = false;
    g_wreckTime = 0;

    g_slots[slot].doorsLocked = 0;
    ApplyPersonalVehicleFlags(g_activeVeh, 0);
    CaptureVehicleData(g_activeVeh, g_slots[slot], true);
    bool diskOk = SaveAllSlotsToDisk();

    SafePlaySound("CONFIRM_BEEP", "HUD_MINI_GAME_SOUNDSET");
    FlashLightsAndChirp(g_activeVeh, false);

    if (diskOk)
        ShowNotification("~b~Personal Vehicle~s~ saved permanently at this Home Spot.");
    else
        ShowNotification("~r~Warning:~s~ Vehicle claimed in memory, but disk write was blocked!");
}

static void ReleaseVehicleForSlot(int slot)
{
    if (slot < 0 || slot > 2)
        return;

    RemoveAllBlips();
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        FlashLightsAndChirp(g_activeVeh, false);
        __try
        {
            VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    g_activeVeh = 0;
    g_wasInActiveVeh = false;
    g_isDestroyedState = false;
    g_wreckTime = 0;

    memset(&g_slots[slot], 0, sizeof(SavedVehicleData));
    SaveAllSlotsToDisk();

    SafePlaySound("CANCEL", "HUD_MINI_GAME_SOUNDSET");
    ShowNotification("~y~Personal Vehicle~s~ removed.");
}

static void ToggleDoorLocks(Ped playerPed, int slot)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid)
        return;

    if (g_activeVeh == 0 || !ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        ShowNotification("Move closer to your ~b~Personal Vehicle~s~ to use the keyfob.");
        return;
    }

    // Never trap the player inside by locking while seated
    if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, FALSE))
    {
        g_slots[slot].doorsLocked = 0;
        ApplyPersonalVehicleFlags(g_activeVeh, 0);
        SaveAllSlotsToDisk();
        ShowNotification("~g~Personal Vehicle~s~ unlocked.");
        return;
    }

    g_slots[slot].doorsLocked = g_slots[slot].doorsLocked ? 0 : 1;
    ApplyPersonalVehicleFlags(g_activeVeh, g_slots[slot].doorsLocked);
    SaveAllSlotsToDisk();

    FlashLightsAndChirp(g_activeVeh, true);
    if (g_slots[slot].doorsLocked)
        ShowNotification("~r~Personal Vehicle~s~ doors locked.");
    else
        ShowNotification("~g~Personal Vehicle~s~ doors unlocked.");
}

static bool DeductMorsInsuranceFee(int slot, int cost)
{
    if (cost <= 0)
        return true;

    const char* statNames[3] = { "SP0_TOTAL_CASH", "SP1_TOTAL_CASH", "SP2_TOTAL_CASH" };
    if (slot < 0 || slot > 2)
        return true;

    __try
    {
        Hash statHash = GAMEPLAY::GET_HASH_KEY((char*)statNames[slot]);
        int cash = 0;
        if (STATS::STAT_GET_INT(statHash, &cash, -1))
        {
            if (cash < cost)
                return false;
            STATS::STAT_SET_INT(statHash, cash - cost, TRUE);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return true;
}

static void DeliverPersonalVehicleByMechanic(Ped playerPed, int slot)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid)
    {
        ShowNotification("No saved ~b~Personal Vehicle~s~ for this character.");
        return;
    }

    if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, FALSE))
    {
        ShowNotification("Step out on foot to request ~b~Mechanic Delivery~s~.");
        return;
    }

    bool needsInsurance = g_isDestroyedState || (g_activeVeh != 0 && IsVehicleDestroyedOrSunk(g_activeVeh));
    if (needsInsurance && g_cfg.enableInsuranceFee && g_cfg.insuranceCost > 0)
    {
        if (!DeductMorsInsuranceFee(slot, g_cfg.insuranceCost))
        {
            char msg[96];
            sprintf_s(msg, "~r~Mors Mutual:~s~ Insufficient funds ($%d required).", g_cfg.insuranceCost);
            ShowNotification(msg);
            return;
        }
    }

    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, TRUE);
    Vector3 outPos = { pPos.x + 12.0f, pPos.y + 12.0f, pPos.z };
    float outHeading = ENTITY::GET_ENTITY_HEADING(playerPed);

    // Find valid road node ~20m behind camera/player
    __try
    {
        Vector3 camRot = CAM::GET_GAMEPLAY_CAM_ROT(2);
        float rad = camRot.z * 0.0174532925f;
        float behindX = pPos.x + sinf(rad) * 22.0f;
        float behindY = pPos.y - cosf(rad) * 22.0f;

        Vector3 nodePos = { 0, 0, 0 };
        float nodeHeading = 0.0f;
        if (PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(behindX, behindY, pPos.z, &nodePos, &nodeHeading, 1, 3.0f, 0))
        {
            float d = CalcDist3D(pPos.x, pPos.y, pPos.z, nodePos.x, nodePos.y, nodePos.z);
            if (d >= 5.0f && d <= 120.0f)
            {
                outPos = nodePos;
                outHeading = nodeHeading;
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}

    // Always unlock doors on Mechanic delivery & delete previous distant instance first
    g_slots[slot].doorsLocked = 0;
    SafeDeleteActiveVehicle();

    if (SpawnSavedVehicleAt(slot, outPos.x, outPos.y, outPos.z, outHeading, false))
    {
        SafePlaySound("CONFIRM_BEEP", "HUD_MINI_GAME_SOUNDSET");
        if (needsInsurance && g_cfg.enableInsuranceFee && g_cfg.insuranceCost > 0)
        {
            char msg[112];
            sprintf_s(msg, "~b~Mors Mutual & Mechanic:~s~ Repaired & delivered (-$%d).", g_cfg.insuranceCost);
            ShowNotification(msg);
        }
        else
        {
            ShowNotification("~b~Mechanic:~s~ Personal Vehicle delivered nearby.");
        }
    }
    else
    {
        ShowNotification("~r~Mechanic:~s~ Could not deliver to this area.");
    }
}

// ----------------------------------------------------------------------------
// Main Script Loop
// ----------------------------------------------------------------------------
void ScriptMain()
{
    memset(g_slots, 0, sizeof(g_slots));
    InitStoragePaths();
    LoadOptionalConfigIni();
    LoadAllSlotsFromDisk();

    // Wait safely until Story Mode finishes loading and a real protagonist is active
    while (true)
    {
        WAIT(500);
        bool ready = false;
        __try
        {
            Player pl = PLAYER::PLAYER_ID();
            Ped ped = PLAYER::PLAYER_PED_ID();
            if (PLAYER::IS_PLAYER_PLAYING(pl) &&
                ped != 0 &&
                ENTITY::DOES_ENTITY_EXIST(ped) &&
                !ENTITY::IS_ENTITY_DEAD(ped) &&
                GetCurrentProtagonistSlot() >= 0)
            {
                ready = true;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { ready = false; }

        if (ready)
            break;
    }

    // Re-read disk once Story Mode save finishes initializing
    WAIT(1500);
    LoadAllSlotsFromDisk();

    while (true)
    {
        WAIT(0);

        Player player = 0;
        Ped playerPed = 0;
        bool pedValid = false;

        __try
        {
            player = PLAYER::PLAYER_ID();
            playerPed = PLAYER::PLAYER_PED_ID();
            pedValid = (playerPed != 0 && ENTITY::DOES_ENTITY_EXIST(playerPed));
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { pedValid = false; }

        if (!pedValid)
            continue;

        // Track Wasted or Busted
        bool deadOrBusted = false;
        __try
        {
            deadOrBusted = (ENTITY::IS_ENTITY_DEAD(playerPed) != 0) ||
                           (PLAYER::IS_PLAYER_BEING_ARRESTED(player, TRUE) != 0);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { deadOrBusted = false; }

        if (deadOrBusted)
        {
            g_wasDeadOrArrested = true;
            continue;
        }

        int slot = GetCurrentProtagonistSlot();
        if (slot < 0)
            continue;

        // Periodically verify disk data if user loaded a save game mid-session
        DWORD now = GetTickCount();
        if (now - g_lastDiskVerify > 5000)
        {
            g_lastDiskVerify = now;
            if (!g_slots[0].valid && !g_slots[1].valid && !g_slots[2].valid)
                LoadAllSlotsFromDisk();
        }

        // Character switch handling (Michael <-> Franklin <-> Trevor)
        if (slot != g_activeSlot)
        {
            SafeDeleteActiveVehicle();
            RemoveAllBlips();
            g_activeSlot = slot;
            g_isDestroyedState = false;
            g_wreckTime = 0;
            g_lastStreamCheck = 0;
        }

        // After Wasted / Busted recovery, clean up distant car so it resets cleanly at Home Spot
        if (g_wasDeadOrArrested)
        {
            g_wasDeadOrArrested = false;
            WAIT(1200);
            SafeDeleteActiveVehicle();
            g_isDestroyedState = false;
            g_wreckTime = 0;
            g_lastStreamCheck = 0;
            continue;
        }

        bool missionOrCutscene = SafeIsMissionOrCutsceneActive();

        // Manage saved Personal Vehicle for active character
        if (g_slots[slot].valid)
        {
            SavedVehicleData& d = g_slots[slot];

            // Auto-unlock doors if player is near & locked doors would block entry, OR let player toggle with K
            if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            {
                if (IsVehicleDestroyedOrSunk(g_activeVeh))
                {
                    RemoveAllBlips();
                    if (!g_isDestroyedState)
                    {
                        g_isDestroyedState = true;
                        g_wreckTime = now;
                        ShowNotification("~r~Personal Vehicle~s~ destroyed! It will respawn at Home (or press ~b~N~s~ for Mors Mutual).");
                    }
                    else
                    {
                        Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, TRUE);
                        Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, TRUE);
                        float distWreck = CalcDist3D(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);

                        if (!PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, FALSE) &&
                            (distWreck > 65.0f || (now - g_wreckTime > 18000)))
                        {
                            SafeDeleteActiveVehicle();
                            g_isDestroyedState = false;
                            g_wreckTime = 0;
                        }
                    }
                }
                else
                {
                    // Ensure Rockstar garage/world cleanup never strips mission entity protection
                    if (!missionOrCutscene && !ENTITY::IS_ENTITY_A_MISSION_ENTITY(g_activeVeh))
                        ApplyPersonalVehicleFlags(g_activeVeh, d.doorsLocked);

                    bool inVehNow = (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, FALSE) != 0);

                    // Auto-unlock while player is inside
                    if (inVehNow && d.doorsLocked)
                    {
                        d.doorsLocked = 0;
                        ApplyPersonalVehicleFlags(g_activeVeh, 0);
                    }

                    // Auto-save LS Customs upgrades & paint when stepping out!
                    // Updates Home coordinates ONLY if AutoSaveOnExit=1 in PersonalVehicle.ini.
                    if (g_wasInActiveVeh && !inVehNow)
                    {
                        CaptureVehicleData(g_activeVeh, d, g_cfg.autoSaveOnExit != 0);
                        SaveAllSlotsToDisk();
                    }
                    g_wasInActiveVeh = inVehNow;

                    // Distance-based streaming (>250m despawn only if vehicle is parked near Home Spot)
                    if (!missionOrCutscene && !inVehNow && (now - g_lastStreamCheck > 1000))
                    {
                        g_lastStreamCheck = now;
                        Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, TRUE);
                        Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, TRUE);
                        float distPlayerToCar = CalcDist3D(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);
                        float distCarToHome = CalcDist3D(vPos.x, vPos.y, vPos.z, d.x, d.y, d.z);

                        // Despawn cleanly when >250m away & parked at home so it never falls into unloaded void
                        if (distPlayerToCar > 250.0f && distCarToHome < 15.0f)
                        {
                            SafeDeleteActiveVehicle();
                        }
                    }
                }
            }
            else
            {
                // Vehicle is currently streamed out: spawn at Home Spot when player comes within 180m
                g_wasInActiveVeh = false;
                if (!missionOrCutscene && !g_isDestroyedState && (now - g_lastStreamCheck > 800))
                {
                    g_lastStreamCheck = now;
                    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, TRUE);
                    float distToHome = CalcDist3D(pPos.x, pPos.y, pPos.z, d.x, d.y, d.z);
                    if (distToHome <= 180.0f)
                    {
                        SpawnSavedVehicleAt(slot, d.x, d.y, d.z, d.heading, true);
                    }
                }
            }

            UpdateBlips(playerPed, slot);
        }
        else
        {
            RemoveAllBlips();
        }

        // Ignore hotkeys while pause menu or cutscenes are active
        bool pauseActive = false;
        __try { pauseActive = (UI::IS_PAUSE_MENU_ACTIVE() != 0); }
        __except (EXCEPTION_EXECUTE_HANDLER) { pauseActive = false; }
        if (pauseActive || missionOrCutscene)
            continue;

        // 1. CLAIM / RELEASE KEY ('L' = 0x4C by default) - Works inside OR within 5m outside
        bool claimDown = (GetAsyncKeyState(g_cfg.claimKey) & 0x8000) != 0;
        if (claimDown && !g_claimWasDown)
        {
            g_claimWasDown = true;
            Vehicle targetVeh = 0;

            __try
            {
                if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, FALSE))
                {
                    targetVeh = PED::GET_VEHICLE_PED_IS_IN(playerPed, FALSE);
                }
                else
                {
                    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, TRUE);
                    targetVeh = VEHICLE::GET_CLOSEST_VEHICLE(pPos.x, pPos.y, pPos.z, 5.0f, 0, 71);

                    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
                    {
                        Vector3 aPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, TRUE);
                        if (CalcDist3D(pPos.x, pPos.y, pPos.z, aPos.x, aPos.y, aPos.z) <= 5.5f)
                            targetVeh = g_activeVeh;
                    }
                }
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { targetVeh = 0; }

            if (targetVeh != 0 && ENTITY::DOES_ENTITY_EXIST(targetVeh) && !IsVehicleDestroyedOrSunk(targetVeh))
            {
                if (g_slots[slot].valid && targetVeh == g_activeVeh)
                    ReleaseVehicleForSlot(slot);
                else
                    ClaimVehicleForSlot(slot, targetVeh);
            }
        }
        else if (!claimDown)
        {
            g_claimWasDown = false;
        }

        // 2. MECHANIC DELIVERY & MORS MUTUAL KEY ('N' = 0x4E by default)
        bool deliverDown = (GetAsyncKeyState(g_cfg.deliverKey) & 0x8000) != 0;
        if (deliverDown && !g_deliverWasDown)
        {
            g_deliverWasDown = true;
            DeliverPersonalVehicleByMechanic(playerPed, slot);
        }
        else if (!deliverDown)
        {
            g_deliverWasDown = false;
        }

        // 3. KEYFOB DOOR LOCK KEY ('K' = 0x4B by default)
        bool lockDown = (GetAsyncKeyState(g_cfg.lockKey) & 0x8000) != 0;
        if (lockDown && !g_lockWasDown)
        {
            g_lockWasDown = true;
            ToggleDoorLocks(playerPed, slot);
        }
        else if (!lockDown)
        {
            g_lockWasDown = false;
        }
    }
}
