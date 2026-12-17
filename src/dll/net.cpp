// Winsock calls of the engine (WSOCK32, imported by ordinal):
// - compat: an empty BindIP makes the engine bind to 255.255.255.255 (inet_addr("") is INADDR_NONE on
//   current Windows), so hosting fails with LT_CANTBINDTOPORT; we bind to INADDR_ANY instead, as old Winsock did.
// - test hook: SHOGOBOT_NETTRACE=1 logs socket, bind, ioctlsocket and WSAStartup.
#include "dll/shogobot.h"

#include <winsock.h>

namespace
{
using StartupFn = int(WINAPI *)(WORD, LPWSADATA);
using SocketFn = SOCKET(WINAPI *)(int, int, int);
using BindFn = int(WINAPI *)(SOCKET, const sockaddr *, int);
using IoctlFn = int(WINAPI *)(SOCKET, long, u_long *);
using LastErrorFn = int(WINAPI *)();

StartupFn g_startup;
SocketFn g_socket;
BindFn g_bind;
IoctlFn g_ioctl;
LastErrorFn g_last_error;

int err()
{
	return g_last_error ? g_last_error() : -1;
}

int WINAPI sb_startup(WORD v, LPWSADATA d)
{
	int r = g_startup(v, d);
	sb_log("net: WSAStartup(0x%x) -> %d", v, r);
	return r;
}

SOCKET WINAPI sb_socket(int af, int type, int proto)
{
	SOCKET s = g_socket(af, type, proto);
	sb_log("net: socket(%d, %d, %d) -> %d (error %d)", af, type, proto, (int)s, s == INVALID_SOCKET ? err() : 0);
	return s;
}

bool g_trace;

int WINAPI sb_bind(SOCKET s, const sockaddr *a, int n)
{
	sockaddr_in fixed;
	if (a && n >= (int)sizeof fixed && a->sa_family == AF_INET &&
	    reinterpret_cast<const sockaddr_in *>(a)->sin_addr.S_un.S_addr == INADDR_NONE) {
		fixed = *reinterpret_cast<const sockaddr_in *>(a);
		fixed.sin_addr.S_un.S_addr = INADDR_ANY;
		a = reinterpret_cast<const sockaddr *>(&fixed);
		sb_log("net: bind to 255.255.255.255 (empty BindIP) changed to 0.0.0.0");
	}
	static const int test_port = [] { // SHOGOBOT_PORT: a test server beside a running one
		char v[8];
		return GetEnvironmentVariableA("SHOGOBOT_PORT", v, sizeof v) - 1u < sizeof v - 1 ? atoi(v) : 0;
	}();
	sockaddr_in moved;
	if (test_port && a && n >= (int)sizeof moved && a->sa_family == AF_INET) {
		moved = *reinterpret_cast<const sockaddr_in *>(a);
		if (moved.sin_port == _byteswap_ushort(27888))
			moved.sin_port = _byteswap_ushort(static_cast<u_short>(test_port));
		a = reinterpret_cast<const sockaddr *>(&moved);
	}
	int r = g_bind(s, a, n);
	if (!g_trace && !r)
		return r;
	auto in = reinterpret_cast<const sockaddr_in *>(a);
	sb_log("net: bind(%d, %u.%u.%u.%u:%u) -> %d (error %d)", (int)s, in->sin_addr.S_un.S_un_b.s_b1,
	       in->sin_addr.S_un.S_un_b.s_b2, in->sin_addr.S_un.S_un_b.s_b3, in->sin_addr.S_un.S_un_b.s_b4,
	       (unsigned)(((in->sin_port & 0xff) << 8) | (in->sin_port >> 8)), r, r ? err() : 0);
	return r;
}

int WINAPI sb_ioctl(SOCKET s, long cmd, u_long *arg)
{
	int r = g_ioctl(s, cmd, arg);
	sb_log("net: ioctlsocket(%d, 0x%lx) -> %d (error %d)", (int)s, cmd, r, r ? err() : 0);
	return r;
}

template <class T> void hook(HMODULE m, uint16_t ordinal, T replacement, T *original, const char *name)
{
	*original = reinterpret_cast<T>(sb_hook_import_ex(m, "WSOCK32.dll", nullptr, ordinal, reinterpret_cast<void *>(replacement)));
	sb_log("net: %s (ordinal %u) %s", name, ordinal, *original ? "traced" : "NOT FOUND");
}
} // namespace

void sb_net_attach(HMODULE module, const char *what)
{
	g_trace = GetEnvironmentVariableW(L"SHOGOBOT_NETTRACE", nullptr, 0) != 0;
	g_last_error = reinterpret_cast<LastErrorFn>(GetProcAddress(LoadLibraryA("wsock32.dll"), "WSAGetLastError"));
	sb_log("net: %s bind fix%s", what, g_trace ? ", tracing" : "");
	hook(module, 2, sb_bind, &g_bind, "bind");
	if (!g_trace)
		return;
	hook(module, 115, sb_startup, &g_startup, "WSAStartup");
	hook(module, 23, sb_socket, &g_socket, "socket");
	hook(module, 12, sb_ioctl, &g_ioctl, "ioctlsocket");
}
