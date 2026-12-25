#pragma once

#include <windows.h>

#include <memory>

struct CloseHandleLater {
    void operator()(void* h) const { CloseHandle(h); }
};

// A null pointer or INVALID_HANDLE_VALUE both end up as null.
using Handle = std::unique_ptr<void, CloseHandleLater>;

inline Handle own(HANDLE h) { return Handle(h == INVALID_HANDLE_VALUE ? nullptr : h); }
