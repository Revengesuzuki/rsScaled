#pragma once

#include <windows.h>

#include "MinHook.h"

// When MinHook cannot replace a function, "original" is that function itself, because others may call it all the same.
template <class F>
bool hookAt(void* target, F* replacement, F*& original)
{
    original = reinterpret_cast<F*>(target);
    return target && MH_CreateHook(target, reinterpret_cast<void*>(replacement), reinterpret_cast<void**>(&original)) == MH_OK
        && MH_EnableHook(target) == MH_OK;
}

inline void* exported(const wchar_t* module, const char* name)
{
    const HMODULE m = LoadLibraryExW(module, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);   // never one beside the program
    return m ? reinterpret_cast<void*>(GetProcAddress(m, name)) : nullptr;
}

// Replaces an exported function. A function this version of Windows does not have is left out.
template <class F>
bool hook(const wchar_t* module, const char* name, F* replacement, F*& original)
{
    return hookAt(exported(module, name), replacement, original);
}
