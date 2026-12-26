// Tests for everything that does not need Windows. No framework: a failed check prints its line.
#include "apart.h"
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
    CHECK(button.only(Rule::cutText));  // reported once, by its text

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
    stretched.s.fake = false;
    CHECK(stretched.clean());

    // The taskbar of 48 px would be 72 px high at 150%.
    Scene taskbar;
    taskbar.s.scale = 150;
    taskbar.s.windows[0].frame = {0, 0, 1500, 1030};
    CHECK(taskbar.clean());
    taskbar.s.fake = true;
    CHECK(taskbar.only(Rule::tooBig));

    Scene other;
    other.s.windows[0].className = "Avalonia-0f1e";
    other.s.windows[0].frame = {0, 0, 1500, 1110};
    CHECK(other.only(Rule::tooBig));
    other.s.fake = true;
    CHECK(other.clean() && coverage(other.s).notChecked.size() == 1);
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
    CHECK(found(before, Group(26, 18, scrollBar)).size() == 1);     // it got the bar because it no longer fits the screen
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

} // namespace

int main()
{
    cutText();
    parentText();
    containers();
    fields();
    neighbours();
    wholeWindows();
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
    std::puts(failures ? "failed" : "all good");
    return failures ? 1 : 0;
}
