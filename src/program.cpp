#include "program.h"

#include "load.h"
#include "names.h"
#include "picture.h"
#include "utf8.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

std::string systemError(DWORD code)
{
    wchar_t* text = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code,
        MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), reinterpret_cast<wchar_t*>(&text), 0, nullptr);
    std::wstring message = n ? std::wstring(text, n) : L"error " + std::to_wstring(code);
    LocalFree(text);
    while (!message.empty() && (iswspace(message.back()) || message.back() == L'.'))
        message.pop_back();
    return toUtf8(message);
}

// Quotes one argument the way the Microsoft C runtime takes it apart again.
std::wstring quote(const std::wstring& argument)
{
    if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring::npos)
        return argument;
    std::wstring out = L"\"";
    std::size_t slashes = 0;
    for (const wchar_t c : argument) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    return out + L'"';
}

std::filesystem::path ownFolder()
{
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return std::filesystem::path(path).parent_path();
}

template <class F> void eachVisibleWindow(F f)
{
    EnumWindows(
        [](HWND w, LPARAM p) -> BOOL {
            DWORD process = 0;
            GetWindowThreadProcessId(w, &process);
            if (IsWindowVisible(w))
                (*reinterpret_cast<F*>(p))(w, process);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&f));
}

} // namespace

// The program that runs now, for stopNow(). Whoever holds the lock may change what it needs.
std::mutex Program::lock_;
Program* Program::running_ = nullptr;

Program::Program() : job_(own(CreateJobObjectW(nullptr, nullptr)))
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job_.get(), JobObjectExtendedLimitInformation, &limits, sizeof limits);
    const std::lock_guard hold(lock_);
    running_ = this;
}

Program::~Program()
{
    const std::lock_guard hold(lock_);
    end();
    running_ = nullptr;
}

void Program::stopNow()
{
    lock_.lock();       // for good, so that nothing starts any more
    if (running_)
        running_->end();
}

void Program::end()
{
    TerminateJobObject(job_.get(), 0);
    if (process_)
        WaitForSingleObject(process_.get(), 5000);
    if (!file_.empty()) {
        DeleteFileW(file_.c_str());
        DeleteFileW((file_ + L".crash").c_str());
    }
}

std::string Program::start(const std::string& program, const std::vector<std::string>& arguments, int dpi, int longer)
{
    std::wstring folder(MAX_PATH + 1, L'\0');
    folder.resize(GetTempPathW(static_cast<DWORD>(folder.size()), folder.data()));
    const std::wstring file = folder + L"rsscaled-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".tsv";
    {
        const std::lock_guard hold(lock_);
        file_ = file;
    }

    // The probe reads these and removes them again.
    SetEnvironmentVariableW(outVariable, file_.c_str());
    SetEnvironmentVariableW(dpiVariable, dpi ? std::to_wstring(dpi).c_str() : nullptr);
    SetEnvironmentVariableW(longerVariable, longer ? std::to_wstring(longer).c_str() : nullptr);
    unsigned long threadId = 0;
    std::string problem = create(program, arguments, threadId);
    SetEnvironmentVariableW(longerVariable, nullptr);
    SetEnvironmentVariableW(outVariable, nullptr);
    SetEnvironmentVariableW(dpiVariable, nullptr);
    if (!problem.empty())
        return problem;
    go_ = own(CreateEventW(nullptr, FALSE, FALSE, eventName(L"go", id_).c_str()));
    done_ = own(CreateEventW(nullptr, FALSE, FALSE, eventName(L"done", id_).c_str()));
    ready_ = own(CreateEventW(nullptr, FALSE, FALSE, eventName(L"ready", id_).c_str()));
    return inject(threadId);
}

std::string Program::startAlone(const std::string& program, const std::vector<std::string>& arguments)
{
    unsigned long threadId = 0;
    std::string problem = create(program, arguments, threadId);
    if (problem.empty())
        ResumeThread(thread_.get());
    return problem;
}

// Leaves the program stopped before its first instruction.
std::string Program::create(const std::string& program, const std::vector<std::string>& arguments, unsigned long& threadId)
{
    // Windows would hand these to cmd.exe, which reads the arguments by rules of its own.
    std::wstring name = fromUtf8(program);
    while (!name.empty() && (name.back() == L'.' || name.back() == L' '))
        name.pop_back();
    CharLowerW(name.data());
    if (name.ends_with(L".bat") || name.ends_with(L".cmd"))
        return "a batch file cannot be checked, name the program that it starts";
    std::wstring command = quote(fromUtf8(program));
    for (const std::string& a : arguments)
        command += L' ' + quote(fromUtf8(a));
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION info{};
    const std::lock_guard hold(lock_);      // until the job has it
    const BOOL created = CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &startup, &info);
    if (!created) {
        const DWORD error = GetLastError();
        if (error == ERROR_ELEVATION_REQUIRED)
            return "the program asks for administrator rights, which is not supported";
        return "the program did not start: " + systemError(error);
    }
    process_ = own(info.hProcess);
    thread_ = own(info.hThread);
    id_ = info.dwProcessId;
    if (!AssignProcessToJobObject(job_.get(), process_.get())) {
        const DWORD error = GetLastError();
        TerminateProcess(process_.get(), 0);
        return "the program could not be put into a job: " + systemError(error);
    }
    threadId = info.dwThreadId;
    return {};
}

std::string Program::inject(unsigned long threadId)
{
    BOOL is32 = FALSE;
    IsWow64Process(process_.get(), &is32);
    const std::filesystem::path probe = ownFolder() / (is32 ? L"rsscaled-probe32.dll" : L"rsscaled-probe.dll");
    const std::filesystem::path loader = ownFolder() / L"rsscaled-load32.exe";
    for (const auto& file : {probe, is32 ? loader : probe})
        if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES)
            return toUtf8(file.filename().wstring()) + " is missing, it belongs next to rsscaled.exe";
    DWORD error = 0;
    if (is32) {
        std::wstring command = quote(loader.wstring()) + L' ' + std::to_wstring(id_) + L' ' + std::to_wstring(threadId) + L' ' + quote(probe.wstring());
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        PROCESS_INFORMATION info{};
        if (!CreateProcessW(loader.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info))
            return "rsscaled-load32.exe did not start: " + systemError(GetLastError());
        const Handle process = own(info.hProcess), thread = own(info.hThread);
        if (WaitForSingleObject(process.get(), 20000) != WAIT_OBJECT_0) {
            TerminateProcess(process.get(), 0);
            error = ERROR_TIMEOUT;
        } else {
            GetExitCodeProcess(process.get(), &error);
        }
    } else {
        error = queueLibrary(process_.get(), thread_.get(), probe.wstring());
    }
    if (error)
        return "the probe could not be loaded: " + systemError(error);
    ResumeThread(thread_.get());
    const HANDLE either[] = {ready_.get(), process_.get()};
    const DWORD result = WaitForMultipleObjects(2, either, FALSE, 20000);
    if (result == WAIT_OBJECT_0 + 1)
        return ended();
    return result == WAIT_OBJECT_0 ? std::string() : "the program did not accept the probe";
}

bool Program::over() const { return process_ && WaitForSingleObject(process_.get(), 0) == WAIT_OBJECT_0; }

std::string Program::ended() const
{
    if (!over())
        return {};
    DWORD code = 0;
    GetExitCodeProcess(process_.get(), &code);
    std::ostringstream s;
    s << "the program ended by itself with code " << static_cast<long>(code);
    if (code >= 0xC0000000 && code < 0xF0000000) {      // above that are small negative numbers that a program returns
        s << " (0x" << std::hex << std::uppercase << code << ", a crash";
        std::ifstream place(std::filesystem::path(file_ + L".crash"), std::ios::binary);
        std::string where;
        if (std::getline(place, where))
            s << " in " << where;
        s << ')';
    }
    return s.str();
}

std::vector<HWND> Program::windows() const
{
    std::vector<HWND> list;
    eachVisibleWindow([&](HWND w, DWORD process) {
        if (process == id_)
            list.push_back(w);
    });
    return list;
}

TopWindows Program::topWindows() const
{
    TopWindows list;
    for (const HWND w : windows()) {
        wchar_t className[256] = L"", title[256] = L"";
        RECT r{};
        GetClassNameW(w, className, 256);
        GetWindowTextW(w, title, 256);      // does not wait for a program that hangs
        // A tooltip comes and goes with the mouse.
        if (GetWindowRect(w, &r) && !IsRectEmpty(&r) && wcscmp(className, L"tooltips_class32"))
            list.push_back({toUtf8(className), toUtf8(title), numberOf(w), w == GetForegroundWindow()});
    }
    return list;
}

void Program::photographAll(TopWindows& list, bool fake) const
{
    struct Taken {
        Picture last;
        Picture calm;       // what steady() makes of all so far
    };
    std::vector<Taken> taken(list.size());
    Camera camera;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const HWND w = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(list[i].handle));
        // Windows stretches a program that is not DPI aware, and rsScaled does not look into such a window.
        if (GetAwarenessFromDpiAwarenessContext(GetWindowDpiAwarenessContext(w)) == DPI_AWARENESS_UNAWARE || (fake && GetDpiForWindow(w) != 96))
            continue;
        RECT frame{}, client{};
        GetWindowRect(w, &frame);
        GetClientRect(w, &client);
        MapWindowPoints(w, nullptr, reinterpret_cast<POINT*>(&client), 2);
        list[i].frame = {frame.left, frame.top, frame.right, frame.bottom};
        list[i].inside = Rect{client.left, client.top, client.right, client.bottom}.moved(-frame.left, -frame.top);
        taken[i].last = taken[i].calm = camera.take(w);
    }
    if (std::all_of(taken.begin(), taken.end(), [](const Taken& t) { return t.calm.empty(); }))
        return;
    // Asking for a picture makes Windows erase the window, and what the program draws by a timer comes back a moment later.
    // The pauses are uneven, so that they do not always meet the same moment of it.
    constexpr DWORD pauses[] = {230, 370, 310, 430, 270, 530};
    constexpr std::size_t enough = 4;
    std::size_t n = 1;
    for (const DWORD pause : pauses) {
        bool more = ++n < enough;
        Sleep(pause);
        camera.again();
        for (std::size_t i = 0; i < list.size(); ++i) {
            Taken& t = taken[i];
            if (t.calm.empty())
                continue;
            std::vector<Picture> both(2);
            // One that has grown cannot be compared, so it needs no more room than before.
            both[1] = camera.take(reinterpret_cast<HWND>(static_cast<ULONG_PTR>(list[i].handle)), t.last.pixels.size());
            if (both[1].empty()) {      // gone, or the program hangs
                t = {};
                continue;
            }
            more |= both[1].pixels != t.last.pixels;
            both[0] = std::move(t.calm);
            t.calm = steady(both);
            t.last = std::move(both[1]);
        }
        if (!more)
            break;
    }
    for (std::size_t i = 0; i < list.size(); ++i)
        list[i].picture = std::move(taken[i].calm);
}

// Has the windows drawn again, as the probe does before it writes down what it sees.
void Program::redraw() const
{
    for (const HWND w : windows())
        RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

int Program::windowsOfOthers() const
{
    int n = 0;
    eachVisibleWindow([&](HWND, DWORD process) {
        if (process == id_)
            return;
        const Handle other = own(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process));
        BOOL ours = FALSE;
        if (other && IsProcessInJob(other.get(), job_.get(), &ours) && ours)
            ++n;
    });
    return n;
}

std::string Program::waitForWindows(int timeout, int settle)
{
    // The windows count as settled when nothing appeared, moved or changed its size for a while.
    const auto look = [this] {
        std::vector<long long> state;
        for (const HWND w : windows()) {
            const auto add = [&](HWND x) {
                RECT r{};
                GetWindowRect(x, &r);
                state.insert(state.end(), {static_cast<long long>(reinterpret_cast<LONG_PTR>(x)), r.left, r.top, r.right, r.bottom, IsWindowVisible(x)});
            };
            add(w);
            auto each = [](HWND x, LPARAM p) -> BOOL {
                (*reinterpret_cast<decltype(add)*>(p))(x);
                return TRUE;
            };
            EnumChildWindows(w, each, reinterpret_cast<LPARAM>(&add));
        }
        return state;
    };
    const ULONGLONG begin = GetTickCount64();
    ULONGLONG changed = begin, first = 0;
    auto last = look();
    for (;;) {
        Sleep(100);
        if (std::string problem = ended(); !problem.empty())
            return problem;
        auto now = look();
        const ULONGLONG time = GetTickCount64();
        if (now != last) {
            changed = time;
            last = std::move(now);
        }
        if (last.empty()) {
            if (time - begin > static_cast<ULONGLONG>(timeout))
                return "no window within " + std::to_string(timeout) + " ms";
            continue;
        }
        if (!first)
            first = changed = time;
        // A window that never rests is measured as it is.
        if (time - changed >= static_cast<ULONGLONG>(settle) || time - first >= static_cast<ULONGLONG>(settle) * 8)
            return {};
    }
}

std::string Program::capture(Snapshot& out)
{
    DeleteFileW(file_.c_str());     // what it saw before must not be taken for what it sees now
    ResetEvent(done_.get());
    SetEvent(go_.get());
    const HANDLE either[] = {done_.get(), process_.get()};
    const DWORD result = WaitForMultipleObjects(2, either, FALSE, 60000);
    if (result == WAIT_OBJECT_0 + 1)
        return ended();
    if (result != WAIT_OBJECT_0)
        return "the program did not answer within 60 seconds";
    // Another part of the program could have written something else there.
    std::error_code none;
    const auto size = std::filesystem::file_size(file_, none);
    if (none || !size)
        return "the program could not write into the folder for temporary files";
    if (size > 100'000'000)
        return "the snapshot is too large";
    std::ifstream in(std::filesystem::path(file_), std::ios::binary);
    text_.assign(std::istreambuf_iterator<char>(in), {});
    std::istringstream text(text_);
    std::string error;
    return readSnapshot(text, out, error) ? std::string() : error;
}
