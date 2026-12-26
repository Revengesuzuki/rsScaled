// aside <command...>: runs a command on a desktop of its own, which nobody sees. The look of a window is compared only between
// starts in which the same window is in front, so without this two runs beside each other would disturb each other.
#include <windows.h>

#include <cstdio>
#include <string>

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2)
        return 2;
    std::wstring name = L"rsscaled-" + std::to_wstring(GetCurrentProcessId());
    const HDESK desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop) {
        std::fprintf(stderr, "aside: no desktop, error %lu\n", GetLastError());
        return 2;
    }
    // The rest of the command line stays as it was given, with its quotes.
    std::wstring command = GetCommandLineW();
    command.erase(0, command[0] == L'"' ? command.find(L'"', 1) + 1 : command.find(L' '));
    command.erase(0, command.find_first_not_of(L' '));
    STARTUPINFOW start{};
    start.cb = sizeof start;
    start.lpDesktop = name.data();
    start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    start.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    start.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &start, &process)) {
        std::fprintf(stderr, "aside: could not start %ls, error %lu\n", argv[1], GetLastError());
        return 2;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 2;
    GetExitCodeProcess(process.hProcess, &code);
    return static_cast<int>(code);
}
