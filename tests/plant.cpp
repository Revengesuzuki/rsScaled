// plant <program.exe> <folder> [seed]: damages the layout of a program while rsscaled is looking at it.
// Waits until a program with that file name is started for the second time, which is the run at the higher scale.
// Then it makes controls smaller or moves them, and looks at the pixels to see whether anything was lost.
// planted.tsv has one line per damaged control, and tests/score.cpp compares it with what the rules found.
#include "picture.h"

#include "handle.h"
#include "utf8.h"

#include <commctrl.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr const char* kinds[] = {"narrow", "low", "covered", "outside", "overlap", "outside-control", "edit-low"};
enum Kind { narrow, low, covered, outside, overlap, outsideControl, editLow };
constexpr const char* amounts[] = {"small", "medium", "large"};

Rect from(const RECT& r) { return {static_cast<int>(r.left), static_cast<int>(r.top), static_cast<int>(r.right), static_cast<int>(r.bottom)}; }

bool same(const Rect& a, const Rect& b) { return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom; }

Rect frameOf(HWND w)
{
    RECT r{};
    GetWindowRect(w, &r);
    return from(r);
}

Rect clientOf(HWND w)
{
    RECT r{};
    GetClientRect(w, &r);
    MapWindowPoints(w, nullptr, reinterpret_cast<POINT*>(&r), 2);
    return from(r);
}

std::string classOf(HWND w)
{
    wchar_t name[256] = L"";
    GetClassNameW(w, name, 256);
    return plainClass(toUtf8(name));
}

std::string textOf(HWND w)
{
    wchar_t text[1000] = L"";
    DWORD_PTR n = 0;
    SendMessageTimeoutW(w, WM_GETTEXT, 1000, reinterpret_cast<LPARAM>(text), SMTO_ABORTIFHUNG, 500, &n);
    return toUtf8(text);
}

bool endsWith(const std::string& c, const char* name) { return c == name || c.ends_with("." + std::string(name)); }

bool isPushButton(HWND w)
{
    const LONG style = GetWindowLongW(w, GWL_STYLE), type = style & BS_TYPEMASK;
    const std::string c = classOf(w);
    return endsWith(c, "button") && (c != "button" || type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON || style & BS_PUSHLIKE);
}

bool showsText(HWND w)
{
    const LONG style = GetWindowLongW(w, GWL_STYLE), type = style & BS_TYPEMASK;
    const std::string c = classOf(w);
    if (c == "button")      // a split button has a line and an arrow beside its text, which would count as letters
        return type != BS_GROUPBOX && type != BS_OWNERDRAW && type != BS_SPLITBUTTON && type != BS_DEFSPLITBUTTON && !(style & (BS_ICON | BS_BITMAP | BS_RIGHTBUTTON)) && !textOf(w).empty();
    if (c == "static")
        return (style & SS_TYPEMASK) <= SS_RIGHT || (style & SS_TYPEMASK) == SS_SIMPLE || (style & SS_TYPEMASK) == SS_LEFTNOWORDWRAP;
    return (endsWith(c, "button") || endsWith(c, "static") || c == "syslink") && !textOf(w).empty();
}

bool isOneLineEdit(HWND w)
{
    return endsWith(classOf(w), "edit") && !(GetWindowLongW(w, GWL_STYLE) & ES_MULTILINE) && classOf(GetParent(w)) != "combobox";
}

bool takesInput(HWND w)
{
    const std::string c = classOf(w);
    const LONG type = GetWindowLongW(w, GWL_STYLE) & BS_TYPEMASK;
    if (c == "button")
        return type != BS_GROUPBOX;
    return endsWith(c, "button") || endsWith(c, "edit") || endsWith(c, "combobox") || endsWith(c, "listbox");
}

// The dark pixels of a text in one rectangle of a picture.
struct Ink {
    Rect box;
    int count = 0;
};

std::uint32_t at(const Picture& p, int x, int y) { return p.pixels[static_cast<std::size_t>(y) * p.width + x]; }

bool differ(std::uint32_t a, std::uint32_t b)
{
    for (int shift = 0; shift < 24; shift += 8)
        if (std::abs(static_cast<int>(a >> shift & 255) - static_cast<int>(b >> shift & 255)) > 60)
            return true;
    return false;
}

std::uint32_t backgroundOf(const Picture& p, const Rect& r)
{
    std::map<std::uint32_t, int> seen;
    for (int y = r.top; y < r.bottom; ++y)
        for (int x = r.left; x < r.right; ++x)
            ++seen[at(p, x, y)];
    std::uint32_t best = 0;
    int most = 0;
    for (const auto& [color, n] : seen)
        if (n > most) {
            best = color;
            most = n;
        }
    return best;
}

Ink inkIn(const Picture& p, Rect r, std::uint32_t background)
{
    r = intersect(r, {0, 0, p.width, p.height});
    Ink ink{{r.right, r.bottom, r.left, r.top}, 0};
    for (int y = r.top; y < r.bottom; ++y)
        for (int x = r.left; x < r.right; ++x)
            if (differ(at(p, x, y), background)) {
                ink.box = {std::min(ink.box.left, x), std::min(ink.box.top, y), std::max(ink.box.right, x + 1), std::max(ink.box.bottom, y + 1)};
                ++ink.count;
            }
    return ink;
}

struct Planted {
    HWND window{}, partner{};
    Kind kind{};
    int amount = 0;
    int cut = 0;            // pixels that should be lost
    Rect before, after;     // on the screen
    Rect partnerBefore;
    Ink ink;                // before, in the picture of the top-level window
    std::uint32_t background = 0;
    int lost = 0;           // pixels of the text that are gone, -1 when the program has put everything back
    std::string cls, text;
};

// The line under a letter that marks a shortcut key, and the dotted frame around the control with the focus, are no
// letters. Windows leaves them out when it is told that nobody uses the keyboard.
HWND withoutMarks(HWND top)
{
    SendMessageTimeoutW(top, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEACCEL | UISF_HIDEFOCUS), 0, SMTO_ABORTIFHUNG, 500, nullptr);
    RedrawWindow(top, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
    Sleep(200);
    return top;
}

class Planter {
public:
    Planter(HWND top, unsigned& random, const std::set<HWND>& handled) : top_(withoutMarks(top)), random_(random), handled_(handled), picture_(photograph(top))
    {
        origin_ = frameOf(top);
        unit_ = std::max(1, static_cast<int>(GetDpiForWindow(top)) / 48);
        collect(top);
    }

    std::vector<Planted> run()
    {
        if (picture_.empty())
            return {};
        for (const HWND w : list_) {
            if (handled_.contains(w) || touched_.contains(w) || crowded(w) || next(100) >= 75)
                continue;
            const std::vector<Kind> order = showsText(w) ? std::vector<Kind>{narrow, low, covered, outside}
                : isOneLineEdit(w)                       ? std::vector<Kind>{editLow, overlap, outsideControl}
                : takesInput(w)                          ? std::vector<Kind>{overlap, outsideControl}
                                                         : std::vector<Kind>{};
            for (std::size_t i = 0, first = order.empty() ? 0 : next(static_cast<unsigned>(order.size())); i < order.size(); ++i)
                if (damage(w, order[(first + i) % order.size()]))
                    break;
        }
        if (done_.empty())
            return {};
        RedrawWindow(top_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
        Sleep(300);
        now_ = photograph(top_);
        for (Planted& p : done_)
            check(p);
        return done_;
    }

    void save(const Planted& p, const std::wstring& file) const
    {
        const auto part = [&](const Picture& whole, const Rect& r) {
            const Rect m = r.moved(-origin_.left, -origin_.top);
            return crop(whole, {m.left - 40, m.top - 30, m.right + 40, m.bottom + 30});
        };
        const Rect all{std::min(p.before.left, p.after.left), std::min(p.before.top, p.after.top), std::max(p.before.right, p.after.right),
            std::max(p.before.bottom, p.after.bottom)};
        savePng(sideBySide(part(picture_, all), L"before", part(now_, all), L"after"), file);
    }

private:
    unsigned next(unsigned limit)
    {
        random_ = random_ * 1103515245u + 12345u;
        return (random_ >> 16) % limit;
    }

    void collect(HWND parent)
    {
        const std::string c = classOf(parent);
        if (c.find("combobox") != std::string::npos || c.find("listview") != std::string::npos)
            return;
        for (HWND w = GetWindow(parent, GW_CHILD); w; w = GetWindow(w, GW_HWNDNEXT)) {
            if (!IsWindowVisible(w))
                continue;
            if (!GetWindow(w, GW_CHILD) || classOf(w).find("combobox") != std::string::npos)
                list_.push_back(w);
            else
                collect(w);
        }
    }

    // The part of a control that has only its text in it.
    Rect textArea(HWND w, const Rect& frame) const
    {
        const std::string c = classOf(w);
        const Rect r = frame.moved(-origin_.left, -origin_.top);
        if (isPushButton(w) || endsWith(c, "edit"))
            return {r.left + 2 * unit_, r.top + 2 * unit_, r.right - 2 * unit_, r.bottom - 2 * unit_};
        return c == "button" ? Rect{r.left + 9 * unit_, r.top, r.right, r.bottom} : r;     // behind the box of a check box
    }

    // Already lies on something, on purpose or not. A frame around it does not count.
    bool crowded(HWND w) const
    {
        const Rect a = frameOf(w);
        return std::any_of(list_.begin(), list_.end(), [&](HWND o) {
            const Rect both = intersect(a, frameOf(o));
            return o != w && GetParent(o) == GetParent(w) && !both.empty() && (both.width() != a.width() || both.height() != a.height());
        });
    }

    HWND neighbour(HWND w, bool (*fits)(HWND)) const
    {
        const Rect a = frameOf(w);
        HWND best = nullptr;
        int nearest = 1000000;
        for (const HWND other : list_) {
            const Rect b = frameOf(other);
            if (other == w || GetParent(other) != GetParent(w) || touched_.contains(other) || crowded(other) || b.width() < 10 || b.height() < 10 || !fits(other))
                continue;
            const int distance = std::abs(a.left - b.left) + 2 * std::abs(a.top - b.top);
            if (distance < nearest) {
                nearest = distance;
                best = other;
            }
        }
        return best;
    }

    static void put(HWND w, const Rect& r)
    {
        POINT at{r.left, r.top};
        ScreenToClient(GetParent(w), &at);
        SetWindowPos(w, nullptr, at.x, at.y, r.width(), r.height(), SWP_NOZORDER | SWP_NOACTIVATE);
    }

    bool damage(HWND w, Kind kind)
    {
        Planted p;
        p.window = w;
        p.kind = kind;
        p.before = p.after = frameOf(w);
        p.amount = static_cast<int>(next(3));
        const Rect parent = clientOf(GetParent(w)), in = intersect(p.before, parent);
        if (in.width() != p.before.width() || in.height() != p.before.height())
            return false;       // already partly out of sight
        const auto cutOf = [&](int size) { return p.amount == 0 ? 3 : size * (p.amount == 1 ? 20 : 45) / 100; };

        if (kind == overlap || kind == outsideControl) {
            const int cut = p.amount == 0 ? 2 * unit_ : p.before.width() * (p.amount == 1 ? 30 : 60) / 100;
            p.cut = cut;
            if (kind == outsideControl)
                p.after = p.before.moved(parent.right - p.before.right + cut, 0);
            else {
                p.partner = neighbour(w, takesInput);
                if (!p.partner)
                    return false;
                const Rect o = frameOf(p.partner);
                p.after = p.before.moved(o.right - cut - p.before.left, o.top - p.before.top);
                if (p.after.right > parent.right)
                    return false;
            }
        } else {
            const Rect area = intersect(textArea(w, p.before), {0, 0, picture_.width, picture_.height});
            if (area.width() < 8 || area.height() < 6)
                return false;
            p.background = backgroundOf(picture_, area);
            p.ink = inkIn(picture_, area, p.background);
            const Rect ink = p.ink.box.moved(origin_.left, origin_.top);
            if (p.ink.count < 20 || ink.width() < 12 || ink.height() < 5)
                return false;
            const int left = ink.left - p.before.left, right = p.before.right - ink.right;
            const int above = ink.top - p.before.top, below = p.before.bottom - ink.bottom;
            const bool check = classOf(w) == "button" && !isPushButton(w);
            switch (kind) {
            case narrow:
                p.cut = cutOf(ink.width());
                if (!check && std::abs(left - right) <= 3)
                    p.after.right = p.after.left + ink.width() - p.cut;
                else if (!check && right < left)
                    p.after.left = ink.left + p.cut;
                else
                    p.after.right = ink.right - p.cut;
                break;
            case low:
            case editLow:
                p.cut = std::max(3, cutOf(ink.height()));
                p.after.bottom = std::abs(above - below) <= 2 ? p.after.top + ink.height() - p.cut : ink.bottom - p.cut;
                break;
            case covered: {
                p.partner = neighbour(w, [](HWND x) { return showsText(x) || takesInput(x); });
                if (!p.partner)
                    return false;
                p.cut = cutOf(ink.width());
                const Rect o = p.partnerBefore = frameOf(p.partner);
                put(p.partner, o.moved(ink.right - p.cut - o.left, (p.before.top + p.before.bottom - o.top - o.bottom) / 2));
                break;
            }
            default:
                p.cut = cutOf(ink.width());
                p.after = p.before.moved(parent.right - ink.right + p.cut, 0);
            }
            if (p.after.width() < 4 || p.after.height() < 3)
                return false;
        }
        if (kind != covered)
            put(w, p.after);
        touched_.insert(w);
        if (p.partner)
            touched_.insert(p.partner);
        p.cls = classOf(w);
        p.text = endsWith(p.cls, "edit") ? std::string() : textOf(w);
        done_.push_back(std::move(p));
        return true;
    }

    void check(Planted& p) const
    {
        p.after = frameOf(p.window);
        if (p.kind == covered ? same(frameOf(p.partner), p.partnerBefore) : same(p.after, p.before)) {
            p.lost = -1;
            return;
        }
        if (p.kind == overlap) {
            const Rect both = intersect(p.after, frameOf(p.partner));
            p.lost = std::max(0, std::min(both.width(), both.height()));
            return;
        }
        const Rect seen = intersect(p.after, clientOf(GetParent(p.window)));
        if (p.kind == outsideControl) {
            p.lost = p.after.width() - seen.width();
            return;
        }
        if (p.kind == covered) {
            for (int y = p.ink.box.top; y < p.ink.box.bottom; ++y)
                for (int x = p.ink.box.left; x < p.ink.box.right; ++x)
                    p.lost += x < now_.width && y < now_.height && differ(at(picture_, x, y), p.background) && differ(at(picture_, x, y), at(now_, x, y));
            return;
        }
        const Rect screen = intersect(seen.moved(-origin_.left, -origin_.top), {0, 0, now_.width, now_.height});
        p.lost = bestMatch(p, screen);
        // A text that breaks in another place and still fits is not where it was, but nothing of it is gone.
        if (p.kind == narrow)
            p.lost = std::min(p.lost, std::max(0, p.ink.count - inkIn(now_, intersect(textArea(p.window, p.after), screen), p.background).count));
    }

    // Looks for the text as it was, wherever it has moved to, and returns how many of its pixels are not there.
    int bestMatch(const Planted& p, const Rect& area) const
    {
        struct Dot {
            int x, y;
            std::uint32_t color;
        };
        std::vector<Dot> dots;
        const Rect& b = p.ink.box;
        for (int y = b.top; y < b.bottom; ++y)
            for (int x = b.left; x < b.right; ++x)
                if (const std::uint32_t c = at(picture_, x, y); differ(c, p.background))
                    dots.push_back({x - b.left, y - b.top, c});
        int least = static_cast<int>(dots.size());
        for (int oy = area.top - b.height(); oy < area.bottom; ++oy)
            for (int ox = area.left - b.width(); ox < area.right; ++ox) {
                int lost = 0;
                for (const Dot& d : dots) {
                    const int x = ox + d.x, y = oy + d.y;
                    lost += x < area.left || x >= area.right || y < area.top || y >= area.bottom || differ(at(now_, x, y), d.color);
                    if (lost >= least)
                        break;
                }
                least = std::min(least, lost);
            }
        return least;
    }

    HWND top_;
    unsigned& random_;
    const std::set<HWND>& handled_;
    Picture picture_, now_;
    Rect origin_;
    int unit_ = 2;      // one and a half pixels at 100%
    std::vector<HWND> list_;
    std::set<HWND> touched_;
    std::vector<Planted> done_;
};

std::wstring programOf(DWORD process)
{
    const Handle h = own(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process));
    wchar_t path[32768] = L"";
    DWORD size = 32768;
    if (!h || !QueryFullProcessImageNameW(h.get(), 0, path, &size))
        return {};
    const std::wstring full(path, size);
    return full.substr(full.find_last_of(L'\\') + 1);
}

std::vector<std::pair<HWND, DWORD>> topWindows()
{
    std::vector<std::pair<HWND, DWORD>> list;
    EnumWindows(
        [](HWND w, LPARAM p) -> BOOL {
            DWORD process = 0;
            GetWindowThreadProcessId(w, &process);
            if (IsWindowVisible(w))
                reinterpret_cast<std::vector<std::pair<HWND, DWORD>>*>(p)->push_back({w, process});
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&list));
    return list;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (argc < 3)
        return 2;
    const std::wstring name = argv[1], folder = argv[2];
    unsigned random = argc > 3 ? static_cast<unsigned>(_wtoi(argv[3])) : 1;

    std::set<DWORD> ignored;    // what runs already, and later the run at 100%
    for (const auto& [w, process] : topWindows())
        ignored.insert(process);
    std::set<HWND> handled;     // visible windows and controls that had their turn
    std::vector<std::vector<long>> last;
    ULONGLONG changed = GetTickCount64();
    DWORD first = 0, second = 0;
    int number = 0;
    FILE* out = _wfopen((folder + L"\\planted.tsv").c_str(), L"wb");
    if (!out)
        return 2;
    for (const ULONGLONG begin = changed; GetTickCount64() - begin < 240000; Sleep(50)) {
        if (second && WaitForSingleObject(own(OpenProcess(SYNCHRONIZE, FALSE, second)).get(), 0) != WAIT_TIMEOUT)
            break;
        std::vector<HWND> tops;
        for (const auto& [w, process] : topWindows()) {
            if (ignored.contains(process))
                continue;
            if (process != second && _wcsicmp(programOf(process).c_str(), name.c_str()) != 0) {
                ignored.insert(process);
                continue;
            }
            if (!first)
                first = process;
            if (process != first && !second)
                second = process;
            if (process == second)
                tops.push_back(w);
        }
        std::vector<std::vector<long>> state;
        std::set<HWND> visible;
        for (const HWND top : tops) {
            const auto add = [&](HWND w) {
                const Rect r = frameOf(w);
                state.push_back({HandleToLong(w), r.left, r.top, r.right, r.bottom, IsWindowVisible(w)});
                if (IsWindowVisible(w))
                    visible.insert(w);
            };
            add(top);
            EnumChildWindows(
                top,
                [](HWND w, LPARAM p) -> BOOL {
                    (*reinterpret_cast<decltype(add)*>(p))(w);
                    return TRUE;
                },
                reinterpret_cast<LPARAM>(&add));
        }
        if (state != last) {
            last = std::move(state);
            changed = GetTickCount64();
            continue;
        }
        // Looking makes the program draw, so it is done once and not while rsscaled measures.
        if (GetTickCount64() - changed < 1000 || std::includes(handled.begin(), handled.end(), visible.begin(), visible.end()))
            continue;
        for (const HWND top : tops) {
            Planter planter(top, random, handled);
            for (const Planted& p : planter.run()) {
                const std::string file = std::to_string(++number) + "-" + kinds[p.kind] + "-" + amounts[p.amount] + ".png";
                planter.save(p, folder + L"\\" + fromUtf8(file));
                std::fprintf(out, "%llu\t%llu\t%s\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%s\t%s\n", static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(p.window)),
                    static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(p.partner)), kinds[p.kind], amounts[p.amount], p.cut, p.lost, p.ink.count, p.after.left,
                    p.after.top, p.after.right, p.after.bottom, p.cls.c_str(), escapeField(p.text).c_str(), file.c_str());
            }
        }
        std::fflush(out);
        handled.insert(visible.begin(), visible.end());
    }
    std::fclose(out);
    return 0;
}
