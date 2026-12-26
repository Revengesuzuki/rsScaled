#include "display.h"
#include "options.h"
#include "picture.h"
#include "press.h"
#include "program.h"
#include "report.h"
#include "utf8.h"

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

bool save(const std::filesystem::path& file, const std::string& text)
{
    std::ofstream out(file, std::ios::binary);
    out << text;
    return static_cast<bool>(out.flush());
}

// Every program that follows the display has to have seen the scale, otherwise the measurement means nothing.
std::string checkScale(const Snapshot& s)
{
    const int expected = 96 * s.scale / 100;
    for (const Window& w : s.windows)
        if (!w.parent && w.awareness != Awareness::unaware && w.dpi != expected)
            return "the program saw " + std::to_string(w.dpi) + " DPI instead of " + std::to_string(expected);
    return {};
}

// DIAG: whole pictures of every window with the places of its controls.
void keepLooks(const Options& o, const Program& program, const std::string& tag, std::size_t step)
{
    if (o.keep.empty())
        return;
    int n = 0;
    for (const HWND w : program.windows()) {
        const Picture p = photograph(w);
        const auto base = std::filesystem::path(fromUtf8(o.keep)) / ("look-" + tag + "-" + std::to_string(step) + "-" + std::to_string(n++));
        savePng(p, base.wstring() + L".png");
        std::string text;
        const auto add = [&](HWND x) {
            wchar_t cls[256] = L"", title[256] = L"";
            RECT f{}, c{};
            GetClassNameW(x, cls, 256);
            GetWindowTextW(x, title, 256);
            GetWindowRect(x, &f);
            GetClientRect(x, &c);
            MapWindowPoints(x, nullptr, reinterpret_cast<POINT*>(&c), 2);
            text += std::to_string(reinterpret_cast<ULONG_PTR>(x)) + '\t' + std::to_string(IsWindowVisible(x)) + '\t' + std::to_string(GetForegroundWindow() == x);
            for (const LONG v : {f.left, f.top, f.right, f.bottom, c.left, c.top, c.right, c.bottom})
                text += '\t' + std::to_string(v);
            text += '\t' + escapeField(toUtf8(cls)) + '\t' + escapeField(toUtf8(title)) + '\n';
        };
        add(w);
        auto each = [](HWND x, LPARAM q) -> BOOL { (*reinterpret_cast<decltype(add)*>(q))(x); return TRUE; };
        EnumChildWindows(w, each, reinterpret_cast<LPARAM>(&add));
        save(base.wstring() + L".tsv", text);
    }
}

// Starts the program once and looks at it after the start and after every pressed element.
// "gone" tells that the program ended or opened no window.
std::string measure(const Options& o, const std::string& tag, int scale, std::vector<Shot>& shots, std::set<std::string>& remarks, bool& gone)
{
    Program program;
    if (std::string e = program.start(o.program, o.arguments, o.mode == Mode::fake ? 96 * scale / 100 : 0); !e.empty())
        return e;
    std::string name = "start";
    for (std::size_t step = 0;; ++step) {
        gone = true;
        if (std::string e = program.waitForWindows(o.timeout, o.settle); !e.empty())
            return e;
        Shot shot{name, {}, {}, {}};
        if (std::string e = program.capture(shot.snapshot); !e.empty())
            return e;
        gone = false;
        shot.snapshot.scale = scale;
        shot.snapshot.fake = o.mode == Mode::fake;
        if (!o.keep.empty()) {
            const auto file = std::filesystem::path(fromUtf8(o.keep)) / (std::to_string(scale) + "-" + std::to_string(step) + ".tsv");
            if (!save(file, program.lastFile()))
                remarks.insert("could not write to " + o.keep);
        }
        if (std::string e = checkScale(shot.snapshot); !e.empty())
            return e;
        if (!o.pictures.empty())
            for (const HWND w : program.windows())
                shot.pictures[reinterpret_cast<ULONG_PTR>(w)] = photograph(w);
        shot.windows = program.topWindows();
        keepLooks(o, program, tag, step);
        shots.push_back(std::move(shot));
        if (step == o.press.size())
            break;
        if (std::string e = press(program.id(), o.press[step]); !e.empty())
            return e;
        name = step ? name + " > " + o.press[step] : o.press[step];
        Sleep(300);
    }
    if (program.windowsOfOthers())
        remarks.insert("the program started another program with windows of its own, which were not checked");
    return {};
}

// The same start and the same steps without the probe. It never sees a fake scale, but that changes no window's title.
std::string lookAlone(const Options& o, const std::string& tag, std::vector<TopWindows>& steps)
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
        keepLooks(o, program, tag, step);
        if (step == o.press.size())
            return {};
        if (std::string e = press(program.id(), o.press[step]); !e.empty())
            return e;
        Sleep(300);
    }
}

// The probe can break a program, and then the report is about something nobody else sees. So the program is started once
// more without it. If the two open different windows, both starts are repeated, because some programs greet only the
// first time, and others are not always equally fast.
void compareAlone(const Options& o, int scale, const std::vector<Shot>& shots, Report& report, std::set<std::string>& remarks)
{
    std::vector<TopWindows> alone, again;
    if (const std::string e = lookAlone(o, "a1", alone); alone.size() < shots.size())
        remarks.insert("without rsScaled, " + e);
    std::vector<std::vector<TopWindows>> with(shots.size()), without(shots.size());
    bool same = true;
    for (std::size_t i = 0; i < shots.size() && i < alone.size(); ++i) {
        with[i].push_back(shots[i].windows);
        without[i].push_back(alone[i]);
        same &= apart(with[i], without[i]).empty();
    }
    std::vector<Shot> second;
    std::set<std::string> ignored;
    bool gone = false;
    Options quiet = o;
    quiet.pictures.clear();
    measure(quiet, "w2", scale, second, ignored, gone);
    lookAlone(o, "a2", again);
    std::set<std::string> found;
    for (std::size_t i = 0; i < alone.size() && i < second.size() && i < again.size() && i < shots.size(); ++i) {
        with[i].push_back(second[i].windows);
        without[i].push_back(again[i]);
        for (const std::string& difference : apart(with[i], without[i]))
            if (found.insert(difference).second)
                report.disturbed.push_back(difference);
    }
}

// Says whether a program that ended or opened no window does the same on its own.
std::string sameAlone(const Options& o)
{
    Options start = o;
    start.press.clear();
    std::vector<TopWindows> alone;
    const std::string e = lookAlone(start, "x", alone);
    return e.empty() ? ". Without rsScaled it opens a window" : ". Without rsScaled, " + e;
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

// One picture per problem that counts, with the same control at 100% next to it.
void savePictures(const Options& o, const Shot& base, const Shot& scaled, std::vector<Finding>& list, int& number)
{
    for (Finding& f : list) {
        const Window* now = findPlace(scaled.snapshot, f.place);
        const Window* before = findPlace(base.snapshot, f.place);
        if (!now)
            continue;
        const Picture right = closeUp(scaled, *now, f.where);
        const Picture left = before && now->parent ? closeUp(base, *before, before->frame) : Picture{};
        const std::wstring scale = std::to_wstring(scaled.snapshot.scale);
        const std::wstring name = scale + L"-" + std::to_wstring(++number) + L"-" + fromUtf8(ruleName(f.rule)) + L".png";
        const auto file = std::filesystem::path(fromUtf8(o.pictures)) / name;
        if (!right.empty() && savePng(sideBySide(left, L"100%", right, scale + L"%"), file.wstring()))
            f.picture = toUtf8(name);
    }
}

ScaleResult judge(const Options& o, const std::vector<Shot>& base, std::vector<Shot>& scaled, int scale)
{
    ScaleResult result;
    result.scale = scale;
    int number = 0;
    std::set<std::string> reported;     // a window that stays open is not reported again after every step
    const auto dropKnown = [&](std::vector<Finding>& list) {
        std::erase_if(list, [&](const Finding& f) { return !reported.insert(f.key).second; });
    };
    for (std::size_t i = 0; i < scaled.size() && i < base.size(); ++i) {
        Snapshot& s = scaled[i].snapshot;
        const auto unscaled = s.fake ? dropUnscaled(base[i].snapshot, s) : std::vector<std::string>();
        State state;
        state.name = scaled[i].name;
        for (const Window& w : s.windows)
            state.windows += !w.parent && s.shown(w);
        const auto found = findProblems(s, &base[i].snapshot);
        state.verdict = compare(findProblems(base[i].snapshot), found);
        state.coverage = coverage(s, found);
        state.coverage.unscaled = unscaled;
        dropKnown(state.verdict.problems);
        dropKnown(state.verdict.before);
        dropKnown(state.verdict.notes);
        if (!o.pictures.empty())
            for (auto* list : {&state.verdict.problems, o.strict ? &state.verdict.before : nullptr})
                if (list)
                    savePictures(o, base[i], scaled[i], *list, number);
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
        if (report.error = measure(o, "100", 100, base, remarks, gone); !report.error.empty())
            report.error = "at 100%, " + report.error + (gone ? sameAlone(o) : "");
    if (!base.empty()) {
        report.screen = base.front().snapshot.screen;
        for (const int scale : o.scales) {
            std::vector<Shot> shots;
            std::string error = o.mode == Mode::real ? display.setScale(scale) : std::string();
            if (error.empty()) {
                bool goneHere = false;
                error = measure(o, "w1", scale, shots, remarks, goneHere);
                if (goneHere && !gone)
                    error += sameAlone(o);
                gone |= goneHere;
            }
            // The last start of the program is the one to compare with, at a scale that a program without the probe sees too.
            if (o.mode == Mode::real && scale == o.scales.back() && !gone && !shots.empty())
                compareAlone(o, scale, shots, report, remarks);
            report.scales.push_back(judge(o, base, shots, scale));
            report.scales.back().error = error;
        }
        if (o.mode == Mode::fake && !gone)
            compareAlone(o, 100, base, report, remarks);
    }
    report.remarks.assign(remarks.begin(), remarks.end());
    return report;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i)
        args.push_back(toUtf8(argv[i]));
    Options options;
    if (const std::string problem = parseOptions(args, options); !problem.empty()) {
        std::fprintf(stderr, "rsscaled: %s\n\n%s", problem.c_str(), usage);
        return couldNotCheck;
    }
    if (options.help || options.version) {
        std::fputs(options.help ? usage : "rsScaled " RSSCALED_VERSION "\nCopyright (C) 2026 Revengesuzuki, GPL-3.0-or-later\n", stdout);
        return nothingFound;
    }

    const Report report = check(options);
    std::fputs(textReport(report).c_str(), stdout);
    std::fflush(stdout);
    if (!options.json.empty() && !save(fromUtf8(options.json), jsonReport(report))) {
        std::fprintf(stderr, "rsscaled: could not write %s\n", options.json.c_str());
        return couldNotCheck;
    }
    return exitCode(report);
}
