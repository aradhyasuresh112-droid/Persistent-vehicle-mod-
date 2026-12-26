// Benny's Motorworks - native ScriptHookV port, single file
// STAGE 1: core script (BennysMotorworks.cs, BennySettings.cs)
// STAGE 2: workshop camera, menu system, main menu and part lists
// STAGE 3: upgrade, repair, bodywork, engine, interior, roof, plate, lights,
//          tint, turbo, respray and wheel menus
// STAGE 4: graffiti, suspension height and saved upgrades
#include "script.h"
#include "natives.h"
#include "main.h"
#include <windows.h>
#pragma comment(lib, "gdi32.lib")
#include <cmath>
#include <initializer_list>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <sstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace benny {

// ---------------- Settings (BennySettings.cs defaults, compiled in: no ini/xml) ----
constexpr bool UNLOAD_ONLINE_MAP = false;
constexpr bool USE_OLD_ENTRANCE  = false;
constexpr bool USE_OLD_EXIT      = false;
constexpr bool FORCE_OPEN_DOORS  = false;

// ---------------- Constants ----------------
struct V3 { float x, y, z; };
constexpr V3 DOOR_POS    { -205.68283f, -1310.6826f, 30.297709f };
constexpr V3 PROBE_POS   { -205.8687f,  -1314.41f,   30.47519f  };
constexpr V3 ENTRY_POS   { -205.54167f, -1307.1179f, 30.269806f };
constexpr V3 VEHICLE_POS { -211.7123f,  -1324.294f,  30.07604f  };
constexpr V3 EXIT_START  { -205.3871f,  -1320.853f,  30.24359f  };
constexpr float VEHICLE_HEADING = -1.332342f;
constexpr float EXIT_HEADING    = 1.471802f;
constexpr int   DOOR_HASH       = -427498890;

// ---------------- State ----------------
bool  menuDirty = false, wheelsDirty = false;
std::function<void()> wheelAction;
bool  hasComplementaryMod = false;
bool  inWorkshop = false, exitPending = false;
float doorRatio = 0.f, doorTarget = 0.f;
ULONGLONG lastHornOpen = 0, keepOpenUntil = 0, lastRefresh = 0;
ULONGLONG exitPendingAt = 0, lastMenuVisible = 0;
Blip mainBlip = 0;

// ---------------- Helpers ----------------
void Pause(DWORD ms); // WAIT that keeps graffiti and saving running
constexpr DWORD Joaat(const char* s) {
    DWORD h = 0;
    for (; *s; ++s) {
        char c = (*s >= 'A' && *s <= 'Z') ? *s + 32 : *s;
        h += (unsigned char)c; h += h << 10; h ^= h >> 6;
    }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}
float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float MoveTowards(float cur, float target, float step) {
    if (std::fabs(target - cur) <= step) return target;
    return cur + (target > cur ? step : -step);
}
Ped  PlayerPed() { return invoke<Ped>(0xD80958FC74E988A6); }
bool InVehicle(Ped p) { return invoke<BOOL>(0x997ABD671D25CA0B, p, FALSE) != 0; }
Vehicle CurrentVehicle() {
    Ped p = PlayerPed();
    return InVehicle(p) ? invoke<Vehicle>(0x9A9112A0FE9A4713, p, FALSE) : 0;
}
bool Exists(Entity e) { return e != 0 && invoke<BOOL>(0x7239B21A38F536BA, e); }
float Distance(Entity e, V3 p) {
    Vector3 a = invoke<Vector3>(0x3FEF770D40960D5A, e, TRUE);
    float dx = a.x - p.x, dy = a.y - p.y, dz = a.z - p.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
void SetPosHeading(Entity e, V3 p, float heading) {
    invoke<Void>(0x239A3351AC1DA385, e, p.x, p.y, p.z, TRUE, TRUE, TRUE);
    invoke<Void>(0x8E2530AA8ADA980E, e, heading);
}
void Disable(int control) { invoke<Void>(0xFE99B66D079CF6BC, 0, control, TRUE); }
bool Pressed(int control) {
    return invoke<BOOL>(0x580417101DDB492F, 0, control) ||
           invoke<BOOL>(0x91AEF906BCA88877, 0, control);
}
void FadeOut(int ms) { invoke<Void>(0x891B5B39AC6302AF, ms); }
void FadeIn(int ms)  { invoke<Void>(0xD4E8E24955024033, ms); }
void ClearTasks()    { invoke<Void>(0xE1EF3C1216AFF2CD, PlayerPed()); }
void Handbrake(Vehicle v, bool on) { invoke<Void>(0x684785568EF26A22, v, on ? TRUE : FALSE); }

void HelpText(const char* text) {
    invoke<Void>(0x8509B634FBE7DA11, "STRING");
    invoke<Void>(0x6C188BE134E074AA, text);
    invoke<Void>(0x238FFE5C7B0498A6, 0, FALSE, TRUE, -1);
}
void OnlyEnableLook() {
    for (int c : { 75, 85, 25, 24, 199, 200, 81, 82, 71, 60, 59, 86, 76, 72, 68 }) Disable(c);
}
void DisableAllControls() { for (int c = 0; c <= 360; ++c) Disable(c); }

// ---------------- Vehicle checks ----------------
bool HasModInstalled() {
    for (const char* n : { "sabregt3", "virgo4", "virgo5", "minivan3", "slamvan4", "tornado6", "faction4" })
        if (!invoke<BOOL>(0xC0296A2EDF545E92, Joaat(n))) return false;
    return true;
}
bool IsCarLowrider(Vehicle veh) {
    const DWORD h = invoke<DWORD>(0x9F47B058362C84B5, veh);
    for (DWORD m : { (DWORD)1896491931, (DWORD)-1013450936, (DWORD)-1361687965, (DWORD)-1790546981,
                     (DWORD)2006667053, Joaat("sultanrs"), Joaat("banshee2"), (DWORD)-2040426790,
                     Joaat("minivan2"), Joaat("virgo2"), Joaat("tornado5"), Joaat("sabregt2"),
                     Joaat("slamvan3"), Joaat("faction3") })
        if (h == m) return true;
    if (!hasComplementaryMod) return false;
    for (const char* n : { "minivan3", "virgo4", "virgo5", "tornado6", "sabregt3", "slamvan4", "faction4" })
        if (h == Joaat(n)) return true;
    return false;
}

// ================= STAGE 2: workshop camera (WorkshopCamera.cs) =================
V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
V3 operator*(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
V3 ToV3(const Vector3& v) { return { v.x, v.y, v.z }; }
float Length(V3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
constexpr float PI_F = 3.14159265f;
V3 RotationToDirection(V3 r) {
    const float z = r.z * PI_F / 180.f, x = r.x * PI_F / 180.f, c = std::fabs(std::cos(x));
    return { -std::sin(z) * c, std::cos(z) * c, std::sin(x) };
}
V3 DirectionToRotation(V3 d) {
    const float len = Length(d);
    if (len > 0.f) d = d * (1.f / len);
    return { std::atan2(d.z, d.y) * 180.f / PI_F, 0.f, -std::atan2(d.x, d.y) * 180.f / PI_F };
}

float Heading(Entity e) { return invoke<float>(0xE83D4F9BA2A38914, e); }
V3 Position(Entity e) { return ToV3(invoke<Vector3>(0x3FEF770D40960D5A, e, TRUE)); }
V3 Forward(Entity e) { return ToV3(invoke<Vector3>(0x0A794A5A57F8DF91, e)); }
void Axes(Entity e, V3& right, V3& up) {
    auto offset = [e](float x, float z) { return ToV3(invoke<Vector3>(0x1899F328B0E12848, e, x, 0.f, z)); };
    const V3 origin = offset(0.f, 0.f);
    right = offset(1.f, 0.f) - origin;
    up = offset(0.f, 1.f) - origin;
}
V3 BonePos(Entity e, int bone) { return ToV3(invoke<Vector3>(0x44A8FCB8ED227738, e, bone)); }
V3 BonePos(Entity e, const char* bone) { return BonePos(e, invoke<int>(0xFB71170B7E76ACBA, e, bone)); }
void SetAlpha(int alpha) { invoke<Void>(0x44A0870B7E92D7C0, PlayerPed(), alpha, FALSE); }
float ControlNormal(int c) { return invoke<float>(0xEC3C9B8D5327B563, 0, c); }
bool Released(int c) {
    return invoke<BOOL>(0x50F940259D3841E6, 0, c) || invoke<BOOL>(0x305C8DCD79DA8B0F, 0, c);
}
bool UsingKeyboard() { return invoke<BOOL>(0xA571D46727E2B718, 2) != 0; }

enum class CamPos { Car, Interior, Engine, Trunk, FrontBumper, RearBumper, Grille, Tank, Plaque,
                    BackPlate, FrontPlate, Wheels };
bool MouseInMenu(); // defined with the menu system

namespace camera {
int   cam = 0;
Entity target = 0;
V3    targetPos{}, startP{}, endP{}, startR{}, endR{};
CamPos pos = CamPos::Car;
bool  firstPerson = false, lerping = false, justSwitched = false, dragging = false;
float zoom = 5.f, dragX = 0.f, dragY = 0.f;
ULONGLONG lerpStart = 0;
struct { float maxV = NAN, minV = NAN, left = NAN, right = NAN; } clamp;

V3 Coord() { return ToV3(invoke<Vector3>(0xBAC038F7459AE5AE, cam)); }
V3 Rot() { return ToV3(invoke<Vector3>(0x7D304C1C955E3E12, cam, 2)); }
void SetCoord(V3 p) { invoke<Void>(0x4D41783FB745E42E, cam, p.x, p.y, p.z); }
void SetRot(V3 r) { invoke<Void>(0x85973643155D0B07, cam, r.x, r.y, r.z, 2); }
void PointAtEntity(Entity e) { invoke<Void>(0x5640BFF86B16E8DC, cam, e, 0.f, 0.f, 0.f, TRUE); }
void PointAtCoord(V3 p) { invoke<Void>(0xF75497BB865F0803, cam, p.x, p.y, p.z); }
void StopPointing() { invoke<Void>(0xF33AB75780BA57DE, cam); }
void Shake() { invoke<Void>(0x6A25241C340D3822, cam, "HAND_SHAKE", 0.1f); }
void DestroyAll() { invoke<Void>(0x8E5FB15663F79120, FALSE); cam = 0; }
void Render(bool on) { invoke<Void>(0x07E5B515DB0636FC, on ? TRUE : FALSE, FALSE, 3000, TRUE, FALSE); }
void Create(V3 p, V3 r) {
    const float fov = invoke<float>(0x65019750A0324133);
    cam = invoke<int>(0xB51194800B257161, "DEFAULT_SCRIPTED_CAMERA", p.x, p.y, p.z,
                      r.x, r.y, r.z, fov, TRUE, 2);
    invoke<Void>(0x026FB97D0A425F84, cam, TRUE);
    Render(true);
}
void Stop() { Render(false); DestroyAll(); }

void RepositionFor(Vehicle v) {
    DestroyAll();
    const V3 p = Position(v), f = Forward(v);
    Create(p - f * 5.f + V3{ 0.f, 0.f, 1.5f }, DirectionToRotation(f * -5.f));
    PointAtEntity(v);
    target = v;
    targetPos = p;
    zoom = 5.f;
    pos = CamPos::Car;
    firstPerson = false;
    clamp = { -40.f, -3.f, NAN, NAN };
    Shake();
}
void BeginLerp() {
    startR = Rot();
    startP = Coord();
    lerping = true;
    lerpStart = GetTickCount64();
}
// Shared body of the close-up views.
void Focus(V3 end, float rotZ, bool front, bool stop) {
    BeginLerp();
    endP = end;
    endR = { 0.f, 0.f, rotZ };
    if (stop) StopPointing();
    PointAtCoord(targetPos);
    const float h = Heading(target);
    clamp = { -40.f, -3.f, h - (front ? 250.6141f : 410.f), h - (front ? 470.79f : 300.f) };
    justSwitched = true;
}
int PlaqueBone(int model, float& z) {
    switch (model) {
        case -1361687965: case -1013450936: return 28;
        case -1790546981: return 30;
        case -2040426790: return 60;
        case 1896491931: return 33;
        case 2006667053: return 41;
        case -1507538433: case -899509638: return 38;
        case -1126264336: case -835308385: z = 0.7f; return 45;
        case -1797613329: case -1558399629: z = 0.7f; return 50;
        case 223258115: case 1729649045: return 36;
        case -2061049099: case 1119641113: return 57;
        case -2039755226: case -494959032: return 30;
        default: return -1;
    }
}
void Change(CamPos next) {
    if (next != CamPos::Interior) { SetAlpha(255); firstPerson = false; }
    V3 right, up;
    Axes(target, right, up);
    const V3 f = Forward(target);
    const float h = Heading(target);
    switch (next) {
    case CamPos::Car:
        if (pos != CamPos::Car && pos != CamPos::Interior) {
            PointAtEntity(target);
            targetPos = Position(target);
            zoom = 5.f;
            clamp = { -40.f, -3.f, NAN, NAN };
            Shake();
            endP = startP;
            endR = startR;
            BeginLerp();
        } else if (pos == CamPos::Interior) {
            RepositionFor(target);
        }
        break;
    case CamPos::Wheels:
        if (pos != CamPos::Car) RepositionFor(target);
        clamp = { -60.f, -3.f, h - 510.f, h - 380.f };
        zoom = 4.f;
        BeginLerp();
        endP = Position(target) - right * 4.f + up;
        endR = { 0.f, 0.f, h - 90.f };
        break;
    case CamPos::Interior: {
        lerping = false;
        const V3 head = ToV3(invoke<Vector3>(0x17C07FC640E86B4E, PlayerPed(), 12844, 0.f, 0.f, 0.f));
        DestroyAll();
        Create(head + V3{ 0.f, 0.f, 0.1f }, { 0.f, 0.f, h });
        targetPos = head;
        firstPerson = true;
        SetAlpha(0);
        clamp = { -60.f, -3.f, NAN, NAN };
        justSwitched = true;
        break;
    }
    case CamPos::Engine:
        targetPos = BonePos(target, "engine"); zoom = 3.f;
        Focus(targetPos + f * 3.f + up, -h, true, true); break;
    case CamPos::Trunk:
        targetPos = invoke<DWORD>(0x9F47B058362C84B5, target) == Joaat("banshee2")
                        ? BonePos(target, 75) : BonePos(target, "boot");
        zoom = 3.f;
        Focus(targetPos - f * 3.f + up, h, false, true); break;
    case CamPos::FrontBumper:
        targetPos = BonePos(target, "neon_f"); zoom = 2.f;
        Focus(targetPos + f * 2.f + up, -h, true, true); break;
    case CamPos::Grille:
        targetPos = BonePos(target, "neon_f"); zoom = 2.f;
        Focus(targetPos + f * 2.f + up * 3.f, -h, true, true); break;
    case CamPos::RearBumper:
        targetPos = BonePos(target, "neon_b"); zoom = 2.f;
        Focus(targetPos - f * 2.f + up, h, false, true); break;
    case CamPos::Tank:
        targetPos = BonePos(target, "neon_b"); zoom = 2.f;
        Focus(targetPos - f * 2.f, h, false, true); break;
    case CamPos::Plaque: {
        zoom = 0.5f;
        const int bone = PlaqueBone((int)invoke<DWORD>(0x9F47B058362C84B5, target), zoom);
        if (bone >= 0) targetPos = BonePos(target, bone);
        Focus(targetPos - f * zoom + up * 0.1f, h > 180.f ? h - 360.f : h, false, false); break;
    }
    case CamPos::BackPlate:
        targetPos = BonePos(target, "platelight"); zoom = 1.f;
        Focus(targetPos - f + up, h, false, true); break;
    case CamPos::FrontPlate:
        targetPos = BonePos(target, "neon_f"); zoom = 1.f;
        Focus(targetPos + f * 2.f + up * 2.f, -h, true, true); break;
    }
}
void SetPosition(CamPos next) {
    if (!cam) return;
    Change(next);
    pos = next;
}
void SetZoom(float value) {
    if (cam) SetCoord(Coord() + RotationToDirection(Rot()) * (zoom - value));
    zoom = value;
}
bool Clamped(bool horizontal, float delta) {
    const bool neg = delta < 0.f;
    const V3 r = Rot();
    if (horizontal) {
        if (std::isnan(neg ? clamp.left : clamp.right)) return false;
        if (clamp.left > 180.f) clamp.left -= 360 * ((int)(clamp.left / 360.f) + 1);
        if (clamp.right > 180.f) clamp.right -= 360 * ((int)(clamp.right / 360.f) + 1);
        const bool sameL = (r.z > 0.f && clamp.left > 0.f) || (r.z < 0.f && clamp.left < 0.f);
        const bool sameR = (r.z > 0.f && clamp.right > 0.f) || (r.z < 0.f && clamp.right < 0.f);
        if (neg && r.z > clamp.right && sameR) return true;
        return !neg && r.z < clamp.left && sameL;
    }
    if (neg) return !std::isnan(clamp.minV) && r.x > clamp.minV;
    return !std::isnan(clamp.maxV) && r.x < clamp.maxV;
}
float Ease(float t, float start, float change, float duration) {
    t /= duration / 2.f;
    if (t < 1.f) return change / 2.f * t * t + start;
    t -= 1.f;
    return -change / 2.f * (t * (t - 2.f) - 1.f) + start;
}
V3 EaseV(float t, V3 a, V3 b) {
    return { Ease(t, a.x, b.x - a.x, 1000.f), Ease(t, a.y, b.y - a.y, 1000.f),
             Ease(t, a.z, b.z - a.z, 1000.f) };
}
// Orbit step: h and v are input deltas, hs and vs their strengths.
void Orbit(float h, float v, float hs, float vs) {
    const V3 r = Rot(), p = Coord();
    const V3 dir = RotationToDirection(r);
    const float dist = Length(targetPos - p);
    const V3 side = RotationToDirection(r + V3{ 0, 0, 10 }) - RotationToDirection(r + V3{ 0, 0, -10 });
    const V3 vert = RotationToDirection(r + V3{ -20, 0, 0 }) - RotationToDirection(r + V3{ 20, 0, 0 });
    V3 move{};
    if (!Clamped(true, h)) move = move + side * (h * hs);
    if (!Clamped(false, v)) move = move + vert * (-v * vs);
    SetCoord(p + move + dir * (dist - zoom));
}
void Look(float h, float v, float scale) {
    V3 add{};
    if (!Clamped(true, h)) add.z = h * scale;
    if (!Clamped(false, v)) add.x = -v * scale;
    SetRot(Rot() + add);
}
void Update() {
    if (!cam) return;
    Disable(106);
    if (lerping) {
        const float t = (float)(GetTickCount64() - lerpStart);
        if (t > 1000.f) {
            lerping = false;
            SetCoord(endP);
            SetRot(endR);
        } else {
            SetCoord(EaseV(t, startP, endP));
            SetRot(EaseV(t, startR, endR));
        }
        return;
    }
    if (justSwitched) { justSwitched = false; return; }

    if (Pressed(24) && !dragging && !MouseInMenu()) {
        dragging = true;
        dragX = ControlNormal(239) * 2.f - 1.f;
        dragY = ControlNormal(240) * 2.f - 1.f;
        invoke<Void>(0x8DB8CFFD58B62552, 4);
    }
    if (Released(24) && dragging) {
        dragging = false;
        dragX = dragY = 0.f;
        invoke<Void>(0x8DB8CFFD58B62552, 0);
    }
    if (dragging) {
        invoke<Void>(0xAAE7CE1D63167423); // cursor this frame
        const float x = ControlNormal(239) * 2.f - 1.f;
        float y = ControlNormal(240) * 2.f - 1.f;
        if (!firstPerson) {
            Orbit(x - dragX, y - dragY, 15.f, 15.f);
        } else {
            y = -y;
            Look(x - dragX, y - dragY, 20.f);
        }
        dragX = x;
        dragY = y;
    }
    if (!UsingKeyboard()) {
        const float x = ControlNormal(1), y = ControlNormal(2);
        if (!firstPerson) Orbit(x, y, 0.6f, 0.5f);
        else Look(-x, y, 4.f);
    }
}
} // namespace camera

// ================= STAGE 2: menu system (replaces NativeUI) =================
struct Menu;
struct Item {
    std::string text, rightLabel, description;
    bool carBadge = false;
    Menu* child = nullptr;
    std::function<void()> activated;
};
struct Menu {
    std::string subtitle;
    std::vector<Item> items;
    int sel = 0, scroll = 0;
    bool restoreHooked = false;
    Menu* parent = nullptr;
    std::vector<std::function<void(int)>> onIndexChange, onSelect;
    std::vector<std::function<void()>> onClose;
    std::function<void(Menu&)> onForward;
    int Add(const std::string& text) {
        items.push_back(Item{});
        items.back().text = text;
        return (int)items.size() - 1;
    }
    void Bind(int item, Menu* child) { items[item].child = child; child->parent = this; }
};
std::vector<std::unique_ptr<Menu>> menuPool;
Menu* currentMenu = nullptr;

Menu* NewMenu(const std::string& subtitle) {
    menuPool.push_back(std::make_unique<Menu>());
    menuPool.back()->subtitle = subtitle;
    return menuPool.back().get();
}
bool AnyMenuVisible() { return currentMenu != nullptr; }

// Layout in 1080p pixels, same proportions as NativeUI.
constexpr float MENU_W = 431.f, BANNER_H = 107.f, SUB_H = 37.f, ROW_H = 38.f;
constexpr int MAX_ROWS = 9;
float ScreenW() { return 1080.f * invoke<float>(0xF1307EF624A80D87, FALSE); }
float SafeOffset() { return (1.f - invoke<float>(0xBAF107B6BB2C97F0)) * 0.5f; }
float MenuLeft() { return SafeOffset() * ScreenW(); }
float MenuTop() { return SafeOffset() * 1080.f; }

void Rect(float x, float y, float w, float h, int r, int g, int b, int a) {
    const float sw = ScreenW();
    invoke<Void>(0x3A618A217E5154F0, (x + w * .5f) / sw, (y + h * .5f) / 1080.f, w / sw, h / 1080.f,
                 r, g, b, a, FALSE);
}
void Sprite(const char* dict, const char* name, float x, float y, float w, float h) {
    if (!invoke<BOOL>(0x0145F696AAAAD2E4, dict)) { invoke<Void>(0xDFA2EF8E04127DD5, dict, FALSE); return; }
    const float sw = ScreenW();
    invoke<Void>(0xE7FFAE5EBF23D890, dict, name, (x + w * .5f) / sw, (y + h * .5f) / 1080.f,
                 w / sw, h / 1080.f, 0.f, 255, 255, 255, 255, FALSE);
}
void Text(const char* text, float x, float y, float scale, bool black, bool rightAlign = false) {
    const float sw = ScreenW();
    const int c = black ? 0 : 255;
    invoke<Void>(0x66E0276CC5F6B9DA, 0);
    invoke<Void>(0x07C837F9A01C34C9, 0.0f, scale);
    invoke<Void>(0xBE6B23FFA53FB442, c, c, c, 255);
    if (rightAlign) {
        invoke<Void>(0x6B3C4650BC8BEE47, TRUE);
        invoke<Void>(0x63145D9C883A1A70, 0.0f, x / sw);
    }
    invoke<Void>(0x25FBB336DF1804CB, "STRING");
    invoke<Void>(0x6C188BE134E074AA, text);
    invoke<Void>(0xCD015E5BB0D96A57, rightAlign ? 0.f : x / sw, y / 1080.f);
}
void Sound(const char* name) {
    invoke<Void>(0x67C540AA08E4A6F5, -1, name, "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
}
bool MouseInMenu() {
    if (!currentMenu || !UsingKeyboard()) return false;
    const float mx = ControlNormal(239) * ScreenW(), my = ControlNormal(240) * 1080.f;
    return mx >= MenuLeft() && mx <= MenuLeft() + MENU_W &&
           my >= MenuTop() && my <= MenuTop() + 560.f;
}
void DrawMenu(Menu& m) {
    const float x = MenuLeft(), y = MenuTop();
    Sprite("shopui_title_supermod", "shopui_title_supermod", x, y, MENU_W, BANNER_H);
    Rect(x, y + BANNER_H, MENU_W, SUB_H, 0, 0, 0, 255);
    Text(m.subtitle.c_str(), x + 8, y + BANNER_H + 4, 0.35f, false);
    const int n = (int)m.items.size();
    if (n == 0) return;
    if (m.sel < m.scroll) m.scroll = m.sel;
    if (m.sel >= m.scroll + MAX_ROWS) m.scroll = m.sel - MAX_ROWS + 1;
    char count[24];
    std::snprintf(count, sizeof(count), "%d / %d", m.sel + 1, n);
    Text(count, x + MENU_W - 8, y + BANNER_H + 4, 0.35f, false, true);
    for (int row = 0; row < MAX_ROWS && m.scroll + row < n; ++row) {
        const int i = m.scroll + row;
        const Item& it = m.items[i];
        const bool on = i == m.sel;
        const float ry = y + BANNER_H + SUB_H + row * ROW_H;
        if (on) Rect(x, ry, MENU_W, ROW_H, 255, 255, 255, 255);
        else Rect(x, ry, MENU_W, ROW_H, 0, 0, 0, 160);
        Text(it.text.c_str(), x + 8, ry + 5, 0.33f, on);
        if (!it.rightLabel.empty()) Text(it.rightLabel.c_str(), x + MENU_W - 8, ry + 5, 0.33f, on, true);
        if (it.carBadge)
            Sprite("commonmenu", on ? "shop_garage_icon_b" : "shop_garage_icon_a",
                   x + MENU_W - 44, ry - 1, 40, 40);
    }
    if (m.sel < n && !m.items[m.sel].description.empty()) {
        const float dy = y + BANNER_H + SUB_H + (n < MAX_ROWS ? n : MAX_ROWS) * ROW_H + 4;
        Rect(x, dy, MENU_W, ROW_H, 0, 0, 0, 200);
        Text(m.items[m.sel].description.c_str(), x + 8, dy + 5, 0.3f, false);
    }
}
void SelectItem(Menu& m) {
    if (m.items.empty()) return;
    const int i = m.sel;
    Sound("SELECT");
    for (auto& f : m.onSelect) f(i);
    const std::function<void()> activated = m.items[i].activated;
    if (activated) activated();
    if (Menu* child = m.items[i].child) {
        currentMenu = child;
        if (m.onForward) m.onForward(*child);
    }
}
void GoBack(Menu& m) {
    Sound("BACK");
    currentMenu = m.parent;
    for (size_t i = 0; i < m.onClose.size(); ++i) m.onClose[i]();
}
void Move(Menu& m, int step) {
    const int n = (int)m.items.size();
    if (n == 0) return;
    m.sel = (m.sel + step + n) % n;
    Sound("NAV_UP_DOWN");
    for (auto& f : m.onIndexChange) f(m.sel);
}
bool Repeat(int control, ULONGLONG& next) {
    const ULONGLONG now = GetTickCount64();
    if (Pressed(control)) { next = now + 400; return true; }
    const bool held = invoke<BOOL>(0xF3A21BCD95725A4A, 0, control) ||
                      invoke<BOOL>(0xE2587F8CBBD87B1D, 0, control);
    if (held && now >= next) { next = now + 110; return true; }
    return false;
}
void ProcessMenu() {
    Menu* m = currentMenu;
    if (!m) return;
    static ULONGLONG upNext = 0, downNext = 0;
    for (int c : { 0, 19, 27, 37, 80 }) Disable(c); // camera, character wheel, phone, weapon wheel
    DrawMenu(*m);
    if (UsingKeyboard()) invoke<Void>(0xAAE7CE1D63167423);

    if (Repeat(172, upNext)) { Move(*m, -1); return; }
    if (Repeat(173, downNext)) { Move(*m, 1); return; }
    if (Pressed(177)) { GoBack(*m); return; }
    // A mouse click only counts on a row, so camera dragging never selects anything.
    if (UsingKeyboard() && Pressed(237)) {
        const float rel = ControlNormal(240) * 1080.f - (MenuTop() + BANNER_H + SUB_H);
        const int i = m->scroll + (int)(rel / ROW_H);
        if (!MouseInMenu() || rel < 0.f || rel >= MAX_ROWS * ROW_H || i >= (int)m->items.size()) return;
        if (i == m->sel) SelectItem(*m);
        else Move(*m, i - m->sel);
        return;
    }
    if (Pressed(201)) SelectItem(*m);
}

// ================= STAGE 2: main menu (MainMenu.cs) =================
struct ModInfo { int id; const char* name; CamPos cam; std::vector<int> doors; };
const std::vector<ModInfo> MOD_INFO = {
    {16,"Armor",CamPos::Car,{}}, {12,"Brakes",CamPos::Car,{}},
    {1,"Front Bumper",CamPos::FrontBumper,{}}, {2,"Rear Bumper",CamPos::RearBumper,{}},
    {4,"Exhaust",CamPos::RearBumper,{}}, {8,"Fender",CamPos::Car,{}}, {9,"Right Fender",CamPos::Car,{}},
    {3,"Skirts",CamPos::Car,{}}, {5,"Rollcage",CamPos::Car,{}}, {6,"Grille",CamPos::FrontBumper,{}},
    {7,"Hood",CamPos::Engine,{}}, {10,"Roof",CamPos::Car,{}}, {0,"Spoilers",CamPos::Trunk,{}},
    {14,"Horns",CamPos::Car,{}}, {11,"EMS Engine Upgrade",CamPos::Engine,{}},
    {13,"Transmission",CamPos::Car,{}}, {17,"Suspension",CamPos::Car,{}},
    {25,"Number Plate Holder",CamPos::BackPlate,{}}, {26,"Vanity Plates",CamPos::FrontPlate,{}},
    {27,"Trim Design",CamPos::Car,{}}, {28,"Ornaments",CamPos::Car,{}}, {29,"Dashboard",CamPos::Car,{}},
    {30,"Dial",CamPos::Car,{}}, {31,"Door Speakers",CamPos::Car,{0,1}},
    {32,"Leather Seats",CamPos::Car,{}}, {33,"Steering Wheels",CamPos::Car,{}},
    {34,"Column Shifter Levers",CamPos::Car,{}}, {35,"Plaques",CamPos::Plaque,{}},
    {36,"ICE",CamPos::Car,{}}, {37,"Speakers",CamPos::Trunk,{5}}, {38,"Hydraulics",CamPos::Trunk,{5}},
    {39,"Engine Block",CamPos::Engine,{}}, {40,"Air Filters",CamPos::Engine,{}},
    {41,"Struts",CamPos::Engine,{}}, {42,"Arch Covers",CamPos::Car,{}}, {43,"Aerials",CamPos::Car,{}},
    {44,"Trim",CamPos::Car,{}}, {45,"Tank",CamPos::Tank,{}}, {46,"Window Decorations",CamPos::Car,{}},
    {48,"Livery",CamPos::Car,{}},
};
int setMods[100];

std::string Upper(std::string s) {
    for (char& c : s) if (c >= 'a' && c <= 'z') c -= 32;
    return s;
}
bool InvalidText(const char* t) {
    if (!t) return true;
    while (*t == ' ' || *t == '\t') ++t;
    if (!*t) return true;
    std::string s = Upper(t);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s == "NULL";
}
std::string ModOptionLabel(Vehicle v, int mod, int option) {
    static const std::vector<const char*> ems = { "EMS Upgrade, Level 1", "EMS Upgrade, Level 2",
        "EMS Upgrade, Level 3", "EMS Upgrade, Level 4", "EMS Upgrade, Level 5" };
    static const std::vector<const char*> brakes = { "Street Brakes", "Sport Brakes", "Race Brakes" };
    static const std::vector<const char*> gearbox = { "Street Transmission", "Sports Transmission",
        "Race Transmission", "Monster Transmission" };
    static const std::vector<const char*> susp = { "Lowered Suspension", "Street Suspension",
        "Sport Suspension", "Competition Suspension" };
    static const std::vector<const char*> armor = { "Armor Upgrade 20%", "Armor Upgrade 40%",
        "Armor Upgrade 60%", "Armor Upgrade 80%", "Armor Upgrade 100%" };
    static const std::vector<const char*> horns = {
        "Truck","Cop","Clown","Musical 1","Musical 2","Musical 3","Musical 4","Musical 5","Sad Horn","Classical 1",
        "Classical 2","Classical 3","Classical 4","Classical 5","Classical 6","Classical 7","Do","Re","Mi","Fa",
        "Sol","La","Si","Do (High)","Jazz 1","Jazz 2","Jazz 3","Jazz Loop","Star Spangled Banner 1","Star Spangled Banner 2",
        "Star Spangled Banner 3","Star Spangled Banner 4","Classical Horn Loop 1","Classical Horn Loop 2","Classical Horn Loop 3","Classical Horn 8","Classical Horn 9","Classical Horn 10","Funeral (Loop)","Funeral",
        "Spooky (Loop)","Spooky","San Andreas (Loop)","San Andreas","Libery City (Loop)","Libery City","Christmas 1 (Loop)","Christmas 1","Christmas 2 (Loop)","Christmas 2",
        "Christmas 3 (Loop)","Christmas 3","Unknown","Unknown","Unknown","Unknown","Unknown","Unknown","Unknown","Unknown",
        "Unknown","Unknown" };
    const std::vector<const char*>* special = nullptr;
    switch (mod) {
        case 11: special = &ems; break;
        case 12: special = &brakes; break;
        case 13: special = &gearbox; break;
        case 14: special = &horns; break;
        case 16: special = &armor; break;
        case 17: special = &susp; break;
    }
    if (special && option < (int)special->size()) return (*special)[option];
    const char* key = invoke<const char*>(0x8935624F8C5592CC, v, mod, option);
    if (!InvalidText(key)) {
        const std::string copy = key;
        const char* label = invoke<const char*>(0x7B5280EBA9840C72, copy.c_str());
        return InvalidText(label) ? copy : std::string(label);
    }
    return "Option " + std::to_string(option + 1);
}
std::string MenuLabel(Vehicle v, int mod) {
    for (const auto& m : MOD_INFO) if (m.id == mod) return m.name;
    const char* key = invoke<const char*>(0x51F0FEB9F6AE98C0, v, mod);
    if (!InvalidText(key)) {
        const char* label = invoke<const char*>(0x7B5280EBA9840C72, key);
        if (!InvalidText(label)) return label;
    }
    switch (mod) {
        case 15: return "Suspension";
        case 18: return "Turbo";
        case 19: return "Tire Smoke";
        case 20: return "Xenon Lights";
        case 23: return "Front Wheels";
        case 24: return "Back Wheels";
        case 49: return "Special";
        default: return "Upgrade Slot " + std::to_string(mod);
    }
}
void ModKit(Vehicle v) { invoke<Void>(0x1F2AA07F00B3217A, v, 0); }
void ApplyMod(Vehicle v, int mod, int value) {
    if (value < 0) { invoke<Void>(0x92D619E420858204, v, mod); return; }
    ModKit(v);
    invoke<Void>(0x6AF0636DDEDCB6DD, v, mod, value, FALSE);
}
void SoundHorn(Vehicle v, int ms) {
    invoke<Void>(0x9C8C6504B5B63D2C, v, ms, Joaat("HELDDOWN"), FALSE);
}

// Used by the main menu and by the category submenus. Returns nullptr if the car has no such part.
Menu* TryCreateModListMenu(Vehicle v, int mod) {
    ModKit(v);
    const int n = invoke<int>(0xE38E9162A2500646, v, mod);
    if (n == 0) return nullptr;
    Menu* menu = NewMenu(Upper(MenuLabel(v, mod)));
    menu->Add("None");
    for (int i = 0; i < n; ++i) {
        const std::string label = ModOptionLabel(v, mod, i);
        if (FILE* log = std::fopen("lowrider_benny.txt", "a")) {
            std::fprintf(log, "%d:%d->%s\n", mod, i, label.c_str());
            std::fclose(log);
        }
        menu->Add(label);
    }
    const int fitted = invoke<int>(0x772960298DA26FDB, v, mod);
    if (fitted + 1 >= 0 && fitted + 1 < (int)menu->items.size()) menu->items[fitted + 1].carBadge = true;
    setMods[mod] = fitted;
    menu->onIndexChange.push_back([v, mod](int index) {
        ApplyMod(v, mod, index - 1);
        if (mod == 14) SoundHorn(v, 250);
    });
    menu->onSelect.push_back([v, mod, menu](int index) {
        setMods[mod] = index - 1;
        ApplyMod(v, mod, index - 1);
        for (Item& it : menu->items) it.carBadge = false;
        menu->items[index].carBadge = true;
        if (mod == 14) SoundHorn(v, 300);
    });
    menu->onClose.push_back([v, mod] { ApplyMod(v, mod, setMods[mod]); });
    return menu;
}

void SetDoors(Vehicle v, const std::vector<int>& doors, bool open) {
    for (int d : doors) {
        if (open) invoke<Void>(0x7C65DAC73C35C862, v, d, FALSE, FALSE);
        else invoke<Void>(0x93D9BD300D7789E5, v, d, FALSE);
    }
}
// Opens doors and moves the camera when a part list is opened from the main menu.
void HandleMainMenuChange(Vehicle v, Menu& child) {
    if (!Exists(v)) return;
    for (const auto& info : MOD_INFO) {
        if (Upper(info.name) != child.subtitle) continue;
        SetDoors(v, info.doors, true);
        camera::SetPosition(info.cam);
        if (!child.restoreHooked) {
            child.restoreHooked = true;
            const ModInfo* p = &info;
            child.onClose.push_back([v, p] {
                if (!Exists(v)) return;
                SetDoors(v, p->doors, false);
                camera::SetPosition(CamPos::Car);
            });
        }
        return;
    }
}

// ================= STAGE 3: category menus =================
// Paint names generated from ColorNames.cs
const std::vector<const char*> PAINT0 = {"Metallic Black","Metallic Black 2","Metallic Graphite Black","Metallic Anthracite Gray","Metallic Black Steel","Metallic Dark Silver","Metallic Silver","Metallic Blue Silver","Metallic Steel Gray","Metallic Shadow Silver","Metallic Stone Silver","Metallic Midnight Silver","Metallic Gun Metal","Metallic Red","Metallic Torino Red","Metallic Formula Red","Metallic Lava Red","Metallic Blaze Red","Metallic Graceful Red","Metallic Garnet Red","Metallic Desert Red","Metallic Cabernet Red","Metallic Black Red","Metallic Candy Red","Hot Pink","Metallic Vermillion Pink","Salmonpink","Metallic Sunrise Orange","Metallic Orange","Orange","Metallic Classic Gold","Metallic Bronze","Metallic Taxi Yellow","Metallic Race Yellow","Metallic Yellow Bird","Metallic Dark Green","Metallic Racing Green","Metallic Sea Green","Metallic Olive Green","Metallic Green","Metallic Gasoline Blue Green","Metallic Lime","Mettalic Black Blue","Metallic Midnight Blue","Metallic Dark Blue","Metallic Saxony Blue","Metallic Blue","Metallic Mariner Blue","Metallic Harbor Blue","Metallic Diamond Blue","Metallic Surf Blue","Metallic Nautical Blue","Metallic Ultra Blue","Metallic Bright Blue","Metallic Bright Mariner Blue","Metallic Choco Brown","Metallic Biston Brown","Metallic Dark Ivory","Metallic Pueblo Beige","Metallic Golden Brown","Metallic Dark Beechwood","Metallic Choco Orange","Metallic Light Brown","Metallic Moss Brown","Metallic Beechwood","Metallic Straw Beige","Metallic Beach Sand","Metallic sun Bleeched Sand","Metallic Purple Blue","Metallic Spinnaker Blue","Metaillic VDark Blue","Metallic Purple","Metallic Cream","Metallic White","Metallic Frost White"};
const std::vector<const char*> PAINT1 = {"Metallic Black","Metallic Black 2","Metallic Graphite Black","Metallic Anthracite Gray","Metallic Black Steel","Metallic Dark Silver","Metallic Silver","Metallic Blue Silver","Metallic Steel Gray","Metallic Shadow Silver","Metallic Stone Silver","Metallic Midnight Silver","Metallic Gun Metal","Metallic Red","Metallic Torino Red","Metallic Formula Red","Metallic Lava Red","Metallic Blaze Red","Metallic Graceful Red","Metallic Garnet Red","Metallic Desert Red","Metallic Cabernet Red","Metallic Black Red","Metallic Candy Red","Hot Pink","Metallic Vermillion Pink","Salmonpink","Metallic Sunrise Orange","Metallic Orange","Orange","Metallic Straw Beige","Metallic Bronze","Metallic Taxi Yellow","Metallic Race Yellow","Metallic Yellow Bird","Metallic Dark Green","Metallic Racing Green","Metallic Sea Green","Metallic Olive Green","Metallic Green","Metallic Gasoline Blue Green","Metallic Lime","Mettalic Black Blue","Metallic Midnight Blue","Metallic Dark Blue","Metallic Saxony Blue","Metallic Blue","Metallic Mariner Blue","Metallic Harbor Blue","Metallic Diamond Blue","Metallic Surf Blue","Metallic Nautical Blue","Metallic Ultra Blue","Metallic Bright Blue","Metallic Bright Mariner Blue","Metallic Choco Brown","Metallic Biston Brown","Metallic Dark Ivory","Metallic Pueblo Beige","Metallic Golden Brown","Metallic Dark Beechwood","Metallic Choco Orange","Metallic Light Brown","Metallic Moss Brown","Metallic Beechwood","Metallic Straw Beige","Metallic Beach Sand","Metallic sun Bleeched Sand","Metallic Purple Blue","Metallic Spinnaker Blue","Metallic Black Purple","Metallic Purple","Metallic Cream","Metallic White","Metallic Frost White"};
const std::vector<const char*> PAINT2 = {"Metallic Black","Metallic Graphite Black","Metallic Anthracite Gray","Metallic Black Steel","Metallic Dark Silver","Metallic Silver","Metallic Blue Silver","Metallic Steel Gray","Metallic Shadow Silver","Metallic Stone Silver","Metallic Midnight Silver","Metallic Gun Metal","Metallic Red","Metallic Torino Red","Metallic Formula Red","Metallic Lava Red","Metallic Blaze Red","Metallic Graceful Red","Metallic Garnet Red","Metallic Desert Red","Metallic Cabernet Red","Metallic Black Red","Metallic Candy Red","Hot Pink","Metallic Vermillion Pink","Salmonpink","Metallic Sunrise Orange","Metallic Orange","Orange","Metallic Classic Gold","Metallic Bronze","Metallic Taxi Yellow","Metallic Race Yellow","Metallic Yellow Bird","Metallic Dark Green","Metallic Racing Green","Metallic Sea Green","Metallic Olive Green","Metallic Green","Metallic Gasoline Blue Green","Metallic Lime","Mettalic Black Blue","Metallic Midnight Blue","Metallic Dark Blue","Metallic Saxony Blue","Metallic Blue","Metallic Mariner Blue","Metallic Harbor Blue","Metallic Diamond Blue","Metallic Surf Blue","Metallic Nautical Blue","Metallic Ultra Blue","Metallic Bright Blue","Metallic Bright Mariner Blue","Metallic Choco Brown","Metallic Biston Brown","Metallic Dark Ivory","Metallic Pueblo Beige","Metallic Golden Brown","Metallic Dark Beechwood","Metallic Choco Orange","Metallic Light Brown","Metallic Moss Brown","Metallic Beechwood","Metallic Straw Beige","Metallic Beach Sand","Metallic sun Bleeched Sand","Metallic Purple Blue","Metallic Spinnaker Blue","Metallic Black Purple","Metallic Purple","Metallic Cream","Metallic White","Metallic Frost White"};
const std::vector<const char*> PAINT3 = {"Matte Black","Matte Gray","Matte Light Gray","Matte White","Matte Blue","Matte Dark Blue","Matte Midnight Blue","Matte Dark Purple","Matte Purple","Matte Red","Matte Dark Red","Matte Orange","Matte Yellow","Matte Lime Green","Matte Green","Matte Forest Green","Matte Foliage Green","Matte Olive Drab","Matte Desert Brown","Matte Desert tan"};
const std::vector<const char*> PAINT4 = {"Brushed Steel","Brushed Black Steel","Brushed Aluminium","Pure Gold","Brushed Gold"};
const std::vector<const char*> PAINT5 = {"Chrome"};
const std::vector<const char*>* const PAINTS[6] = {&PAINT0,&PAINT1,&PAINT2,&PAINT3,&PAINT4,&PAINT5};
struct SimpleColor { int id; const char* name; };
const std::vector<SimpleColor> SIMPLE_COLORS = {{3,"Dark Silver"},{0,"Black"},{1,"Graphite Black"},{11,"Anthracite Gray"},{2,"Black Steel"},{4,"Silver"},{5,"Blue Silver"},{6,"Steel Gray"},{7,"Shadow Silver"},{8,"Stone Silver"},{9,"Midnight Silver"},{10,"Gun Metal"},{27,"Red"},{28,"Torino Red"},{29,"Formula Red"},{150,"Lava Red"},{30,"Blaze Red"},{31,"Graceful Red"},{32,"Garnet Red"},{33,"Desert Red"},{34,"Cabernet Red"},{143,"Black Red"},{35,"Candy Red"},{135,"Hot Pink"},{137,"Vermillion Pink"},{136,"Salmonpink"},{36,"Sunrise Orange"},{38,"Orange"},{138,"Orange"},{37,"Classic Gold"},{90,"Bronze"},{88,"Taxi Yellow"},{89,"Race Yellow"},{91,"Yellow Bird"},{49,"Dark Green"},{50,"Racing Green"},{51,"Sea Green"},{52,"Olive Green"},{53,"Green"},{54,"Gasoline Blue Green"},{92,"Lime"},{141,"Mettalic Black Blue"},{61,"Midnight Blue"},{62,"Dark Blue"},{63,"Saxony Blue"},{64,"Blue"},{65,"Mariner Blue"},{66,"Harbor Blue"},{67,"Diamond Blue"},{68,"Surf Blue"},{69,"Nautical Blue"},{73,"Ultra Blue"},{70,"Bright Blue"},{74,"Bright Mariner Blue"},{96,"Choco Brown"},{101,"Biston Brown"},{95,"Dark Ivory"},{94,"Pueblo Beige"},{97,"Golden Brown"},{103,"Dark Beechwood"},{104,"Choco Orange"},{98,"Light Brown"},{100,"Moss Brown"},{102,"Beechwood"},{99,"Straw Beige"},{105,"Beach Sand"},{106,"sun Bleeched Sand"},{71,"Purple Blue"},{72,"Spinnaker Blue"},{146,"Metaillic VDark Blue"},{145,"Purple"},{107,"Cream"},{111,"White"},{112,"Frost White"}};

struct NamedRgb { const char* name; unsigned rgb; };
// .NET KnownColor AntiqueWhite..Yellow, the range both colour menus listed.
const std::vector<NamedRgb> RGB_COLORS = {
{"AntiqueWhite",0xFAEBD7},{"Aqua",0x00FFFF},{"Aquamarine",0x7FFFD4},{"Azure",0xF0FFFF},{"Beige",0xF5F5DC},{"Bisque",0xFFE4C4},
{"Black",0x000000},{"BlanchedAlmond",0xFFEBCD},{"Blue",0x0000FF},{"BlueViolet",0x8A2BE2},{"Brown",0xA52A2A},{"BurlyWood",0xDEB887},
{"CadetBlue",0x5F9EA0},{"Chartreuse",0x7FFF00},{"Chocolate",0xD2691E},{"Coral",0xFF7F50},{"CornflowerBlue",0x6495ED},{"Cornsilk",0xFFF8DC},
{"Crimson",0xDC143C},{"Cyan",0x00FFFF},{"DarkBlue",0x00008B},{"DarkCyan",0x008B8B},{"DarkGoldenrod",0xB8860B},{"DarkGray",0xA9A9A9},
{"DarkGreen",0x006400},{"DarkKhaki",0xBDB76B},{"DarkMagenta",0x8B008B},{"DarkOliveGreen",0x556B2F},{"DarkOrange",0xFF8C00},{"DarkOrchid",0x9932CC},
{"DarkRed",0x8B0000},{"DarkSalmon",0xE9967A},{"DarkSeaGreen",0x8FBC8B},{"DarkSlateBlue",0x483D8B},{"DarkSlateGray",0x2F4F4F},{"DarkTurquoise",0x00CED1},
{"DarkViolet",0x9400D3},{"DeepPink",0xFF1493},{"DeepSkyBlue",0x00BFFF},{"DimGray",0x696969},{"DodgerBlue",0x1E90FF},{"Firebrick",0xB22222},
{"FloralWhite",0xFFFAF0},{"ForestGreen",0x228B22},{"Fuchsia",0xFF00FF},{"Gainsboro",0xDCDCDC},{"GhostWhite",0xF8F8FF},{"Gold",0xFFD700},
{"Goldenrod",0xDAA520},{"Gray",0x808080},{"Green",0x008000},{"GreenYellow",0xADFF2F},{"Honeydew",0xF0FFF0},{"HotPink",0xFF69B4},
{"IndianRed",0xCD5C5C},{"Indigo",0x4B0082},{"Ivory",0xFFFFF0},{"Khaki",0xF0E68C},{"Lavender",0xE6E6FA},{"LavenderBlush",0xFFF0F5},
{"LawnGreen",0x7CFC00},{"LemonChiffon",0xFFFACD},{"LightBlue",0xADD8E6},{"LightCoral",0xF08080},{"LightCyan",0xE0FFFF},{"LightGoldenrodYellow",0xFAFAD2},
{"LightGray",0xD3D3D3},{"LightGreen",0x90EE90},{"LightPink",0xFFB6C1},{"LightSalmon",0xFFA07A},{"LightSeaGreen",0x20B2AA},{"LightSkyBlue",0x87CEFA},
{"LightSlateGray",0x778899},{"LightSteelBlue",0xB0C4DE},{"LightYellow",0xFFFFE0},{"Lime",0x00FF00},{"LimeGreen",0x32CD32},{"Linen",0xFAF0E6},
{"Magenta",0xFF00FF},{"Maroon",0x800000},{"MediumAquamarine",0x66CDAA},{"MediumBlue",0x0000CD},{"MediumOrchid",0xBA55D3},{"MediumPurple",0x9370DB},
{"MediumSeaGreen",0x3CB371},{"MediumSlateBlue",0x7B68EE},{"MediumSpringGreen",0x00FA9A},{"MediumTurquoise",0x48D1CC},{"MediumVioletRed",0xC71585},{"MidnightBlue",0x191970},
{"MintCream",0xF5FFFA},{"MistyRose",0xFFE4E1},{"Moccasin",0xFFE4B5},{"NavajoWhite",0xFFDEAD},{"Navy",0x000080},{"OldLace",0xFDF5E6},
{"Olive",0x808000},{"OliveDrab",0x6B8E23},{"Orange",0xFFA500},{"OrangeRed",0xFF4500},{"Orchid",0xDA70D6},{"PaleGoldenrod",0xEEE8AA},
{"PaleGreen",0x98FB98},{"PaleTurquoise",0xAFEEEE},{"PaleVioletRed",0xDB7093},{"PapayaWhip",0xFFEFD5},{"PeachPuff",0xFFDAB9},{"Peru",0xCD853F},
{"Pink",0xFFC0CB},{"Plum",0xDDA0DD},{"PowderBlue",0xB0E0E6},{"Purple",0x800080},{"Red",0xFF0000},{"RosyBrown",0xBC8F8F},
{"RoyalBlue",0x4169E1},{"SaddleBrown",0x8B4513},{"Salmon",0xFA8072},{"SandyBrown",0xF4A460},{"SeaGreen",0x2E8B57},{"SeaShell",0xFFF5EE},
{"Sienna",0xA0522D},{"Silver",0xC0C0C0},{"SkyBlue",0x87CEEB},{"SlateBlue",0x6A5ACD},{"SlateGray",0x708090},{"Snow",0xFFFAFA},
{"SpringGreen",0x00FF7F},{"SteelBlue",0x4682B4},{"Tan",0xD2B48C},{"Teal",0x008080},{"Thistle",0xD8BFD8},{"Tomato",0xFF6347},
{"Turquoise",0x40E0D0},{"Violet",0xEE82EE},{"Wheat",0xF5DEB3},{"White",0xFFFFFF},{"WhiteSmoke",0xF5F5F5},{"Yellow",0xFFFF00}
};
std::string Spaced(const char* s) {
    std::string out;
    for (int i = 0; s[i]; ++i) {
        if (i && s[i] >= 'A' && s[i] <= 'Z') out += ' ';
        out += s[i];
    }
    return out;
}

// ---------------- Shared helpers ----------------
void Mark(Menu& m, int index) {
    for (int i = 0; i < (int)m.items.size(); ++i) m.items[i].carBadge = i == index;
}
// Highlight previews, Select keeps, Back restores.
void Radio(Menu* m, std::function<void(int)> preview, std::function<void(int)> commit,
           std::function<void()> restore) {
    m->onIndexChange.push_back(preview);
    for (int i = 0; i < (int)m->items.size(); ++i)
        m->items[i].activated = [m, i, commit] { commit(i); Mark(*m, i); };
    m->onClose.push_back(restore);
}
void AddSub(Menu* parent, const std::string& label, Menu* sub, std::function<void()> onOpen = {}) {
    if (!sub || sub->items.empty()) return;
    const int i = parent->Add(label);
    parent->Bind(i, sub);
    parent->items[i].activated = onOpen;
}
void AddPart(Menu* parent, Vehicle v, int mod) {
    AddSub(parent, MenuLabel(v, mod), TryCreateModListMenu(v, mod));
}
void Toggle(Vehicle v, int mod, bool on) { invoke<Void>(0x2A1F4F37F95BAD08, v, mod, on ? TRUE : FALSE); }
bool IsToggleOn(Vehicle v, int mod) { return invoke<BOOL>(0x84B233A8C8FC8AE7, v, mod) != 0; }
void GetExtraColors(Vehicle v, int& pearl, int& wheel) { invoke<Void>(0x3BC4245933A166F7, v, &pearl, &wheel); }
void SetExtraColors(Vehicle v, int pearl, int wheel) { invoke<Void>(0x2036F561ADD12E33, v, pearl, wheel); }
void GetColours(Vehicle v, int& primary, int& secondary) { invoke<Void>(0xA19435F193E081AC, v, &primary, &secondary); }
void SetColours(Vehicle v, int primary, int secondary) { invoke<Void>(0x4F1D4BE3A7F24601, v, primary, secondary); }
void Notify(const char* text) {
    invoke<Void>(0x202709F4C58A0424, "STRING");
    invoke<Void>(0x6C188BE134E074AA, text);
    invoke<Void>(0x2ED7843F8F801023, FALSE, TRUE);
}

// ---------------- Upgrade (UpgradeMenu.cs) ----------------
DWORD CustomCounterpart(DWORD oldHash) {
    const bool extra = hasComplementaryMod;
    switch ((int)oldHash) {
        case -1150599089: return (DWORD)-2040426790;
        case 523724515: return 2006667053;
        case 525509695: return 1896491931;
        case -2119578145: return (DWORD)-1790546981;
        case 349605904: return (DWORD)-1361687965;
        case -682211828: return (DWORD)-1013450936;
        case 970598228: return Joaat("sultanrs");
        case -1041692462: return Joaat("banshee2");
        case -498054846: return Joaat(extra ? "virgo4" : "virgo2");
        case -310465116: return Joaat(extra ? "minivan3" : "minivan2");
        case 464687292: return Joaat(extra ? "tornado6" : "tornado5");
        case -1685021548: return Joaat(extra ? "sabregt3" : "sabregt2");
        case 729783779: case 833469436: return Joaat(extra ? "slamvan4" : "slamvan3");
        default: return 0;
    }
}
void ReplaceVehicle(DWORD model, bool donk) {
    FadeOut(800);
    Pause(800);
    Vehicle old = CurrentVehicle();
    if (!old) { FadeIn(800); return; }
    int primary = 0, secondary = 0, pearl = 0, wheel = 0;
    GetColours(old, primary, secondary);
    GetExtraColors(old, pearl, wheel);
    const V3 pos = Position(old);
    const float heading = Heading(old);

    // 10 s limit so a model that never streams in cannot freeze the script.
    const ULONGLONG start = GetTickCount64();
    while (!invoke<BOOL>(0x98A4EB5D89A0C952, model) && GetTickCount64() - start < 10000) {
        invoke<Void>(0x963D27A58DF860AC, model);
        Pause(0);
    }
    if (!invoke<BOOL>(0x98A4EB5D89A0C952, model)) { FadeIn(800); return; }

    const Ped ped = PlayerPed();
    invoke<Void>(0xD3DBCE61A490BE02, ped, old, 16); // warp out
    if (donk) invoke<Void>(0x428CA6DBD1094446, ped, TRUE);
    invoke<Void>(0xAD738C3085FE7E11, old, TRUE, TRUE);
    invoke<Void>(0xEA386986E786A54F, &old);

    Vehicle veh = invoke<Vehicle>(0xAF35D0D2583051B0, model, pos.x, pos.y, pos.z, heading, TRUE, FALSE);
    invoke<Void>(0x55E1D2758F34E437, veh);
    invoke<Void>(0x5FFBDEEC3E8E2009, veh);
    SetExtraColors(veh, pearl, wheel);
    SetColours(veh, primary, secondary);
    invoke<Void>(0x2B5F9D2AF1F1722D, veh, TRUE);
    invoke<Void>(0x79D3B596FE44EE8B, veh, 0.0f);
    ModKit(veh);
    Pause(800);
    if (donk) invoke<Void>(0xC20E50AA46D09CA8, ped, veh, 1000, -1, 3.0f, 0, 0);
    else invoke<Void>(0x9A7D091411C5F684, ped, veh, -1);
    invoke<Void>(0xE532F5D78798DAAB, model);
    currentMenu = nullptr;
    Pause(500);
    for (int i = 0, limit = donk ? 3000 : 1000;
         i < limit && !invoke<BOOL>(0xA3EE4A07279BB9DB, ped, veh, FALSE); ++i)
        Pause(0);
    if (donk) invoke<Void>(0x428CA6DBD1094446, ped, FALSE);
    invoke<Void>(0x629BFA74418D6239, &veh);
    menuDirty = true;
    FadeIn(800);
}
Menu* BuildUpgrade(Vehicle v) {
    const DWORD model = invoke<DWORD>(0x9F47B058362C84B5, v);
    const DWORD next = CustomCounterpart(model);
    if (next == 0) return nullptr;
    Menu* m = NewMenu("UPGRADE");
    int i = m->Add("Upgrade Vehicle");
    m->items[i].activated = [next] { ReplaceVehicle(next, false); };
    if ((int)model == -2119578145) {
        i = m->Add("Upgrade Vehicle to Donk");
        m->items[i].activated = [] {
            ReplaceVehicle(Joaat(hasComplementaryMod ? "faction4" : "faction3"), true);
        };
    }
    return m;
}

// ---------------- Repair, Bodywork, Engine ----------------
Menu* BuildRepair(Vehicle v) {
    if (!invoke<BOOL>(0xBCDC5017D3CE1E9E, v)) return nullptr;
    Menu* m = NewMenu("REPAIR");
    const int i = m->Add("Fix Vehicle");
    m->items[i].activated = [v] {
        invoke<Void>(0x115722B1B9C14C1C, v);
        currentMenu = nullptr;
        menuDirty = true;
    };
    return m;
}
Menu* BuildBodywork(Vehicle v) {
    Menu* m = NewMenu("BODYWORK");
    for (int mod : { 43, 44 }) AddPart(m, v, mod);
    return m;
}
Menu* BuildEngine(Vehicle v) {
    Menu* m = NewMenu("ENGINE");
    for (int mod : { 11, 39, 40, 41 }) AddPart(m, v, mod);
    m->onClose.push_back([v] {
        camera::SetPosition(CamPos::Car);
        SetDoors(v, { 4 }, false);
    });
    return m;
}

// ---------------- Interior (InteriorMenu.cs) ----------------
bool HasLowriderUpdate() {
    return static_cast<int>(getGameVersion()) > 11;
}
void SetTrimColor(Vehicle v, int color) {
    if (HasLowriderUpdate()) invoke<Void>(0xF40DD601A65F7F19, v, color);
    else Notify("Lowrider update not installed correctly.");
}
void SetDashColor(Vehicle v, int color) {
    ModKit(v);
    if (HasLowriderUpdate()) invoke<Void>(0x6089CDF6A57F326C, v, color);
    else Notify("Lowrider update not installed correctly.");
}
Menu* SimpleColorMenu(const char* title, int current, std::function<void(int)> apply) {
    Menu* m = NewMenu(title);
    auto chosen = std::make_shared<int>(current);
    for (const auto& c : SIMPLE_COLORS) {
        const int i = m->Add(c.name);
        m->items[i].carBadge = c.id == current;
    }
    Radio(m, [apply](int i) { apply(SIMPLE_COLORS[i].id); },
          [apply, chosen](int i) { *chosen = SIMPLE_COLORS[i].id; apply(*chosen); },
          [apply, chosen] { apply(*chosen); });
    return m;
}
Menu* BuildInterior(Vehicle v) {
    if (!IsCarLowrider(v)) return nullptr;
    int trim = 0, dash = 0;
    if (HasLowriderUpdate()) {
        invoke<Void>(0x7D1464D472D32136, v, &trim);
        invoke<Void>(0xB7635E80A5C31BFF, v, &dash);
    }
    Menu* m = NewMenu("INTERIOR");
    Menu* trimMenu = NewMenu("TRIM");
    if (Menu* design = TryCreateModListMenu(v, 27)) AddSub(trimMenu, "Design", design);
    AddSub(trimMenu, "Color", SimpleColorMenu("TRIM COLOR", trim, [v](int c) { SetTrimColor(v, c); }));
    AddSub(m, "Trim", trimMenu);
    for (int mod : { 28, 30, 33, 34, 36, 29 }) AddPart(m, v, mod);
    AddSub(m, "Light Color", SimpleColorMenu("LIGHT COLOR", dash, [v](int c) { SetDashColor(v, c); }));
    m->onClose.push_back([] { camera::SetPosition(CamPos::Car); });
    return m;
}

// ---------------- Roof, Plate, Tint ----------------
bool ExtraExists(Vehicle v, int i) { return invoke<BOOL>(0x1262D55792428154, v, i) != 0; }
bool ExtraOn(Vehicle v, int i) { return invoke<BOOL>(0xD2E6822DBFD6C8BD, v, i) != 0; }
void SetRoofState(Vehicle v, int state) {
    for (int i = 0; i < 10; ++i)
        if (ExtraExists(v, i) && ExtraOn(v, i)) invoke<Void>(0x7EE3A3C5E4A40CC9, v, i, TRUE);
    invoke<Void>(0x7EE3A3C5E4A40CC9, v, state, FALSE);
}
Menu* BuildRoof(Vehicle v) {
    static const char* names[5] = { "", "No Roof", "Stock Roof", "Custom Roof", "Color Roof" };
    int current = 0;
    for (int i = 0; i < 10; ++i)
        if (ExtraExists(v, i) && ExtraOn(v, i)) { current = i; break; }
    Menu* m = NewMenu("ROOF");
    std::vector<int> ids;
    for (int i = 0; i < 5; ++i) {
        if (!ExtraExists(v, i)) continue;
        const int item = m->Add(names[i]);
        m->items[item].carBadge = i == current;
        ids.push_back(i);
    }
    auto state = std::make_shared<int>(current);
    Radio(m, [v, ids](int i) { SetRoofState(v, ids[i]); },
          [v, ids, state](int i) { *state = ids[i]; SetRoofState(v, *state); },
          [v, state] { SetRoofState(v, *state); });
    return m;
}
void SetPlate(Vehicle v, int i) { invoke<Void>(0x9088EB5A43FFB0A1, v, i); }
Menu* BuildPlate(Vehicle v) {
    Menu* m = NewMenu("PLATE NUMBER");
    for (int mod : { 25, 26 }) AddPart(m, v, mod);
    auto state = std::make_shared<int>(invoke<int>(0xF11BC2DD9A3E7195, v));
    Menu* colors = NewMenu("PLATE COLOR");
    for (const char* n : { "Blue on White 1", "Yellow on Black", "Yellow on Blue",
                           "Blue on White 2", "Blue on White 3", "North Yankton" })
        colors->Add(n);
    if (*state >= 0 && *state < (int)colors->items.size()) colors->items[*state].carBadge = true;
    Radio(colors, [v](int i) { SetPlate(v, i); },
          [v, state](int i) { *state = i; SetPlate(v, i); },
          [v, state] { SetPlate(v, *state); camera::SetPosition(CamPos::Car); });
    AddSub(m, "Plate Color", colors);
    m->onForward = [v](Menu& child) {
        if (child.subtitle == "PLATE COLOR") camera::SetPosition(CamPos::BackPlate);
        else HandleMainMenuChange(v, child);
    };
    return m;
}
Menu* BuildTint(Vehicle v) {
    int tint = invoke<int>(0x0EE21293DAD47C95, v);
    if (tint == -1) tint = 4;
    Menu* m = NewMenu("WINDOW TINT");
    for (const char* n : { "Pure Black", "Dark Smoke", "Light Smoke", "Stock" }) m->Add(n);
    if (tint >= 1 && tint <= 4) m->items[tint - 1].carBadge = true;
    auto state = std::make_shared<int>(tint);
    auto set = [v](int t) { invoke<Void>(0x57C51E6BAD752696, v, t); };
    Radio(m, [set](int i) { set(i + 1); }, [set, state](int i) { *state = i + 1; set(*state); },
          [set, state] { set(*state); });
    return m;
}

// ---------------- Lights and Turbo (HeadlightsMenu.cs, TurboMenu.cs) ----------------
Menu* ToggleMenu(Vehicle v, const char* title, const char* off, const char* on, int mod,
                 std::shared_ptr<bool> state) {
    Menu* m = NewMenu(title);
    m->Add(off);
    m->Add(on);
    m->items[*state ? 1 : 0].carBadge = true;
    Radio(m, [v, mod](int i) { Toggle(v, mod, i == 1); },
          [v, mod, state](int i) { *state = i == 1; Toggle(v, mod, *state); },
          [v, mod, state] { Toggle(v, mod, *state); });
    return m;
}
struct Rgb { int r, g, b; };
Rgb Unpack(unsigned c) { return { (int)((c >> 16) & 255), (int)((c >> 8) & 255), (int)(c & 255) }; }
bool Same(Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

void SetXenon(Vehicle v, int color) { invoke<Void>(0xE41033B25D003A07, v, color); }
void SetNeonLayout(Vehicle v, int mask) {
    for (int i = 0; i < 4; ++i)
        invoke<Void>(0x2AA720E4287BF269, v, i, (mask & (1 << i)) ? TRUE : FALSE);
}
void SetNeonColor(Vehicle v, Rgb c) { invoke<Void>(0x8E0A582209A62695, v, c.r, c.g, c.b); }

Menu* BuildLights(Vehicle v) {
    Menu* m = NewMenu("LIGHTS");
    auto xenonOn = std::make_shared<bool>(IsToggleOn(v, 22));
    AddSub(m, "Headlights", ToggleMenu(v, "HEADLIGHTS", "Stock Lights", "Xenon Lights", 22, xenonOn));

    // Xenon colours arrived with Arena War (1.0.1604); calling them on older builds crashes the game.
    if (invoke<BOOL>(0xC0296A2EDF545E92, Joaat("cerberus"))) {
        static const struct { const char* name; int value; } xenon[] = {
            {"Default",255},{"White",0},{"Blue",1},{"Electric Blue",2},{"Mint Green",3},{"Lime Green",4},
            {"Yellow",5},{"Golden Shower",6},{"Orange",7},{"Red",8},{"Pony Pink",9},{"Hot Pink",10},
            {"Purple",11},{"Blacklight",12} };
        const int fitted = invoke<int>(0x3DFF319A831E0CDB, v);
        auto chosen = std::make_shared<int>(fitted);
        Menu* xm = NewMenu("XENON COLOR");
        for (const auto& x : xenon) {
            const int i = xm->Add(x.name);
            xm->items[i].carBadge = x.value == fitted;
        }
        Radio(xm, [v](int i) { Toggle(v, 22, true); SetXenon(v, xenon[i].value); },
              [v, chosen, xenonOn](int i) {
                  Toggle(v, 22, true);
                  *xenonOn = true;
                  *chosen = xenon[i].value;
                  SetXenon(v, *chosen);
              },
              [v, chosen] { SetXenon(v, *chosen); });
        AddSub(m, "Xenon Color", xm);
    }

    static const struct { const char* name; int mask; } layouts[] = {
        {"None",0},{"Front",4},{"Back",8},{"Sides",3},{"Front and Back",12},{"Front and Sides",7},
        {"Back and Sides",11},{"Front, Back and Sides",15} };
    int mask = 0;
    for (int i = 0; i < 4; ++i)
        if (invoke<BOOL>(0x8C4B92553E4766A5, v, i)) mask |= 1 << i;
    auto layout = std::make_shared<int>(mask);
    Menu* lm = NewMenu("NEON LAYOUT");
    for (const auto& l : layouts) {
        const int i = lm->Add(l.name);
        lm->items[i].carBadge = l.mask == mask;
    }
    Radio(lm, [v](int i) { SetNeonLayout(v, layouts[i].mask); },
          [v, layout](int i) { *layout = layouts[i].mask; SetNeonLayout(v, *layout); },
          [v, layout] { SetNeonLayout(v, *layout); });
    AddSub(m, "Neon Layout", lm);

    Rgb now{};
    invoke<Void>(0x7619EEE8C886757F, v, &now.r, &now.g, &now.b);
    auto neon = std::make_shared<Rgb>(now);
    Menu* cm = NewMenu("NEON COLOR");
    for (const auto& c : RGB_COLORS) {
        const int i = cm->Add(Spaced(c.name));
        cm->items[i].carBadge = Same(Unpack(c.rgb), now);
    }
    Radio(cm, [v](int i) { SetNeonColor(v, Unpack(RGB_COLORS[i].rgb)); },
          [v, neon](int i) { *neon = Unpack(RGB_COLORS[i].rgb); SetNeonColor(v, *neon); },
          [v, neon] { SetNeonColor(v, *neon); });
    AddSub(m, "Neon Color", cm);
    return m;
}
Menu* BuildTurbo(Vehicle v) {
    return ToggleMenu(v, "TURBO", "None", "Turbo Tuning", 18, std::make_shared<bool>(IsToggleOn(v, 18)));
}

// ---------------- Respray (ResprayMenu.cs) ----------------
struct Paint { int pType = 0, pColor = 0, sType = 0, sColor = 0, backPrimary = 0, backSecondary = 0; };

void ApplyPaint(Vehicle v, bool primary, int type, int color) {
    if (primary) {
        int pearl = 0, wheel = 0;
        GetExtraColors(v, pearl, wheel);
        invoke<Void>(0x43FEB945EE7F85B8, v, type, color, pearl);
    } else {
        invoke<Void>(0x816562BADFDEC83E, v, type, color);
    }
}
std::string PaintName(int type, int i) {
    std::string s = i < (int)PAINTS[type]->size() ? (*PAINTS[type])[i] : "Color " + std::to_string(i + 1);
    for (const char* word : { "Metallic ", "Matte " }) {
        size_t at;
        while ((at = s.find(word)) != std::string::npos) s.erase(at, std::string(word).size());
    }
    return s;
}
Menu* PaintMenu(Vehicle v, int type, bool primary, std::shared_ptr<Paint> paint) {
    Menu* m = NewMenu(primary ? "PRIMARY COLOR" : "SECONDARY COLOR");
    const int n = invoke<int>(0xA551BE18C11A476D, type, TRUE);
    for (int i = 0; i < n; ++i) {
        const int item = m->Add(PaintName(type, i));
        m->items[item].carBadge = primary ? (paint->pType == type && paint->pColor == i)
                                          : (paint->sType == type && paint->sColor == i);
        m->items[item].activated = [v, m, type, primary, paint, i] {
            if (primary) {
                paint->pType = type;
                paint->pColor = i;
                int pearl = 0, wheel = 0;
                GetExtraColors(v, pearl, wheel);
                if (type != 2) ApplyPaint(v, true, type, i);
                SetExtraColors(v, (type == 0 || type == 3) ? 0 : i, wheel);
            } else {
                paint->sType = type;
                paint->sColor = i;
                ApplyPaint(v, false, type, i);
            }
            Mark(*m, i);
        };
    }
    m->onIndexChange.push_back([v, type, primary](int i) { ApplyPaint(v, primary, type, i); });
    m->onClose.push_back([v, primary, paint] {
        const int type = primary ? paint->pType : paint->sType;
        const int color = primary ? paint->pColor : paint->sColor;
        if (type != 6) { ApplyPaint(v, primary, type, color); return; }
        int a = 0, b = 0;
        GetColours(v, a, b);
        SetColours(v, primary ? paint->backPrimary : a, primary ? b : paint->backSecondary);
    });
    return m;
}
Menu* BuildRespray(Vehicle v) {
    auto paint = std::make_shared<Paint>();
    int unused = 0;
    invoke<Void>(0xE8D65CA700C9A693, v, &paint->pType, &paint->pColor, &unused);
    invoke<Void>(0x81592BE4E3878728, v, &paint->sType, &paint->sColor);
    GetColours(v, paint->backPrimary, paint->backSecondary);
    static const char* types[6] = { "Classic", "Metallic", "Pearl", "Matte", "Metal", "Chrome" };
    Menu* m = NewMenu("COLOR");
    for (bool primary : { true, false }) {
        Menu* pick = NewMenu(primary ? "PRIMARY COLOR" : "SECONDARY COLOR");
        for (int t = 0; t < 6; ++t) {
            const int item = pick->Add(types[t]);
            pick->Bind(item, PaintMenu(v, t, primary, paint));
        }
        AddSub(m, primary ? "Primary Color" : "Secondary Color", pick);
    }
    return m;
}

// ---------------- Wheels (WheelMenu.cs) ----------------
struct WheelState {
    int type = 0, index = -1, tyre = 0, color = 0;
    bool custom = false, smokeOn = false;
    Rgb smoke{};
};
int WheelTypeOf(Vehicle v) { return invoke<int>(0xB3ED1BFB4BE636DC, v); }
int FrontWheel(Vehicle v) { return invoke<int>(0x772960298DA26FDB, v, 23); }
void SetWheelType(Vehicle v, int t) { invoke<Void>(0x487EB21CC7295BA1, v, t); }
void SetWheel(Vehicle v, int index, bool custom) {
    invoke<Void>(0x6AF0636DDEDCB6DD, v, 23, index, custom ? TRUE : FALSE);
}
bool Bennys(int type) { return type == 8 || type == 9; }

Menu* WheelListMenu(Vehicle v, int type, std::shared_ptr<WheelState> w) {
    Menu* m = NewMenu("WHEELS");
    ModKit(v);
    int n = invoke<int>(0xE38E9162A2500646, v, 23), first = 0;
    if (Bennys(type)) { first = 31 * w->tyre; n = first + 31; }
    for (int i = first; i < n; ++i) {
        const int item = m->Add(ModOptionLabel(v, 23, i));
        m->items[item].carBadge = w->type == type && w->index == i;
        m->items[item].activated = [v, m, w, type, i, item] {
            w->type = type;
            w->index = i;
            SetWheelType(v, type);
            SetWheel(v, i, false);
            Mark(*m, item);
        };
    }
    m->onIndexChange.push_back([v, w, type](int k) {
        SetWheelType(v, type);
        SetWheel(v, Bennys(type) ? k % 31 + 31 * w->tyre : k, w->custom);
    });
    m->onClose.push_back([v, w] {
        SetWheelType(v, w->type);
        SetWheel(v, w->index, w->custom);
    });
    return m;
}
Menu* BuildTyres(Vehicle v, Menu* typeMenu, std::shared_ptr<WheelState> w) {
    Menu* m = NewMenu("TYRES");
    for (const char* n : { "Stock", "Thin White", "White", "Fat White", "Red", "Blue", "Atomic" }) m->Add(n);
    Mark(*m, w->custom ? 2 : 0);
    if (Bennys(w->type) && w->index / 31 >= 0 && w->index / 31 < 7) Mark(*m, w->index / 31);
    for (int t = 0; t < (int)m->items.size(); ++t) {
        m->items[t].activated = [v, m, typeMenu, w, t] {
            w->custom = t > 0;
            w->tyre = t;
            const int type = WheelTypeOf(v), index = FrontWheel(v);
            Mark(*m, t);
            // Rebuild the two Benny's lists next frame for the new tyre.
            wheelAction = [v, typeMenu, w] {
                for (int b : { 8, 9 }) {
                    SetWheelType(v, b);
                    typeMenu->Bind(b, WheelListMenu(v, b, w));
                }
                SetWheelType(v, w->type);
            };
            wheelsDirty = true;
            if (Bennys(type)) {
                w->type = type;
                w->index = index % 31 + 31 * t;
                SetWheel(v, w->index, w->custom);
            }
        };
    }
    m->onIndexChange.push_back([v](int i) {
        const int index = FrontWheel(v);
        SetWheel(v, Bennys(WheelTypeOf(v)) ? index % 31 + 31 * i : index, i > 0);
    });
    m->onClose.push_back([v, w] {
        if (Bennys(WheelTypeOf(v))) SetWheel(v, w->index, w->custom);
    });
    return m;
}
void SetSmoke(Vehicle v, Rgb c) { invoke<Void>(0xB5BA80F839791C0F, v, c.r, c.g, c.b); }
Menu* BuildSmoke(Vehicle v, std::shared_ptr<WheelState> w) {
    Menu* m = NewMenu("TYRE SMOKE");
    m->Add("None");
    m->items[0].carBadge = !w->smokeOn;
    for (const auto& c : RGB_COLORS) {
        const int i = m->Add(Spaced(c.name));
        m->items[i].carBadge = Same(Unpack(c.rgb), w->smoke);
    }
    Radio(m, [v](int i) { if (i > 0) SetSmoke(v, Unpack(RGB_COLORS[i - 1].rgb)); },
          [v, w](int i) {
              w->smokeOn = i > 0;
              if (i > 0) w->smoke = Unpack(RGB_COLORS[i - 1].rgb);
              Toggle(v, 20, w->smokeOn);
              if (i > 0) SetSmoke(v, w->smoke);
          },
          [v, w] { SetSmoke(v, w->smoke); });
    return m;
}
Menu* BuildWheels(Vehicle v) {
    static const char* types[12] = { "Sport", "Muscle", "Lowrider", "SUV", "Offroad", "Tuner",
        "Bike Wheels", "High End", "Benny's Originals", "Benny's Bespoke", "Racing", "Street" };
    ModKit(v);
    auto w = std::make_shared<WheelState>();
    w->type = WheelTypeOf(v);
    w->index = FrontWheel(v);
    w->tyre = w->index / 31;
    w->custom = invoke<BOOL>(0xB3924ECD70E095DC, v, 23) != 0;
    int pearl = 0;
    GetExtraColors(v, pearl, w->color);

    Menu* m = NewMenu("WHEELS");
    Menu* typeMenu = NewMenu("WHEEL TYPES");
    for (int i = 0; i < 12; ++i) {
        const int item = typeMenu->Add(types[i]);
        SetWheelType(v, i);
        typeMenu->Bind(item, WheelListMenu(v, i, w));
    }
    SetWheelType(v, w->type);
    AddSub(m, "Wheel Type", typeMenu);
    AddSub(m, "Wheel Color", SimpleColorMenu("WHEEL COLORS", w->color, [v](int c) {
        int p = 0, old = 0;
        GetExtraColors(v, p, old);
        SetExtraColors(v, p, c);
    }));
    AddSub(m, "Tyres", BuildTyres(v, typeMenu, w));
    m->items.back().description = "Only available for Benny's Originals.";

    invoke<Void>(0xB635392A4938B3C3, v, &w->smoke.r, &w->smoke.g, &w->smoke.b);
    w->smokeOn = IsToggleOn(v, 20);
    AddSub(m, "Tyre Smoke", BuildSmoke(v, w));
    m->onClose.push_back([] { camera::SetPosition(CamPos::Car); });
    return m;
}

// ================= STAGE 4: saving (XML files, same names and layout as the C# mod) =================
std::string Slurp(const std::string& path) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return "";
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}
std::string LoadSave(const char* name) {
    std::string s = Slurp(std::string("scripts\\") + name);
    return s.empty() ? Slurp(std::string("scripts\\scripts\\") + name) : s;
}
void StoreSave(const char* name, const char* root, const std::string& body) {
    CreateDirectoryA("scripts", nullptr);
    const std::string path = std::string("scripts\\") + name, temp = path + ".tmp";
    {
        std::ofstream f(temp.c_str(), std::ios::binary | std::ios::trunc);
        f << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<" << root << ">\n<Vehicles>\n"
          << body << "</Vehicles>\n</" << root << ">\n";
        if (!f) return;
    }
    MoveFileExA(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
std::vector<std::string> Blocks(const std::string& s, const std::string& tag) {
    std::vector<std::string> out;
    const std::string open = "<" + tag + ">", close = "</" + tag + ">";
    size_t at = 0;
    while ((at = s.find(open, at)) != std::string::npos) {
        const size_t from = at + open.size(), to = s.find(close, from);
        if (to == std::string::npos) break;
        out.push_back(s.substr(from, to - from));
        at = to + close.size();
    }
    return out;
}
void ReplaceAll(std::string& s, const std::string& a, const std::string& b) {
    for (size_t at = 0; (at = s.find(a, at)) != std::string::npos; at += b.size()) s.replace(at, a.size(), b);
}
std::string Value(const std::string& s, const char* tag) {
    const std::vector<std::string> found = Blocks(s, tag);
    if (found.empty()) return "";
    std::string v = found[0];
    ReplaceAll(v, "&lt;", "<");
    ReplaceAll(v, "&gt;", ">");
    ReplaceAll(v, "&quot;", "\"");
    ReplaceAll(v, "&apos;", "'");
    ReplaceAll(v, "&amp;", "&");
    return v;
}
int Number(const std::string& s) { return s == "true" ? 1 : std::atoi(s.c_str()); }
std::string Element(const std::string& tag, std::string v) {
    ReplaceAll(v, "&", "&amp;");
    ReplaceAll(v, "<", "&lt;");
    ReplaceAll(v, ">", "&gt;");
    return "<" + tag + ">" + v + "</" + tag + ">\n";
}

// ---------------- Vehicle identity ----------------
std::string NormalizePlate(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : Upper(s.substr(a, b - a + 1));
}
std::string Plate(Vehicle v) {
    const char* p = invoke<const char*>(0x7CE1CCB9B293020E, v);
    return NormalizePlate(p ? p : "");
}
int PlateIndex(Vehicle v) { return invoke<int>(0xF11BC2DD9A3E7195, v); }
int ModelOf(Vehicle v) { return (int)invoke<DWORD>(0x9F47B058362C84B5, v); }
std::string KeyOf(int model, const std::string& plate, int index) {
    return std::to_string(model) + "|" + NormalizePlate(plate) + "|" + std::to_string(index);
}
std::string KeyOf(Vehicle v) { return KeyOf(ModelOf(v), Plate(v), PlateIndex(v)); }
std::vector<Vehicle> AllVehicles() {
    static int handles[1024];
    const int n = worldGetAllVehicles(handles, 1024);
    return std::vector<Vehicle>(handles, handles + (n > 0 ? n : 0));
}

// ================= STAGE 4: saved upgrades (Persistentcy.cs) =================
namespace persist {
struct Saved {
    std::string plate;
    std::map<std::string, int> n;
    std::map<std::string, std::vector<int>> a;
    bool operator==(const Saved& o) const { return plate == o.plate && n == o.n && a == o.a; }
};
const char* const FILE_NAME = "BennysMotorworks.persistency.xml";
const char* const NUMBERS[] = { "ModelHash", "PlateIndex", "NumberPlateType", "WindowTint", "WheelType",
    "PrimaryColor", "SecondaryColor", "PrimaryColorType", "PrimaryColorIndex", "SecondaryColorType",
    "SecondaryColorIndex", "PearlColor", "WheelColor", "TrimColor", "DashboardColor",
    "HasPrimaryCustomColor", "PrimaryCustomR", "PrimaryCustomG", "PrimaryCustomB",
    "HasSecondaryCustomColor", "SecondaryCustomR", "SecondaryCustomG", "SecondaryCustomB",
    "NeonR", "NeonG", "NeonB", "SmokeR", "SmokeG", "SmokeB" };
struct ArrayField { const char* name; const char* item; int size; int fill; };
const ArrayField ARRAYS[] = { { "Mods", "int", 50, -1 }, { "ModVariations", "boolean", 50, 0 },
    { "ToggleMods", "boolean", 6, 0 }, { "NeonEnabled", "boolean", 4, 0 }, { "EnabledExtras", "int", 0, 0 } };
const int TOGGLES[6] = { 17, 18, 19, 20, 21, 22 };

std::map<std::string, Saved> states;
std::map<int, std::string> applied;
int lastVehicle = 0;
std::string lastKey;
bool dirty = false;
ULONGLONG lastSave = 0, lastSweep = 0, lastCleanup = 0, lastFlush = 0;

void Load() {
    for (const auto& block : Blocks(LoadSave(FILE_NAME), "PersistentcyVehicleState")) {
        Saved s;
        s.plate = NormalizePlate(Value(block, "Plate"));
        for (const char* f : NUMBERS) s.n[f] = Number(Value(block, f));
        for (const auto& f : ARRAYS) {
            std::vector<int>& out = s.a[f.name];
            const auto outer = Blocks(block, f.name);
            if (!outer.empty())
                for (const auto& x : Blocks(outer[0], f.item)) out.push_back(Number(x));
            if (f.size) out.resize(f.size, f.fill);
        }
        states[KeyOf(s.n["ModelHash"], s.plate, s.n["PlateIndex"])] = s;
    }
}
void Flush() {
    if (!dirty || GetTickCount64() - lastFlush < 2500) return;
    std::string body;
    for (const auto& entry : states) {
        const Saved& s = entry.second;
        body += "<PersistentcyVehicleState>\n" + Element("Plate", s.plate);
        for (const char* f : NUMBERS) {
            const auto it = s.n.find(f);
            const int v = it == s.n.end() ? 0 : it->second;
            const bool flag = std::string(f).compare(0, 3, "Has") == 0;
            body += Element(f, flag ? (v ? "true" : "false") : std::to_string(v));
        }
        for (const auto& f : ARRAYS) {
            const auto it = s.a.find(f.name);
            if (it == s.a.end()) continue;
            body += std::string("<") + f.name + ">\n";
            for (int v : it->second)
                body += Element(f.item, f.item[0] == 'b' ? (v ? "true" : "false") : std::to_string(v));
            body += std::string("</") + f.name + ">\n";
        }
        body += "</PersistentcyVehicleState>\n";
    }
    StoreSave(FILE_NAME, "PersistentcyDatabase", body);
    dirty = false;
    lastFlush = GetTickCount64();
}
bool HasModKit(Vehicle v) { return invoke<int>(0x33F2E3FE70EAAE1D, v) > 0; }
Saved Capture(Vehicle v) {
    if (HasModKit(v)) ModKit(v);
    Saved s;
    s.plate = Plate(v);
    auto& n = s.n;
    n["ModelHash"] = ModelOf(v);
    n["PlateIndex"] = n["NumberPlateType"] = PlateIndex(v);
    n["WindowTint"] = invoke<int>(0x0EE21293DAD47C95, v);
    n["WheelType"] = WheelTypeOf(v);
    int a = 0, b = 0, c = 0;
    GetColours(v, a, b); n["PrimaryColor"] = a; n["SecondaryColor"] = b;
    a = b = c = 0;
    invoke<Void>(0xE8D65CA700C9A693, v, &a, &b, &c); n["PrimaryColorType"] = a; n["PrimaryColorIndex"] = b;
    a = b = 0;
    invoke<Void>(0x81592BE4E3878728, v, &a, &b); n["SecondaryColorType"] = a; n["SecondaryColorIndex"] = b;
    a = b = 0;
    GetExtraColors(v, a, b); n["PearlColor"] = a; n["WheelColor"] = b;
    a = 0; invoke<Void>(0x7D1464D472D32136, v, &a); n["TrimColor"] = a;
    a = 0; invoke<Void>(0xB7635E80A5C31BFF, v, &a); n["DashboardColor"] = a;

    const bool p = invoke<BOOL>(0xF095C0405307B21B, v) != 0;
    a = b = c = 0;
    if (p) invoke<Void>(0xB64CF2CCA9D95F52, v, &a, &b, &c);
    n["HasPrimaryCustomColor"] = p; n["PrimaryCustomR"] = a; n["PrimaryCustomG"] = b; n["PrimaryCustomB"] = c;
    const bool q = invoke<BOOL>(0x910A32E7AAD2656C, v) != 0;
    a = b = c = 0;
    if (q) invoke<Void>(0x8389CD56CA8072DC, v, &a, &b, &c);
    n["HasSecondaryCustomColor"] = q; n["SecondaryCustomR"] = a; n["SecondaryCustomG"] = b; n["SecondaryCustomB"] = c;
    a = b = c = 0;
    invoke<Void>(0x7619EEE8C886757F, v, &a, &b, &c); n["NeonR"] = a; n["NeonG"] = b; n["NeonB"] = c;
    a = b = c = 0;
    invoke<Void>(0xB635392A4938B3C3, v, &a, &b, &c); n["SmokeR"] = a; n["SmokeG"] = b; n["SmokeB"] = c;

    for (int i = 0; i < 50; ++i) {
        s.a["Mods"].push_back(invoke<int>(0x772960298DA26FDB, v, i));
        s.a["ModVariations"].push_back(invoke<BOOL>(0xB3924ECD70E095DC, v, i) != 0);
    }
    for (int t : TOGGLES) s.a["ToggleMods"].push_back(IsToggleOn(v, t));
    for (int i = 0; i < 4; ++i) s.a["NeonEnabled"].push_back(invoke<BOOL>(0x8C4B92553E4766A5, v, i) != 0);
    std::vector<int>& extras = s.a["EnabledExtras"];
    for (int i = 1; i <= 20; ++i)
        if (ExtraExists(v, i) && ExtraOn(v, i)) extras.push_back(i);
    return s;
}
void Apply(Vehicle v, Saved s) {
    for (const auto& f : ARRAYS)
        if (f.size) s.a[f.name].resize(f.size, f.fill);
    auto& n = s.n;
    if (HasModKit(v)) ModKit(v);
    SetWheelType(v, n["WheelType"]);
    invoke<Void>(0x57C51E6BAD752696, v, n["WindowTint"]);
    SetPlate(v, n["PlateIndex"]);
    SetPlate(v, n["NumberPlateType"]);
    SetColours(v, n["PrimaryColor"], n["SecondaryColor"]);
    invoke<Void>(0xF40DD601A65F7F19, v, n["TrimColor"]);
    invoke<Void>(0x6089CDF6A57F326C, v, n["DashboardColor"]);
    if (n["HasPrimaryCustomColor"])
        invoke<Void>(0x7141766F91D15BEA, v, n["PrimaryCustomR"], n["PrimaryCustomG"], n["PrimaryCustomB"]);
    else invoke<Void>(0x55E1D2758F34E437, v);
    if (n["HasSecondaryCustomColor"])
        invoke<Void>(0x36CED73BFED89754, v, n["SecondaryCustomR"], n["SecondaryCustomG"], n["SecondaryCustomB"]);
    else invoke<Void>(0x5FFBDEEC3E8E2009, v);
    invoke<Void>(0x43FEB945EE7F85B8, v, n["PrimaryColorType"], n["PrimaryColorIndex"], n["PearlColor"]);
    invoke<Void>(0x816562BADFDEC83E, v, n["SecondaryColorType"], n["SecondaryColorIndex"]);
    SetExtraColors(v, n["PearlColor"], n["WheelColor"]);
    for (int i = 0; i < 50; ++i)
        invoke<Void>(0x6AF0636DDEDCB6DD, v, i, s.a["Mods"][i], s.a["ModVariations"][i] ? TRUE : FALSE);
    for (int i = 0; i < 6; ++i) Toggle(v, TOGGLES[i], s.a["ToggleMods"][i] != 0);
    SetNeonColor(v, { n["NeonR"], n["NeonG"], n["NeonB"] });
    for (int i = 0; i < 4; ++i)
        invoke<Void>(0x2AA720E4287BF269, v, i, s.a["NeonEnabled"][i] ? TRUE : FALSE);
    SetSmoke(v, { n["SmokeR"], n["SmokeG"], n["SmokeB"] });
    const std::vector<int>& extras = s.a["EnabledExtras"];
    for (int i = 1; i <= 20; ++i) {
        if (!ExtraExists(v, i)) continue;
        bool on = false;
        for (int e : extras) on = on || e == i;
        invoke<Void>(0x7EE3A3C5E4A40CC9, v, i, on ? FALSE : TRUE);
    }
}
void Save(Vehicle v, const std::string& key) {
    const Saved now = Capture(v);
    const auto it = states.find(key);
    if (it != states.end() && it->second == now) return;
    states[key] = now;
    dirty = true;
}
void Tick() {
    const ULONGLONG time = GetTickCount64();
    if (time - lastSweep >= 700) {
        lastSweep = time;
        for (Vehicle v : AllVehicles()) {
            // The car being driven is handled below; re-applying here could undo a menu preview.
            if (!Exists(v) || v == lastVehicle) continue;
            const std::string key = KeyOf(v);
            const auto it = states.find(key);
            if (it == states.end()) continue;
            const auto done = applied.find(v);
            if (done != applied.end() && done->second == key) continue;
            Apply(v, it->second);
            applied[v] = key;
        }
    }
    const Vehicle current = CurrentVehicle();
    if (!current) {
        if (lastVehicle && !lastKey.empty() && Exists(lastVehicle)) {
            Save(lastVehicle, lastKey);
            applied[lastVehicle] = lastKey;
        }
        lastVehicle = 0;
        lastKey.clear();
    } else if (Exists(current)) {
        lastKey = KeyOf(current);
        if (current != lastVehicle) {
            lastVehicle = current;
            const auto it = states.find(lastKey);
            if (it != states.end()) Apply(current, it->second);
            applied[current] = lastKey;
        }
        if (time - lastSave >= 1000) {
            Save(current, lastKey);
            lastSave = time;
        }
    }
    if (time - lastCleanup >= 5000) {
        lastCleanup = time;
        for (auto it = applied.begin(); it != applied.end();)
            if (Exists(it->first)) ++it;
            else it = applied.erase(it);
    }
    Flush();
}
} // namespace persist

bool IsRoadVehicle(Vehicle v) {
    if (!Exists(v)) return false;
    const int c = invoke<int>(0x29439776AAA00A62, v);
    return c != 14 && c != 15 && c != 16 && c != 19 && c != 21;
}

// ================= STAGE 4: suspension height (RideHeight*.cs) =================
namespace ride {
struct Entry { int model; std::string plate; int plateIndex; int level; };
const char* const FILE_NAME = "BennysMotorworks.rideheight.xml";
std::map<std::string, Entry> states;
std::map<int, int> appliedLevels;
ULONGLONG lastSweep = 0;

int ClampLevel(int l) { return l < -5 ? -5 : (l > 5 ? 5 : l); }
void Load() {
    for (const auto& b : Blocks(LoadSave(FILE_NAME), "RideHeightVehicleState")) {
        const Entry e{ Number(Value(b, "ModelHash")), Value(b, "Plate"), Number(Value(b, "PlateIndex")),
                       Number(Value(b, "Level")) };
        states[KeyOf(e.model, e.plate, e.plateIndex)] = e;
    }
}
void Store() {
    std::string body;
    for (const auto& s : states) {
        const Entry& e = s.second;
        body += "<RideHeightVehicleState>\n" + Element("ModelHash", std::to_string(e.model)) +
                Element("Plate", e.plate) + Element("PlateIndex", std::to_string(e.plateIndex)) +
                Element("Level", std::to_string(e.level)) + "</RideHeightVehicleState>\n";
    }
    StoreSave(FILE_NAME, "RideHeightDatabase", body);
}
int Level(Vehicle v) {
    const auto it = states.find(KeyOf(v));
    return it == states.end() ? 0 : it->second.level;
}
void SetLevel(Vehicle v, int level) {
    level = ClampLevel(level);
    if (level == 0) {
        if (states.erase(KeyOf(v))) Store();
        return;
    }
    states[KeyOf(v)] = { ModelOf(v), Plate(v), PlateIndex(v), level };
    Store();
}
void Apply(Vehicle v, int level) {
    level = ClampLevel(level);
    ModKit(v);
    const int count = invoke<int>(0xE38E9162A2500646, v, 15);
    if (count <= 0) return;
    if (level < 0) {
        const int index = count - 1 < -level - 1 ? count - 1 : -level - 1;
        invoke<Void>(0x6AF0636DDEDCB6DD, v, 15, index, FALSE);
    } else {
        invoke<Void>(0x92D619E420858204, v, 15);
    }
}
void Tick() {
    if (GetTickCount64() - lastSweep < 700) return;
    lastSweep = GetTickCount64();
    const V3 me = Position(PlayerPed());
    std::map<int, int> seen;
    for (Vehicle v : AllVehicles()) {
        if (!Exists(v) || Length(Position(v) - me) > 250.f) continue;
        const auto it = states.find(KeyOf(v));
        if (it == states.end()) continue;
        const int level = it->second.level;
        const auto done = appliedLevels.find(v);
        if (done == appliedLevels.end() || done->second != level) Apply(v, level);
        seen[v] = level;
    }
    appliedLevels.swap(seen);
}
} // namespace ride

Menu* BuildRideHeight(Vehicle v) {
    if (!IsRoadVehicle(v)) return nullptr;
    ModKit(v);
    if (invoke<int>(0xE38E9162A2500646, v, 15) <= 0) return nullptr;
    auto chosen = std::make_shared<int>(ride::Level(v));
    Menu* m = NewMenu("SUSPENSION HEIGHT");
    for (int level = -5; level <= 5; ++level) {
        const int i = m->Add(level == 0 ? std::string("Stock")
                             : (level < 0 ? "Lower " : "Raise ") + std::to_string(level < 0 ? -level : level));
        m->items[i].carBadge = level == *chosen;
    }
    Radio(m, [v](int i) { ride::Apply(v, i - 5); },
          [v, chosen](int i) { *chosen = i - 5; ride::SetLevel(v, *chosen); ride::Apply(v, *chosen); },
          [v, chosen] { ride::Apply(v, *chosen); });
    return m;
}

// ================= STAGE 4: graffiti (WindowText*.cs) =================
namespace graffiti {
constexpr int SLOTS = 16;
const char* const IDS[SLOTS] = { "FrontUpper", "FrontLower", "RearUpper", "RearLower", "LeftWindow",
    "RightWindow", "Hood", "Roof", "Trunk", "LeftDoor", "RightDoor", "FrontCenter", "LeftRearWindow",
    "RightRearWindow", "LeftQuarterPanel", "RightQuarterPanel" };
const char* const LABELS[SLOTS] = { "Front Windshield Upper", "Front Windshield Lower",
    "Rear Windshield Upper", "Rear Windshield Lower", "Left Side Glass", "Right Side Glass", "Hood", "Roof",
    "Trunk", "Left Door", "Right Door", "Front Windshield Center", "Left Rear Glass", "Right Rear Glass",
    "Left Quarter Panel", "Right Quarter Panel" };
enum { FRONT_UPPER, FRONT_LOWER, REAR_UPPER, REAR_LOWER, LEFT_WINDOW, RIGHT_WINDOW, HOOD, ROOF, TRUNK,
       LEFT_DOOR, RIGHT_DOOR, FRONT_CENTER, LEFT_REAR, RIGHT_REAR, LEFT_QUARTER, RIGHT_QUARTER };

struct Tag { std::string text; int argb = -1; }; // -1 is opaque white
struct Car { int model = 0; std::string plate; int plateIndex = 0; std::map<int, Tag> slots; };
const char* const FILE_NAME = "BennysMotorworks.windowtext.xml";
std::map<std::string, Car> cars;

std::string Cut(std::string s, int limit) { // counts UTF-8 characters, never splits one
    size_t i = 0;
    for (int n = 0; i < s.size() && n < limit; ++n) {
        ++i;
        while (i < s.size() && (s[i] & 0xC0) == 0x80) ++i;
    }
    s.resize(i);
    return s;
}
std::string Sanitize(std::string s) {
    for (char& c : s)
        if (c == '\r' || c == '\n') c = ' ';
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? "" : Cut(s.substr(a, b - a + 1), 24);
}
void Load() {
    for (const auto& b : Blocks(LoadSave(FILE_NAME), "WindowTextVehicleState")) {
        Car car;
        car.model = Number(Value(b, "ModelHash"));
        car.plate = Value(b, "Plate");
        car.plateIndex = Number(Value(b, "PlateIndex"));
        for (const auto& s : Blocks(b, "WindowTextSlotState")) {
            const std::string id = Upper(Value(s, "SlotId"));
            for (int i = 0; i < SLOTS; ++i)
                if (id == Upper(IDS[i])) car.slots[i] = { Value(s, "Text"), Number(Value(s, "ColorArgb")) };
        }
        cars[KeyOf(car.model, car.plate, car.plateIndex)] = car;
    }
}
void Store() {
    std::string body;
    for (const auto& entry : cars) {
        const Car& c = entry.second;
        body += "<WindowTextVehicleState>\n" + Element("ModelHash", std::to_string(c.model)) +
                Element("Plate", c.plate) + Element("PlateIndex", std::to_string(c.plateIndex)) + "<Slots>\n";
        for (const auto& s : c.slots)
            body += "<WindowTextSlotState>\n" + Element("SlotId", IDS[s.first]) + Element("Text", s.second.text) +
                    Element("ColorArgb", std::to_string(s.second.argb)) + "</WindowTextSlotState>\n";
        body += "</Slots>\n</WindowTextVehicleState>\n";
    }
    StoreSave(FILE_NAME, "WindowTextDatabase", body);
}
Tag Get(Vehicle v, int slot) {
    const auto car = cars.find(KeyOf(v));
    if (car == cars.end()) return Tag{};
    const auto s = car->second.slots.find(slot);
    return s == car->second.slots.end() ? Tag{} : s->second;
}
Tag& Edit(Vehicle v, int slot) {
    Car& car = cars[KeyOf(v)];
    car.model = ModelOf(v);
    car.plate = Plate(v);
    car.plateIndex = PlateIndex(v);
    return car.slots[slot];
}
void Remove(Vehicle v, int slot) {
    const auto car = cars.find(KeyOf(v));
    if (car == cars.end()) return;
    car->second.slots.erase(slot);
    if (car->second.slots.empty()) cars.erase(car);
    Store();
}
void Clear(Vehicle v) {
    if (cars.erase(KeyOf(v))) Store();
}
void SetText(Vehicle v, int slot, const std::string& text) {
    const std::string clean = Sanitize(text);
    if (InvalidText(clean.c_str())) { Remove(v, slot); return; }
    Edit(v, slot).text = clean;
    Store();
}
std::vector<int> Available(Vehicle v) {
    Vector3 mn, mx;
    invoke<Void>(0x03E8D3D5F549087A, ModelOf(v), &mn, &mx);
    std::vector<int> out = { FRONT_UPPER, FRONT_LOWER, FRONT_CENTER, HOOD, ROOF };
    if (mx.y - mn.y > 2.15f)
        for (int s : { REAR_UPPER, REAR_LOWER, TRUNK, LEFT_REAR, RIGHT_REAR, LEFT_QUARTER, RIGHT_QUARTER })
            out.push_back(s);
    const int c = invoke<int>(0x29439776AAA00A62, v);
    if (mx.x - mn.x > 1.f && c != 8 && c != 13)
        for (int s : { LEFT_WINDOW, RIGHT_WINDOW, LEFT_DOOR, RIGHT_DOOR }) out.push_back(s);
    return out;
}

struct Surface { V3 center, right, up; float halfW, halfH; };
V3 Unit(V3 v, V3 fallback) {
    const float len = Length(v);
    return len <= 0.0001f ? fallback : v * (1.f / len);
}
float AtLeast(float a, float b) { return a > b ? a : b; }
Surface SurfaceOf(Vehicle v, int slot) {
    Vector3 mn, mx;
    invoke<Void>(0x03E8D3D5F549087A, ModelOf(v), &mn, &mx);
    const float w = mx.x - mn.x, l = mx.y - mn.y, h = mx.z - mn.z;
    V3 r, u;
    Axes(v, r, u);
    const V3 f = Unit(Forward(v), { 0, 1, 0 });
    r = Unit(r, { 1, 0, 0 });
    u = Unit(u, { 0, 0, 1 });
    V3 at{}, along = r, high = u;
    float hw = 0.3f, hh = 0.07f;
    const V3 nr = r * -1.f, nf = f * -1.f;
    switch (slot) {
    case FRONT_UPPER: at = { 0, mx.y * .44f, mx.z * .6f }; along = nr;
        hw = AtLeast(.22f, w * .34f); hh = AtLeast(.045f, h * .08f); break;
    case FRONT_LOWER: at = { 0, mx.y * .5f, mx.z * .49f }; along = nr;
        hw = AtLeast(.2f, w * .32f); hh = AtLeast(.042f, h * .07f); break;
    case REAR_UPPER: at = { 0, mn.y * .81f, mx.z * .58f };
        hw = AtLeast(.2f, w * .32f); hh = AtLeast(.04f, h * .075f); break;
    case REAR_LOWER: at = { 0, mn.y * .74f, mx.z * .47f };
        hw = AtLeast(.18f, w * .3f); hh = AtLeast(.038f, h * .07f); break;
    case LEFT_WINDOW: at = { mn.x * .95f, 0, mx.z * .48f }; along = f;
        hw = AtLeast(.24f, l * .24f); hh = AtLeast(.05f, h * .1f); break;
    case RIGHT_WINDOW: at = { mx.x * .95f, 0, mx.z * .48f }; along = nf;
        hw = AtLeast(.24f, l * .24f); hh = AtLeast(.05f, h * .1f); break;
    case HOOD: at = { 0, mx.y * .62f, mn.z + h * .56f }; along = nr; high = f;
        hw = AtLeast(.2f, w * .28f); hh = AtLeast(.07f, l * .12f); break;
    case ROOF: at = { 0, 0, mx.z * .92f }; along = nr; high = f;
        hw = AtLeast(.25f, w * .34f); hh = AtLeast(.09f, l * .19f); break;
    case TRUNK: at = { 0, mn.y * .28f, mx.z * .3f }; high = nf;
        hw = AtLeast(.22f, w * .3f); hh = AtLeast(.08f, l * .15f); break;
    case LEFT_DOOR: at = { mn.x * .96f, 0, mx.z * .38f }; along = f;
        hw = AtLeast(.22f, l * .22f); hh = AtLeast(.07f, h * .14f); break;
    case RIGHT_DOOR: at = { mx.x * .96f, 0, mx.z * .38f }; along = nf;
        hw = AtLeast(.22f, l * .22f); hh = AtLeast(.07f, h * .14f); break;
    case FRONT_CENTER: at = { 0, mx.y * .47f, mx.z * .54f }; along = nr;
        hw = AtLeast(.16f, w * .22f); hh = AtLeast(.04f, h * .065f); break;
    case LEFT_REAR: at = { mn.x * .94f, mn.y * .22f, mx.z * .48f }; along = f;
        hw = AtLeast(.14f, l * .18f); hh = AtLeast(.045f, h * .09f); break;
    case RIGHT_REAR: at = { mx.x * .94f, mn.y * .22f, mx.z * .48f }; along = nf;
        hw = AtLeast(.14f, l * .18f); hh = AtLeast(.045f, h * .09f); break;
    case LEFT_QUARTER: at = { mn.x * .98f, mn.y * .35f, mx.z * .3f }; along = f;
        hw = AtLeast(.14f, l * .16f); hh = AtLeast(.055f, h * .1f); break;
    case RIGHT_QUARTER: at = { mx.x * .98f, mn.y * .35f, mx.z * .3f }; along = nf;
        hw = AtLeast(.14f, l * .16f); hh = AtLeast(.055f, h * .1f); break;
    }
    const V3 center = ToV3(invoke<Vector3>(0x1899F328B0E12848, v, at.x, at.y, at.z));
    return { center, along, high, hw, hh };
}

struct P2 { float x, y; };
typedef std::vector<std::vector<P2>> Strokes;
// Letter outlines from a Windows sans-serif font, scaled to -0.5..0.5.
Strokes BuildStrokes(const std::string& text) {
    Strokes out;
    wchar_t wide[128] = {};
    const int len = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, 128);
    if (len <= 1) return out;
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-100, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft Sans Serif");
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    BeginPath(dc);
    TextOutW(dc, 0, 0, wide, len - 1);
    EndPath(dc);
    FlattenPath(dc);
    const int n = GetPath(dc, nullptr, nullptr, 0);
    if (n > 1) {
        std::vector<POINT> pts(n);
        std::vector<BYTE> types(n);
        GetPath(dc, pts.data(), types.data(), n);
        std::vector<P2> line;
        auto finish = [&out, &line] {
            if (line.size() > 1) out.push_back(line);
            line.clear();
        };
        for (int i = 0; i < n; ++i) {
            if ((types[i] & ~PT_CLOSEFIGURE) == PT_MOVETO) finish();
            line.push_back({ (float)pts[i].x, (float)pts[i].y });
            if ((types[i] & PT_CLOSEFIGURE) && line.size() > 1) {
                line.push_back(line[0]);
                finish();
            }
        }
        finish();
    }
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteDC(dc);
    if (out.empty()) return out;
    float loX = 1e9f, loY = 1e9f, hiX = -1e9f, hiY = -1e9f;
    for (const auto& s : out)
        for (const P2& p : s) {
            if (p.x < loX) loX = p.x;
            if (p.x > hiX) hiX = p.x;
            if (p.y < loY) loY = p.y;
            if (p.y > hiY) hiY = p.y;
        }
    const float size = AtLeast(hiX - loX, hiY - loY);
    if (size <= 0.001f) return Strokes();
    const float cx = (loX + hiX) * .5f, cy = (loY + hiY) * .5f;
    for (auto& s : out)
        for (P2& p : s) p = { (p.x - cx) / size, (cy - p.y) / size };
    return out;
}
const Strokes& Cached(const std::string& text) {
    static std::map<std::string, Strokes> cache;
    static std::deque<std::string> order;
    const auto it = cache.find(text);
    if (it != cache.end()) return it->second;
    if (order.size() >= 240) {
        cache.erase(order.front());
        order.pop_front();
    }
    order.push_back(text);
    return cache[text] = BuildStrokes(text);
}
float Noise(float v) {
    const float n = std::sin(v * 12.9898f) * 43758.547f;
    return n - std::floor(n);
}
void SprayLine(V3 a, V3 b, const Rgb& c, V3 right, V3 up) {
    const V3 d = b - a;
    for (int i = 0; i < 4; ++i) {
        const float t = (i + 1) / 5.f;
        const V3 p = a + d * t;
        const V3 jitter = right * ((Noise(p.x * 11.7f + t * 7.f) - .5f) * .0042f) +
                          up * ((Noise(p.y * 13.1f + t * 9.f) - .5f) * .0042f);
        const V3 half = right * .0017f + up * .0009f;
        const V3 from = p - half + jitter, to = p + half + jitter;
        invoke<Void>(0x6B7256074AE34680, from.x, from.y, from.z, to.x, to.y, to.z, c.r, c.g, c.b, 220);
    }
}
void Draw() {
    if (cars.empty()) return;
    const Ped ped = PlayerPed();
    if (!Exists(ped)) return;
    const V3 me = Position(ped);
    const V3 eye = ToV3(invoke<Vector3>(0x14D6F5678D8F1B37));
    const Vehicle own = CurrentVehicle();
    int drawn = 0;
    for (Vehicle v : AllVehicles()) {
        if (!Exists(v) || Length(Position(v) - me) > 200.f) continue;
        const auto car = cars.find(KeyOf(v));
        if (car == cars.end()) continue;
        bool any = false;
        for (const auto& s : car->second.slots) {
            const std::string text = Sanitize(s.second.text);
            if (InvalidText(text.c_str())) continue;
            any = true;
            const Surface face = SurfaceOf(v, s.first);
            const V3 gap = face.center - eye;
            if (v == own && Length(gap) * Length(gap) < 1.2f) continue;
            const Rgb color = Unpack((unsigned)s.second.argb);
            for (const auto& stroke : Cached(text))
                for (size_t i = 1; i < stroke.size(); ++i) {
                    const P2 p = stroke[i - 1], q = stroke[i];
                    SprayLine(face.center + face.right * (p.x * face.halfW * 1.25f) + face.up * (p.y * face.halfH * 1.25f),
                              face.center + face.right * (q.x * face.halfW * 1.25f) + face.up * (q.y * face.halfH * 1.25f),
                              color, face.right, face.up);
                }
        }
        if (any && ++drawn >= 30) break;
    }
}
} // namespace graffiti

std::string AskText(int maxLength) {
    invoke<Void>(0x00DC833F2568DBF6, 0, "FMMC_KEY_TIP8", "", "", "", "", "", maxLength + 1);
    int status = 0;
    while ((status = invoke<int>(0x0CF2B696BBF945AE)) == 0) Pause(0);
    if (status != 1) return "";
    const char* result = invoke<const char*>(0x8362B09B91893647);
    return result ? result : "";
}
std::string ShortTag(Vehicle v, int slot) {
    const std::string text = graffiti::Get(v, slot).text;
    if (InvalidText(text.c_str())) return "None";
    const std::string cut = graffiti::Cut(text, 10);
    return cut.size() < text.size() ? cut + "..." : text;
}
Menu* BuildGraffiti(Vehicle v) {
    if (!IsRoadVehicle(v)) return nullptr;
    static const struct { const char* name; unsigned rgb; } colors[] = {
        {"White",0xFFFFFF},{"Black",0x000000},{"Red",0xFF0000},{"Blue",0x1E90FF},{"Yellow",0xFFFF00},
        {"Green",0x00FF00},{"Orange",0xFFA500},{"Pink",0xFF1493},{"Purple",0x9370DB},{"Cyan",0x00FFFF},
        {"Gold",0xFFD700},{"Silver",0xC0C0C0} };
    Menu* m = NewMenu("GRAFFITI");
    const std::vector<int> slots = graffiti::Available(v);
    for (int slot : slots) {
        Menu* page = NewMenu(Upper(graffiti::LABELS[slot]));
        const int set = page->Add("Set Graffiti Text");
        page->items[set].description = "Type custom text (up to 24 chars).";
        page->items[set].activated = [v, slot] {
            const std::string text = AskText(24);
            if (!InvalidText(text.c_str())) graffiti::SetText(v, slot, text);
        };
        Menu* paint = NewMenu("GRAFFITI COLOR");
        const unsigned current = (unsigned)graffiti::Get(v, slot).argb;
        for (const auto& c : colors) {
            const int i = paint->Add(c.name);
            const unsigned argb = 0xFF000000u | c.rgb;
            paint->items[i].carBadge = argb == current;
            paint->items[i].activated = [v, slot, paint, i, argb] {
                Mark(*paint, i);
                graffiti::Edit(v, slot).argb = (int)argb;
                graffiti::Store();
            };
        }
        AddSub(page, "Graffiti Color", paint);
        const int remove = page->Add("Remove Graffiti");
        page->items[remove].activated = [v, slot] { graffiti::Remove(v, slot); };

        const int row = m->Add(graffiti::LABELS[slot]);
        m->Bind(row, page);
        m->items[row].rightLabel = ShortTag(v, slot);
        page->onClose.push_back([m, row, v, slot] { m->items[row].rightLabel = ShortTag(v, slot); });
    }
    if (!slots.empty()) {
        const int all = m->Add("Clear All Graffiti");
        m->items[all].activated = [v, m, all] {
            graffiti::Clear(v);
            for (int i = 0; i < all; ++i) m->items[i].rightLabel = "None";
        };
    }
    return m;
}

// Work the C# mod ran as separate scripts. It also runs while the main script waits.
void Background() {
    static ULONGLONG last = 0;
    graffiti::Draw();
    if (GetTickCount64() - last < 200) return;
    last = GetTickCount64();
    persist::Tick();
    ride::Tick();
}
void Pause(DWORD ms) {
    const ULONGLONG end = GetTickCount64() + ms;
    do {
        Background();
        WAIT(0);
    } while (GetTickCount64() < end);
}

void DisplayMenuFor(Vehicle v) {
    currentMenu = nullptr;
    wheelAction = nullptr;
    wheelsDirty = false;
    menuPool.clear();
    Menu* root = NewMenu("MAIN MENU");
    root->onForward = [v](Menu& child) { HandleMainMenuChange(v, child); };

    AddSub(root, "Upgrade", BuildUpgrade(v));
    AddSub(root, "Repair", BuildRepair(v));

    if (Menu* horns = TryCreateModListMenu(v, 14)) {
        const int item = root->Add(MenuLabel(v, 14));
        root->Bind(item, horns);
        root->items[item].activated = [v] {
            invoke<Void>(0xF75B0D629E1C063D, PlayerPed(), v, 0);
            SetAlpha(0);
        };
        horns->onIndexChange.push_back([v](int) { SoundHorn(v, 60000); });
        horns->onClose.push_back([v] {
            invoke<Void>(0xF75B0D629E1C063D, PlayerPed(), v, -1);
            SoundHorn(v, 1);
            SetAlpha(255);
        });
    }

    const int inSubmenus[] = { 27, 28, 30, 33, 34, 36, 11, 39, 40, 25, 26, 43, 44, 14, 41, 29 };
    for (const auto& info : MOD_INFO) {
        bool skip = false;
        for (int id : inSubmenus) skip = skip || id == info.id;
        if (skip) continue;
        if (Menu* list = TryCreateModListMenu(v, info.id))
            root->Bind(root->Add(info.name), list);
    }

    AddSub(root, "Bodywork", BuildBodywork(v));
    AddSub(root, "Engine", BuildEngine(v), [v] {
        camera::SetPosition(CamPos::Engine);
        SetDoors(v, { 4 }, true);
    });
    AddSub(root, "Interior", BuildInterior(v), [] { camera::SetPosition(CamPos::Interior); });
    AddSub(root, "Roof", BuildRoof(v));
    AddSub(root, "Number Plate", BuildPlate(v));
    AddSub(root, "Lights", BuildLights(v));
    AddSub(root, "Window Tint", BuildTint(v));
    AddSub(root, "Graffiti", BuildGraffiti(v));
    AddSub(root, "Suspension Height", BuildRideHeight(v));
    AddSub(root, "Turbo", BuildTurbo(v));
    AddSub(root, "Respray", BuildRespray(v));
    AddSub(root, "Wheels", BuildWheels(v), [] { camera::SetPosition(CamPos::Wheels); });

    currentMenu = root;
}

// ---------------- Door ----------------
void SetDoorRatio(float r) {
    invoke<Void>(0xF82D8F1926A02C3D, DOOR_HASH, DOOR_POS.x, DOOR_POS.y, DOOR_POS.z,
                 FALSE, Clamp(r, 0.f, 1.f), FALSE);
}
void SetDoorOpenState(bool open) {
    doorTarget = doorRatio = open ? 1.f : 0.f;
    SetDoorRatio(doorRatio);
}
void UpdateDoorFromHonk() {
    const Vehicle veh = CurrentVehicle();
    const bool has = Exists(veh);
    float range = 18.f;
    if (has) {
        const int cls = invoke<int>(0x29439776AAA00A62, veh);
        Vector3 mn, mx;
        invoke<Void>(0x03E8D3D5F549087A, invoke<DWORD>(0x9F47B058362C84B5, veh), &mn, &mx);
        if (cls == 10 || cls == 20 || mx.y - mn.y > 7.f) range = 26.f;
    }
    const bool near_ = !inWorkshop && has && Distance(veh, PROBE_POS) < range;
    const ULONGLONG now = GetTickCount64();
    float want = near_ ? Clamp((range - Distance(veh, PROBE_POS)) / (range * 0.72f), 0.f, 1.f) : 0.f;

    if (near_ && (invoke<BOOL>(0xFA1E2BF8B10598F9, invoke<Player>(0x4F8644AF03D0E0D6)) ||
                  invoke<BOOL>(0x9D6BFC12B05C6121, veh))) {
        lastHornOpen = now;
        keepOpenUntil = now + 5000;
        want = 1.f;
    } else if (FORCE_OPEN_DOORS && near_) {
        if (want < 0.85f) want = 0.85f;
    } else if (now <= keepOpenUntil && now - lastHornOpen <= 6000) {
        if (want < 0.75f) want = 0.75f;
    }
    doorTarget = want;
    doorRatio = MoveTowards(doorRatio, doorTarget, doorTarget > doorRatio ? 0.03f : 0.05f);
    SetDoorRatio(doorRatio);
}

// ---------------- Interior ----------------
void EnsureInteriorLoaded(bool force) {
    invoke<Void>(0x0888C3502DBBEEF5); // ON_ENTER_MP
    const int id = invoke<int>(0xB0F7F8663821D9C3, PROBE_POS.x, PROBE_POS.y, PROBE_POS.z);
    if (id == 0) return;
    invoke<Void>(0xE37B76C387BE28ED, id, TRUE);
    if (force || GetTickCount64() - lastRefresh > 4000)
        invoke<Void>(0x41F37C3427C75AE0, id);
}
void RefreshInteriorIfNeeded() {
    if ((inWorkshop || Distance(PlayerPed(), PROBE_POS) < 80.f) &&
        GetTickCount64() - lastRefresh >= 2500) {
        EnsureInteriorLoaded(false);
        lastRefresh = GetTickCount64();
    }
}

// ---------------- Enter / exit ----------------
void FinishExit() {
    ClearTasks();
    if (UNLOAD_ONLINE_MAP) invoke<Void>(0xD7C10C4A637992C9); // ON_ENTER_SP
    inWorkshop = false;
    exitPending = false;
}
void ShopExit() {
    if (!inWorkshop) return;
    const Vehicle veh = CurrentVehicle();
    if (!veh) { inWorkshop = false; exitPending = false; return; }

    SetDoorOpenState(true);
    keepOpenUntil = GetTickCount64() + (USE_OLD_EXIT ? 10000 : 20000);
    FadeOut(500); Pause(500);
    camera::Stop();

    if (USE_OLD_EXIT) {
        SetPosHeading(veh, ENTRY_POS, EXIT_HEADING);
        Pause(500);
        FadeIn(500);
    } else {
        SetPosHeading(veh, EXIT_START, EXIT_HEADING);
        FadeIn(500);
        invoke<Void>(0x158BB33F920D360C, PlayerPed(), veh, ENTRY_POS.x, ENTRY_POS.y, ENTRY_POS.z,
                     5.0f, 0, 0.5f);
        for (int i = 0; Exists(veh) && Distance(veh, ENTRY_POS) >= 2.f && i <= 450; ++i) {
            if (i < 120) OnlyEnableLook();
            else if (i == 120) ClearTasks();
            Pause(0);
        }
    }
    FinishExit();
}
void HandleExitState() {
    const ULONGLONG now = GetTickCount64();
    if (AnyMenuVisible()) { lastMenuVisible = now; exitPending = false; return; }
    const Vehicle veh = CurrentVehicle();
    if (!veh || Distance(veh, PROBE_POS) >= 30.f || now - lastMenuVisible < 3500) {
        exitPending = false;
    } else if (!exitPending) {
        exitPending = true;
        exitPendingAt = now;
    } else if (now - exitPendingAt >= 2200) {
        ShopExit();
    }
}
void OpenWorkshop(Vehicle veh) {
    inWorkshop = true;
    camera::RepositionFor(veh);
    DisplayMenuFor(veh);
}
void HandleEntrance() {
    const Ped ped = PlayerPed();
    const Vehicle veh = CurrentVehicle();
    if (USE_OLD_ENTRANCE) {
        invoke<Void>(0x28477EC23D892089, 1, ENTRY_POS.x, ENTRY_POS.y, ENTRY_POS.z,
                     0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 3.f, 3.f, 1.f, 30, 144, 255, 100,
                     FALSE, FALSE, 2, FALSE, (const char*)nullptr, (const char*)nullptr, FALSE);
        if (Distance(ped, ENTRY_POS) >= 4.f) return;
        if (!veh) { HelpText("You need to be in a vehicle to access Benny's Motorworks."); return; }
        HelpText("Press ~INPUT_CONTEXT~ to enter Benny's Motorworks.");
        if (!Pressed(51)) return;
        FadeOut(500); Pause(500);
        EnsureInteriorLoaded(true);
        SetPosHeading(veh, VEHICLE_POS, VEHICLE_HEADING);
        FadeIn(1000);
        OpenWorkshop(veh);
    } else {
        if (!veh || Distance(veh, PROBE_POS) >= 3.f) return;
        DisableAllControls();
        Handbrake(veh, true);
        Pause(500);
        FadeOut(1000); Pause(1000);
        SetPosHeading(veh, VEHICLE_POS, VEHICLE_HEADING);
        EnsureInteriorLoaded(true);
        FadeIn(1000);
        Handbrake(veh, false);
        OpenWorkshop(veh);
    }
}

// ---------------- Main loop ----------------
void Init() {
    hasComplementaryMod = HasModInstalled();
    for (int& m : setMods) m = -1;
    lastMenuVisible = GetTickCount64();
    persist::Load();
    ride::Load();
    graffiti::Load();
    mainBlip = invoke<Blip>(0x5A039BB0BCA604B6, ENTRY_POS.x, ENTRY_POS.y, ENTRY_POS.z);
    invoke<Void>(0xDF735600A4696DAF, mainBlip, 446);
    invoke<Void>(0x03D7FB09E75D6B7E, mainBlip, 66);
    invoke<Void>(0xBE8BE4FE60E27B72, mainBlip, TRUE);
}
void Tick() {
    ProcessMenu();
    if (AnyMenuVisible()) lastMenuVisible = GetTickCount64();
    UpdateDoorFromHonk();
    RefreshInteriorIfNeeded();
    if (!inWorkshop) {
        HandleEntrance();
    } else {
        camera::Update();
        invoke<Void>(0x719FF505F097FD20);
        OnlyEnableLook();
        HandleExitState();
    }
    if (menuDirty) {
        if (const Vehicle veh = CurrentVehicle()) { DisplayMenuFor(veh); camera::RepositionFor(veh); }
        menuDirty = false;
    }
    if (wheelsDirty) {
        wheelsDirty = false;
        if (wheelAction) wheelAction();
    }
}

} // namespace benny

void ScriptMain() {
    // Benny's arrived with Lowriders (1.0.505.2). On older builds stay off instead of crashing.
    if (!invoke<BOOL>(0xC0296A2EDF545E92, benny::Joaat("buccaneer2"))) {
        benny::Notify("Benny's Motorworks needs game version 1.0.505.2 or newer.");
        while (!invoke<BOOL>(0xC0296A2EDF545E92, benny::Joaat("buccaneer2"))) WAIT(1000);
    }
    benny::Init();
    while (true) {
        benny::Tick();
        benny::Background();
        WAIT(0);
    }
}
