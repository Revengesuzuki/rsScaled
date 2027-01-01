// Shows what UI Automation tells about the elements of a program. elements.exe program.exe [arguments]
#include "handle.h"
#include "utf8.h"

#include <ole2.h>
#include <uiautomation.h>

#include <cstdio>
#include <string>

namespace {

IUIAutomation* g_automation;
IUIAutomationTreeWalker* g_walker;

std::string text(BSTR s)
{
    std::string out = s ? toUtf8(std::wstring(s, SysStringLen(s))) : std::string();
    SysFreeString(s);
    for (char& c : out)
        if (static_cast<unsigned char>(c) < ' ')
            c = ' ';
    return out.substr(0, 70);
}

void lines(IUIAutomationTextRange* range, const char* what)
{
    SAFEARRAY* rects = nullptr;
    if (!range || FAILED(range->GetBoundingRectangles(&rects)) || !rects)
        return;
    LONG last = -1;
    SafeArrayGetUBound(rects, 1, &last);
    std::printf(" %s", what);
    for (LONG i = 0; i + 3 <= last && i < 24; i += 4) {
        double v[4] = {};
        for (LONG k = 0; k < 4; ++k) {
            LONG at = i + k;
            SafeArrayGetElement(rects, &at, &v[k]);
        }
        std::printf(" [%.1f %.1f %.1fx%.1f]", v[0], v[1], v[2], v[3]);
    }
    SafeArrayDestroy(rects);
}

void show(IUIAutomationElement* e, int depth)
{
    BSTR name = nullptr, cls = nullptr, type = nullptr;
    RECT r{};
    BOOL off = FALSE;
    e->get_CurrentName(&name);
    e->get_CurrentClassName(&cls);
    e->get_CurrentLocalizedControlType(&type);
    e->get_CurrentBoundingRectangle(&r);
    e->get_CurrentIsOffscreen(&off);
    std::printf("%*s%s %s \"%s\" [%ld %ld %ldx%ld]%s", depth * 2, "", text(type).c_str(), text(cls).c_str(), text(name).c_str(), r.left, r.top,
        r.right - r.left, r.bottom - r.top, off ? " offscreen" : "");
    IUIAutomationTextPattern* pattern = nullptr;
    e->GetCurrentPatternAs(UIA_TextPatternId, __uuidof(IUIAutomationTextPattern), reinterpret_cast<void**>(&pattern));
    if (pattern) {
        IUIAutomationTextRange* all = nullptr;
        pattern->get_DocumentRange(&all);
        lines(all, "text");
        if (all)
            all->Release();
        pattern->Release();
    }
    std::printf("\n");
    IUIAutomationElement* child = nullptr;
    g_walker->GetFirstChildElement(e, &child);
    for (int n = 0; child && n < 200 && depth < 12; ++n) {
        show(child, depth + 1);
        IUIAutomationElement* next = nullptr;
        g_walker->GetNextSiblingElement(child, &next);
        child->Release();
        child = next;
    }
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2)
        return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::wstring command;
    for (int i = 1; i < argc; ++i)
        command += (i > 1 ? L" \"" : L"\"") + std::wstring(argv[i]) + L'"';
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &info))
        return 2;
    const Handle process = own(info.hProcess), thread = own(info.hThread);
    Sleep(8000);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), reinterpret_cast<void**>(&g_automation))))
        return 2;
    g_automation->get_RawViewWalker(&g_walker);
    std::pair<DWORD, int> found{info.dwProcessId, 0};
    EnumWindows(
        [](HWND w, LPARAM p) -> BOOL {
            auto& f = *reinterpret_cast<std::pair<DWORD, int>*>(p);
            DWORD id = 0;
            GetWindowThreadProcessId(w, &id);
            IUIAutomationElement* e = nullptr;
            if (id == f.first && IsWindowVisible(w) && SUCCEEDED(g_automation->ElementFromHandle(w, &e)) && e) {
                std::printf("window at %u DPI\n", GetDpiForWindow(w));
                show(e, 0);
                e->Release();
                ++f.second;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    TerminateProcess(process.get(), 0);
    return found.second ? 0 : 1;
}
