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
//  How it works: a copy of the window model (v_ilev_mm_windowwc) is placed in
//  the open position, then the game's own closed window is deleted.
//  It never closes (InteriorsV closed it when raining; this does not).
//
//  Crash safety (v3):
//   - nothing is touched until Michael's house interior is loaded AND ready
//   - nothing is touched during cutscenes, character switches, fades or when
//     the player has no control
//   - no model requests, no IPL requests and no waiting inside the work step
//   - the window model must already be loaded, otherwise the step is skipped
//   - runs once every 5 seconds; one existence check when nothing is missing
//
//  Do NOT run this together with InteriorsV: both edit this same window.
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
// a point inside Michael's house (same one InteriorsV uses for the interior)
const float INT_X = -809.2f, INT_Y = 180.7f, INT_Z = 73.2f;

Object g_window = 0;
bool   g_originalGone = false;
bool   g_loggedDelete = false, g_loggedFound = false, g_loggedCreate = false;
bool   g_loggedNoModel = false, g_loggedFail = false, g_loggedReady = false;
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
//  Natives (by hash, every hash checked against natives.h)
// ----------------------------------------------------------------------------
inline Ped     N_PlayerPed()           { return invoke<Ped>(0xD80958FC74E988A6ULL); }
inline Player  N_PlayerId()            { return invoke<Player>(0x4F8644AF03D0E0D6ULL); }
inline bool    N_Exists(Entity e)      { return invoke<BOOL>(0x7239B21A38F536BAULL, e) != 0; }
inline bool    N_PedDead(Ped p)        { return invoke<BOOL>(0x3317DEDB88C95038ULL, p, (BOOL)TRUE) != 0; }
inline bool    N_SwitchBusy()          { return invoke<BOOL>(0xD9D2CFFF49FAB35FULL) != 0; }
inline bool    N_Cutscene()            { return invoke<BOOL>(0xD3C2E180A40F031EULL) != 0; }
inline bool    N_FadedOut()            { return invoke<BOOL>(0xB16FCE9DDC7BA182ULL) != 0; }
inline bool    N_ControlOn(Player p)   { return invoke<BOOL>(0x49C32D60007AFA47ULL, p) != 0; }
inline bool    N_ModelLoaded(Hash m)   { return invoke<BOOL>(0x98A4EB5D89A0C952ULL, m) != 0; }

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

// Michael's house interior: loaded and ready to be touched?
bool HouseReady()
{
	Interior in = invoke<Interior>(0xB0F7F8663821D9C3ULL, INT_X, INT_Y, INT_Z);   // GET_INTERIOR_AT_COORDS
	if (in == 0) return false;
	return invoke<BOOL>(0x6726BDCCC1932F0EULL, in) != 0;                          // IS_INTERIOR_READY
}

// Is it safe to change the world right now?
bool SafeNow(Ped ped)
{
	if (!N_Exists(ped) || N_PedDead(ped)) return false;
	if (N_SwitchBusy() || N_Cutscene() || N_FadedOut()) return false;
	if (!N_ControlOn(N_PlayerId())) return false;
	return true;
}

// ----------------------------------------------------------------------------
//  Place the open window (only called when it is missing)
// ----------------------------------------------------------------------------
void PlaceWindow()
{
	Object w = N_ClosestObject(WIN_X, WIN_Y, WIN_Z, 0.15f, WINDOW_MODEL);

	if (!N_Exists(w))
	{
		// No model requests here: the model is loaded while the house is
		// streamed in. If it is not, just try again in 5 seconds.
		if (!N_ModelLoaded(WINDOW_MODEL))
		{
			if (!g_loggedNoModel) { g_loggedNoModel = true; Log("Window model not loaded yet - waiting"); }
			return;
		}
		w = invoke<Object>(0x509D5878EB39E842ULL, WINDOW_MODEL, WIN_X, WIN_Y, CREATE_Z,
			(BOOL)FALSE, (BOOL)FALSE, (BOOL)FALSE);                   // CREATE_OBJECT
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
	if (!SafeNow(ped)) return;

	// house not streamed in (player far away / still loading): do nothing at all
	if (!HouseReady())
	{
		g_originalGone = false;       // it will be back when the house reloads
		return;
	}
	if (!g_loggedReady) { g_loggedReady = true; Log("House interior is ready"); }

	// 1) our open window: one existence check, create it only when missing
	if (!N_Exists(g_window))
	{
		g_window = 0;
		g_originalGone = false;       // the house was reloaded, the closed window is back
		PlaceWindow();
	}

	// 2) the game's closed window: removed only after ours exists
	if (N_Exists(g_window) && !g_originalGone && DeleteWindowAt(OLD_X, OLD_Y, OLD_Z, 0.15f))
	{
		g_originalGone = true;
		if (!g_loggedDelete) { g_loggedDelete = true; Log("Removed the original closed window"); }
	}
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
	scriptWait(3000);
	LogInit();
	Log("ScriptMain started (v3, crash-safe)");

	while (true)
	{
		if (!g_disabled)
		{
			TickSafe();
			if (g_faults > 50) { g_disabled = true; Log("Too many faults - mod disabled"); }
		}
		scriptWait(5000);
	}
}
