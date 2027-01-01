// A small settings window. With PLANTED it has the usual mistakes, each marked "bug".
// Without it the same window is laid out correctly, and nothing may be reported.
#include <windows.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>

#include <initializer_list>
#include <string>
#include <string_view>

namespace {

#ifdef PLANTED
constexpr bool planted = true;
#else
constexpr bool planted = false;
#endif

enum Id { idDownload = 10, idStatus, idRegion, idRegionValue, idApply, idCancel, idPath, idOldCut, idList, idWide, idExport, idPanel, idReset, idKeep, idName, idNameValue, idInk, idCopies, idCopiesValue, idMargin, idTurned, idPaper, idPaperValue, idSearch, idFound, idUndo, idIcon, idPages, idLink, idAdvice, idFolder, idFolderValue, idMark, idSent, idPlaced = 100 };

UINT g_dpi = 96;
HFONT g_font;
HINSTANCE g_instance;

int scaled(int pixels) { return MulDiv(pixels, static_cast<int>(g_dpi), 96); }

HWND child(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int id, int x, int y, int w, int h, DWORD exStyle = 0)
{
    const HWND c = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance, nullptr);
    SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    return c;
}

void fill(HWND w)
{
    const auto s = scaled;
    // Later controls are below earlier ones, as in every window.
    child(w, L"STATIC", L"Name:", 0, idName, s(16), s(16), s(80), s(20));
    child(w, L"EDIT", L"Office printer", WS_BORDER | WS_TABSTOP, idNameValue, s(110), s(14), s(200), s(24));

    // bug: the button keeps its size in pixels while its text grows
    child(w, L"BUTTON", L"Download && restart", WS_TABSTOP, idDownload, s(330), s(12), planted ? 140 : s(140), s(28));

    // bug: the row is as high as one line at 100%
    child(w, L"STATIC", L"Last check: today at 14:32", 0, idStatus, s(16), s(52), s(290), planted ? 16 : s(20));

    // bug: the field stays where it was at 100% and covers the longer label
    child(w, L"EDIT", L"Northern Europe", WS_BORDER | WS_TABSTOP, idRegionValue, planted ? 110 : s(110), s(80), s(200), s(24));
    child(w, L"STATIC", L"Printing region", WS_CLIPSIBLINGS, idRegion, s(16), s(84), s(90), s(20));

    child(w, L"BUTTON", L"Keep a copy of the old settings", BS_AUTOCHECKBOX | WS_TABSTOP, idKeep, s(16), s(114), s(260), s(22));

    // bug: the second button does not move away from the first
    child(w, L"BUTTON", L"Cancel", WS_TABSTOP | WS_CLIPSIBLINGS, idCancel, planted ? 114 : s(114), s(350), s(90), s(28));
    child(w, L"BUTTON", L"Apply", WS_TABSTOP | WS_CLIPSIBLINGS, idApply, s(16), s(350), s(90), s(28));

    // Correct in both: the program asks for "..." itself.
    child(w, L"STATIC", L"C:\\Users\\Public\\Documents\\Printers\\Archive\\2026\\settings for the office printer.ini", SS_PATHELLIPSIS, idPath,
        s(16), s(144), s(294), s(20));

    // bug, but already there at 100%
    if (planted)
        child(w, L"STATIC", L"This line is cut at every scale", SS_LEFTNOWORDWRAP, idOldCut, s(16), s(172), s(110), s(20));

    // bug: three pixels of the text are missing at 100%, which few would notice, and at a higher scale a third of it
    if (planted) {
        const HDC paper = GetDC(w);
        SelectObject(paper, g_font);
        SIZE text{};
        GetTextExtentPoint32W(paper, L"Sent at 14:20", 13, &text);
        ReleaseDC(w, paper);
        child(w, L"STATIC", L"Sent at 14:20", SS_LEFTNOWORDWRAP, idSent, s(16), s(322), MulDiv(text.cx, 96, g_dpi) - 3, s(20));
    }

    // Correct in both: an icon has a caption for screen readers, which nobody ever sees.
    const HWND icon = child(w, L"STATIC", L"About the printer", SS_ICON, idIcon, s(420), s(14), 0, 0);
    SendMessageW(icon, STM_SETICON, reinterpret_cast<WPARAM>(LoadIconW(nullptr, IDI_INFORMATION)), 0);

    // Correct in both: a list may show less than it holds.
    const HWND list = child(w, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOINTEGRALHEIGHT, idList, s(330), s(52), s(140), s(90));
    for (const wchar_t* item : {L"A4, both sides, black and white", L"A4, one side", L"A3", L"Letter", L"Legal", L"Envelope", L"Label"})
        SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item));

    // bug: the container keeps its height and the button in it does not fit any more
    const HWND panel = child(w, L"SamplePanel", L"", WS_CLIPCHILDREN, idPanel, s(16), s(200), s(454), planted ? 60 : s(60));
    child(panel, L"BUTTON", L"Reset everything", WS_TABSTOP, idReset, s(10), planted ? s(36) : s(16), s(140), s(24));
    // bug: its place is scaled twice, so nothing of this label is left in the container and Windows does not even paint it
    const HWND note = child(panel, L"SamplePanel", L"", 0, 0, s(170), s(4), s(200), s(47));
    child(note, L"STATIC", L"There is no way back", 0, idUndo, s(8), planted ? s(s(32)) : s(14), s(180), planted ? s(15) : s(20));

    // bug: this control draws its text itself and keeps its width
    child(w, L"SampleInk", L"Ink left: 40 percent", 0, idInk, s(330), s(150), planted ? 134 : s(140), s(20));

    // bug: this control has a fixed width as well. It draws into a bitmap now and then, without waiting for WM_PAINT.
    child(w, L"SamplePages", L"", 0, idPages, s(330), s(174), planted ? 112 : s(120), s(20));

    // Correct in both: there is nothing to cut off from a blank. Status bars draw one into their empty parts.
    child(w, L"SampleMargin", L" ", 0, 0, s(456), s(174), 14, 18);

    // Correct in both: the text ends where the control ends, and only the margin that the call asks for is beyond it.
    const HDC paper = GetDC(w);
    SelectObject(paper, g_font);
    SIZE text{};
    GetTextExtentPoint32W(paper, L"Tray 2 is empty", 15, &text);
    ReleaseDC(w, paper);
    child(w, L"SampleMargin", L"Tray 2 is empty", 0, idMargin, s(130), s(318), s(3) + text.cx, s(20));

    // bug: the field moves over the lower part of the "p", because it does not move away from the longer text.
    // Correct in the other one: it lies beside the "p", where no letter reaches below the line.
    TEXTMETRICW line{};
    const HDC dc = GetDC(w);
    SelectObject(dc, g_font);
    GetTextMetricsW(dc, &line);
    ReleaseDC(w, dc);
    child(w, L"EDIT", L"2", WS_BORDER | WS_TABSTOP, idCopiesValue, planted ? 40 : s(60), s(272) + 2 * line.tmHeight - line.tmDescent + 1, s(60), s(24));
    child(w, L"STATIC", L"How many more\ncopies at the end", WS_CLIPSIBLINGS, idCopies, s(16), s(272), s(200), 2 * line.tmHeight);

    // bug: this control has a fixed width too. Its second part moves to the next line, and the control has only one.
    child(w, L"SampleLink", L"", 0, idLink, s(140), s(172), planted ? 170 : s(180), line.tmHeight);

    // bug: the field covers the end of the label. In a window with this style the topmost control is painted last.
    // Correct in both: the empty control below them hides nothing.
    const HWND turned = child(w, L"SamplePanel", L"", 0, idTurned, s(230), s(268), s(240), s(40), WS_EX_COMPOSITED);
    child(turned, L"EDIT", L"A4", WS_BORDER | WS_TABSTOP, idPaperValue, planted ? 78 : s(78), s(8), s(140), s(24));
    child(turned, L"STATIC", L"Paper size", 0, idPaper, s(8), s(12), s(66), s(20));
    child(turned, L"STATIC", L"", 0, 0, 0, 0, s(240), s(40));

    // Correct in both: the first text is too long, but another one takes its place before anybody has read it.
    // The control is longer than its container, so Windows never has the end of it painted.
    child(w, L"SampleSearch", L"", 0, idSearch, s(400), s(318), s(100), s(20));
    child(w, L"STATIC", L"", SS_LEFTNOWORDWRAP, idFound, s(230), s(318), s(100), s(20));

    // bug: rounding takes one pixel of the height. No letter reaches it, but Windows leaves out the whole second line.
    child(w, L"SampleLines", L"Use dark ink\nin the other one", 0, idAdvice, s(16), s(386), s(140), 2 * line.tmHeight - (planted && g_dpi > 96));

    // bug: the field moves over the end of the first line. This text has no space, so it is broken inside the word.
    // Correct in the other one: the field is beside the control, next to its last lines.
    child(w, L"EDIT", L"3", WS_BORDER | WS_TABSTOP, idFolderValue, planted ? 270 : s(270), s(386) + (planted ? 0 : line.tmHeight), s(60), (planted ? 1 : 2) * line.tmHeight);
    child(w, L"SampleLines", L"Office/Printers/Second/Floor", WS_CLIPSIBLINGS, idFolder, s(170), s(386), s(96), 3 * line.tmHeight);

    // bug: this control draws with GDI+ and keeps its height.
    // Correct in the other one: its space ends just below the letters. The line is higher, but nothing is lost.
    child(w, L"SampleMark", L"Toner is new", 0, idMark, s(350), s(386), s(120), planted ? 14 : line.tmAscent + 1);

    child(w, L"BUTTON", L"More settings", WS_TABSTOP, idWide, s(330), s(350), s(140), s(28));
    child(w, L"BUTTON", L"Export", WS_TABSTOP, idExport, s(214), s(350), s(100), s(28));
}

LRESULT CALLBACK inkProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_PAINT)
        return DefWindowProcW(w, message, wParam, lParam);
    PAINTSTRUCT p;
    const HDC dc = BeginPaint(w, &p);
    wchar_t text[64];
    const int n = GetWindowTextW(w, text, 64);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    TextOutW(dc, 0, scaled(2), text, n);
    EndPaint(w, &p);
    return 0;
}

LRESULT CALLBACK marginProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_PAINT)
        return DefWindowProcW(w, message, wParam, lParam);
    PAINTSTRUCT p;
    const HDC dc = BeginPaint(w, &p);
    wchar_t text[64];
    const int n = GetWindowTextW(w, text, 64);
    RECT r;
    GetClientRect(w, &r);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    DRAWTEXTPARAMS margins{sizeof margins, 0, scaled(3), scaled(4), 0};     // as Windows Forms does it
    DrawTextExW(dc, text, n, &r, DT_SINGLELINE | DT_NOPREFIX, &margins);
    EndPaint(w, &p);
    return 0;
}

// Draws several lines like the labels and buttons of Windows Forms.
LRESULT CALLBACK linesProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_PAINT)
        return DefWindowProcW(w, message, wParam, lParam);
    PAINTSTRUCT p;
    const HDC dc = BeginPaint(w, &p);
    wchar_t text[64];
    const int n = GetWindowTextW(w, text, 64);
    RECT r;
    GetClientRect(w, &r);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text, n, &r, DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
    EndPaint(w, &p);
    return 0;
}

// Stands for a program that breaks when somebody looks at it closely.
bool watched() { return GetModuleHandleW(L"rsscaled-probe.dll") || GetModuleHandleW(L"rsscaled-probe32.dll"); }

bool g_crossed = false;     // the argument "cross"
bool g_quits = false;

// Draws like a control of Windows Forms after an exception: a red cross in a red frame, and nothing says why.
void drawCross(HDC dc, const RECT& r)
{
    const HGDIOBJ pen = SelectObject(dc, CreatePen(PS_SOLID, 2, RGB(255, 0, 0)));
    SelectObject(dc, GetStockObject(WHITE_BRUSH));
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    MoveToEx(dc, r.left, r.top, nullptr);
    LineTo(dc, r.right, r.bottom);
    MoveToEx(dc, r.left, r.bottom, nullptr);
    LineTo(dc, r.right, r.top);
    DeleteObject(SelectObject(dc, pen));
}

LRESULT CALLBACK markProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_PAINT)
        return DefWindowProcW(w, message, wParam, lParam);
    PAINTSTRUCT p;
    const HDC dc = BeginPaint(w, &p);
    wchar_t text[64];
    const int n = GetWindowTextW(w, text, 64);
    RECT r;
    GetClientRect(w, &r);
    if (g_crossed)
        drawCross(dc, r);
    else {
        Gdiplus::Graphics graphics(dc);
        const Gdiplus::Font font(dc, g_font);
        const Gdiplus::SolidBrush black(Gdiplus::Color(0, 0, 0));
        const Gdiplus::RectF room(0, 0, static_cast<float>(r.right), static_cast<float>(r.bottom));
        graphics.DrawString(text, n, &font, room, Gdiplus::StringFormat::GenericDefault(), &black);
    }
    EndPaint(w, &p);
    return 0;
}

// The ways to place one line in a control that is much larger than its text
enum Way { drawRight, drawMiddle, drawBottom, outRight, outBaseline, outBottom, outGoOn, plusRight, plusMiddle, plusPoint, chinese, pixelFont, ways };

// Each writes its caption in one of these ways. The number of the control says which one.
LRESULT CALLBACK placedProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_PAINT)
        return DefWindowProcW(w, message, wParam, lParam);
    PAINTSTRUCT p;
    const HDC dc = BeginPaint(w, &p);
    wchar_t text[64];
    const int n = GetWindowTextW(w, text, 64);
    RECT r;
    GetClientRect(w, &r);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    const auto out = [&](UINT align, int x, int y) {
        SetTextAlign(dc, align);
        TextOutW(dc, x, y, text, n);
    };
    const auto plus = [&](Gdiplus::StringAlignment across, Gdiplus::StringAlignment down, Gdiplus::RectF room) {
        Gdiplus::Graphics graphics(dc);
        const Gdiplus::Font font(dc, g_font);
        const Gdiplus::SolidBrush black(Gdiplus::Color(0, 0, 0));
        Gdiplus::StringFormat format;
        format.SetAlignment(across);
        format.SetLineAlignment(down);
        graphics.DrawString(text, n, &font, room, &format, &black);
    };
    const Gdiplus::RectF all(0, 0, static_cast<float>(r.right), static_cast<float>(r.bottom));
    switch (GetDlgCtrlID(w) - idPlaced) {
    case drawRight: DrawTextW(dc, text, n, &r, DT_SINGLELINE | DT_RIGHT); break;
    case drawMiddle: DrawTextW(dc, text, n, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER); break;
    case drawBottom: DrawTextW(dc, text, n, &r, DT_SINGLELINE | DT_BOTTOM); break;
    case outRight: out(TA_RIGHT, r.right, 0); break;
    case outBaseline: out(TA_CENTER | TA_BASELINE, r.right / 2, scaled(34)); break;
    case outBottom: out(TA_BOTTOM, 0, r.bottom); break;
    case outGoOn:
        MoveToEx(dc, scaled(180), 0, nullptr);
        out(TA_UPDATECP, 0, 0);
        break;
    // Chinese letters come from another font, and a font made of pixels has no outlines that Windows could tell about.
    case chinese: out(TA_LEFT, 0, 0); break;
    case pixelFont: {
        const HFONT font = CreateFontW(-scaled(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, 0, L"MS Sans Serif");
        SelectObject(dc, font);
        out(TA_LEFT, 0, 0);
        SelectObject(dc, g_font);
        DeleteObject(font);
        break;
    }
    case plusRight: plus(Gdiplus::StringAlignmentFar, Gdiplus::StringAlignmentNear, all); break;
    case plusMiddle: plus(Gdiplus::StringAlignmentCenter, Gdiplus::StringAlignmentCenter, all); break;
    default: plus(Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentNear, {static_cast<float>(scaled(180)), 0, 0, 0});
    }
    EndPaint(w, &p);
    return 0;
}

// Draws like a link control: a part that does not fit goes to the next line.
LRESULT CALLBACK linkProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_PAINT)
        return DefWindowProcW(w, message, wParam, lParam);
    PAINTSTRUCT p;
    const HDC dc = BeginPaint(w, &p);
    RECT r;
    GetClientRect(w, &r);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    int x = 0, y = 0;
    for (const wchar_t* part : {L"Ink is sold at ", L"the help desk"}) {
        RECT size{};
        DrawTextW(dc, part, -1, &size, DT_SINGLELINE | DT_CALCRECT);
        if (x && x + size.right > r.right) {
            x = 0;
            y += size.bottom;
        }
        OffsetRect(&size, x, y);
        DrawTextW(dc, part, -1, &size, DT_SINGLELINE);
        x = size.right;
    }
    EndPaint(w, &p);
    return 0;
}

// Draws like a media player: a timer paints a picture of the window and copies it there.
LRESULT CALLBACK pagesProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_CREATE)
        SetTimer(w, 1, 100, nullptr);
    if (message != WM_TIMER)
        return DefWindowProcW(w, message, wParam, lParam);
    RECT r;
    GetClientRect(w, &r);
    const HDC dc = GetDC(w), memory = CreateCompatibleDC(dc);
    const HBITMAP picture = CreateCompatibleBitmap(dc, r.right + 40, r.bottom + 40);
    const HGDIOBJ before = SelectObject(memory, picture);
    RECT there = r;
    OffsetRect(&there, 20, 20);
    FillRect(memory, &there, GetSysColorBrush(COLOR_BTNFACE));
    SelectObject(memory, g_font);
    SetBkMode(memory, TRANSPARENT);
    DrawTextW(memory, L"14 pages are left", -1, &there, DT_SINGLELINE | DT_VCENTER);
    BitBlt(dc, 0, 0, r.right, r.bottom, memory, 20, 20, SRCCOPY);
    SelectObject(memory, before);
    DeleteObject(picture);
    DeleteDC(memory);
    ReleaseDC(w, dc);
    return 0;
}

// Looks for printers whenever it has to be painted, and writes the result over its first text and into the label beside it.
LRESULT CALLBACK searchProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    static bool found = false;
    const auto show = [&](const wchar_t* text) { SetDlgItemTextW(GetParent(w), idFound, text); };
    if (message == WM_TIMER) {
        KillTimer(w, 1);
        found = true;
        show(L"2 are new");
        InvalidateRect(w, nullptr, TRUE);
        return 0;
    }
    if (message != WM_PAINT)
        return DefWindowProcW(w, message, wParam, lParam);
    PAINTSTRUCT p;
    const HDC dc = BeginPaint(w, &p);
    RECT r;
    GetClientRect(w, &r);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    if (!found)
        r.right = scaled(200);
    DrawTextW(dc, found ? L"3 printers" : L"Looking for printers everywhere", -1, &r, DT_SINGLELINE | DT_VCENTER);
    EndPaint(w, &p);
    if (!found) {
        show(L"Looking for new printers everywhere");
        SetTimer(w, 1, 150, nullptr);
    }
    found = false;
    return 0;
}

INT_PTR CALLBACK exportDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM)
{
    if (message == WM_COMMAND && LOWORD(wParam) == IDCANCEL)
        DestroyWindow(dialog);
    return message == WM_INITDIALOG;
}

void openWide(HWND owner)
{
    // bug: 150% of 740 is more than a 1080 pixel screen has
    const int w = scaled(planted ? 1000 : 900), h = scaled(planted ? 740 : 560);
    const HMENU menu = CreateMenu();
    AppendMenuW(menu, MF_STRING, 1010, L"&Printer");
    AppendMenuW(menu, MF_STRING, 1011, L"&Help");
    const HWND window = CreateWindowExW(0, L"SampleWindow", L"More settings", WS_OVERLAPPEDWINDOW, 0, 0, w, h, owner, menu, g_instance, nullptr);
    child(window, L"STATIC", L"Nothing to set here yet.", 0, 0, scaled(16), scaled(56), scaled(300), scaled(20));
    // bug: the field is as high as its text at 100%
    child(window, L"EDIT", L"Second floor", WS_BORDER | WS_TABSTOP, 0, scaled(16), scaled(86), scaled(200), planted ? 18 : scaled(22));
    // bug: the button stays where it was at 100% and covers the lower part of the text that its own container writes
    const HWND group = child(window, L"SampleInk", L"Happy with the paper?", 0, 0, scaled(16), scaled(126), scaled(300), scaled(60));
    child(group, L"BUTTON", L"Yes", WS_TABSTOP, 0, scaled(8), planted ? 20 : scaled(20), scaled(80), scaled(26));
    // bug: at a higher scale a panel lies on the text. Correct in the other one: it lies on the empty part of the same control.
    constexpr RECT right{225, 0, 270, 40}, middle{135, 10, 180, 40}, start{0, 22, 40, 40}, first{0, 0, 20, 40}, goOn{180, 0, 220, 40};
    constexpr RECT leftHalf{0, 0, 100, 40}, above{0, 0, 270, 10}, upperHalf{0, 0, 270, 20};
    constexpr RECT covered[ways][2] = {{leftHalf, right}, {above, middle}, {upperHalf, start}, {leftHalf, right}, {upperHalf, middle}, {upperHalf, start},
        {leftHalf, goOn}, {leftHalf, right}, {above, middle}, {leftHalf, goOn}, {right, first}, {right, first}};
    for (int i = 0; i < ways; ++i) {
        const int x = 16 + i % 3 * 284, y = 210 + i / 3 * 50;
        const RECT& c = covered[i][planted && g_dpi > 96];
        const std::wstring text = i == chinese ? L"\u7EB8\u76D2\u5DF2\u6EE1" : L"Tray " + std::to_wstring(i + 1) + L" is full";
        child(window, L"SamplePanel", L"", WS_CLIPSIBLINGS, 0, scaled(x + c.left), scaled(y + c.top), scaled(c.right - c.left), scaled(c.bottom - c.top));
        child(window, L"SamplePlaced", text.c_str(), WS_CLIPSIBLINGS, idPlaced + i, scaled(x), scaled(y), scaled(270), scaled(40));
    }
    // Correct in both: only the first line has a letter that reaches below the line, and the control ends above that of the last.
    TEXTMETRICW line{};
    const HDC dc = GetDC(window);
    SelectObject(dc, g_font);
    GetTextMetricsW(dc, &line);
    ReleaseDC(window, dc);
    child(window, L"STATIC", L"Paper is low\nin the other one", 0, 0, scaled(16), scaled(414), scaled(300), 2 * line.tmHeight - line.tmDescent + 1);
#ifndef OLD_LOOK
    // bug: there is room for the text, but not for a box that grows too
    {
        const HDC paper = GetDC(window);
        SelectObject(paper, g_font);
        SIZE text{};
        GetTextExtentPoint32W(paper, L"Save paper", 10, &text);
        ReleaseDC(window, paper);
        child(window, L"BUTTON", L"Save paper", BS_AUTOCHECKBOX | WS_TABSTOP, 0, scaled(330), scaled(412), text.cx + (planted ? 20 : scaled(24)), scaled(22));
    }
#endif
    // Correct in both: the font that Windows Forms has by itself. It has 8 points, and there is room for exactly that.
    {
        // Windows gives it the size for the display only when it asks from a thread that is system aware, as those programs are.
        const auto own = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
        const HFONT gui = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        SetThreadDpiAwarenessContext(own);
        LOGFONTW f{};
        GetObjectW(gui, sizeof f, &f);
        f.lfHeight = -MulDiv(8, static_cast<int>(g_dpi), 72);
        const HFONT eight = CreateFontIndirectW(&f);
        constexpr wchar_t text[] = L"Envelopes go into the upper tray with the flap to the left";
        const HDC paper = GetDC(window);
        const HGDIOBJ before = SelectObject(paper, eight);
        SIZE size{};
        GetTextExtentPoint32W(paper, text, static_cast<int>(std::size(text)) - 1, &size);
        SelectObject(paper, before);
        ReleaseDC(window, paper);
        DeleteObject(eight);
        const HWND label = child(window, L"STATIC", text, SS_LEFTNOWORDWRAP, 0, scaled(16), scaled(450), size.cx + scaled(2), scaled(20));
        SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(gui), FALSE);
    }
    // Correct in both: these two take their font from Windows.
    const HWND tools = CreateWindowExW(0, TOOLBARCLASSNAMEW, nullptr, WS_CHILD | WS_VISIBLE | TBSTYLE_LIST | TBSTYLE_FLAT, 0, 0, 0, 0, window, nullptr, g_instance, nullptr);
    SendMessageW(tools, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    TBBUTTON buttons[2]{};
    for (int i = 0; i < 2; ++i) {
        buttons[i].iBitmap = I_IMAGENONE;
        buttons[i].idCommand = 1000 + i;
        buttons[i].fsState = TBSTATE_ENABLED;
        buttons[i].fsStyle = BTNS_BUTTON | BTNS_AUTOSIZE | BTNS_SHOWTEXT;
        buttons[i].iString = reinterpret_cast<INT_PTR>(i ? L"Find a printer" : L"Refresh");
    }
    SendMessageW(tools, TB_ADDBUTTONSW, 2, reinterpret_cast<LPARAM>(buttons));
    SendMessageW(tools, TB_AUTOSIZE, 0, 0);
    CreateWindowExW(0, STATUSCLASSNAMEW, L"No printer found", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, window, nullptr, g_instance, nullptr);
    ShowWindow(window, SW_SHOW);
}

LRESULT CALLBACK windowProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_TIMER && KillTimer(w, wParam)) {
        if (wParam == 1)
            MessageBoxW(w, L"The printer list is damaged.", L"Printer error", MB_OK);
        else
            SetWindowTextW(w, L"Printer settings");
    }
    if (message == WM_COMMAND && LOWORD(wParam) == idWide)
        openWide(w);
    if (message == WM_COMMAND && LOWORD(wParam) == idExport)
        ShowWindow(CreateDialogParamW(g_instance, MAKEINTRESOURCEW(100), w, exportDialog, 0), SW_SHOW);
    if (message == WM_COMMAND && LOWORD(wParam) == idApply && g_quits)
        PostQuitMessage(3);
    if (message == WM_DESTROY && !GetWindow(w, GW_OWNER))
        PostQuitMessage(0);
    return DefWindowProcW(w, message, wParam, lParam);
}

} // namespace

// Arguments, one at a time. While rsScaled looks, "error" shows a message, "end" ends, "cross" draws one control wrong,
// and "late" takes longer to start. "less" opens a second window only when nobody looks, and "once=FILE" opens one only as
// long as FILE is not there, like a greeting on the first start. "fails=FILE" is "error", and the third
// start with rsScaled ends at once. FILE counts them. With "quit" the button "Apply" ends the program for everybody.
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR line, int)
{
    const std::wstring_view argument = line;
    if (argument == L"end" && watched())
        return 7;
    g_crossed = argument == L"cross" && watched();
    g_quits = argument == L"quit";
    if (argument == L"mirrored")
        SetProcessDefaultLayout(LAYOUT_RTL);
    g_instance = instance;
    InitCommonControls();
    const Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);
    g_dpi = GetDpiForSystem();
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, g_dpi);
    g_font = CreateFontIndirectW(&metrics.lfMessageFont);

    WNDCLASSW cls{};
    cls.lpfnWndProc = windowProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    cls.lpszClassName = L"SampleWindow";
    RegisterClassW(&cls);
    cls.lpfnWndProc = DefWindowProcW;
    cls.lpszClassName = L"SamplePanel";
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNSHADOW + 1);
    RegisterClassW(&cls);
    cls.lpfnWndProc = inkProc;
    cls.lpszClassName = L"SampleInk";
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    RegisterClassW(&cls);
    cls.lpfnWndProc = marginProc;
    cls.lpszClassName = L"SampleMargin";
    RegisterClassW(&cls);
    cls.lpfnWndProc = searchProc;
    cls.lpszClassName = L"SampleSearch";
    RegisterClassW(&cls);
    cls.lpfnWndProc = linkProc;
    cls.lpszClassName = L"SampleLink";
    RegisterClassW(&cls);
    cls.lpfnWndProc = linesProc;
    cls.lpszClassName = L"SampleLines";
    RegisterClassW(&cls);
    cls.lpfnWndProc = placedProc;
    cls.lpszClassName = L"SamplePlaced";
    RegisterClassW(&cls);
    cls.lpfnWndProc = markProc;
    cls.lpszClassName = L"SampleMark";
    RegisterClassW(&cls);
    cls.lpfnWndProc = pagesProc;
    cls.lpszClassName = L"SamplePages";
    RegisterClassW(&cls);

    RECT r{0, 0, scaled(486), scaled(446)};
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, g_dpi);
    const HWND window = CreateWindowExW(0, L"SampleWindow", L"Printer settings", WS_OVERLAPPEDWINDOW, 40, 40, r.right - r.left, r.bottom - r.top,
        nullptr, nullptr, instance, nullptr);
    fill(window);
    ShowWindow(window, SW_SHOW);
    if (argument == L"error" && watched())
        SetTimer(window, 1, 300, nullptr);
    if (argument == L"late" && watched()) {
        SetWindowTextW(window, L"Starting");
        SetTimer(window, 2, 2000, nullptr);
    }
    if (argument == L"less" && !watched())
        openWide(window);
    if (argument.starts_with(L"fails=") && watched()) {
        const HANDLE file = CreateFileW(line + 6, FILE_APPEND_DATA | FILE_READ_ATTRIBUTES, 0, nullptr, OPEN_ALWAYS, 0, nullptr);
        DWORD written = 0;
        WriteFile(file, "x", 1, &written, nullptr);     // one for each start
        const DWORD starts = GetFileSize(file, nullptr);
        CloseHandle(file);
        if (starts == 3)
            return 9;
        SetTimer(window, 1, 300, nullptr);
    }
    if (argument.starts_with(L"once=")) {
        const HANDLE file = CreateFileW(line + 5, GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file);
            openWide(window);
        }
    }

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
