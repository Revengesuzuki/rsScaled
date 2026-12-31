// A harmless library with the name of one from Windows. It lies beside rsscaled.exe in one test and leaves an empty file when
// somebody loads it. It does nothing else.
#include <windows.h>

extern "C" __declspec(dllexport) HRESULT WINAPI DwmGetWindowAttribute(HWND, DWORD, void*, DWORD) { return E_NOTIMPL; }

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, void*)
{
    wchar_t file[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"PLANTED_MARK", file, MAX_PATH);
    if (reason == DLL_PROCESS_ATTACH && n && n < MAX_PATH) {
        const HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE)
            CloseHandle(f);
    }
    return TRUE;
}
