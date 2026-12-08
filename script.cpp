#include "script.h"
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")

#define SAVE_MAGIC 0x50564737U
#define SAVE_VERSION 7U

#pragma pack(push, 1)
struct VehicleSlotData
{
    int valid;
    unsigned int model;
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

struct SaveFilePayload
{
    unsigned int magic;
    unsigned int version;
    unsigned int checksum;
    VehicleSlotData slots[3];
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

static ModConfig g_cfg;
static VehicleSlotData g_slots[3];

static Vehicle g_activeVeh = 0;
static Blip g_activeBlip = 0;
static int g_activeSlot = -1;

static bool g_claimKeyDown = false;
static bool g_deliverKeyDown = false;
static bool g_lockKeyDown = false;

static bool g_wasInActiveVeh = false;
static bool g_wasDeadOrBusted = false;
static DWORD g_wreckDetectedTick = 0;

static bool g_pendingSpawn = false;
static int g_pendingSlot = -1;
static unsigned int g_pendingModel = 0;
static float g_pendingX = 0.0f;
static float g_pendingY = 0.0f;
static float g_pendingZ = 0.0f;
static float g_pendingHeading = 0.0f;
static DWORD g_pendingStartTick = 0;
static bool g_pendingIsDelivery = false;

static char g_asiDir[MAX_PATH] = { 0 };
static char g_iniPath[MAX_PATH] = { 0 };
static char g_savePaths[4][MAX_PATH];
static int g_savePathCount = 0;

unsigned int ComputeFnv1a(const void* data, size_t len)
{
    const unsigned char* bytes = (const unsigned char*)data;
    unsigned int hash = 2166136261U;
    for (size_t i = 0; i < len; i++)
    {
        hash ^= bytes[i];
        hash *= 16777619U;
    }
    return hash;
}

void EnsureDirExists(const char* dirPath)
{
    if (dirPath && dirPath[0] != '\0')
    {
        CreateDirectoryA(dirPath, NULL);
    }
}

void AddUniqueSavePath(const char* fullPath)
{
    if (!fullPath || fullPath[0] == '\0')
        return;

    for (int i = 0; i < g_savePathCount; i++)
    {
        if (_stricmp(g_savePaths[i], fullPath) == 0)
            return;
    }

    if (g_savePathCount < 4)
    {
        strcpy_s(g_savePaths[g_savePathCount], MAX_PATH, fullPath);
        g_savePathCount++;
    }
}

void InitPaths()
{
    if (g_savePathCount > 0)
        return;

    char pathBuf[MAX_PATH] = { 0 };
    if (g_hModule != NULL && GetModuleFileNameA(g_hModule, pathBuf, MAX_PATH) > 0)
    {
        char* slash = strrchr(pathBuf, '\\');
        if (slash)
        {
            *(slash + 1) = '\0';
            strcpy_s(g_asiDir, MAX_PATH, pathBuf);

            char binPath[MAX_PATH];
            sprintf_s(binPath, "%sPersonalVehicle_SaveV7.bin", g_asiDir);
            AddUniqueSavePath(binPath);
        }
    }

    char exeDir[MAX_PATH] = { 0 };
    if (GetModuleFileNameA(NULL, exeDir, MAX_PATH) > 0)
    {
        char* slash = strrchr(exeDir, '\\');
        if (slash)
        {
            *(slash + 1) = '\0';
            char binPath[MAX_PATH];
            sprintf_s(binPath, "%sPersonalVehicle_SaveV7.bin", exeDir);
            AddUniqueSavePath(binPath);
        }
    }

    char docsPath[MAX_PATH] = { 0 };
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, 0, docsPath)))
    {
        char rgDir[MAX_PATH];
        sprintf_s(rgDir, "%s\\Rockstar Games", docsPath);
        EnsureDirExists(rgDir);
        sprintf_s(rgDir, "%s\\Rockstar Games\\GTA V", docsPath);
        EnsureDirExists(rgDir);

        char binPath[MAX_PATH];
        sprintf_s(binPath, "%s\\PersonalVehicle_SaveV7.bin", rgDir);
        AddUniqueSavePath(binPath);
    }

    char appDataPath[MAX_PATH] = { 0 };
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, 0, appDataPath)))
    {
        char modDir[MAX_PATH];
        sprintf_s(modDir, "%s\\GTA5_PersonalVehicle", appDataPath);
        EnsureDirExists(modDir);

        char binPath[MAX_PATH];
        sprintf_s(binPath, "%s\\PersonalVehicle_SaveV7.bin", modDir);
        AddUniqueSavePath(binPath);
    }

    if (g_asiDir[0] != '\0')
        sprintf_s(g_iniPath, "%sPersonalVehicle.ini", g_asiDir);
    else if (exeDir[0] != '\0')
        sprintf_s(g_iniPath, "%sPersonalVehicle.ini", exeDir);
    else
        strcpy_s(g_iniPath, MAX_PATH, ".\\PersonalVehicle.ini");
}

void LoadOrCreateIniConfig()
{
    InitPaths();

    DWORD attr = GetFileAttributesA(g_iniPath);
    if (attr == INVALID_FILE_ATTRIBUTES)
    {
        WritePrivateProfileStringA("Controls", "ClaimKey", "76", g_iniPath);
        WritePrivateProfileStringA("Controls", "DeliverKey", "78", g_iniPath);
        WritePrivateProfileStringA("Controls", "LockKey", "75", g_iniPath);

        WritePrivateProfileStringA("Settings", "EnableBlip", "1", g_iniPath);
        WritePrivateProfileStringA("Settings", "EnableInsuranceFee", "1", g_iniPath);
        WritePrivateProfileStringA("Settings", "InsuranceCost", "500", g_iniPath);
        WritePrivateProfileStringA("Settings", "AutoSaveOnExit", "0", g_iniPath);
        WritePrivateProfileStringA(NULL, NULL, NULL, g_iniPath);
    }

    g_cfg.claimKey = (int)GetPrivateProfileIntA("Controls", "ClaimKey", 76, g_iniPath);
    g_cfg.deliverKey = (int)GetPrivateProfileIntA("Controls", "DeliverKey", 78, g_iniPath);
    g_cfg.lockKey = (int)GetPrivateProfileIntA("Controls", "LockKey", 75, g_iniPath);

    g_cfg.enableBlip = (GetPrivateProfileIntA("Settings", "EnableBlip", 1, g_iniPath) != 0);
    g_cfg.enableInsuranceFee = (GetPrivateProfileIntA("Settings", "EnableInsuranceFee", 1, g_iniPath) != 0);
    g_cfg.insuranceCost = (int)GetPrivateProfileIntA("Settings", "InsuranceCost", 500, g_iniPath);
    if (g_cfg.insuranceCost < 0)
        g_cfg.insuranceCost = 0;
    g_cfg.autoSaveOnExit = (GetPrivateProfileIntA("Settings", "AutoSaveOnExit", 0, g_iniPath) != 0);
}

bool SaveAllSlotsToDisk()
{
    InitPaths();

    SaveFilePayload payload;
    memset(&payload, 0, sizeof(payload));
    payload.magic = SAVE_MAGIC;
    payload.version = SAVE_VERSION;
    memcpy(payload.slots, g_slots, sizeof(g_slots));
    payload.checksum = ComputeFnv1a(payload.slots, sizeof(payload.slots));

    bool anySuccess = false;
    for (int i = 0; i < g_savePathCount; i++)
    {
        char tmpPath[MAX_PATH];
        sprintf_s(tmpPath, "%s.tmp", g_savePaths[i]);

        HANDLE hFile = CreateFileA(
            tmpPath,
            GENERIC_WRITE,
            0,
            NULL,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
            NULL
        );

        if (hFile != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            BOOL ok = WriteFile(hFile, &payload, sizeof(payload), &written, NULL);
            FlushFileBuffers(hFile);
            CloseHandle(hFile);

            if (ok && written == sizeof(payload))
            {
                if (MoveFileExA(tmpPath, g_savePaths[i], MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                {
                    anySuccess = true;
                }
                else
                {
                    DeleteFileA(tmpPath);
                }
            }
            else
            {
                DeleteFileA(tmpPath);
            }
        }
    }

    return anySuccess;
}

bool LoadAllSlotsFromDisk()
{
    InitPaths();
    memset(g_slots, 0, sizeof(g_slots));

    for (int i = 0; i < g_savePathCount; i++)
    {
        HANDLE hFile = CreateFileA(
            g_savePaths[i],
            GENERIC_READ,
            FILE_SHARE_READ,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );

        if (hFile != INVALID_HANDLE_VALUE)
        {
            SaveFilePayload payload;
            memset(&payload, 0, sizeof(payload));
            DWORD bytesRead = 0;
            BOOL ok = ReadFile(hFile, &payload, sizeof(payload), &bytesRead, NULL);
            CloseHandle(hFile);

            if (ok && bytesRead == sizeof(payload) &&
                payload.magic == SAVE_MAGIC &&
                payload.version == SAVE_VERSION)
            {
                unsigned int calc = ComputeFnv1a(payload.slots, sizeof(payload.slots));
                if (calc == payload.checksum)
                {
                    memcpy(g_slots, payload.slots, sizeof(g_slots));
                    for (int s = 0; s < 3; s++)
                    {
                        g_slots[s].plateText[15] = '\0';
                        if (g_slots[s].valid && g_slots[s].model == 0)
                            g_slots[s].valid = 0;
                    }
                    return true;
                }
            }
        }
    }

    return false;
}

void ShowNotification(const char* text)
{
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
    if (model == 0xD7114C9)  return 0; // Michael (player_zero)
    if (model == 0x9B22DBAF) return 1; // Franklin (player_one)
    if (model == 0x9B810FA2) return 2; // Trevor (player_two)
    return -1;
}

int GetProtagonistBlipColor(int slot)
{
    if (slot == 0) return 42; // Michael Blue
    if (slot == 1) return 43; // Franklin Green
    if (slot == 2) return 44; // Trevor Orange
    return 3;
}

void SanitizePlate(const char* src, char* dst, size_t dstSize)
{
    if (!dst || dstSize == 0)
        return;

    if (!src)
    {
        strcpy_s(dst, dstSize, "PERSONAL");
        return;
    }

    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j < 8 && j + 1 < dstSize; i++)
    {
        unsigned char c = (unsigned char)src[i];
        if (c >= 32 && c <= 126)
        {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
    if (j == 0)
        strcpy_s(dst, dstSize, "PERSONAL");
}

void CaptureVehicleCustomization(Vehicle veh, VehicleSlotData& d, bool updateHomeCoords)
{
    d.valid = 1;
    d.model = (unsigned int)ENTITY::GET_ENTITY_MODEL(veh);

    if (updateHomeCoords)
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
    SanitizePlate(rawPlate, d.plateText, sizeof(d.plateText));

    d.livery = VEHICLE::GET_VEHICLE_LIVERY(veh);
    d.roofState = VEHICLE::GET_CONVERTIBLE_ROOF_STATE(veh);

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

void ApplyPersonalVehicleFlags(Vehicle veh, bool locked)
{
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh, true, true);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, true);
    VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false);
    VEHICLE::SET_VEHICLE_ALARM(veh, false);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, locked ? 2 : 1);
}

void ApplyVehicleCustomization(Vehicle veh, const VehicleSlotData& d)
{
    VEHICLE::SET_VEHICLE_MOD_KIT(veh, 0);

    for (int i = 1; i <= 14; i++)
    {
        if (d.extras[i] != -1 && VEHICLE::DOES_EXTRA_EXIST(veh, i))
            VEHICLE::SET_VEHICLE_EXTRA(veh, i, d.extras[i] == 1 ? 0 : 1);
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
                if (i == 23) var = (d.customTires != 0) ? TRUE : FALSE;
                if (i == 24) var = (d.customRearTires != 0) ? TRUE : FALSE;
                VEHICLE::SET_VEHICLE_MOD(veh, i, d.mods[i], var);
            }
        }
    }

    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 18, d.turbo != 0);
    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 20, d.tireSmokeToggle != 0);
    VEHICLE::TOGGLE_VEHICLE_MOD(veh, 22, d.xenon != 0);

    if (d.mod1a >= 0)
        VEHICLE::SET_VEHICLE_MOD_COLOR_1(veh, d.mod1a, d.mod1b, d.mod1c);
    if (d.mod2a >= 0)
        VEHICLE::SET_VEHICLE_MOD_COLOR_2(veh, d.mod2a, d.mod2b);

    VEHICLE::SET_VEHICLE_COLOURS(veh, d.primaryColor, d.secondaryColor);

    if (d.hasCustomPrimary)
        VEHICLE::SET_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh, d.customPrimR, d.customPrimG, d.customPrimB);

    if (d.hasCustomSecondary)
        VEHICLE::SET_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh, d.customSecR, d.customSecG, d.customSecB);

    VEHICLE::SET_VEHICLE_EXTRA_COLOURS(veh, d.pearlColor, d.wheelColor);

    if (d.windowTint >= 0 && d.windowTint <= 6)
        VEHICLE::SET_VEHICLE_WINDOW_TINT(veh, d.windowTint);

    int plateCount = VEHICLE::GET_NUMBER_OF_VEHICLE_NUMBER_PLATES();
    if (d.plateIndex >= 0 && (plateCount <= 0 || d.plateIndex < plateCount))
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, d.plateIndex);

    char safePlate[16];
    SanitizePlate(d.plateText, safePlate, sizeof(safePlate));
    VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT(veh, safePlate);

    if (d.livery >= 0)
    {
        int livCount = VEHICLE::GET_VEHICLE_LIVERY_COUNT(veh);
        if (livCount > 0 && d.livery < livCount)
            VEHICLE::SET_VEHICLE_LIVERY(veh, d.livery);
    }

    if (VEHICLE::IS_VEHICLE_A_CONVERTIBLE(veh, false))
    {
        if (d.roofState == 2 || d.roofState == 3)
            VEHICLE::LOWER_CONVERTIBLE_ROOF(veh, true);
        else
            VEHICLE::RAISE_CONVERTIBLE_ROOF(veh, true);
    }

    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(veh, d.bulletproofTires == 0);
    VEHICLE::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, d.smokeR, d.smokeG, d.smokeB);

    VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
    VEHICLE::SET_VEHICLE_FIXED(veh);
    ApplyPersonalVehicleFlags(veh, d.doorsLocked != 0);
}

void RemoveActiveBlip()
{
    if (g_activeBlip != 0 && UI::DOES_BLIP_EXIST(g_activeBlip))
        UI::REMOVE_BLIP(&g_activeBlip);
    g_activeBlip = 0;
}

void UpdateBlip(Ped playerPed, int slot)
{
    if (!g_cfg.enableBlip || slot < 0 || !g_slots[slot].valid)
    {
        RemoveActiveBlip();
        return;
    }

    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) && !ENTITY::IS_ENTITY_DEAD(g_activeVeh))
    {
        if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false))
        {
            RemoveActiveBlip();
            return;
        }

        if (g_activeBlip == 0 || !UI::DOES_BLIP_EXIST(g_activeBlip) || UI::GET_BLIP_INFO_ID_ENTITY_INDEX(g_activeBlip) != g_activeVeh)
        {
            RemoveActiveBlip();
            g_activeBlip = UI::ADD_BLIP_FOR_ENTITY(g_activeVeh);
            Hash m = ENTITY::GET_ENTITY_MODEL(g_activeVeh);
            bool isBike = VEHICLE::IS_THIS_MODEL_A_BIKE(m) || VEHICLE::IS_THIS_MODEL_A_BICYCLE(m);
            UI::SET_BLIP_SPRITE(g_activeBlip, isBike ? 226 : 225);
            UI::SET_BLIP_COLOUR(g_activeBlip, GetProtagonistBlipColor(slot));
            UI::SET_BLIP_AS_SHORT_RANGE(g_activeBlip, false);
        }
    }
    else
    {
        if (g_activeBlip == 0 || !UI::DOES_BLIP_EXIST(g_activeBlip))
        {
            g_activeBlip = UI::ADD_BLIP_FOR_COORD(g_slots[slot].homeX, g_slots[slot].homeY, g_slots[slot].homeZ);
            UI::SET_BLIP_SPRITE(g_activeBlip, 225);
            UI::SET_BLIP_COLOUR(g_activeBlip, GetProtagonistBlipColor(slot));
            UI::SET_BLIP_AS_SHORT_RANGE(g_activeBlip, false);
        }
    }
}

void CancelPendingSpawn()
{
    if (g_pendingSpawn && g_pendingModel != 0)
        STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(g_pendingModel);
    g_pendingSpawn = false;
    g_pendingSlot = -1;
    g_pendingModel = 0;
    g_pendingIsDelivery = false;
}

void DespawnActiveVehicle(bool removeBlipToo)
{
    CancelPendingSpawn();
    if (removeBlipToo)
        RemoveActiveBlip();

    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_activeVeh, true, true);
        VEHICLE::DELETE_VEHICLE(&g_activeVeh);
    }
    g_activeVeh = 0;
    g_wreckDetectedTick = 0;
    g_wasPlayerInActiveVeh = false;
}

Vehicle FindExistingDuplicateAt(const VehicleSlotData& d, float x, float y, float z)
{
    Vehicle nearVeh = VEHICLE::GET_CLOSEST_VEHICLE(x, y, z, 4.0f, (Hash)d.model, 71);
    if (nearVeh != 0 && ENTITY::DOES_ENTITY_EXIST(nearVeh) && !ENTITY::IS_ENTITY_DEAD(nearVeh))
    {
        char* p = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(nearVeh);
        char clean[16];
        SanitizePlate(p, clean, sizeof(clean));
        if (_stricmp(clean, d.plateText) == 0)
            return nearVeh;
    }
    return 0;
}

void QueueAsyncSpawn(int slot, float x, float y, float z, float heading, bool isDelivery)
{
    if (slot < 0 || !g_slots[slot].valid)
        return;

    unsigned int model = g_slots[slot].model;
    if (!STREAMING::IS_MODEL_IN_CDIMAGE(model) || !STREAMING::IS_MODEL_A_VEHICLE(model))
        return;

    if (g_pendingSpawn)
    {
        if (g_pendingSlot == slot && g_pendingModel == model && g_pendingIsDelivery == isDelivery)
            return;
        CancelPendingSpawn();
    }

    STREAMING::REQUEST_MODEL(model);
    g_pendingSpawn = true;
    g_pendingSlot = slot;
    g_pendingModel = model;
    g_pendingX = x;
    g_pendingY = y;
    g_pendingZ = z;
    g_pendingHeading = heading;
    g_pendingStartTick = GetTickCount();
    g_pendingIsDelivery = isDelivery;
}

void ProcessPendingSpawn()
{
    if (!g_pendingSpawn)
        return;

    if (GetTickCount() - g_pendingStartTick > 6000)
    {
        CancelPendingSpawn();
        return;
    }

    if (!STREAMING::HAS_MODEL_LOADED(g_pendingModel))
        return;

    int slot = g_pendingSlot;
    float x = g_pendingX;
    float y = g_pendingY;
    float z = g_pendingZ;
    float heading = g_pendingHeading;
    bool isDelivery = g_pendingIsDelivery;

    g_pendingSpawn = false;
    g_pendingSlot = -1;
    g_pendingModel = 0;
    g_pendingIsDelivery = false;

    if (slot < 0 || slot != g_activeSlot || !g_slots[slot].valid)
    {
        STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(g_slots[slot].model);
        return;
    }

    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(g_slots[slot].model);
        return;
    }

    Vehicle dup = FindExistingDuplicateAt(g_slots[slot], x, y, z);
    if (dup != 0)
    {
        STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(g_slots[slot].model);
        g_activeVeh = dup;
        ApplyVehicleCustomization(g_activeVeh, g_slots[slot]);
        RemoveActiveBlip();
        return;
    }

    float groundZ = z;
    if (GAMEPLAY::GET_GROUND_Z_FOR_3D_COORD(x, y, z + 3.0f, &groundZ))
    {
        if (groundZ > -100.0f && (z - groundZ) < 4.0f && (groundZ - z) < 4.0f)
            z = groundZ + 0.15f;
    }

    GAMEPLAY::CLEAR_AREA_OF_VEHICLES(x, y, z, 3.0f, false, false, false, false, false);

    Vehicle veh = VEHICLE::CREATE_VEHICLE((Hash)g_slots[slot].model, x, y, z, heading, false, true);
    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED((Hash)g_slots[slot].model);

    if (veh != 0 && ENTITY::DOES_ENTITY_EXIST(veh))
    {
        ENTITY::SET_ENTITY_HEADING(veh, heading);
        ApplyVehicleCustomization(veh, g_slots[slot]);
        g_activeVeh = veh;
        g_wreckDetectedTick = 0;
        RemoveActiveBlip();

        if (isDelivery)
            ShowNotification("~g~Mechanic:~s~ Your Personal Vehicle has been delivered nearby.");
    }
}

void ClaimPersonalVehicle(int slot, Vehicle veh)
{
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    CancelPendingSpawn();

    if (g_activeVeh != 0 && g_activeVeh != veh)
    {
        RemoveActiveBlip();
        if (ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = veh;
    g_wreckDetectedTick = 0;
    g_slots[slot].doorsLocked = 0;

    ApplyPersonalVehicleFlags(g_activeVeh, false);
    CaptureVehicleCustomization(g_activeVeh, g_slots[slot], true);
    bool savedOk = SaveAllSlotsToDisk();

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CONFIRM_BEEP", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    VEHICLE::SET_VEHICLE_LIGHTS(g_activeVeh, 2);

    if (savedOk)
        ShowNotification("~g~Personal Vehicle~s~ saved permanently at this Home Spot.");
    else
        ShowNotification("~y~Personal Vehicle~s~ claimed (Warning: disk write blocked).");
}

void ReleasePersonalVehicle(int slot)
{
    CancelPendingSpawn();
    RemoveActiveBlip();

    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = 0;
    g_wreckDetectedTick = 0;
    g_wasPlayerInActiveVeh = false;
    g_slots[slot].valid = 0;
    SaveAllSlotsToDisk();

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CANCEL", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    ShowNotification("~y~Personal Vehicle~s~ removed.");
}

void ToggleDoorLock(Ped playerPed, int slot)
{
    if (g_activeVeh == 0 || !ENTITY::DOES_ENTITY_EXIST(g_activeVeh) || ENTITY::IS_ENTITY_DEAD(g_activeVeh))
        return;

    if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false))
    {
        g_slots[slot].doorsLocked = 0;
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
        ShowNotification("~y~Personal Vehicle~s~ stays unlocked while inside.");
        return;
    }

    g_slots[slot].doorsLocked = (g_slots[slot].doorsLocked == 0) ? 1 : 0;
    bool locked = (g_slots[slot].doorsLocked != 0);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, locked ? 2 : 1);
    VEHICLE::START_VEHICLE_HORN(g_activeVeh, 120, GAMEPLAY::GET_HASH_KEY((char*)"HELDDOWN"), false);
    SaveAllSlotsToDisk();

    if (locked)
        ShowNotification("~r~Personal Vehicle~s~ doors locked.");
    else
        ShowNotification("~g~Personal Vehicle~s~ doors unlocked.");
}

bool DeductInsuranceFee(int slot)
{
    if (!g_cfg.enableInsuranceFee || g_cfg.insuranceCost <= 0)
        return true;

    const char* statName = "SP0_TOTAL_CASH";
    if (slot == 1) statName = "SP1_TOTAL_CASH";
    else if (slot == 2) statName = "SP2_TOTAL_CASH";

    Hash statHash = GAMEPLAY::GET_HASH_KEY((char*)statName);
    int cash = 0;
    if (!STATS::STAT_GET_INT(statHash, &cash, -1))
        return true;

    if (cash < g_cfg.insuranceCost)
    {
        char msg[96];
        sprintf_s(msg, "~r~Mors Mutual:~s~ Need $%d to replace destroyed vehicle.", g_cfg.insuranceCost);
        ShowNotification(msg);
        return false;
    }

    STATS::STAT_SET_INT(statHash, cash - g_cfg.insuranceCost, true);
    char msg[96];
    sprintf_s(msg, "~g~Mors Mutual:~s~ Paid $%d insurance deductible.", g_cfg.insuranceCost);
    ShowNotification(msg);
    return true;
}

bool IsVehicleDestroyedOrDrowned(Vehicle veh)
{
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
        return true;
    if (ENTITY::IS_ENTITY_DEAD(veh))
        return true;
    if (VEHICLE::GET_VEHICLE_ENGINE_HEALTH(veh) <= -3999.0f)
        return true;
    if (ENTITY::IS_ENTITY_IN_WATER(veh) && !VEHICLE::IS_VEHICLE_DRIVEABLE(veh, false))
        return true;
    return false;
}

void HandleMechanicDelivery(Ped playerPed, int slot)
{
    if (slot < 0 || !g_slots[slot].valid)
    {
        ShowNotification("~y~No Personal Vehicle saved.~s~ Press L near or inside a vehicle first.");
        return;
    }

    if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, false))
    {
        ShowNotification("~y~Mechanic:~s~ Step out of your current vehicle first.");
        return;
    }

    bool destroyed = (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) && IsVehicleDestroyedOrDrowned(g_activeVeh));
    if (destroyed)
    {
        if (!DeductInsuranceFee(slot))
            return;
    }

    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
    Vector3 camRot = CAM::GET_GAMEPLAY_CAM_ROT(2);
    float radZ = camRot.z * 0.0174532925f;
    float behindX = pPos.x + sinf(radZ) * 18.0f;
    float behindY = pPos.y - cosf(radZ) * 18.0f;

    Vector3 nodePos;
    float nodeHeading = ENTITY::GET_ENTITY_HEADING(playerPed);
    if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(behindX, behindY, pPos.z, &nodePos, &nodeHeading, 1, 3.0f, 0))
    {
        if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(pPos.x, pPos.y, pPos.z, &nodePos, &nodeHeading, 1, 3.0f, 0))
        {
            nodePos.x = behindX;
            nodePos.y = behindY;
            nodePos.z = pPos.z;
        }
    }

    DespawnActiveVehicle(true);
    QueueAsyncSpawn(slot, nodePos.x, nodePos.y, nodePos.z, nodeHeading, true);
}

void WaitForSafeStoryReady()
{
    DWORD stableStart = 0;
    while (true)
    {
        WAIT(100);

        Player player = PLAYER::PLAYER_ID();
        Ped ped = PLAYER::PLAYER_PED_ID();

        bool playerValid = ENTITY::DOES_ENTITY_EXIST(ped) && !ENTITY::IS_ENTITY_DEAD(ped);
        bool controlOn = playerValid && PLAYER::IS_PLAYER_CONTROL_ON(player);
        bool screenReady = !CAM::IS_SCREEN_FADED_OUT() && !CAM::IS_SCREEN_FADING_IN();
        bool noCutscene = !CUTSCENE::IS_CUTSCENE_PLAYING();
        bool noScenario = playerValid && !PED::IS_PED_IN_ANY_SCENARIO(ped);
        int slot = GetCurrentProtagonistSlot();

        if (playerValid && controlOn && screenReady && noCutscene && noScenario && slot >= 0)
        {
            if (stableStart == 0)
                stableStart = GetTickCount();
            else if (GetTickCount() - stableStart >= 3500)
                break;
        }
        else
        {
            stableStart = 0;
        }
    }
}

void ScriptMain()
{
    LoadOrCreateIniConfig();
    bool hasDiskSave = LoadAllSlotsFromDisk();

    WaitForSafeStoryReady();

    if (hasDiskSave)
    {
        int initialSlot = GetCurrentProtagonistSlot();
        if (initialSlot >= 0 && g_slots[initialSlot].valid)
            ShowNotification("~b~Personal Vehicle~s~ restored from save.");
    }

    while (true)
    {
        WAIT(0);

        Player player = PLAYER::PLAYER_ID();
        Ped playerPed = PLAYER::PLAYER_PED_ID();
        if (!ENTITY::DOES_ENTITY_EXIST(playerPed))
            continue;

        bool isDeadOrBusted = ENTITY::IS_ENTITY_DEAD(playerPed) || PLAYER::IS_PLAYER_BEING_ARRESTED(player, true);
        if (isDeadOrBusted)
        {
            g_wasDeadOrBusted = true;
            CancelPendingSpawn();
            continue;
        }

        if (!PLAYER::IS_PLAYER_CONTROL_ON(player) || CAM::IS_SCREEN_FADED_OUT())
            continue;

        int currentSlot = GetCurrentProtagonistSlot();
        if (currentSlot < 0)
            continue;

        if (currentSlot != g_activeSlot)
        {
            DespawnActiveVehicle(true);
            g_activeSlot = currentSlot;
        }

        if (g_wasDeadOrBusted)
        {
            g_wasDeadOrBusted = false;
            if (g_slots[g_activeSlot].valid)
                DespawnActiveVehicle(true);
        }

        bool inMissionOrCutscene = (GAMEPLAY::GET_MISSION_FLAG() != 0) || (CUTSCENE::IS_CUTSCENE_PLAYING() != 0);

        if (g_slots[g_activeSlot].valid)
        {
            ProcessPendingSpawn();

            if (g_activeVeh != 0 && !ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            {
                g_activeVeh = 0;
                g_wreckDetectedTick = 0;
                g_wasPlayerInActiveVeh = false;
            }

            if (g_activeVeh == 0)
            {
                if (!inMissionOrCutscene && !g_pendingSpawn)
                {
                    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
                    float distHome = SYSTEM::VDIST(
                        pPos.x, pPos.y, pPos.z,
                        g_slots[g_activeSlot].homeX, g_slots[g_activeSlot].homeY, g_slots[g_activeSlot].homeZ
                    );

                    if (distHome <= 200.0f)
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
            }
            else if (IsVehicleDestroyedOrDrowned(g_activeVeh))
            {
                RemoveActiveBlip();
                if (g_wreckDetectedTick == 0)
                {
                    g_wreckDetectedTick = GetTickCount();
                    ShowNotification("~r~Personal Vehicle~s~ destroyed. Press ~b~N~s~ for Mors Mutual or return home.");
                }
                else if (!inMissionOrCutscene)
                {
                    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
                    Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                    float distWreck = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);
                    bool outOfVeh = !PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false);

                    if (outOfVeh && (distWreck > 60.0f || (GetTickCount() - g_wreckDetectedTick > 15000)))
                    {
                        DespawnActiveVehicle(true);
                    }
                }
            }
            else
            {
                Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
                Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                float distVeh = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);
                bool inVehNow = (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false) != 0);

                if (inVehNow && g_slots[g_activeSlot].doorsLocked != 0)
                {
                    g_slots[g_activeSlot].doorsLocked = 0;
                    VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_activeVeh, 1);
                }

                if (g_wasPlayerInActiveVeh && !inVehNow)
                {
                    CaptureVehicleCustomization(g_activeVeh, g_slots[g_activeSlot], g_cfg.autoSaveOnExit);
                    SaveAllSlotsToDisk();
                }
                g_wasPlayerInActiveVeh = inVehNow;

                if (!inVehNow && !inMissionOrCutscene && distVeh > 250.0f)
                {
                    DespawnActiveVehicle(false);
                }
            }

            UpdateBlip(playerPed, g_activeSlot);
        }
        else
        {
            RemoveActiveBlip();
        }

        if (!UI::IS_PAUSE_MENU_ACTIVE())
        {
            bool claimPressed = (GetAsyncKeyState(g_cfg.claimKey) & 0x8000) != 0;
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

            bool deliverPressed = (GetAsyncKeyState(g_cfg.deliverKey) & 0x8000) != 0;
            if (deliverPressed && !g_deliverKeyDown)
            {
                g_deliverKeyDown = true;
                HandleMechanicDelivery(playerPed, g_activeSlot);
            }
            else if (!deliverPressed)
            {
                g_deliverKeyDown = false;
            }

            bool lockPressed = (GetAsyncKeyState(g_cfg.lockKey) & 0x8000) != 0;
            if (lockPressed && !g_lockKeyDown)
            {
                g_lockKeyDown = true;
                ToggleDoorLock(playerPed, g_activeSlot);
            }
            else if (!lockPressed)
            {
                g_lockKeyDown = false;
            }
        }
    }
}
