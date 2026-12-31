// What rsscaled.exe and the probe agree on.
#pragma once

#include <string>

inline constexpr wchar_t outVariable[] = L"RSSCALED_OUT";
inline constexpr wchar_t dpiVariable[] = L"RSSCALED_DPI";
inline constexpr wchar_t longerVariable[] = L"RSSCALED_LONGER";

inline std::wstring eventName(const wchar_t* what, unsigned long process)
{
    return std::wstring(L"Local\\rsscaled-") + what + L'-' + std::to_wstring(process);
}
