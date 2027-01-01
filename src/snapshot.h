// What one program looked like at one scale: its windows and the text it drew.
#pragma once

#include <cstdint>
#include <iosfwd>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

struct Rect {
    int left = 0, top = 0, right = 0, bottom = 0;

    int width() const { return right - left; }
    int height() const { return bottom - top; }
    bool empty() const { return right <= left || bottom <= top; }
    Rect moved(int x, int y) const { return {left + x, top + y, right + x, bottom + y}; }
};

Rect intersect(const Rect& a, const Rect& b);

enum class Awareness { unaware = 0, system = 1, perMonitor = 2 };

struct Window {
    std::uint64_t handle = 0;
    std::uint64_t parent = 0;   // 0 for a top-level window
    int id = 0;                 // dialog control id, 0 when it has none
    std::uint32_t style = 0;
    std::uint32_t exStyle = 0;
    bool visible = false;       // its own WS_VISIBLE, not its parents'
    Rect frame;                 // whole window, screen pixels
    Rect client;                // client area, screen pixels
    Awareness awareness = Awareness::unaware;
    int dpi = 96;
    bool stretched = false;     // it kept its scale when that of the display changed, so Windows enlarges it
    bool followed = true;       // false when it kept its 100% size in a fake run
    std::string className;
    std::string text;
    std::string name = {};      // of an element, see elements.h
    bool partly = false;        // it has more elements than were read
    bool longer = false;        // the program got a longer text, and "text" is the one before
};

// One DrawText call. Rectangles are in the client coordinates of the window that was painting.
struct Drawn {
    std::uint64_t handle = 0;
    Rect room;                  // the rectangle the program passed
    Rect ink;                   // box around the letters of the whole text, if nothing cut it
    // DT_* flags of the call, and DT_SINGLELINE when it is one line. The probe adds two marks that no rule uses:
    // 0x40000000 for GDI+, and 0x20000000 when a line starts inside a word.
    std::uint32_t flags = 0;
    bool placed = true;         // false when the call went to a bitmap whose position is unknown
    std::string text;           // empty for an edit field, where only the height is known
    bool longer = false;        // as for a window
    std::vector<Rect> boxes = {};   // around each letter, or each line where the letters are not known; empty when only ink is
};

struct Snapshot {
    Rect work;                  // work area of the primary monitor
    Rect screen;
    std::vector<Rect> otherWork;    // work areas of the other monitors
    int scale = 100;            // what was asked for
    bool fake = false;          // true when only this program was told about the scale
    int display = 100;          // for a fake run: the scale that the display really has
    std::vector<Window> windows;    // parents before children, topmost sibling first
    std::vector<Drawn> drawn;
    std::vector<std::pair<std::string, std::string>> longerTexts;   // before and after

    const Window* find(std::uint64_t handle) const;
    const Window* parentOf(const Window& w) const;
    const Window& topOf(const Window& w) const;
    bool shown(const Window& w) const;
    void index();

private:
    std::unordered_map<std::uint64_t, std::size_t> byHandle_;
};

// The text format the probe writes: one record per line, fields separated by tabs, UTF-8.
bool readSnapshot(std::istream& in, Snapshot& out, std::string& error);
// Says when a window that follows the display has not seen the scale that was asked for. Otherwise the measurement means nothing.
std::string wrongScale(const Snapshot& s);
inline constexpr char snapshotStart[] = "rsscaled 1\n";
std::string escapeField(const std::string& s);

// A name for each window that stays the same between two runs of the same program.
std::unordered_map<std::uint64_t, std::string> stableKeys(const Snapshot& s);

// How a screen reader names the control that had this name before the texts got longer. Empty when that is not known.
std::string longerName(const Snapshot& s, const std::string& name);

// Class name in lower case, without the part that Windows Forms, MFC and others make up at run time.
std::string plainClass(const std::string& className);
