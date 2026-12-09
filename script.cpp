#include "script.h"
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#pragma comment(lib, "shell32.lib")

#define PV_MAGIC 0x50565338UL // 'PVS8'
#define PV_VERSION 8UL

#pragma pack(push, 1)
struct SavedVehicleSlot
{
    DWORD valid;
    DWORD model;
    float homeX;
    float homeY;
    float homeZ;
    float homeHeading;

    int primaryColor;
    int secondaryColor;
    int pearlColor;
    int wheelColor;
    int mod1a;
    int mod1b;
    int mod1c;
    int mod2a;
    int mod2b;

    int hasCustomPrimary;
    int customPrimR;
    int customPrimG;
    int customPrimB;

    int hasCustomSecondary;
    int customSecR;
    int customSecG;
    int customSecB;

    int wheelType;
    int windowTint;
    int plateIndex;
    char plateText[16];
    int livery;
    int roofState;

    int bulletproofTires;
    int customTires;
    int customRearTires;
    int turbo;
    int xenon;
    int tireSmokeToggle;
    int smokeR;
    int smokeG;
    int smokeB;

    int doorsLocked;
    int mods[50];
    int extras[15];
};

struct SaveFileHeader
{
    DWORD magic;
    DWORD version;
    DWORD checksum;
    SavedVehicleSlot slots[3];
};
#pragma pack(pop)

struct ModConfig
{
    int claimKey;
    int deliverKey;
    int lockKey;
    bool enableBlip;
    bool enableInsuranceFee;
    int insuranceCost;
    bool autoSaveOnExit;
};

static SavedVehicleSlot g_slots[3];
static ModConfig g_cfg;

static Vehicle g_activeVeh = 0;
static Blip g_entityBlip = 0;
static Blip g_coordBlip = 0;
static int g_activeSlot = -1;

static bool g_claimWasDown = false;
static bool g_deliverWasDown = false;
static bool g_lockWasDown = false;
static bool g_wasPlayerInActiveVeh = false;
static bool g_wasDeadOrArrested = false;
static DWORD g_wreckTime = 0;

// Non-blocking async vehicle spawner state (zero inner WAIT loops!)
static bool g_spawnPending = false;
static DWORD g_spawnModel = 0;
static float g_spawnX = 0.0f;
static float g_spawnY = 0.0f;
static float g_spawnZ = 0.0f;
static float g_spawnHeading = 0.0f;
static int g_spawnSlot = -1;
static DWORD g_spawnReqTick = 0;
static bool g_spawnNotify = false;

static char g_savePaths[4][MAX_PATH];
static int g_numSavePaths = 0;
static char g_iniPath[MAX_PATH] = { 0 };

// Startup readiness timer (ensures player controls & wakeup finishes cleanly)
static DWORD g_controlReadySince = 0;
static bool g_initialReadyDone = false;

static DWORD ComputeFNV1a(const unsigned char* data, size_t len)
{
    DWORD hash = 2166136261UL;
    for (size_t i = 0; i < len; i++)
    {
        hash ^= (DWORD)data[i];
        hash *= 16777619UL;
    }
    return hash;
}

static bool CanWriteInFolder(const char* folderPath)
{
    if (!folderPath || !folderPath[0])
        return false;

    char testFile[MAX_PATH];
    sprintf_s(testFile, sizeof(testFile), "%s\\pv_write_test.tmp", folderPath);
    HANDLE h = CreateFileA(
        testFile, GENERIC_WRITE, FILE_SHARE_READ, NULL,
        CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL
    );
    if (h == INVALID_HANDLE_VALUE)
        return false;

    CloseHandle(h);
    return true;
}

static void AddSaveCandidateFolder(const char* folder)
{
    if (!folder || !folder[0] || g_numSavePaths >= 4)
        return;

    CreateDirectoryA(folder, NULL);
    if (!CanWriteInFolder(folder))
        return;

    char fullBin[MAX_PATH];
    sprintf_s(fullBin, sizeof(fullBin), "%s\\PersonalVehicle_SaveV8.bin", folder);

    for (int i = 0; i < g_numSavePaths; i++)
    {
        if (_stricmp(g_savePaths[i], fullBin) == 0)
            return;
    }

    strcpy_s(g_savePaths[g_numSavePaths], MAX_PATH, fullBin);
    g_numSavePaths++;

    if (g_iniPath[0] == '\0')
    {
        sprintf_s(g_iniPath, sizeof(g_iniPath), "%s\\PersonalVehicle.ini", folder);
    }
}

static void InitStoragePaths()
{
    if (g_numSavePaths > 0)
        return;

    // 1. Exact .asi folder
    if (g_hModule != NULL)
    {
        char modDir[MAX_PATH] = { 0 };
        if (GetModuleFileNameA(g_hModule, modDir, MAX_PATH) > 0)
        {
            char* slash = strrchr(modDir, '\\');
            if (slash)
            {
                *slash = '\0';
                AddSaveCandidateFolder(modDir);
            }
        }
    }

    // 2. GTA5.exe folder
    {
        char exeDir[MAX_PATH] = { 0 };
        if (GetModuleFileNameA(NULL, exeDir, MAX_PATH) > 0)
        {
            char* slash = strrchr(exeDir, '\\');
            if (slash)
            {
                *slash = '\0';
                AddSaveCandidateFolder(exeDir);
            }
        }
    }

    // 3. Documents\Rockstar Games\GTA V
    {
        char docs[MAX_PATH] = { 0 };
        if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, docs)))
        {
            char gtaDocs[MAX_PATH];
            sprintf_s(gtaDocs, sizeof(gtaDocs), "%s\\Rockstar Games\\GTA V", docs);
            CreateDirectoryA(gtaDocs, NULL);
            AddSaveCandidateFolder(gtaDocs);
        }
    }

    // 4. AppData\Roaming\GTA5_PersonalVehicle
    {
        char appData[MAX_PATH] = { 0 };
        if (GetEnvironmentVariableA("APPDATA", appData, MAX_PATH) > 0)
        {
            char pvApp[MAX_PATH];
            sprintf_s(pvApp, sizeof(pvApp), "%s\\GTA5_PersonalVehicle", appData);
            CreateDirectoryA(pvApp, NULL);
            AddSaveCandidateFolder(pvApp);
        }
    }
}

static void LoadOrCreateConfig()
{
    InitStoragePaths();

    g_cfg.claimKey = 0x4C;   // 'L'
    g_cfg.deliverKey = 0x4E; // 'N'
    g_cfg.lockKey = 0x4B;    // 'K'
    g_cfg.enableBlip = true;
    g_cfg.enableInsuranceFee = true;
    g_cfg.insuranceCost = 500;
    g_cfg.autoSaveOnExit = false; // Keep Home Spot strictly where L was pressed unless enabled

    if (g_iniPath[0] == '\0')
        return;

    DWORD attr = GetFileAttributesA(g_iniPath);
    if (attr == INVALID_FILE_ATTRIBUTES)
    {
        WritePrivateProfileStringA("Settings", "ClaimKey", "76", g_iniPath);
        WritePrivateProfileStringA("Settings", "DeliverKey", "78", g_iniPath);
        WritePrivateProfileStringA("Settings", "LockKey", "75", g_iniPath);
        WritePrivateProfileStringA("Settings", "EnableBlip", "1", g_iniPath);
        WritePrivateProfileStringA("Settings", "EnableInsuranceFee", "1", g_iniPath);
        WritePrivateProfileStringA("Settings", "InsuranceCost", "500", g_iniPath);
        WritePrivateProfileStringA("Settings", "AutoSaveOnExit", "0", g_iniPath);
        WritePrivateProfileStringA(NULL, NULL, NULL, g_iniPath);
        return;
    }

    g_cfg.claimKey = (int)GetPrivateProfileIntA("Settings", "ClaimKey", 0x4C, g_iniPath);
    g_cfg.deliverKey = (int)GetPrivateProfileIntA("Settings", "DeliverKey", 0x4E, g_iniPath);
    g_cfg.lockKey = (int)GetPrivateProfileIntA("Settings", "LockKey", 0x4B, g_iniPath);
    g_cfg.enableBlip = (GetPrivateProfileIntA("Settings", "EnableBlip", 1, g_iniPath) != 0);
    g_cfg.enableInsuranceFee = (GetPrivateProfileIntA("Settings", "EnableInsuranceFee", 1, g_iniPath) != 0);
    g_cfg.insuranceCost = (int)GetPrivateProfileIntA("Settings", "InsuranceCost", 500, g_iniPath);
    g_cfg.autoSaveOnExit = (GetPrivateProfileIntA("Settings", "AutoSaveOnExit", 0, g_iniPath) != 0);
}

static bool SaveSlotsToDisk()
{
    InitStoragePaths();
    if (g_numSavePaths == 0)
        return false;

    SaveFileHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = PV_MAGIC;
    hdr.version = PV_VERSION;
    memcpy(hdr.slots, g_slots, sizeof(g_slots));
    hdr.checksum = ComputeFNV1a((const unsigned char*)hdr.slots, sizeof(hdr.slots));

    bool anySuccess = false;
    for (int i = 0; i < g_numSavePaths; i++)
    {
        HANDLE h = CreateFileA(
            g_savePaths[i], GENERIC_WRITE, FILE_SHARE_READ, NULL,
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, NULL
        );
        if (h != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            BOOL ok = WriteFile(h, &hdr, (DWORD)sizeof(hdr), &written, NULL);
            FlushFileBuffers(h);
            CloseHandle(h);
            if (ok && written == (DWORD)sizeof(hdr))
                anySuccess = true;
        }
    }
    return anySuccess;
}

static bool LoadSlotsFromDisk()
{
    InitStoragePaths();
    memset(g_slots, 0, sizeof(g_slots));

    for (int s = 0; s < 3; s++)
    {
        for (int m = 0; m < 50; m++) g_slots[s].mods[m] = -1;
        for (int e = 0; e < 15; e++) g_slots[s].extras[e] = -1;
        g_slots[s].livery = -1;
        g_slots[s].roofState = -1;
    }

    for (int i = 0; i < g_numSavePaths; i++)
    {
        HANDLE h = CreateFileA(
            g_savePaths[i], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL
        );
        if (h == INVALID_HANDLE_VALUE)
            continue;

        SaveFileHeader hdr;
        memset(&hdr, 0, sizeof(hdr));
        DWORD bytesRead = 0;
        BOOL ok = ReadFile(h, &hdr, (DWORD)sizeof(hdr), &bytesRead, NULL);
        CloseHandle(h);

        if (ok && bytesRead == (DWORD)sizeof(hdr) &&
            hdr.magic == PV_MAGIC && hdr.version == PV_VERSION)
        {
            DWORD expected = ComputeFNV1a((const unsigned char*)hdr.slots, sizeof(hdr.slots));
            if (expected == hdr.checksum)
            {
                memcpy(g_slots, hdr.slots, sizeof(g_slots));
                return true;
            }
        }
    }
    return false;
}

static void ShowNotification(const char* text)
{
    if (!text) return;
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
    if (model == 0x0D7114C9 || model == GAMEPLAY::GET_HASH_KEY((char*)"player_zero"))
        return 0; // Michael
    if (model == 0x9B22DBAF || model == GAMEPLAY::GET_HASH_KEY((char*)"player_one"))
        return 1; // Franklin
    if (model == 0x9B810FA2 || model == GAMEPLAY::GET_HASH_KEY((char*)"player_two"))
        return 2; // Trevor
    return -1;
}

static int GetProtagonistBlipColor(int slot)
{
    if (slot == 0) return 42; // Michael Blue
    if (slot == 1) return 43; // Franklin Green
    if (slot == 2) return 44; // Trevor Orange
    return 3;
}

static Hash GetProtagonistCashStat(int slot)
{
    if (slot == 0) return GAMEPLAY::GET_HASH_KEY((char*)"SP0_TOTAL_CASH");
    if (slot == 1) return GAMEPLAY::GET_HASH_KEY((char*)"SP1_TOTAL_CASH");
    return GAMEPLAY::GET_HASH_KEY((char*)"SP2_TOTAL_CASH");
}

static void RemoveAllBlips()
{
    if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
        UI::REMOVE_BLIP(&g_entityBlip);
    g_entityBlip = 0;

    if (g_coordBlip != 0 && UI::DOES_BLIP_EXIST(g_coordBlip))
        UI::REMOVE_BLIP(&g_coordBlip);
    g_coordBlip = 0;
}

static void SanitizePlateText(const char* src, char* dst, size_t dstSize)
{
    if (!dst || dstSize == 0) return;
    memset(dst, 0, dstSize);
    if (!src || !src[0])
    {
        strcpy_s(dst, dstSize, "PERSONAL");
        return;
    }

    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && i < 12 && j + 1 < dstSize; i++)
    {
        unsigned char c = (unsigned char)src[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == ' ')
        {
            dst[j++] = (char)c;
        }
    }
    if (j == 0)
        strcpy_s(dst, dstSize, "PERSONAL");
}

static void ApplyPersonalVehicleFlags(Vehicle veh, bool locked)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh, true, true);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, true);
    VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false);
    VEHICLE::SET_VEHICLE_ALARM(veh, false);

    Ped playerPed = PLAYER::PLAYER_PED_ID();
    bool playerInside = (playerPed != 0 && ENTITY::DOES_ENTITY_EXIST(playerPed) &&
                         PED::IS_PED_IN_VEHICLE(playerPed, veh, false));

    // Never trap the player inside a locked vehicle
    if (locked && !playerInside)
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, 2);
    else
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, 1);
}

static void CaptureVehicleCustomization(Vehicle veh, SavedVehicleSlot& d, bool updateHome)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    d.valid = 1;
    d.model = (DWORD)ENTITY::GET_ENTITY_MODEL(veh);

    if (updateHome)
    {
        Vector3 pos = ENTITY::GET_ENTITY_COORDS(veh, true);
        d.homeX = pos.x;
        d.homeY = pos.y;
        d.homeZ = pos.z;
        d.homeHeading = ENTITY::GET_ENTITY_HEADING(veh);
    }

    VEHICLE::GET_VEHICLE_COLOURS(veh, &d.primaryColor, &d.secondaryColor);
    VEHICLE::GET_VEHICLE_EXTRA_COLOURS(veh, &d.pearlColor, &d.wheelColor);
    VEHICLE::GET_VEHICLE_MOD_COLOR_1(veh, &d.mod1a, &d.mod1b, &d.mod1c);
    VEHICLE::GET_VEHICLE_MOD_COLOR_2(veh, &d.mod2a, &d.mod2b);

    d.hasCustomPrimary = (VEHICLE::GET_IS_VEHICLE_PRIMARY_COLOUR_CUSTOM(veh) != 0) ? 1 : 0;
    if (d.hasCustomPrimary)
        VEHICLE::GET_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh, &d.customPrimR, &d.customPrimG, &d.customPrimB);

    d.hasCustomSecondary = (VEHICLE::GET_IS_VEHICLE_SECONDARY_COLOUR_CUSTOM(veh) != 0) ? 1 : 0;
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
}

static void ApplyVehicleCustomization(Vehicle veh, const SavedVehicleSlot& d)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    VEHICLE::SET_VEHICLE_MOD_KIT(veh, 0);

    for (int i = 1; i <= 14; i++)
    {
        if (d.extras[i] != -1 && VEHICLE::DOES_EXTRA_EXIST(veh, i))
            VEHICLE::SET_VEHICLE_EXTRA(veh, i, (d.extras[i] == 1) ? 0 : 1);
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
            if (maxMods > 0)
            {
                int modIdx = d.mods[i];
                if (modIdx >= maxMods) modIdx = maxMods - 1;
                BOOL var = FALSE;
                if (i == 23) var = d.customTires ? TRUE : FALSE;
                if (i == 24) var = d.customRearTires ? TRUE : FALSE;
                VEHICLE::SET_VEHICLE_MOD(veh, i, modIdx, var);
            }
        }
    }

    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 18, d.turbo != 0);
    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 20, d.tireSmokeToggle != 0);
    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 22, d.xenon != 0);

    if (d.mod1a >= 0 && d.mod1a <= 6)
        VEHICLE::SET_VEHICLE_MOD_COLOR_1(veh, d.mod1a, d.mod1b, d.mod1c);
    if (d.mod2a >= 0 && d.mod2a <= 6)
        VEHICLE::SET_VEHICLE_MOD_COLOR_2(veh, d.mod2a, d.mod2b);

    VEHICLE::SET_VEHICLE_COLOURS(veh, d.primaryColor, d.secondaryColor);

    if (d.hasCustomPrimary)
        VEHICLE::SET_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh, d.customPrimR, d.customPrimG, d.customPrimB);
    if (d.hasCustomSecondary)
        VEHICLE::SET_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh, d.customSecR, d.customSecG, d.customSecB);

    // Apply pearl & wheel color AFTER primary/secondary & custom RGB so GTA V doesn't reset them
    VEHICLE::SET_VEHICLE_EXTRA_COLOURS(veh, d.pearlColor, d.wheelColor);

    if (d.windowTint >= 0 && d.windowTint <= 6)
        VEHICLE::SET_VEHICLE_WINDOW_TINT(veh, d.windowTint);

    if (d.plateIndex >= 0 && d.plateIndex <= 5)
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, d.plateIndex);

    char safePlate[16];
    SanitizePlateText(d.plateText, safePlate, sizeof(safePlate));
    VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT(veh, safePlate);

    int livCount = VEHICLE::GET_VEHICLE_LIVERY_COUNT(veh);
    if (livCount > 0 && d.livery >= 0 && d.livery < livCount)
        VEHICLE::SET_VEHICLE_LIVERY(veh, d.livery);

    if (d.roofState == 1 || d.roofState == 2)
    {
        if (VEHICLE::IS_VEHICLE_A_CONVERTIBLE(veh, false))
            VEHICLE::LOWER_CONVERTIBLE_ROOF(veh, true);
    }

    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(veh, d.bulletproofTires == 0);
    VEHICLE::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, d.smokeR, d.smokeG, d.smokeB);
    VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
    VEHICLE::SET_VEHICLE_FIXED(veh);

    ApplyPersonalVehicleFlags(veh, d.doorsLocked != 0);
}

static bool IsVehicleDestroyedOrDrowned(Vehicle veh)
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

static void DespawnActiveVehicle()
{
    if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
        UI::REMOVE_BLIP(&g_entityBlip);
    g_entityBlip = 0;

    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_activeVeh, true, true);
        VEHICLE::DELETE_VEHICLE(&g_activeVeh);
    }
    g_activeVeh = 0;
    g_wreckTime = 0;
    g_wasPlayerInActiveVeh = false;
}

static Vehicle FindExistingDuplicateNear(DWORD model, const char* expectedPlate, float x, float y, float z)
{
    Vehicle nearVeh = VEHICLE::GET_CLOSEST_VEHICLE(x, y, z, 6.0f, (Hash)model, 71);
    if (nearVeh != 0 && ENTITY::DOES_ENTITY_EXIST(nearVeh) && !IsVehicleDestroyedOrDrowned(nearVeh))
    {
        char* plate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(nearVeh);
        if (plate && expectedPlate && _stricmp(plate, expectedPlate) == 0)
            return nearVeh;
    }
    return 0;
}

static void QueueAsyncSpawn(int slot, float x, float y, float z, float heading, bool notifyOnSpawn)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid || g_slots[slot].model == 0)
        return;

    DWORD model = g_slots[slot].model;
    if (!STREAMING::IS_MODEL_IN_CDIMAGE((Hash)model) || !STREAMING::IS_MODEL_A_VEHICLE((Hash)model))
        return;

    // Anti-duplication check at exact target coordinates
    Vehicle dup = FindExistingDuplicateNear(model, g_slots[slot].plateText, x, y, z);
    if (dup != 0)
    {
        g_activeVeh = dup;
        ApplyVehicleCustomization(g_activeVeh, g_slots[slot]);
        g_spawnPending = false;
        return;
    }

    STREAMING::REQUEST_MODEL((Hash)model);
    g_spawnPending = true;
    g_spawnModel = model;
    g_spawnX = x;
    g_spawnY = y;
    g_spawnZ = z;
    g_spawnHeading = heading;
    g_spawnSlot = slot;
    g_spawnReqTick = GetTickCount();
    g_spawnNotify = notifyOnSpawn;
}

static void ProcessAsyncSpawn()
{
    if (!g_spawnPending)
        return;

    if (g_spawnSlot != g_activeSlot || g_spawnSlot < 0 || !g_slots[g_spawnSlot].valid)
    {
        if (g_spawnModel != 0)
            STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED((Hash)g_spawnModel);
        g_spawnPending = false;
        return;
    }

    // Timeout after 6 seconds without ever freezing the script thread
    if (GetTickCount() - g_spawnReqTick > 6000)
    {
        STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED((Hash)g_spawnModel);
        g_spawnPending = false;
        return;
    }

    if (!STREAMING::HAS_MODEL_LOADED((Hash)g_spawnModel))
        return;

    // Check safe ground Z if available so vehicle never drops through unloaded road
    float finalZ = g_spawnZ;
    float groundZ = 0.0f;
    if (GAMEPLAY::GET_GROUND_Z_FOR_3D_COORD(g_spawnX, g_spawnY, g_spawnZ + 2.5f, &groundZ, false))
    {
        if (fabs(groundZ - g_spawnZ) < 4.0f)
            finalZ = groundZ + 0.15f;
    }

    Vehicle veh = VEHICLE::CREATE_VEHICLE(
        (Hash)g_spawnModel, g_spawnX, g_spawnY, finalZ, g_spawnHeading, false, true
    );
    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED((Hash)g_spawnModel);
    g_spawnPending = false;

    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    ENTITY::SET_ENTITY_HEADING(veh, g_spawnHeading);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(veh);
    ApplyVehicleCustomization(veh, g_slots[g_spawnSlot]);

    g_activeVeh = veh;
    g_wreckTime = 0;

    if (g_spawnNotify)
        ShowNotification("~g~Mechanic:~s~ Personal Vehicle delivered.");
}

static void UpdateBlips(Ped playerPed, int slot)
{
    if (!g_cfg.enableBlip || slot < 0 || !g_slots[slot].valid)
    {
        RemoveAllBlips();
        return;
    }

    bool vehAlive = (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) &&
                     !IsVehicleDestroyedOrDrowned(g_activeVeh));

    if (vehAlive)
    {
        if (g_coordBlip != 0 && UI::DOES_BLIP_EXIST(g_coordBlip))
        {
            UI::REMOVE_BLIP(&g_coordBlip);
            g_coordBlip = 0;
        }

        // Hide blip while driving the personal vehicle
        if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false))
        {
            if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
            {
                UI::REMOVE_BLIP(&g_entityBlip);
                g_entityBlip = 0;
            }
            return;
        }

        if (g_entityBlip == 0 || !UI::DOES_BLIP_EXIST(g_entityBlip))
        {
            g_entityBlip = UI::ADD_BLIP_FOR_ENTITY(g_activeVeh);
            Hash model = ENTITY::GET_ENTITY_MODEL(g_activeVeh);
            int sprite = (VEHICLE::IS_THIS_MODEL_A_BIKE(model) ||
                          VEHICLE::IS_THIS_MODEL_A_BICYCLE(model)) ? 226 : 225;
            UI::SET_BLIP_SPRITE(g_entityBlip, sprite);
            UI::SET_BLIP_COLOUR(g_entityBlip, GetProtagonistBlipColor(slot));
            UI::SET_BLIP_AS_SHORT_RANGE(g_entityBlip, false);
        }
    }
    else
    {
        if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
        {
            UI::REMOVE_BLIP(&g_entityBlip);
            g_entityBlip = 0;
        }

        // Keep coordinate blip on Home Spot when vehicle is streamed out (>250m)
        if (g_wreckTime == 0)
        {
            if (g_coordBlip == 0 || !UI::DOES_BLIP_EXIST(g_coordBlip))
            {
                g_coordBlip = UI::ADD_BLIP_FOR_COORD(
                    g_slots[slot].homeX, g_slots[slot].homeY, g_slots[slot].homeZ
                );
                int sprite = (VEHICLE::IS_THIS_MODEL_A_BIKE((Hash)g_slots[slot].model) ||
                              VEHICLE::IS_THIS_MODEL_A_BICYCLE((Hash)g_slots[slot].model)) ? 226 : 225;
                UI::SET_BLIP_SPRITE(g_coordBlip, sprite);
                UI::SET_BLIP_COLOUR(g_coordBlip, GetProtagonistBlipColor(slot));
                UI::SET_BLIP_AS_SHORT_RANGE(g_coordBlip, false);
            }
        }
    }
}

static void HandleClaimOrReleaseKey(Ped playerPed, int slot)
{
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
            if (SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, aPos.x, aPos.y, aPos.z) <= 5.5f)
                targetVeh = g_activeVeh;
        }
    }

    if (targetVeh == 0 || !ENTITY::DOES_ENTITY_EXIST(targetVeh) || IsVehicleDestroyedOrDrowned(targetVeh))
        return;

    // Toggle release if pressing L on current active Personal Vehicle
    if (g_slots[slot].valid && targetVeh == g_activeVeh)
    {
        RemoveAllBlips();
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
        g_activeVeh = 0;
        g_wreckTime = 0;
        g_wasPlayerInActiveVeh = false;
        g_slots[slot].valid = 0;
        SaveSlotsToDisk();

        AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CANCEL", (char*)"HUD_MINI_GAME_SOUNDSET", true);
        ShowNotification("~y~Personal Vehicle~s~ released.");
        return;
    }

    // Release previous active vehicle cleanly before claiming new one
    if (g_activeVeh != 0 && g_activeVeh != targetVeh && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = targetVeh;
    g_wreckTime = 0;
    g_slots[slot].doorsLocked = 0; // Default unlocked on save
    ApplyPersonalVehicleFlags(g_activeVeh, false);
    CaptureVehicleCustomization(g_activeVeh, g_slots[slot], true);
    bool savedOk = SaveSlotsToDisk();

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CONFIRM_BEEP", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    if (savedOk)
        ShowNotification("~b~Personal Vehicle~s~ saved permanently at this Home Spot.");
    else
        ShowNotification("~r~Warning:~s~ Could not write Personal Vehicle save file.");
}

static void HandleMechanicDeliveryKey(Ped playerPed, int slot)
{
    if (!g_slots[slot].valid || g_slots[slot].model == 0)
    {
        ShowNotification("~y~Mechanic:~s~ You have no saved Personal Vehicle.");
        return;
    }

    if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, false))
    {
        ShowNotification("~y~Mechanic:~s~ Step out of your current vehicle first.");
        return;
    }

    bool wasDestroyed = (g_wreckTime != 0) ||
                        (g_activeVeh != 0 && IsVehicleDestroyedOrDrowned(g_activeVeh));

    if (wasDestroyed && g_cfg.enableInsuranceFee && g_cfg.insuranceCost > 0)
    {
        Hash cashStat = GetProtagonistCashStat(slot);
        int cash = 0;
        STATS::STAT_GET_INT(cashStat, &cash, -1);
        if (cash < g_cfg.insuranceCost)
        {
            ShowNotification("~r~Mors Mutual:~s~ Insufficient funds for insurance claim.");
            return;
        }
        STATS::STAT_SET_INT(cashStat, cash - g_cfg.insuranceCost, true);
        char msg[96];
        sprintf_s(msg, sizeof(msg), "~g~Mors Mutual:~s~ Claim paid ($%d). Delivering replacement...", g_cfg.insuranceCost);
        ShowNotification(msg);
    }

    // Despawn existing copy first so we never duplicate
    DespawnActiveVehicle();

    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
    Vector3 camRot = CAM::GET_GAMEPLAY_CAM_ROT(2);
    float radZ = camRot.z * 0.0174532925f;
    // Pick a search point ~22m behind camera view using standard sin()/cos() from <math.h>
    float searchX = pPos.x + (float)sin((double)radZ) * 22.0f;
    float searchY = pPos.y - (float)cos((double)radZ) * 22.0f;

    Vector3 outPos;
    float outHeading = 0.0f;
    if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(
            searchX, searchY, pPos.z, &outPos, &outHeading, 1, 3.0f, 0))
    {
        outPos.x = pPos.x + 6.0f;
        outPos.y = pPos.y + 6.0f;
        outPos.z = pPos.z;
        outHeading = ENTITY::GET_ENTITY_HEADING(playerPed);
    }

    QueueAsyncSpawn(slot, outPos.x, outPos.y, outPos.z, outHeading, !wasDestroyed);
}

static void HandleLockToggleKey(Ped playerPed, int slot)
{
    if (!g_slots[slot].valid || g_activeVeh == 0 || !ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
        return;

    // Never allow locking while sitting inside the car
    if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false))
    {
        g_slots[slot].doorsLocked = 0;
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
        ShowNotification("~g~Keyfob:~s~ Doors unlocked.");
        return;
    }

    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
    Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
    if (SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z) > 35.0f)
        return;

    g_slots[slot].doorsLocked = g_slots[slot].doorsLocked ? 0 : 1;
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, g_slots[slot].doorsLocked ? 2 : 1);
    SaveSlotsToDisk();

    VEHICLE::START_VEHICLE_HORN(g_activeVeh, 120, GAMEPLAY::GET_HASH_KEY((char*)"HELDDOWN"), false);
    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CONFIRM_BEEP", (char*)"HUD_MINI_GAME_SOUNDSET", true);

    if (g_slots[slot].doorsLocked)
        ShowNotification("~r~Keyfob:~s~ Personal Vehicle locked.");
    else
        ShowNotification("~g~Keyfob:~s~ Personal Vehicle unlocked.");
}

void ScriptMain()
{
    LoadOrCreateConfig();
    LoadSlotsFromDisk();

    while (true)
    {
        WAIT(0);

        Player player = PLAYER::PLAYER_ID();
        Ped playerPed = PLAYER::PLAYER_PED_ID();
        if (playerPed == 0 || !ENTITY::DOES_ENTITY_EXIST(playerPed))
        {
            g_controlReadySince = 0;
            continue;
        }

        // Wait until Story Mode wakeup/cutscene finishes and player has full walking control for 3.5s
        if (!g_initialReadyDone)
        {
            bool readyNow = PLAYER::IS_PLAYER_PLAYING(player) &&
                            PLAYER::IS_PLAYER_CONTROL_ON(player) &&
                            !CAM::IS_SCREEN_FADED_OUT() &&
                            !CAM::IS_SCREEN_FADING_IN() &&
                            !CUTSCENE::IS_CUTSCENE_PLAYING() &&
                            !PED::IS_PED_USING_ANY_SCENARIO(playerPed) &&
                            (GetCurrentProtagonistSlot() >= 0);

            if (!readyNow)
            {
                g_controlReadySince = 0;
                continue;
            }

            if (g_controlReadySince == 0)
            {
                g_controlReadySince = GetTickCount();
                continue;
            }

            if (GetTickCount() - g_controlReadySince < 3500)
                continue;

            g_initialReadyDone = true;
        }

        // Track Wasted or Busted cleanly without blocking controls
        bool deadOrArrested = ENTITY::IS_ENTITY_DEAD(playerPed) ||
                              PLAYER::IS_PLAYER_BEING_ARRESTED(player, true);
        if (deadOrArrested)
        {
            g_wasDeadOrArrested = true;
            g_spawnPending = false;
            continue;
        }

        int currentSlot = GetCurrentProtagonistSlot();
        if (currentSlot < 0)
            continue;

        // Character switch cleanup
        if (currentSlot != g_activeSlot)
        {
            g_spawnPending = false;
            DespawnActiveVehicle();
            RemoveAllBlips();
            g_activeSlot = currentSlot;
        }

        // After Wasted / Busted recovery, ensure player has full control before resetting vehicle to Home Spot
        if (g_wasDeadOrArrested)
        {
            if (!PLAYER::IS_PLAYER_CONTROL_ON(player) || CAM::IS_SCREEN_FADED_OUT())
                continue;

            g_wasDeadOrArrested = false;
            g_spawnPending = false;
            DespawnActiveVehicle();
        }

        // Process any queued vehicle spawn asynchronously (zero inner WAIT loops!)
        ProcessAsyncSpawn();

        bool pauseStreaming = (GAMEPLAY::GET_MISSION_FLAG() != 0) ||
                              (CUTSCENE::IS_CUTSCENE_PLAYING() != 0);

        // Distance-based streaming & auto-save tuning upgrades
        if (g_slots[g_activeSlot].valid)
        {
            Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);

            if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            {
                if (IsVehicleDestroyedOrDrowned(g_activeVeh))
                {
                    if (g_wreckTime == 0)
                    {
                        g_wreckTime = GetTickCount();
                        ShowNotification("~r~Personal Vehicle~s~ destroyed. Respawning at Home Spot (or press Mechanic key).");
                    }
                    else
                    {
                        Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                        float distWreck = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);
                        bool outOfVeh = !PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false);

                        if (outOfVeh && (distWreck > 60.0f || (GetTickCount() - g_wreckTime > 15000)))
                        {
                            DespawnActiveVehicle();
                        }
                    }
                }
                else
                {
                    bool inVehNow = (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false) != 0);

                    // Auto-unlock whenever player enters vehicle
                    if (inVehNow && g_slots[g_activeSlot].doorsLocked)
                    {
                        g_slots[g_activeSlot].doorsLocked = 0;
                        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
                    }

                    // Auto-save new LS Customs mods/colors when stepping out
                    if (g_wasPlayerInActiveVeh && !inVehNow)
                    {
                        CaptureVehicleCustomization(
                            g_activeVeh, g_slots[g_activeSlot], g_cfg.autoSaveOnExit
                        );
                        SaveSlotsToDisk();
                    }
                    g_wasPlayerInActiveVeh = inVehNow;

                    // Stream out cleanly when >250m away (outside missions) so world stays stable
                    if (!pauseStreaming && !inVehNow)
                    {
                        Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                        float distVeh = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);
                        if (distVeh > 250.0f)
                        {
                            DespawnActiveVehicle();
                        }
                    }
                }
            }
            else if (!g_spawnPending && !pauseStreaming && PLAYER::IS_PLAYER_CONTROL_ON(player))
            {
                // Stream in at Home Spot when within 180m
                float distHome = SYSTEM::VDIST(
                    pPos.x, pPos.y, pPos.z,
                    g_slots[g_activeSlot].homeX, g_slots[g_activeSlot].homeY, g_slots[g_activeSlot].homeZ
                );
                if (distHome <= 180.0f)
                {
                    QueueAsyncSpawn(
                        g_activeSlot,
                        g_slots[g_activeSlot].homeX,
                        g_slots[g_activeSlot].homeY,
                        g_slots[g_activeSlot].homeZ,
                        g_slots[g_activeSlot].homeHeading,
                        false
                    );
                }
            }

            UpdateBlips(playerPed, g_activeSlot);
        }

        // Ignore hotkeys if pause menu is open or player doesn't have active gameplay control
        if (UI::IS_PAUSE_MENU_ACTIVE() || !PLAYER::IS_PLAYER_CONTROL_ON(player))
            continue;

        // 1. Claim / Release Key ('L' by default)
        bool claimDown = (GetAsyncKeyState(g_cfg.claimKey) & 0x8000) != 0;
        if (claimDown && !g_claimWasDown)
        {
            g_claimWasDown = true;
            HandleClaimOrReleaseKey(playerPed, g_activeSlot);
        }
        else if (!claimDown)
        {
            g_claimWasDown = false;
        }

        // 2. Mechanic / Mors Mutual Delivery Key ('N' by default)
        bool deliverDown = (GetAsyncKeyState(g_cfg.deliverKey) & 0x8000) != 0;
        if (deliverDown && !g_deliverWasDown)
        {
            g_deliverWasDown = true;
            HandleMechanicDeliveryKey(playerPed, g_activeSlot);
        }
        else if (!deliverDown)
        {
            g_deliverWasDown = false;
        }

        // 3. Keyfob Door Lock Toggle Key ('K' by default)
        bool lockDown = (GetAsyncKeyState(g_cfg.lockKey) & 0x8000) != 0;
        if (lockDown && !g_lockWasDown)
        {
            g_lockWasDown = true;
            HandleLockToggleKey(playerPed, g_activeSlot);
        }
        else if (!lockDown)
        {
            g_lockWasDown = false;
        }
    }
}
