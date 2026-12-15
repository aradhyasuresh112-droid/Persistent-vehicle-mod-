/*
    Benny's Original Motor Works - Single Player (.asi)
    Single-file ScriptHookV C++ implementation (script.cpp)
    - 100% pure native ScriptHookV C++ (zero Windows x64 memory-patching -> crash-free on Android ARM64 port & PC)
    - Dual-Mode Workshop:
      * When mplowrider DLC is installed: loads Benny's real 7 Lowrider IPLs, interior, graffiti & overhead garage door (zero-flicker one-shot)
      * When on 2014 / Android port without mplowrider: spawns a built-in Benny's workshop bay with 2014 base-game props,
        mechanic NPC, parked custom lowrider showcase car, floodlights & golden drive-in entry marker
    - Guaranteed menu categories: Engine Bay & Filters, Interior Trim, Ornaments, Dial Design, Door Speakers,
      Seats, Steering Wheels, Shifter Levers, Plaques, Trunk Audio/Subwoofers, Liveries, Hydraulics,
      34 Benny's Conversions & all Standard LSC upgrades with live orbit preview cameras
    License: GPL-3.0
*/

#include "script.h"

#if defined(__has_include)
#  if __has_include("natives.h")
#    include "natives.h"
#  elif __has_include("inc/natives.h")
#    include "inc/natives.h"
#  elif __has_include("main.h")
#    include "main.h"
#  elif __has_include("inc/main.h")
#    include "inc/main.h"
#  endif
#else
#  include "natives.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// ============================================================================
// 1. UNIVERSAL NATIVE WRAPPERS (Zero natives.h namespace/version dependency)
// ============================================================================
namespace Nat {

// DLC, IPL & Map Loading
inline void ON_ENTER_MP() { invoke<Void>(0x0888C3502DBBEEF5); }
inline BOOL GET_IS_LOADING_SCREEN_ACTIVE() { return invoke<BOOL>(0x10D0A8F259E93EC9); }
inline void SET_INSTANCE_PRIORITY_MODE(int mode) { invoke<Void>(0x9BAE5AD2508DF078, mode); }
inline void EXECUTE_CONTENT_CHANGESET_GROUP_FOR_ALL(Hash hash) { invoke<Void>(0x6BEDF5769AC2DC07, hash); }
inline void REVERT_CONTENT_CHANGESET_GROUP_FOR_ALL(Hash hash) { invoke<Void>(0x3C1978285B036B25, hash); }
inline void REQUEST_IPL(const char* iplName) { invoke<Void>(0x41B4893843BBDB74, iplName); }
inline BOOL IS_IPL_ACTIVE(const char* iplName) { return invoke<BOOL>(0x88A741E44A2B3495, iplName); }

// Streaming
inline void REQUEST_MODEL(Hash model) { invoke<Void>(0x963D27A58DF860AC, model); }
inline BOOL HAS_MODEL_LOADED(Hash model) { return invoke<BOOL>(0x98A4EB5D89A0C952, model); }
inline void SET_MODEL_AS_NO_LONGER_NEEDED(Hash model) { invoke<Void>(0xE532F5D78798DAAB, model); }
inline BOOL IS_MODEL_IN_CDIMAGE(Hash model) { return invoke<BOOL>(0x35B9E0803292B641, model); }
inline BOOL IS_MODEL_VALID(Hash model) { return invoke<BOOL>(0xC0296A2EDF545E92, model); }
inline BOOL IS_PLAYER_SWITCH_IN_PROGRESS() { return invoke<BOOL>(0xD9D2CFFF49FAB35F); }

// Interior
inline int GET_INTERIOR_AT_COORDS(float x, float y, float z) { return invoke<int>(0xB0F7F8663821D9C3, x, y, z); }
inline BOOL IS_VALID_INTERIOR(int interiorId) { return invoke<BOOL>(0x26B0E73D7EAAF4D3, interiorId); }
inline void DISABLE_INTERIOR(int interiorId, BOOL toggle) { invoke<Void>(0x6170941419D7D8EC, interiorId, toggle); }
inline void SET_INTERIOR_ACTIVE(int interiorId, BOOL active) { invoke<Void>(0xE37B76C387BE28ED, interiorId, active); }
inline void PIN_INTERIOR_IN_MEMORY(int interiorId) { invoke<Void>(0x2CA429C029CCF247, interiorId); }
inline void UNPIN_INTERIOR(int interiorId) { invoke<Void>(0x261CCE7EED010641, interiorId); }
inline void REFRESH_INTERIOR(int interiorId) { invoke<Void>(0x41F37C3427C75AE0, interiorId); }
inline BOOL IS_INTERIOR_READY(int interiorId) { return invoke<BOOL>(0x6726BDCCC1932F0E, interiorId); }

// Door System (BennysMapLoader-verified recovery sequence)
inline void SET_LOCKED_UNSTREAMED_IN_DOOR_OF_TYPE(Hash modelHash, float x, float y, float z, BOOL locked, float xRot, float yRot, float zRot) {
    invoke<Void>(0x9B12F9A24FABEDB0, modelHash, x, y, z, locked, xRot, yRot, zRot);
}
inline BOOL DOOR_SYSTEM_FIND_EXISTING_DOOR(float x, float y, float z, Hash modelHash, Hash* doorOut) {
    return invoke<BOOL>(0x589F80B325CC82C5, x, y, z, modelHash, doorOut);
}
inline BOOL DOOR_SYSTEM_GET_IS_PHYSICS_LOADED(Hash doorHash) {
    return invoke<BOOL>(0xDF97CDD4FC08FD34, doorHash);
}
inline void ADD_DOOR_TO_SYSTEM(Hash doorHash, Hash modelHash, float x, float y, float z, BOOL p5, BOOL scriptDoor, BOOL isLocal) {
    invoke<Void>(0x6F8838D03D1DC226, doorHash, modelHash, x, y, z, p5, scriptDoor, isLocal);
}
inline BOOL IS_DOOR_REGISTERED_WITH_SYSTEM(Hash doorHash) { return invoke<BOOL>(0xC153C43EA202C8C1, doorHash); }
inline void DOOR_SYSTEM_SET_DOOR_STATE(Hash doorHash, int state, BOOL requestDoor, BOOL forceUpdate) {
    invoke<Void>(0x6BAB9442830C7F53, doorHash, state, requestDoor, forceUpdate);
}
inline void DOOR_SYSTEM_SET_OPEN_RATIO(Hash doorHash, float ajar, BOOL requestDoor, BOOL forceUpdate) {
    invoke<Void>(0xB6E6FBA95C7324AC, doorHash, ajar, requestDoor, forceUpdate);
}
inline void DOOR_SYSTEM_SET_AUTOMATIC_DISTANCE(Hash doorHash, float dist, BOOL requestDoor, BOOL forceUpdate) {
    invoke<Void>(0x9BA001CB45CBF627, doorHash, dist, requestDoor, forceUpdate);
}
inline void DOOR_SYSTEM_SET_HOLD_OPEN(Hash doorHash, BOOL toggle) {
    invoke<Void>(0xD9B71952F78A2640, doorHash, toggle);
}

// Misc
inline Hash GET_HASH_KEY(const char* str) { return invoke<Hash>(0xD24D37CC275948CC, str); }
inline int GET_GAME_TIMER() { return invoke<int>(0x9CD27B0045628463); }

// Player & Ped
inline Player PLAYER_ID() { return invoke<Player>(0x4F8644AF03D0E0D6); }
inline Ped PLAYER_PED_ID() { return invoke<Ped>(0xD80958FC74E988A6); }
inline BOOL IS_PLAYER_PLAYING(Player player) { return invoke<BOOL>(0x5E9564D8246B909A, player); }
inline void CLEAR_PLAYER_WANTED_LEVEL(Player player) { invoke<Void>(0xB302540597885499, player); }
inline BOOL IS_PED_IN_ANY_VEHICLE(Ped ped, BOOL atGetIn) { return invoke<BOOL>(0x997ABD671D25CA0B, ped, atGetIn); }
inline Vehicle GET_VEHICLE_PED_IS_IN(Ped ped, BOOL lastVehicle) { return invoke<Vehicle>(0x9A9112A0FE9A4713, ped, lastVehicle); }
inline void SET_PED_INTO_VEHICLE(Ped ped, Vehicle veh, int seatIndex) { invoke<Void>(0xF75B0D629E1C063D, ped, veh, seatIndex); }

// Entity
inline BOOL DOES_ENTITY_EXIST(Entity e) { return invoke<BOOL>(0x7239B21A38F536BA, e); }
inline BOOL IS_ENTITY_DEAD(Entity e) { return invoke<BOOL>(0x5F9532F3B5CC2551, e, FALSE); }
inline Vector3 GET_ENTITY_COORDS(Entity e, BOOL alive) { return invoke<Vector3>(0x3FEF770D40960D5A, e, alive); }
inline void SET_ENTITY_COORDS(Entity e, float x, float y, float z, BOOL xAxis, BOOL yAxis, BOOL zAxis, BOOL clearArea) {
    invoke<Void>(0x06843DA7060A026B, e, x, y, z, xAxis, yAxis, zAxis, clearArea);
}
inline float GET_ENTITY_HEADING(Entity e) { return invoke<float>(0xE83D4F9BA2A38914, e); }
inline void SET_ENTITY_HEADING(Entity e, float heading) { invoke<Void>(0x8E2530AA8ADA980E, e, heading); }
inline Hash GET_ENTITY_MODEL(Entity e) { return invoke<Hash>(0x9F47B058362C84B5, e); }
inline void FREEZE_ENTITY_POSITION(Entity e, BOOL toggle) { invoke<Void>(0x428CA6DBD1094446, e, toggle); }
inline float GET_ENTITY_SPEED(Entity e) { return invoke<float>(0xD5037BA82E12416F, e); }
inline Vector3 GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(Entity e, float ox, float oy, float oz) {
    return invoke<Vector3>(0x1899F328B0E12848, e, ox, oy, oz);
}
inline void SET_ENTITY_AS_MISSION_ENTITY(Entity e, BOOL p1, BOOL p2) { invoke<Void>(0xAD738C3085FE7E11, e, p1, p2); }

// Vehicle
inline Vehicle CREATE_VEHICLE(Hash model, float x, float y, float z, float heading, BOOL isNetwork, BOOL netMission) {
    return invoke<Vehicle>(0xAF35D0D2583051B0, model, x, y, z, heading, isNetwork, netMission, FALSE);
}
inline void DELETE_VEHICLE(Vehicle* veh) { invoke<Void>(0xEA386986E786A54F, veh); }
inline Ped GET_PED_IN_VEHICLE_SEAT(Vehicle veh, int seat) { return invoke<Ped>(0xBB40DD2270B65366, veh, seat, FALSE); }
inline BOOL SET_VEHICLE_ON_GROUND_PROPERLY(Vehicle veh) { return invoke<BOOL>(0x49733E92263139D1, veh, 5.0f); }
inline void SET_VEHICLE_FIXED(Vehicle veh) { invoke<Void>(0x115722B1B9C14C1C, veh); }
inline void SET_VEHICLE_DEFORMATION_FIXED(Vehicle veh) { invoke<Void>(0x953DA1E1B12C0491, veh); }
inline void SET_VEHICLE_DIRT_LEVEL(Vehicle veh, float level) { invoke<Void>(0x79D3B596FE44EE8B, veh, level); }
inline BOOL IS_VEHICLE_DAMAGED(Vehicle veh) { return invoke<BOOL>(0xBCDC5017D3CE1E9E, veh); }
inline float GET_VEHICLE_ENGINE_HEALTH(Vehicle veh) { return invoke<float>(0xC45D23BAF168AAB8, veh); }
inline float GET_VEHICLE_BODY_HEALTH(Vehicle veh) { return invoke<float>(0xF271147EB7B40F12, veh); }
inline void SET_VEHICLE_ENGINE_ON(Vehicle veh, BOOL val, BOOL instant, BOOL disableAutoStart) {
    invoke<Void>(0x2497C4717C8B881E, veh, val, instant, disableAutoStart);
}
inline void SET_VEHICLE_LIGHTS(Vehicle veh, int state) { invoke<Void>(0x34E710FF01247C5A, veh, state); }
inline void SET_VEHICLE_FORWARD_SPEED(Vehicle veh, float speed) { invoke<Void>(0xAB54A438726D25D5, veh, speed); }
inline void SET_VEHICLE_MOD_KIT(Vehicle veh, int modKit) { invoke<Void>(0x1F2AA07F00B3217A, veh, modKit); }
inline int GET_NUM_VEHICLE_MODS(Vehicle veh, int modType) { return invoke<int>(0xE38E9162A2500646, veh, modType); }
inline int GET_VEHICLE_MOD(Vehicle veh, int modType) { return invoke<int>(0x772960298DA26FDB, veh, modType); }
inline void SET_VEHICLE_MOD(Vehicle veh, int modType, int modIndex, BOOL customTires) {
    invoke<Void>(0x6AF0636DDEDCB6DD, veh, modType, modIndex, customTires);
}
inline void REMOVE_VEHICLE_MOD(Vehicle veh, int modType) { invoke<Void>(0x92D619E420858204, veh, modType); }
inline const char* GET_MOD_TEXT_LABEL(Vehicle veh, int modType, int modValue) {
    return invoke<const char*>(0x8935624F8C5592CC, veh, modType, modValue);
}
inline BOOL IS_TOGGLE_MOD_ON(Vehicle veh, int modType) { return invoke<BOOL>(0x84B233A8C8FC8AE7, veh, modType); }
inline void TOGGLE_VEHICLE_MOD(Vehicle veh, int modType, BOOL toggle) { invoke<Void>(0x2A1F4F37F95BAD08, veh, modType, toggle); }
inline BOOL GET_VEHICLE_MOD_VARIATION(Vehicle veh, int modType) { return invoke<BOOL>(0xB3924ECD70E095DC, veh, modType); }
inline int GET_VEHICLE_WHEEL_TYPE(Vehicle veh) { return invoke<int>(0xB3ED1BFB4BE636DC, veh); }
inline void SET_VEHICLE_WHEEL_TYPE(Vehicle veh, int wheelType) { invoke<Void>(0x487EB21CC7295BA1, veh, wheelType); }
inline BOOL GET_VEHICLE_TYRES_CAN_BURST(Vehicle veh) { return invoke<BOOL>(0x678B9BB8C3F58FEB, veh); }
inline void SET_VEHICLE_TYRES_CAN_BURST(Vehicle veh, BOOL toggle) { invoke<Void>(0xEB9DC3C7D8596C46, veh, toggle); }
inline void GET_VEHICLE_TYRE_SMOKE_COLOR(Vehicle veh, int* r, int* g, int* b) {
    invoke<Void>(0xB635392A4938B3C3, veh, r, g, b);
}
inline void SET_VEHICLE_TYRE_SMOKE_COLOR(Vehicle veh, int r, int g, int b) {
    invoke<Void>(0xB5BA80F839791C0F, veh, r, g, b);
}
inline void GET_VEHICLE_COLOURS(Vehicle veh, int* primary, int* secondary) {
    invoke<Void>(0xA19435F193E081AC, veh, primary, secondary);
}
inline void SET_VEHICLE_COLOURS(Vehicle veh, int primary, int secondary) {
    invoke<Void>(0x4F1D4BE3A7F24601, veh, primary, secondary);
}
inline void GET_VEHICLE_EXTRA_COLOURS(Vehicle veh, int* pearlescent, int* wheel) {
    invoke<Void>(0x3BC4245933A166F7, veh, pearlescent, wheel);
}
inline void SET_VEHICLE_EXTRA_COLOURS(Vehicle veh, int pearlescent, int wheel) {
    invoke<Void>(0x2036F561ADD12E33, veh, pearlescent, wheel);
}
inline void GET_VEHICLE_EXTRA_COLOUR_5(Vehicle veh, int* color) { invoke<Void>(0x7D1464D472D32136, veh, color); }
inline void SET_VEHICLE_EXTRA_COLOUR_5(Vehicle veh, int color) { invoke<Void>(0xF40DD601A65F7F19, veh, color); }
inline void GET_VEHICLE_EXTRA_COLOUR_6(Vehicle veh, int* color) { invoke<Void>(0xB7635E80A5C31BFF, veh, color); }
inline void SET_VEHICLE_EXTRA_COLOUR_6(Vehicle veh, int color) { invoke<Void>(0x6089CDF6A57F326C, veh, color); }
inline int GET_VEHICLE_WINDOW_TINT(Vehicle veh) { return invoke<int>(0x0EE21293DAD47C95, veh); }
inline void SET_VEHICLE_WINDOW_TINT(Vehicle veh, int tint) { invoke<Void>(0x57C51E6BAD752696, veh, tint); }
inline int GET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(Vehicle veh) { return invoke<int>(0xF11BC2DD9A3E7195, veh); }
inline void SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(Vehicle veh, int index) { invoke<Void>(0x9088EB5A43FFB0A1, veh, index); }
inline const char* GET_VEHICLE_NUMBER_PLATE_TEXT(Vehicle veh) { return invoke<const char*>(0x7CE1CCB9B293020E, veh); }
inline void SET_VEHICLE_NUMBER_PLATE_TEXT(Vehicle veh, const char* text) { invoke<Void>(0x95A88F0B409CDA47, veh, text); }
inline int GET_VEHICLE_LIVERY(Vehicle veh) { return invoke<int>(0x2BB9230590DA5E8A, veh); }
inline void SET_VEHICLE_LIVERY(Vehicle veh, int livery) { invoke<Void>(0x60BF608F1B8CD1B6, veh, livery); }
inline int GET_VEHICLE_LIVERY_COUNT(Vehicle veh) { return invoke<int>(0x87B63E25A529D526, veh); }
inline BOOL IS_VEHICLE_NEON_LIGHT_ENABLED(Vehicle veh, int index) { return invoke<BOOL>(0x8C4B92553E4766A5, veh, index); }
inline void SET_VEHICLE_NEON_LIGHT_ENABLED(Vehicle veh, int index, BOOL toggle) {
    invoke<Void>(0x2AA720E4287BF269, veh, index, toggle);
}
inline void GET_VEHICLE_NEON_LIGHTS_COLOUR(Vehicle veh, int* r, int* g, int* b) {
    invoke<Void>(0x7619EEE8C886757F, veh, r, g, b);
}
inline void SET_VEHICLE_NEON_LIGHTS_COLOUR(Vehicle veh, int r, int g, int b) {
    invoke<Void>(0x8E0A582209A62695, veh, r, g, b);
}
inline int GET_VEHICLE_XENON_LIGHTS_COLOR(Vehicle veh) { return invoke<int>(0x3DFF319A831E0CDB, veh); }
inline void SET_VEHICLE_XENON_LIGHTS_COLOR(Vehicle veh, int colorIndex) { invoke<Void>(0xE41033B25D003A07, veh, colorIndex); }
inline void SET_VEHICLE_DOOR_OPEN(Vehicle veh, int doorIndex, BOOL loose, BOOL openInstantly) {
    invoke<Void>(0x7C65DAC73C35C862, veh, doorIndex, loose, openInstantly);
}
inline void SET_VEHICLE_DOOR_SHUT(Vehicle veh, int doorIndex, BOOL closeInstantly) {
    invoke<Void>(0x93D9BD300D7789E5, veh, doorIndex, closeInstantly);
}
inline void SET_VEHICLE_DOORS_SHUT(Vehicle veh, BOOL closeInstantly) { invoke<Void>(0x781B3D62BB013EF5, veh, closeInstantly); }
inline float GET_VEHICLE_DOOR_ANGLE_RATIO(Vehicle veh, int doorIndex) { return invoke<float>(0xFE3F9C29F7B32BD5, veh, doorIndex); }
inline int GET_VEHICLE_CLASS(Vehicle veh) { return invoke<int>(0x29439776AAA00A62, veh); }
inline BOOL IS_HORN_ACTIVE(Vehicle veh) { return invoke<BOOL>(0x9D6BFC12B05C6121, veh); }
inline void START_VEHICLE_HORN(Vehicle veh, int duration, Hash mode, BOOL forever) {
    invoke<Void>(0x9C8C6504B5B63D2C, veh, duration, mode, forever);
}
inline BOOL IS_THIS_MODEL_A_BIKE(Hash model) { return invoke<BOOL>(0xB50C0B0CEDC6CE84, model); }
inline BOOL IS_THIS_MODEL_A_CAR(Hash model) { return invoke<BOOL>(0x7F6DB52EEFC96DF8, model); }
inline BOOL IS_THIS_MODEL_A_QUADBIKE(Hash model) { return invoke<BOOL>(0x39DAC362EE65FA28, model); }

// Camera
inline Cam CREATE_CAM(const char* camName, BOOL active) { return invoke<Cam>(0xC3981DCE61D9E13F, camName, active); }
inline void DESTROY_CAM(Cam cam, BOOL thisScriptCheck) { invoke<Void>(0x865908C81A2C22E9, cam, thisScriptCheck); }
inline BOOL DOES_CAM_EXIST(Cam cam) { return invoke<BOOL>(0xA7A932170592B50E, cam); }
inline void SET_CAM_COORD(Cam cam, float x, float y, float z) { invoke<Void>(0x4D41783FB745E42E, cam, x, y, z); }
inline void POINT_CAM_AT_COORD(Cam cam, float x, float y, float z) { invoke<Void>(0xF75497BB865F0803, cam, x, y, z); }
inline void SET_CAM_FOV(Cam cam, float fov) { invoke<Void>(0xB13C14F66A00D047, cam, fov); }
inline void SET_CAM_ACTIVE(Cam cam, BOOL active) { invoke<Void>(0x026FB97D0A425F84, cam, active); }
inline void RENDER_SCRIPT_CAMS(BOOL render, BOOL ease, int easeTime, BOOL p3, BOOL p4) {
    invoke<Void>(0x07E5B515DB0636FC, render, ease, easeTime, p3, p4, 0);
}

// HUD & Blips
inline Blip ADD_BLIP_FOR_COORD(float x, float y, float z) { return invoke<Blip>(0x5A039BB0BCA604B6, x, y, z); }
inline void SET_BLIP_SPRITE(Blip blip, int spriteId) { invoke<Void>(0xDF735600A4696DAF, blip, spriteId); }
inline void SET_BLIP_COLOUR(Blip blip, int colour) { invoke<Void>(0x03D7FB09E75D6B7E, blip, colour); }
inline void SET_BLIP_AS_SHORT_RANGE(Blip blip, BOOL toggle) { invoke<Void>(0xBE8BE4FE60E27B72, blip, toggle); }
inline void BEGIN_TEXT_COMMAND_SET_BLIP_NAME(const char* textLabel) { invoke<Void>(0xF9113A30DE5C6670, textLabel); }
inline void ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(const char* text) { invoke<Void>(0x6C188BE134E074AA, text); }
inline void END_TEXT_COMMAND_SET_BLIP_NAME(Blip blip) { invoke<Void>(0xBC38B49BCB83BC9B, blip); }
inline BOOL DOES_BLIP_EXIST(Blip blip) { return invoke<BOOL>(0xA6DB27D19ECBB7DA, blip); }
inline const char* GET_LABEL_TEXT(const char* label) { return invoke<const char*>(0x7B5280EBA9840C72, label); }
inline void SET_TEXT_FONT(int fontType) { invoke<Void>(0x66E0276CC5F6B9DA, fontType); }
inline void SET_TEXT_SCALE(float scale, float size) { invoke<Void>(0x07C837F9A01C34C9, scale, size); }
inline void SET_TEXT_COLOUR(int r, int g, int b, int a) { invoke<Void>(0xBE6B23FFA53FB442, r, g, b, a); }
inline void SET_TEXT_CENTRE(BOOL align) { invoke<Void>(0xC02F4DBFB51D988B, align); }
inline void SET_TEXT_RIGHT_JUSTIFY(BOOL toggle) { invoke<Void>(0x6B3C4650BC8BEE47, toggle); }
inline void SET_TEXT_WRAP(float start, float end) { invoke<Void>(0x63145D9C883A1A70, start, end); }
inline void BEGIN_TEXT_COMMAND_DISPLAY_TEXT(const char* text) { invoke<Void>(0x25FBB336DF1804CB, text); }
inline void END_TEXT_COMMAND_DISPLAY_TEXT(float x, float y) { invoke<Void>(0xCD015E5BB0D96A57, x, y, 0); }
inline void BEGIN_TEXT_COMMAND_DISPLAY_HELP(const char* inputType) { invoke<Void>(0x8509B634FBE7DA11, inputType); }
inline void END_TEXT_COMMAND_DISPLAY_HELP(int shape, BOOL loop, BOOL beep, int duration) {
    invoke<Void>(0x238FFE5C7B0498A6, shape, loop, beep, duration);
}
inline void BEGIN_TEXT_COMMAND_THEFEED_POST(const char* text) { invoke<Void>(0x202709F4C58A0424, text); }
inline int END_TEXT_COMMAND_THEFEED_POST_TICKER(BOOL isImportant, BOOL bHasTokens) {
    return invoke<int>(0x2ED7843F8F801023, isImportant, bHasTokens);
}
inline void HIDE_HUD_AND_RADAR_THIS_FRAME() { invoke<Void>(0x719FF505F097FD20); }

// Graphics
inline void DRAW_RECT(float x, float y, float w, float h, int r, int g, int b, int a) {
    invoke<Void>(0x3A618A217E5154F0, x, y, w, h, r, g, b, a, FALSE);
}

// Controls / Pad
inline void DISABLE_ALL_CONTROL_ACTIONS(int padIndex) { invoke<Void>(0x5F4B6931816E599B, padIndex); }
inline BOOL IS_DISABLED_CONTROL_JUST_PRESSED(int padIndex, int control) { return invoke<BOOL>(0x91AEF906BCA88877, padIndex, control); }
inline BOOL IS_DISABLED_CONTROL_PRESSED(int padIndex, int control) { return invoke<BOOL>(0xE2587F8CBBD87B1D, padIndex, control); }
inline float GET_DISABLED_CONTROL_NORMAL(int padIndex, int control) { return invoke<float>(0x11E65974A982637C, padIndex, control); }

// Audio
inline void PLAY_SOUND_FRONTEND(int soundId, const char* audioName, const char* audioRef, BOOL p3) {
    invoke<Void>(0x67C540AA08E4A6F5, soundId, audioName, audioRef, p3);
}

// Stats (SP Money)
inline BOOL STAT_GET_INT(Hash statHash, int* outValue, int p2) { return invoke<BOOL>(0x767FBC2AC802EF3D, statHash, outValue, p2); }
inline BOOL STAT_SET_INT(Hash statHash, int value, BOOL save) { return invoke<BOOL>(0xB3271D7AB655B441, statHash, value, save); }


// Objects, Peds & Markers (2014 base-game compatible Benny's Workshop scene)
inline Object CREATE_OBJECT(Hash modelHash, float x, float y, float z, BOOL isNetwork, BOOL netMission, BOOL doorFlag) {
    return invoke<Object>(0x509D5878EB39E842, modelHash, x, y, z, isNetwork, netMission, doorFlag);
}
inline void DELETE_OBJECT(Object* obj) { invoke<Void>(0x539E0AE3E6634B9F, obj); }
inline BOOL PLACE_OBJECT_ON_GROUND_PROPERLY(Object obj) { return invoke<BOOL>(0x58A850EAEE20FAA3, obj); }
inline void SET_ENTITY_INVINCIBLE(Entity e, BOOL toggle) { invoke<Void>(0x3882114BDE571AD4, e, toggle); }
inline Ped CREATE_PED(int pedType, Hash modelHash, float x, float y, float z, float heading, BOOL isNetwork, BOOL bScriptHostPed) {
    return invoke<Ped>(0xD49F9B0955C367DE, pedType, modelHash, x, y, z, heading, isNetwork, bScriptHostPed);
}
inline void DELETE_PED(Ped* ped) { invoke<Void>(0x9614299DCB53E54B, ped); }
inline void SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(Ped ped, BOOL toggle) { invoke<Void>(0x9F8AA94D6D97BDF5, ped, toggle); }
inline void TASK_START_SCENARIO_IN_PLACE(Ped ped, const char* scenarioName, int unkDelay, BOOL playEnterAnim) {
    invoke<Void>(0x142A02425FF02BD9, ped, scenarioName, unkDelay, playEnterAnim);
}
inline void SET_VEHICLE_DOORS_LOCKED(Vehicle veh, int doorLockStatus) { invoke<Void>(0xB664292EAECF7FA6, veh, doorLockStatus); }
inline void DRAW_MARKER(int type, float x, float y, float z, float dx, float dy, float dz, float rx, float ry, float rz,
                        float sx, float sy, float sz, int r, int g, int b, int a, BOOL bob, BOOL faceCam, int p19, BOOL rotate) {
    invoke<Void>(0x28477EC23D892089, type, x, y, z, dx, dy, dz, rx, ry, rz, sx, sy, sz, r, g, b, a, bob, faceCam, p19, rotate, (const char*)nullptr, (const char*)nullptr, FALSE);
}

} // namespace Nat

// ============================================================================
// 2. CONSTANTS, COORDINATES & DATA TABLES
// ============================================================================
namespace Bennys {

// Benny's Original Motor Works (Strawberry, Los Santos) - verified from BennysMapLoader
static const Hash  DOOR_MODEL_HASH = 0xE684E276U; // lr_prop_supermod_door_01
static const float DOOR_X = -205.6828f;
static const float DOOR_Y = -1310.683f;
static const float DOOR_Z = 30.29572f;

static const float REF_INT_X = -205.8687f;
static const float REF_INT_Y = -1314.410f;
static const float REF_INT_Z = 30.47519f;

static const float BLIP_X = -205.6828f;
static const float BLIP_Y = -1310.683f;
static const float BLIP_Z = 31.29572f;

static const float SHOP_X = -211.7980f;
static const float SHOP_Y = -1324.292f;
static const float SHOP_Z = 30.37535f;
static const float SHOP_HEADING = 180.0f;

static const float EXIT_X = -205.6828f;
static const float EXIT_Y = -1303.500f;
static const float EXIT_Z = 31.29572f;
static const float EXIT_HEADING = 0.0f;

// Outside showcase bay (used automatically when mplowrider DLC is not present, e.g. 2014 Android port)
static const float OUTSIDE_BAY_X = -205.6828f;
static const float OUTSIDE_BAY_Y = -1304.800f;
static const float OUTSIDE_BAY_Z = 31.25000f;
static const float OUTSIDE_BAY_HEADING = 180.0f;

// Content changeset group hashes (Rockstar fm_deathmatch_creator / fm_race_creator swap)
static const Hash GROUP_MAP_SP_HASH = 0x578F99E2U; // GROUP_MAP_SP
static const Hash GROUP_MAP_HASH    = 0xBCC89179U; // GROUP_MAP (contains MPLOWRIDER_GTA5_CITYE_SCENTRAL_01)

// Exact 7 Lowrider IPLs for Benny's exterior, graffiti, signage, props & MLO interior
static const char* BENNYS_PRIMARY_IPL = "lr_sc1_02_interior_0_supermod_int_milo_";
static const char* BENNYS_LOWRIDER_IPLS[] = {
    "lr_sc1_02",
    "lr_sc1_02_critical_0",
    "lr_sc1_02_interior_0_supermod_int_milo_",
    "lr_sc1_02_long_0",
    "lr_sc1_02_strm_0",
    "lr_sc1_rd_critical_0",
    "lr_sc1_rd_long_0"
};

// GTA V Vehicle Mod Types
enum ModType : int {
    MOD_SPOILER = 0,
    MOD_FRONTBUMPER = 1,
    MOD_REARBUMPER = 2,
    MOD_SIDESKIRT = 3,
    MOD_EXHAUST = 4,
    MOD_FRAME = 5,
    MOD_GRILLE = 6,
    MOD_HOOD = 7,
    MOD_FENDER = 8,
    MOD_RIGHTFENDER = 9,
    MOD_ROOF = 10,
    MOD_ENGINE = 11,
    MOD_BRAKES = 12,
    MOD_TRANSMISSION = 13,
    MOD_HORNS = 14,
    MOD_SUSPENSION = 15,
    MOD_ARMOR = 16,
    MOD_TURBO = 18,
    MOD_TIRESMOKE = 20,
    MOD_XENON = 22,
    MOD_FRONTWHEELS = 23,
    MOD_BACKWHEELS = 24,
    MOD_PLATEHOLDER = 25,
    MOD_VANITYPLATES = 26,
    MOD_TRIMDESIGN = 27,
    MOD_ORNAMENTS = 28,
    MOD_DASHBOARD = 29,
    MOD_DIALDESIGN = 30,
    MOD_DOORSPEAKERS = 31,
    MOD_SEATS = 32,
    MOD_STEERINGWHEELS = 33,
    MOD_SHIFTERLEVERS = 34,
    MOD_PLAQUES = 35,
    MOD_SPEAKERS = 36,
    MOD_TRUNK = 37,
    MOD_HYDRAULICS = 38,
    MOD_ENGINEBLOCK = 39,
    MOD_AIRFILTER = 40,
    MOD_STRUTS = 41,
    MOD_ARCHCOVER = 42,
    MOD_AERIALS = 43,
    MOD_TRIM = 44,
    MOD_TANK = 45,
    MOD_WINDOWS = 46,
    MOD_LIVERY = 48
};

struct ColorEntry {
    const char* name;
    int id;
    int price;
};

static const ColorEntry COLORS_CLASSIC[] = {
    {"Black", 0, 500}, {"Graphite", 1, 500}, {"Black Steel", 2, 500}, {"Dark Steel", 3, 500},
    {"Silver", 4, 500}, {"Bluish Silver", 5, 500}, {"Rolled Steel", 6, 500}, {"Shadow Silver", 7, 500},
    {"Stone Silver", 8, 500}, {"Midnight Silver", 9, 500}, {"Cast Iron Silver", 10, 500}, {"Anthracite Black", 11, 500},
    {"Red", 27, 750}, {"Torino Red", 28, 750}, {"Formula Red", 29, 750}, {"Lava Red", 150, 800},
    {"Blaze Red", 30, 750}, {"Grace Red", 31, 750}, {"Garnet Red", 32, 750}, {"Sunset Red", 33, 750},
    {"Cabernet Red", 34, 750}, {"Wine Red", 143, 800}, {"Candy Red", 35, 800}, {"Hot Pink", 135, 900},
    {"Pfister Pink", 137, 900}, {"Salmon Pink", 136, 900}, {"Sunrise Orange", 36, 750}, {"Orange", 38, 750},
    {"Bright Orange", 138, 850}, {"Gold", 99, 1000}, {"Bronze", 90, 750}, {"Yellow", 88, 750},
    {"Race Yellow", 89, 750}, {"Dew Yellow", 91, 750}, {"Dark Green", 49, 750}, {"Racing Green", 50, 750},
    {"Sea Green", 51, 750}, {"Olive Green", 52, 750}, {"Bright Green", 53, 750}, {"Gasoline Green", 54, 750},
    {"Lime Green", 92, 850}, {"Midnight Blue", 141, 800}, {"Galaxy Blue", 61, 750}, {"Dark Blue", 62, 750},
    {"Saxon Blue", 63, 750}, {"Blue", 64, 750}, {"Mariner Blue", 65, 750}, {"Harbor Blue", 66, 750},
    {"Diamond Blue", 67, 800}, {"Surf Blue", 68, 800}, {"Nautical Blue", 69, 750}, {"Racing Blue", 73, 800},
    {"Ultra Blue", 70, 850}, {"Light Blue", 74, 750}, {"Chocolate Brown", 96, 650}, {"Bison Brown", 101, 650},
    {"Creek Brown", 95, 650}, {"Feltzer Brown", 94, 650}, {"Maple Brown", 97, 650}, {"Beechwood Brown", 103, 650},
    {"Sienna Brown", 104, 650}, {"Saddle Brown", 98, 650}, {"Moss Brown", 100, 650}, {"Woodbeech Brown", 102, 650},
    {"Straw Brown", 99, 650}, {"Sandy Brown", 105, 650}, {"Bleached Brown", 106, 650}, {"Schafter Purple", 71, 850},
    {"Spinnaker Purple", 72, 850}, {"Midnight Purple", 142, 900}, {"Bright Purple", 145, 950}, {"Cream", 107, 650},
    {"Ice White", 111, 750}, {"Frost White", 112, 750}
};

static const ColorEntry COLORS_MATTE[] = {
    {"Matte Black", 12, 1200}, {"Matte Gray", 13, 1200}, {"Matte Light Gray", 14, 1200},
    {"Matte Ice White", 131, 1350}, {"Matte Blue", 83, 1350}, {"Matte Dark Blue", 82, 1350},
    {"Matte Midnight Blue", 84, 1350}, {"Matte Midnight Purple", 149, 1500}, {"Matte Schafter Purple", 148, 1500},
    {"Matte Red", 39, 1350}, {"Matte Dark Red", 40, 1350}, {"Matte Orange", 41, 1350},
    {"Matte Yellow", 42, 1350}, {"Matte Lime Green", 55, 1350}, {"Matte Green", 128, 1350},
    {"Matte Forest Green", 151, 1350}, {"Matte Foliage Green", 155, 1350}, {"Matte Olive Drab", 152, 1350},
    {"Matte Dark Earth", 153, 1350}, {"Matte Desert Tan", 154, 1350}
};

static const ColorEntry COLORS_METALS[] = {
    {"Brushed Steel", 117, 2500}, {"Brushed Black Steel", 118, 2800},
    {"Brushed Aluminum", 119, 2500}, {"Pure Gold", 158, 5000},
    {"Brushed Gold", 159, 5500}, {"Chrome", 120, 7500}
};

struct RgbEntry {
    const char* name;
    int r, g, b;
    int price;
};

static const RgbEntry NEON_AND_SMOKE_COLORS[] = {
    {"White", 222, 222, 255, 1500},
    {"Blue", 2, 21, 255, 1500},
    {"Electric Blue", 3, 83, 255, 1800},
    {"Mint Green", 0, 255, 140, 1800},
    {"Lime Green", 94, 255, 1, 1800},
    {"Yellow", 255, 255, 0, 1500},
    {"Golden Shower", 255, 150, 5, 1800},
    {"Orange", 255, 62, 0, 1800},
    {"Red", 255, 1, 1, 1500},
    {"Pony Pink", 255, 50, 100, 2000},
    {"Hot Pink", 255, 5, 190, 2000},
    {"Purple", 35, 1, 255, 2000},
    {"Blacklight", 15, 3, 255, 2500},
    {"Black (Smoke)", 20, 20, 20, 1500}
};

struct XenonEntry {
    const char* name;
    int id;
    int price;
};

static const XenonEntry XENON_COLORS[] = {
    {"Default Xenon", -1, 0},
    {"White", 0, 1500}, {"Blue", 1, 2000}, {"Electric Blue", 2, 2000},
    {"Mint Green", 3, 2000}, {"Lime Green", 4, 2000}, {"Yellow", 5, 2000},
    {"Golden Shower", 6, 2000}, {"Orange", 7, 2000}, {"Red", 8, 2500},
    {"Pony Pink", 9, 2500}, {"Hot Pink", 10, 2500}, {"Purple", 11, 2500},
    {"Blacklight", 12, 3000}
};

struct WheelCat {
    const char* name;
    int wheelType;
};

static const WheelCat WHEEL_CATEGORIES[] = {
    {"Benny's Originals", 8},
    {"Benny's Bespoke", 9},
    {"Lowrider", 2},
    {"Sport", 0},
    {"Muscle", 1},
    {"SUV", 3},
    {"Offroad", 4},
    {"Tuner", 5},
    {"High End", 7},
    {"Street", 11},
    {"Track", 12},
    {"Open Wheel", 10}
};

struct UpgradeEntry {
    const char* baseModel;
    const char* targetModel;
    const char* displayName;
    int price;
};

static const UpgradeEntry BENNYS_UPGRADES[] = {
    {"banshee",    "banshee2",   "Bravado Banshee 900R",               565000},
    {"brioso2",    "brioso3",    "Grotti Brioso 300 Widebody",         585000},
    {"buccaneer",  "buccaneer2", "Albany Buccaneer Custom",            390000},
    {"chino",      "chino2",     "Vapid Chino Custom",                 180000},
    {"comet2",     "comet3",     "Pfister Comet Retro Custom",         645000},
    {"diablous",   "diablous2",  "Principe Diabolus Custom",           245000},
    {"elegy2",     "elegy",      "Annis Elegy Retro Custom",           904000},
    {"faction",    "faction2",   "Willard Faction Custom",             335000},
    {"faction",    "faction3",   "Willard Faction Custom Donk",        695000},
    {"faction2",   "faction3",   "Willard Faction Custom Donk",        695000},
    {"fcr",        "fcr2",       "Pegassi FCR 1000 Custom",            196000},
    {"gauntlet3",  "gauntlet5",  "Bravado Gauntlet Classic Custom",    815000},
    {"glendale",   "glendale2",  "Benefactor Glendale Custom",         520000},
    {"italigtb",   "italigtb2",  "Progen Itali GTB Custom",            495000},
    {"manana",     "manana2",    "Albany Manana Custom",               925000},
    {"minivan",    "minivan2",   "Vapid Minivan Custom",               330000},
    {"moonbeam",   "moonbeam2",  "Declasse Moonbeam Custom",           370000},
    {"nero",       "nero2",      "Truffade Nero Custom",               605000},
    {"peyote",     "peyote3",    "Vapid Peyote Custom",                620000},
    {"primo",      "primo2",     "Albany Primo Custom",                400000},
    {"sabregt",    "sabregt2",   "Declasse Sabre Turbo Custom",        490000},
    {"sentinel3",  "sentinel4",  "Ubermacht Sentinel Classic Widebody",700000},
    {"slamvan",    "slamvan3",   "Vapid Slamvan Custom",               415000},
    {"specter",    "specter2",   "Dewbauchee Specter Custom",          252000},
    {"sultan",     "sultanrs",   "Karin Sultan RS",                    795000},
    {"tenf",       "tenf2",      "Obey 10F Widebody",                  575000},
    {"tornado",    "tornado5",   "Declasse Tornado Custom",            375000},
    {"tornado2",   "tornado5",   "Declasse Tornado Custom",            375000},
    {"tornado3",   "tornado5",   "Declasse Tornado Custom",            375000},
    {"virgo3",     "virgo2",     "Dundreary Virgo Classic Custom",     240000},
    {"voodoo2",    "voodoo",     "Declasse Voodoo Custom",             420000},
    {"weevil",     "weevil2",    "BF Weevil Custom",                   980000},
    {"yosemite",   "yosemite3",  "Declasse Yosemite Rancher",          700000},
    {"youga2",     "youga3",     "Bravado Youga Classic 4x4",         1288000}
};

static const char* HORN_NAMES[] = {
    "Truck Horn", "Cop Horn", "Clown Horn", "Musical Horn 1", "Musical Horn 2",
    "Musical Horn 3", "Musical Horn 4", "Musical Horn 5", "Sad Trombone",
    "Classical Horn 1", "Classical Horn 2", "Classical Horn 3", "Classical Horn 4",
    "Classical Horn 5", "Classical Horn 6", "Classical Horn 7",
    "Scale - Do", "Scale - Re", "Scale - Mi", "Scale - Fa", "Scale - Sol",
    "Scale - La", "Scale - Ti", "Scale - Do (High)",
    "Jazz Horn 1", "Jazz Horn 2", "Jazz Horn 3", "Jazz Horn Loop",
    "Star Spangled Banner 1", "Star Spangled Banner 2", "Star Spangled Banner 3", "Star Spangled Banner 4",
    "Classical Horn Loop 1", "Classical Horn 8", "Classical Horn Loop 2",
    "Halloween Loop 1", "Halloween Loop 2", "San Andreas Loop", "Liberty City Loop",
    "Festive Loop 1", "Festive Loop 2", "Festive Loop 3"
};

static const char* PLATE_NAMES[] = {
    "Blue on White 1", "Yellow on Black", "Yellow on Blue",
    "Blue on White 2", "Blue on White 3", "Yankton"
};

static const char* TINT_NAMES[] = {
    "None", "Pure Black", "Dark Smoke", "Light Smoke", "Stock", "Limo", "Green"
};
static const int TINT_IDS[] = { 0, 1, 2, 3, 4, 5, 6 };

// ============================================================================
// 3. HELPER UTILITIES
// ============================================================================
inline float Dist3D(const Vector3& a, float bx, float by, float bz) {
    float dx = a.x - bx;
    float dy = a.y - by;
    float dz = a.z - bz;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

inline void ShowNotification(const std::string& msg) {
    Nat::BEGIN_TEXT_COMMAND_THEFEED_POST("STRING");
    Nat::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(msg.c_str());
    Nat::END_TEXT_COMMAND_THEFEED_POST_TICKER(FALSE, TRUE);
}

inline void ShowHelpText(const char* msg) {
    Nat::BEGIN_TEXT_COMMAND_DISPLAY_HELP("STRING");
    Nat::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(msg);
    Nat::END_TEXT_COMMAND_DISPLAY_HELP(0, FALSE, FALSE, -1);
}

inline std::string FormatMoney(int amount) {
    if (amount <= 0) return "FREE";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "$%d", amount);
    std::string raw(buf);
    std::string out = "$";
    std::string digits = raw.substr(1);
    int n = (int)digits.size();
    for (int i = 0; i < n; ++i) {
        if (i > 0 && (n - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out;
}

inline std::string SafeLabel(const char* rawLabel, const std::string& fallback) {
    if (!rawLabel || rawLabel[0] == '\0') return fallback;
    const char* txt = Nat::GET_LABEL_TEXT(rawLabel);
    if (!txt || txt[0] == '\0' || std::strcmp(txt, "NULL") == 0) return fallback;
    return std::string(txt);
}

inline Hash GetPlayerMoneyStat() {
    Hash model = Nat::GET_ENTITY_MODEL(Nat::PLAYER_PED_ID());
    if (model == Nat::GET_HASH_KEY("player_zero")) return Nat::GET_HASH_KEY("SP0_TOTAL_CASH");
    if (model == Nat::GET_HASH_KEY("player_one"))  return Nat::GET_HASH_KEY("SP1_TOTAL_CASH");
    if (model == Nat::GET_HASH_KEY("player_two"))  return Nat::GET_HASH_KEY("SP2_TOTAL_CASH");
    return 0;
}

inline bool TryChargeMoney(int price) {
    if (price <= 0) return true;
    Hash stat = GetPlayerMoneyStat();
    if (stat == 0) return true; // Non-protagonist / Director mode: free
    int cash = 0;
    if (!Nat::STAT_GET_INT(stat, &cash, -1)) return true;
    if (cash < price) {
        Nat::PLAY_SOUND_FRONTEND(-1, "ERROR", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
        ShowNotification("~r~Not enough cash!~s~ Need " + FormatMoney(price));
        return false;
    }
    Nat::STAT_SET_INT(stat, cash - price, TRUE);
    return true;
}

inline int EstimateModPrice(int modType, int modIdx) {
    if (modIdx < 0) return 0; // Stock
    switch (modType) {
        case MOD_ARMOR:        return (modIdx + 1) * 7500;
        case MOD_BRAKES:       return (modIdx + 1) * 5000;
        case MOD_ENGINE:       return (modIdx + 1) * 8500;
        case MOD_TRANSMISSION: return (modIdx + 1) * 7000;
        case MOD_SUSPENSION:   return (modIdx + 1) * 3500;
        case MOD_HYDRAULICS:   return 15000 + modIdx * 10000;
        case MOD_LIVERY:       return 4500 + modIdx * 750;
        default:               return 1200 + modIdx * 450;
    }
}

// ============================================================================
// 4. DUAL-MODE MAP LOADER, GARAGE DOOR & BUILT-IN BENNY'S WORKSHOP SCENE
//    - Mode A (mplowrider installed): One-shot zero-flicker IPL/interior loader + door controller
//    - Mode B (2014 / Android port without mplowrider): Built-in Benny's workshop props,
//      mechanic NPC, custom lowrider showcase car, floodlights & golden drive-in bay marker
// ============================================================================
struct MapManager {
    enum LoadStage {
        STAGE_WAIT_GAMEPLAY = 0,
        STAGE_RUN_ON_ENTER_MP,
        STAGE_VERIFY_AFTER_MP,
        STAGE_VERIFY_AFTER_CHANGESET,
        STAGE_DONE
    };

    LoadStage loadStage = STAGE_WAIT_GAMEPLAY;
    bool interiorActivated = false;
    bool interiorPinned = false;
    bool doorModelRequested = false;
    bool doorCurrentlyOpen = false;
    bool doorUnstreamedUnlocked = false;
    bool sceneSpawned = false;
    int  interiorId = 0;
    Blip bennysBlip = 0;
    Hash doorSystemHash = 0;
    int  gameplayReadyAt = 0;
    int  stageWaitUntil = 0;
    int  nextDoorUpdateAt = 0;
    int  nextInteriorCheckAt = 0;

    std::vector<Object> sceneProps;
    Ped mechanicPed = 0;
    Vehicle showcaseVeh = 0;

    void EnsureBlip() {
        if (!Nat::DOES_BLIP_EXIST(bennysBlip)) {
            bennysBlip = Nat::ADD_BLIP_FOR_COORD(BLIP_X, BLIP_Y, BLIP_Z);
            Nat::SET_BLIP_SPRITE(bennysBlip, 446); // Benny's Original Motor Works
            Nat::SET_BLIP_COLOUR(bennysBlip, 5);   // Yellow/Gold
            Nat::SET_BLIP_AS_SHORT_RANGE(bennysBlip, TRUE);
            Nat::BEGIN_TEXT_COMMAND_SET_BLIP_NAME("STRING");
            Nat::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME("Benny's Original Motor Works");
            Nat::END_TEXT_COMMAND_SET_BLIP_NAME(bennysBlip);
        }
    }

    int ProbeBennysInterior() {
        int refId = Nat::GET_INTERIOR_AT_COORDS(REF_INT_X, REF_INT_Y, REF_INT_Z);
        int shopId = Nat::GET_INTERIOR_AT_COORDS(SHOP_X, SHOP_Y, SHOP_Z);
        int chosen = (refId != 0) ? refId : shopId;
        if (chosen != 0 && Nat::IS_VALID_INTERIOR(chosen)) return chosen;
        return 0;
    }

    bool IsBennysInteriorActive() {
        if (interiorId != 0 && Nat::IS_VALID_INTERIOR(interiorId)) return true;
        if (Nat::IS_IPL_ACTIVE(BENNYS_PRIMARY_IPL) != FALSE) return true;
        return ProbeBennysInterior() != 0;
    }

    void RequestAllBennysIplsOnce() {
        const size_t count = sizeof(BENNYS_LOWRIDER_IPLS) / sizeof(BENNYS_LOWRIDER_IPLS[0]);
        for (size_t i = 0; i < count; ++i) {
            if (!Nat::IS_IPL_ACTIVE(BENNYS_LOWRIDER_IPLS[i])) {
                Nat::REQUEST_IPL(BENNYS_LOWRIDER_IPLS[i]);
            }
        }
    }

    void ActivateInterior(int id) {
        if (id == 0 || !Nat::IS_VALID_INTERIOR(id)) return;
        Nat::DISABLE_INTERIOR(id, FALSE);
        Nat::SET_INTERIOR_ACTIVE(id, TRUE);
        Nat::PIN_INTERIOR_IN_MEMORY(id);
        Nat::REFRESH_INTERIOR(id);
        interiorId = id;
        interiorActivated = true;
        interiorPinned = true;
    }

    void StepMapLoader(int now) {
        if (loadStage == STAGE_DONE) return;
        if (Nat::GET_IS_LOADING_SCREEN_ACTIVE() || Nat::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
        if (!Nat::IS_PLAYER_PLAYING(Nat::PLAYER_ID())) return;

        if (loadStage == STAGE_WAIT_GAMEPLAY) {
            if (gameplayReadyAt == 0) {
                gameplayReadyAt = now + 3000;
                return;
            }
            if (now < gameplayReadyAt) return;
            loadStage = STAGE_RUN_ON_ENTER_MP;
        }

        if (loadStage == STAGE_RUN_ON_ENTER_MP) {
            // If mplowrider isn't installed in this game folder (e.g. 2014 Android port),
            // skip MP map swap cleanly so Story Mode stays untouched and flicker-free
            if (!Nat::IS_MODEL_IN_CDIMAGE(DOOR_MODEL_HASH) && !IsBennysInteriorActive()) {
                loadStage = STAGE_DONE;
                return;
            }
            if (IsBennysInteriorActive()) {
                RequestAllBennysIplsOnce();
                int id = ProbeBennysInterior();
                if (id != 0) ActivateInterior(id);
                loadStage = STAGE_DONE;
                return;
            }
            Nat::SET_INSTANCE_PRIORITY_MODE(1);
            Nat::ON_ENTER_MP();
            RequestAllBennysIplsOnce();
            stageWaitUntil = now + 3500;
            loadStage = STAGE_VERIFY_AFTER_MP;
            return;
        }

        if (loadStage == STAGE_VERIFY_AFTER_MP) {
            if (now < stageWaitUntil) return;
            if (IsBennysInteriorActive()) {
                RequestAllBennysIplsOnce();
                int id = ProbeBennysInterior();
                if (id != 0) ActivateInterior(id);
                loadStage = STAGE_DONE;
                return;
            }
            Nat::REVERT_CONTENT_CHANGESET_GROUP_FOR_ALL(GROUP_MAP_SP_HASH);
            Nat::EXECUTE_CONTENT_CHANGESET_GROUP_FOR_ALL(GROUP_MAP_HASH);
            Nat::SET_INSTANCE_PRIORITY_MODE(1);
            RequestAllBennysIplsOnce();
            stageWaitUntil = now + 3500;
            loadStage = STAGE_VERIFY_AFTER_CHANGESET;
            return;
        }

        if (loadStage == STAGE_VERIFY_AFTER_CHANGESET) {
            if (now < stageWaitUntil) return;
            RequestAllBennysIplsOnce();
            int id = ProbeBennysInterior();
            if (id != 0) ActivateInterior(id);
            loadStage = STAGE_DONE;
        }
    }

    bool LoadModelSync(Hash model, int timeoutMs = 400) {
        if (!Nat::IS_MODEL_IN_CDIMAGE(model) || !Nat::IS_MODEL_VALID(model)) return false;
        Nat::REQUEST_MODEL(model);
        int deadline = Nat::GET_GAME_TIMER() + timeoutMs;
        while (!Nat::HAS_MODEL_LOADED(model) && Nat::GET_GAME_TIMER() < deadline) {
            WAIT(0);
        }
        return Nat::HAS_MODEL_LOADED(model) != FALSE;
    }

    void SpawnWorkshopProp(const char* modelName, float x, float y, float z, float heading) {
        Hash h = Nat::GET_HASH_KEY(modelName);
        if (!LoadModelSync(h, 300)) return;
        Object obj = Nat::CREATE_OBJECT(h, x, y, z, FALSE, FALSE, FALSE);
        if (Nat::DOES_ENTITY_EXIST(obj)) {
            Nat::SET_ENTITY_HEADING(obj, heading);
            Nat::PLACE_OBJECT_ON_GROUND_PROPERLY(obj);
            Nat::FREEZE_ENTITY_POSITION(obj, TRUE);
            Nat::SET_ENTITY_INVINCIBLE(obj, TRUE);
            sceneProps.push_back(obj);
        }
        Nat::SET_MODEL_AS_NO_LONGER_NEEDED(h);
    }

    void SpawnBuiltInWorkshopScene() {
        if (sceneSpawned) return;
        sceneSpawned = true;

        // Verified 2014 base-game garage props styled around Benny's Strawberry bay
        SpawnWorkshopProp("prop_toolchest_01",  -209.20f, -1308.60f, 31.25f, 180.0f);
        SpawnWorkshopProp("prop_toolchest_02",  -202.10f, -1308.60f, 31.25f, 180.0f);
        SpawnWorkshopProp("prop_compressor_01", -210.40f, -1308.40f, 31.25f, 150.0f);
        SpawnWorkshopProp("prop_carcreeper",    -208.30f, -1306.80f, 31.25f, 40.0f);
        SpawnWorkshopProp("prop_carjack",       -203.10f, -1306.90f, 31.25f, 210.0f);
        SpawnWorkshopProp("prop_wheel_01",      -201.40f, -1307.90f, 31.25f, 15.0f);
        SpawnWorkshopProp("prop_wheel_02",      -201.85f, -1307.50f, 31.25f, 65.0f);
        SpawnWorkshopProp("prop_worklight_01a", -209.60f, -1303.20f, 31.25f, 225.0f);
        SpawnWorkshopProp("prop_worklight_01a", -201.80f, -1303.20f, 31.25f, 135.0f);
        SpawnWorkshopProp("prop_boombox_01",    -202.10f, -1308.60f, 32.15f, 170.0f);

        // Benny's Mechanic NPC standing beside the bay
        Hash mechHash = Nat::GET_HASH_KEY("s_m_y_xmech_01");
        if (!Nat::IS_MODEL_IN_CDIMAGE(mechHash)) mechHash = Nat::GET_HASH_KEY("s_m_m_autoshop_01");
        if (LoadModelSync(mechHash, 400)) {
            mechanicPed = Nat::CREATE_PED(26, mechHash, -208.60f, -1305.40f, 31.25f, 255.0f, FALSE, FALSE);
            if (Nat::DOES_ENTITY_EXIST(mechanicPed)) {
                Nat::SET_ENTITY_INVINCIBLE(mechanicPed, TRUE);
                Nat::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(mechanicPed, TRUE);
                Nat::FREEZE_ENTITY_POSITION(mechanicPed, TRUE);
                Nat::TASK_START_SCENARIO_IN_PLACE(mechanicPed, "WORLD_HUMAN_CLIPBOARD", 0, TRUE);
            }
            Nat::SET_MODEL_AS_NO_LONGER_NEEDED(mechHash);
        }

        // Parked classic lowrider showcase car outside Benny's driveway (2014 base-game vehicle)
        Hash carHash = Nat::GET_HASH_KEY("buccaneer");
        if (!Nat::IS_MODEL_IN_CDIMAGE(carHash)) carHash = Nat::GET_HASH_KEY("tornado");
        if (LoadModelSync(carHash, 500)) {
            showcaseVeh = Nat::CREATE_VEHICLE(carHash, -198.40f, -1303.40f, 31.25f, 255.0f, FALSE, FALSE);
            if (Nat::DOES_ENTITY_EXIST(showcaseVeh)) {
                Nat::SET_VEHICLE_ON_GROUND_PROPERLY(showcaseVeh);
                Nat::SET_VEHICLE_MOD_KIT(showcaseVeh, 0);
                Nat::SET_VEHICLE_COLOURS(showcaseVeh, 37, 28);
                Nat::SET_VEHICLE_EXTRA_COLOURS(showcaseVeh, 88, 158);
                Nat::SET_VEHICLE_WHEEL_TYPE(showcaseVeh, 2); // Lowrider wheels
                Nat::SET_VEHICLE_MOD(showcaseVeh, MOD_FRONTWHEELS, 0, TRUE);
                for (int i = 0; i < 4; ++i) Nat::SET_VEHICLE_NEON_LIGHT_ENABLED(showcaseVeh, i, TRUE);
                Nat::SET_VEHICLE_NEON_LIGHTS_COLOUR(showcaseVeh, 255, 190, 0);
                Nat::SET_VEHICLE_DOORS_LOCKED(showcaseVeh, 2);
                Nat::SET_ENTITY_INVINCIBLE(showcaseVeh, TRUE);
                Nat::FREEZE_ENTITY_POSITION(showcaseVeh, TRUE);
            }
            Nat::SET_MODEL_AS_NO_LONGER_NEEDED(carHash);
        }
    }

    void CleanupBuiltInWorkshopScene() {
        if (!sceneSpawned) return;
        for (size_t i = 0; i < sceneProps.size(); ++i) {
            Object obj = sceneProps[i];
            if (Nat::DOES_ENTITY_EXIST(obj)) {
                Nat::SET_ENTITY_AS_MISSION_ENTITY(obj, TRUE, TRUE);
                Nat::DELETE_OBJECT(&obj);
            }
        }
        sceneProps.clear();
        if (Nat::DOES_ENTITY_EXIST(mechanicPed)) {
            Nat::SET_ENTITY_AS_MISSION_ENTITY(mechanicPed, TRUE, TRUE);
            Nat::DELETE_PED(&mechanicPed);
        }
        mechanicPed = 0;
        if (Nat::DOES_ENTITY_EXIST(showcaseVeh)) {
            Nat::SET_ENTITY_AS_MISSION_ENTITY(showcaseVeh, TRUE, TRUE);
            Nat::DELETE_VEHICLE(&showcaseVeh);
        }
        showcaseVeh = 0;
        sceneSpawned = false;
    }

    void MaintainGarageDoor(const Vector3& playerPos, bool inShopMenu, int now) {
        if (!Nat::IS_MODEL_IN_CDIMAGE(DOOR_MODEL_HASH)) return;
        if (now < nextDoorUpdateAt) return;
        nextDoorUpdateAt = now + 50;

        float distToDoor = Dist3D(playerPos, DOOR_X, DOOR_Y, DOOR_Z);
        if (distToDoor < 40.0f && !doorModelRequested) {
            Nat::REQUEST_MODEL(DOOR_MODEL_HASH);
            doorModelRequested = true;
        } else if (distToDoor > 55.0f && doorModelRequested) {
            Nat::SET_MODEL_AS_NO_LONGER_NEEDED(DOOR_MODEL_HASH);
            doorModelRequested = false;
            doorUnstreamedUnlocked = false;
        }
        if (distToDoor > 65.0f) return;

        Ped ped = Nat::PLAYER_PED_ID();
        bool inVeh = (Nat::IS_PED_IN_ANY_VEHICLE(ped, FALSE) != FALSE);
        bool horn = false;
        if (inVeh) {
            Vehicle v = Nat::GET_VEHICLE_PED_IS_IN(ped, FALSE);
            if (Nat::DOES_ENTITY_EXIST(v)) horn = (Nat::IS_HORN_ACTIVE(v) != FALSE);
        }

        bool shouldOpen = !inShopMenu && ((distToDoor < 18.0f && inVeh) || (distToDoor < 14.0f && horn) || distToDoor < 7.0f);

        if (distToDoor < 35.0f && !doorUnstreamedUnlocked) {
            Nat::SET_LOCKED_UNSTREAMED_IN_DOOR_OF_TYPE(DOOR_MODEL_HASH, DOOR_X, DOOR_Y, DOOR_Z, FALSE, 0.0f, 50.0f, 0.0f);
            doorUnstreamedUnlocked = true;
        } else if (shouldOpen != doorCurrentlyOpen) {
            Nat::SET_LOCKED_UNSTREAMED_IN_DOOR_OF_TYPE(DOOR_MODEL_HASH, DOOR_X, DOOR_Y, DOOR_Z, shouldOpen ? FALSE : TRUE, 0.0f, 50.0f, 0.0f);
        }

        if (doorSystemHash == 0 || !Nat::IS_DOOR_REGISTERED_WITH_SYSTEM(doorSystemHash)) {
            Hash existingHash = 0;
            if (Nat::DOOR_SYSTEM_FIND_EXISTING_DOOR(DOOR_X, DOOR_Y, DOOR_Z, DOOR_MODEL_HASH, &existingHash) && existingHash != 0) {
                doorSystemHash = existingHash;
            } else if (distToDoor < 30.0f && Nat::HAS_MODEL_LOADED(DOOR_MODEL_HASH)) {
                Hash fallbackHash = Nat::GET_HASH_KEY("bennys_sp_main_door");
                Nat::ADD_DOOR_TO_SYSTEM(fallbackHash, DOOR_MODEL_HASH, DOOR_X, DOOR_Y, DOOR_Z, FALSE, FALSE, TRUE);
                Nat::DOOR_SYSTEM_SET_AUTOMATIC_DISTANCE(fallbackHash, 18.0f, FALSE, TRUE);
                doorSystemHash = fallbackHash;
            }
        }

        if (doorSystemHash != 0 && Nat::DOOR_SYSTEM_GET_IS_PHYSICS_LOADED(doorSystemHash)) {
            if (shouldOpen && !doorCurrentlyOpen) {
                Nat::DOOR_SYSTEM_SET_DOOR_STATE(doorSystemHash, 0, FALSE, TRUE);
                Nat::DOOR_SYSTEM_SET_OPEN_RATIO(doorSystemHash, 1.0f, FALSE, TRUE);
                Nat::DOOR_SYSTEM_SET_HOLD_OPEN(doorSystemHash, TRUE);
                doorCurrentlyOpen = true;
            } else if (!shouldOpen && doorCurrentlyOpen && (inShopMenu || distToDoor > 20.0f)) {
                Nat::DOOR_SYSTEM_SET_HOLD_OPEN(doorSystemHash, FALSE);
                Nat::DOOR_SYSTEM_SET_OPEN_RATIO(doorSystemHash, 0.0f, FALSE, TRUE);
                Nat::DOOR_SYSTEM_SET_DOOR_STATE(doorSystemHash, 1, FALSE, TRUE);
                doorCurrentlyOpen = false;
            }
        }
    }

    void UpdateNearShop(const Vector3& playerPos, bool inShopMenu) {
        int now = Nat::GET_GAME_TIMER();
        EnsureBlip();
        StepMapLoader(now);

        float distToShop = Dist3D(playerPos, OUTSIDE_BAY_X, OUTSIDE_BAY_Y, OUTSIDE_BAY_Z);

        if (distToShop < 120.0f) {
            if (now >= nextInteriorCheckAt) {
                nextInteriorCheckAt = now + 1000;
                int id = ProbeBennysInterior();
                if (id != 0 && (!interiorActivated || interiorId != id)) {
                    ActivateInterior(id);
                }
            }
        } else if (distToShop > 200.0f && interiorPinned && Nat::IS_VALID_INTERIOR(interiorId)) {
            Nat::UNPIN_INTERIOR(interiorId);
            interiorPinned = false;
            interiorActivated = false;
        }

        // If real mplowrider interior is NOT present, manage our lightweight 2014-compatible Benny's scene
        if (loadStage == STAGE_DONE && !IsBennysInteriorActive()) {
            if (distToShop < 80.0f && !sceneSpawned) {
                SpawnBuiltInWorkshopScene();
            } else if (distToShop > 115.0f && sceneSpawned) {
                CleanupBuiltInWorkshopScene();
            }
            // Draw golden Benny's Drive-In Marker outside the bay when not in menu
            if (!inShopMenu && distToShop < 50.0f) {
                Nat::DRAW_MARKER(1, OUTSIDE_BAY_X, OUTSIDE_BAY_Y, OUTSIDE_BAY_Z - 1.05f,
                                 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                 3.8f, 3.8f, 0.9f, 255, 195, 20, 165, FALSE, FALSE, 2, FALSE);
            }
        }

        MaintainGarageDoor(playerPos, inShopMenu, now);
    }
};

// ============================================================================
// 5. PREVIEW CAMERA CONTROLLER
// ============================================================================
enum CamPreset {
    CAM_DEFAULT = 0,
    CAM_FRONT,
    CAM_REAR,
    CAM_ENGINE_BAY,
    CAM_INTERIOR,
    CAM_DASH_DIALS,
    CAM_DOOR_SPEAKER,
    CAM_TRUNK,
    CAM_WHEELS,
    CAM_SIDE,
    CAM_ROOF
};

struct ShopCamera {
    Cam cam = 0;
    float orbitAngle = 35.0f;
    float orbitDist = 4.6f;
    float orbitHeight = 1.2f;
    float lookZ = 0.35f;
    CamPreset currentPreset = CAM_DEFAULT;

    void Start(Vehicle veh) {
        if (!Nat::DOES_CAM_EXIST(cam)) {
            cam = Nat::CREATE_CAM("DEFAULT_SCRIPTED_CAMERA", TRUE);
        }
        SetPreset(CAM_DEFAULT, veh);
        Nat::SET_CAM_ACTIVE(cam, TRUE);
        Nat::RENDER_SCRIPT_CAMS(TRUE, TRUE, 600, TRUE, FALSE);
    }

    void Stop() {
        if (Nat::DOES_CAM_EXIST(cam)) {
            Nat::RENDER_SCRIPT_CAMS(FALSE, TRUE, 500, TRUE, FALSE);
            Nat::SET_CAM_ACTIVE(cam, FALSE);
            Nat::DESTROY_CAM(cam, FALSE);
            cam = 0;
        }
    }

    void SetPreset(CamPreset preset, Vehicle veh) {
        currentPreset = preset;
        switch (preset) {
            case CAM_DEFAULT:      orbitAngle = 35.0f;  orbitDist = 4.6f; orbitHeight = 1.25f; lookZ = 0.35f; break;
            case CAM_FRONT:        orbitAngle = 12.0f;  orbitDist = 3.8f; orbitHeight = 0.85f; lookZ = 0.25f; break;
            case CAM_REAR:         orbitAngle = 165.0f; orbitDist = 3.9f; orbitHeight = 0.95f; lookZ = 0.30f; break;
            case CAM_ENGINE_BAY:   orbitAngle = 15.0f;  orbitDist = 2.7f; orbitHeight = 1.55f; lookZ = 0.35f; break;
            case CAM_INTERIOR:     orbitAngle = 62.0f;  orbitDist = 2.1f; orbitHeight = 1.05f; lookZ = 0.45f; break;
            case CAM_DASH_DIALS:   orbitAngle = 72.0f;  orbitDist = 1.75f;orbitHeight = 0.95f; lookZ = 0.48f; break;
            case CAM_DOOR_SPEAKER: orbitAngle = 80.0f;  orbitDist = 2.4f; orbitHeight = 0.80f; lookZ = 0.25f; break;
            case CAM_TRUNK:        orbitAngle = 175.0f; orbitDist = 2.8f; orbitHeight = 1.35f; lookZ = 0.35f; break;
            case CAM_WHEELS:       orbitAngle = 75.0f;  orbitDist = 3.1f; orbitHeight = 0.45f; lookZ = -0.15f; break;
            case CAM_SIDE:         orbitAngle = 88.0f;  orbitDist = 4.5f; orbitHeight = 0.95f; lookZ = 0.25f; break;
            case CAM_ROOF:         orbitAngle = 40.0f;  orbitDist = 4.2f; orbitHeight = 2.25f; lookZ = 0.50f; break;
        }
        Update(veh, 0.0f);
    }

    void Update(Vehicle veh, float deltaYaw) {
        if (!Nat::DOES_CAM_EXIST(cam) || !Nat::DOES_ENTITY_EXIST(veh)) return;
        orbitAngle += deltaYaw;
        if (orbitAngle > 360.0f) orbitAngle -= 360.0f;
        if (orbitAngle < 0.0f)   orbitAngle += 360.0f;

        float rad = orbitAngle * 0.0174532925f;
        float ox = std::sin(rad) * orbitDist;
        float oy = std::cos(rad) * orbitDist;

        Vector3 camPos = Nat::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(veh, ox, oy, orbitHeight);
        Vector3 lookPos = Nat::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(veh, 0.0f, 0.0f, lookZ);
        Nat::SET_CAM_COORD(cam, camPos.x, camPos.y, camPos.z);
        Nat::POINT_CAM_AT_COORD(cam, lookPos.x, lookPos.y, lookPos.z);
        Nat::SET_CAM_FOV(cam, 48.0f);
    }
};

// ============================================================================
// 6. MENU SYSTEM (Native GTA-style UI with Live Preview & Revert)
// ============================================================================
enum MenuId {
    MENU_ROOT = 0,
    MENU_UPGRADE,
    MENU_ENGINE_BAY,
    MENU_INTERIOR,
    MENU_TRUNK_AUDIO,
    MENU_BUMPERS,
    MENU_CHASSIS,
    MENU_LIGHTS,
    MENU_NEON_LAYOUT,
    MENU_NEON_COLOR,
    MENU_XENON_COLOR,
    MENU_RESPRAY,
    MENU_RESPRAY_PRIMARY,
    MENU_RESPRAY_SECONDARY,
    MENU_COLOR_LIST,
    MENU_WHEELS,
    MENU_WHEEL_TYPE,
    MENU_WHEEL_TIRES,
    MENU_TIRE_SMOKE,
    MENU_MOD_LIST,
    MENU_LIVERY,
    MENU_PLATES,
    MENU_WINDOWS,
    MENU_DOORS
};

enum ActionType {
    ACT_NONE = 0,
    ACT_OPEN_SUBMENU,
    ACT_REPAIR,
    ACT_UPGRADE_VEH,
    ACT_OPEN_MOD_LIST,
    ACT_APPLY_MOD,
    ACT_TOGGLE_TURBO,
    ACT_TOGGLE_XENON,
    ACT_SET_XENON_COLOR,
    ACT_TOGGLE_NEON_SIDE,
    ACT_SET_NEON_ALL,
    ACT_SET_NEON_COLOR,
    ACT_OPEN_COLOR_LIST,
    ACT_SET_COLOR,
    ACT_OPEN_WHEEL_TYPE,
    ACT_APPLY_WHEEL,
    ACT_TOGGLE_CUSTOM_TIRES,
    ACT_TOGGLE_BULLETPROOF,
    ACT_SET_TIRE_SMOKE,
    ACT_SET_LIVERY,
    ACT_SET_PLATE,
    ACT_SET_TINT,
    ACT_TOGGLE_DOOR
};

struct MenuItem {
    std::string label;
    std::string rightText;
    ActionType action = ACT_NONE;
    int param1 = 0;
    int param2 = 0;
    int param3 = 0;
    int price = 0;
    bool equipped = false;
    CamPreset camPreset = CAM_DEFAULT;
};

struct SavedPreviewState {
    bool active = false;
    int modType = -1;
    int origMod = -1;
    BOOL origVar = FALSE;
    int origWheelType = 0;
    int origPrimary = 0, origSecondary = 0;
    int origPearl = 0, origWheelCol = 0;
    int origTrimCol = 0, origDashCol = 0;
    int origPlate = 0;
    int origTint = 0;
    int origLivery = 0;
    int origXenonCol = -1;
    int origNeonR = 0, origNeonG = 0, origNeonB = 0;
    int origSmokeR = 255, origSmokeG = 255, origSmokeB = 255;
    BOOL origSmokeOn = FALSE;
};

struct BennysWorkshop {
    bool isOpen = false;
    Vehicle veh = 0;
    ShopCamera camera;
    int exitCooldownUntil = 0;

    struct StackFrame {
        MenuId id;
        std::string subtitle;
        int param1;
        int param2;
        int selectedIdx;
        int scrollOffset;
    };
    std::vector<StackFrame> stack;
    std::vector<MenuItem> items;
    MenuId currentMenu = MENU_ROOT;
    std::string currentSubtitle = "MAIN MENU";
    int currentParam1 = 0;
    int currentParam2 = 0;
    int selected = 0;
    int scroll = 0;

    SavedPreviewState saved;
    int holdTimer = 0;

    void CaptureState() {
        if (!Nat::DOES_ENTITY_EXIST(veh)) return;
        saved.active = true;
        saved.origWheelType = Nat::GET_VEHICLE_WHEEL_TYPE(veh);
        Nat::GET_VEHICLE_COLOURS(veh, &saved.origPrimary, &saved.origSecondary);
        Nat::GET_VEHICLE_EXTRA_COLOURS(veh, &saved.origPearl, &saved.origWheelCol);
        Nat::GET_VEHICLE_EXTRA_COLOUR_5(veh, &saved.origTrimCol);
        Nat::GET_VEHICLE_EXTRA_COLOUR_6(veh, &saved.origDashCol);
        saved.origPlate = Nat::GET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh);
        saved.origTint = Nat::GET_VEHICLE_WINDOW_TINT(veh);
        saved.origLivery = Nat::GET_VEHICLE_LIVERY(veh);
        saved.origXenonCol = Nat::GET_VEHICLE_XENON_LIGHTS_COLOR(veh);
        Nat::GET_VEHICLE_NEON_LIGHTS_COLOUR(veh, &saved.origNeonR, &saved.origNeonG, &saved.origNeonB);
        Nat::GET_VEHICLE_TYRE_SMOKE_COLOR(veh, &saved.origSmokeR, &saved.origSmokeG, &saved.origSmokeB);
        saved.origSmokeOn = Nat::IS_TOGGLE_MOD_ON(veh, MOD_TIRESMOKE);
        if (currentMenu == MENU_MOD_LIST || currentMenu == MENU_WHEEL_TYPE) {
            saved.modType = currentParam1;
            saved.origMod = Nat::GET_VEHICLE_MOD(veh, currentParam1);
            saved.origVar = Nat::GET_VEHICLE_MOD_VARIATION(veh, currentParam1);
        } else if (currentMenu == MENU_LIVERY && currentParam1 == 1) {
            saved.modType = MOD_LIVERY;
            saved.origMod = Nat::GET_VEHICLE_MOD(veh, MOD_LIVERY);
            saved.origVar = FALSE;
        } else {
            saved.modType = -1;
        }
    }

    void RevertPreview() {
        if (!saved.active || !Nat::DOES_ENTITY_EXIST(veh)) return;
        switch (currentMenu) {
            case MENU_MOD_LIST:
                if (saved.modType >= 0) {
                    if (saved.origMod < 0) Nat::REMOVE_VEHICLE_MOD(veh, saved.modType);
                    else Nat::SET_VEHICLE_MOD(veh, saved.modType, saved.origMod, saved.origVar);
                }
                break;
            case MENU_WHEEL_TYPE:
                Nat::SET_VEHICLE_WHEEL_TYPE(veh, saved.origWheelType);
                if (saved.origMod < 0) Nat::REMOVE_VEHICLE_MOD(veh, saved.modType);
                else Nat::SET_VEHICLE_MOD(veh, saved.modType, saved.origMod, saved.origVar);
                break;
            case MENU_COLOR_LIST:
                Nat::SET_VEHICLE_COLOURS(veh, saved.origPrimary, saved.origSecondary);
                Nat::SET_VEHICLE_EXTRA_COLOURS(veh, saved.origPearl, saved.origWheelCol);
                Nat::SET_VEHICLE_EXTRA_COLOUR_5(veh, saved.origTrimCol);
                Nat::SET_VEHICLE_EXTRA_COLOUR_6(veh, saved.origDashCol);
                break;
            case MENU_PLATES:
                Nat::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, saved.origPlate);
                break;
            case MENU_WINDOWS:
                Nat::SET_VEHICLE_WINDOW_TINT(veh, saved.origTint);
                break;
            case MENU_LIVERY:
                if (currentParam1 == 1) {
                    if (saved.origMod < 0) Nat::REMOVE_VEHICLE_MOD(veh, MOD_LIVERY);
                    else Nat::SET_VEHICLE_MOD(veh, MOD_LIVERY, saved.origMod, FALSE);
                } else {
                    Nat::SET_VEHICLE_LIVERY(veh, saved.origLivery);
                }
                break;
            case MENU_XENON_COLOR:
                Nat::SET_VEHICLE_XENON_LIGHTS_COLOR(veh, saved.origXenonCol);
                break;
            case MENU_NEON_COLOR:
                Nat::SET_VEHICLE_NEON_LIGHTS_COLOUR(veh, saved.origNeonR, saved.origNeonG, saved.origNeonB);
                break;
            case MENU_TIRE_SMOKE:
                Nat::TOGGLE_VEHICLE_MOD(veh, MOD_TIRESMOKE, saved.origSmokeOn);
                Nat::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, saved.origSmokeR, saved.origSmokeG, saved.origSmokeB);
                break;
            default:
                break;
        }
    }

    void ApplyDoorsForCategory(CamPreset preset) {
        if (!Nat::DOES_ENTITY_EXIST(veh)) return;
        Nat::SET_VEHICLE_DOORS_SHUT(veh, FALSE);
        if (preset == CAM_ENGINE_BAY) {
            Nat::SET_VEHICLE_DOOR_OPEN(veh, 4, FALSE, FALSE); // Hood
        } else if (preset == CAM_TRUNK) {
            Nat::SET_VEHICLE_DOOR_OPEN(veh, 5, FALSE, FALSE); // Trunk
        } else if (preset == CAM_DOOR_SPEAKER) {
            Nat::SET_VEHICLE_DOOR_OPEN(veh, 0, FALSE, FALSE);
            Nat::SET_VEHICLE_DOOR_OPEN(veh, 1, FALSE, FALSE);
        } else if (preset == CAM_INTERIOR || preset == CAM_DASH_DIALS) {
            Nat::SET_VEHICLE_DOOR_OPEN(veh, 0, FALSE, FALSE);
        }
    }

    void AddModCategoryIfAvailable(const std::string& name, int modType, CamPreset cam, bool alwaysShow = false) {
        int count = Nat::GET_NUM_VEHICLE_MODS(veh, modType);
        if (count > 0 || alwaysShow) {
            MenuItem it;
            it.label = name;
            it.rightText = (count > 0) ? (std::to_string(count) + " >") : "Stock >";
            it.action = ACT_OPEN_MOD_LIST;
            it.param1 = modType;
            it.camPreset = cam;
            items.push_back(it);
        }
    }

    bool HasAnyMod(const std::vector<int>& modTypes) {
        for (int mt : modTypes) {
            if (Nat::GET_NUM_VEHICLE_MODS(veh, mt) > 0) return true;
        }
        return false;
    }

    void BuildMenu() {
        items.clear();
        if (!Nat::DOES_ENTITY_EXIST(veh)) return;
        Nat::SET_VEHICLE_MOD_KIT(veh, 0);

        Hash vehModel = Nat::GET_ENTITY_MODEL(veh);
        bool isBike = (Nat::IS_THIS_MODEL_A_BIKE(vehModel) != FALSE);

        switch (currentMenu) {
        case MENU_ROOT: {
            currentSubtitle = "CATEGORIES";
            if (Nat::IS_VEHICLE_DAMAGED(veh) || Nat::GET_VEHICLE_ENGINE_HEALTH(veh) < 990.0f || Nat::GET_VEHICLE_BODY_HEALTH(veh) < 990.0f) {
                MenuItem it;
                it.label = "Repair Vehicle";
                it.price = 250;
                it.rightText = FormatMoney(it.price);
                it.action = ACT_REPAIR;
                items.push_back(it);
            }

            bool hasUpgrade = false;
            for (int i = 0; i < (int)(sizeof(BENNYS_UPGRADES) / sizeof(BENNYS_UPGRADES[0])); ++i) {
                if (vehModel == Nat::GET_HASH_KEY(BENNYS_UPGRADES[i].baseModel)) {
                    Hash target = Nat::GET_HASH_KEY(BENNYS_UPGRADES[i].targetModel);
                    if (Nat::IS_MODEL_IN_CDIMAGE(target) && Nat::IS_MODEL_VALID(target)) {
                        hasUpgrade = true;
                        break;
                    }
                }
            }
            if (hasUpgrade) {
                MenuItem it;
                it.label = "~y~Upgrade (Benny's Custom)~s~";
                it.rightText = ">";
                it.action = ACT_OPEN_SUBMENU;
                it.param1 = MENU_UPGRADE;
                items.push_back(it);
            }

            {
                MenuItem it;
                it.label = "Engine Bay & Filters";
                it.rightText = ">";
                it.action = ACT_OPEN_SUBMENU;
                it.param1 = MENU_ENGINE_BAY;
                it.camPreset = CAM_ENGINE_BAY;
                items.push_back(it);
            }

            {
                MenuItem it;
                it.label = "Interior";
                it.rightText = ">";
                it.action = ACT_OPEN_SUBMENU;
                it.param1 = MENU_INTERIOR;
                it.camPreset = CAM_INTERIOR;
                items.push_back(it);
            }

            {
                MenuItem it;
                it.label = "Trunk & Audio";
                it.rightText = ">";
                it.action = ACT_OPEN_SUBMENU;
                it.param1 = MENU_TRUNK_AUDIO;
                it.camPreset = CAM_TRUNK;
                items.push_back(it);
            }

            AddModCategoryIfAvailable("Hydraulics", MOD_HYDRAULICS, CAM_SIDE, true);

            {
                int modLivCount = Nat::GET_NUM_VEHICLE_MODS(veh, MOD_LIVERY);
                int texLivCount = Nat::GET_VEHICLE_LIVERY_COUNT(veh);
                int bestCount = (std::max)(modLivCount, texLivCount);
                MenuItem it;
                it.label = "Liveries";
                it.rightText = (bestCount > 0) ? (std::to_string(bestCount) + " >") : "Stock >";
                it.action = ACT_OPEN_SUBMENU;
                it.param1 = MENU_LIVERY;
                it.param2 = (modLivCount > 0) ? 1 : 0;
                it.camPreset = CAM_DEFAULT;
                items.push_back(it);
            }

            AddModCategoryIfAvailable("Armor", MOD_ARMOR, CAM_DEFAULT);
            AddModCategoryIfAvailable("Brakes", MOD_BRAKES, CAM_WHEELS);

            if (HasAnyMod({MOD_FRONTBUMPER, MOD_REARBUMPER})) {
                MenuItem it;
                it.label = "Bumpers";
                it.rightText = ">";
                it.action = ACT_OPEN_SUBMENU;
                it.param1 = MENU_BUMPERS;
                it.camPreset = CAM_FRONT;
                items.push_back(it);
            }

            if (HasAnyMod({MOD_FRAME, MOD_FENDER, MOD_RIGHTFENDER, MOD_ARCHCOVER, MOD_AERIALS, MOD_TRIM, MOD_TANK, MOD_WINDOWS, MOD_PLATEHOLDER, MOD_VANITYPLATES})) {
                MenuItem it;
                it.label = "Chassis & Bodywork";
                it.rightText = ">";
                it.action = ACT_OPEN_SUBMENU;
                it.param1 = MENU_CHASSIS;
                it.camPreset = CAM_DEFAULT;
                items.push_back(it);
            }

            AddModCategoryIfAvailable("Engine", MOD_ENGINE, CAM_ENGINE_BAY);
            AddModCategoryIfAvailable("Exhaust", MOD_EXHAUST, CAM_REAR);
            AddModCategoryIfAvailable("Grille", MOD_GRILLE, CAM_FRONT);
            AddModCategoryIfAvailable("Hood", MOD_HOOD, CAM_FRONT);
            AddModCategoryIfAvailable("Horn", MOD_HORNS, CAM_DEFAULT);

            {
                MenuItem it; it.label = "Lights"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_LIGHTS; it.camPreset = CAM_FRONT;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Plates"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_PLATES; it.camPreset = CAM_REAR;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Respray"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_RESPRAY; it.camPreset = CAM_DEFAULT;
                items.push_back(it);
            }

            AddModCategoryIfAvailable("Roof", MOD_ROOF, CAM_ROOF);
            AddModCategoryIfAvailable("Skirts", MOD_SIDESKIRT, CAM_SIDE);
            AddModCategoryIfAvailable("Spoiler", MOD_SPOILER, CAM_REAR);
            AddModCategoryIfAvailable("Suspension", MOD_SUSPENSION, CAM_SIDE);
            AddModCategoryIfAvailable("Transmission", MOD_TRANSMISSION, CAM_DEFAULT);

            {
                MenuItem it;
                bool on = Nat::IS_TOGGLE_MOD_ON(veh, MOD_TURBO) != FALSE;
                it.label = "Turbo Tuning";
                it.price = on ? 0 : 50000;
                it.equipped = on;
                it.rightText = on ? "INSTALLED" : FormatMoney(50000);
                it.action = ACT_TOGGLE_TURBO;
                it.camPreset = CAM_ENGINE_BAY;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Wheels"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_WHEELS; it.camPreset = CAM_WHEELS;
                items.push_back(it);
            }
            if (!isBike) {
                MenuItem it; it.label = "Windows"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_WINDOWS; it.camPreset = CAM_SIDE;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Vehicle Doors"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_DOORS; it.camPreset = CAM_DEFAULT;
                items.push_back(it);
            }
            break;
        }

        case MENU_UPGRADE: {
            currentSubtitle = "BENNY'S CONVERSION";
            for (int i = 0; i < (int)(sizeof(BENNYS_UPGRADES) / sizeof(BENNYS_UPGRADES[0])); ++i) {
                if (vehModel == Nat::GET_HASH_KEY(BENNYS_UPGRADES[i].baseModel)) {
                    Hash target = Nat::GET_HASH_KEY(BENNYS_UPGRADES[i].targetModel);
                    if (Nat::IS_MODEL_IN_CDIMAGE(target) && Nat::IS_MODEL_VALID(target)) {
                        MenuItem it;
                        it.label = BENNYS_UPGRADES[i].displayName;
                        it.price = BENNYS_UPGRADES[i].price;
                        it.rightText = FormatMoney(it.price);
                        it.action = ACT_UPGRADE_VEH;
                        it.param1 = i;
                        it.camPreset = CAM_DEFAULT;
                        items.push_back(it);
                    }
                }
            }
            break;
        }

        case MENU_ENGINE_BAY: {
            currentSubtitle = "ENGINE BAY & FILTERS";
            AddModCategoryIfAvailable("Engine Block", MOD_ENGINEBLOCK, CAM_ENGINE_BAY, true);
            AddModCategoryIfAvailable("Air Filters", MOD_AIRFILTER, CAM_ENGINE_BAY, true);
            AddModCategoryIfAvailable("Struts", MOD_STRUTS, CAM_ENGINE_BAY, true);
            break;
        }

        case MENU_INTERIOR: {
            currentSubtitle = "INTERIOR";
            AddModCategoryIfAvailable("Trim Design", MOD_TRIMDESIGN, CAM_INTERIOR, true);
            AddModCategoryIfAvailable("Ornaments", MOD_ORNAMENTS, CAM_DASH_DIALS, true);
            AddModCategoryIfAvailable("Dashboard", MOD_DASHBOARD, CAM_DASH_DIALS, true);
            AddModCategoryIfAvailable("Dial Design", MOD_DIALDESIGN, CAM_DASH_DIALS, true);
            AddModCategoryIfAvailable("Door Speakers", MOD_DOORSPEAKERS, CAM_DOOR_SPEAKER, true);
            AddModCategoryIfAvailable("Seats", MOD_SEATS, CAM_INTERIOR, true);
            AddModCategoryIfAvailable("Steering Wheels", MOD_STEERINGWHEELS, CAM_DASH_DIALS, true);
            AddModCategoryIfAvailable("Shifter Levers", MOD_SHIFTERLEVERS, CAM_INTERIOR, true);
            AddModCategoryIfAvailable("Plaques", MOD_PLAQUES, CAM_INTERIOR, true);

            {
                MenuItem it; it.label = "Trim Color"; it.rightText = ">"; it.action = ACT_OPEN_COLOR_LIST; it.param1 = 4; it.param2 = 0; it.camPreset = CAM_INTERIOR;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Dashboard / Dial Color"; it.rightText = ">"; it.action = ACT_OPEN_COLOR_LIST; it.param1 = 5; it.param2 = 0; it.camPreset = CAM_DASH_DIALS;
                items.push_back(it);
            }
            break;
        }

        case MENU_TRUNK_AUDIO: {
            currentSubtitle = "TRUNK & AUDIO";
            AddModCategoryIfAvailable("Speakers / Subwoofers", MOD_SPEAKERS, CAM_TRUNK, true);
            AddModCategoryIfAvailable("Trunk", MOD_TRUNK, CAM_TRUNK, true);
            break;
        }

        case MENU_BUMPERS: {
            currentSubtitle = "BUMPERS";
            AddModCategoryIfAvailable("Front Bumper", MOD_FRONTBUMPER, CAM_FRONT);
            AddModCategoryIfAvailable("Rear Bumper", MOD_REARBUMPER, CAM_REAR);
            break;
        }

        case MENU_CHASSIS: {
            currentSubtitle = "CHASSIS & BODYWORK";
            AddModCategoryIfAvailable("Roll Cage / Frame", MOD_FRAME, CAM_INTERIOR);
            AddModCategoryIfAvailable("Left Fender", MOD_FENDER, CAM_SIDE);
            AddModCategoryIfAvailable("Right Fender", MOD_RIGHTFENDER, CAM_SIDE);
            AddModCategoryIfAvailable("Arch Covers", MOD_ARCHCOVER, CAM_WHEELS);
            AddModCategoryIfAvailable("Aerials", MOD_AERIALS, CAM_REAR);
            AddModCategoryIfAvailable("Exterior Trim", MOD_TRIM, CAM_DEFAULT);
            AddModCategoryIfAvailable("Fuel Tank", MOD_TANK, CAM_SIDE);
            AddModCategoryIfAvailable("Doors / Windows", MOD_WINDOWS, CAM_SIDE);
            AddModCategoryIfAvailable("Plate Holders", MOD_PLATEHOLDER, CAM_FRONT);
            AddModCategoryIfAvailable("Vanity Plates", MOD_VANITYPLATES, CAM_FRONT);
            break;
        }

        case MENU_LIGHTS: {
            currentSubtitle = "LIGHTS";
            {
                bool xenon = Nat::IS_TOGGLE_MOD_ON(veh, MOD_XENON) != FALSE;
                MenuItem it; it.label = "Xenon Headlights"; it.price = xenon ? 0 : 7500; it.equipped = xenon; it.rightText = xenon ? "INSTALLED" : FormatMoney(7500); it.action = ACT_TOGGLE_XENON; it.camPreset = CAM_FRONT;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Headlight Color (Xenon)"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_XENON_COLOR; it.camPreset = CAM_FRONT;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Neon Layout"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_NEON_LAYOUT; it.camPreset = CAM_DEFAULT;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Neon Color"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_NEON_COLOR; it.camPreset = CAM_DEFAULT;
                items.push_back(it);
            }
            break;
        }

        case MENU_XENON_COLOR: {
            currentSubtitle = "HEADLIGHT COLOR";
            int cur = Nat::GET_VEHICLE_XENON_LIGHTS_COLOR(veh);
            for (int i = 0; i < (int)(sizeof(XENON_COLORS) / sizeof(XENON_COLORS[0])); ++i) {
                MenuItem it;
                it.label = XENON_COLORS[i].name;
                it.price = XENON_COLORS[i].price;
                it.equipped = (cur == XENON_COLORS[i].id);
                it.rightText = it.equipped ? "[EQUIPPED]" : FormatMoney(it.price);
                it.action = ACT_SET_XENON_COLOR;
                it.param1 = XENON_COLORS[i].id;
                it.camPreset = CAM_FRONT;
                items.push_back(it);
            }
            break;
        }

        case MENU_NEON_LAYOUT: {
            currentSubtitle = "NEON LAYOUT";
            {
                MenuItem it; it.label = "Enable All Neons"; it.price = 10000; it.rightText = FormatMoney(10000); it.action = ACT_SET_NEON_ALL; it.param1 = 1;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Disable All Neons"; it.price = 0; it.rightText = "FREE"; it.action = ACT_SET_NEON_ALL; it.param1 = 0;
                items.push_back(it);
            }
            const char* sides[4] = {"Left Neon", "Right Neon", "Front Neon", "Back Neon"};
            for (int i = 0; i < 4; ++i) {
                bool on = Nat::IS_VEHICLE_NEON_LIGHT_ENABLED(veh, i) != FALSE;
                MenuItem it; it.label = sides[i]; it.price = on ? 0 : 2500; it.equipped = on; it.rightText = on ? "ON" : "OFF"; it.action = ACT_TOGGLE_NEON_SIDE; it.param1 = i;
                items.push_back(it);
            }
            break;
        }

        case MENU_NEON_COLOR: {
            currentSubtitle = "NEON COLOR";
            for (int i = 0; i < (int)(sizeof(NEON_AND_SMOKE_COLORS) / sizeof(NEON_AND_SMOKE_COLORS[0])) - 1; ++i) {
                MenuItem it; it.label = NEON_AND_SMOKE_COLORS[i].name; it.price = NEON_AND_SMOKE_COLORS[i].price; it.rightText = FormatMoney(it.price); it.action = ACT_SET_NEON_COLOR; it.param1 = i;
                items.push_back(it);
            }
            break;
        }

        case MENU_RESPRAY: {
            currentSubtitle = "RESPRAY";
            auto addSub = [&](const char* lbl, MenuId id, int p1, int p2, CamPreset cam) {
                MenuItem it;
                it.label = lbl;
                it.rightText = ">";
                it.action = (id == MENU_COLOR_LIST) ? ACT_OPEN_COLOR_LIST : ACT_OPEN_SUBMENU;
                it.param1 = (id == MENU_COLOR_LIST) ? p1 : (int)id;
                it.param2 = p2;
                it.camPreset = cam;
                items.push_back(it);
            };
            addSub("Primary Color", MENU_RESPRAY_PRIMARY, 0, 0, CAM_DEFAULT);
            addSub("Secondary Color", MENU_RESPRAY_SECONDARY, 0, 0, CAM_DEFAULT);
            addSub("Pearlescent Color", MENU_COLOR_LIST, 2, 0, CAM_DEFAULT);
            addSub("Trim Color", MENU_COLOR_LIST, 4, 0, CAM_INTERIOR);
            addSub("Dashboard Color", MENU_COLOR_LIST, 5, 0, CAM_DASH_DIALS);
            break;
        }

        case MENU_RESPRAY_PRIMARY:
        case MENU_RESPRAY_SECONDARY: {
            int target = (currentMenu == MENU_RESPRAY_PRIMARY) ? 0 : 1;
            currentSubtitle = (target == 0) ? "PRIMARY COLOR" : "SECONDARY COLOR";
            const char* groups[3] = {"Classic / Metallic", "Matte", "Metals & Chrome"};
            for (int g = 0; g < 3; ++g) {
                MenuItem it; it.label = groups[g]; it.rightText = ">"; it.action = ACT_OPEN_COLOR_LIST; it.param1 = target; it.param2 = g; it.camPreset = CAM_DEFAULT;
                items.push_back(it);
            }
            break;
        }

        case MENU_COLOR_LIST: {
            int target = currentParam1;
            int group = currentParam2;
            const ColorEntry* list = COLORS_CLASSIC;
            int count = (int)(sizeof(COLORS_CLASSIC) / sizeof(COLORS_CLASSIC[0]));
            if (group == 1) { list = COLORS_MATTE; count = (int)(sizeof(COLORS_MATTE) / sizeof(COLORS_MATTE[0])); }
            else if (group == 2) { list = COLORS_METALS; count = (int)(sizeof(COLORS_METALS) / sizeof(COLORS_METALS[0])); }

            int curVal = -1;
            int p = 0, s = 0, pe = 0, wh = 0, tr = 0, da = 0;
            Nat::GET_VEHICLE_COLOURS(veh, &p, &s);
            Nat::GET_VEHICLE_EXTRA_COLOURS(veh, &pe, &wh);
            Nat::GET_VEHICLE_EXTRA_COLOUR_5(veh, &tr);
            Nat::GET_VEHICLE_EXTRA_COLOUR_6(veh, &da);
            if (target == 0) curVal = p;
            else if (target == 1) curVal = s;
            else if (target == 2) curVal = pe;
            else if (target == 3) curVal = wh;
            else if (target == 4) curVal = tr;
            else if (target == 5) curVal = da;

            for (int i = 0; i < count; ++i) {
                MenuItem it;
                it.label = list[i].name;
                it.price = list[i].price;
                it.equipped = (curVal == list[i].id);
                it.rightText = it.equipped ? "[EQUIPPED]" : FormatMoney(it.price);
                it.action = ACT_SET_COLOR;
                it.param1 = target;
                it.param2 = list[i].id;
                items.push_back(it);
            }
            break;
        }

        case MENU_WHEELS: {
            currentSubtitle = "WHEELS";
            if (isBike) {
                MenuItem f; f.label = "Front Wheel"; f.rightText = ">"; f.action = ACT_OPEN_WHEEL_TYPE; f.param1 = MOD_FRONTWHEELS; f.param2 = 6; f.camPreset = CAM_WHEELS;
                items.push_back(f);
                MenuItem r; r.label = "Rear Wheel"; r.rightText = ">"; r.action = ACT_OPEN_WHEEL_TYPE; r.param1 = MOD_BACKWHEELS; r.param2 = 6; r.camPreset = CAM_WHEELS;
                items.push_back(r);
            } else {
                for (int i = 0; i < (int)(sizeof(WHEEL_CATEGORIES) / sizeof(WHEEL_CATEGORIES[0])); ++i) {
                    MenuItem it; it.label = WHEEL_CATEGORIES[i].name; it.rightText = ">"; it.action = ACT_OPEN_WHEEL_TYPE; it.param1 = MOD_FRONTWHEELS; it.param2 = WHEEL_CATEGORIES[i].wheelType; it.camPreset = CAM_WHEELS;
                    items.push_back(it);
                }
            }
            {
                MenuItem it; it.label = "Wheel Color"; it.rightText = ">"; it.action = ACT_OPEN_COLOR_LIST; it.param1 = 3; it.param2 = 0; it.camPreset = CAM_WHEELS;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Tires & Smoke"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_WHEEL_TIRES; it.camPreset = CAM_WHEELS;
                items.push_back(it);
            }
            break;
        }

        case MENU_WHEEL_TYPE: {
            int slot = currentParam1;
            int wType = currentParam2;
            int prevType = Nat::GET_VEHICLE_WHEEL_TYPE(veh);
            int curMod = Nat::GET_VEHICLE_MOD(veh, slot);
            Nat::SET_VEHICLE_WHEEL_TYPE(veh, wType);
            int count = Nat::GET_NUM_VEHICLE_MODS(veh, slot);

            MenuItem stock;
            stock.label = "Stock Wheels";
            stock.price = 0;
            stock.equipped = (curMod == -1);
            stock.rightText = stock.equipped ? "[EQUIPPED]" : "FREE";
            stock.action = ACT_APPLY_WHEEL;
            stock.param1 = slot;
            stock.param2 = -1;
            stock.param3 = wType;
            items.push_back(stock);

            for (int i = 0; i < count; ++i) {
                const char* raw = Nat::GET_MOD_TEXT_LABEL(veh, slot, i);
                MenuItem it;
                it.label = SafeLabel(raw, "Rim #" + std::to_string(i + 1));
                it.price = (wType == 8 || wType == 9) ? (4500 + i * 250) : (2500 + i * 150);
                it.equipped = (prevType == wType && curMod == i);
                it.rightText = it.equipped ? "[EQUIPPED]" : FormatMoney(it.price);
                it.action = ACT_APPLY_WHEEL;
                it.param1 = slot;
                it.param2 = i;
                it.param3 = wType;
                items.push_back(it);
            }
            Nat::SET_VEHICLE_WHEEL_TYPE(veh, prevType);
            break;
        }

        case MENU_WHEEL_TIRES: {
            currentSubtitle = "TIRES";
            {
                bool custom = Nat::GET_VEHICLE_MOD_VARIATION(veh, MOD_FRONTWHEELS) != FALSE;
                MenuItem it; it.label = "Custom Tires (Lettering / Whitewall)"; it.price = custom ? 0 : 5000; it.equipped = custom; it.rightText = custom ? "ON" : FormatMoney(5000); it.action = ACT_TOGGLE_CUSTOM_TIRES;
                items.push_back(it);
            }
            {
                bool bp = Nat::GET_VEHICLE_TYRES_CAN_BURST(veh) == FALSE;
                MenuItem it; it.label = "Bulletproof Tires"; it.price = bp ? 0 : 25000; it.equipped = bp; it.rightText = bp ? "INSTALLED" : FormatMoney(25000); it.action = ACT_TOGGLE_BULLETPROOF;
                items.push_back(it);
            }
            {
                MenuItem it; it.label = "Tire Smoke Color"; it.rightText = ">"; it.action = ACT_OPEN_SUBMENU; it.param1 = MENU_TIRE_SMOKE;
                items.push_back(it);
            }
            break;
        }

        case MENU_TIRE_SMOKE: {
            currentSubtitle = "TIRE SMOKE";
            for (int i = 0; i < (int)(sizeof(NEON_AND_SMOKE_COLORS) / sizeof(NEON_AND_SMOKE_COLORS[0])); ++i) {
                MenuItem it; it.label = NEON_AND_SMOKE_COLORS[i].name; it.price = NEON_AND_SMOKE_COLORS[i].price; it.rightText = FormatMoney(it.price); it.action = ACT_SET_TIRE_SMOKE; it.param1 = i;
                items.push_back(it);
            }
            break;
        }

        case MENU_MOD_LIST: {
            int modType = currentParam1;
            int count = Nat::GET_NUM_VEHICLE_MODS(veh, modType);
            int cur = Nat::GET_VEHICLE_MOD(veh, modType);

            MenuItem stock;
            stock.label = (modType == MOD_ARMOR) ? "None" : "Stock";
            stock.price = 0;
            stock.equipped = (cur == -1);
            stock.rightText = stock.equipped ? "[EQUIPPED]" : "FREE";
            stock.action = ACT_APPLY_MOD;
            stock.param1 = modType;
            stock.param2 = -1;
            items.push_back(stock);

            for (int i = 0; i < count; ++i) {
                std::string name;
                if (modType == MOD_HORNS && i < (int)(sizeof(HORN_NAMES) / sizeof(HORN_NAMES[0]))) {
                    name = HORN_NAMES[i];
                } else if (modType == MOD_ARMOR) {
                    name = "Armor Upgrade " + std::to_string((i + 1) * 20) + "%";
                } else if (modType == MOD_ENGINE) {
                    name = "EMS Upgrade, Level " + std::to_string(i + 1);
                } else if (modType == MOD_BRAKES) {
                    const char* bNames[4] = {"Street Brakes", "Sport Brakes", "Race Brakes", "Super Brakes"};
                    name = (i < 4) ? bNames[i] : ("Brakes Level " + std::to_string(i + 1));
                } else if (modType == MOD_TRANSMISSION) {
                    const char* tNames[4] = {"Street Transmission", "Sports Transmission", "Race Transmission", "Super Transmission"};
                    name = (i < 4) ? tNames[i] : ("Transmission Level " + std::to_string(i + 1));
                } else if (modType == MOD_SUSPENSION) {
                    const char* sNames[5] = {"Lowered Suspension", "Street Suspension", "Sport Suspension", "Competition Suspension", "Race Suspension"};
                    name = (i < 5) ? sNames[i] : ("Suspension Level " + std::to_string(i + 1));
                } else {
                    const char* raw = Nat::GET_MOD_TEXT_LABEL(veh, modType, i);
                    name = SafeLabel(raw, "Option #" + std::to_string(i + 1));
                }

                MenuItem it;
                it.label = name;
                it.price = EstimateModPrice(modType, i);
                it.equipped = (cur == i);
                it.rightText = it.equipped ? "[EQUIPPED]" : FormatMoney(it.price);
                it.action = ACT_APPLY_MOD;
                it.param1 = modType;
                it.param2 = i;
                items.push_back(it);
            }
            break;
        }

        case MENU_LIVERY: {
            currentSubtitle = "LIVERIES";
            bool isModLivery = (currentParam1 == 1);
            if (isModLivery) {
                int count = Nat::GET_NUM_VEHICLE_MODS(veh, MOD_LIVERY);
                int cur = Nat::GET_VEHICLE_MOD(veh, MOD_LIVERY);
                MenuItem none; none.label = "None"; none.price = 0; none.equipped = (cur == -1); none.rightText = none.equipped ? "[EQUIPPED]" : "FREE"; none.action = ACT_SET_LIVERY; none.param1 = 1; none.param2 = -1;
                items.push_back(none);

                for (int i = 0; i < count; ++i) {
                    const char* raw = Nat::GET_MOD_TEXT_LABEL(veh, MOD_LIVERY, i);
                    MenuItem it;
                    it.label = SafeLabel(raw, "Livery #" + std::to_string(i + 1));
                    it.price = EstimateModPrice(MOD_LIVERY, i);
                    it.equipped = (cur == i);
                    it.rightText = it.equipped ? "[EQUIPPED]" : FormatMoney(it.price);
                    it.action = ACT_SET_LIVERY;
                    it.param1 = 1;
                    it.param2 = i;
                    items.push_back(it);
                }
            } else {
                int count = Nat::GET_VEHICLE_LIVERY_COUNT(veh);
                int cur = Nat::GET_VEHICLE_LIVERY(veh);
                for (int i = 0; i < count; ++i) {
                    MenuItem it; it.label = "Livery #" + std::to_string(i + 1); it.price = 3500; it.equipped = (cur == i); it.rightText = it.equipped ? "[EQUIPPED]" : FormatMoney(it.price); it.action = ACT_SET_LIVERY; it.param1 = 0; it.param2 = i;
                    items.push_back(it);
                }
            }
            break;
        }

        case MENU_PLATES: {
            currentSubtitle = "LICENSE PLATES";
            int cur = Nat::GET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh);
            for (int i = 0; i < 6; ++i) {
                MenuItem it; it.label = PLATE_NAMES[i]; it.price = 600; it.equipped = (cur == i); it.rightText = it.equipped ? "[EQUIPPED]" : FormatMoney(it.price); it.action = ACT_SET_PLATE; it.param1 = i;
                items.push_back(it);
            }
            break;
        }

        case MENU_WINDOWS: {
            currentSubtitle = "WINDOW TINT";
            int cur = Nat::GET_VEHICLE_WINDOW_TINT(veh);
            for (int i = 0; i < 7; ++i) {
                MenuItem it; it.label = TINT_NAMES[i]; it.price = (i == 0 || i == 4) ? 0 : (1500 + i * 500); it.equipped = (cur == TINT_IDS[i]); it.rightText = it.equipped ? "[EQUIPPED]" : FormatMoney(it.price); it.action = ACT_SET_TINT; it.param1 = TINT_IDS[i];
                items.push_back(it);
            }
            break;
        }

        case MENU_DOORS: {
            currentSubtitle = "VEHICLE DOORS";
            const char* doorLabels[6] = {"Front Left Door", "Front Right Door", "Rear Left Door", "Rear Right Door", "Hood", "Trunk"};
            for (int i = 0; i < 6; ++i) {
                bool open = Nat::GET_VEHICLE_DOOR_ANGLE_RATIO(veh, i) > 0.1f;
                MenuItem it; it.label = doorLabels[i]; it.rightText = open ? "OPEN" : "CLOSED"; it.action = ACT_TOGGLE_DOOR; it.param1 = i;
                items.push_back(it);
            }
            break;
        }
        }

        if (selected >= (int)items.size()) selected = (items.empty() ? 0 : (int)items.size() - 1);
        if (selected < 0) selected = 0;
        scroll = 0;
    }

    void PreviewSelected() {
        if (items.empty() || selected < 0 || selected >= (int)items.size() || !Nat::DOES_ENTITY_EXIST(veh)) return;
        const MenuItem& it = items[selected];

        switch (it.action) {
            case ACT_APPLY_MOD:
                if (it.param2 < 0) Nat::REMOVE_VEHICLE_MOD(veh, it.param1);
                else Nat::SET_VEHICLE_MOD(veh, it.param1, it.param2, Nat::GET_VEHICLE_MOD_VARIATION(veh, it.param1));
                if (it.param1 == MOD_HORNS && it.param2 >= 0) {
                    Nat::START_VEHICLE_HORN(veh, 1200, Nat::GET_HASH_KEY("HELDDOWN"), FALSE);
                }
                break;
            case ACT_APPLY_WHEEL: {
                BOOL custom = Nat::GET_VEHICLE_MOD_VARIATION(veh, it.param1);
                Nat::SET_VEHICLE_WHEEL_TYPE(veh, it.param3);
                if (it.param2 < 0) Nat::REMOVE_VEHICLE_MOD(veh, it.param1);
                else Nat::SET_VEHICLE_MOD(veh, it.param1, it.param2, custom);
                break;
            }
            case ACT_SET_COLOR: {
                int p = saved.origPrimary, s = saved.origSecondary;
                int pe = saved.origPearl, wh = saved.origWheelCol;
                if (it.param1 == 0) Nat::SET_VEHICLE_COLOURS(veh, it.param2, s);
                else if (it.param1 == 1) Nat::SET_VEHICLE_COLOURS(veh, p, it.param2);
                else if (it.param1 == 2) Nat::SET_VEHICLE_EXTRA_COLOURS(veh, it.param2, wh);
                else if (it.param1 == 3) Nat::SET_VEHICLE_EXTRA_COLOURS(veh, pe, it.param2);
                else if (it.param1 == 4) Nat::SET_VEHICLE_EXTRA_COLOUR_5(veh, it.param2);
                else if (it.param1 == 5) Nat::SET_VEHICLE_EXTRA_COLOUR_6(veh, it.param2);
                break;
            }
            case ACT_SET_PLATE:
                Nat::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, it.param1);
                break;
            case ACT_SET_TINT:
                Nat::SET_VEHICLE_WINDOW_TINT(veh, it.param1);
                break;
            case ACT_SET_LIVERY:
                if (it.param1 == 1) {
                    if (it.param2 < 0) Nat::REMOVE_VEHICLE_MOD(veh, MOD_LIVERY);
                    else Nat::SET_VEHICLE_MOD(veh, MOD_LIVERY, it.param2, FALSE);
                } else {
                    Nat::SET_VEHICLE_LIVERY(veh, it.param2);
                }
                break;
            case ACT_SET_XENON_COLOR:
                Nat::TOGGLE_VEHICLE_MOD(veh, MOD_XENON, TRUE);
                Nat::SET_VEHICLE_LIGHTS(veh, 2);
                Nat::SET_VEHICLE_XENON_LIGHTS_COLOR(veh, it.param1);
                break;
            case ACT_SET_NEON_COLOR:
                Nat::SET_VEHICLE_NEON_LIGHTS_COLOUR(veh, NEON_AND_SMOKE_COLORS[it.param1].r, NEON_AND_SMOKE_COLORS[it.param1].g, NEON_AND_SMOKE_COLORS[it.param1].b);
                break;
            case ACT_SET_TIRE_SMOKE:
                Nat::TOGGLE_VEHICLE_MOD(veh, MOD_TIRESMOKE, TRUE);
                Nat::SET_VEHICLE_TYRE_SMOKE_COLOR(veh, NEON_AND_SMOKE_COLORS[it.param1].r, NEON_AND_SMOKE_COLORS[it.param1].g, NEON_AND_SMOKE_COLORS[it.param1].b);
                break;
            default:
                break;
        }
    }

    void PushMenu(MenuId nextId, const std::string& subTitle, int p1, int p2, CamPreset cam) {
        StackFrame f;
        f.id = currentMenu;
        f.subtitle = currentSubtitle;
        f.param1 = currentParam1;
        f.param2 = currentParam2;
        f.selectedIdx = selected;
        f.scrollOffset = scroll;
        stack.push_back(f);

        currentMenu = nextId;
        currentSubtitle = subTitle;
        currentParam1 = p1;
        currentParam2 = p2;
        selected = 0;
        scroll = 0;

        CaptureState();
        ApplyDoorsForCategory(cam);
        camera.SetPreset(cam, veh);
        BuildMenu();
        PreviewSelected();
    }

    void PopMenu() {
        RevertPreview();
        saved.active = false;
        if (stack.empty()) {
            Close(true);
            return;
        }
        StackFrame prev = stack.back();
        stack.pop_back();
        currentMenu = prev.id;
        currentSubtitle = prev.subtitle;
        currentParam1 = prev.param1;
        currentParam2 = prev.param2;
        selected = prev.selectedIdx;
        scroll = prev.scrollOffset;

        Nat::SET_VEHICLE_DOORS_SHUT(veh, FALSE);
        camera.SetPreset(CAM_DEFAULT, veh);
        BuildMenu();
    }

    void PerformUpgrade(int upgradeIdx) {
        if (upgradeIdx < 0 || upgradeIdx >= (int)(sizeof(BENNYS_UPGRADES) / sizeof(BENNYS_UPGRADES[0]))) return;
        const UpgradeEntry& up = BENNYS_UPGRADES[upgradeIdx];
        Hash targetHash = Nat::GET_HASH_KEY(up.targetModel);
        if (!Nat::IS_MODEL_IN_CDIMAGE(targetHash) || !Nat::IS_MODEL_VALID(targetHash)) {
            ShowNotification("~r~Vehicle model not available in this game version.");
            return;
        }
        if (!TryChargeMoney(up.price)) return;

        Nat::REQUEST_MODEL(targetHash);
        int deadline = Nat::GET_GAME_TIMER() + 4000;
        while (!Nat::HAS_MODEL_LOADED(targetHash) && Nat::GET_GAME_TIMER() < deadline) {
            WAIT(0);
        }
        if (!Nat::HAS_MODEL_LOADED(targetHash)) {
            ShowNotification("~r~Failed to load upgraded vehicle model.");
            return;
        }

        int pri = 0, sec = 0, pearl = 0, wheelCol = 0;
        Nat::GET_VEHICLE_COLOURS(veh, &pri, &sec);
        Nat::GET_VEHICLE_EXTRA_COLOURS(veh, &pearl, &wheelCol);
        int plateIdx = Nat::GET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh);
        const char* plateTxtPtr = Nat::GET_VEHICLE_NUMBER_PLATE_TEXT(veh);
        std::string plateTxt = plateTxtPtr ? plateTxtPtr : "BENNYS";

        Vehicle oldVeh = veh;
        Ped ped = Nat::PLAYER_PED_ID();

        Vehicle newVeh = Nat::CREATE_VEHICLE(targetHash, SHOP_X, SHOP_Y, SHOP_Z, SHOP_HEADING, FALSE, FALSE);
        Nat::SET_MODEL_AS_NO_LONGER_NEEDED(targetHash);
        if (!Nat::DOES_ENTITY_EXIST(newVeh)) return;

        Nat::SET_ENTITY_AS_MISSION_ENTITY(newVeh, TRUE, TRUE);
        Nat::SET_VEHICLE_MOD_KIT(newVeh, 0);
        Nat::SET_VEHICLE_COLOURS(newVeh, pri, sec);
        Nat::SET_VEHICLE_EXTRA_COLOURS(newVeh, pearl, wheelCol);
        Nat::SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(newVeh, plateIdx);
        Nat::SET_VEHICLE_NUMBER_PLATE_TEXT(newVeh, plateTxt.c_str());
        Nat::SET_VEHICLE_ON_GROUND_PROPERLY(newVeh);
        Nat::SET_VEHICLE_ENGINE_ON(newVeh, TRUE, TRUE, FALSE);
        Nat::FREEZE_ENTITY_POSITION(newVeh, TRUE);

        Nat::SET_PED_INTO_VEHICLE(ped, newVeh, -1);
        if (Nat::DOES_ENTITY_EXIST(oldVeh)) {
            Nat::SET_ENTITY_AS_MISSION_ENTITY(oldVeh, TRUE, TRUE);
            Nat::DELETE_VEHICLE(&oldVeh);
        }

        veh = newVeh;
        Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
        ShowNotification("~g~Upgraded to " + std::string(up.displayName) + "!");

        stack.clear();
        currentMenu = MENU_ROOT;
        selected = 0;
        scroll = 0;
        saved.active = false;
        camera.SetPreset(CAM_DEFAULT, veh);
        BuildMenu();
    }

    void ConfirmSelected() {
        if (items.empty() || selected < 0 || selected >= (int)items.size() || !Nat::DOES_ENTITY_EXIST(veh)) return;
        const MenuItem it = items[selected];

        switch (it.action) {
            case ACT_OPEN_SUBMENU:
                Nat::PLAY_SOUND_FRONTEND(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
                PushMenu((MenuId)it.param1, it.label, it.param2, 0, it.camPreset);
                break;

            case ACT_OPEN_MOD_LIST:
                Nat::PLAY_SOUND_FRONTEND(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
                PushMenu(MENU_MOD_LIST, it.label, it.param1, 0, it.camPreset);
                break;

            case ACT_OPEN_COLOR_LIST:
                Nat::PLAY_SOUND_FRONTEND(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
                PushMenu(MENU_COLOR_LIST, it.label, it.param1, it.param2, it.camPreset);
                break;

            case ACT_OPEN_WHEEL_TYPE:
                Nat::PLAY_SOUND_FRONTEND(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
                PushMenu(MENU_WHEEL_TYPE, it.label, it.param1, it.param2, CAM_WHEELS);
                break;

            case ACT_REPAIR:
                if (TryChargeMoney(it.price)) {
                    Nat::SET_VEHICLE_FIXED(veh);
                    Nat::SET_VEHICLE_DEFORMATION_FIXED(veh);
                    Nat::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
                    Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
                    BuildMenu();
                }
                break;

            case ACT_UPGRADE_VEH:
                PerformUpgrade(it.param1);
                break;

            case ACT_APPLY_MOD:
            case ACT_APPLY_WHEEL:
            case ACT_SET_COLOR:
            case ACT_SET_PLATE:
            case ACT_SET_TINT:
            case ACT_SET_LIVERY:
            case ACT_SET_XENON_COLOR:
            case ACT_SET_NEON_COLOR:
            case ACT_SET_TIRE_SMOKE:
                if (it.equipped) {
                    Nat::PLAY_SOUND_FRONTEND(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
                    return;
                }
                if (TryChargeMoney(it.price)) {
                    PreviewSelected();
                    if (it.action == ACT_SET_COLOR) {
                        Nat::CLEAR_PLAYER_WANTED_LEVEL(Nat::PLAYER_ID());
                    }
                    CaptureState();
                    Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
                    int prevSel = selected;
                    int prevScroll = scroll;
                    BuildMenu();
                    selected = prevSel;
                    scroll = prevScroll;
                }
                break;

            case ACT_TOGGLE_TURBO: {
                bool on = Nat::IS_TOGGLE_MOD_ON(veh, MOD_TURBO) != FALSE;
                if (!on && !TryChargeMoney(it.price)) return;
                Nat::TOGGLE_VEHICLE_MOD(veh, MOD_TURBO, !on);
                Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
                int prevSel = selected;
                BuildMenu();
                selected = prevSel;
                break;
            }

            case ACT_TOGGLE_XENON: {
                bool on = Nat::IS_TOGGLE_MOD_ON(veh, MOD_XENON) != FALSE;
                if (!on && !TryChargeMoney(it.price)) return;
                Nat::TOGGLE_VEHICLE_MOD(veh, MOD_XENON, !on);
                Nat::SET_VEHICLE_LIGHTS(veh, 2);
                Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
                int prevSel = selected;
                BuildMenu();
                selected = prevSel;
                break;
            }

            case ACT_SET_NEON_ALL: {
                bool enable = (it.param1 == 1);
                if (enable && !TryChargeMoney(it.price)) return;
                for (int i = 0; i < 4; ++i) Nat::SET_VEHICLE_NEON_LIGHT_ENABLED(veh, i, enable ? TRUE : FALSE);
                Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
                int prevSel = selected;
                BuildMenu();
                selected = prevSel;
                break;
            }

            case ACT_TOGGLE_NEON_SIDE: {
                bool on = Nat::IS_VEHICLE_NEON_LIGHT_ENABLED(veh, it.param1) != FALSE;
                if (!on && !TryChargeMoney(it.price)) return;
                Nat::SET_VEHICLE_NEON_LIGHT_ENABLED(veh, it.param1, on ? FALSE : TRUE);
                Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
                int prevSel = selected;
                BuildMenu();
                selected = prevSel;
                break;
            }

            case ACT_TOGGLE_CUSTOM_TIRES: {
                bool custom = Nat::GET_VEHICLE_MOD_VARIATION(veh, MOD_FRONTWHEELS) != FALSE;
                if (!custom && !TryChargeMoney(it.price)) return;
                int curFront = Nat::GET_VEHICLE_MOD(veh, MOD_FRONTWHEELS);
                Nat::SET_VEHICLE_MOD(veh, MOD_FRONTWHEELS, curFront, custom ? FALSE : TRUE);
                if (Nat::IS_THIS_MODEL_A_BIKE(Nat::GET_ENTITY_MODEL(veh))) {
                    int curBack = Nat::GET_VEHICLE_MOD(veh, MOD_BACKWHEELS);
                    Nat::SET_VEHICLE_MOD(veh, MOD_BACKWHEELS, curBack, custom ? FALSE : TRUE);
                }
                Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
                int prevSel = selected;
                BuildMenu();
                selected = prevSel;
                break;
            }

            case ACT_TOGGLE_BULLETPROOF: {
                bool bp = Nat::GET_VEHICLE_TYRES_CAN_BURST(veh) == FALSE;
                if (!bp && !TryChargeMoney(it.price)) return;
                Nat::SET_VEHICLE_TYRES_CAN_BURST(veh, bp ? TRUE : FALSE);
                Nat::PLAY_SOUND_FRONTEND(-1, "PURCHASE", "HUD_LIQUOR_STORE_SOUNDSET", TRUE);
                int prevSel = selected;
                BuildMenu();
                selected = prevSel;
                break;
            }

            case ACT_TOGGLE_DOOR: {
                bool open = Nat::GET_VEHICLE_DOOR_ANGLE_RATIO(veh, it.param1) > 0.1f;
                if (open) Nat::SET_VEHICLE_DOOR_SHUT(veh, it.param1, FALSE);
                else Nat::SET_VEHICLE_DOOR_OPEN(veh, it.param1, FALSE, FALSE);
                Nat::PLAY_SOUND_FRONTEND(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
                int prevSel = selected;
                BuildMenu();
                selected = prevSel;
                break;
            }

            default:
                break;
        }
    }

    void Open(Vehicle v, bool insideRealInterior) {
        if (!Nat::DOES_ENTITY_EXIST(v)) return;
        veh = v;
        isOpen = true;
        stack.clear();
        currentMenu = MENU_ROOT;
        selected = 0;
        scroll = 0;
        saved.active = false;

        Nat::SET_VEHICLE_MOD_KIT(veh, 0);
        Nat::SET_VEHICLE_FORWARD_SPEED(veh, 0.0f);
        if (insideRealInterior) {
            Nat::SET_ENTITY_COORDS(veh, SHOP_X, SHOP_Y, SHOP_Z, FALSE, FALSE, FALSE, FALSE);
            Nat::SET_ENTITY_HEADING(veh, SHOP_HEADING);
        } else {
            Nat::SET_ENTITY_COORDS(veh, OUTSIDE_BAY_X, OUTSIDE_BAY_Y, OUTSIDE_BAY_Z, FALSE, FALSE, FALSE, FALSE);
            Nat::SET_ENTITY_HEADING(veh, OUTSIDE_BAY_HEADING);
        }
        Nat::SET_VEHICLE_ON_GROUND_PROPERLY(veh);
        Nat::SET_VEHICLE_ENGINE_ON(veh, TRUE, TRUE, FALSE);
        Nat::FREEZE_ENTITY_POSITION(veh, TRUE);

        camera.Start(veh);
        BuildMenu();
        Nat::PLAY_SOUND_FRONTEND(-1, "SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
    }

    void Close(bool moveOutside) {
        if (!isOpen) return;
        RevertPreview();
        saved.active = false;
        isOpen = false;
        stack.clear();
        items.clear();

        camera.Stop();

        if (Nat::DOES_ENTITY_EXIST(veh)) {
            Nat::SET_VEHICLE_DOORS_SHUT(veh, FALSE);
            Nat::SET_VEHICLE_LIGHTS(veh, 0);
            Nat::FREEZE_ENTITY_POSITION(veh, FALSE);
            if (moveOutside) {
                Nat::SET_ENTITY_COORDS(veh, EXIT_X, EXIT_Y, EXIT_Z, FALSE, FALSE, FALSE, FALSE);
                Nat::SET_ENTITY_HEADING(veh, EXIT_HEADING);
                Nat::SET_VEHICLE_ON_GROUND_PROPERLY(veh);
                Nat::SET_VEHICLE_FORWARD_SPEED(veh, 4.0f);
            }
        }
        veh = 0;
        exitCooldownUntil = Nat::GET_GAME_TIMER() + 3500;
    }

    void DrawTextLine(const char* text, float x, float y, float scale, int font, int r, int g, int b, int a, bool center, bool rightJustify, float wrapEnd = 0.99f) {
        Nat::SET_TEXT_FONT(font);
        Nat::SET_TEXT_SCALE(scale, scale);
        Nat::SET_TEXT_COLOUR(r, g, b, a);
        Nat::SET_TEXT_CENTRE(center ? TRUE : FALSE);
        Nat::SET_TEXT_RIGHT_JUSTIFY(rightJustify ? TRUE : FALSE);
        if (rightJustify) Nat::SET_TEXT_WRAP(0.0f, wrapEnd);
        Nat::BEGIN_TEXT_COMMAND_DISPLAY_TEXT("STRING");
        Nat::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(text);
        Nat::END_TEXT_COMMAND_DISPLAY_TEXT(x, y);
    }

    void Render() {
        if (!isOpen) return;

        const float menuX = 0.14f;
        const float menuW = 0.24f;
        const float leftX = menuX - menuW * 0.5f + 0.007f;
        const float rightX = menuX + menuW * 0.5f - 0.007f;
        const float bannerY = 0.095f;
        const float bannerH = 0.085f;
        const float subY = bannerY + bannerH * 0.5f + 0.017f;
        const float subH = 0.034f;
        const float rowH = 0.034f;
        const int maxVisible = 10;

        Nat::DRAW_RECT(menuX, bannerY, menuW, bannerH, 138, 22, 22, 235);
        Nat::DRAW_RECT(menuX, bannerY + bannerH * 0.5f - 0.002f, menuW, 0.004f, 218, 165, 32, 255);
        DrawTextLine("BENNY'S", menuX, bannerY - 0.036f, 0.72f, 1, 255, 220, 110, 255, true, false);
        DrawTextLine("ORIGINAL MOTOR WORKS", menuX, bannerY + 0.006f, 0.30f, 0, 255, 255, 255, 230, true, false);

        Nat::DRAW_RECT(menuX, subY, menuW, subH, 12, 12, 12, 235);
        DrawTextLine(currentSubtitle.c_str(), leftX, subY - 0.012f, 0.32f, 0, 235, 195, 70, 255, false, false);

        char counterBuf[32];
        int total = (int)items.size();
        std::snprintf(counterBuf, sizeof(counterBuf), "%d / %d", total > 0 ? (selected + 1) : 0, total);
        DrawTextLine(counterBuf, rightX, subY - 0.012f, 0.30f, 0, 220, 220, 220, 255, false, true, rightX);

        if (selected < scroll) scroll = selected;
        if (selected >= scroll + maxVisible) scroll = selected - maxVisible + 1;
        if (scroll < 0) scroll = 0;

        int visibleCount = (std::min)(maxVisible, total - scroll);
        float startY = subY + subH * 0.5f + rowH * 0.5f;

        for (int i = 0; i < visibleCount; ++i) {
            int idx = scroll + i;
            const MenuItem& it = items[idx];
            float ry = startY + i * rowH;
            bool isSel = (idx == selected);

            if (isSel) {
                Nat::DRAW_RECT(menuX, ry, menuW, rowH, 240, 240, 240, 245);
                DrawTextLine(it.label.c_str(), leftX, ry - 0.013f, 0.33f, 0, 15, 15, 15, 255, false, false);
                if (!it.rightText.empty()) {
                    DrawTextLine(it.rightText.c_str(), rightX, ry - 0.013f, 0.31f, 0, 15, 15, 15, 255, false, true, rightX);
                }
            } else {
                Nat::DRAW_RECT(menuX, ry, menuW, rowH, 18, 18, 18, 200);
                DrawTextLine(it.label.c_str(), leftX, ry - 0.013f, 0.33f, 0, 240, 240, 240, 255, false, false);
                if (!it.rightText.empty()) {
                    int rr = it.equipped ? 110 : 210;
                    int rg = it.equipped ? 235 : 210;
                    int rb = it.equipped ? 120 : 210;
                    DrawTextLine(it.rightText.c_str(), rightX, ry - 0.013f, 0.31f, 0, rr, rg, rb, 255, false, true, rightX);
                }
            }
        }

        float footY = startY + visibleCount * rowH;
        Nat::DRAW_RECT(menuX, footY, menuW, 0.028f, 12, 12, 12, 230);
        DrawTextLine("Up/Down: Browse | Enter/A: Select | Back/B: Return | Q/E: Camera", leftX, footY - 0.010f, 0.24f, 0, 190, 190, 190, 255, false, false);
    }

    void Tick() {
        if (!isOpen) return;

        Ped ped = Nat::PLAYER_PED_ID();
        if (!Nat::DOES_ENTITY_EXIST(veh) || Nat::IS_ENTITY_DEAD(veh) || Nat::IS_ENTITY_DEAD(ped) || !Nat::IS_PED_IN_ANY_VEHICLE(ped, FALSE)) {
            Close(false);
            return;
        }

        Nat::HIDE_HUD_AND_RADAR_THIS_FRAME();
        Nat::DISABLE_ALL_CONTROL_ACTIONS(0);

        float camDelta = 0.0f;
        if (Nat::IS_DISABLED_CONTROL_PRESSED(0, 44)) camDelta -= 1.8f;
        if (Nat::IS_DISABLED_CONTROL_PRESSED(0, 38)) camDelta += 1.8f;
        float stickX = Nat::GET_DISABLED_CONTROL_NORMAL(0, 220);
        if (std::fabs(stickX) > 0.15f) camDelta += stickX * 2.2f;
        camera.Update(veh, camDelta);

        int now = Nat::GET_GAME_TIMER();
        bool up = Nat::IS_DISABLED_CONTROL_JUST_PRESSED(0, 172) != FALSE;
        bool down = Nat::IS_DISABLED_CONTROL_JUST_PRESSED(0, 173) != FALSE;
        bool accept = Nat::IS_DISABLED_CONTROL_JUST_PRESSED(0, 176) != FALSE;
        bool back = Nat::IS_DISABLED_CONTROL_JUST_PRESSED(0, 177) != FALSE;

        if (!up && Nat::IS_DISABLED_CONTROL_PRESSED(0, 172) && now > holdTimer) {
            up = true;
            holdTimer = now + 110;
        } else if (!down && Nat::IS_DISABLED_CONTROL_PRESSED(0, 173) && now > holdTimer) {
            down = true;
            holdTimer = now + 110;
        } else if (up || down) {
            holdTimer = now + 260;
        }

        int total = (int)items.size();
        if (up && total > 0) {
            selected = (selected - 1 + total) % total;
            Nat::PLAY_SOUND_FRONTEND(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
            PreviewSelected();
        } else if (down && total > 0) {
            selected = (selected + 1) % total;
            Nat::PLAY_SOUND_FRONTEND(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
            PreviewSelected();
        } else if (accept) {
            ConfirmSelected();
        } else if (back) {
            Nat::PLAY_SOUND_FRONTEND(-1, "BACK", "HUD_FRONTEND_DEFAULT_SOUNDSET", TRUE);
            PopMenu();
        }

        Render();
    }
};

} // namespace Bennys

// ============================================================================
// 7. SCRIPTHOOKV ENTRY POINT
// ============================================================================
void ScriptMain() {
    Bennys::MapManager mapMgr;
    Bennys::BennysWorkshop shop;

    while (true) {
        Ped ped = Nat::PLAYER_PED_ID();
        if (Nat::DOES_ENTITY_EXIST(ped) && !Nat::IS_ENTITY_DEAD(ped)) {
            Vector3 pos = Nat::GET_ENTITY_COORDS(ped, TRUE);
            mapMgr.UpdateNearShop(pos, shop.isOpen);

            if (shop.isOpen) {
                shop.Tick();
            } else if (Nat::GET_GAME_TIMER() > shop.exitCooldownUntil) {
                bool realInterior = mapMgr.IsBennysInteriorActive();
                float distInside  = Bennys::Dist3D(pos, Bennys::SHOP_X, Bennys::SHOP_Y, Bennys::SHOP_Z);
                float distOutside = Bennys::Dist3D(pos, Bennys::OUTSIDE_BAY_X, Bennys::OUTSIDE_BAY_Y, Bennys::OUTSIDE_BAY_Z);
                bool inTriggerZone = (realInterior && distInside < 6.5f) || (!realInterior && distOutside < 4.5f);

                if (inTriggerZone && Nat::IS_PED_IN_ANY_VEHICLE(ped, FALSE)) {
                    Vehicle v = Nat::GET_VEHICLE_PED_IS_IN(ped, FALSE);
                    if (Nat::DOES_ENTITY_EXIST(v) && !Nat::IS_ENTITY_DEAD(v) && Nat::GET_PED_IN_VEHICLE_SEAT(v, -1) == ped) {
                        Hash vModel = Nat::GET_ENTITY_MODEL(v);
                        int vClass = Nat::GET_VEHICLE_CLASS(v);
                        bool validType = (Nat::IS_THIS_MODEL_A_CAR(vModel) || Nat::IS_THIS_MODEL_A_BIKE(vModel) || Nat::IS_THIS_MODEL_A_QUADBIKE(vModel))
                                         && vClass != 13 && vClass != 14 && vClass != 15 && vClass != 16 && vClass != 21;
                        if (validType) {
                            bool slowEnough = (Nat::GET_ENTITY_SPEED(v) < 5.0f);
                            bool honked = (Nat::IS_HORN_ACTIVE(v) != FALSE);
                            if (slowEnough || honked) {
                                shop.Open(v, realInterior);
                            } else {
                                Bennys::ShowHelpText("Slow down or honk to enter ~y~Benny's Original Motor Works~s~.");
                            }
                        }
                    }
                }
            }
        } else if (shop.isOpen) {
            shop.Close(false);
        }

        WAIT(0);
    }
}
