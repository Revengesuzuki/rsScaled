// Loaded into the program under test. Waits for a signal, then writes down every window and every text.
#include "draw_watch.h"
#include "fake_scale.h"
#include "handle.h"
#include "hook.h"
#include "long_text.h"
#include "names.h"
#include "snapshot.h"
#include "utf8.h"

#include <cstdio>
#include <cwchar>
#include <string>

namespace {

std::wstring g_out;

std::wstring takeVariable(const wchar_t* name)
{
    std::wstring value(32768, L'\0');
    value.resize(GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size())));
    SetEnvironmentVariableW(name, nullptr);     // not for the programs this one starts
    return value;
}

std::wstring textOf(HWND window, const std::wstring& className)
{
    // What the user typed is none of our business.
    std::wstring lower = className;
    CharLowerW(lower.data());
    if (lower.find(L"edit") != std::wstring::npos)
        return {};
    DWORD_PTR length = 0;
    if (!SendMessageTimeoutW(window, WM_GETTEXTLENGTH, 0, 0, SMTO_ABORTIFHUNG, 500, &length) || !length || length > 4000)
        return {};
    std::wstring text(length + 1, L'\0');
    DWORD_PTR copied = 0;
    SendMessageTimeoutW(window, WM_GETTEXT, text.size(), reinterpret_cast<LPARAM>(text.data()), SMTO_ABORTIFHUNG, 500, &copied);
    text.resize(copied < text.size() ? copied : length);
    return text;
}

void writeRect(FILE* f, const RECT& r) { std::fprintf(f, "\t%ld\t%ld\t%ld\t%ld", r.left, r.top, r.right, r.bottom); }

void writeWindow(FILE* f, HWND window, HWND parent)
{
    wchar_t className[256] = L"";
    GetClassNameW(window, className, 256);
    RECT frame{}, client{};
    GetWindowRect(window, &frame);
    GetClientRect(window, &client);
    MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
    std::fprintf(f, "window\t%llu\t%llu\t%d\t%lu\t%lu\t%d", static_cast<unsigned long long>(numberOf(window)), static_cast<unsigned long long>(numberOf(parent)), parent ? GetDlgCtrlID(window) : 0,
        static_cast<unsigned long>(GetWindowLongW(window, GWL_STYLE)), static_cast<unsigned long>(GetWindowLongW(window, GWL_EXSTYLE)),
        GetWindowLongW(window, GWL_STYLE) & WS_VISIBLE ? 1 : 0);
    writeRect(f, frame);
    writeRect(f, client);
    const auto context = GetWindowDpiAwarenessContext(window);
    std::fprintf(f, "\t%d\t%u\t%s\t%s\n", static_cast<int>(GetAwarenessFromDpiAwarenessContext(context)), GetDpiForWindow(window),
        escapeField(toUtf8(className)).c_str(), escapeField(toUtf8(textOf(window, className))).c_str());
    std::wstring lower = className;
    CharLowerW(lower.data());
    if (lower == L"edit" || lower.starts_with(L"windowsforms10.edit."))
        measureField(window);
    for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        writeWindow(f, child, window);
}

template <class F> BOOL CALLBACK callForOwn(HWND window, LPARAM p)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId() && IsWindowVisible(window))
        (*reinterpret_cast<F*>(p))(window);
    return TRUE;
}

template <class F> void eachTopWindow(F f) { EnumWindows(&callForOwn<F>, reinterpret_cast<LPARAM>(&f)); }

// Has everything drawn again, so that nothing is left from before the last layout.
void redraw()
{
    forgetDrawing();
    eachTopWindow([](HWND w) { RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN); });
    long last = drawingCount();
    for (int quiet = 0, waited = 0; quiet < 500 && waited < 5000; quiet += 50, waited += 50) {
        Sleep(50);
        const long now = drawingCount();
        if (now != last)
            quiet = 0;
        last = now;
    }
}

// The work area of each monitor but the first
BOOL CALLBACK writeOther(HMONITOR monitor, HDC, LPRECT, LPARAM p)
{
    auto* const f = reinterpret_cast<FILE*>(p);
    MONITORINFO info{};
    info.cbSize = sizeof info;
    if (GetMonitorInfoW(monitor, &info) && !(info.dwFlags & MONITORINFOF_PRIMARY)) {
        std::fprintf(f, "other");
        writeRect(f, info.rcWork);
        std::fprintf(f, "\n");
    }
    return TRUE;
}

void writeSnapshot()
{
    watchGdiPlus();
    redraw();
    FILE* f = _wfopen(g_out.c_str(), L"wb");
    if (!f)
        return;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor);
    std::fprintf(f, "rsscaled 1\nwork");
    writeRect(f, monitor.rcWork);
    std::fprintf(f, "\nscreen");
    writeRect(f, monitor.rcMonitor);
    std::fprintf(f, "\n");
    EnumDisplayMonitors(nullptr, nullptr, writeOther, reinterpret_cast<LPARAM>(f));
    eachTopWindow([f](HWND w) { writeWindow(f, w, nullptr); });
    for (const DrawnText& d : drawing()) {
        std::fprintf(f, "drawn\t%llu", static_cast<unsigned long long>(numberOf(d.window)));
        writeRect(f, d.room);
        writeRect(f, d.ink);
        std::fprintf(f, "\t%u\t%d\t%s", d.flags, d.placed ? 1 : 0, escapeField(toUtf8(d.text)).c_str());
        for (const RECT& box : d.boxes)
            writeRect(f, box);
        std::fprintf(f, "\n");
    }
    for (const LongerText& t : madeLonger()) {
        std::fprintf(f, "longer\t%s\t%s", escapeField(toUtf8(t.before)).c_str(), escapeField(toUtf8(t.after)).c_str());
        std::fprintf(f, "\t%s\t%s\n", escapeField(toUtf8(t.tail)).c_str(), escapeField(toUtf8(t.added)).c_str());
    }
    std::fprintf(f, "end\n");
    std::fclose(f);     // without its last line the file is refused
}

// Remembers where the last access violation was. The program may handle it, but if it ends, this tells where.
LONG CALLBACK rememberCrash(EXCEPTION_POINTERS* e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION)
        return EXCEPTION_CONTINUE_SEARCH;
    const void* address = e->ExceptionRecord->ExceptionAddress;
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH] = L"unknown code";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(address), &module))
        GetModuleFileNameW(module, path, MAX_PATH);
    if (FILE* f = _wfopen((g_out + L".crash").c_str(), L"wb")) {
        std::fprintf(f, "%s+0x%llx", toUtf8(path).c_str(),
            static_cast<unsigned long long>(static_cast<const char*>(address) - reinterpret_cast<const char*>(module)));
        std::fclose(f);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

DWORD WINAPI worker(void*)
{
    // Real pixels, whatever the program itself sees.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HANDLE go = OpenEventW(SYNCHRONIZE, FALSE, eventName(L"go", GetCurrentProcessId()).c_str());
    const HANDLE done = OpenEventW(EVENT_MODIFY_STATE, FALSE, eventName(L"done", GetCurrentProcessId()).c_str());
    if (const HANDLE ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, eventName(L"ready", GetCurrentProcessId()).c_str())) {
        SetEvent(ready);
        CloseHandle(ready);
    }
    while (go && done && WaitForSingleObject(go, INFINITE) == WAIT_OBJECT_0) {
        writeSnapshot();
        SetEvent(done);     // also when nothing could be written, so that nobody waits for it
    }
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*)
{
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(module);
    g_out = takeVariable(outVariable);
    if (MH_Initialize() != MH_OK)
        return FALSE;
    AddVectoredExceptionHandler(0, rememberCrash);
    watchDrawing();
    if (const int dpi = _wtoi(takeVariable(dpiVariable).c_str()))
        fakeScale(static_cast<unsigned>(dpi));
    if (const int percent = _wtoi(takeVariable(longerVariable).c_str()))
        longerTexts(percent);
    CloseHandle(CreateThread(nullptr, 0, worker, nullptr, 0, nullptr));
    return TRUE;
}
