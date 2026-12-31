// sizes [dpi]: creates each kind of control that Windows has and prints how large it makes itself.
// Without a number it shows what the display really gives. With one, the process is told that scale first, as in a fake run.
#include "fake_scale.h"
#include "hook.h"

#include <windows.h>
#include <commctrl.h>

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <utility>

namespace {

HWND g_window;
const char* g_group = "";

void print(const char* what, long a, long b = -1)
{
    if (b < 0)
        std::printf("%s, %s: %ld\n", g_group, what, a);
    else
        std::printf("%s, %s: %ldx%ld\n", g_group, what, a, b);
}

HWND control(const wchar_t* cls, DWORD style, HFONT font, const wchar_t* text = L"", DWORD ex = 0)
{
    const HWND w = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 300, 200, g_window, nullptr, nullptr, nullptr);
    if (font)
        SendMessageW(w, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    return w;
}

RECT frame(HWND w)
{
    RECT r{};
    GetWindowRect(w, &r);
    OffsetRect(&r, -r.left, -r.top);
    return r;
}

void measure(HFONT font)
{
    wchar_t text[] = L"Paper size";
    // Status bar
    HWND w = control(L"msctls_statusbar32", 0, font);
    SendMessageW(w, WM_SIZE, 0, 0);
    print("status bar", frame(w).bottom);
    DestroyWindow(w);

    // Toolbar, with captions only and with room for pictures too
    for (const DWORD style : {0ul, static_cast<DWORD>(TBSTYLE_LIST), static_cast<DWORD>(TBSTYLE_FLAT)}) {
        w = control(L"ToolbarWindow32", style, font);
        SendMessageW(w, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
        if (style != TBSTYLE_FLAT)
            SendMessageW(w, TB_SETBITMAPSIZE, 0, 0);
        TBBUTTON buttons[2]{};
        for (auto& b : buttons) {
            b.iBitmap = I_IMAGENONE;
            b.fsState = TBSTATE_ENABLED;
            b.fsStyle = BTNS_AUTOSIZE;
            b.iString = reinterpret_cast<INT_PTR>(text);
        }
        SendMessageW(w, TB_ADDBUTTONSW, 2, reinterpret_cast<LPARAM>(buttons));
        SendMessageW(w, TB_AUTOSIZE, 0, 0);
        RECT item{};
        SendMessageW(w, TB_GETITEMRECT, 0, reinterpret_cast<LPARAM>(&item));
        print(style == TBSTYLE_FLAT ? "toolbar button with a picture" : style ? "toolbar button beside" : "toolbar button", item.right - item.left, item.bottom - item.top);
        print("toolbar", frame(w).bottom);
        DestroyWindow(w);
    }

    // Tabs
    w = control(L"SysTabControl32", 0, font);
    TCITEMW tab{};
    tab.mask = TCIF_TEXT;
    tab.pszText = text;
    SendMessageW(w, TCM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&tab));
    SendMessageW(w, TCM_INSERTITEMW, 1, reinterpret_cast<LPARAM>(&tab));
    RECT r{};
    SendMessageW(w, TCM_GETITEMRECT, 1, reinterpret_cast<LPARAM>(&r));
    print("tab", r.right - r.left, r.bottom - r.top);
    r = {0, 0, 300, 200};
    SendMessageW(w, TCM_ADJUSTRECT, FALSE, reinterpret_cast<LPARAM>(&r));
    print("inside of the tabs starts at", r.left, r.top);
    DestroyWindow(w);

    // List with a header
    w = control(L"SysListView32", LVS_REPORT, font);
    LVCOLUMNW column{};
    column.mask = LVCF_TEXT | LVCF_WIDTH;
    column.cx = 120;
    column.pszText = text;
    SendMessageW(w, LVM_INSERTCOLUMNW, 0, reinterpret_cast<LPARAM>(&column));
    LVITEMW row{};
    row.mask = LVIF_TEXT;
    row.pszText = text;
    SendMessageW(w, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&row));
    r = {LVIR_BOUNDS, 0, 0, 0};
    SendMessageW(w, LVM_GETITEMRECT, 0, reinterpret_cast<LPARAM>(&r));
    print("list row", r.bottom - r.top);
    const HWND header = reinterpret_cast<HWND>(SendMessageW(w, LVM_GETHEADER, 0, 0));
    print("list header", frame(header).bottom);
    SendMessageW(w, LVM_SETCOLUMNWIDTH, 0, LVSCW_AUTOSIZE);
    print("list column for its rows", static_cast<long>(SendMessageW(w, LVM_GETCOLUMNWIDTH, 0, 0)));
    SendMessageW(w, LVM_SETCOLUMNWIDTH, 0, LVSCW_AUTOSIZE_USEHEADER);
    DestroyWindow(w);

    // Tree
    w = control(L"SysTreeView32", TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT, font);
    TVINSERTSTRUCTW node{};
    node.hInsertAfter = TVI_LAST;
    node.item.mask = TVIF_TEXT;
    node.item.pszText = text;
    SendMessageW(w, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&node));
    print("tree row", static_cast<long>(SendMessageW(w, TVM_GETITEMHEIGHT, 0, 0)));
    print("tree indent", static_cast<long>(SendMessageW(w, TVM_GETINDENT, 0, 0)));
    DestroyWindow(w);

    // Combo boxes and a list box
    for (const DWORD style : {static_cast<DWORD>(CBS_DROPDOWNLIST), static_cast<DWORD>(CBS_DROPDOWN)}) {
        w = control(L"COMBOBOX", style, font);
        SendMessageW(w, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
        print(style == CBS_DROPDOWN ? "combo box with a field" : "combo box", frame(w).bottom);
        print("combo box row", static_cast<long>(SendMessageW(w, CB_GETITEMHEIGHT, 0, 0)));
        COMBOBOXINFO info{};
        info.cbSize = sizeof info;
        if (GetComboBoxInfo(w, &info)) {
            print("combo box arrow", info.rcButton.right - info.rcButton.left);
            print("combo box text", info.rcItem.right - info.rcItem.left, info.rcItem.bottom - info.rcItem.top);
        }
        DestroyWindow(w);
    }
    w = control(L"LISTBOX", 0, font);
    print("list box row", static_cast<long>(SendMessageW(w, LB_GETITEMHEIGHT, 0, 0)));
    DestroyWindow(w);

    // Date and month
    w = control(L"SysDateTimePick32", 0, font);
    SIZE ideal{-1, -1};
    if (SendMessageW(w, DTM_GETIDEALSIZE, 0, reinterpret_cast<LPARAM>(&ideal)) && ideal.cx > 0)
        print("date picker", ideal.cx, ideal.cy);
    DATETIMEPICKERINFO date{};
    date.cbSize = sizeof date;
    SendMessageW(w, DTM_GETDATETIMEPICKERINFO, 0, reinterpret_cast<LPARAM>(&date));
    print("date picker button", date.rcButton.right - date.rcButton.left);
    DestroyWindow(w);
    w = control(L"SysMonthCal32", 0, font);
    r = {};
    SendMessageW(w, MCM_GETMINREQRECT, 0, reinterpret_cast<LPARAM>(&r));
    print("month", r.right, r.bottom);
    DestroyWindow(w);

    // Buttons, and the space that a field has beside its scroll bar
    for (const auto& [style, name] : {std::pair{BS_PUSHBUTTON, "button"}, {BS_AUTOCHECKBOX, "check box"}, {BS_AUTORADIOBUTTON, "option"}, {BS_SPLITBUTTON, "split button"}}) {
        w = control(L"BUTTON", static_cast<DWORD>(style), font, text);
        ideal = {};
        if (SendMessageW(w, BCM_GETIDEALSIZE, 0, reinterpret_cast<LPARAM>(&ideal)) && ideal.cx > 0)
            print(name, ideal.cx, ideal.cy);
        DestroyWindow(w);
    }
    w = control(L"EDIT", WS_VSCROLL | WS_HSCROLL | ES_MULTILINE, font, text, WS_EX_CLIENTEDGE);
    GetClientRect(w, &r);
    print("scroll bars", 296 - r.right, 196 - r.bottom);
    SendMessageW(w, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&r));
    print("field text starts at", r.left, r.top);
    DestroyWindow(w);
    w = control(L"msctls_trackbar32", 0, font);
    r = {};
    SendMessageW(w, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&r));
    print("slider", r.right - r.left, r.bottom - r.top);
    DestroyWindow(w);
}

} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Both kinds of common controls are loaded before the scale is changed, as they are in most programs.
    wchar_t folder[MAX_PATH];
    GetSystemDirectoryW(folder, MAX_PATH);
    ACTCTXW a{};
    a.cbSize = sizeof a;
    a.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
    a.lpSource = L"shell32.dll";
    a.lpAssemblyDirectory = folder;
    a.lpResourceName = MAKEINTRESOURCEW(124);       // asks for version 6 of the common controls
    const HANDLE newer = CreateActCtxW(&a);
    ULONG_PTR cookie = 0;
    INITCOMMONCONTROLSEX all{sizeof all, ICC_WIN95_CLASSES | ICC_DATE_CLASSES};
    InitCommonControlsEx(&all);
    ActivateActCtx(newer, &cookie);
    const auto initialize = reinterpret_cast<decltype(&InitCommonControlsEx)>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW(L"comctl32.dll"), "InitCommonControlsEx")));
    initialize(&all);
    DeactivateActCtx(0, cookie);

    if (argc > 1) {
        if (MH_Initialize() != MH_OK)
            return 2;
        fakeScale(static_cast<unsigned>(std::atoi(argv[1])));
    }
    g_group = "height, system aware";
    const auto own = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    for (const auto& [index, name] : {std::pair{OEM_FIXED_FONT, "OEM_FIXED_FONT"}, {ANSI_FIXED_FONT, "ANSI_FIXED_FONT"}, {ANSI_VAR_FONT, "ANSI_VAR_FONT"},
             {SYSTEM_FONT, "SYSTEM_FONT"}, {DEVICE_DEFAULT_FONT, "DEVICE_DEFAULT_FONT"}, {SYSTEM_FIXED_FONT, "SYSTEM_FIXED_FONT"}, {DEFAULT_GUI_FONT, "DEFAULT_GUI_FONT"}}) {
        LOGFONTW f{};
        GetObjectW(GetStockObject(index), sizeof f, &f);
        print(name, std::abs(f.lfHeight));
    }
    NONCLIENTMETRICSA ansi{};
    ansi.cbSize = sizeof ansi;
    SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof ansi, &ansi, 0);
    print("menu font for ANSI text", std::abs(ansi.lfMenuFont.lfHeight));
    print("caption for ANSI text", ansi.iCaptionHeight);
    g_group = "desktop, system aware";
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    print("work area", work.right - work.left, work.bottom - work.top);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    print("work area for ANSI text", work.right - work.left, work.bottom - work.top);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor);
    print("work area of the monitor", monitor.rcWork.right - monitor.rcWork.left, monitor.rcWork.bottom - monitor.rcWork.top);
    print("screen", monitor.rcMonitor.right - monitor.rcMonitor.left, monitor.rcMonitor.bottom - monitor.rcMonitor.top);
    print("inside of a maximized window", GetSystemMetrics(SM_CXFULLSCREEN), GetSystemMetrics(SM_CYFULLSCREEN));
    print("maximized window", GetSystemMetrics(SM_CXMAXIMIZED), GetSystemMetrics(SM_CYMAXIMIZED));
    WNDCLASSW plain{};
    plain.lpfnWndProc = DefWindowProcW;
    plain.lpszClassName = L"plain";
    RegisterClassW(&plain);
    for (const DWORD style : {0ul, static_cast<DWORD>(WS_MAXIMIZE)}) {
        const HWND w = CreateWindowExW(0, L"plain", L"", WS_OVERLAPPEDWINDOW | style, CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, nullptr, nullptr, nullptr, nullptr);
        RECT r{};
        GetWindowRect(w, &r);
        if (style)      // the borders are as wide on both sides, and Windows draws them at the scale of the display
            print("where a maximized window ends", r.right + r.left, r.bottom + r.top);
        else
            print("window without a size", r.right - r.left, r.bottom - r.top);
        DestroyWindow(w);
    }
    SetThreadDpiAwarenessContext(own);
    g_window = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 800, 600, nullptr, nullptr, nullptr, nullptr);
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
    const HFONT message = CreateFontIndirectW(&metrics.lfMessageFont);
    for (const bool styles : {false, true}) {
        if (styles)
            ActivateActCtx(newer, &cookie);
        g_group = styles ? "visual styles, its own font" : "without them, its own font";
        measure(nullptr);
        g_group = styles ? "visual styles, message font" : "without them, message font";
        measure(message);
        if (styles)
            DeactivateActCtx(0, cookie);
    }
    return 0;
}
