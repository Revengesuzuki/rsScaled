// A small window that follows the scale of its display while it runs. With PLANTED it forgets some of that, each marked "bug".
// Started at any scale, both are the same and nothing is wrong. With SYSTEM it takes the scale only when it starts.
#include <windows.h>

#include <map>

namespace {

#ifdef PLANTED
constexpr bool planted = true;
#else
constexpr bool planted = false;
#endif

enum Id { heading = 10, note, keepFiles, folder, folderName, save, more, options };

HINSTANCE g_instance;
std::map<HWND, HFONT> g_fonts;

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

constexpr Control mainControls[] = {
    {heading, L"Static", L"Your files are copied every night", 12, 12, 250, 18, 0},
    {note, L"Static", L"Last copy: yesterday at 22:10", 12, 36, 250, 18, 0},
    {keepFiles, L"Button", L"Keep files that were deleted", 12, 62, 250, 20, BS_AUTOCHECKBOX},
    {folder, L"Static", L"Folder:", 12, 94, 60, 18, 0},
    {folderName, L"Edit", L"D:\\Copies", 80, 92, 180, 22, WS_BORDER},
    {save, L"Button", L"Save changes", 62, 130, 100, 26, 0},
    {more, L"Button", L"More", 172, 130, 90, 26, 0},
    {options, L"Button", L"Options", 172, 164, 90, 26, 0},
};
constexpr Control moreControls[] = {
    {heading, L"Static", L"Copies are removed after one year", 12, 12, 230, 18, 0},
    {save, L"Button", L"Remove old copies", 100, 44, 130, 26, 0},
};

template <class F> void eachControl(HWND window, F f)
{
    if (GetWindowLongPtrW(window, GWLP_USERDATA))
        for (const Control& c : moreControls)
            f(c);
    else
        for (const Control& c : mainControls)
            f(c);
}

void arrange(HWND window, UINT dpi, UINT before)
{
    const HFONT font = fontFor(dpi), old = g_fonts[window];
    bool used = false;      // the old font
    eachControl(window, [&](const Control& c) {
        HWND control = GetDlgItem(window, c.id);
        if (!control)
            control = CreateWindowExW(0, c.cls, c.text, WS_CHILD | WS_VISIBLE | c.style, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(c.id)), g_instance, nullptr);
        UINT size = dpi;
        if (planted && before && c.id == save)
            size = before;          // bug: the button gets a larger font, and stays as small as it was
        SetWindowPos(control, nullptr, scaled(c.x, dpi), scaled(c.y, dpi), scaled(c.width, size), scaled(c.height, size), SWP_NOZORDER);
        if (planted && before && c.id == note) {
            used = true;            // bug: this label keeps its font
            return;
        }
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    });
    g_fonts[window] = font;
    if (old && !used)
        DeleteObject(old);
    InvalidateRect(window, nullptr, TRUE);
}

void openMore(HWND owner)
{
    // bug: the scale of the system is the one from the start of the program, whatever the display has now
    const UINT dpi = planted ? GetDpiForSystem() : GetDpiForWindow(owner);
    RECT r{0, 0, scaled(254, dpi), scaled(84, dpi)};
    AdjustWindowRectExForDpi(&r, WS_POPUPWINDOW | WS_CAPTION, FALSE, 0, dpi);
    const HWND window = CreateWindowExW(0, L"ChangingSample", L"Old copies", WS_POPUPWINDOW | WS_CAPTION, 420, 120, r.right - r.left, r.bottom - r.top,
        owner, nullptr, g_instance, reinterpret_cast<void*>(1));
    arrange(window, dpi, 0);
    ShowWindow(window, SW_SHOW);
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    switch (message) {
    case WM_NCCREATE:
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(l)->lpCreateParams));
        break;
    case WM_DPICHANGED: {
        const RECT& r = *reinterpret_cast<const RECT*>(l);
        const UINT before = LOWORD(w) == 96 ? 144 : 96;     // near enough for the size that is wrong on purpose
        SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        arrange(window, LOWORD(w), before);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == more)
            openMore(window);
        if (LOWORD(w) == options) {     // Windows lays this one out itself, also after a change
            const auto none = [](HWND, UINT message, WPARAM, LPARAM) -> INT_PTR { return message == WM_INITDIALOG; };
            ShowWindow(CreateDialogParamW(g_instance, MAKEINTRESOURCEW(100), window, none, 0), SW_SHOW);
        }
        break;
    case WM_CTLCOLORSTATIC:
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    case WM_DESTROY:
        if (!GetWindow(window, GW_OWNER))
            PostQuitMessage(0);
        break;
    }
    return DefWindowProcW(window, message, w, l);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    g_instance = instance;
    WNDCLASSW c{};
    c.lpfnWndProc = windowProc;
    c.hInstance = instance;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    c.lpszClassName = L"ChangingSample";
    RegisterClassW(&c);
    const UINT dpi = GetDpiForSystem();
    RECT r{0, 0, scaled(276, dpi), scaled(202, dpi)};
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    const HWND window = CreateWindowExW(0, L"ChangingSample", L"Backup", WS_OVERLAPPEDWINDOW, 60, 60, r.right - r.left, r.bottom - r.top, nullptr, nullptr, instance, nullptr);
    arrange(window, dpi, 0);
    ShowWindow(window, SW_SHOW);
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
