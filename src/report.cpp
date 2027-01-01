#include "report.h"

#include <algorithm>
#include <cstdio>
#include <sstream>

// Line breaks would make the text report hard to read, and a console or a runner obeys some of what a program may write there.
// "##[...]" is a command for a runner wherever it stands in a line.
std::string plain(const std::string& s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]), next = static_cast<unsigned char>(i + 1 < s.size() ? s[i + 1] : 0);
        if (c < ' ' || c == 0x7F) {
            out += ' ';
        } else if (c == 0xC2 && next >= 0x80 && next < 0xA0) {     // U+0080 to U+009F
            out += ' ';
            ++i;
        } else {
            if (c == '#' && out.ends_with('#'))
                out += ' ';
            out += s[i];
        }
    }
    return out;
}

namespace {

// The same for the beginning of a line, where a runner also obeys "::". Spaces of any kind may stand before it.
std::string plainStart(const std::string& s)
{
    std::string out = plain(s);
    const std::size_t at = out.find("::");
    if (at != std::string::npos && std::none_of(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(at), [](char c) { return static_cast<signed char>(c) > ' '; }))
        out.insert(at + 1, 1, ' ');
    return out;
}

// Long captions too
std::string brief(const std::string& s, std::size_t limit = 60) { return shortened(plain(s), limit); }

std::string quoted(const std::string& s)
{
    std::string out = "\"";
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (u < 0x20) {
            char escape[8];
            std::snprintf(escape, sizeof escape, "\\u%04x", u);
            out += escape;
        } else {
            out += c;
        }
    }
    return out + '"';
}

const char* resultName(ExitCode code)
{
    switch (code) {
    case nothingFound: return "nothing found";
    case problemFound: return "problem found";
    default: return "could not check";
    }
}

void writeFindings(std::ostream& out, const char* title, const std::vector<Finding>& list)
{
    if (list.empty())
        return;
    out << "    " << title << '\n';
    for (const Finding& f : list) {
        out << "      " << ruleName(f.rule);
        if (!f.text.empty())
            out << " \"" << brief(f.text) << '"';
        out << ": " << brief(f.message, 400) << '\n';
        if (!f.control.empty()) {
            out << "        " << plainStart(f.control);
            if (f.id)
                out << " id " << f.id;
            out << " in \"" << brief(f.window) << "\"\n";
        }
        if (!f.picture.empty())
            out << "        " << f.picture << '\n';
    }
}

void writeNames(std::ostream& out, const char* title, const std::vector<std::string>& names)
{
    constexpr std::size_t shown = 8;
    if (names.empty())
        return;
    out << "    " << title;
    for (std::size_t i = 0; i < names.size() && i < shown; ++i)
        out << (i ? ", " : "") << '"' << brief(names[i], 30) << '"';
    if (names.size() > shown)
        out << " and " << names.size() - shown << " more";
    out << '\n';
}

void writeJson(std::ostream& out, const char* name, const std::vector<Finding>& list)
{
    out << ",\n          " << quoted(name) << ": [";
    const char* separator = "\n";
    for (const Finding& f : list) {
        out << separator << "            {\"rule\": " << quoted(ruleName(f.rule)) << ", \"text\": " << quoted(f.text)
            << ", \"message\": " << quoted(f.message) << ", \"window\": " << quoted(f.window) << ", \"class\": " << quoted(f.control)
            << ", \"id\": " << f.id << ", \"rect\": [" << f.where.left << ", " << f.where.top << ", " << f.where.right << ", " << f.where.bottom << ']';
        if (!f.picture.empty())
            out << ", \"picture\": " << quoted(f.picture);
        out << '}';
        separator = ",\n";
    }
    out << (list.empty() ? "]" : "\n          ]");
}

void writeJson(std::ostream& out, const std::vector<std::string>& list)
{
    out << '[';
    for (std::size_t i = 0; i < list.size(); ++i)
        out << (i ? ", " : "") << quoted(list[i]);
    out << ']';
}

} // namespace

ExitCode exitCode(const Report& r)
{
    bool gap = !r.error.empty() || r.scales.empty() || !r.disturbed.empty();
    for (const ScaleResult& s : r.scales) {
        gap |= !s.error.empty() || s.states.empty();
        for (const State& state : s.states) {
            if (!state.verdict.problems.empty() || (r.strict && !state.verdict.before.empty()))
                return problemFound;
            gap |= !state.coverage.notChecked.empty();
        }
    }
    return gap ? couldNotCheck : nothingFound;
}

std::string textReport(const Report& r)
{
    std::ostringstream out;
    out << "rsScaled " << r.version << ", " << plain(r.program) << '\n';
    out << (r.mode == "real" ? "real scale" : "fake scale: only the program was told about it");
    if (r.screen.width())       // not known when the program did not start
        out << ", screen " << r.screen.width() << 'x' << r.screen.height();
    out << '\n';
    if (!r.error.empty())
        out << "could not check: " << plain(r.error) << '\n';
    for (const std::string& difference : r.disturbed)
        out << "warning: " << brief(difference, 400) << '\n';
    for (const std::string& remark : r.remarks)
        out << "note: " << plain(remark) << '\n';

    for (const ScaleResult& s : r.scales) {
        out << '\n' << s.scale << (s.changed ? "%, changed while the program runs" : "%");
        if (s.longer)
            out << ", texts " << s.longer << "% longer";
        out << '\n';
        if (!s.error.empty())
            out << "  could not check: " << plain(s.error) << '\n';
        for (const State& state : s.states) {
            out << "  " << plainStart(state.name) << ": " << state.windows << (state.windows == 1 ? " window, " : " windows, ")
                << state.coverage.texts << (state.coverage.texts == 1 ? " text checked, " : " texts checked, ") << state.verdict.problems.size()
                << (state.verdict.problems.size() == 1 ? " problem\n" : " problems\n");
            writeFindings(out, s.longer ? "only with longer texts:" : s.changed ? "only after the change:" : "not there at 100%:", state.verdict.problems);
            writeFindings(out, "also there at 100%:", state.verdict.before);
            writeFindings(out, "notes:", state.verdict.notes);
            for (const std::string& w : state.coverage.notChecked)
                out << "    text not checked in " << brief(w, 160) << '\n';
            writeNames(out, "not checked, the fake scale did not reach them: ", state.coverage.unscaled);
            writeNames(out, "not checked, not longer because the program does not take them from its resources: ", state.coverage.sameText);
            writeNames(out, "not checked, nobody saw them being drawn: ", state.coverage.unseen);
            writeNames(out, "not checked, outside the visible part of their container: ", state.coverage.hidden);
        }
    }
    out << "\nresult: " << resultName(exitCode(r)) << '\n';
    return out.str();
}

std::string jsonReport(const Report& r)
{
    std::ostringstream out;
    out << jsonStart << ",\n  \"version\": " << quoted(r.version) << ",\n  \"program\": " << quoted(r.program)
        << ",\n  \"mode\": " << quoted(r.mode) << ",\n  \"screen\": [" << r.screen.width() << ", " << r.screen.height()
        << "],\n  \"strict\": " << (r.strict ? "true" : "false") << ",\n  \"result\": " << quoted(resultName(exitCode(r)))
        << ",\n  \"exitCode\": " << exitCode(r) << ",\n  \"error\": " << (r.error.empty() ? "null" : quoted(r.error)) << ",\n  \"remarks\": ";
    writeJson(out, r.remarks);
    out << ",\n  \"disturbed\": ";
    writeJson(out, r.disturbed);
    out << ",\n  \"scales\": [";
    const char* separator = "\n";
    for (const ScaleResult& s : r.scales) {
        out << separator << "    {\n      \"scale\": " << s.scale << ",\n      \"changed\": " << (s.changed ? "true" : "false") << ",\n      \"longer\": " << s.longer << ",\n      \"error\": " << (s.error.empty() ? "null" : quoted(s.error)) << ",\n      \"states\": [";
        const char* comma = "\n";
        for (const State& state : s.states) {
            out << comma << "        {\n          \"name\": " << quoted(state.name) << ",\n          \"windows\": " << state.windows
                << ",\n          \"textsChecked\": " << state.coverage.texts;
            writeJson(out, "problems", state.verdict.problems);
            writeJson(out, "alsoAt100", state.verdict.before);
            writeJson(out, "notes", state.verdict.notes);
            out << ",\n          \"notChecked\": ";
            writeJson(out, state.coverage.notChecked);
            out << ",\n          \"notScaled\": ";
            writeJson(out, state.coverage.unscaled);
            out << ",\n          \"notLonger\": ";
            writeJson(out, state.coverage.sameText);
            out << ",\n          \"notSeen\": ";
            writeJson(out, state.coverage.unseen);
            out << ",\n          \"notInView\": ";
            writeJson(out, state.coverage.hidden);
            out << "\n        }";
            comma = ",\n";
        }
        out << (s.states.empty() ? "]" : "\n      ]") << "\n    }";
        separator = ",\n";
    }
    out << (r.scales.empty() ? "]" : "\n  ]") << "\n}\n";
    return out.str();
}
