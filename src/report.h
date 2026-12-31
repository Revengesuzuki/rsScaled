#pragma once

#include "rules.h"

#include <string>
#include <vector>

enum ExitCode { nothingFound = 0, problemFound = 1, couldNotCheck = 2 };

// One look at the program: right after start, or after a step was pressed.
struct State {
    std::string name;       // "start", or the names that were pressed so far
    int windows = 0;
    Verdict verdict;
    Coverage coverage;
};

struct ScaleResult {
    int scale = 0;
    std::string error;      // why this scale could not be checked, empty when it was
    std::vector<State> states;
    bool changed = false;   // the program was running at 100% when the display went to this scale
    int longer = 0;         // so many percent were added to the texts of the program
};

struct Report {
    std::string version;
    std::string program;
    std::string mode;       // "real" or "fake"
    Rect screen;
    bool strict = false;    // problems that are also there at 100% count as well
    std::string error;      // nothing could be checked at all
    std::vector<std::string> remarks;
    std::vector<std::string> disturbed;     // what the program does only with the probe inside, or only without it
    std::vector<ScaleResult> scales;
};

ExitCode exitCode(const Report& r);
// A text from somewhere else as a part of one line, without anything that a console or a runner would obey.
std::string plain(const std::string& s);
std::string textReport(const Report& r);
std::string jsonReport(const Report& r);
inline constexpr char jsonStart[] = "{\n  \"tool\": \"rsScaled\"";
