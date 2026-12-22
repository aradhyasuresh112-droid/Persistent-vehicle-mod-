// ============================================================================
//  MichaelWindow - keeps the window of Michael's upstairs bathroom open
//  (ScriptHookV .asi)
//
//  The window logic is taken from InteriorsV by SuleMareVientu
//  (function UnlockMichaelBathroomWindow):
//  https://github.com/SuleMareVientu/InteriorsV-ScriptHookV
//  Licence: Creative Commons BY-NC-SA 4.0 (credit the author, non-commercial,
//  share alike). This file is a derivative and uses the same licence.
//
//  How it works: the game's own closed window object (v_ilev_mm_windowwc) is
//  deleted and a new copy of the same model is placed in the open position.
//  It never closes (InteriorsV closed it when raining; this does not).
//
//  Cost: nothing happens more than once every 5 seconds. Far from the house
//  it is a single distance check. Near the house, once the window is placed,
//  it is a single "does the window still exist" check. The delete / create
//  work only runs when something is actually missing.
//
//  A MichaelWindow.log file is written next to GTA5.exe.
// ============================================================================

#include <windows.h>
#include <string>
#include <fstream>

#include "natives.h"
#include "types.h"
#include "enums.h"
#include "main.h"
#include "script.h"

namespace
{
const Hash  WINDOW_MODEL = 1019527301;          // joaat("v_ilev_mm_windowwc")

// the game's original (closed) window - removed
const float OLD_X = -802.73333f, OLD_Y = 167.5041f, OLD_Z = 77.5824f;
// the open window - where it is searched for / created
const float WIN_X = -801.900024f, WIN_Y = 167.699997f, WIN_Z = 77.580002f;
const float CREATE_Z = 76.300002f;
// only active when the player is within 150 m of Michael's house
const float HOUSE_X = -820.0f, HOUSE_Y = 165.0f, HOUSE_Z = 70.0f;
const float RANGE2  = 150.0f * 150.0f;

Object g_window = 0;
bool   g_inZone = false, g_originalGone = false;
bool   g_loggedDelete = false, g_loggedFound = false, g_loggedCreate = false, g_loggedFail = false;
int    g_faults = 0;
bool   g_disabled = false;

// ----------------------------------------------------------------------------
//  Log
// ----------------------------------------------------------------------------
std::string LogPath()
{
	char buf[MAX_PATH];
	DWORD n = GetModuleFileNameA(NULL, buf, MAX_PATH);
	std::string s(buf, n);
	size_t p = s.find_last_of("\\/");
	return (p == std::string::npos ? std::string() : s.substr(0, p + 1)) + "MichaelWindow.log";
}

void Log(const std::string& s)
{
	std::ofstream f(LogPath().c_str(), std::ios::app);
	if (f) f << (GetTickCount64() / 1000) << "s  " << s << "\n";
}

void LogInit()
{
	std::ofstream f(LogPath().c_str(), std::ios::trunc);
	f << "MichaelWindow log started\n";
}

void LogFault(const char* what)
{
	if (g_faults <= 20) Log(what);
}

// ----------------------------------------------------------------------------
//  Natives (by hash, checked against the repo's natives.h)
// ----------------------------------------------------------------------------
inline Ped     N_PlayerPed()           { return invoke<Ped>(0xD80958FC74E988A6ULL); }
inline bool    N_Exists(Entity e)      { return invoke<BOOL>(0x7239B21A38F536BAULL, e) != 0; }
inline Vector3 N_Coords(Entity e)      { return invoke<Vector3>(0x3FEF770D40960D5AULL, e, (BOOL)FALSE); }

Object N_ClosestObject(float x, float y, float z, float radius, Hash model)
{
	// GET_CLOSEST_OBJECT_OF_TYPE(x, y, z, radius, model, isMission, p6, p7)
	return invoke<Object>(0xE143FA2249364369ULL, x, y, z, radius, model, (BOOL)FALSE, (BOOL)TRUE, (BOOL)TRUE);
}

bool DeleteWindowAt(float x, float y, float z, float radius)
{
	Object o = N_ClosestObject(x, y, z, radius, WINDOW_MODEL);
	if (!N_Exists(o)) return false;
	invoke<Void>(0xAD738C3085FE7E11ULL, o, (BOOL)TRUE, (BOOL)TRUE);   // SET_ENTITY_AS_MISSION_ENTITY
	invoke<Void>(0x539E0AE3E6634B9FULL, &o);                          // DELETE_OBJECT
	return true;
}

bool LoadModel(Hash m)
{
	invoke<Void>(0x963D27A58DF860ACULL, m);                           // REQUEST_MODEL
	ULONGLONG t0 = GetTickCount64();
	while (!invoke<BOOL>(0x98A4EB5D89A0C952ULL, m))                   // HAS_MODEL_LOADED
	{
		scriptWait(0);
		if (GetTickCount64() - t0 > 2000) return false;
	}
	return true;
}

void LoadIPL(const char* ipl)
{
	if (!invoke<BOOL>(0x88A741E44A2B3495ULL, ipl))                    // IS_IPL_ACTIVE
		invoke<Void>(0x41B4893843BBDB74ULL, ipl);                     // REQUEST_IPL
}

// ----------------------------------------------------------------------------
//  Place the open window (only called when it is missing)
// ----------------------------------------------------------------------------
void PlaceWindow()
{
	Object w = N_ClosestObject(WIN_X, WIN_Y, WIN_Z, 0.15f, WINDOW_MODEL);

	if (!N_Exists(w))
	{
		if (!LoadModel(WINDOW_MODEL))
		{
			if (!g_loggedFail) { g_loggedFail = true; Log("Could not load the window model"); }
			return;
		}
		w = invoke<Object>(0x509D5878EB39E842ULL, WINDOW_MODEL, WIN_X, WIN_Y, CREATE_Z,
			(BOOL)FALSE, (BOOL)FALSE, (BOOL)FALSE);                   // CREATE_OBJECT
		invoke<Void>(0xE532F5D78798DAABULL, WINDOW_MODEL);            // SET_MODEL_AS_NO_LONGER_NEEDED
		if (!N_Exists(w))
		{
			if (!g_loggedFail) { g_loggedFail = true; Log("CREATE_OBJECT failed"); }
			return;
		}
		invoke<Void>(0x428CA6DBD1094446ULL, w, (BOOL)TRUE);           // FREEZE_ENTITY_POSITION
		if (!g_loggedCreate) { g_loggedCreate = true; Log("Created the open window object"); }
	}
	else if (!g_loggedFound)
	{
		g_loggedFound = true;
		Log("Open window object found");
	}

	invoke<Void>(0x8E2530AA8ADA980EULL, w, 0.0f);                     // SET_ENTITY_HEADING (0 = open), once
	g_window = w;
}

// ----------------------------------------------------------------------------
//  Runs once every 5 seconds
// ----------------------------------------------------------------------------
void Tick()
{
	Ped ped = N_PlayerPed();
	if (!N_Exists(ped)) return;

	Vector3 p = N_Coords(ped);
	float dx = p.x - HOUSE_X, dy = p.y - HOUSE_Y, dz = p.z - HOUSE_Z;

	if (dx * dx + dy * dy + dz * dz >= RANGE2)
	{
		// far away: nothing to do, the game unloads the objects anyway
		g_inZone = false;
		g_originalGone = false;
		return;
	}

	if (!g_inZone)
	{
		g_inZone = true;
		g_originalGone = false;
		LoadIPL("v_michael");
	}

	// the game's closed window: try until it has been removed once per visit
	if (!g_originalGone && DeleteWindowAt(OLD_X, OLD_Y, OLD_Z, 0.15f))
	{
		g_originalGone = true;
		if (!g_loggedDelete) { g_loggedDelete = true; Log("Removed the original closed window"); }
	}

	// our open window: one existence check, work only if it is gone
	if (!N_Exists(g_window))
		PlaceWindow();
}

void TickGuarded()
{
	try { Tick(); }
	catch (...) { g_faults++; LogFault("C++ exception in tick"); }
}

void TickSafe()
{
#ifdef _MSC_VER
	__try { TickGuarded(); }
	__except (EXCEPTION_EXECUTE_HANDLER) { g_faults++; LogFault("access violation in tick"); }
#else
	TickGuarded();
#endif
}
} // namespace

void ScriptMain()
{
	scriptWait(1000);
	LogInit();
	Log("ScriptMain started");

	while (true)
	{
		if (!g_disabled)
		{
			TickSafe();
			if (g_faults > 100) { g_disabled = true; Log("Too many faults - mod disabled"); }
		}
		scriptWait(5000);
	}
}
