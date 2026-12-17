// Bots as engine clients without a connection (Documentation/engine/clients.md): the engine's own
// CreateClient(server, NULL, 0), then the messages a real client sends, read by the game's own handlers
// (interface.md). Everything else is the engine's and the game's. Server thread only (shell Update).
#include "dll/nav.h"
#include "dll/shogobot.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <iterator>
#include <vector>

namespace
{
// server.dll 2.2 RVAs; the code in Client.exe is compiled differently and not mapped yet.
constexpr uint32_t kCreateClient = 0x1b8b3; // cdecl (manager, connection, is_local)
constexpr uint32_t kRemoveClient = 0x1bfc2; // cdecl (manager, client)
// Engine client record (symbols.md)
constexpr int kClientState = 0x2b0, kEnterAck = 0x2b4, kFlags = 0x2b8, kConnection = 0x2c0;
constexpr uint32_t kGotHello = 0x100;
constexpr uint32_t kLocal = 2; // skips the file-list handshake; carried only until the bot is in the world
// Game player object (symbols.md)
constexpr int kObjHandle = 0x8, kWeapon = 0x130, kWeapons = 0x13c, kHealth = 0x1dc, kRunVelocity = 0xac, kRunScale = 0x370, kMoveTolerance = 0x3c0,
              kPositionStamp = 0x404, kPlayerState = 0x418, kFrags = 0x52c;
constexpr int kWeaponId = 0x90, kWeaponOwned = 0x6c, kWeaponCount = 0x17;
constexpr int kAlive = 1, kDead = 2;
// ServerDE
constexpr int kGetClientUserData = 0xf0, kIsCommandOn = 0x144, kGetObjectPos = 0x1d0, kTeleportObject = 0x1e0, kGetObjectRotation = 0x1e8;
constexpr int kVtGetGlobalForce = 0x88, kVtGetObjectDims = 0xf4;
constexpr int kDefaultWeapon = 13; // what a real client selects after each spawn
// Client messages (interface.md)
constexpr uint8_t kPlayerUpdate = 0x64, kRunLock = 0x71, kRespawn = 0x73, kMultiplayerInit = 0x74, kWeaponChange = 0x82,
                  kWeaponFire = 0x85;
constexpr int kCommandForward = 0, kCommandBackward = 1, kCommandFire = 8, kCommandStrafeLeft = 13, kCommandStrafeRight = 14;

constexpr float kPi = 3.14159265f;
constexpr float kStep = 1 / 30.0f; // one movement step and message
constexpr float kStepHeight = 23, kMinGroundNormal = 0.7f; // provisional, KISS's values
constexpr float kEyeHeight = 31.7f; // above the object's position, from a real client's weapon position

using CreateClientFn = int(__cdecl *)(void *mgr, void *conn, int local);
using RemoveClientFn = int(__cdecl *)(void *mgr, void *client);

struct Vec {
	float x = 0, y = 0, z = 0;
};
Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(Vec a) { return sqrtf(dot(a, a)); }
DVector dv(Vec v) { return {v.x, v.y, v.z}; }

struct Bot {
	char name[32];
	uint8_t color;
	void *client = nullptr;
	void *player = nullptr; // the game's player object, valid while the client is in the world
	int client_state = -1, player_state = -1;
	int frags = 0;
	Vec pos, vel, half;
	float yaw = 0, pitch = 0;
	bool entered = false; // OnClientEnterWorld has run in the current world; before that the player may be a freed one
	bool on_ground = false;
	uint8_t stamp = 0;
	float accumulator = 0, dead_for = 0, alive_for = 0, next_shot = 0, fire_held = 0, heading = 0;
	unsigned shots = 0, blocked = 0;
	int spot = 0; // test spot steps done this life
};

HMODULE g_server;
std::vector<Bot> g_bots;
int g_wanted;            // bots to add to the running world
bool g_remove;           // the running world takes no bots
DWORD g_world_at;

template <class T> T &field(void *p, int off)
{
	return *reinterpret_cast<T *>(static_cast<uint8_t *>(p) + off);
}

float uniform()
{
	return rand() / (RAND_MAX + 1.0f);
}

Vec object_pos(void *player)
{
	Vec v;
	sb_de<void(__cdecl *)(void *, Vec *)>(kGetObjectPos)(field<void *>(player, kObjHandle), &v);
	return v;
}

Vec object_dims(void *player)
{
	Vec v;
	void *de = sb_server_de();
	auto fn = reinterpret_cast<void(__fastcall *)(void *, void *, void *, Vec *)>((*static_cast<void ***>(de))[kVtGetObjectDims / 4]);
	fn(de, nullptr, field<void *>(player, kObjHandle), &v);
	return v;
}

float gravity()
{
	Vec v;
	void *de = sb_server_de();
	reinterpret_cast<void(__fastcall *)(void *, void *, Vec *)>((*static_cast<void ***>(de))[kVtGetGlobalForce / 4])(de, nullptr, &v);
	return -v.y;
}

void *current_weapon(void *player)
{
	uint32_t i = field<uint32_t>(player, kWeapon);
	void *w = i < kWeaponCount ? field<void *>(player, kWeapons + 4 * static_cast<int>(i)) : nullptr;
	return w && field<uint8_t>(w, kWeaponOwned) ? w : nullptr;
}

// --- messages ---------------------------------------------------------------------------------------------

void send_byte(Bot &b, uint8_t id, uint8_t v)
{
	SbMessage m;
	m << v;
	sb_msg_deliver(b.client, id, m);
}

void send_init(Bot &b)
{
	SbMessage m;
	m << uint8_t(1) << b.color; // mecha (unused on foot), colour 1..8
	m.put(b.name, strlen(b.name) + 1);
	sb_msg_deliver(b.client, kMultiplayerInit, m);
	send_byte(b, kRunLock, 1);
}

void send_update(Bot &b)
{
	float y = b.yaw / 2, p = b.pitch / 2;
	float view[4] = {cosf(y) * sinf(p), sinf(y) * cosf(p), -sinf(y) * sinf(p), cosf(y) * cosf(p)};
	SbMessage m;
	m << uint16_t(3) << static_cast<int8_t>(lroundf(b.yaw / kPi * 127)); // yaw byte and view rotation follow
	m.put(view, sizeof view);
	m << b.stamp << b.pos;
	m << static_cast<int16_t>(b.vel.x) << static_cast<int16_t>(b.vel.y) << static_cast<int16_t>(b.vel.z);
	m << uint8_t(b.on_ground);
	sb_msg_deliver(b.client, kPlayerUpdate, m);
}

void send_fire(Bot &b, Vec from, Vec dir, uint8_t weapon_id)
{
	SbMessage m;
	m << from << dir << length(dir) << uint8_t(1 + rand() % 255) << weapon_id; // spread seed; bit 7 = second fire mode
	sb_msg_deliver(b.client, kWeaponFire, m);
	b.shots++;
	b.fire_held = 0.3f;
}

// --- movement ---------------------------------------------------------------------------------------------

using OpenBlood2::CollisionHit;

bool sweep(const SbNav &nav, Vec from, Vec to, Vec half, CollisionHit &hit)
{
	return nav.collision.sweep(dv(from), dv(to), dv(half), hit, 0.01, OpenBlood2::StartOverlap::Leave) ==
	       OpenBlood2::CollisionQuery::Hit;
}

// Slide along up to 3 planes; `ground` is set when a walkable floor was hit.
Vec slide(const SbNav &nav, Vec half, Vec pos, Vec delta, bool &ground)
{
	for (int i = 0; i < 3; ++i) {
		float len = length(delta);
		CollisionHit hit;
		if (len < 0.001f)
			break;
		if (!sweep(nav, pos, pos + delta, half, hit))
			return pos + delta;
		float f = static_cast<float>(hit.fraction) - 0.05f / len;
		if (f < 0)
			f = 0;
		pos = pos + delta * f;
		Vec n = {static_cast<float>(hit.normal.x), static_cast<float>(hit.normal.y), static_cast<float>(hit.normal.z)};
		if (n.y >= kMinGroundNormal)
			ground = true;
		delta = delta * (1 - f);
		delta = delta - n * dot(delta, n);
	}
	return pos;
}

// One step of a client's walking physics against the world.
void physics(Bot &b, const SbNav &nav, Vec wish)
{
	float k = (b.on_ground ? 10.0f : 2.5f) * kStep;
	b.vel.x += (wish.x - b.vel.x) * k;
	b.vel.z += (wish.z - b.vel.z) * k;
	Vec flat = {b.vel.x * kStep, 0, b.vel.z * kStep};
	bool ground = false;
	if (b.on_ground) {
		bool ignored = false, stood = false;
		Vec walk = slide(nav, b.half, b.pos, flat, ignored);
		Vec up = slide(nav, b.half, b.pos, {0, kStepHeight, 0}, ignored);
		Vec down = slide(nav, b.half, slide(nav, b.half, up, flat, ignored), {0, b.pos.y - up.y - 1, 0}, stood);
		auto moved = [&](Vec p) { return hypotf(p.x - b.pos.x, p.z - b.pos.z); };
		Vec to = stood && moved(down) > moved(walk) + 1 ? down : walk;
		CollisionHit hit;
		if (!sweep(nav, to + Vec{0, 4, 0}, to - Vec{0, 400, 0}, b.half, hit))
			to = b.pos; // no step into a pit
		Vec stick = slide(nav, b.half, to, {0, -kStepHeight, 0}, ground);
		b.on_ground = ground;
		b.pos = ground ? stick : to;
		b.vel.y = 0;
	} else {
		b.vel.y = fmaxf(b.vel.y - gravity() * kStep, -2000);
		b.pos = slide(nav, b.half, b.pos, {flat.x, b.vel.y * kStep, flat.z}, ground);
		if (ground) {
			b.on_ground = b.vel.y <= 0;
			b.vel.y = 0;
		}
	}
}

bool clear_line(const SbNav &nav, Vec from, Vec to)
{
	CollisionHit hit;
	return !sweep(nav, from, to, {1, 1, 1}, hit);
}

// --- the bot ------------------------------------------------------------------------------------------------

// The closest other living player in sight (bots and humans).
void *closest_enemy(const Bot &b, const SbNav &nav, Vec &at)
{
	void *mgr = sb_server_mgr();
	void *best = nullptr;
	float best_d = 5000;
	void *end = static_cast<uint8_t *>(mgr) + 0x2f8;
	for (void *n = field<void *>(mgr, 0x2fc); n != end; n = field<void *>(n, 4)) {
		void *c = field<void *>(n, 8);
		if (c == b.client || field<int>(c, kClientState) != 3)
			continue;
		void *p = sb_de<void *(__cdecl *)(void *)>(kGetClientUserData)(c);
		if (!p || field<int>(p, kPlayerState) != kAlive)
			continue;
		Vec q = object_pos(p);
		float d = length(q - b.pos);
		Vec eye = {0, kEyeHeight, 0};
		if (d < best_d && clear_line(nav, b.pos + eye, q + eye)) {
			best_d = d;
			best = p;
			at = q;
		}
	}
	return best;
}

void log_player(Bot &b)
{
	void *p = b.player;
	char owned[160] = "";
	for (int i = 0; i < kWeaponCount; i++) {
		void *w = field<void *>(p, kWeapons + 4 * i);
		if (w && field<uint8_t>(w, kWeaponOwned)) {
			char t[16];
			wsprintfA(t, " %d:%d", i, field<int>(w, kWeaponId));
			strcat_s(owned, t);
		}
	}
	sb_log("bots: '%s' at (%.0f %.0f %.0f), half size %.1f %.1f %.1f, health %.0f, move tolerance %.1f, stamp %u, weapon %d, "
	       "owned%s",
	       b.name, b.pos.x, b.pos.y, b.pos.z, b.half.x, b.half.y, b.half.z, field<float>(p, kHealth),
	       field<float>(p, kMoveTolerance), b.stamp, field<int>(p, kWeapon), owned);
}

void respawned(Bot &b)
{
	b.pos = object_pos(b.player);
	b.stamp = field<uint8_t>(b.player, kPositionStamp);
	b.vel = {};
	b.on_ground = false;
	b.alive_for = 0;
	b.next_shot = 1;
	b.spot = 0;
	b.heading = b.yaw = (uniform() * 2 - 1) * kPi;
	send_byte(b, kWeaponChange, kDefaultWeapon);
}

// Test only (SHOGOBOT_TESTSPOT=1): the first bot stays 180 units in front of the first human, facing it, put back
// there when it is far, and changes its weapon every 5 s. Returns false when there is nobody to watch it.
bool test_spot(Bot &b, float &speed)
{
	static const bool on = GetEnvironmentVariableW(L"SHOGOBOT_TESTSPOT", nullptr, 0) != 0;
	if (!on || &b != &g_bots[0])
		return false;
	void *mgr = sb_server_mgr(), *human = nullptr;
	void *end = static_cast<uint8_t *>(mgr) + 0x2f8;
	for (void *n = field<void *>(mgr, 0x2fc); n != end && !human; n = field<void *>(n, 4)) {
		void *c = field<void *>(n, 8);
		if (field<void *>(c, kConnection) && field<int>(c, kClientState) == 3)
			human = sb_de<void *(__cdecl *)(void *)>(kGetClientUserData)(c);
	}
	if (!human || field<int>(human, kPlayerState) != kAlive)
		return false;
	float q[4];
	sb_de<void(__cdecl *)(void *, float *)>(kGetObjectRotation)(field<void *>(human, kObjHandle), q);
	float yaw = 2 * atan2f(q[1], q[3]);
	Vec at = object_pos(human) + Vec{sinf(yaw) * 180, 2, cosf(yaw) * 180};
	Vec d = at - b.pos;
	if (length(d) > 400) {
		sb_de<void(__cdecl *)(void *, Vec *)>(kTeleportObject)(field<void *>(b.player, kObjHandle), &at);
		b.pos = object_pos(b.player);
		b.vel = {};
		sb_log("bots: '%s' put at (%.0f %.0f %.0f)", b.name, b.pos.x, b.pos.y, b.pos.z);
	}
	b.heading = atan2f(d.x, d.z);
	b.yaw = yaw + kPi;
	b.yaw = remainderf(b.yaw, 2 * kPi);
	if (hypotf(d.x, d.z) < 30)
		speed = 0;
	if (b.alive_for > 5 * (b.spot + 1)) {
		int to = b.spot++ % 2 ? kDefaultWeapon : 9;
		send_byte(b, kWeaponChange, static_cast<uint8_t>(to));
		sb_log("bots: '%s' selects weapon %d, has %d", b.name, to, field<int>(b.player, kWeapon));
	}
	return true;
}

// M2 puppet: walk circles, shoot at whoever is in sight.
void step(Bot &b, const SbNav &nav)
{
	Vec half = object_dims(b.player);
	if (half.x < 10) // a new object has no size before its first update
		return;
	b.half = half;
	if (b.stamp != field<uint8_t>(b.player, kPositionStamp)) { // the game moved the player
		b.stamp = field<uint8_t>(b.player, kPositionStamp);
		b.pos = object_pos(b.player);
		b.vel = {};
	}
	if (b.alive_for < kStep / 2)
		log_player(b);
	b.alive_for += kStep;
	b.fire_held -= kStep;
	b.heading = remainderf(b.heading + 0.6f * kStep, 2 * kPi);
	b.yaw = b.heading;
	b.pitch = 0;
	Vec target;
	void *enemy = closest_enemy(b, nav, target);
	Vec eye = b.pos + Vec{0, kEyeHeight, 0};
	if (enemy) {
		Vec d = target - eye;
		b.yaw = atan2f(d.x, d.z);
		b.pitch = -atan2f(d.y, hypotf(d.x, d.z));
	}
	float speed = field<float>(b.player, kRunVelocity) * field<float>(b.player, kRunScale);
	if (test_spot(b, speed))
		enemy = nullptr;
	Vec wish = {sinf(b.heading) * speed, 0, cosf(b.heading) * speed};
	physics(b, nav, wish);
	Vec asked = b.pos;
	send_update(b);
	if (b.stamp != field<uint8_t>(b.player, kPositionStamp))
		return;
	b.pos = object_pos(b.player); // the server's collision (doors, players) has the last word
	if (length(b.pos - asked) > 1) {
		if (b.blocked++ % 100 == 0)
			sb_log("bots: '%s' asked (%.1f %.1f %.1f), got (%.1f %.1f %.1f), %u times", b.name, asked.x, asked.y,
			       asked.z, b.pos.x, b.pos.y, b.pos.z, b.blocked);
		b.heading = remainderf(b.heading + 0.3f, 2 * kPi);
	}
	void *w = current_weapon(b.player);
	static const bool no_fight = GetEnvironmentVariableW(L"SHOGOBOT_NOFIGHT", nullptr, 0) != 0; // test only
	if (enemy && w && !no_fight && b.alive_for > b.next_shot) {
		b.next_shot = b.alive_for + 0.5f;
		eye = b.pos + Vec{0, kEyeHeight, 0};
		Vec dir = target - eye;
		send_fire(b, eye, dir * (1 / length(dir)), static_cast<uint8_t>(field<int>(w, kWeaponId)));
	}
}

void update_bot(Bot &b, float dt, const SbNav *nav)
{
	int state = field<int>(b.client, kClientState);
	if (state != b.client_state) {
		sb_log("bots: '%s' client state %d", b.name, state);
		b.client_state = state;
		if (state != 3)
			b.player = nullptr;
	}
	if (state == 2 && field<int>(b.client, kEnterAck) != 3)
		field<int>(b.client, kEnterAck) = 3; // the message a real client sends once it has loaded the world
	if (state != 3 || !b.entered)
		return;
	if (!b.player) {
		field<uint32_t>(b.client, kFlags) &= ~kLocal;
		b.player = sb_de<void *(__cdecl *)(void *)>(kGetClientUserData)(b.client);
		if (!b.player)
			return;
		b.player_state = -1;
		send_init(b);
	}
	int ps = field<int>(b.player, kPlayerState);
	if (ps != b.player_state) {
		sb_log("bots: '%s' player state %d, frags %d, shots %u", b.name, ps, field<int>(b.player, kFrags), b.shots);
		b.player_state = ps;
		b.dead_for = 0;
		if (ps == kAlive)
			respawned(b);
	}
	if (field<int>(b.player, kFrags) != b.frags) {
		b.frags = field<int>(b.player, kFrags);
		sb_log("bots: '%s' has %d frags", b.name, b.frags);
	}
	if (ps == kDead) {
		// The dead body keeps the last velocity a client sent, and it would hurt the player at the respawn.
		if (b.dead_for == 0 || length(b.vel) > 0) {
			b.vel = {};
			b.pos = object_pos(b.player);
			b.stamp = field<uint8_t>(b.player, kPositionStamp);
			send_update(b);
		}
		b.dead_for += dt;
		if (b.dead_for > 2) {
			b.dead_for = 0;
			sb_msg_deliver(b.client, kRespawn, {});
		}
		return;
	}
	if (ps != kAlive || !nav)
		return;
	b.accumulator = fminf(b.accumulator + dt, 4 * kStep);
	while (b.accumulator >= kStep && field<int>(b.player, kPlayerState) == kAlive) {
		b.accumulator -= kStep;
		step(b, *nav);
	}
}

bool add_bot()
{
	static const char *const kNames[] = {"Akane", "Daiki", "Emi", "Goro", "Hiro", "Jun", "Kenji", "Mika",
	                                     "Naoki", "Reiko", "Saburo", "Taro", "Umeko", "Yoshi", "Yuki", "Zen"};
	void *mgr = sb_server_mgr();
	size_t slot = g_bots.size();
	if (slot >= std::size(kNames))
		return false;
	reinterpret_cast<CreateClientFn>(reinterpret_cast<uint8_t *>(g_server) + kCreateClient)(mgr, nullptr, 0);
	Bot b;
	void *end = static_cast<uint8_t *>(mgr) + 0x2f8;
	for (void *n = field<void *>(mgr, 0x2fc); n != end; n = field<void *>(n, 4)) {
		void *c = field<void *>(n, 8);
		if (!field<void *>(c, kConnection) && !(field<uint32_t>(c, kFlags) & kGotHello))
			b.client = c;
	}
	if (!b.client) {
		sb_log("bots: the engine created no client");
		return false;
	}
	field<uint32_t>(b.client, kFlags) |= kGotHello | kLocal;
	strcpy_s(b.name, kNames[slot]);
	b.color = static_cast<uint8_t>(1 + slot % 8);
	g_bots.push_back(b);
	sb_log("bots: '%s' added as client %p, %u clients", b.name, b.client, field<uint32_t>(mgr, 0x2f4));
	return true;
}

void remove_bots()
{
	void *mgr = sb_server_mgr();
	for (Bot &b : g_bots)
		reinterpret_cast<RemoveClientFn>(reinterpret_cast<uint8_t *>(g_server) + kRemoveClient)(mgr, b.client);
	if (!g_bots.empty())
		sb_log("bots: %zu removed, %u clients", g_bots.size(), field<uint32_t>(mgr, 0x2f4));
	g_bots.clear();
}

// The engine keeps a connected client's command state; for a bot we answer from what it does (animation).
using IsCommandOnFn = int(__cdecl *)(void *client, int command);
IsCommandOnFn g_is_command_on;

int __cdecl sb_is_command_on(void *client, int command)
{
	for (const Bot &b : g_bots)
		if (b.client == client) {
			float f = b.vel.x * sinf(b.yaw) + b.vel.z * cosf(b.yaw), r = b.vel.x * cosf(b.yaw) - b.vel.z * sinf(b.yaw);
			switch (command) {
			case kCommandForward: return f > 100;
			case kCommandBackward: return f < -100;
			case kCommandStrafeRight: return r > 100;
			case kCommandStrafeLeft: return r < -100;
			case kCommandFire: return b.fire_held > 0;
			}
			return 0;
		}
	return g_is_command_on(client, command);
}
} // namespace

void sb_bots_attach(HMODULE server_dll)
{
	char hex[65];
	if (!sb_sha256_module(server_dll, hex) ||
	    strcmp(hex, "e329a70272be94afea8771789be41f56a3295a785452e8f4611954f65353179f"))
		return;
	g_server = server_dll;
}

void sb_bots_world_started(const char *world)
{
	if (!g_server)
		return;
	bool ok = sb_world_on_foot(world);
	char n[16];
	g_wanted = ok && GetEnvironmentVariableA("SHOGOBOT_BOTS", n, sizeof n) ? atoi(n) : 0;
	g_remove = !ok;
	g_world_at = GetTickCount();
	for (Bot &b : g_bots) { // they re-enter like any client
		b.player = nullptr;
		b.entered = false;
		b.client_state = -1;
		field<uint32_t>(b.client, kFlags) |= kLocal;
	}
	sb_nav_world_started(ok ? world : nullptr);
	auto &slot = *reinterpret_cast<IsCommandOnFn *>(static_cast<uint8_t *>(sb_server_de()) + kIsCommandOn);
	if (slot != sb_is_command_on) {
		g_is_command_on = slot;
		slot = sb_is_command_on;
	}
}

void sb_bots_entered(void *client)
{
	for (Bot &b : g_bots)
		if (b.client == client) {
			b.entered = true;
			b.player = nullptr;
		}
}

void sb_bots_update(float dt)
{
	if (!g_server || !sb_server_mgr())
		return;
	if (g_remove) {
		g_remove = false;
		remove_bots();
	}
	if (static_cast<int>(g_bots.size()) < g_wanted && GetTickCount() - g_world_at > 2000 && !add_bot())
		g_wanted = 0;
	auto nav = sb_nav();
	for (Bot &b : g_bots)
		update_bot(b, dt, nav.get());
}
