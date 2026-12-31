#pragma once

#include "pixels.h"

#include <windows.h>

#include <cstdint>
#include <string>

// Pixels in the pictures of all windows of a program together, about six screens of 3840x2160. More could take the memory
// from everything else on the computer.
inline constexpr std::size_t mostPixels = 50'000'000;

// The window with its frame, also when something else is in front of it. Empty when the program hangs, when the picture has
// more pixels than there is room for, or when it needs a large part of the memory that is free on the computer.
Picture photograph(HWND window, std::size_t room = mostPixels);

// Takes the pictures of many windows, one after the other. All of them together get so many pixels and so much time, because
// a program can draw each one slowly.
class Camera {
public:
    Picture take(HWND window, std::size_t most = mostPixels);
    void again() { room_ = mostPixels; }    // the same windows once more, in what is left of the time

private:
    std::size_t room_ = mostPixels;
    ULONGLONG begin_ = GetTickCount64();
};

Picture crop(const Picture& p, Rect r);
void outline(Picture& p, const Rect& r, std::uint32_t color);
// Both pictures on one sheet, each with its caption above.
Picture sideBySide(const Picture& left, const std::wstring& leftCaption, const Picture& right, const std::wstring& rightCaption);

bool savePng(const Picture& p, const std::wstring& file);
