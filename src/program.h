// The program under test: starts it with the probe inside, waits for it, and ends it.
#pragma once

#include "apart.h"
#include "handle.h"
#include "snapshot.h"

#include <mutex>
#include <string>
#include <vector>

class Program {
public:
    Program();
    ~Program();     // ends the program and everything it started
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    // The same from another thread, when rsScaled itself is about to be stopped. After this no program can be started.
    static void stopNow();

    // These return an empty string, or what went wrong. A dpi of 0 leaves the scale alone,
    // and "longer" is how many percent the texts grow.
    std::string start(const std::string& program, const std::vector<std::string>& arguments, int dpi, int longer = 0);
    std::string startAlone(const std::string& program, const std::vector<std::string>& arguments);     // without the probe
    std::string waitForWindows(int timeout, int settle);
    std::string capture(Snapshot& out);

    unsigned long id() const { return id_; }
    bool over() const;      // it was started and has ended
    std::vector<HWND> windows() const;
    TopWindows topWindows() const;
    // Takes a picture of each and finds out what in it is at rest. In a fake run only of windows for which the real scale is 100%,
    // because nothing else looks the same to a program without the probe.
    void photographAll(TopWindows& list, bool fake) const;
    void redraw() const;
    const std::string& lastFile() const { return text_; }   // the snapshot as the probe wrote it
    // Windows on the screen that belong to another program this one started.
    int windowsOfOthers() const;

private:
    void end();
    std::string create(const std::string& program, const std::vector<std::string>& arguments, unsigned long& threadId);
    std::string inject(unsigned long threadId);
    std::string ended() const;

    Handle job_, process_, thread_, go_, done_, ready_;
    unsigned long id_ = 0;
    std::wstring file_;
    std::string text_;

    static std::mutex lock_;
    static Program* running_;
};
