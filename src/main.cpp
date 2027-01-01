#include "display.h"
#include "handle.h"
#include "inside.h"
#include "options.h"
#include "picture.h"
#include "press.h"
#include "program.h"
#include "report.h"
#include "utf8.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

namespace {

struct Shot {
    std::string name;
    Snapshot snapshot;
    std::map<std::uint64_t, Picture> pictures;  // by the handle of the top-level window
    TopWindows windows;                         // after the pictures, when a message about an error has had its time
};

constexpr char pngStart[] = "\x89PNG\r\n\x1A\n";

// Only a file from an earlier run may be replaced. It begins like the new one. A link could lead to any file, so it stays too.
bool mayReplace(const std::filesystem::path& file, const std::string& start)
{
    std::error_code none;
    if (std::filesystem::is_symlink(std::filesystem::symlink_status(file, none)))
        return false;
    if (!std::filesystem::exists(file, none) && !none)
        return true;
    std::ifstream in(file, std::ios::binary);
    std::string found(start.size(), '\0');
    in.read(found.data(), static_cast<std::streamsize>(found.size()));
    return in.is_open() && (!in.gcount() || (in && found == start));
}

bool save(const std::filesystem::path& file, const std::string& text)
{
    std::ofstream out(file, std::ios::binary);
    out << text;
    return static_cast<bool>(out.flush());
}

bool savePicture(const Picture& p, const std::filesystem::path& file) { return mayReplace(file, pngStart) && savePng(p, file.wstring()); }

// The code page belongs to the console, so it is only changed while something is written.
void print(FILE* to, const std::string& text)
{
    const UINT before = GetConsoleOutputCP();
    if (before)
        SetConsoleOutputCP(CP_UTF8);
    std::fputs(text.c_str(), to);
    std::fflush(to);
    if (before)
        SetConsoleOutputCP(before);
}

// Of the main display, as programs see it that start now
int displayScale() { return static_cast<int>(GetDpiForSystem()) * 100 / 96; }

// A program that takes the scale only when it starts is enlarged by Windows after a change. What the probe tells about the
// inside of such a window is in other pixels.
void markStretched(Snapshot& s)
{
    for (Window& w : s.windows)
        if (w.awareness == Awareness::system && w.dpi != 96 * s.scale / 100) {
            w.stretched = true;
            w.awareness = Awareness::unaware;
        }
}

// The scale at which a program without the probe sees the same as one with it. A fake run changes nothing for the former.
int scaleToCompare(const Options& o) { return o.mode == Mode::real ? o.scales.back() : 100; }

// What the program looks like now. The file for --keep gets the name.
std::string look(const Options& o, Program& program, int scale, bool changed, const std::string& kept, Shot& shot, std::set<std::string>& remarks, bool& gone)
{
    gone = true;
    if (std::string e = program.capture(shot.snapshot); !e.empty())
        return e;
    gone = false;
    shot.snapshot.scale = scale;
    shot.snapshot.fake = o.mode == Mode::fake;
    shot.snapshot.display = displayScale();
    // A fake scale does not reach these programs, so there is nothing to compare.
    std::string lines;
    if (o.mode == Mode::real) {
        std::vector<std::uint64_t> tops;
        for (const Window& w : shot.snapshot.windows)
            if (tellsSizeOfTexts(w) && shot.snapshot.shown(w))
                tops.push_back(w.handle);
        for (const std::uint64_t top : tops) {
            std::vector<Element> elements;
            if (const std::string problem = elementsIn(reinterpret_cast<HWND>(static_cast<ULONG_PTR>(top)), elements); !problem.empty())
                remarks.insert("a window draws its texts itself, and " + problem);
            addElements(shot.snapshot, top, elements);
            lines += elementLines(top, elements);
        }
    }
    if (!o.keep.empty()) {
        const auto file = std::filesystem::path(fromUtf8(o.keep)) / (kept + ".tsv");
        std::string text = program.lastFile();
        if (const std::size_t end = text.rfind("end\n"); end != std::string::npos)
            text.insert(end, lines);
        if (!mayReplace(file, snapshotStart) || !save(file, text))
            remarks.insert("could not write to " + o.keep);
    }
    if (changed)
        markStretched(shot.snapshot);
    if (std::string e = wrongScale(shot.snapshot); !e.empty())
        return e;
    if (!o.pictures.empty()) {
        Camera camera;
        for (const HWND w : program.windows())
            shot.pictures[numberOf(w)] = camera.take(w);
    }
    shot.windows = program.topWindows();
    return {};
}

// Starts the program once and looks at it after the start and after every pressed element. With a display it starts at 100%,
// and the display changes to the scale before the first look. One more look follows when the display is back at 100%.
// "gone" tells that the program ended or opened no window.
std::string measure(const Options& o, int scale, std::vector<Shot>& shots, std::set<std::string>& remarks, bool& gone, Display* display = nullptr, int longer = 0)
{
    Program program;
    if (std::string e = program.start(o.program, o.arguments, o.mode == Mode::fake ? 96 * scale / 100 : 0, longer); !e.empty()) {
        gone = program.over();      // some end before the probe has said that it is there
        return e;
    }
    const std::string kept = std::to_string(scale) + (display ? "-changed-" : longer ? "-longer-" : "-");
    if (display) {
        gone = true;
        if (std::string e = program.waitForWindows(o.timeout, o.settle); !e.empty())
            return e;
        gone = false;
        if (std::string e = display->setScale(scale); !e.empty())
            return e;
    }
    std::string name = "start";
    for (std::size_t step = 0;; ++step) {
        gone = true;
        if (std::string e = program.waitForWindows(o.timeout, o.settle); !e.empty())
            return e;
        Shot shot{name, {}, {}, {}};
        if (std::string e = look(o, program, scale, display, kept + std::to_string(step), shot, remarks, gone); !e.empty())
            return e;
        if (!display && !longer && scale == scaleToCompare(o))
            program.photographAll(shot.windows, shot.snapshot.fake);
        shots.push_back(std::move(shot));
        if (step == o.press.size())
            break;
        const std::string other = longer ? longerName(shots.back().snapshot, o.press[step]) : std::string();
        if (other.empty() || !press(program.id(), other).empty())
            if (std::string problem = press(program.id(), o.press[step]); !problem.empty())
                return problem;
        name = step ? name + " > " + o.press[step] : o.press[step];
        Sleep(300);
    }
    if (display) {
        if (std::string e = display->setScale(100); !e.empty())
            return e;
        gone = true;
        if (std::string e = program.waitForWindows(o.timeout, o.settle); !e.empty())
            return e;
        Shot shot{"back at 100%", {}, {}, {}};
        if (std::string e = look(o, program, 100, true, kept + "back", shot, remarks, gone); !e.empty())
            return e;
        shots.push_back(std::move(shot));
    }
    if (program.windowsOfOthers())
        remarks.insert("the program started another program with windows of its own, which were not checked");
    return {};
}

// The same start and the same steps without the probe. It never sees a fake scale.
std::string lookAlone(const Options& o, std::vector<TopWindows>& steps)
{
    Program program;
    if (std::string e = program.startAlone(o.program, o.arguments); !e.empty())
        return e;
    for (std::size_t step = 0;; ++step) {
        if (std::string e = program.waitForWindows(o.timeout, o.settle); !e.empty())
            return e;
        program.redraw();
        Sleep(700);
        steps.push_back(program.topWindows());
        program.photographAll(steps.back(), o.mode == Mode::fake);
        if (step == o.press.size())
            return {};
        if (std::string e = press(program.id(), o.press[step]); !e.empty())
            return e;
        Sleep(300);
    }
}

// The place that looks different, with the probe on the left and without it on the right.
Picture bothWays(const Look& r)
{
    constexpr int around = 40;
    const Rect cut{r.where.left - around, r.where.top - around, r.where.right + around, r.where.bottom + around};
    return sideBySide(crop(r.with->picture, cut), L"with rsScaled", crop(r.without->picture, cut), L"without");
}

// Names the smallest control that has all of the difference in it.
std::string describe(const Look& r, const Snapshot& s)
{
    const std::string window = " in the window \"" + shortened(r.first->title) + '"';
    const Rect where = r.where.moved(r.first->frame.left, r.first->frame.top);
    const Window* control = nullptr;
    for (const Window& w : s.windows) {
        const Rect common = intersect(where, w.frame);
        if (w.parent && s.shown(w) && s.topOf(w).handle == r.first->handle && common.width() == where.width() && common.height() == where.height()
            && (!control || 1LL * w.frame.width() * w.frame.height() <= 1LL * control->frame.width() * control->frame.height()))
            control = &w;
    }
    if (control)
        return "the control " + (control->text.empty() ? shortened(control->className) : '"' + shortened(control->text) + '"') + window;
    return "a part of " + std::to_string(where.width()) + 'x' + std::to_string(where.height()) + " pixels" + window;
}

// The probe can break a program, and then the report is about something nobody else sees. So the program is started once
// more without it. If the two open different windows, or draw them differently, both starts are repeated twice, because
// some programs greet only the first time, others are not always equally fast, and some have pictures that move.
// Two more pairs may follow when a window was not in front every time.
// Pictures need the same scale in both. A fake run has that at 100% only on a display at 100%. Elsewhere the program gets
// another start with the probe and without a fake scale.
void compareAlone(const Options& o, const std::vector<Shot>& shots, Report& report, std::set<std::string>& remarks)
{
    constexpr int enough = 3, most = 5;
    using Starts = std::vector<std::vector<TopWindows>>;    // for each step
    Starts with(shots.size()), drawn(shots.size()), without(shots.size());
    const auto add = [](const auto& steps, Starts& to, auto windowsOf) {
        to.resize(std::min(to.size(), steps.size()));
        for (std::size_t i = 0; i < to.size(); ++i)
            to[i].push_back(windowsOf(steps[i]));
    };
    const auto ofShot = [](const Shot& s) { return s.windows; };
    const auto itself = [](const TopWindows& w) { return w; };
    Options quiet = o;
    quiet.pictures.clear();
    quiet.keep.clear();
    Options real = quiet;       // the scale of the display as it is
    const int own = displayScale();
    const bool elsewhere = o.mode == Mode::fake && own != 100;
    if (elsewhere) {
        real.mode = Mode::real;
        real.scales = {own};
    }
    std::vector<Shot> first;    // of the starts whose pictures are compared
    int good = 0, failed = 0;
    for (int pair = 1; pair <= most; ++pair) {
        std::vector<Shot> again, atOwn;
        std::vector<TopWindows> alone;
        std::set<std::string> ignored;
        bool gone = false;
        quiet.settle = real.settle = o.settle * std::min(pair, enough);   // more time for programs that are still starting
        std::string problem, problemAtOwn;
        if (pair > 1)
            problem = measure(quiet, scaleToCompare(o), again, ignored, gone);
        if (elsewhere)
            problemAtOwn = measure(real, own, atOwn, ignored, gone);
        const std::string e = lookAlone(real, alone);
        // A later start that fails must not take away what the others have shown.
        if (pair > 1 && (again.size() < with.size() || (elsewhere && atOwn.size() < drawn.size()) || alone.size() < without.size())) {
            remarks.insert("a repeated start for the comparison without rsScaled failed: "
                + (again.size() < with.size() ? problem : alone.size() < without.size() ? e : problemAtOwn));
            if (++failed == 2)      // each can take as long as the program is waited for
                break;
            continue;
        }
        if (pair == 1 && elsewhere && atOwn.size() < shots.size())
            remarks.insert("whether the windows look the same without rsScaled was not compared, because at the scale of the display " + problemAtOwn);
        if (pair == 1 && alone.size() < shots.size())
            remarks.insert("without rsScaled, " + e);
        add(pair > 1 ? again : shots, with, ofShot);
        if (elsewhere) {
            add(atOwn, drawn, ofShot);
            if (pair == 1)
                first = std::move(atOwn);
        }
        add(alone, without, itself);
        ++good;
        bool same = true, unsure = false;
        for (std::size_t i = 0; i < with.size() && i < without.size(); ++i)
            same &= apart(with[i], without[i]).empty();
        const Starts& pictures = elsewhere ? drawn : with;
        for (std::size_t i = 0; i < pictures.size() && i < without.size(); ++i)
            for (const Look& look : looks(pictures[i], without[i])) {
                same &= look.starts && look.where.empty();
                unsure |= !look.where.empty() && look.starts < enough;
            }
        if (same || (good >= enough && !unsure))
            break;
    }
    std::set<std::string> found;
    for (std::size_t i = 0; i < with.size() && i < without.size(); ++i)
        for (const std::string& difference : apart(with[i], without[i]))
            if (found.insert(difference).second)
                report.disturbed.push_back(difference);
    const Starts& pictures = elsewhere ? drawn : with;
    int number = 0;
    for (std::size_t i = 0; i < pictures.size() && i < without.size(); ++i)
        for (const Look& look : looks(pictures[i], without[i])) {
            if (look.where.empty() || look.starts < enough)
                continue;
            std::string difference = describe(look, (elsewhere ? first : shots)[i].snapshot) + " looks different while rsScaled looks at the program";
            if (!found.insert(difference).second)
                continue;
            if (!o.pictures.empty()) {
                const std::string name = "disturbed-" + std::to_string(++number) + ".png";
                if (savePicture(bothWays(look), std::filesystem::path(fromUtf8(o.pictures)) / name))
                    difference += ", see " + name;
                else
                    remarks.insert("could not write to " + o.pictures);
            }
            report.disturbed.push_back(difference);
        }
}

// Says whether a program that ended or opened no window does the same on its own, after as many pressed elements.
std::string sameAlone(const Options& o, std::size_t pressed)
{
    Options start = o;
    start.press.resize(std::min(pressed, o.press.size()));
    std::vector<TopWindows> alone;
    const std::string e = lookAlone(start, alone);
    return e.empty() ? pressed ? ". Without rsScaled it still has a window" : ". Without rsScaled it opens a window" : ". Without rsScaled, " + e;
}

// The control and what is around it, cut out of the picture of its window.
Picture closeUp(const Shot& shot, const Window& control, const Rect& mark)
{
    const Window& top = shot.snapshot.topOf(control);
    const auto it = shot.pictures.find(top.handle);
    if (it == shot.pictures.end() || it->second.empty())
        return {};
    Picture whole = it->second;
    if (!control.parent || top.awareness == Awareness::unaware)
        return whole;
    const int x = -top.frame.left, y = -top.frame.top, around = 40 * shot.snapshot.scale / 100;
    outline(whole, mark.moved(x, y), 0xD01010);
    const Rect& f = control.frame;
    return crop(whole, Rect{std::min(f.left, mark.left) - around, std::min(f.top, mark.top) - around,
                           std::max(f.right, mark.right) + around, std::max(f.bottom, mark.bottom) + around}.moved(x, y));
}

const Window* findPlace(const Snapshot& s, const std::string& place)
{
    for (const auto& [handle, key] : stableKeys(s))
        if (key == place)
            return s.find(handle);
    return nullptr;
}

constexpr int mostFiles = 500;     // pictures for one scale

struct Captions {
    std::string file;       // the names of the pictures begin like this
    std::wstring left, right;
};

// One picture per problem that counts, with the same control at 100% next to it, or at a start with the same scale.
void savePictures(const Options& o, const Shot& base, const Shot& scaled, const Captions& captions, std::vector<Finding>& list, int& number, std::set<std::string>& remarks)
{
    for (Finding& f : list) {
        if (number == mostFiles) {
            remarks.insert("only the first " + std::to_string(mostFiles) + " problems at each scale have a picture");
            return;
        }
        const Window* now = findPlace(scaled.snapshot, f.place);
        const Window* before = findPlace(base.snapshot, f.place);
        if (!now)
            continue;
        const Picture right = closeUp(scaled, *now, f.where);
        const Picture left = before && now->parent ? closeUp(base, *before, before->frame) : Picture{};
        const std::string name = captions.file + std::to_string(++number) + "-" + ruleName(f.rule) + ".png";
        if (right.empty())
            continue;
        if (savePicture(sideBySide(left, captions.left, right, captions.right), std::filesystem::path(fromUtf8(o.pictures)) / name))
            f.picture = name;
        else
            remarks.insert("could not write to " + o.pictures);
    }
}

ScaleResult judge(const Options& o, const std::vector<Shot>& base, std::vector<Shot>& scaled, int scale, std::set<std::string>& remarks, int longer = 0)
{
    ScaleResult result;
    result.scale = scale;
    result.longer = longer;
    int number = 0;
    Known known;
    const Captions captions = longer ? Captions{"longer-", L"100%", L"texts " + std::to_wstring(longer) + L"% longer"}
                                     : Captions{std::to_string(scale) + "-", L"100%", std::to_wstring(scale) + L"%"};
    for (std::size_t i = 0; i < scaled.size() && i < base.size(); ++i) {
        Snapshot& s = scaled[i].snapshot;
        const auto unscaled = s.fake && !longer ? dropUnscaled(base[i].snapshot, s) : std::vector<std::string>();
        State state;
        state.name = scaled[i].name;
        for (const Window& w : s.windows)
            state.windows += !w.parent && s.shown(w);
        const auto found = findProblems(s, &base[i].snapshot);
        state.verdict = compare(findProblems(base[i].snapshot), found);
        state.coverage = coverage(s, found);
        state.coverage.unscaled = unscaled;
        if (longer) {
            addSameTexts(s, state.coverage);
            state.verdict.before.clear();       // the other scales tell it
        }
        known.drop(state.verdict);
        if (!o.pictures.empty())
            for (auto* list : {&state.verdict.problems, o.strict ? &state.verdict.before : nullptr})
                if (list)
                    savePictures(o, base[i], scaled[i], captions, *list, number, remarks);
        result.states.push_back(std::move(state));
    }
    return result;
}

// The looks at a program that was running when the scale changed. What a start at the same scale shows too is in the report
// already, so only the rest counts.
ScaleResult judgeChange(const Options& o, const std::vector<Shot>& base, const std::vector<Shot>& fresh, const std::vector<Shot>& changed, int scale, std::set<std::string>& remarks)
{
    ScaleResult result;
    result.scale = scale;
    result.changed = true;
    int number = 0;
    Known known;
    const std::wstring percent = std::to_wstring(scale) + L"%";
    const std::string file = std::to_string(scale) + "-changed-";
    for (std::size_t i = 0; i < changed.size(); ++i) {
        const Shot& now = changed[i];
        const bool back = now.snapshot.scale == 100;
        const std::size_t step = back ? i - 1 : i;      // the display goes back after the last step
        if (step >= base.size() || step >= fresh.size())
            break;
        const Snapshot& before = back ? fresh[step].snapshot : base[step].snapshot;
        const Snapshot& after = back ? base[step].snapshot : fresh[step].snapshot;
        State state;
        state.name = now.name;
        for (const Window& w : now.snapshot.windows)
            state.windows += !w.parent && now.snapshot.shown(w);
        auto found = findProblems(now.snapshot, &base[step].snapshot);
        for (Finding& f : keptSizes(before, after, now.snapshot))
            found.push_back(std::move(f));
        state.coverage = coverage(now.snapshot, found);
        const auto atFirst = findProblems(base[step].snapshot);
        state.verdict = compareChange(atFirst, back ? atFirst : findProblems(after, &base[step].snapshot), found, now.snapshot.scale);
        known.drop(state.verdict);
        if (!o.pictures.empty())
            savePictures(o, back ? base[step] : fresh[step], now, back ? Captions{file, L"100%", L"back at 100%"} : Captions{file, L"started at " + percent, L"changed to " + percent},
                state.verdict.problems, number, remarks);
        result.states.push_back(std::move(state));
    }
    return result;
}

Report check(const Options& o)
{
    Report report;
    report.version = RSSCALED_VERSION;
    report.program = o.program;
    report.mode = o.mode == Mode::real ? "real" : "fake";
    report.strict = o.strict;

    std::error_code ignored;
    for (const std::string& folder : {o.pictures, o.keep})
        if (!folder.empty())
            std::filesystem::create_directories(fromUtf8(folder), ignored);

    Display display;
    std::set<std::string> remarks;
    std::vector<Shot> base;
    if (o.mode == Mode::real || Display::allowed() || o.screenGiven)
        report.error = display.setSize(o.screenWidth, o.screenHeight);
    if (report.error.empty() && o.mode == Mode::real)
        report.error = display.setScale(100);
    bool gone = false;
    if (report.error.empty())
        if (report.error = measure(o, 100, base, remarks, gone); !report.error.empty())
            report.error = "at 100%, " + report.error + (gone ? sameAlone(o, base.size()) : "");
    if (!base.empty()) {
        report.screen = base.front().snapshot.screen;
        if (o.longer && !gone && report.error.empty()) {
            std::vector<Shot> shots;
            bool goneHere = false;
            const std::string error = measure(o, 100, shots, remarks, goneHere, nullptr, o.longer);
            report.scales.push_back(judge(o, base, shots, 100, remarks, o.longer));
            report.scales.back().error = error;
        }
        for (const int scale : o.scales) {
            std::vector<Shot> shots;
            std::string error = o.mode == Mode::real ? display.setScale(scale) : std::string();
            if (error.empty()) {
                bool goneHere = false;
                error = measure(o, scale, shots, remarks, goneHere);
                if (goneHere && !gone)
                    error += sameAlone(o, shots.size());
                gone |= goneHere;
            }
            if (o.mode == Mode::real && scale == scaleToCompare(o) && !gone && !shots.empty())
                compareAlone(o, shots, report, remarks);
            report.scales.push_back(judge(o, base, shots, scale, remarks));
            report.scales.back().error = error;
            if (!o.change || !error.empty() || gone)
                continue;
            std::vector<Shot> changed;
            bool goneThen = false;
            error = display.setScale(100);
            if (error.empty())
                error = measure(o, scale, changed, remarks, goneThen, &display);
            report.scales.push_back(judgeChange(o, base, shots, changed, scale, remarks));
            report.scales.back().error = error;
        }
        if (o.mode == Mode::fake && !gone)
            compareAlone(o, base, report, remarks);
    }
    report.remarks.assign(remarks.begin(), remarks.end());
    return report;
}

int run(int argc, wchar_t** argv)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i)
        args.push_back(toUtf8(argv[i]));
    Options options;
    if (const std::string problem = parseOptions(args, options); !problem.empty()) {
        print(stderr, "rsscaled: " + plain(problem) + "\n\n" + usage);
        return couldNotCheck;
    }
    if (options.help || options.version) {
        print(stdout, options.help ? usage : "rsScaled " RSSCALED_VERSION "\nCopyright (C) 2026 Revengesuzuki, GPL-3.0-or-later\n");
        return nothingFound;
    }

    if (!options.json.empty() && !mayReplace(fromUtf8(options.json), jsonStart)) {
        print(stderr, "rsscaled: " + plain(options.json) + " is not a report of rsScaled, so it stays as it is\n");
        return couldNotCheck;
    }
    const Report report = check(options);
    print(stdout, textReport(report));
    // The program had time to write a file of that name itself.
    if (!options.json.empty() && (!mayReplace(fromUtf8(options.json), jsonStart) || !save(fromUtf8(options.json), jsonReport(report)))) {
        print(stderr, "rsscaled: could not write " + plain(options.json) + '\n');
        return couldNotCheck;
    }
    return exitCode(report);
}

// Ctrl+C, a closed console, or a workflow that is cancelled: puts back what the end of the program would have put back.
BOOL WINAPI stopped(DWORD)
{
    Display::stopNow();
    Program::stopNow();
    TerminateProcess(GetCurrentProcess(), couldNotCheck);
    return TRUE;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    SetConsoleCtrlHandler(stopped, TRUE);
    // On the way here everything is put back: the program ends, and a runner gets its scale again.
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        print(stderr, "rsscaled: " + plain(e.what()) + '\n');
        return couldNotCheck;
    }
}
