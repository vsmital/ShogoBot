#pragma once
#include <windows.h>

#include <stdint.h>

#include <string>

// log.cpp: %LOCALAPPDATA%\shogobot\shogobot.log, shared by every process of a session (appended).
void sb_log_open();
void sb_log(const char *fmt, ...);
std::string sb_utf8(const wchar_t *text); // for paths in the log; %ls drops the line at the first accent
// Logs len bytes at p as hex and ASCII, 16 per line, each line prefixed by what and the offset.
void sb_log_hex(const char *what, const void *p, size_t len);

// hook.cpp: swap one import address table entry of `module`. Returns the previous target or null.
void *sb_hook_import(HMODULE module, const char *dll, const char *function, void *replacement);
// By name, or by ordinal when function is null.
void *sb_hook_import_ex(HMODULE module, const char *dll, const char *function, uint16_t ordinal, void *replacement);

// Sends the call at RVA `at` to `with` instead of `target`; false when the code is not what we know.
bool sb_hook_call(HMODULE module, uint32_t at, uint32_t target, void *with);

// net.cpp: BindIP compat fix on a module's Winsock bind; SHOGOBOT_NETTRACE=1 also logs its socket calls.
void sb_net_attach(HMODULE module, const char *what);

// build.cpp: SHA-256 of a module's file; index into the known object.lto builds, or -1.
bool sb_sha256_module(HMODULE module, char hex[65]);
int sb_object_build(HMODULE module);

// shell.cpp: wraps object.lto's exports as server.dll / client.exe look them up by name.
FARPROC sb_wrap_export(HMODULE module, const char *name, FARPROC original);
void sb_shell_status(char *out, size_t n);
void *sb_server_de();
void *sb_shell(); // the game's server shell object, null outside a game
void sb_shell_message(void *client, uint8_t id, void *reader); // the game's OnMessage

// A function pointer of the game's ServerDE structure (Blood 2 SDK order, Documentation/engine/interface.md).
template <class Fn> Fn sb_de(int offset)
{
	return *reinterpret_cast<Fn *>(static_cast<uint8_t *>(sb_server_de()) + offset);
}

// message.cpp: a client message of ours, read by the game's own handlers.
struct SbMessage {
	uint8_t data[256];
	uint32_t len = 0;
	void put(const void *p, size_t n);
	template <class T> SbMessage &operator<<(const T &v)
	{
		put(&v, sizeof v);
		return *this;
	}
};
void sb_msg_attach(void *server_de);
void sb_msg_deliver(void *client, uint8_t id, const SbMessage &m);
void sb_msg_trace_begin(); // SHOGOBOT_MSGTRACE=1 logs every client message and the values the game reads
void sb_msg_trace_end(void *client, uint8_t id);

// world.cpp: the running world's name, from the engine's server manager; false when unknown.
void sb_world_attach(HMODULE server_module); // server.dll or Client.exe
bool sb_world_name(char *out, size_t n);
bool sb_world_on_foot(const char *name); // the multiplayer worlds bots support: Worlds\Multi\OF_*
void *sb_server_mgr(); // the engine's server manager, null outside a known build

// bots.cpp: bots as engine clients without a connection (server thread only).
void sb_bots_attach(HMODULE server_module); // server.dll or Client.exe
void sb_bots_object_loaded(HMODULE object); // object.lto, a known build
void sb_bots_game_over(); // the server shell is deleted
void sb_bots_world_started(const char *world);
void sb_bots_entered(void *client); // after OnClientEnterWorld
void sb_bots_update(float dt);

void sb_frames_attach(HMODULE client); // test only
struct BotTimer { // adds its lifetime to the bots' cost in the frame log
	double start;
	BotTimer();
	~BotTimer();
};
