// The engine/game boundary (Documentation/engine/interface.md): wrap object.lto's
// GetServerShellFunctions, then swap entries of the server shell's callback table.
#include "dll/shogobot.h"

#include <stdio.h>
#include <string.h>

namespace
{
using ObjectDLLSetupFn = void **(__cdecl *)(int *count, void *server_de, int *version);
using CreateShellFn = void *(__cdecl *)(void *server_de);
using DeleteShellFn = void(__cdecl *)(void *shell);
using GetShellFunctionsFn = void(__cdecl *)(CreateShellFn *create, DeleteShellFn *destroy);
using UpdateFn = void(__cdecl *)(void *shell, float dt);
using PostStartWorldFn = void(__cdecl *)(void *shell);
using MessageFn = void(__cdecl *)(void *shell, void *client, uint8_t id, void *reader);
using ClientEnterWorldFn = void *(__cdecl *)(void *shell, void *client, void *data, uint32_t len);

// Callback table at shell+0x04; entry offsets from the shell base (Blood 2 SDK servershell_de.h, version 3; call sites in interface.md).
constexpr int kTable = 0x04;
constexpr int kClientEnterWorld = 0x10;
constexpr int kPostStartWorld = 0x1c;
constexpr int kMessage = 0x20;
constexpr int kUpdate = 0x30;

ObjectDLLSetupFn g_setup;
GetShellFunctionsFn g_get_functions;
CreateShellFn g_create;
DeleteShellFn g_delete;
UpdateFn g_update;
MessageFn g_message;
PostStartWorldFn g_post_start;
ClientEnterWorldFn g_enter;
void *g_shell;
HMODULE g_object; // object.lto, a known build

void *g_server_de;

uint32_t g_ticks, g_ticks_window;
DWORD g_window_start;
float g_dt_sum;

void **entry(void *shell, int offset)
{
	return reinterpret_cast<void **>(static_cast<uint8_t *>(shell) + offset);
}

void __cdecl sb_update(void *shell, float dt)
{
	DWORD now = GetTickCount();
	if (g_ticks++ == 0) {
		sb_log("shell Update: first tick, dt %.4f", dt);
		g_window_start = now;
	}
	g_ticks_window++;
	g_dt_sum += dt;
	if (now - g_window_start >= 5000) {
		sb_log("shell Update: %u ticks in %.1f s (dt sum %.2f s), %u total", g_ticks_window,
		       (now - g_window_start) / 1000.0, g_dt_sum, g_ticks);
		g_window_start = now;
		g_ticks_window = 0;
		g_dt_sum = 0;
	}
	sb_bots_update(dt);
	g_update(shell, dt);
}

void __cdecl sb_post_start_world(void *shell)
{
	g_post_start(shell);
	char name[128];
	if (sb_world_name(name, sizeof name))
		sb_log("shell PostStartWorld: %s (%s)", name, sb_world_on_foot(name) ? "on foot, bots supported" : "no bots here");
	else
		sb_log("shell PostStartWorld: world name unknown");
	sb_bots_world_started(name);
}

void *__cdecl sb_client_enter_world(void *shell, void *client, void *data, uint32_t len)
{
	void *obj = g_enter(shell, client, data, len);
	sb_bots_entered(client);
	sb_log("shell OnClientEnterWorld: client %p, data %p len %u -> object %p", client, data, len, obj);
	if (GetEnvironmentVariableW(L"SHOGOBOT_DUMP", nullptr, 0)) {  // test only
		if (data)
			sb_log_hex("client data", data, len < 1024 ? len : 1024);
		sb_log_hex("client record", client, 0x300);
	}
	return obj;
}

void __cdecl sb_message(void *shell, void *client, uint8_t id, void *reader)
{
	sb_msg_trace_begin();
	g_message(shell, client, id, reader);
	sb_msg_trace_end(client, id);
}

void *__cdecl sb_create_shell(void *server_de)
{
	void *shell = g_create(server_de);
	sb_log("CreateServerShell(ServerDE %p) -> shell %p", server_de, shell);
	if (!shell)
		return shell;
	g_shell = shell;
	g_ticks = 0;
	g_update = static_cast<UpdateFn>(*entry(shell, kUpdate));
	g_post_start = static_cast<PostStartWorldFn>(*entry(shell, kPostStartWorld));
	g_enter = static_cast<ClientEnterWorldFn>(*entry(shell, kClientEnterWorld));
	g_message = static_cast<MessageFn>(*entry(shell, kMessage));
	*entry(shell, kMessage) = reinterpret_cast<void *>(sb_message);
	sb_msg_attach(server_de);
	*entry(shell, kUpdate) = reinterpret_cast<void *>(sb_update);
	*entry(shell, kPostStartWorld) = reinterpret_cast<void *>(sb_post_start_world);
	*entry(shell, kClientEnterWorld) = reinterpret_cast<void *>(sb_client_enter_world);
	sb_log("shell table at %p hooked: Update %p, PostStartWorld %p, OnClientEnterWorld %p",
	       static_cast<void *>(entry(shell, kTable)), reinterpret_cast<void *>(g_update),
	       reinterpret_cast<void *>(g_post_start), reinterpret_cast<void *>(g_enter));
	return shell;
}

void __cdecl sb_delete_shell(void *shell)
{
	sb_log("DeleteServerShell(%p) after %u ticks", shell, g_ticks);
	if (shell == g_shell)
		g_shell = nullptr;
	sb_bots_game_over();
	g_delete(shell);
}

void __cdecl sb_get_shell_functions(CreateShellFn *create, DeleteShellFn *destroy)
{
	g_get_functions(create, destroy);
	g_create = *create;
	g_delete = *destroy;
	*create = sb_create_shell;
	*destroy = sb_delete_shell;
}

void **__cdecl sb_object_dll_setup(int *count, void *server_de, int *version)
{
	void **defs = g_setup(count, server_de, version);
	g_server_de = server_de;
	sb_log("ObjectDLLSetup(ServerDE %p) -> %d class definitions, version %d", server_de, count ? *count : -1,
	       version ? *version : -1);
	return defs;
}
} // namespace

FARPROC sb_wrap_export(HMODULE module, const char *name, FARPROC original)
{
	bool setup = !strcmp(name, "ObjectDLLSetup");
	bool shell = !strcmp(name, "GetServerShellFunctions");
	if (!original || (!setup && !shell))
		return original;
	wchar_t path[MAX_PATH] = L"?";
	GetModuleFileNameW(module, path, MAX_PATH);
	int build = sb_object_build(module);
	sb_log("lookup %s in %s (module %p): build %d", name, sb_utf8(path).c_str(), (void *)module, build);
	if (build < 0)
		return original;
	g_object = module;
	if (setup) {
		sb_bots_object_loaded(module);
		g_setup = reinterpret_cast<ObjectDLLSetupFn>(original);
		return reinterpret_cast<FARPROC>(sb_object_dll_setup);
	}
	g_get_functions = reinterpret_cast<GetShellFunctionsFn>(original);
	return reinterpret_cast<FARPROC>(sb_get_shell_functions);
}

void sb_shell_status(char *out, size_t n)
{
	_snprintf_s(out, n, _TRUNCATE, "shell %p, %u updates, ServerDE %p", g_shell, g_ticks, g_server_de);
}

void sb_shell_message(void *client, uint8_t id, void *reader)
{
	if (g_shell)
		g_message(g_shell, client, id, reader);
}

void *sb_shell()
{
	return g_shell;
}

void *sb_server_de()
{
	return g_server_de;
}
