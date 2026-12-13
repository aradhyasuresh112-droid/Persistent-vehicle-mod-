#define NOMINMAX
#include <windows.h>
#include "types.h"
#include "natives.h"
#include "nativeCaller.h"
#include "script.h"

namespace N
{
    inline BOOL GetIsLoadingScreenActive() {
        return invoke<BOOL>(0x10D0A8F259E93EC9ULL);
    }
    inline Player PlayerId() {
        return invoke<Player>(0x4F8644AF03D0E0D6ULL);
    }
    inline Ped PlayerPedId() {
        return invoke<Ped>(0xD80958FC74E988A6ULL);
    }
    inline BOOL DoesEntityExist(Entity e) {
        return invoke<BOOL>(0x7239B21A38F536BAULL, e);
    }
    inline BOOL IsPlayerPlaying(Player p) {
        return invoke<BOOL>(0x5E9564D8246B909AULL, p);
    }

    // Native Scaleform Movie functions (handles widescreen aspect ratio & real artwork layout)
    inline int RequestScaleformMovie(const char* name) {
        return invoke<int>(0x11FE353CF9733E6FULL, name);
    }
    inline BOOL HasScaleformMovieLoaded(int handle) {
        return invoke<BOOL>(0x85F01B8D5B90570EULL, handle);
    }
    inline void DrawScaleformMovieFullscreen(int handle, int r, int g, int b, int a, int unk) {
        invoke<Void>(0x0DF606929C105BE1ULL, handle, r, g, b, a, unk);
    }
    inline void SetScaleformMovieAsNoLongerNeeded(int* handle) {
        invoke<Void>(0x1D132D614DD86811ULL, handle);
    }

    // Safe screen drawing helpers
    inline void DrawRect(float x, float y, float w, float h, int r, int g, int b, int a) {
        invoke<Void>(0x3A618A217E5154F0ULL, x, y, w, h, r, g, b, a);
    }
    inline void HideHudAndRadarThisFrame() {
        invoke<Void>(0x719FF505F097FD20ULL);
    }
    inline void DisableAllControlActions(int padIndex) {
        invoke<Void>(0x5F4B6931816E599BULL, padIndex);
    }
    inline BOOL IsScreenFadedOut() {
        return invoke<BOOL>(0xB16FCE9DDC7BA182ULL);
    }
    inline BOOL IsScreenFadingOut() {
        return invoke<BOOL>(0x797AC7CB535BA28FULL);
    }
    inline void DoScreenFadeIn(int duration) {
        invoke<Void>(0xD4E8E24955024033ULL, duration);
    }
    inline void DoScreenFadeOut(int duration) {
        invoke<Void>(0x891B5B39AC6302AFULL, duration);
    }
}

static void SafeShowStartupLoadingScreen()
{
    // 1. NEVER call ShutdownLoadingScreen() on Five Star Port!
    // Let the mobile port finish its own internal boot phase first so pointers are valid.
    DWORD bootWait = GetTickCount();
    while (N::GetIsLoadingScreenActive() && (GetTickCount() - bootWait)  4000) {
            // Timed out safely -> release handle and exit cleanly
            N::SetScaleformMovieAsNoLongerNeeded(&scaleform);
            return;
        }
        N::HideHudAndRadarThisFrame();
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        WAIT(0);
    }

    // Ensure screen is visible if the game left it faded out
    if (N::IsScreenFadedOut()) {
        N::DoScreenFadeIn(250);
    }

    // 4. Display the official Rockstar character slideshow for 11 seconds
    const DWORD SHOW_DURATION_MS = 11000;
    DWORD showStart = GetTickCount();

    while ((GetTickCount() - showStart) < SHOW_DURATION_MS) {
        // Keep player still safely via input block instead of FreezeEntityPosition/SetPlayerControl
        N::DisableAllControlActions(0);
        N::HideHudAndRadarThisFrame();

        // Black backing + official fullscreen Scaleform loading slideshow
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        if (N::HasScaleformMovieLoaded(scaleform)) {
            N::DrawScaleformMovieFullscreen(scaleform, 255, 255, 255, 255, 0);
        }

        WAIT(0);
    }

    // 5. Smooth fade transition into gameplay BEFORE freeing Scaleform memory
    if (!N::IsScreenFadedOut() && !N::IsScreenFadingOut()) {
        N::DoScreenFadeOut(400);
    }

    DWORD fadeWait = GetTickCount();
    while (!N::IsScreenFadedOut() && (GetTickCount() - fadeWait) < 500) {
        N::DisableAllControlActions(0);
        N::HideHudAndRadarThisFrame();
        if (N::HasScaleformMovieLoaded(scaleform)) {
            N::DrawScaleformMovieFullscreen(scaleform, 255, 255, 255, 255, 0);
        }
        WAIT(0);
    }

    // Stop drawing for 2 frames before releasing Scaleform handle (prevents render-thread crash!)
    N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
    WAIT(0);
    N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
    WAIT(0);

    if (scaleform != 0) {
        N::SetScaleformMovieAsNoLongerNeeded(&scaleform);
        scaleform = 0;
    }

    WAIT(100);
    N::DoScreenFadeIn(600);
}

void ScriptMain()
{
    static bool ranOnce = false;

    if (!ranOnce) {
        ranOnce = true;
        try {
            SafeShowStartupLoadingScreen();
        }
        catch (...) {
            // 100% crash guard: make sure screen isn't left black if an exception ever fires
            if (N::IsScreenFadedOut()) {
                N::DoScreenFadeIn(500);
            }
        }
    }

    // Sleep forever with zero CPU/memory overhead
    while (true) {
        WAIT(10000);
    }
}
