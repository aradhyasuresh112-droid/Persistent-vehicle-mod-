/*
 * Seats (ScriptHookV C++ .asi Edition)
 * Standalone single-file recreation of Seats v1.2.1 (GTAxPRO)
 *
 * Controls:
 *  - F (Keyboard) / Y or Triangle (Controller): Sit down / Stand up
 *  - B (Keyboard) / R3 (Controller): Toggle seat map blips
 */

#include "script.h"

#include <cmath>
#include <cstdlib>
#include <vector>

// Explicit global entry point required by main.cpp (DllMain -> scriptRegister)
void ScriptMain();

// =========================================================================
// Constants & Controls (GTA V native Control IDs - Keyboard + Controller)
// =========================================================================
static constexpr int CTRL_SIT_KEY          = 23; // INPUT_ENTER ('F' / Y / Triangle)
static constexpr int CTRL_TOGGLE_BLIPS_KEY = 29; // INPUT_SPECIAL_ABILITY_SECONDARY ('B' / R3)
static constexpr int CTRL_MOVE_LR          = 30; // INPUT_MOVE_LR
static constexpr int CTRL_MOVE_UD          = 31; // INPUT_MOVE_UD
static constexpr int CTRL_JUMP             = 22; // INPUT_JUMP

static constexpr float PROP_SCAN_RADIUS      = 2.6f;
static constexpr float WORLD_SEAT_RADIUS     = 2.0f;
static constexpr float VEHICLE_SAFE_RADIUS   = 2.4f;
static constexpr float WALK_TIMEOUT_MS       = 4500.0f;
static constexpr float SLIDE_TIMEOUT_MS      = 1500.0f;
static constexpr float ENTER_TIMEOUT_MS      = 5000.0f;
static constexpr float EXIT_TIMEOUT_MS       = 4500.0f;
static constexpr int   IDLE_VARIATION_MIN_MS = 9000;
static constexpr int   IDLE_VARIATION_MAX_MS = 18000;
static constexpr float PI_F                  = 3.14159265f;

// =========================================================================
// State Machine (matches Seats.dll enum stages)
// =========================================================================
enum SeatState
{
	STATE_NONE = 0,
	STATE_WALK,
	STATE_SLIDE,
	STATE_CLIMB,
	STATE_ENTER,
	STATE_IDLE,
	STATE_EXIT
};

enum SeatStyle
{
	STYLE_BENCH = 0, // Standard bench / chair sitting
	STYLE_WALL       // Elevated wall / ledge / wooden cube sitting
};

// =========================================================================
// Animation Set Definitions (Verified Base-Game GTA V Dictionaries & Clips)
// =========================================================================
struct AnimClip
{
	const char* dict;
	const char* clip;
};

struct SeatAnimProfile
{
	AnimClip enter;
	AnimClip base;
	AnimClip idleA;
	AnimClip idleB;
	AnimClip idleC;
	AnimClip exit;
};

static const SeatAnimProfile ANIM_BENCH_MALE = {
	{ "amb@prop_human_seat_chair@male@generic@enter",  "enter_forward" },
	{ "amb@prop_human_seat_chair@male@generic@base",   "base" },
	{ "amb@prop_human_seat_chair@male@generic@idle_a", "idle_a" },
	{ "amb@prop_human_seat_chair@male@generic@idle_a", "idle_b" },
	{ "amb@prop_human_seat_chair@male@generic@idle_a", "idle_c" },
	{ "amb@prop_human_seat_chair@male@generic@exit",   "exit_forward" }
};

static const SeatAnimProfile ANIM_BENCH_FEMALE = {
	{ "amb@prop_human_seat_chair@female@proper@enter",  "enter_fwd" },
	{ "amb@prop_human_seat_chair@female@proper@base",   "base" },
	{ "amb@prop_human_seat_chair@female@proper@idle_a", "idle_a" },
	{ "amb@prop_human_seat_chair@female@proper@idle_a", "idle_b" },
	{ "amb@prop_human_seat_chair@female@proper@idle_a", "idle_c" },
	{ "amb@prop_human_seat_chair@female@proper@exit",   "exit_forward" }
};

static const SeatAnimProfile ANIM_WALL_MALE = {
	{ "amb@world_human_seat_wall@male@hands_by_sides@enter",  "enter_low_fwd" },
	{ "amb@world_human_seat_wall@male@hands_by_sides@base",   "base" },
	{ "amb@world_human_seat_wall@male@hands_by_sides@idle_a", "idle_a" },
	{ "amb@world_human_seat_wall@male@hands_by_sides@idle_a", "idle_b" },
	{ "amb@world_human_seat_wall@male@hands_by_sides@idle_a", "idle_a" },
	{ "amb@world_human_seat_wall@male@hands_by_sides@exit",   "back_to_wall" }
};

static const SeatAnimProfile ANIM_WALL_FEMALE = {
	{ "amb@world_human_seat_wall@female@hands_by_sides@enter",  "enter_fwd_from_ledge" },
	{ "amb@world_human_seat_wall@female@hands_by_sides@base",   "base" },
	{ "amb@world_human_seat_wall@female@hands_by_sides@idle_a", "idle_a" },
	{ "amb@world_human_seat_wall@female@hands_by_sides@idle_a", "idle_b" },
	{ "amb@world_human_seat_wall@female@hands_by_sides@idle_a", "idle_a" },
	{ "amb@world_human_seat_wall@female@hands_by_sides@exit",   "exit_back_to_ledge" }
};

// =========================================================================
// Seat Prop Definitions (Los Santos Benches, Chairs, Stools)
// =========================================================================
struct SeatPropDef
{
	const char* modelName;
	float offsetY;
	float offsetZ;
	float headingOffset;
	float halfWidth;
	SeatStyle style;
};

static const SeatPropDef SEAT_PROPS[] = {
	{ "prop_bench_01a",        -0.05f, 0.45f, 180.0f, 0.65f, STYLE_BENCH },
	{ "prop_bench_01b",        -0.05f, 0.45f, 180.0f, 0.65f, STYLE_BENCH },
	{ "prop_bench_01c",        -0.05f, 0.45f, 180.0f, 0.65f, STYLE_BENCH },
	{ "prop_bench_02",         -0.05f, 0.45f, 180.0f, 0.65f, STYLE_BENCH },
	{ "prop_bench_03",         -0.05f, 0.45f, 180.0f, 0.65f, STYLE_BENCH },
	{ "prop_bench_04",         -0.05f, 0.48f, 180.0f, 0.60f, STYLE_BENCH },
	{ "prop_bench_05",         -0.05f, 0.45f, 180.0f, 0.60f, STYLE_BENCH },
	{ "prop_bench_06",         -0.05f, 0.48f, 180.0f, 0.65f, STYLE_BENCH },
	{ "prop_bench_07",         -0.05f, 0.45f, 180.0f, 0.65f, STYLE_BENCH },
	{ "prop_bench_08",         -0.05f, 0.45f, 180.0f, 0.65f, STYLE_BENCH },
	{ "prop_bench_09",         -0.05f, 0.48f, 180.0f, 0.55f, STYLE_BENCH },
	{ "prop_bench_10",         -0.05f, 0.45f, 180.0f, 0.60f, STYLE_BENCH },
	{ "prop_bench_11",         -0.05f, 0.45f, 180.0f, 0.60f, STYLE_BENCH },
	{ "prop_fib_3b_bench",     -0.05f, 0.45f, 180.0f, 0.60f, STYLE_BENCH },
	{ "prop_ld_bench01",       -0.05f, 0.45f, 180.0f, 0.60f, STYLE_BENCH },
	{ "prop_wait_bench_01",    -0.05f, 0.45f, 180.0f, 0.60f, STYLE_BENCH },
	{ "v_ilev_fh_dineeamesa",   0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_01a",         0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_01b",         0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_02",          0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_04a",         0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_04b",         0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_05",          0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_06",          0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_07",          0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_08",          0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_09",          0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chair_10",          0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_chateau_chair_01",  0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_cs_office_chair",   0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_direct_chair_01",   0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_direct_chair_02",   0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_gc_chair02",        0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_off_chair_01",      0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_off_chair_03",      0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_off_chair_04",      0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_off_chair_05",      0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_old_deck_chair",    0.00f, 0.42f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_old_wood_chair",    0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_rock_chair_01",     0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_skid_chair_01",     0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_skid_chair_02",     0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_sol_chair",         0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "prop_table_04_chr",      0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "v_club_officechair",     0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "v_corp_bk_chair3",       0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "v_corp_cd_chair",        0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "v_corp_offchair",        0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "v_ilev_chair02_ped",     0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "v_ilev_hd_chair",        0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "v_ilev_p_easychair",     0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH },
	{ "v_ret_gc_chair03",       0.00f, 0.45f, 180.0f, 0.00f, STYLE_BENCH }
};

static constexpr int SEAT_PROP_COUNT = static_cast<int>(sizeof(SEAT_PROPS) / sizeof(SEAT_PROPS[0]));

// =========================================================================
// World Seats (Legion Square Walls, Del Perro Pier Wooden Cubes, Ledges)
// =========================================================================
struct WorldSeat
{
	float x, y, z;
	float heading;
	float approachDist;
	SeatStyle style;
	const char* label;
};

static const WorldSeat WORLD_SEATS[] = {
	{  195.17f,  -933.77f,  30.69f, 144.0f, 0.75f, STYLE_WALL, "Legion Square Wall" },
	{  199.45f,  -936.90f,  30.69f, 144.0f, 0.75f, STYLE_WALL, "Legion Square Wall" },
	{  205.80f,  -927.50f,  30.69f, 234.0f, 0.75f, STYLE_WALL, "Legion Square Wall" },
	{  186.20f,  -920.80f,  30.69f,  54.0f, 0.75f, STYLE_WALL, "Legion Square Wall" },
	{  179.90f,  -911.40f,  30.69f, 324.0f, 0.75f, STYLE_WALL, "Legion Square Wall" },
	{ -1845.10f, -1225.40f, 13.02f, 320.0f, 0.75f, STYLE_WALL, "Del Perro Pier Cube" },
	{ -1838.60f, -1219.90f, 13.02f, 320.0f, 0.75f, STYLE_WALL, "Del Perro Pier Cube" },
	{ -1827.50f, -1211.20f, 13.02f, 140.0f, 0.75f, STYLE_WALL, "Del Perro Pier Cube" },
	{ -1815.40f, -1201.30f, 13.02f, 140.0f, 0.75f, STYLE_WALL, "Del Perro Pier Cube" },
	{ -1742.30f, -1129.60f, 13.02f,  50.0f, 0.75f, STYLE_WALL, "Del Perro Pier Cube" },
	{ -1392.40f, -1324.60f,  4.15f, 290.0f, 0.75f, STYLE_WALL, "Vespucci Ledge" },
	{ -1366.80f, -1262.10f,  4.50f, 290.0f, 0.75f, STYLE_WALL, "Vespucci Ledge" },
	{  -438.80f,  1076.10f, 327.68f, 165.0f, 0.75f, STYLE_WALL, "Observatory Ledge" },
	{  -414.50f,  1080.90f, 327.68f, 165.0f, 0.75f, STYLE_WALL, "Observatory Ledge" },
	{  -275.40f,  -202.90f,  38.22f,  25.0f, 0.75f, STYLE_WALL, "Rockford Plaza Ledge" },
	{  1105.20f,  -645.10f,  56.82f, 100.0f, 0.75f, STYLE_WALL, "Mirror Park Ledge" }
};

static constexpr int WORLD_SEAT_COUNT = static_cast<int>(sizeof(WORLD_SEATS) / sizeof(WORLD_SEATS[0]));

// =========================================================================
// Runtime Session State
// =========================================================================
struct ActiveSeat
{
	bool      valid;
	bool      isProp;
	Object    propHandle;
	float     seatX, seatY, seatZ;
	float     approachX, approachY, approachZ;
	float     heading;
	SeatStyle style;
};

static SeatState         g_state           = STATE_NONE;
static ActiveSeat        g_activeSeat      = {};
static Ped               g_trackedPed      = 0;
static DWORD             g_stateStartTime  = 0;
static DWORD             g_nextIdleVarTime = 0;
static bool              g_playingIdleVar  = false;
static AnimClip          g_currentClip     = { nullptr, nullptr };
static bool              g_blipsEnabled    = true;
static std::vector<Blip> g_seatBlips;
static Hash              g_propHashes[SEAT_PROP_COUNT] = {};
static bool              g_hashesInit      = false;

// =========================================================================
// Math & Helper Utilities
// =========================================================================
static float DegToRad(float deg)
{
	return deg * (PI_F / 180.0f);
}

static float NormalizeHeading(float h)
{
	while (h < 0.0f)    h += 360.0f;
	while (h >= 360.0f) h -= 360.0f;
	return h;
}

static float HeadingDiff(float a, float b)
{
	float d = NormalizeHeading(a) - NormalizeHeading(b);
	if (d > 180.0f)  d -= 360.0f;
	if (d < -180.0f) d += 360.0f;
	return std::fabs(d);
}

static float Dist3D(float x1, float y1, float z1, float x2, float y2, float z2)
{
	float dx = x1 - x2;
	float dy = y1 - y2;
	float dz = z1 - z2;
	return std::sqrt(dx * dx + dy * dy + dz * dz);
}

static float Dist2D(float x1, float y1, float x2, float y2)
{
	float dx = x1 - x2;
	float dy = y1 - y2;
	return std::sqrt(dx * dx + dy * dy);
}

static float ClampF(float v, float lo, float hi)
{
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

static void HeadingToForward(float headingDeg, float& outX, float& outY)
{
	float rad = DegToRad(headingDeg);
	outX = -std::sin(rad);
	outY =  std::cos(rad);
}

static void ShowHelpTextThisFrame(const char* text)
{
	UI::_SET_TEXT_COMPONENT_FORMAT(const_cast<char*>("STRING"));
	UI::_ADD_TEXT_COMPONENT_STRING(const_cast<char*>(text));
	UI::_DISPLAY_HELP_TEXT_FROM_STRING_LABEL(0, FALSE, TRUE, -1);
}

static void ShowNotification(const char* text)
{
	UI::_SET_NOTIFICATION_TEXT_ENTRY(const_cast<char*>("STRING"));
	UI::_ADD_TEXT_COMPONENT_STRING(const_cast<char*>(text));
	UI::_DRAW_NOTIFICATION(FALSE, FALSE);
}

static void InitPropHashes()
{
	if (g_hashesInit) return;
	for (int i = 0; i < SEAT_PROP_COUNT; ++i)
	{
		g_propHashes[i] = GAMEPLAY::GET_HASH_KEY(const_cast<char*>(SEAT_PROPS[i].modelName));
	}
	g_hashesInit = true;
}

static const SeatAnimProfile& GetAnimProfile(Ped ped, SeatStyle style)
{
	bool isMale = (PED::IS_PED_MALE(ped) != FALSE);
	if (style == STYLE_WALL)
	{
		return isMale ? ANIM_WALL_MALE : ANIM_WALL_FEMALE;
	}
	return isMale ? ANIM_BENCH_MALE : ANIM_BENCH_FEMALE;
}

static bool RequestAnimDictBlocking(const char* dict, DWORD timeoutMs = 1500)
{
	if (!dict) return false;
	STREAMING::REQUEST_ANIM_DICT(const_cast<char*>(dict));
	DWORD start = GAMEPLAY::GET_GAME_TIMER();
	while (!STREAMING::HAS_ANIM_DICT_LOADED(const_cast<char*>(dict)))
	{
		if (GAMEPLAY::GET_GAME_TIMER() - start > timeoutMs)
		{
			return false;
		}
		WAIT(0);
	}
	return true;
}

static void PlaySeatAnim(Ped ped, const AnimClip& clip, int flags, float blendIn = 4.0f, float blendOut = -4.0f)
{
	if (!RequestAnimDictBlocking(clip.dict)) return;
	AI::TASK_PLAY_ANIM(
		ped,
		const_cast<char*>(clip.dict),
		const_cast<char*>(clip.clip),
		blendIn,
		blendOut,
		-1,
		flags,
		0.0f,
		FALSE,
		FALSE,
		FALSE
	);
	g_currentClip = clip;
}

static bool IsPedAvailableToSit(Ped ped)
{
	if (!ENTITY::DOES_ENTITY_EXIST(ped) || ENTITY::IS_ENTITY_DEAD(ped)) return false;
	if (PED::IS_PED_IN_ANY_VEHICLE(ped, TRUE)) return false;
	if (PED::IS_PED_RAGDOLL(ped) || PED::IS_PED_FALLING(ped)) return false;
	if (PED::IS_PED_SWIMMING(ped) || PED::IS_PED_DIVING(ped)) return false;
	if (PED::IS_PED_IN_COMBAT(ped, 0) || PED::IS_PED_SHOOTING(ped)) return false;
	if (PED::IS_PED_CLIMBING(ped) || PED::IS_PED_VAULTING(ped)) return false;
	if (PLAYER::IS_PLAYER_BEING_ARRESTED(PLAYER::PLAYER_ID(), TRUE)) return false;
	return true;
}

static bool IsVehicleTooClose(Ped ped)
{
	Vector3 pos = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
	Vehicle veh = VEHICLE::GET_CLOSEST_VEHICLE(pos.x, pos.y, pos.z, VEHICLE_SAFE_RADIUS, 0, 70);
	return (veh != 0 && ENTITY::DOES_ENTITY_EXIST(veh));
}

static bool HasPlayerMovedStick()
{
	float lr = std::fabs(CONTROLS::GET_CONTROL_NORMAL(2, CTRL_MOVE_LR));
	float ud = std::fabs(CONTROLS::GET_CONTROL_NORMAL(2, CTRL_MOVE_UD));
	return (lr > 0.35f || ud > 0.35f || CONTROLS::IS_CONTROL_JUST_PRESSED(2, CTRL_JUMP));
}

// =========================================================================
// Blip Management
// =========================================================================
static void RemoveAllSeatBlips()
{
	for (size_t i = 0; i < g_seatBlips.size(); ++i)
	{
		Blip b = g_seatBlips[i];
		if (UI::DOES_BLIP_EXIST(b))
		{
			UI::REMOVE_BLIP(&b);
		}
	}
	g_seatBlips.clear();
}

static void CreateAllSeatBlips()
{
	RemoveAllSeatBlips();
	if (!g_blipsEnabled) return;

	for (int i = 0; i < WORLD_SEAT_COUNT; ++i)
	{
		const WorldSeat& ws = WORLD_SEATS[i];
		Blip b = UI::ADD_BLIP_FOR_COORD(ws.x, ws.y, ws.z);
		if (UI::DOES_BLIP_EXIST(b))
		{
			UI::SET_BLIP_SPRITE(b, 480);
			UI::SET_BLIP_COLOUR(b, 2);
			UI::SET_BLIP_SCALE(b, 0.65f);
			UI::SET_BLIP_AS_SHORT_RANGE(b, TRUE);
			UI::BEGIN_TEXT_COMMAND_SET_BLIP_NAME(const_cast<char*>("STRING"));
			UI::_ADD_TEXT_COMPONENT_STRING(const_cast<char*>(ws.label));
			UI::END_TEXT_COMMAND_SET_BLIP_NAME(b);
			g_seatBlips.push_back(b);
		}
	}
}

// =========================================================================
// Seat Discovery (Props + World Seats)
// =========================================================================
static bool FindNearestSeat(Ped ped, ActiveSeat& outSeat)
{
	outSeat = {};
	outSeat.valid = false;

	Vector3 pedPos = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
	float bestDist = 9999.0f;

	for (int i = 0; i < SEAT_PROP_COUNT; ++i)
	{
		Object obj = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(
			pedPos.x, pedPos.y, pedPos.z,
			PROP_SCAN_RADIUS,
			g_propHashes[i],
			FALSE, FALSE, FALSE
		);

		if (obj != 0 && ENTITY::DOES_ENTITY_EXIST(obj))
		{
			Vector3 objPos = ENTITY::GET_ENTITY_COORDS(obj, TRUE);
			float d = Dist3D(pedPos.x, pedPos.y, pedPos.z, objPos.x, objPos.y, objPos.z);

			Vector3 rot = ENTITY::GET_ENTITY_ROTATION(obj, 2);
			if (std::fabs(rot.x) > 20.0f || std::fabs(rot.y) > 20.0f) continue;

			if (d < bestDist)
			{
				const SeatPropDef& def = SEAT_PROPS[i];

				float localX = 0.0f;
				if (def.halfWidth > 0.01f)
				{
					Vector3 rel = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(obj, pedPos.x, pedPos.y, pedPos.z);
					localX = ClampF(rel.x, -def.halfWidth, def.halfWidth);
				}

				Vector3 seatWorld = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(
					obj, localX, def.offsetY, def.offsetZ
				);
				float seatHeading = NormalizeHeading(ENTITY::GET_ENTITY_HEADING(obj) + def.headingOffset);

				float fwdX = 0.0f, fwdY = 0.0f;
				HeadingToForward(seatHeading, fwdX, fwdY);

				outSeat.valid      = true;
				outSeat.isProp     = true;
				outSeat.propHandle = obj;
				outSeat.seatX      = seatWorld.x;
				outSeat.seatY      = seatWorld.y;
				outSeat.seatZ      = seatWorld.z;
				outSeat.approachX  = seatWorld.x + fwdX * 0.78f;
				outSeat.approachY  = seatWorld.y + fwdY * 0.78f;
				outSeat.approachZ  = pedPos.z;
				outSeat.heading    = seatHeading;
				outSeat.style      = def.style;
				bestDist           = d;
			}
		}
	}

	for (int i = 0; i < WORLD_SEAT_COUNT; ++i)
	{
		const WorldSeat& ws = WORLD_SEATS[i];
		float d = Dist3D(pedPos.x, pedPos.y, pedPos.z, ws.x, ws.y, ws.z);
		if (d <= WORLD_SEAT_RADIUS && d < bestDist)
		{
			float fwdX = 0.0f, fwdY = 0.0f;
			HeadingToForward(ws.heading, fwdX, fwdY);

			outSeat.valid      = true;
			outSeat.isProp     = false;
			outSeat.propHandle = 0;
			outSeat.seatX      = ws.x;
			outSeat.seatY      = ws.y;
			outSeat.seatZ      = ws.z;
			outSeat.approachX  = ws.x + fwdX * ws.approachDist;
			outSeat.approachY  = ws.y + fwdY * ws.approachDist;
			outSeat.approachZ  = ws.z - 0.45f;
			outSeat.heading    = NormalizeHeading(ws.heading);
			outSeat.style      = ws.style;
			bestDist           = d;
		}
	}

	return outSeat.valid;
}

// =========================================================================
// Safe Cleanup & State Transitions
// =========================================================================
static void ForceResetSeat(Ped ped)
{
	if (ENTITY::DOES_ENTITY_EXIST(ped))
	{
		ENTITY::FREEZE_ENTITY_POSITION(ped, FALSE);
		if (g_activeSeat.isProp && g_activeSeat.propHandle != 0 && ENTITY::DOES_ENTITY_EXIST(g_activeSeat.propHandle))
		{
			ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(ped, g_activeSeat.propHandle, TRUE);
		}
		AI::CLEAR_PED_TASKS(ped);
	}

	g_state          = STATE_NONE;
	g_activeSeat     = {};
	g_playingIdleVar = false;
	g_currentClip    = { nullptr, nullptr };
}

static void EnterState(SeatState nextState)
{
	g_state          = nextState;
	g_stateStartTime = GAMEPLAY::GET_GAME_TIMER();
}

static void ScheduleNextIdleVariation()
{
	int range = IDLE_VARIATION_MAX_MS - IDLE_VARIATION_MIN_MS;
	int delta = IDLE_VARIATION_MIN_MS + (std::rand() % (range > 0 ? range : 1));
	g_nextIdleVarTime = GAMEPLAY::GET_GAME_TIMER() + static_cast<DWORD>(delta);
}

static void StartSitSequence(Ped ped, const ActiveSeat& seat)
{
	g_activeSeat = seat;
	g_trackedPed = ped;

	const SeatAnimProfile& anim = GetAnimProfile(ped, seat.style);
	STREAMING::REQUEST_ANIM_DICT(const_cast<char*>(anim.enter.dict));
	STREAMING::REQUEST_ANIM_DICT(const_cast<char*>(anim.base.dict));
	STREAMING::REQUEST_ANIM_DICT(const_cast<char*>(anim.idleA.dict));
	STREAMING::REQUEST_ANIM_DICT(const_cast<char*>(anim.exit.dict));

	AI::TASK_GO_STRAIGHT_TO_COORD(
		ped,
		seat.approachX,
		seat.approachY,
		seat.approachZ,
		1.0f,
		4000,
		seat.heading,
		0.15f
	);

	EnterState(STATE_WALK);
}

static void BeginStandUp(Ped ped)
{
	const SeatAnimProfile& anim = GetAnimProfile(ped, g_activeSeat.style);
	ENTITY::FREEZE_ENTITY_POSITION(ped, FALSE);
	PlaySeatAnim(ped, anim.exit, 0, 4.0f, -4.0f);
	EnterState(STATE_EXIT);
}

// =========================================================================
// Main Tick Update
// =========================================================================
static void UpdateSeats()
{
	Ped ped = PLAYER::PLAYER_PED_ID();
	if (!ENTITY::DOES_ENTITY_EXIST(ped)) return;

	if (g_trackedPed != 0 && g_trackedPed != ped)
	{
		ForceResetSeat(g_trackedPed);
		g_trackedPed = ped;
	}

	if (CONTROLS::IS_CONTROL_JUST_PRESSED(2, CTRL_TOGGLE_BLIPS_KEY))
	{
		g_blipsEnabled = !g_blipsEnabled;
		if (g_blipsEnabled)
		{
			CreateAllSeatBlips();
			ShowNotification("Seat blips: ~g~ON");
		}
		else
		{
			RemoveAllSeatBlips();
			ShowNotification("Seat blips: ~r~OFF");
		}
	}

	DWORD now     = GAMEPLAY::GET_GAME_TIMER();
	DWORD elapsed = now - g_stateStartTime;

	if (g_state != STATE_NONE && !IsPedAvailableToSit(ped))
	{
		ForceResetSeat(ped);
		return;
	}

	switch (g_state)
	{
	case STATE_NONE:
	{
		if (!IsPedAvailableToSit(ped)) break;
		if (IsVehicleTooClose(ped)) break;

		ActiveSeat candidate = {};
		if (FindNearestSeat(ped, candidate))
		{
			ShowHelpTextThisFrame("Press ~INPUT_ENTER~ to sit down.");
			if (CONTROLS::IS_CONTROL_JUST_PRESSED(2, CTRL_SIT_KEY))
			{
				StartSitSequence(ped, candidate);
			}
		}
		break;
	}

	case STATE_WALK:
	{
		if (HasPlayerMovedStick() || CONTROLS::IS_CONTROL_JUST_PRESSED(2, CTRL_SIT_KEY))
		{
			ForceResetSeat(ped);
			break;
		}

		Vector3 pos = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
		float d2d = Dist2D(pos.x, pos.y, g_activeSeat.approachX, g_activeSeat.approachY);

		if (d2d <= 0.35f || elapsed >= static_cast<DWORD>(WALK_TIMEOUT_MS))
		{
			AI::CLEAR_PED_TASKS(ped);
			AI::TASK_ACHIEVE_HEADING(ped, g_activeSeat.heading, 1200);
			EnterState(STATE_SLIDE);
		}
		break;
	}

	case STATE_SLIDE:
	{
		if (HasPlayerMovedStick())
		{
			ForceResetSeat(ped);
			break;
		}

		float curHeading = ENTITY::GET_ENTITY_HEADING(ped);
		if (HeadingDiff(curHeading, g_activeSeat.heading) <= 10.0f ||
		    elapsed >= static_cast<DWORD>(SLIDE_TIMEOUT_MS))
		{
			if (g_activeSeat.isProp && g_activeSeat.propHandle != 0 &&
			    ENTITY::DOES_ENTITY_EXIST(g_activeSeat.propHandle))
			{
				ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(ped, g_activeSeat.propHandle, FALSE);
			}

			ENTITY::SET_ENTITY_HEADING(ped, g_activeSeat.heading);
			ENTITY::SET_ENTITY_COORDS_NO_OFFSET(
				ped,
				g_activeSeat.seatX,
				g_activeSeat.seatY,
				g_activeSeat.seatZ,
				FALSE, FALSE, FALSE
			);
			ENTITY::FREEZE_ENTITY_POSITION(ped, TRUE);

			const SeatAnimProfile& anim = GetAnimProfile(ped, g_activeSeat.style);
			PlaySeatAnim(ped, anim.enter, 2, 4.0f, -4.0f);

			EnterState(g_activeSeat.style == STYLE_WALL ? STATE_CLIMB : STATE_ENTER);
		}
		break;
	}

	case STATE_CLIMB:
	case STATE_ENTER:
	{
		bool playing = (ENTITY::IS_ENTITY_PLAYING_ANIM(
			ped,
			const_cast<char*>(g_currentClip.dict),
			const_cast<char*>(g_currentClip.clip),
			3
		) != FALSE);

		float animTime = playing
			? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(
				ped,
				const_cast<char*>(g_currentClip.dict),
				const_cast<char*>(g_currentClip.clip)
			)
			: 1.0f;

		if (!playing || animTime >= 0.92f || elapsed >= static_cast<DWORD>(ENTER_TIMEOUT_MS))
		{
			const SeatAnimProfile& anim = GetAnimProfile(ped, g_activeSeat.style);
			PlaySeatAnim(ped, anim.base, 1, 2.0f, -2.0f);
			g_playingIdleVar = false;
			ScheduleNextIdleVariation();
			EnterState(STATE_IDLE);
		}
		break;
	}

	case STATE_IDLE:
	{
		ShowHelpTextThisFrame("Press ~INPUT_ENTER~ to stand up.");

		if (CONTROLS::IS_CONTROL_JUST_PRESSED(2, CTRL_SIT_KEY) ||
		    CONTROLS::IS_CONTROL_JUST_PRESSED(2, CTRL_JUMP))
		{
			BeginStandUp(ped);
			break;
		}

		const SeatAnimProfile& anim = GetAnimProfile(ped, g_activeSeat.style);
		if (g_playingIdleVar)
		{
			bool playingVar = (ENTITY::IS_ENTITY_PLAYING_ANIM(
				ped,
				const_cast<char*>(g_currentClip.dict),
				const_cast<char*>(g_currentClip.clip),
				3
			) != FALSE);

			float animTime = playingVar
				? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(
					ped,
					const_cast<char*>(g_currentClip.dict),
					const_cast<char*>(g_currentClip.clip)
				)
				: 1.0f;

			if (!playingVar || animTime >= 0.95f)
			{
				PlaySeatAnim(ped, anim.base, 1, 2.0f, -2.0f);
				g_playingIdleVar = false;
				ScheduleNextIdleVariation();
			}
		}
		else if (now >= g_nextIdleVarTime)
		{
			int pick = std::rand() % 3;
			const AnimClip& varClip = (pick == 0) ? anim.idleA : ((pick == 1) ? anim.idleB : anim.idleC);
			PlaySeatAnim(ped, varClip, 2, 2.0f, -2.0f);
			g_playingIdleVar = true;
		}
		break;
	}

	case STATE_EXIT:
	{
		bool playing = (ENTITY::IS_ENTITY_PLAYING_ANIM(
			ped,
			const_cast<char*>(g_currentClip.dict),
			const_cast<char*>(g_currentClip.clip),
			3
		) != FALSE);

		float animTime = playing
			? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(
				ped,
				const_cast<char*>(g_currentClip.dict),
				const_cast<char*>(g_currentClip.clip)
			)
			: 1.0f;

		if (!playing || animTime >= 0.90f || elapsed >= static_cast<DWORD>(EXIT_TIMEOUT_MS))
		{
			ForceResetSeat(ped);
		}
		break;
	}
	}
}

// =========================================================================
// Global Entry Point Exported to main.cpp (DllMain -> scriptRegister)
// =========================================================================
void ScriptMain()
{
	std::srand(GAMEPLAY::GET_GAME_TIMER());
	InitPropHashes();
	CreateAllSeatBlips();

	while (true)
	{
		UpdateSeats();
		WAIT(0);
	}
}
