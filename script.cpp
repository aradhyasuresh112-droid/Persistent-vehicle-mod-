#include "script.h"
#include "nativeCaller.h"
#include "types.h"
#include <windows.h>
#include <stdlib.h>

// ================= CONFIGURATION =================
const int TRIGGER_KEY = 0x58;              // 'X' Key
const DWORD MIN_TAP_COOLDOWN_MS = 45;      // Tiny anti-bounce guard; allows super fast manual tapping
const float MICRO_BOOST_FORCE = 0.08f;     // Imperceptible micro-boost (not noticeable)
const DWORD FLASH_DURATION_MS = 55;        // Duration of real-time exhaust light flash on road/bumper
const DWORD NITRO_BURST_MS = 65;           // Brief high-velocity flame jet core duration

// All standard GTA V vehicle exhaust bone names
static const char* EXHAUST_BONES[] = {
    "exhaust", "exhaust_2", "exhaust_3", "exhaust_4",
    "exhaust_5", "exhaust_6", "exhaust_7", "exhaust_8",
    "exhaust_9", "exhaust_10", "exhaust_11", "exhaust_12",
    "exhaust_13", "exhaust_14", "exhaust_15", "exhaust_16"
};

// ================= DIRECT 64-BIT NATIVE WRAPPERS =================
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
static int NativeGetEntityBoneIndex(Entity e, const char* boneName) {
    return invoke<int>(0xFB71170B7E76ACBAULL, e, const_cast<char*>(boneName));
}
static Vector3 NativeGetWorldPosOfBone(Entity e, int boneIdx) {
    return invoke<Vector3>(0x44A8FCB8ED227738ULL, e, boneIdx);
}
static Vector3 NativeGetOffsetFromEntityGivenWorldCoords(Entity e, float wx, float wy, float wz) {
    return invoke<Vector3>(0x2274BC1C4885E333ULL, e, wx, wy, wz);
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
static void NativeEnableVehicleExhaustPops(Vehicle v, BOOL toggle) {
    invoke<Void>(0x2BE4BC731D039D5AULL, v, toggle);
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
static void NativeSetPtfxNonLoopedColour(float r, float g, float b) {
    invoke<Void>(0x26143A59EF48B262ULL, r, g, b);
}
static BOOL NativeStartPtfxNonLoopedOnEntity(const char* fx, Entity e, float ox, float oy, float oz, float rx, float ry, float rz, float scale) {
    return invoke<BOOL>(0x0D53A3B8DA0809D2ULL, const_cast<char*>(fx), e, ox, oy, oz, rx, ry, rz, scale, FALSE, FALSE, FALSE);
}
static int NativeStartPtfxLoopedOnEntityBone(const char* fx, Entity e, float ox, float oy, float oz, float rx, float ry, float rz, int boneIdx, float scale) {
    return invoke<int>(0xC6EB449E33977F0BULL, const_cast<char*>(fx), e, ox, oy, oz, rx, ry, rz, boneIdx, scale, FALSE, FALSE, FALSE);
}
static void NativeStopPtfxLooped(int ptfxHandle) {
    invoke<Void>(0x8F75998877616996ULL, ptfxHandle, FALSE);
}
static void NativeDrawLightWithRange(float x, float y, float z, int r, int g, int b, float range, float intensity) {
    invoke<Void>(0xF2A1B2771A01DBD4ULL, x, y, z, r, g, b, range, intensity);
}
static void NativePlaySoundFromEntity(const char* soundName, Entity e, const char* soundSet) {
    invoke<Void>(0xE65F427EB70AB1EDULL, -1, const_cast<char*>(soundName), e, const_cast<char*>(soundSet), FALSE, 0);
}
static void NativeApplyForwardMicroBoost(Entity e, float forceY) {
    invoke<Void>(0xC5F68BE9613E2D18ULL, e, 1, 0.0f, forceY, 0.0f, 0.0f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
}

// ================= HELPERS & STATE =================
struct ExhaustPipe {
    int boneIndex;
    Vector3 localOffset; // Exact offset relative to vehicle so flames never lag behind
};

struct ActiveNitroHandle {
    int handle;
    DWORD stopTime;
};

struct ActiveLightFlash {
    Vehicle veh;
    Vector3 localOffset;
    DWORD endTime;
    int r, g, b;
};

static ActiveNitroHandle g_activeLoops[32];
static int g_activeLoopCount = 0;

static ActiveLightFlash g_activeFlashes[16];
static int g_activeFlashCount = 0;

static float RandomFloat(float minVal, float maxVal) {
    float ratio = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
    return minVal + ratio * (maxVal - minVal);
}

static bool EnsurePtfxLoaded(const char* asset, int maxWaitFrames) {
    if (!NativeHasNamedPtfxAssetLoaded(asset)) {
        NativeRequestNamedPtfxAsset(asset);
        int tries = 0;
        while (!NativeHasNamedPtfxAssetLoaded(asset) && tries < maxWaitFrames) {
            WAIT(0);
            tries++;
        }
    }
    return NativeHasNamedPtfxAssetLoaded(asset) != FALSE;
}

// Scans the vehicle for every real exhaust bone and calculates exact tailpipe exit offsets
static int DetectVehicleExhausts(Vehicle veh, ExhaustPipe* outPipes, int maxPipes) {
    int count = 0;
    const int totalBoneNames = sizeof(EXHAUST_BONES) / sizeof(EXHAUST_BONES[0]);

    for (int i = 0; i < totalBoneNames && count < maxPipes; ++i) {
        int boneIdx = NativeGetEntityBoneIndex(veh, EXHAUST_BONES[i]);
        if (boneIdx != -1) {
            Vector3 worldBonePos = NativeGetWorldPosOfBone(veh, boneIdx);
            Vector3 localPos = NativeGetOffsetFromEntityGivenWorldCoords(veh, worldBonePos.x, worldBonePos.y, worldBonePos.z);

            // Deduplicate overlapping exhaust bones
            bool duplicate = false;
            for (int j = 0; j < count; ++j) {
                float dx = outPipes[j].localOffset.x - localPos.x;
                float dy = outPipes[j].localOffset.y - localPos.y;
                float dz = outPipes[j].localOffset.z - localPos.z;
                if ((dx * dx + dy * dy + dz * dz) < 0.0025f) {
                    duplicate = true;
                    break;
                }
            }

            if (!duplicate) {
                outPipes[count].boneIndex = boneIdx;
                outPipes[count].localOffset = localPos;
                count++;
            }
        }
    }

    // Smart fallback for custom add-on cars without standard exhaust bone names:
    // Uses rear bumper / engine layout dimensions to estimate tailpipe exit
    if (count == 0) {
        Hash model = NativeGetEntityModel(veh);
        if (model != 0) {
            Vector3 minDim = {0}, maxDim = {0};
            NativeGetModelDimensions(model, &minDim, &maxDim);

            int bumperIdx = NativeGetEntityBoneIndex(veh, "bumper_r");
            if (bumperIdx != -1) {
                Vector3 bWorld = NativeGetWorldPosOfBone(veh, bumperIdx);
                Vector3 bLocal = NativeGetOffsetFromEntityGivenWorldCoords(veh, bWorld.x, bWorld.y, bWorld.z);
                outPipes[0].boneIndex = bumperIdx;
                outPipes[0].localOffset.x = minDim.x * 0.45f;
                outPipes[0].localOffset.y = bLocal.y - 0.05f;
                outPipes[0].localOffset.z = bLocal.z - 0.08f;
                count = 1;
            } else {
                outPipes[0].boneIndex = -1;
                outPipes[0].localOffset.x = minDim.x * 0.42f;
                outPipes[0].localOffset.y = minDim.y + 0.05f;
                outPipes[0].localOffset.z = minDim.z + 0.28f;
                count = 1;
            }
        }
    }

    return count;
}

static void UpdateActiveEffects(DWORD now) {
    // Stop brief looped nitro-flame jets so they act like sharp explosive ALS pops
    for (int i = g_activeLoopCount - 1; i >= 0; --i) {
        if (now >= g_activeLoops[i].stopTime) {
            NativeStopPtfxLooped(g_activeLoops[i].handle);
            g_activeLoops[i] = g_activeLoops[g_activeLoopCount - 1];
            g_activeLoopCount--;
        }
    }

    // Render dynamic exhaust flash light illuminating the ground and rear bumper
    for (int i = g_activeFlashCount - 1; i >= 0; --i) {
        if (now >= g_activeFlashes[i].endTime || !NativeDoesEntityExist(g_activeFlashes[i].veh)) {
            g_activeFlashes[i] = g_activeFlashes[g_activeFlashCount - 1];
            g_activeFlashCount--;
        } else {
            Vector3 lp = NativeGetOffsetInWorldCoords(
                g_activeFlashes[i].veh,
                g_activeFlashes[i].localOffset.x,
                g_activeFlashes[i].localOffset.y - 0.18f,
                g_activeFlashes[i].localOffset.z
            );

            float progress = static_cast<float>(g_activeFlashes[i].endTime - now) / static_cast<float>(FLASH_DURATION_MS);
            NativeDrawLightWithRange(
                lp.x, lp.y, lp.z,
                g_activeFlashes[i].r, g_activeFlashes[i].g, g_activeFlashes[i].b,
                2.6f,
                9.5f * progress
            );
        }
    }
}

static void TriggerRealisticAlsPop(Vehicle veh, DWORD now) {
    if (!NativeDoesEntityExist(veh) || NativeIsEntityDead(veh)) {
        return;
    }

    NativeEnableVehicleExhaustPops(veh, TRUE);

    // Layered acoustic punch: combines deep exhaust thump + sharp metallic crack
    NativePlaySoundFromEntity("EXHAUST_POP", veh, "DLC_AW_Arena_Office_Sounds");
    if ((rand() % 3) != 0) {
        NativePlaySoundFromEntity("Remote_Sniper_Fire", veh, "DLC_HEIST_HACKING_SNAKE_SOUNDS");
    }

    ExhaustPipe pipes[16];
    int pipeCount = DetectVehicleExhausts(veh, pipes, 16);
    if (pipeCount <= 0) {
        return;
    }

    bool coreReady = EnsurePtfxLoaded("core", 25);
    bool nitroReady = EnsurePtfxLoaded("veh_xs_vehicle_mods", 5); // Arena War high-detail exhaust flame asset

    for (int i = 0; i < pipeCount; ++i) {
        Vector3 off = pipes[i].localOffset;

        // Calculate outward tailpipe angle (side-exit exhausts shoot sideways; rear exhausts shoot backward)
        float yawAngle = 180.0f;
        if (off.y > -0.6f && off.x < -0.55f) {
            yawAngle = -90.0f; // Left side-exit exhaust
        } else if (off.y > -0.6f && off.x > 0.55f) {
            yawAngle = 90.0f;  // Right side-exit exhaust
        }

        // LAYER 1: High-velocity blue-white/orange Arena nitrous jet locked directly to exhaust bone
        if (nitroReady && pipes[i].boneIndex != -1 && g_activeLoopCount < 32) {
            NativeUsePtfxAssetNextCall("veh_xs_vehicle_mods");
            int fxHandle = NativeStartPtfxLoopedOnEntityBone(
                "veh_nitrous",
                veh,
                0.0f, 0.0f, 0.0f,
                0.0f, 0.0f, 0.0f,
                pipes[i].boneIndex,
                RandomFloat(1.05f, 1.35f)
            );
            if (fxHandle != 0) {
                g_activeLoops[g_activeLoopCount].handle = fxHandle;
                g_activeLoops[g_activeLoopCount].stopTime = now + NITRO_BURST_MS;
                g_activeLoopCount++;
            }
        }

        if (coreReady) {
            // LAYER 2: Primary sharp backfire tongue attached to entity local exhaust coordinates
            NativeUsePtfxAssetNextCall("core");
            NativeStartPtfxNonLoopedOnEntity(
                "veh_backfire",
                veh,
                off.x, off.y - 0.03f, off.z,
                0.0f, 0.0f, yawAngle - 180.0f,
                RandomFloat(1.45f, 2.05f)
            );

            // LAYER 3: Raw unburnt-fuel orange fireball burst just outside the exhaust tip
            NativeUsePtfxAssetNextCall("core");
            NativeStartPtfxNonLoopedOnEntity(
                "ent_sht_flame",
                veh,
                off.x, off.y - 0.08f, off.z,
                RandomFloat(-8.0f, 8.0f), 0.0f, yawAngle,
                RandomFloat(0.55f, 0.90f)
            );

            // LAYER 4: Hot glowing spark/cinder ejection + dark rich-fuel smoke puff
            NativeUsePtfxAssetNextCall("core");
            NativeStartPtfxNonLoopedOnEntity(
                "ent_brk_sparking_wires",
                veh,
                off.x, off.y - 0.05f, off.z,
                0.0f, 0.0f, yawAngle,
                RandomFloat(0.45f, 0.75f)
            );

            NativeUsePtfxAssetNextCall("core");
            NativeSetPtfxNonLoopedColour(0.15f, 0.15f, 0.15f);
            NativeStartPtfxNonLoopedOnEntity(
                "ent_amb_exhaust_thin",
                veh,
                off.x, off.y - 0.10f, off.z,
                0.0f, 0.0f, yawAngle,
                RandomFloat(0.85f, 1.25f)
            );
        }

        // LAYER 5: Dynamic light flash illuminating asphalt & rear bumper
        if (g_activeFlashCount < 16) {
            g_activeFlashes[g_activeFlashCount].veh = veh;
            g_activeFlashes[g_activeFlashCount].localOffset = off;
            g_activeFlashes[g_activeFlashCount].endTime = now + FLASH_DURATION_MS;
            g_activeFlashes[g_activeFlashCount].r = 255;
            g_activeFlashes[g_activeFlashCount].g = 115 + (rand() % 55);
            g_activeFlashes[g_activeFlashCount].b = 25;
            g_activeFlashCount++;
        }
    }

    // Ultra-subtle, unnoticeable anti-lag pressure micro-boost
    float speed = NativeGetEntitySpeed(veh);
    if (speed > 2.0f && NativeIsVehicleOnAllWheels(veh)) {
        NativeApplyForwardMicroBoost(veh, MICRO_BOOST_FORCE);
    }
}

void ScriptMain() {
    srand(GetTickCount());

    bool wasKeyDown = false;
    DWORD lastPopTime = 0;

    while (true) {
        WAIT(0);
        DWORD now = GetTickCount();

        // Always update active flame cutoffs and light flashes every frame
        UpdateActiveEffects(now);

        Player player = NativePlayerId();
        if (!NativeIsPlayerPlaying(player)) {
            wasKeyDown = false;
            continue;
        }

        Ped playerPed = NativePlayerPedId();
        if (playerPed == 0 || !NativeDoesEntityExist(playerPed) || NativeIsEntityDead(playerPed)) {
            wasKeyDown = false;
            continue;
        }

        if (NativeIsPedInAnyVehicle(playerPed, FALSE)) {
            Vehicle veh = NativeGetVehiclePedIsIn(playerPed, FALSE);

            if (veh != 0 &&
                NativeDoesEntityExist(veh) &&
                !NativeIsEntityDead(veh) &&
                NativeGetPedInVehicleSeat(veh, -1) == playerPed &&
                NativeGetIsVehicleEngineRunning(veh)) {

                bool isKeyDown = ((GetAsyncKeyState(TRIGGER_KEY) & 0x8000) != 0);

                // Strictly single-fire per key press:
                // Holding X fires ONCE and stops; you must release and tap X rapidly to pop rapidly!
                if (isKeyDown && !wasKeyDown) {
                    if (now - lastPopTime >= MIN_TAP_COOLDOWN_MS) {
                        TriggerRealisticAlsPop(veh, now);
                        lastPopTime = now;
                    }
                }

                wasKeyDown = isKeyDown;
            } else {
                wasKeyDown = false;
            }
        } else {
            wasKeyDown = false;
        }
    }
}
