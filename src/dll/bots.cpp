// Bots as engine clients without a connection (Documentation/engine/clients.md): the engine's own
// CreateClient(server, NULL, 0), then the messages a real client sends, read by the game's own handlers
// (interface.md). Everything else is the engine's and the game's. Server thread only (shell Update).
#include "dll/brain.h"
#include "dll/nav.h"
#include "dll/shogobot.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
// The server code: server.dll (ShogoSrv.exe), or its copy in Client.exe (a game hosted from the menu). Same records.
struct ServerCode {
	const char *module, *sha256;
	uint32_t create_client; // RVA, cdecl (manager, connection, is_local)
	uint32_t remove_client; // RVA, cdecl (manager, client)
};
constexpr ServerCode kServerCodes[] = {
	{"server.dll", "e329a70272be94afea8771789be41f56a3295a785452e8f4611954f65353179f", 0x1b8b3, 0x1bfc2},
	{"Client.exe", "91e04691dc604f23148ddc3c3ecd4b51d495cb0ee9a62e5ef1300a0ba11040e4", 0x434f0, 0x440a0},
};
// Engine client record (symbols.md)
constexpr int kClientState = 0x2b0, kEnterAck = 0x2b4, kFlags = 0x2b8, kConnection = 0x2c0;
constexpr uint32_t kGotHello = 0x100;
constexpr uint32_t kLocal = 2; // skips the file-list handshake; carried only until the bot is in the world
// Game player object (symbols.md)
constexpr float kBreath = 12; // seconds in liquid before a bot heads out
constexpr int kObjHandle = 0x8, kWeapon = 0x130, kWeapons = 0x13c, kMaxHealth = 0x1d8, kHealth = 0x1dc, kMaxArmor = 0x1e0, kArmor = 0x1e4, kRunVelocity = 0xac, kRunScale = 0x370, kMoveTolerance = 0x3c0,
              kPositionStamp = 0x404, kPlayerState = 0x418, kFrags = 0x52c;
constexpr int kWeaponId = 0x90, kWeaponOwned = 0x6c, kWeaponAmmo = 0x70, kWeaponClip = 0x74, kWeaponCount = 0x17;
constexpr uint32_t kVisible = 1; // object flag; a taken item has it cleared until it is back
constexpr int kAlive = 1, kDead = 2;
// ServerDE
constexpr int kGetGameConVar = 0x104, kGetVarValueFloat = 0x108;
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
constexpr float kSpawnGrace = 2;   // seconds bots leave a fresh player alone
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
	float yaw = 0, pitch = 0; // where it looks; pitch is positive downward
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
	Vec sent;                // where the server put the body for the last message
	Vec sent_vel;            // the velocity it carries the body on with until the next
	int sent_stamp = -1;
	float since_sent = 0;
	Vec ran_from;            // for the report: the farthest the body really got in a second
	float ran = 0, ran_time = 0, top_speed = 0;
	float under = 0;         // time in liquid; a player drowns after 35 s
	bool surfacing = false;  // on the way out of it
	int spot = 0; // test spot steps done this life
	// Fighting
	unsigned skill = 3;
	void *enemy = nullptr; // the player being fought or followed
	Vec enemy_pos, enemy_vel;
	bool enemy_visible = false;
	float enemy_seen = 0, enemy_lost = 0;        // seconds in sight without a break; since the last sight
	float alert = 0;                             // just hurt: looks all around
	float health = 0;
	float sense_timer = 0, noise_timer = 0, noise_yaw = 0, noise_pitch = 0;
	float strafe = 0, strafe_timer = 0, weapon_timer = 0, pursue_timer = 0;
	int want_weapon = -1;                        // slot asked for
	std::vector<double> item_back;               // per g_items: when this bot expects it there again
	int item = -1;                               // the item the route leads to
	unsigned items = 0, hits = 0;
};

HMODULE g_server;
const ServerCode *g_code;
std::vector<Bot> g_bots;
std::unordered_set<void *> g_people_in; // clients that have entered the current world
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
struct ItemKind {
	const char *cls;
	enum { Health, Armor, Weapon, Power } kind;
	int id;       // weapon slot
	float value;  // points, or how much it is wanted
	float respawn;
};
struct Item {
	const ItemKind *kind;
	Vec at;
	void *object;
	uint32_t node;
};
std::vector<Item> g_items;           // of the world file
std::vector<bool> g_harmful_nodes;
float g_lowest;                      // under every node
int g_wanted;            // bots to add to the running world
float g_join_wait;       // how long the next bot has waited for a free start point
bool g_remove;           // the running world takes no bots
DWORD g_world_at;
std::string g_world;     // the running on-foot world
float g_run_scale;       // RunSpeed its navigation is for; 0: none asked for
std::unordered_map<void *, double> g_alive_since; // per living player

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

float run_scale()
{
	void *var = sb_de<void *(__cdecl *)(const char *)>(kGetGameConVar)("RunSpeed");
	const float v = var ? sb_de<float(__cdecl *)(void *)>(kGetVarValueFloat)(var) : 1.0f; // the game creates it with 1 for the first player
	return std::clamp(v, .5f, 3.f);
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
	b.sent = object_pos(b.player);
	b.sent_vel = b.vel;
	b.sent_stamp = b.stamp;
	b.since_sent = 0;
}

// Where the body is. Between messages the server moves it on with the last velocity, as a real client's does
// itself; the next step makes that move again, so only what something else did to the body counts: a lift, a
// push, a teleport.
Vec body_pos(const Bot &b)
{
	const Vec live = object_pos(b.player);
	if (b.sent_stamp != field<uint8_t>(b.player, kPositionStamp))
		return live;
	Vec other = live - b.sent;
	if (b.lift < 0 && hypotf(other.x, other.z) <= hypotf(b.sent_vel.x, b.sent_vel.z) * (b.since_sent + kStep) + 1)
		other.x = other.z = 0;
	other.y -= b.sent_vel.y * b.since_sent;
	if (!b.on_ground && fabsf(other.y) < 6) // gravity since then
		other.y = 0;
	return b.sent + other;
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
		for (Item &i : g_items)
			i.object = nullptr;
		g_door_closed.assign(nav.doors.size(), false);
		for (void *o = next(nullptr); o; o = next(o)) {
			Vec at;
			sb_de<void(__cdecl *)(void *, Vec *)>(kGetObjectPos)(o, &at);
			for (Prop &p : g_props)
				if (fabsf(p.at.x - at.x) < 1 && fabsf(p.at.z - at.z) < 1 && fabsf(p.at.y - at.y) < 100)
					p.object = o;
			for (Item &i : g_items) // they drop to the floor
				if (fabsf(i.at.x - at.x) < 1 && fabsf(i.at.z - at.z) < 1 && fabsf(i.at.y - at.y) < 100)
					i.object = o;
			const char *name = get_name(o);
			if (!name || !*name)
				continue;
			for (size_t i = 0; i < nav.lifts.size(); ++i)
				if (nav.lifts[i].name == name)
					g_lift_objects[i] = o;
			for (size_t i = 0; i < nav.breakables.size(); ++i)
				if (nav.breakables[i].name == name && length(at - vec(nav.breakables[i].center)) < 4) // names repeat
					g_solids.broken[i] = false;
			for (size_t i = 0; i < nav.doors.size(); ++i)
				if (!nav.doors[i].locked.empty() && nav.doors[i].name == name && length(at - vec(nav.doors[i].center)) < 4)
					g_door_closed[i] = true;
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

// --- weapons and items --------------------------------------------------------------------------------------

const BotSkill &skill_of(const Bot &b) { return bot_settings().skills[b.skill - 1]; }

// The weapon object in `slot` if the player owns it.
void *owned_weapon(const Bot &b, int slot)
{
	void *w = field<void *>(b.player, kWeapons + 4 * slot);
	return w && field<uint8_t>(w, kWeaponOwned) ? w : nullptr;
}

const BotWeapon *held_weapon(const Bot &b)
{
	void *w = current_weapon(b.player);
	return w && field<int>(w, kWeaponAmmo) > 0 ? bot_weapon(field<int>(b.player, kWeapon)) : nullptr;
}

void choose_weapon(Bot &b, float distance, bool splash = true)
{
	const int held = field<int>(b.player, kWeapon);
	const BotWeapon *best = nullptr;
	float best_score = 0;
	for (int slot = 13; slot < kWeaponCount; ++slot) {
		const BotWeapon *w = bot_weapon(slot);
		void *o = w ? owned_weapon(b, slot) : nullptr;
		if (!o || field<int>(o, kWeaponAmmo) < 1 || (!splash && (w->splash || w->melee)))
			continue;
		if (w->splash && slot != held && distance < 1.6f * w->near_)
			continue; // too close by the time it is ready
		const float s = bot_weapon_score(*w, distance) * (slot == held ? 1.25f : 1); // a change costs time
		if (s > best_score) {
			best_score = s;
			best = w;
		}
	}
	if (!best || best->id == held)
		return;
	send_byte(b, kWeaponChange, best->id);
	b.next_shot = fmaxf(b.next_shot, b.alive_for + best->select);
	sb_log("bots: '%s' takes the %s at %.0f units, slot now %d", b.name, best->name, distance, field<int>(b.player, kWeapon));
}

// One shot where the bot looks. The server checks only the owner, the weapon in hand and the ammo: the pace, the
// clip's reload and the time of a weapon change are the client's business, so they are kept here.
void fire(Bot &b)
{
	const BotWeapon *w = held_weapon(b);
	if (!w || b.alive_for < b.next_shot)
		return;
	void *o = current_weapon(b.player);
	const int ammo = field<int>(o, kWeaponAmmo), clip = field<int>(o, kWeaponClip);
	const float cp = cosf(b.pitch);
	auto left_in = [&] { // what the enemy can still take; it may have left the game since it was last seen
		float v = 0;
		for_players(b, [&](void *p, Vec) { v = p == b.enemy ? field<float>(p, kHealth) + field<float>(p, kArmor) : v; });
		return v;
	};
	const float health = left_in();
	send_fire(b, object_pos(b.player) + Vec{0, kEyeHeight, 0}, {sinf(b.yaw) * cp, -sinf(b.pitch), cosf(b.yaw) * cp}, w->id);
	const int left = field<int>(o, kWeaponClip);
	b.next_shot = b.alive_for + w->refire + (left < 1 || left >= clip ? w->reload : 0); // the server refills an empty clip at once
	b.hits += left_in() < health;
	if (b.shots % 50 == 1 || w->splash)
		sb_log("bots: '%s' fires the %s at %.0f units, ammo %d -> %d, clip %d -> %d", b.name, w->name, length(b.enemy_pos - b.pos), ammo,
		       field<int>(o, kWeaponAmmo), clip, left);
}

const ItemKind *item_kind(const std::string &cls)
{
	// Respawn times: the usual ones on the on-foot maps (weapons.md).
	static const ItemKind kinds[] = {
	    {"FirstAid_10", ItemKind::Health, 0, 10, 30},  {"FirstAid_15", ItemKind::Health, 0, 15, 30},
	    {"FirstAid_25", ItemKind::Health, 0, 25, 30},  {"FirstAid_50", ItemKind::Health, 0, 50, 30},
	    {"BodyArmor_50", ItemKind::Armor, 0, 50, 20},  {"BodyArmor_100", ItemKind::Armor, 0, 100, 20},
	    {"BodyArmor_200", ItemKind::Armor, 0, 200, 20}, {"PistolsPowerup", ItemKind::Weapon, 13, 0, 30},
	    {"ShotgunPowerup", ItemKind::Weapon, 14, 0, 30}, {"AssaultRiflePowerup", ItemKind::Weapon, 15, 0, 30},
	    {"EnergyGrenadePowerup", ItemKind::Weapon, 16, 0, 30}, {"MachineGunPowerup", ItemKind::Weapon, 18, 0, 30},
	    {"TOWPowerup", ItemKind::Weapon, 19, 0, 30},   {"UltraDamage", ItemKind::Power, 0, 1.2f, 120},
	    {"UltraHealth", ItemKind::Power, 0, 1.2f, 300}, {"UltraShield", ItemKind::Power, 0, .6f, 300},
	};
	for (auto &k : kinds)
		if (cls == k.cls)
			return &k;
	return nullptr;
}

bool item_there(const Item &i)
{
	return i.object && sb_de<uint32_t(__cdecl *)(void *)>(kGetObjectFlags)(i.object) & kVisible;
}

float item_value(const Bot &b, const ItemKind &k)
{
	const float health = field<float>(b.player, kHealth), max = field<float>(b.player, kMaxHealth);
	const float armor = field<float>(b.player, kArmor), max_armor = field<float>(b.player, kMaxArmor);
	switch (k.kind) {
	case ItemKind::Health: return health < max ? 1.5f * (1 - health / max) + fminf(k.value, max - health) / 200 : 0;
	case ItemKind::Armor: return fminf(k.value, max_armor - armor) / 150;
	case ItemKind::Weapon: {
		void *w = owned_weapon(b, k.id);
		const BotWeapon *use = bot_weapon(k.id);
		return !w || field<int>(w, kWeaponAmmo) < 1 ? use->preference * 1.2f : field<int>(w, kWeaponAmmo) < use->low ? .5f : 0;
	}
	default: return k.value;
	}
}

// The item most wanted for its distance, or -1. A bot knows where a map's items lie, as a player does, and
// notices a missing one when it sees the place.
int wanted_item(Bot &b)
{
	b.item_back.resize(g_items.size());
	const float eager = .3f + skill_of(b).awareness;
	int best = -1;
	float best_score = .12f;
	for (size_t i = 0; i < g_items.size(); ++i) {
		const Item &it = g_items[i];
		if (it.node == UINT32_MAX || b.item_back[i] > g_time)
			continue;
		const float d = length(it.at - b.pos), score = item_value(b, *it.kind) * eager / (1 + d / 800);
		if (score <= best_score)
			continue;
		if (!item_there(it) && d < 1000 && clear_line(b.pos + Vec{0, kEyeHeight, 0}, it.at + Vec{0, 20, 0})) {
			b.item_back[i] = g_time + it.kind->respawn / 2;
			continue;
		}
		best_score = score;
		best = static_cast<int>(i);
	}
	return best;
}

// --- the bot ------------------------------------------------------------------------------------------------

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
	b.enemy = nullptr;
	b.enemy_visible = false;
	b.alert = 0;
	b.item = -1;
	b.health = field<float>(b.player, kHealth);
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
		int to = b.spot++ % 2 ? kDefaultWeapon : 22;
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

// Every 0.1 s: the nearest player in view (the skill's vision range, 160 degrees unless already fought or just
// hurt, a clear line from eye to eye), with its speed from successive positions.
void sense(Bot &b)
{
	const BotSkill &sk = skill_of(b);
	const float health = field<float>(b.player, kHealth);
	if (health < b.health)
		b.alert = 1.5f;
	b.health = health;
	b.alert -= kStep;
	(b.enemy_visible ? b.enemy_seen : b.enemy_lost) += kStep;
	b.sense_timer += kStep;
	if (b.sense_timer < .1f)
		return;
	const float t = b.sense_timer;
	b.sense_timer = 0;
	static const bool no_fight = GetEnvironmentVariableW(L"SHOGOBOT_NOFIGHT", nullptr, 0) != 0; // test only
	const Vec up = {0, kEyeHeight, 0};
	void *best = nullptr;
	Vec at;
	float best_d = sk.vision;
	bool enemy_alive = false;
	for_players(b, [&](void *p, Vec q) {
		enemy_alive |= p == b.enemy;
		auto since = g_alive_since.find(p);
		if (no_fight || since == g_alive_since.end() || g_time - since->second < kSpawnGrace)
			return;
		const Vec d = q - b.pos;
		float far_ = length(d);
		if (p != b.enemy && b.alert <= 0 && fabsf(bot_angle(atan2f(d.x, d.z), b.yaw)) > 1.4f)
			return;
		if (p == b.enemy)
			far_ *= .7f; // no hopping between two
		if (far_ < best_d && clear_line(b.pos + up, q + up)) {
			best_d = far_;
			best = p;
			at = q;
		}
	});
	if (best) {
		b.enemy_vel = best == b.enemy && b.enemy_visible ? (at - b.enemy_pos) * (1 / t) : Vec{};
		if (best != b.enemy || !b.enemy_visible)
			b.enemy_seen = best == b.enemy && b.enemy_lost < 1 ? sk.reaction / 2 : 0; // it only ducked away
		if (!b.enemy_visible || b.item < 0)
			b.pursue_timer = 0;
		b.enemy = best;
		b.enemy_pos = at;
		b.enemy_visible = true;
		b.enemy_lost = 0;
	} else if (b.enemy) {
		b.enemy_visible = false;
		if (!enemy_alive || b.enemy_lost > 2 + 6 * sk.awareness)
			b.enemy = nullptr;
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

// A route to `goal`, or else to air, an item, a door's switch or a random node 300 units away. `next` then starts at the start node itself when the
// bot is not on it.
bool plan(Bot &b, uint32_t goal = UINT32_MAX)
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
	b.errand = b.item = -1;
	if (goal != UINT32_MAX && !b.surfacing) {
		if (g_nav->graph.route(from, goal, b.path, &blocked) && b.path.size() > 1)
			return ready();
		b.path.clear();
		return false;
	}
	if (b.surfacing) {
		uint32_t dry = shogo::nearest_dry(*g_nav, from, blocked);
		if (dry != UINT32_MAX && g_nav->graph.route(from, dry, b.path, &blocked) && b.path.size() > 1) {
			Vec at = vec(nodes[dry].position);
			sb_log("bots: '%s' at (%.0f %.0f %.0f) needs air after %.0f s, %zu links to (%.0f %.0f %.0f)", b.name, b.pos.x, b.pos.y,
			       b.pos.z, b.under, b.path.size(), at.x, at.y, at.z);
			return ready();
		}
	}
	for (int attempt = 0; attempt < 3; ++attempt) {
		const int i = wanted_item(b);
		if (i < 0)
			break;
		if (g_items[i].node == from || (g_nav->graph.route(from, g_items[i].node, b.path, &blocked) && b.path.size() > 1)) {
			if (g_items[i].node == from)
				b.path = {from};
			b.item = i;
			return ready();
		}
		b.item_back[i] = g_time + 30; // no way there for now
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
			if (b.item >= 0) {
				const Item &it = g_items[b.item];
				b.edge_time += kStep;
				if (item_there(it) && b.edge_time < 1.5f) {
					Control c;
					c.wish = towards(b.pos, it.at, 1);
					return c;
				}
				// Gone: taken by this bot, or by another before it came.
				b.item_back[b.item] = g_time + (item_there(it) ? 20 : it.kind->respawn);
				b.items += !item_there(it) && flat_distance(b.pos, it.at) < 50;
				b.item = -1;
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

// Turns the view toward `at` with the skill's speed and error. Returns whether it has settled there: the error
// is included, as a gate on the true target would keep only the shots whose error happens to be small.
bool aim(Bot &b, Vec at, float tolerance)
{
	const BotSkill &sk = skill_of(b);
	b.noise_timer -= kStep;
	if (b.noise_timer <= 0) {
		b.noise_timer = .25f;
		b.noise_yaw = sk.aim_error * (uniform() * 2 - 1);
		b.noise_pitch = sk.aim_error * .5f * (uniform() * 2 - 1);
	}
	const Vec d = at - (b.pos + Vec{0, kEyeHeight, 0});
	const float yaw = atan2f(d.x, d.z) + b.noise_yaw, pitch = -atan2f(d.y, hypotf(d.x, d.z)) + b.noise_pitch;
	b.yaw = bot_turn(b.yaw, yaw, sk.turn_rate * kStep);
	b.pitch = bot_turn(b.pitch, pitch, sk.turn_rate * kStep);
	return fabsf(bot_angle(yaw, b.yaw)) < tolerance && fabsf(bot_angle(pitch, b.pitch)) < tolerance;
}

void look_along(Bot &b, Vec wish)
{
	const float rate = fmaxf(4, skill_of(b).turn_rate) * kStep;
	if (hypotf(wish.x, wish.z) > .1f)
		b.yaw = bot_turn(b.yaw, atan2f(wish.x, wish.z), rate);
	b.pitch = bot_turn(b.pitch, 0, rate);
}

// Along the graph to where the enemy is, or was last seen.
Control pursue(Bot &b, shogo::Medium in)
{
	b.pursue_timer -= kStep;
	if (b.pursue_timer <= 0 || !b.next || b.next >= b.path.size()) {
		const uint32_t node = g_nav->graph.nearest(dv(b.enemy_pos));
		const bool there = node == UINT32_MAX || flat_distance(b.enemy_pos, b.pos) < 60;
		if (!b.enemy_visible && there) {
			b.enemy = nullptr; // nobody here any more
			b.next = 0;
		} else if (!b.path.empty() && b.next && b.path.back() == node) {
			b.pursue_timer = 1;
		} else if (b.pursue_timer <= 0 && !there) {
			b.pursue_timer = 1;
			if (!plan(b, node))
				b.enemy = b.enemy_visible ? b.enemy : nullptr;
		}
	}
	return roam(b, in);
}

// Whether a fighting body may step there: graph ground that is neither harmful nor under water.
bool safe_step(const Bot &b, Vec dir)
{
	const Vec to = b.pos + dir * 60;
	std::vector<uint32_t> close;
	g_nav->graph.near(dv(to), close);
	for (uint32_t n : close) {
		const Vec q = vec(g_nav->graph.nodes()[n].position);
		if (flat_distance(q, to) < 45 && fabsf(q.y - b.pos.y) < 50)
			return !g_harmful_nodes[n] && !g_nav->wet[n];
	}
	return false;
}

// Movement with the enemy in sight: into the weapon's distance band, sideways by agility.
Control skirmish(Bot &b, const BotWeapon *w, shogo::Medium in)
{
	const BotSkill &sk = skill_of(b);
	const auto *e = current_edge(b);
	const float flat = flat_distance(b.enemy_pos, b.pos);
	if ((e && e->kind != NavigationLink::Walk) || in != shogo::Medium::Air || !b.on_ground || b.item >= 0)
		return roam(b, in); // finish the jump, lift, ladder, or the way to an item
	if (!w || bot_weapon_score(*w, flat) <= 0 || flat > w->far_ * .8f || fabsf(b.enemy_pos.y - b.pos.y) > 150)
		return pursue(b, in);
	b.next = 0;
	b.strafe_timer -= kStep;
	Control c;
	if (b.strafe_timer <= 0) {
		b.strafe_timer = .5f + uniform();
		b.strafe = uniform() < sk.agility ? (uniform() < .5f ? 1.0f : -1.0f) : 0.0f;
		c.jump = uniform() < sk.agility * .15f;
	}
	const Vec ahead = (b.enemy_pos - b.pos) * (1 / fmaxf(flat, 1)), side = {ahead.z, 0, -ahead.x};
	const float forward = w->melee ? (flat > w->far_ * .6f ? 1.0f : 0.0f) : flat < w->near_ ? -1.0f : 0.0f;
	for (float s : {b.strafe, -b.strafe, 0.0f}) {
		Vec d = {ahead.x * forward + side.x * s, 0, ahead.z * forward + side.z * s};
		const float l = hypotf(d.x, d.z);
		if (l < .1f)
			break;
		d = d * (1 / l);
		if (safe_step(b, d)) {
			b.strafe = s;
			c.wish = give_way(b, d);
			return c;
		}
	}
	c.jump = false;
	return c;
}

void step(Bot &b)
{
	Vec half = object_dims(b.player);
	if (half.x < 10) // a new object has no size before its first update
		return;
	b.half = half;
	Vec live = body_pos(b);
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
	sense(b);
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
	Vec target;
	bool shoot = false;
	const BotWeapon *w = held_weapon(b);
	if (test_spot(b, c.wish)) {
		b.enemy = nullptr;
	} else if (b.enemy && b.enemy_visible) {
		const float flat = flat_distance(b.enemy_pos, b.pos), away = length(b.enemy_pos - b.pos);
		b.weapon_timer -= kStep;
		if (b.weapon_timer <= 0) {
			b.weapon_timer = .5f;
			choose_weapon(b, away);
		}
		c = skirmish(b, w, in);
		target = b.enemy_pos;
		if (w && w->speed > 0) // lead a slow shot
			target = target + Vec{b.enemy_vel.x, b.enemy_vel.y * .5f, b.enemy_vel.z} * (away / w->speed);
		target.y += w && w->splash ? -b.half.y * .6f : 10;
		if (w && w->arcs) {
			const float t = away / w->speed;
			target.y += gravity() * t * t / 2;
		}
		const float body = atan2f(b.half.x * .9f, fmaxf(flat, 1));
		shoot = aim(b, target, body + skill_of(b).fire_cone) && b.enemy_seen >= skill_of(b).reaction && w && bot_weapon_score(*w, away) > 0;
	} else {
		c = b.enemy ? pursue(b, in) : roam(b, in);
		if (b.idle_time > 0 && breakable_target(b, target)) {
			shoot = aim(b, target, .2f);
			if (!w || w->splash || w->melee)
				choose_weapon(b, 100, false);
		} else
			look_along(b, c.wish);
	}
	shogo::Body body{dv(b.pos), dv(b.vel), dv(b.half), b.on_ground, b.lift, field<float>(b.player, kRunScale)};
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
	const bool fell = b.alive_for < 5 && b.pos.y < g_lowest; // pushed into the world as it spawned, then through it
	if (b.wedged > 1.5f || fell) {
		const auto &nodes = g_nav->graph.nodes();
		b.wedged = 0;
		if (uint32_t here = g_nav->graph.nearest(dv(b.pos)); here != UINT32_MAX)
			g_wedges[here]++;
		uint32_t n = UINT32_MAX;
		float best = 1e9f;
		for (uint32_t i = 0; i < nodes.size(); ++i) {
			float d = length(vec(nodes[i].position) - b.pos);
			auto bad = g_wedges.find(i);
			if (d < best && (bad == g_wedges.end() || bad->second < 2)) {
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
	if (const float moved = flat_distance(got, b.ran_from); moved < 200)
		b.ran += moved;
	b.ran_from = got;
	b.ran_time += kStep;
	if (b.ran_time >= 1) {
		b.top_speed = fmaxf(b.top_speed, b.ran / b.ran_time);
		b.ran = b.ran_time = 0;
	}
	b.report += kStep;
	if (b.report >= 10) {
		b.report = 0;
		sb_log("bots: '%s' pos (%.0f %.0f %.0f), goals %u, replans %u, stuck %u, rides %u, climbs %u, fastest second %.0f; skill %u, frags %d, shots %u, hits %u, items %u",
		       b.name, b.pos.x, b.pos.y, b.pos.z, b.goals, b.replans, b.stucks, b.rides, b.climbs, b.top_speed, b.skill, b.frags, b.shots, b.hits, b.items);
	}
	if (shoot)
		fire(b);
}

// A person entering is told the names the players have then, and a bot gets its own only after entering: so bots
// enter after the people. Nobody is waited for longer than 20 s.
bool someone_loads()
{
	if (GetTickCount() - g_world_at > 20000)
		return false;
	void *mgr = sb_server_mgr();
	void *end = static_cast<uint8_t *>(mgr) + 0x2f8;
	for (void *n = field<void *>(mgr, 0x2fc); n != end; n = field<void *>(n, 4)) {
		void *c = field<void *>(n, 8);
		if (!field<void *>(c, kConnection))
			continue;
		if (!g_people_in.count(c))
			return true;
		void *p = field<int>(c, kClientState) == 3 ? sb_de<void *(__cdecl *)(void *)>(kGetClientUserData)(c) : nullptr;
		if (!p || (field<int>(p, kPlayerState) != kAlive && field<int>(p, kPlayerState) != kDead))
			return true;
	}
	return false;
}

// --- start points -------------------------------------------------------------------------------------------
// object.lto's spawn picks any start point at random, taken or not, and kills whoever stands there.
constexpr uint32_t kPickStart = 0x3f0d0, kPickStartCall = 0x3e998;
constexpr int kFindObjects = 0xa4, kFreeList = 0xb0, kHandleToObject = 0x140; // ServerDE
constexpr int kPlayerGameType = 0x438, kStartGameType = 0x18;
constexpr float kStartWait = 15; // seconds a bot waits for a free one; the others stand still until navigation is ready
constexpr float kStartRoom = 300; // a start point is free with no living player this close
using PickStartFn = void *(__thiscall *)(void *player, void *from);
PickStartFn g_pick_start;

struct Start {
	void *object;
	float nearest; // living player other than the one to spawn
};

// Without a player (one about to join), for the game type of those alive.
std::vector<Start> starts_for(void *player)
{
	int type = player ? field<int>(player, kPlayerGameType) : 0;
	struct Link {
		void *handle;
		Link *next;
	};
	struct List {
		Link *first;
		int count;
	};
	std::vector<Vec> living;
	void *mgr = sb_server_mgr();
	void *end = static_cast<uint8_t *>(mgr) + 0x2f8;
	for (void *n = field<void *>(mgr, 0x2fc); n != end; n = field<void *>(n, 4)) {
		void *c = field<void *>(n, 8);
		void *p = field<int>(c, kClientState) == 3 ? sb_de<void *(__cdecl *)(void *)>(kGetClientUserData)(c) : nullptr;
		if (p && p != player && field<int>(p, kPlayerState) == kAlive)
			living.push_back(object_pos(p));
		if (!player && p && field<int>(p, kPlayerState) == kAlive)
			type = field<int>(p, kPlayerGameType);
	}
	if (!player && living.empty())
		return {};
	std::vector<Start> out;
	List *list = sb_de<List *(__cdecl *)(const char *)>(kFindObjects)("ShogoStartPoint");
	if (!list)
		return out;
	for (Link *l = list->first; l; l = l->next) {
		void *o = sb_de<void *(__cdecl *)(void *)>(kHandleToObject)(l->handle);
		if (!o || field<int>(o, kStartGameType) != type)
			continue;
		Start s{o, 1e9f};
		for (Vec q : living)
			s.nearest = fminf(s.nearest, length(q - object_pos(o)));
		out.push_back(s);
	}
	sb_de<void(__cdecl *)(List *)>(kFreeList)(list);
	return out;
}

bool start_free(void *player)
{
	const auto all = starts_for(player);
	return all.empty() || std::any_of(all.begin(), all.end(), [](const Start &s) { return s.nearest > kStartRoom; });
}

// A bot let in but not seen at its start point yet.
bool bot_entering()
{
	return std::any_of(g_bots.begin(), g_bots.end(), [](const Bot &b) {
		return (field<uint32_t>(b.client, kFlags) & kLocal) || (b.entered && (!b.player || b.player_state == -1));
	});
}

void *__fastcall sb_pick_start(void *player, void *, void *from)
{
	if (g_world.empty() || !g_wanted || !sb_server_mgr() || field<int>(player, kPlayerGameType) == 0)
		return g_pick_start(player, from);
	auto all = starts_for(player);
	if (all.empty())
		return g_pick_start(player, from);
	// Any free one, else the one farthest from everybody.
	std::sort(all.begin(), all.end(), [](const Start &a, const Start &b) { return a.nearest > b.nearest; });
	const size_t free = static_cast<size_t>(std::count_if(all.begin(), all.end(), [](const Start &s) { return s.nearest > kStartRoom; }));
	const Start &s = all[free ? static_cast<size_t>(uniform() * static_cast<float>(free)) : 0];
	const Vec at = object_pos(s.object);
	sb_log("spawn: player %p at (%.0f %.0f %.0f), nearest other %.0f, %zu of %zu start points free", player, at.x, at.y, at.z,
	       s.nearest > 1e8f ? -1.f : s.nearest, free, all.size());
	return s.object;
}

void note_living()
{
	void *mgr = sb_server_mgr();
	void *end = static_cast<uint8_t *>(mgr) + 0x2f8;
	std::unordered_map<void *, double> now;
	for (void *n = field<void *>(mgr, 0x2fc); n != end; n = field<void *>(n, 4)) {
		void *c = field<void *>(n, 8);
		void *p = field<int>(c, kClientState) == 3 ? sb_de<void *(__cdecl *)(void *)>(kGetClientUserData)(c) : nullptr;
		if (!p || field<int>(p, kPlayerState) != kAlive)
			continue;
		auto was = g_alive_since.find(p);
		now.emplace(p, was == g_alive_since.end() ? g_time : was->second);
	}
	g_alive_since = std::move(now);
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
	if (state == 1 && !b.entered && !(field<uint32_t>(b.client, kFlags) & kLocal) && !someone_loads()) {
		b.dead_for += dt;
		if (b.dead_for > kStartWait || (!bot_entering() && start_free(nullptr)))
			field<uint32_t>(b.client, kFlags) |= kLocal; // the engine lets it in on its next update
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
		const int had = std::exchange(b.frags, field<int>(b.player, kFrags));
		const BotWeapon *w = bot_weapon(field<int>(b.player, kWeapon));
		sb_log("bots: '%s' has %d frags (%+d with %s)", b.name, b.frags, b.frags - had, w ? w->name : "nothing");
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
		if (b.dead_for > 2 && (b.dead_for > kStartWait || start_free(b.player))) {
			b.dead_for = 0;
			sb_msg_deliver(b.client, kRespawn, {});
		}
		return;
	}
	if (ps != kAlive || !g_nav)
		return;
	b.since_sent += dt;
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
	reinterpret_cast<CreateClientFn>(reinterpret_cast<uint8_t *>(g_server) + g_code->create_client)(mgr, nullptr, 0);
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
	b.skill = bot_settings().skill[slot % bot_settings().skill.size()];
	g_bots.push_back(b);
	sb_log("bots: '%s' added as client %p, %u clients", b.name, b.client, field<uint32_t>(mgr, 0x2f4));
	return true;
}

void remove_bots()
{
	void *mgr = sb_server_mgr();
	for (Bot &b : g_bots) {
		field<uint32_t>(b.client, kFlags) &= ~kLocal; // else the server takes it for the host leaving and ends the game
		reinterpret_cast<RemoveClientFn>(reinterpret_cast<uint8_t *>(g_server) + g_code->remove_client)(mgr, b.client);
	}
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

void sb_bots_attach(HMODULE server_module)
{
	char hex[65];
	if (!sb_sha256_module(server_module, hex))
		return;
	for (const ServerCode &c : kServerCodes)
		if (!strcmp(hex, c.sha256)) {
			g_server = server_module;
			g_code = &c;
			sb_log("bots: server code of %s known", c.module);
		}
}

void sb_bots_object_loaded(HMODULE object)
{
	g_pick_start = reinterpret_cast<PickStartFn>(reinterpret_cast<uint8_t *>(object) + kPickStart);
	if (!sb_hook_call(object, kPickStartCall, kPickStart, reinterpret_cast<void *>(sb_pick_start)))
		sb_log("bots: start point choice NOT hooked");
}

// The host left the game: the engine frees the clients itself.
void sb_bots_game_over()
{
	if (!g_bots.empty())
		sb_log("bots: game over, %zu forgotten", g_bots.size());
	g_bots.clear();
	g_wanted = 0;
	g_remove = false;
	g_world.clear();
	g_alive_since.clear();
	if (g_server)
		sb_nav_world_started(nullptr);
}

void sb_bots_world_started(const char *world)
{
	if (!g_server)
		return;
	srand(GetTickCount()); // here: each thread has its own sequence
	bool ok = sb_world_on_foot(world);
	g_wanted = ok ? static_cast<int>(bot_settings().bots) : 0;
	g_remove = !ok;
	g_world_at = GetTickCount();
	for (Bot &b : g_bots) { // they re-enter like any client
		b.player = nullptr;
		b.entered = false;
		b.dead_for = 0;
		b.client_state = -1;
		field<uint32_t>(b.client, kFlags) &= ~kLocal;
	}
	g_people_in.clear();
	sb_nav_world_started(nullptr);
	g_world = ok ? world : "";
	g_run_scale = 0;
	g_alive_since.clear();
	auto &slot = *reinterpret_cast<IsCommandOnFn *>(static_cast<uint8_t *>(sb_server_de()) + kIsCommandOn);
	if (slot != sb_is_command_on) {
		g_is_command_on = slot;
		slot = sb_is_command_on;
	}
}

void sb_bots_entered(void *client)
{
	g_people_in.insert(client); // bots too, harmless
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
	const BotTimer timer;
	if (g_remove) {
		g_remove = false;
		remove_bots();
	}
	if (static_cast<int>(g_bots.size()) < g_wanted && GetTickCount() - g_world_at > 2000 && !someone_loads()) {
		g_join_wait += dt;
		if (g_join_wait > kStartWait || (!bot_entering() && start_free(nullptr))) {
			g_join_wait = 0;
			if (!add_bot())
				g_wanted = 0;
		}
	}
	g_time += dt;
	if (const float scale = g_world.empty() ? g_run_scale : run_scale(); scale != g_run_scale) {
		g_run_scale = scale; // the host can change it during the game
		sb_nav_world_started(g_world.c_str(), scale);
	}
	note_living();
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
		g_items.clear();
		g_harmful_nodes.clear();
		if (nav) {
			g_harmful_nodes.resize(nav->graph.nodes().size());
			g_lowest = 1e9f;
			for (auto &n : nav->graph.nodes())
				g_lowest = fminf(g_lowest, n.position.y - 150);
			for (uint32_t e : nav->harmful)
				g_harmful_nodes[nav->graph.edges()[e].to] = true;
			for (auto &o : nav->world.objects)
				if (const ItemKind *k = item_kind(o.class_name)) {
					// The nearest node on the item's floor.
					uint32_t n = UINT32_MAX;
					float best = 80;
					for (uint32_t i = 0; i < nav->graph.nodes().size(); ++i) {
						const Vec q = vec(nav->graph.nodes()[i].position);
						const float d = flat_distance(q, vec(o.pos));
						if (d < best && fabsf(q.y - o.pos.y) < 70 && !g_harmful_nodes[i]) {
							best = d;
							n = i;
						}
					}
					g_items.push_back({k, vec(o.pos), nullptr, n});
				}
			sb_log("bots: %zu items, %zu out of reach", g_items.size(),
			       static_cast<size_t>(std::count_if(g_items.begin(), g_items.end(), [](const Item &i) { return i.node == UINT32_MAX; })));
		}
		for (Bot &b : g_bots) {
			b.next = 0;
			b.failed.clear();
			b.enemy = nullptr;
			b.item = -1;
			b.item_back.clear();
		}
	}
	if (g_nav)
		update_solids();
	for (Bot &b : g_bots)
		update_bot(b, dt);
}
