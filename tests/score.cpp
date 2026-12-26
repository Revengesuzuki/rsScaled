// score <folder> <scale>: how many of the bugs that plant.exe put into a program the rules found.
// The folder has the snapshots of --keep and planted.tsv. A planted bug counts only when the pixels show a loss.
#include "rules.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace {

struct Planted {
    std::uint64_t window = 0, partner = 0;
    std::string kind, amount;
    int cut = 0, lost = 0, ink = 0;
    Rect after;
    std::string cls, text, picture;
    std::set<std::string> rules;    // that reported it
    bool seen = false;              // it was in a snapshot the way it was planted, in a window that can be checked
};

std::vector<Planted> readPlanted(const std::filesystem::path& file)
{
    std::vector<Planted> list;
    std::ifstream in(file, std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        std::vector<std::string> f;
        std::istringstream parts(line);
        for (std::string part; std::getline(parts, part, '\t');)
            f.push_back(part);
        if (f.size() != 14)
            continue;
        const auto number = [&](int i) { return std::atoi(f[i].c_str()); };
        list.push_back({std::strtoull(f[0].c_str(), nullptr, 10), std::strtoull(f[1].c_str(), nullptr, 10), f[2], f[3], number(4), number(5), number(6),
            {number(7), number(8), number(9), number(10)}, f[11], f[12], f[13], {}, false});
    }
    return list;
}

bool load(const std::filesystem::path& file, int scale, Snapshot& s)
{
    std::ifstream in(file, std::ios::binary);
    std::string error;
    if (!in || !readSnapshot(in, s, error))
        return false;
    s.scale = scale;
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 3)
        return 2;
    const std::filesystem::path folder = argv[1];
    const int scale = std::atoi(argv[2]);
    std::vector<Planted> planted = readPlanted(folder / "planted.tsv");
    std::set<std::string> others;
    for (int step = 0;; ++step) {
        const std::string end = "-" + std::to_string(step) + ".tsv";
        Snapshot base, scaled;
        if (!load(folder / ("100" + end), 100, base) || !load(folder / (argv[2] + end), scale, scaled))
            break;
        const auto keys = stableKeys(scaled);
        auto baseKeys = stableKeys(base);
        const Verdict v = compare(findProblems(base), findProblems(scaled, &base));
        std::set<std::string> known;
        for (Planted& p : planted) {
            const Window* w = scaled.find(p.window);
            if (!w || !scaled.shown(*w) || scaled.topOf(*w).awareness == Awareness::unaware)
                continue;
            const Rect& f = w->frame;
            if (f.left != p.after.left || f.top != p.after.top || f.right != p.after.right || f.bottom != p.after.bottom)
                continue;       // the program put it back
            const std::string key = keys.at(p.window), partner = keys.contains(p.partner) ? keys.at(p.partner) : std::string();
            // A text that nobody saw being drawn at 100% either is in the report as not checked.
            const bool aboutText = p.ink > 0 && !p.text.empty();
            if (aboutText && std::none_of(base.drawn.begin(), base.drawn.end(), [&](const Drawn& d) { return baseKeys[d.handle] == key; }))
                continue;
            p.seen = true;
            known.insert(key);
            known.insert(partner);
            for (const auto* list : {&v.problems, &v.before, &v.notes})
                for (const Finding& found : *list)
                    if (found.place == key || (p.kind == "overlap" && found.place == partner))
                        p.rules.insert(list == &v.before ? "at-100" : ruleName(found.rule));
        }
        for (const Finding& f : v.problems)
            if (!known.contains(f.place))
                others.insert(std::string(ruleName(f.rule)) + " \"" + f.text + "\" " + f.control + ": " + f.message);
    }
    for (Planted& p : planted) {
        const bool real = p.lost > 2;
        std::string rules;
        for (const std::string& r : p.rules)
            rules += (rules.empty() ? "" : ",") + r;
        // The control that was put on the text may touch the other one without hiding a letter. That is no wrong report.
        if (!real && p.kind == "covered")
            p.rules.erase("overlap");
        const bool found = p.rules.size() > p.rules.count("at-100") + p.rules.count("shortened-text") + p.rules.count("window-off-screen");
        const char* result = !p.seen ? "not checked" : p.lost < 0 ? "put back" : real ? found ? "found" : "MISSED" : found ? "ALARM" : "harmless";
        std::printf("%s\t%s\t%s\t%d\t%d/%d\t%s\t%s\t%s\t%s\n", result, p.kind.c_str(), p.amount.c_str(), p.cut, p.lost, p.ink, p.cls.c_str(), p.text.c_str(),
            rules.c_str(), p.picture.c_str());
    }
    for (const std::string& o : others)
        std::printf("other\t%s\n", o.c_str());
    return 0;
}
