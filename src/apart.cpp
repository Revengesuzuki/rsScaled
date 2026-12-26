#include "apart.h"

#include "snapshot.h"

#include <algorithm>
#include <map>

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
            out.push_back("the window \"" + seen.title + "\" is there only " + when);
    }
}

} // namespace

std::vector<std::string> apart(const std::vector<TopWindows>& with, const std::vector<TopWindows>& without)
{
    std::vector<std::string> out;
    const auto a = count(with), b = count(without);
    beyond(a, b, "while rsScaled looks at the program", out);
    beyond(b, a, "without rsScaled", out);
    return out;
}
