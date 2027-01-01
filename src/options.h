#pragma once

#include <string>
#include <vector>

enum class Mode { real, fake };

struct Options {
    Mode mode = Mode::fake;
    std::vector<int> scales = {150};
    int screenWidth = 1920, screenHeight = 1080;    // only on a GitHub-hosted runner
    bool screenGiven = false;
    std::vector<std::string> press;     // names of elements to press, in order
    int settle = 1500;                  // ms without a change before measuring
    int timeout = 30000;                // ms to wait for the first window
    std::string json;                   // file for the JSON report
    std::string pictures;               // folder for the pictures
    std::string keep;                   // folder for the raw snapshots
    bool strict = false;
    bool change = false;                // also change the scale while the program runs
    int longer = 0;                     // also start with texts that are so many percent longer
    bool help = false, version = false;
    std::string program;
    std::vector<std::string> arguments; // everything after the program
};

// Returns an empty string, or what is wrong with the command line.
std::string parseOptions(const std::vector<std::string>& args, Options& out);

extern const char* const usage;
