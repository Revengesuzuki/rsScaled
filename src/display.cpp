#include "display.h"

#include <windows.h>

#include <algorithm>
#include <iterator>
#include <vector>

namespace {

// Windows has no documented call for the scale. These are the two requests its own settings page sends.
constexpr int getScaleRequest = -3, setScaleRequest = -4;

struct GetScale {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    INT32 lowest, current, highest;     // steps, counted from the recommended scale
};

struct SetScale {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    INT32 step;
};

constexpr int steps[] = {100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500};

bool primaryPath(DISPLAYCONFIG_PATH_INFO& out)
{
    UINT32 paths = 0, modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) != ERROR_SUCCESS || !paths)
        return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> p(paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> m(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, p.data(), &modes, m.data(), nullptr) != ERROR_SUCCESS || !paths)
        return false;
    out = p[0];
    return true;
}

bool readScale(DISPLAYCONFIG_PATH_INFO& path, GetScale& s)
{
    s = {};
    s.header = {static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(getScaleRequest), sizeof s, path.sourceInfo.adapterId, path.sourceInfo.id};
    return primaryPath(path) && (s.header.adapterId = path.sourceInfo.adapterId, s.header.id = path.sourceInfo.id, true)
        && DisplayConfigGetDeviceInfo(&s.header) == ERROR_SUCCESS && s.lowest <= 0 && s.current - s.lowest < static_cast<int>(std::size(steps));
}

std::string variable(const char* name)
{
    char value[64] = "";
    GetEnvironmentVariableA(name, value, sizeof value);
    return value;
}

} // namespace

bool Display::allowed()
{
    return variable("GITHUB_ACTIONS") == "true" && variable("RUNNER_ENVIRONMENT") == "github-hosted";
}

std::mutex Display::lock_;
Display* Display::running_ = nullptr;

Display::Display()
{
    const std::lock_guard hold(lock_);
    running_ = this;
}

Display::~Display()
{
    if (firstScale_)
        setScale(firstScale_);      // waits until the desktop has followed
    const std::lock_guard hold(lock_);
    putBack();
    running_ = nullptr;
}

void Display::stopNow()
{
    lock_.lock();       // for good
    if (running_)
        running_->putBack();
}

void Display::putBack()
{
    bool changed = false;
    if (firstScale_)
        changeScale(firstScale_, changed);
    if (firstWidth_)
        changeSize(firstWidth_, firstHeight_);
}

std::string Display::setSize(int width, int height)
{
    const std::lock_guard hold(lock_);
    return changeSize(width, height);
}

std::string Display::setScale(int percent)
{
    bool changed = false;
    {
        // Not longer than this, because stopNow() may have only a few seconds.
        const std::lock_guard hold(lock_);
        if (std::string e = changeScale(percent, changed); !e.empty())
            return e;
    }
    // The taskbar and the work area follow a moment later.
    const auto there = [percent] {
        DISPLAYCONFIG_PATH_INFO path{};
        GetScale now{};
        return readScale(path, now) && steps[now.current - now.lowest] == percent;
    };
    if (changed) {
        for (int i = 0; i < 50; ++i) {
            Sleep(100);
            if (there())
                break;
        }
        Sleep(2000);
    }
    return there() ? std::string() : "the display did not change to " + std::to_string(percent) + "%";
}

std::string Display::changeSize(int width, int height)
{
    if (!allowed())
        return "the screen is only changed on a GitHub-hosted runner";
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    const bool known = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode);
    if (known && mode.dmPelsWidth == static_cast<DWORD>(width) && mode.dmPelsHeight == static_cast<DWORD>(height))
        return {};      // Windows would refuse even this to a program on another desktop
    if (!firstWidth_ && known) {
        firstWidth_ = static_cast<int>(mode.dmPelsWidth);
        firstHeight_ = static_cast<int>(mode.dmPelsHeight);
    }
    mode.dmPelsWidth = static_cast<DWORD>(width);
    mode.dmPelsHeight = static_cast<DWORD>(height);
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    if (ChangeDisplaySettingsW(&mode, 0) != DISP_CHANGE_SUCCESSFUL)
        return "the screen does not offer " + std::to_string(width) + "x" + std::to_string(height);
    return {};
}

std::string Display::changeScale(int percent, bool& changed)
{
    if (!allowed())
        return "the display scale is only changed on a GitHub-hosted runner";
    DISPLAYCONFIG_PATH_INFO path{};
    GetScale now{};
    if (!readScale(path, now))
        return "Windows did not tell the display scale";
    if (!firstScale_)
        firstScale_ = steps[now.current - now.lowest];
    const auto* wanted = std::find(std::begin(steps), std::end(steps), percent);
    const int highest = steps[std::min<int>(now.highest - now.lowest, static_cast<int>(std::size(steps)) - 1)];
    if (wanted == std::end(steps) || percent > highest)
        return "this screen offers 100% to " + std::to_string(highest) + "%, not " + std::to_string(percent) + "%";
    const int step = static_cast<int>(wanted - std::begin(steps)) + now.lowest;
    if (step != now.current) {
        SetScale s{};
        s.header = {static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(setScaleRequest), sizeof s, path.sourceInfo.adapterId, path.sourceInfo.id};
        s.step = step;
        if (DisplayConfigSetDeviceInfo(&s.header) != ERROR_SUCCESS)
            return "Windows did not accept " + std::to_string(percent) + "%";
        changed = true;
    }
    return {};
}
