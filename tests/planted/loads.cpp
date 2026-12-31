// An ordinary program that uses dwmapi.dll. It takes the one beside it, which shows that the test can fail.
#include <windows.h>
#include <dwmapi.h>

int main()
{
    RECT r{};
    DwmGetWindowAttribute(GetDesktopWindow(), DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r);
    return 0;
}
