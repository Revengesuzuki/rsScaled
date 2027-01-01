// Starts this program itself, and breaks what Windows seldom breaks, to see what the user is told then.
#include "hook.h"
#include "picture.h"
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
decltype(&GlobalMemoryStatusEx) realMemory;
bool g_refuse = false, g_slow = false;
DWORDLONG g_memory = 0;     // what the computer is said to have left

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

BOOL WINAPI memoryLeft(MEMORYSTATUSEX* m)
{
    const BOOL done = realMemory(m);
    if (g_memory)
        m->ullAvailPhys = g_memory;
    return done;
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
    // Windows that take their time for a picture, but never as long as one that hangs
    if (argc > 2 && !wcscmp(argv[1], L"slow")) {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
        WNDCLASSW c{};
        c.lpszClassName = L"Slow";
        c.lpfnWndProc = [](HWND w, UINT message, WPARAM a, LPARAM b) -> LRESULT {
            if (message == WM_PRINT || message == WM_PRINTCLIENT)
                Sleep(3000);
            return DefWindowProcW(w, message, a, b);
        };
        RegisterClassW(&c);
        for (int i = 0; i < _wtoi(argv[2]); ++i)
            CreateWindowExW(0, L"Slow", L"One of many", WS_POPUP | WS_VISIBLE, i, i, 100, 100, nullptr, nullptr, nullptr, nullptr);
        for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;)
            DispatchMessageW(&m);
        return 0;
    }
    // A label with the name of the button beside it, and a button that is the only one of its name. Ends when one is pressed.
    if (argc > 1 && !wcscmp(argv[1], L"names")) {
        WNDCLASSW c{};
        c.lpszClassName = L"Names";
        c.lpfnWndProc = [](HWND w, UINT message, WPARAM a, LPARAM b) -> LRESULT {
            if (message == WM_COMMAND)
                ExitProcess(LOWORD(a));
            return DefWindowProcW(w, message, a, b);
        };
        RegisterClassW(&c);
        const HWND w = CreateWindowExW(0, L"Names", L"Two names", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, nullptr, nullptr, nullptr, nullptr);
        const auto add = [w](const wchar_t* cls, const wchar_t* text, int y, int id) {
            CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE, 10, y, 120, 25, w, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        };
        add(L"Static", L"Options", 10, 5);
        add(L"Button", L"Options", 40, 6);
        add(L"Button", L"Save", 70, 7);
        add(L"Static", L"Only a label", 100, 8);
        for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;)
            DispatchMessageW(&m);
        return 0;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CHECK(MH_Initialize() == MH_OK && hook(L"kernel32", "AssignProcessToJobObject", &refuseJob, realAssign)
        && hook(L"kernel32", "TerminateProcess", &terminate, realTerminate) && hook(L"ole32", "CoCreateInstance", &createSlowly, realCreate)
        && hook(L"kernel32", "GlobalMemoryStatusEx", &memoryLeft, realMemory));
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

    // The same when they become large only after the first picture. Those cannot be compared any more.
    {
        Program p;
        CHECK(p.startAlone(self, {"windows", "60", "100", "80"}).empty() && p.waitForWindows(20000, 1500).empty());
        TopWindows list = p.topWindows();
        std::vector<HWND> windows = p.windows();
        CHECK(list.size() == 60);
        const Handle thread = own(CreateThread(nullptr, 0, [](void* all) -> DWORD {
            Sleep(200);
            for (const HWND w : *static_cast<std::vector<HWND>*>(all))
                SetWindowPos(w, nullptr, 0, 0, 2400, 1600, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0; }, &windows, 0, nullptr));
        PROCESS_MEMORY_COUNTERS m{};
        EmptyWorkingSet(GetCurrentProcess());
        GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m);
        p.photographAll(list, false);
        WaitForSingleObject(thread.get(), INFINITE);
        GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m);
        std::printf("60 windows that grow: %d MB at most\n", static_cast<int>(m.PeakWorkingSetSize / 1'000'000));
        CHECK(m.PeakWorkingSetSize < 700'000'000);
    }

    // When little memory is free, it is not taken for pictures.
    {
        Program p;
        CHECK(p.startAlone(self, {"windows", "1", "300", "200"}).empty() && p.waitForWindows(20000, 1500).empty());
        CHECK(p.windows().size() == 1 && !photograph(p.windows().front()).empty());
        g_memory = 1'000'000;
        CHECK(p.windows().size() == 1 && photograph(p.windows().front()).empty());
        g_memory = 0;
    }

    {
        Program p;
        CHECK(p.startAlone(self, {"slow", "40"}).empty() && p.waitForWindows(20000, 1500).empty());
        TopWindows list = p.topWindows();
        const ULONGLONG begin = GetTickCount64();
        p.photographAll(list, false);
        std::printf("%d slow windows took %llu ms\n", static_cast<int>(list.size()), GetTickCount64() - begin);
        CHECK(GetTickCount64() - begin < 60000);
    }

    // Nobody knows yet whether there is such a button.
    g_slow = true;
    const std::string e = press(GetCurrentProcessId(), "Save");
    if (e != "looking for \"Save\" took more than 10 seconds")
        std::printf("%s\n", e.c_str());
    CHECK(e == "looking for \"Save\" took more than 10 seconds");
    g_slow = false;
    CHECK(press(GetCurrentProcessId(), "Save") == "there is no element named \"Save\"");

    CHECK(numberOf(reinterpret_cast<HWND>(static_cast<LONG_PTR>(-2))) == 0xFFFFFFFE);
    // Wine does not find elements by their names.
    if (!GetProcAddress(GetModuleHandleW(L"ntdll"), "wine_get_version")) {
        for (const auto& [name, code] : {std::pair{"Options", "code 6"}, {"save", "code 7"}}) {
            Program p;
            CHECK(p.startAlone(self, {"names"}).empty() && p.waitForWindows(20000, 1000).empty());
            const std::string problem = press(p.id(), name);
            for (int i = 0; i < 50 && !p.over(); ++i)
                Sleep(100);
            const std::string end = p.over() ? p.waitForWindows(1000, 100) : "the program still runs";
            if (!problem.empty() || !end.ends_with(code))
                std::printf("%s: %s, %s\n", name, problem.c_str(), end.c_str());
            CHECK(problem.empty() && end.ends_with(code));
        }
        {
            Program p;
            CHECK(p.startAlone(self, {"names"}).empty() && p.waitForWindows(20000, 1000).empty());
            const std::string problem = press(p.id(), "Only a label");
            if (problem != "\"Only a label\" cannot be pressed")
                std::printf("a label: %s\n", problem.c_str());
        }
    }

    std::printf("%d wrong\n", g_failed);
    return g_failed != 0;
}
