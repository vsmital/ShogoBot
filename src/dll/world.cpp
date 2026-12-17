// The running world's name, read from the engine's server manager (Documentation/engine/clients.md).
// server.dll (ShogoSrv.exe) and Client.exe hold two copies of the same server code.
#include "dll/shogobot.h"

#include <string.h>

namespace
{
struct ServerCode {
	const char *sha256;
	uint32_t server_mgr; // RVA of g_pServerMgr
};
constexpr ServerCode kServers[] = {
	{"e329a70272be94afea8771789be41f56a3295a785452e8f4611954f65353179f", 0x4e570}, // server.dll 2.2
	{"91e04691dc604f23148ddc3c3ecd4b51d495cb0ee9a62e5ef1300a0ba11040e4", 0x8c6a8}, // Client.exe 2.2
};
constexpr int kWorldFile = 0x1a4; // manager: file record of the world; [record] = entry, entry+0x16 = path

void **g_mgr;
} // namespace

void sb_world_attach(HMODULE server_module)
{
	char hex[65];
	if (g_mgr || !sb_sha256_module(server_module, hex))
		return;
	for (const ServerCode &s : kServers)
		if (!strcmp(hex, s.sha256)) {
			g_mgr = reinterpret_cast<void **>(reinterpret_cast<uint8_t *>(server_module) + s.server_mgr);
			return;
		}
	sb_log("server code build %s unknown: no bots", hex);
}

void *sb_server_mgr()
{
	return g_mgr ? *g_mgr : nullptr;
}

bool sb_world_name(char *out, size_t n)
{
	out[0] = 0;
	if (!g_mgr || !*g_mgr)
		return false;
	void *rec = *reinterpret_cast<void **>(static_cast<uint8_t *>(*g_mgr) + kWorldFile);
	if (!rec || !*static_cast<void **>(rec))
		return false;
	strncpy_s(out, n, *static_cast<const char **>(rec) + 0x16, _TRUNCATE);
	return out[0] != 0;
}

bool sb_world_on_foot(const char *name)
{
	const char *base = name;
	for (const char *p = name; *p; p++)
		if (*p == '\\' || *p == '/')
			base = p + 1;
	char dir[16] = "";
	if (base - name < 6)
		return false;
	strncpy_s(dir, base - 6, 5);
	return !_stricmp(dir, "multi") && !_strnicmp(base, "OF_", 3);
}
