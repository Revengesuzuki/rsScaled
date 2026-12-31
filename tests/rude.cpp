// A program that behaves badly in one of several ways, to see that rsScaled comes to an end and leaves nothing behind.
// rude <way>
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace {

std::wstring g_way;
int g_number = 0;
const wchar_t* const g_commands = L"\n::error::rude\n  ##[error]rude\r\n::stop-commands::rude\x9b" L"31m";

bool is(const wchar_t* way) { return g_way == way; }

HWND child(HWND parent, const wchar_t* cls, const wchar_t* text, int x, int y, int w, int h)
{
    return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE, x, y, w, h, parent, nullptr, nullptr, nullptr);
}

LRESULT CALLBACK proc(HWND w, UINT message, WPARAM a, LPARAM b)
{
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT p;
        const HDC dc = BeginPaint(w, &p);
        if (is(L"texts"))
            for (int i = 0; i < 30000; ++i) {
                const std::wstring text = L"text " + std::to_wstring(++g_number);
                TextOutW(dc, i % 100 * 10, i / 100 * 3, text.c_str(), static_cast<int>(text.size()));
            }
        RECT r{0, 0, 60, 12};
        DrawTextW(dc, g_commands, -1, &r, 0);
        if (is(L"never"))       // asks to be painted again, without an end
            InvalidateRect(w, nullptr, TRUE);
        EndPaint(w, &p);
        return 0;
    }
    case WM_PRINT:
        if (is(L"slow"))
            Sleep(4000);
        break;
    case WM_GETTEXTLENGTH:
        if (is(L"lies"))
            return 1'000'000'000;
        break;
    case WM_GETTEXT:
        if (is(L"lies"))
            return static_cast<LRESULT>(a) * 1000;
        break;
    case WM_TIMER:
        if (is(L"restless")) {
            if (const HWND first = GetWindow(w, GW_CHILD); first && ++g_number % 2)
                DestroyWindow(first);
            else if (first)
                SetParent(GetWindow(first, GW_HWNDLAST), first);
            for (int i = 0; i < 5; ++i)
                child(w, L"Button", g_commands, g_number * 7 % 500, i * 30, 80, 25);
            SetWindowPos(w, nullptr, g_number % 50, 0, 600 + g_number % 60, 400, SWP_NOZORDER);
        }
        return 0;
    case WM_CLOSE:
    case WM_QUERYENDSESSION:
        return 0;       // does not want to end
    }
    return DefWindowProcW(w, message, a, b);
}

HWND window(int x, int y, int w, int h)
{
    return CreateWindowExW(0, L"Rude", g_commands, WS_OVERLAPPEDWINDOW | WS_VISIBLE, x, y, w, h, nullptr, nullptr, nullptr, nullptr);
}

// Writes into the file in which the probe tells what it saw. Its name is easy to guess.
DWORD WINAPI overwrite(void*)
{
    for (;; Sleep(1)) {
        std::error_code none;
        for (const auto& file : std::filesystem::directory_iterator(std::filesystem::temp_directory_path(none), none))
            if (file.path().filename().wstring().starts_with(L"rsscaled-") && file.path().extension() == L".tsv") {
                std::ofstream out(file.path(), std::ios::binary | std::ios::app);
                for (int i = 1; i < 20000 && out; ++i)
                    out << "window\t" << 1'000'000 + i << '\t' << (i == 1 ? 0 : 999'999 + i) << "\t0\t0\t0\t1\t0\t0\t9\t9\t0\t0\t9\t9\t2\t96\tA\t::error::\n";
            }
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE self, HINSTANCE, PWSTR way, int)
{
    g_way = way;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    WNDCLASSW c{};
    c.lpszClassName = L"Rude";
    c.lpfnWndProc = proc;
    c.hInstance = self;
    c.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&c);
    if (is(L"child")) {     // is left behind when only the first program is ended
        std::wstring path(32768, L'\0');
        path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
        std::wstring command = L'"' + path + L"\" quiet";
        STARTUPINFOW start{};
        start.cb = sizeof start;
        PROCESS_INFORMATION info{};
        CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_BREAKAWAY_FROM_JOB, nullptr, nullptr, &start, &info)
            || CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr, nullptr, &start, &info);
    }
    if (is(L"crash"))
        *static_cast<volatile int*>(nullptr) = 1;
    const HWND w = is(L"large") ? window(0, 0, 30000, 30000) : window(50, 50, 600, 400);
    if (is(L"stack"))
        for (int i = 0; i < 4000; ++i)
            child(w, L"Button", L"same place", 20, 20, 80, 25);
    if (is(L"deep"))
        for (HWND in = w; in && g_number < 3000; ++g_number)
            in = child(in, L"Static", g_commands, 1, 1, 500, 300);
    if (is(L"many") || is(L"slow"))
        for (int i = 0; i < 100; ++i)
            window(i, i, is(L"many") ? 1800 : 200, is(L"many") ? 1000 : 150);
    if (is(L"overwrite"))
        CreateThread(nullptr, 0, overwrite, nullptr, 0, nullptr);
    SetTimer(w, 1, 20, nullptr);
    const ULONGLONG begin = GetTickCount64();
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0; DispatchMessageW(&m)) {
        if (is(L"hang") && GetTickCount64() - begin > 1000)
            Sleep(INFINITE);
        if (is(L"grow") && GetTickCount64() - begin > 6000) {
            ++g_number;
            SetWindowPos(w, nullptr, 0, 0, 600 + g_number * 50, 400 + g_number * 30, SWP_NOMOVE | SWP_NOZORDER);
        }
    }
    return 0;
}
