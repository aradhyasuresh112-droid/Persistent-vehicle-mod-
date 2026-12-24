// ============================================================================
//  JimmyCycle - a father and son hangout (ScriptHookV .asi)
//
//  As Michael, within 5 m of Jimmy, the game's help box offers E.
//    - on foot      : Jimmy walks / runs beside you
//    - in a vehicle : Jimmy gets into a passenger seat
//    - on a bicycle : he takes a second bicycle (find one) and rides with you
//  They chat along the way (subtitles + the game's own short voice lines).
//  After a ride away from home, come back and he returns to where you started
//  (start in his room and he goes back to his room).  F7 ends it any time.
//
//  Writes JimmyCycle.log next to GTA5.exe.
// ============================================================================

#include <windows.h>
#include <cmath>
#include <string>
#include <fstream>

#include "natives.h"
#include "types.h"
#include "enums.h"
#include "main.h"
#include "script.h"

namespace
{
const bool  SUBTITLES = true;               // set false to hide the written lines
const bool  VOICES    = true;               // set false to mute the voice lines

const int   CTL_E = 51;                     // INPUT_CONTEXT
const float HOME_X = -820.0f, HOME_Y = 175.0f, HOME_Z = 71.0f;
const float HOME_R = 30.0f;                 // this close = "home"
const float LEFT_R = 90.0f;                 // must get this far away first
const int   STYLE_NEAR = 16777216 + 4 + 16 + 32;            // straight after you
const int   STYLE_FAR  = 262144 + 4 + 16 + 32 + 256 + 512;  // shortest road path

// ---------------------------------------------------------------- dialogue (Michael, Jimmy, Michael, Jimmy)
enum { T_START, T_WALK, T_CAR, T_SEARCH, T_BIKE, T_HOME, T_COUNT };
const char* const TALK[T_COUNT][3][4] =
{
	{ { "Come on, kid. Let's get out of the house.", "Out? Like... outside outside?", "Yeah. Sun, air, the whole thing.", "Fine. If I sweat, that's on you." },
	  { "Hang out with your old man for a bit.", "Is this a trick to make me clean?", "No tricks. Just you and me.", "Weird. Okay, I'm in." },
	  { "Put the controller down. We're going out.", "I was mid-match, Dad.", "You can lose later.", "Rude. Accurate, but rude." } },
	{ { "So what's new with you?", "Ranked up last night. Kind of a big deal.", "I'm so proud I could cry.", "You joke, but I have fans." },
	  { "This is nice. Walking. Talking.", "My legs are filing a complaint.", "We've gone thirty feet.", "Thirty feet is a lot, man." },
	  { "You thought about getting a job?", "I'm exploring my options.", "From the couch?", "It's a very good couch." } },
	{ { "You pick the radio. Don't make me regret it.", "You already regret everything.", "Not everything. Most things.", 0 },
	  { "Remember when you loved car rides?", "I was five. I also loved mud.", "Simpler times.", 0 },
	  { "Seatbelt.", "Dad, you drive like a maniac.", "Which is why I said seatbelt.", 0 } },
	{ { "We need two bikes. Keep your eyes open.", "Can't we get something with a motor?", "No. We're doing this the hard way.", 0 },
	  { "You see a bicycle, you say something.", "I see a taxi. That counts, right?", "It does not.", 0 },
	  { "At your age I biked everywhere.", "At my age you were a criminal.", "A criminal with great legs.", 0 } },
	{ { "Not bad, huh? Wind in your face.", "There's a bug in my face.", "Protein. You're welcome.", 0 },
	  { "Race you to the end of the street.", "You'll have a heart attack.", "Then you'll win. Try it.", 0 },
	  { "We should do this more often.", "Don't push it. But... maybe.", "I'll take maybe.", 0 } },
	{ { "Home sweet home. Not so bad, was it?", "It was okay. Don't tell anyone.", "Your secret's safe.", "Later, old man." },
	  { "Good ride, kid.", "Yeah. Same time next week?", "Look at you, making plans.", "Don't make it weird." },
	  { "Thanks for coming out.", "Thanks for not yelling.", "Day's not over yet.", "That's my cue. Bye." } }
};

enum State { IDLE, HANGOUT, GOING_HOME };

State     g_state = IDLE;
Hash      g_michael = 0, g_jimModel = 0, g_jimModel2 = 0;
Ped       g_jim = 0, g_candidate = 0;
Vehicle   g_jimBike = 0, g_enterVeh = 0;
int       g_enterSeat = -2;
Blip      g_jimBlip = 0, g_homeBlip = 0;
Vector3   g_room;
float     g_roomH = 0.0f, g_pace = 0.0f;
bool      g_leftHome = false, g_rode = false, g_f7Was = false, g_helpShown = false;
ULONGLONG g_since = 0, g_lastTask = 0, g_lastScan = 0, g_stuck = 0, g_msgUntil = 0;
ULONGLONG g_enterSince = 0, g_lastLeave = 0, g_nextLine = 0, g_nextTalk = 0;
int       g_style = 0, g_step = 0, g_faults = 0, g_line = 0, g_talkType = 0, g_turn[T_COUNT];
const char* const* g_talk = 0;
bool      g_disabled = false;
std::string g_lastHelp, g_msg;

// ---------------------------------------------------------------- log
std::string LogPath()
{
	char buf[MAX_PATH];
	DWORD n = GetModuleFileNameA(NULL, buf, MAX_PATH);
	std::string s(buf, n);
	size_t p = s.find_last_of("\\/");
	return (p == std::string::npos ? std::string() : s.substr(0, p + 1)) + "JimmyCycle.log";
}
void Log(const std::string& s)
{
	std::ofstream f(LogPath().c_str(), std::ios::app);
	if (f) f << (GetTickCount64() / 1000) << "s  " << s << "\n";
}
void LogFault(const char* what) { if (g_faults <= 20) Log(what); }

// ---------------------------------------------------------------- natives (hashes checked against natives.h)
Ped     Me()                  { return invoke<Ped>(0xD80958FC74E988A6ULL); }
Player  MyId()                { return invoke<Player>(0x4F8644AF03D0E0D6ULL); }
bool    Exists(Entity e)      { return e != 0 && invoke<BOOL>(0x7239B21A38F536BAULL, e) != 0; }
bool    Dead(Ped p)           { return invoke<BOOL>(0x3317DEDB88C95038ULL, p, (BOOL)TRUE) != 0; }
Hash    Model(Entity e)       { return invoke<Hash>(0x9F47B058362C84B5ULL, e); }
Vector3 Coords(Entity e)      { return invoke<Vector3>(0x3FEF770D40960D5AULL, e, (BOOL)FALSE); }
float   Heading(Entity e)     { return invoke<float>(0xE83D4F9BA2A38914ULL, e); }
float   Speed(Entity e)       { return invoke<float>(0xD5037BA82E12416FULL, e); }
Hash    HashOf(const char* s) { return invoke<Hash>(0xD24D37CC275948CCULL, s); }
bool    InVeh(Ped p)          { return invoke<BOOL>(0x997ABD671D25CA0BULL, p, (BOOL)FALSE) != 0; }
Vehicle VehOf(Ped p)          { return invoke<Vehicle>(0x9A9112A0FE9A4713ULL, p, (BOOL)FALSE); }
bool    IsBicycle(Hash m)     { return invoke<BOOL>(0xBF94DD42F63BDED2ULL, m) != 0; }
bool    SeatFree(Vehicle v, int s) { return invoke<BOOL>(0x22AC59A870E6A669ULL, v, s, (BOOL)FALSE) != 0; }
int     Passengers(Vehicle v) { return invoke<int>(0xA7C4F2C6E744A550ULL, v); }
bool    Driveable(Vehicle v)  { return invoke<BOOL>(0x4C241E39B23DF959ULL, v, (BOOL)FALSE) != 0; }
bool    OnScreen(Entity e)    { return invoke<BOOL>(0xE659E47AF827484BULL, e) != 0; }
bool    Pressed(int c)        { return invoke<BOOL>(0x580417101DDB492FULL, (int)0, c) != 0; }
bool    Mission()             { return invoke<BOOL>(0xA33CDCCDA663159EULL) != 0; }
bool    Cutscene()            { return invoke<BOOL>(0xD3C2E180A40F031EULL) != 0; }
bool    Switching()           { return invoke<BOOL>(0xD9D2CFFF49FAB35FULL) != 0; }
bool    Faded()               { return invoke<BOOL>(0xB16FCE9DDC7BA182ULL) != 0; }
bool    Control()             { return invoke<BOOL>(0x49C32D60007AFA47ULL, MyId()) != 0; }
bool    Arrested()            { return invoke<BOOL>(0x388A47C51ABDAC8EULL, MyId(), (BOOL)TRUE) != 0; }

void Own(Entity e)            { invoke<Void>(0xAD738C3085FE7E11ULL, e, (BOOL)TRUE, (BOOL)TRUE); }
void Place(Entity e, const Vector3& p)
	{ invoke<Void>(0x239A3351AC1DA385ULL, e, p.x, p.y, p.z, (BOOL)FALSE, (BOOL)FALSE, (BOOL)TRUE); }
void Face(Entity e, float h)  { invoke<Void>(0x8E2530AA8ADA980EULL, e, h); }
void Grounded(Vehicle v)      { invoke<BOOL>(0x49733E92263139D1ULL, v, 5.0f); }
Vector3 Offset(Entity e, float x, float y, float z)
	{ return invoke<Vector3>(0x1899F328B0E12848ULL, e, x, y, z); }
void Say(Ped p, const char* line)
	{ invoke<Void>(0x8E04FEDD28D42462ULL, p, line, (const char*)"SPEECH_PARAMS_FORCE", (int)0); }

float Dist(const Vector3& a, const Vector3& b)
{
	float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
	return sqrtf(x * x + y * y + z * z);
}
float FromHome(const Vector3& a)
{
	float x = a.x - HOME_X, y = a.y - HOME_Y, z = a.z - HOME_Z;
	return sqrtf(x * x + y * y + z * z);
}

// ---------------------------------------------------------------- help box and subtitles
void Help(const std::string& s)
{
	BOOL beep = (s != g_lastHelp) ? TRUE : FALSE;
	g_lastHelp = s;
	g_helpShown = true;
	invoke<Void>(0x8509B634FBE7DA11ULL, (const char*)"STRING");
	invoke<Void>(0x6C188BE134E074AAULL, s.c_str());
	invoke<Void>(0x238FFE5C7B0498A6ULL, (int)0, (BOOL)FALSE, beep, (int)-1);
}
void Message(const char* s) { g_msg = s; g_msgUntil = GetTickCount64() + 5000; Log(s); }
void Subtitle(const std::string& s)
{
	invoke<Void>(0xB87A37EEB7FAA67DULL, (const char*)"STRING");
	invoke<Void>(0x6C188BE134E074AAULL, s.c_str());
	invoke<Void>(0x9D77056A530643F6ULL, (int)3400, (BOOL)TRUE);
}

// ---------------------------------------------------------------- conversation
void StartTalk(int type)
{
	g_talk = TALK[type][g_turn[type]++ % 3];
	g_talkType = type; g_line = 0; g_nextLine = GetTickCount64();
}
void UpdateTalk(Ped me, ULONGLONG now)
{
	if (!g_talk || now < g_nextLine) return;
	if (g_line >= 4 || !g_talk[g_line] || Dist(Coords(me), Coords(g_jim)) > 12.0f)
	{
		g_talk = 0; g_nextTalk = now + 18000;
		return;
	}
	bool mike = (g_line % 2) == 0;
	if (SUBTITLES) Subtitle(std::string(mike ? "~b~Michael: ~s~" : "~g~Jimmy: ~s~") + g_talk[g_line]);
	if (VOICES)
	{
		const char* v = mike ? "CHAT_STATE" : "CHAT_RESP";
		if (g_talkType == T_START && g_line < 2) v = "GENERIC_HI";
		if (g_talkType == T_HOME) v = "GENERIC_BYE";
		Say(mike ? me : g_jim, v);
	}
	g_line++; g_nextLine = now + 3500;
}

// ---------------------------------------------------------------- cleanup
void DropBlip(Blip& b)
{
	if (b && invoke<BOOL>(0xA6DB27D19ECBB7DAULL, b)) invoke<Void>(0x86A652570E5F25DDULL, &b);
	b = 0;
}
void DropBike()
{
	if (Exists(g_jimBike)) { Vehicle t = g_jimBike; invoke<Void>(0x629BFA74418D6239ULL, &t); }
	g_jimBike = 0; g_enterVeh = 0;
}
void Protect(bool on)
{
	BOOL b = on ? TRUE : FALSE;
	invoke<Void>(0x3882114BDE571AD4ULL, g_jim, b);                 // invincible
	invoke<Void>(0x9F8AA94D6D97DBF4ULL, g_jim, b);                 // ignore ambient events
	invoke<Void>(0x971D38760FBC02EFULL, g_jim, b);                 // keep task
	invoke<Void>(0x7A6535691B477C48ULL, g_jim, (int)(on ? 1 : 0)); // 1 = cannot be knocked off
}
void Release()
{
	DropBlip(g_jimBlip);
	DropBlip(g_homeBlip);
	if (Exists(g_jim))
	{
		Protect(false);
		Ped p = g_jim; invoke<Void>(0x2595DD4236549CE3ULL, &p);    // hand Jimmy back to the game
	}
	DropBike();
	g_jim = 0; g_candidate = 0; g_talk = 0; g_state = IDLE;
}
// mission / switch / death: put Jimmy back quietly and let go
void Abort()
{
	if (Exists(g_jim) && !OnScreen(g_jim))
	{
		if (InVeh(g_jim)) invoke<Void>(0xAAA34F8A7CB32098ULL, g_jim);
		Place(g_jim, g_room);
		Face(g_jim, g_roomH);
	}
	Log("Hangout aborted");
	Release();
}
void GoHome(ULONGLONG now)
{
	DropBlip(g_homeBlip);
	g_state = GOING_HOME; g_step = 0; g_since = now; g_enterVeh = 0;
	if (FromHome(Coords(Me())) > HOME_R) g_turn[T_HOME] = 2;
	StartTalk(T_HOME);
	Log("Going home");
}

// ---------------------------------------------------------------- finding things
Ped FindJimmy(Ped me)
{
	static int peds[1024];
	int n = worldGetAllPeds(peds, 1024);
	Vector3 m = Coords(me);
	for (int i = 0; i < n; i++)
	{
		Ped p = peds[i];
		if (p == me || !Exists(p)) continue;
		Hash h = Model(p);
		if ((h == g_jimModel || h == g_jimModel2) && !Dead(p) && Dist(m, Coords(p)) <= 5.0f) return p;
	}
	return 0;
}
Vehicle FindFreeBike(Ped me, Vehicle mine)
{
	static int cars[1024];
	int n = worldGetAllVehicles(cars, 1024);
	Vector3 m = Coords(me);
	Vehicle best = 0; float bestD = 30.0f;
	for (int i = 0; i < n; i++)
	{
		Vehicle v = cars[i];
		if (v == mine || !Exists(v) || !IsBicycle(Model(v)) || !Driveable(v) || !SeatFree(v, -1)) continue;
		float d = Dist(m, Coords(v));
		if (d < bestD) { bestD = d; best = v; }
	}
	return best;
}

// ---------------------------------------------------------------- Jimmy's three ways of coming along
bool JimIn(Vehicle v)  { return v != 0 && InVeh(g_jim) && VehOf(g_jim) == v; }

void GetOut(ULONGLONG now)
{
	g_enterVeh = 0;
	if (!InVeh(g_jim) || now - g_lastLeave < 2500) return;
	g_lastLeave = now;
	invoke<Void>(0xD3DBCE61A490BE02ULL, g_jim, VehOf(g_jim), (int)0);       // TASK_LEAVE_VEHICLE
}

void SitIn(Vehicle v, int seat, ULONGLONG now)
{
	g_pace = 0.0f;
	if (JimIn(v)) return;
	if (InVeh(g_jim)) { GetOut(now); return; }
	if (g_enterVeh != v || g_enterSeat != seat)
	{
		g_enterVeh = v; g_enterSeat = seat; g_enterSince = now;
		invoke<Void>(0xC20E50AA46D09CA8ULL, g_jim, v, (int)10000, seat, 2.0f, (int)1, (const char*)0);
		return;
	}
	bool drivingOff = Speed(v) > 5.0f && now - g_enterSince > 2500;
	if (drivingOff || now - g_enterSince > 8000 || Dist(Coords(g_jim), Coords(v)) > 25.0f)
	{
		invoke<Void>(0x9A7D091411C5F684ULL, g_jim, v, seat);                // warp in
		g_enterSince = now;
	}
}

void OnFoot(Ped me, ULONGLONG now)
{
	if (InVeh(g_jim)) { g_pace = 0.0f; GetOut(now); return; }
	g_enterVeh = 0;
	float s = Speed(me), d = Dist(Coords(me), Coords(g_jim));
	float pace = s < 2.5f ? 1.0f : (s < 5.0f ? 2.0f : 3.0f);
	if (d > 8.0f && pace < 2.0f) pace = 2.0f;                               // catch up
	if (d > 40.0f && !OnScreen(g_jim)) Place(g_jim, Offset(me, -1.0f, -2.0f, 0.0f));
	if (pace != g_pace || now - g_lastTask > 5000)
	{
		// walk beside Michael
		invoke<Void>(0x304AE42E357B8C7EULL, g_jim, me, -1.0f, 0.0f, 0.0f, pace, (int)-1, 1.2f, (BOOL)TRUE);
		g_pace = pace; g_lastTask = now;
	}
}

void Ride(Ped me, ULONGLONG now)
{
	Vector3 m = Coords(me);
	float d = Dist(m, Coords(g_jimBike));
	float his = Speed(g_jimBike), mine = Speed(me);

	if (d > 20.0f && his < 1.0f) { if (!g_stuck) g_stuck = now; }
	else g_stuck = 0;

	// lost or stuck: bring him back behind you, normally only when you cannot see it
	bool stuckLong = g_stuck && now - g_stuck > 6000;
	if (d > 150.0f || ((d > 70.0f || stuckLong) && !OnScreen(g_jimBike)))
	{
		Place(g_jimBike, Offset(me, 0.0f, -6.0f, 0.5f));
		Face(g_jimBike, Heading(me));
		Grounded(g_jimBike);
		g_style = 0; g_stuck = 0;
		return;
	}

	int style = (d < 30.0f || (g_style == STYLE_NEAR && d < 40.0f)) ? STYLE_NEAR : STYLE_FAR;
	if (style != g_style || now - g_lastTask > 4000)
	{
		invoke<Void>(0xFC545A9F0626E3B6ULL, g_jim, g_jimBike, me, 30.0f, style, (int)3);   // TASK_VEHICLE_FOLLOW
		g_style = style; g_lastTask = now;
	}
	if (d > 15.0f && mine > his + 1.0f && his > 1.0f && his < 14.0f)
		invoke<Void>(0xAB54A438726D25D5ULL, g_jimBike, his + 0.1f);          // gentle catch-up
}

// ---------------------------------------------------------------- the hangout
void Start(Ped jim, ULONGLONG now)
{
	g_jim = jim;
	g_room = Coords(jim);
	g_roomH = Heading(jim);
	g_leftHome = false; g_rode = false; g_lastTask = 0; g_jimBike = 0; g_enterVeh = 0; g_pace = 0.0f;
	Own(jim);
	invoke<Void>(0xAAA34F8A7CB32098ULL, jim);                      // end whatever scene he is in
	Protect(true);
	g_jimBlip = invoke<Blip>(0x5CDE92C702A8FCE7ULL, jim);
	if (g_jimBlip) invoke<Void>(0x03D7FB09E75D6B7EULL, g_jimBlip, (int)3);
	g_state = HANGOUT;
	g_nextTalk = now;
	StartTalk(T_START);
	Message("Hanging out with Jimmy. Find two bicycles for a ride. F7 ends it.");
}

void Hangout(Ped me, ULONGLONG now)
{
	bool vehicle = InVeh(me);
	Vehicle mine = vehicle ? VehOf(me) : 0;
	bool cycling = Exists(mine) && IsBicycle(Model(mine));
	if (vehicle && !Exists(mine)) vehicle = false;

	// forget a bicycle that is gone, broken, taken by Michael or left far behind
	if (g_jimBike)
	{
		if (!Exists(g_jimBike) || g_jimBike == mine || !Driveable(g_jimBike)) DropBike();
		else if (!JimIn(g_jimBike) && Dist(Coords(me), Coords(g_jimBike)) > 60.0f) DropBike();
	}

	if (cycling)
	{
		if (!g_jimBike)
		{
			Vehicle b = FindFreeBike(me, mine);
			if (b) { g_jimBike = b; Own(b); }
		}
		if (g_jimBike)
		{
			if (JimIn(g_jimBike)) { g_pace = 0.0f; g_enterVeh = 0; g_rode = true; Ride(me, now); }
			else { g_style = 0; SitIn(g_jimBike, -1, now); }
		}
		else
		{
			OnFoot(me, now);
			Help("Find a second bicycle for Jimmy.");
		}
	}
	else if (vehicle)
	{
		if (JimIn(mine)) { g_pace = 0.0f; g_enterVeh = 0; }
		else
		{
			int seat = (g_enterVeh == mine && g_enterSeat >= 0) ? g_enterSeat : -2;
			if (seat < 0)
				for (int s = 0; s < Passengers(mine) && s < 8; s++)
					if (SeatFree(mine, s)) { seat = s; break; }
			if (seat >= 0) SitIn(mine, seat, now);
			else { OnFoot(me, now); Help("There is no free seat for Jimmy."); }
		}
	}
	else OnFoot(me, now);

	// home again after a ride
	float away = FromHome(Coords(me));
	if (away > LEFT_R) g_leftHome = true;
	if (g_leftHome && g_rode)
	{
		if (!g_homeBlip && away > HOME_R)
		{
			g_homeBlip = invoke<Blip>(0x5A039BB0BCA604B6ULL, HOME_X, HOME_Y, HOME_Z);
			if (g_homeBlip) invoke<Void>(0x03D7FB09E75D6B7EULL, g_homeBlip, (int)2);
		}
		if (away < HOME_R) { GoHome(now); return; }
	}

	// chat about what you are doing
	if (!g_talk && now > g_nextTalk && Dist(Coords(me), Coords(g_jim)) < 12.0f)
	{
		int type = T_WALK;
		if (cycling) type = JimIn(g_jimBike) ? T_BIKE : T_SEARCH;
		else if (vehicle) type = T_CAR;
		else if (!g_rode && g_turn[T_SEARCH] <= g_turn[T_WALK]) type = T_SEARCH;
		StartTalk(type);
	}
}

void ReturnToRoom(ULONGLONG now)
{
	ULONGLONG t = now - g_since;
	if (g_step == 0)
	{
		if (InVeh(g_jim)) invoke<Void>(0xC429DCEEB339E129ULL, g_jim, VehOf(g_jim), (int)1, (int)1500);   // brake
		g_step = 1;
	}
	else if (g_step == 1 && t > 1500 && (!InVeh(g_jim) || Speed(VehOf(g_jim)) < 1.5f || t > 15000))
	{
		GetOut(now);
		g_step = 2;
	}
	else if ((g_step == 2 && t > 12000) || (g_step == 3 && now - g_lastTask > 8000))
	{
		if (InVeh(g_jim)) invoke<Void>(0xAAA34F8A7CB32098ULL, g_jim);
		invoke<Void>(0x15D3A79D4E44B913ULL, g_jim, g_room.x, g_room.y, g_room.z, 1.0f, (int)-1, 0.5f, (int)0, g_roomH);
		g_step = 3; g_lastTask = now;
	}

	if (g_step == 3)
	{
		bool there = Dist(Coords(g_jim), g_room) < 1.5f;
		bool giveUp = (t > 60000 && !OnScreen(g_jim)) || t > 120000;
		if (there || giveUp)
		{
			if (!there) Place(g_jim, g_room);
			Face(g_jim, g_roomH);
			Log("Jimmy is back");
			Release();
		}
	}
}

// ---------------------------------------------------------------- every frame
void Tick()
{
	ULONGLONG now = GetTickCount64();
	g_helpShown = false;

	Ped me = Me();
	if (!Exists(me)) return;
	bool michael = Model(me) == g_michael;

	DWORD pid = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &pid);
	bool f7 = pid == GetCurrentProcessId() && (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
	bool f7Hit = f7 && !g_f7Was;
	g_f7Was = f7;

	if (g_state != IDLE)
	{
		if (!Exists(g_jim) || Dead(g_jim)) { Log("Jimmy is gone"); Release(); return; }
		if (!michael || Dead(me) || Switching() || Mission() || Cutscene() || Arrested()) { Abort(); return; }
		if (f7Hit && g_state != GOING_HOME) GoHome(now);
		UpdateTalk(me, now);
	}

	switch (g_state)
	{
	case IDLE:
		if (!michael || InVeh(me) || Mission() || Cutscene() || Switching() || Faded() || !Control()) break;
		if (now - g_lastScan > 300) { g_lastScan = now; g_candidate = FindJimmy(me); }
		if (Exists(g_candidate) && !Dead(g_candidate) && Dist(Coords(me), Coords(g_candidate)) <= 5.0f)
		{
			Help("Press ~INPUT_CONTEXT~ to cycle with Jimmy.");
			if (Pressed(CTL_E)) Start(g_candidate, now);
		}
		break;
	case HANGOUT:
		Hangout(me, now);
		break;
	case GOING_HOME:
		ReturnToRoom(now);
		break;
	}

	if (!g_helpShown && now < g_msgUntil) Help(g_msg);
}

void TickGuarded()
{
	try { Tick(); }
	catch (...) { g_faults++; LogFault("C++ exception"); }
}
void TickSafe()
{
#ifdef _MSC_VER
	__try { TickGuarded(); }
	__except (EXCEPTION_EXECUTE_HANDLER) { g_faults++; LogFault("access violation"); }
#else
	TickGuarded();
#endif
}
} // namespace

void ScriptMain()
{
	scriptWait(2000);
	{ std::ofstream f(LogPath().c_str(), std::ios::trunc); f << "JimmyCycle log started\n"; }

	g_michael   = HashOf("player_zero");
	g_jimModel  = HashOf("ig_jimmydisanto");
	g_jimModel2 = HashOf("cs_jimmydisanto");

	while (true)
	{
		if (!g_disabled)
		{
			TickSafe();
			if (g_faults > 100) { g_disabled = true; Log("Too many faults - mod disabled"); }
		}
		scriptWait(0);
	}
}
.github/workflows/up
