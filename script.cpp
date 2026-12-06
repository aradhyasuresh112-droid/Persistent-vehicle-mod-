#include "script.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct SavedVehicleData
{
    bool valid;
    DWORD model;
    float homeX;
    float homeY;
    float homeZ;
    float homeHeading;

    int primaryColor;
    int secondaryColor;
    int pearlColor;
    int wheelColor;

    int wheelType;
    int windowTint;
    int plateIndex;
    char plateText[16];
    int livery;

    bool bulletproofTires;
    bool customTires;
    bool customRearTires;
    bool turbo;
    bool xenon;
    bool tireSmokeToggle;
    int smokeR;
    int smokeG;
    int smokeB;

    int mods[50];
    int extras[16];
};

static SavedVehicleData g_slots[3];
static Vehicle g_activeVeh = 0;
static Blip g_activeBlip = 0;
static int g_activeSlot = -1;
static bool g_keyWasPressed = false;
static bool g_wasPlayerInActiveVeh = false;
static bool g_wasDeadOrArrested = false;
static DWORD g_wreckDetectedTime = 0;
static const char* g_iniPath = ".\\PersonalVehicle.ini";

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
        return 0;
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_one"))
        return 1;
    if (model == GAMEPLAY::GET_HASH_KEY((char*)"player_two"))
        return 2;
    return 0;
}

int GetProtagonistBlipColor(int slot)
{
    if (slot == 0) return 42; // Michael Blue
    if (slot == 1) return 43; // Franklin Green
    if (slot == 2) return 44; // Trevor Orange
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
    char buf[32] = { 0 };
    sprintf_s(buf, sizeof(buf), "%d", val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

void WriteUIntIni(const char* sec, const char* key, DWORD val)
{
    char buf[32] = { 0 };
    sprintf_s(buf, sizeof(buf), "%u", (unsigned int)val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

void WriteFloatIni(const char* sec, const char* key, float val)
{
    char buf[48] = { 0 };
    sprintf_s(buf, sizeof(buf), "%.4f", val);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

int ReadIntIni(const char* sec, const char* key, int defVal)
{
    return (int)GetPrivateProfileIntA(sec, key, defVal, g_iniPath);
}

DWORD ReadUIntIni(const char* sec, const char* key, DWORD defVal)
{
    char buf[32] = { 0 };
    char defBuf[32] = { 0 };
    sprintf_s(defBuf, sizeof(defBuf), "%u", (unsigned int)defVal);
    GetPrivateProfileStringA(sec, key, defBuf, buf, sizeof(buf), g_iniPath);
    return (DWORD)strtoul(buf, NULL, 10);
}

float ReadFloatIni(const char* sec, const char* key, float defVal)
{
    char buf[48] = { 0 };
    char defBuf[48] = { 0 };
    sprintf_s(defBuf, sizeof(defBuf), "%.4f", defVal);
    GetPrivateProfileStringA(sec, key, defBuf, buf, sizeof(buf), g_iniPath);
    return (float)atof(buf);
}

void SaveSlotToIni(int slot)
{
    if (slot < 0 || slot >= 3)
        return;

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

    WriteIntIni(sec, "WheelType", d.wheelType);
    WriteIntIni(sec, "WindowTint", d.windowTint);
    WriteIntIni(sec, "PlateIndex", d.plateIndex);
    WritePrivateProfileStringA(sec, "PlateText", d.plateText, g_iniPath);
    WriteIntIni(sec, "Livery", d.livery);

    WriteIntIni(sec, "BulletproofTires", d.bulletproofTires ? 1 : 0);
    WriteIntIni(sec, "CustomTires", d.customTires ? 1 : 0);
    WriteIntIni(sec, "CustomRearTires", d.customRearTires ? 1 : 0);
    WriteIntIni(sec, "Turbo", d.turbo ? 1 : 0);
    WriteIntIni(sec, "Xenon", d.xenon ? 1 : 0);
    WriteIntIni(sec, "TireSmokeToggle", d.tireSmokeToggle ? 1 : 0);
    WriteIntIni(sec, "SmokeR", d.smokeR);
    WriteIntIni(sec, "SmokeG", d.smokeG);
    WriteIntIni(sec, "SmokeB", d.smokeB);

    for (int i = 0; i < 50; i++)
    {
        char key[16] = { 0 };
        sprintf_s(key, sizeof(key), "Mod%d", i);
        WriteIntIni(sec, key, d.mods[i]);
    }

    for (int i = 1; i <= 14; i++)
    {
        char key[16] = { 0 };
        sprintf_s(key, sizeof(key), "Extra%d", i);
        WriteIntIni(sec, key, d.extras[i]);
    }
}

void LoadAllSlotsFromIni()
{
    for (int s = 0; s < 3; s++)
    {
        const char* sec = GetSlotSection(s);
        SavedVehicleData& d = g_slots[s];
        memset(&d, 0, sizeof(SavedVehicleData));
        strcpy_s(d.plateText, sizeof(d.plateText), "PERSONAL");

        for (int i = 0; i < 50; i++)
            d.mods[i] = -1;
        for (int i = 0; i < 16; i++)
            d.extras[i] = -1;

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

        d.wheelType = ReadIntIni(sec, "WheelType", 0);
        d.windowTint = ReadIntIni(sec, "WindowTint", -1);
        d.plateIndex = ReadIntIni(sec, "PlateIndex", 0);
        GetPrivateProfileStringA(sec, "PlateText", "PERSONAL", d.plateText, sizeof(d.plateText), g_iniPath);
        d.plateText[15] = '\0';
        d.livery = ReadIntIni(sec, "Livery", -1);

        d.bulletproofTires = (ReadIntIni(sec, "BulletproofTires", 0) != 0);
        d.customTires = (ReadIntIni(sec, "CustomTires", 0) != 0);
        d.customRearTires = (ReadIntIni(sec, "CustomRearTires", 0) != 0);
        d.turbo = (ReadIntIni(sec, "Turbo", 0) != 0);
        d.xenon = (ReadIntIni(sec, "Xenon", 0) != 0);
        d.tireSmokeToggle = (ReadIntIni(sec, "TireSmokeToggle", 0) != 0);
        d.smokeR = ReadIntIni(sec, "SmokeR", 255);
        d.smokeG = ReadIntIni(sec, "SmokeG", 255);
        d.smokeB = ReadIntIni(sec, "SmokeB", 255);

        for (int i = 0; i < 50; i++)
        {
            char key[16] = { 0 };
            sprintf_s(key, sizeof(key), "Mod%d", i);
            d.mods[i] = ReadIntIni(sec, key, -1);
        }

        for (int i = 1; i <= 14; i++)
        {
            char key[16] = { 0 };
            sprintf_s(key, sizeof(key), "Extra%d", i);
            d.extras[i] = ReadIntIni(sec, key, -1);
        }
    }
}

void CaptureVehicleCustomization(Vehicle veh, SavedVehicleData& d, bool updateHomeCoords)
{
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
        return;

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

    d.wheelType = VEHICLE::GET_VEHICLE_WHEEL_TYPE(veh);
    d.windowTint = VEHICLE::GET_VEHICLE_WINDOW_TINT(veh);
    d.plateIndex = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh);

    char* plate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(veh);
    if (plate && plate[0] != '\0')
    {
        int outIdx = 0;
        for (int i = 0; plate[i] != '\0' && outIdx < 8; i++)
        {
            unsigned char c = (unsigned char)plate[i];
            if (c >= 32 && c <= 126)
                d.plateText[outIdx++] = (char)c;
        }
        d.plateText[outIdx] = '\0';
        if (outIdx == 0)
            strcpy_s(d.plateText, sizeof(d.plateText), "PERSONAL");
    }
    else
    {
        strcpy_s(d.plateText, sizeof(d.plateText), "PERSONAL");
    }

    d.livery = VEHICLE::GET_VEHICLE_LIVERY(veh);

    d.bulletproofTires = (VEHICLE::GET_VEHICLE_TYRES_CAN_BURST(veh) == 0);
    d.customTires = (VEHICLE::GET_VEHICLE_MOD_VARIATION(veh, 23) != 0);
    d.customRearTires = (VEHICLE::GET_VEHICLE_MOD_VARIATION(veh, 24) != 0);

    d.turbo = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 18) != 0);
    d.tireSmokeToggle = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 20) != 0);
    d.xenon = (VEHICLE::IS_TOGGLE_MOD_ON(veh, 22) != 0);
    VEHICLE::GET_VEHICLE_TYRE_SMOKE_COLOR(veh, &d.smokeR, &d.smokeG, &d.smokeB);

    for (int i = 0; i < 50; i++)
    {
        int numMods = VEHICLE::GET_NUM_VEHICLE_MODS(veh, i);
        if (numMods > 0)
            d.mods[i] = VEHICLE::GET_VEHICLE_MOD(veh, i);
        else
            d.mods[i] = -1;
    }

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
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh, true, true);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, true);
    VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false);
    VEHICLE::SET_VEHICLE_ALARM(veh, false);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, 1);
}

void ApplyVehicleCustomization(Vehicle veh, const SavedVehicleData& d)
{
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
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

        int numMods = VEHICLE::GET_NUM_VEHICLE_MODS(veh, i);
        if (d.mods[i] >= 0 && d.mods[i] < numMods)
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

    VEHICLE::SET_VEHICLE_COLOURS(veh, d.primaryColor, d.secondaryColor);
    VEHICLE::SET_VEHICLE_EXTRA_COLOURS(veh, d.pearlColor, d.wheelColor);

    if (d.windowTint >= 0 && d.windowTint <= 6)
        VEHICLE::SET_VEHICLE_WINDOW_TINT(veh, d.windowTint);

    VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, d.plateIndex);
    if (d.plateText[0] != '\0')
        VEHICLE::SET_VEHICLE_NUMBER_PLATE_TEXT(veh, (char*)d.plateText);

    if (d.livery >= 0)
    {
        int liveryCount = VEHICLE::GET_VEHICLE_LIVERY_COUNT(veh);
        if (liveryCount > 0 && d.livery < liveryCount)
            VEHICLE::SET_VEHICLE_LIVERY(veh, d.livery);
    }

    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(veh, !d.bulletproofTires);
    VEHICLE::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, d.smokeR, d.smokeG, d.smokeB);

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
        if (g_activeBlip != 0 && UI::DOES_BLIP_EXIST(g_activeBlip))
        {
            Hash model = ENTITY::GET_ENTITY_MODEL(g_activeVeh);
            bool isBike = VEHICLE::IS_THIS_MODEL_A_BIKE(model) ||
                          VEHICLE::IS_THIS_MODEL_A_BICYCLE(model);
            int sprite = isBike ? 226 : 225;
            UI::SET_BLIP_SPRITE(g_activeBlip, sprite);
            UI::SET_BLIP_COLOUR(g_activeBlip, GetProtagonistBlipColor(slot));
            UI::SET_BLIP_AS_SHORT_RANGE(g_activeBlip, false);
        }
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
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
        return;
    VEHICLE::SET_VEHICLE_LIGHTS(veh, 2);
    WAIT(150);
    if (ENTITY::DOES_ENTITY_EXIST(veh))
        VEHICLE::SET_VEHICLE_LIGHTS(veh, 0);
}

bool SpawnPersonalVehicleAtHome(int slot)
{
    if (slot < 0 || slot >= 3)
        return false;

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
    if (slot < 0 || slot >= 3 || !ENTITY::DOES_ENTITY_EXIST(veh))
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
    if (slot < 0 || slot >= 3)
        return;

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
    WAIT(3500);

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
        if (currentSlot < 0 || currentSlot >= 3)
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
