#include "inside.h"

#include "automation.h"
#include "handle.h"
#include "utf8.h"

#include <algorithm>
#include <atomic>

namespace {

std::string taken(BSTR s)
{
    // Nobody reads more than that in a report, and the rules only compare.
    std::string out = s ? toUtf8(std::wstring(s, std::min<UINT>(SysStringLen(s), 1000))) : std::string();
    SysFreeString(s);
    return out;
}

bool isTrue(IUIAutomationElement& e, PROPERTYID id)
{
    VARIANT v;
    VariantInit(&v);
    const bool yes = SUCCEEDED(e.GetCachedPropertyValue(id, &v)) && v.vt == VT_BOOL && v.boolVal;
    VariantClear(&v);
    return yes;
}

void walk(IUIAutomationElement& e, int parent, int depth, std::vector<Element>& out)
{
    const auto children = get<IUIAutomationElementArray>([&](IUIAutomationElementArray** p) { e.GetCachedChildren(p); });
    int n = 0;
    if (!children || FAILED(children->get_Length(&n)) || depth > deepestElement + 1)
        return;
    for (int i = 0; i < n && out.size() < mostElements; ++i) {
        const auto child = get<IUIAutomationElement>([&](IUIAutomationElement** p) { children->GetElement(i, p); });
        UIA_HWND own = nullptr;
        if (!child || (SUCCEEDED(child->get_CachedNativeWindowHandle(&own)) && own))    // the probe has seen that one
            continue;
        Element made;
        made.parent = parent;
        CONTROLTYPEID type = 0;
        child->get_CachedControlType(&type);
        made.type = type;
        BOOL offscreen = FALSE;
        child->get_CachedIsOffscreen(&offscreen);
        made.offscreen = offscreen;
        RECT r{};
        child->get_CachedBoundingRectangle(&r);
        const auto side = [](LONG n) { return static_cast<int>(std::clamp(n, -1'000'000L, 1'000'000L)); };     // as when a file is read
        made.where = {side(r.left), side(r.top), side(r.right), side(r.bottom)};
        BSTR s = nullptr;
        child->get_CachedAutomationId(&s);
        made.id = taken(s);
        // What somebody typed is nobody's business.
        if (type != UIA_EditControlTypeId && type != UIA_DocumentControlTypeId) {
            s = nullptr;
            child->get_CachedName(&s);
            made.text = taken(s);
        }
        const int at = static_cast<int>(out.size());
        out.push_back(std::move(made));
        // Some hide the scroll bars, and others have more elements in front of them than are read here. What scrolls must not
        // seem to be cut off, so this stands for them.
        if (isTrue(*child, UIA_ScrollVerticallyScrollablePropertyId) || isTrue(*child, UIA_ScrollHorizontallyScrollablePropertyId))
            out.push_back({at, UIA_ScrollBarControlTypeId, true, {}, {}, {}});
        if (!closedElement(type))       // nobody looks into a list or a table, which can have thousands of them
            walk(*child, at, depth + 1, out);
    }
}

struct Job {
    HWND window;
    std::vector<Element> found;
    std::atomic<bool> good{false};
};

void look(Job& job)
{
    const auto a = get<IUIAutomation>([](IUIAutomation** p) {
        CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), reinterpret_cast<void**>(p));
    });
    if (!a)
        return;
    const auto request = get<IUIAutomationCacheRequest>([&](IUIAutomationCacheRequest** p) { a->CreateCacheRequest(p); });
    const auto all = get<IUIAutomationCondition>([&](IUIAutomationCondition** p) { a->get_RawViewCondition(p); });
    if (!request || !all)
        return;
    for (const PROPERTYID id : {UIA_ControlTypePropertyId, UIA_IsOffscreenPropertyId, UIA_BoundingRectanglePropertyId, UIA_AutomationIdPropertyId,
             UIA_NamePropertyId, UIA_NativeWindowHandlePropertyId, UIA_ScrollVerticallyScrollablePropertyId, UIA_ScrollHorizontallyScrollablePropertyId})
        request->AddProperty(id);
    request->put_TreeScope(static_cast<TreeScope>(7));      // the element and all below it, whose name is spelled in two ways
    request->put_TreeFilter(all.get());
    request->put_AutomationElementMode(AutomationElementMode_None);
    const auto top = get<IUIAutomationElement>([&](IUIAutomationElement** p) { a->ElementFromHandleBuildCache(job.window, request.get(), p); });
    if (!top)
        return;
    walk(*top, -1, 0, job.found);
    job.good = true;
}

} // namespace

std::string elementsIn(HWND window, std::vector<Element>& out)
{
    // The program answers on the thread of its window, which may never do that. So nobody waits for this thread longer than that.
    auto job = std::make_shared<Job>();
    job->window = window;
    auto* argument = new std::shared_ptr<Job>(job);
    const Handle thread = own(CreateThread(
        nullptr, 0,
        [](void* p) -> DWORD {
            const std::unique_ptr<std::shared_ptr<Job>> held(static_cast<std::shared_ptr<Job>*>(p));
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            look(**held);
            return 0;
        },
        argument, 0, nullptr));
    if (!thread) {
        delete argument;
        return "its elements could not be read";
    }
    if (WaitForSingleObject(thread.get(), 20000) != WAIT_OBJECT_0)
        return "reading its elements took more than 20 seconds";
    if (!job->good)
        return "its elements could not be read";
    out = std::move(job->found);
    return {};
}
