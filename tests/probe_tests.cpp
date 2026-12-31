// Programs that answer late or pass wrong numbers. The probe must not break them.
#include "draw_watch.h"
#include "hook.h"
#include "utf8.h"

#include <windows.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

int g_failed = 0;
bool g_watched = false;     // with the probe
const bool g_wine = GetProcAddress(GetModuleHandleW(L"ntdll"), "wine_get_version") != nullptr;

void check(bool good, const char* what, int line)
{
    if (!good) {
        std::printf("probe_tests.cpp:%d: %s\n", line, what);
        ++g_failed;
    }
}
#define CHECK(x) check(x, #x, __LINE__)

UINT g_late = 0;        // the message that takes longer than the probe waits
HANDLE g_answered;

LRESULT CALLBACK slowProc(HWND w, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == g_late) {
        Sleep(1000);
        if (message == EM_GETRECT)
            *reinterpret_cast<RECT*>(lParam) = {1, 2, 3, 4};
        else
            std::fill_n(reinterpret_cast<wchar_t*>(lParam), wParam, L'x');
        SetEvent(g_answered);
        return message == EM_GETRECT ? 0 : static_cast<LRESULT>(wParam) - 1;
    }
    if (message == EM_GETRECT) {
        *reinterpret_cast<RECT*>(lParam) = {0, 0, 100, 20};
        return 0;
    }
    return DefWindowProcW(w, message, wParam, lParam);
}

DWORD WINAPI windowThread(void* out)
{
    WNDCLASSW c{};
    c.lpfnWndProc = slowProc;
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"Slow";
    RegisterClassW(&c);
    *static_cast<HWND*>(out) = CreateWindowExW(WS_EX_TOOLWINDOW, L"Slow", L"some text", WS_POPUP | WS_VISIBLE, 10, 10, 100, 20, nullptr, nullptr, c.hInstance, nullptr);
    SetEvent(g_answered);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0)
        DispatchMessageW(&m);
    return 0;
}

// Uses the stack and the heap again, as any program does, and tells whether somebody else wrote there.
#ifdef _MSC_VER
__declspec(noinline)
#else
__attribute__((noinline))
#endif
bool nobodyWrites()
{
    volatile unsigned char stack[8192];
    for (auto& b : stack)
        b = 0x5A;
    std::vector<std::vector<unsigned char>> heap;
    for (const std::size_t size : {std::size_t{16}, std::size_t{512}, std::size_t{514}, std::size_t{8002}})
        for (int i = 0; i < 300; ++i)
            heap.emplace_back(size, static_cast<unsigned char>(0x5A));
    const bool answered = WaitForSingleObject(g_answered, 5000) == WAIT_OBJECT_0;
    const bool stackSame = std::all_of(std::begin(stack), std::end(stack), [](unsigned char b) { return b == 0x5A; });
    const bool heapSame = std::all_of(heap.begin(), heap.end(), [](const auto& block) { return std::all_of(block.begin(), block.end(), [](unsigned char b) { return b == 0x5A; }); });
    if (!answered || !stackSame || !heapSame)
        std::printf("answered %d, stack the same %d, heap the same %d\n", answered, stackSame, heapSame);
    return answered && stackSame && heapSame;
}

// A window may answer after the probe has stopped waiting. The place for the answer has another use by then. For the messages that
// the probe sends, Windows copies the answer itself and drops one that is late.
void lateAnswers()
{
    g_answered = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HWND window = nullptr;
    CloseHandle(CreateThread(nullptr, 0, windowThread, &window, 0, nullptr));
    WaitForSingleObject(g_answered, 5000);
    for (const UINT message : {static_cast<UINT>(EM_GETRECT), static_cast<UINT>(WM_GETTEXT)}) {
        g_late = message;
        measureField(window);
        CHECK(nobodyWrites());
    }
    g_late = 0;
    forgetDrawing();
    measureField(window);
    CHECK(drawing().size() == 1);
    PostMessageW(window, WM_QUIT, 0, 0);
}

// A length that is larger than the text. For some numbers Windows gives up without reading the text, and then the probe must not
// read it either. Each call happens in a program of its own, because Windows does not survive all of them.
constexpr int lengthCases = 36;

void wrongLength(int which)
{
    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    const std::size_t page = system.dwPageSize;
    auto* const memory = static_cast<char*>(VirtualAlloc(nullptr, 2 * page, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD before = 0;
    VirtualProtect(memory + page, page, PAGE_NOACCESS, &before);
    auto* const text = reinterpret_cast<wchar_t*>(memory + page) - 4;
    std::memcpy(text, L"text", 4 * sizeof(wchar_t));    // without an end
    const auto* const narrow = reinterpret_cast<const char*>(text);
    const HDC dc = CreateCompatibleDC(nullptr);
    constexpr int lengths[] = {5000, 100000, INT_MAX, INT_MIN, -2, -1};
    const int n = lengths[which % 6];
    RECT r{0, 0, 100, 100};
    switch (which / 6) {
    case 0: TextOutW(dc, 0, 0, text, n); break;
    case 1: TextOutA(dc, 0, 0, narrow, n); break;
    case 2: ExtTextOutW(dc, 0, 0, 0, nullptr, text, static_cast<UINT>(n), nullptr); break;
    case 3: ExtTextOutA(dc, 0, 0, 0, nullptr, narrow, static_cast<UINT>(n), nullptr); break;
    case 4: DrawTextW(dc, text, n, &r, 0); break;
    default: DrawStateW(dc, nullptr, nullptr, reinterpret_cast<LPARAM>(text), static_cast<WPARAM>(n), 0, 0, 0, 0, DST_TEXT); break;
    }
}

LONG WINAPI endAtOnce(EXCEPTION_POINTERS* e)
{
    HMODULE module = nullptr;
    char path[MAX_PATH] = "";
    const void* const at = e->ExceptionRecord->ExceptionAddress;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(at), &module))
        GetModuleFileNameA(module, path, MAX_PATH);
    if (g_watched)
        std::printf("%08lx in %s+%llx\n", e->ExceptionRecord->ExceptionCode, path, static_cast<unsigned long long>(static_cast<const char*>(at) - reinterpret_cast<const char*>(module)));
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_EXECUTE_HANDLER;
}

bool survives(const char* how, int which)
{
    char path[MAX_PATH] = "";
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string command = '"' + std::string(path) + "\" " + how + ' ' + std::to_string(which);
    STARTUPINFOA start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION process{};
    if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
        return false;
    DWORD code = 1;
    if (WaitForSingleObject(process.hProcess, 5000) == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &code);
    else
        TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code == 0;
}

void wrongLengths()
{
    int without = 0;
    for (int i = 0; i < lengthCases; ++i)
        if (survives("length-plain", i)) {
            ++without;
            const bool good = survives("length", i);
            if (!good)
                std::printf("wrong length %d: only without the probe\n", i);
            CHECK(good);
        }
    std::printf("Windows survives %d of %d wrong lengths\n", without, lengthCases);
}

using Answer = int WINAPI();
Answer* realAnswer;
int WINAPI otherAnswer() { return 1; }

// Some functions are too short to be replaced. The caller gets the function itself, never a null pointer.
void refusedHook()
{
    auto* const code = static_cast<unsigned char*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    std::memset(code, 0x55, 64);
    code[0] = 0xC3;
    CHECK(!hookAt(code, &otherAnswer, realAnswer));
    CHECK(reinterpret_cast<void*>(realAnswer) == code);
}

// A window that is gone cannot be painted, so what is drawn after that is not a part of it.
void failedPaint()
{
    forgetDrawing();
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, L"Static", L"", WS_POPUP | WS_VISIBLE, 10, 40, 300, 60, nullptr, nullptr, nullptr, nullptr);
    const HWND gone = CreateWindowExW(0, L"Static", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    DestroyWindow(gone);
    PAINTSTRUCT p{};
    CHECK(!BeginPaint(gone, &p));
    const HDC dc = GetDC(window), memory = CreateCompatibleDC(dc);
    const HBITMAP bitmap = CreateCompatibleBitmap(dc, 300, 60);
    const HGDIOBJ before = SelectObject(memory, bitmap);
    TextOutW(memory, 5, 5, L"Page 14", 7);
    BitBlt(dc, 0, 0, 300, 60, memory, 0, 0, SRCCOPY);
    const auto drawn = drawing();
    CHECK(drawn.size() == 1 && drawn[0].window == window);
    SelectObject(memory, before);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(window, dc);
    DestroyWindow(window);
}

// Everything that a program can ask after a call, in one line each: the last error and the current position.
std::vector<std::string> traces()
{
    std::vector<std::string> list;
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, L"Static", L"", WS_POPUP | WS_VISIBLE, 10, 40, 300, 60, nullptr, nullptr, nullptr, nullptr);
    const HDC screen = GetDC(window), memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, 300, 60);
    const HGDIOBJ before = SelectObject(memory, bitmap);
    for (const wchar_t* name : {L"System", L"Tahoma", L"MS Sans Serif"})
        for (const HDC dc : {screen, memory}) {
            const HFONT font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, name);
            const HGDIOBJ old = SelectObject(dc, font);
            const auto trace = [&](const char* what, auto call) {
                for (const UINT align : {TA_LEFT, TA_UPDATECP}) {
                    SetTextAlign(dc, align);
                    MoveToEx(dc, 20, 10, nullptr);
                    SetLastError(12345);
                    call();
                    const DWORD error = GetLastError();
                    POINT at{};
                    GetCurrentPositionEx(dc, &at);
                    list.push_back(toUtf8(name) + (dc == memory ? ", bitmap, " : ", window, ") + what + (align ? ", moving" : "") + ": error "
                        + std::to_string(error) + " at " + std::to_string(at.x) + ',' + std::to_string(at.y));
                }
            };
            constexpr wchar_t text[] = L"Two words\nand \x4F60\x05D0 more";
            constexpr int n = static_cast<int>(std::size(text)) - 1;
            const RECT room{5, 5, 200, 50};
            RECT r = room;
            trace("DrawTextW", [&] { r = room; DrawTextW(dc, text, n, &r, DT_WORDBREAK); });
            trace("DrawTextA", [&] { r = room; DrawTextA(dc, "One", 3, &r, DT_SINGLELINE | DT_VCENTER); });
            trace("TextOutW", [&] { TextOutW(dc, 5, 5, text, n); });
            trace("TextOutA", [&] { TextOutA(dc, 5, 5, "One", 3); });
            trace("ExtTextOutW", [&] { ExtTextOutW(dc, 5, 5, ETO_CLIPPED, &room, text, n, nullptr); });
            trace("ExtTextOutA", [&] { ExtTextOutA(dc, 5, 5, 0, nullptr, "One", 3, nullptr); });
            trace("DrawStateW", [&] { DrawStateW(dc, nullptr, nullptr, reinterpret_cast<LPARAM>(L"O&ne"), 0, 5, 5, 0, 0, DST_PREFIXTEXT); });
            if (dc == memory)
                trace("BitBlt", [&] { BitBlt(screen, 0, 0, 300, 60, dc, 0, 0, SRCCOPY); });
            else
                trace("BeginPaint", [&] {
                    PAINTSTRUCT p{};
                    InvalidateRect(window, nullptr, FALSE);
                    BeginPaint(window, &p);
                    TextOutW(p.hdc, 5, 5, text, n);
                    EndPaint(window, &p);
                });
            SelectObject(dc, old);
            DeleteObject(font);
        }
    SelectObject(memory, before);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(window, screen);
    DestroyWindow(window);
    return list;
}

// A program may draw between a call that fails and the question why. The same program without the probe writes down what is right.
void sameTraces()
{
    char path[MAX_PATH] = "", folder[MAX_PATH] = "", file[MAX_PATH] = "";
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    GetTempPathA(MAX_PATH, folder);
    GetTempFileNameA(folder, "rss", 0, file);
    std::string command = '"' + std::string(path) + "\" traces-plain \"" + file + '"';
    STARTUPINFOA start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION process{};
    CHECK(CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process));
    WaitForSingleObject(process.hProcess, 30000);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    std::vector<std::string> right;
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);)
        right.push_back(line);
    in.close();
    DeleteFileA(file);
    const auto now = traces();
    CHECK(!right.empty() && right.size() == now.size());
    for (std::size_t i = 0; i < right.size() && i < now.size(); ++i)
        if (right[i] != now[i])
            std::printf("without the probe %s\n   with the probe %s\n", right[i].c_str(), now[i].c_str());
    CHECK(right == now);
}

// A program may count in units that are larger than a letter, or turn its text by a quarter. Then a line can be 0 units high.
void coarseUnits()
{
    const HDC dc = GetDC(nullptr), memory = CreateCompatibleDC(dc);
    const HBITMAP bitmap = CreateCompatibleBitmap(dc, 500, 500);
    const HGDIOBJ before = SelectObject(memory, bitmap);
    SetMapMode(memory, MM_ANISOTROPIC);
    int zero = 0;
    SetGraphicsMode(memory, GM_ADVANCED);
    for (const auto& [units, pixels, turned] : {std::tuple{1, 40, false}, {1, 100, false}, {300, 1, false}, {1, 1, true}})
        for (const HGDIOBJ font : {GetStockObject(SYSTEM_FONT), static_cast<HGDIOBJ>(CreateFontW(46, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Tahoma"))}) {
            SetWindowExtEx(memory, units, units, nullptr);
            SetViewportExtEx(memory, pixels, pixels, nullptr);
            const XFORM quarter{0, 1, -1, 0, 400, 0}, none{1, 0, 0, 1, 0, 0};
            SetWorldTransform(memory, turned ? &quarter : &none);
            const HGDIOBJ old = SelectObject(memory, font);
            TEXTMETRICW metrics{};
            GetTextMetricsW(memory, &metrics);
            zero += !metrics.tmHeight;
            for (const UINT flags : {DT_WORDBREAK, DT_WORDBREAK | DT_EDITCONTROL | DT_EXTERNALLEADING, DT_WORDBREAK | DT_NOCLIP}) {
                RECT r{40, 112, 326, 531};
                DrawTextW(memory, L"Two\nlines of it", -1, &r, flags);
            }
            SelectObject(memory, old);
            DeleteObject(font);
        }
    std::printf("%d fonts without a height\n", zero);
    SelectObject(memory, before);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, dc);
}

// Draws with numbers that no program should use, the same ones for the same seed.
void draw(unsigned seed)
{
    std::minstd_rand random(seed);
    const auto below = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
    const auto number = [&] {
        static constexpr int odd[] = {0, 1, -1, 7, 100, 599, 600, 32767, -32768, 1 << 20, INT_MAX, INT_MIN, INT_MAX - 1};
        return below(3) ? below(700) - 50 : odd[below(static_cast<int>(std::size(odd)))];
    };
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, L"Static", L"", WS_POPUP | WS_VISIBLE, 10, 40, 600, 300, nullptr, nullptr, nullptr, nullptr);
    const std::wstring some[] = {L"", L" ", L"&", L"&&", L"\r\n\r\n", L"\t\ta\tb", L"One line", L"Two\nlines of it", L"a&", L"\xD83D\xDE00 \xD83D", L"\x05D0\x05D1 1.",
        L"\x7EB8\x76D2\x5DF2\x6EE1\x7EB8\x76D2", std::wstring(300, L'W'), std::wstring(3999, L'i'), std::wstring(5000, L'a'), std::wstring(3, L'\0'), L"   a  b   "};
    for (int calls = 0; calls < 150; ++calls) {
        const bool painting = below(3) == 0;
        PAINTSTRUCT p{};
        InvalidateRect(window, nullptr, FALSE);
        const HDC screen = painting ? BeginPaint(window, &p) : GetDC(window);
        const HDC memory = CreateCompatibleDC(screen);
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, 1 + below(700), 1 + below(400));
        const HGDIOBJ oldBitmap = SelectObject(memory, bitmap);
        const HDC dc = below(2) ? memory : screen;
        const int saved = SaveDC(dc);
        LOGFONTW f{};
        f.lfHeight = below(4) ? -below(40) : number() % 200;
        f.lfWidth = below(8) ? 0 : below(50);
        f.lfEscapement = below(8) ? 0 : below(3600);
        lstrcpyW(f.lfFaceName, below(3) ? L"Tahoma" : below(2) ? L"System" : L"Symbol");
        const HFONT font = CreateFontIndirectW(&f);
        const HGDIOBJ oldFont = SelectObject(dc, font);
        if (!below(3)) {
            SetMapMode(dc, below(2) ? MM_ANISOTROPIC : MM_ISOTROPIC);
            SetWindowExtEx(dc, number() % 300 | 1, number() % 300 | 1, nullptr);
            SetViewportExtEx(dc, number() % 300 | 1, number() % 300 | 1, nullptr);
        } else if (!below(3)) {
            SetMapMode(dc, 1 + below(6));
        }
        if (!below(6)) {
            SetGraphicsMode(dc, GM_ADVANCED);
            const XFORM x{static_cast<float>(below(5) - 2), static_cast<float>(below(3) - 1), static_cast<float>(below(3) - 1), static_cast<float>(below(5) - 2), 3.5f, 1e6f};
            SetWorldTransform(dc, &x);
        }
        if (!below(5))
            SetLayout(dc, LAYOUT_RTL);
        SetTextAlign(dc, static_cast<UINT>(below(32)));
        std::wstring text = some[below(static_cast<int>(std::size(some)))];
        const std::string narrow(text.size(), static_cast<char>(0x80 + below(100)));
        int n = static_cast<int>(text.size());
        RECT r{number(), number(), number(), number()};
        const UINT flags = (random() << 8 ^ random()) & 0x3FFFF & ~static_cast<UINT>(DT_MODIFYSTRING) & (g_wine ? ~static_cast<UINT>(DT_END_ELLIPSIS | DT_PATH_ELLIPSIS | DT_WORD_ELLIPSIS) : ~0u);
        DRAWTEXTPARAMS params{sizeof params, below(300), number() % 1000, number() % 1000, 0};
        std::vector<INT> advance(static_cast<std::size_t>(n) * 2 + 2);
        for (INT& a : advance)
            a = below(20) ? below(30) - 3 : number();
        SIZE line{};
        GetTextExtentPoint32W(dc, L"x", 1, &line);
        const int kind = below(9);
        if (g_wine && kind < 3 && (line.cx < 2 || line.cy < 2))
            n = 0;      // DrawText of Wine never ends then
        switch (kind) {
        case 0: DrawTextW(dc, text.c_str(), n && below(2) ? -1 : n, &r, flags); break;
        case 1: DrawTextA(dc, narrow.c_str(), n, &r, flags); break;
        case 2: DrawTextExW(dc, text.data(), n, &r, flags, below(2) ? &params : nullptr); break;
        case 3: TextOutW(dc, number(), number(), text.c_str(), n); break;
        case 4: ExtTextOutW(dc, number(), number(), static_cast<UINT>(below(8)), below(2) ? &r : nullptr, text.c_str(), static_cast<UINT>(n), below(2) ? advance.data() : nullptr); break;
        case 5: ExtTextOutA(dc, number(), number(), static_cast<UINT>(below(8)), below(2) ? &r : nullptr, narrow.c_str(), static_cast<UINT>(n), below(2) ? advance.data() : nullptr); break;
        case 6: DrawStateW(dc, nullptr, nullptr, reinterpret_cast<LPARAM>(text.c_str()), 0, number(), number(), number(), number(), static_cast<UINT>(DST_TEXT + below(2))); break;
        case 7: BitBlt(screen, number(), number(), number(), number(), memory, number(), number(), SRCCOPY); break;
        default: TextOutA(dc, number(), number(), narrow.c_str(), n); break;
        }
        SelectObject(dc, oldFont);
        RestoreDC(dc, saved);
        DeleteObject(font);
        SelectObject(memory, oldBitmap);
        DeleteObject(bitmap);
        DeleteDC(memory);
        if (painting)
            EndPaint(window, &p);
        else
            ReleaseDC(window, screen);
    }
    DestroyWindow(window);
}

// What Windows survives has to work with the probe too.
void anything()
{
    int without = 0;
    constexpr int seeds = 20;
    for (int i = 1; i <= seeds; ++i)
        if (survives("draw-plain", i)) {
            ++without;
            const bool good = survives("draw", i);
            if (!good)
                std::printf("seed %d: only without the probe\n", i);
            CHECK(good);
        }
    std::printf("Windows survives %d of %d seeds\n", without, seeds);
    CHECK(without > 0);
}

} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string only = argc > 1 ? argv[1] : "";
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (argc > 2) {     // started by one of the tests
        SetUnhandledExceptionFilter(&endAtOnce);
        if (only == "traces-plain") {
            std::ofstream out(argv[2]);
            for (const std::string& line : traces())
                out << line << '\n';
            return 0;
        }
        const int number = std::atoi(argv[2]);
        if (!only.ends_with("-plain")) {
            MH_Initialize();
            watchDrawing();
            g_watched = true;
        }
        only.starts_with("length") ? wrongLength(number) : draw(static_cast<unsigned>(number));
        return 0;
    }
    CHECK(MH_Initialize() == MH_OK);
    watchDrawing();
    const struct {
        const char* name;
        void (*test)();
    } tests[] = {{"traces", sameTraces}, {"paint", failedPaint}, {"hook", refusedHook}, {"late", lateAnswers}, {"units", coarseUnits}, {"anything", anything}, {"lengths", wrongLengths}};
    for (const auto& t : tests)
        if (only.empty() || only == t.name)
            t.test();
    std::printf("%d wrong\n", g_failed);
    return g_failed != 0;
}
