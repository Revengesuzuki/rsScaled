// Windows that follow the scale of their display while they run, each in one of the ways that programs use. Nothing in them is
// wrong, so whatever rsScaled reports about them is a false alarm. The argument names the way.
#include <windows.h>
#include <commctrl.h>
#include <objidl.h>
#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

#include <cwchar>
#include <map>
#include <vector>

namespace {

HINSTANCE g_instance;
const wchar_t* g_way = L"";
HWND g_panel;           // scroll: what the controls are in
HWND g_status, g_list, g_tree, g_tabs, g_toolbar;
std::map<HWND, HFONT> g_fonts;
UINT g_dpi = 96;

bool way(const wchar_t* name) { return !std::wcscmp(g_way, name); }
int scaled(int n, UINT dpi) { return MulDiv(n, static_cast<int>(dpi), 96); }

HFONT fontFor(UINT dpi)
{
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, dpi);
    return CreateFontIndirectW(&metrics.lfMessageFont);
}

struct Control {
    int id;
    const wchar_t* cls;
    const wchar_t* text;
    int x, y, width, height;    // for 100%
    DWORD style;
};

constexpr Control plain[] = {
    {10, L"Static", L"Your files are copied every night", 12, 12, 300, 18, 0},
    {11, L"Static", L"Last copy: yesterday at 22:10", 12, 36, 300, 18, 0},
    {12, L"Button", L"Keep files that were deleted", 12, 62, 300, 20, BS_AUTOCHECKBOX},
    {13, L"Static", L"Folder:", 12, 94, 60, 18, 0},
    {14, L"Edit", L"D:\\Copies", 80, 92, 230, 24, WS_BORDER},
    {15, L"Button", L"Save changes", 112, 130, 100, 26, 0},
    {16, L"Button", L"Close", 222, 130, 90, 26, 0},
};
constexpr Control wrapped[] = {
    {10, L"Static", L"This text is long enough to need more than one line of the window, and it has room for that at every scale.", 12, 12, 300, 52, 0},
    {11, L"Static", L"In the middle", 12, 70, 300, 18, SS_CENTER},
    {12, L"Static", L"At the right", 12, 92, 300, 18, SS_RIGHT},
    {13, L"Static", L"A path that is too long for its place: C:\\Users\\Somebody\\Documents\\Printers\\Second floor", 12, 114, 300, 18, SS_ENDELLIPSIS},
    {14, L"Button", L"A button with two lines, because its text is long", 12, 138, 160, 42, BS_MULTILINE},
    {15, L"Button", L"&Shortcut", 182, 138, 130, 42, 0},
};

std::vector<Control> controls()
{
    if (way(L"wrapped"))
        return {std::begin(wrapped), std::end(wrapped)};
    return {std::begin(plain), std::end(plain)};
}

HWND holder(HWND window) { return g_panel ? g_panel : window; }

void create(HWND window)
{
    for (const Control& c : controls())
        CreateWindowExW(way(L"mirrored") ? WS_EX_LAYOUTRTL : 0, c.cls, c.text, WS_CHILD | WS_VISIBLE | c.style | (way(L"owner") && !std::wcscmp(c.cls, L"Button") ? BS_OWNERDRAW : 0),
            0, 0, 0, 0, holder(window), reinterpret_cast<HMENU>(static_cast<INT_PTR>(c.id)), g_instance, nullptr);
}

// As large as the text, with a margin
SIZE needed(HWND control, HFONT font)
{
    wchar_t text[200] = L"";
    GetWindowTextW(control, text, 200);
    const HDC dc = GetDC(control);
    const HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text, static_cast<int>(std::wcslen(text)), &size);
    SelectObject(dc, old);
    ReleaseDC(control, dc);
    return size;
}

void arrange(HWND window, UINT dpi, UINT before)
{
    const HFONT font = fontFor(dpi), old = g_fonts[window];
    if (way(L"again") && before) {      // throws the controls away and makes new ones
        for (const Control& c : controls())
            DestroyWindow(GetDlgItem(window, c.id));
        create(window);
    }
    int y = scaled(12, dpi);
    for (const Control& c : controls()) {
        const HWND control = GetDlgItem(holder(window), c.id);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        if (way(L"relative") && before) {       // from where it is now, as many programs do it
            RECT r{};
            GetWindowRect(control, &r);
            MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2);
            const auto now = [&](LONG n) { return MulDiv(n, static_cast<int>(dpi), static_cast<int>(before)); };
            SetWindowPos(control, nullptr, now(r.left), now(r.top), now(r.right - r.left), now(r.bottom - r.top), SWP_NOZORDER);
        } else if (way(L"measured")) {          // one below the other, as large as the texts
            const SIZE size = needed(control, font);
            const int height = size.cy + scaled(10, dpi);
            SetWindowPos(control, nullptr, scaled(12, dpi), y, size.cx + scaled(28, dpi), height, SWP_NOZORDER);
            y += height + scaled(2, dpi);
        } else {
            SetWindowPos(control, nullptr, scaled(c.x, dpi), scaled(c.y, dpi), scaled(c.width, dpi), scaled(c.height, dpi), SWP_NOZORDER);
        }
    }
    if (g_panel) {
        SetWindowPos(g_panel, nullptr, 0, 0, scaled(344, dpi), scaled(120, dpi), SWP_NOZORDER);
        SCROLLINFO s{sizeof s, SIF_RANGE | SIF_PAGE, 0, scaled(170, dpi), static_cast<UINT>(scaled(120, dpi)), 0, 0};
        SetScrollInfo(g_panel, SB_VERT, &s, TRUE);
    }
    if (g_list) {
        for (const HWND w : {g_status, g_list, g_tree, g_tabs, g_toolbar})
            SendMessageW(w, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        SetWindowPos(g_tabs, nullptr, scaled(8, dpi), scaled(40, dpi), scaled(308, dpi), scaled(28, dpi), SWP_NOZORDER);
        SetWindowPos(g_tree, nullptr, scaled(8, dpi), scaled(72, dpi), scaled(110, dpi), scaled(88, dpi), SWP_NOZORDER);
        SetWindowPos(g_list, nullptr, scaled(124, dpi), scaled(72, dpi), scaled(192, dpi), scaled(88, dpi), SWP_NOZORDER);
        for (int i = 0; i < 2; ++i)
            ListView_SetColumnWidth(g_list, i, scaled(90, dpi));
        SendMessageW(g_toolbar, TB_SETBUTTONSIZE, 0, MAKELPARAM(scaled(70, dpi), scaled(26, dpi)));
        SendMessageW(g_toolbar, TB_AUTOSIZE, 0, 0);
        SendMessageW(g_status, WM_SIZE, 0, 0);
    }
    g_fonts[window] = font;
    g_dpi = dpi;
    if (old)
        DeleteObject(old);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void createCommon(HWND window)
{
    INITCOMMONCONTROLSEX all{sizeof all, ICC_WIN95_CLASSES};
    InitCommonControlsEx(&all);
    const auto make = [&](const wchar_t* cls, DWORD style, int id) {
        return CreateWindowExW(0, cls, L"", WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance, nullptr);
    };
    g_toolbar = make(TOOLBARCLASSNAMEW, TBSTYLE_LIST | TBSTYLE_FLAT, 20);
    SendMessageW(g_toolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    TBBUTTON buttons[2]{};
    const wchar_t* names[] = {L"Copy", L"Paste"};
    for (int i = 0; i < 2; ++i)
        buttons[i] = {I_IMAGENONE, 30 + i, TBSTATE_ENABLED, BTNS_BUTTON, {}, 0, reinterpret_cast<INT_PTR>(names[i])};
    SendMessageW(g_toolbar, TB_ADDBUTTONSW, 2, reinterpret_cast<LPARAM>(buttons));
    g_status = make(STATUSCLASSNAMEW, 0, 21);
    SetWindowTextW(g_status, L"3 files are waiting");
    g_tabs = make(WC_TABCONTROLW, 0, 22);
    g_tree = make(WC_TREEVIEWW, WS_BORDER | TVS_HASLINES, 23);
    g_list = make(WC_LISTVIEWW, WS_BORDER | LVS_REPORT, 24);
    wchar_t general[] = L"General", advanced[] = L"Advanced", name[] = L"Name", size[] = L"Size", file[] = L"Letter", big[] = L"12 KB", root[] = L"Folders";
    int i = 0;
    for (wchar_t* text : {general, advanced}) {
        TCITEMW item{};
        item.mask = TCIF_TEXT;
        item.pszText = text;
        SendMessageW(g_tabs, TCM_INSERTITEMW, static_cast<WPARAM>(i++), reinterpret_cast<LPARAM>(&item));
    }
    i = 0;
    for (wchar_t* text : {name, size}) {
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.cx = 60;
        column.pszText = text;
        SendMessageW(g_list, LVM_INSERTCOLUMNW, static_cast<WPARAM>(i++), reinterpret_cast<LPARAM>(&column));
    }
    LVITEMW item{};
    item.mask = LVIF_TEXT;
    item.pszText = file;
    SendMessageW(g_list, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
    item.iSubItem = 1;
    item.pszText = big;
    SendMessageW(g_list, LVM_SETITEMTEXTW, 0, reinterpret_cast<LPARAM>(&item));
    TVINSERTSTRUCTW node{};
    node.item.mask = TVIF_TEXT;
    node.item.pszText = root;
    SendMessageW(g_tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&node));
}

// Draws the texts itself, with GDI or GDI+
void paint(HWND window)
{
    PAINTSTRUCT p{};
    const HDC dc = BeginPaint(window, &p);
    const HGDIOBJ old = SelectObject(dc, g_fonts[window]);
    SetBkMode(dc, TRANSPARENT);
    if (way(L"painted")) {
        RECT line{scaled(12, g_dpi), scaled(12, g_dpi), scaled(312, g_dpi), scaled(32, g_dpi)};
        DrawTextW(dc, L"One line that DrawText puts here", -1, &line, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        RECT box{scaled(12, g_dpi), scaled(40, g_dpi), scaled(312, g_dpi), scaled(100, g_dpi)};
        DrawTextW(dc, L"Several lines, broken by Windows at the end of the rectangle that the program gives it.", -1, &box, DT_WORDBREAK);
        const wchar_t text[] = L"And one from TextOut";
        TextOutW(dc, scaled(12, g_dpi), scaled(110, g_dpi), text, static_cast<int>(std::size(text)) - 1);
    } else if (way(L"gdiplus")) {
        Gdiplus::Graphics g(dc);
        const Gdiplus::Font font(L"Segoe UI", static_cast<Gdiplus::REAL>(scaled(12, g_dpi)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const Gdiplus::SolidBrush black(Gdiplus::Color(0, 0, 0));
        const auto draw = [&](const wchar_t* text, int y, int height) {
            const auto n = [](int v) { return static_cast<Gdiplus::REAL>(scaled(v, g_dpi)); };
            g.DrawString(text, -1, &font, Gdiplus::RectF(n(12), n(y), n(300), n(height)), nullptr, &black);
        };
        draw(L"One line from GDI+", 12, 22);
        draw(L"Several lines from GDI+, which breaks them at the end of the rectangle that the program gives it.", 44, 60);
    }
    SelectObject(dc, old);
    EndPaint(window, &p);
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    static UINT late = 0;
    switch (message) {
    case WM_NCCREATE:
        if (way(L"first"))
            EnableNonClientDpiScaling(window);
        break;
    case WM_DPICHANGED: {
        const RECT& r = *reinterpret_cast<const RECT*>(l);
        SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        late = LOWORD(w);
        if (way(L"late"))
            SetTimer(window, 1, 1000, nullptr);
        else
            arrange(window, LOWORD(w), g_dpi);
        return 0;
    }
    case WM_TIMER:
        KillTimer(window, 1);
        arrange(window, late, g_dpi);
        return 0;
    case WM_PAINT:
        if (!way(L"painted") && !way(L"gdiplus"))
            break;
        paint(window);
        return 0;
    case WM_DRAWITEM: {
        const auto& d = *reinterpret_cast<const DRAWITEMSTRUCT*>(l);
        wchar_t text[100] = L"";
        GetWindowTextW(d.hwndItem, text, 100);
        RECT r = d.rcItem;
        FillRect(d.hDC, &r, GetSysColorBrush(COLOR_BTNFACE));
        DrawEdge(d.hDC, &r, EDGE_RAISED, BF_RECT);
        SetBkMode(d.hDC, TRANSPARENT);
        DrawTextW(d.hDC, text, -1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    case WM_DESTROY:
        if (!GetParent(window))
            PostQuitMessage(0);
        break;
    }
    return DefWindowProcW(window, message, w, l);
}

INT_PTR CALLBACK dialogProc(HWND window, UINT message, WPARAM, LPARAM)
{
    if (message != WM_INITDIALOG)
        return FALSE;
    for (const wchar_t* text : {L"One", L"Two", L"Many"})
        SendDlgItemMessageW(window, 112, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
    SendDlgItemMessageW(window, 112, CB_SETCURSEL, 1, 0);
    return TRUE;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    g_instance = instance;
    if (__argc > 1)
        g_way = __wargv[1];
    ULONG_PTR token = 0;
    const Gdiplus::GdiplusStartupInput input;
    if (way(L"gdiplus"))
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
    if (way(L"first"))      // the first kind of per-monitor awareness, where Windows does less by itself
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE);
    WNDCLASSW c{};
    c.lpfnWndProc = windowProc;
    c.hInstance = instance;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    c.lpszClassName = L"FollowingSample";
    RegisterClassW(&c);
    HWND window = nullptr;
    if (way(L"dialog")) {
        InitCommonControls();
        window = CreateDialogParamW(instance, MAKEINTRESOURCEW(100), nullptr, dialogProc, 0);
    } else {
        const UINT dpi = GetDpiForSystem();
        RECT r{0, 0, scaled(way(L"scroll") ? 344 : 324, dpi), scaled(way(L"measured") ? 230 : 192, dpi)};
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        window = CreateWindowExW(way(L"mirrored") ? WS_EX_LAYOUTRTL : 0, c.lpszClassName, L"Backup", WS_OVERLAPPEDWINDOW, 60, 60, r.right - r.left, r.bottom - r.top, nullptr, nullptr, instance, nullptr);
        if (way(L"scroll"))
            g_panel = CreateWindowExW(0, c.lpszClassName, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN, 0, 0, 0, 0, window, nullptr, instance, nullptr);
        if (way(L"common"))
            createCommon(window);
        else if (!way(L"painted") && !way(L"gdiplus"))
            create(window);
        arrange(window, dpi, 0);
    }
    ShowWindow(window, SW_SHOW);
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
