#include "press.h"

#include "handle.h"
#include "utf8.h"

#include <ole2.h>
#include <uiautomation.h>

#include <atomic>
#include <memory>

namespace {

template <class T> struct ReleaseLater {
    void operator()(T* p) const { p->Release(); }
};
template <class T> using Com = std::unique_ptr<T, ReleaseLater<T>>;

template <class T, class F> Com<T> get(F f)
{
    T* p = nullptr;
    f(&p);
    return Com<T>(p);
}

template <class T> Com<T> pattern(IUIAutomationElement& e, PATTERNID id)
{
    return get<T>([&](T** p) { e.GetCurrentPatternAs(id, __uuidof(T), reinterpret_cast<void**>(p)); });
}

Com<IUIAutomationCondition> named(IUIAutomation& a, const std::wstring& name)
{
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_BSTR;
    v.bstrVal = SysAllocStringLen(name.data(), static_cast<UINT>(name.size()));
    auto c = get<IUIAutomationCondition>([&](IUIAutomationCondition** p) { a.CreatePropertyConditionEx(UIA_NamePropertyId, v, PropertyConditionFlags_IgnoreCase, p); });
    VariantClear(&v);
    return c;
}

Com<IUIAutomationElement> find(IUIAutomation& a, unsigned long process, const std::wstring& name)
{
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_I4;
    v.lVal = static_cast<LONG>(process);
    const auto mine = get<IUIAutomationCondition>([&](IUIAutomationCondition** p) { a.CreatePropertyCondition(UIA_ProcessIdPropertyId, v, p); });
    const auto wanted = named(a, name);
    const auto root = get<IUIAutomationElement>([&](IUIAutomationElement** p) { a.GetRootElement(p); });
    if (!mine || !wanted || !root)
        return nullptr;
    const auto tops = get<IUIAutomationElementArray>([&](IUIAutomationElementArray** p) { root->FindAll(TreeScope_Children, mine.get(), p); });
    int n = 0;
    if (tops)
        tops->get_Length(&n);
    for (int i = 0; i < n; ++i) {
        const auto top = get<IUIAutomationElement>([&](IUIAutomationElement** p) { tops->GetElement(i, p); });
        if (!top)
            continue;
        if (auto e = get<IUIAutomationElement>([&](IUIAutomationElement** p) { top->FindFirst(TreeScope_Descendants, wanted.get(), p); }))
            return e;
    }
    return nullptr;
}

bool activate(IUIAutomationElement& e)
{
    if (const auto p = pattern<IUIAutomationInvokePattern>(e, UIA_InvokePatternId))
        return SUCCEEDED(p->Invoke());
    if (const auto p = pattern<IUIAutomationSelectionItemPattern>(e, UIA_SelectionItemPatternId))
        return SUCCEEDED(p->Select());
    if (const auto p = pattern<IUIAutomationTogglePattern>(e, UIA_TogglePatternId))
        return SUCCEEDED(p->Toggle());
    if (const auto p = pattern<IUIAutomationExpandCollapsePattern>(e, UIA_ExpandCollapsePatternId))
        return SUCCEEDED(p->Expand());
    if (const auto p = pattern<IUIAutomationLegacyIAccessiblePattern>(e, UIA_LegacyIAccessiblePatternId))
        return SUCCEEDED(p->DoDefaultAction());
    return false;
}

struct Job {
    unsigned long process;
    std::wstring name;
    std::atomic<int> stage{0};      // 0 looking, 1 found, 2 pressed, 3 not found, 4 cannot be pressed
};

} // namespace

std::string press(unsigned long process, const std::string& name)
{
    // Pressing a button that opens a dialog may not return before the dialog is closed,
    // so it happens on a thread nobody has to wait for.
    auto job = std::make_shared<Job>();
    job->process = process;
    job->name = fromUtf8(name);
    auto* argument = new std::shared_ptr<Job>(job);
    const Handle thread = own(CreateThread(
        nullptr, 0,
        [](void* p) -> DWORD {
            const std::unique_ptr<std::shared_ptr<Job>> held(static_cast<std::shared_ptr<Job>*>(p));
            Job& j = **held;
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            const auto a = get<IUIAutomation>([](IUIAutomation** out) {
                CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), reinterpret_cast<void**>(out));
            });
            const auto e = a ? find(*a, j.process, j.name) : nullptr;
            if (!e) {
                j.stage = 3;
                return 0;
            }
            j.stage = 1;
            j.stage = activate(*e) ? 2 : 4;
            return 0;
        },
        argument, 0, nullptr));
    if (!thread) {
        delete argument;
        return "\"" + name + "\" could not be pressed";
    }
    WaitForSingleObject(thread.get(), 10000);
    switch (job->stage) {
    case 0: return "looking for \"" + name + "\" took more than 10 seconds";
    case 1:
    case 2: return {};
    case 4: return "\"" + name + "\" cannot be pressed";
    default: return "there is no element named \"" + name + "\"";
    }
}
