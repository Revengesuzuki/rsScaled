#pragma once

#include "pixels.h"

#include <windows.h>

#include <cstdint>
#include <string>

// The window with its frame, also when something else is in front of it. Empty when the program hangs.
Picture photograph(HWND window);

Picture crop(const Picture& p, Rect r);
void outline(Picture& p, const Rect& r, std::uint32_t color);
// Both pictures on one sheet, each with its caption above.
Picture sideBySide(const Picture& left, const std::wstring& leftCaption, const Picture& right, const std::wstring& rightCaption);

bool savePng(const Picture& p, const std::wstring& file);
