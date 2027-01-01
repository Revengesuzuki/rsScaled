#include "rules.h"

#include "elements.h"

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string_view>

namespace {

// The few Windows constants the rules need. The core also builds and is tested on Linux.
constexpr std::uint32_t wsChild = 0x40000000;
constexpr std::uint32_t wsClipSiblings = 0x04000000;
constexpr std::uint32_t wsMaximize = 0x01000000;
constexpr std::uint32_t wsScrollBars = 0x00300000;
constexpr std::uint32_t wsVerticalScroll = 0x00200000;
constexpr std::uint32_t wsExTransparent = 0x00000020;
constexpr std::uint32_t wsExComposited = 0x02000000;
constexpr std::uint32_t bsTypeMask = 0x0000000F;
constexpr std::uint32_t bsGroupBox = 0x00000007;
constexpr std::uint32_t bsDefault = 0x00000001;     // BS_DEFPUSHBUTTON, and BS_PUSHBUTTON is 0
constexpr std::uint32_t bsOwnerDraw = 0x0000000B;
constexpr std::uint32_t bsPicture = 0x000000C0;     // BS_ICON | BS_BITMAP
constexpr std::uint32_t ssTypeMask = 0x0000001F;
constexpr std::uint32_t ssIcon = 0x00000003;
constexpr std::uint32_t ssBitmap = 0x0000000E;
constexpr std::uint32_t dtCenter = 0x00000001;
constexpr std::uint32_t dtSingleLine = 0x00000020;
constexpr std::uint32_t dtNoClip = 0x00000100;
constexpr std::uint32_t dtEditControl = 0x00002000;
constexpr std::uint32_t dtEllipsis = 0x0004C000;   // DT_PATH_ELLIPSIS | DT_END_ELLIPSIS | DT_WORD_ELLIPSIS

bool contains(const std::string& s, std::string_view part) { return s.find(part) != std::string::npos; }

// Only spaces of some kind, so there is no letter that could be lost. Not for the empty text of an edit field.
bool isBlank(const std::string& text)
{
    std::size_t i = 0;
    while (i < text.size()) {
        const std::string_view rest = std::string_view(text).substr(i);
        const auto c = static_cast<unsigned char>(rest[0]);
        if (c <= ' ')
            i += 1;
        else if (rest.starts_with("\xC2\xA0"))
            i += 2;     // no-break space
        else if (rest.starts_with("\xE3\x80\x80") || (rest.size() > 2 && rest.starts_with("\xE2\x80") && static_cast<unsigned char>(rest[2]) <= 0x8B))
            i += 3;     // the wide space of East Asian text, and U+2000 to U+200B
        else
            return false;
    }
    return !text.empty();
}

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

// A label, button, check box or group box with a caption that Windows or the program writes on it. With an icon or a
// bitmap the caption is only a name for screen readers.
bool hasCaption(const Window& w)
{
    const std::string c = plainClass(w.className);
    if (w.text.empty() || isBlank(w.text) || (c == "static" && ((w.style & ssTypeMask) == ssIcon || (w.style & ssTypeMask) == ssBitmap)) || (c == "button" && w.style & bsPicture))
        return false;
    return c == "button" || c == "static" || c.ends_with(".button") || c.ends_with(".static");
}

// The part of a control that its containers do not cut off, screen pixels.
Rect visiblePart(const Snapshot& s, const Window& w)
{
    Rect r = w.client;
    for (const Window* p = s.parentOf(w); p; p = s.parentOf(*p))
        r = intersect(r, p->client);
    return r;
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

// Has a vertical scroll bar and no other sign of scrolling, so what is too wide stays out of sight.
bool onlyScrollsDown(const Window& w)
{
    Window bare = w;
    bare.style &= ~wsVerticalScroll;
    return w.style & wsVerticalScroll && !scrolls(bare);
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

// Programs that ask Windows for the scale in ways a fake run does not reach, or that were seen to lay
// themselves out differently in one. A window of theirs is only judged at a real scale.
bool onlyReal(const Window& top)
{
    const std::string c = plainClass(top.className);
    static constexpr std::array<std::string_view, 9> starts = {
        "avalonia-", "hwndwrapper[", "qt", "winuidesktop", "chrome_widgetwin", "flutter_", "gdk", "sunawt", "glfw"};
    return std::any_of(starts.begin(), starts.end(), [&](std::string_view s) { return c.starts_with(s); });
}

std::string format(const char* f, ...)
{
    va_list args, again;
    va_start(args, f);
    va_copy(again, args);
    std::string out(std::max(std::vsnprintf(nullptr, 0, f, args), 0), '\0');
    std::vsnprintf(out.data(), out.size() + 1, f, again);
    va_end(again);
    va_end(args);
    return out;
}

class Finder {
public:
    Finder(const Snapshot& s, const Snapshot* base) : s_(s), base_(base), keys_(stableKeys(s))
    {
        for (const Drawn& d : s.drawn)
            drew_.insert(d.handle);
        if (base) {
            const auto keys = stableKeys(*base);
            std::unordered_map<std::string, const Window*> before;
            for (const Window& w : base->windows) {
                before[keys.at(w.handle)] = &w;
                if (!scrolls(w))
                    stoodStill_.insert(keys.at(w.handle));
            }
            for (const Window& w : s.windows)
                if (const auto it = before.find(keys_.at(w.handle)); it != before.end())
                    before_[w.handle] = it->second;
            for (const Drawn& d : base->drawn)
                if (const Window* w = base->find(d.handle); w && base->shown(*w) && !visiblePart(*base, *w).empty()) {
                    seenBefore_.insert(keys.at(d.handle));
                    const std::string key = keys.at(d.handle) + ' ' + d.text;
                    if (inSight(d, *w))
                        readBefore_.insert(key);
                    if (ownCover(*base, d, *w).by)
                        underOwnBefore_.insert(key);
                }
        }
    }

    std::vector<Finding> run()
    {
        for (const Drawn& d : s_.drawn) {
            const Window* w = s_.find(d.handle);
            if (!w || isBlank(d.text) || !s_.shown(*w) || skipped(s_.topOf(*w)) || s_.topOf(*w).awareness == Awareness::unaware)
                continue;
            if (d.text.empty() || (!scrolls(*w) && !belongsToParent(d, *w)))
                text(d, *w);
            else if (barsAreNew(*w) && inSight(d, *w))
                underOwn(d, d.ink.moved(w->client.left, w->client.top), *w, keys_.at(w->handle) + ' ' + d.text);
        }
        for (const Window& w : s_.windows) {
            if (!s_.shown(w) || skipped(s_.topOf(w)))
                continue;
            if (!w.parent) {
                wholeWindow(w);
            } else if (takesInput(w)) {
                outside(w);
                overlaps(w);
            }
            if (w.parent)
                vanished(w);
        }
        return std::move(found_);
    }

private:
    bool skipped(const Window& top) const { return isPassing(top) || (s_.fake && onlyReal(top)); }

    void add(Rule rule, const Window& w, const std::string& key, const std::string& text, const Rect& where, std::string message, int lost = 0, int size = 0)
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
        if (!w.name.empty() && w.name != text)
            f.control += ' ' + w.name;
        f.id = w.id > 0 && w.id < 0x10000 && !plainClass(w.className).starts_with("windowsforms") ? w.id : 0;
        f.text = text;
        f.message = std::move(message);
        f.where = where;
        f.top = top.handle;
        f.lost = lost;
        f.size = size;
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

    // A window that got scroll bars because it no longer fits the screen moves its text and its controls together, so
    // scrolling does not uncover a text.
    bool barsAreNew(const Window& w) const
    {
        Window bare = w;
        bare.style &= ~wsScrollBars;
        return scrolls(w) && !scrolls(bare) && stoodStill_.contains(keys_.at(w.handle));
    }

    // Not all of it has to be, but the program did not draw it into the void.
    static bool inSight(const Drawn& d, const Window& w)
    {
        return d.placed && !intersect(d.room, {0, 0, w.client.width(), w.client.height()}).empty();
    }

    void text(const Drawn& d, const Window& w)
    {
        // Above the inside of a main window is its menu bar. One that the program draws itself keeps its size in a fake run,
        // so the lower ends of the letters may reach into the window.
        if (!w.parent && d.placed && d.ink.top + d.ink.bottom < 0 && !readBefore_.contains(keys_.at(w.handle) + ' ' + d.text))
            return;
        const Rect own{0, 0, w.client.width(), w.client.height()};
        Rect room = d.room;
        if (d.placed)
            room = d.flags & dtNoClip ? own : intersect(d.room, own);
        if (room.empty()) {
            // Out of sight on purpose, or in a control that is folded away. Otherwise a line that has no room any more.
            const std::string key = keys_.at(w.handle) + ' ' + d.text;
            if (d.placed && !own.empty() && readBefore_.contains(key)
                && std::none_of(s_.drawn.begin(), s_.drawn.end(), [&](const Drawn& o) { return o.handle == d.handle && o.text == d.text && inSight(o, w); }))
                add(Rule::cutText, w, key, d.text, w.frame, "all of it is past the edge of the control", d.ink.height(), d.ink.height());
            return;
        }

        // A width may be off by one through rounding. The height comes from the outlines of the letters and is exact.
        constexpr int spare = 1;
        const std::string key = keys_.at(w.handle) + ' ' + d.text;
        const Rect where = d.placed ? d.ink.moved(w.client.left, w.client.top) : w.frame;
        const int right = d.ink.right - room.right, left = room.left - d.ink.left;
        const int down = d.ink.bottom - room.bottom, up = room.top - d.ink.top;
        const int worst = std::max({left, right, up, down});
        if (worst > spare || std::max(up, down) > 0) {
            const bool across = worst > spare && (worst == left || worst == right);
            const char* side = across ? (std::min(left, right) > spare ? "left and right" : worst == right ? "right" : "left")
                                      : (std::min(up, down) > 0 ? "top and bottom" : down > up ? "bottom" : "top");
            const int lost = across ? std::max(left, 0) + std::max(right, 0) : std::max(up, 0) + std::max(down, 0);
            const int size = across ? d.ink.width() : d.ink.height();
            // The "..." stands for letters at the end or for further lines, never for the lower half of a line.
            const bool soft = d.flags & dtEllipsis && (across || !(d.flags & dtSingleLine));
            coveredToo(d, where, w, key);
            // A container may cut off more of it.
            if (const Loss most = d.placed && !soft && !d.text.empty() ? lossIn(where, w, spare) : Loss{}; 1LL * most.lost * size > 1LL * std::min(lost, size) * most.size) {
                outOfContainers(where, w, spare, key, d.text);
                return;
            }
            const bool wholeLine = !across && d.ink.bottom > d.room.bottom && d.flags & dtEditControl && !(d.flags & dtSingleLine);
            add(soft ? Rule::shortened : Rule::cutText, w, key, d.text, soft || !d.placed ? w.frame : where,
                format("%d of %d px %s the %s%s", std::min(lost, size), size, wholeLine ? "do not fit at" : "are cut off at", side,
                    wholeLine ? ", and Windows leaves out the whole line" : ""), std::min(lost, size), size);
            return;
        }
        if (!d.placed || d.text.empty())
            return;
        if (outOfContainers(where, w, spare, key, d.text)) {
            coveredToo(d, where, w, key);
            return;
        }
        if (underOwn(d, where, w, key))
            return;
        covered(letters(d, w), where, w, key, d.text);
    }

    // A text gets one report. But at 100% everything is needed to compare with, because the worst of it can be another thing there.
    void coveredToo(const Drawn& d, const Rect& where, const Window& w, const std::string& key)
    {
        if (!base_ && d.placed && !d.text.empty())
            covered(letters(d, w), where, w, key, d.text);
    }

    // Screen pixels. The whole text where the places of the letters are not known.
    static std::vector<Rect> letters(const Drawn& d, const Window& w)
    {
        std::vector<Rect> boxes;
        for (const Rect& box : d.boxes)
            boxes.push_back(box.moved(w.client.left, w.client.top));
        if (boxes.empty())
            boxes.push_back(d.ink.moved(w.client.left, w.client.top));
        return boxes;
    }

    // The part of the letters that lies under a control. Empty when it is too little to matter.
    static Rect hiddenPart(const std::vector<Rect>& boxes, const Rect& frame)
    {
        Rect hidden;
        for (const Rect& box : boxes) {
            const Rect part = intersect(box, frame);
            if (part.empty() || part.height() < 2)
                continue;
            hidden = hidden.empty() ? part : Rect{std::min(hidden.left, part.left), std::min(hidden.top, part.top),
                std::max(hidden.right, part.right), std::max(hidden.bottom, part.bottom)};
        }
        return hidden.width() > 1 ? hidden : Rect{};
    }

    static bool hidesNothing(const Window& w) { return isGroupBox(w) || isLine(w) || w.exStyle & wsExTransparent; }

    // A push button. In Windows Forms a check box has the same style, but only a button writes its text in the middle.
    static bool hasFace(const Snapshot& s, const Window& w)
    {
        const std::string c = plainClass(w.className);
        const std::uint32_t type = w.style & bsTypeMask;
        if (c != "button" && !c.ends_with(".button"))
            return false;
        return type <= bsDefault || (type == bsOwnerDraw && std::any_of(s.drawn.begin(), s.drawn.end(), [&](const Drawn& d) {
            return d.handle == w.handle && d.text == w.text && d.flags & dtCenter; }));
    }

    struct Cover {
        const Window* by = nullptr;
        Rect hidden;
    };

    // Looks for a control that lies on a text of the window it is in. Windows paints a window before what is in it.
    static Cover ownCover(const Snapshot& s, const Drawn& d, const Window& w)
    {
        if (!d.placed || d.text.empty())
            return {};
        std::vector<Rect> boxes = letters(d, w);
        for (Rect& box : boxes)
            box = intersect(box, w.client);
        Cover cover;
        for (const Window& other : s.windows) {
            if (other.parent != w.handle || !s.shown(other))
                continue;
            // With a scroll bar of its own the window scrolls, and what lies under its controls can be moved.
            if (contains(plainClass(other.className), "scrollbar"))
                return {};
            if (cover.by || hidesNothing(other) || !other.followed)
                continue;
            // A see-through control has the window draw its text once more, behind the control. A button in Windows
            // Forms does too, and paints its face over all of it but one pixel at the edges.
            Rect over = other.frame;
            if (std::any_of(s.drawn.begin(), s.drawn.end(), [&](const Drawn& o) { return o.handle == other.handle && o.text == d.text; })) {
                if (!hasFace(s, other))
                    continue;
                over = {over.left + 1, over.top + 1, over.right - 1, over.bottom - 1};
            }
            if (const Rect hidden = hiddenPart(boxes, over); !hidden.empty())
                cover = {&other, hidden};
        }
        return cover;
    }

    // Many programs put controls on a text of their own window on purpose. It is a problem only when the same text
    // was free at 100%.
    bool underOwn(const Drawn& d, const Rect& where, const Window& w, const std::string& key)
    {
        if (!w.followed || !readBefore_.contains(key) || underOwnBefore_.contains(key))
            return false;
        const Cover cover = ownCover(s_, d, w);
        if (!cover.by || std::any_of(s_.drawn.begin(), s_.drawn.end(), [&](const Drawn& o) {
                return o.handle == d.handle && o.text == d.text && inSight(o, w) && !ownCover(s_, o, w).by; }))
            return false;
        add(Rule::coveredText, w, key + " under " + keys_.at(cover.by->handle), d.text, where,
            format("%dx%d of it is under %s", cover.hidden.width(), cover.hidden.height(), describe(*cover.by).c_str()));
        return true;
    }

    struct Loss {
        int lost = 0, size = 1;
    };

    // What the containers leave out of a text, the worst of them. The first one may cut off so little that it is not reported at every scale.
    Loss lossIn(const Rect& where, const Window& w, int spare) const
    {
        int size = 1, lost = 0;
        for (const Window* p = s_.parentOf(w); p; p = s_.parentOf(*p)) {
            const bool down = onlyScrollsDown(*p);
            if (scrolls(*p) && (!down || where.bottom <= p->client.top || where.top >= p->client.bottom))
                break;
            const int x = std::max(where.right - p->client.right, p->client.left - where.left);
            const int y = down ? 0 : std::max(where.bottom - p->client.bottom, p->client.top - where.top);
            if (x > spare || y > 0) {
                const int all = x > y ? where.width() : where.height(), out = std::min(std::max(x, y), all);
                if (1LL * out * size > 1LL * lost * all)
                    size = all, lost = out;
            }
            if (down)
                break;
        }
        return {lost, size};
    }

    bool outOfContainers(const Rect& where, const Window& w, int spare, const std::string& key, const std::string& text)
    {
        const auto [lost, size] = lossIn(where, w, spare);
        if (!lost)
            return false;
        add(Rule::cutText, w, key, text, where, format("%d of %d px are past the edge of its container", lost, size), lost, size);
        return true;
    }

    // Looks at everything that is painted over the control or over one of its containers. Windows paints the topmost
    // sibling first. A lower one paints over it, unless its style tells it to leave out its siblings. In a composited
    // window the topmost one is painted last.
    void covered(std::vector<Rect> boxes, const Rect& where, const Window& w, const std::string& key, const std::string& text)
    {
        for (const Window* level = &w; level->parent; level = s_.parentOf(*level)) {
            const Window* parent = s_.parentOf(*level);
            for (Rect& box : boxes)
                box = intersect(box, parent->client);
            const bool last = composited(*parent);
            bool above = true;
            for (const Window& other : s_.windows) {
                if (other.handle == level->handle) {
                    above = false;
                    continue;
                }
                if (other.parent != level->parent || !s_.shown(other) || hidesNothing(other))
                    continue;
                if (last ? !above : above ? !(level->style & wsClipSiblings) : (other.style & wsClipSiblings) != 0)
                    continue;
                if (const Rect hidden = hiddenPart(boxes, other.frame); !hidden.empty()) {
                    add(Rule::coveredText, w, key + " under " + keys_.at(other.handle), text, where,
                        format("%dx%d of it is under %s", hidden.width(), hidden.height(), describe(other).c_str()));
                    return;
                }
            }
        }
    }

    bool composited(const Window& w) const
    {
        for (const Window* p = &w; p; p = s_.parentOf(*p))
            if (p->exStyle & wsExComposited)
                return true;
        return false;
    }

    void overlaps(const Window& w)
    {
        if (!s_.parentOf(w)->followed)
            return;
        // Two pixels at 100%, and what rounding makes of them, are only touching.
        const auto common = [](const Window& a, const Window& b, int scale) {
            const Rect both = intersect(a.frame, b.frame);
            const int touching = 5 * scale / 200;
            return both.width() > touching && both.height() > touching ? both : Rect{};
        };
        const auto before = [this](const Window& x) {
            const auto it = before_.find(x.handle);
            return it == before_.end() ? nullptr : it->second;
        };
        // Thousands of controls can lie on one place. All pairs of them would fill the memory.
        constexpr int most = 20;
        const Window* const was = before(w);
        int fresh = 0, old = 0;
        for (const Window& other : s_.windows) {
            if (other.handle == w.handle)
                return;
            if (other.parent != w.parent || !s_.shown(other) || !takesInput(other))
                continue;
            const Rect both = common(w, other, s_.scale);
            if (both.empty())
                continue;
            const Window* const otherWas = was ? before(other) : nullptr;
            const bool known = otherWas && base_->shown(*was) && base_->shown(*otherWas) && !common(*was, *otherWas, base_->scale).empty();
            if (++(known ? old : fresh) > most)
                continue;
            const std::size_t count = found_.size();
            add(Rule::overlap, w, keys_.at(w.handle) + " with " + keys_.at(other.handle), w.text, both,
                format("overlaps %s by %dx%d", describe(other).c_str(), both.width(), both.height()));
            if (found_.size() > count)
                found_.back().known = known;
        }
    }

    void outside(const Window& w)
    {
        // Its text has already been reported. At 100% that does not matter, see coveredToo.
        for (const Finding& f : found_)
            if (base_ && f.rule == Rule::cutText && f.place == keys_.at(w.handle))
                return;
        const Window& p = *s_.parentOf(w);
        const std::string c = plainClass(p.className);
        const bool down = onlyScrollsDown(p);
        if (!p.followed || (scrolls(p) && !down) || contains(c, "combobox"))
            return;
        const Rect in = intersect(w.frame, p.client);
        if (down && in.empty())
            return;
        const int x = w.frame.width() - in.width(), y = down ? 0 : w.frame.height() - in.height();
        const int frame = s_.scale > 100 ? (7 * s_.scale + 199) / 200 : 3;  // that much may be only the frame, with what rounding adds
        // Programs that draw their own scroll bar push the one of the list exactly out of sight.
        const bool onRight = w.frame.right - w.client.right > frame && std::abs(w.client.right - p.client.right) <= 1;
        const bool onLeft = w.client.left - w.frame.left > frame && std::abs(w.client.left - p.client.left) <= 1;
        if (w.style & wsVerticalScroll && y <= frame && (onRight || onLeft))
            return;
        if (x > frame || y > frame)
            add(Rule::outside, w, keys_.at(w.handle), w.text, w.frame,
                format("%dx%d of it is inside its container, its size is %dx%d", in.width(), in.height(), w.frame.width(), w.frame.height()));
    }

    // Windows does not paint what nobody can see. A text that was there at 100% and has no visible part is lost.
    void vanished(const Window& w)
    {
        const std::string& place = keys_.at(w.handle);
        if (drew_.contains(w.handle) || !seenBefore_.contains(place) || !hasCaption(w) || s_.topOf(w).awareness == Awareness::unaware
            || std::any_of(found_.begin(), found_.end(), [&](const Finding& f) { return f.place == place && f.rule == Rule::outside; }))
            return;
        Rect visible = w.client;
        for (const Window* p = s_.parentOf(w); p && !visible.empty(); p = s_.parentOf(*p)) {
            const Rect rest = intersect(visible, p->client);
            if (!p->followed || (scrolls(*p) && (rest.width() != visible.width() || rest.height() != visible.height())))
                return;
            visible = rest;
            if (visible.empty())
                add(Rule::cutText, w, place + ' ' + w.text, w.text, w.frame, "all of it is past the edge of its container", w.frame.height(), w.frame.height());
        }
        if (visible.empty())
            return;
        if (!(w.style & wsClipSiblings) || composited(w))
            return;
        for (const Window& other : s_.windows) {
            if (other.handle == w.handle)
                return;
            if (other.parent != w.parent || !s_.shown(other) || other.exStyle & wsExTransparent)
                continue;
            const Rect both = intersect(visible, other.frame);
            if (both.width() == visible.width() && both.height() == visible.height()) {
                add(Rule::coveredText, w, place + ' ' + w.text + " under " + keys_.at(other.handle), w.text, w.frame,
                    "all of it is under " + describe(other));
                return;
            }
        }
    }

    // Of the monitor that has the most of the window. One that is on none of them belongs to the first.
    Rect workFor(const Rect& frame) const
    {
        const auto shared = [&](const Rect& work) {
            const Rect both = intersect(frame, work);
            return 1LL * both.width() * both.height();
        };
        Rect best = s_.work;
        for (const Rect& other : s_.otherWork)
            if (shared(other) > shared(best))
                best = other;
        return best;
    }

    void wholeWindow(const Window& w)
    {
        if (w.style & (wsMaximize | wsChild))
            return;
        Rect f = w.frame;
        const Rect work = workFor(f);
        // Windows stretches a program that knows nothing about scaling. A fake run has to do the rest of that sum itself.
        if (s_.fake && w.awareness == Awareness::unaware) {
            f.right = f.left + f.width() * s_.scale / s_.display;
            f.bottom = f.top + f.height() * s_.scale / s_.display;
        }
        // The frame has an invisible border of about 7 px at 100% on three sides.
        const int border = 8 * s_.scale / 100;
        const int x = f.width() - 2 * border - work.width(), y = f.height() - border - work.height();
        const std::string key = keys_.at(w.handle);
        if (x > 0 || y > 0) {
            add(Rule::tooBig, w, key, w.text, w.frame,
                format("%dx%d does not fit the work area of %dx%d", f.width(), f.height(), work.width(), work.height()));
        } else if (f.right - border > work.right || f.bottom - border > work.bottom || f.left + border < work.left || f.top < work.top) {
            add(Rule::offScreen, w, key, w.text, w.frame, "would fit, but opened partly outside the work area");
        }
    }

    static std::string describe(const Window& w)
    {
        const std::string text = firstLetters(w.text, 40);
        return text.empty() ? w.className : w.className + " \"" + text + '"';
    }

    const Snapshot& s_;
    const Snapshot* base_;
    std::unordered_map<std::uint64_t, std::string> keys_;
    std::unordered_map<std::uint64_t, const Window*> before_;   // the same window at 100%
    std::set<std::string> seen_;
    std::set<std::uint64_t> drew_;
    std::set<std::string> seenBefore_;      // controls whose text was in sight at 100%
    std::set<std::string> readBefore_;      // the texts in them that were in sight
    std::set<std::string> stoodStill_;      // the windows that did not scroll at 100%
    std::set<std::string> underOwnBefore_;  // the texts that lay under a control of their own window at 100%
    std::vector<Finding> found_;
};

} // namespace

std::string firstLetters(const std::string& text, std::size_t bytes)
{
    if (text.size() <= bytes)
        return text;
    while (bytes && (static_cast<unsigned char>(text[bytes]) & 0xC0) == 0x80)
        --bytes;
    return text.substr(0, bytes);
}

std::string shortened(const std::string& text, std::size_t bytes) { return text.size() > bytes ? firstLetters(text, bytes) + "..." : text; }

const char* ruleName(Rule rule)
{
    switch (rule) {
    case Rule::cutText: return "cut-text";
    case Rule::coveredText: return "covered-text";
    case Rule::overlap: return "overlap";
    case Rule::outside: return "outside-container";
    case Rule::tooBig: return "window-too-big";
    case Rule::shortened: return "shortened-text";
    case Rule::keptSize: return "kept-size";
    case Rule::offScreen: return "window-off-screen";
    }
    return "";
}

bool isNote(Rule rule) { return rule == Rule::shortened || rule == Rule::offScreen; }

std::vector<Finding> findProblems(const Snapshot& s, const Snapshot* base) { return Finder(s, base).run(); }

std::vector<std::string> dropUnscaled(const Snapshot& base, Snapshot& scaled)
{
    // Everything that follows the scale grows by about scale / 100. Half of that growth is the limit.
    const auto grew = [&](int before, int now) { return now * 200 >= before * (100 + scaled.scale); };
    std::unordered_map<std::string, const Window*> before;
    const auto baseKeys = stableKeys(base), keys = stableKeys(scaled);
    for (const Window& w : base.windows)
        before[baseKeys.at(w.handle)] = &w;
    const auto counterpart = [&](std::uint64_t handle) {
        const auto key = keys.find(handle);
        const auto it = key == keys.end() ? before.end() : before.find(key->second);
        return it == before.end() ? nullptr : it->second;
    };
    for (Window& w : scaled.windows)
        if (const Window* old = counterpart(w.handle))
            w.followed = grew(old->frame.width(), w.frame.width()) && grew(old->frame.height(), w.frame.height());

    std::vector<std::string> dropped;
    std::erase_if(scaled.drawn, [&](const Drawn& d) {
        const Window* old = counterpart(d.handle);
        if (!old)
            return false;
        const auto same = std::find_if(base.drawn.begin(), base.drawn.end(), [&](const Drawn& x) { return x.handle == old->handle && x.text == d.text; });
        if (same == base.drawn.end() || grew(same->ink.width(), d.ink.width()) || grew(same->ink.height(), d.ink.height()))
            return false;
        // Windows draws menus itself and makes room for them, so there is nothing to miss.
        const Window& now = *scaled.find(d.handle);
        const bool menu = plainClass(now.className) == "#32768" || (!now.parent && d.placed && d.room.bottom <= 0);
        if (!d.text.empty() && !menu)
            dropped.push_back(d.text);
        return true;
    });
    std::sort(dropped.begin(), dropped.end());
    dropped.erase(std::unique(dropped.begin(), dropped.end()), dropped.end());
    return dropped;
}

std::vector<Finding> keptSizes(const Snapshot& before, const Snapshot& after, const Snapshot& now)
{
    using Texts = std::map<std::string, const Drawn*>;
    const auto textsOf = [](const Snapshot& s) {
        const auto keys = stableKeys(s);
        Texts texts;
        for (const Drawn& d : s.drawn)
            if (const Window* w = s.find(d.handle); w && s.shown(*w) && !isBlank(d.text) && !d.text.empty())
                texts.emplace(keys.at(d.handle) + ' ' + d.text, &d);
        return texts;
    };
    const Texts old = textsOf(before), wanted = textsOf(after);
    const auto keys = stableKeys(now);
    // Nearer to the size of before in both directions, and a start at the new scale made a difference that can be seen
    const auto kept = [](const Rect& a, const Rect& b, const Rect& x) {
        const auto nearer = [](int from, int to, int is) { return std::abs(is - from) < std::abs(is - to); };
        return std::abs(a.height() - b.height()) >= 2 && nearer(a.height(), b.height(), x.height())
            && (a.width() == b.width() || nearer(a.width(), b.width(), x.width()));
    };
    struct Count {
        int kept = 0, all = 0;
        std::vector<std::string> texts;
        const Window* first = nullptr;
        Rect where;
    };
    std::map<std::uint64_t, Count> tops;
    std::set<std::string> seen;
    for (const Drawn& d : now.drawn) {
        const Window* w = now.find(d.handle);
        if (!w || !now.shown(*w) || d.text.empty() || isBlank(d.text) || now.topOf(*w).awareness == Awareness::unaware || isPassing(now.topOf(*w)))
            continue;
        const std::string key = keys.at(d.handle) + ' ' + d.text;
        const auto a = old.find(key), b = wanted.find(key);
        if (a == old.end() || b == wanted.end() || !seen.insert(key).second)
            continue;
        Count& c = tops[now.topOf(*w).handle];
        ++c.all;
        if (!kept(a->second->ink, b->second->ink, d.ink))
            continue;
        if (!c.kept++) {
            c.first = w;
            c.where = d.placed ? d.ink.moved(w->client.left, w->client.top) : w->frame;
        }
        c.texts.push_back(d.text);
    }
    std::vector<Finding> found;
    for (const auto& [handle, c] : tops) {
        if (!c.kept)
            continue;
        Finding f;
        f.rule = Rule::keptSize;
        f.place = keys.at(c.first->handle);
        f.key = std::string(ruleName(f.rule)) + ' ' + keys.at(handle) + ' ' + std::to_string(now.scale);
        f.window = now.find(handle)->text;
        f.control = c.first->parent ? c.first->className : std::string();
        if (!c.first->name.empty() && c.first->name != c.texts.front())
            f.control += ' ' + c.first->name;
        f.id = c.first->id > 0 && c.first->id < 0x10000 && !plainClass(c.first->className).starts_with("windowsforms") ? c.first->id : 0;
        f.text = c.texts.front();
        f.message = format("%d of %d texts in this window still have the size for %d%%", c.kept, c.all, before.scale);
        constexpr std::size_t shown = 5;
        for (std::size_t i = 1; i < c.texts.size() && i < shown; ++i)
            f.message += (i == 1 ? ", also \"" : ", \"") + shortened(c.texts[i], 40) + '"';
        f.where = c.where;
        f.top = handle;
        found.push_back(std::move(f));
    }
    return found;
}

Verdict compare(const std::vector<Finding>& base, std::vector<Finding> scaled, int scale)
{
    std::map<std::string, const Finding*> old;
    for (const Finding& f : base)
        old.emplace(f.key, &f);
    Verdict v;
    for (Finding& f : scaled) {
        const auto same = old.find(f.key);
        // More than twice the share of the text, and more than rounding and a scale of 200% can explain
        const Finding* less = same != old.end() && f.rule == Rule::cutText && f.lost > 2 * same->second->lost + 2
                && 1LL * f.lost * same->second->size > 2LL * same->second->lost * f.size ? same->second : nullptr;
        if (less)
            f.message += format(", at %d%% only %d of %d px", scale, less->lost, less->size);
        if ((same == old.end() && !f.known) || less)
            (isNote(f.rule) ? v.notes : v.problems).push_back(std::move(f));
        else if (f.rule == Rule::cutText || f.rule == Rule::tooBig)
            v.before.push_back(std::move(f));   // the other rules see intended layouts at 100% too
    }
    return v;
}

Verdict compareChange(const std::vector<Finding>& base, const std::vector<Finding>& start, const std::vector<Finding>& now, int scale)
{
    const Verdict atFirst = compare(base, now);
    std::set<std::string> fresh;
    for (const auto* list : {&atFirst.problems, &atFirst.notes})
        for (const Finding& f : *list)
            fresh.insert(f.key);
    Verdict v = compare(start, now, scale);
    for (auto* list : {&v.problems, &v.notes})
        std::erase_if(*list, [&](const Finding& f) { return !fresh.contains(f.key); });
    v.before.clear();
    return v;
}

void Known::drop(Verdict& v)
{
    std::erase_if(v.problems, [&](const Finding& f) { return !problems_.insert(f.key).second; });
    for (auto* list : {&v.before, &v.notes})
        std::erase_if(*list, [&](const Finding& f) { return problems_.contains(f.key) || !others_.insert(f.key).second; });
}

Coverage coverage(const Snapshot& s, const std::vector<Finding>& found)
{
    Coverage c;
    std::set<std::string> known;
    for (const Finding& f : found)
        known.insert(f.place);
    const auto keys = stableKeys(s);
    std::set<std::uint64_t> drew, topsThatDrew, mixed;
    for (const Drawn& d : s.drawn) {
        const Window* w = s.find(d.handle);
        if (!w || !s.shown(*w))
            continue;
        drew.insert(d.handle);
        if (isBlank(d.text) || scrolls(*w) || s.topOf(*w).awareness == Awareness::unaware)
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
            if (s.fake && onlyReal(w))
                c.notChecked.push_back(name + ": a fake scale is not reliable for this kind of program, use real");
            else if (w.stretched)
                c.notChecked.push_back(name + ": the program takes the scale only when it starts, Windows stretches it as a picture");
            else if (w.awareness == Awareness::unaware)
                c.notChecked.push_back(name + ": the program is not DPI aware, Windows stretches it as a picture");
            else if (w.partly)
                c.notChecked.push_back(name + ": it has more elements than rsScaled can look at, not all of them were checked");
            else if (!topsThatDrew.contains(w.handle) && onlyReal(w) && !tellsSizeOfTexts(w))
                c.notChecked.push_back(name + ": it draws its texts itself, so text that is cut off was not checked, only the size of the window");
            else if (!topsThatDrew.contains(w.handle))
                c.notChecked.push_back(name + ": no text that could be checked was seen");
            continue;
        }
        // A browser or WPF as a part of a window that has texts of its own
        const bool toldAlready = top.awareness == Awareness::unaware || (onlyReal(top) && (s.fake || !tellsSizeOfTexts(top)));
        if (onlyReal(w) && !toldAlready && (s.fake || !tellsSizeOfTexts(w)) && !visiblePart(s, w).empty() && mixed.insert(top.handle).second)
            c.notChecked.push_back((top.text.empty() ? top.className : top.text) + ": a part of it draws its texts itself, "
                + (tellsSizeOfTexts(w) ? "and they are only checked at a real scale" : "so text that is cut off was not checked there"));
        if (!hasCaption(w) || known.contains(keys.at(w.handle)) || drew.contains(w.handle) || !topsThatDrew.contains(top.handle) || top.awareness == Awareness::unaware)
            continue;
        // Windows does not paint what is scrolled out of its container.
        (visiblePart(s, w).empty() ? c.hidden : c.unseen).push_back(w.text);
    }
    return c;
}

void addSameTexts(const Snapshot& s, Coverage& c)
{
    // Only what a translator would touch
    const auto hasWord = [](const std::string& text) {
        return std::count_if(text.begin(), text.end(), [](char x) { return static_cast<unsigned char>(x) >= 0x80 || (x >= 'a' && x <= 'z') || (x >= 'A' && x <= 'Z'); }) > 1;
    };
    std::map<std::uint64_t, int> longer;    // for each top-level window
    std::map<std::uint64_t, std::set<std::string>> same;
    for (const Drawn& d : s.drawn) {
        const Window* w = s.find(d.handle);
        if (!w || !s.shown(*w) || !hasWord(d.text) || isPassing(s.topOf(*w)) || s.topOf(*w).awareness == Awareness::unaware)
            continue;
        const std::uint64_t top = s.topOf(*w).handle;
        longer[top] += d.longer;
        if (!d.longer)
            same[top].insert(d.text);
    }
    std::set<std::string> texts;
    for (const auto& [top, list] : same) {
        if (longer[top]) {
            texts.insert(list.begin(), list.end());
        } else {
            const Window& w = *s.find(top);
            c.notChecked.push_back((w.text.empty() ? w.className : w.text) + ": no text got longer, the program does not take them from its resources");
        }
    }
    c.sameText.assign(texts.begin(), texts.end());
}
