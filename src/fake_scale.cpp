#include "fake_scale.h"

#include "hook.h"

#include <cstring>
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
decltype(&GetStockObject) realGetStockObject;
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

BOOL WINAPI fakeSystemParametersInfoW(UINT action, UINT param, PVOID value, UINT flags)
{
    if (aware() && (action == SPI_GETNONCLIENTMETRICS || action == SPI_GETICONTITLELOGFONT || action == SPI_GETICONMETRICS))
        return SystemParametersInfoForDpi(action, param, value, flags, g_dpi);
    return realSystemParametersInfoW(action, param, value, flags);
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

// Windows sizes a dialog by its font, inside a function that asks nobody for the scale.
// A copy of the template with a larger point size has the same effect.
std::vector<BYTE> scaledTemplate(const DLGTEMPLATE* original)
{
    if (!original || !aware())
        return {};
    const auto* words = reinterpret_cast<const WORD*>(original);
    const bool extended = words[0] == 1 && words[1] == 0xFFFF;
    DWORD style;
    std::memcpy(&style, words + (extended ? 6 : 0), sizeof style);
    if (!(style & DS_SETFONT))
        return {};
    const auto skip = [](const WORD* w) {
        if (*w == 0xFFFF)
            return w + 2;
        while (*w)
            ++w;
        return w + 1;
    };
    const WORD* at = words + (extended ? 13 : 9);
    at = skip(skip(at));    // menu and class
    while (*at)             // title
        ++at;
    ++at;

    const auto* bytes = reinterpret_cast<const BYTE*>(original);
    const std::size_t pointSize = reinterpret_cast<const BYTE*>(at) - bytes;
    // The template does not say how long it is, so everything readable behind it is copied.
    MEMORY_BASIC_INFORMATION region{};
    VirtualQuery(original, &region, sizeof region);
    std::size_t size = static_cast<const BYTE*>(region.BaseAddress) + region.RegionSize - bytes;
    if (size > 0x20000)
        size = 0x20000;
    std::vector<BYTE> copy(bytes, bytes + size);
    WORD points;
    std::memcpy(&points, copy.data() + pointSize, sizeof points);
    if (points != 0x7FFF) {
        points = static_cast<WORD>(MulDiv(points, static_cast<int>(g_dpi), static_cast<int>(g_realDpi)));
        std::memcpy(copy.data() + pointSize, &points, sizeof points);
    }
    return copy;
}

class Template {
public:
    explicit Template(const DLGTEMPLATE* original) : original_(original), copy_(scaledTemplate(original)) {}
    const DLGTEMPLATE* get() const { return copy_.empty() ? original_ : reinterpret_cast<const DLGTEMPLATE*>(copy_.data()); }

private:
    const DLGTEMPLATE* original_;
    std::vector<BYTE> copy_;
};

const DLGTEMPLATE* fromResource(HINSTANCE module, HRSRC resource)
{
    return resource ? static_cast<const DLGTEMPLATE*>(LockResource(LoadResource(module, resource))) : nullptr;
}

HWND WINAPI fakeCreateDialogIndirectParamW(HINSTANCE m, LPCDLGTEMPLATEW t, HWND owner, DLGPROC p, LPARAM l)
{
    return realCreateDialogIndirectParamW(m, Template(t).get(), owner, p, l);
}

HWND WINAPI fakeCreateDialogIndirectParamA(HINSTANCE m, LPCDLGTEMPLATEA t, HWND owner, DLGPROC p, LPARAM l)
{
    return realCreateDialogIndirectParamA(m, Template(t).get(), owner, p, l);
}

INT_PTR WINAPI fakeDialogBoxIndirectParamW(HINSTANCE m, LPCDLGTEMPLATEW t, HWND owner, DLGPROC p, LPARAM l)
{
    return realDialogBoxIndirectParamW(m, Template(t).get(), owner, p, l);
}

INT_PTR WINAPI fakeDialogBoxIndirectParamA(HINSTANCE m, LPCDLGTEMPLATEA t, HWND owner, DLGPROC p, LPARAM l)
{
    return realDialogBoxIndirectParamA(m, Template(t).get(), owner, p, l);
}

HWND WINAPI fakeCreateDialogParamW(HINSTANCE m, LPCWSTR name, HWND owner, DLGPROC p, LPARAM l)
{
    const auto* t = fromResource(m, FindResourceW(m, name, reinterpret_cast<LPCWSTR>(RT_DIALOG)));
    return t ? realCreateDialogIndirectParamW(m, Template(t).get(), owner, p, l) : realCreateDialogParamW(m, name, owner, p, l);
}

HWND WINAPI fakeCreateDialogParamA(HINSTANCE m, LPCSTR name, HWND owner, DLGPROC p, LPARAM l)
{
    const auto* t = fromResource(m, FindResourceA(m, name, reinterpret_cast<LPCSTR>(RT_DIALOG)));
    return t ? realCreateDialogIndirectParamA(m, Template(t).get(), owner, p, l) : realCreateDialogParamA(m, name, owner, p, l);
}

INT_PTR WINAPI fakeDialogBoxParamW(HINSTANCE m, LPCWSTR name, HWND owner, DLGPROC p, LPARAM l)
{
    const auto* t = fromResource(m, FindResourceW(m, name, reinterpret_cast<LPCWSTR>(RT_DIALOG)));
    return t ? realDialogBoxIndirectParamW(m, Template(t).get(), owner, p, l) : realDialogBoxParamW(m, name, owner, p, l);
}

INT_PTR WINAPI fakeDialogBoxParamA(HINSTANCE m, LPCSTR name, HWND owner, DLGPROC p, LPARAM l)
{
    const auto* t = fromResource(m, FindResourceA(m, name, reinterpret_cast<LPCSTR>(RT_DIALOG)));
    return t ? realDialogBoxIndirectParamA(m, Template(t).get(), owner, p, l) : realDialogBoxParamA(m, name, owner, p, l);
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
