// ============================================================================
//  LANCoop - GTA V 2-player LAN / Wi-Fi co-op (ScriptHookV .asi)
//
//  F9  = open/close menu      F10 = quick chat
//  Up/Down = move, Enter = select, Backspace = back, F9 = close
//
//  Pure UDP peer to peer, no server. One host + one friend on the same network.
//  Every native is called by hash through invoke<>, so this file does not
//  depend on which natives.h revision the SDK folder has.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <fstream>

#include "natives.h"
#include "types.h"
#include "enums.h"
#include "main.h"
#include "script.h"

#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif

#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

namespace
{
// ----------------------------------------------------------------------------
//  Config / protocol
// ----------------------------------------------------------------------------
const unsigned short NET_PORT      = 7777;
const uint32_t       NET_MAGIC     = 0x434E414CU;   // 'LANC'
const uint8_t        NET_VER       = 1;
const ULONGLONG      TIMEOUT_MS    = 8000;
const ULONGLONG      STATE_MS      = 50;            // 20 packets per second
const int            MAX_GHOSTS    = 10;

enum PktType : uint8_t { PT_HELLO = 1, PT_WELCOME, PT_STATE, PT_CHAT, PT_EMOTE, PT_SPAWN, PT_BYE };

#pragma pack(push, 1)
struct Hdr       { uint32_t magic; uint8_t type; uint8_t ver; };
struct PktHello  { Hdr h; char name[24]; };
struct PktWelcome{ Hdr h; char name[24]; };
struct PktBye    { Hdr h; };
struct PktChat   { Hdr h; char text[88]; };
struct PktEmote  { Hdr h; uint8_t id; };
struct PktSpawn  { Hdr h; uint8_t kind; uint32_t model; int32_t vid; float x, y, z, heading; };
struct PktState
{
	Hdr      h;
	uint32_t seq;
	char     name[24];
	float    x, y, z, heading;
	float    vx, vy, vz, speed;
	float    rx, ry, rz;
	uint32_t pedModel;
	uint32_t vehModel;
	int32_t  vid;
	int8_t   seat;
	uint8_t  inVeh;
	uint8_t  owner;     // 1 = vehicle belongs to the receiver's world
	uint8_t  pad;
};
#pragma pack(pop)

// ----------------------------------------------------------------------------
//  Natives (by hash)
// ----------------------------------------------------------------------------
inline Ped     N_PlayerPed()                { return invoke<Ped>(0xD80958FC74E988A6ULL); }
inline bool    N_Exists(Entity e)           { return e != 0 && invoke<BOOL>(0x7239B21A38F536BAULL, e) != 0; }
inline Vector3 N_Coords(Entity e)           { return invoke<Vector3>(0x3FEF770D40960D5AULL, e, (BOOL)TRUE); }
inline float   N_Heading(Entity e)          { return invoke<float>(0xE83D4F9BA2A38914ULL, e); }
inline Vector3 N_Velocity(Entity e)         { return invoke<Vector3>(0x4805D2B1D8CF94A9ULL, e); }
inline Vector3 N_Rotation(Entity e)         { return invoke<Vector3>(0xAFBD61CC738D9EB9ULL, e, (int)2); }
inline float   N_Speed(Entity e)            { return invoke<float>(0xD5037BA82E12416FULL, e); }
inline Hash    N_Model(Entity e)            { return invoke<Hash>(0x9F47B058362C84B5ULL, e); }
inline void    N_SetCoords(Entity e, float x, float y, float z)
	{ invoke<Void>(0x239A3351AC1DA385ULL, e, x, y, z, (BOOL)FALSE, (BOOL)FALSE, (BOOL)TRUE); }
inline void    N_SetHeading(Entity e, float h)            { invoke<Void>(0x8E2530AA8ADA980EULL, e, h); }
inline void    N_SetVelocity(Entity e, float x, float y, float z) { invoke<Void>(0x1C99BB7B6E96D16FULL, e, x, y, z); }
inline void    N_SetRotation(Entity e, float x, float y, float z) { invoke<Void>(0x8524A8B0171D5E07ULL, e, x, y, z, (int)2, (BOOL)TRUE); }
inline bool    N_PedDead(Ped p)             { return invoke<BOOL>(0x3317DEDB88C95038ULL, p, (BOOL)TRUE) != 0; }
inline bool    N_PedInAnyVeh(Ped p)         { return invoke<BOOL>(0x997ABD671D25CA0BULL, p, (BOOL)FALSE) != 0; }
inline Vehicle N_PedVeh(Ped p)              { return invoke<Vehicle>(0x9A9112A0FE9A4713ULL, p, (BOOL)FALSE); }
inline bool    N_PedInVeh(Ped p, Vehicle v) { return invoke<BOOL>(0xA3EE4A07279BB9DBULL, p, v, (BOOL)FALSE) != 0; }
inline Ped     N_SeatPed(Vehicle v, int s)  { return invoke<Ped>(0xBB40DD2270B65366ULL, v, s, (BOOL)FALSE); }
inline bool    N_IsVehicle(Entity e)        { return invoke<BOOL>(0x6AC7003FA6E5575EULL, e) != 0; }
inline Hash    N_Hash(const std::string& s) { return invoke<Hash>(0xD24D37CC275948CCULL, s.c_str()); }
inline bool    N_ModelInCd(Hash m)          { return invoke<BOOL>(0x35EDD5B2E3FF01C0ULL, m) != 0; }
inline bool    N_ModelIsVeh(Hash m)         { return invoke<BOOL>(0x19AAC8F07BFEC53EULL, m) != 0; }
inline bool    N_ModelIsPed(Hash m)         { return invoke<BOOL>(0x75816577FEA6DAD5ULL, m) != 0; }
inline void    N_ClearTasksNow(Ped p)       { invoke<Void>(0xAAA34F8A7CB32098ULL, p); }
inline void    N_ClearTasks(Ped p)          { invoke<Void>(0xE1EF3C1216AFF2CDULL, p); }

float Dist3(float ax, float ay, float az, float bx, float by, float bz)
{
	float dx = ax - bx, dy = ay - by, dz = az - bz;
	return sqrtf(dx * dx + dy * dy + dz * dz);
}

float AngDiff(float a, float b)
{
	float d = fmodf(b - a, 360.0f);
	if (d > 180.0f)  d -= 360.0f;
	if (d < -180.0f) d += 360.0f;
	return d;
}

// ----------------------------------------------------------------------------
//  State
// ----------------------------------------------------------------------------
enum Role { R_NONE, R_HOST, R_CLIENT };

struct ChatLine { std::string text; ULONGLONG t; bool sys; };

struct RemoteState
{
	bool valid = false, fresh = false, inVeh = false, owner = false;
	ULONGLONG recvTick = 0;
	uint32_t seq = 0, pedModel = 0, vehModel = 0;
	int32_t vid = 0;
	int seat = 0;
	float x = 0, y = 0, z = 0, heading = 0, vx = 0, vy = 0, vz = 0, speed = 0, rx = 0, ry = 0, rz = 0;
};

struct Ghost { int remoteVid; Vehicle handle; ULONGLONG used; };

SOCKET      g_sock = INVALID_SOCKET;
bool        g_wsa = false;
Role        g_role = R_NONE;
bool        g_connected = false, g_havePeer = false;
sockaddr_in g_peer;
ULONGLONG   g_lastRecv = 0, g_lastHello = 0, g_lastState = 0, g_connectStart = 0;
uint32_t    g_seq = 0;

std::string g_name = "Player", g_lastIp = "192.168.1.2", g_peerName = "Friend", g_ips = "unknown";
bool        g_tags = true;

RemoteState g_rs;
Ped         g_rped = 0;
uint32_t    g_rpedModel = 0;
Blip        g_rblip = 0;
bool        g_rMoving = false;
ULONGLONG   g_emoteUntil = 0, g_nextPedTry = 0, g_nextGhostTry = 0;
std::string g_blipName;
Ghost       g_ghosts[MAX_GHOSTS];
std::vector<ChatLine> g_chat;

bool        g_menuOpen = false;
int         g_page = 0, g_sel = 0;
ULONGLONG   g_inputLock = 0;
bool        g_prevDown[256];
ULONGLONG   g_holdStart[256], g_lastRep[256];
int         g_faults = 0;
bool        g_disabled = false;

void FrameUpdate();
void Log(const std::string& s);

// ----------------------------------------------------------------------------
//  Small helpers
// ----------------------------------------------------------------------------
std::string Clean(const std::string& s, size_t maxLen)
{
	std::string o;
	for (size_t i = 0; i < s.size() && o.size() < maxLen; i++)
	{
		unsigned char c = (unsigned char)s[i];
		if (c < 32 || c == 127) continue;
		o += (c == '~') ? '-' : (char)c;
	}
	return o;
}

void CopyStr(char* dst, size_t cap, const std::string& src)
{
	size_t n = src.size();
	if (n >= cap) n = cap - 1;
	memcpy(dst, src.data(), n);
	dst[n] = 0;
}

std::string FromBuf(const char* b, size_t cap)
{
	size_t n = 0;
	while (n < cap && b[n]) n++;
	return std::string(b, n);
}

void AddChat(const std::string& text, bool sys)
{
	ChatLine c; c.text = text.substr(0, 95); c.t = GetTickCount64(); c.sys = sys;
	g_chat.push_back(c);
	if (g_chat.size() > 12) g_chat.erase(g_chat.begin());
}

void Notify(const std::string& s) { AddChat("[LAN] " + s, true); Log(s); }

bool GameFocused()
{
	HWND fg = GetForegroundWindow();
	if (!fg) return false;
	DWORD pid = 0;
	GetWindowThreadProcessId(fg, &pid);
	return pid == GetCurrentProcessId();
}

void ResyncKeys()
{
	for (int k = 1; k < 256; k++)
	{
		g_prevDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
		g_holdStart[k] = 0;
	}
}

bool KeyEdge(int vk, bool repeat)
{
	bool down = GameFocused() && (GetAsyncKeyState(vk) & 0x8000) != 0;
	ULONGLONG now = GetTickCount64();
	bool fire = false;
	if (down && !g_prevDown[vk]) { fire = true; g_holdStart[vk] = now; g_lastRep[vk] = now; }
	else if (down && repeat && now - g_holdStart[vk] > 350 && now - g_lastRep[vk] > 90) { fire = true; g_lastRep[vk] = now; }
	g_prevDown[vk] = down;
	return fire;
}

// ----------------------------------------------------------------------------
//  Profile (persistent)
// ----------------------------------------------------------------------------
std::string IniPath()
{
	char buf[MAX_PATH];
	DWORD n = GetModuleFileNameA(NULL, buf, MAX_PATH);
	std::string s(buf, n);
	size_t p = s.find_last_of("\\/");
	return (p == std::string::npos ? std::string() : s.substr(0, p + 1)) + "LANCoop.ini";
}

std::string LogPath()
{
	std::string p = IniPath();
	return p.substr(0, p.size() - 4) + ".log";
}

void LogInit()
{
	std::ofstream f(LogPath().c_str(), std::ios::trunc);
	f << "LANCoop log started\n";
}

void Log(const std::string& s)
{
	std::ofstream f(LogPath().c_str(), std::ios::app);
	if (f) f << (GetTickCount64() / 1000) << "s  " << s << "\n";
}

void LogFault(const char* what)
{
	if (g_faults <= 20) Log(what);
}

void LoadProfile()
{
	std::string path = IniPath();
	char buf[64];
	GetPrivateProfileStringA("Profile", "Name", "Player", buf, sizeof(buf), path.c_str());
	g_name = Clean(buf, 23); if (g_name.empty()) g_name = "Player";
	GetPrivateProfileStringA("Profile", "LastIP", "192.168.1.2", buf, sizeof(buf), path.c_str());
	g_lastIp = Clean(buf, 40);
	g_tags = GetPrivateProfileIntA("Profile", "NameTags", 1, path.c_str()) != 0;
}

void SaveProfile()
{
	std::string path = IniPath();
	WritePrivateProfileStringA("Profile", "Name", g_name.c_str(), path.c_str());
	WritePrivateProfileStringA("Profile", "LastIP", g_lastIp.c_str(), path.c_str());
	WritePrivateProfileStringA("Profile", "NameTags", g_tags ? "1" : "0", path.c_str());
}

// ----------------------------------------------------------------------------
//  Drawing
// ----------------------------------------------------------------------------
void DrawText2D(const std::string& s, float x, float y, float scale, int r, int g, int b, int a, bool centre)
{
	invoke<Void>(0x66E0276CC5F6B9DAULL, (int)0);                    // SET_TEXT_FONT
	invoke<Void>(0x07C837F9A01C34C9ULL, scale, scale);              // SET_TEXT_SCALE
	invoke<Void>(0xBE6B23FFA53FB442ULL, r, g, b, a);                // SET_TEXT_COLOUR
	if (centre) invoke<Void>(0xC02F4DBFB51D988BULL, (BOOL)TRUE);    // SET_TEXT_CENTRE
	invoke<Void>(0x2513DFB0FB8400FEULL);                            // SET_TEXT_OUTLINE
	invoke<Void>(0x25FBB336DF1804CBULL, (const char*)"STRING");     // BEGIN_TEXT_COMMAND_DISPLAY_TEXT
	invoke<Void>(0x6C188BE134E074AAULL, s.c_str());                 // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
	invoke<Void>(0xCD015E5BB0D96A57ULL, x, y, (int)0);              // END_TEXT_COMMAND_DISPLAY_TEXT
}

void DrawRect(float cx, float cy, float w, float h, int r, int g, int b, int a)
{
	invoke<Void>(0x3A618A217E5154F0ULL, cx, cy, w, h, r, g, b, a);
}

// ----------------------------------------------------------------------------
//  Networking
// ----------------------------------------------------------------------------
std::string GetLocalIPs()
{
	char host[256];
	if (gethostname(host, sizeof(host)) != 0) return "unknown";
	addrinfo hints; memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
	addrinfo* res = NULL;
	if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return "unknown";
	std::string out;
	int count = 0;
	for (addrinfo* p = res; p && count < 3; p = p->ai_next)
	{
		sockaddr_in* a = (sockaddr_in*)p->ai_addr;
		char s[32];
		if (!inet_ntop(AF_INET, &a->sin_addr, s, sizeof(s))) continue;
		std::string ip = s;
		if (ip.rfind("127.", 0) == 0 || ip.rfind("169.254.", 0) == 0) continue;
		if (!out.empty()) out += "  /  ";
		out += ip; count++;
	}
	freeaddrinfo(res);
	return out.empty() ? "unknown" : out;
}

bool NetInit()
{
	if (g_wsa) return true;
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { Log("WSAStartup failed"); return false; }
	g_wsa = true;
	Log("WSAStartup ok");
	return true;
}

bool OpenSocket(unsigned short port)
{
	if (!NetInit()) return false;
	g_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (g_sock == INVALID_SOCKET) { Log("socket() failed, error " + std::to_string(WSAGetLastError())); return false; }
	u_long nb = 1;
	ioctlsocket(g_sock, FIONBIO, &nb);
	BOOL off = FALSE; DWORD ret = 0;
	WSAIoctl(g_sock, SIO_UDP_CONNRESET, &off, sizeof(off), NULL, 0, &ret, NULL, NULL);
	sockaddr_in a; memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons(port);
	if (bind(g_sock, (sockaddr*)&a, sizeof(a)) == SOCKET_ERROR)
	{
		Log("bind() failed on port " + std::to_string((int)port) + ", error " + std::to_string(WSAGetLastError()));
		closesocket(g_sock); g_sock = INVALID_SOCKET;
		return false;
	}
	return true;
}

bool SameAddr(const sockaddr_in& a, const sockaddr_in& b)
{
	return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

void MakeHdr(Hdr& h, uint8_t type) { h.magic = NET_MAGIC; h.type = type; h.ver = NET_VER; }

template <class T> void SendPkt(const T& p)
{
	if (g_sock == INVALID_SOCKET || !g_havePeer) return;
	sendto(g_sock, (const char*)&p, (int)sizeof(T), 0, (const sockaddr*)&g_peer, (int)sizeof(g_peer));
}

// ----------------------------------------------------------------------------
//  Model loading + entity creation
// ----------------------------------------------------------------------------
bool LoadModel(Hash m)
{
	if (!N_ModelInCd(m)) return false;
	invoke<Void>(0x963D27A58DF860ACULL, m);                         // REQUEST_MODEL
	ULONGLONG t0 = GetTickCount64();
	while (!invoke<BOOL>(0x98A4EB5D89A0C952ULL, m))                 // HAS_MODEL_LOADED
	{
		scriptWait(0);
		if (GetTickCount64() - t0 > 4000) return false;
	}
	return true;
}

void ReleaseModel(Hash m) { invoke<Void>(0xE532F5D78798DAABULL, m); }

Ped MakePed(Hash model, float x, float y, float z, float h)
{
	Hash m = model;
	if (!N_ModelInCd(m) || !N_ModelIsPed(m)) m = N_Hash("a_m_y_beach_01");
	if (!LoadModel(m)) return 0;
	Ped p = invoke<Ped>(0xD49F9B0955C367DEULL, (int)4, m, x, y, z, h, (BOOL)FALSE, (BOOL)FALSE);
	ReleaseModel(m);
	return p;
}

Vehicle MakeVehicle(Hash model, float x, float y, float z, float h)
{
	Hash m = model;
	if (!N_ModelInCd(m) || !N_ModelIsVeh(m)) m = N_Hash("adder");
	if (!LoadModel(m)) return 0;
	Vehicle v = invoke<Vehicle>(0xAF35D0D2583051B0ULL, m, x, y, z, h, (BOOL)FALSE, (BOOL)FALSE, (BOOL)FALSE);
	ReleaseModel(m);
	if (v)
	{
		invoke<Void>(0xAD738C3085FE7E11ULL, v, (BOOL)TRUE, (BOOL)TRUE);                       // SET_ENTITY_AS_MISSION_ENTITY
		invoke<Void>(0x2497C4717C8B881EULL, v, (BOOL)TRUE, (BOOL)TRUE, (BOOL)FALSE);          // SET_VEHICLE_ENGINE_ON
	}
	return v;
}

void SetBlipName(Blip b, const std::string& name)
{
	invoke<Void>(0xF9113A30DE5C6670ULL, (const char*)"STRING");   // BEGIN_TEXT_COMMAND_SET_BLIP_NAME
	invoke<Void>(0x6C188BE134E074AAULL, name.c_str());            // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
	invoke<Void>(0xBC38B49BCB83BC9BULL, b);                       // END_TEXT_COMMAND_SET_BLIP_NAME
}

// ----------------------------------------------------------------------------
//  Ghost vehicles (local copies of the friend's vehicles)
// ----------------------------------------------------------------------------
Ghost* FindGhost(int vid)
{
	for (int i = 0; i < MAX_GHOSTS; i++)
		if (g_ghosts[i].remoteVid == vid && vid != 0) return &g_ghosts[i];
	return NULL;
}

Ghost* FindGhostByHandle(Vehicle h)
{
	for (int i = 0; i < MAX_GHOSTS; i++)
		if (g_ghosts[i].remoteVid != 0 && g_ghosts[i].handle == h) return &g_ghosts[i];
	return NULL;
}

void ReleaseVehicle(Vehicle v)
{
	if (v && N_Exists(v)) { Vehicle t = v; invoke<Void>(0x629BFA74418D6239ULL, &t); }   // SET_VEHICLE_AS_NO_LONGER_NEEDED
}

void AddGhost(int vid, Vehicle h)
{
	int slot = -1; ULONGLONG oldest = ~0ULL;
	for (int i = 0; i < MAX_GHOSTS; i++)
	{
		if (g_ghosts[i].remoteVid == 0) { slot = i; break; }
		if (g_ghosts[i].used < oldest) { oldest = g_ghosts[i].used; slot = i; }
	}
	if (slot < 0) return;
	if (g_ghosts[slot].remoteVid != 0) ReleaseVehicle(g_ghosts[slot].handle);
	g_ghosts[slot].remoteVid = vid; g_ghosts[slot].handle = h; g_ghosts[slot].used = GetTickCount64();
}

void ClearGhosts()
{
	for (int i = 0; i < MAX_GHOSTS; i++)
	{
		if (g_ghosts[i].remoteVid != 0) ReleaseVehicle(g_ghosts[i].handle);
		g_ghosts[i].remoteVid = 0; g_ghosts[i].handle = 0; g_ghosts[i].used = 0;
	}
}

Vehicle GhostFor(int vid, uint32_t model)
{
	Ghost* g = FindGhost(vid);
	ULONGLONG now = GetTickCount64();
	if (g)
	{
		if (N_Exists(g->handle)) { g->used = now; return g->handle; }
		g->remoteVid = 0; g->handle = 0;
	}
	if (now < g_nextGhostTry) return 0;
	Vehicle v = MakeVehicle(model, g_rs.x, g_rs.y, g_rs.z, g_rs.heading);
	if (!v) { Log("Ghost vehicle creation failed"); g_nextGhostTry = now + 3000; return 0; }
	AddGhost(vid, v);
	return v;
}

// ----------------------------------------------------------------------------
//  Remote player (ped, blip, vehicle seat)
// ----------------------------------------------------------------------------
void RemoveRemote()
{
	if (g_rblip) { Blip b = g_rblip; invoke<Void>(0x86A652570E5F25DDULL, &b); g_rblip = 0; }   // REMOVE_BLIP
	if (g_rped && N_Exists(g_rped)) { Ped p = g_rped; invoke<Void>(0xAE3CBE5BF394C9C9ULL, &p); } // DELETE_ENTITY
	g_rped = 0; g_rpedModel = 0; g_rMoving = false; g_blipName.clear();
	g_rs.valid = false; g_rs.fresh = false;
	ClearGhosts();
}

bool EnsureRemotePed()
{
	if (g_rped && N_Exists(g_rped) && g_rpedModel == g_rs.pedModel) return true;
	ULONGLONG now = GetTickCount64();
	if (now < g_nextPedTry) return false;

	if (g_rblip) { Blip b = g_rblip; invoke<Void>(0x86A652570E5F25DDULL, &b); g_rblip = 0; }
	if (g_rped && N_Exists(g_rped)) { Ped o = g_rped; invoke<Void>(0xAE3CBE5BF394C9C9ULL, &o); }
	g_rped = 0;

	Hash m = g_rs.pedModel;
	if (!N_ModelInCd(m) || !N_ModelIsPed(m)) m = N_Hash("player_zero");
	Ped p = MakePed(m, g_rs.x, g_rs.y, g_rs.z, g_rs.heading);
	if (!p) { Log("Remote ped creation failed"); g_nextPedTry = now + 3000; return false; }

	invoke<Void>(0xAD738C3085FE7E11ULL, p, (BOOL)TRUE, (BOOL)TRUE);          // SET_ENTITY_AS_MISSION_ENTITY
	invoke<Void>(0x9F8AA94D6D97DBF4ULL, p, (BOOL)TRUE);                       // SET_BLOCKING_OF_NON_TEMPORARY_EVENTS
	invoke<Void>(0x70A2D1137C8ED7C9ULL, p, (int)0, (BOOL)FALSE);              // SET_PED_FLEE_ATTRIBUTES
	invoke<Void>(0xB128377056A54E2AULL, p, (BOOL)FALSE);                      // SET_PED_CAN_RAGDOLL
	invoke<Void>(0x3882114BDE571AD4ULL, p, (BOOL)TRUE);                       // SET_ENTITY_INVINCIBLE
	invoke<Void>(0x971D38760FBC02EFULL, p, (BOOL)TRUE);                       // SET_PED_KEEP_TASK

	Blip b = invoke<Blip>(0x5CDE92C702A8FCE7ULL, p);                          // ADD_BLIP_FOR_ENTITY
	if (b)
	{
		invoke<Void>(0xDF735600A4696DAFULL, b, (int)1);                       // SET_BLIP_SPRITE
		invoke<Void>(0x03D7FB09E75D6B7EULL, b, (int)3);                       // SET_BLIP_COLOUR (blue)
		invoke<Void>(0xD38744167B2FA257ULL, b, 0.9f);                         // SET_BLIP_SCALE
		SetBlipName(b, g_peerName);
		g_blipName = g_peerName;
	}
	g_rped = p; g_rpedModel = g_rs.pedModel; g_rblip = b;
	Log(std::string("Remote ped created, blip ") + (b ? "ok" : "failed"));
	return true;
}

int PickSeat(Vehicle v, int want)
{
	int seats = invoke<int>(0x2AD93716F184EDA4ULL, N_Model(v));   // GET_VEHICLE_MODEL_NUMBER_OF_SEATS
	if (seats <= 0 || seats > 16) seats = 4;
	int maxIdx = seats - 2;
	if (want >= -1 && want <= maxIdx)
	{
		Ped o = N_SeatPed(v, want);
		if (o == 0 || o == g_rped) return want;
	}
	for (int s = 0; s <= maxIdx; s++)
	{
		Ped o = N_SeatPed(v, s);
		if (o == 0 || o == g_rped) return s;
	}
	return -2;
}

void DriveVehicle(Vehicle lv, float age)
{
	Vector3 cur = N_Coords(lv);
	float px = g_rs.x + g_rs.vx * age, py = g_rs.y + g_rs.vy * age, pz = g_rs.z + g_rs.vz * age;
	float d = Dist3(cur.x, cur.y, cur.z, px, py, pz);

	if (d > 8.0f)
	{
		N_SetCoords(lv, px, py, pz);
		N_SetRotation(lv, g_rs.rx, g_rs.ry, g_rs.rz);
		N_SetVelocity(lv, g_rs.vx, g_rs.vy, g_rs.vz);
		return;
	}

	float k = 6.0f;
	float cx = (px - cur.x) * k, cy = (py - cur.y) * k, cz = (pz - cur.z) * k;
	float cm = sqrtf(cx * cx + cy * cy + cz * cz);
	if (cm > 20.0f) { float s = 20.0f / cm; cx *= s; cy *= s; cz *= s; }
	N_SetVelocity(lv, g_rs.vx + cx, g_rs.vy + cy, g_rs.vz + cz);

	Vector3 r = N_Rotation(lv);
	N_SetRotation(lv,
		r.x + AngDiff(r.x, g_rs.rx) * 0.4f,
		r.y + AngDiff(r.y, g_rs.ry) * 0.4f,
		r.z + AngDiff(r.z, g_rs.rz) * 0.4f);
}

void RemoteInVehicle(float age)
{
	Vehicle lv = 0;
	if (g_rs.owner)
	{
		Vehicle c = (Vehicle)g_rs.vid;
		if (c != 0 && N_Exists(c) && N_IsVehicle(c)) lv = c;
	}
	else lv = GhostFor(g_rs.vid, g_rs.vehModel);
	if (!lv) return;

	if (!N_PedInVeh(g_rped, lv))
	{
		int seat = PickSeat(lv, g_rs.seat);
		if (seat >= -1) invoke<Void>(0x9A7D091411C5F439ULL, g_rped, lv, seat);   // TASK_WARP_PED_INTO_VEHICLE
	}

	Ped me = N_PlayerPed();
	bool localDrives = N_Exists(me) && N_SeatPed(lv, -1) == me;
	if (g_rs.seat == -1 && !localDrives) DriveVehicle(lv, age);
	g_rMoving = false;
}

void RemoteOnFoot(float age)
{
	Ped rp = g_rped;
	if (N_PedInAnyVeh(rp)) { N_ClearTasksNow(rp); g_rMoving = false; }

	Vector3 cur = N_Coords(rp);
	float px = g_rs.x + g_rs.vx * age, py = g_rs.y + g_rs.vy * age, pz = g_rs.z;
	float dx = px - cur.x, dy = py - cur.y, dz = pz - cur.z;
	float dh = sqrtf(dx * dx + dy * dy);

	if (dh > 5.0f || fabsf(dz) > 3.0f)
	{
		N_SetCoords(rp, px, py, pz);
		N_SetHeading(rp, g_rs.heading);
		return;
	}
	if (!g_rs.fresh) return;

	ULONGLONG now = GetTickCount64();
	if (g_rs.speed < 0.4f)
	{
		if (dh > 0.6f)
		{
			invoke<Void>(0xD76B57B44F1E6F8BULL, rp, px, py, pz, 1.0f, (int)3000, g_rs.heading, 0.0f);   // TASK_GO_STRAIGHT_TO_COORD
			g_rMoving = true;
		}
		else if (now >= g_emoteUntil)
		{
			if (g_rMoving) { invoke<Void>(0x919BE13EED931959ULL, rp, (int)800); g_rMoving = false; }   // TASK_STAND_STILL
			N_SetHeading(rp, g_rs.heading);
		}
	}
	else
	{
		float spd = g_rs.speed < 3.0f ? 1.0f : (g_rs.speed < 5.5f ? 2.0f : 3.0f);
		float tx = px + g_rs.vx * 0.35f, ty = py + g_rs.vy * 0.35f;
		invoke<Void>(0xD76B57B44F1E6F8BULL, rp, tx, ty, pz, spd, (int)3000, g_rs.heading, 0.0f);
		g_rMoving = true;
	}
}

void ApplyRemote()
{
	if (!g_connected || !g_rs.valid) return;
	if (!EnsureRemotePed()) return;

	ULONGLONG now = GetTickCount64();
	float age = (float)(now - g_rs.recvTick) / 1000.0f;
	if (age > 0.3f) age = 0.3f;

	invoke<Void>(0x07503F7948F491A9ULL, g_rs.x, g_rs.y, g_rs.z);          // REQUEST_COLLISION_AT_COORD

	if (g_blipName != g_peerName && g_rblip) { SetBlipName(g_rblip, g_peerName); g_blipName = g_peerName; }

	if (g_rs.inVeh) RemoteInVehicle(age);
	else            RemoteOnFoot(age);
	g_rs.fresh = false;
}

// ----------------------------------------------------------------------------
//  Emotes
// ----------------------------------------------------------------------------
struct Emote { const char* dict; const char* name; const char* label; };
const Emote EMOTES[] =
{
	{ "anim@mp_player_intcelebrationmale@wave",      "wave",      "Wave" },
	{ "anim@mp_player_intcelebrationmale@thumbs_up", "thumbs_up", "Thumbs up" },
	{ "anim@mp_player_intcelebrationmale@salute",    "salute",    "Salute" },
	{ "anim@mp_player_intcelebrationmale@face_palm", "face_palm", "Facepalm" },
	{ "anim@mp_player_intcelebrationmale@air_guitar","air_guitar","Air guitar" },
	{ "anim@mp_player_intcelebrationmale@finger",    "finger",    "Flip off" },
};
const int EMOTE_COUNT = (int)(sizeof(EMOTES) / sizeof(EMOTES[0]));

void PlayEmote(Ped ped, int id)
{
	if (!N_Exists(ped)) return;
	if (id < 0 || id >= EMOTE_COUNT) { N_ClearTasks(ped); return; }
	if (N_PedInAnyVeh(ped)) return;
	const Emote& e = EMOTES[id];
	invoke<Void>(0xD3BD40951412FEF6ULL, e.dict);                              // REQUEST_ANIM_DICT
	ULONGLONG t0 = GetTickCount64();
	while (!invoke<BOOL>(0xD031A9162D01088CULL, e.dict))                      // HAS_ANIM_DICT_LOADED
	{
		scriptWait(0);
		if (GetTickCount64() - t0 > 1500) return;
	}
	invoke<Void>(0xEA47FE3719165B94ULL, ped, e.dict, e.name, 8.0f, -8.0f, (int)4000, (int)49, 0.0f,
		(BOOL)FALSE, (BOOL)FALSE, (BOOL)FALSE);                               // TASK_PLAY_ANIM
}

// ----------------------------------------------------------------------------
//  Session control
// ----------------------------------------------------------------------------
void SendBye()
{
	PktBye b; MakeHdr(b.h, PT_BYE);
	SendPkt(b); SendPkt(b);
}

void DropPeer()
{
	g_connected = false; g_havePeer = false;
	RemoveRemote();
}

void StopNet(bool bye)
{
	if (g_sock != INVALID_SOCKET)
	{
		if (bye && g_havePeer && g_connected) SendBye();
		closesocket(g_sock); g_sock = INVALID_SOCKET;
	}
	g_role = R_NONE;
	DropPeer();
}

void StartHost()
{
	StopNet(true);
	if (!OpenSocket(NET_PORT)) { Notify("Could not open UDP port 7777 (is it already in use?)"); return; }
	g_role = R_HOST;
	g_ips = GetLocalIPs();
	Notify("Hosting. Your friend joins with: " + g_ips);
}

bool TextInput(const std::string& def, int maxLen, std::string& out);

void StartJoin()
{
	std::string ip;
	if (!TextInput(g_lastIp, 40, ip)) return;
	ip = Clean(ip, 40);
	while (!ip.empty() && ip[0] == ' ') ip.erase(0, 1);
	while (!ip.empty() && ip[ip.size() - 1] == ' ') ip.erase(ip.size() - 1, 1);
	if (ip.empty()) return;

	std::string host = ip; unsigned short port = NET_PORT;
	size_t c = ip.find(':');
	if (c != std::string::npos)
	{
		host = ip.substr(0, c);
		int p = atoi(ip.c_str() + c + 1);
		if (p > 0 && p < 65536) port = (unsigned short)p;
	}
	sockaddr_in a; memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET; a.sin_port = htons(port);
	if (inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) { Notify("That is not a valid IPv4 address."); return; }

	StopNet(true);
	if (!OpenSocket(0)) { Notify("Could not open a network socket."); return; }
	g_peer = a; g_havePeer = true; g_role = R_CLIENT; g_connected = false;
	g_connectStart = GetTickCount64(); g_lastHello = 0;
	g_lastIp = ip; SaveProfile();
	Notify("Connecting to " + ip + " ...");
}

// ----------------------------------------------------------------------------
//  Spawning shared things
// ----------------------------------------------------------------------------
void SendSpawn(uint8_t kind, Hash model, int vid, float x, float y, float z, float h)
{
	if (!g_connected) return;
	PktSpawn p; memset(&p, 0, sizeof(p));
	MakeHdr(p.h, PT_SPAWN);
	p.kind = kind; p.model = model; p.vid = vid; p.x = x; p.y = y; p.z = z; p.heading = h;
	SendPkt(p);
}

void OnRemoteSpawn(const PktSpawn& s)
{
	if (s.kind == 0)
	{
		if (s.vid != 0 && FindGhost(s.vid)) return;
		Vehicle v = MakeVehicle(s.model, s.x, s.y, s.z, s.heading);
		if (v && s.vid != 0) AddGhost(s.vid, v);
		else if (v) ReleaseVehicle(v);
		Notify(g_peerName + " spawned a vehicle.");
	}
	else
	{
		Ped p = MakePed(s.model, s.x, s.y, s.z, s.heading);
		if (p) { Ped t = p; invoke<Void>(0xB736A491E64A32CFULL, &t); }       // SET_ENTITY_AS_NO_LONGER_NEEDED
		Notify(g_peerName + " spawned an NPC.");
	}
}

void FrontOfPlayer(float& x, float& y, float& z, float& h)
{
	Ped me = N_PlayerPed();
	Vector3 c = N_Coords(me);
	h = N_Heading(me);
	float rad = h * 3.14159265f / 180.0f;
	x = c.x - sinf(rad) * 5.0f; y = c.y + cosf(rad) * 5.0f; z = c.z + 0.5f;
}

void MenuSpawnVehicle()
{
	std::string in;
	if (!TextInput("adder", 24, in)) return;
	Hash m = N_Hash(Clean(in, 24));
	if (!N_ModelInCd(m) || !N_ModelIsVeh(m)) { Notify("Unknown vehicle model."); return; }
	float x, y, z, h; FrontOfPlayer(x, y, z, h);
	Vehicle v = MakeVehicle(m, x, y, z, h);
	if (!v) { Notify("Vehicle could not be created."); return; }
	SendSpawn(0, m, (int)v, x, y, z, h);
	Notify("Vehicle spawned" + std::string(g_connected ? " for both players." : "."));
}

void MenuSpawnNpc()
{
	std::string in;
	if (!TextInput("a_m_y_beach_01", 32, in)) return;
	Hash m = N_Hash(Clean(in, 32));
	if (!N_ModelInCd(m) || !N_ModelIsPed(m)) { Notify("Unknown ped model."); return; }
	float x, y, z, h; FrontOfPlayer(x, y, z, h);
	Ped p = MakePed(m, x, y, z, h);
	if (!p) { Notify("NPC could not be created."); return; }
	{ Ped t = p; invoke<Void>(0xB736A491E64A32CFULL, &t); }
	SendSpawn(1, m, 0, x, y, z, h);
	Notify("NPC spawned" + std::string(g_connected ? " for both players." : "."));
}

void MenuTeleport()
{
	if (!g_connected || !g_rs.valid) { Notify("No friend connected."); return; }
	Ped me = N_PlayerPed();
	if (!N_Exists(me)) return;
	Entity e = me;
	if (N_PedInAnyVeh(me)) { Vehicle v = N_PedVeh(me); if (N_Exists(v)) e = v; }
	N_SetCoords(e, g_rs.x + 1.5f, g_rs.y, g_rs.z + 0.5f);
}

void MenuChat()
{
	std::string in;
	if (!TextInput("", 80, in)) return;
	in = Clean(in, 80);
	if (in.empty()) return;
	AddChat(g_name + ": " + in, false);
	if (g_connected)
	{
		PktChat p; memset(&p, 0, sizeof(p)); MakeHdr(p.h, PT_CHAT);
		CopyStr(p.text, sizeof(p.text), in);
		SendPkt(p);
	}
	else Notify("Not connected - only you can see this.");
}

void DoEmote(int id)
{
	Ped me = N_PlayerPed();
	PlayEmote(me, id);
	if (g_connected)
	{
		PktEmote p; MakeHdr(p.h, PT_EMOTE); p.id = (uint8_t)(id < 0 ? 255 : id);
		SendPkt(p);
	}
}

// ----------------------------------------------------------------------------
//  Packet handling
// ----------------------------------------------------------------------------
void HandlePacket(const uint8_t* b, int n, const sockaddr_in& from)
{
	const Hdr* h = (const Hdr*)b;
	ULONGLONG now = GetTickCount64();

	if (h->type == PT_HELLO)
	{
		if (g_role != R_HOST || n < (int)sizeof(PktHello)) return;
		bool same = g_havePeer && SameAddr(from, g_peer);
		bool free = !g_havePeer || !g_connected || same || (now - g_lastRecv > TIMEOUT_MS);
		if (!free) return;
		const PktHello* p = (const PktHello*)b;
		bool wasConnected = g_connected && same;
		g_peer = from; g_havePeer = true; g_connected = true; g_lastRecv = now;
		g_peerName = Clean(FromBuf(p->name, sizeof(p->name)), 23);
		if (g_peerName.empty()) g_peerName = "Friend";
		if (!wasConnected) { RemoveRemote(); Notify(g_peerName + " joined the session."); }
		PktWelcome w; memset(&w, 0, sizeof(w)); MakeHdr(w.h, PT_WELCOME);
		CopyStr(w.name, sizeof(w.name), g_name);
		SendPkt(w);
		return;
	}

	if (!g_havePeer || !SameAddr(from, g_peer)) return;

	switch (h->type)
	{
	case PT_WELCOME:
	{
		if (g_role != R_CLIENT || n < (int)sizeof(PktWelcome)) break;
		const PktWelcome* p = (const PktWelcome*)b;
		g_lastRecv = now;
		if (!g_connected)
		{
			g_connected = true;
			g_peerName = Clean(FromBuf(p->name, sizeof(p->name)), 23);
			if (g_peerName.empty()) g_peerName = "Host";
			Notify("Connected to " + g_peerName + ".");
		}
		break;
	}
	case PT_STATE:
	{
		if (!g_connected || n < (int)sizeof(PktState)) break;
		const PktState* s = (const PktState*)b;
		int32_t d = (int32_t)(s->seq - g_rs.seq);
		if (g_rs.valid && d <= 0 && d > -1000) break;
		if (!g_rs.valid) Log("First state packet received");
		g_rs.seq = s->seq;
		g_rs.x = s->x; g_rs.y = s->y; g_rs.z = s->z; g_rs.heading = s->heading;
		g_rs.vx = s->vx; g_rs.vy = s->vy; g_rs.vz = s->vz; g_rs.speed = s->speed;
		g_rs.rx = s->rx; g_rs.ry = s->ry; g_rs.rz = s->rz;
		g_rs.pedModel = s->pedModel; g_rs.vehModel = s->vehModel; g_rs.vid = s->vid;
		g_rs.seat = s->seat; g_rs.inVeh = s->inVeh != 0; g_rs.owner = s->owner != 0;
		g_rs.recvTick = now; g_rs.fresh = true; g_rs.valid = true;
		std::string nm = Clean(FromBuf(s->name, sizeof(s->name)), 23);
		if (!nm.empty()) g_peerName = nm;
		g_lastRecv = now;
		break;
	}
	case PT_CHAT:
	{
		if (n < (int)sizeof(PktChat)) break;
		const PktChat* p = (const PktChat*)b;
		g_lastRecv = now;
		AddChat(g_peerName + ": " + Clean(FromBuf(p->text, sizeof(p->text)), 80), false);
		break;
	}
	case PT_EMOTE:
	{
		if (n < (int)sizeof(PktEmote)) break;
		const PktEmote* p = (const PktEmote*)b;
		g_lastRecv = now;
		if (g_rped && N_Exists(g_rped))
		{
			PlayEmote(g_rped, p->id >= EMOTE_COUNT ? -1 : (int)p->id);
			g_emoteUntil = now + 4000;
		}
		break;
	}
	case PT_SPAWN:
	{
		if (n < (int)sizeof(PktSpawn)) break;
		g_lastRecv = now;
		OnRemoteSpawn(*(const PktSpawn*)b);
		break;
	}
	case PT_BYE:
	{
		if (g_role == R_HOST) { Notify(g_peerName + " left the session."); DropPeer(); }
		else { Notify("Host closed the session."); StopNet(false); }
		break;
	}
	default: break;
	}
}

void NetReceive()
{
	if (g_sock == INVALID_SOCKET) return;
	for (int i = 0; i < 64; i++)
	{
		uint8_t buf[512];
		sockaddr_in from; int fl = (int)sizeof(from);
		int n = recvfrom(g_sock, (char*)buf, (int)sizeof(buf), 0, (sockaddr*)&from, &fl);
		if (n == SOCKET_ERROR)
		{
			if (WSAGetLastError() == WSAEWOULDBLOCK) break;
			continue;
		}
		if (n < (int)sizeof(Hdr)) continue;
		const Hdr* h = (const Hdr*)buf;
		if (h->magic != NET_MAGIC || h->ver != NET_VER) continue;
		HandlePacket(buf, n, from);
		if (g_sock == INVALID_SOCKET) break;
	}
}

void SendState()
{
	if (!g_connected) return;
	Ped ped = N_PlayerPed();
	if (!N_Exists(ped)) return;

	PktState p; memset(&p, 0, sizeof(p));
	MakeHdr(p.h, PT_STATE);
	p.seq = ++g_seq;
	CopyStr(p.name, sizeof(p.name), g_name);
	p.pedModel = N_Model(ped);

	Vehicle veh = 0;
	if (N_PedInAnyVeh(ped))
	{
		veh = N_PedVeh(ped);
		if (!N_Exists(veh)) veh = 0;
	}

	if (veh)
	{
		int seat = 0;
		for (int s = -1; s < 8; s++) if (N_SeatPed(veh, s) == ped) { seat = s; break; }
		Vector3 c = N_Coords(veh), v = N_Velocity(veh), r = N_Rotation(veh);
		p.inVeh = 1; p.seat = (int8_t)seat; p.vehModel = N_Model(veh);
		p.x = c.x; p.y = c.y; p.z = c.z; p.heading = N_Heading(veh);
		p.vx = v.x; p.vy = v.y; p.vz = v.z; p.speed = N_Speed(veh);
		p.rx = r.x; p.ry = r.y; p.rz = r.z;
		Ghost* g = FindGhostByHandle(veh);
		if (g) { p.owner = 1; p.vid = g->remoteVid; }
		else   { p.owner = 0; p.vid = (int32_t)veh; }
	}
	else
	{
		Vector3 c = N_Coords(ped), v = N_Velocity(ped);
		p.x = c.x; p.y = c.y; p.z = c.z; p.heading = N_Heading(ped);
		p.vx = v.x; p.vy = v.y; p.vz = v.z; p.speed = N_Speed(ped);
	}
	SendPkt(p);
}

void NetUpdate()
{
	if (g_sock == INVALID_SOCKET) return;
	ULONGLONG now = GetTickCount64();
	NetReceive();
	if (g_sock == INVALID_SOCKET) return;

	if (g_role == R_CLIENT && !g_connected)
	{
		if (now - g_lastHello > 500)
		{
			PktHello h; memset(&h, 0, sizeof(h)); MakeHdr(h.h, PT_HELLO);
			CopyStr(h.name, sizeof(h.name), g_name);
			SendPkt(h); g_lastHello = now;
		}
		if (now - g_connectStart > 15000)
		{
			Notify("Could not connect. Check the IP, same Wi-Fi, and the host's firewall.");
			StopNet(false);
		}
		return;
	}

	if (g_connected)
	{
		if (now - g_lastRecv > TIMEOUT_MS)
		{
			if (g_role == R_HOST) { Notify(g_peerName + " timed out."); DropPeer(); }
			else { Notify("Lost connection to the host."); StopNet(false); }
			return;
		}
		if (now - g_lastState >= STATE_MS) { SendState(); g_lastState = now; }
	}
}

// ----------------------------------------------------------------------------
//  Overlay (status, chat, name tag)
// ----------------------------------------------------------------------------
void DrawOverlay()
{
	ULONGLONG now = GetTickCount64();

	if (g_role != R_NONE)
	{
		std::string s;
		if (g_connected)                s = "LAN: connected to " + g_peerName;
		else if (g_role == R_HOST)      s = "LAN: hosting, waiting for a friend  (" + g_ips + ")";
		else                            s = "LAN: connecting ...";
		DrawText2D(s, 0.012f, 0.010f, 0.32f, 120, 220, 255, 230, false);
	}

	float y = 0.40f;
	for (size_t i = 0; i < g_chat.size(); i++)
	{
		const ChatLine& c = g_chat[i];
		if (now - c.t > 14000) continue;
		if (c.sys) DrawText2D(c.text, 0.012f, y, 0.30f, 255, 220, 90, 240, false);
		else       DrawText2D(c.text, 0.012f, y, 0.30f, 255, 255, 255, 240, false);
		y += 0.026f;
	}

	if (g_tags && g_connected && g_rped && N_Exists(g_rped))
	{
		Ped me = N_PlayerPed();
		if (N_Exists(me))
		{
			Vector3 p = N_Coords(g_rped), m = N_Coords(me);
			if (Dist3(p.x, p.y, p.z, m.x, m.y, m.z) < 120.0f)
			{
				float sx = 0.0f, sy = 0.0f;
				if (invoke<BOOL>(0x34E82F05DF2974F5ULL, p.x, p.y, p.z + 1.15f, &sx, &sy))   // GET_SCREEN_COORD_FROM_WORLD_COORD
					DrawText2D(g_peerName, sx, sy, 0.34f, 255, 255, 255, 235, true);
			}
		}
	}
}

// ----------------------------------------------------------------------------
//  Per-frame work shared by the main loop and the keyboard wait loop
// ----------------------------------------------------------------------------
void FrameUpdate()
{
	NetUpdate();
	ApplyRemote();
	DrawOverlay();
}

// ----------------------------------------------------------------------------
//  Text input through the game's on-screen keyboard
// ----------------------------------------------------------------------------
bool TextInput(const std::string& def, int maxLen, std::string& out)
{
	invoke<Void>(0x00DC833F2568DBF6ULL, (int)1, (const char*)"FMMC_KEY_TIP8", (const char*)"",
		def.c_str(), (const char*)"", (const char*)"", (const char*)"", maxLen);
	ULONGLONG t0 = GetTickCount64();
	int st = 0;
	while ((st = invoke<int>(0x0CF2B696BBF945AEULL)) == 0)           // UPDATE_ONSCREEN_KEYBOARD
	{
		FrameUpdate();
		scriptWait(0);
		if (GetTickCount64() - t0 > 180000) { st = 2; break; }
	}
	bool ok = false;
	if (st == 1)
	{
		const char* r = invoke<const char*>(0x8362B09B91893647ULL);   // GET_ONSCREEN_KEYBOARD_RESULT
		if (r) { out = r; ok = true; }
	}
	ResyncKeys();
	g_inputLock = GetTickCount64() + 250;
	return ok;
}

// ----------------------------------------------------------------------------
//  Menu
// ----------------------------------------------------------------------------
enum { M_HOST = 1, M_JOIN, M_DISC, M_NAME, M_CHAT, M_EMOTES, M_SPAWNV, M_SPAWNP, M_TP, M_TAGS, M_BACK, E_BASE = 100 };

struct Item { std::string label; int id; };

std::vector<Item> BuildItems()
{
	std::vector<Item> v;
	if (g_page == 0)
	{
		if (g_role == R_NONE)
		{
			v.push_back({ "Host session", M_HOST });
			v.push_back({ "Join friend (enter IP)", M_JOIN });
		}
		else v.push_back({ g_role == R_HOST ? "Stop hosting" : "Disconnect", M_DISC });
		v.push_back({ "Player name: " + g_name, M_NAME });
		v.push_back({ "Send chat message", M_CHAT });
		v.push_back({ "Emotes  >", M_EMOTES });
		v.push_back({ "Spawn shared vehicle", M_SPAWNV });
		v.push_back({ "Spawn shared NPC", M_SPAWNP });
		v.push_back({ "Teleport to friend", M_TP });
		v.push_back({ std::string("Name tags: ") + (g_tags ? "ON" : "OFF"), M_TAGS });
	}
	else
	{
		for (int i = 0; i < EMOTE_COUNT; i++) v.push_back({ EMOTES[i].label, E_BASE + i });
		v.push_back({ "Stop emote", E_BASE + EMOTE_COUNT });
		v.push_back({ "<  Back", M_BACK });
	}
	return v;
}

void Activate(int id)
{
	switch (id)
	{
	case M_HOST:  StartHost(); break;
	case M_JOIN:  StartJoin(); break;
	case M_DISC:  StopNet(true); Notify("Disconnected."); break;
	case M_NAME:
	{
		std::string in;
		if (TextInput(g_name, 23, in))
		{
			in = Clean(in, 23);
			if (!in.empty()) { g_name = in; SaveProfile(); }
		}
		break;
	}
	case M_CHAT:   MenuChat(); break;
	case M_EMOTES: g_page = 1; g_sel = 0; break;
	case M_SPAWNV: MenuSpawnVehicle(); break;
	case M_SPAWNP: MenuSpawnNpc(); break;
	case M_TP:     MenuTeleport(); break;
	case M_TAGS:   g_tags = !g_tags; SaveProfile(); break;
	case M_BACK:   g_page = 0; g_sel = 0; break;
	default:
		if (id >= E_BASE) DoEmote(id - E_BASE >= EMOTE_COUNT ? -1 : id - E_BASE);
		break;
	}
}

void MenuInput()
{
	ULONGLONG now = GetTickCount64();
	bool f9  = KeyEdge(VK_F9, false);
	bool f10 = KeyEdge(VK_F10, false);
	bool up  = KeyEdge(VK_UP, true);
	bool dn  = KeyEdge(VK_DOWN, true);
	bool ok  = KeyEdge(VK_RETURN, false);
	bool bk  = KeyEdge(VK_BACK, false);

	if (now < g_inputLock) return;

	if (f9) { g_menuOpen = !g_menuOpen; g_page = 0; g_sel = 0; Log(g_menuOpen ? "F9: menu opened" : "F9: menu closed"); return; }
	if (f10 && !g_menuOpen) { MenuChat(); return; }
	if (!g_menuOpen) return;

	invoke<Void>(0x5F4B6931816E599BULL, (int)0);          // DISABLE_ALL_CONTROL_ACTIONS

	std::vector<Item> items = BuildItems();
	int n = (int)items.size();
	if (g_sel >= n) g_sel = n - 1;
	if (g_sel < 0) g_sel = 0;

	if (up) g_sel = (g_sel + n - 1) % n;
	if (dn) g_sel = (g_sel + 1) % n;
	if (bk) { if (g_page == 1) { g_page = 0; g_sel = 0; } else g_menuOpen = false; return; }
	if (ok) Activate(items[g_sel].id);
}

void DrawMenu()
{
	std::vector<Item> items = BuildItems();
	float x = 0.02f, w = 0.30f, y = 0.10f, rowH = 0.032f;
	float h = 0.105f + rowH * (float)items.size() + 0.040f;

	DrawRect(x + w / 2, y + h / 2, w, h, 0, 0, 0, 175);
	DrawRect(x + w / 2, y + 0.022f, w, 0.044f, 20, 90, 160, 235);
	DrawText2D("LAN CO-OP   (F9)", x + 0.010f, y + 0.006f, 0.42f, 255, 255, 255, 255, false);

	std::string st;
	if (g_role == R_NONE)         st = "Not in a session";
	else if (g_connected)         st = "Connected: " + g_peerName;
	else if (g_role == R_HOST)    st = "Hosting - waiting for friend";
	else                          st = "Connecting ...";
	DrawText2D(st, x + 0.010f, y + 0.050f, 0.30f, 120, 220, 255, 255, false);
	DrawText2D("Your IP: " + g_ips, x + 0.010f, y + 0.074f, 0.28f, 200, 200, 200, 255, false);

	for (size_t i = 0; i < items.size(); i++)
	{
		float ry = y + 0.105f + rowH * (float)i;
		bool sel = (int)i == g_sel;
		if (sel) DrawRect(x + w / 2, ry + rowH / 2 - 0.002f, w - 0.010f, rowH - 0.002f, 20, 90, 160, 200);
		DrawText2D(items[i].label, x + 0.014f, ry, 0.34f, 255, 255, 255, sel ? 255 : 210, false);
	}
	DrawText2D("Up/Down  Enter  Backspace   F10 = chat", x + 0.010f, y + h - 0.030f, 0.26f, 170, 170, 170, 255, false);
}

// ----------------------------------------------------------------------------
//  Main tick (two wrappers so C++ exceptions AND access violations are caught)
// ----------------------------------------------------------------------------
void Tick()
{
	MenuInput();
	FrameUpdate();
	if (g_menuOpen) DrawMenu();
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
	scriptWait(1000);          // let the game finish loading before the first native call
	LogInit();
	Log("ScriptMain started");

	memset(g_prevDown, 0, sizeof(g_prevDown));
	memset(g_holdStart, 0, sizeof(g_holdStart));
	memset(g_lastRep, 0, sizeof(g_lastRep));
	memset(g_ghosts, 0, sizeof(g_ghosts));
	memset(&g_peer, 0, sizeof(g_peer));

	LoadProfile();
	NetInit();
	g_ips = GetLocalIPs();
	ResyncKeys();

	while (true)
	{
		if (!g_disabled)
		{
			TickSafe();
			if (g_faults > 200) { g_disabled = true; Log("Too many faults - mod disabled"); }    // something is badly wrong: stop touching the game
		}
		scriptWait(0);
	}
}
