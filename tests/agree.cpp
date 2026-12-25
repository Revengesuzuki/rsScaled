// agree <a.tsv> <b.tsv>: how closely two snapshots of the same program match.
// Used to decide for which kinds of programs a fake run may stand in for a real one.
#include "snapshot.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>

int main(int argc, char** argv)
{
    if (argc != 3)
        return 2;
    Snapshot s[2];
    for (int i = 0; i < 2; ++i) {
        std::ifstream in(argv[i + 1], std::ios::binary);
        std::string error;
        if (!readSnapshot(in, s[i], error)) {
            std::printf("%s: %s\n", argv[i + 1], error.c_str());
            return 2;
        }
    }
    std::map<std::string, const Window*> other;
    const auto keys = stableKeys(s[0]), otherKeys = stableKeys(s[1]);
    for (const Window& w : s[1].windows)
        if (s[1].shown(w))
            other[otherKeys.at(w.handle)] = &w;

    int windows = 0, sameSize = 0, texts = 0, sameText = 0, missing = 0;
    for (const Window& a : s[0].windows) {
        if (!s[0].shown(a))
            continue;
        const auto it = other.find(keys.at(a.handle));
        if (it == other.end()) {
            ++missing;
            continue;
        }
        const Window& b = *it->second;
        ++windows;
        const int off = std::max(std::abs(a.frame.width() - b.frame.width()), std::abs(a.frame.height() - b.frame.height()));
        sameSize += off <= 2;
        if (off > 2)
            std::printf("  size %s \"%.40s\" %dx%d and %dx%d\n", a.className.c_str(), a.text.c_str(), a.frame.width(), a.frame.height(), b.frame.width(), b.frame.height());
        for (const Drawn& x : s[0].drawn) {
            if (x.handle != a.handle)
                continue;
            const auto y = std::find_if(s[1].drawn.begin(), s[1].drawn.end(), [&](const Drawn& d) { return d.handle == b.handle && d.text == x.text; });
            if (y == s[1].drawn.end())
                continue;
            ++texts;
            const bool same = std::abs(x.ink.width() - y->ink.width()) <= 1 && std::abs(x.ink.height() - y->ink.height()) <= 1;
            sameText += same;
            if (!same)
                std::printf("  text \"%.40s\" %dx%d and %dx%d\n", x.text.c_str(), x.ink.width(), x.ink.height(), y->ink.width(), y->ink.height());
        }
    }
    std::printf("%d of %d windows have the same size within 2 px, %d of %d texts within 1 px, %d windows only in the first\n", sameSize, windows, sameText, texts, missing);
    return windows && sameSize == windows && sameText == texts && !missing ? 0 : 1;
}
