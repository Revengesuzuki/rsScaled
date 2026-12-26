// at-scale <percent> <command...>: sets the display scale of a GitHub-hosted runner, runs the command, and sets it back.
// Somebody's own display is often not at 100%, and this is how a fake run is tried on such a display.
#include "display.h"

#include <windows.h>

#include <cstdio>
#include <process.h>

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3)
        return 2;
    Display display;
    if (const std::string problem = display.setScale(_wtoi(argv[1])); !problem.empty()) {
        std::fprintf(stderr, "at-scale: %s\n", problem.c_str());
        return 2;
    }
    return static_cast<int>(_wspawnvp(_P_WAIT, argv[2], argv + 2));
}
