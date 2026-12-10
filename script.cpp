#include "script.h"
#include "natives.h"
#include "types.h"
#include "enums.h"
#include <vector>
#include <string>

// Configuration
const int TRIGGER_KEY = 0x58; // 'X' Key
const DWORD POP_COOLDOWN_MS = 110; // Realistic rapid ALS pop interval
const float MICRO_BOOST_FORCE = 0.65f; // Very subtle forward push (barely noticeable)

// Standard GTA V exhaust bone names
const std::vector<std::string> EXHAUST_BONES = {
    "exhaust", "exhaust_2", "exhaust_3", "exhaust_4",
    "exhaust_5", "exhaust_6", "exhaust_7", "exhaust_8",
    "exhaust_9", "exhaust_10", "exhaust_11", "exhaust_12",
    "exhaust_13", "exhaust_14", "exhaust_15", "exhaust_16"
};

bool EnsurePtfxAssetLoaded(const char* assetName) {
    if (!STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(assetName)) {
        STREAMING::REQUEST_NAMED_PTFX_ASSET(assetName);
        int timeout = 0;
        while (!STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(assetName) && timeout < 50) {
            WAIT(0);
            timeout++;
        }
    }
    return STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(assetName);
}

void TriggerAntiLagPop(Vehicle veh) {
    if (!ENTITY::DOES_ENTITY_EXIST(veh) || ENTITY::IS_ENTITY_DEAD(veh)) {
        return;
    }

    // Enable native exhaust pops flag on the vehicle
    AUDIO::ENABLE_VEHICLE_EXHAUST_POPS(veh, TRUE);

    // Safe audio bank request + built-in fallback sound
    AUDIO::REQUEST_SCRIPT_AUDIO_BANK("DLC_AW_ARENA_OFFICE", FALSE);
    int soundVariant = MISC::GET_RANDOM_INT_IN_RANGE(0, 2);
    if (soundVariant == 0) {
        AUDIO::PLAY_SOUND_FROM_ENTITY(-1, "EXHAUST_POP", veh, "DLC_AW_Arena_Office_Sounds", FALSE, 0);
    } else {
        AUDIO::PLAY_SOUND_FROM_ENTITY(-1, "FIRE_VEHICLE_CANNON", veh, "DLC_AW_VEHICLE_WEAPONS", FALSE, 0);
    }

    // Spawn realistic backfire flames on every valid exhaust pipe
    if (EnsurePtfxAssetLoaded("core")) {
        bool foundAnyBone = false;

        for (const std::string& boneName : EXHAUST_BONES) {
            int boneIndex = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(veh, boneName.c_str());
            if (boneIndex != -1) {
                foundAnyBone = true;
                GRAPHICS::USE_PARTICLE_FX_ASSET("core");
                float scale = MISC::GET_RANDOM_FLOAT_IN_RANGE(0.85f, 1.35f);
                GRAPHICS::START_PARTICLE_FX_NON_LOOPED_ON_ENTITY_BONE(
                    "veh_backfire",
                    veh,
                    0.0f, 0.0f, 0.0f,
                    0.0f, 0.0f, 0.0f,
                    boneIndex,
                    scale,
                    FALSE, FALSE, FALSE
                );
            }
        }

        // Fallback if a custom/modded car has no standard exhaust bone names
        if (!foundAnyBone) {
            Vector3 minDim, maxDim;
            MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(veh), &minDim, &maxDim);
            GRAPHICS::USE_PARTICLE_FX_ASSET("core");
            GRAPHICS::START_PARTICLE_FX_NON_LOOPED_ON_ENTITY(
                "veh_backfire",
                veh,
                0.0f, minDim.y, 0.1f,
                0.0f, 0.0f, 0.0f,
                1.0f,
                FALSE, FALSE, FALSE
            );
        }
    }

    // Apply a tiny, barely noticeable anti-lag forward push when moving
    float speed = ENTITY::GET_ENTITY_SPEED(veh);
    if (speed > 1.5f && VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(veh)) {
        ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(
            veh,
            1,
            0.0f, MICRO_BOOST_FORCE, 0.0f,
            TRUE,
            TRUE,
            TRUE,
            FALSE
        );
    }
}

void ScriptMain() {
    DWORD lastPopTime = 0;

    while (true) {
        WAIT(0);

        if (!PLAYER::IS_PLAYER_PLAYING(PLAYER::PLAYER_ID())) {
            continue;
        }

        Ped playerPed = PLAYER::PLAYER_PED_ID();
        if (!ENTITY::DOES_ENTITY_EXIST(playerPed) || ENTITY::IS_ENTITY_DEAD(playerPed)) {
            continue;
        }

        if (PED::IS_PED_IN_ANY_VEHICLE(playerPed, FALSE)) {
            Vehicle veh = PED::GET_VEHICLE_PED_IS_IN(playerPed, FALSE);

            if (ENTITY::DOES_ENTITY_EXIST(veh) &&
                VEHICLE::GET_PED_IN_VEHICLE_SEAT(veh, -1) == playerPed &&
                VEHICLE::IS_VEHICLE_DRIVEABLE(veh, FALSE)) {

                if ((GetAsyncKeyState(TRIGGER_KEY) & 0x8000) != 0) {
                    DWORD currentTime = GetTickCount();
                    if (currentTime - lastPopTime >= POP_COOLDOWN_MS) {
                        TriggerAntiLagPop(veh);
                        lastPopTime = currentTime;
                    }
                }
            }
        }
    }
}
