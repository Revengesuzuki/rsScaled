#pragma once

#include <windows.h>

#include "MinHook.h"

// Replaces an exported function. A function this version of Windows does not have is left out.
template <class F>
bool hook(const wchar_t* module, const char* name, F* replacement, F*& original)
{
    const HMODULE m = LoadLibraryW(module);
    void* target = m ? reinterpret_cast<void*>(GetProcAddress(m, name)) : nullptr;
    if (!target)
        return false;
    return MH_CreateHook(target, reinterpret_cast<void*>(replacement), reinterpret_cast<void**>(&original)) == MH_OK
        && MH_EnableHook(target) == MH_OK;
}
