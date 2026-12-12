#include "main.h"
#include "natives.h"
#include "types.h"
#include "enums.h"
#include "nativeCaller.h"
#include <vector>
#include <string>
#include <cmath>
#include <fstream>

// --- BENNY'S GARAGE COORDINATES ---
const float GARAGE_DOOR_X = -205.68f;
const float GARAGE_DOOR_Y = -1310.68f;
const float GARAGE_DOOR_Z = 31.30f;

const float GARAGE_INSIDE_X = -211.86f;
const float GARAGE_INSIDE_Y = -1324.16f;
const float GARAGE_INSIDE_Z = 30.89f;

// --- STATE VARIABLES ---
Blip bennyBlip = 0;
bool mpMapLoaded = false;
bool doorIsOpen = false;
int bannerFrames = 0;

bool menuOpen = false;
int currentCategory = 0;
int selectedIndex = 0;
bool inSubMenu = false;
int subSelectedIndex = 0;

struct ModCategory {
    std::string name;
    int modType;
    bool isWheelCategory;
    int wheelType;
};

// All authentic Benny's Original Motor Works categories
std::vector<ModCategory> bennyCategories = {
    {"Hydraulics", 38, false, 0},
    {"Engine Block", 39, false, 0},
    {"Air Filters & Struts", 40, false, 0},
    {"Strut Braces", 41, false, 0},
    {"Trim Design", 27, false, 0},
    {"Ornaments / Bobbleheads", 28, false, 0},
    {"Dashboard", 29, false, 0},
    {"Dial Design", 30, false, 0},
    {"Door Speakers", 31, false, 0},
    {"Seats", 32, false, 0},
    {"Steering Wheels", 33, false, 0},
    {"Column Shifter Levers", 34, false, 0},
    {"Plaques", 35, false, 0},
    {"ICE / Speakers", 36, false, 0},
    {"Trunk / Subwoofers", 37, false, 0},
    {"Arch Covers", 42, false, 0},
    {"Aerials / Antennas", 43, false, 0},
    {"Trim B / Wings", 44, false, 0},
    {"Fuel Tank", 45, false, 0},
    {"Windows", 46, false, 0},
    {"Liveries", 48, false, 0},
    {"Spoilers", 0, false, 0},
    {"Front Bumpers", 1, false, 0},
    {"Rear Bumpers", 2, false, 0},
    {"Side Skirts", 3, false, 0},
    {"Exhausts", 4, false, 0},
    {"Roll Cages / Chassis", 5, false, 0},
    {"Grilles", 6, false, 0},
    {"Hoods", 7, false, 0},
    {"Fenders", 8, false, 0},
    {"Roofs", 10, false, 0},
    {"Benny's Originals Wheels", 23, true, 8},
    {"Benny's Bespoke Wheels", 23, true, 9}
};

// --- DEBUG LOGGING ---
void LogDebug(const char* msg) {
    std::ofstream logFile("bennys_debug.txt", std::ios::app);
    if (logFile.is_open()) {
        logFile << msg << "\n";
        logFile.close();
    }
}

// --- HELPER FUNCTIONS ---
void ShowNotification(const char* text) {
    invoke<Void>(0x202709F4C58A0424, "STRING"); // BEGIN_TEXT_COMMAND_THEFEED_POST
    invoke<Void>(0x6C188BE134E074AA, text);     // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    invoke<int>(0x2ED7843F8F801023, false, true); // END_TEXT_COMMAND_THEFEED_POST_TICKER
}

void ShowHelpText(const char* text) {
    invoke<Void>(0x8509B634FBE7DA11, "STRING"); // BEGIN_TEXT_COMMAND_DISPLAY_HELP
    invoke<Void>(0x6C188BE134E074AA, text);     // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    invoke<Void>(0x238FFE5C7B0498A6, 0, false, true, -1); // END_TEXT_COMMAND_DISPLAY_HELP
}

void DrawRect(float x, float y, float width, float height, int r, int g, int b, int a) {
    invoke<Void>(0x3A618A217E5154F0, x, y, width, height, r, g, b, a, false);
}

void DrawMenuText(const char* text, float x, float y, float scale, int r, int g, int b, int a, bool center = false) {
    invoke<Void>(0x66E0276CC5F6B9DA, 0); // SET_TEXT_FONT
    invoke<Void>(0x07C837F9A01C34C9, scale, scale); // SET_TEXT_SCALE
    invoke<Void>(0xBE6B23FFA53FB442, r, g, b, a); // SET_TEXT_COLOUR
    invoke<Void>(0xC02F4DBFB51D988B, center); // SET_TEXT_CENTRE
    invoke<Void>(0x25FBB336DF1804CB, "STRING"); // BEGIN_TEXT_COMMAND_DISPLAY_TEXT
    invoke<Void>(0x6C188BE134E074AA, text); // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    invoke<Void>(0xCD015E5BB0D96A57, x, y); // END_TEXT_COMMAND_DISPLAY_TEXT
}

float GetDistance(Vector3 a, float x, float y, float z) {
    float dx = a.x - x;
    float dy = a.y - y;
    float dz = a.z - z;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

// --- CREATE OFFICIAL BENNY'S BLIP (WHITE RADAR_BENNYS ICON) ---
void EnsureBennyBlip() {
    if (!invoke<BOOL>(0xA6DB27D19ECBB7DA, bennyBlip)) { // DOES_BLIP_EXIST
        bennyBlip = invoke<Blip>(0x5A039BB0BCA604B6, GARAGE_DOOR_X, GARAGE_DOOR_Y, GARAGE_DOOR_Z); // ADD_BLIP_FOR_COORD
        invoke<Void>(0xDF735600A4696DAF, bennyBlip, 446);   // SET_BLIP_SPRITE (446 = radar_bennys)
        invoke<Void>(0x03D7FB09E75D6B7E, bennyBlip, 0);     // SET_BLIP_COLOUR (0 = White / Authentic Benny's color)
        invoke<Void>(0xD38744167B2FA257, bennyBlip, 1.0f);  // SET_BLIP_SCALE
        invoke<Void>(0x9029B2F3DA924928, bennyBlip, 4);     // SET_BLIP_DISPLAY (4 = Main map & minimap)
        invoke<Void>(0xBE8BE4FE60E27B72, bennyBlip, false); // SET_BLIP_AS_SHORT_RANGE (false = always visible)
        invoke<Void>(0xF9113A30DE5C6670, "STRING");         // BEGIN_TEXT_COMMAND_SET_BLIP_NAME
        invoke<Void>(0x6C188BE134E074AA, "Benny's Original Motor Works");
        invoke<Void>(0xBC38B49BCB83BC9B, bennyBlip);        // END_TEXT_COMMAND_SET_BLIP_NAME
        LogDebug("Official Benny's Blip (sprite 446, white) created.");
    }
}

// --- LOAD FULL GTA ONLINE MAP & BENNY'S GRAFFITI/INTERIOR ---
void LoadBennysMPWorld() {
    LogDebug("Loading Full GTA Online MP Map for Benny's...");

    // 1. Force full GTA Online map instance priority and load MP DLC maps (graffiti, signs, shutter door)
    invoke<Void>(0x9BAE5AD2508DF078, 1); // SET_INSTANCE_PRIORITY_MODE(1)
    invoke<Void>(0x0888C3502DBBEEF5);    // ON_ENTER_MP

    // 2. Swap Story Mode fake shell for real Benny's workshop interior
    invoke<Void>(0xEE6C5AD3ECE0A82D, "sp1_10_fake_interior");     // REMOVE_IPL
    invoke<Void>(0xEE6C5AD3ECE0A82D, "sp1_10_fake_interior_lod"); // REMOVE_IPL
    invoke<Void>(0x41B4893843BBDB74, "sp1_10_real_interior");     // REQUEST_IPL
    invoke<Void>(0x41B4893843BBDB74, "sp1_10_real_interior_lod"); // REQUEST_IPL

    // 3. Pin & refresh Benny's interior
    int interiorId = invoke<int>(0xB0F7F8663821D9C3, GARAGE_INSIDE_X, GARAGE_INSIDE_Y, GARAGE_INSIDE_Z); // GET_INTERIOR_AT_COORDS
    if (interiorId != 0) {
        invoke<Void>(0x2CA429C029CCF247, interiorId); // PIN_INTERIOR_IN_MEMORY
        invoke<Void>(0x41F37C3427C75AE0, interiorId); // REFRESH_INTERIOR
    }

    mpMapLoaded = true;
    bannerFrames = 400;
    LogDebug("Full MP Map and Benny's interior loaded.");
}

// --- SMOOTH HONK-TO-OPEN GARAGE DOOR ---
void HandleBennyGarageDoor(Vehicle veh) {
    if (!invoke<BOOL>(0x7239B21A38F536BA, veh)) return; // DOES_ENTITY_EXIST

    Vector3 pos = invoke<Vector3>(0x3FEF770D40960D5A, veh, true); // GET_ENTITY_COORDS
    float distToDoor = GetDistance(pos, GARAGE_DOOR_X, GARAGE_DOOR_Y, GARAGE_DOOR_Z);

    Hash doorHash = invoke<Hash>(0xD24D37CC275948CC, "lr_prop_supermod_door_01"); // GET_HASH_KEY
    Object doorObj = invoke<Object>(0xE143FA2249364369, GARAGE_DOOR_X, GARAGE_DOOR_Y, GARAGE_DOOR_Z, 18.0f, doorHash, false, false, false); // GET_CLOSEST_OBJECT_OF_TYPE

    if (distToDoor < 16.0f) {
        if (!doorIsOpen) {
            ShowHelpText("Honk your horn (~INPUT_VEH_HORN~) to open ~y~Benny's Original Motor Works~s~.");
        }

        if (invoke<BOOL>(0xE2587F8CBBD87B1D, 0, 86)) { // IS_CONTROL_PRESSED (Horn)
            if (!doorIsOpen) {
                doorIsOpen = true;
                invoke<Void>(0x67C540AA08E4A6F5, -1, "Garage_Door_Open", "GTAO_Script_Doors_Fading_Screen_Sounds", true);
            }
        }
    } else if (distToDoor > 30.0f) {
        doorIsOpen = false;
    }

    if (invoke<BOOL>(0x7239B21A38F536BA, doorObj)) {
        invoke<Void>(0x428CA6DBD1094446, doorObj, true); // FREEZE_ENTITY_POSITION
        Vector3 doorPos = invoke<Vector3>(0x3FEF770D40960D5A, doorObj, true);

        float targetZ = doorIsOpen ? 35.2f : 31.30f;
        if (fabsf(doorPos.z - targetZ) > 0.05f) {
            float step = (doorPos.z < targetZ) ? 0.06f : -0.06f;
            invoke<Void>(0x239A3351AC1DA385, doorObj, doorPos.x, doorPos.y, doorPos.z + step, false, false, false); // SET_ENTITY_COORDS_NO_OFFSET
        }
    }
}

// --- BENNY'S MENU RENDERING & CONTROLS ---
void ProcessBennysMenu(Vehicle veh) {
    invoke<Void>(0xFE99B66D079CF6BC, 0, 71, true); // Accel
    invoke<Void>(0xFE99B66D079CF6BC, 0, 72, true); // Brake
    invoke<Void>(0xFE99B66D079CF6BC, 0, 86, true); // Horn
    invoke<Void>(0xFE99B66D079CF6BC, 0, 75, true); // Exit vehicle

    if (invoke<int>(0x6325D1A044AE510D, veh) != 0) { // GET_VEHICLE_MOD_KIT
        invoke<Void>(0x1F2AA07F00B3217A, veh, 0); // SET_VEHICLE_MOD_KIT
    }

    float menuX = 0.14f;
    float headerY = 0.10f;
    float width = 0.24f;
    DrawRect(menuX, headerY, width, 0.075f, 140, 20, 20, 240);
    DrawMenuText("BENNY'S ORIGINAL", menuX, headerY - 0.025f, 0.55f, 255, 255, 255, 255, true);
    DrawMenuText("MOTOR WORKS", menuX, headerY + 0.005f, 0.35f, 230, 200, 120, 255, true);

    if (!inSubMenu) {
        int totalCats = (int)bennyCategories.size();
        int maxVisible = 12;
        int startIdx = (selectedIndex / maxVisible) * maxVisible;
        int endIdx = (startIdx + maxVisible < totalCats) ? (startIdx + maxVisible) : totalCats;

        for (int i = startIdx; i < endIdx; i++) {
            float itemY = 0.155f + ((i - startIdx) * 0.032f);
            bool isSelected = (i == selectedIndex);

            if (isSelected) {
                DrawRect(menuX, itemY, width, 0.032f, 255, 255, 255, 235);
                DrawMenuText(bennyCategories[i].name.c_str(), menuX - 0.11f, itemY - 0.012f, 0.34f, 0, 0, 0, 255, false);
            } else {
                DrawRect(menuX, itemY, width, 0.032f, 15, 15, 15, 210);
                DrawMenuText(bennyCategories[i].name.c_str(), menuX - 0.11f, itemY - 0.012f, 0.34f, 255, 255, 255, 255, false);
            }
        }

        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 172)) { // UP
            selectedIndex = (selectedIndex - 1 + totalCats) % totalCats;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 173)) { // DOWN
            selectedIndex = (selectedIndex + 1) % totalCats;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 176)) { // ENTER
            currentCategory = selectedIndex;
            if (bennyCategories[currentCategory].isWheelCategory) {
                invoke<Void>(0x487EB21CC7295BA1, veh, bennyCategories[currentCategory].wheelType); // SET_VEHICLE_WHEEL_TYPE
            }
            int currentMod = invoke<int>(0x772960298DA26FDB, veh, bennyCategories[currentCategory].modType); // GET_VEHICLE_MOD
            subSelectedIndex = currentMod + 1;
            inSubMenu = true;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 177)) { // BACKSPACE
            menuOpen = false;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
    } else {
        ModCategory cat = bennyCategories[currentCategory];
        int numMods = invoke<int>(0xE38E9162A2500646, veh, cat.modType); // GET_NUM_VEHICLE_MODS
        int totalOptions = numMods + 1;

        int maxVisible = 12;
        int startIdx = (subSelectedIndex / maxVisible) * maxVisible;
        int endIdx = (startIdx + maxVisible < totalOptions) ? (startIdx + maxVisible) : totalOptions;

        for (int i = startIdx; i < endIdx; i++) {
            float itemY = 0.155f + ((i - startIdx) * 0.032f);
            bool isSelected = (i == subSelectedIndex);

            std::string label = (i == 0) ? "Stock / None" : (cat.name + " #" + std::to_string(i));

            if (isSelected) {
                DrawRect(menuX, itemY, width, 0.032f, 255, 255, 255, 235);
                DrawMenuText(label.c_str(), menuX - 0.11f, itemY - 0.012f, 0.34f, 0, 0, 0, 255, false);
            } else {
                DrawRect(menuX, itemY, width, 0.032f, 15, 15, 15, 210);
                DrawMenuText(label.c_str(), menuX - 0.11f, itemY - 0.012f, 0.34f, 255, 255, 255, 255, false);
            }
        }

        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 172)) { // UP
            subSelectedIndex = (subSelectedIndex - 1 + totalOptions) % totalOptions;
            invoke<Void>(0x6AF0636DDEDCB6DD, veh, cat.modType, subSelectedIndex - 1, false); // SET_VEHICLE_MOD
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 173)) { // DOWN
            subSelectedIndex = (subSelectedIndex + 1) % totalOptions;
            invoke<Void>(0x6AF0636DDEDCB6DD, veh, cat.modType, subSelectedIndex - 1, false); // SET_VEHICLE_MOD
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 176)) { // ENTER
            invoke<Void>(0x6AF0636DDEDCB6DD, veh, cat.modType, subSelectedIndex - 1, false);
            invoke<Void>(0x67C540AA08E4A6F5, -1, "MOD_SHOPS_UPGRADE_BLIP", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
            inSubMenu = false;
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 177)) { // BACKSPACE
            inSubMenu = false;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
    }
}

// --- MAIN SCRIPT LOOP ---
void ScriptMain() {
    LogDebug("ScriptMain started!");

    while (true) {
        Player playerId = invoke<Player>(0x4F8644AF03D0E0D6); // PLAYER_ID
        Ped playerPed = invoke<Ped>(0xD80958FC74E988A6);     // PLAYER_PED_ID

        // Wait until player actually has control in Story Mode (prevents loading screen from wiping MP map)
        if (invoke<BOOL>(0x7239B21A38F536BA, playerPed) && invoke<BOOL>(0x49C32D60007AFA47, playerId)) { // IS_PLAYER_CONTROL_ON
            if (!mpMapLoaded) {
                LoadBennysMPWorld();
                EnsureBennyBlip();
                ShowNotification("~y~Benny's Original Motor Works~s~ Online Map Loaded! Press ~b~F10~s~ to reload.");
            } else {
                EnsureBennyBlip();
            }

            // Show on-screen confirmation banner for a few seconds
            if (bannerFrames > 0) {
                DrawMenuText("BENNY'S ONLINE MAP LOADED (F10 TO RELOAD)", 0.5f, 0.03f, 0.40f, 255, 220, 50, 255, true);
                bannerFrames--;
            }

            // Manual reload key (F10 = VK_F10 = 0x79)
            if (GetAsyncKeyState(0x79) & 1) {
                LoadBennysMPWorld();
                EnsureBennyBlip();
                ShowNotification("~y~Benny's Original Motor Works~s~ reloaded!");
            }

            if (invoke<BOOL>(0x997ABD671D25CA0B, playerPed, false)) { // IS_PED_IN_ANY_VEHICLE
                Vehicle veh = invoke<Vehicle>(0x9A9112A0FE9A4713, playerPed, false); // GET_VEHICLE_PED_IS_IN

                HandleBennyGarageDoor(veh);

                Vector3 pos = invoke<Vector3>(0x3FEF770D40960D5A, veh, true);
                float distInside = GetDistance(pos, GARAGE_INSIDE_X, GARAGE_INSIDE_Y, GARAGE_INSIDE_Z);

                if (distInside < 30.0f && !menuOpen) {
                    invoke<Void>(0x28477EC23D892089, 1, GARAGE_INSIDE_X, GARAGE_INSIDE_Y, GARAGE_INSIDE_Z - 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 3.0f, 3.0f, 1.0f, 255, 200, 0, 150, false, false, 2, false, nullptr, nullptr, false); // DRAW_MARKER
                }

                if (distInside < 7.5f && !menuOpen) {
                    ShowHelpText("Press ~INPUT_CONTEXT~ or Honk to open ~r~Benny's Original Motor Works~s~.");
                    if (invoke<BOOL>(0x91AEF906BCA88877, 0, 51) || invoke<BOOL>(0x91AEF906BCA88877, 0, 86)) {
                        menuOpen = true;
                        inSubMenu = false;
                        selectedIndex = 0;
                        invoke<Void>(0x115722B1B9C14C1C, veh); // SET_VEHICLE_FIXED
                        invoke<Void>(0x79D3B596FE44EE8B, veh, 0.0f); // SET_VEHICLE_DIRT_LEVEL
                    }
                }

                if (menuOpen) {
                    if (distInside > 10.0f) {
                        menuOpen = false;
                    } else {
                        ProcessBennysMenu(veh);
                    }
                }
            } else {
                menuOpen = false;
            }
        }

        WAIT(0);
    }
}
