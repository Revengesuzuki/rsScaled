#include "snapshot.h"

#include "elements.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <istream>
#include <map>
#include <regex>

Rect intersect(const Rect& a, const Rect& b)
{
    Rect r{std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
    return r.empty() ? Rect{} : r;
}

const Window* Snapshot::find(std::uint64_t handle) const
{
    const auto it = byHandle_.find(handle);
    return it == byHandle_.end() ? nullptr : &windows[it->second];
}

const Window* Snapshot::parentOf(const Window& w) const
{
    return w.parent ? find(w.parent) : nullptr;
}

const Window& Snapshot::topOf(const Window& w) const
{
    const Window* top = &w;
    while (const Window* parent = parentOf(*top))
        top = parent;
    return *top;
}

bool Snapshot::shown(const Window& w) const
{
    if (w.frame.empty())
        return false;
    for (const Window* x = &w; x; x = parentOf(*x))
        if (!x->visible)
            return false;
    return true;
}

void Snapshot::index()
{
    byHandle_.clear();
    for (std::size_t i = 0; i < windows.size(); ++i)
        byHandle_[windows[i].handle] = i;
}

std::string escapeField(const std::string& s)
{
    std::string out;
    for (const char c : s) {
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '\t': out += "\\t"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        default: out += c;
        }
    }
    return out;
}

namespace {

std::string unescapeField(const std::string& s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 == s.size()) {
            out += s[i];
            continue;
        }
        switch (s[++i]) {
        case 't': out += '\t'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        default: out += s[i];
        }
    }
    return out;
}

// Reads the fields of one line in order and remembers whether any of them was missing or not a number.
class Fields {
public:
    explicit Fields(const std::string& line) : line_(line) {}

    std::string text()
    {
        if (at_ > line_.size()) {
            ok_ = false;
            return {};
        }
        const std::size_t end = std::min(line_.find('\t', at_), line_.size());
        std::string field = line_.substr(at_, end - at_);
        at_ = end + 1;
        return field;
    }

    template <class T> T number()
    {
        const std::string field = text();
        T value{};
        const auto r = std::from_chars(field.data(), field.data() + field.size(), value);
        if (r.ec != std::errc{} || r.ptr != field.data() + field.size())
            ok_ = false;
        return value;
    }

    // Some programs draw into a room as large as an int can tell. A smaller number means the same and leaves room for sums.
    Rect rect()
    {
        const auto side = [this] { return std::clamp(number<int>(), -1'000'000, 1'000'000); };
        Rect r;
        r.left = side();
        r.top = side();
        r.right = side();
        r.bottom = side();
        return r;
    }

    bool ok() const { return ok_; }
    bool more() const { return ok_ && at_ <= line_.size(); }

private:
    const std::string& line_;
    std::size_t at_ = 0;
    bool ok_ = true;
};

} // namespace

namespace {

// Puts the text of before in the place of a longer one, so that both starts have the same names for everything.
class Restorer {
public:
    void add(const std::string& before, const std::string& after, const std::string& tail, const std::string& added)
    {
        texts_[after] = before;
        // Programs also show the lines of a text one by one.
        for (std::size_t a = 0, b = 0; a != std::string::npos && b != std::string::npos;) {
            const std::size_t endA = before.find_first_of("\r\n\t", a), endB = after.find_first_of("\r\n\t", b);
            if (const std::string line = after.substr(b, endB - b); line != before.substr(a, endA - a))
                texts_.emplace(line, before.substr(a, endA - a));
            a = endA == std::string::npos ? endA : endA + 1;
            b = endB == std::string::npos ? endB : endB + 1;
        }
        if (added.size() > tail.size())
            ends_[added] = tail;
    }

    bool restore(std::string& text) const
    {
        if (const auto it = texts_.find(text); it != texts_.end()) {
            text = it->second;
            return true;
        }
        for (const auto& [added, tail] : ends_)     // "14 pages pag", where the program has put in the number
            if (text.size() > added.size() && text.ends_with(added)) {
                text.replace(text.size() - added.size(), added.size(), tail);
                return true;
            }
        return inside(text);
    }

private:
    // "Folder: Copies", which the program puts together from two texts
    bool inside(std::string& text) const
    {
        if (const auto it = parts_.find(text); it != parts_.end()) {
            text = it->second.first;
            return it->second.second;
        }
        std::string out = text;
        bool any = false;
        for (const auto& [after, before] : texts_) {
            if (after.size() < 6 || after.size() >= text.size())
                continue;
            if ((work_ += text.size()) > 50'000'000)    // seconds, for a program with very many texts
                break;
            if (const std::size_t at = out.find(after); at != std::string::npos) {
                out.replace(at, after.size(), before);
                any = true;
            }
        }
        parts_.emplace(text, std::pair(out, any));
        text = std::move(out);
        return any;
    }

    mutable std::unordered_map<std::string, std::pair<std::string, bool>> parts_;
    mutable std::size_t work_ = 0;
    struct LongestFirst {
        bool operator()(const std::string& a, const std::string& b) const { return a.size() != b.size() ? a.size() > b.size() : a < b; }
    };
    std::map<std::string, std::string, LongestFirst> texts_;
    std::map<std::string, std::string> ends_;
};

} // namespace

bool readSnapshot(std::istream& in, Snapshot& out, std::string& error)
{
    out = {};
    std::string line;
    if (!std::getline(in, line) || line != "rsscaled 1") {
        error = "not a snapshot of this version";
        return false;
    }
    // Windows allows 10,000 windows for a program, 50 of them in each other, and the probe writes down 20,000 texts.
    constexpr std::size_t most = 20000;
    constexpr int deepest = 200;
    std::unordered_map<std::uint64_t, int> known;   // how deep in others each window is
    bool ended = false;
    Restorer restorer;
    std::map<std::uint64_t, std::vector<Element>> elements;     // for each top-level window
    std::size_t elementCount = 0;
    for (int number = 2; std::getline(in, line); ++number) {
        Fields f(line);
        const std::string kind = f.text();
        if (kind == "work") {
            out.work = f.rect();
        } else if (kind == "screen") {
            out.screen = f.rect();
        } else if (kind == "other") {
            if (const Rect work = f.rect(); out.otherWork.size() < 64)
                out.otherWork.push_back(work);
        } else if (kind == "window") {
            Window w;
            w.handle = f.number<std::uint64_t>();
            w.parent = f.number<std::uint64_t>();
            w.id = f.number<int>();
            w.style = f.number<std::uint32_t>();
            w.exStyle = f.number<std::uint32_t>();
            w.visible = f.number<int>() != 0;
            w.frame = f.rect();
            w.client = f.rect();
            w.awareness = static_cast<Awareness>(std::clamp(f.number<int>(), 0, 2));
            w.dpi = f.number<int>();
            w.className = unescapeField(f.text());
            w.text = unescapeField(f.text());
            // A window comes after its parent. Otherwise the way up from it could lead nowhere, or round in a circle.
            if (f.ok() && w.parent && !known.contains(w.parent)) {
                error = "line " + std::to_string(number) + " of the snapshot has a window without its parent";
                return false;
            }
            const int depth = w.parent && f.ok() ? known[w.parent] + 1 : 0;
            if (depth > deepest) {
                error = "line " + std::to_string(number) + " of the snapshot has a window that is too deep in others";
                return false;
            }
            // One that got another parent in this moment is there twice.
            if (known.emplace(w.handle, depth).second)
                out.windows.push_back(std::move(w));
        } else if (kind == "drawn") {
            Drawn d;
            d.handle = f.number<std::uint64_t>();
            d.room = f.rect();
            d.ink = f.rect();
            d.flags = f.number<std::uint32_t>();
            d.placed = f.number<int>() != 0;
            d.text = unescapeField(f.text());
            while (f.more())
                d.boxes.push_back(f.rect());
            out.drawn.push_back(std::move(d));
        } else if (kind == "longer") {
            const std::string before = unescapeField(f.text()), after = unescapeField(f.text());
            const std::string tail = unescapeField(f.text()), added = unescapeField(f.text());
            restorer.add(before, after, tail, added);
            out.longerTexts.emplace_back(before, after);
        } else if (kind == "element") {
            auto& list = elements[f.number<std::uint64_t>()];
            Element e;
            e.parent = f.number<int>();
            e.type = f.number<int>();
            e.offscreen = f.number<int>() != 0;
            e.where = f.rect();
            e.id = unescapeField(f.text());
            e.text = unescapeField(f.text());
            list.push_back(std::move(e));
            if (++elementCount > most) {
                error = "the snapshot has more elements than rsScaled can look at";
                return false;
            }
        } else if (kind == "end") {
            ended = true;
            break;
        }
        if (out.windows.size() > most || out.drawn.size() > most || out.longerTexts.size() > most) {
            error = "the snapshot has more windows or texts than rsScaled can look at";
            return false;
        }
        if (!f.ok()) {
            error = "line " + std::to_string(number) + " of the snapshot is damaged";
            return false;
        }
    }
    if (!ended) {
        error = "the snapshot is not complete";
        return false;
    }
    for (Window& w : out.windows)
        w.longer = restorer.restore(w.text);
    for (Drawn& d : out.drawn)
        d.longer = restorer.restore(d.text);
    out.index();
    for (const auto& [top, list] : elements)
        addElements(out, top, list);
    return true;
}

std::string wrongScale(const Snapshot& s)
{
    // Windows and the percentage are both rounded: 110% are 106 DPI, and these are 110% again.
    const int expected = 96 * s.scale / 100;
    for (const Window& w : s.windows)
        if (!w.parent && w.awareness != Awareness::unaware && std::abs(w.dpi - expected) > 1)
            return "the program saw " + std::to_string(w.dpi) + " DPI instead of " + std::to_string(expected);
    return {};
}

namespace {

std::string withoutMadeUpPart(const std::string& className)
{
    std::string s = className;
    std::transform(s.begin(), s.end(), s.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    if (s.starts_with("windowsforms")) {
        // WindowsForms10.BUTTON.app.0.141b42a_r6_ad1
        const auto first = s.find('.');
        const auto second = first == std::string::npos ? first : s.find('.', first + 1);
        return s.substr(0, second);
    }
    if (s.starts_with("afx:"))
        return "afx";
    // Others put an identifier or an address into the name: "avalonia-359e0588-3b05-4f9a-8738-05bf3be1e0ab"
    static const std::regex madeUp("[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}|[0-9a-f]{16}");
    return std::regex_replace(s, madeUp, "*");
}

} // namespace

// The rules ask for the same few names again for every pair of windows.
std::string plainClass(const std::string& className)
{
    static std::unordered_map<std::string, std::string> known;
    if (const auto it = known.find(className); it != known.end())
        return it->second;
    if (known.size() == 1000)
        known.clear();
    return known[className] = withoutMadeUpPart(className);
}

std::unordered_map<std::uint64_t, std::string> stableKeys(const Snapshot& s)
{
    std::unordered_map<std::uint64_t, std::string> keys;
    std::map<std::string, int> seen;
    for (const Window& w : s.windows) {
        const std::string cls = plainClass(w.className);
        std::string key = w.parent ? keys[w.parent] : std::string();
        key += '/' + cls;
        // Main windows come in the order they were last used, so only the title tells them apart.
        // Numbers in it may be a clock or a size.
        if (!w.parent) {
            key += '(';
            for (const char c : w.text)
                if (c < '0' || c > '9')
                    key += c;
            key += ')';
        }
        // Windows Forms uses the handle as the id, which is different every time.
        if (w.id > 0 && w.id < 0x10000 && !cls.starts_with("windowsforms"))
            key += '#' + std::to_string(w.id);
        if (!w.name.empty()) {
            key += '#';
            for (const char c : w.name)
                if (c < '0' || c > '9')
                    key += c;
        }
        key += '.' + std::to_string(seen[key]++);
        keys[w.handle] = std::move(key);
    }
    return keys;
}

std::string longerName(const Snapshot& s, const std::string& name)
{
    const auto spoken = [](const std::string& text) {   // "&&" stands for one "&", a single one marks a key
        std::string out;
        for (std::size_t i = 0; i < text.size(); ++i)
            if (text[i] != '&' || ++i < text.size())
                out += text[i];
        return out;
    };
    const auto same = [](char a, char b) {
        const auto small = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return small(a) == small(b);
    };
    for (const auto& [before, after] : s.longerTexts)
        if (const std::string old = spoken(before); std::equal(old.begin(), old.end(), name.begin(), name.end(), same))
            return spoken(after);
    return {};
}
