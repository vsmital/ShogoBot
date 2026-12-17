#include "dll/shogobot.h"

#include <bcrypt.h>
#include <string.h>

// Documentation/engine/binary.md records each build; shell offsets in shell.cpp hold for these.
static const char *const g_object_builds[] = {
	"43ccc209c2a90758ed3163bc9a05e5efe6fa5171943cefe8eb6efcc0fb0558ce", // 2.2, GOG (shogo-43ccc209)
};

bool sb_sha256_module(HMODULE module, char hex[65])
{
	wchar_t path[MAX_PATH];
	hex[0] = 0;
	if (!GetModuleFileNameW(module, path, MAX_PATH))
		return false;
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
	                       OPEN_EXISTING, 0, nullptr);
	if (f == INVALID_HANDLE_VALUE)
		return false;
	BCRYPT_ALG_HANDLE alg = nullptr;
	BCRYPT_HASH_HANDLE h = nullptr;
	static unsigned char buf[1 << 16];
	unsigned char d[32];
	DWORD got;
	bool ok = false;
	if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
	    BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
		while (ReadFile(f, buf, sizeof buf, &got, nullptr) && got)
			BCryptHashData(h, buf, got, 0);
		ok = BCryptFinishHash(h, d, 32, 0) == 0;
	}
	if (h)
		BCryptDestroyHash(h);
	if (alg)
		BCryptCloseAlgorithmProvider(alg, 0);
	CloseHandle(f);
	for (int i = 0; ok && i < 32; i++)
		wsprintfA(hex + 2 * i, "%02x", d[i]);
	return ok;
}

int sb_object_build(HMODULE module)
{
	char hex[65];
	if (!sb_sha256_module(module, hex))
		return -1;
	for (int i = 0; i < (int)(sizeof g_object_builds / sizeof *g_object_builds); i++)
		if (!strcmp(hex, g_object_builds[i]))
			return i;
	sb_log("object module %p: unknown build sha256 %s; shogobot stays inert", (void *)module, hex);
	return -1;
}
