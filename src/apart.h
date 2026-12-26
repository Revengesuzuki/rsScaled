// Tells whether a program behaves differently while rsScaled is inside it, from the windows it opens with and without, and
// from how they look.
#pragma once

#include "pixels.h"

#include <cstdint>
#include <string>
#include <vector>

// A window of the program as anybody can see it from outside.
struct TopWindow {
    std::string className;
    std::string title;
    std::uint64_t handle = 0;
    bool active = false;        // it has the title bar and the focus of the window that is used
    Rect frame = {};            // screen pixels
    Rect inside = {};           // the client area, in pixels of the picture
    Picture picture = {};       // empty when it says nothing about the scale of the measurement
};
using TopWindows = std::vector<TopWindow>;

// One line for each window that every start in "with" has more often than any start in "without", and the other way round.
// Titles are compared without their numbers, which may be a clock or a size. A window without a title does not count,
// because many programs open one first and name it later.
std::vector<std::string> apart(const std::vector<TopWindows>& with, const std::vector<TopWindows>& without);

// A part of a window that looks the same in every start of one kind and different in the other kind.
struct Redrawn {
    const TopWindow* with = nullptr;        // from the first start of each kind
    const TopWindow* without = nullptr;
    Rect where;                             // in pixels of the picture
};

// A cursor that blinks is not enough, and neither is a clock.
std::vector<Redrawn> redrawn(const std::vector<TopWindows>& with, const std::vector<TopWindows>& without);
