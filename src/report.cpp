#include "report.h"

#include <cstdio>
#include <sstream>

namespace {

// Long captions and line breaks would make the text report hard to read.
std::string brief(const std::string& s, std::size_t limit = 60)
{
    std::string out;
    for (const char c : s)
        out += c == '\n' || c == '\r' || c == '\t' ? ' ' : c;
    if (out.size() > limit) {
        out.resize(limit);
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80)
            out.pop_back();
        if (!out.empty() && static_cast<unsigned char>(out.back()) >= 0xC0)
            out.pop_back();
        out += "...";
    }
    return out;
}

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
        out << ": " << f.message << '\n';
        if (!f.control.empty()) {
            out << "        " << f.control;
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
    out << "rsScaled " << r.version << ", " << r.program << '\n';
    if (r.mode == "real")
        out << "real scale, screen " << r.screen.width() << 'x' << r.screen.height() << '\n';
    else
        out << "fake scale: only the program was told about it, screen " << r.screen.width() << 'x' << r.screen.height() << '\n';
    if (!r.error.empty())
        out << "could not check: " << r.error << '\n';
    for (const std::string& difference : r.disturbed)
        out << "warning: " << brief(difference, 200) << '\n';
    for (const std::string& remark : r.remarks)
        out << "note: " << remark << '\n';

    for (const ScaleResult& s : r.scales) {
        out << '\n' << s.scale << "%\n";
        if (!s.error.empty())
            out << "  could not check: " << s.error << '\n';
        for (const State& state : s.states) {
            out << "  " << state.name << ": " << state.windows << (state.windows == 1 ? " window, " : " windows, ")
                << state.coverage.texts << " texts checked, " << state.verdict.problems.size()
                << (state.verdict.problems.size() == 1 ? " problem\n" : " problems\n");
            writeFindings(out, "not there at 100%:", state.verdict.problems);
            writeFindings(out, "also there at 100%:", state.verdict.before);
            writeFindings(out, "notes:", state.verdict.notes);
            for (const std::string& w : state.coverage.notChecked)
                out << "    text not checked in " << brief(w, 160) << '\n';
            writeNames(out, "not checked, the fake scale did not reach them: ", state.coverage.unscaled);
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
    out << "{\n  \"tool\": \"rsScaled\",\n  \"version\": " << quoted(r.version) << ",\n  \"program\": " << quoted(r.program)
        << ",\n  \"mode\": " << quoted(r.mode) << ",\n  \"screen\": [" << r.screen.width() << ", " << r.screen.height()
        << "],\n  \"strict\": " << (r.strict ? "true" : "false") << ",\n  \"result\": " << quoted(resultName(exitCode(r)))
        << ",\n  \"exitCode\": " << exitCode(r) << ",\n  \"error\": " << (r.error.empty() ? "null" : quoted(r.error)) << ",\n  \"remarks\": ";
    writeJson(out, r.remarks);
    out << ",\n  \"disturbed\": ";
    writeJson(out, r.disturbed);
    out << ",\n  \"scales\": [";
    const char* separator = "\n";
    for (const ScaleResult& s : r.scales) {
        out << separator << "    {\n      \"scale\": " << s.scale << ",\n      \"error\": " << (s.error.empty() ? "null" : quoted(s.error)) << ",\n      \"states\": [";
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
