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
    std::vector<RECT> boxes = {};   // one for each letter, or for each line where the letters are not known
    long order = 0;                 // counts up, so a text drawn later has a higher number
};

void watchDrawing();
void watchGdiPlus();    // to be called again later, because programs load GDI+ when they need it
// Notes how much height the text of a one-line edit field needs. The field draws glyph numbers instead of text,
// so this asks for its font. The text itself is not kept.
void measureField(HWND field);

void forgetDrawing();
std::vector<DrawnText> drawing();
long drawingCount();    // goes up with every noted text
