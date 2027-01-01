// Draws in every way that the probe listens to, and compares what it noted with the pixels in the window.
#include "draw_watch.h"
#include "hook.h"

#include <windows.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

int g_failed = 0;

void check(bool good, const std::string& what, int line)
{
    if (!good) {
        std::printf("draw_tests.cpp:%d: %s\n", line, what.c_str());
        ++g_failed;
    }
}
#define CHECK(x) check(x, #x, __LINE__)

constexpr int width = 600, height = 300;
std::function<void(HDC)> g_paint;
HWND g_window;
const bool g_wine = GetProcAddress(GetModuleHandleW(L"ntdll"), "wine_get_version") != nullptr;     // its GDI+ is another one
HFONT g_font;

LRESULT CALLBACK windowProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_PAINT)
        return DefWindowProcW(w, message, wParam, lParam);
    PAINTSTRUCT p;
    const HDC dc = BeginPaint(w, &p);
    SelectObject(dc, g_font);
    if (const auto paint = g_paint)     // a copy, because it may set another one
        paint(dc);
    EndPaint(w, &p);
    return 0;
}

HFONT font(const wchar_t* face, int size, BYTE set = DEFAULT_CHARSET)
{
    return CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, set, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, 0, face);
}

// The pixels of the window that are not white
class Pixels {
public:
    explicit Pixels(HWND w)
    {
        RECT client{};
        GetClientRect(w, &client);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof info.bmiHeader, width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        const HDC dc = GetDC(w);
        SetLayout(dc, 0);
        const HDC memory = CreateCompatibleDC(dc);
        const HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits_), nullptr, 0);
        const HGDIOBJ before = SelectObject(memory, bitmap);
        PatBlt(memory, 0, 0, width, height, WHITENESS);
        BitBlt(memory, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
        GdiFlush();
        dark_.resize(width * height);
        for (int i = 0; i < width * height; ++i)
            dark_[i] = (bits_[i] & 0xFFFFFF) != 0xFFFFFF;
        SelectObject(memory, before);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(w, dc);
    }

    // The smallest box around the dark pixels in a part of the window. Empty when there are none.
    RECT ink(RECT part = {0, 0, width, height}) const
    {
        RECT r{INT_MAX, INT_MAX, INT_MIN, INT_MIN};
        for (LONG y = std::max(part.top, 0L); y < std::min<LONG>(part.bottom, height); ++y)
            for (LONG x = std::max(part.left, 0L); x < std::min<LONG>(part.right, width); ++x)
                if (dark_[y * width + x])
                    r = {std::min(r.left, x), std::min(r.top, y), std::max(r.right, x + 1), std::max(r.bottom, y + 1)};
        return r.left == INT_MAX ? RECT{} : r;
    }

    bool dark(LONG x, LONG y) const { return dark_[y * width + x]; }

private:
    DWORD* bits_ = nullptr;
    std::vector<bool> dark_;
};

std::string show(const RECT& r)
{
    char s[80];
    std::snprintf(s, sizeof s, "%ld,%ld %ld,%ld", r.left, r.top, r.right, r.bottom);
    return s;
}

std::vector<DrawnText> repaint(const std::function<void(HDC)>& paint)
{
    forgetDrawing();
    g_paint = paint;
    RedrawWindow(g_window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
    return drawing();
}

constexpr UINT insideWord = 0x20000000;     // of DrawnText::flags
constexpr RECT anywhere{-1, -1, -1, -1};

struct Expected {
    std::wstring text;
    RECT room;
    int across = 1, down = 0;   // how many pixels the noted box may be away from the letters
    std::size_t boxes = 0;      // not looked at with 0
};

// One text is drawn, and the note about it has the box around its letters.
void one(const char* what, int line, const Expected& e, const std::function<void(HDC)>& paint)
{
    const auto drawn = repaint(paint);
    const Pixels pixels(g_window);
    const RECT ink = pixels.ink();
    const auto fail = [&](const std::string& why) { check(false, std::string(what) + ": " + why, line); };
    if (drawn.size() != 1)
        return fail(std::to_string(drawn.size()) + " texts");
    const DrawnText& d = drawn[0];
    if (d.window != g_window || !d.placed)
        fail("no place");
    if (d.text != e.text)
        fail("another text");
    if (e.room.left >= 0 && !EqualRect(&d.room, &e.room))
        fail("room " + show(d.room) + " instead of " + show(e.room));
    const int down = e.down + (g_wine ? 1 : 0), across = e.across + (g_wine ? 2 : 0);
    const auto off = [](LONG a, LONG b, int most) { return std::abs(a - b) > most; };
    if (off(d.ink.left, ink.left, across) || off(d.ink.right, ink.right, across) || off(d.ink.top, ink.top, down) || off(d.ink.bottom, ink.bottom, down))
        fail("noted " + show(d.ink) + ", pixels " + show(ink));
    if (e.boxes && d.boxes.size() != e.boxes)
        fail(std::to_string(d.boxes.size()) + " boxes");
    // Every dark pixel is in or beside a box. GDI+ fits the letters to the pixels, its outlines do not know that.
    if (!d.boxes.empty()) {
        const LONG beside = d.flags & 0x40000000 ? std::max(g_wine ? 8 : 5, across) : across;
        int outside = 0;
        for (LONG y = ink.top; y < ink.bottom; ++y)
            for (LONG x = ink.left; x < ink.right; ++x)
                outside += pixels.dark(x, y) && std::none_of(d.boxes.begin(), d.boxes.end(), [&](const RECT& b) {
                    return x >= b.left - beside && x < b.right + beside && y >= b.top - beside && y < b.bottom + beside; });
        if (outside)
            fail(std::to_string(outside) + " pixels are outside the boxes");
        if (d.flags & 0x40000000 && std::any_of(d.boxes.begin(), d.boxes.end(), [&](const RECT& b) { return b.left >= b.right || b.left < d.ink.left || b.right > d.ink.right; }))
            fail("a box that is not in the text");
    }
}
#define ONE(what, ...) one(what, __LINE__, __VA_ARGS__)

void drawText()
{
    const RECT room{20, 30, 320, 70};
    RECT r = room;
    // Without letters below the line, and with the mark of a shortcut letter
    ONE("DrawTextW", {L"Toner is new", room, 1, 0, 10}, [&](HDC dc) { DrawTextW(dc, L"Toner is new", -1, &r, DT_SINGLELINE | DT_NOPREFIX); });
    ONE("DrawTextW, part of the text", {L"Toner", room, 1, 0, 5}, [&](HDC dc) { DrawTextW(dc, L"Toner is new", 5, &r, DT_SINGLELINE | DT_VCENTER); });
    ONE("DrawTextA", {L"Page 14", room, 1, 0, 6}, [&](HDC dc) { DrawTextA(dc, "Page 14", -1, &r, DT_SINGLELINE | DT_RIGHT); });
    ONE("DrawTextA, part of the text", {L"Page", room, 1, 0, 4}, [&](HDC dc) { DrawTextA(dc, "Page 14", 4, &r, DT_SINGLELINE); });
    wchar_t wide[] = L"Look again";
    char bytes[] = "Look again";
    DRAWTEXTPARAMS margins{sizeof margins, 0, 7, 3, 0};
    ONE("DrawTextExW", {L"Look again", room, 1, 0, 9}, [&](HDC dc) { DrawTextExW(dc, wide, -1, &r, DT_SINGLELINE | DT_BOTTOM, &margins); });
    ONE("DrawTextExA", {L"Look again", room, 1, 0, 9}, [&](HDC dc) { DrawTextExA(dc, bytes, -1, &r, DT_SINGLELINE, &margins); });
    RECT high{20, 30, 320, 130};
    // Another text in the same place takes the place of the first, one beside it does not.
    const auto pair = [&](const wchar_t* first, UINT how, const wchar_t* second, UINT then, LONG lower) {
        return repaint([&](HDC dc) {
            RECT below = room;
            OffsetRect(&below, 0, lower);
            DrawTextW(dc, first, -1, &r, DT_SINGLELINE | how);
            DrawTextW(dc, second, -1, &below, DT_SINGLELINE | then);
        }).size();
    };
    CHECK(pair(L"Page 14", 0, L"Page 15", 0, 0) == 1 && drawing()[0].text == L"Page 15");
    CHECK(pair(L"Page 14", 0, L"Page 15", DT_RIGHT, 0) == 2 && pair(L"Page 14", 0, L"Page 15", 0, 1) == 2);
    CHECK(pair(L"Page 14", 0, L"Page 14", 0, 0) == 1 && pair(L"Page 14", 0, L"Page 14", 0, 50) == 2);
    CHECK(pair(L"Name of the printer", 0, L"of", DT_CENTER, 0) == 1 && pair(L"Page 14", DT_TOP, L"Page 15", DT_BOTTOM, 0) == 2);
    // The line under the marked letter is not a part of the text.
    const auto marked = repaint([&](HDC dc) { DrawTextW(dc, L"&Save", -1, &r, DT_SINGLELINE); });
    CHECK(marked.size() == 1 && marked[0].text == L"&Save" && marked[0].boxes.size() == 4);
    ONE("DrawTextW, two marks", {L"A && B", room, 1, 0, 3}, [&](HDC dc) { DrawTextW(dc, L"A && B", -1, &r, DT_SINGLELINE); });
    ONE("DrawTextW, spaces", {L"  Paper  ", room, 1, 0, 5}, [&](HDC dc) { DrawTextW(dc, L"  Paper  ", -1, &r, DT_SINGLELINE); });
    ONE("DrawTextW, tab", {L"Page\t14", room, 1, 0}, [&](HDC dc) { DrawTextW(dc, L"Page\t14", -1, &r, DT_SINGLELINE | DT_EXPANDTABS); });
    // The places of these letters are not known.
    ONE("DrawTextW, Hebrew", {L"\u05E9\u05DC\u05D5\u05DD", room, 3, 1}, [&](HDC dc) { DrawTextW(dc, L"\u05E9\u05DC\u05D5\u05DD", -1, &r, DT_SINGLELINE); });
    CHECK(drawing()[0].boxes.empty());
    // The width of the tabs is in the flags, where other calls have flags of their own.
    for (const UINT tab : {4u, 8u, 12u}) {
        ONE("DrawTextW, tab with a width", {L"Page\t14", room, 1, 0}, [&](HDC dc) { DrawTextW(dc, L"Page\t14", -1, &r, DT_SINGLELINE | DT_EXPANDTABS | DT_TABSTOP | tab << 8); });
        ONE("DrawTextA, tab with a width", {L"Page\t14", room, 1, 0}, [&](HDC dc) { DrawTextA(dc, "Page\t14", -1, &r, DT_SINGLELINE | DT_EXPANDTABS | DT_TABSTOP | tab << 8); });
    }
    ONE("DrawTextW, tab and spaces", {L"o\tn   ", room, 1, 0}, [&](HDC dc) { DrawTextW(dc, L"o\tn   ", -1, &r, DT_SINGLELINE | DT_EXPANDTABS); });
    // A half pixel goes up or down.
    const HFONT usual = g_font;
    for (int size = 17; size < 21; ++size) {
        g_font = font(L"Tahoma", size);
        for (LONG more = 0; more < 4; ++more) {
            RECT middle{20, 30, 200 + more, 70 + more};
            ONE("in the middle", {L"Page", middle, 1, 0, 4}, [&](HDC dc) { DrawTextW(dc, L"Page", -1, &middle, DT_SINGLELINE | DT_CENTER | DT_VCENTER); });
        }
        RECT narrow{20, 30, 120, 200};
        for (const UINT how : {0u, UINT{DT_CENTER}, UINT{DT_RIGHT}, UINT{DT_EXTERNALLEADING}, UINT{DT_EDITCONTROL}})
            ONE("several lines", {L"How many more copies at the end", narrow, 2, 0, 25}, [&](HDC dc) { DrawTextW(dc, L"How many more copies at the end", -1, &narrow, DT_WORDBREAK | how); });
        CHECK(!(drawing()[0].flags & insideWord));
        DRAWTEXTPARAMS sides{sizeof sides, 0, 6, 4, 0};
        ONE("several lines with margins", {L"How many more copies at the end", narrow, 2, 0, 25}, [&](HDC dc) {
            wchar_t text[] = L"How many more copies at the end";
            DrawTextExW(dc, text, -1, &narrow, DT_WORDBREAK | DT_RIGHT, &sides);
        });
        ONE("a long word", {L"Office/Printers/Second/Floor", narrow, 2, 0, 28}, [&](HDC dc) { DrawTextW(dc, L"Office/Printers/Second/Floor", -1, &narrow, DT_WORDBREAK | DT_EDITCONTROL); });
        CHECK(drawing()[0].flags & insideWord);
        DeleteObject(g_font);
    }
    g_font = usual;
    ONE("two lines", {L"Second floor\nleft", high, 1, 0, 15}, [&](HDC dc) { DrawTextW(dc, L"Second floor\nleft", -1, &high, DT_CENTER); });
    CHECK(repaint([&](HDC dc) { DrawTextW(dc, L"only measured", -1, &r, DT_CALCRECT); r = room; DrawTextW(dc, L"", -1, &r, 0); }).empty());
}

void textOut()
{
    const RECT clip{10, 20, 90, 60};
    const INT advance[] = {20, 10, 30, 10, 10};
    ONE("TextOutW", {L"Paper", anywhere, 1, 0, 5}, [](HDC dc) { TextOutW(dc, 40, 30, L"Paper size", 5); });
    ONE("TextOutA", {L"Paper", anywhere, 1, 0, 5}, [](HDC dc) { TextOutA(dc, 40, 30, "Paper size", 5); });
    ONE("ExtTextOutW", {L"Paper", anywhere, 1, 0, 5}, [&](HDC dc) { ExtTextOutW(dc, 40, 30, 0, nullptr, L"Paper size", 5, advance); });
    ONE("ExtTextOutA", {L"Paper", clip, 1, 0, 5}, [&](HDC dc) { ExtTextOutA(dc, 12, 30, ETO_CLIPPED, &clip, "Paper size", 5, nullptr); });
    ONE("ExtTextOutA, wide", {L"Paper", anywhere, 1, 0, 5}, [&](HDC dc) { ExtTextOutA(dc, 40, 30, 0, nullptr, "Paper size", 5, advance); });
    ONE("TextOutW, spaces", {L" Paper  ", anywhere, 1, 0, 5}, [](HDC dc) { TextOutW(dc, 40, 30, L" Paper  ", 8); });
    for (const UINT align : {TA_RIGHT, TA_CENTER, TA_BOTTOM, TA_BASELINE | TA_CENTER, TA_UPDATECP})
        ONE("TextOutW, aligned", {L"Paper", anywhere, 1, 0, 5}, [&](HDC dc) {
            SetTextAlign(dc, align);
            MoveToEx(dc, 90, 80, nullptr);
            TextOutW(dc, 100, 60, L"Paper", 5);
        });
    ONE("TextOutW, moved origin", {L"Paper", anywhere, 1, 0, 5}, [](HDC dc) {
        SetViewportOrgEx(dc, 15, 25, nullptr);
        TextOutW(dc, 40, 30, L"Paper", 5);
    });
    // The rectangle is only a background without ETO_CLIPPED.
    const auto open = repaint([&](HDC dc) { ExtTextOutW(dc, 12, 30, 0, &clip, L"Wide open", 9, nullptr); });
    CHECK(open.size() == 1 && open[0].flags & DT_NOCLIP && EqualRect(&open[0].room, &open[0].ink));
    CHECK(repaint([](HDC dc) {
        const WORD glyphs[] = {40, 41};
        ExtTextOutW(dc, 0, 0, ETO_GLYPH_INDEX, nullptr, reinterpret_cast<const wchar_t*>(glyphs), 2, nullptr);
        ExtTextOutA(dc, 0, 0, ETO_GLYPH_INDEX, nullptr, reinterpret_cast<const char*>(glyphs), 2, nullptr);
        const RECT all{0, 0, 20, 20};
        ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &all, L"", 0, nullptr);
        ExtTextOutA(dc, 0, 0, ETO_OPAQUE, &all, "", 0, nullptr);
        TextOutW(dc, 0, 0, L"", 0);
        TextOutA(dc, 0, 0, "", 0);
    }).empty());
}

// The window of a program for Arabic or Hebrew counts from the right, and a program can count from the bottom.
void otherDirections()
{
    const RECT room{300, 40, 500, 80};
    const auto mirrored = [&](const std::function<void(HDC, RECT)>& paint) {
        return [&, paint](HDC dc) {
            SetLayout(dc, LAYOUT_RTL);
            paint(dc, {width - room.right, room.top, width - room.left, room.bottom});
        };
    };
    ONE("mirrored, DrawTextW", {L"Paper", room, 1, 0, 5}, mirrored([](HDC dc, RECT r) { DrawTextW(dc, L"Paper", -1, &r, DT_SINGLELINE); }));
    ONE("mirrored, TextOutW", {L"Paper", anywhere, 1, 0, 5}, mirrored([](HDC dc, RECT r) { TextOutW(dc, r.left, r.top, L"Paper", 5); }));
    // Wine keeps the blank at the end of one line, which is on the right here.
    ONE("mirrored, several lines", {L"How many more copies at the end", {500, 40, 590, 140}, g_wine ? 4 : 1, 0, 25}, [&](HDC dc) {
        SetLayout(dc, LAYOUT_RTL);
        RECT r{10, 40, 100, 140};
        DrawTextW(dc, L"How many more copies at the end", -1, &r, DT_WORDBREAK);
    });
    ONE("mirrored, wide and narrow letters", {L"Will", anywhere, 1, 0, 4}, mirrored([](HDC dc, RECT r) { TextOutW(dc, r.left, r.top, L"Will", 4); }));
    ONE("mirrored, a sign at the end", {L"Paper.", anywhere, 8, 0}, mirrored([](HDC dc, RECT r) { TextOutW(dc, r.left, r.top, L"Paper.", 6); }));
    CHECK(drawing()[0].boxes.empty());
    // The space beside the first letter is not the one beside the last. In large letters that shows.
    const HFONT large = font(L"Tahoma", 180);
    ONE("mirrored, large", {L"1L", anywhere, 2, 1}, mirrored([&](HDC dc, RECT r) {
        SelectObject(dc, large);
        TextOutW(dc, r.left, r.top, L"1L", 2);
        SelectObject(dc, g_font);
    }));
    ONE("Hebrew, large", {L"\u05D3\u05DC", anywhere, 3, 2}, [&](HDC dc) {
        SelectObject(dc, large);
        TextOutW(dc, 40, 30, L"\u05D3\u05DC", 2);
        SelectObject(dc, g_font);
    });
    DeleteObject(large);
    ONE("mirrored, a number first", {L"14 pages", anywhere, 1, 0}, mirrored([](HDC dc, RECT r) { TextOutW(dc, r.left, r.top, L"14 pages", 8); }));
    CHECK(drawing()[0].boxes.empty());
    // A whole window that counts from the right, painted twice, so that the first text has to be found again.
    const HWND normal = std::exchange(g_window, CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYOUTRTL, L"DrawTest", L"", WS_POPUP | WS_VISIBLE,
        40, 30, width, height, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
    for (const wchar_t* text : {L"Paper", L"Toner"})
        ONE("a mirrored window", {text, room, 1, 0, 5}, [&](HDC dc) {
            RECT r{width - room.right, room.top, width - room.left, room.bottom};
            DrawTextW(dc, text, -1, &r, DT_SINGLELINE);
        });
    for (const UINT how : {DSS_NORMAL, DSS_DISABLED})
        ONE("DrawStateW in a mirrored window", {L"Apply", anywhere, 1 + (how ? 1 : 0), how ? 1 : 0, 5}, [&](HDC dc) {
            DrawStateW(dc, nullptr, [](HDC to, LPARAM, WPARAM, int, int) -> BOOL { return TextOutW(to, 3, 2, L"Apply", 5); }, 0, 0, 40, 30, 200, 40, DST_COMPLEX | how);
        });
    repaint([&](HDC dc) {
        RECT r{width - room.right, room.top, width - room.left, room.bottom};
        DrawTextW(dc, L"Toner", -1, &r, DT_SINGLELINE);
    });
    // Without forgetting everything first, only what is painted again goes.
    g_paint = [&](HDC dc) { TextOutW(dc, 20, 45, L"Ink", 3); };
    const RECT left{width - 200, 0, width, height}, right{0, 0, 320, height};
    InvalidateRect(g_window, &left, TRUE);
    UpdateWindow(g_window);
    CHECK(drawing().size() == 2);
    InvalidateRect(g_window, &right, TRUE);
    UpdateWindow(g_window);
    CHECK(drawing().size() == 1 && drawing()[0].text == L"Ink");
    // The bitmap that Windows keeps for its buttons is as large as the largest of them. It counts from its own right edge.
    for (const int more : {0, 55})
        ONE("a larger bitmap in a mirrored window", {L"Paper", room, 1, 0, 5}, [&](HDC dc) {
            const HDC memory = CreateCompatibleDC(dc);
            const HBITMAP bitmap = CreateCompatibleBitmap(dc, width + more, height);
            const HGDIOBJ before = SelectObject(memory, bitmap), old = SelectObject(memory, g_font);
            SetLayout(memory, LAYOUT_RTL);
            PatBlt(memory, 0, 0, width, height, WHITENESS);
            RECT r{width - room.right, room.top, width - room.left, room.bottom};
            DrawTextW(memory, L"Paper", -1, &r, DT_SINGLELINE);
            BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
            SelectObject(memory, old);
            SelectObject(memory, before);
            DeleteObject(bitmap);
            DeleteDC(memory);
        });
    // A picture that is copied to it
    for (const bool both : {true, false}) {
        repaint(nullptr);
        const HDC dc = GetDC(g_window), memory = CreateCompatibleDC(dc);
        const HBITMAP bitmap = CreateCompatibleBitmap(dc, 200, 60);
        SetLayout(dc, both ? LAYOUT_RTL : LAYOUT_RTL | LAYOUT_BITMAPORIENTATIONPRESERVED);     // otherwise the letters are turned around
        const HGDIOBJ before = SelectObject(memory, bitmap);
        SetLayout(memory, both ? LAYOUT_RTL : 0);
        SelectObject(memory, g_font);
        PatBlt(memory, 0, 0, 200, 60, WHITENESS);
        TextOutW(memory, 26, 9, L"Paper", 5);
        BitBlt(dc, 60, 40, 150, 40, memory, 10, 5, SRCCOPY);
        SelectObject(memory, before);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(g_window, dc);
        const RECT ink = Pixels(g_window).ink();
        const auto copied = drawing();
        CHECK(copied.size() == 1 && copied[0].placed && std::abs(copied[0].ink.left - ink.left) <= 2 && std::abs(copied[0].ink.right - ink.right) <= 2
            && std::abs(copied[0].ink.top - ink.top) <= 1);
    }
    DestroyWindow(std::exchange(g_window, normal));
    // A buffer as large as the window, whose origin the program moved
    ONE("a buffer with a moved origin", {L"Paper", anywhere, 1, 0, 5}, [](HDC dc) {
        const HDC memory = CreateCompatibleDC(dc);
        const HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
        const HGDIOBJ before = SelectObject(memory, bitmap);
        SelectObject(memory, g_font);
        PatBlt(memory, 0, 0, width, height, WHITENESS);
        SetViewportOrgEx(memory, 0, 50, nullptr);
        TextOutW(memory, 26, 9, L"Paper", 5);
        SetViewportOrgEx(memory, 0, 0, nullptr);
        BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
        SelectObject(memory, before);
        DeleteObject(bitmap);
        DeleteDC(memory);
    });
    const auto upwards = [](HDC dc) {
        SetMapMode(dc, MM_ANISOTROPIC);
        SetWindowExtEx(dc, 1, 1, nullptr);
        SetViewportExtEx(dc, 1, -1, nullptr);
    };
    ONE("upwards, DrawTextW", {L"Paper", room, 1, 0, 5}, [&](HDC dc) {
        upwards(dc);
        RECT r{300, -40, 500, -80};
        DrawTextW(dc, L"Paper", -1, &r, DT_SINGLELINE);
    });
    ONE("upwards, TextOutW", {L"Paper", anywhere, 1, 0, 5}, [&](HDC dc) {
        upwards(dc);
        TextOutW(dc, 40, -30, L"Paper", 5);
    });
    ONE("upwards, several lines", {L"How many more copies at the end", {40, 30, 130, 130}, 2, 0, 25}, [&](HDC dc) {
        upwards(dc);
        RECT r{40, -30, 130, -130};
        DrawTextW(dc, L"How many more copies at the end", -1, &r, DT_WORDBREAK);
    });
    const RECT clip{10, 20, 90, 60};
    ONE("upwards, clipped", {L"Paper", clip, 1, 0, 5}, [&](HDC dc) {
        upwards(dc);
        const RECT turned{10, -20, 90, -60};
        SetTextAlign(dc, TA_BASELINE);
        ExtTextOutW(dc, 12, -45, ETO_CLIPPED, &turned, L"Paper", 5, nullptr);
    });
}

void drawState()
{
    const auto data = [](const wchar_t* text) { return reinterpret_cast<LPARAM>(text); };
    ONE("DrawStateW, text", {L"A && B", anywhere, 1, 0, 4}, [&](HDC dc) { DrawStateW(dc, nullptr, nullptr, data(L"A && B"), 0, 40, 30, 0, 0, DST_TEXT); });
    ONE("DrawStateW, part of the text", {L"Apply", anywhere, 1, 0, 5}, [&](HDC dc) { DrawStateW(dc, nullptr, nullptr, data(L"Apply all"), 5, 40, 30, 0, 0, DST_TEXT); });
    // The line under the letter is not a part of it.
    const auto marked = repaint([&](HDC dc) { DrawStateW(dc, nullptr, nullptr, data(L"&Apply"), 0, 40, 30, 0, 0, DST_PREFIXTEXT); });
    CHECK(marked.size() == 1 && marked[0].text == L"&Apply" && marked[0].boxes.size() == 5);
    // The callback draws at 0,0, and it may get a bitmap instead of the window.
    const auto callback = [](HDC dc, LPARAM text, WPARAM, int, int) -> BOOL { return TextOutW(dc, 3, 2, reinterpret_cast<const wchar_t*>(text), 5); };
    for (const UINT how : {DSS_NORMAL, DSS_DISABLED})
        ONE(how ? "DrawStateW, disabled" : "DrawStateW, callback", {L"Apply", anywhere, 1 + (how ? 1 : 0), 1 + (how ? 1 : 0), 5},
            [&](HDC dc) { DrawStateW(dc, nullptr, callback, data(L"Apply"), 0, 40, 30, 200, 40, DST_COMPLEX | how); });
    ONE("TextOutW after DrawStateW", {L"Apply", anywhere, 1, 0, 5}, [&](HDC dc) { TextOutW(dc, 70, 60, L"Apply", 5); });
}

// Text that is drawn into a bitmap belongs to the window that the bitmap is copied to.
void bitmaps()
{
    const auto copy = [](DWORD how, bool twice) {
        const HDC dc = GetDC(g_window), memory = CreateCompatibleDC(dc);
        const HBITMAP bitmap = CreateCompatibleBitmap(dc, 200, 60);
        const HGDIOBJ before = SelectObject(memory, bitmap);
        SelectObject(memory, g_font);
        PatBlt(memory, 0, 0, 200, 60, WHITENESS);
        SetViewportOrgEx(memory, 4, 3, nullptr);
        SetViewportOrgEx(dc, 7, 5, nullptr);
        TextOutW(memory, 26, 9, L"Page 14", 7);
        BitBlt(dc, 93, 45, 150, 40, memory, 16, 7, how);
        if (twice) {
            PatBlt(memory, 0, 0, 200, 60, WHITENESS);
            TextOutW(memory, 30, 11, L"Page 15", 7);
            BitBlt(dc, 93, 45, 150, 40, memory, 16, 7, how);
        }
        SelectObject(memory, before);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(g_window, dc);
    };
    for (const DWORD how : {SRCCOPY, SRCCOPY | CAPTUREBLT})
        for (const bool twice : {false, true}) {
            repaint({});
            const long before = drawingCount();
            copy(how, twice);
            const auto drawn = drawing();
            const RECT ink = Pixels(g_window).ink();
            CHECK(drawn.size() == 1 && drawn[0].window == g_window && drawn[0].text == (twice ? L"Page 15" : L"Page 14"));
            CHECK(!drawn.empty() && std::abs(drawn[0].ink.left - ink.left) <= 1 && std::abs(drawn[0].ink.top - ink.top) <= (g_wine ? 1 : 0));
            CHECK(drawingCount() == before + 1 + twice);
        }
    repaint({});
    copy(SRCAND, false);
    CHECK(drawing().empty());

    // While a window is painted, a bitmap as large as the window stands for it. A smaller one could be for any part of it.
    for (const int less : {0, 1}) {
        const auto drawn = repaint([&](HDC dc) {
            const HDC memory = CreateCompatibleDC(dc);
            const HBITMAP bitmap = CreateCompatibleBitmap(dc, width - less, height);
            const HGDIOBJ before = SelectObject(memory, bitmap);
            SelectObject(memory, g_font);
            TextOutW(memory, 30, 12, L"Page 14", 7);
            SelectObject(memory, before);
            DeleteObject(bitmap);
            DeleteDC(memory);
        });
        CHECK(drawn.size() == 1 && drawn[0].window == g_window && drawn[0].placed == !less && drawn[0].ink.left >= 30 && drawn[0].ink.left < 33);
    }
}

// What is painted again takes the place of what was there, and the rest stays.
LRESULT CALLBACK withMenu(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_MEASUREITEM) {
        auto& m = *reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
        m.itemWidth = 80;
        m.itemHeight = 20;
        return TRUE;
    }
    if (message == WM_DRAWITEM) {
        // Draws in memory first, with the same coordinates
        const auto& d = *reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        const LONG wide = d.rcItem.right - d.rcItem.left, high = d.rcItem.bottom - d.rcItem.top;
        const HDC memory = CreateCompatibleDC(d.hDC);
        const HBITMAP bitmap = CreateCompatibleBitmap(d.hDC, wide, high);
        const HGDIOBJ before = SelectObject(memory, bitmap), font = SelectObject(memory, g_font);
        SetViewportOrgEx(memory, -d.rcItem.left, -d.rcItem.top, nullptr);
        RECT room = d.rcItem;
        FillRect(memory, &room, GetSysColorBrush(COLOR_MENU));
        DrawTextW(memory, d.itemID == 7 ? L"Own menu" : L"Second", -1, &room, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        BitBlt(d.hDC, d.rcItem.left, d.rcItem.top, wide, high, memory, d.rcItem.left, d.rcItem.top, SRCCOPY);
        SelectObject(memory, font);
        SelectObject(memory, before);
        DeleteObject(bitmap);
        DeleteDC(memory);
        return TRUE;
    }
    return windowProc(w, message, wParam, lParam);
}

// The letters in a menu bar that the program draws itself lie above the inside of the window.
void menuBar(DWORD ex)
{
    WNDCLASSW c{};
    c.lpfnWndProc = withMenu;
    c.hInstance = GetModuleHandleW(nullptr);
    c.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    c.lpszClassName = L"MenuTest";
    RegisterClassW(&c);
    const HMENU menu = CreateMenu();
    AppendMenuW(menu, MF_STRING, 6, L"Plain");
    AppendMenuW(menu, MF_OWNERDRAW, 7, nullptr);
    AppendMenuW(menu, MF_OWNERDRAW, 8, nullptr);
    g_paint = nullptr;
    const HWND w = CreateWindowExW(WS_EX_TOPMOST | ex, L"MenuTest", L"Title", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 50, 500, 200, nullptr, menu, c.hInstance, nullptr);
    UpdateWindow(w);
    forgetDrawing();
    g_paint = [&](HDC dc) {
        SendMessageW(w, WM_NCPAINT, 1, 0);
        const HDC memory = CreateCompatibleDC(dc);      // of the same size, but it belongs somewhere inside
        const HBITMAP bitmap = CreateCompatibleBitmap(dc, 90, 24);
        const HGDIOBJ before = SelectObject(memory, bitmap);
        RECT room{5, 2, 85, 22};
        DrawTextW(memory, L"Inside", -1, &room, DT_SINGLELINE);
        SelectObject(memory, before);
        DeleteObject(bitmap);
        DeleteDC(memory);
    };
    RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
    const auto drawn = drawing();
    for (const auto& [text, index] : {std::pair{L"Own menu", 1u}, {L"Second", 2u}}) {
        // Wine draws the items of a mirrored window on the right, and gives places on the left.
        if (g_wine && ex & WS_EX_LAYOUTRTL)
            break;
        const auto d = std::find_if(drawn.begin(), drawn.end(), [&, t = text](const DrawnText& x) { return x.text == t; });
        RECT want{};
        CHECK(d != drawn.end() && GetMenuItemRect(w, menu, index, &want));
        if (d == drawn.end())
            continue;
        RECT client{};
        GetClientRect(w, &client);
        MapWindowPoints(w, nullptr, reinterpret_cast<POINT*>(&client), 2);
        OffsetRect(&want, -client.left, -client.top);
        const LONG away = std::max({std::abs(d->room.left - want.left), std::abs(d->room.top - want.top), std::abs(d->room.right - want.right), std::abs(d->room.bottom - want.bottom)});
        if (!d->placed || away > 1)
            std::printf("menu item %u%s: %s %s, should be %s\n", index, ex ? ", mirrored" : "", d->placed ? "room" : "no place,", show(d->room).c_str(), show(want).c_str());
        CHECK(d->window == w && d->placed && away <= 1 && d->room.bottom <= 0 && d->ink.top >= d->room.top - 1);
    }
    CHECK(std::any_of(drawn.begin(), drawn.end(), [](const DrawnText& x) { return x.text == L"Inside" && !x.placed && x.room.top == 2; }));
    DestroyWindow(w);
}

void paintedAgain()
{
    repaint([](HDC dc) { TextOutW(dc, 10, 10, L"above", 5); TextOutW(dc, 10, 100, L"below", 5); });
    g_paint = [](HDC dc) { TextOutW(dc, 90, 10, L"new", 3); };
    const RECT upper{0, 0, width, 50};
    RedrawWindow(g_window, &upper, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
    auto drawn = drawing();
    CHECK(drawn.size() == 2 && drawn[0].text == L"below" && drawn[1].text == L"new" && drawn[1].order > drawn[0].order);

    // A window that is painted while another one is
    const HWND other = CreateWindowExW(0, L"DrawTest", L"", WS_CHILD | WS_VISIBLE, 300, 0, 100, 40, g_window, nullptr, nullptr, nullptr);
    drawn = repaint([&](HDC dc) {
        TextOutW(dc, 10, 10, L"first", 5);
        g_paint = [](HDC inner) { TextOutW(inner, 5, 5, L"inside", 6); };
        RedrawWindow(other, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
        TextOutW(dc, 10, 60, L"last", 4);
    });
    CHECK(drawn.size() == 3 && drawn[0].window == g_window && drawn[1].window == other && drawn[1].text == L"inside" && drawn[2].window == g_window);
    DestroyWindow(other);
    forgetDrawing();
    CHECK(drawing().empty());
}

// A text is gone when its place is painted again without it, and it stays when a part of its place is left out.
void partsPaintedAgain()
{
    const HFONT usual = g_font;
    g_font = font(L"Tahoma", 40);
    const auto left = [](HWND window, HRGN region) {
        g_paint = [](HDC) {};
        RedrawWindow(window, nullptr, region, RDW_INVALIDATE | RDW_UPDATENOW);
        DeleteObject(region);
        return drawing().size();
    };
    const auto text = [](HDC dc) { TextOutW(dc, 40, 40, L"Page 14", 7); };
    const auto drawn = repaint(text);
    const RECT r = drawn.empty() ? RECT{} : drawn[0].ink;
    CHECK(drawn.size() == 1);
    // One pixel at each side may be left out, because of the smooth edges of the letters.
    for (int side = 0; side < 4; ++side)
        for (int less = 0; less < 4; ++less) {
            repaint(text);
            const RECT part{r.left + (side == 0 ? less : 0), r.top + (side == 1 ? less : 0), r.right - (side == 2 ? less : 0), r.bottom - (side == 3 ? less : 0)};
            const std::size_t still = left(g_window, CreateRectRgnIndirect(&part));
            check(still == (less > 1), "side " + std::to_string(side) + ", " + std::to_string(less) + " px less: " + std::to_string(still) + " texts", __LINE__);
        }
    for (int corner = 0; corner < 4; ++corner) {
        repaint(text);
        const HRGN region = CreateRectRgn(0, 0, width, height);
        const LONG x = corner & 1 ? r.right - 5 : r.left, y = corner & 2 ? r.bottom - 5 : r.top;
        const HRGN hole = CreateRectRgn(x, y, x + 5, y + 5);
        CombineRgn(region, region, hole, RGN_DIFF);
        DeleteObject(hole);
        CHECK(left(g_window, region) == 1);
    }
    // The part of a control that sticks out of its container is never painted.
    const HWND outer = CreateWindowExW(0, L"DrawTest", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 100, 50, 200, 100, g_window, nullptr, nullptr, nullptr);
    const HWND inner = CreateWindowExW(0, L"DrawTest", L"", WS_CHILD | WS_VISIBLE, 60, 30, 400, 200, outer, nullptr, nullptr, nullptr);
    forgetDrawing();
    g_paint = [](HDC dc) { TextOutW(dc, 20, 10, L"Wider than its container", 24); };
    RedrawWindow(inner, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    CHECK(drawing().size() == 1);
    CHECK(left(inner, CreateRectRgn(0, 0, 400, 30)) == 1);
    CHECK(left(inner, CreateRectRgn(0, 0, 400, 200)) == 0);
    DestroyWindow(outer);

    // Two texts in the same rectangle, one at each end. The second takes the place of the first when more than half of the
    // smaller one is shared, across and down.
    const auto both = [](LONG x, LONG y, UINT first, UINT second, const wchar_t* one, const wchar_t* other) {
        return repaint([&](HDC dc) {
            RECT room{300, 100, 300 + x, 100 + y};
            DrawTextW(dc, one, -1, &room, DT_SINGLELINE | DT_NOCLIP | first);
            DrawTextW(dc, other, -1, &room, DT_SINGLELINE | DT_NOCLIP | second);
        }).size();
    };
    const auto wide = repaint([](HDC dc) { TextOutW(dc, 0, 0, L"HHHHHH", 6); });
    const LONG w = wide[0].ink.right - wide[0].ink.left, h = wide[0].ink.bottom - wide[0].ink.top;
    CHECK(both(w * 14 / 10, 60, 0, DT_RIGHT, L"HHHHHH", L"HHHHHN") == 1 && both(w * 16 / 10, 60, 0, DT_RIGHT, L"HHHHHH", L"HHHHHN") == 2);
    TEXTMETRICW m{};
    const HDC dc = GetDC(g_window);
    SelectObject(dc, g_font);
    GetTextMetricsW(dc, &m);
    ReleaseDC(g_window, dc);
    CHECK(both(w, m.tmHeight + h * 4 / 10, 0, DT_BOTTOM, L"HHHHHH", L"HHHHHN") == 1);
    CHECK(both(w, m.tmHeight + h * 6 / 10, 0, DT_BOTTOM, L"HHHHHH", L"HHHHHN") == 2);
    DeleteObject(g_font);
    g_font = usual;

    // The same picture is copied again. That is no news, and what lies outside or sticks out stays.
    repaint([](HDC target) {
        TextOutW(target, 20, 200, L"far away", 8);
        TextOutW(target, 150, 60, L"sticks out", 10);
        TextOutW(target, 60, 80, L"covered", 7);
    });
    const HDC target = GetDC(g_window), memory = CreateCompatibleDC(target);
    const HBITMAP bitmap = CreateCompatibleBitmap(target, 150, 80);
    const HGDIOBJ before = SelectObject(memory, bitmap);
    SelectObject(memory, g_font);
    PatBlt(memory, 0, 0, 150, 80, WHITENESS);
    TextOutW(memory, 10, 10, L"in the picture", 14);
    BitBlt(target, 40, 40, 150, 80, memory, 0, 0, SRCCOPY);
    const long count = drawingCount();
    BitBlt(target, 40, 40, 150, 80, memory, 0, 0, SRCCOPY);
    CHECK(drawingCount() == count);
    const auto now = drawing();
    CHECK(now.size() == 3 && now[0].text == L"far away" && now[1].text == L"sticks out" && now[2].text == L"in the picture" && now[2].flags & 0x80000000);
    // It moves by a pixel, and that is news.
    BitBlt(target, 41, 40, 150, 80, memory, 0, 0, SRCCOPY);
    CHECK(drawingCount() == count + 1);
    SelectObject(memory, before);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(g_window, target);
}

void plus()
{
    using namespace Gdiplus;
    constexpr UINT known = DT_SINGLELINE | DT_NOCLIP | DT_END_ELLIPSIS;
    std::function<void(Graphics&)> prepare;
    std::function<Font*()> make;
    const auto draw = [&](HDC dc, const wchar_t* text, int n, const StringFormat* format, const RectF& where) {
        Graphics g(dc);
        g.SetTextRenderingHint(TextRenderingHintSingleBitPerPixelGridFit);
        if (prepare)
            prepare(g);
        const std::unique_ptr<Font> f(make ? make() : new Font(dc, g_font));
        const SolidBrush black(Color(0, 0, 0));
        g.DrawString(text, n, f.get(), where, format, &black);
    };
    const RectF room(20, 30, 300, 40);
    const RECT whole{20, 30, 320, 70};
    const StringFormat plain;
    const wchar_t* toner = L"Toner is new";
    const std::size_t all = g_wine ? 12 : 11;       // the dot of the "i" has a box of its own
    ONE("GDI+", {toner, whole, 5, 1, all}, [&](HDC dc) { draw(dc, toner, -1, &plain, room); });
    CHECK((drawing()[0].flags & (known | 0x40000000)) == (DT_SINGLELINE | 0x40000000));
    ONE("GDI+, part of the text", {L"Toner", whole, 5, 1, all - 6}, [&](HDC dc) { draw(dc, toner, 5, &plain, room); });
    ONE("GDI+, no format", {toner, whole, 5, 1, all}, [&](HDC dc) { draw(dc, toner, -1, nullptr, room); });

    // Numbers that make no sense. The probe has to survive whatever GDI+ says about them.
    constexpr float none = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
    for (const float a : {none, endless, -endless, 1e30f, -1e30f, 0.0f})
        for (const float b : {none, endless, 1e30f, -5.0f, 100.0f}) {
            repaint([&](HDC dc) { draw(dc, toner, -1, &plain, RectF(a, b, 100, 40)); });
            repaint([&](HDC dc) { draw(dc, L"Two\nlines", -1, StringFormat::GenericTypographic(), RectF(20, 30, a, b)); });
            prepare = [&](Graphics& g) { g.SetTransform(std::make_unique<Matrix>(a, 0.0f, 0.0f, b, 0.0f, 0.0f).get()); };
            repaint([&](HDC dc) { draw(dc, toner, -1, nullptr, room); });
            prepare = nullptr;
        }

    // This format draws whole lines only, so the height is that of the line.
    ONE("GDI+, a tight format", {toner, whole, 5, 4, all}, [&](HDC dc) { draw(dc, toner, -1, StringFormat::GenericTypographic(), room); });
    for (const auto style : {FontStyleRegular, FontStyleBold, FontStyleItalic}) {
        make = [&] { return new Font(L"Tahoma", 14, style, UnitPoint); };
        ONE("GDI+, a font in points", {toner, whole, g_wine ? 10 : 8, 1, all}, [&](HDC dc) { draw(dc, toner, -1, &plain, room); });
    }
    // Lines that are thinner than a pixel
    make = [] { return new Font(L"Tahoma", 5, FontStyleRegular, UnitPixel); };
    const auto thin = repaint([&](HDC dc) { draw(dc, L"-_l", -1, &plain, room); });
    CHECK(thin.size() == 1 && thin[0].boxes.size() == 3);
    for (const RECT& box : thin[0].boxes)
        CHECK(box.left < box.right && box.top < box.bottom);
    make = nullptr;

    // Each place in the room, and beside a point
    constexpr StringAlignment places[] = {StringAlignmentNear, StringAlignmentCenter, StringAlignmentFar};
    for (const auto across : places)
        for (const auto down : places) {
            StringFormat format;
            format.SetAlignment(across);
            format.SetLineAlignment(down);
            ONE("GDI+ in a room", {toner, whole, 5, 1, all}, [&](HDC dc) { draw(dc, toner, -1, &format, room); });
            ONE("GDI+ at a point", {toner, anywhere, 5, 1, all}, [&](HDC dc) { draw(dc, toner, -1, &format, {250, 90, 0, 0}); });
            CHECK((drawing()[0].flags & known) == (DT_SINGLELINE | DT_NOCLIP));
            ONE("GDI+ without a width", {toner, anywhere, 5, 1, all}, [&](HDC dc) { draw(dc, toner, -1, &format, {250, 90, 0, 60}); });
            CHECK((drawing()[0].flags & known) == DT_SINGLELINE && drawing()[0].room.top == 90 && drawing()[0].room.bottom == 150);
            CHECK(drawing()[0].room.left <= drawing()[0].ink.left && drawing()[0].room.right >= drawing()[0].ink.right);
            ONE("GDI+ without a height", {toner, anywhere, 5, 1, all}, [&](HDC dc) { draw(dc, toner, -1, &format, {20, 90, 300, 0}); });
            CHECK((drawing()[0].flags & known) == DT_SINGLELINE && drawing()[0].room.left == 20 && drawing()[0].room.right == 320);
            CHECK(drawing()[0].room.top <= drawing()[0].ink.top && drawing()[0].room.bottom >= drawing()[0].ink.bottom);
            // One line that is wider than its room, and may leave it
            format.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
            format.SetTrimming(StringTrimmingNone);
            if (g_wine)         // it cuts the text off at the end of the room
                repaint([&](HDC dc) { draw(dc, toner, -1, &format, {250, 90, 40, 40}); });
            else
                ONE("GDI+ on one line", {toner, {250, 90, 290, 130}, 5, 1, all}, [&](HDC dc) { draw(dc, toner, -1, &format, {250, 90, 40, 40}); });
            CHECK(drawing()[0].boxes.size() == all && (drawing()[0].flags & known) == (DT_SINGLELINE | DT_NOCLIP));
            format.SetFormatFlags(0);
            ONE("GDI+ on two lines", {L"Toner and printers", {20, 30, 120, 130}, 5, 1}, [&](HDC dc) { draw(dc, L"Toner and printers", -1, &format, {20, 30, 100, 100}); });
            CHECK((drawing()[0].flags & known) == 0);
        }

    for (const auto trimming : {StringTrimmingNone, StringTrimmingCharacter, StringTrimmingWord, StringTrimmingEllipsisCharacter, StringTrimmingEllipsisWord, StringTrimmingEllipsisPath}) {
        StringFormat format(StringFormatFlagsNoWrap);
        format.SetTrimming(trimming);
        const auto drawn = repaint([&](HDC dc) { draw(dc, toner, -1, &format, {20, 30, 60, 40}); });
        CHECK(drawn.size() == 1 && drawn[0].text == toner && drawn[0].ink.right > 90);    // the width of the whole text
        CHECK(!(drawn[0].flags & DT_END_ELLIPSIS) == (trimming < StringTrimmingEllipsisCharacter));
    }

    // With whole lines only, the second one is not drawn here, and the note has the height of both.
    {
        const wchar_t* lines = L"Toner is new\nand full";
        StringFormat format(StringFormatFlagsLineLimit);
        auto drawn = repaint([&](HDC dc) { draw(dc, lines, -1, &format, {20, 30, 300, 35}); });
        const int line = [&] {
            Graphics g(g_window);
            const HDC dc = GetDC(g_window);
            const Font f(dc, g_font);
            ReleaseDC(g_window, dc);
            return static_cast<int>(std::lround(f.GetHeight(&g)));
        }();
        const auto estimate = [&](const char* what, LONG top, double bottom, int at) {
            if (drawn.size() != 1 || drawn[0].ink.top != top || std::abs(drawn[0].ink.bottom - bottom) > 1)
                check(false, std::string(what) + ": noted " + (drawn.empty() ? "nothing" : show(drawn[0].ink)) + " instead of " + std::to_string(top) + " to " + std::to_string(bottom), at);
        };
        // Windows adds an eighth of the font size to the height that it measures.
        const double more = g_wine ? 0 : 19 / 8.;
        estimate("GDI+, whole lines", 31, 30 + 2 * line + more - 1, __LINE__);
        CHECK(Pixels(g_window).ink().bottom < 30 + line + 1 && (drawn[0].flags & known) == 0);
        // Blanks have no letters, so the height is an estimate too.
        drawn = repaint([&](HDC dc) { draw(dc, L"   ", -1, &plain, room); });
        estimate("GDI+, blanks", 31 + std::lround(line * 0.15f), 29 + line * 0.95 + more, __LINE__);
        CHECK(drawn[0].boxes.empty());
    }

    // Moved, larger and in other units, but not turned
    const auto set = [&](std::function<void(Graphics&)> how) { prepare = std::move(how); };
    set([](Graphics& g) { g.TranslateTransform(15, 25); });
    ONE("GDI+, moved", {toner, {35, 55, 335, 95}, 5, 1, all}, [&](HDC dc) { draw(dc, toner, -1, &plain, room); });
    set([](Graphics& g) { g.ScaleTransform(2, 2); });
    ONE("GDI+, twice as large", {toner, {40, 60, 440, 140}, 10, 2, all}, [&](HDC dc) { draw(dc, toner, -1, &plain, {20, 30, 200, 40}); });
    set([](Graphics& g) { g.SetPageUnit(UnitInch); g.SetPageScale(0.01f); });
    if (!g_wine)        // it takes the height of the font for pixels
        ONE("GDI+, another unit", {toner, anywhere, 8, 2, all}, [&](HDC dc) { draw(dc, toner, -1, &plain, {20, 30, 200, 40}); });
    for (const auto& [degrees, count] : {std::pair{0.03f, 1u}, {-0.03f, 1u}, {0.1f, 0u}, {-0.1f, 0u}, {90.f, 0u}, {180.f, 0u}}) {
        set([d = degrees](Graphics& g) { g.TranslateTransform(300, 100); g.RotateTransform(d); });
        check(repaint([&](HDC dc) { draw(dc, toner, -1, &plain, {0, 0, 200, 40}); }).size() == count, "GDI+, turned by " + std::to_string(degrees), __LINE__);
    }
    prepare = nullptr;
    StringFormat vertical(StringFormatFlagsDirectionVertical);
    CHECK(repaint([&](HDC dc) { draw(dc, toner, -1, &vertical, {20, 30, 40, 200}); }).empty());

    // Nothing to note: no text, too much of it, a call that fails, and drawing that is not an answer to WM_PAINT
    CHECK(repaint([&](HDC dc) { draw(dc, toner, 0, &plain, room); }).empty());
    for (const std::size_t n : {999, 1000, 4000, 4001}) {
        const std::wstring text(n, L'l');
        const auto drawn = repaint([&](HDC dc) { draw(dc, text.c_str(), -1, &plain, {0, 0, 590, 0}); });
        CHECK(drawn.size() == (n <= 4000) && (drawn.empty() || drawn[0].text == text));
        const std::size_t boxes = drawn.empty() ? 0 : drawn[0].boxes.size();
        if (n == 999)
            check(boxes <= n && boxes > n - (g_wine ? 20 : 1), "GDI+: " + std::to_string(boxes) + " boxes of 999", __LINE__);
        else if (n >= 4000 || !g_wine)
            CHECK(!boxes);
    }
    CHECK(repaint([&](HDC dc) {
        Graphics g(dc);
        const Font f(dc, g_font);
        const SolidBrush black(Color(0, 0, 0));
        g.DrawString(nullptr, 3, &f, room, &plain, &black);
    }).empty());
    forgetDrawing();
    const HDC outside = GetDC(g_window);
    SelectObject(outside, g_font);
    draw(outside, toner, -1, &plain, room);
    ReleaseDC(g_window, outside);
    CHECK(drawing().empty());

    if (g_wine)
        return;     // it ignores the direction
    for (const auto across : places)
        for (const wchar_t* text : {toner, L"\u05E9\u05DC\u05D5\u05DD 12"}) {
            StringFormat format(StringFormatFlagsDirectionRightToLeft);
            format.SetAlignment(across);
            ONE("GDI+ from right to left", {text, whole, 5, 1}, [&](HDC dc) { draw(dc, text, -1, &format, room); });
            ONE("GDI+ from right to left at a point", {text, anywhere, 5, 1}, [&](HDC dc) { draw(dc, text, -1, &format, {250, 30, 0, 0}); });
        }
}

// Chinese text and a font that has only pixels
void fonts()
{
    const HFONT usual = g_font;
    const RECT room{20, 30, 140, 130};
    RECT r = room;
    const wchar_t* chinese = L"\u6253\u5370\u673A\u91CC\u6CA1\u6709\u7EB8\u4E86";
    const wchar_t* mixed = L"\u6253\u5370\u673A\u91CC Office \u6CA1\u6709\u7EB8\u4E86";
    for (const wchar_t* face : {L"Microsoft YaHei UI", L"SimSun", L"Tahoma"}) {
        g_font = font(face, 24);
        ONE("Chinese, one line", {chinese, anywhere, 2, 1}, [&](HDC dc) { TextOutW(dc, 20, 30, chinese, 8); });
        CHECK(drawing()[0].boxes.empty());
        ONE("Chinese, two lines", {chinese, room, 4, 1, 2}, [&](HDC dc) { DrawTextW(dc, chinese, -1, &r, DT_WORDBREAK); });
        CHECK(drawing()[0].flags & insideWord);
        ONE("Chinese and Latin", {mixed, room, 4, 1, 3}, [&](HDC dc) { DrawTextW(dc, mixed, -1, &r, DT_WORDBREAK); });
        DeleteObject(g_font);
    }
    for (const wchar_t* face : {L"MS Sans Serif", L"System", L"Courier"}) {
        g_font = font(face, 13);
        ONE("bitmap font", {L"Toner Ag", anywhere, 2, 3}, [&](HDC dc) { TextOutW(dc, 20, 30, L"Toner Ag", 8); });
        DeleteObject(g_font);
    }
    g_font = usual;
}

// Large letters, so that a mistake about the space beside, above or below one of them is more than the tolerance.
// Where the letter U+1E80 is among them, their places are not asked for one by one, and only the ends of the text are known.
void largeLetters()
{
    const HFONT usual = g_font;
    const RECT room{20, 30, 380, 190};
    RECT r = room;
    g_font = font(L"Arial", 110);
    for (const wchar_t* text : {L"H\u1E80H", L"&H\u1E80H", L"O\u1E80L", L"\u1E80g", L"\u1E80HI   ", L"H&\u1E80H", L"&"}) {
        const std::size_t boxes = text[1] ? 0 : 1;
        for (const UINT how : {0u, UINT{DT_CENTER}, UINT{DT_RIGHT}, UINT{DT_VCENTER}, UINT{DT_BOTTOM}})
            if (text[1] || how != 0)
                ONE("large letters", {text, room, 1, 0, boxes}, [&](HDC dc) { DrawTextW(dc, text, -1, &r, DT_SINGLELINE | DT_NOPREFIX | how); });
        ONE("large letters at a point", {text, anywhere, 1, 0, boxes}, [&](HDC dc) { TextOutW(dc, 20, 30, text, lstrlenW(text)); });
    }
    // The mark of a shortcut letter takes no room, also when it comes first, and the line under the letter is not noted.
    const auto noted = [&](const wchar_t* text, UINT flags) {
        const auto drawn = repaint([&](HDC dc) { DrawTextW(dc, text, -1, &r, DT_SINGLELINE | flags); });
        return drawn.size() == 1 ? drawn[0].ink : RECT{};
    };
    const RECT plain = noted(L"H\u1E80H", DT_NOPREFIX);
    for (const wchar_t* text : {L"&H\u1E80H", L"H\u1E80&H", L"H\u1E80H  "}) {
        const RECT marked = noted(text, 0);
        check(EqualRect(&marked, &plain), "a mark: " + show(marked) + " instead of " + show(plain), __LINE__);
    }
    DeleteObject(g_font);
    // Two lines, where the ends of a line are not known
    g_font = font(L"Arial", 70);
    for (const wchar_t* text : {L"H\u1E80\nx", L"x\nH\u1E80"})
        ONE("two large lines", {text, room, 12, 0}, [&](HDC dc) { DrawTextW(dc, text, -1, &r, DT_NOPREFIX); });
    DeleteObject(g_font);
    g_font = usual;
}

void fields()
{
    const auto noted = [](DWORD style, const wchar_t* text, HFONT f) {
        const HWND field = CreateWindowExW(0, L"EDIT", text, WS_CHILD | style, 10, 10, 200, 30, g_window, nullptr, nullptr, nullptr);
        SendMessageW(field, WM_SETFONT, reinterpret_cast<WPARAM>(f), FALSE);
        forgetDrawing();
        measureField(field);
        const auto drawn = drawing();
        if (!drawn.empty() && f && *text > L' ' && !(style & ES_PASSWORD)) {
            UpdateWindow(field);
            const RECT ink = Pixels(field).ink();
            const int off = g_wine ? 1 : 0;
            check(std::abs(drawn[0].ink.top - ink.top) <= off && std::abs(drawn[0].ink.bottom - ink.bottom) <= off, "field: noted " + show(drawn[0].ink) + ", pixels " + show(ink), __LINE__);
        }
        CHECK(drawn.empty() || (drawn[0].window == field && drawn[0].text.empty() && drawn[0].room.right == 200 && drawn[0].ink.left == 0 && drawn[0].ink.right == 200 && drawn[0].placed));
        DestroyWindow(field);
        return drawn.empty() ? RECT{} : drawn[0].ink;
    };
    const RECT digit = noted(WS_VISIBLE, L"0", g_font), low = noted(WS_VISIBLE, L"gap", g_font);
    TEXTMETRICW metrics{};
    const HDC dc = GetDC(g_window);
    SelectObject(dc, g_font);
    GetTextMetricsW(dc, &metrics);
    ReleaseDC(g_window, dc);
    CHECK(digit.bottom > digit.top && digit.bottom - digit.top < metrics.tmHeight);
    CHECK(low.top > digit.top && low.bottom > digit.bottom);
    for (const RECT& r : {noted(WS_VISIBLE, L"", g_font), noted(WS_VISIBLE, L"   ", g_font), noted(WS_VISIBLE | ES_PASSWORD, L"gap", g_font)})
        CHECK(EqualRect(&r, &digit));
    CHECK(noted(WS_VISIBLE, L"0", nullptr).bottom > 0);
    const RECT none = noted(0, L"0", g_font), many = noted(WS_VISIBLE | ES_MULTILINE, L"0", g_font);
    CHECK(IsRectEmpty(&none) && IsRectEmpty(&many));
}

} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);
    CHECK(MH_Initialize() == MH_OK);
    watchDrawing();
    watchGdiPlus();
    watchGdiPlus();     // again, as the probe does before every look

    WNDCLASSW c{};
    c.lpfnWndProc = windowProc;
    c.hInstance = GetModuleHandleW(nullptr);
    c.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    c.lpszClassName = L"DrawTest";
    RegisterClassW(&c);
    g_font = font(L"Tahoma", 19);
    g_window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DrawTest", L"", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 40, 30, width, height, nullptr, nullptr, c.hInstance, nullptr);

    drawText();
    textOut();
    otherDirections();
    drawState();
    bitmaps();
    menuBar(0);
    menuBar(WS_EX_LAYOUTRTL);
    paintedAgain();
    partsPaintedAgain();
    plus();
    fonts();
    largeLetters();
    fields();
    std::printf("%d wrong\n", g_failed);
    return g_failed != 0;
}
