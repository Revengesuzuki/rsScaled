// Tells this process that the display has another scale, and asks Windows for everything that depends on it.
#include "fake_scale.h"
#include "hook.h"

#include <windows.h>
#include <commctrl.h>
#include <prsht.h>
#include <shellscalingapi.h>
#include <uxtheme.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {

int g_failed = 0;
const bool g_wine = GetProcAddress(GetModuleHandleW(L"ntdll"), "wine_get_version") != nullptr;

void check(bool good, const char* what, int line)
{
    if (!good) {
        std::printf("fake_tests.cpp:%d: %s\n", line, what);
        ++g_failed;
    }
}
#define CHECK(x) check(x, #x, __LINE__)

UINT g_real, g_fake;

int grown(int pixels) { return MulDiv(pixels, static_cast<int>(g_fake), static_cast<int>(g_real)); }

LONG heightOf(HGDIOBJ font)
{
    LOGFONTW f{};
    return GetObjectW(font, sizeof f, &f) ? f.lfHeight : 0;
}

LONG fontOf(HWND window) { return heightOf(reinterpret_cast<HGDIOBJ>(SendMessageW(window, WM_GETFONT, 0, 0))); }

// What a program can ask for without naming a scale
struct Answers {
    UINT system, window, x, y;
    int caps[2], paper[2], pixels, icon, caption, screen[2];
    LONG message, status, icons, title, gui;
    NONCLIENTMETRICSW metrics;

    explicit Answers(HWND w)
    {
        system = GetDpiForSystem();
        window = GetDpiForWindow(w);
        GetDpiForMonitor(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY), MDT_EFFECTIVE_DPI, &x, &y);
        const HDC dc = GetDC(nullptr), file = CreateMetaFileW(nullptr);
        for (int i = 0; i < 2; ++i) {
            caps[i] = GetDeviceCaps(dc, i ? LOGPIXELSY : LOGPIXELSX);
            paper[i] = GetDeviceCaps(file, i ? LOGPIXELSY : LOGPIXELSX);
            screen[i] = GetSystemMetrics(i ? SM_CYSCREEN : SM_CXSCREEN);
        }
        pixels = GetDeviceCaps(dc, HORZRES);
        DeleteMetaFile(CloseMetaFile(file));
        ReleaseDC(nullptr, dc);
        icon = GetSystemMetrics(SM_CXICON);
        caption = GetSystemMetrics(SM_CYCAPTION);
        metrics = {};
        metrics.cbSize = sizeof metrics;
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
        message = metrics.lfMessageFont.lfHeight;
        status = metrics.lfStatusFont.lfHeight;
        ICONMETRICSW i{};
        i.cbSize = sizeof i;
        SystemParametersInfoW(SPI_GETICONMETRICS, sizeof i, &i, 0);
        icons = i.lfFont.lfHeight;
        LOGFONTW f{};
        SystemParametersInfoW(SPI_GETICONTITLELOGFONT, sizeof f, &f, 0);
        title = f.lfHeight;
        gui = heightOf(GetStockObject(DEFAULT_GUI_FONT));
    }
};

// The room beside the taskbar, asked in every way there is
struct Work {
    RECT screen{}, room[4]{};
    int client[2], maximized[2];

    Work()
    {
        const HMONITOR primary = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFOEXW w{};
        w.cbSize = sizeof w;
        MONITORINFO a{};
        a.cbSize = sizeof a;
        CHECK(GetMonitorInfoW(primary, &w) && w.szDevice[0] && GetMonitorInfoA(primary, &a) && EqualRect(&w.rcMonitor, &a.rcMonitor));
        screen = w.rcMonitor;
        room[0] = w.rcWork;
        room[1] = a.rcWork;
        CHECK(SystemParametersInfoW(SPI_GETWORKAREA, 0, &room[2], 0) && SystemParametersInfoA(SPI_GETWORKAREA, 0, &room[3], 0));
        for (int i = 0; i < 2; ++i) {
            client[i] = GetSystemMetrics(i ? SM_CYFULLSCREEN : SM_CXFULLSCREEN);
            maximized[i] = GetSystemMetrics(i ? SM_CYMAXIMIZED : SM_CXMAXIMIZED);
        }
    }
};

LRESULT CALLBACK leastSize(HWND w, UINT message, WPARAM a, LPARAM b)
{
    if (message != WM_GETMINMAXINFO)
        return DefWindowProcW(w, message, a, b);
    reinterpret_cast<MINMAXINFO*>(b)->ptMinTrackSize = {200, 100};
    return 0;
}

LRESULT CALLBACK ownSize(HWND w, UINT message, WPARAM a, LPARAM b)
{
    if (message != WM_GETMINMAXINFO)
        return DefWindowProcW(w, message, a, b);
    auto& m = *reinterpret_cast<MINMAXINFO*>(b);
    m.ptMaxSize = {500, 400};
    m.ptMaxPosition = {30, 50};
    return DefWindowProcW(w, message, a, b);
}

// A window that covers the taskbar on purpose, and then asks for the rest.
LRESULT CALLBACK wholeScreen(HWND w, UINT message, WPARAM a, LPARAM b)
{
    if (message == WM_GETMINMAXINFO) {
        auto& m = *reinterpret_cast<MINMAXINFO*>(b);
        m.ptMaxSize = {GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        m.ptMaxPosition = {0, 0};
    }
    return DefWindowProcW(w, message, a, b);
}

LRESULT CALLBACK frameW(HWND w, UINT message, WPARAM a, LPARAM b) { return DefFrameProcW(w, nullptr, message, a, b); }
LRESULT CALLBACK frameA(HWND w, UINT message, WPARAM a, LPARAM b) { return DefFrameProcA(w, nullptr, message, a, b); }

// What Windows makes of a window when the program names no size for it, and when it fills the screen.
struct Sizes {
    RECT without, placed, named, maximized;

    Sizes(bool unicode, WNDPROC proc, DWORD style = WS_OVERLAPPEDWINDOW, HWND parent = nullptr)
    {
        static int count;
        const HINSTANCE module = GetModuleHandleW(nullptr);
        const std::wstring wide = L"sizes" + std::to_wstring(count++);
        const std::string narrow(wide.begin(), wide.end());
        if (unicode) {
            WNDCLASSW c{};
            c.lpfnWndProc = proc;
            c.hInstance = module;
            c.lpszClassName = wide.c_str();
            c.cbWndExtra = DLGWINDOWEXTRA;
            RegisterClassW(&c);
        } else {
            WNDCLASSA c{};
            c.lpfnWndProc = proc;
            c.hInstance = module;
            c.lpszClassName = narrow.c_str();
            c.cbWndExtra = DLGWINDOWEXTRA;
            RegisterClassA(&c);
        }
        const auto make = [&](DWORD more, int x, int w, int h) {
            RECT r{};
            const HWND made = unicode ? CreateWindowExW(0, wide.c_str(), L"", style | more, x, 0, w, h, parent, nullptr, module, nullptr)
                                      : CreateWindowExA(0, narrow.c_str(), "", style | more, x, 0, w, h, parent, nullptr, module, nullptr);
            GetWindowRect(made, &r);
            DestroyWindow(made);
            return r;
        };
        without = make(0, CW_USEDEFAULT, CW_USEDEFAULT, 0);
        placed = make(0, 0, CW_USEDEFAULT, 0);
        named = make(0, 0, 640, 480);
        maximized = make(WS_MAXIMIZE, 0, 640, 480);
    }
};

struct AllSizes {
    std::vector<std::pair<const char*, Sizes>> follow, stay;

    explicit AllSizes(HWND window)
    {
        follow = {{"window", {true, DefWindowProcW}}, {"window for ANSI text", {false, DefWindowProcA}}, {"dialog", {true, DefDlgProcW}},
            {"dialog for ANSI text", {false, DefDlgProcA}}, {"frame", {true, frameW}}, {"frame for ANSI text", {false, frameA}},
            {"window without a frame to pull", {true, DefWindowProcW, WS_OVERLAPPED | WS_CAPTION | WS_MAXIMIZEBOX}},
            {"popup with a caption", {true, DefWindowProcW, WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MAXIMIZEBOX}}};
        // The last one answers by itself, so the call that would have the other work area never comes.
        stay = {{"window with its own size", {true, ownSize}}, {"window over the taskbar", {true, wholeScreen}},
            {"window without a caption", {true, DefWindowProcW, WS_POPUP | WS_THICKFRAME | WS_MAXIMIZEBOX}},
            {"window without the button", {true, DefWindowProcW, WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX}},
            {"window inside", {true, DefWindowProcW, WS_CHILD | WS_CAPTION | WS_MAXIMIZEBOX, window}},
            {"window with a least size", {true, leastSize}}};
    }
};

void print(const char* what, const char* when, const RECT& r, const RECT& want)
{
    std::printf("%s, %s: %ld %ld %ld %ld, should be %ld %ld %ld %ld\n", what, when, r.left, r.top, r.right, r.bottom, want.left, want.top, want.right, want.bottom);
}

void sizesOfWindows(const Work& before, const AllSizes& windows, HWND window)
{
    const RECT &s = before.screen, &b = before.room[0];
    const RECT work{s.left + grown(b.left - s.left), s.top + grown(b.top - s.top), s.right - grown(s.right - b.right), s.bottom - grown(s.bottom - b.bottom)};
    const AllSizes now(window);
    for (std::size_t i = 0; i < now.follow.size(); ++i) {
        const auto& [name, got] = now.follow[i];
        const Sizes& old = windows.follow[i].second;
        // The borders are drawn by Windows and stay outside.
        RECT full{old.maximized.left - b.left + work.left, old.maximized.top - b.top + work.top, old.maximized.right - b.right + work.right, old.maximized.bottom - b.bottom + work.bottom};
        // Windows leaves room below for a minimized window. Wine does not.
        const auto quarters = [](LONG now, LONG before) { return now * 3 / 4 - before * 3 / 4; };
        const long high = b.bottom - b.top, less = g_wine ? (work.bottom - work.top) * 3 / 4 - (work.bottom - work.top - GetSystemMetricsForDpi(SM_CYMINIMIZED, g_real)) * 3 / 4 : 0;
        RECT part{got.without.left, got.without.top, got.without.left + old.without.right - old.without.left + quarters(work.right - work.left, b.right - b.left),
            got.without.top + old.without.bottom - old.without.top + quarters(work.bottom - work.top, high) - less};
        if (!std::strcmp(name, "popup with a caption"))     // Windows chooses no size for one
            part = old.without;
        // With a place but no size the place stays. The size goes to a right end that is further away for each window.
        CHECK(got.placed.left == old.placed.left && got.placed.top == old.placed.top);
        // Windows does not take a size that covers the work area.
        if (!g_wine && full.right - full.left >= b.right - b.left && full.bottom - full.top >= high)
            full = old.maximized;
        const RECT *const pairs[][2] = {{&got.without, &part}, {&got.named, &old.named}, {&got.maximized, &full}};
        for (int k = 0; k < 3; ++k) {
            const bool good = EqualRect(pairs[k][0], pairs[k][1]);
            if (!good)
                print(name, k ? k == 1 ? "size named" : "maximized" : "no size named", *pairs[k][0], *pairs[k][1]);
            CHECK(good);
        }
    }
    for (std::size_t i = 0; i < now.stay.size(); ++i) {
        const auto& [name, got] = now.stay[i];
        const Sizes& old = windows.stay[i].second;
        const bool sized = !std::strcmp(name, "window without a caption") || !std::strcmp(name, "window inside");
        if (!EqualRect(&got.maximized, &old.maximized))
            print(name, "maximized", got.maximized, old.maximized);
        CHECK(EqualRect(&got.maximized, &old.maximized) && EqualRect(&got.named, &old.named));
        CHECK(!sized || (EqualRect(&got.without, &old.without) && EqualRect(&got.placed, &old.placed)));
    }
}

void workArea(const Work& before)
{
    const Work after;
    const RECT& s = before.screen;
    CHECK(EqualRect(&after.screen, &s));
    for (int i = 0; i < 4; ++i) {
        const RECT& b = before.room[i];
        const RECT want{s.left + grown(b.left - s.left), s.top + grown(b.top - s.top), s.right - grown(s.right - b.right), s.bottom - grown(s.bottom - b.bottom)};
        const RECT& got = after.room[i];
        if (!EqualRect(&got, &want))
            std::printf("work area %d: %ld %ld %ld %ld, should be %ld %ld %ld %ld\n", i, got.left, got.top, got.right, got.bottom, want.left, want.top, want.right, want.bottom);
        CHECK(EqualRect(&got, &want));
    }
    // The caption is above the room inside, the borders are outside of the screen.
    const auto part = [](int index) { return GetSystemMetricsForDpi(index, g_fake); };
    const int width = after.room[0].right - after.room[0].left, height = after.room[0].bottom - after.room[0].top;
    CHECK(after.client[0] == width && after.client[1] == height - part(SM_CYCAPTION));
    CHECK(after.maximized[0] == width + 2 * (part(SM_CXSIZEFRAME) + part(SM_CXPADDEDBORDER)));
    CHECK(after.maximized[1] == height + 2 * (part(SM_CYSIZEFRAME) + part(SM_CXPADDEDBORDER)));

    MONITORINFO wrong{};        // Windows refuses this size, and nothing may be written
    wrong.cbSize = 12;
    wrong.rcWork.right = -1;
    CHECK(!GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &wrong) && wrong.rcWork.right == -1);
    CHECK(!GetMonitorInfoA(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &wrong) && wrong.rcWork.right == -1);
}

// Programs built for older versions of Windows pass a structure without its last number.
void shortStructure()
{
    struct {
        NONCLIENTMETRICSW metrics;
        unsigned char behind[8];
    } room;
    std::memset(&room, 0x5A, sizeof room);
    constexpr UINT size = offsetof(NONCLIENTMETRICSW, iPaddedBorderWidth);
    room.metrics.cbSize = size;
    NONCLIENTMETRICSW full{};
    full.cbSize = sizeof full;
    CHECK(SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof full, &full, 0, g_fake));
    CHECK(SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, size, &room.metrics, 0));
    CHECK(room.metrics.cbSize == size && room.metrics.iPaddedBorderWidth == 0x5A5A5A5A && room.behind[0] == 0x5A);
    CHECK(room.metrics.lfMessageFont.lfHeight == full.lfMessageFont.lfHeight && room.metrics.iCaptionHeight == full.iCaptionHeight);

    ICONMETRICSW wrong{};       // Windows refuses this size, and nothing may be written
    wrong.cbSize = 12;
    wrong.iHorzSpacing = -1;
    CHECK(!SystemParametersInfoW(SPI_GETICONMETRICS, 12, &wrong, 0) && wrong.iHorzSpacing == -1);
}

// The functions for ANSI text give the same sizes, and the names of the fonts.
bool same(const LOGFONTA& a, const LOGFONTW& w)
{
    wchar_t name[LF_FACESIZE] = L"";
    MultiByteToWideChar(CP_ACP, 0, a.lfFaceName, -1, name, LF_FACESIZE);
    return !std::memcmp(&a, &w, offsetof(LOGFONTA, lfFaceName)) && !lstrcmpW(name, w.lfFaceName);
}

void ansi()
{
    NONCLIENTMETRICSW w{};
    w.cbSize = sizeof w;
    CHECK(SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof w, &w, 0));
    for (const UINT size : {static_cast<UINT>(sizeof(NONCLIENTMETRICSA)), static_cast<UINT>(offsetof(NONCLIENTMETRICSA, iPaddedBorderWidth))}) {
        NONCLIENTMETRICSA a;
        std::memset(&a, 0x5A, sizeof a);
        a.cbSize = size;
        CHECK(SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, size, &a, 0) && a.cbSize == size);
        CHECK(a.iBorderWidth == w.iBorderWidth && a.iScrollWidth == w.iScrollWidth && a.iScrollHeight == w.iScrollHeight);
        CHECK(a.iCaptionWidth == w.iCaptionWidth && a.iCaptionHeight == w.iCaptionHeight && same(a.lfCaptionFont, w.lfCaptionFont));
        CHECK(a.iSmCaptionWidth == w.iSmCaptionWidth && a.iSmCaptionHeight == w.iSmCaptionHeight && same(a.lfSmCaptionFont, w.lfSmCaptionFont));
        CHECK(a.iMenuWidth == w.iMenuWidth && a.iMenuHeight == w.iMenuHeight && same(a.lfMenuFont, w.lfMenuFont));
        CHECK(same(a.lfStatusFont, w.lfStatusFont) && same(a.lfMessageFont, w.lfMessageFont));
        CHECK(a.iPaddedBorderWidth == (size == sizeof a ? w.iPaddedBorderWidth : 0x5A5A5A5A));
    }
    ICONMETRICSW icons{};
    ICONMETRICSA iconsA{};
    icons.cbSize = sizeof icons;
    iconsA.cbSize = sizeof iconsA;
    CHECK(SystemParametersInfoW(SPI_GETICONMETRICS, sizeof icons, &icons, 0) && SystemParametersInfoA(SPI_GETICONMETRICS, sizeof iconsA, &iconsA, 0));
    CHECK(iconsA.iHorzSpacing == icons.iHorzSpacing && iconsA.iVertSpacing == icons.iVertSpacing && iconsA.iTitleWrap == icons.iTitleWrap && same(iconsA.lfFont, icons.lfFont));
    LOGFONTW title{};
    LOGFONTA titleA{};
    CHECK(SystemParametersInfoW(SPI_GETICONTITLELOGFONT, sizeof title, &title, 0) && SystemParametersInfoA(SPI_GETICONTITLELOGFONT, sizeof titleA, &titleA, 0));
    CHECK(same(titleA, title));
    ICONMETRICSA wrong{};
    wrong.cbSize = 12;
    wrong.iHorzSpacing = -1;
    CHECK(!SystemParametersInfoA(SPI_GETICONMETRICS, 12, &wrong, 0) && wrong.iHorzSpacing == -1);
}

LONG g_font, g_next;    // of the last dialog, and of a font of the same height that it made for itself

INT_PTR CALLBACK dialogProc(HWND dialog, UINT message, WPARAM, LPARAM modal)
{
    if (message != WM_INITDIALOG)
        return FALSE;
    g_font = fontOf(dialog);
    LOGFONTW f{};
    f.lfHeight = -static_cast<LONG>(modal >> 1);
    const HFONT font = CreateFontIndirectW(&f);
    g_next = heightOf(font);
    DeleteObject(font);
    if (modal & 1)
        EndDialog(dialog, 1);
    return TRUE;
}

// A dialog without controls, with or without a menu, which has a number, and the name of a class
std::vector<WORD> form(bool extended, int points, int parts, const wchar_t* title)
{
    const DWORD style = WS_POPUP | WS_CAPTION | (points ? DS_SETFONT : 0);
    std::vector<WORD> t;
    if (extended)
        t = {1, 0xFFFF, 0, 0, 0, 0};
    t.insert(t.end(), {LOWORD(style), HIWORD(style)});
    if (!extended)
        t.insert(t.end(), {0, 0});
    t.insert(t.end(), {0, 0, 0, 100, 40});
    const auto text = [&](const std::wstring& s) { t.insert(t.end(), s.c_str(), s.c_str() + s.size() + 1); };
    if (parts & 1)
        t.insert(t.end(), {0xFFFF, 7});
    else
        text(L"");
    text(parts & 2 ? L"#32770" : L"");
    text(title);
    if (points) {
        t.push_back(static_cast<WORD>(points));
        if (extended)
            t.insert(t.end(), {400, 0});
        text(L"Tahoma");
    } else {
        t.push_back(12);        // not a part of the dialog, although it looks like the size of a font
    }
    t.resize(t.size() + 8);
    return t;
}

// Each way to open a dialog gives it a font for the other scale, and only the dialog.
void dialogs()
{
    const HINSTANCE m = GetModuleHandleW(nullptr);
    const auto expect = [](int points, int line, const char* what) {
        check(g_font == -MulDiv(points, static_cast<int>(g_fake), 72), what, line);
        // Wine asks for the scale when it makes the font of a dialog, Windows does not.
        if (!g_wine)
            check(g_next == -MulDiv(points, static_cast<int>(g_real), 72), "a font of the program was changed", line);
        g_font = g_next = 0;
    };
    const auto own = [](int points, bool modal) { return static_cast<LPARAM>(MulDiv(points, static_cast<int>(g_real), 72)) << 1 | (modal ? 1 : 0); };
    for (const bool extended : {false, true})
        for (int parts = 0; parts < 4; ++parts)
            for (const wchar_t* title : {L"", L"A form"}) {
                const auto t = form(extended, 40, parts, title);
                DestroyWindow(CreateDialogIndirectParamW(m, reinterpret_cast<const DLGTEMPLATE*>(t.data()), nullptr, dialogProc, own(40, false)));
                expect(40, __LINE__, "CreateDialogIndirectParamW");
            }
    const auto t = form(true, 10, 0, L"A form");
    const auto* p = reinterpret_cast<const DLGTEMPLATE*>(t.data());
    DestroyWindow(CreateDialogIndirectParamA(m, p, nullptr, dialogProc, own(10, false)));
    expect(10, __LINE__, "CreateDialogIndirectParamA");
    DialogBoxIndirectParamW(m, p, nullptr, dialogProc, own(10, true));
    expect(10, __LINE__, "DialogBoxIndirectParamW");
    DialogBoxIndirectParamA(m, p, nullptr, dialogProc, own(10, true));
    expect(10, __LINE__, "DialogBoxIndirectParamA");
    DestroyWindow(CreateDialogParamW(m, MAKEINTRESOURCEW(100), nullptr, dialogProc, own(9, false)));
    expect(9, __LINE__, "CreateDialogParamW");
    DestroyWindow(CreateDialogParamA(m, "old", nullptr, dialogProc, own(8, false)));
    expect(8, __LINE__, "CreateDialogParamA");
    DialogBoxParamW(m, L"old", nullptr, dialogProc, own(8, true));
    expect(8, __LINE__, "DialogBoxParamW");
    DialogBoxParamA(m, MAKEINTRESOURCEA(100), nullptr, dialogProc, own(9, true));
    expect(9, __LINE__, "DialogBoxParamA");

    // A dialog that asks for no font, and one that is not there
    const auto bare = form(true, 0, 0, L"A form");
    const HWND dialog = CreateDialogIndirectParamW(m, reinterpret_cast<const DLGTEMPLATE*>(bare.data()), nullptr, dialogProc, own(12, false));
    CHECK(dialog && g_next == -MulDiv(12, static_cast<int>(g_real), 72));
    DestroyWindow(dialog);
    CHECK(!CreateDialogParamW(m, L"missing", nullptr, dialogProc, 0));
    CHECK(!CreateFontIndirectW(nullptr));
}

struct Control {
    const wchar_t* cls;
    LONG font;
    int height;
};

std::vector<Control> controls(HWND parent)
{
    std::vector<Control> out;
    for (const bool wide : {true, false})
        for (const wchar_t* cls : {L"msctls_statusbar32", L"ToolbarWindow32", L"SysListView32", L"SysTreeView32", L"SysTabControl32"}) {
            char narrow[32];
            WideCharToMultiByte(CP_ACP, 0, cls, -1, narrow, 32, nullptr, nullptr);
            const HWND c = wide ? CreateWindowExW(0, cls, L"", WS_CHILD, 0, 0, 100, 20, parent, nullptr, nullptr, nullptr)
                                : CreateWindowExA(0, narrow, "", WS_CHILD, 0, 0, 100, 20, parent, nullptr, nullptr, nullptr);
            RECT r{};
            GetWindowRect(c, &r);
            out.push_back({cls, fontOf(c), r.bottom - r.top});
            DestroyWindow(c);
        }
    return out;
}

// Turns on the controls with visual styles for as long as it is there.
class VisualStyles {
public:
    explicit VisualStyles(bool on) : on_(on && ActivateActCtx(newer(), &cookie_)) {}
    ~VisualStyles()
    {
        if (on_)
            DeactivateActCtx(0, cookie_);
    }
    VisualStyles(const VisualStyles&) = delete;
    VisualStyles& operator=(const VisualStyles&) = delete;

private:
    static HANDLE newer()
    {
        static const HANDLE context = [] {
            wchar_t folder[MAX_PATH];
            GetSystemDirectoryW(folder, MAX_PATH);
            ACTCTXW a{};
            a.cbSize = sizeof a;
            a.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
            a.lpSource = L"shell32.dll";
            a.lpAssemblyDirectory = folder;
            a.lpResourceName = MAKEINTRESOURCEW(124);       // asks for version 6 of the common controls
            return CreateActCtxW(&a);
        }();
        CHECK(context != INVALID_HANDLE_VALUE);
        return context;
    }

    ULONG_PTR cookie_ = 0;
    bool on_;
};

// Whether the pages of a property sheet are as wide as their template says, for a font that every scale has a size for
void sheet(bool styles)
{
    if (g_wine)     // it measures the font of the sheet instead
        return;
    const VisualStyles on(styles);
    const auto open = reinterpret_cast<decltype(&PropertySheetW)>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW(L"comctl32.dll"), "PropertySheetW")));
    PROPSHEETPAGEW pages[2] = {};
    for (auto& p : pages) {
        p.dwSize = sizeof p;
        p.hInstance = GetModuleHandleW(nullptr);
        p.pszTemplate = MAKEINTRESOURCEW(&p == pages ? 101 : 102);
        p.pfnDlgProc = [](HWND, UINT, WPARAM, LPARAM) -> INT_PTR { return FALSE; };
    }
    PROPSHEETHEADERW h{};
    h.dwSize = sizeof h;
    h.dwFlags = PSH_PROPSHEETPAGE | PSH_MODELESS;
    h.hInstance = GetModuleHandleW(nullptr);
    h.pszCaption = L"Sheet";
    h.ppsp = pages;
    for (h.nPages = 1; h.nPages <= 2; ++h.nPages) {
        const HWND window = reinterpret_cast<HWND>(open(&h));
        const HWND page = reinterpret_cast<HWND>(SendMessageW(window, PSM_GETCURRENTPAGEHWND, 0, 0));
        RECT is{}, wanted{0, 0, 260, 90};
        GetClientRect(page, &is);
        const bool good = page && MapDialogRect(page, &wanted) && std::abs(is.right - wanted.right) <= 1 && is.bottom >= wanted.bottom;
        if (!good)
            std::printf("a sheet %s visual styles, %u pages: %ldx%ld instead of %ldx%ld\n", styles ? "with" : "without", h.nPages, is.right, is.bottom, wanted.right, wanted.bottom);
        CHECK(good);
        DestroyWindow(window);
    }
}

// The height of a status bar as it was just created, with the controls that have visual styles or without
int statusBar(HWND parent, bool styles)
{
    const VisualStyles on(styles);
    LoadLibraryW(L"comctl32.dll");
    const HWND bar = CreateWindowExW(0, L"msctls_statusbar32", L"", WS_CHILD, 0, 0, 100, 20, parent, nullptr, nullptr, nullptr);
    RECT r{};
    GetWindowRect(bar, &r);
    DestroyWindow(bar);
    return r.bottom - r.top;
}

// The width of the box of a check box, as the theme gives it to a control
int themedBox(HWND window, UINT dpi = 0)
{
    const VisualStyles on(true);
    static const auto forDpi = reinterpret_cast<HTHEME(WINAPI*)(HWND, LPCWSTR, UINT)>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"uxtheme"), "OpenThemeDataForDpi")));      // not in every SDK
    const HTHEME theme = dpi ? forDpi(window, L"BUTTON", dpi) : OpenThemeData(window, L"BUTTON");
    SIZE box{};
    if (theme) {
        GetThemePartSize(theme, nullptr, 3, 1, nullptr, TS_TRUE, &box);     // BP_CHECKBOX, not checked
        CloseThemeData(theme);
    }
    return box.cx;
}

// A scale that is named in the call. The common controls mean that of the display, a program means the one it names.
void namedScale()
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring library = path;
    library = library.substr(0, library.rfind(L'\\')) + L"\\caller\\comctl32.dll";
    const HMODULE controls = LoadLibraryW(library.c_str());
    const auto metricFor = reinterpret_cast<int (*)(int, UINT)>(reinterpret_cast<void*>(GetProcAddress(controls, "metricFor")));
    const auto iconFontFor = reinterpret_cast<LONG (*)(UINT)>(reinterpret_cast<void*>(GetProcAddress(controls, "iconFontFor")));
    CHECK(metricFor && iconFontFor);
    if (!metricFor || !iconFontFor)
        return;
    const auto own = [](UINT dpi) {
        LOGFONTW font{};
        return SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, sizeof font, &font, 0, dpi) ? font.lfHeight : 0;
    };
    // Code that was made while the program runs belongs to no file. .NET calls Windows like this.
    unsigned char code[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28, 0xC3};
    const auto target = &GetSystemMetricsForDpi;
    std::memcpy(code + 6, &target, sizeof target);
    void* const memory = VirtualAlloc(nullptr, sizeof code, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    std::memcpy(memory, code, sizeof code);
    const auto made = reinterpret_cast<int (*)(int, UINT)>(memory);

    const UINT third = g_real + g_fake;     // neither the display nor what the program is told
    for (int twice = 0; twice < 2; ++twice) {
        const int real = GetSystemMetricsForDpi(SM_CXICON, g_real), fake = GetSystemMetricsForDpi(SM_CXICON, g_fake);
        CHECK(real == MulDiv(32, static_cast<int>(g_real), 96) && fake == MulDiv(32, static_cast<int>(g_fake), 96));
        CHECK(made(SM_CXICON, g_real) == real);
        CHECK(metricFor(SM_CXICON, g_real) == fake && metricFor(SM_CXICON, g_fake) == fake);
        CHECK(metricFor(SM_CXICON, third) == GetSystemMetricsForDpi(SM_CXICON, third));
        CHECK(own(g_real) != own(g_fake) && iconFontFor(g_real) == own(g_fake) && iconFontFor(third) == own(third));
        const auto before = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        CHECK(metricFor(SM_CXICON, g_real) == real && iconFontFor(g_real) == own(g_real));
        SetThreadDpiAwarenessContext(before);
    }
    VirtualFree(memory, 0, MEM_RELEASE);
    FreeLibrary(controls);
}

// Common controls as older versions of Windows have them: each keeps the font that it had before the probe came.
// The classes belong to this program, so they come before those of Windows with the same names.
struct Older {
    HFONT font = nullptr;
    bool fits = true;           // a status bar that takes its height from its font when its size is asked for
    int least = 0, asked = 0, painted = 0;
} g_older;
constexpr int oldBorders[] = {5, 3, 7};
constexpr DWORD setFontError = 0x20000005;

int heightFor(HFONT font)
{
    const HDC dc = GetDC(nullptr);
    const HGDIOBJ before = SelectObject(dc, font);
    TEXTMETRICW m{};
    GetTextMetricsW(dc, &m);
    SelectObject(dc, before);
    ReleaseDC(nullptr, dc);
    return m.tmHeight + m.tmInternalLeading + 2 * oldBorders[1];
}

LRESULT CALLBACK olderProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_GETFONT:
        return reinterpret_cast<LRESULT>(g_older.font);
    case WM_SETFONT:
        g_older.font = reinterpret_cast<HFONT>(wParam);
        g_older.painted += LOWORD(lParam);
        SetLastError(setFontError);      // the program must not see this
        return 0;
    case SB_GETBORDERS:
        std::memcpy(reinterpret_cast<void*>(lParam), oldBorders, sizeof oldBorders);
        return TRUE;
    case SB_SETMINHEIGHT:
        g_older.least = static_cast<int>(wParam);
        ++g_older.asked;
        return 0;
    case WM_SIZE:
        if (GetWindowLongPtrW(w, GWLP_USERDATA))        // the call comes from this one
            return 0;
        SetWindowLongPtrW(w, GWLP_USERDATA, 1);
        if (g_older.fits && g_older.font)
            SetWindowPos(w, nullptr, 0, 0, 100, heightFor(g_older.font), SWP_NOMOVE | SWP_NOZORDER);
        else if (g_older.least)
            SetWindowPos(w, nullptr, 0, 0, 100, g_older.least + oldBorders[1], SWP_NOMOVE | SWP_NOZORDER);
        SetWindowLongPtrW(w, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(w, message, wParam, lParam);
}

struct Made {
    HFONT font;
    int height, asked, painted;
    DWORD error;
};

Made older(HWND parent, const wchar_t* cls, HFONT font, bool fits = true, DWORD style = 0)
{
    g_older = {};
    g_older.font = font;
    g_older.fits = fits;
    const HINSTANCE m = GetModuleHandleW(nullptr);
    WNDCLASSW c{};
    c.lpfnWndProc = olderProc;
    c.hInstance = m;
    c.lpszClassName = cls;
    RegisterClassW(&c);
    const HWND w = CreateWindowExW(0, cls, L"", WS_CHILD | style, 0, 0, 100, 20, parent, nullptr, m, nullptr);
    const DWORD error = GetLastError();
    RECT r{};
    GetWindowRect(w, &r);
    DestroyWindow(w);
    UnregisterClassW(cls, m);
    return {g_older.font, r.bottom - r.top, g_older.asked, g_older.painted, error};
}

void olderControls(HWND window, LOGFONTW face)
{
    // The font of Windows itself, one that only has its height, and one of a program
    LOGFONTW same = face, other = face;
    same.lfWeight = 700;
    lstrcpyW(same.lfFaceName, L"Arial");
    other.lfHeight = face.lfHeight - 1;
    for (const LOGFONTW& f : {face, same, other}) {
        const HFONT font = CreateFontIndirectW(&f);
        for (const wchar_t* cls : {L"ToolbarWindow32", L"SysListView32", L"SysTreeView32", L"msctls_statusbar32", L"SysTabControl32", L"FakeTestsOwn"}) {
            const bool counts = f.lfHeight == face.lfHeight && lstrcmpW(cls, L"SysTabControl32") && lstrcmpW(cls, L"FakeTestsOwn");
            LOGFONTW want = f, got{};
            want.lfHeight = counts ? grown(f.lfHeight) : f.lfHeight;
            const Made made = older(window, cls, font);
            GetObjectW(made.font, sizeof got, &got);
            const bool good = !std::memcmp(&want, &got, sizeof got) && (made.font == font) == !counts && made.error != setFontError && !made.painted
                && made.font == older(window, cls, font).font;
            if (!good)
                std::printf("%ls: font %ld %ls, should be %ld %ls, error %lu\n", cls, got.lfHeight, got.lfFaceName, want.lfHeight, want.lfFaceName, made.error);
            CHECK(good);
        }
        // One that finds its height itself is left alone. For the other one the least height is set.
        const Made fits = older(window, L"msctls_statusbar32", font), fixed = older(window, L"msctls_statusbar32", font, false);
        CHECK(fits.height == heightFor(fits.font) && !fits.asked);
        CHECK(fixed.height == std::max(20, heightFor(fixed.font)) && fixed.asked == (heightFor(fixed.font) > 20));
        // A program that sizes the bar itself, as MFC does, takes a least height into its own sum.
        const Made own = older(window, L"msctls_statusbar32", font, false, CCS_NORESIZE);
        CHECK(own.font == fixed.font && own.height == 20 && !own.asked);
        const auto before = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        const HFONT kept = older(nullptr, L"ToolbarWindow32", font).font;
        SetThreadDpiAwarenessContext(before);
        CHECK(kept == font);
        DeleteObject(font);
    }
    const Made none = older(window, L"msctls_statusbar32", nullptr);
    CHECK(!none.font && !none.asked && none.height == 20);
}

HWND g_client;

LRESULT CALLBACK frameProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam) { return DefFrameProcW(w, g_client, message, wParam, lParam); }

// What the pixels of the monitor measure. The scale has no part in it.
struct Densities {
    UINT value[4]{}, desktop;
    Densities()
    {
        desktop = GetDpiForWindow(GetDesktopWindow());
        const HMONITOR monitor = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
        GetDpiForMonitor(monitor, MDT_ANGULAR_DPI, &value[0], &value[1]);
        GetDpiForMonitor(monitor, MDT_RAW_DPI, &value[2], &value[3]);
    }
};

void otherQuestions(const Densities& before)
{
    const Densities now;
    CHECK(!std::memcmp(now.value, before.value, sizeof now.value));
    // This window belongs to Windows, and programs ask it before they have one of their own.
    CHECK(now.desktop == (before.desktop ? g_fake : 0));

    // The answer belongs to the window, whoever asks. No window has none.
    const HINSTANCE m = GetModuleHandleW(nullptr);
    const auto context = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
    const HWND stretched = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, m, nullptr);
    SetThreadDpiAwarenessContext(context);
    CHECK(GetDpiForWindow(stretched) == 96);
    CHECK(GetDpiForWindow(nullptr) == 0 && GetDpiForWindow(reinterpret_cast<HWND>(static_cast<INT_PTR>(0x7FFF1234))) == 0);
    const HWND sharp = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, m, nullptr);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
    CHECK(GetDpiForWindow(sharp) == g_fake && GetDpiForWindow(stretched) == 96);
    SetThreadDpiAwarenessContext(context);
    DestroyWindow(sharp);
    DestroyWindow(stretched);

    // A window inside another one gets its size from that one. With this style Windows adds WS_CHILD itself.
    WNDCLASSW c{};
    c.lpfnWndProc = frameProc;
    c.hInstance = m;
    c.lpszClassName = L"FakeTestsFrame";
    RegisterClassW(&c);
    c.lpfnWndProc = DefMDIChildProcW;
    c.lpszClassName = L"FakeTestsInside";
    RegisterClassW(&c);
    const HWND frame = CreateWindowExW(0, L"FakeTestsFrame", L"", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 0, 0, 500, 400, nullptr, nullptr, m, nullptr);
    CLIENTCREATESTRUCT create{nullptr, 100};
    g_client = CreateWindowExW(0, L"MDICLIENT", nullptr, WS_CHILD | WS_CLIPCHILDREN, 0, 0, 480, 360, frame, nullptr, m, &create);
    const auto inside = [&](DWORD style) {
        const HWND w = CreateWindowExW(WS_EX_MDICHILD, L"FakeTestsInside", L"", style, CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, g_client, nullptr, m, nullptr);
        RECT r{};
        GetWindowRect(w, &r);
        DestroyWindow(w);
        return std::pair(r.right - r.left, r.bottom - r.top);
    };
    const auto named = inside(WS_CHILD | WS_OVERLAPPEDWINDOW), bare = inside(WS_OVERLAPPEDWINDOW);
    if (named != bare)
        std::printf("inside another window: %ldx%ld instead of %ldx%ld\n", bare.first, bare.second, named.first, named.second);
    CHECK(named.first > 0 && named == bare);
    DestroyWindow(frame);
}

} // namespace

// So many bytes does Windows write for this font when it is told that there is room for so many.
std::vector<int> fontBytes()
{
    std::vector<int> all;
    for (const bool wide : {true, false})
        for (const UINT room : {0u, 20u, 60u, 92u}) {
            unsigned char place[256];
            std::memset(place, 0xAB, sizeof place);
            if (wide)
                SystemParametersInfoW(SPI_GETICONTITLELOGFONT, room, place, 0);
            else
                SystemParametersInfoA(SPI_GETICONTITLELOGFONT, room, place, 0);
            int n = sizeof place;
            while (n && place[n - 1] == 0xAB)
                --n;
            all.push_back(n);
        }
    return all;
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);       // so that a crash does not take the lines before it along
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX all{sizeof all, ICC_WIN95_CLASSES};
    InitCommonControlsEx(&all);
    const HWND window = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPEDWINDOW, 0, 0, 400, 300, nullptr, nullptr, nullptr, nullptr);
    const auto unaware = [&] {
        const auto before = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        const Answers a(window);
        SetThreadDpiAwarenessContext(before);
        return a;
    };
    const auto own = GetThreadDpiAwarenessContext();
    const Answers before(window), stretched = unaware();
    const auto unawareWork = [] {
        const auto context = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        const Work w;
        SetThreadDpiAwarenessContext(context);
        return w;
    };
    const Densities density;
    const Work room, unawareRoom = unawareWork();
    if (EqualRect(&room.screen, &room.room[0]))
        std::puts("this display has no taskbar");
    const AllSizes windows(window);
    const auto unawareSizes = [&] {
        const auto context = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        Sizes sizes(true, DefWindowProcW);
        SetThreadDpiAwarenessContext(context);
        // Windows puts each of these a little further to the right and down.
        OffsetRect(&sizes.without, -sizes.without.left, -sizes.without.top);
        sizes.placed = {};
        return sizes;
    };
    const Sizes unawareWindow = unawareSizes();
    const auto plain = controls(window);
    const auto unawareBox = [&] {
        const auto context = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        const int box = themedBox(nullptr);
        SetThreadDpiAwarenessContext(context);
        return box;
    };
    const int box = themedBox(window), stretchedBox = unawareBox();
    const int bars[] = {statusBar(window, false), statusBar(window, true)};
    sheet(false);
    sheet(true);
    const HGDIOBJ brush = GetStockObject(WHITE_BRUSH);
    g_real = before.system;
    g_fake = argc > 1 ? static_cast<UINT>(std::atoi(argv[1])) : g_real * 3 / 2;
    if (g_fake == g_real) {
        std::puts("the display has this scale already");
        return 0;
    }

    CHECK(MH_Initialize() == MH_OK);
    const auto bytes = fontBytes();
    fakeScale(g_real);      // the same scale changes nothing
    CHECK(GetDpiForSystem() == g_real);
    fakeScale(g_fake);

    const auto bytesNow = fontBytes();
    for (std::size_t i = 0; i < bytes.size(); ++i)
        if (bytesNow[i] > bytes[i])
            std::printf("font %zu: %d bytes, was %d\n", i, bytesNow[i], bytes[i]);
    CHECK(bytesNow == bytes);
    const Answers after(window);
    CHECK(AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(), own));
    CHECK(after.system == g_fake && after.window == g_fake && after.x == g_fake && after.y == g_fake);
    otherQuestions(density);
    CHECK(after.caps[0] == static_cast<int>(g_fake) && after.caps[1] == static_cast<int>(g_fake));
    CHECK(after.paper[0] == before.paper[0] && after.paper[1] == before.paper[1]);
    CHECK(after.pixels == before.pixels && after.screen[0] == before.screen[0] && after.screen[1] == before.screen[1]);
    for (const int index : {SM_CXVIRTUALSCREEN, SM_CYVIRTUALSCREEN, SM_XVIRTUALSCREEN, SM_YVIRTUALSCREEN})
        CHECK(GetSystemMetrics(index) == GetSystemMetricsForDpi(index, g_real));
    CHECK(after.icon == GetSystemMetricsForDpi(SM_CXICON, g_fake) && after.caption == GetSystemMetricsForDpi(SM_CYCAPTION, g_fake));
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, g_fake);
    CHECK(!std::memcmp(&metrics, &after.metrics, sizeof metrics) && after.message != before.message);
    ICONMETRICSW icons{};
    icons.cbSize = sizeof icons;
    SystemParametersInfoForDpi(SPI_GETICONMETRICS, sizeof icons, &icons, 0, g_fake);
    CHECK(after.icons == icons.lfFont.lfHeight && after.icons != before.icons);
    LOGFONTW title{};
    SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, sizeof title, &title, 0, g_fake);
    CHECK(after.title == title.lfHeight && after.title != before.title);
    const int points = MulDiv(stretched.gui, 72, 96);
    CHECK(after.gui == MulDiv(points, static_cast<int>(g_fake), 72) && GetStockObject(DEFAULT_GUI_FONT) == GetStockObject(DEFAULT_GUI_FONT));
    CHECK(GetStockObject(WHITE_BRUSH) == brush);
    // Windows lets a program delete a font like this one, and keeps it.
    CHECK(DeleteObject(GetStockObject(DEFAULT_GUI_FONT)) && heightOf(GetStockObject(DEFAULT_GUI_FONT)) == after.gui);
    const HBITMAP ordinary = CreateBitmap(1, 1, 1, 1, nullptr);
    BITMAP rest{};
    CHECK(DeleteObject(ordinary) && !GetObjectW(ordinary, sizeof rest, &rest));
    RECT area{-1, -1, -1, -1};
    CHECK(SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0) && area.right > 0);

    Answers other = unaware();
    CHECK(other.window == g_fake);
    other.window = stretched.window;    // the answer belongs to the window, not to the thread
    CHECK(!std::memcmp(&other, &stretched, sizeof other));

    workArea(room);
    sizesOfWindows(room, windows, window);
    const Sizes unawareWindowNow = unawareSizes();
    CHECK(!std::memcmp(&unawareWindowNow, &unawareWindow, sizeof unawareWindow));
    const Work unawareNow = unawareWork();
    CHECK(!std::memcmp(&unawareNow, &unawareRoom, sizeof unawareNow));
    shortStructure();
    {
        const auto context = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        ansi();     // both give what they gave before
        SetThreadDpiAwarenessContext(context);
    }
    ansi();
    dialogs();
    namedScale();
    olderControls(window, before.metrics.lfMessageFont);
    CHECK(box > 0 && themedBox(window) == themedBox(window, g_fake));
    CHECK(themedBox(window, g_real) == box && unawareBox() == stretchedBox);

    for (const bool styles : {false, true}) {
        sheet(styles);
        const int now = statusBar(window, styles);
        bool good = g_fake < g_real || now > bars[styles];
        // The real height at these scales, with the font that Windows has after the setup
        if (g_fake > g_real && before.status == -MulDiv(12, static_cast<int>(g_real), 96) && !g_wine)
            for (const auto& [dpi, high] : {std::pair{120u, 29}, {144u, 36}, {168u, 43}})
                good = good && (dpi != g_fake || now == high);
        if (!good)
            std::printf("status bar %s visual styles: height %d, was %d\n", styles ? "with" : "without", now, bars[styles]);
        CHECK(good);
    }

    for (int twice = 0; twice < 2; ++twice) {
        const auto now = controls(window);
        for (std::size_t i = 0; i < now.size(); ++i) {
            const bool plainFont = i % 5 == 4;        // the fifth keeps the font that every control has
            const bool good = std::abs(now[i].font - (plainFont ? plain[i].font : grown(plain[i].font))) <= 1
                && (i % 5 ? now[i].height == plain[i].height : g_fake > g_real ? now[i].height > plain[i].height : now[i].height <= plain[i].height);
            if (!good)
                std::printf("%ls %s: font %ld, was %ld, height %d, was %d\n", now[i].cls, i < 5 ? "W" : "A", now[i].font, plain[i].font, now[i].height, plain[i].height);
            CHECK(good);
        }
    }

    std::printf("%d wrong at %u, told %u\n", g_failed, g_real, g_fake);
    return g_failed != 0;
}
