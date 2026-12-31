#include "long_text.h"

#include "hook.h"

#include <cwchar>
#include <set>
#include <unordered_map>

namespace {

int g_percent = 0;
SRWLOCK g_lock = SRWLOCK_INIT;

struct Resource {
    bool dialog = false;
    bool done = false;
    std::vector<std::uint16_t> data;    // stays until the program ends, because the program keeps pointers to it
};
std::unordered_map<HRSRC, Resource> g_resources;
std::vector<LongerText> g_made;
std::set<std::wstring> g_known;

decltype(&FindResourceW) realFindResourceW;
decltype(&FindResourceExW) realFindResourceExW;
decltype(&FindResourceA) realFindResourceA;
decltype(&FindResourceExA) realFindResourceExA;
decltype(&FindResourceExW) realBaseFindResourceExW;
decltype(&LoadResource) realLoadResource;
decltype(&LoadResource) realBaseLoadResource;
decltype(&SizeofResource) realSizeofResource;
decltype(&SizeofResource) realBaseSizeofResource;

// What belongs to Windows is translated already. The program itself may be a part of Windows.
bool ofTheProgram(HMODULE module)
{
    if (!module || module == GetModuleHandleW(nullptr))
        return true;
    wchar_t path[MAX_PATH] = L"", windows[MAX_PATH] = L"";
    const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    const UINT folder = GetSystemWindowsDirectoryW(windows, MAX_PATH);
    return !length || !folder || length < folder || CompareStringOrdinal(path, static_cast<int>(folder), windows, static_cast<int>(folder), TRUE) != CSTR_EQUAL;
}

HRSRC noted(HMODULE module, HRSRC found, ULONG_PTR type)
{
    const DWORD error = GetLastError();
    if (found && (type == reinterpret_cast<ULONG_PTR>(RT_DIALOG) || type == reinterpret_cast<ULONG_PTR>(RT_STRING)) && ofTheProgram(module)) {
        AcquireSRWLockExclusive(&g_lock);
        g_resources[found].dialog = type == reinterpret_cast<ULONG_PTR>(RT_DIALOG);
        ReleaseSRWLockExclusive(&g_lock);
    }
    SetLastError(error);
    return found;
}

// The longer data, or null when the resource stays as it is
const std::vector<std::uint16_t>* replaced(HMODULE module, HRSRC which)
{
    static thread_local bool inside = false;    // the function of kernel32 may call the one of kernelbase
    if (inside)
        return nullptr;
    AcquireSRWLockShared(&g_lock);
    const auto it = g_resources.find(which);
    const bool ours = it != g_resources.end(), done = ours && it->second.done;
    ReleaseSRWLockShared(&g_lock);
    if (!ours)
        return nullptr;
    if (!done) {
        inside = true;
        const void* data = LockResource(realLoadResource(module, which));
        const DWORD size = realSizeofResource(module, which);
        inside = false;
        AcquireSRWLockExclusive(&g_lock);
        Resource& r = g_resources[which];
        if (!r.done && data) {
            const auto* words = static_cast<const std::uint16_t*>(data);
            std::vector<LongerText> changes;
            r.data = r.dialog ? longerDialog(words, size / 2, g_percent, changes) : longerStrings(words, size / 2, g_percent, changes);
            for (LongerText& t : changes)
                if (g_known.insert(t.before).second)
                    g_made.push_back(std::move(t));
        }
        r.done = true;
        ReleaseSRWLockExclusive(&g_lock);
    }
    AcquireSRWLockShared(&g_lock);
    const auto* data = &g_resources.find(which)->second.data;   // does not move when others are added
    ReleaseSRWLockShared(&g_lock);
    return data->empty() ? nullptr : data;
}

HRSRC WINAPI longFindResourceW(HMODULE m, LPCWSTR name, LPCWSTR type) { return noted(m, realFindResourceW(m, name, type), reinterpret_cast<ULONG_PTR>(type)); }
HRSRC WINAPI longFindResourceExW(HMODULE m, LPCWSTR type, LPCWSTR name, WORD l) { return noted(m, realFindResourceExW(m, type, name, l), reinterpret_cast<ULONG_PTR>(type)); }
HRSRC WINAPI longBaseFindResourceExW(HMODULE m, LPCWSTR type, LPCWSTR name, WORD l) { return noted(m, realBaseFindResourceExW(m, type, name, l), reinterpret_cast<ULONG_PTR>(type)); }
HRSRC WINAPI longFindResourceA(HMODULE m, LPCSTR name, LPCSTR type) { return noted(m, realFindResourceA(m, name, type), reinterpret_cast<ULONG_PTR>(type)); }
HRSRC WINAPI longFindResourceExA(HMODULE m, LPCSTR type, LPCSTR name, WORD l) { return noted(m, realFindResourceExA(m, type, name, l), reinterpret_cast<ULONG_PTR>(type)); }

template <decltype(&LoadResource)* real> HGLOBAL WINAPI longLoadResource(HMODULE m, HRSRC r)
{
    const auto* data = replaced(m, r);
    return data ? const_cast<std::uint16_t*>(data->data()) : (*real)(m, r);
}

template <decltype(&SizeofResource)* real> DWORD WINAPI longSizeofResource(HMODULE m, HRSRC r)
{
    const auto* data = replaced(m, r);
    return data ? static_cast<DWORD>(data->size() * 2) : (*real)(m, r);
}

} // namespace

void longerTexts(int percent)
{
    g_percent = percent;
    // LoadString and the functions for dialogs use those of kernelbase, programs use those of kernel32.
    hook(L"kernelbase", "LoadResource", &longLoadResource<&realBaseLoadResource>, realBaseLoadResource);
    hook(L"kernelbase", "SizeofResource", &longSizeofResource<&realBaseSizeofResource>, realBaseSizeofResource);
    hook(L"kernel32", "LoadResource", &longLoadResource<&realLoadResource>, realLoadResource);
    hook(L"kernel32", "SizeofResource", &longSizeofResource<&realSizeofResource>, realSizeofResource);
    hook(L"kernelbase", "FindResourceExW", &longBaseFindResourceExW, realBaseFindResourceExW);
    hook(L"kernel32", "FindResourceExW", &longFindResourceExW, realFindResourceExW);
    hook(L"kernel32", "FindResourceW", &longFindResourceW, realFindResourceW);
    hook(L"kernel32", "FindResourceA", &longFindResourceA, realFindResourceA);
    hook(L"kernel32", "FindResourceExA", &longFindResourceExA, realFindResourceExA);
}

std::vector<LongerText> madeLonger()
{
    AcquireSRWLockShared(&g_lock);
    auto made = g_made;
    ReleaseSRWLockShared(&g_lock);
    return made;
}
