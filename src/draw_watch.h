// Notes every text the program draws, the room it was given and the room it needs.
#pragma once

#include <windows.h>

#include <string>
#include <vector>

struct DrawnText {
    HWND window;
    RECT room, ink;     // client coordinates; ink is the box around the letters
    UINT flags;
    bool placed;
    std::wstring text;
};

void watchDrawing();
void watchGdiPlus();    // to be called again later, because programs load GDI+ when they need it
void forgetDrawing();
std::vector<DrawnText> drawing();
long drawingCount();    // goes up with every noted text
