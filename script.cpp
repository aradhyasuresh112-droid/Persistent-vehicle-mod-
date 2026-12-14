#define NOMINMAX
#include <windows.h>
#include <cstring>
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

    // Texture Dictionary natives
    inline void RequestStreamedTextureDict(const char* dict, BOOL p1) {
        invoke<Void>(0xDFA2EF8E04127DD5ULL, dict, p1);
    }
    inline BOOL HasStreamedTextureDictLoaded(const char* dict) {
        return invoke<BOOL>(0x0145F696AAAAD2E4ULL, dict);
    }
    inline void SetStreamedTextureDictAsNoLongerNeeded(const char* dict) {
        invoke<Void>(0xBE2CACCF5A8AA805ULL, dict);
    }
    inline Vector3 GetTextureResolution(const char* dict, const char* tex) {
        return invoke<Vector3>(0x35736EE65BD00C11ULL, dict, tex);
    }

    // Screen & Sprite drawing natives
    inline float GetAspectRatio(BOOL b) {
        return invoke<float>(0xF1307EF624A80D87ULL, b);
    }
    inline void SetScriptGfxDrawOrder(int order) {
        invoke<Void>(0x61BB1D9B3A95D802ULL, order);
    }
    inline void SetScriptGfxDrawBehindPausemenu(BOOL flag) {
        invoke<Void>(0xC6372ECD45D73BCDULL, flag);
    }
    inline void DrawRect(float x, float y, float w, float h, int r, int g, int b, int a) {
        invoke<Void>(0x3A618A217E5154F0ULL, x, y, w, h, r, g, b, a);
    }
    inline void DrawSprite(const char* dict, const char* tex, float x, float y, float w, float h, float rot, int r, int g, int b, int a) {
        invoke<Void>(0xE7FFAE5EBF23D890ULL, dict, tex, x, y, w, h, rot, r, g, b, a);
    }

    // HUD / Fade / Control guards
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

    // Spinner
    inline void BeginTextCommandBusyspinnerOn(const char* s) {
        invoke<Void>(0xABA17D7CE615ADBFULL, s);
    }
    inline void AddTextComponentSubstringPlayerName(const char* s) {
        invoke<Void>(0x6C188BE134E074AAULL, s);
    }
    inline void EndTextCommandBusyspinnerOn(int t) {
        invoke<Void>(0xBD12F8228410D9B4ULL, t);
    }
    inline void BusyspinnerOff() {
        invoke<Void>(0x10D373323E5B9C0DULL);
    }
}

struct VerifiedSlide {
    const char* dict;
    const char* bgTex;
    const char* fgTex;
    float fgAspect;
    bool valid;
};

// Helper: Check if a texture actually exists inside a loaded .ytd (resolution >= 256px, ignores font/letter atlases!)
static bool HasValidArtTexture(const char* dict, const char* tex, float* outAspect)
{
    Vector3 res = N::GetTextureResolution(dict, tex);
    if (res.x >= 256.0f && res.y >= 256.0f) {
        if (outAspect) {
            *outAspect = res.x / res.y;
        }
        return true;
    }
    return false;
}

// Probe the exact internal texture names used across GTA V versions inside loadingscreen YTDs
static VerifiedSlide ProbeSlideDict(const char* dict)
{
    VerifiedSlide s = { dict, nullptr, nullptr, 1.777f, false };

    const char* bgCandidates[] = {
        "background_0", "background", "bg", "loadscreen_bg", "back", "0"
    };
    const char* fgCandidates[] = {
        "foreground_0", "foreground", "woman", "girl", "char", "character", "fg", "1"
    };

    float dummy = 1.777f;
    for (int i = 0; i < 6; ++i) {
        if (HasValidArtTexture(dict, bgCandidates[i], &dummy)) {
            s.bgTex = bgCandidates[i];
            break;
        }
    }

    for (int i = 0; i < 8; ++i) {
        float aspect = 1.0f;
        if (HasValidArtTexture(dict, fgCandidates[i], &aspect)) {
            if (s.bgTex == nullptr || strcmp(s.bgTex, fgCandidates[i]) != 0) {
                s.fgTex = fgCandidates[i];
                s.fgAspect = aspect;
                break;
            }
        }
    }

    if (s.bgTex != nullptr || s.fgTex != nullptr) {
        s.valid = true;
    }
    return s;
}

static void SafeShowStartupLoadingScreen()
{
    // 1. Let Five Star Port complete its internal engine boot flag
    DWORD bootWait = GetTickCount();
    while (N::GetIsLoadingScreenActive()) {
        if ((GetTickCount() - bootWait) > 8000) {
            break;
        }
        WAIT(0);
    }

    // 2. Wait until player entity exists in memory (prevents any startup pointer crash)
    DWORD pedWait = GetTickCount();
    while (!N::DoesEntityExist(N::PlayerPedId()) || !N::IsPlayerPlaying(N::PlayerId())) {
        if ((GetTickCount() - pedWait) > 10000) {
            return;
        }
        WAIT(0);
    }

    // 3. Candidate GTA V Story Mode & Update loading screen YTDs inside x64a.rpf / update.rpf
    const char* candidateDicts[] = {
        "loadingscreen0",
        "loadingscreen1",
        "loadingscreen2",
        "loadingscreen3",
        "loadingscreen4",
        "sp_loading_0",
        "sp_loading_1",
        "startup"
    };
    const int NUM_CANDIDATES = 8;

    for (int i = 0; i < NUM_CANDIDATES; ++i) {
        N::RequestStreamedTextureDict(candidateDicts[i], TRUE);
    }

    // Wait up to 2.5 seconds for YTDs to stream in from RPF
    DWORD loadWait = GetTickCount();
    while ((GetTickCount() - loadWait) < 2500) {
        int readyCount = 0;
        for (int i = 0; i < NUM_CANDIDATES; ++i) {
            if (N::HasStreamedTextureDictLoaded(candidateDicts[i])) {
                ++readyCount;
            }
        }
        if (readyCount >= 3) {
            break;
        }
        N::HideHudAndRadarThisFrame();
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        WAIT(0);
    }

    // Verify real high-res textures (filters out missing names or tiny letter/font sheets!)
    VerifiedSlide slides[8];
    int validCount = 0;

    for (int i = 0; i < NUM_CANDIDATES; ++i) {
        if (N::HasStreamedTextureDictLoaded(candidateDicts[i])) {
            VerifiedSlide vs = ProbeSlideDict(candidateDicts[i]);
            if (vs.valid) {
                slides[validCount++] = vs;
            }
        }
    }

    // If none of those names matched, release cleanly and return immediately (no black screen delay!)
    if (validCount == 0) {
        for (int i = 0; i < NUM_CANDIDATES; ++i) {
            N::SetStreamedTextureDictAsNoLongerNeeded(candidateDicts[i]);
        }
        if (N::IsScreenFadedOut()) {
            N::DoScreenFadeIn(400);
        }
        return;
    }

    // Force screen visible in case game left fade-out active!
    N::DoScreenFadeIn(200);

    N::BeginTextCommandBusyspinnerOn("STRING");
    N::AddTextComponentSubstringPlayerName("Loading Story Mode");
    N::EndTextCommandBusyspinnerOn(4);

    // 4. Render verified slides with exact phone screen aspect ratio correction
    const DWORD PER_SLIDE_MS = 3800;
    const DWORD TOTAL_MS = (DWORD)(validCount > 3 ? 3 : validCount) * PER_SLIDE_MS;
    DWORD showStart = GetTickCount();

    while (true) {
        DWORD elapsed = GetTickCount() - showStart;
        if (elapsed >= TOTAL_MS) {
            break;
        }

        N::DisableAllControlActions(0);
        N::HideHudAndRadarThisFrame();
        N::SetScriptGfxDrawBehindPausemenu(FALSE);
        N::SetScriptGfxDrawOrder(7);

        // Clean dark backing
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 10, 10, 14, 255);

        float screenAspect = N::GetAspectRatio(FALSE);
        if (screenAspect < 1.2f || screenAspect > 3.0f) {
            screenAspect = 1.777f; // Safe fallback for 16:9 / 20:9 mobile screens
        }

        int idx = (int)((elapsed / PER_SLIDE_MS) % validCount);
        float progress = (float)(elapsed % PER_SLIDE_MS) / (float)PER_SLIDE_MS;

        const VerifiedSlide& cur = slides[idx];

        // Draw background filling widescreen smoothly
        if (cur.bgTex != nullptr) {
            float bgZoom = 1.02f + (0.04f * progress);
            float bgW = (screenAspect > 1.78f) ? (bgZoom * (screenAspect / 1.777f)) : bgZoom;
            N::DrawSprite(cur.dict, cur.bgTex, 0.5f, 0.5f, bgW, bgZoom, 0.0f, 255, 255, 255, 255);
        }

        // Draw character portrait (woman / Franklin / Michael / Trevor) with locked 1:1 true proportions!
        if (cur.fgTex != nullptr) {
            float fgH = 0.96f + (0.04f * progress);
            float fgW = (fgH * cur.fgAspect) / screenAspect;
            float fgX = 0.36f + (0.015f * progress);
            N::DrawSprite(cur.dict, cur.fgTex, fgX, 0.52f, fgW, fgH, 0.0f, 255, 255, 255, 255);
        }

        WAIT(0);
    }

    // 5. Smooth fade out & 3-frame GPU buffer before releasing textures (100% crash-free)
    if (!N::IsScreenFadedOut() && !N::IsScreenFadingOut()) {
        N::DoScreenFadeOut(350);
    }

    DWORD fadeWait = GetTickCount();
    while (!N::IsScreenFadedOut()) {
        if ((GetTickCount() - fadeWait) > 450) {
            break;
        }
        N::DisableAllControlActions(0);
        N::HideHudAndRadarThisFrame();
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        WAIT(0);
    }

    N::BusyspinnerOff();

    // Let render thread finish 3 clean non-sprite frames before unloading YTDs
    for (int f = 0; f < 3; ++f) {
        N::DrawRect(0.5f, 0.5f, 1.0f, 1.0f, 0, 0, 0, 255);
        WAIT(0);
    }

    for (int i = 0; i < NUM_CANDIDATES; ++i) {
        N::SetStreamedTextureDictAsNoLongerNeeded(candidateDicts[i]);
    }

    WAIT(100);
    N::DoScreenFadeIn(550);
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
            N::BusyspinnerOff();
            if (N::IsScreenFadedOut()) {
                N::DoScreenFadeIn(500);
            }
        }
    }

    while (true) {
        WAIT(10000);
    }
}
