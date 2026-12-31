// UI Automation without having to release anything by hand
#pragma once

#include <windows.h>

#include <ole2.h>
#include <uiautomation.h>

#include <memory>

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
