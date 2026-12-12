#include "inc\main.h"
#include "inc\natives.h"
#include "inc\types.h"
#include "inc\enums.h"
#include <vector>
#include <string>
#include <cmath>

// --- BENNY'S GARAGE COORDINATES & DOOR HASH ---
const float GARAGE_DOOR_X = -205.68f;
const float GARAGE_DOOR_Y = -1310.68f;
const float GARAGE_DOOR_Z = 31.30f;

const float GARAGE_INSIDE_X = -211.86f;
const float GARAGE_INSIDE_Y = -1324.16f;
const float GARAGE_INSIDE_Z = 30.89f;

const Hash BENNY_DOOR_HASH = 0x58B3420E; // lr_prop_supermod_door_01

// --- MENU STATE VARIABLES ---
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

// --- HELPER FUNCTIONS ---
void ShowHelpText(const char* text) {
    invoke<Void>(0x8509B634FBE7DA11, "STRING"); // BEGIN_TEXT_COMMAND_DISPLAY_HELP
    invoke<Void>(0x6C188BE134E074AA, text);     // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    invoke<Void>(0x238FFE5C7B0498A6, 0, false, true, -1); // END_TEXT_COMMAND_DISPLAY_HELP
}

void DrawRect(float x, float y, float width, float height, int r, int g, int b, int a) {
    invoke<Void>(0x3A618A217E5154F0, x, y, width, height, r, g, b, a, false);
}

void DrawMenuText(const char* text, float x, float y, float scale, int r, int g, int b, int a, bool center = false) {
    invoke<Void>(0x66E0276CC5F6B9DA, 0); // SET_TEXT_FONT (Chalet London)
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

// --- GARAGE DOOR LOGIC ---
void HandleBennyGarageDoor(Ped playerPed, Vehicle veh) {
    if (!invoke<BOOL>(0xD043E8E1, veh)) return; // DOES_ENTITY_EXIST

    Vector3 pos = invoke<Vector3>(0x3FEF770D40960D5A, veh, true); // GET_ENTITY_COORDS
    float distToDoor = GetDistance(pos, GARAGE_DOOR_X, GARAGE_DOOR_Y, GARAGE_DOOR_Z);

    if (distToDoor < 14.0f) {
        // Check if horn is pressed (Control 86 = INPUT_VEH_HORN)
        if (invoke<BOOL>(0xE2587F8CBBD87B1D, 0, 86)) { // IS_CONTROL_PRESSED
            // Register door in system and force open state (0 = unlocked/open)
            invoke<Void>(0x9B12F9A24FABEDB0, BENNY_DOOR_HASH, GARAGE_DOOR_X, GARAGE_DOOR_Y, GARAGE_DOOR_Z, false, 0.0f, 0.0f, 0.0f); // ADD_DOOR_TO_SYSTEM
            invoke<Void>(0x6BAB9442830C7F53, BENNY_DOOR_HASH, 0, false, false); // DOOR_SYSTEM_SET_DOOR_STATE (0 = Unlocked)
            invoke<Void>(0xB6E6FBA95C7324AC, BENNY_DOOR_HASH, -1.0f, false, false); // DOOR_SYSTEM_SET_OPEN_RATIO
        }
    }
}

// --- BENNY'S MENU RENDERING & CONTROLS ---
void ProcessBennysMenu(Vehicle veh) {
    // Disable vehicle acceleration/braking/horn/exit while navigating menu
    invoke<Void>(0xFE99B66D079CF6BC, 0, 71, true); // Accel
    invoke<Void>(0xFE99B66D079CF6BC, 0, 72, true); // Brake
    invoke<Void>(0xFE99B66D079CF6BC, 0, 86, true); // Horn
    invoke<Void>(0xFE99B66D079CF6BC, 0, 75, true); // Exit vehicle

    // Force ModKit 0 so all vehicles support modifications
    if (invoke<int>(0x6325D1A044AE510D, veh) != 0) { // GET_VEHICLE_MOD_KIT
        invoke<Void>(0x1F2AA07F00B3217A, veh, 0); // SET_VEHICLE_MOD_KIT
    }

    // Draw Header (Benny's Original Motor Works)
    float menuX = 0.14f;
    float headerY = 0.10f;
    float width = 0.24f;
    DrawRect(menuX, headerY, width, 0.075f, 140, 20, 20, 240); // Deep Benny's Red
    DrawMenuText("BENNY'S ORIGINAL", menuX, headerY - 0.025f, 0.55f, 255, 255, 255, 255, true);
    DrawMenuText("MOTOR WORKS", menuX, headerY + 0.005f, 0.35f, 230, 200, 120, 255, true);

    if (!inSubMenu) {
        // Category List Navigation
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

        // Controls: Up / Down / Select / Close
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 172)) { // UP
            selectedIndex = (selectedIndex - 1 + totalCats) % totalCats;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 173)) { // DOWN
            selectedIndex = (selectedIndex + 1) % totalCats;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 176)) { // ENTER / SELECT
            currentCategory = selectedIndex;
            if (bennyCategories[currentCategory].isWheelCategory) {
                invoke<Void>(0x487EB21CC7295BA1, veh, bennyCategories[currentCategory].wheelType); // SET_VEHICLE_WHEEL_TYPE
            }
            int currentMod = invoke<int>(0x772960298DA26FDB, veh, bennyCategories[currentCategory].modType); // GET_VEHICLE_MOD
            subSelectedIndex = currentMod + 1; // +1 because -1 is Stock
            inSubMenu = true;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 177)) { // BACKSPACE / CLOSE
            menuOpen = false;
            invoke<Void>(0x67C540AA08E4A6F5, -1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", true);
        }
    } else {
        // Part Selection Sub-Menu
        ModCategory cat = bennyCategories[currentCategory];
        int numMods = invoke<int>(0xE38E9162A2500646, veh, cat.modType); // GET_NUM_VEHICLE_MODS
        int totalOptions = numMods + 1; // Index 0 = Stock (-1), 1..numMods = Parts 0..numMods-1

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

        // Live Preview & Navigation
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
        if (invoke<BOOL>(0x91AEF906BCA88877, 0, 176)) { // ENTER (Apply & Return)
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
    while (true) {
        Ped playerPed = invoke<Ped>(0xD80958FC74E988A6); // PLAYER_PED_ID
        if (invoke<BOOL>(0xD043E8E1, playerPed) && invoke<BOOL>(0x997ABD671D25CA0B, playerPed, false)) { // IS_PED_IN_ANY_VEHICLE
            Vehicle veh = invoke<Vehicle>(0x9A9112A0FE9A4713, playerPed, false); // GET_VEHICLE_PED_IS_IN

            // 1. Handle Garage Door Honk Trigger
            HandleBennyGarageDoor(playerPed, veh);

            // 2. Check if inside Benny's Garage bay
            Vector3 pos = invoke<Vector3>(0x3FEF770D40960D5A, veh, true);
            float distInside = GetDistance(pos, GARAGE_INSIDE_X, GARAGE_INSIDE_Y, GARAGE_INSIDE_Z);

            if (distInside < 7.5f && !menuOpen) {
                ShowHelpText("Press ~INPUT_CONTEXT~ or Honk to open ~r~Benny's Original Motor Works~s~.");
                if (invoke<BOOL>(0x91AEF906BCA88877, 0, 51) || invoke<BOOL>(0x91AEF906BCA88877, 0, 86)) { // E (51) or Horn (86)
                    menuOpen = true;
                    inSubMenu = false;
                    selectedIndex = 0;
                    // Repair & clean vehicle on entry just like real Benny's
                    invoke<Void>(0x115722B1B9C14C1C, veh); // SET_VEHICLE_FIXED
                    invoke<Void>(0x79D3B596FE44EE8B, veh, 0.0f); // SET_VEHICLE_DIRT_LEVEL
                }
            }

            // 3. Render Menu if Open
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

        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE hInstance, DWORD reason, LPVOID lpReserved) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            scriptRegister(hInstance, ScriptMain);
            break;
        case DLL_PROCESS_DETACH:
            scriptUnregister(hInstance);
            break;
    }
    return TRUE;
}
