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
    Picture picture = {};       // empty when nobody took one, pixels that never came to rest are "restless"
};
using TopWindows = std::vector<TopWindow>;

inline constexpr std::uint32_t restless = 0xFF000000;   // no color of a picture

// The last of several pictures of a window, with the pixels marked that were not the same in all of them. Empty when the
// window changed its size.
Picture steady(const std::vector<Picture>& pictures);

// One line for each window that every start in "with" has more often than any start in "without", and the other way round.
// Titles are compared without their numbers, which may be a clock or a size. A window without a title does not count,
// because many programs open one first and name it later.
std::vector<std::string> apart(const std::vector<TopWindows>& with, const std::vector<TopWindows>& without);

// How a window looks in the starts of the two kinds. What is in front looks different from what is not, so only starts that
// agree in this are compared.
struct Look {
    const TopWindow* first = nullptr;       // from the very first start
    const TopWindow* with = nullptr;        // from a start of each kind, null when none agree
    const TopWindow* without = nullptr;
    Rect where = {};                        // in pixels of the picture: the same in the starts of a kind, different in the other kind
    int starts = 0;                         // so many of each kind were compared
};

// One for each window that every start has, with pictures of the same size. A cursor that blinks is not a difference, and
// neither is a clock or a part that moves.
std::vector<Look> looks(const std::vector<TopWindows>& with, const std::vector<TopWindows>& without);
