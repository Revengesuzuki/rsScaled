// Asks UI Automation for the elements in a window of another program.
#pragma once

#include "elements.h"

#include <windows.h>

// Returns an empty string, or what went wrong.
std::string elementsIn(HWND window, std::vector<Element>& out);
