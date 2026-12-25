#pragma once

#include <string>

// Presses the first button, tab, menu item or other element with this name in the windows of a process,
// the way a screen reader would. Returns an empty string, or what went wrong.
std::string press(unsigned long process, const std::string& name);
