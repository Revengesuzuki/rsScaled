// Programs that answer late, pass wrong numbers or bring their own libraries. The probe must not break them.
#include "draw_watch.h"
#include "hook.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

int g_failed = 0;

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

// A window may answer after the probe has stopped waiting. Then it writes to a place that nobody else may use.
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

// A length that is larger than the text. Windows does not take that many letters, so it never looks at them.
void wrongLengths()
{
    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    const std::size_t page = system.dwPageSize;
    auto* const memory = static_cast<char*>(VirtualAlloc(nullptr, 2 * page, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD before = 0;
    VirtualProtect(memory + page, page, PAGE_NOACCESS, &before);
    auto* const text = reinterpret_cast<wchar_t*>(memory + page) - 4;
    std::memcpy(text, L"text", 4 * sizeof(wchar_t));    // without an end
    const HDC dc = GetDC(nullptr), dcMemory = CreateCompatibleDC(dc);
    for (const int n : {100000, INT_MAX}) {
        std::printf("a text of %d letters\n", n);
        TextOutW(dcMemory, 0, 0, text, n);
        ExtTextOutW(dcMemory, 0, 0, 0, nullptr, text, static_cast<UINT>(n), nullptr);
    }
    ExtTextOutW(dcMemory, 0, 0, 0, nullptr, text, 0xFFFFFFFF, nullptr);
    std::printf("done\n");
    DeleteDC(dcMemory);
    ReleaseDC(nullptr, dc);
    VirtualFree(memory, 0, MEM_RELEASE);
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

// The GDI+ that is watched is the one that the program uses, also when it brought its own.
void ownLibrary()
{
    CHECK(!GetModuleHandleW(L"gdiplus.dll"));
    wchar_t folder[MAX_PATH + 1] = L"", system[MAX_PATH + 1] = L"";
    GetTempPathW(MAX_PATH + 1, folder);
    GetSystemDirectoryW(system, MAX_PATH);
    const std::wstring place = std::wstring(folder) + L"rsscaled-" + std::to_wstring(GetCurrentProcessId()), file = place + L"\\gdiplus.dll";
    CreateDirectoryW(place.c_str(), nullptr);
    CHECK(CopyFileW((std::wstring(system) + L"\\gdiplus.dll").c_str(), file.c_str(), TRUE));
    const HMODULE own = LoadLibraryW(file.c_str());
    CHECK(own);
    if (own) {
        auto* const f = reinterpret_cast<unsigned char*>(reinterpret_cast<void*>(GetProcAddress(own, "GdipDrawString")));
        unsigned char start[8], now[8];
        std::memcpy(start, f, sizeof start);
        watchGdiPlus();
        std::memcpy(now, f, sizeof now);
        CHECK(std::memcmp(start, now, sizeof now) != 0);
        MH_DisableHook(MH_ALL_HOOKS);
        FreeLibrary(own);
    }
    DeleteFileW(file.c_str());
    RemoveDirectoryW(place.c_str());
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

} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string only = argc > 1 ? argv[1] : "";
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (only == "lengths-plain") {
        wrongLengths();
        return 0;
    }
    CHECK(MH_Initialize() == MH_OK);
    watchDrawing();
    const struct {
        const char* name;
        void (*test)();
    } tests[] = {{"paint", failedPaint}, {"hook", refusedHook}, {"late", lateAnswers}, {"own", ownLibrary}, {"lengths", wrongLengths}};
    for (const auto& t : tests)
        if (only.empty() || only == t.name)
            t.test();
    std::printf("%d wrong\n", g_failed);
    return g_failed != 0;
}
