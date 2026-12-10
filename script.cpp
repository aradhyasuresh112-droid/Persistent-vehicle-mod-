#include "script.h"
#include "nativeCaller.h"
#include "types.h"
#include <windows.h>
#include <stdlib.h>

// Configuration
const int TRIGGER_KEY = 0x58;          // 'X' Key
const DWORD POP_COOLDOWN_MS = 110;     // Rapid realistic ALS pop interval
const float MICRO_BOOST_FORCE = 0.65f; // Very tiny, barely noticeable speed boost

// All standard GTA V exhaust bone names
static const char* EXHAUST_BONES[] = {
    "exhaust", "exhaust_2", "exhaust_3", "exhaust_4",
    "exhaust_5", "exhaust_6", "exhaust_7", "exhaust_8",
    "exhaust_9", "exhaust_10", "exhaust_11", "exhaust_12",
    "exhaust_13", "exhaust_14", "exhaust_15", "exhaust_16"
};

// Direct 64-bit Native Hash Wrappers (100% independent of natives.h names)
static Player NativePlayerId() {
    return invoke<Player>(0x4F8644AF03D0E0D6ULL);
}
static Ped NativePlayerPedId() {
    return invoke<Ped>(0xD80958FC74E988A6ULL);
}
static BOOL NativeIsPlayerPlaying(Player p) {
    return invoke<BOOL>(0x5E9564D8246B909AULL, p);
}
static BOOL NativeDoesEntityExist(Entity e) {
    return invoke<BOOL>(0x7239B21A38F536BAULL, e);
}
static BOOL NativeIsEntityDead(Entity e) {
    return invoke<BOOL>(0x5F9532F3B5CC2551ULL, e);
}
static Hash NativeGetEntityModel(Entity e) {
    return invoke<Hash>(0x9F47B058362C84B5ULL, e);
}
static float NativeGetEntitySpeed(Entity e) {
    return invoke<float>(0xD5037BA82E12416FULL, e);
}
static Vector3 NativeGetEntityRotation(Entity e, int order) {
    return invoke<Vector3>(0xAFBD61CC738D9EB9ULL, e, order);
}
static int NativeGetEntityBoneIndex(Entity e, const char* boneName) {
    return invoke<int>(0xFB71170B7E76ACBAULL, e, const_cast<char*>(boneName));
}
static Vector3 NativeGetWorldPosOfBone(Entity e, int boneIdx) {
    return invoke<Vector3>(0x44A8FCB8ED227738ULL, e, boneIdx);
}
static Vector3 NativeGetOffsetInWorldCoords(Entity e, float x, float y, float z) {
    return invoke<Vector3>(0x1899F328B0E12848ULL, e, x, y, z);
}
static void NativeGetModelDimensions(Hash model, Vector3* minDim, Vector3* maxDim) {
    invoke<Void>(0x03E8D3D5F549087AULL, model, minDim, maxDim);
}
static BOOL NativeIsPedInAnyVehicle(Ped p, BOOL atGetIn) {
    return invoke<BOOL>(0x997ABD671D25CA0BULL, p, atGetIn);
}
static Vehicle NativeGetVehiclePedIsIn(Ped p, BOOL lastVeh) {
    return invoke<Vehicle>(0x9A9112A0FE9A4713ULL, p, lastVeh);
}
static Ped NativeGetPedInVehicleSeat(Vehicle v, int seat) {
    return invoke<Ped>(0xBB40DD2270B65366ULL, v, seat, FALSE);
}
static BOOL NativeGetIsVehicleEngineRunning(Vehicle v) {
    return invoke<BOOL>(0xAE31E7DF9B5B132EULL, v);
}
static BOOL NativeIsVehicleOnAllWheels(Vehicle v) {
    return invoke<BOOL>(0xB104CD1BABF302E2ULL, v);
}
static void NativeRequestNamedPtfxAsset(const char* asset) {
    invoke<Void>(0xB80D8756B4668AB6ULL, const_cast<char*>(asset));
}
static BOOL NativeHasNamedPtfxAssetLoaded(const char* asset) {
    return invoke<BOOL>(0x8702416E512EC454ULL, const_cast<char*>(asset));
}
static void NativeUsePtfxAssetNextCall(const char* asset) {
    invoke<Void>(0x6C38AF3693A69A91ULL, const_cast<char*>(asset));
}
static int NativeStartPtfxNonLoopedAtCoord(const char* fx, float x, float y, float z, float rx, float ry, float rz, float scale) {
    return invoke<int>(0x25129531F77B9ED3ULL, const_cast<char*>(fx), x, y, z, rx, ry, rz, scale, FALSE, FALSE, FALSE);
}
static void NativePlaySoundFromEntity(const char* soundName, Entity e, const char* soundSet) {
    invoke<Void>(0xE65F427EB70AB1EDULL, -1, const_cast<char*>(soundName), e, const_cast<char*>(soundSet), FALSE, 0);
}
static void NativeApplyForwardMicroBoost(Entity e, float forceY) {
    // APPLY_FORCE_TO_ENTITY ( ForceType 1 = External Force, local vehicle Y-axis, scaled by mass )
    invoke<Void>(0xC5F68BE9613E2D18ULL, e, 1, 0.0f, forceY, 0.0f, 0.0f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
}

static float RandomFloat(float minVal, float maxVal) {
    float ratio = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
    return minVal + ratio * (maxVal - minVal);
}

static bool EnsureCorePtfxLoaded() {
    if (!NativeHasNamedPtfxAssetLoaded("core")) {
        NativeRequestNamedPtfxAsset("core");
        int tries = 0;
        while (!NativeHasNamedPtfxAssetLoaded("core") && tries < 40) {
            WAIT(0);
            tries++;
        }
    }
    return NativeHasNamedPtfxAssetLoaded("core") != FALSE;
}

static void TriggerAntiLagPop(Vehicle veh) {
    if (!NativeDoesEntityExist(veh) || NativeIsEntityDead(veh)) {
        return;
    }

    // Play realistic backfire pop sound attached to the car
    if ((rand() % 2) == 0) {
        NativePlaySoundFromEntity("EXHAUST_POP", veh, "DLC_AW_Arena_Office_Sounds");
    } else {
        NativePlaySoundFromEntity("Remote_Sniper_Fire", veh, "DLC_HEIST_HACKING_SNAKE_SOUNDS");
    }

    // Spawn backfire flames at every exhaust pipe on the vehicle
    if (EnsureCorePtfxLoaded()) {
        bool foundBone = false;
        Vector3 rot = NativeGetEntityRotation(veh, 2);
        const int boneCount = sizeof(EXHAUST_BONES) / sizeof(EXHAUST_BONES[0]);

        for (int i = 0; i < boneCount; ++i) {
            int boneIdx = NativeGetEntityBoneIndex(veh, EXHAUST_BONES[i]);
            if (boneIdx != -1) {
                foundBone = true;
                Vector3 pos = NativeGetWorldPosOfBone(veh, boneIdx);
                float scale = RandomFloat(0.85f, 1.35f);

                NativeUsePtfxAssetNextCall("core");
                NativeStartPtfxNonLoopedAtCoord("veh_backfire", pos.x, pos.y, pos.z, rot.x, rot.y, rot.z + 180.0f, scale);
            }
        }

        // Fallback to rear bumper center if a modded car lacks standard exhaust bone names
        if (!foundBone) {
            Hash model = NativeGetEntityModel(veh);
            if (model != 0) {
                Vector3 minDim = {0}, maxDim = {0};
                NativeGetModelDimensions(model, &minDim, &maxDim);
                Vector3 rearPos = NativeGetOffsetInWorldCoords(veh, 0.0f, minDim.y, 0.1f);

                NativeUsePtfxAssetNextCall("core");
                NativeStartPtfxNonLoopedAtCoord("veh_backfire", rearPos.x, rearPos.y, rearPos.z, rot.x, rot.y, rot.z + 180.0f, 1.0f);
            }
        }
    }

    // Very tiny, barely noticeable speed push while driving forward on wheels
    float speed = NativeGetEntitySpeed(veh);
    if (speed > 1.5f && NativeIsVehicleOnAllWheels(veh)) {
        NativeApplyForwardMicroBoost(veh, MICRO_BOOST_FORCE);
    }
}

void ScriptMain() {
    srand(GetTickCount());
    DWORD lastPopTime = 0;

    while (true) {
        WAIT(0);

        Player player = NativePlayerId();
        if (!NativeIsPlayerPlaying(player)) {
            continue;
        }

        Ped playerPed = NativePlayerPedId();
        if (playerPed == 0 || !NativeDoesEntityExist(playerPed) || NativeIsEntityDead(playerPed)) {
            continue;
        }

        if (NativeIsPedInAnyVehicle(playerPed, FALSE)) {
            Vehicle veh = NativeGetVehiclePedIsIn(playerPed, FALSE);

            if (veh != 0 &&
                NativeDoesEntityExist(veh) &&
                !NativeIsEntityDead(veh) &&
                NativeGetPedInVehicleSeat(veh, -1) == playerPed &&
                NativeGetIsVehicleEngineRunning(veh)) {

                if ((GetAsyncKeyState(TRIGGER_KEY) & 0x8000) != 0) {
                    DWORD now = GetTickCount();
                    if (now - lastPopTime >= POP_COOLDOWN_MS) {
                        TriggerAntiLagPop(veh);
                        lastPopTime = now;
                    }
                }
            }
        }
    }
}
