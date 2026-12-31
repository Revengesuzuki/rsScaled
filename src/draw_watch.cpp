#include "draw_watch.h"

#include "hook.h"

#ifdef _WIN64
#include "hde64.h"
#else
#include "hde32.h"
#endif

#include <algorithm>
#include <climits>
#include <cmath>
#include <numeric>
#include <type_traits>
#include <utility>

namespace {

std::vector<DrawnText> g_drawn;
SRWLOCK g_lock = SRWLOCK_INIT;

// A bitmap that a program draws into while no window is being painted. Which window it is for shows when it is copied.
struct Canvas {
    HGDIOBJ bitmap;
    bool copied;                    // the next text begins a new picture
    std::vector<DrawnText> texts;   // in pixels of the bitmap
};
std::vector<Canvas> g_canvases;     // behind g_lock
volatile long g_count = 0;
long g_order = 0;     // behind g_lock

// BeginPaint without its EndPaint yet
struct Painting {
    HWND window;
    HRGN region;    // what has to be painted, client coordinates, empty when it is not known
    long since;     // texts with a lower number are from before
};
thread_local std::vector<Painting> t_painting;
// DrawState that calls back for the drawing, sometimes with a bitmap that it copies to the window later
struct DrawingState {
    HWND window;
    POINT origin;   // client coordinates of the place that is 0,0 for the callback
};
thread_local DrawingState t_state{};
constexpr UINT longestText = 4000;          // longer ones are not looked at
thread_local int t_inside = 0;              // DrawText calls itself through other exports

decltype(&BeginPaint) realBeginPaint;
decltype(&EndPaint) realEndPaint;
decltype(&DrawTextW) realDrawTextW;
decltype(&DrawTextA) realDrawTextA;
decltype(&DrawTextExW) realDrawTextExW;
decltype(&DrawTextExA) realDrawTextExA;
decltype(&ExtTextOutW) realExtTextOutW;
decltype(&ExtTextOutA) realExtTextOutA;
decltype(&TextOutW) realTextOutW;
decltype(&TextOutA) realTextOutA;
decltype(&DrawStateW) realDrawStateW;
decltype(&BitBlt) realBitBlt;

// What the DrawText functions of Windows have in common. The labels and buttons of user32 call it without them.
using DrawTextCall = int __fastcall(HDC, LPCWSTR, int, LPRECT, UINT, LPDRAWTEXTPARAMS, UINT);
DrawTextCall* realDrawTextCall;

struct Inside {
    Inside() { ++t_inside; }
    ~Inside() { --t_inside; }
};

// A program may draw between a call that fails and the question why. The questions of the probe must not take the answer away.
class KeepError {
public:
    KeepError() : error_(GetLastError()) {}
    ~KeepError() { SetLastError(error_); }
    KeepError(const KeepError&) = delete;
    KeepError& operator=(const KeepError&) = delete;

private:
    DWORD error_;
};

// The DC of a window for Arabic or Hebrew counts from the right. Letters are not turned around.
bool mirrored(HDC dc)
{
    const DWORD layout = GetLayout(dc);
    return layout != GDI_ERROR && layout & LAYOUT_RTL;
}

// Some programs let y grow upwards. For them everything here is worked out with the other sign.
bool goesUp(HDC dc)
{
    POINT p[] = {{0, 0}, {0, 1000}};
    LPtoDP(dc, p, 2);
    return p[1].y < p[0].y;
}

void turn(RECT& r)
{
    r.top = -r.top;
    r.bottom = -r.bottom;
}

RECT pixelsOf(HDC dc, RECT r)
{
    LPtoDP(dc, reinterpret_cast<POINT*>(&r), 2);
    if (r.left > r.right) {
        std::swap(r.left, r.right);
        if (mirrored(dc))
            OffsetRect(&r, 1, 0);       // the first pixel of the one side is the last of the other
    }
    return r;
}

// The upper left corner of the client area on the screen, also when the window counts from the right
POINT cornerOf(HWND window)
{
    RECT client{};
    GetClientRect(window, &client);
    MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
    return {client.left, client.top};
}

bool readsFromRight(wchar_t c) { return (c >= 0x590 && c < 0x900) || (c >= 0xFB1D && c < 0xFE00) || (c >= 0xFE70 && c < 0xFEFF); }

// Where the text would be if nothing cut it, following the alignment flags of the call.
RECT inkOf(const RECT& room, SIZE need, UINT flags)
{
    RECT ink{room.left, room.top, room.left + need.cx, room.top + need.cy};
    if (flags & DT_CENTER)
        OffsetRect(&ink, (room.right - room.left - need.cx) / 2, 0);
    else if (flags & DT_RIGHT)
        OffsetRect(&ink, room.right - room.left - need.cx, 0);
    if (flags & DT_SINGLELINE) {
        if (flags & DT_VCENTER)
            OffsetRect(&ink, 0, (room.bottom - room.top - need.cy) / 2);
        else if (flags & DT_BOTTOM)
            OffsetRect(&ink, 0, room.bottom - room.top - need.cy);
    }
    return ink;
}

// A line box has empty space above the letters, and below them when there is no g or y.
// Cutting that away hides nothing, so the box is made as small as the letters of this text.
void shrinkToLetters(HDC dc, const std::wstring& text, const TEXTMETRICW& metrics, RECT& ink)
{
    const std::size_t last = text.find_last_not_of(L" \t\r\n");
    if (last == std::wstring::npos)
        return;
    SIZE spaces{};
    if (const int n = static_cast<int>(text.size() - last - 1); n > 0 && GetTextExtentPoint32W(dc, text.c_str() + last + 1, n, &spaces))
        ink.right = std::max(ink.left, ink.right - spaces.cx);

    const MAT2 same{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    // The width of a letter includes a little space on both sides. Only for one line, because it is not known
    // where the others end.
    if (ink.bottom - ink.top < metrics.tmHeight * 3 / 2) {
        GLYPHMETRICS left{}, right{};
        const bool turned = readsFromRight(text[0]);
        if (GetGlyphOutlineW(dc, text[turned ? last : 0], GGO_METRICS, &left, 0, nullptr, &same) != GDI_ERROR
            && GetGlyphOutlineW(dc, text[turned ? 0 : last], GGO_METRICS, &right, 0, nullptr, &same) != GDI_ERROR) {
            LONG before = std::max(0L, left.gmptGlyphOrigin.x);
            LONG after = std::max(0L, right.gmCellIncX - right.gmptGlyphOrigin.x - static_cast<LONG>(right.gmBlackBoxX));
            if (mirrored(dc))
                std::swap(before, after);
            if (ink.left + before < ink.right - after) {
                ink.left += before;
                ink.right -= after;
            }
        }
    }

    std::wstring letters = text.substr(0, last + 1);
    std::sort(letters.begin(), letters.end());
    letters.erase(std::unique(letters.begin(), letters.end()), letters.end());
    LONG above = LONG_MIN, below = LONG_MIN;
    for (const wchar_t c : letters) {
        if (c <= L' ')
            continue;
        GLYPHMETRICS glyph{};
        if (GetGlyphOutlineW(dc, c, GGO_METRICS, &glyph, 0, nullptr, &same) == GDI_ERROR) {
            // Bitmap fonts have no outlines. The space for accents is all that can be told about them.
            // One pixel less, because the rules take the height as exact.
            above = metrics.tmAscent - metrics.tmInternalLeading - 1;
            below = metrics.tmDescent - 1;
            break;
        }
        above = std::max(above, glyph.gmptGlyphOrigin.y);
        below = std::max(below, static_cast<LONG>(glyph.gmBlackBoxY) - glyph.gmptGlyphOrigin.y);
    }
    if (above == LONG_MIN)
        return;
    const LONG top = std::clamp(metrics.tmAscent - above, 0L, metrics.tmHeight / 2);
    const LONG bottom = std::clamp(metrics.tmDescent - below, 0L, metrics.tmHeight / 2);
    if (ink.top + top < ink.bottom - bottom) {
        ink.top += top;
        ink.bottom -= bottom;
    }
}

// The blank space that a call asks for on both sides of the text, as Windows Forms does. DrawText counts it as width.
struct Margins {
    LONG left = 0, right = 0;
};

Margins marginsOf(HDC dc, const DRAWTEXTPARAMS& params)
{
    if (!params.iLeftMargin && !params.iRightMargin)
        return {};
    // Asked for one side at a time, because the unit of the two numbers depends on the call.
    const auto width = [&](int left, int right) {
        DRAWTEXTPARAMS p = params;
        p.iLeftMargin = left;
        p.iRightMargin = right;
        wchar_t text[] = L"x";
        RECT r{};
        realDrawTextExW(dc, text, 1, &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX, &p);
        return r.right;
    };
    const LONG bare = width(0, 0);
    return {width(params.iLeftMargin, 0) - bare, width(0, params.iRightMargin) - bare};
}

// The text without the "&" that DrawText turns into an underline.
std::wstring withoutMarks(const std::wstring& text, UINT flags)
{
    if (flags & DT_NOPREFIX)
        return text;
    std::wstring out;
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] != L'&' || (++i < text.size()))
            out += text[i];
    return out;
}

// A box around each letter of one line that starts at this point. Nothing when the places of the letters are not
// certain: scripts that join letters or turn them around, bitmap fonts, tabs, or a width that does not add up. In a window
// that counts from the right, a number or a sign at the end of a text may change sides.
std::vector<RECT> lettersOf(HDC dc, const std::wstring& line, POINT at, LONG width, const TEXTMETRICW& metrics, const INT* advance = nullptr)
{
    const int n = static_cast<int>(line.size());
    if (n == 0 || n > 400 || std::any_of(line.begin(), line.end(), [](wchar_t c) { return c < L' ' || (c >= 0x590 && c < 0x2000) || c > 0x2BFF; }))
        return {};
    const bool fromRight = mirrored(dc);
    if (fromRight && (!IsCharAlphaW(line.front()) || !IsCharAlphaNumericW(line.back())))
        return {};
    std::vector<INT> ends(line.size());
    SIZE size{};
    if (advance)
        std::partial_sum(advance, advance + n, ends.begin());
    else if (!GetTextExtentExPointW(dc, line.c_str(), n, 0, nullptr, ends.data(), &size))
        return {};
    if (std::abs(ends.back() - width) > 1)
        return {};
    const MAT2 same{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    std::vector<RECT> letters;
    for (int i = 0; i < n; ++i) {
        GLYPHMETRICS glyph{};
        if (line[i] == L' ' || line[i] == 0xA0)
            continue;
        if (GetGlyphOutlineW(dc, line[i], GGO_METRICS, &glyph, 0, nullptr, &same) == GDI_ERROR)
            return {};
        const LONG x = at.x + (i ? ends[i - 1] : 0) + glyph.gmptGlyphOrigin.x, y = at.y + metrics.tmAscent - glyph.gmptGlyphOrigin.y;
        RECT box{x, y, x + static_cast<LONG>(glyph.gmBlackBoxX), y + static_cast<LONG>(glyph.gmBlackBoxY)};
        if (fromRight)
            box = {2 * at.x + width - box.right, box.top, 2 * at.x + width - box.left, box.bottom};
        letters.push_back(box);
    }
    return letters;
}

// Scripts without spaces, which are broken between any two letters.
bool breaksAnywhere(wchar_t c) { return c >= 0x2E80 && !(c >= 0xD800 && c < 0xE000); }

thread_local bool t_midWord = false;      // for the kept snapshot: a line starts inside a word

// With a box for every letter or line, the text needs no more than all of them. The size that Windows gives has spaces at
// both ends, and the lowest letter counts for the last line even if it is in another one.
void shrinkToBoxes(RECT& ink, const std::vector<RECT>& boxes)
{
    if (boxes.empty())
        return;
    RECT all = boxes[0];
    for (const RECT& b : boxes)
        all = {std::min(all.left, b.left), std::min(all.top, b.top), std::max(all.right, b.right), std::max(all.bottom, b.bottom)};
    IntersectRect(&all, &all, &ink);
    if (!IsRectEmpty(&all))
        ink = all;
}

// Finds out where DrawText starts new lines, by asking for the height of longer and shorter parts of the text.
// Gives a box for each letter, or for a whole line where that is not possible.
std::vector<RECT> linesOf(HDC dc, const std::wstring& text, const RECT& room, UINT flags, UINT align, DRAWTEXTPARAMS& params, const Margins& margins, const TEXTMETRICW& metrics, bool& complete)
{
    const LONG step = metrics.tmHeight + (flags & DT_EXTERNALLEADING ? metrics.tmExternalLeading : 0);
    // The line that the last of the first n letters is on
    const auto rowOf = [&](std::size_t n) {
        std::wstring part = text.substr(0, n);
        part.resize(n + 8);
        RECT r{0, 0, room.right - room.left, 0};
        return realDrawTextExW(dc, part.data(), static_cast<int>(n), &r, flags, &params) ? (std::abs(r.bottom) + step / 2) / step - 1 : 0;
    };
    struct Start {
        std::size_t at;
        LONG row;
    };
    std::vector<Start> starts = {{0, 0}};
    const std::size_t size = text.find_last_not_of(L" \r\n") + 1;
    const LONG last = rowOf(size);
    while (starts.back().row < last && starts.size() < 100) {
        std::size_t here = starts.back().at + 1, below = size;     // the first letter of the next line is the last of these
        while (here < below) {
            const std::size_t middle = (here + below) / 2;
            if (rowOf(middle) > starts.back().row)
                below = middle;
            else
                here = middle + 1;
        }
        const LONG row = rowOf(below);
        std::size_t at = text.find_first_not_of(L" \r\n", below - 1);
        // A word goes to the next line as a whole, unless it began this line.
        std::size_t word = at;
        while (word > starts.back().at && !breaksAnywhere(text[word]) && !breaksAnywhere(text[word - 1]) && !wcschr(L" \r\n", text[word - 1]))
            --word;
        if (word > starts.back().at)
            at = word;
        if (at <= starts.back().at || at >= size)
            break;
        if (!wcschr(L" \r\n", text[at - 1]))
            t_midWord = true;
        starts.push_back({at, row});
    }
    complete = starts.back().row == last;
    std::vector<RECT> boxes;
    for (std::size_t i = 0; i < starts.size(); ++i) {
        const auto [at, row] = starts[i];
        std::wstring line = text.substr(at, i + 1 < starts.size() ? starts[i + 1].at - at : std::wstring::npos);
        line.resize(line.find_last_not_of(L" \r\n") + 1);
        const int n = static_cast<int>(line.size());
        line.resize(n + 8);
        RECT r{};
        if (!n || !realDrawTextExW(dc, line.data(), n, &r, (flags & ~DT_WORDBREAK) | DT_SINGLELINE, &params))
            continue;
        line.resize(n);
        RECT box = inkOf(room, {r.right, metrics.tmHeight}, align & (DT_CENTER | DT_RIGHT));
        OffsetRect(&box, 0, row * step);
        box.left += margins.left;
        box.right -= margins.right;
        const auto letters = lettersOf(dc, withoutMarks(line, flags), {box.left, box.top}, box.right - box.left, metrics);
        boxes.insert(boxes.end(), letters.begin(), letters.end());
        if (letters.empty()) {
            shrinkToLetters(dc, withoutMarks(line, flags), metrics, box);
            boxes.push_back(box);
        }
    }
    return boxes;
}

void moveText(DrawnText& d, LONG x, LONG y)
{
    OffsetRect(&d.room, x, y);
    OffsetRect(&d.ink, x, y);
    for (RECT& box : d.boxes)
        OffsetRect(&box, x, y);
}

// A program that draws the items of its menu bar itself gets their places, counted from the corner of the window. In a
// mirrored window that is the right one. The answer is the same place in client coordinates, counted from the left.
bool inMenuBar(HWND window, const RECT& room, RECT& item)
{
    const HMENU menu = GetWindowLongW(window, GWL_STYLE) & WS_CHILD ? nullptr : GetMenu(window);
    RECT frame{};
    if (!menu || !GetWindowRect(window, &frame))
        return false;
    const bool fromRight = GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_LAYOUTRTL;
    const POINT client = cornerOf(window);
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        MENUITEMINFOW info{};
        info.cbSize = sizeof info;
        info.fMask = MIIM_FTYPE;
        if (!GetMenuItemInfoW(menu, i, TRUE, &info) || !(info.fType & MFT_OWNERDRAW) || !GetMenuItemRect(window, menu, i, &item))
            continue;
        const RECT given{fromRight ? frame.right - item.right : item.left - frame.left, item.top - frame.top,
            fromRight ? frame.right - item.left : item.right - frame.left, item.bottom - frame.top};
        OffsetRect(&item, -client.x, -client.y);
        if (EqualRect(&given, &room))
            return true;
    }
    return false;
}

// Turns pixels of the DC into client coordinates, and says whether that was possible. The room is the one of the call.
void place(HDC dc, DrawnText& d, const RECT& room)
{
    if (WindowFromDC(dc)) {
        POINT origin{};
        GetDCOrgEx(dc, &origin);
        const POINT client = cornerOf(d.window);
        moveText(d, origin.x - client.x, origin.y - client.y);
        d.placed = true;
        return;
    }
    if (t_state.window) {
        moveText(d, t_state.origin.x, t_state.origin.y);
        d.placed = true;
        return;
    }
    RECT item{};
    if (inMenuBar(d.window, room, item)) {
        moveText(d, item.left - d.room.left, item.top - d.room.top);
        d.placed = true;
        return;
    }
    // A back buffer as large as the client area uses the same coordinates. A smaller one could belong anywhere.
    BITMAP b{};
    RECT client{};
    GetClientRect(d.window, &client);
    d.placed = GetObjectW(GetCurrentObject(dc, OBJ_BITMAP), sizeof b, &b) && b.bmWidth >= client.right && b.bmHeight >= client.bottom;
    // One that counts from the right starts at its own right edge, and is copied to the right edge of the window.
    if (d.placed && mirrored(dc) && GetWindowLongW(d.window, GWL_EXSTYLE) & WS_EX_LAYOUTRTL)
        moveText(d, client.right - b.bmWidth, 0);
}

HWND windowOf(HDC dc)
{
    if (const HWND window = WindowFromDC(dc))
        return window;
    return t_state.window ? t_state.window : t_painting.empty() ? nullptr : t_painting.back().window;
}

// Two texts that lie on each other in the same rectangle cannot be read, so the later one has taken the place of the other.
bool replaces(const DrawnText& now, const DrawnText& old)
{
    RECT both{};
    if (now.window != old.window || !EqualRect(&now.room, &old.room) || now.text == old.text || !IntersectRect(&both, &now.ink, &old.ink))
        return false;
    const auto half = [](LONG shared, LONG a, LONG b) { return 2 * shared > std::min(a, b); };
    return half(both.right - both.left, now.ink.right - now.ink.left, old.ink.right - old.ink.left)
        && half(both.bottom - both.top, now.ink.bottom - now.ink.top, old.ink.bottom - old.ink.top);
}

// Call it while holding the lock.
void insert(DrawnText&& d)
{
    d.order = ++g_order;
    if (!d.text.empty())
        std::erase_if(g_drawn, [&](const DrawnText& x) { return replaces(d, x); });
    const auto same = std::find_if(g_drawn.begin(), g_drawn.end(), [&](const DrawnText& x) {
        return x.window == d.window && x.text == d.text && x.room.left == d.room.left && x.room.top == d.room.top;
    });
    if (same != g_drawn.end())
        *same = std::move(d);
    else if (g_drawn.size() < 20000)
        g_drawn.push_back(std::move(d));
}

void keep(DrawnText&& d)
{
    AcquireSRWLockExclusive(&g_lock);
    insert(std::move(d));
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedIncrement(&g_count);
}

// The text goes to its window, or stays with the bitmap until that is copied to one.
void settle(HDC dc, DrawnText&& d)
{
    const bool up = goesUp(dc);
    const RECT room = d.room;
    const auto pixels = [&](RECT& r) {
        if (up)
            turn(r);
        r = pixelsOf(dc, r);
    };
    pixels(d.room);
    pixels(d.ink);
    std::for_each(d.boxes.begin(), d.boxes.end(), pixels);
    if (d.window) {
        place(dc, d, room);
        keep(std::move(d));
        return;
    }
    const HGDIOBJ bitmap = GetCurrentObject(dc, OBJ_BITMAP);
    AcquireSRWLockExclusive(&g_lock);
    auto canvas = std::find_if(g_canvases.begin(), g_canvases.end(), [&](const Canvas& c) { return c.bitmap == bitmap; });
    if (canvas == g_canvases.end()) {
        if (g_canvases.size() == 100)
            g_canvases.erase(g_canvases.begin());
        canvas = g_canvases.insert(g_canvases.end(), {bitmap, false, {}});
    }
    if (std::exchange(canvas->copied, false))
        canvas->texts.clear();
    if (canvas->texts.size() < 2000)
        canvas->texts.push_back(std::move(d));
    ReleaseSRWLockExclusive(&g_lock);
}

// A part of a bitmap is copied to a window and takes the place of everything that was there.
void copied(HDC to, int x, int y, int width, int height, HDC from, int fromX, int fromY)
{
    const KeepError error;
    const HWND window = WindowFromDC(to);
    if (!window || GetObjectType(from) != OBJ_MEMDC)
        return;
    const HGDIOBJ bitmap = GetCurrentObject(from, OBJ_BITMAP);
    RECT target = pixelsOf(to, {x, y, x + width, y + height});
    const RECT source = pixelsOf(from, {fromX, fromY, fromX + width, fromY + height});
    POINT origin{};
    GetDCOrgEx(to, &origin);
    const POINT client = cornerOf(window);
    OffsetRect(&target, origin.x - client.x, origin.y - client.y);

    AcquireSRWLockExclusive(&g_lock);
    const auto canvas = std::find_if(g_canvases.begin(), g_canvases.end(), [&](const Canvas& c) { return c.bitmap == bitmap; });
    bool news = false;
    if (canvas != g_canvases.end()) {
        canvas->copied = true;
        std::vector<DrawnText> texts;
        for (DrawnText d : canvas->texts) {
            moveText(d, target.left - source.left, target.top - source.top);
            RECT both{};
            if (!IntersectRect(&both, &d.ink, &target))
                continue;
            d.window = window;
            d.placed = true;
            d.flags |= 0x80000000;  // no meaning in Windows, tells in a kept snapshot where the text came from
            texts.push_back(std::move(d));
        }
        const long before = g_order;
        for (DrawnText& d : texts) {
            news |= std::none_of(g_drawn.begin(), g_drawn.end(), [&](const DrawnText& o) { return o.window == window && o.text == d.text && EqualRect(&o.ink, &d.ink); });
            insert(std::move(d));
        }
        std::erase_if(g_drawn, [&](const DrawnText& o) {
            RECT both{};
            return o.window == window && o.order <= before && !o.text.empty() && o.placed && IntersectRect(&both, &o.ink, &target) && EqualRect(&both, &o.ink);
        });
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (news)
        InterlockedIncrement(&g_count);
}

// What a window draws replaces everything that was there in the painted region.
void forgetBelow(const Painting& p)
{
    RECT client{};
    GetClientRect(p.window, &client);
    // The region never has what sticks out of a container.
    RECT visible = client;
    for (HWND w = p.window; GetWindowLongW(w, GWL_STYLE) & WS_CHILD && (w = GetParent(w)) != nullptr;) {
        RECT around{};
        GetClientRect(w, &around);
        MapWindowPoints(w, p.window, reinterpret_cast<POINT*>(&around), 2);
        IntersectRect(&visible, &visible, &around);
    }
    const bool fromRight = GetWindowLongW(p.window, GWL_EXSTYLE) & WS_EX_LAYOUTRTL;
    AcquireSRWLockExclusive(&g_lock);
    std::erase_if(g_drawn, [&](const DrawnText& x) {
        if (x.window != p.window || x.order > p.since || x.text.empty())
            return false;
        // Nothing of it is in the window when that was larger before.
        RECT r = x.ink;
        if (fromRight)      // and so does the region
            r = {client.right - r.right, r.top, client.right - r.left, r.bottom};
        if (!x.placed)
            r = visible;
        else if (!IntersectRect(&r, &r, &client))
            return true;
        else
            IntersectRect(&r, &r, &visible);
        InflateRect(&r, -1, -1);
        return r.right > r.left && r.bottom > r.top && PtInRegion(p.region, r.left, r.top) && PtInRegion(p.region, r.right - 1, r.top)
            && PtInRegion(p.region, r.left, r.bottom - 1) && PtInRegion(p.region, r.right - 1, r.bottom - 1);
    });
    ReleaseSRWLockExclusive(&g_lock);
}

void note(HDC dc, const std::wstring& text, const RECT* room, UINT flags, const DRAWTEXTPARAMS* params)
{
    const KeepError error;
    if (t_inside || !room || (flags & DT_CALCRECT) || text.empty() || text.size() > longestText)
        return;
    const HWND window = windowOf(dc);
    if (!window && GetObjectType(dc) != OBJ_MEMDC)
        return;

    const Inside inside;
    DRAWTEXTPARAMS p{};
    if (params)
        p = *params;
    p.cbSize = sizeof p;
    // Ask for the size of the whole text: no "...", no alignment, and room for what Windows may append.
    constexpr UINT leaveOut = DT_END_ELLIPSIS | DT_WORD_ELLIPSIS | DT_PATH_ELLIPSIS | DT_MODIFYSTRING | DT_CENTER | DT_RIGHT | DT_VCENTER | DT_BOTTOM;
    std::wstring buffer = text;
    buffer.resize(text.size() + 8);
    RECT size = *room, asked = *room;
    if (goesUp(dc))
        turn(asked);
    if (!realDrawTextExW(dc, buffer.data(), static_cast<int>(text.size()), &size, (flags & ~leaveOut) | DT_CALCRECT, &p))
        return;

    TEXTMETRICW metrics{};
    // The height can be 0, when the program counts in units larger than a letter. Then nothing can be told about lines.
    if (!GetTextMetricsW(dc, &metrics) || metrics.tmHeight <= 0)
        return;
    const LONG high = std::abs(size.bottom - size.top);
    DrawnText d{window, asked, inkOf(asked, {size.right - size.left, high}, flags), flags, false, text};
    const Margins margins = marginsOf(dc, p);
    bool complete = true;
    d.ink.left += margins.left;
    d.ink.right -= margins.right;
    if (high < metrics.tmHeight * 3 / 2) {
        d.flags |= DT_SINGLELINE;   // also when the call would have allowed more
        d.boxes = lettersOf(dc, withoutMarks(text, flags), {d.ink.left, d.ink.top}, d.ink.right - d.ink.left, metrics);
    } else if (text.size() < 1000) {
        t_midWord = false;
        d.boxes = linesOf(dc, text, asked, (flags & ~leaveOut) | DT_CALCRECT, flags, p, margins, metrics, complete);
        if (t_midWord)
            d.flags |= 0x20000000;      // no meaning in Windows, tells in a kept snapshot that a line starts inside a word
    }
    shrinkToLetters(dc, withoutMarks(text, flags), metrics, d.ink);
    if (complete)
        shrinkToBoxes(d.ink, d.boxes);
    // With this flag, which Windows Forms uses, a line below the first one is drawn only when there is room for all of it.
    if (flags & DT_EDITCONTROL && !(d.flags & (DT_SINGLELINE | DT_NOCLIP)) && !d.boxes.empty()) {
        const LONG lowest = std::max_element(d.boxes.begin(), d.boxes.end(), [](const RECT& a, const RECT& b) { return a.bottom < b.bottom; })->bottom;
        const LONG step = metrics.tmHeight + (flags & DT_EXTERNALLEADING ? metrics.tmExternalLeading : 0);
        const LONG end = asked.top + (lowest - asked.top - 1) / step * step + metrics.tmHeight;
        if (end > asked.bottom)
            d.ink.bottom = std::max(d.ink.bottom, end);
    }
    settle(dc, std::move(d));
}

// TextOut and ExtTextOut draw one line at a point. Only a clip rectangle or the window itself cuts it.
// The caption is the text as the program gave it, when that has marks for a shortcut letter.
void noteLine(HDC dc, int x, int y, UINT options, const RECT* clip, const std::wstring& text, const INT* advance, const std::wstring& caption = {})
{
    const KeepError error;
    if (t_inside || (options & (ETO_GLYPH_INDEX | ETO_PDY)) || text.size() > longestText
        || std::all_of(text.begin(), text.end(), [](wchar_t c) { return c == L' '; }))
        return;
    const HWND window = windowOf(dc);
    if (!window && GetObjectType(dc) != OBJ_MEMDC)
        return;
    const Inside inside;
    SIZE size{};
    if (!GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size))
        return;
    if (advance)
        size.cx = std::accumulate(advance, advance + text.size(), 0L);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    const UINT align = GetTextAlign(dc);
    POINT at{x, y};
    if (align & TA_UPDATECP)
        GetCurrentPositionEx(dc, &at);
    const bool up = goesUp(dc);
    if (up)
        at.y = -at.y;
    if ((align & TA_CENTER) == TA_CENTER)
        at.x -= size.cx / 2;
    else if (align & TA_RIGHT)
        at.x -= size.cx;
    if ((align & TA_BASELINE) == TA_BASELINE)
        at.y -= metrics.tmAscent;
    else if (align & TA_BOTTOM)
        at.y -= size.cy;
    RECT ink{at.x, at.y, at.x + size.cx, at.y + size.cy};
    const auto letters = lettersOf(dc, text, at, size.cx, metrics, advance);
    shrinkToLetters(dc, text, metrics, ink);
    shrinkToBoxes(ink, letters);
    const bool clipped = clip && (options & ETO_CLIPPED);
    RECT room = clipped ? *clip : ink;
    if (clipped && up)
        turn(room);
    DrawnText d{window, room, ink, static_cast<UINT>(clipped ? DT_SINGLELINE : DT_SINGLELINE | DT_NOCLIP), false,
        caption.empty() ? text : caption, letters};
    settle(dc, std::move(d));
}

// The few GDI+ functions that are needed, declared by hand. Every handle is an opaque pointer.
struct RectF {
    float x, y, width, height;
};
struct PointF {
    float x, y;
};
using DrawStringCall = int WINAPI(void*, const wchar_t*, int, const void*, const RectF*, const void*, const void*);
DrawStringCall* realGdipDrawString;

struct GdiPlus {
    int(WINAPI* measure)(void*, const wchar_t*, int, const void*, const RectF*, const void*, RectF*, int*, int*);
    int(WINAPI* transform)(void*, int, int, PointF*, int);
    int(WINAPI* fontHeight)(const void*, const void*, float*);
    int(WINAPI* createFormat)(int, WORD, void**);
    int(WINAPI* cloneFormat)(const void*, void**);
    int(WINAPI* deleteFormat)(void*);
    int(WINAPI* getFlags)(const void*, int*);
    int(WINAPI* setFlags)(void*, int);
    int(WINAPI* getAlign)(const void*, int*);
    int(WINAPI* setAlign)(void*, int);
    int(WINAPI* getLineAlign)(const void*, int*);
    int(WINAPI* setLineAlign)(void*, int);
    int(WINAPI* getTrimming)(const void*, int*);
    int(WINAPI* setTrimming)(void*, int);
    int(WINAPI* getFamily)(const void*, void**);
    int(WINAPI* getStyle)(const void*, int*);
    int(WINAPI* emHeight)(const void*, int, UINT16*);
    int(WINAPI* lineSpacing)(const void*, int, UINT16*);
    int(WINAPI* createPath)(int, void**);
    int(WINAPI* deletePath)(void*);
    int(WINAPI* addString)(void*, const wchar_t*, int, const void*, int, float, const RectF*, const void*);
    int(WINAPI* flatten)(void*, void*, float);
    int(WINAPI* countPoints)(void*, int*);
    int(WINAPI* getPoints)(void*, PointF*, int);
    int(WINAPI* getTypes)(void*, BYTE*, int);

    bool load(HMODULE m)
    {
        const auto get = [&](auto& f, const char* name) {
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(reinterpret_cast<void*>(GetProcAddress(m, name)));
            return f != nullptr;
        };
        return get(measure, "GdipMeasureString") && get(transform, "GdipTransformPoints") && get(fontHeight, "GdipGetFontHeight")
            && get(createFormat, "GdipCreateStringFormat") && get(cloneFormat, "GdipCloneStringFormat") && get(deleteFormat, "GdipDeleteStringFormat")
            && get(getFlags, "GdipGetStringFormatFlags") && get(setFlags, "GdipSetStringFormatFlags") && get(getAlign, "GdipGetStringFormatAlign")
            && get(setAlign, "GdipSetStringFormatAlign") && get(getLineAlign, "GdipGetStringFormatLineAlign")
            && get(setLineAlign, "GdipSetStringFormatLineAlign") && get(getTrimming, "GdipGetStringFormatTrimming")
            && get(setTrimming, "GdipSetStringFormatTrimming") && get(getFamily, "GdipGetFamily")
            && get(getStyle, "GdipGetFontStyle") && get(emHeight, "GdipGetEmHeight") && get(lineSpacing, "GdipGetLineSpacing")
            && get(createPath, "GdipCreatePath") && get(deletePath, "GdipDeletePath") && get(addString, "GdipAddPathString")
            && get(flatten, "GdipFlattenPath") && get(countPoints, "GdipGetPointCount") && get(getPoints, "GdipGetPathPoints")
            && get(getTypes, "GdipGetPathTypes");
    }
} g_plus;

constexpr int worldUnits = 0, devicePixels = 2;     // of GDI+

// A box around each closed line of the outlines that GDI+ would fill for this text, in pixels. A pixel that is only
// partly inside does not count, because the outlines are not fitted to the pixels as the drawn letters are.
std::vector<RECT> outlinesOf(void* graphics, const std::wstring& text, const void* font, float line, const RectF& room, const void* format)
{
    std::vector<RECT> boxes;
    void *family = nullptr, *path = nullptr;
    int style = 0, n = 0;
    UINT16 em = 0, spacing = 0;
    if (g_plus.getFamily(font, &family) == 0 && g_plus.getStyle(font, &style) == 0 && g_plus.emHeight(family, style, &em) == 0
        && g_plus.lineSpacing(family, style, &spacing) == 0 && spacing && g_plus.createPath(0, &path) == 0
        && g_plus.addString(path, text.c_str(), static_cast<int>(text.size()), family, style, line * em / spacing, &room, format) == 0
        && g_plus.flatten(path, nullptr, 0.25f) == 0 && g_plus.countPoints(path, &n) == 0 && n > 0) {
        std::vector<PointF> points(n);
        std::vector<BYTE> types(n);
        if (g_plus.getPoints(path, points.data(), n) == 0 && g_plus.getTypes(path, types.data(), n) == 0
            && g_plus.transform(graphics, devicePixels, worldUnits, points.data(), n) == 0) {
            for (int i = 0; i < n;) {
                PointF low = points[i], high = low;
                for (++i; i < n && (types[i] & 7) != 0; ++i) {
                    low = {std::min(low.x, points[i].x), std::min(low.y, points[i].y)};
                    high = {std::max(high.x, points[i].x), std::max(high.y, points[i].y)};
                }
                RECT box{std::lround(std::ceil(low.x)), std::lround(std::ceil(low.y)), std::lround(std::floor(high.x)), std::lround(std::floor(high.y))};
                box.right = std::max(box.right, box.left + 1);
                box.bottom = std::max(box.bottom, box.top + 1);
                // The hole of an "o" lies in the box before it.
                if (boxes.empty() || box.left < boxes.back().left || box.top < boxes.back().top || box.right > boxes.back().right || box.bottom > boxes.back().bottom)
                    boxes.push_back(box);
            }
        }
    }
    if (path)
        g_plus.deletePath(path);
    // The family is not deleted. It belongs to the font, and with a font that only this program knows, that would end it.
    return boxes;
}

void notePlus(void* graphics, const wchar_t* s, int n, const void* font, const RectF* layout, const void* format)
{
    const KeepError error;
    constexpr int rightToLeft = 0x1, vertical = 0x2, noWrap = 0x1000, lineLimit = 0x2000, noClip = 0x4000;
    // GDI+ does not tell which window it draws to, so this only works while a window is being painted.
    if (t_inside || !s || !layout || t_painting.empty() || n < -1 || n > static_cast<int>(longestText))
        return;
    for (const float side : {layout->x, layout->y, layout->width, layout->height})
        if (!std::isfinite(side))
            return;
    const std::wstring text = n < 0 ? std::wstring(s) : std::wstring(s, n);
    if (text.empty() || text.size() > longestText)
        return;
    const Inside inside;
    void* plain = nullptr;
    int flags = 0, align = 0, lineAlign = 0, trimming = 0;
    if ((format ? g_plus.cloneFormat(format, &plain) : g_plus.createFormat(0, 0, &plain)) != 0)
        return;
    g_plus.getFlags(plain, &flags);
    g_plus.getAlign(plain, &align);
    g_plus.getLineAlign(plain, &lineAlign);
    g_plus.getTrimming(plain, &trimming);
    g_plus.setFlags(plain, flags & ~lineLimit);
    g_plus.setAlign(plain, 0);
    g_plus.setLineAlign(plain, 0);
    g_plus.setTrimming(plain, 0);

    // A width or height of 0 means that there is no limit in that direction.
    const bool wide = layout->width <= 0, high = layout->height <= 0;
    const RectF unlimited{0, 0, wide || flags & noWrap ? 0 : layout->width, 0};
    RectF need{};
    float line = 0;
    int fitted = 0, lines = 0;
    const bool measured = g_plus.measure(graphics, text.c_str(), static_cast<int>(text.size()), font, &unlimited, plain, &need, &fitted, &lines) == 0
        && g_plus.fontHeight(font, graphics, &line) == 0;
    if (!measured || flags & vertical) {
        g_plus.deleteFormat(plain);
        return;
    }

    const int asked = align;
    if (flags & rightToLeft && align != 1)
        align = 2 - align;
    // The measured width has a margin of a sixth of the font size on both sides, where nothing is drawn.
    // Above and below the letters there is some space too, unless whole lines are left out.
    const float margin = std::min(line / 8, need.width / 4);
    const float above = flags & lineLimit ? 0 : line * 0.15f, below = flags & lineLimit ? 0 : line * 0.05f;
    const auto shift = [](int a, float room, float size) { return a == 1 ? (room - size) / 2 : a == 2 ? room - size : 0; };
    const float x = layout->x + shift(align, wide ? 0 : layout->width, need.width), y = layout->y + shift(lineAlign, high ? 0 : layout->height, need.height);
    PointF p[] = {{wide ? x : layout->x, high ? y : layout->y}, {wide ? x + need.width : layout->x + layout->width, high ? y + need.height : layout->y + layout->height},
        {x + margin, y + above}, {x + need.width - margin, y + need.height - below}, {0, 0}, {1000, 0}};
    // Without a limit for the width, the text is placed at one point: its start, its middle or its end.
    const bool atPoint = wide || flags & noWrap;
    const RectF from{layout->x + (atPoint && !wide ? shift(align, layout->width, 0) : 0), y, atPoint ? 0 : layout->width, 0};
    g_plus.setAlign(plain, asked);
    auto letters = outlinesOf(graphics, text, font, line, from, plain);
    g_plus.deleteFormat(plain);
    if (g_plus.transform(graphics, devicePixels, worldUnits, p, 6) != 0 || std::abs(p[5].y - p[4].y) > 1 || p[5].x <= p[4].x)
        return;     // turned text
    const auto rect = [](PointF a, PointF b) {
        return RECT{std::lround(a.x), std::lround(a.y), std::lround(b.x), std::lround(b.y)};
    };
    DrawnText d{t_painting.back().window, rect(p[0], p[1]), rect(p[2], p[3]), 0, true, text};
    if (!letters.empty() && !(flags & lineLimit)) {
        d.ink.top = d.ink.bottom = letters[0].top;
        for (const RECT& box : letters) {
            d.ink.top = std::min(d.ink.top, box.top);
            d.ink.bottom = std::max(d.ink.bottom, box.bottom);
        }
    } else if (d.ink.bottom - d.ink.top > 4) {
        InflateRect(&d.ink, 0, -1);     // this height is an estimate, and the rules take it as exact
    }
    // The outlines of a long line can end some pixels beside the measured text.
    std::erase_if(letters, [&](RECT& box) {
        box.left = std::max(box.left, d.ink.left);
        box.right = std::min(box.right, d.ink.right);
        return box.left >= box.right;
    });
    if (letters.size() < 1000)
        d.boxes = std::move(letters);
    if (trimming >= 3)
        d.flags |= DT_END_ELLIPSIS;
    if (lines == 1)
        d.flags |= DT_SINGLELINE;
    if (flags & noClip || (wide && high))
        d.flags |= DT_NOCLIP;
    d.flags |= 0x40000000;      // no meaning in Windows, tells in a kept snapshot that GDI+ drew it
    keep(std::move(d));
}

int WINAPI watchGdipDrawString(void* graphics, const wchar_t* s, int n, const void* font, const RectF* layout, const void* format, const void* brush)
{
    notePlus(graphics, s, n, font, layout, format);
    const Inside inside;
    return realGdipDrawString(graphics, s, n, font, layout, format, brush);
}

// With -1 the text ends with a zero. Windows refuses other numbers below 0, and some that are too large, without reading the
// text. So it is not read here either. Nothing that long is looked at anyway.
bool wrongLength(int n) { return n < -1 || n > static_cast<int>(longestText); }

std::wstring wide(const char* s, int n)
{
    if (!s || n == 0 || wrongLength(n))
        return {};
    const KeepError error;
    const int size = MultiByteToWideChar(CP_ACP, 0, s, n, nullptr, 0);
    std::wstring w(std::max(size, 0), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s, n, w.data(), size);
    if (n < 0 && !w.empty())
        w.pop_back();
    return w;
}

std::wstring wide(const wchar_t* s, int n) { return !s || wrongLength(n) ? std::wstring() : n < 0 ? std::wstring(s) : std::wstring(s, n); }

HDC WINAPI watchBeginPaint(HWND window, PAINTSTRUCT* p)
{
    Painting now{window, nullptr, 0};
    {
        const KeepError error;
        now.region = CreateRectRgn(0, 0, 0, 0);
        const int kind = GetUpdateRgn(window, now.region, FALSE);
        if (kind != SIMPLEREGION && kind != COMPLEXREGION)
            DeleteObject(std::exchange(now.region, nullptr));
        AcquireSRWLockShared(&g_lock);
        now.since = g_order;
        ReleaseSRWLockShared(&g_lock);
    }
    t_painting.push_back(now);
    const HDC dc = realBeginPaint(window, p);
    if (!dc) {      // no such window, so there is nothing to end later
        const KeepError error;
        t_painting.pop_back();
        if (now.region)
            DeleteObject(now.region);
    }
    return dc;
}

BOOL WINAPI watchEndPaint(HWND window, const PAINTSTRUCT* p)
{
    if (!t_painting.empty()) {
        const KeepError error;
        const Painting done = t_painting.back();
        t_painting.pop_back();
        if (done.region) {
            if (done.window == window)
                forgetBelow(done);
            DeleteObject(done.region);
        }
    }
    return realEndPaint(window, p);
}

// Here the width of a tab is a part of the flags, in place of four others. DrawTextEx takes it separately.
void note(HDC dc, const std::wstring& text, const RECT* room, UINT flags)
{
    const DRAWTEXTPARAMS tabs{sizeof tabs, static_cast<int>(flags >> 8 & 0xFF), 0, 0, 0};
    if (flags & DT_TABSTOP)
        note(dc, text, room, flags & ~0xFF00u, &tabs);
    else
        note(dc, text, room, flags, nullptr);
}

int WINAPI watchDrawTextW(HDC dc, LPCWSTR s, int n, LPRECT r, UINT f)
{
    note(dc, wide(s, n), r, f);
    const Inside inside;
    return realDrawTextW(dc, s, n, r, f);
}

int WINAPI watchDrawTextA(HDC dc, LPCSTR s, int n, LPRECT r, UINT f)
{
    note(dc, wide(s, n), r, f);
    const Inside inside;
    return realDrawTextA(dc, s, n, r, f);
}

int WINAPI watchDrawTextExW(HDC dc, LPWSTR s, int n, LPRECT r, UINT f, LPDRAWTEXTPARAMS p)
{
    note(dc, wide(s, n), r, f, p);
    const Inside inside;
    return realDrawTextExW(dc, s, n, r, f, p);
}

int WINAPI watchDrawTextExA(HDC dc, LPSTR s, int n, LPRECT r, UINT f, LPDRAWTEXTPARAMS p)
{
    note(dc, wide(s, n), r, f, p);
    const Inside inside;
    return realDrawTextExA(dc, s, n, r, f, p);
}

BOOL WINAPI watchExtTextOutW(HDC dc, int x, int y, UINT options, const RECT* r, LPCWSTR s, UINT n, const INT* dx)
{
    if (!(options & ETO_GLYPH_INDEX) && n && n <= longestText)
        noteLine(dc, x, y, options, r, wide(s, static_cast<int>(n)), dx);
    const Inside inside;
    return realExtTextOutW(dc, x, y, options, r, s, n, dx);
}

BOOL WINAPI watchExtTextOutA(HDC dc, int x, int y, UINT options, const RECT* r, LPCSTR s, UINT n, const INT* dx)
{
    // The advances belong to bytes, so they are left out when some letters have more than one.
    if (!(options & ETO_GLYPH_INDEX) && n && n <= longestText) {
        const std::wstring text = wide(s, static_cast<int>(n));
        noteLine(dc, x, y, options, r, text, text.size() == n ? dx : nullptr);
    }
    const Inside inside;
    return realExtTextOutA(dc, x, y, options, r, s, n, dx);
}

BOOL WINAPI watchTextOutW(HDC dc, int x, int y, LPCWSTR s, int n)
{
    if (n > 0)
        noteLine(dc, x, y, 0, nullptr, wide(s, n), nullptr);
    const Inside inside;
    return realTextOutW(dc, x, y, s, n);
}

BOOL WINAPI watchTextOutA(HDC dc, int x, int y, LPCSTR s, int n)
{
    if (n > 0)
        noteLine(dc, x, y, 0, nullptr, wide(s, n), nullptr);
    const Inside inside;
    return realTextOutA(dc, x, y, s, n);
}

BOOL WINAPI watchBitBlt(HDC to, int x, int y, int width, int height, HDC from, int fromX, int fromY, DWORD how)
{
    const BOOL done = realBitBlt(to, x, y, width, height, from, fromX, fromY, how);
    if (done && !t_inside && from && (how & 0x00FFFFFF) == SRCCOPY)
        copied(to, x, y, width, height, from, fromX, fromY);
    return done;
}

int __fastcall watchDrawTextCall(HDC dc, LPCWSTR s, int n, LPRECT r, UINT f, LPDRAWTEXTPARAMS p, UINT charset)
{
    note(dc, wide(s, n), r, f, p);
    const Inside inside;
    return realDrawTextCall(dc, s, n, r, f, p, charset);
}

BOOL WINAPI watchDrawStateW(HDC dc, HBRUSH brush, DRAWSTATEPROC draw, LPARAM data, WPARAM size, int x, int y, int cx, int cy, UINT flags)
{
    const UINT type = flags & 0xF;
    if (type == DST_TEXT || type == DST_PREFIXTEXT) {
        // Here 0 says that the text ends with a zero, and -1 is a wrong length like any other below 0.
        const int length = static_cast<int>(size);
        const std::wstring text = length < 0 ? std::wstring() : wide(reinterpret_cast<const wchar_t*>(data), length ? length : -1);
        noteLine(dc, x, y, 0, nullptr, withoutMarks(text, type == DST_TEXT ? DT_NOPREFIX : 0), nullptr, text);
        const Inside inside;
        return realDrawStateW(dc, brush, draw, data, size, x, y, cx, cy, flags);
    }
    const DrawingState before = t_state;
    const DWORD error = GetLastError();
    if (const HWND window = WindowFromDC(dc)) {
        const RECT at = pixelsOf(dc, {x, y, x + cx, y + cy});
        POINT origin{};
        GetDCOrgEx(dc, &origin);
        const POINT client = cornerOf(window);
        t_state = {window, {origin.x + at.left - client.x, origin.y + at.top - client.y}};
    }
    SetLastError(error);
    const BOOL done = realDrawStateW(dc, brush, draw, data, size, x, y, cx, cy, flags);
    t_state = before;
    return done;
}

// The functions that this one calls directly, in the order of the code. Nothing when the code has an unknown form.
std::vector<void*> callsOf(void* function)
{
    std::vector<void*> calls;
    auto* at = static_cast<unsigned char*>(function);
    for (const auto* end = at + 400; at && at < end;) {
#ifdef _WIN64
        hde64s code;
        hde64_disasm(at, &code);
#else
        hde32s code;
        hde32_disasm(at, &code);
#endif
        if (code.flags & F_ERROR)
            return {};
        at += code.len;
        if (code.opcode == 0xE8)
            calls.push_back(at + static_cast<int>(code.imm.imm32));
        if (code.opcode == 0xC2 || code.opcode == 0xC3)
            break;
    }
    return calls;
}

// DrawTextExW does nothing but call the function that all of them share, and DrawTextW calls it too.
void* drawTextCall()
{
    const auto one = callsOf(exported(L"user32", "DrawTextExW")), other = callsOf(exported(L"user32", "DrawTextW"));
    return one.size() == 1 && std::find(other.begin(), other.end(), one[0]) != other.end() ? one[0] : nullptr;
}

} // namespace

void watchDrawing()
{
    void* const shared = drawTextCall();    // read before the hooks change the code
    hook(L"user32", "BeginPaint", &watchBeginPaint, realBeginPaint);
    hook(L"user32", "EndPaint", &watchEndPaint, realEndPaint);
    // The others measure with this one, so it has to be there first.
    if (!hook(L"user32", "DrawTextExW", &watchDrawTextExW, realDrawTextExW))
        return;
    hook(L"user32", "DrawTextW", &watchDrawTextW, realDrawTextW);
    hook(L"user32", "DrawTextA", &watchDrawTextA, realDrawTextA);
    hook(L"user32", "DrawTextExA", &watchDrawTextExA, realDrawTextExA);
    hook(L"gdi32", "ExtTextOutW", &watchExtTextOutW, realExtTextOutW);
    hook(L"gdi32", "ExtTextOutA", &watchExtTextOutA, realExtTextOutA);
    hook(L"gdi32", "TextOutW", &watchTextOutW, realTextOutW);
    hook(L"gdi32", "TextOutA", &watchTextOutA, realTextOutA);
    hook(L"user32", "DrawStateW", &watchDrawStateW, realDrawStateW);
    hook(L"gdi32", "BitBlt", &watchBitBlt, realBitBlt);
    hookAt(shared, &watchDrawTextCall, realDrawTextCall);
}

void watchGdiPlus()
{
    if (realGdipDrawString || !GetModuleHandleW(L"gdiplus.dll"))
        return;
    // The copy whose function is replaced. A program can have two, and the handles of one mean nothing to the other.
    const HMODULE m = LoadLibraryExW(L"gdiplus.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (m && g_plus.load(m))
        hook(L"gdiplus.dll", "GdipDrawString", &watchGdipDrawString, realGdipDrawString);
}

void measureField(HWND field)
{
    const LONG style = GetWindowLongW(field, GWL_STYLE);
    if (style & ES_MULTILINE || !IsWindowVisible(field))
        return;
    DWORD_PTR font = 0, length = 0;
    RECT line{}, client{};
    if (!SendMessageTimeoutW(field, WM_GETFONT, 0, 0, SMTO_ABORTIFHUNG, 500, &font)
        || !SendMessageTimeoutW(field, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&line), SMTO_ABORTIFHUNG, 500, nullptr))
        return;
    // A digit stands for what may be typed into an empty field, and for a password.
    std::wstring text(256, L'\0');
    if (style & ES_PASSWORD || !SendMessageTimeoutW(field, WM_GETTEXT, text.size(), reinterpret_cast<LPARAM>(text.data()), SMTO_ABORTIFHUNG, 500, &length))
        length = 0;
    text.resize(std::min<std::size_t>(length, text.size()));
    if (text.find_first_not_of(L' ') == std::wstring::npos)
        text = L"0";

    const Inside inside;
    GetClientRect(field, &client);
    const HDC dc = GetDC(field);
    const HGDIOBJ before = SelectObject(dc, font ? reinterpret_cast<HGDIOBJ>(font) : GetStockObject(SYSTEM_FONT));
    TEXTMETRICW metrics{};
    if (GetTextMetricsW(dc, &metrics)) {
        RECT ink{client.left, line.top, client.right, line.top + metrics.tmHeight};
        shrinkToLetters(dc, text, metrics, ink);
        ink.left = client.left;     // it scrolls sideways
        ink.right = client.right;
        keep({field, client, ink, DT_SINGLELINE, true, {}});
    }
    SelectObject(dc, before);
    ReleaseDC(field, dc);
}

void forgetDrawing()
{
    AcquireSRWLockExclusive(&g_lock);
    g_drawn.clear();
    ReleaseSRWLockExclusive(&g_lock);
}

std::vector<DrawnText> drawing()
{
    AcquireSRWLockShared(&g_lock);
    auto copy = g_drawn;
    ReleaseSRWLockShared(&g_lock);
    return copy;
}

long drawingCount() { return g_count; }
