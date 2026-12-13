#define NOMINMAX
#include <windows.h>
#include "types.h"
#include "natives.h"
#include "nativeCaller.h"
#include "script.h"

// Direct 64-bit Native Hashes (Safe for all ScriptHookV SDK versions & Five Star Port)
namespace N
{
    inline BOOL GetIsLoadingScreenActive() { return invoke<BOOL>(0x10D0A8F259E93EC9ULL); }
    inline void ShutdownLoadingScreen()    { invoke<Void>(0x078EBE9809CCD637ULL); }
    inline Player PlayerId()               { return invoke<Player>(0x4F8644AF03D0E0D6ULL); }
    inline Ped PlayerPedId()               { return invoke<Ped>(0xD80958FC74E988A6ULL); }
    inline BOOL IsPlayerPlaying(Player p)  { return invoke<BOOL>(0x5E9564D8246B909AULL, p); }
    inline BOOL DoesEntityExist(Entity e)  { return invoke<BOOL>(0x7239B21A38F536BAULL, e); }
    inline void SetPlayerControl(Player p, BOOL toggle, int flags) { invoke<Void>(0x8D32347D6D4C40A2ULL, p, toggle, flags); }
    inline void FreezeEntityPosition(Entity e, BOOL toggle)        { invoke<Void>(0x428CA6DBD1094446ULL, e, toggle); }

    inline void RequestStreamedTextureDict(const char* dict, BOOL p1)    { invoke<Void>(0xDFA2EF8E04127DD5ULL, dict, p1); }
    inline BOOL HasStreamedTextureDictLoaded(const char* dict)           { return invoke<BOOL>(0x0145F696AAAAD2E4ULL, dict); }
    inline void SetStreamedTextureDictAsNoLongerNeeded(const char* dict) { invoke<Void>(0xBE2CACCF5A8AA805ULL, dict); }

    inline void DrawRect(float x, float y, float w, float h, int r, int g, int b, int a) {
        invoke<Void>(0x3A618A217E5154F0ULL, x, y, w, h, r, g, b, a);
    }
    inline void DrawSprite(const char* dict, const char* tex, float x, float y, float w, float h, float rot, int r, int g, int b, int a) {
        invoke<Void>(0xE7FFAE5EBF23D890ULL, dict, tex, x, y, w, h, rot, r, g, b, a);
    }
    inline void SetScriptGfxDrawOrder(int order)   { invoke<Void>(0x61BB1D9B3A95D802ULL, order); }
    inline void HideHudAndRadarThisFrame()         { invoke<Void>(0x719FF505F097FD20ULL); }
    inline void DoScreenFadeIn(int duration)       { invoke<Void>(0xD4E8E24955024033ULL, duration); }
    inline void DoScreenFadeOut(int duration)      { invoke<Void>(0x891B5B39AC6302AFULL, duration); }
    inline BOOL IsScreenFadedOut()                 { return invoke<BOOL>(0xB16FCE9DDC7BA182ULL); }

    inline void BeginTextCommandBusyspinnerOn(const char* type)   { invoke<Void>(0xABA17D7CE615ADBFULL, type); }
    inline void AddTextComponentSubstringPlayerName(const char* s) { invoke<Void>(0x6C188BE134E074AAULL, s); }
    inline void EndTextCommandBusyspinnerOn(int spinnerType)      { invoke<Void>(0xBD12F8228410D9B4ULL, spinnerType); }
    inline void BusyspinnerOff()                                  { invoke<Void>(0x10D373323E5B9C0DULL); }
}

// loadingscreen0 = Bikini woman artwork; loadingscreen1 & 2 = Franklin / Michael / Trevor
static const char* SLIDES[] = { "loadingscreen0", "loadingscreen1", "loadingscreen2" };
static const int SLIDE_COUNT = 3;
static const DWORD SLIDE_TIME_MS = 3500; // 3.5 seconds per slide (10.5s total)

static void ShowStartupSlides()
{
    // Wait briefly if engine loading screen is still active, then hand off cleanly
    DWORD t0 = GetTickCount();
    while (N::GetIsLoadingScreenActive() && (GetTickCount() - t0) < 2500) {
        WAIT(0);
    }
    N::ShutdownLoadingScreen();

    // Request the 3 classic loading screen texture dictionaries
    for (int i = 0; i < SLIDE_COUNT; ++i) {
        N::RequestStreamedTextureDict(SLIDES[i], TRUE);
    }

    // Freeze player safely while artwork displays
    Player player = N::PlayerId();
    Ped ped = N::PlayerPedId();
    N::SetPlayerControl(player, FALSE, 0);
    if (N::DoesEntityExist(ped)) N::FreezeEntityPosition(ped, TRUE);

    // Classic bottom-right Story Mode loading spinner
    N::BeginTextCommandBusyspinnerOn("STRING");
    N::AddTextComponentSubstringPlayerName("Loading Story Mode");
    N::EndTextCommandBusyspinnerOn(4);

    if (N::IsScreenFadedOut()) N::DoScreenFadeIn(200);

    DWORD start = GetTickCount();
    DWORD totalDuration = SLIDE_COUNT * SLIDE_TIME_MS;

    while (true)
    {
        DWORD elapsed = GetTickCount() - start;
        bool ready = N::IsPlayerPlaying(N::PlayerId()) && N::DoesEntityExist(N::PlayerPedId());

        if ((elapsed >= totalDuration && ready) || elapsed >= 15000) {
            break;
        }

        int idx = (int)((elapsed / SLIDE_TIME_MS) % SLIDE_COUNT);
        float progress = (float)(elapsed % SLIDE_TIME_MS) / (float)SLIDE_TIME_MS;
        float zoom = 1.00f + (0.05f * progress); // Subtle smooth zoom

        N::HideHudAndRadarThisFrame();
        N::SetScriptGfxDrawOrder(7);
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);

        if (N::HasStreamedTextureDictLoaded(SLIDES[idx])) {
            N::DrawSprite(SLIDES[idx], "background", 0.5f, 0.5f, zoom, zoom, 0.0f, 255, 255, 255, 255);
            N::DrawSprite(SLIDES[idx], "foreground", 0.5f, 0.49f, zoom + 0.02f, zoom + 0.02f, 0.0f, 255, 255, 255, 255);
        }

        WAIT(0);
    }

    // Smooth fade into gameplay & free memory immediately
    N::DoScreenFadeOut(350);
    WAIT(350);

    N::BusyspinnerOff();
    for (int i = 0; i < SLIDE_COUNT; ++i) {
        N::SetStreamedTextureDictAsNoLongerNeeded(SLIDES[i]);
    }

    ped = N::PlayerPedId();
    if (N::DoesEntityExist(ped)) N::FreezeEntityPosition(ped, FALSE);
    N::SetPlayerControl(N::PlayerId(), TRUE, 0);
    N::DoScreenFadeIn(600);
}

void ScriptMain()
{
    ShowStartupSlides();

    // Sleep completely after startup so it uses 0% CPU/RAM during gameplay
    while (true) {
        WAIT(5000);
    }
}
