#include "common/inject.h"

#include <wchar.h>

DWORD sb_inject(HANDLE process, const wchar_t *dll, const char **what)
{
	SIZE_T bytes = (wcslen(dll) + 1) * sizeof(wchar_t);
	void *remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	DWORD err = 0, loaded = 0;

	*what = "VirtualAllocEx";
	if (!remote)
		return GetLastError();
	*what = "WriteProcessMemory";
	if (WriteProcessMemory(process, remote, dll, bytes, nullptr)) {
		// kernel32 is mapped at the same address in every process of a boot session (same bitness).
		auto loadlib = reinterpret_cast<LPTHREAD_START_ROUTINE>(
			reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW")));
		*what = "CreateRemoteThread";
		HANDLE thread = CreateRemoteThread(process, nullptr, 0, loadlib, remote, 0, nullptr);
		if (thread) {
			WaitForSingleObject(thread, INFINITE);
			GetExitCodeThread(thread, &loaded);
			CloseHandle(thread);
			*what = "LoadLibraryW in the game";
			err = loaded ? 0 : ERROR_DLL_INIT_FAILED;
		} else {
			err = GetLastError();
		}
	} else {
		err = GetLastError();
	}
	VirtualFreeEx(process, remote, 0, MEM_RELEASE);
	return err;
}
