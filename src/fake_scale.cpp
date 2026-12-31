#include "fake_scale.h"

#include "hook.h"

#include <commctrl.h>
#include <psapi.h>
#include <uxtheme.h>
#ifdef _MSC_VER
#include <intrin.h>
#else
#define _ReturnAddress() __builtin_return_address(0)
#endif

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <utility>
#include <vector>

namespace {

UINT g_dpi = 96;        // what the program is told
UINT g_realDpi = 96;    // what Windows would have said

decltype(&GetDpiForSystem) realGetDpiForSystem;
decltype(&GetDpiForWindow) realGetDpiForWindow;
HRESULT(WINAPI* realGetDpiForMonitor)(HMONITOR, int, UINT*, UINT*);
decltype(&GetDeviceCaps) realGetDeviceCaps;
decltype(&GetSystemMetrics) realGetSystemMetrics;
decltype(&SystemParametersInfoW) realSystemParametersInfoW;
decltype(&SystemParametersInfoA) realSystemParametersInfoA;
decltype(&GetMonitorInfoW) realGetMonitorInfoW;
decltype(&GetMonitorInfoA) realGetMonitorInfoA;
decltype(&GetStockObject) realGetStockObject;
decltype(&DeleteObject) realDeleteObject;
decltype(&CreateFontIndirectW) realCreateFontIndirectW;
decltype(&CreateFontIndirectExW) realCreateFontIndirectExW;
decltype(&CreateWindowExW) realCreateWindowExW;
decltype(&CreateWindowExA) realCreateWindowExA;
decltype(&DefWindowProcW) realDefWindowProcW;
decltype(&DefWindowProcA) realDefWindowProcA;
decltype(&DefDlgProcW) realDefDlgProcW;
decltype(&DefDlgProcA) realDefDlgProcA;
decltype(&DefFrameProcW) realDefFrameProcW;
decltype(&DefFrameProcA) realDefFrameProcA;
decltype(&CreateDialogIndirectParamW) realCreateDialogIndirectParamW;
decltype(&CreateDialogIndirectParamA) realCreateDialogIndirectParamA;
decltype(&DialogBoxIndirectParamW) realDialogBoxIndirectParamW;
decltype(&DialogBoxIndirectParamA) realDialogBoxIndirectParamA;
decltype(&CreateDialogParamW) realCreateDialogParamW;
decltype(&CreateDialogParamA) realCreateDialogParamA;
decltype(&DialogBoxParamW) realDialogBoxParamW;
decltype(&DialogBoxParamA) realDialogBoxParamA;
decltype(&GetSystemMetricsForDpi) realGetSystemMetricsForDpi;
decltype(&SystemParametersInfoForDpi) realSystemParametersInfoForDpi;
decltype(&OpenThemeData) realOpenThemeData;
HTHEME(WINAPI* openThemeDataForDpi)(HWND, LPCWSTR, UINT);

// A thread that is not DPI aware sees 96 on every screen, so it is left alone.
bool aware()
{
    return GetAwarenessFromDpiAwarenessContext(GetThreadDpiAwarenessContext()) != DPI_AWARENESS_UNAWARE;
}

UINT WINAPI fakeGetDpiForSystem() { return aware() ? g_dpi : realGetDpiForSystem(); }

// The answer belongs to the window, whoever asks. It is 0 when there is no such window.
UINT WINAPI fakeGetDpiForWindow(HWND window)
{
    const UINT real = realGetDpiForWindow(window);
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    const bool follows = process == GetCurrentProcessId()
        ? GetAwarenessFromDpiAwarenessContext(GetWindowDpiAwarenessContext(window)) != DPI_AWARENESS_UNAWARE : aware();
    return real && follows ? g_dpi : real;
}

// The common controls ask for sizes at the scale of their window, and learn that scale inside Windows.
bool fromControls(void* caller);

// A property sheet measures the font of its pages to know how large they are. That happens after its own window is there and
// before the one of the first page. The newer controls take the scale of that window for it, which no function here gives them.
struct Sheet {
    bool on = false;        // between the call of the program and the first page
    bool window = false;    // the sheet itself is being made
    bool told = false;      // the older controls have asked for the scale and got the other one
    bool system = false;    // the next font comes from the settings, and has the right size
};
thread_local Sheet t_sheet;

constexpr int effectiveDpi = 0;     // MDT_EFFECTIVE_DPI. The others tell how fine the pixels are, whatever the scale is.

HRESULT WINAPI fakeGetDpiForMonitor(HMONITOR monitor, int type, UINT* x, UINT* y)
{
    const HRESULT result = realGetDpiForMonitor(monitor, type, x, y);
    if (SUCCEEDED(result) && type == effectiveDpi && aware())
        *x = *y = g_dpi;
    return result;
}

int WINAPI fakeGetDeviceCaps(HDC dc, int index)
{
    if (index == LOGPIXELSY && t_sheet.on && fromControls(_ReturnAddress()))
        t_sheet.told = true;
    if ((index == LOGPIXELSX || index == LOGPIXELSY) && aware() && realGetDeviceCaps(dc, TECHNOLOGY) == DT_RASDISPLAY)
        return static_cast<int>(g_dpi);
    return realGetDeviceCaps(dc, index);
}

// The screen keeps its pixels, but the taskbar is as large as at the other scale.
// Always starts from what Windows says about the monitor, because one of the functions below may use another one.
bool workArea(HMONITOR monitor, RECT& work)
{
    MONITORINFO m{};
    m.cbSize = sizeof m;
    if (!realGetMonitorInfoW(monitor, &m))
        return false;
    const auto grow = [](LONG margin) { return MulDiv(margin, static_cast<int>(g_dpi), static_cast<int>(g_realDpi)); };
    const RECT &s = m.rcMonitor, &w = m.rcWork;
    work = {s.left + grow(w.left - s.left), s.top + grow(w.top - s.top), s.right - grow(s.right - w.right), s.bottom - grow(s.bottom - w.bottom)};
    return true;
}

HMONITOR primaryMonitor() { return MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY); }

BOOL WINAPI fakeGetMonitorInfoW(HMONITOR monitor, LPMONITORINFO info)
{
    return realGetMonitorInfoW(monitor, info) && (!aware() || workArea(monitor, info->rcWork));
}

BOOL WINAPI fakeGetMonitorInfoA(HMONITOR monitor, LPMONITORINFO info)
{
    return realGetMonitorInfoA(monitor, info) && (!aware() || workArea(monitor, info->rcWork));
}

// A maximized window covers the work area, and its borders lie outside. Inside of it the caption takes some room.
int maximized(int index)
{
    RECT work{};
    if (!aware() || !workArea(primaryMonitor(), work))
        return realGetSystemMetrics(index);
    const auto part = [](int which) { return realGetSystemMetricsForDpi(which, g_dpi); };
    const int width = work.right - work.left, height = work.bottom - work.top;
    switch (index) {
    case SM_CXFULLSCREEN: return width;
    case SM_CYFULLSCREEN: return height - part(SM_CYCAPTION);
    case SM_CXMAXIMIZED: return width + 2 * (part(SM_CXSIZEFRAME) + part(SM_CXPADDEDBORDER));
    default: return height + 2 * (part(SM_CYSIZEFRAME) + part(SM_CXPADDEDBORDER));
    }
}

int WINAPI fakeGetSystemMetrics(int index)
{
    switch (index) {
    case SM_CXSCREEN: case SM_CYSCREEN:
    case SM_CXVIRTUALSCREEN: case SM_CYVIRTUALSCREEN: case SM_XVIRTUALSCREEN: case SM_YVIRTUALSCREEN:
        return realGetSystemMetrics(index);
    case SM_CXFULLSCREEN: case SM_CYFULLSCREEN: case SM_CXMAXIMIZED: case SM_CYMAXIMIZED:
        return maximized(index);
    default:
        return aware() ? realGetSystemMetricsForDpi(index, g_dpi) : realGetSystemMetrics(index);
    }
}

// Programs built for older versions of Windows, and System.Drawing of .NET Framework, pass a shorter structure.
// SystemParametersInfo takes it, SystemParametersInfoForDpi does not, so it gets the full one.
template <class T>
bool readForDpi(UINT action, void* value)
{
    UINT size;
    std::memcpy(&size, value, sizeof size);
    T full{};
    full.cbSize = sizeof full;
    if (size > sizeof full || !realSystemParametersInfoForDpi(action, sizeof full, &full, 0, g_dpi))
        return false;
    full.cbSize = size;
    std::memcpy(value, &full, size);
    return true;
}

BOOL WINAPI fakeSystemParametersInfoW(UINT action, UINT param, PVOID value, UINT flags)
{
    // The real call comes first: it decides about wrong arguments, and its answer stays if the other one fails.
    const BOOL result = realSystemParametersInfoW(action, param, value, flags);
    if (!result || !value || !aware())
        return result;
    if (action == SPI_GETNONCLIENTMETRICS)
        readForDpi<NONCLIENTMETRICSW>(action, value);
    else if (action == SPI_GETICONMETRICS)
        readForDpi<ICONMETRICSW>(action, value);
    else if (action == SPI_GETICONTITLELOGFONT) {
        LOGFONTW font{};
        if (realSystemParametersInfoForDpi(action, sizeof font, &font, 0, g_dpi))
            std::memcpy(value, &font, sizeof font);
    } else if (action == SPI_GETWORKAREA)
        workArea(primaryMonitor(), *static_cast<RECT*>(value));
    return result;
}

// Everything about a font except its name, which is the same at every scale.
void setSize(LOGFONTA& font, const LOGFONTW& scaled) { std::memcpy(&font, &scaled, offsetof(LOGFONTA, lfFaceName)); }

// SystemParametersInfoForDpi knows the structures for Unicode only.
BOOL WINAPI fakeSystemParametersInfoA(UINT action, UINT param, PVOID value, UINT flags)
{
    const BOOL result = realSystemParametersInfoA(action, param, value, flags);
    if (!result || !value || !aware())
        return result;
    if (action == SPI_GETNONCLIENTMETRICS) {
        NONCLIENTMETRICSA a{};
        NONCLIENTMETRICSW w{};
        UINT size;
        std::memcpy(&size, value, sizeof size);
        w.cbSize = sizeof w;
        if (size > sizeof a || !realSystemParametersInfoForDpi(action, sizeof w, &w, 0, g_dpi))
            return result;
        std::memcpy(&a, value, size);
        a.iBorderWidth = w.iBorderWidth;
        a.iScrollWidth = w.iScrollWidth;
        a.iScrollHeight = w.iScrollHeight;
        a.iCaptionWidth = w.iCaptionWidth;
        a.iCaptionHeight = w.iCaptionHeight;
        setSize(a.lfCaptionFont, w.lfCaptionFont);
        a.iSmCaptionWidth = w.iSmCaptionWidth;
        a.iSmCaptionHeight = w.iSmCaptionHeight;
        setSize(a.lfSmCaptionFont, w.lfSmCaptionFont);
        a.iMenuWidth = w.iMenuWidth;
        a.iMenuHeight = w.iMenuHeight;
        setSize(a.lfMenuFont, w.lfMenuFont);
        setSize(a.lfStatusFont, w.lfStatusFont);
        setSize(a.lfMessageFont, w.lfMessageFont);
        a.iPaddedBorderWidth = w.iPaddedBorderWidth;
        std::memcpy(value, &a, size);
    } else if (action == SPI_GETICONMETRICS) {
        ICONMETRICSW w{};
        w.cbSize = sizeof w;
        auto* const a = static_cast<ICONMETRICSA*>(value);
        if (!realSystemParametersInfoForDpi(action, sizeof w, &w, 0, g_dpi))
            return result;
        a->iHorzSpacing = w.iHorzSpacing;
        a->iVertSpacing = w.iVertSpacing;
        setSize(a->lfFont, w.lfFont);
    } else if (action == SPI_GETICONTITLELOGFONT) {
        LOGFONTW w{};
        if (realSystemParametersInfoForDpi(action, sizeof w, &w, 0, g_dpi))
            setSize(*static_cast<LOGFONTA*>(value), w);
    } else if (action == SPI_GETWORKAREA)
        workArea(primaryMonitor(), *static_cast<RECT*>(value));
    return result;
}

// A program that names a scale itself has it from one of the functions above, or means exactly that one.
bool fromControls(void* caller)
{
    static std::atomic<HMODULE> controls;
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(caller), &m) || !m)
        return false;
    if (m == controls)
        return true;
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(m, path, MAX_PATH);
    constexpr wchar_t name[] = L"\\comctl32.dll";
    constexpr DWORD length = static_cast<DWORD>(std::size(name)) - 1;
    if (n < length || n >= MAX_PATH || lstrcmpiW(path + n - length, name))
        return false;
    controls = m;
    return true;
}

int WINAPI fakeGetSystemMetricsForDpi(int index, UINT dpi)
{
    void* const caller = _ReturnAddress();
    return realGetSystemMetricsForDpi(index, dpi == g_realDpi && aware() && fromControls(caller) ? g_dpi : dpi);
}

BOOL WINAPI fakeSystemParametersInfoForDpi(UINT action, UINT param, PVOID value, UINT flags, UINT dpi)
{
    const bool ours = fromControls(_ReturnAddress());
    t_sheet.system = t_sheet.on && ours;
    return realSystemParametersInfoForDpi(action, param, value, flags, dpi == g_realDpi && aware() && ours ? g_dpi : dpi);
}

// This is where the box of a check box and the arrow of a list get their size.
HTHEME WINAPI fakeOpenThemeData(HWND window, LPCWSTR classes)
{
    return aware() ? openThemeDataForDpi(window, classes, g_dpi) : realOpenThemeData(window, classes);
}

std::atomic<HGDIOBJ> g_stockFont;

HGDIOBJ WINAPI fakeGetStockObject(int index)
{
    if (index != DEFAULT_GUI_FONT || !aware())
        return realGetStockObject(index);
    static const HFONT scaled = [&] {
        // A thread that is not DPI aware gets the font for 100% on every display.
        const auto before = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        LOGFONTW font{};
        GetObjectW(realGetStockObject(index), sizeof font, &font);
        SetThreadDpiAwarenessContext(before);
        // Its points are the same at every scale. 11 px are a little more than 8 points, so 150% of them would be 17 px instead of 16.
        const int points = MulDiv(font.lfHeight, 72, 96);
        font.lfHeight = MulDiv(points, static_cast<int>(g_dpi), 72);
        const HFONT made = CreateFontIndirectW(&font);
        g_stockFont = made;
        return made;
    }();
    return scaled;
}

// Windows never deletes a stock object, and programs rely on that.
BOOL WINAPI fakeDeleteObject(HGDIOBJ object) { return object && object == g_stockFont ? TRUE : realDeleteObject(object); }

// Windows sizes a dialog by its font, and works out the height of that font without asking anybody for the scale.
// While a dialog is being created, the next font of exactly that height is replaced by one for the other scale.
struct DialogFont {
    LONG from = 0, to = 0;
};
thread_local DialogFont t_dialogFont;

class ScaledDialog {
public:
    explicit ScaledDialog(const DLGTEMPLATE* t) : before_(t_dialogFont)
    {
        if (std::exchange(t_sheet.window, true))
            t_sheet.on = false;
        const int points = t && aware() ? pointSize(t) : 0;
        t_dialogFont = {-MulDiv(points, static_cast<int>(g_realDpi), 72), -MulDiv(points, static_cast<int>(g_dpi), 72)};
    }
    ~ScaledDialog() { t_dialogFont = before_; }
    ScaledDialog(const ScaledDialog&) = delete;
    ScaledDialog& operator=(const ScaledDialog&) = delete;

private:
    static int pointSize(const DLGTEMPLATE* t)
    {
        const auto* words = reinterpret_cast<const WORD*>(t);
        const bool extended = words[0] == 1 && words[1] == 0xFFFF;
        DWORD style;
        std::memcpy(&style, words + (extended ? 6 : 0), sizeof style);
        if (!(style & DS_SETFONT))
            return 0;
        const auto skip = [](const WORD* w) {
            if (*w == 0xFFFF)
                return w + 2;
            while (*w)
                ++w;
            return w + 1;
        };
        const WORD* points = skip(skip(skip(words + (extended ? 13 : 9))));     // behind menu, class and title
        return *points == 0x7FFF ? 0 : *points;
    }

    DialogFont before_;
};

void scaleDialogFont(LOGFONTW& font)
{
    if (!t_dialogFont.from || font.lfHeight != t_dialogFont.from)
        return;
    font.lfHeight = t_dialogFont.to;
    t_dialogFont = {};
}

HFONT WINAPI fakeCreateFontIndirectW(const LOGFONTW* font)
{
    if (!font)
        return realCreateFontIndirectW(font);
    LOGFONTW copy = *font;
    if (t_sheet.on && t_sheet.window && copy.lfHeight < 0 && fromControls(_ReturnAddress())) {
        if (!std::exchange(t_sheet.system, false) && !t_sheet.told)
            copy.lfHeight = -MulDiv(MulDiv(-copy.lfHeight, 72, static_cast<int>(g_realDpi)), static_cast<int>(g_dpi), 72);
        return realCreateFontIndirectW(&copy);
    }
    scaleDialogFont(copy);
    return realCreateFontIndirectW(&copy);
}

HFONT WINAPI fakeCreateFontIndirectExW(const ENUMLOGFONTEXDVW* font)
{
    if (!font || !t_dialogFont.from || font->elfEnumLogfontEx.elfLogFont.lfHeight != t_dialogFont.from)
        return realCreateFontIndirectExW(font);
    ENUMLOGFONTEXDVW copy{};
    copy.elfEnumLogfontEx = font->elfEnumLogfontEx;
    scaleDialogFont(copy.elfEnumLogfontEx.elfLogFont);
    return realCreateFontIndirectExW(&copy);
}

// A font that Windows gives to controls at the real scale, for the other one. Null for any other font.
HFONT scaledSystemFont(HFONT font)
{
    LOGFONTW f{};
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    LOGFONTW icons{};
    if (!font || !GetObjectW(font, sizeof f, &f) || !realSystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0)
        || !realSystemParametersInfoW(SPI_GETICONTITLELOGFONT, sizeof icons, &icons, 0))
        return nullptr;
    const LONG heights[] = {icons.lfHeight, metrics.lfStatusFont.lfHeight, metrics.lfMessageFont.lfHeight, metrics.lfMenuFont.lfHeight};
    if (std::find(std::begin(heights), std::end(heights), f.lfHeight) == std::end(heights))
        return nullptr;
    f.lfHeight = MulDiv(f.lfHeight, static_cast<int>(g_dpi), static_cast<int>(g_realDpi));

    // Nobody deletes these fonts, so each is made once.
    static SRWLOCK lock = SRWLOCK_INIT;
    static std::vector<std::pair<LOGFONTW, HFONT>> made;
    AcquireSRWLockExclusive(&lock);
    auto it = std::find_if(made.begin(), made.end(), [&](const auto& m) { return !std::memcmp(&m.first, &f, sizeof f); });
    if (it == made.end())
        it = made.insert(made.end(), {f, realCreateFontIndirectW(&f)});
    const HFONT scaled = it->second;
    ReleaseSRWLockExclusive(&lock);
    return scaled;
}

// A status bar takes its height from its font, but one with visual styles does not always do that for a new font.
// With this style the program sizes the bar itself.
void fitStatusBar(HWND bar, HFONT font)
{
    if (GetWindowLongW(bar, GWL_STYLE) & CCS_NORESIZE)
        return;
    SendMessageW(bar, WM_SIZE, 0, 0);
    RECT r{};
    int borders[3]{};
    TEXTMETRICW metrics{};
    const HDC dc = GetDC(bar);
    const HGDIOBJ before = SelectObject(dc, font);
    const bool known = GetTextMetricsW(dc, &metrics) && SendMessageW(bar, SB_GETBORDERS, 0, reinterpret_cast<LPARAM>(borders)) && GetWindowRect(bar, &r);
    SelectObject(dc, before);
    ReleaseDC(bar, dc);
    const int height = metrics.tmHeight + metrics.tmInternalLeading + 2 * borders[1];
    if (known && r.bottom - r.top < height) {
        SendMessageW(bar, SB_SETMINHEIGHT, height - borders[1], 0);
        SendMessageW(bar, WM_SIZE, 0, 0);
    }
}

// The common controls read their fonts before the probe is there, and keep them in a place of their own.
// A control that was just created still has this font, because the program had no time to set another one.
void scaleControlFont(HWND window)
{
    const DWORD error = GetLastError();
    wchar_t name[32] = L"";
    if (window && aware() && GetClassNameW(window, name, 32)) {
        const bool status = !lstrcmpiW(name, L"msctls_statusbar32");
        if (status || !lstrcmpiW(name, L"ToolbarWindow32") || !lstrcmpiW(name, L"SysListView32") || !lstrcmpiW(name, L"SysTreeView32")) {
            const HFONT now = reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0)), font = scaledSystemFont(now);
            if (font)
                SendMessageW(window, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
            if (status && (font || now))
                fitStatusBar(window, font ? font : now);
        }
    }
    SetLastError(error);
}

// A main window for which the program names no size gets three quarters of the work area from Windows. Below, room is
// left for a minimized window first. When the program names a place, Windows takes the way to the right end of the size at
// a place that it does not tell, so that is left to Windows.
// With more than one monitor, only Windows knows on which of them it will be. A window inside the main window of a program
// may come without WS_CHILD, and gets its size from that one.
void defaultSize(DWORD ex, DWORD style, int x, int& width, int& height)
{
    RECT work{};
    STARTUPINFOW start{};
    if (width != CW_USEDEFAULT || x != CW_USEDEFAULT || style & (WS_CHILD | WS_POPUP) || ex & WS_EX_MDICHILD || !aware() || realGetSystemMetrics(SM_CMONITORS) != 1 || !workArea(primaryMonitor(), work))
        return;
    GetStartupInfoW(&start);
    if (start.dwFlags & STARTF_USESIZE)
        return;
    width = (work.right - work.left) * 3 / 4;
    height = (work.bottom - work.top - realGetSystemMetricsForDpi(SM_CYMINIMIZED, g_realDpi)) * 3 / 4;
}

// Before a window is maximized, Windows offers it the size of the whole screen, with the borders outside. If the window
// agrees, it gets the work area. This offers the work area for the other scale, and Windows takes that as it is, unless
// it covers the real work area with its borders. At 125% it still does.
// A size that the program chose is left alone, and so is a window that covers the taskbar too.
void maximizedSize(HWND window, UINT message, LPARAM l)
{
    if (message != WM_GETMINMAXINFO || !l || !aware())
        return;
    const LONG style = GetWindowLongW(window, GWL_STYLE);
    if (style & WS_CHILD || !(style & WS_MAXIMIZEBOX) || (style & WS_POPUP && (style & WS_CAPTION) != WS_CAPTION))
        return;
    const HMONITOR monitor = primaryMonitor();
    auto& m = *reinterpret_cast<MINMAXINFO*>(l);
    const int x = -m.ptMaxPosition.x, y = -m.ptMaxPosition.y;
    RECT work{};
    if (x <= 0 || y <= 0 || m.ptMaxSize.x - 2 * x != realGetSystemMetrics(SM_CXSCREEN) || m.ptMaxSize.y - 2 * y != realGetSystemMetrics(SM_CYSCREEN)
        || MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY) != monitor || !workArea(monitor, work))
        return;
    m.ptMaxPosition = {work.left - x, work.top - y};
    m.ptMaxSize = {work.right - work.left + 2 * x, work.bottom - work.top + 2 * y};
}

LRESULT WINAPI fakeDefWindowProcW(HWND window, UINT message, WPARAM w, LPARAM l)
{
    maximizedSize(window, message, l);
    return realDefWindowProcW(window, message, w, l);
}

LRESULT WINAPI fakeDefWindowProcA(HWND window, UINT message, WPARAM w, LPARAM l)
{
    maximizedSize(window, message, l);
    return realDefWindowProcA(window, message, w, l);
}

LRESULT WINAPI fakeDefDlgProcW(HWND window, UINT message, WPARAM w, LPARAM l)
{
    maximizedSize(window, message, l);
    return realDefDlgProcW(window, message, w, l);
}

LRESULT WINAPI fakeDefDlgProcA(HWND window, UINT message, WPARAM w, LPARAM l)
{
    maximizedSize(window, message, l);
    return realDefDlgProcA(window, message, w, l);
}

LRESULT WINAPI fakeDefFrameProcW(HWND window, HWND client, UINT message, WPARAM w, LPARAM l)
{
    maximizedSize(window, message, l);
    return realDefFrameProcW(window, client, message, w, l);
}

LRESULT WINAPI fakeDefFrameProcA(HWND window, HWND client, UINT message, WPARAM w, LPARAM l)
{
    maximizedSize(window, message, l);
    return realDefFrameProcA(window, client, message, w, l);
}

HWND WINAPI fakeCreateWindowExW(DWORD ex, LPCWSTR cls, LPCWSTR text, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE m, LPVOID p)
{
    defaultSize(ex, style, x, w, h);
    const HWND window = realCreateWindowExW(ex, cls, text, style, x, y, w, h, parent, menu, m, p);
    scaleControlFont(window);
    return window;
}

HWND WINAPI fakeCreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR text, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE m, LPVOID p)
{
    defaultSize(ex, style, x, w, h);
    const HWND window = realCreateWindowExA(ex, cls, text, style, x, y, w, h, parent, menu, m, p);
    scaleControlFont(window);
    return window;
}

const DLGTEMPLATE* fromResource(HINSTANCE module, HRSRC resource)
{
    return resource ? static_cast<const DLGTEMPLATE*>(LockResource(LoadResource(module, resource))) : nullptr;
}

HWND WINAPI fakeCreateDialogIndirectParamW(HINSTANCE m, LPCDLGTEMPLATEW t, HWND owner, DLGPROC p, LPARAM l)
{
    const ScaledDialog scaled(t);
    return realCreateDialogIndirectParamW(m, t, owner, p, l);
}

HWND WINAPI fakeCreateDialogIndirectParamA(HINSTANCE m, LPCDLGTEMPLATEA t, HWND owner, DLGPROC p, LPARAM l)
{
    const ScaledDialog scaled(t);
    return realCreateDialogIndirectParamA(m, t, owner, p, l);
}

INT_PTR WINAPI fakeDialogBoxIndirectParamW(HINSTANCE m, LPCDLGTEMPLATEW t, HWND owner, DLGPROC p, LPARAM l)
{
    const ScaledDialog scaled(t);
    return realDialogBoxIndirectParamW(m, t, owner, p, l);
}

INT_PTR WINAPI fakeDialogBoxIndirectParamA(HINSTANCE m, LPCDLGTEMPLATEA t, HWND owner, DLGPROC p, LPARAM l)
{
    const ScaledDialog scaled(t);
    return realDialogBoxIndirectParamA(m, t, owner, p, l);
}

HWND WINAPI fakeCreateDialogParamW(HINSTANCE m, LPCWSTR name, HWND owner, DLGPROC p, LPARAM l)
{
    const ScaledDialog scaled(fromResource(m, FindResourceW(m, name, reinterpret_cast<LPCWSTR>(RT_DIALOG))));
    return realCreateDialogParamW(m, name, owner, p, l);
}

HWND WINAPI fakeCreateDialogParamA(HINSTANCE m, LPCSTR name, HWND owner, DLGPROC p, LPARAM l)
{
    const ScaledDialog scaled(fromResource(m, FindResourceA(m, name, reinterpret_cast<LPCSTR>(RT_DIALOG))));
    return realCreateDialogParamA(m, name, owner, p, l);
}

INT_PTR WINAPI fakeDialogBoxParamW(HINSTANCE m, LPCWSTR name, HWND owner, DLGPROC p, LPARAM l)
{
    const ScaledDialog scaled(fromResource(m, FindResourceW(m, name, reinterpret_cast<LPCWSTR>(RT_DIALOG))));
    return realDialogBoxParamW(m, name, owner, p, l);
}

INT_PTR WINAPI fakeDialogBoxParamA(HINSTANCE m, LPCSTR name, HWND owner, DLGPROC p, LPARAM l)
{
    const ScaledDialog scaled(fromResource(m, FindResourceA(m, name, reinterpret_cast<LPCSTR>(RT_DIALOG))));
    return realDialogBoxParamA(m, name, owner, p, l);
}

using SheetCall = INT_PTR WINAPI(const void*);
SheetCall* realPropertySheet[4];

template <int i> INT_PTR WINAPI fakePropertySheet(const void* header)
{
    const Sheet before = std::exchange(t_sheet, {aware()});
    const INT_PTR result = realPropertySheet[i](header);
    t_sheet = before;
    return result;
}

// There are two versions of the common controls, and a program can have both. PropertySheet is the same as PropertySheetA.
void hookSheets(HMODULE controls)
{
    static constexpr SheetCall* fakes[] = {fakePropertySheet<0>, fakePropertySheet<1>, fakePropertySheet<2>, fakePropertySheet<3>};
    static std::atomic<std::size_t> next;
    for (const char* name : {"PropertySheetW", "PropertySheetA"})
        if (void* const call = reinterpret_cast<void*>(GetProcAddress(controls, name)))
            if (const std::size_t i = next++; i < std::size(fakes))
                hookAt(call, fakes[i], realPropertySheet[i]);
}

// What Windows tells about a library that was just loaded, declared by hand because no header has it
struct LoadedLibrary {
    ULONG flags;
    const struct Name {
        USHORT length, room;    // in bytes
        const wchar_t* text;
    } *path, *name;
    void* base;
};

// Programs with MFC load the controls when they need them for the first time.
void CALLBACK libraryLoaded(ULONG reason, const LoadedLibrary* library, void*)
{
    constexpr wchar_t name[] = L"comctl32.dll";
    constexpr int length = static_cast<int>(std::size(name)) - 1;
    const DWORD error = GetLastError();
    if (reason == 1 && library->name && CompareStringOrdinal(library->name->text, library->name->length / 2, name, length, TRUE) == CSTR_EQUAL)
        hookSheets(static_cast<HMODULE>(library->base));
    SetLastError(error);
}

void watchForSheets()
{
    using Register = LONG WINAPI(ULONG, void(CALLBACK*)(ULONG, const LoadedLibrary*, void*), void*, void**);
    static void* cookie = nullptr;
    if (auto* const tellMe = reinterpret_cast<Register*>(exported(L"ntdll", "LdrRegisterDllNotification")))
        tellMe(0, libraryLoaded, nullptr, &cookie);
    HMODULE modules[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes))
        return;
    for (DWORD i = 0; i < std::min<DWORD>(bytes / sizeof(HMODULE), static_cast<DWORD>(std::size(modules))); ++i)
        if (fromControls(modules[i]))
            hookSheets(modules[i]);
}

} // namespace

void fakeScale(unsigned dpi)
{
    g_dpi = dpi;
    // Asked from a thread that sees the real value even when the program is not DPI aware.
    const auto before = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    g_realDpi = GetDpiForSystem();
    SetThreadDpiAwarenessContext(before);
    if (g_dpi == g_realDpi)
        return;

    // First, because the others use the real ones.
    realGetMonitorInfoW = &GetMonitorInfoW;
    hook(L"user32", "GetMonitorInfoW", &fakeGetMonitorInfoW, realGetMonitorInfoW);
    hook(L"user32", "GetMonitorInfoA", &fakeGetMonitorInfoA, realGetMonitorInfoA);
    realGetSystemMetricsForDpi = &GetSystemMetricsForDpi;
    realSystemParametersInfoForDpi = &SystemParametersInfoForDpi;
    hook(L"user32", "GetSystemMetricsForDpi", &fakeGetSystemMetricsForDpi, realGetSystemMetricsForDpi);
    hook(L"user32", "SystemParametersInfoForDpi", &fakeSystemParametersInfoForDpi, realSystemParametersInfoForDpi);
    openThemeDataForDpi = reinterpret_cast<decltype(openThemeDataForDpi)>(exported(L"uxtheme", "OpenThemeDataForDpi"));
    if (openThemeDataForDpi)
        hook(L"uxtheme", "OpenThemeData", &fakeOpenThemeData, realOpenThemeData);
    hook(L"user32", "GetDpiForSystem", &fakeGetDpiForSystem, realGetDpiForSystem);
    hook(L"user32", "GetDpiForWindow", &fakeGetDpiForWindow, realGetDpiForWindow);
    hook(L"shcore", "GetDpiForMonitor", &fakeGetDpiForMonitor, realGetDpiForMonitor);
    hook(L"gdi32", "GetDeviceCaps", &fakeGetDeviceCaps, realGetDeviceCaps);
    hook(L"gdi32", "GetStockObject", &fakeGetStockObject, realGetStockObject);
    hook(L"gdi32", "DeleteObject", &fakeDeleteObject, realDeleteObject);
    hook(L"gdi32", "CreateFontIndirectW", &fakeCreateFontIndirectW, realCreateFontIndirectW);
    hook(L"gdi32", "CreateFontIndirectExW", &fakeCreateFontIndirectExW, realCreateFontIndirectExW);
    hook(L"user32", "GetSystemMetrics", &fakeGetSystemMetrics, realGetSystemMetrics);
    hook(L"user32", "SystemParametersInfoW", &fakeSystemParametersInfoW, realSystemParametersInfoW);
    hook(L"user32", "SystemParametersInfoA", &fakeSystemParametersInfoA, realSystemParametersInfoA);
    hook(L"user32", "CreateWindowExW", &fakeCreateWindowExW, realCreateWindowExW);
    hook(L"user32", "CreateWindowExA", &fakeCreateWindowExA, realCreateWindowExA);
    hook(L"user32", "DefWindowProcW", &fakeDefWindowProcW, realDefWindowProcW);
    hook(L"user32", "DefWindowProcA", &fakeDefWindowProcA, realDefWindowProcA);
    hook(L"user32", "DefDlgProcW", &fakeDefDlgProcW, realDefDlgProcW);
    hook(L"user32", "DefDlgProcA", &fakeDefDlgProcA, realDefDlgProcA);
    hook(L"user32", "DefFrameProcW", &fakeDefFrameProcW, realDefFrameProcW);
    hook(L"user32", "DefFrameProcA", &fakeDefFrameProcA, realDefFrameProcA);
    hook(L"user32", "CreateDialogIndirectParamW", &fakeCreateDialogIndirectParamW, realCreateDialogIndirectParamW);
    hook(L"user32", "CreateDialogIndirectParamA", &fakeCreateDialogIndirectParamA, realCreateDialogIndirectParamA);
    hook(L"user32", "DialogBoxIndirectParamW", &fakeDialogBoxIndirectParamW, realDialogBoxIndirectParamW);
    hook(L"user32", "DialogBoxIndirectParamA", &fakeDialogBoxIndirectParamA, realDialogBoxIndirectParamA);
    hook(L"user32", "CreateDialogParamW", &fakeCreateDialogParamW, realCreateDialogParamW);
    hook(L"user32", "CreateDialogParamA", &fakeCreateDialogParamA, realCreateDialogParamA);
    hook(L"user32", "DialogBoxParamW", &fakeDialogBoxParamW, realDialogBoxParamW);
    hook(L"user32", "DialogBoxParamA", &fakeDialogBoxParamA, realDialogBoxParamA);
    watchForSheets();
}
