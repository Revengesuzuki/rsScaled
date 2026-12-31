#include "elements.h"

#include <algorithm>
#include <string_view>

namespace {

constexpr std::uint32_t wsVisible = 0x10000000;
constexpr std::uint32_t wsChild = 0x40000000;
constexpr std::uint32_t wsClipSiblings = 0x04000000;
constexpr std::uint32_t wsScrollBars = 0x00300000;
constexpr std::uint32_t wsExTransparent = 0x00000020;

struct Kind {
    int type;
    const char* name;       // the rules know these by their ends
    bool opaque;            // hides what is under it
    bool holdsText;         // its texts are its own caption, and it cuts them off
    bool closed;            // what is in it scrolls, or somebody typed it
};

constexpr Kind kinds[] = {
    {50000, "Button", true, true, false},
    {50002, "CheckBox.Button", false, true, false},
    {50003, "ComboBox", true, false, true},
    {50004, "Edit", true, false, true},
    {50006, "Image", false, false, false},
    {50008, "ListBox", true, false, true},
    {50013, "RadioButton.Button", false, true, false},
    {50014, "ScrollBar", false, false, true},
    {50015, "msctls_trackbar32", false, false, true},
    {50018, "Tab", false, false, false},
    {50019, "TabItem", false, true, false},
    {50020, "Text", false, true, false},
    {50023, "SysTreeView32", true, false, true},
    {50028, "SysListView32", true, false, true},
    {50030, "Document", true, false, true},
    {50036, "Table", true, false, true},
    {50037, "TitleBar", false, false, true},
};
constexpr int text = 50020, tabItem = 50019, titleBar = 50037, pane = 50033;

Kind kindOf(int type)
{
    for (const Kind& k : kinds)
        if (k.type == type)
            return k;
    return {type, type == pane ? "Pane" : "Element", false, false, false};
}

class Builder {
public:
    Builder(Snapshot& s, const Window& top, const std::vector<Element>& elements)
        : s_(s), elements_(elements), top_(top.handle), awareness_(top.awareness), dpi_(top.dpi), children_(elements.size() + 1)
    {
        for (std::size_t i = 0; i < elements.size(); ++i)
            children_[static_cast<std::size_t>(elements[i].parent + 1)].push_back(i);
    }

    // Returns false when some were too deep.
    bool run()
    {
        add(0, top_, top_, nullptr, false, 0);
        return all_;
    }

private:
    struct Holder {
        std::size_t window;     // place in the list
        Rect client;
    };

    // WPF names a scroll viewer a pane, with its scroll bars in it. A bar without a place stands for something else that said it scrolls.
    bool scrolls(std::size_t i) const
    {
        return std::any_of(children_[i + 1].begin(), children_[i + 1].end(),
            [&](std::size_t c) { return elements_[c].type == 50014 && (elements_[i].type == pane || elements_[c].where.empty()); });
    }

    // As many pixels as this many units have, or more
    int pixels(int units) const { return (units * dpi_ + 95) / 96; }

    // The list of windows begins with the topmost one, and an element lies on those before it.
    void add(std::size_t list, std::uint64_t above, std::uint64_t outer, const Holder* holding, bool scrolled, int depth)
    {
        if (depth > deepestElement) {
            all_ = all_ && children_[list].empty();
            return;
        }
        for (auto it = children_[list].rbegin(); it != children_[list].rend(); ++it) {
            const std::size_t i = *it;
            const Element& e = elements_[i];
            if (e.type == titleBar || e.where.empty() || (scrolled && e.offscreen))
                continue;
            // A tab is only as large as its caption, but its page is in it too. The two may touch.
            const Rect both = list ? intersect(e.where, elements_[list - 1].where) : Rect{};
            const bool page = list && elements_[list - 1].type == tabItem && std::min(both.width(), both.height()) <= pixels(2);
            const std::uint64_t parent = page ? outer : above;
            const Holder* const holder = page ? nullptr : holding;
            const Kind kind = kindOf(e.type);
            const bool letters = e.type == text && std::none_of(children_[i + 1].begin(), children_[i + 1].end(), [&](std::size_t c) { return elements_[c].type == text; });
            if (letters && holder) {
                Window& w = s_.windows[holder->window];
                if (w.text.empty() && e.type == text && w.className != "WPF.Text")
                    w.text = e.text;
                draw(e, w.handle, holder->client);
                continue;
            }
            Window w;
            w.handle = (top_ << 32) + i + 1;
            w.parent = parent;
            w.style = wsChild | wsVisible | wsClipSiblings | (scrolls(i) ? wsScrollBars : 0);
            w.exStyle = kind.opaque || letters ? 0 : wsExTransparent;
            w.visible = true;
            w.frame = w.client = letters ? ink(e) : e.where;
            w.awareness = awareness_;
            w.dpi = dpi_;
            w.className = std::string("WPF.") + kind.name;
            w.name = !e.id.empty() ? e.id : letters ? e.text : std::string();
            const std::uint64_t handle = w.handle;
            s_.windows.push_back(std::move(w));
            if (letters)
                draw(e, handle, ink(e));
            if (kind.closed)
                continue;
            const Holder own{s_.windows.size() - 1, e.where};
            add(i + 1, handle, parent, kind.holdsText ? &own : nullptr, scrolled || scrolls(i), depth + 1);
        }
    }

    // A line has some room above its letters and a little below them. These places are not outlines of letters but rounded sums, so a little
    // more is left out at the other scales. Otherwise what is one unit too large at 100% too would only be reported there.
    Rect ink(const Element& e) const
    {
        Rect r = e.where;
        const int more = dpi_ > 96 ? 1 : 0, above = pixels(3) + more, below = pixels(1) + more;
        if (r.height() > above + below + 4)
            r.top += above, r.bottom -= below;
        if (r.width() > 4 * pixels(1))
            r.left += more * pixels(1), r.right -= more * pixels(1);
        return r;
    }

    void draw(const Element& e, std::uint64_t handle, const Rect& client)
    {
        if (e.text.empty())
            return;
        Drawn d;
        d.handle = handle;
        d.ink = ink(e).moved(-client.left, -client.top);
        if (!e.offscreen)
            d.room = {0, 0, client.width(), client.height()};
        d.text = e.text;
        s_.drawn.push_back(std::move(d));
    }

    Snapshot& s_;
    const std::vector<Element>& elements_;
    std::uint64_t top_;
    Awareness awareness_;
    int dpi_;
    bool all_ = true;
    std::vector<std::vector<std::size_t>> children_;    // of the window itself, and then of each element
};

} // namespace

bool closedElement(int type) { return kindOf(type).closed; }

bool tellsSizeOfTexts(const Window& w) { return plainClass(w.className).starts_with("hwndwrapper["); }

void addElements(Snapshot& s, std::uint64_t top, const std::vector<Element>& elements)
{
    for (std::size_t i = 0; i < elements.size(); ++i)       // a parent comes before its children
        if (elements[i].parent < -1 || elements[i].parent >= static_cast<int>(i))
            return;
    if (const Window* w = s.find(top)) {
        const std::size_t at = static_cast<std::size_t>(&s.topOf(*w) - s.windows.data());
        const bool all = Builder(s, Window(*w), elements).run();
        s.windows[at].partly |= !all || elements.size() >= mostElements;
    }
    s.index();
}

std::string elementLines(std::uint64_t top, const std::vector<Element>& elements)
{
    std::string out;
    for (const Element& e : elements) {
        out += "element\t" + std::to_string(top) + '\t' + std::to_string(e.parent) + '\t' + std::to_string(e.type) + '\t' + (e.offscreen ? '1' : '0');
        for (const int side : {e.where.left, e.where.top, e.where.right, e.where.bottom})
            out += '\t' + std::to_string(side);
        out += '\t' + escapeField(e.id) + '\t' + escapeField(e.text) + '\n';
    }
    return out;
}
