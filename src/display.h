// Changes the real display scale. Only ever on a machine that is thrown away afterwards.
#pragma once

#include <string>

class Display {
public:
    ~Display();     // puts the first scale and size back

    // True on a runner that GitHub hosts. A self-hosted runner may be somebody's desk.
    static bool allowed();

    // These return an empty string, or what went wrong.
    std::string setSize(int width, int height);
    std::string setScale(int percent);

private:
    int firstScale_ = 0;
    int firstWidth_ = 0, firstHeight_ = 0;
};
