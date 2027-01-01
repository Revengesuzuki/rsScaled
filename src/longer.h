// Makes texts longer, as a translation does, and finds out afterwards what they were. Knows nothing about Windows.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct LongerText {
    std::wstring before, after;
    std::wstring tail, added;   // of a text with a place for something, like "%d pages": how it ends, before and after
};

// Fills in "after" when the text is one that a translator would change. Names of files, addresses and lists for the program
// itself are left alone. Some letters of the text itself are added, so that the font and the breaks between words stay natural.
bool makeLonger(LongerText& text, int percent);

// The resource of a dialog, or a block of 16 strings, with longer texts. Empty when nothing changes or when it is not
// built as it should be. Adds what was changed to "changes".
std::vector<std::uint16_t> longerDialog(const std::uint16_t* data, std::size_t words, int percent, std::vector<LongerText>& changes);
std::vector<std::uint16_t> longerStrings(const std::uint16_t* data, std::size_t words, int percent, std::vector<LongerText>& changes);
