// Bots as engine clients without a connection (Documentation/engine/clients.md): the engine's own
// CreateClient(server, NULL, 0), then the two steps a real client's messages would do (hello, enter-world
// ack). Everything after that is the engine's and the game's. Server thread only (shell Update).
#include "dll/shogobot.h"

#include <string.h>

namespace
{
// server.dll 2.2 RVAs; the code in Client.exe is compiled differently and not mapped yet.
constexpr uint32_t kCreateClient = 0x1b8b3; // cdecl (manager, connection, is_local)
constexpr uint32_t kRemoveClient = 0x1bfc2; // cdecl (manager, client)
// Client record offsets
constexpr int kPlayer = 0x2a4, kState = 0x2b0, kEnterAck = 0x2b4, kFlags = 0x2b8;
constexpr uint32_t kGotHello = 0x100;
constexpr uint32_t kLocal = 2; // skips the file-list handshake; carried only until the bot is in the world

using CreateClientFn = int(__cdecl *)(void *mgr, void *conn, int local);
using RemoveClientFn = int(__cdecl *)(void *mgr, void *client);

HMODULE g_server;
void *g_bot;
int g_last_state = -1;
DWORD g_world_at;
bool g_wanted;

template <class T> T &field(void *p, int off)
{
	return *reinterpret_cast<T *>(static_cast<uint8_t *>(p) + off);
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
	// Only on-foot multiplayer worlds; test only until bots play (roadmap M2).
	g_wanted = g_server && sb_world_on_foot(world) && GetEnvironmentVariableW(L"SHOGOBOT_TESTBOT", nullptr, 0);
	g_world_at = GetTickCount();
}

void sb_bots_update()
{
	void *mgr = sb_server_mgr();
	if (!mgr || !g_server)
		return;
	auto base = reinterpret_cast<uint8_t *>(g_server);
	if (g_wanted && !g_bot && GetTickCount() - g_world_at > 2000) {
		g_wanted = false;
		reinterpret_cast<CreateClientFn>(base + kCreateClient)(mgr, nullptr, 0);
		// The new record is linked at the head of the client list (manager+0x2f8 -> +4 ... node+8 = record).
		void *node = field<void *>(mgr, 0x2fc);
		for (void *n = node; n != static_cast<uint8_t *>(mgr) + 0x2f8; n = field<void *>(n, 4)) {
			void *c = field<void *>(n, 8);
			if (!field<void *>(c, 0x2c0) && !(field<uint32_t>(c, kFlags) & kGotHello))
				g_bot = c;
		}
		sb_log("bots: client %p created, %u clients", g_bot, field<uint32_t>(mgr, 0x2f4));
		if (!g_bot)
			return;
		field<uint32_t>(g_bot, kFlags) |= kGotHello | kLocal;
	}
	if (!g_bot)
		return;
	int state = field<int>(g_bot, kState);
	if (state != g_last_state) {
		sb_log("bots: client %p state %d, player object %p", g_bot, state, field<void *>(g_bot, kPlayer));
		g_last_state = state;
	}
	if (state == 2 && field<int>(g_bot, kEnterAck) != 3)
		field<int>(g_bot, kEnterAck) = 3; // the message a real client sends once it has loaded the world
	if (state == 3)
		field<uint32_t>(g_bot, kFlags) &= ~kLocal;
	char spec[16];
	if (state == 3 && GetEnvironmentVariableA("SHOGOBOT_TESTBOT", spec, sizeof spec) && !strcmp(spec, "leave") &&
	    GetTickCount() - g_world_at > 12000) {
		reinterpret_cast<RemoveClientFn>(base + kRemoveClient)(mgr, g_bot);
		sb_log("bots: client removed, %u clients", field<uint32_t>(mgr, 0x2f4));
		g_bot = nullptr;
	}
}
