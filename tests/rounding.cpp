// How often rounding alone gives a report. Makes windows of WPF by chance, with controls that lie on each other and stick out by a few units,
// makes everything larger by the same factor, as WPF does, and rounds the places. Nothing is worse at the other scale then, so
// every problem is a false alarm. rounding [windows] [first number of the random numbers]
#include "elements.h"
#include "rules.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>

namespace {

struct Place {
    double left, top, right, bottom;    // units
};

int pixel(double units, double scale) { return static_cast<int>(std::floor(units * scale + 0.5)); }

struct Layout {
    std::vector<Element> elements;
    std::vector<Place> places;

    int add(int parent, int type, Place place, const std::string& text = {})
    {
        elements.push_back({parent, type, false, {}, {}, text});
        places.push_back(place);
        return static_cast<int>(elements.size()) - 1;
    }

    Snapshot at(double scale) const
    {
        const auto rect = [&](const Place& p) { return Rect{pixel(p.left, scale), pixel(p.top, scale), pixel(p.right, scale), pixel(p.bottom, scale)}; };
        Snapshot s;
        s.scale = pixel(100, scale);
        s.work = {0, 0, 5000, 5000};
        Window w;
        w.handle = 7;
        w.style = 0x10C00000;
        w.visible = true;
        w.frame = w.client = rect({100, 100, 500, 500});
        w.awareness = Awareness::system;
        w.dpi = pixel(96, scale);
        w.className = "HwndWrapper[a;;1]";
        s.windows.push_back(w);
        s.index();
        auto list = elements;
        for (std::size_t i = 0; i < list.size(); ++i)
            list[i].where = rect(places[i]);
        addElements(s, 7, list);
        return s;
    }
};

class Maker {
public:
    explicit Maker(unsigned first) : numbers_(first) {}

    Layout make()
    {
        constexpr int text = 50020;
        constexpr double line = 15.96;      // of the usual font
        Layout l;
        whole_ = number(0, 1);
        for (int i = number(1, 8); i; --i) {
            const double x = 100 + size(0, 350), y = 100 + size(0, 350), right = x + size(20, 200), bottom = y + size(15, 60);
            int in = -1;
            if (number(0, 1)) {
                constexpr int boxes[] = {50033, 50025, 50026, 50018};
                in = l.add(-1, boxes[number(0, 3)], {x + number(-6, 3), y + number(-6, 3), right + number(-3, 6), bottom + number(-3, 6)});
            }
            switch (number(0, 4)) {
            case 0: {
                const double half = (right - x + size(-12, 4)) / 2, middle = (x + right) / 2, top = (y + bottom - line) / 2;
                l.add(l.add(in, 50000, {x, y, right, bottom}), text, {middle - half, top, middle + half, top + line}, "Button");
                break;
            }
            case 1: l.add(in, text, {x, y, right, y + line}, "Label"); break;
            case 2: l.add(in, 50004, {x, y, right, bottom}); break;
            case 3: l.add(l.add(in, 50002, {x, y, right, y + number(15, 17)}), text, {x + 18, y, right + number(-5, 3), y + line}, "Box"); break;
            case 4: {
                const int tab = l.add(in, 50019, {x, y, right, y + 20});
                l.add(tab, text, {x + 6, y + 2, right - 6, y + 2 + line}, "Tab");
                l.add(tab, text, {x + 4, y + number(18, 20), right, y + 20 + line}, "On the page");
            }
            }
        }
        return l;
    }

private:
    int number(int from, int to) { return from + static_cast<int>(numbers_() % static_cast<unsigned>(to - from + 1)); }
    double size(int from, int to) { return number(from, to) + (whole_ ? 0 : number(0, 24) * 0.04); }

    std::mt19937 numbers_;      // the same on every machine
    bool whole_ = true;
};

} // namespace

int main(int argc, char** argv)
{
    const int windows = argc > 1 ? std::atoi(argv[1]) : 3000;
    Maker maker(argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 1);
    std::map<std::string, int> wrong;
    int all = 0;
    for (int i = 0; i < windows; ++i) {
        const Layout layout = maker.make();
        const Snapshot base = layout.at(1);
        const auto before = findProblems(base);
        for (const double scale : {1.25, 1.5, 1.75, 2.0})
            for (const Finding& f : compare(before, findProblems(layout.at(scale), &base)).problems) {
                ++wrong[ruleName(f.rule)];
                if (++all <= 10)
                    std::printf("window %d at %d%%: %s, %s \"%s\", %s\n", i, pixel(100, scale), ruleName(f.rule), f.control.c_str(), f.text.c_str(), f.message.c_str());
            }
    }
    std::printf("%d false alarms in %d looks\n", all, windows * 4);
    for (const auto& [rule, count] : wrong)
        std::printf("  %s %d\n", rule.c_str(), count);
    return all * 100 > windows * 4;     // one in a hundred of these is much more than one in a hundred of real windows
}
