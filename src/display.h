// Changes the real display scale. Only ever on a machine that is thrown away afterwards.
#pragma once

#include <mutex>
#include <string>

class Display {
public:
    Display();
    ~Display();     // puts the first scale and size back
    // The same from another thread, when rsScaled itself is about to be stopped. After this nothing can be changed.
    static void stopNow();

    // True on a runner that GitHub hosts. A self-hosted runner may be somebody's desk.
    static bool allowed();

    // These return an empty string, or what went wrong.
    std::string setSize(int width, int height);
    std::string setScale(int percent);

private:
    void putBack(bool wait);
    std::string changeScale(int percent, bool wait);
    std::string changeSize(int width, int height);

    static std::mutex lock_;
    static Display* running_;
    int firstScale_ = 0;
    int firstWidth_ = 0, firstHeight_ = 0;
};
