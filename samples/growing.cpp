// Windows whose texts have room to grow, each in one of the ways that programs use. All texts come from the resources, some of
// them from a library with a language. Nothing is wrong with longer texts either, so whatever rsScaled reports is a false alarm.
// The argument names the way.
#include <windows.h>
#include <commctrl.h>
#include <prsht.h>

#include <algorithm>
#include <cwchar>
#include <string>
#include <vector>

namespace {

HINSTANCE g_instance;
HMODULE g_texts;        // where the texts come from
const wchar_t* g_way = L"";
HFONT g_font;
bool g_mirrored = false;

struct Painted {
    std::wstring text;
    RECT room;
    UINT flags;         // of DrawText, or 0 for TextOut
};
std::vector<Painted> g_painted;

bool way(const wchar_t* name) { return !std::wcscmp(g_way, name); }

std::wstring text(UINT id, HMODULE from = nullptr)
{
    const wchar_t* start = nullptr;
    const int length = LoadStringW(from ? from : g_texts, id, reinterpret_cast<wchar_t*>(&start), 0);
    return std::wstring(start ? start : L"", static_cast<std::size_t>(length));
}

SIZE measure(const std::wstring& s, int width = 0, UINT flags = 0)
{
    const HDC dc = GetDC(nullptr);
    const HGDIOBJ before = SelectObject(dc, g_font);
    RECT r{0, 0, width, 0};
    DrawTextW(dc, s.c_str(), -1, &r, DT_CALCRECT | flags | (width ? DT_WORDBREAK : 0u));
    SelectObject(dc, before);
    ReleaseDC(nullptr, dc);
    return {r.right, r.bottom};
}

HWND add(HWND parent, const wchar_t* cls, const std::wstring& s, int id, RECT r, DWORD style, DWORD exStyle = 0)
{
    const HWND w = CreateWindowExW(exStyle, cls, s.c_str(), WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style, r.left, r.top, r.right - r.left, r.bottom - r.top,
        parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance, nullptr);
    SendMessageW(w, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), 0);
    return w;
}

// Puts one control below the other, each as large as its text, and tells how much room they take.
class Column {
public:
    explicit Column(HWND parent) : parent_(parent) {}

    void label(const std::wstring& s) { put(L"Static", s, measure(s), SS_NOPREFIX); }
    void lines(const std::wstring& s, int width)
    {
        SIZE size = measure(s, width);
        size.cx = std::max<LONG>(size.cx, width);
        put(L"Static", s, size, 0);
    }
    void button(const std::wstring& s, DWORD style = 0)
    {
        const HWND w = put(L"Button", s, {10, 10}, style);
        SIZE size{};
        SendMessageW(w, BCM_GETIDEALSIZE, 0, reinterpret_cast<LPARAM>(&size));
        const SIZE own = measure(s);        // the older controls do not know their size
        size.cx = std::max(size.cx, own.cx + 28);
        size.cy = std::max(size.cy, own.cy + 8);
        SetWindowPos(w, nullptr, 0, 0, size.cx, size.cy, SWP_NOMOVE | SWP_NOZORDER);
        y_ += size.cy - 10;
        width_ = std::max<int>(width_, size.cx);
    }
    // A row of buttons that goes on below when the window is not wide enough
    void row(const std::vector<std::wstring>& texts, int width)
    {
        int x = 12, high = 0;
        for (const std::wstring& s : texts) {
            const SIZE size = measure(s);
            const int w = std::max<int>(size.cx + 28, 75), h = size.cy + 10;
            if (x > 12 && x + w > width) {
                x = 12;
                y_ += high + 6;
            }
            add(parent_, L"Button", s, id_++, {x, y_, x + w, y_ + h}, 0);
            width_ = std::max(width_, x + w - 12);
            x += w + 6;
            high = h;
        }
        y_ += high + 8;
    }
    void list(const wchar_t* cls, const std::vector<std::wstring>& texts, DWORD style, UINT message)
    {
        int width = 60;
        for (const std::wstring& s : texts)
            width = std::max<int>(width, measure(s).cx);
        width += 2 * GetSystemMetrics(SM_CXVSCROLL) + 12;
        const HWND w = put(cls, {}, {width, 100}, style | WS_VSCROLL);
        for (const std::wstring& s : texts)
            SendMessageW(w, message, 0, reinterpret_cast<LPARAM>(s.c_str()));
        if (message == CB_ADDSTRING)
            SendMessageW(w, CB_SETCURSEL, 0, 0);
    }
    void paint(const std::wstring& s, UINT flags, int width = 0)
    {
        SIZE size = measure(s, flags & DT_WORDBREAK ? width : 0, flags & ~static_cast<UINT>(DT_END_ELLIPSIS));
        if (width)
            size.cx = width;
        g_painted.push_back({s, {12, y_, 12 + size.cx, y_ + size.cy}, flags});
        took(size);
    }
    HWND put(const wchar_t* cls, const std::wstring& s, SIZE size, DWORD style)
    {
        const HWND w = add(parent_, cls, s, id_++, {12, y_, 12 + size.cx, y_ + size.cy}, style);
        took(size);
        return w;
    }
    SIZE room() const { return {width_ + 24, y_ + 4}; }

private:
    void took(SIZE size)
    {
        y_ += size.cy + 8;
        width_ = std::max<int>(width_, size.cx);
    }

    HWND parent_;
    int y_ = 12, width_ = 200, id_ = 10;
};

std::vector<std::wstring> split(const std::wstring& s, wchar_t at)
{
    std::vector<std::wstring> parts(1);
    for (const wchar_t c : s)
        if (c == at)
            parts.emplace_back();
        else
            parts.back() += c;
    return parts;
}

std::wstring filled(const std::wstring& format, int number)
{
    wchar_t out[500] = L"";
    _snwprintf(out, 499, format.c_str(), number);
    return out;
}

std::wstring message(const std::wstring& format, const wchar_t* first, const wchar_t* second)
{
    const DWORD_PTR values[] = {reinterpret_cast<DWORD_PTR>(first), reinterpret_cast<DWORD_PTR>(second)};
    wchar_t out[500] = L"";
    FormatMessageW(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ARGUMENT_ARRAY, format.c_str(), 0, 0, out, 500,
        reinterpret_cast<va_list*>(const_cast<DWORD_PTR*>(values)));
    return out;
}

SIZE common(HWND window)
{
    const HWND tabs = add(window, WC_TABCONTROLW, {}, 30, {12, 60, 612, 330}, 0);
    for (int i = 0; i < 3; ++i) {
        std::wstring s = text(static_cast<UINT>(60 + i));
        TCITEMW item{};
        item.mask = TCIF_TEXT;
        item.pszText = s.data();
        SendMessageW(tabs, TCM_INSERTITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item));
    }
    const HWND list = add(tabs, WC_LISTVIEWW, {}, 31, {10, 40, 590, 150}, LVS_REPORT | WS_BORDER);
    for (int i = 0; i < 3; ++i) {
        std::wstring s = text(static_cast<UINT>(63 + i));
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.cx = 50;
        column.pszText = s.data();
        SendMessageW(list, LVM_INSERTCOLUMNW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&column));
    }
    std::wstring first = text(10), second = text(66);
    LVITEMW item{};
    item.mask = LVIF_TEXT;
    item.pszText = first.data();
    SendMessageW(list, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
    item.iSubItem = 1;
    item.pszText = second.data();
    SendMessageW(list, LVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&item));
    for (int i = 0; i < 3; ++i)
        SendMessageW(list, LVM_SETCOLUMNWIDTH, static_cast<WPARAM>(i), LVSCW_AUTOSIZE_USEHEADER);
    const HWND tree = add(tabs, WC_TREEVIEWW, {}, 32, {10, 160, 590, 260}, TVS_HASLINES | TVS_LINESATROOT | WS_BORDER);
    TVINSERTSTRUCTW node{};
    node.item.mask = TVIF_TEXT;
    node.item.pszText = second.data();
    node.hParent = reinterpret_cast<HTREEITEM>(SendMessageW(tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&node)));
    node.item.pszText = first.data();
    SendMessageW(tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&node));
    SendMessageW(tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(node.hParent));

    const HWND bar = add(window, TOOLBARCLASSNAMEW, {}, 33, {0, 0, 0, 0}, TBSTYLE_LIST | TBSTYLE_FLAT);
    SendMessageW(bar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    std::vector<std::wstring> names;
    for (UINT id = 67; id < 70; ++id)
        names.push_back(text(id));
    std::vector<TBBUTTON> buttons;
    for (std::size_t i = 0; i < names.size(); ++i) {
        TBBUTTON b{};
        b.iBitmap = I_IMAGENONE;
        b.idCommand = static_cast<int>(100 + i);
        b.fsState = TBSTATE_ENABLED;
        b.fsStyle = BTNS_BUTTON | BTNS_AUTOSIZE;
        b.iString = reinterpret_cast<INT_PTR>(names[i].c_str());
        buttons.push_back(b);
    }
    SendMessageW(bar, TB_ADDBUTTONSW, buttons.size(), reinterpret_cast<LPARAM>(buttons.data()));
    SendMessageW(bar, TB_AUTOSIZE, 0, 0);

    const HWND status = add(window, STATUSCLASSNAMEW, {}, 34, {0, 0, 0, 0}, 0);
    const std::wstring left = text(10), right = filled(text(12), 14);
    const int parts[] = {static_cast<int>(measure(left).cx) + 20, -1};
    SendMessageW(status, SB_SETPARTS, 2, reinterpret_cast<LPARAM>(parts));
    SendMessageW(status, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(left.c_str()));
    SendMessageW(status, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(right.c_str()));
    return {624, 370};
}

// Every text of a language, with controls as large as they need to be
void language(Column& c, UINT base)
{
    c.label(text(base));
    c.lines(text(base + 1), 300);
    c.button(text(base + 2), BS_AUTOCHECKBOX);
    c.button(text(base + 3), BS_AUTORADIOBUTTON);
    c.label(filled(text(base + 4), 14));
    c.paint(text(base), DT_SINGLELINE | DT_NOPREFIX);
    c.paint(text(base + 1), DT_WORDBREAK, 300);
    c.row({text(base + 5), text(base + 6), text(base + 7)}, 330);
}

SIZE fill(HWND window)
{
    Column c(window);
    if (way(L"measured")) {
        for (UINT id = 10; id < 12; ++id)
            c.label(text(id));
        c.button(text(20), BS_AUTOCHECKBOX);
        c.button(text(21), BS_AUTORADIOBUTTON);
        c.button(text(22));
        c.row({text(23), text(24), text(25), text(26)}, 330);
    } else if (way(L"wrapped")) {
        c.lines(text(13), 300);
        c.lines(text(14), 220);
        c.lines(text(15), 300);     // two lines from the start
    } else if (way(L"painted")) {
        c.paint(text(10), DT_SINGLELINE);
        c.paint(text(13), DT_WORDBREAK, 280);
        c.paint(text(15), 0u | DT_NOPREFIX);
        c.paint(text(11), 0);
        c.paint(text(13), DT_SINGLELINE | DT_END_ELLIPSIS, 200);        // three points stand for the rest
    } else if (way(L"formats")) {
        c.label(filled(text(12), 14));
        c.label(message(text(16), L"Office", L"second floor"));
        c.label(text(10) + L": " + text(11));       // put together from two
        std::wstring large = text(11);
        CharUpperW(large.data());
        c.label(large);
        for (const std::wstring& part : split(text(17), L'\t'))
            c.label(part);
        c.label(filled(text(18), 3) + L" " + filled(text(12), 1));
    } else if (way(L"lists")) {
        c.list(L"ComboBox", split(text(19), L'\n'), CBS_DROPDOWNLIST, CB_ADDSTRING);
        c.list(L"ListBox", split(text(19), L'\n'), WS_BORDER, LB_ADDSTRING);
        const auto kinds = split(text(27), L'|');       // for the dialog that opens a file
        c.label(kinds[0]);
        if (kinds.size() != 5 || kinds[1] != L"*.txt")
            ExitProcess(3);
    } else if (way(L"scroll")) {
        const HWND field = c.put(L"Edit", text(13) + L"\r\n" + text(14), {220, 50}, ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_BORDER);
        SendMessageW(field, EM_SETSEL, 0, 0);
        c.put(L"Edit", text(13), {120, 22}, ES_AUTOHSCROLL | WS_BORDER);
        const HWND panel = c.put(L"Growing", {}, {200, 60}, WS_HSCROLL | WS_VSCROLL | WS_BORDER);
        add(panel, L"Static", text(13), 90, {4, 4, 4 + measure(text(13)).cx, 24}, 0);
    } else if (way(L"languages")) {
        // Each library is there only as long as its name is read, so the next one often gets the same place.
        for (const wchar_t* name : {L"growing-german", L"growing-english", L"growing-german"}) {
            std::wstring file = name;
            if (sizeof(void*) == 4)
                file += L"32";
            const HMODULE m = LoadLibraryExW((file + L".dll").c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
            wchar_t s[100] = L"";
            if (!m || !LoadStringW(m, 1, s, 100) || !std::wstring(s).starts_with(std::wcsstr(name, L"german") ? L"Deutsch" : L"English"))
                ExitProcess(4);
            c.label(s);
            FreeLibrary(m);
        }
    } else if (way(L"system")) {
        // Texts of Windows stay as they are, also when its library is only opened as a file.
        const HMODULE m = LoadLibraryExW(L"user32.dll", nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_SEARCH_SYSTEM32), loaded = GetModuleHandleW(L"user32.dll");
        int found = 0;
        for (UINT id = 1; id < 2000; ++id) {
            const std::wstring s = text(id, m);
            found += !s.empty();
            if (s != text(id, loaded))
                ExitProcess(4);
        }
        if (!found)
            ExitProcess(5);
        c.label(text(10));
    } else if (way(L"names")) {     // what nobody translates
        const wchar_t* const same[] = {L"settings.ini", L"Software\\Printers", L"https://example.com/help", L"dddd, d MMMM yyyy", L"MainWindow", L"%s"};
        for (UINT i = 0; i < 6; ++i)
            if (text(30 + i) != same[i])
                ExitProcess(static_cast<UINT>(10) + i);
        c.label(text(10));
    } else if (way(L"ansi")) {
        char s[300] = "";
        LoadStringA(g_texts, 13, s, 300);
        RECT r{0, 0, 300, 0};
        const HDC dc = GetDC(nullptr);
        const HGDIOBJ before = SelectObject(dc, g_font);
        DrawTextA(dc, s, -1, &r, DT_CALCRECT | DT_WORDBREAK);
        SelectObject(dc, before);
        ReleaseDC(nullptr, dc);
        const HWND w = c.put(L"Static", {}, {300, r.bottom}, 0);
        SetWindowTextA(w, s);
    } else if (way(L"russian")) {
        language(c, 200);
    } else if (way(L"greek")) {
        language(c, 210);
    } else if (way(L"japanese")) {
        language(c, 220);
    } else if (way(L"arabic")) {
        language(c, 230);
    } else if (way(L"hindi")) {
        language(c, 240);
    } else if (way(L"thai")) {
        language(c, 250);
    } else if (way(L"common")) {
        return common(window);
    } else {
        ExitProcess(2);
    }
    return c.room();
}

LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT p;
        const HDC dc = BeginPaint(window, &p);
        const HGDIOBJ before = SelectObject(dc, g_font);
        SetBkMode(dc, TRANSPARENT);
        if (!GetParent(window))
            for (const Painted& t : g_painted) {
                RECT r = t.room;
                if (t.flags)
                    DrawTextW(dc, t.text.c_str(), -1, &r, t.flags);
                else
                    TextOutW(dc, r.left, r.top, t.text.c_str(), static_cast<int>(t.text.size()));
            }
        SelectObject(dc, before);
        EndPaint(window, &p);
        return 0;
    }
    case WM_CREATE:
        if (reinterpret_cast<CREATESTRUCTW*>(l)->style & WS_HSCROLL)
            for (const int bar : {SB_HORZ, SB_VERT}) {
                SCROLLINFO info{sizeof info, SIF_RANGE | SIF_PAGE, 0, 900, 100, 0, 0};
                SetScrollInfo(window, bar, &info, FALSE);
            }
        return 0;
    case WM_CTLCOLORSTATIC:
        SetBkMode(reinterpret_cast<HDC>(w), TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    case WM_CLOSE:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, w, l);
}

INT_PTR CALLBACK dialog(HWND window, UINT msg, WPARAM, LPARAM)
{
    if (msg == WM_INITDIALOG) {
        if (GetDlgItem(window, 112))
            for (const std::wstring& s : split(text(19), L'\n'))
                SendDlgItemMessageW(window, 112, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
        return TRUE;
    }
    if (msg == WM_CLOSE)
        PostQuitMessage(0);
    return FALSE;
}

HWND open()
{
    const wchar_t* const name = MAKEINTRESOURCEW(100);
    if (way(L"room") || way(L"library"))
        return CreateDialogParamW(g_texts, name, nullptr, dialog, 0);
    if (way(L"old"))
        return CreateDialogParamA(g_texts, MAKEINTRESOURCEA(101), nullptr, dialog, 0);
    if (way(L"memory")) {       // a copy that the program makes itself, with another title
        const HRSRC found = FindResourceW(g_texts, name, reinterpret_cast<LPCWSTR>(RT_DIALOG));
        const auto* data = static_cast<const BYTE*>(LockResource(LoadResource(g_texts, found)));
        static std::vector<BYTE> copy;
        copy.assign(data, data + SizeofResource(g_texts, found));
        return CreateDialogIndirectParamW(g_texts, reinterpret_cast<const DLGTEMPLATE*>(copy.data()), nullptr, dialog, 0);
    }
    if (way(L"sheet")) {
        PROPSHEETPAGEW pages[3] = {};
        std::wstring titles[3];
        for (int i = 0; i < 3; ++i) {
            titles[i] = text(static_cast<UINT>(60 + i));
            pages[i].dwSize = sizeof pages[i];
            pages[i].dwFlags = i ? PSP_USETITLE : PSP_DEFAULT;      // the first one is named by its dialog
            pages[i].hInstance = g_texts;
            pages[i].pszTemplate = MAKEINTRESOURCEW(102 + i);
            pages[i].pszTitle = titles[i].c_str();
            pages[i].pfnDlgProc = dialog;
        }
        const std::wstring title = text(2);
        PROPSHEETHEADERW header{};
        header.dwSize = sizeof header;
        header.dwFlags = PSH_PROPSHEETPAGE | PSH_MODELESS;
        header.hInstance = g_texts;
        header.pszCaption = title.c_str();
        header.nPages = 3;
        header.ppsp = pages;
        return reinterpret_cast<HWND>(PropertySheetW(&header));
    }
    const std::wstring title = text(2);
    const HWND window = CreateWindowExW(g_mirrored ? WS_EX_LAYOUTRTL : 0, L"Growing", title.c_str(), WS_OVERLAPPEDWINDOW & ~static_cast<DWORD>(WS_MAXIMIZEBOX),
        60, 60, 300, 200, nullptr, nullptr, g_instance, nullptr);
    const SIZE size = fill(window);
    RECT r{0, 0, size.cx, size.cy};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    SetWindowPos(window, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    for (const int bar : {33, 34})
        SendDlgItemMessageW(window, bar, WM_SIZE, 0, 0);
    return window;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int)
{
    g_instance = instance;
    g_texts = instance;
    g_way = command;
    g_mirrored = way(L"arabic");
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
    g_font = CreateFontIndirectW(&metrics.lfMessageFont);
    INITCOMMONCONTROLSEX controls{sizeof controls, ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    if (way(L"library")) {
        g_texts = LoadLibraryW(sizeof(void*) == 4 ? L"growing-german32.dll" : L"growing-german.dll");
        if (!g_texts)
            return 5;
    }
    WNDCLASSW cls{};
    cls.lpfnWndProc = procedure;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    cls.lpszClassName = L"Growing";
    RegisterClassW(&cls);
    const HWND window = open();
    if (!window)
        return 6;
    ShowWindow(window, SW_SHOW);
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) {
        if (IsDialogMessageW(window, &m))
            continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
