#include "dll/shogobot.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static HANDLE g_file = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION g_lock;
static char g_tag[32];

void sb_log_open()
{
	wchar_t path[MAX_PATH], exe[MAX_PATH];
	InitializeCriticalSection(&g_lock);
	if (GetModuleFileNameW(nullptr, exe, MAX_PATH)) {
		const wchar_t *base = wcsrchr(exe, L'\\');
		_snprintf_s(g_tag, sizeof g_tag, _TRUNCATE, "%ls", base ? base + 1 : exe);
	}
	DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
	if (!n || n > MAX_PATH - 32)
		return;
	wcscat_s(path, L"\\shogobot");
	CreateDirectoryW(path, nullptr);
	wcscat_s(path, L"\\shogobot.log");
	// Appended: Shogo.exe and the CLIENT.EXE it starts both write here.
	g_file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
	                     FILE_ATTRIBUTE_NORMAL, nullptr);
}

std::string sb_utf8(const wchar_t *text)
{
	char out[MAX_PATH * 3];
	return WideCharToMultiByte(CP_UTF8, 0, text, -1, out, sizeof out, nullptr, nullptr) ? out : "?";
}

void sb_log(const char *fmt, ...)
{
	char buf[1024];
	SYSTEMTIME t;
	GetLocalTime(&t);
	int n = _snprintf_s(buf, sizeof buf, _TRUNCATE, "%02d:%02d:%02d.%03d %s[%lu:%lu] ", t.wHour, t.wMinute,
	                    t.wSecond, t.wMilliseconds, g_tag, GetCurrentProcessId(), GetCurrentThreadId());
	va_list ap;
	va_start(ap, fmt);
	int m = _vsnprintf_s(buf + n, sizeof buf - n - 2, _TRUNCATE, fmt, ap);
	va_end(ap);
	n = m < 0 ? (int)strlen(buf) : n + m;
	buf[n++] = '\r';
	buf[n++] = '\n';
	OutputDebugStringA(buf);
	if (g_file == INVALID_HANDLE_VALUE)
		return;
	DWORD w;
	EnterCriticalSection(&g_lock);
	WriteFile(g_file, buf, n, &w, nullptr);
	LeaveCriticalSection(&g_lock);
}

void sb_log_hex(const char *what, const void *p, size_t len)
{
	const unsigned char *b = static_cast<const unsigned char *>(p);
	for (size_t off = 0; off < len; off += 16) {
		char hex[16 * 3 + 1] = {}, txt[17] = {};
		size_t n = len - off < 16 ? len - off : 16;
		for (size_t i = 0; i < n; ++i) {
			snprintf(hex + i * 3, 4, "%02x ", b[off + i]);
			txt[i] = b[off + i] >= 0x20 && b[off + i] < 0x7f ? static_cast<char>(b[off + i]) : '.';
		}
		sb_log("%s +%03zx: %-48s %s", what, off, hex, txt);
	}
}
