// stop <rsscaled.exe and its arguments...>: starts it, stops it in the middle as Ctrl+C does, and looks at what is left. With
// --mode real it waits until the scale of the display has changed. The program under test has to be one of the samples.
#include "handle.h"

#include <windows.h>

#include <shellscalingapi.h>
#include <tlhelp32.h>

#include <cstdio>
#include <filesystem>
#include <set>
#include <string>

namespace {

UINT scaleNow()
{
    UINT x = 0, y = 0;
    GetDpiForMonitor(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), MDT_EFFECTIVE_DPI, &x, &y);
    return x;
}

std::set<std::wstring> filesOfOurs()
{
    std::set<std::wstring> names;
    for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::temp_directory_path()))
        if (entry.path().filename().wstring().starts_with(L"rsscaled-") && entry.path().extension() == L".tsv")
            names.insert(entry.path().filename().wstring());
    return names;
}

int programs(const std::wstring& name)
{
    PROCESSENTRY32W p{};
    p.dwSize = sizeof p;
    int n = 0;
    const Handle all = own(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    for (BOOL more = Process32FirstW(all.get(), &p); more; more = Process32NextW(all.get(), &p))
        n += !lstrcmpiW(p.szExeFile, name.c_str());
    return n;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3)
        return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!GetConsoleOutputCP())
        AllocConsole();     // the signal goes through a console
    std::wstring command;
    bool real = false;
    for (int i = 1; i < argc; ++i) {
        command += L'"' + std::wstring(argv[i]) + L"\" ";
        real |= !wcscmp(argv[i], L"real");
    }
    const std::wstring sample = std::filesystem::path(argv[argc - 1]).filename().wstring();
    const UINT scale = scaleNow(), page = GetConsoleOutputCP();
    const int width = GetSystemMetrics(SM_CXSCREEN), height = GetSystemMetrics(SM_CYSCREEN);
    const auto files = filesOfOurs();
    const int before = programs(sample);

    STARTUPINFOW start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &start, &info))
        return 2;
    const Handle process = own(info.hProcess), thread = own(info.hThread);
    const auto inTheMiddle = [&] { return programs(sample) > before && filesOfOurs() != files && (!real || scaleNow() != scale); };
    bool seen = false;
    for (int i = 0; i < 600 && !seen && WaitForSingleObject(process.get(), 100) == WAIT_TIMEOUT; ++i)
        seen = inTheMiddle();
    if (!seen) {
        std::printf("it was not in the middle at any time, %d programs, %d files\n", programs(sample), static_cast<int>(filesOfOurs().size()));
        TerminateProcess(process.get(), 2);
        return 2;
    }
    if (!GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, info.dwProcessId)) {
        std::printf("no signal could be sent, error %lu\n", GetLastError());
        TerminateProcess(process.get(), 2);
        return 2;
    }
    const ULONGLONG begin = GetTickCount64();
    DWORD code = 0;
    if (WaitForSingleObject(process.get(), 20000) != WAIT_OBJECT_0)
        TerminateProcess(process.get(), 99);
    const ULONGLONG took = GetTickCount64() - begin;
    GetExitCodeProcess(process.get(), &code);
    Sleep(2000);
    const int left = programs(sample) - before, more = static_cast<int>(filesOfOurs().size() - files.size());
    std::printf("stopped with %lu after %llu ms: %d programs and %d files left, scale %u, before %u, code page %u, before %u, screen %dx%d, before %dx%d\n", code, took, left, more,
        scaleNow(), scale, GetConsoleOutputCP(), page, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), width, height);
    return code != 2 || left || more || GetSystemMetrics(SM_CXSCREEN) != width || GetSystemMetrics(SM_CYSCREEN) != height || scaleNow() != scale || GetConsoleOutputCP() != page;
}
