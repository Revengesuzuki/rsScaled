// A library with the name of the one that has the common controls. It asks Windows for sizes at a scale that it names itself.
#include <windows.h>

// The answer goes through a variable, so that the call comes from here and not from the function that called this one.
extern "C" __declspec(dllexport) int metricFor(int index, UINT dpi)
{
    volatile int answer = GetSystemMetricsForDpi(index, dpi);
    return answer;
}

extern "C" __declspec(dllexport) LONG iconFontFor(UINT dpi)
{
    LOGFONTW font{};
    volatile BOOL good = SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, sizeof font, &font, 0, dpi);
    return good ? font.lfHeight : 0;
}
