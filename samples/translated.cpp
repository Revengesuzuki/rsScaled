// A small program that takes all of its texts from its resources, as one does that is meant to be translated.
// With PLANTED some of them have no room to grow, see translated.rc.
#include <windows.h>

#include <cwchar>

namespace {

INT_PTR CALLBACK old(HWND window, UINT message, WPARAM w, LPARAM)
{
    if (message == WM_INITDIALOG) {
        wchar_t text[200] = L"";
        LoadStringW(GetModuleHandleW(nullptr), 2, text, 200);
        SetDlgItemTextW(window, 202, text);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(w) == IDCANCEL)
        DestroyWindow(window);
    return FALSE;
}

INT_PTR CALLBACK backup(HWND window, UINT message, WPARAM w, LPARAM)
{
    switch (message) {
    case WM_INITDIALOG: {
        // The two ways to a string: a copy, and a pointer to the resource itself
        wchar_t format[200] = L"", text[300] = L"";
        const wchar_t* name = nullptr;
        const int length = LoadStringW(GetModuleHandleW(nullptr), 1, reinterpret_cast<wchar_t*>(&name), 0);
        std::wcsncpy(format, name, static_cast<std::size_t>(length < 199 ? length : 199));
        std::swprintf(text, 300, format, 14);
        SetDlgItemTextW(window, 105, text);
        LoadStringW(GetModuleHandleW(nullptr), 3, text, 300);       // the name of a file, which nobody translates
        if (std::wcscmp(text, L"config.ini"))
            ExitProcess(3);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(w) == 107)
            ShowWindow(CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), window, old, 0), SW_SHOW);
        return TRUE;
    case WM_CLOSE:
        PostQuitMessage(0);
        return TRUE;
    }
    return FALSE;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    ShowWindow(CreateDialogParamW(instance, MAKEINTRESOURCEW(100), nullptr, backup, 0), SW_SHOW);
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
