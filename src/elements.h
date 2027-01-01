// The elements of a window that draws everything itself, as UI Automation tells them, and what the rules make of them. Knows
// nothing about Windows.
#pragma once

#include "snapshot.h"

#include <string>
#include <vector>

struct Element {
    int parent = -1;            // place in the list, -1 for the window itself
    int type = 0;               // the number of the control type
    bool offscreen = false;     // nothing of it is in sight, whatever its place is
    Rect where;                 // screen pixels. That of a text is as large as the whole text
    std::string id;             // the name that the programmer gave it, often empty
    std::string text;
};

// So many are read of one window. When it has more, or when they lie deeper in each other, the report says that not all was checked.
constexpr std::size_t mostElements = 5000;
constexpr int deepestElement = 100;

// What is in these scrolls, or somebody typed it, so it is not looked at.
bool closedElement(int type);

// Only for windows whose elements tell how large a text is, also when they are a part of another window. The others are left as they are.
bool tellsSizeOfTexts(const Window& w);

// Adds the elements to the snapshot as if they were controls, each text with the place that it was drawn at.
void addElements(Snapshot& s, std::uint64_t top, const std::vector<Element>& elements);

// The lines for the file of a snapshot
std::string elementLines(std::uint64_t top, const std::vector<Element>& elements);
