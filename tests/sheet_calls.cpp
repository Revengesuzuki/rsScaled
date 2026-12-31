// What a property sheet asks Windows for before it knows how large its pages are. For the probe, which has to give it the other scale.
#include "hook.h"

#include <windows.h>
#include <commctrl.h>
#include <prsht.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#ifdef _MSC_VER
#include <intrin.h>
#else
#define _ReturnAddress() __builtin_return_address(0)
#endif

namespace {

bool g_on = false;

void say(void* caller, const char* form, ...)
{
    if (!g_on)
        return;
    g_on = false;
    HMODULE m = nullptr;
    wchar_t path[MAX_PATH] = L"?";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(caller), &m))
        GetModuleFileNameW(m, path, MAX_PATH);
    const wchar_t* name = wcsrchr(path, L'\\');
    char text[300];
    va_list args;
    va_start(args, form);
    std::vsnprintf(text, sizeof text, form, args);
    va_end(args);
    std::printf("%ls+%llx %s\n", name ? name + 1 : path, static_cast<unsigned long long>(static_cast<char*>(caller) - reinterpret_cast<char*>(m)), text);
    g_on = true;
}

#define WATCH(result, name, params, args, ...)                                                                                                       \
    decltype(&name) real##name;                                                                                                                      \
    result WINAPI watch##name params                                                                                                                 \
    {                                                                                                                                                \
        void* const from = _ReturnAddress();                                                                                                         \
        const auto r = real##name args;                                                                                                              \
        say(from, #name " " __VA_ARGS__);                                                                                                             \
        return r;                                                                                                                                    \
    }

WATCH(HFONT, CreateFontIndirectW, (const LOGFONTW* f), (f), "%ld %ls", f ? f->lfHeight : 0, f ? f->lfFaceName : L"")
WATCH(HFONT, CreateFontIndirectExW, (const ENUMLOGFONTEXDVW* f), (f), "%ld %ls", f->elfEnumLogfontEx.elfLogFont.lfHeight, f->elfEnumLogfontEx.elfLogFont.lfFaceName)
WATCH(HFONT, CreateFontW, (int h, int w, int e, int o, int b, DWORD i, DWORD u, DWORD s, DWORD c, DWORD p, DWORD q, DWORD l, DWORD y, LPCWSTR n), (h, w, e, o, b, i, u, s, c, p, q, l, y, n), "%d %ls", h, n)
WATCH(int, GetDeviceCaps, (HDC dc, int i), (dc, i), "%d = %d", i, r)
WATCH(UINT, GetDpiForWindow, (HWND w), (w), "= %u", r)
WATCH(UINT, GetDpiForSystem, (), (), "= %u", r)
WATCH(LONG, GetDialogBaseUnits, (), (), "= %ld,%ld", r & 0xFFFF, r >> 16)
WATCH(BOOL, MapDialogRect, (HWND w, LPRECT q), (w, q), "= %ld,%ld,%ld,%ld", q->left, q->top, q->right, q->bottom)
WATCH(BOOL, GetTextMetricsW, (HDC dc, LPTEXTMETRICW m), (dc, m), "= %ld,%ld", m->tmAveCharWidth, m->tmHeight)
WATCH(BOOL, GetTextExtentPointW, (HDC dc, LPCWSTR s, int n, LPSIZE z), (dc, s, n, z), "%d = %ld,%ld", n, z->cx, z->cy)
WATCH(BOOL, GetTextExtentPoint32W, (HDC dc, LPCWSTR s, int n, LPSIZE z), (dc, s, n, z), "%d = %ld,%ld", n, z->cx, z->cy)
WATCH(int, MulDiv, (int a, int b, int c), (a, b, c), "%d*%d/%d = %d", a, b, c, r)
WATCH(HGDIOBJ, GetStockObject, (int i), (i), "%d", i)
WATCH(BOOL, SystemParametersInfoW, (UINT a, UINT b, PVOID c, UINT d), (a, b, c, d), "%u", a)
WATCH(BOOL, SystemParametersInfoForDpi, (UINT a, UINT b, PVOID c, UINT d, UINT e), (a, b, c, d, e), "%u for %u", a, e)
WATCH(int, GetSystemMetricsForDpi, (int i, UINT d), (i, d), "%d for %u = %d", i, d, r)
WATCH(HWND, CreateDialogIndirectParamW, (HINSTANCE m, LPCDLGTEMPLATEW t, HWND o, DLGPROC p, LPARAM l), (m, t, o, p, l), "%d x %d", t->cx, t->cy)
WATCH(BOOL, SetWindowPos, (HWND w, HWND z, int x, int y, int cx, int cy, UINT f), (w, z, x, y, cx, cy, f), "%d,%d %d,%d %x", x, y, cx, cy, f)

INT_PTR CALLBACK page(HWND, UINT, WPARAM, LPARAM) { return FALSE; }

} // namespace

int main(int argc, char**)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    MH_Initialize();
    wchar_t folder[MAX_PATH];
    GetSystemDirectoryW(folder, MAX_PATH);
    ACTCTXW a{};
    a.cbSize = sizeof a;
    a.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
    a.lpSource = L"shell32.dll";
    a.lpAssemblyDirectory = folder;
    a.lpResourceName = MAKEINTRESOURCEW(124);
    ULONG_PTR cookie = 0;
    if (argc > 1)
        ActivateActCtx(CreateActCtxW(&a), &cookie);
    const HMODULE controls = LoadLibraryW(L"comctl32.dll");
    const auto open = reinterpret_cast<decltype(&PropertySheetW)>(reinterpret_cast<void*>(GetProcAddress(controls, "PropertySheetW")));
#define HOOK(dll, name) hook(dll, #name, &watch##name, real##name)
    HOOK(L"gdi32", CreateFontIndirectW);
    HOOK(L"gdi32", CreateFontIndirectExW);
    HOOK(L"gdi32", CreateFontW);
    HOOK(L"gdi32", GetDeviceCaps);
    HOOK(L"gdi32", GetTextMetricsW);
    HOOK(L"gdi32", GetTextExtentPointW);
    HOOK(L"gdi32", GetTextExtentPoint32W);
    HOOK(L"gdi32", GetStockObject);
    HOOK(L"user32", GetDpiForWindow);
    HOOK(L"user32", GetDpiForSystem);
    HOOK(L"user32", GetDialogBaseUnits);
    HOOK(L"user32", MapDialogRect);
    HOOK(L"user32", SystemParametersInfoW);
    HOOK(L"user32", SystemParametersInfoForDpi);
    HOOK(L"user32", GetSystemMetricsForDpi);
    HOOK(L"user32", CreateDialogIndirectParamW);
    HOOK(L"user32", SetWindowPos);
    HOOK(L"kernel32", MulDiv);
    PROPSHEETPAGEW p[2] = {};
    for (auto& one : p) {
        one.dwSize = sizeof one;
        one.hInstance = GetModuleHandleW(nullptr);
        one.pszTemplate = MAKEINTRESOURCEW(101);
        one.pfnDlgProc = page;
    }
    PROPSHEETHEADERW h{};
    h.dwSize = sizeof h;
    h.dwFlags = PSH_PROPSHEETPAGE | PSH_MODELESS;
    h.hInstance = GetModuleHandleW(nullptr);
    h.pszCaption = L"Sheet";
    h.nPages = 2;
    h.ppsp = p;
    g_on = true;
    const HWND sheet = reinterpret_cast<HWND>(open(&h));
    g_on = false;
    RECT r{};
    const HWND shown = PropSheet_GetCurrentPageHwnd(sheet);
    GetWindowRect(shown, &r);
    RECT units{0, 0, 260, 90};
    MapDialogRect(shown, &units);
    std::printf("page %ld x %ld, its template %ld x %ld\n", r.right - r.left, r.bottom - r.top, units.right, units.bottom);
    return 0;
}
