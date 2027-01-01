#include "options.h"

#include <algorithm>
#include <charconv>

const char* const usage =
    "rsscaled [options] program.exe [arguments of the program]\n"
    "\n"
    "Starts the program at 100% and at higher display scales and reports what no longer fits.\n"
    "\n"
    "  --mode fake|real    fake tells only this program about the scale (default)\n"
    "                      real changes the display scale, only on a GitHub-hosted runner\n"
    "  --scales LIST       scales to try, for example 125,150 (default 150)\n"
    "  --change            also change the scale while the program runs, as when its window\n"
    "                      moves to another screen, and change it back. Only with --mode real\n"
    "  --longer PERCENT    also start the program with longer texts, as after a translation,\n"
    "                      for example 40. Reaches the texts in its resources\n"
    "  --press NAME        press the element with this name before looking again,\n"
    "                      can be given more than once\n"
    "  --screen WxH        screen size on a GitHub-hosted runner (default 1920x1080)\n"
    "  --settle MS         how long the windows must stay the same (default 1500)\n"
    "  --timeout MS        how long to wait for the first window (default 30000)\n"
    "  --json FILE         write the report as JSON\n"
    "  --pictures FOLDER   save a picture of every problem, and of what looks different\n"
    "                      without rsScaled\n"
    "  --keep FOLDER       save what was measured, for looking into a wrong report\n"
    "  --strict            count problems that are also there at 100%\n"
    "  --help, --version\n"
    "\n"
    "Exit code: 0 nothing found, 1 problem found, 2 could not check.\n";

namespace {

bool toNumber(const std::string& s, int low, int high, int& out)
{
    const auto r = std::from_chars(s.data(), s.data() + s.size(), out);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size() && out >= low && out <= high;
}

bool toScales(const std::string& s, std::vector<int>& out)
{
    out.clear();
    for (std::size_t at = 0; at <= s.size();) {
        const std::size_t end = std::min(s.find(',', at), s.size());
        std::string part = s.substr(at, end - at);
        if (!part.empty() && part.back() == '%')
            part.pop_back();
        int scale = 0;
        if (!toNumber(part, 101, 500, scale))
            return false;
        if (std::find(out.begin(), out.end(), scale) == out.end())
            out.push_back(scale);
        at = end + 1;
    }
    return true;
}

} // namespace

std::string parseOptions(const std::vector<std::string>& args, Options& out)
{
    out = {};
    std::size_t i = 0;
    for (; i < args.size() && args[i].starts_with("--"); ++i) {
        const std::string& name = args[i];
        if (name == "--") {
            ++i;
            break;
        }
        if (name == "--strict" || name == "--change") {
            (name == "--strict" ? out.strict : out.change) = true;
            continue;
        }
        if (name == "--help" || name == "--version") {
            (name == "--help" ? out.help : out.version) = true;
            return {};
        }
        static const std::vector<std::string> withValue = {
            "--mode", "--scales", "--longer", "--press", "--screen", "--settle", "--timeout", "--json", "--pictures", "--keep"};
        if (std::find(withValue.begin(), withValue.end(), name) == withValue.end())
            return "unknown option " + name;
        if (i + 1 == args.size())
            return name + " needs a value";
        const std::string& value = args[++i];
        bool good = true;
        if (name == "--mode") {
            good = value == "real" || value == "fake";
            out.mode = value == "real" ? Mode::real : Mode::fake;
        } else if (name == "--scales") {
            good = toScales(value, out.scales);
        } else if (name == "--longer") {
            good = toNumber(value, 10, 300, out.longer);
        } else if (name == "--press") {
            good = !value.empty();
            out.press.push_back(value);
        } else if (name == "--screen") {
            const std::size_t x = value.find('x');
            out.screenGiven = true;
            good = x != std::string::npos && toNumber(value.substr(0, x), 640, 16384, out.screenWidth)
                && toNumber(value.substr(x + 1), 480, 16384, out.screenHeight);
        } else if (name == "--settle") {
            good = toNumber(value, 100, 60000, out.settle);
        } else if (name == "--timeout") {
            good = toNumber(value, 1000, 600000, out.timeout);
        } else if (name == "--json") {
            good = !value.empty();
            out.json = value;
        } else if (name == "--pictures") {
            good = !value.empty();
            out.pictures = value;
        } else {
            good = !value.empty();
            out.keep = value;
        }
        if (!good)
            return "\"" + value + "\" is not a value for " + name;
    }
    if (i == args.size())
        return "no program given";
    if (out.change && out.mode != Mode::real)
        return "--change needs --mode real, because Windows itself has to tell the program";
    out.program = args[i++];
    out.arguments.assign(args.begin() + static_cast<std::ptrdiff_t>(i), args.end());
    return {};
}
