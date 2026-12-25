#include "fake_scale.h"

#include "hook.h"

#include <cstring>

namespace {

UINT g_dpi = 96;        // what the program is told
UINT g_realDpi = 96;    // what Windows would have said

decltype(&GetDpiForSystem) realGetDpiForSystem;
decltype(&GetDpiForWindow) realGetDpiForWindow;
HRESULT(WINAPI* realGetDpiForMonitor)(HMONITOR, int, UINT*, UINT*);
decltype(&GetDeviceCaps) realGetDeviceCaps;
decltype(&GetSystemMetrics) realGetSystemMetrics;
decltype(&SystemParametersInfoW) realSystemParametersInfoW;
decltype(&GetStockObject) realGetStockObject;
decltype(&CreateFontIndirectW) realCreateFontIndirectW;
decltype(&CreateFontIndirectExW) realCreateFontIndirectExW;
decltype(&CreateDialogIndirectParamW) realCreateDialogIndirectParamW;
decltype(&CreateDialogIndirectParamA) realCreateDialogIndirectParamA;
decltype(&DialogBoxIndirectParamW) realDialogBoxIndirectParamW;
decltype(&DialogBoxIndirectParamA) realDialogBoxIndirectParamA;
decltype(&CreateDialogParamW) realCreateDialogParamW;
decltype(&CreateDialogParamA) realCreateDialogParamA;
decltype(&DialogBoxParamW) realDialogBoxParamW;
decltype(&DialogBoxParamA) realDialogBoxParamA;

// A thread that is not DPI aware sees 96 on every screen, so it is left alone.
bool aware()
{
    return GetAwarenessFromDpiAwarenessContext(GetThreadDpiAwarenessContext()) != DPI_AWARENESS_UNAWARE;
}

UINT WINAPI fakeGetDpiForSystem() { return aware() ? g_dpi : realGetDpiForSystem(); }

UINT WINAPI fakeGetDpiForWindow(HWND window) { return aware() ? g_dpi : realGetDpiForWindow(window); }

HRESULT WINAPI fakeGetDpiForMonitor(HMONITOR monitor, int type, UINT* x, UINT* y)
{
    const HRESULT result = realGetDpiForMonitor(monitor, type, x, y);
    if (SUCCEEDED(result) && aware())
        *x = *y = g_dpi;
    return result;
}

int WINAPI fakeGetDeviceCaps(HDC dc, int index)
{
    if ((index == LOGPIXELSX || index == LOGPIXELSY) && aware() && realGetDeviceCaps(dc, TECHNOLOGY) == DT_RASDISPLAY)
        return static_cast<int>(g_dpi);
    return realGetDeviceCaps(dc, index);
}

int WINAPI fakeGetSystemMetrics(int index)
{
    switch (index) {
    // The screen keeps its pixels, only the scale is different.
    case SM_CXSCREEN: case SM_CYSCREEN:
    case SM_CXVIRTUALSCREEN: case SM_CYVIRTUALSCREEN: case SM_XVIRTUALSCREEN: case SM_YVIRTUALSCREEN:
    case SM_CXFULLSCREEN: case SM_CYFULLSCREEN: case SM_CXMAXIMIZED: case SM_CYMAXIMIZED:
        return realGetSystemMetrics(index);
    default:
        return aware() ? GetSystemMetricsForDpi(index, g_dpi) : realGetSystemMetrics(index);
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
    if (size > sizeof full || !SystemParametersInfoForDpi(action, sizeof full, &full, 0, g_dpi))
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
        if (SystemParametersInfoForDpi(action, sizeof font, &font, 0, g_dpi))
            std::memcpy(value, &font, sizeof font);
    }
    return result;
}

HGDIOBJ WINAPI fakeGetStockObject(int index)
{
    const HGDIOBJ object = realGetStockObject(index);
    if (index != DEFAULT_GUI_FONT || !aware())
        return object;
    static const HFONT scaled = [&] {
        LOGFONTW font{};
        GetObjectW(object, sizeof font, &font);
        font.lfHeight = MulDiv(font.lfHeight, static_cast<int>(g_dpi), static_cast<int>(g_realDpi));
        return CreateFontIndirectW(&font);
    }();
    return scaled;
}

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

    hook(L"user32", "GetDpiForSystem", &fakeGetDpiForSystem, realGetDpiForSystem);
    hook(L"user32", "GetDpiForWindow", &fakeGetDpiForWindow, realGetDpiForWindow);
    hook(L"shcore", "GetDpiForMonitor", &fakeGetDpiForMonitor, realGetDpiForMonitor);
    hook(L"gdi32", "GetDeviceCaps", &fakeGetDeviceCaps, realGetDeviceCaps);
    hook(L"gdi32", "GetStockObject", &fakeGetStockObject, realGetStockObject);
    hook(L"gdi32", "CreateFontIndirectW", &fakeCreateFontIndirectW, realCreateFontIndirectW);
    hook(L"gdi32", "CreateFontIndirectExW", &fakeCreateFontIndirectExW, realCreateFontIndirectExW);
    hook(L"user32", "GetSystemMetrics", &fakeGetSystemMetrics, realGetSystemMetrics);
    hook(L"user32", "SystemParametersInfoW", &fakeSystemParametersInfoW, realSystemParametersInfoW);
    hook(L"user32", "CreateDialogIndirectParamW", &fakeCreateDialogIndirectParamW, realCreateDialogIndirectParamW);
    hook(L"user32", "CreateDialogIndirectParamA", &fakeCreateDialogIndirectParamA, realCreateDialogIndirectParamA);
    hook(L"user32", "DialogBoxIndirectParamW", &fakeDialogBoxIndirectParamW, realDialogBoxIndirectParamW);
    hook(L"user32", "DialogBoxIndirectParamA", &fakeDialogBoxIndirectParamA, realDialogBoxIndirectParamA);
    hook(L"user32", "CreateDialogParamW", &fakeCreateDialogParamW, realCreateDialogParamW);
    hook(L"user32", "CreateDialogParamA", &fakeCreateDialogParamA, realCreateDialogParamA);
    hook(L"user32", "DialogBoxParamW", &fakeDialogBoxParamW, realDialogBoxParamW);
    hook(L"user32", "DialogBoxParamA", &fakeDialogBoxParamA, realDialogBoxParamA);
}
