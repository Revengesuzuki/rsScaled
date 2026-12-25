#include "rules.h"

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <set>
#include <string_view>

namespace {

// The few Windows constants the rules need. The core also builds and is tested on Linux.
constexpr std::uint32_t wsChild = 0x40000000;
constexpr std::uint32_t wsMaximize = 0x01000000;
constexpr std::uint32_t wsScrollBars = 0x00300000;
constexpr std::uint32_t wsExTransparent = 0x00000020;
constexpr std::uint32_t bsTypeMask = 0x0000000F;
constexpr std::uint32_t bsGroupBox = 0x00000007;
constexpr std::uint32_t ssTypeMask = 0x0000001F;
constexpr std::uint32_t dtNoClip = 0x00000100;
constexpr std::uint32_t dtEllipsis = 0x0004C000;   // DT_PATH_ELLIPSIS | DT_END_ELLIPSIS | DT_WORD_ELLIPSIS

bool contains(const std::string& s, std::string_view part) { return s.find(part) != std::string::npos; }

bool isGroupBox(const Window& w)
{
    return plainClass(w.className) == "button" && (w.style & bsTypeMask) == bsGroupBox;
}

// Frames and separator lines. They lie across a caption on purpose, and the caption is painted over them.
bool isLine(const Window& w)
{
    const std::uint32_t type = w.style & ssTypeMask;
    const std::string c = plainClass(w.className);
    return (c == "static" || c.ends_with(".static")) && ((type >= 7 && type <= 9) || (type >= 16 && type <= 18));
}

// Controls that scroll, or that show a part of their content on purpose.
bool scrolls(const Window& w)
{
    if (w.style & wsScrollBars)
        return true;
    const std::string c = plainClass(w.className);
    static constexpr std::array<std::string_view, 12> parts = {
        "listbox", "combolbox", "listview", "treeview", "edit", "scintilla", "sysheader",
        "mdiclient", "syspager", "rebarwindow", "toolbarwindow", "tabcontrol"};
    return std::any_of(parts.begin(), parts.end(), [&](std::string_view p) { return contains(c, p); });
}

bool takesInput(const Window& w)
{
    if (isGroupBox(w))
        return false;
    const std::string c = plainClass(w.className);
    static constexpr std::array<std::string_view, 7> ends = {
        "button", "edit", "combobox", "listbox", "syslistview32", "systreeview32", "msctls_trackbar32"};
    return std::any_of(ends.begin(), ends.end(), [&](std::string_view e) { return c == e || c.ends_with("." + std::string(e)); });
}

// Tooltips and the drop-down part of a combo box come and go on their own.
bool isPassing(const Window& w)
{
    const std::string c = plainClass(w.className);
    return contains(c, "tooltips_class32") || c == "combolbox" || c == "#32768" || c == "ime" || c == "msctfime ui";
}

std::string format(const char* f, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, f);
    std::vsnprintf(buffer, sizeof buffer, f, args);
    va_end(args);
    return buffer;
}

class Finder {
public:
    explicit Finder(const Snapshot& s) : s_(s), keys_(stableKeys(s)) {}

    std::vector<Finding> run()
    {
        for (const Drawn& d : s_.drawn) {
            const Window* w = s_.find(d.handle);
            if (!w || !s_.shown(*w) || isPassing(s_.topOf(*w)) || s_.topOf(*w).awareness == Awareness::unaware)
                continue;
            if (!scrolls(*w) && !belongsToParent(d, *w))
                text(d, *w);
        }
        for (const Window& w : s_.windows) {
            if (!s_.shown(w) || isPassing(s_.topOf(w)))
                continue;
            if (!w.parent) {
                wholeWindow(w);
            } else if (takesInput(w)) {
                outside(w);
                overlaps(w);
            }
        }
        return std::move(found_);
    }

private:
    void add(Rule rule, const Window& w, const std::string& key, const std::string& text, const Rect& where, std::string message)
    {
        const std::string full = std::string(ruleName(rule)) + ' ' + key;
        if (!seen_.insert(full).second)
            return;
        const Window& top = s_.topOf(w);
        Finding f;
        f.rule = rule;
        f.key = full;
        f.place = keys_.at(w.handle);
        f.window = top.text;
        f.control = w.parent ? w.className : std::string();
        f.id = w.id > 0 && w.id < 0x10000 && !plainClass(w.className).starts_with("windowsforms") ? w.id : 0;
        f.text = text;
        f.message = std::move(message);
        f.where = where;
        f.top = top.handle;
        found_.push_back(std::move(f));
    }

    // A see-through control repaints its parent behind itself, and that text is the parent's.
    bool belongsToParent(const Drawn& d, const Window& w) const
    {
        if (d.text == w.text)
            return false;
        for (const Window* p = s_.parentOf(w); p; p = s_.parentOf(*p))
            for (const Drawn& other : s_.drawn)
                if (other.handle == p->handle && other.text == d.text)
                    return true;
        return false;
    }

    void text(const Drawn& d, const Window& w)
    {
        const Rect own{0, 0, w.client.width(), w.client.height()};
        Rect room = d.room;
        if (d.placed)
            room = d.flags & dtNoClip ? own : intersect(d.room, own);
        if (room.empty())
            return;     // drawn out of sight on purpose, or in a control that is folded away

        constexpr int spare = 1;    // rounding
        const std::string key = keys_.at(w.handle) + ' ' + d.text;
        const Rect where = d.placed ? d.ink.moved(w.client.left, w.client.top) : w.frame;
        const int right = d.ink.right - room.right, left = room.left - d.ink.left;
        const int down = d.ink.bottom - room.bottom, up = room.top - d.ink.top;
        const int worst = std::max({left, right, up, down});
        if (worst > spare) {
            const char* side = worst == right ? "right" : worst == down ? "bottom" : worst == left ? "left" : "top";
            const bool soft = d.flags & dtEllipsis;
            add(soft ? Rule::shortened : Rule::cutText, w, key, d.text, soft || !d.placed ? w.frame : where,
                format("%d px do not fit at the %s, the text is %dx%d and has %dx%d", worst, side, d.ink.width(), d.ink.height(), room.width(), room.height()));
            return;
        }
        if (!d.placed)
            return;
        if (outOfContainers(where, w, spare, key, d.text))
            return;
        covered(where, w, key, d.text);
    }

    bool outOfContainers(const Rect& where, const Window& w, int spare, const std::string& key, const std::string& text)
    {
        for (const Window* p = s_.parentOf(w); p; p = s_.parentOf(*p)) {
            if (scrolls(*p))
                return false;
            const int x = std::max(where.right - p->client.right, p->client.left - where.left);
            const int y = std::max(where.bottom - p->client.bottom, p->client.top - where.top);
            if (std::max(x, y) > spare) {
                add(Rule::cutText, w, key, text, where, format("%d px of it is past the edge of its container", std::max(x, y)));
                return true;
            }
        }
        return false;
    }

    // Looks at everything that lies above the control or above one of its containers.
    void covered(const Rect& where, const Window& w, const std::string& key, const std::string& text)
    {
        for (const Window* level = &w; level->parent; level = s_.parentOf(*level)) {
            const Window* parent = s_.parentOf(*level);
            for (const Window& other : s_.windows) {
                if (other.handle == level->handle)
                    break;      // the rest of the siblings are below
                if (other.parent != level->parent || !s_.shown(other) || isGroupBox(other) || isLine(other) || other.exStyle & wsExTransparent)
                    continue;
                const Rect hidden = intersect(intersect(where, other.frame), parent->client);
                if (hidden.width() > 2 && hidden.height() > 2) {
                    add(Rule::coveredText, w, key + " under " + keys_.at(other.handle), text, where,
                        format("%dx%d of it is under %s", hidden.width(), hidden.height(), describe(other).c_str()));
                    return;
                }
            }
        }
    }

    void overlaps(const Window& w)
    {
        for (const Window& other : s_.windows) {
            if (other.handle == w.handle)
                return;
            if (other.parent != w.parent || !s_.shown(other) || !takesInput(other))
                continue;
            const Rect both = intersect(w.frame, other.frame);
            if (both.width() > 2 && both.height() > 2)
                add(Rule::overlap, w, keys_.at(w.handle) + " with " + keys_.at(other.handle), w.text, both,
                    format("overlaps %s by %dx%d", describe(other).c_str(), both.width(), both.height()));
        }
    }

    void outside(const Window& w)
    {
        // Its text has already been reported.
        for (const Finding& f : found_)
            if (f.rule == Rule::cutText && f.place == keys_.at(w.handle))
                return;
        const Window& p = *s_.parentOf(w);
        const std::string c = plainClass(p.className);
        if (scrolls(p) || contains(c, "combobox"))
            return;
        const Rect in = intersect(w.frame, p.client);
        const int x = w.frame.width() - in.width(), y = w.frame.height() - in.height();
        // Frames may stick out a little. A quarter of the control is more than a frame.
        if (x * 4 > w.frame.width() || y * 4 > w.frame.height())
            add(Rule::outside, w, keys_.at(w.handle), w.text, w.frame,
                format("%dx%d of it is inside its container, its size is %dx%d", in.width(), in.height(), w.frame.width(), w.frame.height()));
    }

    void wholeWindow(const Window& w)
    {
        if (w.style & (wsMaximize | wsChild))
            return;
        Rect f = w.frame;
        // Windows stretches a program that knows nothing about scaling. A fake run has to do that sum itself.
        if (s_.fake && w.awareness == Awareness::unaware) {
            f.right = f.left + f.width() * s_.scale / 100;
            f.bottom = f.top + f.height() * s_.scale / 100;
        }
        // The frame has an invisible border of about 7 px at 100% on three sides.
        const int border = 8 * s_.scale / 100;
        const int x = f.width() - 2 * border - s_.work.width(), y = f.height() - border - s_.work.height();
        const std::string key = keys_.at(w.handle);
        if (x > 0 || y > 0) {
            add(Rule::tooBig, w, key, w.text, w.frame,
                format("%dx%d does not fit the work area of %dx%d", f.width(), f.height(), s_.work.width(), s_.work.height()));
        } else if (f.right - border > s_.work.right || f.bottom - border > s_.work.bottom || f.left + border < s_.work.left || f.top < s_.work.top) {
            add(Rule::offScreen, w, key, w.text, w.frame, "would fit, but opened partly outside the work area");
        }
    }

    static std::string describe(const Window& w)
    {
        std::string text = w.text.substr(0, 40);
        while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80)
            text.pop_back();
        return text.empty() ? w.className : w.className + " \"" + text + '"';
    }

    const Snapshot& s_;
    std::unordered_map<std::uint64_t, std::string> keys_;
    std::set<std::string> seen_;
    std::vector<Finding> found_;
};

} // namespace

const char* ruleName(Rule rule)
{
    switch (rule) {
    case Rule::cutText: return "cut-text";
    case Rule::coveredText: return "covered-text";
    case Rule::overlap: return "overlap";
    case Rule::outside: return "outside-container";
    case Rule::tooBig: return "window-too-big";
    case Rule::shortened: return "shortened-text";
    case Rule::offScreen: return "window-off-screen";
    }
    return "";
}

bool isNote(Rule rule) { return rule == Rule::shortened || rule == Rule::offScreen; }

std::vector<Finding> findProblems(const Snapshot& s) { return Finder(s).run(); }

Verdict compare(const std::vector<Finding>& base, std::vector<Finding> scaled)
{
    std::set<std::string> old;
    for (const Finding& f : base)
        old.insert(f.key);
    Verdict v;
    for (Finding& f : scaled) {
        if (!old.contains(f.key))
            (isNote(f.rule) ? v.notes : v.problems).push_back(std::move(f));
        else if (f.rule == Rule::cutText || f.rule == Rule::tooBig)
            v.before.push_back(std::move(f));   // the other rules see intended layouts at 100% too
    }
    return v;
}

Coverage coverage(const Snapshot& s)
{
    Coverage c;
    std::set<std::uint64_t> drew, topsThatDrew;
    for (const Drawn& d : s.drawn) {
        const Window* w = s.find(d.handle);
        if (!w || !s.shown(*w))
            continue;
        drew.insert(d.handle);
        if (scrolls(*w) || s.topOf(*w).awareness == Awareness::unaware)
            continue;
        topsThatDrew.insert(s.topOf(*w).handle);
        ++c.texts;
    }
    for (const Window& w : s.windows) {
        if (!s.shown(w) || isPassing(s.topOf(w)))
            continue;
        const Window& top = s.topOf(w);
        if (!w.parent) {
            const std::string name = w.text.empty() ? w.className : w.text;
            if (w.awareness == Awareness::unaware)
                c.notChecked.push_back(name + ": the program is not DPI aware, Windows stretches it as a picture");
            else if (!topsThatDrew.contains(w.handle))
                c.notChecked.push_back(name + ": no text that could be checked was seen");
            continue;
        }
        const std::string cls = plainClass(w.className);
        const bool caption = cls == "button" || cls == "static" || cls.ends_with(".button") || cls.ends_with(".static");
        if (caption && !w.text.empty() && !drew.contains(w.handle) && topsThatDrew.contains(top.handle) && top.awareness != Awareness::unaware)
            c.unseen.push_back(w.text);
    }
    return c;
}
