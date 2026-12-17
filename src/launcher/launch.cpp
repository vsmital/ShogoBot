// shogobot-launch.exe [--dedicated | --client | --launcher] [--game DIR] [--bots N] [--skill 1..5[,..]] [game arguments...]
//
// The game folder: --game, else SHOGOBOT_GAME, else this program's folder if it holds Shogo.exe, else GOG's
// registry entry. Default: starts Client.exe at the game's multiplayer wizard (host or join), with the command line
// Shogo.exe would build and the given arguments after it.
// --dedicated starts ShogoSrv.exe; --client starts Client.exe with the given arguments only; --launcher starts
// Shogo.exe, the game's own launcher, and the DLL follows it into Client.exe. Shogo.exe needs to run as administrator
// (it writes to HKLM) and quits without a word otherwise.
#include <windows.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

#include "common/inject.h"

static HANDLE g_child;

// The C library's wide output stops at the first accent.
static void say(const wchar_t *fmt, ...)
{
	wchar_t msg[1024];
	va_list ap;
	va_start(ap, fmt);
	_vsnwprintf_s(msg, _countof(msg), _TRUNCATE, fmt, ap);
	va_end(ap);
	const std::wstring line = std::wstring(L"[shogobot-launch] ") + msg + L"\r\n";
	const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
	DWORD n;
	if (GetConsoleMode(out, &n)) {
		WriteConsoleW(out, line.c_str(), static_cast<DWORD>(line.size()), &n, nullptr);
		return;
	}
	char utf8[4096];
	const int bytes = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), utf8, sizeof utf8, nullptr, nullptr);
	WriteFile(out, utf8, bytes, &n, nullptr);
}

[[noreturn]] static void fail(const wchar_t *fmt, ...)
{
	wchar_t msg[1024];
	va_list ap;
	va_start(ap, fmt);
	_vsnwprintf_s(msg, _countof(msg), _TRUNCATE, fmt, ap);
	va_end(ap);
	say(L"%ls", msg);
	if (g_child)
		TerminateProcess(g_child, 1);
	DWORD pids[2];
	if (GetConsoleProcessList(pids, 2) == 1) { // double-clicked: the window closes with us
		say(L"Press Enter to close.");
		getchar();
	}
	exit(1);
}

static bool file_exists(const std::wstring &p)
{
	DWORD a = GetFileAttributesW(p.c_str());
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static std::wstring dir_of(const std::wstring &p)
{
	size_t s = p.find_last_of(L"\\/");
	return s == std::wstring::npos ? L"." : p.substr(0, s);
}

static std::wstring quote(const std::wstring &a)
{
	if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos)
		return a;
	std::wstring q = L"\"";
	for (wchar_t c : a) {
		if (c == L'"')
			q += L'\\';
		q += c;
	}
	return q + L"\"";
}

// GOG's install record of the game (product 1207658659).
static std::wstring registry_game()
{
	for (const wchar_t *k : {L"SOFTWARE\\GOG.com\\Games\\1207658659", L"SOFTWARE\\WOW6432Node\\GOG.com\\Games\\1207658659"}) {
		wchar_t buf[MAX_PATH] = L"";
		DWORD n = sizeof buf;
		if (!RegGetValueW(HKEY_LOCAL_MACHINE, k, L"path", RRF_RT_REG_SZ, nullptr, buf, &n) &&
		    file_exists(std::wstring(buf) + L"\\Shogo.exe"))
			return buf;
	}
	return {};
}

// What Shogo.exe passes to Client.exe for a multiplayer game (binary.md), without its advanced options.
static std::wstring play_arguments(const std::wstring &game)
{
	std::wstring args = L" -windowtitle Shogo -rez shogo.rez -rez sound.rez -rez Custom";
	for (const wchar_t *patch : {L"ShogoP", L"ShogoP2", L"ShogoP3", L"ShogoP4", L"ShogoP5", L"ShogoP6", L"ShogoP7", L"ShogoP8",
	                             L"ShogoP9", L"ShogoT", L"ShogoL"})
		if (file_exists(game + L"\\" + patch + L".rez"))
			args += std::wstring(L" -rez ") + patch + L".rez";
	return args + L" +multiplayer 1";
}

// Each start gets a fresh log; the last one is kept. Left alone while another game has it open.
static void rotate_log()
{
	wchar_t dir[MAX_PATH];
	const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH);
	if (!n || n >= MAX_PATH)
		return;
	const std::wstring log = std::wstring(dir) + L"\\shogobot\\shogobot";
	MoveFileExW((log + L".log").c_str(), (log + L".old.log").c_str(), MOVEFILE_REPLACE_EXISTING);
}

int wmain(int argc, wchar_t **argv)
{
	wchar_t self[MAX_PATH];
	if (!GetModuleFileNameW(nullptr, self, MAX_PATH))
		fail(L"GetModuleFileName failed");
	std::wstring dll = dir_of(self) + L"\\shogobot.dll";

	enum { PLAY, SHOGO, DEDICATED, CLIENT } mode = PLAY;
	std::wstring game, args;
	wchar_t env[MAX_PATH];
	if (GetEnvironmentVariableW(L"SHOGOBOT_GAME", env, MAX_PATH) - 1 < MAX_PATH - 1)
		game = env;
	if (GetEnvironmentVariableW(L"SHOGOBOT_DLL", env, MAX_PATH) - 1 < MAX_PATH - 1)
		dll = env;
	for (int i = 1; i < argc; i++) {
		std::wstring a = argv[i];
		if (a == L"--dedicated")
			mode = DEDICATED;
		else if (a == L"--client")
			mode = CLIENT;
		else if (a == L"--launcher")
			mode = SHOGO;
		else if (a == L"--game" && i + 1 < argc)
			game = argv[++i];
		else if (a == L"--bots" && i + 1 < argc)
			SetEnvironmentVariableW(L"SHOGOBOT_BOTS", argv[++i]);
		else if (a == L"--skill" && i + 1 < argc)
			SetEnvironmentVariableW(L"SHOGOBOT_SKILL", argv[++i]);
		else
			args += L" " + quote(a);
	}
	if (game.empty() && file_exists(dir_of(self) + L"\\Shogo.exe"))
		game = dir_of(self);
	if (game.empty())
		game = registry_game();
	if (game.empty())
		fail(L"game folder not found; pass --game DIR or set SHOGOBOT_GAME");
	if (mode == PLAY)
		args = play_arguments(game) + args;
	const wchar_t *exe_name = mode == DEDICATED ? L"ShogoSrv.exe" : mode == SHOGO ? L"Shogo.exe" : L"Client.exe";
	std::wstring exe = game + L"\\" + exe_name;
	if (!file_exists(exe))
		fail(L"%ls not found; pass --game DIR or set SHOGOBOT_GAME", exe.c_str());
	if (!file_exists(dll))
		fail(L"shogobot.dll not found (%ls)", dll.c_str());

	// The DLL reads this to know where it was loaded from when it follows Shogo.exe into client.exe.
	SetEnvironmentVariableW(L"SHOGOBOT_DLL", dll.c_str());

	rotate_log();
	std::wstring cmd = quote(exe) + args;
	STARTUPINFOW si = {sizeof si};
	PROCESS_INFORMATION pi = {};
	if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, game.c_str(),
	                    &si, &pi))
		fail(L"CreateProcess %ls failed (%lu)", exe.c_str(), GetLastError());
	g_child = pi.hProcess;
	say(L"started %ls (pid %lu, suspended)", exe_name, pi.dwProcessId);

	const char *what = "";
	DWORD err = sb_inject(pi.hProcess, dll.c_str(), &what);
	if (err)
		fail(L"injection failed at %hs (%lu); see %%LOCALAPPDATA%%\\shogobot\\shogobot.log", what, err);
	say(L"injected; resuming");
	ResumeThread(pi.hThread);
	CloseHandle(pi.hThread);
	WaitForSingleObject(pi.hProcess, INFINITE);
	DWORD code = 0;
	GetExitCodeProcess(pi.hProcess, &code);
	say(L"%ls exited (%lu)", exe_name, code);
	CloseHandle(pi.hProcess);
	return 0;
}
