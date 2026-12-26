// Tells whether a program behaves differently while rsScaled is inside it, from the windows it opens with and without.
#pragma once

#include <string>
#include <vector>

// A window of the program as anybody can see it from outside.
struct TopWindow {
    std::string className;
    std::string title;
};
using TopWindows = std::vector<TopWindow>;

// One line for each window that every start in "with" has more often than any start in "without", and the other way round.
// Titles are compared without their numbers, which may be a clock or a size. A window without a title does not count,
// because many programs open one first and name it later.
std::vector<std::string> apart(const std::vector<TopWindows>& with, const std::vector<TopWindows>& without);
