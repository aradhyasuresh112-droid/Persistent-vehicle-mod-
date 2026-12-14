#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include "types.h"
#include "natives.h"
#include "nativeCaller.h"
#include "script.h"

namespace N
{
    inline BOOL GetIsLoadingScreenActive() { return invoke<BOOL>(0x10D0A8F259E93EC9ULL); }
    inline Player PlayerId()               { return invoke<Player>(0x4F8644AF03D0E0D6ULL); }
    inline Ped PlayerPedId()               { return invoke<Ped>(0xD80958FC74E988A6ULL); }
    inline BOOL DoesEntityExist(Entity e)  { return invoke<BOOL>(0x7239B21A38F536BAULL, e); }

    inline void RequestStreamedTextureDict(const char* dict, BOOL p1)    { invoke<Void>(0xDFA2EF8E04127DD5ULL, dict, p1); }
    inline BOOL HasStreamedTextureDictLoaded(const char* dict)           { return invoke<BOOL>(0x0145F696AAAAD2E4ULL, dict); }
    inline void SetStreamedTextureDictAsNoLongerNeeded(const char* dict) { invoke<Void>(0xBE2CACCF5A8AA805ULL, dict); }

    inline float GetAspectRatio(BOOL b)            { return invoke<float>(0xF1307EF624A80D87ULL, b); }
    inline void SetScriptGfxDrawOrder(int order)   { invoke<Void>(0x61BB1D9B3A95D802ULL, order); }
    inline void SetScriptGfxDrawBehindPausemenu(BOOL flag) { invoke<Void>(0xC6372ECD45D73BCDULL, flag); }

    inline void DrawRect(float x, float y, float w, float h, int r, int g, int b, int a) {
        invoke<Void>(0x3A618A217E5154F0ULL, x, y, w, h, r, g, b, a);
    }
    inline void DrawSprite(const char* dict, const char* tex, float x, float y, float w, float h, float rot, int r, int g, int b, int a) {
        invoke<Void>(0xE7FFAE5EBF23D890ULL, dict, tex, x, y, w, h, rot, r, g, b, a);
    }

    inline void HideHudAndRadarThisFrame()         { invoke<Void>(0x719FF505F097FD20ULL); }
    inline void DisableAllControlActions(int pad)  { invoke<Void>(0x5F4B6931816E599BULL, pad); }
    inline BOOL IsScreenFadedOut()                 { return invoke<BOOL>(0xB16FCE9DDC7BA182ULL); }
    inline BOOL IsScreenFadingOut()                { return invoke<BOOL>(0x797AC7CB535BA28FULL); }
    inline void DoScreenFadeIn(int duration)       { invoke<Void>(0xD4E8E24955024033ULL, duration); }
    inline void DoScreenFadeOut(int duration)      { invoke<Void>(0x891B5B39AC6302AFULL, duration); }

    // Safe bottom-left debug text fallback so you NEVER stare at nothing if names differ
    inline void SetTextFont(int font)              { invoke<Void>(0x66E0276CC5F6B9DAULL, font); }
    inline void SetTextScale(float s, float size)  { invoke<Void>(0x07C837F9A01C34C9ULL, s, size); }
    inline void SetTextColour(int r, int g, int b, int a) { invoke<Void>(0xBE6B23FFA53FB442ULL, r, g, b, a); }
    inline void BeginTextCommandDisplayText(const char* t) { invoke<Void>(0x25FBB336DF1804CBULL, t); }
    inline void AddTextComponentSubstringPlayerName(const char* s) { invoke<Void>(0x6C188BE134E074AAULL, s); }
    inline void EndTextCommandDisplayText(float x, float y) { invoke<Void>(0xCD015E5BB0D96A57ULL, x, y); }

    inline void BeginTextCommandBusyspinnerOn(const char* s) { invoke<Void>(0xABA17D7CE615ADBFULL, s); }
    inline void EndTextCommandBusyspinnerOn(int t)           { invoke<Void>(0xBD12F8228410D9B4ULL, t); }
    inline void BusyspinnerOff()                             { invoke<Void>(0x10D373323E5B9C0DULL); }
}

static void DrawStatusText(const char* msg, float x, float y)
{
    N::SetTextFont(0);
    N::SetTextScale(0.35f, 0.35f);
    N::SetTextColour(255, 255, 255, 220);
    N::BeginTextCommandDisplayText("STRING");
    N::AddTextComponentSubstringPlayerName(msg);
    N::EndTextCommandDisplayText(x, y);
}

static void ShowStartupSlides()
{
    // 1. NEVER use return! Just wait up to 5 seconds for engine loading flag, then run unconditionally!
    DWORD t0 = GetTickCount();
    while (N::GetIsLoadingScreenActive()) {
        if ((GetTickCount() - t0) > 5000) {
            break;
        }
        WAIT(0);
    }

    // Brief 1-second grace wait for world camera, NO early return!
    DWORD t1 = GetTickCount();
    while (!N::DoesEntityExist(N::PlayerPedId())) {
        if ((GetTickCount() - t1) > 4000) {
            break;
        }
        WAIT(0);
    }

    // 2. Include loadingscreen0 (which CONFIRMED worked in your 1st test!) + all GTA V loading screen dict variants
    const char* dicts[] = {
        "loadingscreen0",
        "loadingscreen1",
        "loadingscreen2",
        "loadingscreen3",
        "loadingscreen4",
        "loadingscreen5",
        "startup",
        "frontend"
    };
    const int DICT_COUNT = 8;

    for (int i = 0; i < DICT_COUNT; ++i) {
        N::RequestStreamedTextureDict(dicts[i], TRUE);
    }

    // Force screen faded IN immediately so our drawing is 100% visible
    N::DoScreenFadeIn(0);

    // Wait up to 2 seconds while keeping screen covered in black
    DWORD loadStart = GetTickCount();
    while ((GetTickCount() - loadStart) < 2000) {
        N::HideHudAndRadarThisFrame();
        N::SetScriptGfxDrawOrder(7);
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);

        int ready = 0;
        for (int i = 0; i < DICT_COUNT; ++i) {
            if (N::HasStreamedTextureDictLoaded(dicts[i])) {
                ++ready;
            }
        }
        if (ready >= 2) {
            break;
        }
        WAIT(0);
    }

    // Collect loaded dicts
    const char* loadedDicts[8];
    int loadedCount = 0;
    for (int i = 0; i < DICT_COUNT; ++i) {
        if (N::HasStreamedTextureDictLoaded(dicts[i])) {
            loadedDicts[loadedCount++] = dicts[i];
        }
    }

    N::BeginTextCommandBusyspinnerOn("STRING");
    N::AddTextComponentSubstringPlayerName("Loading Story Mode");
    N::EndTextCommandBusyspinnerOn(4);

    // 3. Guaranteed 10.5-second display loop (ZERO early returns)
    const DWORD SLIDE_MS = 3500;
    const DWORD TOTAL_MS = 10500;
    DWORD start = GetTickCount();

    while ((GetTickCount() - start) < TOTAL_MS)
    {
        DWORD elapsed = GetTickCount() - start;

        if (N::IsScreenFadedOut()) {
            N::DoScreenFadeIn(0);
        }

        N::DisableAllControlActions(0);
        N::HideHudAndRadarThisFrame();
        N::SetScriptGfxDrawBehindPausemenu(FALSE);
        N::SetScriptGfxDrawOrder(7);

        // Guaranteed black backdrop
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 10, 10, 14, 255);

        float aspect = N::GetAspectRatio(FALSE);
        if (aspect < 1.2f || aspect > 3.0f) {
            aspect = 1.777f;
        }

        if (loadedCount > 0) {
            int idx = (int)((elapsed / SLIDE_MS) % loadedCount);
            float progress = (float)(elapsed % SLIDE_MS) / (float)SLIDE_MS;
            const char* curDict = loadedDicts[idx];

            float bgZoom = 1.02f + (0.04f * progress);
            float fgH = 0.94f + (0.04f * progress);
            float fgW = fgH / aspect; // Prevents horizontal stretching on phone screen

            // Draw both standard GTA V loadingscreen texture naming conventions
            N::DrawSprite(curDict, "background",   0.50f, 0.50f, bgZoom, bgZoom, 0.0f, 255, 255, 255, 255);
            N::DrawSprite(curDict, "background_0", 0.50f, 0.50f, bgZoom, bgZoom, 0.0f, 255, 255, 255, 255);

            N::DrawSprite(curDict, "foreground",   0.38f + (0.015f * progress), 0.52f, fgW, fgH, 0.0f, 255, 255, 255, 255);
            N::DrawSprite(curDict, "foreground_0", 0.38f + (0.015f * progress), 0.52f, fgW, fgH, 0.0f, 255, 255, 255, 255);
        } else {
            DrawStatusText("Loading Story Mode...", 0.05f, 0.90f);
        }

        WAIT(0);
    }

    // 4. Crash-free fade out + 4-frame GPU buffer before unloading textures
    if (!N::IsScreenFadedOut() && !N::IsScreenFadingOut()) {
        N::DoScreenFadeOut(350);
    }

    DWORD fadeWait = GetTickCount();
    while (!N::IsScreenFadedOut() && (GetTickCount() - fadeWait) < 450) {
        N::DisableAllControlActions(0);
        N::HideHudAndRadarThisFrame();
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        WAIT(0);
    }

    N::BusyspinnerOff();

    // Stop drawing sprites for 4 full frames BEFORE releasing YTD memory (prevents crash!)
    for (int f = 0; f < 4; ++f) {
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        WAIT(0);
    }

    for (int i = 0; i < DICT_COUNT; ++i) {
        N::SetStreamedTextureDictAsNoLongerNeeded(dicts[i]);
    }

    WAIT(100);
    N::DoScreenFadeIn(500);
}

void ScriptMain()
{
    ShowStartupSlides();

    while (true) {
        WAIT(10000);
    }
}
