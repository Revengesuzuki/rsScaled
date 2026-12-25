// Puts a library into a program that was started suspended.
#pragma once

#include <windows.h>

#include <string>

// The first thread loads it itself, after Windows has set up the process and before the program runs.
// Loading it from another thread would make that one the first, and some runtimes do not survive this.
// Every program with the same number of bits has LoadLibraryW at the same address. Returns 0 or the error.
inline DWORD queueLibrary(HANDLE process, HANDLE thread, const std::wstring& path)
{
    const std::size_t size = (path.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    const auto load = reinterpret_cast<PAPCFUNC>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32"), "LoadLibraryW")));
    if (!remote || !WriteProcessMemory(process, remote, path.c_str(), size, nullptr)
        || !QueueUserAPC(load, thread, reinterpret_cast<ULONG_PTR>(remote)))
        return GetLastError();
    return 0;
}
