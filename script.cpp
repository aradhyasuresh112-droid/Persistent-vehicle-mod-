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
    // 1. Let Five Star Port finish its own native loading flag first
    DWORD bootWait = GetTickCount();
    while (N::GetIsLoadingScreenActive()) {
        if ((GetTickCount() - bootWait) > 8000) {
            break;
        }
        WAIT(0);
    }

    // 2. Wait until the player ped exists in the world so nothing crashes
    DWORD pedWait = GetTickCount();
    while (!N::DoesEntityExist(N::PlayerPedId()) || !N::IsPlayerPlaying(N::PlayerId())) {
        if ((GetTickCount() - pedWait) > 10000) {
            return;
        }
        WAIT(0);
    }

    // 3. Request GTA V's native Scaleform loading screen slideshow
    int scaleform = N::RequestScaleformMovie("LOADING_SCREEN_NEW_GAME");
    if (scaleform == 0) {
        return;
    }

    DWORD loadWait = GetTickCount();
    while (!N::HasScaleformMovieLoaded(scaleform)) {
        if ((GetTickCount() - loadWait) > 4000) {
            N::SetScaleformMovieAsNoLongerNeeded(&scaleform);
            return;
        }
        N::HideHudAndRadarThisFrame();
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        WAIT(0);
    }

    if (N::IsScreenFadedOut()) {
        N::DoScreenFadeIn(250);
    }

    // 4. Display the official character loading slideshow for 11 seconds
    const DWORD SHOW_DURATION_MS = 11000;
    DWORD showStart = GetTickCount();

    while (true) {
        if ((GetTickCount() - showStart) >= SHOW_DURATION_MS) {
            break;
        }

        N::DisableAllControlActions(0);
        N::HideHudAndRadarThisFrame();

        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        if (N::HasScaleformMovieLoaded(scaleform)) {
            N::DrawScaleformMovieFullscreen(scaleform, 255, 255, 255, 255, 0);
        }

        WAIT(0);
    }

    // 5. Smooth fade out before releasing Scaleform from GPU memory
    if (!N::IsScreenFadedOut() && !N::IsScreenFadingOut()) {
        N::DoScreenFadeOut(400);
    }

    DWORD fadeWait = GetTickCount();
    while (!N::IsScreenFadedOut()) {
        if ((GetTickCount() - fadeWait) > 500) {
            break;
        }
        N::DisableAllControlActions(0);
        N::HideHudAndRadarThisFrame();
        if (N::HasScaleformMovieLoaded(scaleform)) {
            N::DrawScaleformMovieFullscreen(scaleform, 255, 255, 255, 255, 0);
        }
        WAIT(0);
    }

    // 2-frame render buffer so the GPU finishes drawing before memory is freed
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
            if (N::IsScreenFadedOut()) {
                N::DoScreenFadeIn(500);
            }
        }
    }

    while (true) {
        WAIT(10000);
    }
}
