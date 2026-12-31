#include "long_text.h"

#include "hook.h"

#include <psapi.h>

#include <cwchar>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>

namespace {

int g_percent = 0;
SRWLOCK g_lock = SRWLOCK_INIT;

using Words = std::vector<std::uint16_t>;
std::unordered_map<HRSRC, bool> g_resources;            // those of the program with texts, and whether it is a dialog
// By what was there before, and not by the place in memory: when a program frees a library, the next one may get its place.
// Nothing is ever taken out, because the program keeps pointers to it.
std::map<std::pair<bool, Words>, Words> g_longer;
std::map<std::wstring, std::wstring> g_strings;         // for LoadString. The first letter of the longer one is its length, as in a resource
thread_local bool g_inside = false;                     // one of these functions may call another one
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
decltype(&LoadStringW) realLoadStringW;
decltype(&LoadStringW) realBaseLoadStringW;
decltype(&LoadStringA) realLoadStringA;
decltype(&LoadStringA) realBaseLoadStringA;

// Of a library that is loaded, or only opened as a file. Another form than the one of GetModuleFileName, "\\Device\\...".
std::wstring fileOf(HMODULE module)
{
    wchar_t path[1024] = L"";
    const auto base = reinterpret_cast<ULONG_PTR>(module) & ~static_cast<ULONG_PTR>(3);     // the last bits tell that it is only a file
    return {path, K32GetMappedFileNameW(GetCurrentProcess(), reinterpret_cast<void*>(base), path, 1024)};
}

// "...\\Windows\\", from the place of a library that is always there
std::wstring windowsFolder()
{
    std::wstring path = fileOf(GetModuleHandleW(L"kernel32.dll"));
    for (int i = 0; i < 2; ++i)
        path.resize(path.find_last_of(L'\\', path.empty() ? 0 : path.size() - 1) == std::wstring::npos ? 0 : path.find_last_of(L'\\', path.size() - 1));
    return path.empty() ? path : path + L'\\';
}

// What belongs to Windows is translated already. The program itself may be a part of Windows.
bool ofTheProgram(HMODULE module)
{
    if (!module || module == GetModuleHandleW(nullptr))
        return true;
    static const std::wstring windows = windowsFolder();
    const std::wstring path = fileOf(module);
    const int length = static_cast<int>(windows.size());
    return windows.empty() || path.size() < windows.size() || CompareStringOrdinal(path.c_str(), length, windows.c_str(), length, TRUE) != CSTR_EQUAL;
}

HRSRC noted(HMODULE module, HRSRC found, ULONG_PTR type)
{
    const DWORD error = GetLastError();
    if (found) {
        const bool dialog = type == reinterpret_cast<ULONG_PTR>(RT_DIALOG);
        const bool ours = (dialog || type == reinterpret_cast<ULONG_PTR>(RT_STRING)) && ofTheProgram(module);
        AcquireSRWLockShared(&g_lock);
        const auto it = g_resources.find(found);
        const bool right = it == g_resources.end() ? !ours : ours && it->second == dialog;
        ReleaseSRWLockShared(&g_lock);
        if (!right) {
            AcquireSRWLockExclusive(&g_lock);
            if (ours)
                g_resources[found] = dialog;
            else
                g_resources.erase(found);       // something else has its place now
            ReleaseSRWLockExclusive(&g_lock);
        }
    }
    SetLastError(error);
    return found;
}

// Needs the lock.
void remember(std::vector<LongerText>& changes)
{
    for (LongerText& t : changes)
        if (g_known.insert(t.before).second)
            g_made.push_back(std::move(t));
}

// The longer data, or null when the resource stays as it is
const Words* replaced(HMODULE module, HRSRC which)
{
    if (g_inside)
        return nullptr;
    AcquireSRWLockShared(&g_lock);
    const auto it = g_resources.find(which);
    const bool ours = it != g_resources.end(), dialog = ours && it->second;
    ReleaseSRWLockShared(&g_lock);
    if (!ours)
        return nullptr;
    const DWORD error = GetLastError();
    g_inside = true;
    const auto* words = static_cast<const std::uint16_t*>(LockResource(realLoadResource(module, which)));
    const DWORD size = realSizeofResource(module, which) / 2;
    g_inside = false;
    const Words* data = nullptr;
    if (words) {
        std::pair<bool, Words> key(dialog, Words(words, words + size));
        AcquireSRWLockExclusive(&g_lock);
        auto made = g_longer.find(key);
        if (made == g_longer.end()) {
            std::vector<LongerText> changes;
            Words longer = dialog ? longerDialog(words, size, g_percent, changes) : longerStrings(words, size, g_percent, changes);
            remember(changes);
            made = g_longer.emplace(std::move(key), std::move(longer)).first;
        }
        data = &made->second;
        ReleaseSRWLockExclusive(&g_lock);
    }
    SetLastError(error);
    return data && !data->empty() ? data : nullptr;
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

// LoadString finds the resource by itself in newer versions of Windows, without the functions above. Returns the longer text
// behind its length, or null when it stays as it is.
const std::wstring* longerString(HINSTANCE module, UINT id)
{
    if (g_inside || !ofTheProgram(module))
        return nullptr;
    const DWORD error = GetLastError();
    const wchar_t* start = nullptr;
    g_inside = true;
    const int length = realLoadStringW(module, id, reinterpret_cast<wchar_t*>(&start), 0);
    g_inside = false;
    const std::wstring* result = nullptr;
    if (start && length > 0) {
        std::wstring before(start, static_cast<std::size_t>(length));
        AcquireSRWLockExclusive(&g_lock);
        auto it = g_strings.find(before);
        if (it == g_strings.end()) {
            std::vector<LongerText> changes(1);
            changes[0].before = before;
            std::wstring longer;
            if (makeLonger(changes[0], g_percent)) {
                longer = static_cast<wchar_t>(changes[0].after.size()) + changes[0].after;
                remember(changes);
            }
            it = g_strings.emplace(std::move(before), std::move(longer)).first;
        }
        result = it->second.empty() ? nullptr : &it->second;
        ReleaseSRWLockExclusive(&g_lock);
    }
    SetLastError(error);
    return result;
}

template <decltype(&LoadStringW)* real> int WINAPI longLoadStringW(HINSTANCE m, UINT id, LPWSTR out, int room)
{
    const std::wstring* s = room >= 0 && out ? longerString(m, id) : nullptr;
    if (!s)
        return (*real)(m, id, out, room);
    const int length = static_cast<int>(s->size()) - 1;
    if (!room) {
        *reinterpret_cast<const wchar_t**>(out) = s->c_str() + 1;
        return length;
    }
    const int fits = length < room ? length : room - 1;
    std::wmemcpy(out, s->c_str() + 1, static_cast<std::size_t>(fits));
    out[fits] = 0;
    return fits;
}

template <decltype(&LoadStringA)* real> int WINAPI longLoadStringA(HINSTANCE m, UINT id, LPSTR out, int room)
{
    const std::wstring* s = room > 0 && out ? longerString(m, id) : nullptr;
    if (!s)
        return (*real)(m, id, out, room);
    int letters = static_cast<int>(s->size()) - 1, bytes = 0;
    while (letters && (bytes = WideCharToMultiByte(CP_ACP, 0, s->c_str() + 1, letters, nullptr, 0, nullptr, nullptr)) >= room)
        --letters;
    bytes = letters ? WideCharToMultiByte(CP_ACP, 0, s->c_str() + 1, letters, out, room, nullptr, nullptr) : 0;
    out[bytes] = 0;
    return bytes;
}

} // namespace

void longerTexts(int percent)
{
    g_percent = percent;
    // The functions for dialogs use those of kernelbase, programs use those of kernel32 and user32.
    hook(L"kernelbase", "LoadStringW", &longLoadStringW<&realBaseLoadStringW>, realBaseLoadStringW);
    hook(L"kernelbase", "LoadStringA", &longLoadStringA<&realBaseLoadStringA>, realBaseLoadStringA);
    hook(L"user32", "LoadStringW", &longLoadStringW<&realLoadStringW>, realLoadStringW);
    hook(L"user32", "LoadStringA", &longLoadStringA<&realLoadStringA>, realLoadStringA);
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
