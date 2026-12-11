#include "script.h"
#include "natives.h"
#include "nativeCaller.h"
#include "enums.h"
#include <vector>
#include <string>
#include <cmath>

// ============================================================================
// UniversalBodyKit.asi - Crash-Safe Vehicle Prop Attachment Mod
// Fixed include paths for root-level ScriptHookV SDK (/I .)
// Controls:
//   F7         : Toggle Custom Bodykit Menu
//   NUMPAD 8/2 : Navigate Up / Down
//   NUMPAD 4/6 : Adjust Offset (in Fit Mode) / Enter Fit Mode
//   NUMPAD 5   : Equip / Remove Part
//   NUMPAD 0   : Back / Close Menu
// ============================================================================

struct PartDefinition {
    const char* name;
    const char* category;
    const char* modelName;
    const char* targetBone;
    float offX, offY, offZ;
    float rotX, rotY, rotZ;
};

struct AttachedPart {
    Object handle;
    int partIndex;
    float customY;
    float customZ;
    float customPitch;
};

struct VehicleBuild {
    Vehicle veh;
    std::vector<AttachedPart> parts;
};

// 18 Custom Exterior Parts using verified base-game GTA V prop hashes
static const std::vector<PartDefinition> g_PartCatalog = {
    // SPOILERS (4)
    { "GT Carbon Wing",         "Spoiler",  "imp_prop_impexp_spoiler_01a", "boot",       0.0f, -0.35f,  0.18f,  0.0f, 0.0f, 0.0f },
    { "Time Attack Aero Wing",  "Spoiler",  "imp_prop_impexp_spoiler_02a", "boot",       0.0f, -0.38f,  0.22f,  0.0f, 0.0f, 0.0f },
    { "Drift Chassis Wing",     "Spoiler",  "imp_prop_impexp_spoiler_03a", "boot",       0.0f, -0.40f,  0.25f,  0.0f, 0.0f, 0.0f },
    { "Ducktail Street Lip",    "Spoiler",  "imp_prop_impexp_spoiler_04a", "boot",       0.0f, -0.32f,  0.12f,  0.0f, 0.0f, 0.0f },

    // EXHAUSTS (4)
    { "Titanium Dual Tip",      "Exhaust",  "imp_prop_impexp_exhaust_01",  "exhaust",    0.0f, -0.10f,  0.00f,  0.0f, 0.0f, 0.0f },
    { "Shotgun Blast Pipes",    "Exhaust",  "imp_prop_impexp_exhaust_02",  "exhaust",    0.0f, -0.12f,  0.04f, -15.0f, 0.0f, 0.0f },
    { "Quad Oval Muffler",      "Exhaust",  "imp_prop_impexp_exhaust_03",  "exhaust",    0.0f, -0.08f,  0.00f,  0.0f, 0.0f, 0.0f },
    { "Side-Exit Drag Pipe",    "Exhaust",  "imp_prop_impexp_exhaust_04",  "chassis",    0.85f, -0.40f, -0.25f, 0.0f, 0.0f, -90.0f },

    // HOODS & SCOOPS (4)
    { "Vented Carbon Bonnet",   "Bonnet",   "imp_prop_impexp_bonnet_01a",  "bonnet",     0.0f,  0.05f,  0.03f,  0.0f, 0.0f, 0.0f },
    { "Cowl Induction Hood",    "Bonnet",   "imp_prop_impexp_bonnet_02a",  "bonnet",     0.0f,  0.05f,  0.04f,  0.0f, 0.0f, 0.0f },
    { "Twin-Turbo Air Intake",  "Bonnet",   "imp_prop_impexp_bonnet_03a",  "bonnet",     0.0f,  0.10f,  0.05f,  0.0f, 0.0f, 0.0f },
    { "Blower Supercharger",    "Bonnet",   "prop_car_engine_01",          "bonnet",     0.0f,  0.15f,  0.14f,  0.0f, 0.0f, 0.0f },

    // SKIRTS & BUMPERS (3)
    { "Aero Carbon Side Skirt", "Skirts",   "imp_prop_impexp_rear_bumper_01a", "chassis",  0.0f, -1.95f, -0.18f, 0.0f, 0.0f, 0.0f },
    { "Widebody Rear Diffuser", "Bumper",   "imp_prop_impexp_rear_bumper_02a", "chassis",  0.0f, -2.00f, -0.15f, 0.0f, 0.0f, 0.0f },
    { "Front Splitter Lip",     "Bumper",   "imp_prop_impexp_front_bumper_01a","chassis",  0.0f,  1.95f, -0.18f, 0.0f, 0.0f, 0.0f },

    // ROOF & OFFROAD / BIKE GEAR (3)
    { "Roof Vortex Scoop",      "Roof",     "imp_prop_impexp_bonnet_04a",  "chassis",    0.0f, -0.15f,  0.68f,  0.0f, 0.0f, 0.0f },
    { "Rally Roof Lightbar",    "Roof",     "prop_worklight_03b",          "chassis",    0.0f,  0.35f,  0.72f,  0.0f, 0.0f, 0.0f },
    { "Rear Cargo / Nitrous",   "Special",  "prop_gascyl_01a",             "chassis",    0.0f, -0.65f,  0.15f, 90.0f, 0.0f, 0.0f }
};

static std::vector<VehicleBuild> g_Builds;
static bool g_MenuOpen = false;
static int g_SelectedIndex = 0;
static int g_SubMode = 0; // 0 = Select Part, 1 = Fine-Tune Position

// Safe direct native wrappers (compatible with all ScriptHookV SDK versions)
inline bool SafeDoesEntityExist(Entity e) {
    return e != 0 && invoke<BOOL>(0x7239B21A38F536BA, e) != FALSE;
}

inline void SafeDeleteObject(Object* obj) {
    if (obj && *obj != 0 && SafeDoesEntityExist(*obj)) {
        invoke<Void>(0xAE3CBE5BF394C9C9, *obj, TRUE, TRUE); // SET_ENTITY_AS_MISSION_ENTITY
        invoke<Void>(0x539E0AE3E6634B9F, obj);              // DELETE_OBJECT
    }
    if (obj) *obj = 0;
}

inline Hash SafeGetHashKey(const char* str) {
    return invoke<Hash>(0xD24D37CC275948CC, str);
}

inline int SafeGetBoneIndex(Entity e, const char* boneName) {
    return invoke<int>(0xFB71170B7E76ACBA, e, boneName); // GET_ENTITY_BONE_INDEX_BY_NAME
}

// Cleanup any deleted vehicles or invalid objects to prevent memory leaks/crashes
void PruneInvalidBuilds() {
    for (int i = (int)g_Builds.size() - 1; i >= 0; --i) {
        if (!SafeDoesEntityExist(g_Builds[i].veh)) {
            for (auto& p : g_Builds[i].parts) {
                SafeDeleteObject(&p.handle);
            }
            g_Builds.erase(g_Builds.begin() + i);
        } else {
            for (int j = (int)g_Builds[i].parts.size() - 1; j >= 0; --j) {
                if (!SafeDoesEntityExist(g_Builds[i].parts[j].handle)) {
                    g_Builds[i].parts.erase(g_Builds[i].parts.begin() + j);
                }
            }
        }
    }
}

VehicleBuild* GetOrCreateBuild(Vehicle veh) {
    for (auto& b : g_Builds) {
        if (b.veh == veh) return &b;
    }
    VehicleBuild nb;
    nb.veh = veh;
    g_Builds.push_back(nb);
    return &g_Builds.back();
}

void ReattachPart(Vehicle veh, AttachedPart& ap) {
    if (!SafeDoesEntityExist(veh) || !SafeDoesEntityExist(ap.handle)) return;
    const PartDefinition& def = g_PartCatalog[ap.partIndex];

    int boneIdx = SafeGetBoneIndex(veh, def.targetBone);
    if (boneIdx == -1) {
        boneIdx = SafeGetBoneIndex(veh, "chassis");
        if (boneIdx == -1) boneIdx = 0;
    }

    invoke<Void>(0x6B9BBD38AB0796DF, // ATTACH_ENTITY_TO_ENTITY
        ap.handle, veh, boneIdx,
        def.offX, def.offY + ap.customY, def.offZ + ap.customZ,
        def.rotX + ap.customPitch, def.rotY, def.rotZ,
        FALSE, FALSE, FALSE, FALSE, 2, TRUE);
}

void TogglePartOnVehicle(Vehicle veh, int partIdx) {
    if (!SafeDoesEntityExist(veh) || partIdx < 0 || partIdx >= (int)g_PartCatalog.size()) return;
    VehicleBuild* build = GetOrCreateBuild(veh);

    // Check if already equipped -> remove it
    for (int i = 0; i < (int)build->parts.size(); ++i) {
        if (build->parts[i].partIndex == partIdx) {
            SafeDeleteObject(&build->parts[i].handle);
            build->parts.erase(build->parts.begin() + i);
            return;
        }
    }

    // Request model safely with a frame timeout so it never hangs
    const PartDefinition& def = g_PartCatalog[partIdx];
    Hash modelHash = SafeGetHashKey(def.modelName);
    if (!invoke<BOOL>(0xC0296A2EDF545E92, modelHash)) return; // IS_MODEL_IN_CDIMAGE

    invoke<Void>(0x963D27A58DF860AC, modelHash); // REQUEST_MODEL
    int attempts = 0;
    while (!invoke<BOOL>(0x98A4EB5D89A0C952, modelHash) && attempts < 100) { // HAS_MODEL_LOADED
        WAIT(0);
        attempts++;
    }
    if (!invoke<BOOL>(0x98A4EB5D89A0C952, modelHash)) return;

    Vector3 pos = invoke<Vector3>(0x3FEF770D40960D5A, veh, TRUE); // GET_ENTITY_COORDS
    Object obj = invoke<Object>(0x9A294B2138ABB884, modelHash, pos.x, pos.y, pos.z + 2.0f, TRUE, TRUE, FALSE); // CREATE_OBJECT_NO_OFFSET
    invoke<Void>(0xE532F5D78798DAAB, modelHash); // SET_MODEL_AS_NO_LONGER_NEEDED

    if (!SafeDoesEntityExist(obj)) return;

    invoke<Void>(0x1A9205C1B9EE827F, obj, FALSE, FALSE); // SET_ENTITY_COLLISION (disable so car never glitches)
    invoke<Void>(0x3882114BDE571AD4, obj, TRUE);         // SET_ENTITY_INVINCIBLE

    AttachedPart ap;
    ap.handle = obj;
    ap.partIndex = partIdx;
    ap.customY = 0.0f;
    ap.customZ = 0.0f;
    ap.customPitch = 0.0f;

    ReattachPart(veh, ap);
    build->parts.push_back(ap);
}

void RemoveAllPartsFromVehicle(Vehicle veh) {
    for (int i = (int)g_Builds.size() - 1; i >= 0; --i) {
        if (g_Builds[i].veh == veh) {
            for (auto& p : g_Builds[i].parts) {
                SafeDeleteObject(&p.handle);
            }
            g_Builds.erase(g_Builds.begin() + i);
            break;
        }
    }
}

void DrawMenuText(const char* text, float x, float y, float scale, int r, int g, int b, int a) {
    invoke<Void>(0x66E0276CC5F6B9DA, 0); // SET_TEXT_FONT
    invoke<Void>(0x07C837F9A01C34C9, scale, scale); // SET_TEXT_SCALE
    invoke<Void>(0xBE6B23FFA53FB442, r, g, b, a); // SET_TEXT_COLOUR
    invoke<Void>(0x2513DFB0FB8400FE); // SET_TEXT_OUTLINE
    invoke<Void>(0x25FBB336DF1804CB, "STRING"); // BEGIN_TEXT_COMMAND_DISPLAY_TEXT
    invoke<Void>(0x6C188BE134E074AA, text); // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    invoke<Void>(0xCD015E5BB0D96A57, x, y); // END_TEXT_COMMAND_DISPLAY_TEXT
}

void DrawRectSafe(float x, float y, float w, float h, int r, int g, int b, int a) {
    invoke<Void>(0x3A618A217E5154F0, x, y, w, h, r, g, b, a); // DRAW_RECT
}

bool IsKeyJustPressed(int vk) {
    static bool keyState[256] = { false };
    bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    if (down && !keyState[vk]) {
        keyState[vk] = true;
        return true;
    }
    if (!down) keyState[vk] = false;
    return false;
}

void UpdateMenu(Vehicle veh) {
    if (IsKeyJustPressed(VK_F7)) {
        g_MenuOpen = !g_MenuOpen;
        g_SubMode = 0;
    }

    if (!g_MenuOpen) return;

    if (!SafeDoesEntityExist(veh)) {
        DrawRectSafe(0.16f, 0.12f, 0.28f, 0.06f, 15, 15, 20, 220);
        DrawMenuText("~r~Enter any vehicle (Car, Bike, Truck) to customize", 0.03f, 0.105f, 0.35f, 255, 255, 255, 255);
        return;
    }

    int totalItems = (int)g_PartCatalog.size() + 1; // +1 for "Remove All Parts"

    if (g_SubMode == 0) {
        if (IsKeyJustPressed(VK_NUMPAD8) || IsKeyJustPressed(VK_UP)) {
            g_SelectedIndex = (g_SelectedIndex - 1 + totalItems) % totalItems;
        }
        if (IsKeyJustPressed(VK_NUMPAD2) || IsKeyJustPressed(VK_DOWN)) {
            g_SelectedIndex = (g_SelectedIndex + 1) % totalItems;
        }
        if (IsKeyJustPressed(VK_NUMPAD5) || IsKeyJustPressed(VK_RETURN)) {
            if (g_SelectedIndex == (int)g_PartCatalog.size()) {
                RemoveAllPartsFromVehicle(veh);
            } else {
                TogglePartOnVehicle(veh, g_SelectedIndex);
            }
        }
        if (IsKeyJustPressed(VK_NUMPAD6) || IsKeyJustPressed(VK_RIGHT)) {
            if (g_SelectedIndex < (int)g_PartCatalog.size()) {
                g_SubMode = 1; // Enter fine-tuning mode for equipped part
            }
        }
        if (IsKeyJustPressed(VK_NUMPAD0) || IsKeyJustPressed(VK_BACK)) {
            g_MenuOpen = false;
        }
    } else {
        // Fine-tuning position (Numpad 4/6 = Forward/Back, Numpad 8/2 = Up/Down)
        VehicleBuild* b = GetOrCreateBuild(veh);
        AttachedPart* activePart = nullptr;
        for (auto& p : b->parts) {
            if (p.partIndex == g_SelectedIndex) {
                activePart = &p;
                break;
            }
        }

        if (!activePart || IsKeyJustPressed(VK_NUMPAD0) || IsKeyJustPressed(VK_BACK)) {
            g_SubMode = 0;
        } else {
            bool moved = false;
            if (IsKeyJustPressed(VK_NUMPAD8)) { activePart->customZ += 0.02f; moved = true; }
            if (IsKeyJustPressed(VK_NUMPAD2)) { activePart->customZ -= 0.02f; moved = true; }
            if (IsKeyJustPressed(VK_NUMPAD6)) { activePart->customY += 0.03f; moved = true; }
            if (IsKeyJustPressed(VK_NUMPAD4)) { activePart->customY -= 0.03f; moved = true; }
            if (moved) ReattachPart(veh, *activePart);
        }
    }

    // Draw UI Header
    DrawRectSafe(0.16f, 0.08f, 0.28f, 0.05f, 20, 90, 180, 240);
    DrawMenuText("UNIVERSAL CUSTOMS (18+ PARTS)", 0.03f, 0.065f, 0.42f, 255, 255, 255, 255);

    VehicleBuild* currentBuild = GetOrCreateBuild(veh);
    int windowStart = (g_SelectedIndex / 10) * 10;
    int windowEnd = windowStart + 10;
    if (windowEnd > totalItems) windowEnd = totalItems;

    float yPos = 0.115f;
    for (int i = windowStart; i < windowEnd; ++i) {
        bool selected = (i == g_SelectedIndex);
        DrawRectSafe(0.16f, yPos + 0.012f, 0.28f, 0.032f,
            selected ? 230 : 15, selected ? 230 : 15, selected ? 230 : 20, 215);

        int textR = selected ? 10 : 240;
        int textG = selected ? 10 : 240;
        int textB = selected ? 10 : 240;

        if (i == (int)g_PartCatalog.size()) {
            DrawMenuText("[REMOVE ALL CUSTOM PARTS]", 0.03f, yPos, 0.34f, selected ? 180 : 255, 60, 60, 255);
        } else {
            bool equipped = false;
            for (const auto& p : currentBuild->parts) {
                if (p.partIndex == i) { equipped = true; break; }
            }
            std::string label = std::string("[") + g_PartCatalog[i].category + "] " + g_PartCatalog[i].name + (equipped ? " [ON]" : "");
            DrawMenuText(label.c_str(), 0.03f, yPos, 0.34f, textR, textG, textB, 255);
        }
        yPos += 0.034f;
    }

    // Footer instructions
    DrawRectSafe(0.16f, yPos + 0.014f, 0.28f, 0.036f, 10, 10, 15, 230);
    if (g_SubMode == 0) {
        DrawMenuText("Num5: Equip/Remove | Num6: Adjust Fit | Num0: Close", 0.025f, yPos + 0.002f, 0.28f, 200, 220, 255, 255);
    } else {
        DrawMenuText("FIT MODE: Num8/2 Height | Num4/6 Length | Num0 Back", 0.025f, yPos + 0.002f, 0.28f, 120, 255, 140, 255);
    }
}

void ScriptMain() {
    srand(GetTickCount());
    while (true) {
        Ped playerPed = invoke<Ped>(0xD80958FC74E988A6); // PLAYER_PED_ID
        Vehicle currentVeh = 0;

        if (SafeDoesEntityExist(playerPed) && invoke<BOOL>(0x997ABD671D25CA0B, playerPed, FALSE)) { // IS_PED_IN_ANY_VEHICLE
            currentVeh = invoke<Vehicle>(0x9A9112A0FE9A4713, playerPed, FALSE); // GET_VEHICLE_PED_IS_IN
        }

        PruneInvalidBuilds();
        UpdateMenu(currentVeh);

        WAIT(0);
    }
}

// Clean up all spawned props when script unloads or game exits
void OnScriptExit() {
    for (auto& b : g_Builds) {
        for (auto& p : b.parts) {
            SafeDeleteObject(&p.handle);
        }
    }
    g_Builds.clear();
}
