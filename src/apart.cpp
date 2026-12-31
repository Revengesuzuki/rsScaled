#include "apart.h"

#include "rules.h"

#include <algorithm>
#include <map>
#include <set>

namespace {

struct Seen {
    std::string title;
    std::vector<int> times;     // how often it was there, for each start
};

std::string keyOf(const TopWindow& w)
{
    std::string key = plainClass(w.className) + '\n';
    for (const char c : w.title)
        if (c < '0' || c > '9')
            key += c;
    return key;
}

std::map<std::string, Seen> count(const std::vector<TopWindows>& starts)
{
    std::map<std::string, Seen> all;
    for (std::size_t i = 0; i < starts.size(); ++i)
        for (const TopWindow& w : starts[i])
            if (!w.title.empty()) {
                Seen& seen = all[keyOf(w)];
                seen.title = w.title;
                seen.times.resize(starts.size());
                ++seen.times[i];
            }
    return all;
}

void beyond(const std::map<std::string, Seen>& a, const std::map<std::string, Seen>& b, const char* when, std::vector<std::string>& out)
{
    for (const auto& [key, seen] : a) {
        const auto other = b.find(key);
        const int most = other == b.end() ? 0 : *std::max_element(other->second.times.begin(), other->second.times.end());
        if (*std::min_element(seen.times.begin(), seen.times.end()) > most)
            out.push_back("the window \"" + shortened(seen.title) + "\" is there only " + when);
    }
}

// The windows that every start has, each with its counterparts. Several with the same title are told apart by their order.
std::vector<std::vector<const TopWindow*>> inAll(const std::vector<const TopWindows*>& starts)
{
    std::map<std::pair<std::string, int>, std::vector<const TopWindow*>> all;
    for (const TopWindows* start : starts) {
        std::map<std::string, int> times;
        for (const TopWindow& w : *start) {
            const std::string key = keyOf(w);
            all[{key, times[key]++}].push_back(&w);
        }
    }
    std::vector<std::vector<const TopWindow*>> out;
    for (auto& [key, windows] : all)
        if (windows.size() == starts.size())
            out.push_back(std::move(windows));
    return out;
}

bool sameSize(const std::vector<const TopWindow*>& windows)
{
    const TopWindow& first = *windows.front();
    return std::all_of(windows.begin(), windows.end(), [&](const TopWindow* w) {
        const Rect &a = w->inside, &b = first.inside;
        return !w->picture.empty() && w->picture.width == first.picture.width && w->picture.height == first.picture.height
            && a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
    });
}

// Box around the pixels that are the same in all starts of a kind and different in the other. Only squares of 8x8 count
// in which a quarter of the pixels is like that, and not when all of them are in one column, because a cursor is a narrow
// line. The frame is left out, because its color depends on what else is on the screen.
Rect stableDifference(const std::vector<const TopWindow*>& windows, std::size_t with)
{
    constexpr int square = 8;
    const Picture &a = windows.front()->picture, &b = windows[with]->picture;
    const Rect in = intersect(windows.front()->inside, {0, 0, a.width, a.height});
    const auto same = [&](std::size_t from, std::size_t to, int x, int y) {
        const std::uint32_t c = windows[from]->picture.at(x, y);
        if (c == restless)
            return false;
        for (std::size_t i = from + 1; i < to; ++i)
            if (windows[i]->picture.at(x, y) != c)
                return false;
        return true;
    };
    Rect box;
    std::set<int> columns;
    for (int top = in.top; top < in.bottom; top += square)
        for (int left = in.left; left < in.right; left += square) {
            int n = 0;
            Rect part{in.right, in.bottom, 0, 0};
            for (int y = top; y < std::min(top + square, in.bottom); ++y)
                for (int x = left; x < std::min(left + square, in.right); ++x)
                    if (a.at(x, y) != b.at(x, y) && same(0, with, x, y) && same(with, windows.size(), x, y)) {
                        ++n;
                        part = {std::min(part.left, x), std::min(part.top, y), std::max(part.right, x + 1), std::max(part.bottom, y + 1)};
                    }
            if (n < square * square / 4)
                continue;
            columns.insert(left);
            box = box.empty() ? part : Rect{std::min(box.left, part.left), std::min(box.top, part.top),
                std::max(box.right, part.right), std::max(box.bottom, part.bottom)};
        }
    return columns.size() > 1 ? box : Rect{};
}

} // namespace

Picture steady(const std::vector<Picture>& pictures)
{
    Picture last = pictures.back();
    for (const Picture& p : pictures) {
        if (p.width != last.width || p.height != last.height)
            return {};
        for (std::size_t i = 0; i < p.pixels.size(); ++i)
            if (p.pixels[i] != pictures.back().pixels[i])
                last.pixels[i] = restless;
    }
    return last;
}

std::vector<Look> looks(const std::vector<TopWindows>& with, const std::vector<TopWindows>& without)
{
    std::vector<const TopWindows*> starts;
    for (const auto* kind : {&with, &without})
        for (const TopWindows& start : *kind)
            starts.push_back(&start);
    std::vector<Look> out;
    for (const auto& windows : inAll(starts)) {
        if (!sameSize(windows))
            continue;
        Look look{windows.front()};
        for (const bool active : {true, false}) {
            std::vector<const TopWindow*> alike;
            std::size_t n = 0;      // of the starts in "with"
            for (std::size_t i = 0; i < windows.size(); ++i)
                if (windows[i]->active == active) {
                    alike.push_back(windows[i]);
                    n += i < with.size();
                }
            const int both = static_cast<int>(std::min(n, alike.size() - n));
            if (!both)
                continue;
            const Rect where = stableDifference(alike, n);
            if (where.empty() || both > look.starts)
                look = {windows.front(), alike.front(), alike[n], where, both};
            if (where.empty())
                break;
        }
        out.push_back(look);
    }
    return out;
}

std::vector<std::string> apart(const std::vector<TopWindows>& with, const std::vector<TopWindows>& without)
{
    std::vector<std::string> out;
    const auto a = count(with), b = count(without);
    beyond(a, b, "while rsScaled looks at the program", out);
    beyond(b, a, "without rsScaled", out);
    return out;
}
