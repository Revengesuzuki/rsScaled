// replay <base.tsv> <scaled.tsv> <scale> [fake [scale of the display]]: judges two snapshots that --keep saved, without Windows.
// Shows what a changed rule makes of programs that were measured earlier.
#include "report.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

int main(int argc, char** argv)
{
    if (argc < 4)
        return couldNotCheck;
    Snapshot s[2];
    for (int i = 0; i < 2; ++i) {
        std::ifstream in(argv[i + 1], std::ios::binary);
        std::string error;
        if (!readSnapshot(in, s[i], error)) {
            std::printf("%s: %s\n", argv[i + 1], error.c_str());
            return couldNotCheck;
        }
    }
    s[1].scale = std::atoi(argv[3]);
    s[0].fake = s[1].fake = argc > 4;
    if (argc > 5)
        s[0].display = s[1].display = std::atoi(argv[5]);
    const auto unscaled = s[1].fake ? dropUnscaled(s[0], s[1]) : std::vector<std::string>();
    Report r;
    r.version = "replay";
    r.program = argv[2];
    r.mode = s[1].fake ? "fake" : "real";
    r.screen = s[1].screen;
    State state;
    state.name = "snapshot";
    for (const Window& w : s[1].windows)
        state.windows += !w.parent;
    const auto found = findProblems(s[1], &s[0]);
    state.verdict = compare(findProblems(s[0]), found);
    state.coverage = coverage(s[1], found);
    state.coverage.unscaled = unscaled;
    r.scales.push_back({s[1].scale, "", {state}});
    std::fputs(textReport(r).c_str(), stdout);
    return exitCode(r);
}
