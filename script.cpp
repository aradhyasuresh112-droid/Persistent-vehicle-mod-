// MichaelBathroomWindowRemoved - ScriptHookV ASI
// Removes Michael's upstairs bathroom window so the opening stays clear.
// Single-file implementation: no project-specific headers are required beyond
// the normal ScriptHookV SDK files (main.h, natives.h, and their dependencies).

#include <windows.h>
#include "main.h"
#include "natives.h"

namespace
{
    // Model used by the original InteriorsV bathroom-window implementation:
    // v_ilev_mm_windowwc
    constexpr Hash kBathroomWindowModel = 1019527301u;

    // Michael's house streaming area, matching the original InteriorsV check.
    constexpr float kHouseX = -820.0f;
    constexpr float kHouseY = 165.0f;
    constexpr float kHouseZ = 70.0f;
    constexpr float kHouseStreamRangeSq = 300.0f * 300.0f;

    struct WindowPlacement
    {
        float x;
        float y;
        float z;
    };

    // The three placements used by the original Michael bathroom-window code.
    constexpr WindowPlacement kWindowPlacements[] =
    {
        { -802.73333f,  167.50410f, 77.58240f },
        { -801.900024f, 167.699997f, 77.580002f },
        { -801.900024f, 167.699997f, 76.300002f }
    };

    float DistanceSquared(float x1, float y1, float z1,
                          float x2, float y2, float z2)
    {
        const float dx = x1 - x2;
        const float dy = y1 - y2;
        const float dz = z1 - z2;
        return dx * dx + dy * dy + dz * dz;
    }

    void DeleteBathroomWindowAt(float x, float y, float z)
    {
        // Only target the exact window model near the known placement.
        Object windowObject = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(
            x, y, z,
            0.50f,
            kBathroomWindowModel,
            false, true, true);

        if (!ENTITY::DOES_ENTITY_EXIST(windowObject))
            return;

        // Take ownership before deletion so the prop can be removed reliably.
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(windowObject, true, true);
        OBJECT::DELETE_OBJECT(&windowObject);
    }

    void RemoveMichaelBathroomWindow()
    {
        for (const WindowPlacement& placement : kWindowPlacements)
        {
            DeleteBathroomWindowAt(placement.x, placement.y, placement.z);
        }
    }
}

void ScriptMain()
{
    for (;;)
    {
        const Ped playerPed = PLAYER::PLAYER_PED_ID();

        if (ENTITY::DOES_ENTITY_EXIST(playerPed))
        {
            const Vector3 playerPosition = ENTITY::GET_ENTITY_COORDS(playerPed, false);

            // Run the removal while Michael's house is in the streaming area.
            // Repeating the check handles the window being streamed back in.
            if (DistanceSquared(playerPosition.x, playerPosition.y, playerPosition.z,
                                kHouseX, kHouseY, kHouseZ) <= kHouseStreamRangeSq)
            {
                RemoveMichaelBathroomWindow();
            }
        }

        // Frequent enough to catch the prop when the house streams in, without
        // needlessly running the object lookups every rendered frame.
        WAIT(500);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID /*reserved*/)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        scriptRegister(module, ScriptMain);
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        scriptUnregister(module);
    }

    return TRUE;
}
