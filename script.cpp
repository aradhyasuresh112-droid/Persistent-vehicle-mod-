#include "script.h"
#include "nativeCaller.h"
#include <vector>
#include <string>
#include <cmath>

// --- OFFICIAL BENNY'S COORDINATES & DOOR HASH ---
const float DOOR_X = -205.6828f;
const float DOOR_Y = -1310.6830f;
const float DOOR_Z = 30.29572f;
const Hash  DOOR_MODEL = (Hash)-427498890; // lr_prop_supermod_door_01

const float BAY_X = -211.798f;
const float BAY_Y = -1324.292f;
const float BAY_Z = 30.890f;

// --- STATE ---
Blip  g_bennyBlip = 0;
bool  g_onlineLoaded = false;
bool  g_doorOpen = false;
bool  g_menuOpen = false;
bool  g_inSubMenu = false;
int   g_catIdx = 0;
int   g_subIdx = 0;

struct BennyCategory {
    const char* name;
    int modType;
    bool isWheel;
    int wheelType;
};

static const std::vector<BennyCategory> g_categories = {
    {"Hydraulics",               38, false, 0},
    {"Engine Block",             39, false, 0},
    {"Air Filters",              40, false, 0},
    {"Strut Braces",             41, false, 0},
    {"Trim Design",              27, false, 0},
    {"Ornaments / Bobbleheads",  28, false, 0},
    {"Dashboard",                29, false, 0},
    {"Dial Design",              30, false, 0},
    {"Door Speakers",            31, false, 0},
    {"Seats",                    32, false, 0},
    {"Steering Wheels",          33, false, 0},
    {"Column Shifter Levers",    34, false, 0},
    {"Plaques",                  35, false, 0},
    {"ICE / Speakers",           36, false, 0},
    {"Trunk / Subwoofers",       37, false, 0},
    {"Arch Covers",              42, false, 0},
    {"Aerials / Antennas",       43, false, 0},
    {"Trim B / Wings",           44, false, 0},
    {"Fuel Tank",                45, false, 0},
    {"Windows",                  46, false, 0},
    {"Liveries",                 48, false, 0},
    {"Spoilers",                  0, false, 0},
    {"Front Bumpers",             1, false, 0},
    {"Rear Bumpers",              2, false, 0},
    {"Side Skirts",               3, false, 0},
    {"Exhausts",                  4, false, 0},
    {"Chassis / Roll Cages",      5, false, 0},
    {"Grilles",                   6, false, 0},
    {"Hoods",                     7, false, 0},
    {"Fenders",                   8, false, 0},
    {"Roofs",                    10, false, 0},
    {"Benny's Originals Wheels", 23, true,  8},
    {"Benny's Bespoke Wheels",   23, true,  9}
};

// --- UTILITIES ---
static float Dist3D(Vector3 a, float x, float y, float z) {
    float dx = a.x - x, dy = a.y - y, dz = a.z - z;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static void Notify(const char* msg) {
    invoke<Void>(0x202709F4C58A0424, "STRING");
    invoke<Void>(0x6C188BE134E074AA, msg);
    invoke<int>(0x2ED7843F8F801023, false, true);
}

static void HelpText(const char* msg) {
    invoke<Void>(0x8509B634FBE7DA11, "STRING");
    invoke<Void>(0x6C188BE134E074AA, msg);
    invoke<Void>(0x238FFE5C7B0498A6, 0, false, true, -1);
}

static void DrawBox(float x, float y, float w, float h, int r, int g, int b, int a) {
    invoke<Void>(0x3A618A217E5154F0, x, y, w, h, r, g, b, a, false);
}

static void DrawTxt(const char* text, float x, float y, float scale, int r, int g, int b, int a, bool center = false) {
    invoke<Void>(0x66E0276CC5F6B9DA, 0);
    invoke<Void>(0x07C837F9A01C34C9, scale, scale);
    invoke<Void>(0xBE6B23FFA53FB442, r, g, b, a);
    invoke<Void>(0xC02F4DBFB51D988B, center);
    invoke<Void>(0x25FBB336DF1804CB, "STRING");
    invoke<Void>(0x6C188BE134E074AA, text);
    invoke<Void>(0xCD015E5BB0D96A57, x, y);
}

// --- 1. LOAD REAL GTA ONLINE BENNY'S MAP, GRAFFITI & INTERIOR ---
static void LoadRealOnlineBennys() {
    // Enable GTA Online DLC map data (loads official Benny's graffiti, exterior & shutter door)
    invoke<Void>(0x9BAE5AD2508DF078, 1); // SET_INSTANCE_PRIORITY_MODE(1)
    invoke<Void>(0x0888C3502DBBEEF5);    // DLC::ON_ENTER_MP()

    // Pin and refresh Benny's actual interior in memory
    int interiorId = invoke<int>(0xB0F7F8663821D9C3, BAY_X, BAY_Y, BAY_Z);
    if (interiorId != 0) {
        invoke<Void>(0x2CA429C029CCF247, interiorId); // PIN_INTERIOR_IN_MEMORY
        invoke<Void>(0x41F37C3427C75AE0, interiorId); // REFRESH_INTERIOR
    }

    g_onlineLoaded = true;
}

// --- 2. CREATE OFFICIAL BLIP_BENNYS (SPRITE ID: 446) ---
static void EnsureRealBennyBlip() {
    if (!invoke<BOOL>(0xA6DB27D19ECBB7DA, g_bennyBlip)) {
        g_bennyBlip = invoke<Blip>(0x5A039BB0BCA604B6, DOOR_X, DOOR_Y, DOOR_Z);
        invoke<Void>(0xDF735600A4696DAF, g_bennyBlip, 446);   // SET_BLIP_SPRITE (446 = BLIP_BENNYS)
        invoke<Void>(0xD38744167B2FA257, g_bennyBlip, 1.0f);  // SET_BLIP_SCALE
        invoke<Void>(0x9029B2F3DA924928, g_bennyBlip, 4);     // SET_BLIP_DISPLAY
        invoke<Void>(0xBE8BE4FE60E27B72, g_bennyBlip, false); // SET_BLIP_AS_SHORT_RANGE
        invoke<Void>(0xF9113A30DE5C6670, "BLIP_BENNYS");      // Official GXT Name
        invoke<Void>(0xBC38B49BCB83BC9B, g_bennyBlip);
    } else if (invoke<int>(0x1FC877464A04FC4F, g_bennyBlip) != 446) {
        invoke<Void>(0xDF735600A4696DAF, g_bennyBlip, 446);
        invoke<Void>(0xF9113A30DE5C6670, "BLIP_BENNYS");
        invoke<Void>(0xBC38B49BCB83BC9B, g_bennyBlip);
    }
}

// --- 3. HONK TO OPEN REAL BENNY'S SHUTTER DOOR ---
static void UpdateBennyDoor(Vehicle veh) {
    Vector3 pos = invoke<Vector3>(0x3FEF770D40960D5A, veh, true);
    float dist = Dist3D(pos, DOOR_X, DOOR_Y, DOOR_Z);

    if (dist < 16.0f) {
        if (!g_doorOpen) {
            HelpText("Honk your horn (~INPUT_VEH_HORN~) to open ~r~Benny's Original Motor Works~s~.");
        }
        if (invoke<BOOL>(0xE2587F8CBBD87B1D, 0, 86)) { // INPUT_VEH_HORN
            if (!g_doorOpen) {
                g_doorOpen = true;
                invoke<Void>(0x67C540AA08E4A6F5, -1, "Garage_Door_Open", "GTAO_Script_Doors_Fading_Screen_Sounds", true);
            }
        }
    } else if (dist > 30.0f) {
        g_doorOpen = false;
    }

    invoke<Void>(0xF82D8F1926A02C3D, DOOR_MODEL, DOOR_X, DOOR_Y, DOOR_Z, !g_doorOpen, 0.0f, false);

    Object doorObj = invoke<Object>(0xE143FA2249364369, DOOR_X, DOOR_Y, DOOR_Z, 18.0f, DOOR_MODEL, false, false, false);
    if (invoke<BOOL>(0x7239B21A38F536BA, doorObj)) {
        invoke<Void>(0x428CA6DBD1094446, doorObj, true);
        Vector3 dPos = invoke<Vector3>(0x3FEF770D40960D5A, doorObj, true);
        float targetZ = g_doorOpen ? 35.2f : 31.30f;
        if (fabsf(dPos.z - targetZ) > 0.05f) {
            float step = (dPos.z < targetZ) ? 0.07f : -0.07f;
            invoke<Void>(0x239A3351AC1DA385, doorObj, dPos.x, dPos.y, dPos.z + step, false, false, false);
        }
    }
}

// --- 4. BENNY'S CUSTOMIZATION MENU ---
static void DrawBennysMenu(Vehicle veh) {
    invoke<Void>(0xFE99B66D079CF6BC, 0, 71, true);
    invoke<Void>(0xFE99B66D079CF6BC, 0, 72, true);
    invoke<Void>(0xFE99B66D079CF6BC, 0, 86, true);
    invoke<Void>(0xFE99B66D079CF6BC, 0, 75, true);

    if (invoke<int>(0x6325D1A044AE510D, veh) != 0) {
        invoke<Void>(0x1F2AA07F00B3217A, veh, 0);
    }

    const float menuX = 0.14f, headerY = 0.10f, width = 0.24f;
    DrawBox(menuX, headerY, width, 0.075f, 140, 20, 20, 240);
    DrawTxt("BENNY'S ORIGINAL", menuX, headerY - 0.025f, 0.55f, 255, 255, 255, 255, true);
    DrawTxt("MOTOR WORKS",      menuX, headerY + 0.005f, 0.35f, 230, 200, 120, 255, true);

    if (!g_inSubMenu) {
        int total = (int)g_categories.size();
        int start = (g_catIdx / 12) * 12;
        int end   = (start + 12 < total) ? (start + 12) : total;

        for (int i = start; i < end; i++) {
            float y = 0.155f + ((i - start) * 0.032f);
            bool sel = (i == g_catIdx);
            DrawBox(menuX, y, width, 0.032f, sel ? 255 : 15, sel ? 255 : 15, sel ? 255 : 15, sel ? 235 : 210);
            DrawTxt(g_categories[i].name, menuX - 0.11f, y - 0.012f, 0.34f, sel ? 0 : 255, sel ? 0 : 255, sel ? 0 : 255, 255, false);
        }

        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 172)) {
            g_catIdx = (g_catIdx - 1 + total) % total;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 173)) {
            g_catIdx = (g_catIdx + 1) % total;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 176)) {
            if (g_categories[g_catIdx].isWheel) {
                invoke<Void>(0x487EB21CC7295BA1, veh, g_categories[g_catIdx].wheelType);
            }
            g_subIdx = invoke<int>(0x772960298DA26FDB, veh, g_categories[g_catIdx].modType) + 1;
            g_inSubMenu = true;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 177)) {
            g_menuOpen = false;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
    } else {
        const BennyCategory& cat = g_categories[g_catIdx];
        int total = invoke<int>(0xE38E9162A2500646, veh, cat.modType) + 1;
        int start = (g_subIdx / 12) * 12;
        int end   = (start + 12 < total) ? (start + 12) : total;

        for (int i = start; i < end; i++) {
            float y = 0.155f + ((i - start) * 0.032f);
            bool sel = (i == g_subIdx);
            std::string label = (i == 0) ? "Stock / None" : (std::string(cat.name) + " #" + std::to_string(i));
            DrawBox(menuX, y, width, 0.032f, sel ? 255 : 15, sel ? 255 : 15, sel ? 255 : 15, sel ? 235 : 210);
            DrawTxt(label.c_str(), menuX - 0.11f, y - 0.012f, 0.34f, sel ? 0 : 255, sel ? 0 : 255, sel ? 0 : 255, 255, false);
        }

        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 172)) {
            g_subIdx = (g_subIdx - 1 + total) % total;
            invoke<Void>(0x6AF0636DDEDCB6DD, veh, cat.modType, g_subIdx - 1, false);
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 173)) {
            g_subIdx = (g_subIdx + 1) % total;
            invoke<Void>(0x6AF0636DDEDCB6DD, veh, cat.modType, g_subIdx - 1, false);
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 176)) {
            invoke<Void>(0x6AF0636DDEDCB6DD, veh, cat.modType, g_subIdx - 1, false);
            invoke<Void>(0x67C540AA08E4A6F5, -1, "MOD_SHOPS_UPGRADE_BLIP", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
            g_inSubMenu = false;
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 177)) {
            g_inSubMenu = false;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
    }
}

// --- MAIN ENTRY POINT (MATCHES main.cpp & script.h) ---
void ScriptMain() {
    while (true) {
        Player playerId = invoke<Player>(0x4F8644AF03D0E0D6);
        Ped playerPed   = invoke<Ped>(0xD80958FC74E988A6);

        if (invoke<BOOL>(0x7239B21A38F536BA, playerPed) && invoke<BOOL>(0x49C32D60007AFA47, playerId)) {
            if (!g_onlineLoaded) {
                LoadRealOnlineBennys();
                WAIT(500);
                EnsureRealBennyBlip();
                Notify("~w~Benny's Original Motor Works~s~ Online map loaded! Press ~b~F10~s~ to reload.");
            } else {
                EnsureRealBennyBlip();
            }

            if (GetAsyncKeyState(0x79) & 1) {
                LoadRealOnlineBennys();
                WAIT(500);
                EnsureRealBennyBlip();
                Notify("~w~Benny's Original Motor Works~s~ reloaded.");
            }

            if (invoke<BOOL>(0x997ABD671D25CA0B, playerPed, false)) {
                Vehicle veh = invoke<Vehicle>(0x9A9112A0FE9A4713, playerPed, false);
                UpdateBennyDoor(veh);

                Vector3 pos = invoke<Vector3>(0x3FEF770D40960D5A, veh, true);
                float distBay = Dist3D(pos, BAY_X, BAY_Y, BAY_Z);

                if (distBay < 7.5f && !g_menuOpen) {
                    HelpText("Press ~INPUT_CONTEXT~ or Honk to open ~r~Benny's Original Motor Works~s~.");
                    if (invoke<BOOL>(0x91AEF906BCA88877, 0, 51) || invoke<BOOL>(0x91AEF906BCA88877, 0, 86)) {
                        g_menuOpen = true;
                        g_inSubMenu = false;
                        g_catIdx = 0;
                        invoke<Void>(0x115722B1B9C14C1C, veh);
                        invoke<Void>(0x79D3B596FE44EE8B, veh, 0.0f);
                    }
                }

                if (g_menuOpen) {
                    if (distBay > 10.0f) g_menuOpen = false;
                    else DrawBennysMenu(veh);
                }
            } else {
                g_menuOpen = false;
            }
        }

        WAIT(0);
    }
}
