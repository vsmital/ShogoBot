#include "dll/shogobot.h"

#include <string.h>

void *sb_hook_import(HMODULE module, const char *dll, const char *function, void *replacement)
{
	return sb_hook_import_ex(module, dll, function, 0, replacement);
}

void *sb_hook_import_ex(HMODULE module, const char *dll, const char *function, uint16_t ordinal, void *replacement)
{
	auto base = reinterpret_cast<uint8_t *>(module);
	auto dos = reinterpret_cast<IMAGE_DOS_HEADER *>(base);
	auto nt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(base + dos->e_lfanew);
	const IMAGE_DATA_DIRECTORY &dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (!dir.VirtualAddress)
		return nullptr;
	for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + dir.VirtualAddress); d->Name; d++) {
		if (_stricmp(reinterpret_cast<char *>(base + d->Name), dll))
			continue;
		auto names = reinterpret_cast<IMAGE_THUNK_DATA32 *>(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk
		                                                                                  : d->FirstThunk));
		auto iat = reinterpret_cast<IMAGE_THUNK_DATA32 *>(base + d->FirstThunk);
		for (; names->u1.AddressOfData; names++, iat++) {
			if (IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal)) {
				if (function || IMAGE_ORDINAL32(names->u1.Ordinal) != ordinal)
					continue;
			} else {
				auto ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(base + names->u1.AddressOfData);
				if (!function || strcmp(reinterpret_cast<char *>(ibn->Name), function))
					continue;
			}
			DWORD old;
			auto slot = reinterpret_cast<void **>(&iat->u1.Function);
			if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old))
				return nullptr;
			void *prev = InterlockedExchangePointer(slot, replacement);
			VirtualProtect(slot, sizeof *slot, old, &old);
			return prev;
		}
	}
	return nullptr;
}

bool sb_hook_call(HMODULE module, uint32_t at, uint32_t target, void *with)
{
	auto *call = reinterpret_cast<uint8_t *>(module) + at;
	int32_t to;
	memcpy(&to, call + 1, 4);
	if (call[0] != 0xe8 || call + 5 + to != reinterpret_cast<uint8_t *>(module) + target)
		return false;
	to = static_cast<int32_t>(static_cast<uint8_t *>(with) - (call + 5));
	DWORD old;
	if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old))
		return false;
	memcpy(call + 1, &to, 4);
	VirtualProtect(call, 5, old, &old);
	return true;
}
