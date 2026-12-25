#pragma once

#include "snapshot.h"

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

struct Picture {
    int width = 0, height = 0;
    std::vector<std::uint32_t> pixels;  // 0x00RRGGBB, top row first

    bool empty() const { return pixels.empty(); }
};

// The window with its frame, also when something else is in front of it.
Picture photograph(HWND window);

Picture crop(const Picture& p, Rect r);
void outline(Picture& p, const Rect& r, std::uint32_t color);
// Both pictures on one sheet, each with its caption above.
Picture sideBySide(const Picture& left, const std::wstring& leftCaption, const Picture& right, const std::wstring& rightCaption);

bool savePng(const Picture& p, const std::wstring& file);
