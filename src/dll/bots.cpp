// Bots as engine clients without a connection (Documentation/engine/clients.md): the engine's own
// CreateClient(server, NULL, 0), then the messages a real client sends, read by the game's own handlers
// (interface.md). Everything else is the engine's and the game's. Server thread only (shell Update).
#include "dll/nav.h"
#include "dll/shogobot.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <unordered_set>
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
constexpr float kBreath = 12; // seconds in liquid before a bot heads out
constexpr int kObjHandle = 0x8, kWeapon = 0x130, kWeapons = 0x13c, kHealth = 0x1dc, kRunVelocity = 0xac, kRunScale = 0x370, kMoveTolerance = 0x3c0,
              kPositionStamp = 0x404, kPlayerState = 0x418, kFrags = 0x52c;
constexpr int kWeaponId = 0x90, kWeaponOwned = 0x6c, kWeaponCount = 0x17;
constexpr int kAlive = 1, kDead = 2;
// ServerDE
constexpr int kGetClientUserData = 0xf0, kIsCommandOn = 0x144, kGetObjectPos = 0x1d0, kTeleportObject = 0x1e0, kGetObjectRotation = 0x1e8;
constexpr int kGetNextObject = 0x1b8, kGetObjectName = 0x1c0, kGetObjectFlags = 0x1f8, kGetContainerCode = 0x26c, kGetObjectContainers = 0x270;
constexpr int kLastLiquidCode = 6, kLadderCode = 14;
constexpr int kVtGetGlobalForce = 0x88, kVtGetObjectDims = 0xf4;
constexpr int kDefaultWeapon = 13; // what a real client selects after each spawn
// Client messages (interface.md)
constexpr uint8_t kPlayerUpdate = 0x64, kRunLock = 0x71, kRespawn = 0x73, kMultiplayerInit = 0x74, kWeaponChange = 0x82,
                  kWeaponFire = 0x85;
constexpr int kCommandForward = 0, kCommandBackward = 1, kCommandJump = 6, kCommandFire = 8, kCommandStrafeLeft = 13, kCommandStrafeRight = 14;

constexpr float kPi = 3.14159265f;
constexpr float kStep = 1 / 30.0f; // one movement step and message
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
Vec vec(DVector v) { return {v.x, v.y, v.z}; }

struct Bot {
	char name[32];
	uint8_t color;
	void *client = nullptr;
	void *player = nullptr; // the game's player object, valid while the client is in the world
	int client_state = -1, player_state = -1;
	int frags = 0;
	Vec pos, vel, half;
	int lift = -1; // the lift it stands on
	float yaw = 0, pitch = 0;
	bool entered = false; // OnClientEnterWorld has run in the current world; before that the player may be a freed one
	bool on_ground = false;
	uint8_t stamp = 0;
	float accumulator = 0, dead_for = 0, alive_for = 0, next_shot = 0, fire_held = 0, heading = 0;
	unsigned shots = 0;
	// Roaming
	std::vector<uint32_t> path; // node indices; `next` is steered at, 0 = no route
	size_t next = 0;
	float best_dist = 0, progress_timer = 0, stuck_time = 0, idle_time = 0, edge_time = 0;
	bool climbing = false, rode = false;
	int errand = -1; // the door whose switch is the goal
	std::unordered_set<uint32_t> failed; // links that did not work for this bot
	double failed_until = 0;
	std::vector<uint32_t> recent;        // last nodes reached
	unsigned goals = 0, replans = 0, stucks = 0, rides = 0, climbs = 0;
	float report = 0, wedged = 0;
	float under = 0;         // time in liquid; a player drowns after 35 s
	bool surfacing = false;  // on the way out of it
	int spot = 0; // test spot steps done this life
};

HMODULE g_server;
std::vector<Bot> g_bots;
double g_time; // seconds of updates
std::shared_ptr<const SbNav> g_nav;
shogo::Solids g_solids;             // the live world: lifts where they are, broken brushes gone
std::vector<void *> g_lift_objects;  // engine objects of g_nav->lifts
double g_solids_checked;
std::unordered_set<uint32_t> g_blocked; // edges into damage, through props and through closed doors
std::vector<bool> g_door_closed;        // g_nav->doors with a switch that are closed now
struct Prop {
	Vec at;        // in the world file
	void *object;
};
std::vector<Prop> g_props;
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

Vec dims_of(void *object)
{
	Vec v;
	void *de = sb_server_de();
	auto fn = reinterpret_cast<void(__fastcall *)(void *, void *, void *, Vec *)>((*static_cast<void ***>(de))[kVtGetObjectDims / 4]);
	fn(de, nullptr, object, &v);
	return v;
}

Vec object_dims(void *player)
{
	return dims_of(field<void *>(player, kObjHandle));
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

std::unordered_set<uint32_t> g_prop_edges;
std::unordered_map<uint32_t, int> g_wedges; // times a body got wedged at a node; twice closes it
std::unordered_map<uint32_t, int> g_bad_jumps; // failures by any bot in this world; twice is enough
bool g_props_known;

bool sweep(Vec from, Vec to, Vec half, CollisionHit &hit)
{
	return g_solids.sweep(dv(from), dv(to), dv(half), hit);
}

// Finds the movers' objects, and once a second which breakable brushes are left.
void update_solids()
{
	const SbNav &nav = *g_nav;
	if (g_time >= g_solids_checked) {
		g_solids_checked = g_time + 1;
		g_lift_objects.assign(nav.lifts.size(), nullptr);
		g_solids.broken.assign(nav.breakables.size(), true);
		auto next = sb_de<void *(__cdecl *)(void *)>(kGetNextObject);
		auto get_name = sb_de<const char *(__cdecl *)(void *)>(kGetObjectName);
		for (Prop &p : g_props)
			p.object = nullptr;
		g_door_closed.assign(nav.doors.size(), false);
		for (void *o = next(nullptr); o; o = next(o)) {
			Vec at;
			sb_de<void(__cdecl *)(void *, Vec *)>(kGetObjectPos)(o, &at);
			for (Prop &p : g_props)
				if (fabsf(p.at.x - at.x) < 1 && fabsf(p.at.z - at.z) < 1 && fabsf(p.at.y - at.y) < 100)
					p.object = o;
			const char *name = get_name(o);
			if (!name || !*name)
				continue;
			for (size_t i = 0; i < nav.lifts.size(); ++i)
				if (nav.lifts[i].name == name)
					g_lift_objects[i] = o;
			for (size_t i = 0; i < nav.breakables.size(); ++i)
				if (nav.breakables[i].name == name)
					g_solids.broken[i] = false;
			for (size_t i = 0; i < nav.doors.size(); ++i)
				if (!nav.doors[i].locked.empty() && nav.doors[i].name == name)
					g_door_closed[i] = length(at - vec(nav.doors[i].center)) < 4;
		}
		std::vector<shogo::Box> boxes;
		for (Prop &p : g_props)
			if (p.object) {
				Vec at, d = dims_of(p.object);
				sb_de<void(__cdecl *)(void *, Vec *)>(kGetObjectPos)(p.object, &at);
				if (fmaxf(d.x, d.z) > 1.5f) // a new object reads 1
					boxes.push_back({dv(at - d), dv(at + d)});
				static const bool dump = GetEnvironmentVariableW(L"SHOGOBOT_DUMP", nullptr, 0) != 0;
				if (dump && g_solids.props.empty())
					sb_log("prop at (%.0f %.0f %.0f) half %.1f %.1f %.1f flags %08x", at.x, at.y, at.z, d.x, d.y, d.z,
					       sb_de<uint32_t(__cdecl *)(void *)>(kGetObjectFlags)(p.object));
			}
		if (!g_props_known || boxes.size() != g_solids.props.size()) {
			g_props_known = true;
			g_prop_edges = shogo::edges_through(nav, boxes);
			sb_log("nav: %zu solid props, %zu links through them", boxes.size(), g_prop_edges.size());
		}
		g_solids.props = std::move(boxes);
		g_blocked = nav.harmful;
		g_blocked.insert(g_prop_edges.begin(), g_prop_edges.end());
		for (size_t i = 0; i < nav.doors.size(); ++i)
			if (g_door_closed[i])
				g_blocked.insert(nav.doors[i].locked.begin(), nav.doors[i].locked.end());
	}
	g_solids.lifts.resize(nav.lifts.size());
	for (size_t i = 0; i < nav.lifts.size(); ++i) {
		g_solids.lifts[i] = nav.lifts[i].home;
		if (g_lift_objects[i]) {
			Vec p;
			sb_de<void(__cdecl *)(void *, Vec *)>(kGetObjectPos)(g_lift_objects[i], &p);
			g_solids.lifts[i] = dv(p - vec(nav.lifts[i].center));
		}
	}
}

shogo::Medium medium(const Bot &b)
{
	void *list[8];
	uint32_t flags[8];
	uint32_t n = sb_de<uint32_t(__cdecl *)(void *, void **, uint32_t *, uint32_t)>(kGetObjectContainers)(
	    field<void *>(b.player, kObjHandle), list, flags, 8);
	auto result = shogo::Medium::Air;
	for (uint32_t i = 0; i < n && i < 8; ++i) {
		uint16_t code = 0;
		if (!sb_de<int(__cdecl *)(void *, uint16_t *)>(kGetContainerCode)(list[i], &code))
			continue;
		if (code == kLadderCode)
			return shogo::Medium::Ladder;
		if (code >= 1 && code <= kLastLiquidCode)
			result = shogo::Medium::Liquid;
	}
	return result;
}

bool clear_line(Vec from, Vec to)
{
	CollisionHit hit;
	return !sweep(from, to, {1, 1, 1}, hit);
}

// --- the bot ------------------------------------------------------------------------------------------------

// The closest other living player in sight (bots and humans).
void *closest_enemy(const Bot &b, Vec &at)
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
		if (d < best_d && clear_line(b.pos + eye, q + eye)) {
			best_d = d;
			best = p;
			at = q;
		}
	}
	return best;
}

// Test only (SHOGOBOT_DUMP=1): where the running game has the world's movers.
void dump_movers(const SbNav &nav)
{
	static const bool on = GetEnvironmentVariableW(L"SHOGOBOT_DUMP", nullptr, 0) != 0;
	if (!on)
		return;
	void *de = sb_server_de();
	auto dims = reinterpret_cast<void(__fastcall *)(void *, void *, void *, Vec *)>((*static_cast<void ***>(de))[kVtGetObjectDims / 4]);
	for (void *o = sb_de<void *(__cdecl *)(void *)>(kGetNextObject)(nullptr); o; o = sb_de<void *(__cdecl *)(void *)>(kGetNextObject)(o)) {
		const char *name = sb_de<const char *(__cdecl *)(void *)>(kGetObjectName)(o);
		for (auto &m : nav.world.models)
			if (name && m.model.name == name) {
				Vec p, d;
				uint16_t code = 0;
				sb_de<void(__cdecl *)(void *, Vec *)>(kGetObjectPos)(o, &p);
				dims(de, nullptr, o, &d);
				int has = sb_de<int(__cdecl *)(void *, uint16_t *)>(kGetContainerCode)(o, &code);
				sb_log("mover '%s' at (%.1f %.1f %.1f) half %.1f %.1f %.1f flags %08x code %d/%u; file centre (%.1f %.1f %.1f)", name, p.x, p.y, p.z,
				       d.x, d.y, d.z, sb_de<uint32_t(__cdecl *)(void *)>(kGetObjectFlags)(o), has, code, m.center.x, m.center.y, m.center.z);
			}
	}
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
	b.next = 0;
	b.path.clear();
	b.recent.clear();
	b.lift = -1;
	b.stuck_time = b.idle_time = 0;
	b.next_shot = 1;
	b.spot = 0;
	b.heading = b.yaw = (uniform() * 2 - 1) * kPi;
	send_byte(b, kWeaponChange, kDefaultWeapon);
}

// Test only (SHOGOBOT_TESTSPOT=1): the first bot stays 180 units in front of the first human, facing it, put back
// there when it is far, and changes its weapon every 5 s. Returns false when there is nobody to watch it.
bool test_spot(Bot &b, Vec &wish)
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
	b.next = 0;
	float flat = hypotf(d.x, d.z);
	wish = flat < 30 ? Vec{} : Vec{d.x / flat, 0, d.z / flat};
	b.yaw = yaw + kPi;
	b.yaw = remainderf(b.yaw, 2 * kPi);
	if (b.alive_for > 5 * (b.spot + 1)) {
		int to = b.spot++ % 2 ? kDefaultWeapon : 9;
		send_byte(b, kWeaponChange, static_cast<uint8_t>(to));
		sb_log("bots: '%s' selects weapon %d, has %d", b.name, to, field<int>(b.player, kWeapon));
	}
	return true;
}

using OpenBlood2::NavigationLink;

float flat_distance(Vec a, Vec b) { return hypotf(a.x - b.x, a.z - b.z); }
Vec towards(Vec from, Vec to, float full = 30)
{
	Vec d = {to.x - from.x, 0, to.z - from.z};
	float l = length(d);
	return l < 2 ? Vec{} : d * (fmaxf(.35f, fminf(1, l / full)) / l); // less would not beat the ground's friction
}

// Calls fn(player, position) for every other living player.
template <class Fn> void for_players(const Bot &b, Fn fn)
{
	void *mgr = sb_server_mgr();
	void *end = static_cast<uint8_t *>(mgr) + 0x2f8;
	for (void *n = field<void *>(mgr, 0x2fc); n != end; n = field<void *>(n, 4)) {
		void *c = field<void *>(n, 8);
		if (c == b.client || field<int>(c, kClientState) != 3)
			continue;
		void *p = sb_de<void *(__cdecl *)(void *)>(kGetClientUserData)(c);
		if (p && field<int>(p, kPlayerState) == kAlive)
			fn(p, object_pos(p));
	}
}

uint32_t start_node(const Bot &b)
{
	std::vector<uint32_t> close;
	const auto &nodes = g_nav->graph.nodes();
	g_nav->graph.near(dv(b.pos), close);
	const size_t tried = b.recent.size() > 2 && b.stuck_time > 3 ? 1 : 0; // when stuck, not the same one again
	for (size_t i = close.size() > tried ? tried : 0; i < close.size(); ++i) {
		CollisionHit hit;
		Vec q = vec(nodes[close[i]].position), up = {0, 10, 0};
		if (!sweep(b.pos + up, q + up, b.half, hit))
			return close[i];
	}
	// Off the graph's cells: the closest node in sight within 600 units.
	uint32_t best = UINT32_MAX;
	float best_d = 600;
	for (uint32_t n = 0; n < nodes.size(); ++n) {
		Vec q = vec(nodes[n].position);
		float d = length(q - b.pos);
		CollisionHit hit;
		if (d < best_d && !sweep(b.pos, q, b.half, hit)) {
			best_d = d;
			best = n;
		}
	}
	return best != UINT32_MAX ? best : close.empty() ? UINT32_MAX : close[0];
}

// A route to a random node at least 300 units away. `next` then starts at the start node itself when the
// bot is not on it.
bool plan(Bot &b)
{
	b.path.clear();
	b.next = 0;
	if (b.failed_until < g_time)
		b.failed.clear();
	uint32_t from = start_node(b);
	if (from == UINT32_MAX)
		return false;
	std::unordered_set<uint32_t> blocked = g_blocked;
	blocked.insert(b.failed.begin(), b.failed.end());
	for (auto &[edge, n] : g_bad_jumps)
		if (n > 1)
			blocked.insert(edge);
	const auto &nodes = g_nav->graph.nodes();
	if (std::any_of(g_wedges.begin(), g_wedges.end(), [](auto &w) { return w.second > 1; }))
		for (uint32_t i = 0; i < g_nav->graph.edges().size(); ++i)
			if (auto w = g_wedges.find(g_nav->graph.edges()[i].to); w != g_wedges.end() && w->second > 1)
				blocked.insert(i);
	auto ready = [&] {
		b.next = 1;
		b.best_dist = 1e9f;
		b.progress_timer = b.edge_time = 0;
		b.climbing = b.rode = false;
		return true;
	};
	b.errand = -1;
	if (b.surfacing) {
		uint32_t dry = shogo::nearest_dry(*g_nav, from, blocked);
		if (dry != UINT32_MAX && g_nav->graph.route(from, dry, b.path, &blocked) && b.path.size() > 1) {
			Vec at = vec(nodes[dry].position);
			sb_log("bots: '%s' at (%.0f %.0f %.0f) needs air after %.0f s, %zu links to (%.0f %.0f %.0f)", b.name, b.pos.x, b.pos.y,
			       b.pos.z, b.under, b.path.size(), at.x, at.y, at.z);
			return ready();
		}
	}
	for (size_t i = 0; i < g_door_closed.size(); ++i) // now and then, open a door that has a switch
		if (g_door_closed[i] && g_nav->doors[i].switch_node != UINT32_MAX && uniform() < .2f &&
		    g_nav->graph.route(from, g_nav->doors[i].switch_node, b.path, &blocked) && b.path.size() > 1) {
			b.errand = static_cast<int>(i);
			return ready();
		}
	for (int attempt = 0; attempt < 24; ++attempt) {
		uint32_t to = static_cast<uint32_t>(uniform() * nodes.size());
		if (to >= nodes.size() || to == from || nodes[to].component != nodes[from].component ||
		    (attempt < 16 && flat_distance(vec(nodes[to].position), b.pos) < 300))
			continue;
		if (g_nav->graph.route(from, to, b.path, &blocked) && b.path.size() > 1)
			return ready();
	}
	b.path.clear();
	return false;
}

const OpenBlood2::NavigationEdge *current_edge(const Bot &b)
{
	return b.next && b.next < b.path.size() ? g_nav->graph.edge(b.path[b.next - 1], b.path[b.next]) : nullptr;
}

// Gives up on the link being followed.
void fail_link(Bot &b, const char *why)
{
	auto *e = current_edge(b);
	b.replans++;
	if (e) {
		Vec p = vec(g_nav->graph.nodes()[b.path[b.next - 1]].position), q = vec(g_nav->graph.nodes()[b.path[b.next]].position);
		static const char *const kinds[] = {"walk", "drop", "jump", "lift", "ladder"};
		sb_log("bots: '%s' gives up a %s link (%.0f %.0f %.0f) -> (%.0f %.0f %.0f) at (%.0f %.0f %.0f): %s", b.name,
		       kinds[static_cast<int>(e->kind)], p.x, p.y, p.z, q.x, q.y, q.z, b.pos.x, b.pos.y, b.pos.z, why);
		b.failed.insert(static_cast<uint32_t>(e - g_nav->graph.edges().data()));
		b.failed_until = g_time + 60;
		if (e->kind == NavigationLink::Jump || e->kind == NavigationLink::Drop)
			g_bad_jumps[static_cast<uint32_t>(e - g_nav->graph.edges().data())]++;
	}
	b.next = 0;
}

struct Control {
	Vec wish;
	bool jump = false;
	bool careful = true;
};

// A lift link: stand clear until the lift is there (after calling it if it rests elsewhere), walk onto it,
// ride, walk off.
Control ride(Bot &b, const shogo::LiftRide &r, Vec from_node, Vec to_node)
{
	Control c;
	c.careful = false;
	const Vec at = vec(g_solids.lifts[r.lift]);
	const bool here = length(at - vec(r.from)) < 4, there = length(at - vec(r.to)) < 4;
	const Vec stand = vec(r.board) - vec(r.from) + at;
	const bool on = b.lift == static_cast<int>(r.lift) && fabsf(b.pos.y - stand.y) < 30;
	// Two riders squeeze each other and stop the lift: one at a time.
	const auto &l = g_nav->lifts[r.lift];
	const bool small = (l.max.x - l.min.x) * (l.max.z - l.min.z) < 60000;
	Vec other;
	bool taken = false;
	for_players(b, [&](void *, Vec q) {
		if (q.x > l.min.x - 10 && q.x < l.max.x + 10 && q.z > l.min.z - 10 && q.z < l.max.z + 10 && fabsf(q.y - stand.y) < 60) {
			taken = true;
			other = q;
		}
	});
	if (on) {
		b.rode = b.rode || there;
		if (there)
			c.wish = towards(b.pos, to_node);
		else if (taken && flat_distance(other, b.pos) < 60)
			c.wish = towards(other, b.pos);
		else {
			// Its trigger only notices a moving body: keep shuffling while it waits.
			Vec to = stand;
			if (here && b.edge_time > 2)
				to.x += fmodf(b.edge_time, 1) < .5f ? 12.0f : -12.0f;
			c.wish = towards(b.pos, to);
		}
	} else if (b.rode || (fabsf(b.pos.y - to_node.y) < 30 && fabsf(r.board.y - r.leave.y) > 60)) {
		c.wish = towards(b.pos, to_node);
	} else if (taken && small) {
		c.wish = towards(b.pos, from_node);
	} else if (here) {
		c.wish = towards(b.pos, stand);
	} else if (r.call) {
		Vec to = vec(r.call_at);
		if (flat_distance(b.pos, to) < 20)
			to.x += fmodf(b.edge_time, 1) < .5f ? 15.0f : -15.0f;
		c.wish = towards(b.pos, to);
	} else {
		c.wish = towards(b.pos, from_node);
	}
	return c;
}

// A ladder link: into the volume, along it, and off at the other node's height.
Control climb(Bot &b, const shogo::LadderVolume &l, shogo::Medium in, Vec from_node, Vec to_node)
{
	Control c;
	c.careful = false;
	const bool up = to_node.y > (l.min.y + l.max.y) / 2;
	// One at a time: climbers cannot pass each other.
	bool above = false, below = false;
	for_players(b, [&](void *, Vec q) {
		if (flat_distance(q, vec(l.entry)) < 2 * b.half.x && q.y > l.min.y && q.y < l.max.y + b.half.y)
			(q.y > b.pos.y ? above : below) = true;
	});
	if (in != shogo::Medium::Ladder && !b.climbing && (above || below)) {
		c.wish = towards(b.pos, from_node);
		return c;
	}
	if (in == shogo::Medium::Ladder && !up && below && b.edge_time > 3) {
		fail_link(b, "someone is coming up"); // and climb back out
		c.wish.y = .9f;
		return c;
	}
	// Under the opening beside the ladder, when a straight shaft leads there; it touches the volume.
	const Vec middle = vec(l.entry);
	if (in == shogo::Medium::Ladder) {
		b.climbing = true;
		if (up && b.pos.y < to_node.y + 4) {
			c.wish = towards(b.pos, middle) * .4f + Vec{0, .9f, 0};
		} else if (!up && b.pos.y > to_node.y + 6) {
			c.wish = towards(b.pos, middle) * .3f + Vec{0, -.6f, 0};
		} else {
			c.wish = towards(b.pos, to_node) * .8f;
		}
	} else if (b.climbing && up && b.pos.y < to_node.y - 30) {
		b.climbing = false; // slipped off
		c.wish = towards(b.pos, middle);
	} else if (b.climbing) {
		c.wish = towards(b.pos, to_node); // out at the end, or thrown off over the top
	} else {
		c.wish = towards(b.pos, middle);
	}
	return c;
}

// Keep right of players ahead (both do, so they pass); beside one for long, back off at an angle.
Vec give_way(const Bot &b, Vec d)
{
	float best = 110;
	Vec o;
	for_players(b, [&](void *, Vec at) {
		Vec q = at - b.pos;
		float l = hypotf(q.x, q.z);
		if (l < best && l > 0.01f && fabsf(q.y) < 90) {
			best = l;
			o = q * (1 / l);
		}
	});
	if (best >= 110)
		return d;
	Vec right = {d.z, 0, -d.x};
	float ahead = o.x * d.x + o.z * d.z;
	if (b.stuck_time > 2 && best < 70)
		d = {-o.x * .7f + right.x * .7f, 0, -o.z * .7f + right.z * .7f};
	else if (ahead > .3f)
		d = {d.x + right.x * ahead, 0, d.z + right.z * ahead};
	float l = hypotf(d.x, d.z);
	return l > 0.01f ? Vec{d.x / l, 0, d.z / l} : Vec{};
}

// Nowhere to go: a spawn shut in by breakable brushes. Shoot the closest one out (done by step) and go there.
Control no_route(Bot &b)
{
	b.idle_time += kStep;
	if (b.idle_time > 5 && fmodf(b.idle_time, 10) < kStep) {
		sb_log("bots: '%s' IDLE %.0f s at (%.0f %.0f %.0f): no route", b.name, b.idle_time, b.pos.x, b.pos.y, b.pos.z);
		b.failed.clear();
		g_bad_jumps.clear();
	}
	Control c;
	if (fmodf(b.idle_time, 4) > 2) {
		b.heading = remainderf(b.heading + 1.5f * kStep, 2 * kPi);
		c.wish = {sinf(b.heading), 0, cosf(b.heading)};
	}
	return c;
}

Control roam(Bot &b, shogo::Medium in)
{
	const auto &nodes = g_nav->graph.nodes();
	for (;;) {
		if (b.next && b.next >= b.path.size()) {
			if (b.errand >= 0) {
				const auto &d = g_nav->doors[b.errand];
				Vec at = vec(d.switch_box.min) * .5f + vec(d.switch_box.max) * .5f;
				b.edge_time += kStep;
				if (b.edge_time < 1.5f) {
					Control c;
					c.wish = towards(b.pos, at);
					return c;
				}
				sb_log("bots: '%s' touched the switch of door '%s' at (%.0f %.0f %.0f)", b.name, d.name.c_str(), b.pos.x, b.pos.y, b.pos.z);
				b.errand = -1;
				g_solids_checked = 0;
			}
			b.goals++;
			b.next = 0;
		}
		if (!b.next) {
			if (b.lift < 0 && !b.on_ground && in == shogo::Medium::Air)
				return {}; // land first
			if (!plan(b))
				return no_route(b);
			b.idle_time = 0;
		}
		auto *e = current_edge(b);
		Vec p = vec(nodes[b.path[b.next]].position);
		bool special = e && (e->kind == NavigationLink::Lift || e->kind == NavigationLink::Ladder);
		float reach = special ? 12.0f : 26.0f;
		if (flat_distance(p, b.pos) >= reach || fabsf(p.y - b.pos.y) >= b.half.y + shogo::kStepHeight ||
		    (special && !b.on_ground) || (e && e->kind == NavigationLink::Lift && b.lift >= 0))
			break;
		if (e && e->kind == NavigationLink::Lift) {
			b.rides++;
			sb_log("bots: '%s' rode a lift to (%.0f %.0f %.0f) in %.1f s", b.name, p.x, p.y, p.z, b.edge_time);
		} else if (e && e->kind == NavigationLink::Ladder) {
			b.climbs++;
			sb_log("bots: '%s' climbed a ladder to (%.0f %.0f %.0f) in %.1f s", b.name, p.x, p.y, p.z, b.edge_time);
		}
		uint32_t reached = b.path[b.next++];
		b.best_dist = 1e9f;
		b.progress_timer = b.edge_time = 0;
		b.climbing = b.rode = false;
		if (std::find(b.recent.begin(), b.recent.end(), reached) == b.recent.end()) {
			b.stuck_time = 0;
			b.recent.push_back(reached);
			if (b.recent.size() > 24)
				b.recent.erase(b.recent.begin());
		}
	}
	auto *e = current_edge(b);
	if (!e) {
		b.next = 0;
		return {};
	}
	const uint32_t from = b.path[b.next - 1], to = b.path[b.next];
	Vec p = vec(nodes[to].position), q = vec(nodes[from].position);
	b.edge_time += kStep;
	if (e->kind == NavigationLink::Lift) {
		if (b.edge_time > 25) {
			fail_link(b, "lift");
			return {};
		}
		return ride(b, g_nav->rides.at(shogo::Navigation::key(from, to)), q, p);
	}
	if (e->kind == NavigationLink::Ladder) {
		if (b.edge_time > 12) {
			fail_link(b, "ladder");
			return {};
		}
		return climb(b, g_nav->ladders[g_nav->climbs.at(shogo::Navigation::key(from, to))], in, q, p);
	}
	if (auto s = g_nav->swims.find(shogo::Navigation::key(from, to)); s != g_nav->swims.end()) {
		if (b.edge_time > 8) {
			fail_link(b, "swim");
			return {};
		}
		Control c;
		c.careful = false;
		const bool high = b.pos.y > p.y - 5;
		if (in == shogo::Medium::Liquid) { // up beside the edge; with the head out, jump
			c.wish = high ? towards(b.pos, p) : towards(b.pos, q) * .3f + Vec{0, .95f, 0};
			c.jump = !high && b.pos.y + kEyeHeight > s->second + 2;
		} else {
			c.wish = vec(shogo::air_wish({dv(b.pos), dv(b.vel)}, dv(high ? p : q)));
		}
		return c;
	}
	Control c;
	c.careful = e->kind == NavigationLink::Walk;
	const float dist = flat_distance(p, b.pos);
	// A jump starts at its own node, and again from below.
	c.jump = e->kind == NavigationLink::Jump && b.on_ground &&
	         (p.y > b.pos.y + shogo::kStepHeight || b.edge_time < 2 * kStep ||
	          (flat_distance(q, b.pos) < 30 && b.pos.y < q.y + shogo::kStepHeight));
	const bool flying = e->kind != NavigationLink::Walk && in == shogo::Medium::Air && (!b.on_ground || c.jump);
	if (in == shogo::Medium::Liquid) {
		float dy = p.y - b.pos.y;
		c.wish = towards(b.pos, p) + Vec{0, fmaxf(-1, fminf(1, dy / 20)), 0};
		c.jump = dy > 20 && b.progress_timer > .5f;
		c.careful = false;
	} else if (flying) {
		c.wish = vec(shogo::air_wish({dv(b.pos), dv(b.vel)}, dv(p)));
	} else {
		if (in == shogo::Medium::Ladder) // passing through one: no gravity there
			c.wish.y = fmaxf(-1, fminf(1, (p.y - b.pos.y) / 20));
		Vec d = towards(b.pos, p, 1);
		d = give_way(b, d);
		c.wish = c.wish + d;
	}
	// Progress: the distance must reach a new best by 10 units every 1.5 s. Doors need a moment, so first a
	// jump (it also makes their triggers notice the bot), then another way.
	b.stuck_time += kStep;
	if (dist < b.best_dist - 10) {
		b.best_dist = dist;
		b.progress_timer = 0;
	} else {
		b.progress_timer += kStep;
		if (b.progress_timer > 1.5f) {
			b.progress_timer = 0;
			if (b.edge_time < 5)
				c.jump = b.on_ground;
			else
				fail_link(b, "no progress");
		}
	}
	if (b.stuck_time > 15 && fmodf(b.stuck_time, 15) < kStep) {
		b.stucks++;
		sb_log("bots: '%s' STUCK %.0f s at (%.0f %.0f %.0f), next node (%.0f %.0f %.0f)", b.name, b.stuck_time, b.pos.x, b.pos.y,
		       b.pos.z, p.x, p.y, p.z);
	}
	return c;
}

// A whole breakable brush in reach when the bot has no route.
bool breakable_target(const Bot &b, Vec &at)
{
	float best = 300;
	for (size_t i = 0; i < g_nav->breakables.size(); ++i) {
		Vec c = vec(g_nav->breakables[i].center);
		float d = length(c - b.pos);
		if (!g_solids.broken[i] && d < best) {
			best = d;
			at = c;
		}
	}
	return best < 300;
}

void step(Bot &b)
{
	Vec half = object_dims(b.player);
	if (half.x < 10) // a new object has no size before its first update
		return;
	b.half = half;
	Vec live = object_pos(b.player);
	if (b.stamp != field<uint8_t>(b.player, kPositionStamp)) { // the game moved the player
		b.stamp = field<uint8_t>(b.player, kPositionStamp);
		b.vel = {};
	}
	b.pos = live; // a lift or another player may have moved it since the last step
	if (!b.on_ground) {
		// A fresh body can stand partly in the floor, which our sweeps would let it fall through.
		CollisionHit hit;
		if (sweep(b.pos + Vec{0, 40, 0}, b.pos, b.half, hit) && !hit.start_solid && hit.fraction > 0 &&
		    hit.normal.y >= shogo::kMinGroundNormal && hit.fraction < .97) {
			b.pos.y += 40 * static_cast<float>(1 - hit.fraction) + .1f;
			b.vel = {};
			b.on_ground = true;
		}
	}
	if (b.alive_for < kStep / 2) {
		log_player(b);
		if (&b == &g_bots[0])
			dump_movers(*g_nav);
	}
	b.alive_for += kStep;
	b.fire_held -= kStep;
	Vec target;
	void *enemy = closest_enemy(b, target);
	auto in = medium(b);
	if (auto *e = current_edge(b); e && e->kind == NavigationLink::Ladder) {
		// The volume often starts right behind the rungs: a body against them is on the ladder.
		const auto &l = g_nav->ladders[g_nav->climbs.at(shogo::Navigation::key(b.path[b.next - 1], b.path[b.next]))];
		if (shogo::touches({l.min, l.max}, dv(b.pos), {b.half.x + 1, b.half.y, b.half.z + 1}))
			in = shogo::Medium::Ladder;
	}
	b.under = in == shogo::Medium::Liquid ? b.under + kStep : 0;
	if (b.under == 0)
		b.surfacing = false;
	else if (b.under > kBreath && !b.surfacing) {
		b.surfacing = true;
		b.next = 0;
	}
	Control c;
	b.pitch = 0;
	const float before = b.yaw;
	if (test_spot(b, c.wish)) {
		enemy = nullptr;
	} else {
		b.yaw = before;
		c = roam(b, in);
		if (hypotf(c.wish.x, c.wish.z) > .1f)
			b.yaw = atan2f(c.wish.x, c.wish.z);
	}
	bool shoot_brush = !enemy && b.idle_time > 0 && breakable_target(b, target);
	Vec eye = b.pos + Vec{0, kEyeHeight, 0};
	if (enemy || shoot_brush) {
		Vec d = target - eye;
		b.yaw = atan2f(d.x, d.z);
		b.pitch = -atan2f(d.y, hypotf(d.x, d.z));
	}
	shogo::Body body{dv(b.pos), dv(b.vel), dv(b.half), b.on_ground, b.lift};
	shogo::move_body(body, g_solids, dv(c.wish), c.jump, in, c.careful, kStep, gravity());
	b.pos = vec(body.pos);
	b.vel = vec(body.vel);
	b.on_ground = body.on_ground;
	b.lift = body.lift;
	send_update(b);
	static const bool trace = GetEnvironmentVariableW(L"SHOGOBOT_MOVETRACE", nullptr, 0) != 0; // test only
	if (auto *e = trace ? current_edge(b) : nullptr; e && (e->kind == NavigationLink::Ladder || b.progress_timer > 1)) {
		Vec got = object_pos(b.player);
		sb_log("move: '%s' kind %d medium %d wish (%.2f %.2f %.2f) jump %d ground %d (%.1f %.1f %.1f) asked (%.1f %.1f %.1f) got (%.1f %.1f %.1f)",
		       b.name, static_cast<int>(e->kind), static_cast<int>(in), c.wish.x, c.wish.y, c.wish.z, c.jump, b.on_ground, live.x, live.y,
		       live.z, b.pos.x, b.pos.y, b.pos.z, got.x, got.y, got.z);
	}
	if (b.stamp != field<uint8_t>(b.player, kPositionStamp))
		return;
	// Squeezed into the world (a crowded spawn): nothing a client sends gets it out.
	b.wedged = !b.on_ground && in == shogo::Medium::Air && length(object_pos(b.player) - live) < .5f ? b.wedged + kStep : 0;
	if (b.wedged > 1.5f) {
		const auto &nodes = g_nav->graph.nodes();
		b.wedged = 0;
		if (uint32_t here = g_nav->graph.nearest(dv(b.pos)); here != UINT32_MAX)
			g_wedges[here]++;
		uint32_t n = UINT32_MAX;
		float best = 1e9f;
		for (uint32_t i = 0; i < nodes.size(); ++i) {
			float d = length(vec(nodes[i].position) - b.pos);
			auto w = g_wedges.find(i);
			if (d < best && (w == g_wedges.end() || w->second < 2)) {
				best = d;
				n = i;
			}
		}
		if (n != UINT32_MAX) {
			Vec at = vec(nodes[n].position);
			sb_log("bots: '%s' WEDGED at (%.0f %.0f %.0f), put at (%.0f %.0f %.0f)", b.name, b.pos.x, b.pos.y, b.pos.z, at.x, at.y, at.z);
			sb_de<void(__cdecl *)(void *, Vec *)>(kTeleportObject)(field<void *>(b.player, kObjHandle), &at);
			b.vel = {};
			b.next = 0;
			return;
		}
	}
	// What the server's collision stopped (doors, players) has no speed left; a speed kept would hurt.
	Vec got = object_pos(b.player);
	if (b.vel.y < 0 && got.y > b.pos.y + 1) {
		b.vel.y = 0;
		b.on_ground = true;
	}
	if (flat_distance(got, b.pos) > 2) {
		b.vel.x = (got.x - live.x) / kStep;
		b.vel.z = (got.z - live.z) / kStep;
	}
	b.report += kStep;
	if (b.report >= 10) {
		b.report = 0;
		sb_log("bots: '%s' pos (%.0f %.0f %.0f), goals %u, replans %u, stuck %u, rides %u, climbs %u", b.name, b.pos.x, b.pos.y,
		       b.pos.z, b.goals, b.replans, b.stucks, b.rides, b.climbs);
	}
	void *w = current_weapon(b.player);
	static const bool no_fight = GetEnvironmentVariableW(L"SHOGOBOT_NOFIGHT", nullptr, 0) != 0; // test only
	if (((enemy && !no_fight) || shoot_brush) && w && b.alive_for > b.next_shot) {
		b.next_shot = b.alive_for + 0.5f;
		Vec at = object_pos(b.player);
		eye = at + Vec{0, kEyeHeight, 0};
		Vec dir = target - eye;
		send_fire(b, eye, dir * (1 / length(dir)), static_cast<uint8_t>(field<int>(w, kWeaponId)));
	}
}

void update_bot(Bot &b, float dt)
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
		Vec at = object_pos(b.player);
		sb_log("bots: '%s' player state %d, frags %d, shots %u, at (%.0f %.0f %.0f) speed (%.0f %.0f %.0f)", b.name, ps,
		       field<int>(b.player, kFrags), b.shots, at.x, at.y, at.z, b.vel.x, b.vel.y, b.vel.z);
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
	if (ps != kAlive || !g_nav)
		return;
	b.accumulator = fminf(b.accumulator + dt, 4 * kStep);
	while (b.accumulator >= kStep && field<int>(b.player, kPlayerState) == kAlive) {
		b.accumulator -= kStep;
		step(b);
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
			case kCommandJump: return !b.on_ground && b.vel.y > 0;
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
	srand(GetTickCount());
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
	g_time += dt;
	if (auto nav = sb_nav(); nav != g_nav) {
		g_nav = nav;
		g_solids = {};
		g_solids.nav = nav.get();
		g_solids_checked = 0;
		g_blocked.clear();
		g_props_known = false;
		g_wedges.clear();
		g_bad_jumps.clear();
		g_props.clear();
		if (nav)
			for (auto &o : nav->world.objects)
				if ((o.class_name == "Prop" || o.class_name == "GlassProp") && o.number("Solid"))
					g_props.push_back({vec(o.pos), nullptr});
		for (Bot &b : g_bots) {
			b.next = 0;
			b.failed.clear();
		}
	}
	if (g_nav)
		update_solids();
	for (Bot &b : g_bots)
		update_bot(b, dt);
}
