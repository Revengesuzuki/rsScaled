// Tests for everything that does not need Windows. No framework: a failed check prints its line.
#include "apart.h"
#include "elements.h"
#include "longer.h"
#include "options.h"
#include "report.h"
#include "rules.h"
#include "snapshot.h"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace {

int failures = 0;

void check(bool good, const char* what, int line)
{
    if (good)
        return;
    std::printf("line %d: %s\n", line, what);
    ++failures;
}

#define CHECK(condition) check(condition, #condition, __LINE__)

constexpr std::uint32_t child = 0x40000000, clipSiblings = 0x04000000, scrollBar = 0x00200000, groupBox = 7, composited = 0x02000000;
constexpr std::uint32_t singleLine = 0x20, noClip = 0x100, endEllipsis = 0x8000;

// Builds snapshots by hand. The main window is 600x400 at 100,100 and its client area starts at 108,130.
class Scene {
public:
    Scene()
    {
        s.work = {0, 0, 1920, 1032};
        s.screen = {0, 0, 1920, 1080};
        Window w;
        w.handle = 1;
        w.visible = true;
        w.frame = {100, 100, 700, 500};
        w.client = {108, 130, 692, 492};
        w.awareness = Awareness::perMonitor;
        w.className = "Main";
        w.text = "Main window";
        s.windows.push_back(w);
        s.index();
    }

    Window& add(std::uint64_t handle, const char* cls, const char* text, Rect r, std::uint64_t parent = 1, std::uint32_t style = 0)
    {
        const Window p = *s.find(parent);
        Window w;
        w.handle = handle;
        w.parent = parent;
        w.id = static_cast<int>(handle);
        w.style = child | style;
        w.visible = true;
        w.frame = w.client = r.moved(p.client.left, p.client.top);
        w.awareness = p.awareness;
        w.className = cls;
        w.text = text;
        s.windows.push_back(w);
        s.index();
        return s.windows.back();
    }

    void draw(std::uint64_t handle, const char* text, Rect room, Rect ink, std::uint32_t flags = singleLine)
    {
        s.drawn.push_back({handle, room, ink, flags, true, text});
    }

    // A label whose text is drawn into its whole client area.
    void label(std::uint64_t handle, const char* text, Rect r, int needWidth, int needHeight = 16, std::uint64_t parent = 1)
    {
        add(handle, "Static", text, r, parent);
        draw(handle, text, {0, 0, r.width(), r.height()}, {0, 0, needWidth, needHeight});
    }

    std::vector<Finding> problems() const { return findProblems(s); }
    bool clean() const { return problems().empty(); }
    bool only(Rule rule) const
    {
        const auto f = problems();
        return f.size() == 1 && f[0].rule == rule;
    }

    Snapshot s;
};

void cutText()
{
    Scene fits;
    fits.label(2, "Name", {10, 10, 110, 26}, 101);      // one pixel is rounding
    CHECK(fits.clean());

    Scene wide;
    wide.label(2, "Name", {10, 10, 110, 26}, 120);
    CHECK(wide.only(Rule::cutText));
    CHECK(wide.problems()[0].message == "20 of 120 px are cut off at the right");
    CHECK(wide.problems()[0].window == "Main window");

    Scene high;
    high.label(2, "Name", {10, 10, 110, 22}, 50);       // 12 of 16 pixels
    CHECK(high.only(Rule::cutText));

    // One pixel of the height is a row of the letters, one pixel of the width may be rounding.
    Scene row;
    row.label(2, "Name", {10, 10, 110, 25}, 50);
    CHECK(row.only(Rule::cutText));
    CHECK(row.problems()[0].message == "1 of 16 px are cut off at the bottom");
    // With DT_EDITCONTROL Windows draws a further line only when all of it fits. The probe counts the whole line then.
    Scene line;
    line.add(2, "Button", "two lines", {10, 10, 90, 41});
    line.draw(2, "two lines", {0, 0, 80, 31}, {4, 3, 60, 32}, 0x2010);
    CHECK(line.only(Rule::cutText));
    CHECK(line.problems()[0].message == "1 of 29 px do not fit at the bottom, and Windows leaves out the whole line");
    Scene column;
    column.label(2, "Name", {10, 10, 59, 26}, 50);
    CHECK(column.clean());

    // Blanks have no letters that could be cut off or covered. Status bars draw them into empty parts.
    Scene blank;
    blank.label(2, " ", {10, 10, 20, 22}, 5);
    blank.label(3, "\xC2\xA0 \xE3\x80\x80", {40, 10, 60, 26}, 90);
    blank.add(4, "Edit", "", {10, 6, 60, 30});
    CHECK(blank.clean());
    Scene notBlank;
    notBlank.label(2, " \xE3\x80\x82", {10, 10, 20, 26}, 30);
    CHECK(notBlank.only(Rule::cutText));

    Scene centred;
    centred.add(2, "Button", "OK", {10, 10, 60, 30});
    centred.draw(2, "OK", {0, 0, 50, 20}, {-5, 2, 55, 18});
    CHECK(centred.only(Rule::cutText));
    CHECK(centred.problems()[0].message == "10 of 60 px are cut off at the left and right");

    Scene dots;
    dots.add(2, "Static", "a long path", {10, 10, 110, 26});
    dots.draw(2, "a long path", {0, 0, 100, 16}, {0, 0, 200, 16}, singleLine | endEllipsis);
    CHECK(dots.only(Rule::shortened));
    dots.s.drawn.back().ink = {0, 0, 90, 20};           // the dots do not bring the lower part back
    CHECK(dots.only(Rule::cutText));

    // The rectangle of the call is small, but the program asked Windows not to cut at it.
    Scene unclipped;
    unclipped.add(2, "Custom", "", {10, 10, 210, 30});
    unclipped.draw(2, "text", {0, 0, 10, 10}, {0, 0, 80, 16}, singleLine | noClip);
    CHECK(unclipped.clean());

    Scene list;
    list.add(2, "ListBox", "", {10, 10, 110, 60}, 1, scrollBar);
    list.draw(2, "a long item", {0, 45, 100, 61}, {0, 45, 180, 61});
    CHECK(list.clean());

    Scene hidden;
    hidden.label(2, "Name", {10, 10, 110, 26}, 120);
    hidden.s.windows.back().visible = false;
    CHECK(hidden.clean());

    Scene stretched;
    stretched.label(2, "Name", {10, 10, 110, 26}, 120);
    stretched.s.windows[0].awareness = Awareness::unaware;
    CHECK(stretched.clean());
    CHECK(coverage(stretched.s).notChecked.size() == 1);
}

void parentText()
{
    // A see-through label draws the text of the form again behind itself.
    Scene s;
    s.draw(1, "Heading of the form", {0, 0, 400, 20}, {0, 0, 150, 16});
    s.label(2, "Name", {10, 40, 110, 56}, 50);
    s.draw(2, "Heading of the form", {-10, -40, 390, -20}, {-10, -40, 500, -24});
    s.draw(2, "Heading of the form", {0, 0, 50, 16}, {0, 0, 150, 16});
    CHECK(s.clean());
}

void containers()
{
    Scene s;
    s.add(2, "Panel", "", {10, 10, 210, 60});
    s.label(3, "Name", {10, 40, 110, 56}, 50, 16, 2);
    CHECK(s.only(Rule::cutText));       // 6 px are below the edge of the panel
    CHECK(s.problems()[0].message == "6 of 16 px are past the edge of its container");

    s.s.windows[1].style |= scrollBar;
    CHECK(s.clean());

    // A panel that scrolls up and down still cuts off what is too wide for it.
    Scene wide;
    wide.add(2, "Panel", "", {10, 10, 210, 60}, 1, scrollBar);
    wide.label(3, "Name", {170, 10, 270, 26}, 50, 16, 2);
    CHECK(wide.only(Rule::cutText));
    CHECK(wide.problems()[0].message == "20 of 50 px are past the edge of its container");
    wide.s.windows.back().frame = wide.s.windows.back().client = Rect{170, 60, 270, 76}.moved(118, 140);
    CHECK(wide.clean());                                // scrolled out of sight
    Scene wideField;
    wideField.add(2, "Panel", "", {10, 10, 210, 60}, 1, scrollBar);
    wideField.add(3, "Edit", "", {170, 10, 270, 30}, 2);
    CHECK(wideField.only(Rule::outside));
    wideField.s.windows.back().frame = Rect{10, 40, 110, 60}.moved(118, 140);
    CHECK(wideField.clean());

    Scene button;
    button.add(2, "Panel", "", {10, 10, 210, 60});
    button.add(3, "Button", "Go", {10, 45, 110, 75}, 2);
    CHECK(button.only(Rule::outside));
    button.s.windows.back().frame.bottom -= 22;         // now it is 3 px too low
    CHECK(button.clean());
    button.s.windows.back().frame.bottom += 22;
    button.draw(3, "Go", {0, 0, 100, 30}, {40, 7, 60, 23});
    const Snapshot empty;
    CHECK(findProblems(button.s, &empty).size() == 1 && findProblems(button.s, &empty)[0].rule == Rule::cutText);  // reported once, by its text
    CHECK(findProblems(button.s).size() == 2);      // at 100% both are needed, to compare with

    Scene list;                                         // the panel hides the scroll bar of the list on purpose
    list.add(2, "Panel", "", {10, 10, 210, 160});
    Window& tree = list.add(3, "SysTreeView32", "", {10, 10, 217, 150}, 2, scrollBar);
    tree.client.right -= 17;
    CHECK(list.clean());
    tree.client.right += 5;                             // five pixels of what is in the list are out of sight too
    CHECK(list.only(Rule::outside));
}

void fields()
{
    // Only the height of an edit field counts, and its text is unknown.
    Scene s;
    s.add(2, "Edit", "", {10, 10, 110, 28});
    s.draw(2, "", {0, 0, 100, 18}, {0, 3, 100, 17});
    CHECK(s.clean());
    s.s.drawn.back().ink.bottom = 22;
    CHECK(s.only(Rule::cutText));

    Scene typed;                                        // a longer text scrolls
    typed.add(2, "Edit", "", {10, 10, 110, 28});
    typed.draw(2, "much more than there is room for", {0, 0, 100, 18}, {0, 3, 300, 17});
    CHECK(typed.clean());
}

void neighbours()
{
    Scene s;
    s.add(2, "Edit", "", {60, 10, 160, 30});            // earlier in the list is on top
    s.label(3, "Region", {10, 10, 80, 26}, 65);
    CHECK(s.clean());                                   // but the label is painted later, over the field
    s.s.windows.back().style |= clipSiblings;
    CHECK(s.only(Rule::coveredText));

    Scene below;
    below.label(3, "Region", {10, 10, 80, 26}, 65);
    Window& field = below.add(4, "Edit", "", {60, 10, 160, 30});
    CHECK(below.only(Rule::coveredText));
    field.style |= clipSiblings;
    CHECK(below.clean());

    Scene lines;                                        // the end of the second line is blank
    lines.label(3, "Region of\nprint", {10, 10, 90, 42}, 75, 32);
    lines.s.drawn.back().boxes = {{0, 0, 75, 16}, {0, 16, 30, 32}};
    lines.add(4, "Edit", "", {60, 27, 160, 47});
    CHECK(lines.clean());
    lines.s.windows.back().frame.left -= 25;
    CHECK(lines.only(Rule::coveredText));
    CHECK(lines.problems()[0].message == "5x15 of it is under Edit");
    Scene letters;                                      // "p i l": only the first letter reaches below the line
    letters.label(3, "p i l", {10, 10, 90, 30}, 30, 16);
    letters.s.drawn.back().boxes = {{0, 4, 8, 16}, {12, 1, 13, 12}, {17, 1, 18, 12}};
    letters.add(4, "Edit", "", {20, 23, 160, 47});
    CHECK(letters.clean());
    letters.s.windows.back().frame.left -= 10;
    CHECK(letters.only(Rule::coveredText));
    CHECK(letters.problems()[0].message == "8x3 of it is under Edit");
    letters.s.windows.back().frame = Rect{22, 12, 160, 47}.moved(108, 130);  // thin letters count together
    CHECK(letters.only(Rule::coveredText));
    letters.s.windows.back().frame.left += 2;           // the last one alone is a single column
    CHECK(letters.clean());

    Scene edge;                                         // two pixels of the last letter
    edge.label(3, "Region", {10, 10, 80, 26}, 65);
    edge.add(4, "Edit", "", {73, 10, 160, 30});
    CHECK(edge.only(Rule::coveredText));

    Scene blank;                                        // only the empty end of the label is covered
    blank.add(2, "Edit", "", {60, 10, 160, 30});
    blank.label(3, "Region", {10, 10, 80, 26}, 45);
    blank.s.windows.back().style |= clipSiblings;
    CHECK(blank.clean());

    Scene line;                                         // a separator behind a caption
    line.add(2, "Static", "", {0, 16, 300, 19}, 1, 16);
    line.label(3, "Region", {10, 10, 80, 26}, 65);
    line.s.windows.back().style |= clipSiblings;
    CHECK(line.clean());

    Scene group;
    group.add(2, "Button", "Options", {5, 5, 200, 100}, 1, groupBox);
    group.label(3, "Region", {10, 20, 80, 36}, 65);
    group.s.windows.back().style |= clipSiblings;
    group.add(4, "Button", "Go", {100, 20, 150, 40});
    CHECK(group.clean());

    Scene buttons;
    buttons.add(2, "Button", "Cancel", {60, 10, 160, 30});
    buttons.add(3, "Button", "Apply", {10, 10, 80, 30});
    CHECK(buttons.only(Rule::overlap));

    Scene close;                                        // two pixels at 100% are as much as three at 150% and four at 175%
    close.add(2, "Button", ">", {28, 10, 50, 30});
    close.add(3, "Button", "<", {10, 10, 30, 30});
    CHECK(close.clean());
    for (const int scale : {150, 175}) {
        close.s.scale = scale;
        close.s.windows.back().frame.right += 1;
        CHECK(close.clean());
    }
    close.s.windows.back().frame.right += 1;
    CHECK(close.only(Rule::overlap));

    // The label is in a panel, and another panel lies above that one.
    Scene deep;
    deep.add(2, "Panel", "", {100, 0, 300, 100});
    deep.add(3, "Panel", "", {0, 0, 150, 100}, 1, clipSiblings);
    deep.label(4, "Region", {80, 10, 140, 26}, 55, 16, 3);
    CHECK(deep.only(Rule::coveredText));

    // The label is scrolled out of its panel, and a button lies below that panel.
    Scene scrolled;
    scrolled.add(2, "Panel", "", {0, 0, 300, 100}, 1, scrollBar);
    scrolled.label(3, "Region", {10, 100, 80, 116}, 65, 16, 2);
    scrolled.add(4, "Button", "Go", {0, 105, 100, 130});
    CHECK(scrolled.clean());

    // WS_EX_COMPOSITED turns the order around: what is on top is painted last.
    Scene turned;
    turned.s.windows[0].exStyle |= composited;
    turned.label(3, "Region", {10, 10, 80, 26}, 65);
    turned.add(4, "Static", "", {0, 0, 200, 100});
    CHECK(turned.clean());
    Scene onTop;
    onTop.s.windows[0].exStyle |= composited;
    onTop.add(2, "Edit", "", {60, 10, 160, 30});
    onTop.label(3, "Region", {10, 10, 80, 26}, 65);
    CHECK(onTop.only(Rule::coveredText));
    // Letters outside ASCII take more than one byte. The name of the other control is cut only between letters.
    for (const auto& [caption, shown] : {std::pair<std::string, std::string>{"Caf\xC3\xA9", "Caf\xC3\xA9"},
             {std::string(39, 'a') + "\xC3\xA9", std::string(39, 'a')}, {std::string(38, 'a') + "\xC3\xA9z", std::string(38, 'a') + "\xC3\xA9"}}) {
        Scene named;
        named.add(2, "Button", caption.c_str(), {10, 10, 110, 40});
        named.add(3, "Button", "OK", {60, 10, 160, 40});
        const auto found = named.problems();
        CHECK(found.size() == 1 && found[0].message == "overlaps Button \"" + shown + "\" by 50x30");
    }
}

void wholeWindows()
{
    Scene s;
    s.s.scale = 150;
    s.s.windows[0].frame = {0, 0, 1500, 1110};
    CHECK(s.only(Rule::tooBig));

    s.s.windows[0].frame = {900, 100, 2000, 900};
    CHECK(s.only(Rule::offScreen));

    s.s.windows[0].frame = {-8, -8, 1928, 1040};
    s.s.windows[0].style = 0x01000000;                  // maximized
    CHECK(s.clean());

    // A fake run cannot see what Windows would stretch.
    Scene stretched;
    stretched.s.scale = 150;
    stretched.s.fake = true;
    stretched.s.windows[0].awareness = Awareness::unaware;
    stretched.s.windows[0].frame = {0, 0, 900, 750};
    CHECK(stretched.only(Rule::tooBig));
    // On a display at 150% Windows has already done that sum.
    stretched.s.fake = true;
    stretched.s.display = 150;
    CHECK(stretched.clean());
    stretched.s.fake = false;
    CHECK(stretched.clean());

    Scene other;
    other.s.windows[0].className = "Avalonia-0f1e";
    other.s.windows[0].frame = {0, 0, 1500, 1110};
    CHECK(other.only(Rule::tooBig));
    other.s.fake = true;
    CHECK(other.clean() && coverage(other.s).notChecked.size() == 1);
}

// The first monitor is small, and the window is on the large one beside it.
void otherMonitors()
{
    std::istringstream in("rsscaled 1\nwork\t0\t0\t1366\t728\nscreen\t0\t0\t1366\t768\nother\t1366\t0\t5206\t2080\n"
        "window\t1\t0\t0\t0\t0\t1\t1500\t100\t3500\t1500\t1500\t130\t3500\t1500\t2\t96\tMain\tMain\nend\n");
    Snapshot s;
    std::string error;
    CHECK(readSnapshot(in, s, error) && s.otherWork.size() == 1);
    CHECK(findProblems(s).empty());
    s.windows[0].frame = {4800, 100, 5400, 500};
    auto found = findProblems(s);
    CHECK(found.size() == 1 && found[0].rule == Rule::offScreen);
    s.windows[0].frame = {1500, 100, 5600, 1500};
    found = findProblems(s);
    CHECK(found.size() == 1 && found[0].rule == Rule::tooBig && found[0].message.ends_with("work area of 3840x2080"));
    s.windows[0].frame = {100, 100, 1500, 1500};        // most of it is on the first
    found = findProblems(s);
    CHECK(found.size() == 1 && found[0].rule == Rule::tooBig && found[0].message.ends_with("work area of 1366x728"));
    s.windows[0].frame = {-900, 100, -300, 500};        // on none
    found = findProblems(s);
    CHECK(found.size() == 1 && found[0].rule == Rule::offScreen);
}

// People can type any percentage into the settings of Windows.
void scaleSeen()
{
    Scene s;
    s.s.scale = 110;
    s.s.windows[0].dpi = 106;
    CHECK(wrongScale(s.s).empty());
    s.s.windows[0].dpi = 105;
    CHECK(wrongScale(s.s).empty());
    s.s.windows[0].dpi = 96;
    CHECK(wrongScale(s.s) == "the program saw 96 DPI instead of 105");
    s.s.windows[0].awareness = Awareness::unaware;
    CHECK(wrongScale(s.s).empty());
}

void comparing()
{
    Scene base, scaled;
    base.label(2, "Old", {10, 10, 60, 26}, 70);
    base.label(3, "New", {10, 40, 60, 56}, 40);
    scaled.label(2, "Old", {10, 10, 85, 34}, 105, 24);
    scaled.label(3, "New", {10, 60, 60, 84}, 60, 24);
    // Handles are different in every run.
    for (Window& w : scaled.s.windows) {
        w.handle += 100;
        w.parent += w.parent ? 100 : 0;
    }
    for (Drawn& d : scaled.s.drawn)
        d.handle += 100;
    scaled.s.index();
    const Verdict v = compare(base.problems(), scaled.problems());
    CHECK(v.problems.size() == 1 && v.problems[0].text == "New");
    CHECK(v.before.size() == 1 && v.before[0].text == "Old");
}

// A text that loses a little at 100% and much more at the higher scale is a new problem.
void worse()
{
    const auto verdict = [](int needs, int needsScaled, int right = 90) {
        Scene base, scaled;
        base.label(2, "Copy", {10, 10, 60, 26}, needs);
        scaled.s.scale = 150;
        scaled.label(2, "Copy", {right - 75, 10, right, 34}, needsScaled, 24);
        return compare(base.problems(), scaled.problems());
    };
    const Verdict much = verdict(55, 110);
    CHECK(much.problems.size() == 1 && much.before.empty());
    CHECK(much.problems.size() == 1 && much.problems[0].message == "35 of 110 px are cut off at the right, at 100% only 5 of 55 px");
    CHECK(verdict(55, 83).before.size() == 1);      // 8 of 83 px, the same share as at 100%
    CHECK(verdict(52, 81).before.size() == 1);      // 6 of 81 px after 2 of 52, too little to tell

    // Another cause counts like any other: here the end of the control lies outside the window.
    const Verdict outside = verdict(55, 60, 614);
    CHECK(outside.problems.size() == 1);
}

void unscaled()
{
    Scene base, scaled;
    base.label(2, "&File", {10, 10, 60, 26}, 30);
    base.label(3, "Name", {10, 40, 60, 56}, 40);
    base.add(4, "Panel", "", {10, 60, 110, 90});
    scaled.s.scale = 150;
    scaled.s.fake = true;
    scaled.label(2, "&File", {10, 10, 25, 26}, 31);
    scaled.label(3, "Name", {10, 40, 60, 64}, 61, 24);
    scaled.add(4, "Panel", "", {10, 90, 160, 120});
    CHECK((dropUnscaled(base.s, scaled.s) == std::vector<std::string>{"&File"}));
    CHECK(scaled.only(Rule::cutText) && scaled.problems()[0].text == "Name");
    CHECK(scaled.s.find(3)->followed == false && scaled.s.find(4)->followed == false);
    scaled.add(5, "Button", "Go", {0, 20, 60, 60}, 4);
    CHECK(scaled.only(Rule::cutText));      // the panel kept its height, so nothing is said about the button

    // Menus keep their size too, but Windows makes room for their text.
    Scene small, menu;
    small.draw(1, "&File", {6, -20, 30, -4}, {6, -18, 30, -6});
    menu.s.scale = 150;
    menu.s.fake = true;
    menu.draw(1, "&File", {6, -20, 30, -4}, {6, -18, 30, -6});
    CHECK(dropUnscaled(small.s, menu.s).empty());
    CHECK(menu.s.drawn.empty());

    // Some programs draw their menu bar themselves, in letters that follow a fake scale. The bar does not, so the text
    // reaches into the window.
    Scene bar;
    bar.draw(1, "&Help", {7, -23, 33, 2}, {8, -17, 33, 1});
    CHECK(bar.clean());
    bar.s.drawn[0].ink.bottom = 17;
    CHECK(bar.only(Rule::cutText));
    bar.s.drawn[0] = {1, {7, -23, 33, -5}, {8, -17, 33, 1}, 0, false, "&Help"};     // where it is in the window is not known
    CHECK(bar.only(Rule::cutText));
    Scene control;                                      // in a control there is no menu
    control.add(2, "Static", "", {100, 100, 200, 120}, 1);
    control.draw(2, "Name", {0, -20, 50, 2}, {0, -18, 40, -3});
    CHECK(control.only(Rule::cutText));
    Scene before;                                       // a text of the window that has moved out of it
    before.draw(1, "Name", {0, 0, 50, 20}, {0, 2, 40, 15});
    bar.s.drawn = before.s.drawn;
    bar.s.drawn[0].room = {0, -20, 50, 2};
    bar.s.drawn[0].ink = {0, -18, 40, -3};
    CHECK(findProblems(bar.s, &before.s).size() == 1);
}

void keys()
{
    CHECK(plainClass("WindowsForms10.BUTTON.app.0.141b42a_r6_ad1") == "windowsforms10.button");
    CHECK(plainClass("Afx:00400000:b:00010003") == "afx");
    CHECK(plainClass("Button") == "button");
    CHECK(plainClass("Avalonia-359e0588-3b05-4f9a-8738-05bf3be1e0ab") == "avalonia-*");
    CHECK(plainClass("HwndWrapper[a.exe;;359e0588-3b05-4f9a-8738-05bf3be1e0ab]") == "hwndwrapper[a.exe;;*]");
    CHECK(plainClass("MyWindow.8.0000000000010003.0000000000150273") == "mywindow.8.*.*");

    // The size of such a window is compared with the size it had at 100%.
    const auto big = [](const char* cls) {
        Scene b;
        b.s.windows[0].className = cls;
        b.s.windows[0].frame = {0, 0, 3000, 400};
        b.s.index();
        return findProblems(b.s);
    };
    CHECK(compare(big("Avalonia-359e0588-3b05-4f9a-8738-05bf3be1e0ab"), big("Avalonia-8fc89cce-8909-4ef9-ad25-79c46f89aacc")).before.size() == 1);

    Scene s;
    s.add(2, "WindowsForms10.STATIC.app.0.1", "a", {0, 0, 10, 10}).id = 77;
    s.add(3, "WindowsForms10.STATIC.app.0.1", "b", {0, 0, 10, 10}).id = 78;
    const auto k = stableKeys(s.s);
    CHECK(k.at(2) == "/main(Main window).0/windowsforms10.static.0");
    CHECK(k.at(3) == "/main(Main window).0/windowsforms10.static.1");
}

void withAndWithout()
{
    const TopWindow main{"Main", "Notes 1.2"}, newer{"Main", "Notes 1.3"}, greeting{"#32770", "Welcome"}, message{"#32770", "Error"};
    const TopWindow form{"WindowsForms10.Window.8.app.0.1", "Notes"}, other{"WindowsForms10.Window.20008.app.0.2", "Notes"};
    CHECK(apart({{main}}, {{newer}}).empty());
    CHECK(apart({{main, message}}, {{main}}) == std::vector<std::string>{"the window \"Error\" is there only while rsScaled looks at the program"});
    CHECK(apart({{main}}, {{main, message}}) == std::vector<std::string>{"the window \"Error\" is there only without rsScaled"});
    CHECK(apart({{form, other}}, {{form}}).size() == 1);         // a message with the title of the main window
    CHECK(apart({{main, greeting}, {main}}, {{main}, {main}}).empty());         // only on the first start
    CHECK(apart({{main}, {main, message}}, {{main}, {main}}).empty());          // only now and then
    CHECK(apart({{main, message}, {main, message}}, {{main}, {main, message}}).empty());
    CHECK(apart({{main, message}, {message, main}}, {{main}, {main}}).size() == 1);
    CHECK(apart({{main, {"Splash", ""}}}, {{main}}).empty());
    CHECK(apart({{message}}, {{main}}).size() == 2);
}

// A window of 200x100 with a frame of 10 pixels and one part in another color.
TopWindow painted(Rect part, std::uint32_t color = 0xFF0000)
{
    TopWindow w{"Main", "Notes"};
    w.inside = {10, 10, 190, 90};
    w.picture = {200, 100, std::vector<std::uint32_t>(200 * 100, 0xF0F0F0)};
    for (int y = part.top; y < part.bottom; ++y)
        for (int x = part.left; x < part.right; ++x)
            w.picture.pixels[static_cast<std::size_t>(y) * 200 + x] = color;
    return w;
}

// A control can break without a message, and then only the picture shows it.
void looksDifferent()
{
    const TopWindow good = painted({}), cross = painted({52, 40, 92, 60}), text = painted({52, 40, 92, 60}, 0x101010);
    // Those that look different
    const auto redrawn = [](const std::vector<TopWindows>& with, const std::vector<TopWindows>& without) {
        auto all = looks(with, without);
        std::erase_if(all, [](const Look& l) { return l.where.empty(); });
        return all;
    };
    CHECK(redrawn({{good}, {good}}, {{good}, {good}}).empty());
    const std::vector<TopWindows> broken{{cross}, {cross}}, fine{{good}, {good}};
    const auto found = looks(broken, fine);
    CHECK(found.size() == 1 && found[0].with == &broken[0][0] && found[0].without == &fine[0][0] && found[0].starts == 2);
    CHECK(found.size() == 1 && found[0].where.left == 52 && found[0].where.top == 40 && found[0].where.right == 92 && found[0].where.bottom == 60);
    CHECK(redrawn({{cross}, {cross}}, {{text}, {text}}).size() == 1);
    CHECK(redrawn({{cross}, {good}}, {{good}, {good}}).empty());                // only now and then
    CHECK(redrawn({{cross}, {text}}, {{good}, {good}}).empty());                // like a clock
    CHECK(redrawn({{painted({60, 20, 62, 50})}}, {{good}}).empty());            // a cursor
    CHECK(redrawn({{painted({0, 0, 200, 10})}}, {{good}}).empty());             // the title bar
    TopWindow larger = cross, unknown = cross;
    larger.inside.right = 180;
    unknown.picture = {};
    for (const TopWindow& other : {larger, unknown})
        CHECK(redrawn({{other}}, {{good}}).empty());
    // A part that moves is not the same twice, even if the last pictures say so.
    TopWindow moving = cross;
    moving.picture = steady({good.picture, cross.picture, cross.picture});
    CHECK(moving.picture.at(60, 50) == restless && moving.picture.at(20, 50) == 0xF0F0F0);
    CHECK(redrawn({{moving}, {moving}}, {{good}, {good}}).empty());
    CHECK(redrawn({{good}, {good}}, {{moving}, {moving}}).empty());
    CHECK(steady({cross.picture, cross.picture}).pixels == cross.picture.pixels);
    CHECK(steady({{100, 100, std::vector<std::uint32_t>(100 * 100)}, cross.picture}).empty());
    // The second of two windows with the same title
    CHECK(redrawn({{good, cross}}, {{good, good}}).size() == 1);
    CHECK(redrawn({{good, cross}}, {{good}}).empty());
    // Only starts are compared in which the same window is in front.
    TopWindow front = cross, frontGood = good;
    front.active = frontGood.active = true;
    CHECK(looks({{front}}, {{good}}).size() == 1 && looks({{front}}, {{good}})[0].starts == 0);
    CHECK(redrawn({{front}, {cross}}, {{good}, {good}}).size() == 1);
    CHECK(looks({{front}, {cross}, {cross}}, {{good}, {frontGood}, {good}})[0].starts == 2);
    CHECK(redrawn({{frontGood}, {cross}}, {{frontGood}, {good}}).empty());      // the same at least once
}

// Windows does not paint what nobody can see, so there is no text to judge. That it was there at 100% is enough.
void vanished()
{
    const auto scene = [](Rect label, std::uint32_t panel = 0) {
        Scene s;
        s.add(2, "Panel", "", {10, 10, 210, 110}, 1, panel);
        s.add(3, "Static", "Language", label, 2, clipSiblings);
        return s;
    };
    Scene before = scene({10, 70, 90, 86});
    before.draw(3, "Language", {0, 0, 80, 16}, {0, 0, 60, 16});
    CHECK(before.clean());

    const auto judge = [&](const Scene& now) { return findProblems(now.s, &before.s); };
    const auto out = judge(scene({15, 105, 135, 129}));
    CHECK(out.size() == 1 && out[0].rule == Rule::cutText && out[0].text == "Language");
    CHECK(coverage(scene({15, 105, 135, 129}).s, out).hidden.empty());
    CHECK(judge(scene({15, 105, 135, 129}, scrollBar)).empty());

    // A field that lies above it and hides all of it
    Scene under = scene({15, 60, 135, 84});
    under.s.windows.pop_back();
    under.add(4, "Edit", "", {10, 55, 150, 90}, 2);
    under.add(3, "Static", "Language", {15, 60, 135, 84}, 2, clipSiblings);
    const auto covered = judge(under);
    CHECK(covered.size() == 1 && covered[0].rule == Rule::coveredText);

    // The same on a page of a tab control. A container that can scroll matters only when it cuts something off.
    Scene pageBefore = before, page = under;
    pageBefore.s.windows[1].className = page.s.windows[1].className = "SysTabControl32";
    const auto onPage = findProblems(page.s, &pageBefore.s);
    CHECK(onPage.size() == 1 && onPage[0].rule == Rule::coveredText);
    page.s.windows[1].client.bottom = page.s.windows.back().client.bottom - 4;
    CHECK(findProblems(page.s, &pageBefore.s).empty());

    // In sight, but painted some other way. That is for the list of what was not checked.
    CHECK(judge(scene({15, 40, 135, 64})).empty());
    // Nobody saw it at 100% either.
    before.s.drawn.clear();
    CHECK(judge(scene({15, 105, 135, 129})).empty());
}

// A program that draws its text itself can put a line below the end of the control.
void drawnOutside()
{
    Scene base, scaled;
    base.add(2, "SysLink", "", {10, 10, 210, 26});
    base.draw(2, "See the ", {0, 0, 80, 16}, {1, 3, 79, 13});
    base.draw(2, "manual", {80, 0, 160, 16}, {81, 3, 159, 13});
    scaled.add(2, "SysLink", "", {10, 10, 210, 34});
    scaled.draw(2, "See the ", {0, 0, 120, 24}, {1, 4, 119, 20});
    scaled.draw(2, "manual", {0, 24, 120, 48}, {1, 28, 119, 44});
    const auto lost = findProblems(scaled.s, &base.s);
    CHECK(lost.size() == 1 && lost[0].rule == Rule::cutText && lost[0].text == "manual");
    CHECK(lost.size() == 1 && lost[0].message == "all of it is past the edge of the control");
    CHECK(findProblems(scaled.s).empty());              // nobody knows whether it was in sight before
    CHECK(findProblems(scaled.s, &scaled.s).empty());   // it was not

    // The same text once more, in sight
    scaled.draw(2, "manual", {120, 0, 200, 24}, {121, 4, 199, 20});
    CHECK(findProblems(scaled.s, &base.s).empty());

    // What scrolls may leave a line out, and so may a control that is folded away.
    Scene list = scaled;
    list.s.drawn.pop_back();
    list.s.windows.back().style |= scrollBar;
    CHECK(findProblems(list.s, &base.s).empty());
    Scene folded = scaled;
    folded.s.drawn.pop_back();
    folded.s.windows.back().client.bottom = folded.s.windows.back().client.top;
    CHECK(findProblems(folded.s, &base.s).empty());
}

// A group box that writes its caption itself, with a button of its own below the caption.
struct Group {
    explicit Group(int height, int buttonTop, std::uint32_t style = 0)
    {
        scene.add(2, "Group", "Install for all users", {10, 10, 210, 90}, 1, style);
        scene.draw(2, "Install for all users", {8, 0, 192, 40}, {8, 1, 150, 1 + height}, 0);
        scene.add(3, "Button", "Install", {8, buttonTop, 100, buttonTop + 24}, 2);
    }
    Scene scene;
};

void ownText()
{
    const auto found = [](const Group& before, const Group& now) { return findProblems(now.scene.s, &before.scene.s); };
    const Group before(14, 18);

    CHECK(found(before, before).empty());
    const auto f = found(before, Group(26, 18));
    CHECK(f.size() == 1 && f[0].rule == Rule::coveredText && f[0].text == "Install for all users");
    CHECK(f.size() == 1 && f[0].message == "92x9 of it is under Button \"Install\"");
    CHECK(found(before, Group(18, 18)).empty());                    // a single row of pixels
    CHECK(findProblems(Group(26, 18).scene.s).empty());             // nobody knows what it was like at 100%
    CHECK(found(Group(26, 18), Group(30, 18)).empty());             // covered at 100% too, so it is on purpose
    CHECK(found(Group(14, 18, scrollBar), Group(26, 18, scrollBar)).empty());
    const auto bar = found(before, Group(26, 18, scrollBar));       // it got the bar because it no longer fits the screen
    CHECK(bar.size() == 1 && bar[0].where.left == 126 && bar[0].where.top == 141);
    CHECK(found(before, Group(18, 18, scrollBar)).empty());

    Group letters(26, 18);                                          // the button lies between the two letters
    letters.scene.s.drawn[0].boxes = {{2, 1, 7, 27}, {101, 1, 108, 27}};
    CHECK(found(before, letters).empty());

    Group otherText(26, 18);
    otherText.scene.s.drawn[0].text = "Not there at 100%";
    CHECK(found(before, otherText).empty());

    Group hidden(26, 18);
    hidden.scene.s.windows[2].visible = false;
    CHECK(found(before, hidden).empty());

    // A see-through control draws what is behind it once more.
    Group seeThrough(26, 18);
    seeThrough.scene.s.windows[2].className = "WindowsForms10.BUTTON.app.0.1_r1_ad1";
    seeThrough.scene.s.windows[2].style |= 0xB;
    seeThrough.scene.draw(3, "Install for all users", {0, -18, 184, 22}, {0, -17, 142, 9}, 0);
    CHECK(found(before, seeThrough).empty());
    seeThrough.scene.draw(3, "Install", {16, 0, 92, 24}, {16, 4, 60, 20}, 0x24);
    CHECK(found(before, seeThrough).empty());                       // a check box

    // A button does that as well, for its round corners, and then paints its face over it.
    seeThrough.scene.s.drawn.back().flags = 0x25;
    CHECK(found(before, seeThrough).size() == 1);
    seeThrough.scene.s.drawn[0].ink.bottom = 20;                    // two rows, and one of them lies on the blank edge
    CHECK(found(before, seeThrough).empty());

    // The old picture of the text may be left behind when the program draws it again at another place.
    Group moved(26, 18);
    moved.scene.draw(2, "Install for all users", {8, 50, 192, 76}, {8, 50, 150, 76}, 0);
    CHECK(found(before, moved).empty());

    // A view that scrolls with a scroll bar of its own.
    Group view(26, 18);
    view.scene.add(4, "ScrollBar", "", {180, 0, 200, 80}, 2);
    CHECK(found(before, view).empty());

    // A button that kept its size in a fake run is not where it would really be.
    Group fake(26, 18);
    fake.scene.s.windows[2].followed = false;
    CHECK(found(before, fake).empty());
}

void reading()
{
    const std::string good = "rsscaled 1\nwork\t0\t0\t1920\t1032\nscreen\t0\t0\t1920\t1080\n"
                             "window\t18446744073709551615\t0\t0\t349110272\t256\t1\t1\t2\t3\t4\t5\t6\t7\t8\t2\t144\tMain\tTab\\there\\\\\n"
                             "drawn\t18446744073709551615\t0\t0\t10\t10\t-1\t0\t12\t10\t37\t1\tline\\nbreak\nend\n";
    Snapshot s;
    std::string error;
    std::istringstream in(good);
    CHECK(readSnapshot(in, s, error));
    CHECK(s.windows.size() == 1 && s.windows[0].text == "Tab\there\\" && s.windows[0].dpi == 144);
    CHECK(s.windows[0].client.right == 7 && s.windows[0].awareness == Awareness::perMonitor);
    CHECK(s.drawn.size() == 1 && s.drawn[0].text == "line\nbreak" && s.drawn[0].ink.left == -1);
    CHECK(escapeField("Tab\there\\") == "Tab\\there\\\\");

    const auto fails = [](const std::string& text) {
        Snapshot x;
        std::string e;
        std::istringstream i(text);
        return !readSnapshot(i, x, e) && !e.empty();
    };
    CHECK(fails(""));
    CHECK(fails("something else\n"));
    CHECK(fails(good.substr(0, good.size() - 4)));      // cut off before the end
    CHECK(fails("rsscaled 1\nwork\t0\t0\tx\t1\nend\n"));
    CHECK(fails("rsscaled 1\nwindow\t1\t2\nend\n"));
}

Report reportWith(const Verdict& v, const Coverage& c)
{
    Report r;
    r.version = "test";
    r.program = "C:\\a \"b\".exe";
    r.mode = "fake";
    r.scales.push_back({150, "", {{"start", 1, v, c}}});
    return r;
}

void results()
{
    CHECK(exitCode(reportWith({}, {})) == nothingFound);
    CHECK(exitCode(Report{}) == couldNotCheck);

    Coverage gap;
    gap.notChecked.push_back("Main window: no text that could be checked was seen");
    CHECK(exitCode(reportWith({}, gap)) == couldNotCheck);
    CHECK(textReport(reportWith({}, gap)).find("could not check") != std::string::npos);

    Finding f;
    f.rule = Rule::cutText;
    f.text = "Save\nnow";
    Verdict v;
    v.problems.push_back(f);
    CHECK(exitCode(reportWith(v, gap)) == problemFound);    // a gap does not hide a problem
    CHECK(jsonReport(reportWith(v, {})).find("\"program\": \"C:\\\\a \\\"b\\\".exe\"") != std::string::npos);
    CHECK(jsonReport(reportWith(v, {})).find("Save\\u000anow") != std::string::npos);

    Verdict old;
    old.before.push_back(f);
    Report r = reportWith(old, {});
    CHECK(exitCode(r) == nothingFound);
    r.strict = true;
    CHECK(exitCode(r) == problemFound);

    Report disturbed = reportWith({}, {});
    disturbed.disturbed.push_back("the window \"Error\" is there only without rsScaled");
    CHECK(exitCode(disturbed) == couldNotCheck);
    CHECK(textReport(disturbed).find("\nwarning: the window \"Error\" is there only without rsScaled\n") != std::string::npos);
    CHECK(jsonReport(disturbed).find("\"disturbed\": [\"the window \\\"Error\\\" is there only without rsScaled\"]") != std::string::npos);

    Report failed = reportWith({}, {});
    failed.scales.push_back({175, "the program ended", {}});
    CHECK(exitCode(failed) == couldNotCheck);
}

void seen()
{
    Scene s;
    CHECK(coverage(s.s).notChecked.size() == 1);        // nothing drawn at all
    s.label(2, "Name", {10, 10, 110, 26}, 50);
    s.add(3, "Button", "Painted some other way", {10, 40, 110, 60});
    const Coverage c = coverage(s.s);
    CHECK(c.texts == 1 && c.notChecked.empty());
    CHECK(c.unseen.size() == 1 && c.unseen[0] == "Painted some other way");

    // Blanks are not a text that was checked, but nothing is missing from the control either.
    s.label(9, " ", {200, 10, 220, 26}, 5);
    CHECK(coverage(s.s).texts == 1 && coverage(s.s).unseen.size() == 1);
    Scene empty;
    empty.label(2, " ", {10, 10, 30, 26}, 5);
    CHECK(coverage(empty.s).texts == 0 && coverage(empty.s).notChecked.size() == 1);

    // Nobody can see what is scrolled out of a panel, so it was not painted some other way.
    s.add(4, "Panel", "", {10, 100, 210, 200}, 1, scrollBar);
    s.add(5, "Static", "Further down", {0, 120, 100, 136}, 4);
    s.add(6, "Static", "Half in view", {0, 92, 100, 108}, 4);
    const Coverage scrolled = coverage(s.s);
    CHECK(scrolled.unseen.size() == 2 && scrolled.unseen[1] == "Half in view");
    CHECK(scrolled.hidden.size() == 1 && scrolled.hidden[0] == "Further down");

    // The caption of an icon is a name for screen readers and never drawn. A blank one says nothing at all.
    s.add(10, "Static", "  ", {300, 60, 332, 76});
    s.add(7, "Static", "Printer", {300, 10, 332, 42}, 1, 3);
    s.add(8, "Button", "Settings", {340, 10, 372, 42}, 1, 0x40);
    CHECK(coverage(s.s).unseen.size() == 2);
}

// Everything that a report can say, once
Report fullReport()
{
    Finding cut;
    cut.rule = Rule::cutText;
    cut.text = "Save\r\n\tnow";
    cut.message = "2 of 40 px are cut off at the right";
    cut.window = "Settings";
    cut.control = "Button";
    cut.id = 7;
    cut.where = {1, 2, 3, 4};
    cut.picture = "150-1-cut-text.png";
    Finding big;
    big.rule = Rule::tooBig;
    big.message = "too big";
    Finding note;
    note.rule = Rule::shortened;
    note.text = std::string(59, 'a') + "\xC3\xA9";      // 61 bytes, and the last letter has two
    note.message = "short";
    note.control = "Edit";
    note.window = std::string(60, 'b');

    State start{"start", 1, {{cut}, {note}, {big}}, {}};
    start.coverage.texts = 3;
    start.coverage.notChecked = {std::string(161, 'c')};
    start.coverage.unscaled = {"one", "two", "3", "4", "5", "6", "7", std::string(31, 'd')};
    start.coverage.unseen = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
    start.coverage.hidden = {"a\x01"};
    State next{"Go", 2, {{cut, cut}, {}, {}}, {}};
    Report r;
    r.version = "1.2";
    r.program = "a.exe";
    r.mode = "real";
    r.screen = {0, 0, 1920, 1080};
    r.remarks = {"one remark", "another"};
    r.disturbed = {std::string(401, 'e')};
    r.scales = {{150, "", {start, next}}, {175, "it ended", {}}};
    return r;
}

void wholeReports()
{
    const auto times = [](int n, char c) { return std::string(static_cast<std::size_t>(n), c); };
    Report r = fullReport();
    Report one = r;
    one.scales[0].states[0].coverage.texts = 1;
    CHECK(textReport(one).find("  start: 1 window, 1 text checked, 1 problem\n") != std::string::npos);
    CHECK(textReport(r) == "rsScaled 1.2, a.exe\n"
        "real scale, screen 1920x1080\n"
        "warning: " + times(400, 'e') + "...\n"
        "note: one remark\n"
        "note: another\n"
        "\n150%\n"
        "  start: 1 window, 3 texts checked, 1 problem\n"
        "    not there at 100%:\n"
        "      cut-text \"Save   now\": 2 of 40 px are cut off at the right\n"
        "        Button id 7 in \"Settings\"\n"
        "        150-1-cut-text.png\n"
        "    also there at 100%:\n"
        "      window-too-big: too big\n"
        "    notes:\n"
        "      shortened-text \"" + times(59, 'a') + "...\": short\n"
        "        Edit in \"" + times(60, 'b') + "\"\n"
        "    text not checked in " + times(160, 'c') + "...\n"
        "    not checked, the fake scale did not reach them: \"one\", \"two\", \"3\", \"4\", \"5\", \"6\", \"7\", \"" + times(30, 'd') + "...\"\n"
        "    not checked, nobody saw them being drawn: \"1\", \"2\", \"3\", \"4\", \"5\", \"6\", \"7\", \"8\" and 2 more\n"
        "    not checked, outside the visible part of their container: \"a \"\n"
        "  Go: 2 windows, 0 texts checked, 2 problems\n"
        "    not there at 100%:\n"
        "      cut-text \"Save   now\": 2 of 40 px are cut off at the right\n"
        "        Button id 7 in \"Settings\"\n"
        "        150-1-cut-text.png\n"
        "      cut-text \"Save   now\": 2 of 40 px are cut off at the right\n"
        "        Button id 7 in \"Settings\"\n"
        "        150-1-cut-text.png\n"
        "\n175%\n"
        "  could not check: it ended\n"
        "\nresult: problem found\n");

    // Shorter, because the list of names is the same in both
    State& start = r.scales[0].states[0];
    start.coverage.notChecked = {"w"};
    start.coverage.unscaled = {"x", "x2"};
    start.coverage.unseen = {"y"};
    r.scales[0].states[0].verdict.notes.clear();
    r.scales[0].states[1].verdict.problems.pop_back();
    r.disturbed = {"z"};
    const std::string cut = "            {\"rule\": \"cut-text\", \"text\": \"Save\\u000d\\u000a\\u0009now\", \"message\": \"2 of 40 px are cut off at the right\", "
        "\"window\": \"Settings\", \"class\": \"Button\", \"id\": 7, \"rect\": [1, 2, 3, 4], \"picture\": \"150-1-cut-text.png\"}";
    CHECK(jsonReport(r) == "{\n  \"tool\": \"rsScaled\",\n  \"version\": \"1.2\",\n  \"program\": \"a.exe\",\n  \"mode\": \"real\",\n"
        "  \"screen\": [1920, 1080],\n  \"strict\": false,\n  \"result\": \"problem found\",\n  \"exitCode\": 1,\n  \"error\": null,\n"
        "  \"remarks\": [\"one remark\", \"another\"],\n  \"disturbed\": [\"z\"],\n  \"scales\": [\n"
        "    {\n      \"scale\": 150,\n      \"changed\": false,\n      \"longer\": 0,\n      \"error\": null,\n      \"states\": [\n"
        "        {\n          \"name\": \"start\",\n          \"windows\": 1,\n          \"textsChecked\": 3,\n"
        "          \"problems\": [\n" + cut + "\n          ],\n"
        "          \"alsoAt100\": [\n            {\"rule\": \"window-too-big\", \"text\": \"\", \"message\": \"too big\", \"window\": \"\", \"class\": \"\", "
        "\"id\": 0, \"rect\": [0, 0, 0, 0]}\n          ],\n"
        "          \"notes\": [],\n          \"notChecked\": [\"w\"],\n          \"notScaled\": [\"x\", \"x2\"],\n          \"notLonger\": [],\n          \"notSeen\": [\"y\"],\n"
        "          \"notInView\": [\"a\\u0001\"]\n        },\n"
        "        {\n          \"name\": \"Go\",\n          \"windows\": 2,\n          \"textsChecked\": 0,\n"
        "          \"problems\": [\n" + cut + "\n          ],\n          \"alsoAt100\": [],\n          \"notes\": [],\n"
        "          \"notChecked\": [],\n          \"notScaled\": [],\n          \"notLonger\": [],\n          \"notSeen\": [],\n          \"notInView\": []\n        }\n      ]\n    },\n"
        "    {\n      \"scale\": 175,\n      \"changed\": false,\n      \"longer\": 0,\n      \"error\": \"it ended\",\n      \"states\": []\n    }\n  ]\n}\n");

    Report none;
    none.mode = "fake";
    none.strict = true;
    none.error = "no window";
    CHECK(textReport(none) == "rsScaled , \nfake scale: only the program was told about it\ncould not check: no window\n\nresult: could not check\n");
    const std::string json = jsonReport(none);
    CHECK(json.find("\"strict\": true,\n  \"result\": \"could not check\",\n  \"exitCode\": 2,\n  \"error\": \"no window\",\n  \"remarks\": [],") != std::string::npos);
    CHECK(json.ends_with("\"scales\": []\n}\n"));
    // A scale without a look at the program is a gap, and so is an error next to one.
    Report gap = fullReport();
    gap.disturbed.clear();
    gap.scales = {{150, "", {}}};
    CHECK(exitCode(gap) == couldNotCheck);
    gap.scales = {{150, "it ended", {{"start", 1, {}, {}}}}};
    CHECK(exitCode(gap) == couldNotCheck);
    gap.scales[0].error.clear();
    CHECK(exitCode(gap) == nothingFound);
    gap.error = "x";
    CHECK(exitCode(gap) == couldNotCheck);
}

// Each option with its limits
void optionLimits()
{
    Options o;
    CHECK(parseOptions({"--settle", "100", "--timeout", "1000", "--json", "j", "--pictures", "p", "--keep", "k", "--screen", "640x480", "a.exe"}, o).empty());
    CHECK(o.settle == 100 && o.timeout == 1000 && o.json == "j" && o.pictures == "p" && o.keep == "k");
    CHECK(o.screenGiven && o.screenWidth == 640 && o.screenHeight == 480 && o.mode == Mode::fake && !o.strict);
    CHECK(parseOptions({"--settle", "60000", "--timeout", "600000", "--screen", "16384x16384", "--scales", "101,500", "--mode", "fake", "a.exe"}, o).empty());
    CHECK((o.scales == std::vector<int>{101, 500}) && o.screenWidth == 16384 && o.screenHeight == 16384);
    CHECK(parseOptions({"a.exe"}, o).empty() && !o.screenGiven && o.screenWidth == 1920 && (o.scales == std::vector<int>{150}) && o.settle == 1500 && o.timeout == 30000);
    for (const auto& [name, value] : std::vector<std::pair<std::string, std::string>>{{"--settle", "99"}, {"--settle", "60001"}, {"--settle", "1s"}, {"--settle", ""},
             {"--timeout", "999"}, {"--timeout", "600001"}, {"--screen", "639x480"}, {"--screen", "640x479"}, {"--screen", "16385x480"}, {"--screen", "640x16385"},
             {"--screen", "640"}, {"--screen", "640x480x2"}, {"--scales", "501"}, {"--scales", "150,"}, {"--scales", "150%%"}, {"--press", ""}})
        CHECK(parseOptions({name, value, "a.exe"}, o) == '"' + value + "\" is not a value for " + name);
    CHECK(parseOptions({"--what", "a.exe"}, o) == "unknown option --what");
    CHECK(parseOptions({"--keep"}, o) == "--keep needs a value");
    for (const char* name : {"--json", "--pictures", "--keep", "--press"})       // a variable that nobody set
        CHECK(parseOptions({name, "", "a.exe"}, o) == std::string("\"\" is not a value for ") + name);
    CHECK(parseOptions({"--strict"}, o) == "no program given");
    CHECK(parseOptions({"--version", "--what"}, o).empty() && o.version && !o.help);
}

// The smallest difference that counts, at the corners of the squares of 8x8 pixels
void smallDifferences()
{
    const auto differs = [](const std::vector<Rect>& parts, Rect inside = {0, 0, 200, 100}) {
        TopWindow a = painted({}), b = a;
        for (const Rect& r : parts)
            for (int y = r.top; y < r.bottom; ++y)
                for (int x = r.left; x < r.right; ++x)
                    b.picture.pixels[static_cast<std::size_t>(y) * 200 + x] = 0;
        a.inside = b.inside = inside;
        return !looks({{b}}, {{a}})[0].where.empty();
    };
    CHECK(differs({{0, 0, 4, 4}, {8, 0, 12, 4}}));                              // 16 pixels in each of two squares
    CHECK(!differs({{0, 0, 4, 4}, {8, 0, 11, 5}}));                             // 15 in the second
    CHECK(!differs({{0, 0, 4, 4}, {0, 8, 4, 12}}));                             // one column of squares
    CHECK(!differs({{0, 0, 3, 5}, {8, 0, 11, 5}, {16, 0, 17, 1}}));             // the pixel of a neighbour does not help
    CHECK(!differs({{0, 0, 3, 5}, {8, 0, 11, 5}, {0, 8, 1, 9}, {8, 8, 9, 9}}));
    CHECK(differs({{184, 96, 188, 100}, {192, 96, 196, 100}}));                 // the last row
    CHECK(!differs({{0, 0, 16, 8}}, {8, 0, 200, 100}));

    Picture p{2, 1, {1, 2}}, first = p, last = p;
    first.pixels[0] = 9;
    last.pixels[1] = 9;
    CHECK((steady({first, p}).pixels == std::vector<std::uint32_t>{restless, 2}) && (steady({last, p}).pixels == std::vector<std::uint32_t>{1, restless}));
    // Every digit is left out of a title.
    CHECK(apart({{{"Main", "Page 0123456789"}}}, {{{"Main", "Page 8"}}}).empty());
    CHECK(apart({{{"Main", "Page /"}}}, {{{"Main", "Page :"}}}).size() == 2);
}

// When a text that was cut at 100% too counts as worse
void worseLimits()
{
    const auto judge = [](int before, int sizeBefore, int now, int sizeNow, Rule rule = Rule::cutText) {
        Finding a, b;
        a.key = b.key = "k";
        a.rule = b.rule = rule;
        a.lost = before;
        a.size = sizeBefore;
        b.lost = now;
        b.size = sizeNow;
        return compare({a}, {b});
    };
    CHECK(judge(3, 68, 8, 68).before.size() == 1 && judge(3, 68, 9, 68).problems.size() == 1);
    CHECK(judge(10, 100, 24, 110).problems.size() == 1);
    CHECK(judge(10, 100, 24, 120).before.size() == 1);      // twice the share is not more than twice
    CHECK(judge(10, 100, 24, 119).problems.size() == 1);
    CHECK(judge(2, 10, 9, 100).before.size() == 1);
    CHECK(judge(3, 68, 60, 68, Rule::tooBig).before.size() == 1);
    CHECK(judge(3, 68, 60, 68, Rule::coveredText).before.empty() && judge(3, 68, 60, 68, Rule::coveredText).problems.empty());
    CHECK(judge(10000, 50000, 50000, 60000).problems.size() == 1);      // the products do not fit an int
    CHECK(judge(3, 68, 9, 68).problems[0].message == ", at 100% only 3 of 68 px");
    for (const Rule rule : {Rule::cutText, Rule::coveredText, Rule::overlap, Rule::outside, Rule::tooBig, Rule::shortened, Rule::offScreen}) {
        Finding f;
        f.rule = rule;
        const bool note = rule == Rule::shortened || rule == Rule::offScreen;
        CHECK(compare({}, {f}).notes.size() == note && compare({}, {f}).problems.size() == !note);
    }
}

// What a fake scale did not reach
void unscaledLimits()
{
    // The text and its control are 100 px wide at 100%. At 150% half of the growth is 25 px.
    const auto left = [](int inkWidth, int inkHeight, const char* text = "Name", Rect room = {0, 0, 200, 40}, std::uint64_t on = 2, const char* cls = "Main") {
        Scene base, now;
        for (Scene* s : {&base, &now}) {
            s->s.windows[0].className = cls;
            s->add(2, "Static", "Name", {10, 10, 210, 50});
        }
        base.draw(on, text, {0, 0, 200, 40}, {0, 0, 100, 20});
        now.draw(on, text, room, {0, 0, inkWidth, inkHeight});
        now.s.scale = 150;
        now.s.fake = true;
        const auto names = dropUnscaled(base.s, now.s);
        return std::to_string(names.size()) + (now.s.drawn.empty() ? " dropped" : " kept");
    };
    CHECK(left(124, 24) == "1 dropped" && left(125, 24) == "0 kept" && left(124, 25) == "0 kept");
    CHECK(left(100, 20, "") == "0 dropped");
    // Text above the client area of a window is its menu.
    CHECK(left(100, 20, "File", {0, -20, 50, 0}, 1) == "0 dropped" && left(100, 20, "File", {0, -20, 50, 1}, 1) == "1 dropped");
    CHECK(left(100, 20, "File", {0, -20, 50, 0}, 2) == "1 dropped");
    CHECK(left(100, 20, "Open", {0, 0, 50, 20}, 1, "#32768") == "0 dropped");

    Scene base, now;
    for (Scene* s : {&base, &now}) {
        s->add(2, "Static", "", {0, 0, 100, 100});
        for (const char* text : {"b", "a", "b"})
            s->draw(2, text, {0, 0, 100, 20}, {0, 0, 20, 10});
        s->draw(1, "a", {0, 0, 100, 20}, {0, 0, 20, 10});
    }
    now.add(3, "Edit", "", {0, 0, 10, 10});
    now.draw(3, "new", {0, 0, 10, 10}, {0, 0, 10, 10});         // not there at 100%, so nothing can be said
    now.s.windows[1].frame = Rect{0, 0, 125, 125};
    now.s.scale = 150;
    CHECK((dropUnscaled(base.s, now.s) == std::vector<std::string>{"a", "b"}));
    CHECK(now.s.drawn.size() == 1 && now.s.windows[1].followed && now.s.windows[2].followed);
    now.s.windows[1].frame.right = 124;
    dropUnscaled(base.s, now.s);
    CHECK(!now.s.windows[1].followed);
}

// The list of what nobody looked at
void coverageLimits()
{
    Scene s;
    s.label(2, "Name", {10, 10, 110, 26}, 50);
    s.add(3, "Button", "Unseen", {10, 40, 110, 60});
    s.add(4, "Button", "Not there", {10, 70, 110, 90}).visible = false;
    s.draw(4, "Not there", {0, 0, 100, 20}, {0, 0, 50, 16});
    s.draw(99, "Gone", {0, 0, 100, 20}, {0, 0, 50, 16});        // its window was closed in between
    s.add(5, "Edit", "", {10, 100, 110, 120});
    s.draw(5, "typed", {0, 0, 100, 20}, {0, 0, 50, 16});
    Coverage c = coverage(s.s);
    CHECK(c.texts == 1 && c.notChecked.empty() && (c.unseen == std::vector<std::string>{"Unseen"}));
    CHECK(coverage(s.s, [&] { Finding f; f.place = stableKeys(s.s).at(3); return std::vector{f}; }()).unseen.empty());

    // A window that is not DPI aware: one reason for the window, and nothing about its controls
    s.s.windows[0].awareness = Awareness::unaware;
    c = coverage(s.s);
    CHECK(c.texts == 0 && c.unseen.empty() && c.notChecked.size() == 1 && c.notChecked[0] == "Main window: the program is not DPI aware, Windows stretches it as a picture");
    s.s.windows[0].awareness = Awareness::system;
    s.s.windows[0].className = "Qt5Window";
    s.s.fake = true;
    CHECK(coverage(s.s).notChecked[0] == "Main window: a fake scale is not reliable for this kind of program, use real");
    s.s.fake = false;
    s.s.drawn.clear();
    s.s.windows[0].text.clear();
    c = coverage(s.s);
    CHECK(c.notChecked.size() == 1 && c.notChecked[0] == "Qt5Window: it draws its texts itself, so text that is cut off was not checked, only the size of the window" && c.unseen.empty());
}

void damagedFiles()
{
    const auto read = [](const std::string& text) {
        std::istringstream in(text);
        Snapshot s;
        std::string error;
        return readSnapshot(in, s, error) ? "good, " + std::to_string(s.windows.size()) + " " + std::to_string(s.drawn.size()) : error;
    };
    const std::string head = "rsscaled 1\nwork\t0\t0\t9\t8\nscreen\t1\t2\t3\t4\n";
    const std::string window = "window\t7\t0\t-5\t1\t2\t1\t0\t0\t9\t9\t1\t1\t8\t8\t2\t144\tMain\t";
    CHECK(read("") == "not a snapshot of this version" && read("rsscaled 2\nend\n") == "not a snapshot of this version");
    CHECK(read(head + "end\n") == "good, 0 0" && read(head) == "the snapshot is not complete");
    CHECK(read(head + window + "\nend\n") == "good, 1 0");      // an empty title is still a field
    CHECK(read(head + window.substr(0, window.size() - 1) + "\nend\n") == "line 4 of the snapshot is damaged");
    CHECK(read("rsscaled 1\nwork\t0\t0\t9\nend\n") == "line 2 of the snapshot is damaged");
    CHECK(read("rsscaled 1\nwork\t0\t0\t9\t8x\nend\n") == "line 2 of the snapshot is damaged");
    CHECK(read("rsscaled 1\nwork\t0\t0\t9\t\nend\n") == "line 2 of the snapshot is damaged");
    CHECK(read(head + "drawn\t7\t0\t0\t1\t1\t0\t0\t1\t1\t32\t1\ta\t1\t2\t3\nend\n") == "line 4 of the snapshot is damaged");
    CHECK(read(head + "later\tsomething\nend\n") == "good, 0 0");
    // A window in itself, two in each other, and one in a window that is not there
    const auto inside = [](const char* handle, const char* parent) {
        return "window\t" + std::string(handle) + '\t' + parent + "\t5\t1\t2\t1\t0\t0\t9\t9\t1\t1\t8\t8\t2\t144\tMain\t\n";
    };
    CHECK(read(head + inside("7", "7") + "end\n") == "line 4 of the snapshot has a window without its parent");
    CHECK(read(head + inside("7", "8") + inside("8", "7") + "end\n") == "line 4 of the snapshot has a window without its parent");
    CHECK(read(head + inside("7", "0") + inside("8", "7") + inside("7", "8") + "end\n") == "good, 2 0");

    std::istringstream in(head + window + "a\\tb\\n\\r\\\\c\\\nend\n");
    Snapshot s;
    std::string error;
    CHECK(readSnapshot(in, s, error) && s.screen.left == 1 && s.screen.bottom == 4 && s.work.right == 9);
    const Window& w = *s.find(7);
    CHECK(w.id == -5 && w.style == 1 && w.exStyle == 2 && w.visible && w.dpi == 144 && w.awareness == Awareness::perMonitor && w.text == "a\tb\n\r\\c\\");
    CHECK(escapeField("a\tb\n\r\\c") == "a\\tb\\n\\r\\\\c");
}

// Texts of the window itself, and captions that are gone
void hiddenLimits()
{
    // A see-through button paints its face over the text behind it, all but one pixel at its edges.
    const auto under = [](Rect ink, const char* cls = "Button", std::uint32_t style = 0, bool centred = false) {
        Scene base, now;
        for (Scene* s : {&base, &now}) {
            s->draw(1, "Title", {0, 0, 300, 60}, {0, 0, 40, 16});
            Window& b = s->add(2, cls, "Go", {100, 100, 200, 130}, 1, style);
            b.followed = true;
        }
        now.s.drawn[0].ink = now.s.drawn[0].room = ink;
        now.draw(2, "Title", ink, ink);
        now.draw(2, "Go", {0, 0, 100, 30}, {40, 7, 60, 23}, centred ? 1 | singleLine : singleLine);
        std::size_t n = 0;
        for (const Finding& f : findProblems(now.s, &base.s))
            n += f.rule == Rule::coveredText;
        return n == 1;
    };
    CHECK(!under({60, 105, 102, 121}) && under({60, 105, 103, 121}));
    CHECK(!under({198, 105, 240, 121}) && under({197, 105, 240, 121}));
    CHECK(!under({110, 87, 150, 102}) && under({110, 87, 150, 103}));
    CHECK(!under({110, 128, 150, 144}) && under({110, 127, 150, 143}));
    CHECK(under({60, 105, 120, 121}, "WindowsForms10.BUTTON.app.0.1") && !under({60, 105, 120, 121}, "Static"));
    CHECK(under({60, 105, 120, 121}, "Button", 1) && !under({60, 105, 120, 121}, "Button", 2));
    CHECK(under({60, 105, 120, 121}, "Button", 11, true) && !under({60, 105, 120, 121}, "Button", 11));

    // A caption that was there at 100% and is under another control now. Only what lies above it counts, and all of it.
    const auto gone = [](Rect over, std::uint32_t overEx = 0, bool visible = true, bool moved = false, std::uint32_t labelStyle = clipSiblings) {
        Scene before, now;
        before.add(3, "Static", "Name", {10, 10, 60, 26}, 1, clipSiblings);
        before.draw(3, "Name", {0, 0, 50, 16}, {0, 0, 40, 16});
        now.add(5, "Panel", "", {0, 200, 200, 300});
        Window& w = now.add(4, "Panel", "", over, moved ? 5 : 1);
        w.exStyle = overEx;
        w.visible = visible;
        now.add(3, "Static", "Name", {10, 10, 60, 26}, 1, labelStyle);
        const auto f = findProblems(now.s, &before.s);
        return f.size() == 1 && f[0].rule == Rule::coveredText && f[0].message == "all of it is under Panel";
    };
    CHECK(gone({10, 10, 60, 26}));
    CHECK(!gone({11, 10, 60, 26}) && !gone({10, 11, 60, 26}));
    CHECK(!gone({10, 10, 60, 26}, 0x20) && !gone({10, 10, 60, 26}, 0, false) && !gone({10, 10, 60, 26}, 0, true, false, 0));
    CHECK(!gone({10, -190, 60, -174}, 0, true, true));

    // A text that was drawn is judged by what was drawn, and only once.
    Scene before, now;
    for (Scene* s : {&before, &now}) {
        if (s == &now)
            s->add(4, "Panel", "", {0, 0, 100, 40});
        s->add(3, "Static", "Name", {10, 10, 60, 26}, 1, clipSiblings);
        s->draw(3, "Name: x", {0, 0, 50, 16}, {0, 0, 40, 16});
    }
    CHECK(findProblems(now.s, &before.s).size() == 1);

    // What the first snapshot has of windows that were hidden or closed counts for nothing.
    Scene odd = before;
    odd.s.windows.back().visible = false;
    odd.draw(77, "Closed", {0, 0, 50, 16}, {0, 0, 40, 16});
    now.s.drawn.clear();
    CHECK(findProblems(now.s, &odd.s).empty() && findProblems(now.s, &before.s).size() == 1);
}

// What was still free to change after the tests above
void leftovers()
{
    // A label in a panel that scrolls can still be under a field, and one that is cut off is reported once.
    for (const std::uint32_t style : {0x00100000u, scrollBar}) {
        Scene s;
        s.add(2, "Panel", "", {0, 0, 200, 100}, 1, style);
        s.label(3, "Name", {10, 10, 60, 26}, 50, 16, 2);
        s.add(4, "Edit", "", {40, 10, 90, 30}, 2);
        CHECK(s.only(Rule::coveredText));
    }
    Scene once;
    once.add(2, "Panel", "", {0, 0, 200, 100});
    once.label(3, "Name", {170, 10, 220, 26}, 50, 16, 2);
    once.add(4, "Edit", "", {160, 10, 200, 30}, 2);
    const Snapshot empty;
    const auto reported = findProblems(once.s, &empty);
    CHECK(reported.size() == 1 && reported[0].rule == Rule::cutText);
    CHECK(findProblems(once.s).size() == 2);        // at 100% both are needed, to compare with
    // A button whose text is cut off a little at 100%, and that sticks out of its panel later while the text is whole
    const auto stuck = [](int width, Rect text) {
        Scene s;
        s.add(2, "Panel", "", {0, 0, width, 100});
        s.add(3, "Button", "Go", {100, 10, 200, 30}, 2);
        s.draw(3, "Go", {0, 0, 100, 20}, text);
        return s.s;
    };
    const Snapshot small = stuck(300, {97, 2, 103, 14}), later = stuck(150, {10, 2, 30, 14});
    const auto v = compare(findProblems(small), findProblems(later, &small));
    CHECK(v.problems.size() == 1 && v.problems[0].rule == Rule::outside);
    // The inner panel cuts off 2 px and the outer one 40.
    Scene both;
    both.add(2, "Panel", "", {0, 0, 180, 100});
    both.add(3, "Panel", "", {0, 0, 218, 100}, 2);
    both.label(4, "Name", {170, 10, 220, 26}, 50, 16, 3);
    CHECK(both.only(Rule::cutText) && both.problems()[0].lost == 40);

    // Any of the three flags for "..." makes it a note, and an icon or a bitmap has a caption that nobody sees.
    for (const std::uint32_t flag : {0x4000u, 0x8000u, 0x40000u}) {
        Scene s;
        s.label(3, "Name", {10, 10, 40, 26}, 50);
        s.s.drawn[0].flags |= flag;
        CHECK(s.only(Rule::shortened));
    }
    Scene drawnLater;
    drawnLater.label(2, "Name", {10, 10, 110, 26}, 50);
    drawnLater.add(3, "Static", "Icon", {10, 40, 42, 72}, 1, 3);
    drawnLater.add(4, "Static", "Bitmap", {50, 40, 82, 72}, 1, 14);
    drawnLater.add(5, "WindowsForms10.STATIC.app.0.1", "Seen", {90, 40, 122, 72});
    CHECK((coverage(drawnLater.s).unseen == std::vector<std::string>{"Seen"}));

    // The text of one button is cut, and that says nothing about another one that sticks out.
    Scene two;
    two.add(2, "Panel", "", {0, 0, 200, 100});
    two.add(3, "Button", "Save", {10, 10, 50, 30}, 2);
    two.draw(3, "Save", {0, 0, 40, 20}, {0, 0, 60, 16});
    two.add(4, "Button", "", {150, 10, 250, 30}, 2);
    CHECK(two.problems().size() == 2);
    // A list that only scrolls down does not stick out at the bottom.
    Scene down;
    down.add(2, "Panel", "", {0, 0, 200, 100}, 1, scrollBar);
    down.add(3, "Button", "", {10, 80, 50, 130}, 2);
    CHECK(down.clean());

    // Placed by nobody, or without a text: nothing can be under it.
    Scene unknown;
    unknown.label(3, "Name", {10, 10, 60, 26}, 50);
    unknown.add(4, "Edit", "", {40, 10, 90, 30});
    unknown.s.drawn[0].placed = false;
    CHECK(unknown.clean());
    unknown.s.drawn[0].ink.right = 70;
    CHECK(unknown.only(Rule::cutText) && unknown.problems()[0].where.right == unknown.s.windows[1].frame.right);

    // A window that Windows stretches in a fake run grows in both directions.
    Scene wide;
    wide.s.scale = 150;
    wide.s.fake = true;
    wide.s.windows[0].awareness = Awareness::unaware;
    wide.s.windows[0].frame = {0, 0, 1400, 300};
    CHECK(wide.only(Rule::tooBig));

    // Windows that are not DPI aware have no lost captions, and a control that is reported as outside has none either.
    for (const bool aware : {true, false}) {
        Scene before, now;
        for (Scene* s : {&before, &now}) {
            s->add(2, "Panel", "", {0, 0, 200, 100});
            s->add(3, "Static", "Name", s == &now ? Rect{210, 10, 260, 26} : Rect{10, 10, 60, 26}, 2);
            s->add(5, "Button", "Go", s == &now ? Rect{210, 50, 260, 70} : Rect{10, 50, 60, 70}, 2);
        }
        before.draw(3, "Name", {0, 0, 50, 16}, {0, 0, 40, 16});
        before.draw(5, "Go", {0, 0, 50, 20}, {10, 2, 40, 18});
        now.s.windows[0].awareness = aware ? Awareness::system : Awareness::unaware;
        const auto f = findProblems(now.s, &before.s);
        CHECK(f.size() == (aware ? 2 : 1));
        CHECK(std::count_if(f.begin(), f.end(), [](const Finding& x) { return x.rule == Rule::cutText; }) == aware);
    }

    // The same text in another window says nothing about whether it grew.
    Scene base, now;
    base.draw(1, "Name", {0, 0, 100, 20}, {0, 0, 10, 5});
    now.draw(1, "Name", {0, 0, 100, 20}, {0, 0, 60, 24});
    base.add(2, "Static", "Name", {0, 0, 100, 20});
    now.add(2, "Static", "Name", {0, 0, 100, 20});
    base.draw(2, "Name", {0, 0, 100, 20}, {0, 0, 40, 16});
    now.draw(2, "Name", {0, 0, 100, 20}, {0, 0, 40, 16});
    now.s.scale = 150;
    CHECK(dropUnscaled(base.s, now.s).size() == 1 && now.s.drawn.size() == 1);

    // Names of windows
    CHECK(plainClass("AZaz_[@") == "azaz_[@");
    CHECK(plainClass("WindowsForms10.BUTTON.app.0.1") == "windowsforms10.button" && plainClass("WindowsForms") == "windowsforms" && plainClass("WindowsForms..a") == "windowsforms.");
    Scene ids;
    ids.s.windows[0].text = "Page 0123456789/:";
    ids.add(1000, "Button", "", {0, 0, 1, 1}).id = 1;
    ids.add(1001, "Button", "", {0, 0, 1, 1}).id = 0xFFFF;
    ids.add(1002, "Button", "", {0, 0, 1, 1}).id = 0x10000;
    ids.add(1003, "Button", "", {0, 0, 1, 1}).id = 0;
    const auto keys = stableKeys(ids.s);
    CHECK(keys.at(1) == "/main(Page /:).0" && keys.at(1000) == keys.at(1) + "/button#1.0" && keys.at(1001) == keys.at(1) + "/button#65535.0");
    CHECK(keys.at(1002) == keys.at(1) + "/button.0" && keys.at(1003) == keys.at(1) + "/button.1");

    std::istringstream in("rsscaled 1\n"
        "window\t7\t0\t0\t0\t0\t0\t0\t0\t9\t9\t1\t1\t8\t8\t0\t96\tA\t\n"
        "window\t8\t0\t0\t0\t0\t1\t0\t0\t9\t9\t1\t1\t8\t8\t9\t96\tA\t\n"
        "drawn\t7\t0\t0\t1\t1\t0\t0\t1\t1\t32\t0\ta\t1\t2\t3\t4\nend\nnot read any more\t\n");
    Snapshot s;
    std::string error;
    CHECK(readSnapshot(in, s, error) && s.windows[0].awareness == Awareness::unaware && !s.windows[0].visible && s.windows[1].awareness == Awareness::perMonitor);
    CHECK(!s.drawn[0].placed && s.drawn[0].boxes.size() == 1 && s.drawn[0].boxes[0].bottom == 4);
}

// Captions that say nothing, controls that hide nothing, and windows that come and go
void leftOut()
{
    for (const char* blank : {" ", "\xC2\xA0", "\xE3\x80\x80", "\xE2\x80\x80", "\xE2\x80\x8B", " \xE3\x80\x80\xE2\x80\x83\xC2\xA0 "}) {
        Scene s;
        s.label(2, blank, {10, 10, 30, 26}, 40);
        CHECK(s.clean() && coverage(s.s).texts == 0);
    }
    for (const char* text : {"\xE2\x80\x8C", "\xE2\x80\xA6", "\xE3\x80\x81", " x", "\xE3\x80\x80x", "\xE2\x80\x83x", "\xE2\x80", "\xC2\xA9"}) {
        Scene s;
        s.label(2, text, {10, 10, 30, 26}, 40);
        CHECK(s.only(Rule::cutText) && coverage(s.s).texts == 1);
    }

    // SS_BLACKFRAME to SS_WHITEFRAME and SS_ETCHEDHORZ to SS_ETCHEDFRAME are lines, but only on a static control.
    for (std::uint32_t type = 0; type < 32; ++type)
        for (const char* cls : {"Static", "WindowsForms10.STATIC.app.0.1", "Panel"}) {
            Scene s;
            s.label(3, "Region", {10, 10, 80, 26}, 65);
            s.add(4, cls, "", {60, 10, 160, 30}, 1, type);
            const bool line = (type >= 7 && type <= 9) || (type >= 16 && type <= 18);
            CHECK(s.clean() == (line && cls[0] != 'P'));
        }

    for (const char* cls : {"tooltips_class32", "WindowsForms10.tooltips_class32.app.0.1", "ComboLBox", "#32768", "IME", "MSCTFIME UI"}) {
        Scene s;
        s.label(2, "Name", {10, 10, 40, 26}, 50);
        s.s.windows[0].className = cls;
        CHECK(s.clean() && coverage(s.s).notChecked.empty());
    }
}

// What a finding says, letter by letter
void sayings()
{
    const auto say = [](Rect room, Rect ink, std::uint32_t flags = singleLine) {
        Scene s;
        s.add(2, "Static", "Name", {10, 10, 110, 30});
        s.draw(2, "Name", room, ink, flags);
        const auto f = s.problems();
        return f.size() == 1 ? f[0].message : f.empty() ? std::string("fits") : std::string("several");
    };
    const Rect room{0, 0, 100, 20};
    CHECK(say(room, {0, 0, 101, 20}) == "fits");        // one column
    CHECK(say(room, {-1, 0, 100, 20}) == "fits");
    CHECK(say(room, {0, 0, 102, 20}) == "2 of 102 px are cut off at the right");
    CHECK(say(room, {-2, 0, 98, 20}) == "2 of 100 px are cut off at the left");
    CHECK(say(room, {-2, 0, 102, 20}) == "4 of 104 px are cut off at the left and right");
    CHECK(say(room, {-1, 0, 102, 20}) == "3 of 103 px are cut off at the right");
    CHECK(say(room, {0, 0, 50, 21}) == "1 of 21 px are cut off at the bottom");     // one row
    CHECK(say(room, {0, -1, 50, 19}) == "1 of 20 px are cut off at the top");
    CHECK(say(room, {0, -1, 50, 21}) == "2 of 22 px are cut off at the top and bottom");
    CHECK(say(room, {0, -1, 101, 20}) == "1 of 21 px are cut off at the top");
    CHECK(say(room, {200, 0, 230, 20}) == "30 of 30 px are cut off at the right");
    constexpr std::uint32_t editControl = 0x2000;
    CHECK(say(room, {0, 0, 50, 32}, editControl) == "12 of 32 px do not fit at the bottom, and Windows leaves out the whole line");
    CHECK(say(room, {0, 0, 50, 32}, editControl | singleLine) == "12 of 32 px are cut off at the bottom");
    CHECK(say(room, {0, 0, 50, 32}, 0) == "12 of 32 px are cut off at the bottom");
    CHECK(say(room, {0, -5, 50, 20}, editControl) == "5 of 25 px are cut off at the top");

    const auto field = [](std::uint64_t handle, int id, const char* cls) {
        Scene s;
        Window& w = s.add(handle, cls, "Save", {10, 10, 50, 30});
        w.id = id;
        s.draw(handle, "Save", {0, 0, 40, 20}, {4, 2, 64, 18});
        return s.problems()[0];
    };
    const Finding f = field(2, 1, "Button");
    CHECK(f.control == "Button" && f.id == 1 && f.text == "Save" && f.window == "Main window" && f.top == 1 && f.lost == 24 && f.size == 60);
    CHECK(f.where.left == 122 && f.where.top == 142 && f.where.right == 182 && f.where.bottom == 158);
    CHECK(field(2, 0xFFFF, "Button").id == 0xFFFF && field(2, 0x10000, "Button").id == 0 && field(2, -1, "Button").id == 0);
    CHECK(field(2, 7, "WindowsForms10.BUTTON.app.0.1").id == 0);
    Scene whole;
    whole.s.windows[0].frame = {0, 0, 2000, 900};
    const auto big = whole.problems();
    CHECK(big.size() == 1 && big[0].control.empty() && big[0].message == "2000x900 does not fit the work area of 1920x1032");
    whole.s.windows[0].frame = {900, 100, 2000, 900};
    CHECK(whole.problems()[0].message == "would fit, but opened partly outside the work area");

    // The pixels that hide a text are counted as one box around them.
    Scene two;
    two.label(3, "Name", {10, 10, 80, 50}, 60, 40);
    two.s.drawn.back().boxes = {{40, 20, 50, 30}, {5, 2, 60, 12}, {30, 34, 60, 36}, {35, 36, 60, 37}};
    two.add(4, "Edit", "", {40, 10, 200, 90});
    CHECK(two.only(Rule::coveredText) && two.problems()[0].message == "30x34 of it is under Edit");
}

// The limits of a whole window, in the pixels of the work area
void windowLimits()
{
    const auto rule = [](Rect frame, int scale = 100) {
        Scene s;
        s.s.scale = scale;
        s.s.work = {40, 30, 1840, 1030};
        s.s.windows[0].frame = frame;
        const auto f = s.problems();
        return f.empty() ? "" : ruleName(f[0].rule);
    };
    const std::string fits, big = "window-too-big", off = "window-off-screen";
    CHECK(rule({32, 30, 1848, 1038}) == fits);          // 8 px of the frame cannot be seen
    CHECK(rule({32, 30, 1849, 1038}) == big);
    CHECK(rule({32, 30, 1848, 1039}) == big);
    CHECK(rule({28, 30, 1852, 1042}, 150) == fits);
    CHECK(rule({28, 30, 1853, 1042}, 150) == big);
    CHECK(rule({31, 30, 1000, 900}) == off);
    CHECK(rule({32, 29, 1000, 900}) == off);
    CHECK(rule({1000, 30, 1849, 900}) == off);
    CHECK(rule({1000, 500, 1848, 1039}) == off);

    // In a fake run the probe has already made the taskbar larger, on whichever side of the screen it is.
    Scene bars;
    bars.s.scale = 150;
    bars.s.fake = true;
    bars.s.work = {60, 30, 1860, 1020};
    bars.s.windows[0].frame = {48, 30, 1872, 1032};
    CHECK(bars.clean());
    for (const Rect& wider : {Rect{47, 30, 1000, 900}, {48, 29, 1000, 900}, {1000, 30, 1873, 900}, {1000, 200, 1872, 1033}}) {
        bars.s.windows[0].frame = wider;
        CHECK(bars.only(Rule::offScreen));
    }
    // Only a program that is not DPI aware is stretched.
    bars.s.windows[0].frame = {100, 100, 1400, 800};
    CHECK(bars.clean());
}

// What a change to the rules on purpose showed to be untested
void notNoticed()
{
    // A wide blank is not the whole text.
    Scene letter;
    letter.label(2, "\xC2\xA0" "A", {10, 10, 20, 26}, 30);
    CHECK(letter.only(Rule::cutText));

    // The same text drawn twice in one control is one problem.
    Scene twice;
    twice.label(2, "Name", {10, 10, 110, 26}, 120);
    twice.draw(2, "Name", {0, 0, 100, 16}, {0, 0, 120, 16});
    CHECK(twice.only(Rule::cutText));

    // A text of the form belongs to a control when it is the text of the control too.
    Scene both;
    both.draw(1, "Name", {0, 0, 400, 20}, {0, 0, 50, 16});
    both.label(2, "Name", {10, 40, 110, 56}, 120);
    CHECK(both.only(Rule::cutText));

    // The place in the picture is that of the text, or of the control where dots stand for the rest.
    Scene places;
    places.label(2, "Name", {20, 10, 120, 26}, 130);
    const auto at = [&](int left, int right) {
        const Rect r = places.problems()[0].where;
        return r.left == left && r.top == 140 && r.right == right && r.bottom == 156;
    };
    CHECK(at(128, 258));
    places.s.drawn.back().flags |= endEllipsis;
    CHECK(places.only(Rule::shortened) && at(128, 228));

    // The panel around the label has room, but it sticks out of the page itself.
    Scene page;
    page.add(2, "Page", "", {10, 10, 210, 60});
    page.add(3, "Panel", "", {10, 10, 190, 90}, 2);
    page.label(4, "Name", {10, 30, 110, 46}, 50, 16, 3);
    CHECK(page.only(Rule::cutText));
    CHECK(page.problems()[0].message == "6 of 16 px are past the edge of its container");

    // Letters under a field, not in order, in the upper right corner of the screen
    Scene cover;
    cover.s.windows[0].client = {1000, 10, 1500, 300};
    cover.add(3, "Edit", "", {40, 0, 140, 12});
    cover.add(2, "Static", "ab", {0, 0, 200, 20}, 1, clipSiblings);
    cover.draw(2, "ab", {0, 0, 200, 20}, {50, 2, 120, 18});
    cover.s.drawn.back().boxes = {{50, 2, 70, 18}, {90, 2, 120, 18}, {52, 2, 60, 18}};
    CHECK(cover.only(Rule::coveredText));
    CHECK(cover.problems()[0].message == "70x10 of it is under Edit");

    // A text of the window under a frame that hides nothing
    Scene free, framed;
    free.draw(1, "Heading", {0, 0, 200, 20}, {0, 2, 80, 18});
    framed.draw(1, "Heading", {0, 0, 200, 20}, {0, 2, 80, 18});
    framed.add(2, "Button", "", {0, 10, 200, 100}, 1, groupBox);
    CHECK(findProblems(framed.s, &free.s).empty());
    framed.s.windows.back().style = child;
    CHECK(findProblems(framed.s, &free.s).size() == 1);

    // Two fields in a window that kept its size in a fake run
    Scene pair;
    pair.add(2, "Edit", "", {10, 10, 110, 30});
    pair.add(3, "Edit", "", {10, 25, 110, 45});
    CHECK(pair.only(Rule::overlap));
    pair.s.scale = 200;
    CHECK(pair.clean());                                // 5 px are little at 200%
    pair.s.scale = 199;
    CHECK(pair.only(Rule::overlap));
    pair.s.windows[0].followed = false;
    CHECK(pair.clean());

    // Far below in a panel that scrolls
    Scene scrolled;
    scrolled.add(2, "Panel", "", {10, 10, 210, 60}, 1, scrollBar);
    scrolled.add(3, "Edit", "", {10, 200, 110, 220}, 2);
    CHECK(scrolled.clean());

    // A label is lost, and a button beside it sticks out. That is two problems.
    const auto dialog = [](int top) {
        Scene s;
        s.add(2, "Panel", "", {10, 10, 210, 110});
        s.add(4, "Button", "Go", {150, 10, 150 + top, 30}, 2);
        s.add(3, "Static", "Language", {10, top, 90, top + 16}, 2, clipSiblings);
        return s;
    };
    Scene before = dialog(40);
    before.draw(3, "Language", {0, 0, 80, 16}, {0, 0, 60, 16});
    const auto lost = findProblems(dialog(105).s, &before.s);
    CHECK(lost.size() == 2);
    // The panel kept its size, so nobody knows.
    Scene kept = dialog(105);
    kept.s.windows[1].followed = false;
    CHECK(findProblems(kept.s, &before.s).empty());

    // Windows enlarges a program that is not DPI aware from its upper left corner.
    Scene stretched;
    stretched.s.scale = 150;
    stretched.s.fake = true;
    stretched.s.windows[0].awareness = Awareness::unaware;
    stretched.s.windows[0].frame = {300, 30, 1300, 630};
    CHECK(stretched.clean());                           // 1500x900 at 300,30
    stretched.s.windows[0].frame = {30, 300, 1030, 800};
    CHECK(stretched.only(Rule::offScreen));             // 1500x750 at 30,300
    stretched.s.windows[0].frame = {500, 30, 1500, 630};
    CHECK(stretched.only(Rule::offScreen));
}

// Which controls stick out of their container, and which lie under or over each other
// The same window after several steps
void steps()
{
    const auto one = [](const char* key, int list) {
        Verdict v;
        Finding f;
        f.key = key;
        (list == 0 ? v.problems : list == 1 ? v.before : v.notes).push_back(f);
        return v;
    };
    const auto left = [](Known& known, Verdict v) {
        known.drop(v);
        return std::to_string(v.problems.size()) + std::to_string(v.before.size()) + std::to_string(v.notes.size());
    };
    Known known;
    CHECK(left(known, one("a", 0)) == "100" && left(known, one("a", 0)) == "000" && left(known, one("a", 1)) == "000");
    CHECK(left(known, one("b", 1)) == "010" && left(known, one("b", 1)) == "000");
    CHECK(left(known, one("c", 2)) == "001" && left(known, one("c", 2)) == "000");
    // At 100% the text was cut at first too. After the step it fits there, and only there.
    CHECK(left(known, one("b", 0)) == "100");
    CHECK(left(known, one("b", 0)) == "000" && left(known, one("b", 1)) == "000");
    Known other;
    CHECK(left(other, one("a", 0)) == "100");
}

// What a program writes on its controls goes into the messages about others.
void foreignTexts()
{
    Scene s;
    s.label(2, "Name", {10, 10, 110, 26}, 50);
    s.add(3, "Button", "Two\nlines", {40, 10, 90, 30}, 1);
    const auto lines = s.problems();
    CHECK(lines.size() == 1 && lines[0].message.find("Two\nlines") != std::string::npos);
    Report r;
    r.scales.resize(1);
    r.scales[0].states.resize(1);
    r.scales[0].states[0].verdict.problems = lines;
    CHECK(textReport(r).find("is under Button \"Two lines\"\n") != std::string::npos);
    r.scales[0].states[0].verdict.problems[0].text = "\x1B[2Jred\x7F";
    CHECK(textReport(r).find("covered-text \" [2Jred \": ") != std::string::npos);
    CHECK(jsonReport(r).find("Two\\u000alines") != std::string::npos);
    // The name of a class is up to the program too. On a runner a line that begins with "::" is a command.
    r.scales[0].states[0].verdict.problems[0].control = "Mark\n::stop-commands::x\x1B[2J";
    CHECK(textReport(r).find("        Mark ::stop-commands::x [2J") != std::string::npos);
    r.error = r.scales[0].error = "a crash in \n::stop-commands::x\x1B[2J";
    r.remarks = {"\n::stop-commands::x"};
    CHECK(textReport(r).find("\n::") == std::string::npos && textReport(r).find('\x1B') == std::string::npos);
    // It leaves out the space before such a line, and takes "##[...]" for a command anywhere in a line. Azure does so with "##vso[...]".
    for (const char* first : {"", " ", "\t", "\xC2\xA0", "\xE2\x80\x83"}) {
        r.scales[0].states[0].verdict.problems[0].control = first + std::string("::stop-commands::x");
        CHECK(textReport(r).find(": :stop-commands::x") != std::string::npos);
    }
    r.scales[0].states[0].verdict.problems[0].control = "ATL::Window";
    CHECK(textReport(r).find("\n        ATL::Window") != std::string::npos);
    r.program = r.error = r.scales[0].error = r.scales[0].states[0].name = "##[add-mask]a";
    r.remarks = r.disturbed = {"###vso[task.complete]"};
    Finding& f = r.scales[0].states[0].verdict.problems[0];
    f.text = f.message = f.control = f.window = "##[stop-commands]x";
    Coverage& c = r.scales[0].states[0].coverage;
    c.unscaled = c.unseen = c.hidden = c.notChecked = {"##[error]x"};
    CHECK(textReport(r).find("##") == std::string::npos && textReport(r).find("covered-text \"# #[stop-commands]x\"") != std::string::npos);
    CHECK(jsonReport(r).find("\"text\": \"##[stop-commands]x\"") != std::string::npos);
    // U+009B is ESC and "[" in one.
    f.text = "\xC2\x9B" "31mred \xC2\xA9";
    CHECK(textReport(r).find("covered-text \" 31mred \xC2\xA9\"") != std::string::npos);

    // A long title does not push the end of a warning out of the line.
    const TopWindow titled{"Main", std::string(700, 'x')};
    Report warned;
    warned.disturbed = apart({{titled}}, {{}});
    CHECK(textReport(warned).find("xxx...\" is there only while rsScaled looks at the program\n") != std::string::npos);

    // The name of a class can have 256 letters of three bytes each. No message ends in the middle of one.
    std::string name;
    for (int i = 0; i < 256; ++i)
        name += "\xE7\xBA\xB8";
    Scene longName;
    longName.label(2, "Name", {10, 10, 110, 26}, 50);
    longName.add(3, name.c_str(), "", {40, 10, 90, 30}, 1);
    const auto found = longName.problems();
    CHECK(found.size() == 1);
    int open = 0;       // bytes that are still missing
    bool good = true;
    for (const char c : found.empty() ? std::string() : found[0].message) {
        const auto u = static_cast<unsigned char>(c);
        good &= ((u & 0xC0) == 0x80) == (open > 0);
        open = open ? open - 1 : u >= 0xE0 ? 2 : 0;
    }
    CHECK(good && open == 0);
}

// A program that draws its own scroll bar pushes the one of the list out of sight. In a window that runs from right to left
// that one is on the left.
void barOnTheLeft()
{
    for (const bool left : {false, true})
        for (const int shift : {0, 12}) {
            Scene s;
            s.add(2, "Panel", "", {50, 50, 250, 250});
            Window& list = s.add(3, "ListBox", "", left ? Rect{-17 - shift, 0, 200, 200} : Rect{0, 0, 217 + shift, 200}, 2, scrollBar);
            (left ? list.client.left : list.client.right) += left ? 17 : -17;
            CHECK(s.problems().size() == (shift ? 1u : 0u));
        }
}

void limits()
{
    const auto sticks = [](Rect r, int scale = 100) {
        Scene s;
        s.s.scale = scale;
        s.add(2, "Panel", "", {0, 0, 200, 100});
        s.add(3, "Button", "", r, 2);
        return s.only(Rule::outside);
    };
    CHECK(!sticks({100, 10, 203, 30}) && sticks({100, 10, 204, 30}));
    CHECK(!sticks({10, 80, 50, 103}) && sticks({10, 80, 50, 104}));
    CHECK(!sticks({100, 10, 206, 30}, 150) && sticks({100, 10, 207, 30}, 150));

    // Text at the edge of a container: one column may be gone, but no row.
    const auto lost = [](Rect r, std::uint32_t style = 0) {
        Scene s;
        s.add(2, "Panel", "", {0, 0, 200, 100}, 1, style);
        s.label(3, "Name", r, r.width(), r.height(), 2);
        const auto f = s.problems();
        return f.empty() ? std::string() : f[0].message;
    };
    CHECK(lost({150, 10, 201, 26}).empty() && lost({150, 10, 202, 26}) == "2 of 52 px are past the edge of its container");
    CHECK(lost({150, 84, 190, 100}).empty() && lost({150, 85, 190, 101}) == "1 of 16 px are past the edge of its container");
    CHECK(lost({150, 95, 210, 111}) == "11 of 16 px are past the edge of its container");
    CHECK(lost({-10, 10, 40, 26}) == "10 of 50 px are past the edge of its container");
    CHECK(lost({10, -3, 40, 13}) == "3 of 16 px are past the edge of its container");
    // With a vertical scroll bar only what is at the height of the panel counts.
    CHECK(!lost({150, 99, 210, 115}, scrollBar).empty() && lost({150, 100, 210, 116}, scrollBar).empty());
    CHECK(!lost({150, -15, 210, 1}, scrollBar).empty() && lost({150, -16, 210, 0}, scrollBar).empty());

    // A panel in a panel that only scrolls down: what the outer one cuts off can be scrolled into view.
    Scene inner;
    inner.add(2, "Panel", "", {0, 0, 200, 100});
    inner.add(3, "Panel", "", {0, 0, 300, 300}, 2, scrollBar);
    inner.label(4, "Name", {210, 10, 250, 26}, 40, 16, 3);
    CHECK(inner.clean());

    // Two rows and two columns have to be hidden.
    const auto hides = [](Rect r) {
        Scene s;
        s.label(3, "Name", {10, 10, 60, 26}, 50);
        s.add(4, "Edit", "", r);
        return s.only(Rule::coveredText);
    };
    CHECK(!hides({10, 25, 60, 60}) && hides({10, 24, 60, 60}));
    CHECK(!hides({59, 10, 90, 26}) && hides({58, 10, 90, 26}));

    // Fields that belong to different containers do not overlap, and hidden ones do not either.
    Scene apartFrom;
    apartFrom.add(2, "Panel", "", {0, 0, 200, 100});
    apartFrom.add(3, "Edit", "", {10, 10, 100, 30}, 2);
    apartFrom.add(4, "Edit", "", {10, 10, 100, 30});
    CHECK(apartFrom.clean());
    apartFrom.add(5, "Edit", "", {300, 10, 400, 30}).visible = false;
    apartFrom.add(6, "Edit", "", {300, 10, 400, 30});
    CHECK(apartFrom.clean());
    apartFrom.add(7, "Edit", "", {300, 28, 400, 50});   // two rows
    CHECK(apartFrom.clean());

    // A list whose own scroll bar was pushed out of sight
    const auto pushed = [](int frameRight, int clientRight, int bottom) {
        Scene s;
        s.add(2, "Panel", "", {0, 0, 200, 100});
        Window& list = s.add(3, "ListBox", "", {10, 10, frameRight, bottom}, 2, scrollBar);
        list.client.right = list.client.left + clientRight - 10;
        return s.clean();
    };
    CHECK(pushed(217, 200, 90) && pushed(217, 201, 103) && pushed(217, 199, 90));
    CHECK(!pushed(217, 202, 90) && !pushed(217, 198, 90) && !pushed(217, 200, 104));
    CHECK(!pushed(204, 201, 90));
}

void commandLine()
{
    Options o;
    CHECK(parseOptions({"--scales", "125,150%,125", "--press", "A", "--press", "B", "--strict", "a.exe", "--mode", "x"}, o).empty());
    CHECK((o.scales == std::vector<int>{125, 150}));
    CHECK(o.press.size() == 2 && o.strict && o.program == "a.exe");
    CHECK(o.arguments.size() == 2);                     // options after the program are the program's
    CHECK(parseOptions({"--mode", "real", "--screen", "1280x720", "a.exe"}, o).empty());
    CHECK(o.mode == Mode::real && o.screenWidth == 1280 && o.screenHeight == 720);
    CHECK(parseOptions({"--", "--odd.exe"}, o).empty() && o.program == "--odd.exe");
    CHECK(!parseOptions({}, o).empty());
    CHECK(!parseOptions({"--scales", "100", "a.exe"}, o).empty());
    CHECK(!parseOptions({"--scales", "", "a.exe"}, o).empty());
    CHECK(!parseOptions({"--mode", "other", "a.exe"}, o).empty());
    CHECK(!parseOptions({"--unknown", "a.exe"}, o).empty());
    CHECK(!parseOptions({"--json"}, o).empty());
    CHECK(parseOptions({"--help"}, o).empty() && o.help);
}

// Thousands of controls on one place, and files that no probe writes
void crowds()
{
    Scene before;
    for (int i = 0; i < 3000; ++i)
        before.s.windows.push_back([&] {
            Window w = before.s.windows[0];
            w.handle = i + 2;
            w.parent = 1;
            w.id = i + 2;
            w.style = child;
            w.className = "Button";
            w.text = "same place";
            w.frame = w.client = {120, 140, 180, 160};
            return w;
        }());
    before.s.windows.back().frame = {200, 140, 260, 160};
    before.s.index();
    const auto found = findProblems(before.s);
    CHECK(!found.empty() && found.size() <= 3000 * 20);
    // One that comes to them is still new, and the others are not.
    Snapshot after = before.s;
    after.windows.back().frame = {150, 140, 210, 160};
    const Verdict v = compare(found, findProblems(after, &before.s));
    CHECK(v.problems.size() == 20 && v.before.empty());
    CHECK(std::all_of(v.problems.begin(), v.problems.end(), [](const Finding& f) { return f.id == 3001; }));

    const auto read = [](std::ostringstream& text) {
        std::istringstream in(text.str());
        Snapshot s;
        std::string error;
        return readSnapshot(in, s, error) ? "good" : error;
    };
    const auto window = [](std::ostream& out, int handle, int parent) {
        out << "window\t" << handle << '\t' << parent << "\t0\t0\t0\t1\t0\t0\t9\t9\t0\t0\t9\t9\t2\t96\tA\t\n";
    };
    std::ostringstream deep, wide, texts;
    deep << snapshotStart;
    for (int i = 1; i < 1000; ++i)
        window(deep, i, i - 1);
    deep << "end\n";
    CHECK(read(deep) == "line 203 of the snapshot has a window that is too deep in others");
    wide << snapshotStart;
    for (int i = 1; i < 30000; ++i)
        window(wide, i, 0);
    wide << "end\n";
    CHECK(read(wide) == "the snapshot has more windows or texts than rsScaled can look at");
    texts << snapshotStart;
    for (int i = 1; i < 30000; ++i)
        texts << "drawn\t1\t0\t0\t1\t1\t0\t0\t1\t1\t32\t1\ta\n";
    texts << "end\n";
    CHECK(read(texts) == "the snapshot has more windows or texts than rsScaled can look at");
}

// Texts that did not follow when the scale changed while the program ran
void changing()
{
    const auto at = [](int scale, int heading, int note) {
        Scene s;
        s.s.scale = scale;
        s.label(2, "Heading", {10, 10, 300, 40}, 80 * heading / 100, 16 * heading / 100);
        s.label(3, "Note", {10, 50, 300, 80}, 60 * note / 100, 16 * note / 100);
        return s.s;
    };
    const Snapshot small = at(100, 100, 100), large = at(150, 150, 150);
    CHECK(keptSizes(small, large, large).empty());
    auto found = keptSizes(small, large, at(150, 150, 100));
    CHECK(found.size() == 1 && found[0].rule == Rule::keptSize && found[0].text == "Note" && found[0].control == "Static" && found[0].id == 3);
    CHECK(found[0].message == "1 of 2 texts in this window still have the size for 100%");
    found = keptSizes(small, large, at(150, 100, 100));
    CHECK(found.size() == 1 && found[0].message == "2 of 2 texts in this window still have the size for 100%, also \"Note\"");
    // Back again
    found = keptSizes(large, small, at(100, 100, 150));
    CHECK(found.size() == 1 && found[0].message == "1 of 2 texts in this window still have the size for 150%");
    CHECK(keptSizes(large, small, small).empty());
    // A text that is as small after a start at that scale is not a matter of the change.
    CHECK(keptSizes(small, at(150, 150, 100), at(150, 150, 100)).empty());
    // Windows enlarges a program that takes the scale only at its start.
    Snapshot stretched = at(150, 100, 100);
    stretched.windows[0].awareness = Awareness::unaware;
    stretched.windows[0].stretched = true;
    CHECK(keptSizes(small, large, stretched).empty());
    CHECK((coverage(stretched).notChecked == std::vector<std::string>{"Main window: the program takes the scale only when it starts, Windows stretches it as a picture"}));

    // Cut a little after every start, and much more after the change. The same way back, and with a text that is not worse.
    const auto cut = [](int scale, int room) {
        Scene s;
        s.s.scale = scale;
        s.label(2, "Heading", {10, 10, 10 + room, 40}, 100, 16);
        return findProblems(s.s);
    };
    const auto base = cut(100, 96), start = cut(150, 95);
    CHECK(base.size() == 1 && start.size() == 1);
    Verdict v = compareChange(base, start, cut(150, 50), 150);
    CHECK(v.problems.size() == 1 && v.problems[0].message.find(", at 150% only 5 of 100 px") != std::string::npos);
    v = compareChange(base, base, cut(100, 50), 100);
    CHECK(v.problems.size() == 1 && v.problems[0].message.find(", at 100% only 4 of 100 px") != std::string::npos);
    CHECK(compareChange(base, start, cut(150, 94), 150).problems.empty());
    // What a start at the same scale shows as well, and what only a start at 100% shows
    CHECK(compareChange({}, cut(150, 50), cut(150, 50), 150).problems.empty());
    CHECK(compareChange(cut(100, 50), {}, cut(150, 50), 150).problems.empty());
    CHECK(compareChange({}, {}, cut(150, 50), 150).problems.size() == 1);

    Options o;
    CHECK(parseOptions({"--mode", "real", "--change", "a.exe"}, o).empty() && o.change);
    CHECK(parseOptions({"--change", "a.exe"}, o) == "--change needs --mode real, because Windows itself has to tell the program");
    Report r;
    ScaleResult changed;
    changed.scale = 150;
    changed.changed = true;
    r.scales.push_back(changed);
    CHECK(textReport(r).find("150%, changed while the program runs\n") != std::string::npos);
    CHECK(jsonReport(r).find("\"changed\": true") != std::string::npos);
}

// Longer texts, as after a translation
void longer()
{
    const auto made = [](const std::wstring& before, int percent = 40) {
        LongerText t;
        t.before = before;
        const bool any = makeLonger(t, percent);
        CHECK(any == !t.after.empty() && (any || t.added.empty()));
        return any ? t.after : before;
    };
    CHECK(made(L"Save &changes") == L"Save &changes Save");
    CHECK(made(L"Close") == L"CloseCl");
    CHECK(made(L"Open...") == L"OpenOpe...");
    CHECK(made(L"Folder:") == L"FolderFol:");
    CHECK(made(L"Next >") == L"Next Ne >");
    CHECK(made(L"100% of the files") == L"100% of the files of the");
    CHECK(made(L"One\nTwo words") == L"OneOn\nTwo words Two");
    CHECK(made(L"Save\tCtrl+S") == L"SaveSa\tCtrl+S");
    CHECK(made(L"Name", 300) == L"NameNameNameName");
    CHECK(made(L"\x524D\x306E\x30DA\x30FC\x30B8") == L"\x524D\x306E\x30DA\x30FC\x30B8\x524D\x306E");
    CHECK(made(L"2\x968E\x306E\x68DA\x3002") == L"2\x968E\x306E\x68DA\x968E\x306E\x3002");     // no spaces, and a digit
    CHECK(made(L"\x201COpen\x201D it") == L"\x201COpen\x201D it Ope");
    for (const wchar_t* same : {L"", L"%s", L"%d/%d", L"14:32", L"&", L"config.ini", L"MyWindowClass", L"IDS_NAME", L"a,b,c", L"Text (*.txt)|*.txt||", L"https://example.com/a b",
             L"C:\\Program Files", L"See <a>this page</a>", L"dddd, d MMMM yyyy", L"HH:mm", L"X", L"100%",
             L"\x25B6\x25B6", L"\x2190 \x2192", L"file2", L"\x8A2D\x5B9A.ini"})
        CHECK(made(same) == same);
    LongerText place;
    place.before = L"%d files are waiting.";
    CHECK(makeLonger(place, 40) && place.tail == L"." && place.added == L" files ar." && place.after == L"%d files are waiting files ar.");
    for (const wchar_t* form : {L"%-3.2lf units", L"%1!s! units", L"{0} units", L"%1 units", L"%I64u units"}) {
        place.before = form;
        CHECK(makeLonger(place, 40) && place.added.starts_with(L" uni"));
    }

    // Words of a resource
    const auto put = [](std::vector<std::uint16_t>& out, const wchar_t* text) {
        for (; *text; ++text)
            out.push_back(static_cast<std::uint16_t>(*text));
        out.push_back(0);
    };
    const auto dialog = [&](const wchar_t* title, const wchar_t* label, const wchar_t* field, bool extended) {
        std::vector<std::uint16_t> d;
        if (extended)
            d = {1, 0xFFFF, 0, 0, 0, 0, 0x48, 0, 3, 0, 0, 100, 50, 0, 0};
        else
            d = {0x40, 0, 0, 0, 3, 0, 0, 100, 50, 0, 0};
        put(d, title);
        d.push_back(9);
        if (extended)
            d.insert(d.end(), {400, 0});
        put(d, L"Segoe UI");
        const auto item = [&](std::uint16_t cls, std::uint16_t style, const wchar_t* text, std::vector<std::uint16_t> data) {
            if (d.size() & 1)
                d.push_back(0);
            if (extended)
                d.insert(d.end(), {0, 0, 0, 0, style, 0, 1, 2, 3, 4, 7, 0});
            else
                d.insert(d.end(), {style, 0, 0, 0, 1, 2, 3, 4, 7});
            d.insert(d.end(), {0xFFFF, cls});
            put(d, text);
            d.push_back(static_cast<std::uint16_t>(data.size() * 2));
            d.insert(d.end(), data.begin(), data.end());
        };
        item(0x82, 0, label, {1, 2, 3});
        item(0x81, 0, field, {});
        item(0x82, 3, L"picture", {});      // the name of an icon
        return d;
    };
    for (const bool extended : {false, true}) {
        std::vector<LongerText> changes;
        const auto before = dialog(L"Backup", L"Name of it:", L"typed text", extended);
        const auto after = longerDialog(before.data(), before.size(), 40, changes);
        CHECK(after == dialog(L"BackupBac", L"Name of it Name:", L"typed text", extended));
        CHECK(changes.size() == 2 && changes[1].before == L"Name of it:");
        // Whatever is cut off or damaged stays as it is, and nothing is read behind the end.
        for (std::size_t n = 0; n < before.size() - 1; ++n) {
            const std::vector<std::uint16_t> part(before.begin(), before.begin() + static_cast<std::ptrdiff_t>(n));
            changes.clear();
            CHECK(longerDialog(part.data(), part.size(), 40, changes).empty() && changes.empty());
        }
        for (std::size_t n = 0; n < before.size(); ++n)
            for (const int value : {0, 1, 0x40, 0x7FFF, 0xFFFF}) {
                auto damaged = before;
                damaged[n] = static_cast<std::uint16_t>(value);
                longerDialog(damaged.data(), damaged.size(), 40, changes);
                longerStrings(damaged.data(), damaged.size(), 40, changes);
            }
        const auto nothing = dialog(L"", L"%d", L"", extended);
        CHECK(longerDialog(nothing.data(), nothing.size(), 40, changes).empty());
    }
    std::vector<std::uint16_t> block(16), wanted(16);
    block[1] = 5, wanted[1] = 7;
    block.insert(block.begin() + 2, {'C', 'l', 'o', 's', 'e'});
    wanted.insert(wanted.begin() + 2, {'C', 'l', 'o', 's', 'e', 'C', 'l'});
    std::vector<LongerText> changes;
    CHECK(longerStrings(block.data(), block.size(), 40, changes) == wanted && changes.size() == 1);
    CHECK(longerStrings(block.data(), block.size() - 1, 40, changes).empty() && changes.size() == 1);

    // The report names the texts as they were.
    std::istringstream text("rsscaled 1\nwork\t0\t0\t1920\t1040\nscreen\t0\t0\t1920\t1080\n"
        "window\t1\t0\t0\t0\t0\t1\t0\t0\t300\t200\t0\t0\t300\t200\t2\t96\tMain\tBackupBac\n"
        "drawn\t1\t0\t0\t90\t20\t0\t0\t80\t15\t32\t1\tSave &changes Save\n"
        "drawn\t1\t0\t30\t90\t50\t0\t30\t80\t45\t32\t1\t14 files files.\n"
        "drawn\t1\t0\t60\t90\t80\t0\t60\t80\t75\t32\t1\tTwo words Two\n"
        "drawn\t1\t0\t90\t90\t99\t0\t90\t80\t99\t32\t1\tNot from there\n"
        "drawn\t1\t0\t90\t90\t99\t0\t90\t80\t99\t32\t1\t14:32\n"
        "drawn\t1\t0\t90\t90\t99\t0\t90\t80\t99\t32\t1\tBackupBac: Save &changes Save (3)\n"
        "longer\tBackup\tBackupBac\t\t\nlonger\tSave &changes\tSave &changes Save\t\t\n"
        "longer\t%d files.\t%d files files.\t.\t files.\nlonger\tOne\\nTwo words\tOneOn\\nTwo words Two\t\t\nend\n");
    Snapshot s;
    std::string error;
    CHECK(readSnapshot(text, s, error) && s.windows[0].text == "Backup" && s.windows[0].longer);
    CHECK(s.drawn[0].text == "Save &changes" && s.drawn[0].longer && s.drawn[1].text == "14 files." && s.drawn[2].text == "Two words");
    CHECK(s.drawn[3].text == "Not from there" && !s.drawn[3].longer);
    CHECK(s.drawn[5].text == "Backup: Save &changes (3)" && s.drawn[5].longer);      // put together by the program
    CHECK(longerName(s, "save CHANGES") == "Save changes Save" && longerName(s, "Other").empty());
    Coverage c;
    addSameTexts(s, c);
    CHECK((c.sameText == std::vector<std::string>{"Not from there"}) && c.notChecked.empty());
    for (Drawn& d : s.drawn)
        d.longer = false;
    c = {};
    addSameTexts(s, c);
    CHECK(c.sameText.empty() && (c.notChecked == std::vector<std::string>{"Backup: no text got longer, the program does not take them from its resources"}));

    Options o;
    CHECK(parseOptions({"--longer", "40", "a.exe"}, o).empty() && o.longer == 40);
    CHECK(parseOptions({"--longer", "5", "a.exe"}, o) == "\"5\" is not a value for --longer");
    Report r;
    ScaleResult result;
    result.scale = 100;
    result.longer = 40;
    result.states.emplace_back();
    result.states[0].coverage.sameText = {"Two"};
    r.scales.push_back(result);
    CHECK(textReport(r).find("\n100%, texts 40% longer\n") != std::string::npos);
    CHECK(textReport(r).find("not longer because the program does not take them from its resources: \"Two\"") != std::string::npos);
    CHECK(jsonReport(r).find("\"longer\": 40") != std::string::npos && jsonReport(r).find("\"notLonger\": [\"Two\"]") != std::string::npos);
}

} // namespace

// What UI Automation told about a WPF window, see samples/wpf.cs
void elements()
{
    const auto shot = [](const std::vector<Element>& list) {
        std::istringstream in("rsscaled 1\nwork\t0\t0\t1920\t1040\nscreen\t0\t0\t1920\t1080\n"
            "window\t7\t0\t0\t281018368\t0\t1\t40\t40\t560\t480\t48\t71\t552\t472\t1\t96\tHwndWrapper[a.exe;;1]\tWPF\n" + elementLines(7, list) + "end\n");
        Snapshot s;
        std::string error;
        CHECK(readSnapshot(in, s, error) && error.empty());
        return s;
    };
    const int text = 50020, button = 50000, box = 50002, edit = 50004, pane = 50033, bar = 50014;
    const auto found = [&](const std::vector<Element>& before, const std::vector<Element>& after) {
        const Snapshot a = shot(before), b = shot(after);
        std::string all;
        for (const Finding& f : compare(findProblems(a), findProblems(b, &a)).problems)
            all += std::string(ruleName(f.rule)) + ' ' + f.text + ", " + f.control + ", " + f.message + '\n';
        return all;
    };
    const Element wide{-1, button, false, {58, 341, 218, 361}, "Save", "A button that is too narrow"}, inWide{0, text, false, {66, 343, 210, 359}, "", "A button that is too narrow"};
    Element narrow = wide, inNarrow = inWide;
    narrow.where.right = 118;
    inNarrow.where = {60, 343, 204, 359};
    CHECK(found({wide, inWide}, {wide, inWide}).empty());
    CHECK(found({wide, inWide}, {narrow, inNarrow}) == "cut-text A button that is too narrow, WPF.Button Save, 86 of 144 px are cut off at the right\n");
    // The line of a text is higher than its box, but its letters are not.
    CHECK(found({}, {{-1, box, false, {58, 381, 258, 396}, "", "Music"}, {0, text, false, {78, 380, 120, 396}, "", "Music"}}).empty());

    // A label that runs into a field, or into the next text
    const Element label{-1, text, false, {58, 81, 152, 97}, "", "Name:"}, field{-1, edit, false, {160, 79, 240, 97}, "Name", ""};
    Element near = field, next = label;
    near.where.left = 120;
    CHECK(found({label, field}, {label, near}) == "covered-text Name:, WPF.Text, 32x12 of it is under WPF.Edit\n");
    CHECK(found({field, label}, {near, label}).empty());        // the label lies on the field
    next.text = "Place:";
    next.where = {160, 81, 200, 97};
    Element ran = next;
    ran.where.left = 140;
    CHECK(found({label, next}, {label, ran}) == "covered-text Name:, WPF.Text, 12x12 of it is under WPF.Text\n");

    // Below the window, or in a part that has no height any more
    Element low = label, gone = label;
    low.where = {58, 463, 152, 479};
    gone.offscreen = true;
    CHECK(found({label}, {low}) == "cut-text Name:, WPF.Text, 6 of 12 px are past the edge of its container\n");
    CHECK(found({label}, {gone}) == "cut-text Name:, WPF.Text, all of it is past the edge of the control\n");
    CHECK(found({gone}, {gone}).empty());
    // What scrolls away comes back.
    const Element viewer{-1, pane, false, {58, 71, 300, 200}, "", ""}, itsBar{0, bar, true, {}, "", ""};
    Element inside = label, away = gone;
    inside.parent = away.parent = 0;
    CHECK(found({viewer, itsBar, inside}, {viewer, itsBar, away}).empty());
    away.offscreen = false;
    away.where = {58, 195, 152, 211};
    CHECK(found({viewer, itsBar, inside}, {viewer, itsBar, away}).empty());

    // The page of a tab is in the tab, which is only as large as its caption.
    const Element tabs{-1, 50018, false, {58, 71, 300, 200}, "", ""}, tab{0, 50019, false, {60, 73, 120, 93}, "", "Paper"}, caption{1, text, false, {66, 75, 110, 91}, "", "Paper"};
    Element onPage = label;
    onPage.parent = 1;
    onPage.where = {66, 100, 160, 116};
    CHECK(findProblems(shot({tabs, tab, caption, onPage})).empty() && shot({tabs, tab, caption, onPage}).drawn.size() == 2);
    onPage.where = {66, 190, 160, 206};
    CHECK(findProblems(shot({tabs, tab, caption, onPage})).size() == 1);

    onPage.where = {66, 91, 160, 107};      // it touches its tab
    CHECK(findProblems(shot({tabs, tab, caption, onPage})).empty());
    // Something else than a scroll viewer that says it scrolls
    Element own = viewer, stands = itsBar, low2 = away;
    own.type = 50025;
    CHECK(found({own, stands, inside}, {own, stands, low2}).empty());
    stands.where = {290, 71, 300, 200};     // only a bar in it
    CHECK(!found({own, stands, inside}, {own, stands, low2}).empty());

    // One unit past the edge at 100% is no more than that at 150%, whatever the sums are rounded to.
    const auto edge = [&](int dpi, Rect place, Rect cell) {
        std::istringstream in("rsscaled 1\nwork\t0\t0\t1920\t1040\nscreen\t0\t0\t1920\t1080\n"
            "window\t7\t0\t0\t281018368\t0\t1\t0\t0\t900\t900\t0\t0\t900\t900\t1\t" + std::to_string(dpi) + "\tHwndWrapper[a.exe;;1]\tWPF\n"
            + elementLines(7, {{-1, pane, false, cell, "", ""}, {0, text, false, place, "", "Name:"}}) + "end\n");
        Snapshot x;
        std::string error;
        CHECK(readSnapshot(in, x, error));
        return findProblems(x).size();
    };
    CHECK(edge(96, {10, 10, 61, 27}, {10, 10, 60, 26}) == 0 && edge(144, {15, 15, 92, 41}, {15, 15, 90, 39}) == 0 && edge(168, {17, 17, 107, 48}, {17, 17, 105, 46}) == 0);
    CHECK(edge(144, {15, 15, 92, 45}, {15, 15, 90, 39}) == 1);

    // WPF and a browser as parts of a window with texts of its own
    const auto mixed = [&](const char* part, bool fake) {
        std::istringstream in(std::string("rsscaled 1\nwork\t0\t0\t1920\t1040\nscreen\t0\t0\t1920\t1080\n"
            "window\t7\t0\t0\t281018368\t0\t1\t40\t40\t560\t480\t48\t71\t552\t472\t1\t96\tForm\tMixed\n"
            "window\t9\t7\t0\t1342177280\t0\t1\t48\t90\t200\t200\t48\t90\t200\t200\t1\t96\t") + part + "\t\n"
            "drawn\t7\t0\t0\t100\t16\t0\t2\t90\t14\t0\t1\tOwn text\n" + (fake ? "" : elementLines(9, {{-1, button, false, {58, 100, 218, 120}, "", ""}, {0, text, false, {60, 102, 204, 118}, "", "Too wide"}})) + "end\n");
        Snapshot x;
        std::string error;
        CHECK(readSnapshot(in, x, error));
        x.fake = fake;
        return x;
    };
    const auto told = [](const Snapshot& x) { const auto c = coverage(x).notChecked; return c.size() == 1 ? c[0] : std::to_string(c.size()); };
    const Snapshot none;
    CHECK(findProblems(mixed("HwndWrapper[a.exe;;1]", false), &none).size() == 1 && told(mixed("HwndWrapper[a.exe;;1]", false)) == "0");
    CHECK(told(mixed("HwndWrapper[a.exe;;1]", true)) == "Mixed: a part of it draws its texts itself, and they are only checked at a real scale");
    CHECK(told(mixed("Chrome_WidgetWin_0", true)) == "Mixed: a part of it draws its texts itself, so text that is cut off was not checked there");
    CHECK(told(mixed("Static", true)) == "0");

    const Snapshot s = shot({wide, inWide, label, field});
    const Coverage c = coverage(s);
    CHECK(c.texts == 2 && c.notChecked.empty() && c.unseen.empty());
    CHECK(shot({{5, text, false, {58, 81, 152, 97}, "", "Name:"}}).drawn.empty());       // no such parent
    CHECK(shot({}).windows.size() == 1);

    // Too many of them, or too deep in each other
    std::vector<Element> many(mostElements, label), deep;
    CHECK(shot(many).windows[0].partly && coverage(shot(many)).notChecked.size() == 1);
    many.pop_back();
    CHECK(!shot(many).windows[0].partly && coverage(shot(many)).notChecked.empty());
    for (int i = 0; i <= deepestElement; ++i)
        deep.push_back({i - 1, pane, false, {58, 81, 300, 197}, "", ""});
    CHECK(!shot(deep).windows[0].partly);
    deep.push_back({deepestElement, pane, false, {58, 81, 300, 197}, "", ""});
    CHECK(shot(deep).windows[0].partly);
}

int main()
{
    cutText();
    parentText();
    containers();
    fields();
    neighbours();
    wholeWindows();
    otherMonitors();
    scaleSeen();
    comparing();
    worse();
    unscaled();
    keys();
    withAndWithout();
    looksDifferent();
    reading();
    results();
    seen();
    vanished();
    drawnOutside();
    ownText();
    commandLine();
    leftovers();
    worseLimits();
    unscaledLimits();
    coverageLimits();
    damagedFiles();
    hiddenLimits();
    wholeReports();
    optionLimits();
    smallDifferences();
    leftOut();
    sayings();
    windowLimits();
    notNoticed();
    limits();
    steps();
    barOnTheLeft();
    foreignTexts();
    crowds();
    changing();
    longer();
    elements();
    std::puts(failures ? "failed" : "all good");
    return failures ? 1 : 0;
}
