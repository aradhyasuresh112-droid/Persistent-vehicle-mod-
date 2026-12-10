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
    char* mutableName = const_cast<char*>(assetName);
    if (!STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(mutableName)) {
        STREAMING::REQUEST_NAMED_PTFX_ASSET(mutableName);
        int timeout = 0;
        while (!STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(mutableName) && timeout < 50) {
            WAIT(0);
            timeout++;
        }
    }
    return STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(mutableName);
}

void TriggerAntiLagPop(Vehicle veh) {
    if (!ENTITY::DOES_ENTITY_EXIST(veh) || ENTITY::IS_ENTITY_DEAD(veh)) {
        return;
    }

    // Trigger realistic backfire sound attached to the vehicle
    int soundVariant = GAMEPLAY::GET_RANDOM_INT_IN_RANGE(0, 2);
    if (soundVariant == 0) {
        AUDIO::PLAY_SOUND_FROM_ENTITY(-1, const_cast<char*>("EXHAUST_POP"), veh, const_cast<char*>("DLC_AW_Arena_Office_Sounds"), FALSE, 0);
    } else {
        AUDIO::PLAY_SOUND_FROM_ENTITY(-1, const_cast<char*>("Remote_Sniper_Fire"), veh, const_cast<char*>("DLC_HEIST_HACKING_SNAKE_SOUNDS"), FALSE, 0);
    }

    // Spawn realistic backfire flames on every valid exhaust pipe
    if (EnsurePtfxAssetLoaded("core")) {
        bool foundAnyBone = false;
        Vector3 vehRot = ENTITY::GET_ENTITY_ROTATION(veh, 2);

        for (const std::string& boneName : EXHAUST_BONES) {
            int boneIndex = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(veh, const_cast<char*>(boneName.c_str()));
            if (boneIndex != -1) {
                foundAnyBone = true;
                Vector3 bonePos = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(veh, boneIndex);
                float scale = GAMEPLAY::GET_RANDOM_FLOAT_IN_RANGE(0.85f, 1.35f);

                GRAPHICS::_SET_PTFX_ASSET_NEXT_CALL(const_cast<char*>("core"));
                GRAPHICS::START_PARTICLE_FX_NON_LOOPED_AT_COORD(
                    const_cast<char*>("veh_backfire"),
                    bonePos.x, bonePos.y, bonePos.z,
                    vehRot.x, vehRot.y, vehRot.z + 180.0f,
                    scale,
                    FALSE, FALSE, FALSE
                );
            }
        }

        // Fallback if a custom/modded car has no standard exhaust bone names
        if (!foundAnyBone) {
            Vector3 minDim, maxDim;
            GAMEPLAY::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(veh), &minDim, &maxDim);
            Vector3 rearPos = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(veh, 0.0f, minDim.y, 0.1f);

            GRAPHICS::_SET_PTFX_ASSET_NEXT_CALL(const_cast<char*>("core"));
            GRAPHICS::START_PARTICLE_FX_NON_LOOPED_AT_COORD(
                const_cast<char*>("veh_backfire"),
                rearPos.x, rearPos.y, rearPos.z,
                vehRot.x, vehRot.y, vehRot.z + 180.0f,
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
                VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING(veh)) {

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
