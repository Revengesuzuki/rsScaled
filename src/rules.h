// Finds layout problems in one snapshot and sorts out which of them the higher scale caused.
#pragma once

#include "snapshot.h"

#include <set>
#include <string>
#include <vector>

enum class Rule {
    cutText,        // the text does not fit where it is drawn
    coveredText,    // another control lies on top of the text
    overlap,        // two controls that take input lie on each other
    outside,        // a control is partly outside its container
    tooBig,         // the window is larger than the work area
    shortened,      // note: the program itself put "..." at the end
    keptSize,       // texts have the size of before the scale changed
    offScreen,      // note: the window would fit but opened partly outside
};

const char* ruleName(Rule rule);
// As much of an UTF-8 text as fits into so many bytes, without the first part of a letter at the end
std::string firstLetters(const std::string& text, std::size_t bytes);
std::string shortened(const std::string& text, std::size_t bytes = 60);   // with "..." when that is not all
bool isNote(Rule rule);

struct Finding {
    Rule rule{};
    std::string key;        // the same problem has the same key at every scale
    std::string place;      // stable key of the control it is about
    std::string window;     // title of the top-level window
    std::string control;    // class of the control, empty for a whole window
    int id = 0;
    std::string text;
    std::string message;
    Rect where;             // screen pixels
    int lost = 0, size = 0; // for cut-text, pixels of the text in the direction in which it is cut
    std::uint64_t top = 0;  // handle of the top-level window, for the picture
    std::string picture;    // file name, filled in later
    bool known = false;     // an overlap that is there at 100% too
};

// With a snapshot at 100% it also finds texts that were there and are out of sight now.
std::vector<Finding> findProblems(const Snapshot& s, const Snapshot* base = nullptr);

// A fake run does not reach everything: menus and some system fonts keep their 100% size.
// Takes texts that did not grow out of the snapshot and returns them, and marks such windows.
std::vector<std::string> dropUnscaled(const Snapshot& base, Snapshot& scaled);

// For a program that was running when the scale changed from "before" to "after": the texts in "now" that have not
// followed. The other two are from starts at those scales, so a text that is the same in both does not count.
std::vector<Finding> keptSizes(const Snapshot& before, const Snapshot& after, const Snapshot& now);

struct Verdict {
    std::vector<Finding> problems;  // new at this scale
    std::vector<Finding> notes;     // new at this scale, but not counted
    std::vector<Finding> before;    // also there at 100%
};

// "scale" is the one of the base, for the message about a text that has lost much more than there.
Verdict compare(const std::vector<Finding>& base, std::vector<Finding> scaled, int scale = 100);

// For a program that was running when the scale changed: what is new or much worse both against 100% and against a start
// at the scale that it has now.
Verdict compareChange(const std::vector<Finding>& base, const std::vector<Finding>& start, const std::vector<Finding>& now, int scale);

// A window that stays open is looked at again after every step, and its findings are not repeated then. What is there at
// 100% too in one step and only at the higher scale in a later one is a problem from then on.
class Known {
public:
    void drop(Verdict& v);

private:
    std::set<std::string> problems_, others_;
};

// How much of a snapshot the text rules could look at.
struct Coverage {
    int texts = 0;                          // texts that were checked
    std::vector<std::string> unscaled;      // texts that a fake scale did not reach
    std::vector<std::string> sameText;      // texts that did not get longer, when that was asked for
    std::vector<std::string> unseen;        // controls with a caption that nobody saw being drawn
    std::vector<std::string> hidden;        // controls with a caption that lie outside the visible part of their container
    std::vector<std::string> notChecked;    // whole windows, each with the reason
};

// Leaves out the controls that a finding is about.
Coverage coverage(const Snapshot& s, const std::vector<Finding>& found = {});
// For a start with longer texts: what stayed as it was. Adds windows in which nothing got longer to "notChecked".
void addSameTexts(const Snapshot& s, Coverage& c);
