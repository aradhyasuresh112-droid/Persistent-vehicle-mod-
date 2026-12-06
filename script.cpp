#include "script.h"
#include <windows.h>

// Global state for the saved personal vehicle
static Vehicle g_personalVehicle = 0;
static Blip g_personalBlip = 0;
static bool g_isLocked = false;
static bool g_keyWasPressed = false;

// Helper to display clean GTA V bottom-left notifications
void ShowNotification(const char* text)
{
    UI::_SET_NOTIFICATION_TEXT_ENTRY("STRING");
    UI::_ADD_TEXT_COMPONENT_STRING(const_cast<char*>(text));
    UI::_DRAW_NOTIFICATION(false, false);
}

// Safely remove the map blip if it exists
void RemoveVehicleBlip()
{
    if (g_personalBlip != 0 && UI::DOES_BLIP_EXIST(g_personalBlip))
    {
        UI::REMOVE_BLIP(&g_personalBlip);
    }
    g_personalBlip = 0;
}

// Safely release the previous personal vehicle so we never leak entities
void ReleasePersonalVehicle(bool notify)
{
    RemoveVehicleBlip();

    if (g_personalVehicle != 0 && ENTITY::DOES_ENTITY_EXIST(g_personalVehicle))
    {
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_personalVehicle, 1); // 1 = Unlocked
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&g_personalVehicle);
    }

    g_personalVehicle = 0;
    g_isLocked = false;

    if (notify)
    {
        ShowNotification("~y~Personal Vehicle~s~ unlocked and removed.");
    }
}

// Flash vehicle lights for visual feedback
void FlashVehicleLights(Vehicle veh)
{
    VEHICLE::SET_VEHICLE_LIGHTS(veh, 2); // Force lights on
    WAIT(150);
    if (ENTITY::DOES_ENTITY_EXIST(veh))
    {
        VEHICLE::SET_VEHICLE_LIGHTS(veh, 0); // Back to normal
    }
}

// Claim a vehicle as your persistent personal vehicle
void SetPersonalVehicle(Vehicle veh)
{
    if (!ENTITY::DOES_ENTITY_EXIST(veh))
        return;

    // Release any previously saved vehicle first
    if (g_personalVehicle != 0 && g_personalVehicle != veh)
    {
        ReleasePersonalVehicle(false);
    }

    g_personalVehicle = veh;
    g_isLocked = true;

    // Prevent the game from despawning the vehicle
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_personalVehicle, true, true);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(g_personalVehicle, true);
    VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(g_personalVehicle, false);

    // Lock doors against NPCs/peds (2 = Locked)
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_personalVehicle, 2);

    // Create personal vehicle map blip
    RemoveVehicleBlip();
    g_personalBlip = UI::ADD_BLIP_FOR_ENTITY(g_personalVehicle);
    UI::SET_BLIP_SPRITE(g_personalBlip, 225); // Standard Personal Vehicle icon
    UI::SET_BLIP_COLOUR(g_personalBlip, 3);   // Light Blue
    UI::SET_BLIP_AS_SHORT_RANGE(g_personalBlip, false);

    UI::BEGIN_TEXT_COMMAND_SET_BLIP_NAME("STRING");
    UI::_ADD_TEXT_COMPONENT_STRING("Personal Vehicle");
    UI::END_TEXT_COMMAND_SET_BLIP_NAME(g_personalBlip);

    AUDIO::PLAY_SOUND_FRONTEND(-1, "CONFIRM_BEEP", "HUD_MINI_GAME_SOUNDSET", true);
    FlashVehicleLights(g_personalVehicle);
    ShowNotification("~b~Personal Vehicle~s~ saved and locked.");
}

void ScriptMain()
{
    while (true)
    {
        WAIT(0);

        Ped playerPed = PLAYER::PLAYER_PED_ID();
        if (!ENTITY::DOES_ENTITY_EXIST(playerPed) || ENTITY::IS_ENTITY_DEAD(playerPed))
        {
            continue;
        }

        // Clean up automatically if our saved vehicle got destroyed or deleted
        if (g_personalVehicle != 0)
        {
            if (!ENTITY::DOES_ENTITY_EXIST(g_personalVehicle) || ENTITY::IS_ENTITY_DEAD(g_personalVehicle))
            {
                RemoveVehicleBlip();
                g_personalVehicle = 0;
                g_isLocked = false;
                ShowNotification("~r~Personal Vehicle~s~ was destroyed.");
            }
            else
            {
                // Keep vehicle unlocked while the player is sitting inside it
                if (PED::IS_PED_IN_VEHICLE(playerPed, g_personalVehicle, false))
                {
                    if (g_isLocked)
                    {
                        VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_personalVehicle, 1);
                        g_isLocked = false;
                    }
                }
            }
        }

        // Check 'L' key (0x4C) with single-press debounce so holding L doesn't spam
        bool isLDown = (GetAsyncKeyState(0x4C) & 0x8000) != 0;

        if (isLDown && !g_keyWasPressed)
        {
            g_keyWasPressed = true;

            // Ignore keypress if player is typing in a menu/chat or sitting in a car
            if (!PED::IS_PED_IN_ANY_VEHICLE(playerPed, false))
            {
                Vector3 playerPos = ENTITY::GET_ENTITY_COORDS(playerPed, true);

                // Search for closest vehicle within 5.0 meters (flag 71 finds all vehicle types)
                Vehicle nearbyVeh = VEHICLE::GET_CLOSEST_VEHICLE(
                    playerPos.x, playerPos.y, playerPos.z,
                    5.0f, 0, 71
                );

                // Fallback check: if player is standing right next to their saved personal vehicle
                // (GET_CLOSEST_VEHICLE sometimes skips mission entities unless checked directly)
                if (g_personalVehicle != 0 && ENTITY::DOES_ENTITY_EXIST(g_personalVehicle))
                {
                    Vector3 savedPos = ENTITY::GET_ENTITY_COORDS(g_personalVehicle, true);
                    float distToSaved = SYSTEM::VDIST(
                        playerPos.x, playerPos.y, playerPos.z,
                        savedPos.x, savedPos.y, savedPos.z
                    );

                    if (distToSaved <= 5.0f)
                    {
                        nearbyVeh = g_personalVehicle;
                    }
                }

                if (nearbyVeh != 0 && ENTITY::DOES_ENTITY_EXIST(nearbyVeh))
                {
                    if (nearbyVeh == g_personalVehicle)
                    {
                        // Toggle: pressing L near your already-saved vehicle unlocks & releases it
                        AUDIO::PLAY_SOUND_FRONTEND(-1, "CANCEL", "HUD_MINI_GAME_SOUNDSET", true);
                        FlashVehicleLights(g_personalVehicle);
                        ReleasePersonalVehicle(true);
                    }
                    else
                    {
                        // Save the new vehicle as your Personal Vehicle
                        SetPersonalVehicle(nearbyVeh);
                    }
                }
            }
        }
        else if (!isLDown)
        {
            g_keyWasPressed = false;
        }
    }
}
