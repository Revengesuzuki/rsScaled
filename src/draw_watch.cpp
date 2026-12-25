#include "draw_watch.h"

#include "hook.h"

#include <algorithm>

namespace {

std::vector<DrawnText> g_drawn;
SRWLOCK g_lock = SRWLOCK_INIT;
volatile long g_count = 0;

thread_local std::vector<HWND> t_painting;  // BeginPaint without its EndPaint yet
thread_local int t_inside = 0;              // DrawText calls itself through other exports

decltype(&BeginPaint) realBeginPaint;
decltype(&EndPaint) realEndPaint;
decltype(&DrawTextW) realDrawTextW;
decltype(&DrawTextA) realDrawTextA;
decltype(&DrawTextExW) realDrawTextExW;
decltype(&DrawTextExA) realDrawTextExA;

struct Inside {
    Inside() { ++t_inside; }
    ~Inside() { --t_inside; }
};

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

// Turns the coordinates of the call into client coordinates. False when that is not possible.
bool place(HDC dc, HWND window, RECT& room, RECT& ink)
{
    if (WindowFromDC(dc)) {
        POINT origin{}, client{};
        LPtoDP(dc, reinterpret_cast<POINT*>(&room), 2);
        LPtoDP(dc, reinterpret_cast<POINT*>(&ink), 2);
        GetDCOrgEx(dc, &origin);
        ClientToScreen(window, &client);
        OffsetRect(&room, origin.x - client.x, origin.y - client.y);
        OffsetRect(&ink, origin.x - client.x, origin.y - client.y);
        return true;
    }
    // A back buffer as large as the client area uses the same coordinates. A smaller one could belong anywhere.
    BITMAP b{};
    RECT client{};
    GetClientRect(window, &client);
    return GetObjectW(GetCurrentObject(dc, OBJ_BITMAP), sizeof b, &b) && b.bmWidth >= client.right && b.bmHeight >= client.bottom;
}

void note(HDC dc, const std::wstring& text, const RECT* room, UINT flags, const DRAWTEXTPARAMS* params)
{
    if (t_inside || !room || (flags & DT_CALCRECT) || text.empty() || text.size() > 4000)
        return;
    HWND window = WindowFromDC(dc);
    if (!window && !t_painting.empty())
        window = t_painting.back();
    if (!window)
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
    RECT size = *room;
    if (!realDrawTextExW(dc, buffer.data(), static_cast<int>(text.size()), &size, (flags & ~leaveOut) | DT_CALCRECT, &p))
        return;

    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    DrawnText d{window, *room, inkOf(*room, {size.right - size.left, size.bottom - size.top}, flags), metrics.tmHeight, flags, false, text};
    d.placed = place(dc, window, d.room, d.ink);

    AcquireSRWLockExclusive(&g_lock);
    const auto same = std::find_if(g_drawn.begin(), g_drawn.end(), [&](const DrawnText& x) {
        return x.window == window && x.text == text && x.room.left == d.room.left && x.room.top == d.room.top;
    });
    if (same != g_drawn.end())
        *same = std::move(d);
    else if (g_drawn.size() < 20000)
        g_drawn.push_back(std::move(d));
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedIncrement(&g_count);
}

std::wstring wide(const char* s, int n)
{
    if (!s || n == 0)
        return {};
    const int size = MultiByteToWideChar(CP_ACP, 0, s, n, nullptr, 0);
    std::wstring w(std::max(size, 0), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s, n, w.data(), size);
    if (n < 0 && !w.empty())
        w.pop_back();
    return w;
}

std::wstring wide(const wchar_t* s, int n) { return !s ? std::wstring() : n < 0 ? std::wstring(s) : std::wstring(s, n); }

HDC WINAPI watchBeginPaint(HWND window, PAINTSTRUCT* p)
{
    t_painting.push_back(window);
    return realBeginPaint(window, p);
}

BOOL WINAPI watchEndPaint(HWND window, const PAINTSTRUCT* p)
{
    if (!t_painting.empty())
        t_painting.pop_back();
    return realEndPaint(window, p);
}

int WINAPI watchDrawTextW(HDC dc, LPCWSTR s, int n, LPRECT r, UINT f)
{
    note(dc, wide(s, n), r, f, nullptr);
    const Inside inside;
    return realDrawTextW(dc, s, n, r, f);
}

int WINAPI watchDrawTextA(HDC dc, LPCSTR s, int n, LPRECT r, UINT f)
{
    note(dc, wide(s, n), r, f, nullptr);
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

} // namespace

void watchDrawing()
{
    hook(L"user32", "BeginPaint", &watchBeginPaint, realBeginPaint);
    hook(L"user32", "EndPaint", &watchEndPaint, realEndPaint);
    // The others measure with this one, so it has to be there first.
    if (!hook(L"user32", "DrawTextExW", &watchDrawTextExW, realDrawTextExW))
        return;
    hook(L"user32", "DrawTextW", &watchDrawTextW, realDrawTextW);
    hook(L"user32", "DrawTextA", &watchDrawTextA, realDrawTextA);
    hook(L"user32", "DrawTextExA", &watchDrawTextExA, realDrawTextExA);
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
