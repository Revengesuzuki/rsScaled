// at-scale <percent> <command...>: gives a GitHub-hosted runner a screen of 1920x1080 at this scale, runs the command, and
// puts everything back. This is how a fake run is tried on a display that is not at 100%, as many people have it. With 100
// the screen stays the same for several runs at once, which would otherwise change it under each other.
#include "display.h"

#include <windows.h>

#include <cstdio>
#include <process.h>

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3)
        return 2;
    Display display;
    std::string problem = display.setSize(1920, 1080);      // a small screen does not offer every scale
    if (problem.empty())
        problem = display.setScale(_wtoi(argv[1]));
    if (!problem.empty()) {
        std::fprintf(stderr, "at-scale: %s\n", problem.c_str());
        return 2;
    }
    return static_cast<int>(_wspawnvp(_P_WAIT, argv[2], argv + 2));
}
