#include "program.h"

#include "names.h"
#include "utf8.h"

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

Program::Program() : job_(own(CreateJobObjectW(nullptr, nullptr)))
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job_.get(), JobObjectExtendedLimitInformation, &limits, sizeof limits);
}

Program::~Program()
{
    TerminateJobObject(job_.get(), 0);
    if (process_)
        WaitForSingleObject(process_.get(), 5000);
    if (!file_.empty()) {
        DeleteFileW(file_.c_str());
        DeleteFileW((file_ + L".crash").c_str());
    }
}

std::string Program::start(const std::string& program, const std::vector<std::string>& arguments, int dpi)
{
    std::wstring folder(MAX_PATH + 1, L'\0');
    folder.resize(GetTempPathW(static_cast<DWORD>(folder.size()), folder.data()));
    file_ = folder + L"rsscaled-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".tsv";

    std::wstring command = quote(fromUtf8(program));
    for (const std::string& a : arguments)
        command += L' ' + quote(fromUtf8(a));

    // The probe reads these and removes them again.
    SetEnvironmentVariableW(outVariable, file_.c_str());
    SetEnvironmentVariableW(dpiVariable, dpi ? std::to_wstring(dpi).c_str() : nullptr);
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION info{};
    const BOOL created = CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &startup, &info);
    const DWORD error = GetLastError();
    SetEnvironmentVariableW(outVariable, nullptr);
    SetEnvironmentVariableW(dpiVariable, nullptr);
    if (!created) {
        if (error == ERROR_ELEVATION_REQUIRED)
            return "the program asks for administrator rights, which is not supported";
        return "the program did not start: " + systemError(error);
    }
    process_ = own(info.hProcess);
    thread_ = own(info.hThread);
    id_ = info.dwProcessId;
    if (!AssignProcessToJobObject(job_.get(), process_.get())) {
        TerminateProcess(process_.get(), 0);
        return "the program could not be put into a job: " + systemError(GetLastError());
    }
    BOOL is32 = FALSE;
    if (IsWow64Process(process_.get(), &is32) && is32)
        return "32-bit programs are not supported";

    go_ = own(CreateEventW(nullptr, FALSE, FALSE, eventName(L"go", id_).c_str()));
    done_ = own(CreateEventW(nullptr, FALSE, FALSE, eventName(L"done", id_).c_str()));
    ready_ = own(CreateEventW(nullptr, FALSE, FALSE, eventName(L"ready", id_).c_str()));
    return inject();
}

// The first thread loads the probe itself, after Windows has set up the process and before the program runs.
// Loading it from another thread would make that one the first, and some runtimes do not survive this.
std::string Program::inject()
{
    const std::wstring probe = (ownFolder() / L"rsscaled-probe.dll").wstring();
    if (GetFileAttributesW(probe.c_str()) == INVALID_FILE_ATTRIBUTES)
        return "rsscaled-probe.dll is missing, it belongs next to rsscaled.exe";
    const std::size_t size = (probe.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process_.get(), nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    const auto load = reinterpret_cast<PAPCFUNC>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32"), "LoadLibraryW")));
    if (!remote || !WriteProcessMemory(process_.get(), remote, probe.c_str(), size, nullptr)
        || !QueueUserAPC(load, thread_.get(), reinterpret_cast<ULONG_PTR>(remote)))
        return "the probe could not be loaded: " + systemError(GetLastError());
    ResumeThread(thread_.get());
    const HANDLE either[] = {ready_.get(), process_.get()};
    const DWORD result = WaitForMultipleObjects(2, either, FALSE, 20000);
    if (result == WAIT_OBJECT_0 + 1)
        return ended();
    return result == WAIT_OBJECT_0 ? std::string() : "the program did not accept the probe";
}

std::string Program::ended() const
{
    if (WaitForSingleObject(process_.get(), 0) != WAIT_OBJECT_0)
        return {};
    DWORD code = 0;
    GetExitCodeProcess(process_.get(), &code);
    std::ostringstream s;
    s << "the program ended by itself with code " << static_cast<long>(code);
    if (code >= 0xC0000000) {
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
                return "no window within " + std::to_string(timeout / 1000) + " seconds";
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
    ResetEvent(done_.get());
    SetEvent(go_.get());
    const HANDLE either[] = {done_.get(), process_.get()};
    const DWORD result = WaitForMultipleObjects(2, either, FALSE, 60000);
    if (result == WAIT_OBJECT_0 + 1)
        return ended();
    if (result != WAIT_OBJECT_0)
        return "the program did not answer within 60 seconds";
    std::ifstream in(std::filesystem::path(file_), std::ios::binary);
    text_.assign(std::istreambuf_iterator<char>(in), {});
    std::istringstream text(text_);
    std::string error;
    return readSnapshot(text, out, error) ? std::string() : error;
}
