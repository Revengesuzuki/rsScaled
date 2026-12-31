#include "picture.h"

#include "handle.h"

#include <dwmapi.h>
#include <wincodec.h>

#include <algorithm>
#include <exception>
#include <functional>
#include <memory>

namespace {

struct ReleaseLater {
    void operator()(IUnknown* p) const { p->Release(); }
};
template <class T> using Com = std::unique_ptr<T, ReleaseLater>;

// A memory bitmap that GDI draws into, and whose pixels can be read afterwards.
class Canvas {
public:
    Canvas(int width, int height) : width_(width), height_(height), dc_(CreateCompatibleDC(nullptr))
    {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits_, nullptr, 0);
        if (bitmap_)
            before_ = SelectObject(dc_, bitmap_);
    }
    ~Canvas()
    {
        if (bitmap_) {
            SelectObject(dc_, before_);
            DeleteObject(bitmap_);
        }
        DeleteDC(dc_);
    }
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    HDC dc() const { return dc_; }
    std::uint32_t* pixels() const { return static_cast<std::uint32_t*>(bits_); }

    Picture picture() const
    {
        GdiFlush();
        Picture p{width_, height_, {}};
        if (bits_)
            p.pixels.assign(pixels(), pixels() + static_cast<std::size_t>(width_) * height_);
        for (std::uint32_t& c : p.pixels)
            c &= 0xFFFFFF;
        return p;
    }

private:
    int width_, height_;
    HDC dc_;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ before_ = nullptr;
    void* bits_ = nullptr;
};

// The frame Windows reports is a few pixels wider than the one it shows. That part comes out black.
void whiteOutside(Picture& p, HWND window, const RECT& frame)
{
    RECT seen{};
    // For a window that Windows stretches the answer is in other pixels than everything else.
    if (GetAwarenessFromDpiAwarenessContext(GetWindowDpiAwarenessContext(window)) == DPI_AWARENESS_UNAWARE)
        return;
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof seen)))
        return;
    OffsetRect(&seen, -frame.left, -frame.top);
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x)
            if (x < seen.left || x >= seen.right || y < seen.top || y >= seen.bottom)
                p.pixels[static_cast<std::size_t>(y) * p.width + x] = 0xFFFFFF;
}

// The same picture may be kept several times while it is compared.
bool enoughMemory(ULONGLONG pixels)
{
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    return !GlobalMemoryStatusEx(&m) || pixels * sizeof(std::uint32_t) * 8 <= std::min(m.ullAvailPhys, m.ullAvailPageFile);
}

Picture photographHere(HWND window, std::size_t room)
{
    RECT r{};
    if (!GetWindowRect(window, &r) || r.right <= r.left || r.bottom <= r.top)
        return {};
    const ULONGLONG pixels = (1ULL * r.right - r.left) * (1ULL * r.bottom - r.top);
    if (pixels > room || !enoughMemory(pixels))
        return {};
    const Canvas canvas(r.right - r.left, r.bottom - r.top);
    constexpr UINT fullContent = 2;     // PW_RENDERFULLCONTENT
    if (!canvas.pixels())
        return {};
    if (PrintWindow(window, canvas.dc(), fullContent)) {
        Picture p = canvas.picture();
        if (std::adjacent_find(p.pixels.begin(), p.pixels.end(), std::not_equal_to<>()) != p.pixels.end()) {
            whiteOutside(p, window, r);
            return p;
        }
    }
    // Some programs answer with an empty picture. Then the screen has to do.
    const HDC screen = GetDC(nullptr);
    BitBlt(canvas.dc(), 0, 0, r.right - r.left, r.bottom - r.top, screen, r.left, r.top, SRCCOPY);
    ReleaseDC(nullptr, screen);
    return canvas.picture();
}

struct Job {
    HWND window;
    std::size_t room;
    Picture picture;
    std::exception_ptr problem;     // no memory
};

} // namespace

Picture photograph(HWND window, std::size_t room)
{
    // The program draws the picture itself, and one that hangs never does. So this happens on a thread nobody has to wait
    // for. It ends together with the program.
    if (IsHungAppWindow(window))
        return {};
    const auto job = std::make_shared<Job>(Job{window, room, {}, {}});
    auto argument = std::make_unique<std::shared_ptr<Job>>(job);
    const Handle thread = own(CreateThread(
        nullptr, 0,
        [](void* p) -> DWORD {
            const std::unique_ptr<std::shared_ptr<Job>> held(static_cast<std::shared_ptr<Job>*>(p));
            Job& j = **held;
            // A window that Windows stretches draws itself in its own, smaller size.
            SetThreadDpiAwarenessContext(GetWindowDpiAwarenessContext(j.window));
            try {
                j.picture = photographHere(j.window, j.room);
            } catch (...) {
                j.problem = std::current_exception();
            }
            return 0;
        },
        argument.get(), 0, nullptr));
    if (!thread)
        return {};
    static_cast<void>(argument.release());
    if (WaitForSingleObject(thread.get(), 10000) != WAIT_OBJECT_0)
        return {};
    if (job->problem)
        std::rethrow_exception(job->problem);
    return std::move(job->picture);
}

Picture Camera::take(HWND window, std::size_t most)
{
    if (GetTickCount64() - begin_ > 30000)
        return {};
    Picture p = photograph(window, std::min(room_, most));
    room_ -= p.pixels.size();
    return p;
}

Picture crop(const Picture& p, Rect r)
{
    r = intersect(r, {0, 0, p.width, p.height});
    Picture out{r.width(), r.height(), {}};
    out.pixels.reserve(static_cast<std::size_t>(out.width) * out.height);
    for (int y = r.top; y < r.bottom; ++y) {
        const auto row = p.pixels.begin() + static_cast<std::ptrdiff_t>(y) * p.width;
        out.pixels.insert(out.pixels.end(), row + r.left, row + r.right);
    }
    return out;
}

void outline(Picture& p, const Rect& r, std::uint32_t color)
{
    for (int t = 1; t <= 2; ++t) {
        for (int y = std::max(0, r.top - t); y < std::min(p.height, r.bottom + t); ++y)
            for (int x = std::max(0, r.left - t); x < std::min(p.width, r.right + t); ++x)
                if (y == r.top - t || y == r.bottom + t - 1 || x == r.left - t || x == r.right + t - 1)
                    p.pixels[static_cast<std::size_t>(y) * p.width + x] = color;
    }
}

Picture sideBySide(const Picture& left, const std::wstring& leftCaption, const Picture& right, const std::wstring& rightCaption)
{
    constexpr int gap = 12, caption = 24, least = 60;
    const int leftWidth = left.empty() ? 0 : std::max(left.width, least) + gap;
    const int width = gap + leftWidth + std::max(right.width, least) + gap;
    const int height = caption + std::max(left.height, right.height) + gap;
    const Canvas canvas(width, height);
    if (!canvas.pixels())
        return right;
    std::fill_n(canvas.pixels(), static_cast<std::size_t>(width) * height, 0xFFFFFFu);
    const auto place = [&](const Picture& p, const std::wstring& text, int x) {
        if (p.empty())
            return;
        RECT r{x, 0, x + std::max(p.width, least), caption};
        SetBkMode(canvas.dc(), TRANSPARENT);
        DrawTextW(canvas.dc(), text.c_str(), -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        GdiFlush();
        for (int y = 0; y < p.height; ++y)
            std::copy_n(p.pixels.begin() + static_cast<std::ptrdiff_t>(y) * p.width, p.width,
                canvas.pixels() + static_cast<std::ptrdiff_t>(caption + y) * width + x);
    };
    const HFONT font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI");
    const HGDIOBJ before = SelectObject(canvas.dc(), font);
    place(left, leftCaption, gap);
    place(right, rightCaption, gap + leftWidth);
    SelectObject(canvas.dc(), before);
    DeleteObject(font);
    return canvas.picture();
}

bool savePng(const Picture& p, const std::wstring& file)
{
    if (p.empty())
        return false;
    const bool initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    const auto write = [&] {
        IWICImagingFactory* f = nullptr;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, reinterpret_cast<void**>(&f))))
            return false;
        const Com<IWICImagingFactory> factory(f);
        IWICStream* s = nullptr;
        if (FAILED(factory->CreateStream(&s)))
            return false;
        const Com<IWICStream> stream(s);
        IWICBitmapEncoder* e = nullptr;
        if (FAILED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) || FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e)))
            return false;
        const Com<IWICBitmapEncoder> encoder(e);
        IWICBitmapFrameEncode* fr = nullptr;
        if (FAILED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache)) || FAILED(encoder->CreateNewFrame(&fr, nullptr)))
            return false;
        const Com<IWICBitmapFrameEncode> frame(fr);
        const UINT width = static_cast<UINT>(p.width), height = static_cast<UINT>(p.height);
        // PNG has no 32-bit format without transparency, so the pixels are packed to 24 bits.
        const UINT stride = width * 3;
        std::vector<BYTE> bytes;
        bytes.reserve(static_cast<std::size_t>(stride) * height);
        for (const std::uint32_t c : p.pixels) {
            bytes.push_back(static_cast<BYTE>(c));
            bytes.push_back(static_cast<BYTE>(c >> 8));
            bytes.push_back(static_cast<BYTE>(c >> 16));
        }
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        return SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(width, height)) && SUCCEEDED(frame->SetPixelFormat(&format))
            && IsEqualGUID(format, GUID_WICPixelFormat24bppBGR) && SUCCEEDED(frame->WritePixels(height, stride, static_cast<UINT>(bytes.size()), bytes.data()))
            && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    };
    const bool written = write();
    if (initialized)
        CoUninitialize();
    return written;
}
