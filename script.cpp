#include "script.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

static HMODULE g_hThisModule = NULL;

void PvRecordModuleHandle(HMODULE hMod)
{
    g_hThisModule = hMod;
}

#define PV_MAGIC   0x50564D33
#define PV_VERSION 3

struct SavedVehicleData
{
    DWORD magic;
    DWORD version;
    int valid;
    DWORD model;
    int isBike;
    float homeX, homeY, homeZ, homeHeading;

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

    int mods[50];
    int extras[15];
};

struct SaveFilePayload
{
    DWORD fileMagic;
    DWORD fileVersion;
    SavedVehicleData slots[3];
};

static SavedVehicleData g_slots[3];
static Vehicle g_activeVeh = 0;
static Blip g_entityBlip = 0;
static Blip g_coordBlip = 0;
static int g_activeSlot = -1;
static bool g_keyWasPressed = false;
static bool g_wasPlayerInActiveVeh = false;
static bool g_wasDeadOrArrested = false;
static DWORD g_wreckDetectedTime = 0;
static DWORD g_nextSpawnAttemptTick = 0;
static DWORD g_lastIniCheckTick = 0;
static char g_savePaths[4][MAX_PATH];
static int g_numSavePaths = 0;
static char g_activeSavePath[MAX_PATH] = { 0 };

void ShowNotification(const char* text)
{
    UI::_SET_NOTIFICATION_TEXT_ENTRY((char*)"STRING");
    UI::_ADD_TEXT_COMPONENT_STRING((char*)text);
    UI::_DRAW_NOTIFICATION(false, false);
}

void AddCandidatePath(const char* dir, const char* filename)
{
    if (!dir || dir[0] == '\0' || g_numSavePaths >= 4)
        return;

    char full[MAX_PATH];
    size_t len = strlen(dir);
    if (dir[len - 1] == '\\' || dir[len - 1] == '/')
        sprintf_s(full, sizeof(full), "%s%s", dir, filename);
    else
        sprintf_s(full, sizeof(full), "%s\\%s", dir, filename);

    for (int i = 0; i < g_numSavePaths; i++)
    {
        if (_stricmp(g_savePaths[i], full) == 0)
            return;
    }

    strcpy_s(g_savePaths[g_numSavePaths], MAX_PATH, full);
    g_numSavePaths++;
}

void InitSavePaths()
{
    if (g_numSavePaths > 0)
        return;

    // 1. Exact folder where PersonalVehicle.asi or GTA5.exe lives (best for Winlator/Wine/Portable GTA V)
    char modPath[MAX_PATH] = { 0 };
    if (GetModuleFileNameA(g_hThisModule, modPath, MAX_PATH) > 0)
    {
        char* lastSlash = strrchr(modPath, '\\');
        if (!lastSlash) lastSlash = strrchr(modPath, '/');
        if (lastSlash)
        {
            *lastSlash = '\0';
            AddCandidatePath(modPath, "PersonalVehicleSave.dat");
        }
    }

    char exePath[MAX_PATH] = { 0 };
    if (GetModuleFileNameA(NULL, exePath, MAX_PATH) > 0)
    {
        char* lastSlash = strrchr(exePath, '\\');
        if (!lastSlash) lastSlash = strrchr(exePath, '/');
        if (lastSlash)
        {
            *lastSlash = '\0';
            AddCandidatePath(exePath, "PersonalVehicleSave.dat");
        }
    }

    // 2. Public/Common folder on C:\ drive (always persistent inside Wine/Winlator prefixes & Windows)
    CreateDirectoryA("C:\\GTA5_PersonalVehicle", NULL);
    AddCandidatePath("C:\\GTA5_PersonalVehicle", "PersonalVehicleSave.dat");

    // 3. APPDATA fallback
    char appData[MAX_PATH] = { 0 };
    if (GetEnvironmentVariableA("APPDATA", appData, MAX_PATH) > 0)
    {
        AddCandidatePath(appData, "PersonalVehicleSave.dat");
    }
}

bool SaveAllSlotsToDisk()
{
    InitSavePaths();

    SaveFilePayload payload;
    memset(&payload, 0, sizeof(payload));
    payload.fileMagic = PV_MAGIC;
    payload.fileVersion = PV_VERSION;
    for (int i = 0; i < 3; i++)
    {
        g_slots[i].magic = PV_MAGIC;
        g_slots[i].version = PV_VERSION;
        payload.slots[i] = g_slots[i];
    }

    bool anySaved = false;
    for (int i = 0; i < g_numSavePaths; i++)
    {
        HANDLE hFile = CreateFileA(
            g_savePaths[i],
            GENERIC_WRITE,
            FILE_SHARE_READ,
            NULL,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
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
                if (!anySaved)
                    strcpy_s(g_activeSavePath, MAX_PATH, g_savePaths[i]);
                anySaved = true;
            }
        }
    }

    return anySaved;
}

bool LoadAllSlotsFromDisk()
{
    InitSavePaths();

    for (int i = 0; i < g_numSavePaths; i++)
    {
        HANDLE hFile = CreateFileA(
            g_savePaths[i],
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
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
                payload.fileMagic == PV_MAGIC &&
                payload.fileVersion == PV_VERSION)
            {
                for (int s = 0; s < 3; s++)
                {
                    g_slots[s] = payload.slots[s];
                    if (g_slots[s].model == 0)
                        g_slots[s].valid = 0;
                }
                strcpy_s(g_activeSavePath, MAX_PATH, g_savePaths[i]);
                return true;
            }
        }
    }

    return false;
}

int GetCurrentProtagonistSlot()
{
    Ped ped = PLAYER::PLAYER_PED_ID();
    if (ped == 0 || !ENTITY::DOES_ENTITY_EXIST(ped))
        return -1;

    Hash model = ENTITY::GET_ENTITY_MODEL(ped);
    // Hardcoded Jenkins hashes so we never depend on string hashing during load
    if (model == 0x0D7114C9 || model == GAMEPLAY::GET_HASH_KEY((char*)"player_zero"))
        return 0; // Michael
    if (model == 0x9B22DBAF || model == GAMEPLAY::GET_HASH_KEY((char*)"player_one"))
        return 1; // Franklin
    if (model == 0x9B810FA2 || model == GAMEPLAY::GET_HASH_KEY((char*)"player_two"))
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

void RemoveAllBlips()
{
    if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
        UI::REMOVE_BLIP(&g_entityBlip);
    g_entityBlip = 0;

    if (g_coordBlip != 0 && UI::DOES_BLIP_EXIST(g_coordBlip))
        UI::REMOVE_BLIP(&g_coordBlip);
    g_coordBlip = 0;
}

void UpdateBlips(Ped playerPed, int slot)
{
    if (slot < 0 || slot > 2 || !g_slots[slot].valid)
    {
        RemoveAllBlips();
        return;
    }

    const SavedVehicleData& d = g_slots[slot];
    int sprite = d.isBike ? 226 : 225;
    int color = GetProtagonistBlipColor(slot);

    // Case 1: Vehicle is spawned in the world right now
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh) && !ENTITY::IS_ENTITY_DEAD(g_activeVeh))
    {
        if (g_coordBlip != 0 && UI::DOES_BLIP_EXIST(g_coordBlip))
        {
            UI::REMOVE_BLIP(&g_coordBlip);
            g_coordBlip = 0;
        }

        // Hide blip while sitting inside our Personal Vehicle
        if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false))
        {
            if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
                UI::REMOVE_BLIP(&g_entityBlip);
            g_entityBlip = 0;
            return;
        }

        if (g_entityBlip == 0 || !UI::DOES_BLIP_EXIST(g_entityBlip))
        {
            g_entityBlip = UI::ADD_BLIP_FOR_ENTITY(g_activeVeh);
            UI::SET_BLIP_SPRITE(g_entityBlip, sprite);
            UI::SET_BLIP_COLOUR(g_entityBlip, color);
            UI::SET_BLIP_AS_SHORT_RANGE(g_entityBlip, false);
        }
        return;
    }

    // Case 2: Vehicle is waiting at Home Spot (player is >150m away or waiting for spawn)
    if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
    {
        UI::REMOVE_BLIP(&g_entityBlip);
        g_entityBlip = 0;
    }

    if (g_coordBlip == 0 || !UI::DOES_BLIP_EXIST(g_coordBlip))
    {
        g_coordBlip = UI::ADD_BLIP_FOR_COORD(d.homeX, d.homeY, d.homeZ);
        UI::SET_BLIP_SPRITE(g_coordBlip, sprite);
        UI::SET_BLIP_COLOUR(g_coordBlip, color);
        UI::SET_BLIP_AS_SHORT_RANGE(g_coordBlip, false);
    }
}

void ApplyPersonalVehicleFlags(Vehicle veh)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh, true, true);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, true);
    VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false);
    VEHICLE::SET_VEHICLE_ALARM(veh, false);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, 1);
}

void CaptureVehicleCustomization(Vehicle veh, SavedVehicleData& d, bool updateHomeCoords)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    d.valid = 1;
    d.model = ENTITY::GET_ENTITY_MODEL(veh);
    d.isBike = (VEHICLE::IS_THIS_MODEL_A_BIKE(d.model) || VEHICLE::IS_THIS_MODEL_A_BICYCLE(d.model)) ? 1 : 0;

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

    memset(d.plateText, 0, sizeof(d.plateText));
    char* rawPlate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(veh);
    if (rawPlate != NULL)
    {
        int outIdx = 0;
        for (int i = 0; i < 8 && rawPlate[i] != '\0'; i++)
        {
            char c = rawPlate[i];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ')
                d.plateText[outIdx++] = c;
        }
        d.plateText[outIdx] = '\0';
    }
    if (d.plateText[0] == '\0')
        strcpy_s(d.plateText, sizeof(d.plateText), "PERSONAL");

    d.livery = VEHICLE::GET_VEHICLE_LIVERY(veh);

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

void ApplyVehicleCustomization(Vehicle veh, const SavedVehicleData& d)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    VEHICLE::SET_VEHICLE_MOD_KIT(veh, 0);

    for (int i = 1; i <= 14; i++)
    {
        if (d.extras[i] != -1 && VEHICLE::DOES_EXTRA_EXIST(veh, i))
            VEHICLE::SET_VEHICLE_EXTRA(veh, i, d.extras[i] == 1 ? 0 : 1);
    }

    VEHICLE::SET_VEHICLE_WHEEL_TYPE(veh, d.wheelType);

    for (int i = 0; i < 50; i++)
    {
        if (i == 18 || i == 20 || i == 22)
            continue;

        int maxMods = VEHICLE::GET_NUM_VEHICLE_MODS(veh, i);
        if (d.mods[i] >= 0 && d.mods[i] < maxMods)
        {
            BOOL customVar = FALSE;
            if (i == 23 && d.customTires) customVar = TRUE;
            if (i == 24 && d.customRearTires) customVar = TRUE;
            VEHICLE::SET_VEHICLE_MOD(veh, i, d.mods[i], customVar);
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
    VEHICLE::SET_VEHICLE_EXTRA_COLOURS(veh, d.pearlColor, d.wheelColor);

    if (d.hasCustomPrimary)
        VEHICLE::SET_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh, d.customPrimR, d.customPrimG, d.customPrimB);
    if (d.hasCustomSecondary)
        VEHICLE::SET_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh, d.customSecR, d.customSecG, d.customSecB);

    if (d.windowTint >= 0 && d.windowTint <= 6)
        VEHICLE::SET_VEHICLE_WINDOW_TINT(veh, d.windowTint);

    if (d.plateIndex >= 0 && d.plateIndex <= 5)
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, d.plateIndex);
    if (d.plateText[0] != '\0')
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT(veh, (char*)d.plateText);

    int liveryCount = VEHICLE::GET_VEHICLE_LIVERY_COUNT(veh);
    if (d.livery >= 0 && liveryCount > 0 && d.livery < liveryCount)
        VEHICLE::SET_VEHICLE_LIVERY(veh, d.livery);

    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(veh, d.bulletproofTires == 0);
    VEHICLE::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, d.smokeR, d.smokeG, d.smokeB);

    VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
    VEHICLE::SET_VEHICLE_FIXED(veh);
    ApplyPersonalVehicleFlags(veh);
}

void DespawnActiveVehicleInstance()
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
    g_wreckDetectedTime = 0;
    g_wasPlayerInActiveVeh = false;
}

void FlashVehicleLights(Vehicle veh)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;
    VEHICLE::SET_VEHICLE_LIGHTS(veh, 2);
    WAIT(150);
    if (ENTITY::DOES_ENTITY_EXIST(veh))
        VEHICLE::SET_VEHICLE_LIGHTS(veh, 0);
}

bool TrySpawnVehicleNearHome(int slot)
{
    const SavedVehicleData& d = g_slots[slot];
    if (!d.valid || d.model == 0)
        return false;

    if (!STREAMING::IS_MODEL_IN_CDIMAGE(d.model) || !STREAMING::IS_MODEL_A_VEHICLE(d.model))
        return false;

    STREAMING::REQUEST_COLLISION_AT_COORD(d.homeX, d.homeY, d.homeZ);
    STREAMING::REQUEST_MODEL(d.model);
    DWORD startWait = GetTickCount();
    while (!STREAMING::HAS_MODEL_LOADED(d.model))
    {
        WAIT(0);
        if (GetTickCount() - startWait > 4000)
            return false;
    }

    GAMEPLAY::CLEAR_AREA_OF_VEHICLES(d.homeX, d.homeY, d.homeZ, 3.5f, false, false, false, false, false);

    Vehicle veh = VEHICLE::CREATE_VEHICLE(d.model, d.homeX, d.homeY, d.homeZ + 0.15f, d.homeHeading, true, true);
    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(d.model);

    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return false;

    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(veh, true);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(veh, d.homeX, d.homeY, d.homeZ + 0.10f, false, false, true);
    ENTITY::SET_ENTITY_HEADING(veh, d.homeHeading);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(veh);

    ApplyVehicleCustomization(veh, d);
    g_activeVeh = veh;
    g_wreckDetectedTime = 0;
    return true;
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

void ClaimPersonalVehicle(int slot, Vehicle veh)
{
    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    if (g_activeVeh != 0 && g_activeVeh != veh)
    {
        if (g_entityBlip != 0 && UI::DOES_BLIP_EXIST(g_entityBlip))
            UI::REMOVE_BLIP(&g_entityBlip);
        g_entityBlip = 0;

        if (ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = veh;
    g_wreckDetectedTime = 0;

    ApplyPersonalVehicleFlags(g_activeVeh);
    CaptureVehicleCustomization(g_activeVeh, g_slots[slot], true);
    bool diskOk = SaveAllSlotsToDisk();

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CONFIRM_BEEP", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    FlashVehicleLights(g_activeVeh);

    if (diskOk)
    {
        char msg[256];
        sprintf_s(msg, sizeof(msg), "~g~Saved!~s~ File: %s", g_activeSavePath);
        ShowNotification(msg);
    }
    else
    {
        ShowNotification("~r~ERROR:~s~ Disk write failed on all paths!");
    }
}

void ReleasePersonalVehicle(int slot)
{
    RemoveAllBlips();

    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        FlashVehicleLights(g_activeVeh);
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = 0;
    g_wreckDetectedTime = 0;
    g_wasPlayerInActiveVeh = false;
    g_slots[slot].valid = 0;
    SaveAllSlotsToDisk();

    AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"CANCEL", (char*)"HUD_MINI_GAME_SOUNDSET", true);
    ShowNotification("~y~Personal Vehicle~s~ removed.");
}

void ScriptMain()
{
    memset(g_slots, 0, sizeof(g_slots));
    bool loadedOnBoot = LoadAllSlotsFromDisk();
    bool shownStartupNotice = false;

    while (true)
    {
        WAIT(0);

        Player player = PLAYER::PLAYER_ID();
        Ped playerPed = PLAYER::PLAYER_PED_ID();

        if (playerPed == 0 || !ENTITY::DOES_ENTITY_EXIST(playerPed))
            continue;

        // Wait until gameplay is genuinely active (not on loading screen or intro fade)
        if (!PLAYER::IS_PLAYER_PLAYING(player) || CAM::IS_SCREEN_FADED_OUT())
            continue;

        // Re-check disk if save game finished loading after script started
        if (!loadedOnBoot && (GetTickCount() - g_lastIniCheckTick > 3000))
        {
            g_lastIniCheckTick = GetTickCount();
            loadedOnBoot = LoadAllSlotsFromDisk();
        }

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

        if (!shownStartupNotice)
        {
            shownStartupNotice = true;
            if (g_slots[currentSlot].valid)
                ShowNotification("~b~Personal Vehicle~s~ restored from disk at Home Spot.");
        }

        // Character switch handling
        if (currentSlot != g_activeSlot)
        {
            DespawnActiveVehicleInstance();
            RemoveAllBlips();
            g_activeSlot = currentSlot;
            g_nextSpawnAttemptTick = 0;
        }

        // Reset car to Home Spot after Wasted / Busted
        if (g_wasDeadOrArrested)
        {
            g_wasDeadOrArrested = false;
            DespawnActiveVehicleInstance();
            g_nextSpawnAttemptTick = GetTickCount() + 1500;
        }

        // Manage saved Personal Vehicle for current protagonist
        if (g_slots[g_activeSlot].valid)
        {
            const SavedVehicleData& d = g_slots[g_activeSlot];
            Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
            float distToHome = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, d.homeX, d.homeY, d.homeZ);

            if (g_activeVeh == 0 || !ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            {
                g_activeVeh = 0;
                // Only spawn the 3D car when player is within 150m of Home Spot so map collision is 100% loaded!
                if (distToHome <= 150.0f && GetTickCount() >= g_nextSpawnAttemptTick)
                {
                    if (!TrySpawnVehicleNearHome(g_activeSlot))
                        g_nextSpawnAttemptTick = GetTickCount() + 2000;
                }
            }
            else if (IsVehicleDestroyedOrDrowned(g_activeVeh))
            {
                if (g_wreckDetectedTime == 0)
                {
                    g_wreckDetectedTime = GetTickCount();
                    ShowNotification("~r~Personal Vehicle~s~ destroyed. Respawning at Home Spot.");
                }
                else
                {
                    Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                    float distFromWreck = SYSTEM::VDIST(pPos.x, pPos.y, pPos.z, vPos.x, vPos.y, vPos.z);
                    bool outOfVeh = !PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false);

                    if (outOfVeh && (distFromWreck > 50.0f || (GetTickCount() - g_wreckDetectedTime > 15000)))
                    {
                        DespawnActiveVehicleInstance();
                        g_nextSpawnAttemptTick = GetTickCount() + 1000;
                    }
                }
            }
            else
            {
                // Re-assert mission entity flag so Rockstar safehouse garages never delete it
                if (!ENTITY::IS_ENTITY_A_MISSION_ENTITY(g_activeVeh))
                    ApplyPersonalVehicleFlags(g_activeVeh);

                bool inVehNow = (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false) != 0);
                if (g_wasPlayerInActiveVeh && !inVehNow)
                {
                    CaptureVehicleCustomization(g_activeVeh, g_slots[g_activeSlot], false);
                    SaveAllSlotsToDisk();
                }
                g_wasPlayerInActiveVeh = inVehNow;
            }

            UpdateBlips(playerPed, g_activeSlot);
        }

        // 'L' key (0x4C) works inside or within 5m of any vehicle
        bool isLDown = (GetAsyncKeyState(0x4C) & 0x8000) != 0;
        if (isLDown && !g_keyWasPressed)
        {
            g_keyWasPressed = true;

            if (UI::IS_PAUSE_MENU_ACTIVE())
                continue;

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
        else if (!isLDown)
        {
            g_keyWasPressed = false;
        }
    }
}
