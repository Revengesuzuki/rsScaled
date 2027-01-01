#pragma once

#include <windows.h>

#include <cstdint>
#include <memory>

// Only 32 bits of it count. A program with 64 bits may see the others filled with ones where one with 32 bits has none.
inline std::uint64_t numberOf(HWND window) { return static_cast<std::uint32_t>(reinterpret_cast<ULONG_PTR>(window)); }

struct CloseHandleLater {
    void operator()(void* h) const { CloseHandle(h); }
};

// A null pointer or INVALID_HANDLE_VALUE both end up as null.
using Handle = std::unique_ptr<void, CloseHandleLater>;

inline Handle own(HANDLE h) { return Handle(h == INVALID_HANDLE_VALUE ? nullptr : h); }
