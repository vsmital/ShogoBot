// shogobot.dll: injected suspended into Shogo.exe, Client.exe or ShogoSrv.exe (loader contract).
#include "dll/shogobot.h"

#include <utility>

#include <string.h>
#include <wchar.h>

#include "common/inject.h"

namespace
{
using GetProcAddressFn = FARPROC(WINAPI *)(HMODULE, LPCSTR);
using LoadLibraryAFn = HMODULE(WINAPI *)(LPCSTR);
using CreateProcessAFn = BOOL(WINAPI *)(LPCSTR, LPSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD,
                                        LPVOID, LPCSTR, LPSTARTUPINFOA, LPPROCESS_INFORMATION);

wchar_t g_dll_path[MAX_PATH];
HMODULE g_server_dll;

// Both the exe (Client.exe hosts with its built-in server) and server.dll (ShogoSrv.exe)
// find object.lto's entry points by name through their own import of GetProcAddress.
FARPROC WINAPI sb_get_proc_address(HMODULE module, LPCSTR name)
{
	FARPROC f = GetProcAddress(module, name);
	if (reinterpret_cast<uintptr_t>(name) > 0xffff)
		return sb_wrap_export(module, name, f);
	return f;
}

void hook_lookups(HMODULE module, const char *what)
{
	void *prev = sb_hook_import(module, "KERNEL32.dll", "GetProcAddress", reinterpret_cast<void *>(sb_get_proc_address));
	sb_log("%s: GetProcAddress import %s", what, prev ? "hooked" : "NOT FOUND");
}

HMODULE WINAPI sb_load_library_a(LPCSTR name)
{
	HMODULE m = LoadLibraryA(name);
	if (m && !g_server_dll && name && GetModuleHandleW(L"server.dll") == m && !GetEnvironmentVariableW(L"SHOGOBOT_NOSHELL", nullptr, 0)) {
		g_server_dll = m;
		char hex[65];
		sb_sha256_module(m, hex);
		sb_log("server.dll loaded at %p, sha256 %s", (void *)m, hex);
		hook_lookups(m, "server.dll");
		sb_net_attach(m, "server.dll");
		sb_world_attach(m);
		sb_bots_attach(m);
	}
	return m;
}

// Shogo.exe: start client.exe suspended, inject ourselves, then resume as the caller asked.
BOOL WINAPI sb_create_process_a(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
                                BOOL inherit, DWORD flags, LPVOID env, LPCSTR dir, LPSTARTUPINFOA si,
                                LPPROCESS_INFORMATION pi)
{
	char lower[MAX_PATH] = "";
	strncpy_s(lower, app ? app : cmd ? cmd : "", _TRUNCATE);
	bool client = strstr(_strlwr(lower), "client.exe") != nullptr;
	sb_log("Shogo.exe CreateProcessA app=%s cmd=%s dir=%s", app ? app : "(null)", cmd ? cmd : "(null)",
	       dir ? dir : "(null)");
	if (!client)
		return CreateProcessA(app, cmd, pa, ta, inherit, flags, env, dir, si, pi);
	if (!CreateProcessA(app, cmd, pa, ta, inherit, flags | CREATE_SUSPENDED, env, dir, si, pi))
		return FALSE;
	const char *what = "";
	DWORD err = sb_inject(pi->hProcess, g_dll_path, &what);
	sb_log("client.exe pid %lu: injection %s (%s, %lu)", pi->dwProcessId, err ? "FAILED" : "done", what, err);
	if (!(flags & CREATE_SUSPENDED))
		ResumeThread(pi->hThread);
	return TRUE;
}

// The game turns every pixel Windows smooths into a solid one, which fills in the small letters of its messages.
HFONT WINAPI sb_create_font_a(int height, int width, int escapement, int orientation, int weight, DWORD italic, DWORD underline,
                              DWORD strike, DWORD charset, DWORD out, DWORD clip, DWORD, DWORD pitch, LPCSTR face)
{
	static bool logged;
	if (!std::exchange(logged, true))
		sb_log("fonts: '%s' height %d weight %d, smoothing off", face ? face : "", height, weight);
	return CreateFontA(height, width, escapement, orientation, weight, italic, underline, strike, charset, out, clip,
	                   NONANTIALIASED_QUALITY, pitch, face);
}

void attach(HMODULE self)
{
	sb_log_open();
	GetModuleFileNameW(self, g_dll_path, MAX_PATH);
	wchar_t exe[MAX_PATH];
	GetModuleFileNameW(nullptr, exe, MAX_PATH);
	const wchar_t *base = wcsrchr(exe, L'\\');
	base = base ? base + 1 : exe;
	sb_log("attached to %s (shogobot %s)", sb_utf8(exe).c_str(), SHOGOBOT_VERSION);
	HMODULE host = GetModuleHandleW(nullptr);
	if (!_wcsicmp(base, L"Shogo.exe")) {
		void *prev = sb_hook_import(host, "KERNEL32.dll", "CreateProcessA", reinterpret_cast<void *>(sb_create_process_a));
		sb_log("Shogo.exe: CreateProcessA import %s", prev ? "hooked" : "NOT FOUND");
	} else if (!_wcsicmp(base, L"client.exe")) {
		hook_lookups(host, "client.exe");
		if (!sb_hook_import(host, "GDI32.dll", "CreateFontA", reinterpret_cast<void *>(sb_create_font_a)))
			sb_log("client.exe: CreateFontA import NOT FOUND");
		sb_net_attach(host, "client.exe");
		sb_world_attach(host); // client.exe hosts with its own copy of the server code
		sb_bots_attach(host);
		sb_frames_attach(host);
	} else if (!_wcsicmp(base, L"ShogoSrv.exe")) {
		void *prev = sb_hook_import(host, "KERNEL32.dll", "LoadLibraryA", reinterpret_cast<void *>(sb_load_library_a));
		sb_log("ShogoSrv.exe: LoadLibraryA import %s", prev ? "hooked" : "NOT FOUND");
	} else {
		sb_log("unknown host; staying inert");
	}
}
} // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID)
{
	if (reason == DLL_PROCESS_ATTACH) {
		DisableThreadLibraryCalls(self);
		attach(self);
	}
	return TRUE;
}
