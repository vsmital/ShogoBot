#pragma once
#include <windows.h>

#include <stdint.h>

// log.cpp: %LOCALAPPDATA%\shogobot\shogobot.log, shared by every process of a session (appended).
void sb_log_open();
void sb_log(const char *fmt, ...);
// Logs len bytes at p as hex and ASCII, 16 per line, each line prefixed by what and the offset.
void sb_log_hex(const char *what, const void *p, size_t len);

// hook.cpp: swap one import address table entry of `module`. Returns the previous target or null.
void *sb_hook_import(HMODULE module, const char *dll, const char *function, void *replacement);
// By name, or by ordinal when function is null.
void *sb_hook_import_ex(HMODULE module, const char *dll, const char *function, uint16_t ordinal, void *replacement);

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

// world.cpp: the running world's name, from the engine's server manager; false when unknown.
void sb_world_attach(HMODULE server_module); // server.dll or Client.exe
bool sb_world_name(char *out, size_t n);
bool sb_world_on_foot(const char *name); // the multiplayer worlds bots support: Worlds\Multi\OF_*
void *sb_server_mgr(); // the engine's server manager, null outside a known build

// bots.cpp: bots as engine clients without a connection (server.dll, server thread only).
void sb_bots_attach(HMODULE server_dll);
void sb_bots_world_started(const char *world);
void sb_bots_update();
