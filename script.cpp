// TurboPopMod - ScriptHookV .asi
// Hold X in a road vehicle: turns on the game's own exhaust pops/backfire
// and adds a tiny (practically unnoticeable) forward push.
// Nothing is spawned: no particles, no fire, only the native game feature.

#include <windows.h>
#include <cmath>

#include "natives.h"
#include "types.h"
#include "enums.h"
#include "main.h"
#include "script.h"

namespace
{
	const int   KEY_TRIGGER = 0x58;   // X
	const float BOOST_ACCEL = 0.25f;  // m/s^2 - far below anything you can feel
	const float MIN_FWD     = 3.0f;   // only boost when actually moving forward
	const float MAX_SPEED   = 70.0f;  // never touch very high speeds

	// ENABLE_VEHICLE_EXHAUST_POPS(Vehicle, BOOL) - the game's own backfire
	const unsigned long long HASH_EXHAUST_POPS = 0x2BE4BC731D039D5AULL;

	Vehicle   g_popVeh = 0;
	ULONGLONG g_lastTick = 0;

	bool GameHasFocus()
	{
		DWORD pid = 0;
		HWND  fg  = GetForegroundWindow();
		if (!fg) return false;
		GetWindowThreadProcessId(fg, &pid);
		return pid == GetCurrentProcessId();
	}

	bool TriggerDown()
	{
		return GameHasFocus() && (GetAsyncKeyState(KEY_TRIGGER) & 0x8000) != 0;
	}

	bool IsRoadVehicle(Vehicle veh)
	{
		Hash model = ENTITY::GET_ENTITY_MODEL(veh);
		return VEHICLE::IS_THIS_MODEL_A_CAR(model)
			|| VEHICLE::IS_THIS_MODEL_A_BIKE(model)
			|| VEHICLE::IS_THIS_MODEL_A_QUADBIKE(model);
	}

	void SetPopsRaw(Vehicle veh, BOOL on)
	{
		invoke<Void>(HASH_EXHAUST_POPS, veh, on);
	}

	// Guarded so a game build without this native can never take the game down.
	void SetPops(Vehicle veh, BOOL on)
	{
#ifdef _MSC_VER
		__try { SetPopsRaw(veh, on); }
		__except (EXCEPTION_EXECUTE_HANDLER) {}
#else
		SetPopsRaw(veh, on);
#endif
	}

	void TinyBoost(Vehicle veh, float dt)
	{
		if (dt <= 0.0f) return;

		Vector3 rel = ENTITY::GET_ENTITY_SPEED_VECTOR(veh, TRUE);
		if (rel.y < MIN_FWD) return;                 // not driving forward

		Vector3 v = ENTITY::GET_ENTITY_VELOCITY(veh);
		float h = sqrtf(v.x * v.x + v.y * v.y);
		if (h < 1.0f || h > MAX_SPEED) return;

		float k = 1.0f + (BOOST_ACCEL * dt) / h;     // keeps drift direction intact
		ENTITY::SET_ENTITY_VELOCITY(veh, v.x * k, v.y * k, v.z);
	}

	void Update()
	{
		ULONGLONG now = GetTickCount64();
		float dt = g_lastTick ? (float)(now - g_lastTick) / 1000.0f : 0.0f;
		if (dt > 0.05f) dt = 0.05f;
		g_lastTick = now;

		Ped     ped    = PLAYER::PLAYER_PED_ID();
		Vehicle veh    = 0;
		bool    active = false;

		if (ENTITY::DOES_ENTITY_EXIST(ped)
			&& !PED::IS_PED_DEAD_OR_DYING(ped, TRUE)
			&& PED::IS_PED_IN_ANY_VEHICLE(ped, FALSE))
		{
			veh = PED::GET_VEHICLE_PED_IS_IN(ped, FALSE);
			if (veh != 0 && ENTITY::DOES_ENTITY_EXIST(veh) && IsRoadVehicle(veh))
				active = TriggerDown();
		}

		// released, left the car, or switched cars -> switch pops back off
		if (g_popVeh != 0 && (!active || veh != g_popVeh))
		{
			if (ENTITY::DOES_ENTITY_EXIST(g_popVeh))
				SetPops(g_popVeh, FALSE);
			g_popVeh = 0;
		}

		if (active)
		{
			if (g_popVeh != veh)
			{
				SetPops(veh, TRUE);
				g_popVeh = veh;
			}
			TinyBoost(veh, dt);
		}
	}
}

void ScriptMain()
{
	scriptWait(1000); // let the game settle before the first native call

	while (true)
	{
		try { Update(); }
		catch (...) {}

		scriptWait(0);
	}
}
