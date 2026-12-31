// Starts this program itself, and breaks what Windows seldom breaks, to see what the user is told then.
#include "hook.h"
#include "press.h"
#include "program.h"
#include "utf8.h"

#include <objbase.h>
#include <psapi.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {

int g_failed = 0;

void check(bool good, const char* what, int line)
{
    if (!good) {
        std::printf("program_tests.cpp:%d: %s\n", line, what);
        ++g_failed;
    }
}
#define CHECK(x) check(x, #x, __LINE__)

decltype(&AssignProcessToJobObject) realAssign;
decltype(&TerminateProcess) realTerminate;
decltype(&CoCreateInstance) realCreate;
bool g_refuse = false, g_slow = false;

BOOL WINAPI refuseJob(HANDLE job, HANDLE process)
{
    if (!g_refuse)
        return realAssign(job, process);
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

// Windows may change the last error in a call that works too.
BOOL WINAPI terminate(HANDLE process, UINT code)
{
    const BOOL done = realTerminate(process, code);
    if (g_refuse)
        SetLastError(ERROR_INVALID_HANDLE);
    return done;
}

HRESULT WINAPI createSlowly(REFCLSID cls, IUnknown* outer, DWORD context, REFIID id, void** out)
{
    if (g_slow)
        Sleep(12000);
    return realCreate(cls, outer, context, id, out);
}

std::wstring ownPath()
{
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    // Started by the test below: writes down what arrived, one argument in each line.
    if (argc > 2 && !wcscmp(argv[1], L"arguments")) {
        std::ofstream out(std::filesystem::path(argv[2]), std::ios::binary);
        for (int i = 3; i < argc; ++i)
            out << toUtf8(argv[i]) << '\n';
        return 0;
    }
    if (argc > 2 && !wcscmp(argv[1], L"end"))
        ExitProcess(static_cast<UINT>(std::stoll(argv[2])));
    if (argc > 1 && !wcscmp(argv[1], L"wait")) {
        Sleep(60000);
        return 0;
    }
    // Shows a window and then answers nobody any more
    if (argc > 1 && !wcscmp(argv[1], L"hang")) {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
        CreateWindowExW(0, L"Static", L"Hangs", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, nullptr, nullptr, nullptr, nullptr);
        MSG m;
        for (const ULONGLONG end = GetTickCount64() + 1000; GetTickCount64() < end; Sleep(10))
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
                DispatchMessageW(&m);
        Sleep(60000);
        return 0;
    }
    // Windows of a given size, more than fit into any memory when each is kept several times
    if (argc > 4 && !wcscmp(argv[1], L"windows")) {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
        for (int i = 0; i < _wtoi(argv[2]); ++i)
            CreateWindowExW(0, L"Static", L"One of many", WS_POPUP | WS_VISIBLE | SS_WHITERECT, i, i, _wtoi(argv[3]), _wtoi(argv[4]), nullptr, nullptr, nullptr, nullptr);
        for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;)
            DispatchMessageW(&m);
        return 0;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CHECK(MH_Initialize() == MH_OK && hook(L"kernel32", "AssignProcessToJobObject", &refuseJob, realAssign)
        && hook(L"kernel32", "TerminateProcess", &terminate, realTerminate) && hook(L"ole32", "CoCreateInstance", &createSlowly, realCreate));
    const std::string self = toUtf8(ownPath());

    // Every argument arrives as it was given.
    wchar_t folder[MAX_PATH + 1] = L"";
    GetTempPathW(MAX_PATH + 1, folder);
    const std::string file = toUtf8(std::wstring(folder) + L"rsscaled arguments " + std::to_wstring(GetCurrentProcessId()));
    const std::vector<std::string> given = {"plain", "two words", "", "a\\", "a b\\", "a b\\\\", "say \"hi\"", "\\\"", "a\\\\\"b", "tab\there", "%PATH%", "--strict", "ağ"};
    std::vector<std::string> arguments = {"arguments", file};
    arguments.insert(arguments.end(), given.begin(), given.end());
    {
        Program p;
        CHECK(p.startAlone(self, arguments).empty());
        for (int i = 0; i < 100 && !p.over(); ++i)
            Sleep(100);
        std::ifstream in(std::filesystem::path(fromUtf8(file)), std::ios::binary);
        const std::string got{std::istreambuf_iterator<char>(in), {}};
        std::string want;
        for (const std::string& a : given)
            want += a + '\n';
        if (got != want)
            std::printf("arrived:\n%s", got.c_str());
        CHECK(got == want);
    }
    DeleteFileW(fromUtf8(file).c_str());

    // Many programs end with -1 when something is missing. That is not a crash.
    for (const auto& [code, said] : {std::pair{"0", "code 0"}, {"-1", "code -1"}, {"-1073741819", "code -1073741819 (0xC0000005, a crash)"},
             {"-532462766", "code -532462766 (0xE0434352, a crash)"}}) {
        Program p;
        CHECK(p.startAlone(self, {"end", code}).empty());
        for (int i = 0; i < 100 && !p.over(); ++i)
            Sleep(100);
        const std::string e = p.waitForWindows(1000, 100);
        if (e != std::string("the program ended by itself with ") + said)
            std::printf("%s\n", e.c_str());
        CHECK(e == std::string("the program ended by itself with ") + said);
    }

    for (const char* batch : {"C:\\a folder\\start.bat", "start.CMD", "start.bat. ."}) {
        Program p;
        CHECK(p.startAlone(batch, {"&", "ver"}) == "a batch file cannot be checked, name the program that it starts");
    }

    // A program that cannot be watched is ended, and the report has the reason why it cannot.
    g_refuse = true;
    {
        Program p;
        const std::string e = p.startAlone(self, {"wait"});
        const bool good = e.starts_with("the program could not be put into a job: ") && e.ends_with("not supported");
        if (!good)
            std::printf("%s\n", e.c_str());
        for (int i = 0; i < 50 && !p.over(); ++i)       // Windows ends it a moment later
            Sleep(100);
        CHECK(good && p.over());
    }
    g_refuse = false;

    // A picture of a program that hangs is not worth waiting for ever.
    {
        Program p;
        CHECK(p.startAlone(self, {"hang"}).empty() && p.waitForWindows(10000, 1500).empty());
        TopWindows list = p.topWindows();
        CHECK(list.size() == 1);
        const HWND window = p.windows().empty() ? nullptr : p.windows().front();
        const Handle thread = own(CreateThread(nullptr, 0, [](void* w) -> DWORD {
            const HDC dc = CreateCompatibleDC(nullptr);
            PrintWindow(static_cast<HWND>(w), dc, 0);
            DeleteDC(dc);
            return 0; }, window, 0, nullptr));
        const ULONGLONG begin = GetTickCount64();
        p.photographAll(list, false);
        const ULONGLONG took = GetTickCount64() - begin;
        if (took > 20000)
            std::printf("the pictures took %llu ms\n", took);
        CHECK(took <= 20000);
        std::printf("PrintWindow has %s\n", WaitForSingleObject(thread.get(), 0) == WAIT_OBJECT_0 ? "returned" : "not returned");
    }

    // Pictures of a program with very many or very large windows must not take the memory from everything else.
    for (const std::vector<std::string>& arguments : {std::vector<std::string>{"windows", "60", "1200", "900"}, {"windows", "1", "12000", "9000"}}) {
        Program p;
        CHECK(p.startAlone(self, arguments).empty() && p.waitForWindows(20000, 1500).empty());
        TopWindows list = p.topWindows();
        CHECK(list.size() == std::stoul(arguments[1]));
        const auto peak = [] {
            PROCESS_MEMORY_COUNTERS m{};
            GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m);
            return m.PeakWorkingSetSize / 1'000'000;
        };
        p.photographAll(list, false);
        std::printf("%s windows of %sx%s: %d MB at most\n", arguments[1].c_str(), arguments[2].c_str(), arguments[3].c_str(), static_cast<int>(peak()));
        CHECK(peak() < 700);
        CHECK(list.empty() || !list.front().picture.empty() == (list.size() > 1));
    }

    // Nobody knows yet whether there is such a button.
    g_slow = true;
    const std::string e = press(GetCurrentProcessId(), "Save");
    if (e != "looking for \"Save\" took more than 10 seconds")
        std::printf("%s\n", e.c_str());
    CHECK(e == "looking for \"Save\" took more than 10 seconds");
    g_slow = false;
    CHECK(press(GetCurrentProcessId(), "Save") == "there is no element named \"Save\"");

    std::printf("%d wrong\n", g_failed);
    return g_failed != 0;
}
