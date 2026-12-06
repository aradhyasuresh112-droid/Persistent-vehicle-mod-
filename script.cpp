#include "script.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

struct SavedVehicleData
{
    bool valid;
    DWORD model;
    float homeX, homeY, homeZ, homeHeading;

    int primaryColor, secondaryColor;
    int pearlColor, wheelColor;
    int mod1a, mod1b, mod1c;
    int mod2a, mod2b;
    bool hasCustomPrimary, hasCustomSecondary;
    int customPrimR, customPrimG, customPrimB;
    int customSecR, customSecG, customSecB;

    int wheelType;
    int windowTint;
    int plateIndex;
    char plateText[16];
    int livery;
    int interiorColor;
    int dashboardColor;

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
};

static SavedVehicleData g_slots[3];
static Vehicle g_activeVeh = 0;
static Blip g_activeBlip = 0;
static int g_activeSlot = -1;
static bool g_keyWasPressed = false;
static bool g_wasPlayerInActiveVeh = false;
static bool g_wasDeadOrArrested = false;
static DWORD g_wreckDetectedTime = 0;
static char g_iniPath[MAX_PATH] = { 0 };

void InitIniPath()
{
    if (g_iniPath[0] != '\0')
        return;

    HMODULE hMod = NULL;
    GetModuleHandleExA(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCSTR)&InitIniPath,
        &hMod
    );
    GetModuleFileNameA(hMod, g_iniPath, MAX_PATH);
    char* dot = strrchr(g_iniPath, '.');
    if (dot)
        strcpy_s(dot, MAX_PATH - (dot - g_iniPath), ".ini");
    else
        strcat_s(g_iniPath, MAX_PATH, ".ini");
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
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_zero"))
        return 0;
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_one"))
        return 1;
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_two"))
        return 2;
    return 0;
}

int GetProtagonistBlipColor(int slot)
{
    if (slot == 0) return 42;
    if (slot == 1) return 43;
    if (slot == 2) return 44;
    return 3;
}

const char* GetSlotSection(int slot)
{
    if (slot == 0) return "Michael";
    if (slot == 1) return "Franklin";
    return "Trevor";
}

void WriteIntIni(const char* sec, const char* key, int val)
{
    char buf[32];
    sprintf_s(buf, "%d", val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

void WriteUIntIni(const char* sec, const char* key, DWORD val)
{
    char buf[32];
    sprintf_s(buf, "%u", (unsigned int)val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

void WriteFloatIni(const char* sec, const char* key, float val)
{
    char buf[48];
    sprintf_s(buf, "%.4f", val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

int ReadIntIni(const char* sec, const char* key, int defVal)
{
    return (int)GetPrivateProfileIntA(sec, key, defVal, g_iniPath);
}

DWORD ReadUIntIni(const char* sec, const char* key, DWORD defVal)
{
    char buf[32], defBuf[32];
    sprintf_s(defBuf, "%u", (unsigned int)defVal);
    GetPrivateProfileStringA(
        sec, key, defBuf, buf, sizeof(buf), g_iniPath
    );
    return (DWORD)strtoul(buf, NULL, 10);
}

float ReadFloatIni(const char* sec, const char* key, float defVal)
{
    char buf[48], defBuf[48];
    sprintf_s(defBuf, "%.4f", defVal);
    GetPrivateProfileStringA(
        sec, key, defBuf, buf, sizeof(buf), g_iniPath
    );
    return (float)atof(buf);
}

void SaveSlotToIni(int slot)
{
    InitIniPath();
    const char* sec = GetSlotSection(slot);
    SavedVehicleData& d = g_slots[slot];

    WriteIntIni(sec, "Valid", d.valid ? 1 : 0);
    if (!d.valid)
        return;

    WriteUIntIni(sec, "Model", d.model);
    WriteFloatIni(sec, "HomeX", d.homeX);
    WriteFloatIni(sec, "HomeY", d.homeY);
    WriteFloatIni(sec, "HomeZ", d.homeZ);
    WriteFloatIni(sec, "HomeHeading", d.homeHeading);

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
    WriteIntIni(sec, "InteriorColor", d.interiorColor);
    WriteIntIni(sec, "DashboardColor", d.dashboardColor);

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
        sprintf_s(key, "Neon%d", i);
        WriteIntIni(sec, key, d.neonEnabled[i] ? 1 : 0);
    }
    WriteIntIni(sec, "NeonR", d.neonR);
    WriteIntIni(sec, "NeonG", d.neonG);
    WriteIntIni(sec, "NeonB", d.neonB);

    for (int i = 0; i < 50; i++)
    {
        char key[16];
        sprintf_s(key, "Mod%d", i);
        WriteIntIni(sec, key, d.mods[i]);
    }

    for (int i = 1; i <= 14; i++)
    {
        char key[16];
        sprintf_s(key, "Extra%d", i);
        WriteIntIni(sec, key, d.extras[i]);
    }
}

void LoadAllSlotsFromIni()
{
    InitIniPath();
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

        d.homeX = ReadFloatIni(sec, "HomeX", 0.0f);
        d.homeY = ReadFloatIni(sec, "HomeY", 0.0f);
        d.homeZ = ReadFloatIni(sec, "HomeZ", 0.0f);
        d.homeHeading = ReadFloatIni(sec, "HomeHeading", 0.0f);

        d.primaryColor = ReadIntIni(sec, "PrimaryColor", 0);
        d.secondaryColor = ReadIntIni(sec, "SecondaryColor", 0);
        d.pearlColor = ReadIntIni(sec, "PearlColor", 0);
        d.wheelColor = ReadIntIni(sec, "WheelColor", 0);
        d.mod1a = ReadIntIni(sec, "Mod1A", 0);
        d.mod1b = ReadIntIni(sec, "Mod1B", 0);
        d.mod1c = ReadIntIni(sec, "Mod1C", 0);
        d.mod2a = ReadIntIni(sec, "Mod2A", 0);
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
        d.windowTint = ReadIntIni(sec, "WindowTint", 0);
        d.plateIndex = ReadIntIni(sec, "PlateIndex", 0);
        GetPrivateProfileStringA(
            sec, "PlateText", "PERSONAL",
            d.plateText, sizeof(d.plateText), g_iniPath
        );
        d.livery = ReadIntIni(sec, "Livery", -1);
        d.interiorColor = ReadIntIni(sec, "InteriorColor", -1);
        d.dashboardColor = ReadIntIni(sec, "DashboardColor", -1);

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
            sprintf_s(key, "Neon%d", i);
            d.neonEnabled[i] = (ReadIntIni(sec, key, 0) != 0);
        }
        d.neonR = ReadIntIni(sec, "NeonR", 255);
        d.neonG = ReadIntIni(sec, "NeonG", 255);
        d.neonB = ReadIntIni(sec, "NeonB", 255);

        for (int i = 0; i < 50; i++)
        {
            char key[16];
            sprintf_s(key, "Mod%d", i);
            d.mods[i] = ReadIntIni(sec, key, -1);
        }

        for (int i = 1; i <= 14; i++)
        {
            char key[16];
            sprintf_s(key, "Extra%d", i);
            d.extras[i] = ReadIntIni(sec, key, -1);
        }
    }
}

void CaptureVehicleCustomization(
    Vehicle veh, SavedVehicleData& d, bool updateHomeCoords)
{
    d.valid = true;
    d.model = ENTITY::GET_ENTITY_MODEL(veh);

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

    d.hasCustomPrimary =
        (VEHICLE::GET_IS_VEHICLE_PRIMARY_COLOUR_CUSTOM(veh) != 0);
    if (d.hasCustomPrimary)
    {
        VEHICLE::GET_VEHICLE_CUSTOM_PRIMARY_COLOUR(
            veh, &d.customPrimR, &d.customPrimG, &d.customPrimB
        );
    }

    d.hasCustomSecondary =
        (VEHICLE::GET_IS_VEHICLE_SECONDARY_COLOUR_CUSTOM(veh) != 0);
    if (d.hasCustomSecondary)
    {
        VEHICLE::GET_VEHICLE_CUSTOM_SECONDARY_COLOUR(
            veh, &d.customSecR, &d.customSecG, &d.customSecB
        );
    }

    d.wheelType = VEHICLE::GET_VEHICLE_WHEEL_TYPE(veh);
    d.windowTint = VEHICLE::GET_VEHICLE_WINDOW_TINT(veh);
    d.plateIndex = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh);

    char* plate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(veh);
    if (plate)
        strncpy_s(d.plateText, sizeof(d.plateText), plate, _TRUNCATE);
    else
        strcpy_s(d.plateText, sizeof(d.plateText), "PERSONAL");

    d.livery = VEHICLE::GET_VEHICLE_LIVERY(veh);

    d.interiorColor = -1;
    d.dashboardColor = -1;
    invoke<Void>(0x7D1464D472D32136, veh, &d.interiorColor);
    invoke<Void>(0xB7635E80A5C31BFF, veh, &d.dashboardColor);

    d.bulletproofTires = (VEHICLE::GET_VEHICLE_TYRES_CAN_BURST(veh) == 0);
    d.customTires = (VEHICLE::GET_VEHICLE_MOD_VARIATION(veh, 23) != 0);
    d.customRearTires = (VEHICLE::GET_VEHICLE_MOD_VARIATION(veh, 24) != 0);

    d.turbo = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 18) != 0);
    d.tireSmokeToggle = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 20) != 0);
    d.xenon = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 22) != 0);
    VEHICLE::GET_VEHICLE_TYRE_SMOKE_COLOR(
        veh, &d.smokeR, &d.smokeG, &d.smokeB
    );

    for (int i = 0; i < 4; i++)
        d.neonEnabled[i] = (VEHICLE::_IS_VEHICLE_NEON_LIGHT_ENABLED(veh, i) != 0);
    VEHICLE::_GET_VEHICLE_NEON_LIGHTS_COLOUR(
        veh, &d.neonR, &d.neonG, &d.neonB
    );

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

void ApplyPersonalVehicleFlags(Vehicle veh)
{
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh, true, true);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, true);
    VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false);
    VEHICLE::SET_VEHICLE_ALARM(veh, false);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, 1);
    invoke<Void>(0xDBC631F109350B8C, veh, true);
    invoke<Void>(0xAD2D28A1AFDFF131, veh, false);
}

void ApplyVehicleCustomization(Vehicle veh, const SavedVehicleData& d)
{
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
        if (d.mods[i] >= 0)
        {
            BOOL var = FALSE;
            if (i == 23) var = d.customTires ? TRUE : FALSE;
            if (i == 24) var = d.customRearTires ? TRUE : FALSE;
            VEHICLE::SET_VEHICLE_MOD(veh, i, d.mods[i], var);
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
    {
        VEHICLE::SET_VEHICLE_CUSTOM_PRIMARY_COLOUR(
            veh, d.customPrimR, d.customPrimG, d.customPrimB
        );
    }
    else
    {
        VEHICLE::CLEAR_VEHICLE_CUSTOM_PRIMARY_COLOUR(veh);
    }

    if (d.hasCustomSecondary)
    {
        VEHICLE::SET_VEHICLE_CUSTOM_SECONDARY_COLOUR(
            veh, d.customSecR, d.customSecG, d.customSecB
        );
    }
    else
    {
        VEHICLE::CLEAR_VEHICLE_CUSTOM_SECONDARY_COLOUR(veh);
    }

    if (d.interiorColor >= 0)
        invoke<Void>(0xF40DD601A65F7F19, veh, d.interiorColor);
    if (d.dashboardColor >= 0)
        invoke<Void>(0x6089CDF6A57F326C, veh, d.dashboardColor);

    if (d.windowTint >= 0)
        VEHICLE::SET_VEHICLE_WINDOW_TINT(veh, d.windowTint);

    VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, d.plateIndex);
    VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT(veh, (char*)d.plateText);

    if (d.livery >= 0)
        VEHICLE::SET_VEHICLE_LIVERY(veh, d.livery);

    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(veh, !d.bulletproofTires);
    VEHICLE::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, d.smokeR, d.smokeG, d.smokeB);

    for (int i = 0; i < 4; i++)
        VEHICLE::_SET_VEHICLE_NEON_LIGHT_ENABLED(veh, i, d.neonEnabled[i]);
    VEHICLE::_SET_VEHICLE_NEON_LIGHTS_COLOUR(veh, d.neonR, d.neonG, d.neonB);

    VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
    VEHICLE::SET_VEHICLE_FIXED(veh);
    ApplyPersonalVehicleFlags(veh);
}

void RemoveActiveBlip()
{
    if (g_activeBlip != 0 && UI::DOES_BLIP_EXIST(g_activeBlip))
        UI::REMOVE_BLIP(&g_activeBlip);
    g_activeBlip = 0;
}

void UpdateBlipVisibility(Ped playerPed, int slot)
{
    if (g_activeVeh == 0 ||
        !ENTITY::DOES_ENTITY_EXIST(g_activeVeh) ||
        ENTITY::IS_ENTITY_DEAD(g_activeVeh))
    {
        RemoveActiveBlip();
        return;
    }

    if (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false))
    {
        RemoveActiveBlip();
        return;
    }

    if (g_activeBlip == 0 || !UI::DOES_BLIP_EXIST(g_activeBlip))
    {
        g_activeBlip = UI::ADD_BLIP_FOR_ENTITY(g_activeVeh);
        Hash model = ENTITY::GET_ENTITY_MODEL(g_activeVeh);
        bool isBike = VEHICLE::IS_THIS_MODEL_A_BIKE(model) ||
                      VEHICLE::IS_THIS_MODEL_A_BICYCLE(model);
        int sprite = isBike ? 226 : 225;
        UI::SET_BLIP_SPRITE(g_activeBlip, sprite);
        UI::SET_BLIP_COLOUR(g_activeBlip, GetProtagonistBlipColor(slot));
        UI::SET_BLIP_AS_SHORT_RANGE(g_activeBlip, false);

        invoke<Void>(0xF9113A30DE5C6670, (char*)"STRING");
        UI::_ADD_TEXT_COMPONENT_STRING((char*)"Personal Vehicle");
        invoke<Void>(0xBC38B49BCB83BC9B, g_activeBlip);
    }
}

void DespawnActiveVehicleInstance()
{
    RemoveActiveBlip();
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
    VEHICLE::SET_VEHICLE_LIGHTS(veh, 2);
    WAIT(150);
    if (ENTITY::DOES_ENTITY_EXIST(veh))
        VEHICLE::SET_VEHICLE_LIGHTS(veh, 0);
}

bool SpawnPersonalVehicleAtHome(int slot)
{
    SavedVehicleData& d = g_slots[slot];
    if (!d.valid || d.model == 0)
        return false;

    if (!STREAMING::IS_MODEL_IN_CDIMAGE(d.model) ||
        !STREAMING::IS_MODEL_A_VEHICLE(d.model))
    {
        return false;
    }

    STREAMING::REQUEST_MODEL(d.model);
    DWORD startWait = GetTickCount();
    while (!STREAMING::HAS_MODEL_LOADED(d.model))
    {
        WAIT(0);
        if (GetTickCount() - startWait > 5000)
            return false;
    }

    GAMEPLAY::CLEAR_AREA_OF_VEHICLES(
        d.homeX, d.homeY, d.homeZ, 3.5f,
        false, false, false, false, false
    );

    Vehicle veh = VEHICLE::CREATE_VEHICLE(
        d.model, d.homeX, d.homeY, d.homeZ, d.homeHeading, false, true
    );
    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(d.model);

    if (veh == 0 || !ENTITY::DOES_ENTITY_EXIST(veh))
        return false;

    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(
        veh, d.homeX, d.homeY, d.homeZ, false, false, true
    );
    ENTITY::SET_ENTITY_HEADING(veh, d.homeHeading);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(veh);

    ApplyVehicleCustomization(veh, d);
    g_activeVeh = veh;
    g_wreckDetectedTime = 0;
    return true;
}

void ClaimPersonalVehicle(int slot, Vehicle veh)
{
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    if (g_activeVeh != 0 && g_activeVeh != veh)
    {
        RemoveActiveBlip();
        if (ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = veh;
    g_wreckDetectedTime = 0;

    ApplyPersonalVehicleFlags(g_activeVeh);
    CaptureVehicleCustomization(g_activeVeh, g_slots[slot], true);
    SaveSlotToIni(slot);

    AUDIO::PLAY_SOUND_FRONTEND(
        -1, (char*)"CONFIRM_BEEP", (char*)"HUD_MINI_GAME_SOUNDSET", true
    );
    FlashVehicleLights(g_activeVeh);
    ShowNotification("~b~Personal Vehicle~s~ saved at this home location.");
}

void ReleasePersonalVehicle(int slot)
{
    RemoveActiveBlip();
    if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
    {
        FlashVehicleLights(g_activeVeh);
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_activeVeh);
    }

    g_activeVeh = 0;
    g_wreckDetectedTime = 0;
    g_wasPlayerInActiveVeh = false;
    g_slots[slot].valid = false;
    SaveSlotToIni(slot);

    AUDIO::PLAY_SOUND_FRONTEND(
        -1, (char*)"CANCEL", (char*)"HUD_MINI_GAME_SOUNDSET", true
    );
    ShowNotification("~y~Personal Vehicle~s~ removed.");
}

bool IsVehicleDestroyedOrDrowned(Vehicle veh)
{
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
        return true;
    if (ENTITY::IS_ENTITY_DEAD(veh))
        return true;
    if (VEHICLE::GET_VEHICLE_ENGINE_HEALTH(veh) <= -3999.0f)
        return true;
    if (ENTITY::IS_ENTITY_IN_WATER(veh) &&
        !VEHICLE::IS_VEHICLE_DRIVEABLE(veh, false))
    {
        return true;
    }
    return false;
}

void ScriptMain()
{
    LoadAllSlotsFromIni();

    while (DLC2::GET_IS_LOADING_SCREEN_ACTIVE())
        WAIT(500);
    WAIT(1500);

    while (true)
    {
        WAIT(0);

        Player player = PLAYER::PLAYER_ID();
        Ped playerPed = PLAYER::PLAYER_PED_ID();
        if (!ENTITY::DOES_ENTITY_EXIST(playerPed))
            continue;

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

        if (currentSlot != g_activeSlot)
        {
            DespawnActiveVehicleInstance();
            g_activeSlot = currentSlot;
            if (g_slots[g_activeSlot].valid)
                SpawnPersonalVehicleAtHome(g_activeSlot);
        }

        if (g_wasDeadOrArrested)
        {
            g_wasDeadOrArrested = false;
            WAIT(1000);
            if (g_slots[g_activeSlot].valid)
            {
                DespawnActiveVehicleInstance();
                SpawnPersonalVehicleAtHome(g_activeSlot);
            }
        }

        if (g_slots[g_activeSlot].valid)
        {
            if (g_activeVeh == 0 || !ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
            {
                SpawnPersonalVehicleAtHome(g_activeSlot);
            }
            else if (IsVehicleDestroyedOrDrowned(g_activeVeh))
            {
                RemoveActiveBlip();
                if (g_wreckDetectedTime == 0)
                {
                    g_wreckDetectedTime = GetTickCount();
                    ShowNotification(
                        "~r~Personal Vehicle~s~ destroyed. "
                        "Respawning at home spot."
                    );
                }
                else
                {
                    Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
                    Vector3 vPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                    float distFromWreck = SYSTEM::VDIST(
                        pPos.x, pPos.y, pPos.z,
                        vPos.x, vPos.y, vPos.z
                    );

                    bool outOfVeh = !PED::IS_PED_IN_VEHICLE(
                        playerPed, g_activeVeh, false
                    );
                    bool readyToRespawn =
                        distFromWreck > 50.0f ||
                        (GetTickCount() - g_wreckDetectedTime > 15000);

                    if (outOfVeh && readyToRespawn)
                    {
                        DespawnActiveVehicleInstance();
                        SpawnPersonalVehicleAtHome(g_activeSlot);
                    }
                }
            }
            else
            {
                bool inVehNow =
                    (PED::IS_PED_IN_VEHICLE(playerPed, g_activeVeh, false) != 0);

                if (g_wasPlayerInActiveVeh && !inVehNow)
                {
                    CaptureVehicleCustomization(
                        g_activeVeh, g_slots[g_activeSlot], false
                    );
                    SaveSlotToIni(g_activeSlot);
                }
                g_wasPlayerInActiveVeh = inVehNow;

                UpdateBlipVisibility(playerPed, g_activeSlot);
            }
        }

        bool isLDown = (GetAsyncKeyState(0x4C) & 0x8000) != 0;
        if (isLDown && !g_keyWasPressed)
        {
            g_keyWasPressed = true;

            if (!CONTROLS::_IS_INPUT_DISABLED(2))
                continue;

            Vehicle targetVeh = 0;

            if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, false))
            {
                targetVeh = PED::GET_VEHICLE_PED_IS_IN(playerPed, false);
            }
            else
            {
                Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);
                targetVeh = VEHICLE::GET_CLOSEST_VEHICLE(
                    pPos.x, pPos.y, pPos.z, 5.0f, 0, 71
                );

                if (g_activeVeh != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeVeh))
                {
                    Vector3 aPos = ENTITY::GET_ENTITY_COORDS(g_activeVeh, true);
                    float dAct = SYSTEM::VDIST(
                        pPos.x, pPos.y, pPos.z,
                        aPos.x, aPos.y, aPos.z
                    );
                    if (dAct <= 5.0f)
                        targetVeh = g_activeVeh;
                }
            }

            if (targetVeh != 0 &&
                ENTITY::DOES_ENTITY_EXIST(targetVeh) &&
                !IsVehicleDestroyedOrDrowned(targetVeh))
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
