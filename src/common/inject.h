#pragma once
#include <windows.h>

// Load `dll` into a process started suspended, through LoadLibraryW in a remote thread.
// Returns 0 on success, else the Win32 error; `what` names the failed step.
DWORD sb_inject(HANDLE process, const wchar_t *dll, const char **what);
