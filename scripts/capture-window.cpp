// Opens the Files tab of the running PicoTorrent, selects the last torrent and
// saves the window as a PNG. Compiled and started by take-screenshot.ts, not a
// part of PicoTorrent.

#include <cstdio>
#include <stdexcept>
#include <string>

#include <Windows.h>
#include <CommCtrl.h>
#include <dwmapi.h>
#include <gdiplus.h>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")

static const int FilesTab = 1;

// Of the picture, at the 100% scale. The width is the same in the README.
static const int PictureWidth = 640;
static const int PictureHeight = 400;

// Of the name column in the Files tab, at the 100% scale
static const int FileNameWidth = 220;

// PicoTorrent updates its lists every second
static const DWORD UpdateTime = 2000;

// The PNG encoder of GDI+
static const CLSID PngEncoder = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};

struct ChildSearch
{
    std::wstring className;
    HWND found;
};

static BOOL CALLBACK CheckChild(HWND window, LPARAM param)
{
    auto search = reinterpret_cast<ChildSearch*>(param);

    wchar_t name[256] = {0};
    GetClassNameW(window, name, ARRAYSIZE(name));

    if (search->className != name || !IsWindowVisible(window))
    {
        return TRUE;
    }

    search->found = window;
    return FALSE;
}

static HWND FindVisibleChild(HWND parent, std::wstring const& className)
{
    ChildSearch search = {className, nullptr};
    EnumChildWindows(parent, CheckChild, reinterpret_cast<LPARAM>(&search));

    if (search.found == nullptr)
    {
        throw std::runtime_error("The window has no torrent list, tabs or file list");
    }

    return search.found;
}

static int ScaleToWindow(HWND window, int size)
{
    return MulDiv(size, GetDpiForWindow(window), USER_DEFAULT_SCREEN_DPI);
}

// Without the invisible borders for resizing
static RECT GetVisibleRect(HWND window)
{
    RECT rect = {0};
    DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect));
    return rect;
}

static void ResizeWindow(HWND window)
{
    RECT outer;
    GetWindowRect(window, &outer);
    RECT inner = GetVisibleRect(window);

    int borderWidth = (outer.right - outer.left) - (inner.right - inner.left);
    int borderHeight = (outer.bottom - outer.top) - (inner.bottom - inner.top);

    SetWindowPos(
        window,
        nullptr,
        0,
        0,
        ScaleToWindow(window, PictureWidth) + borderWidth,
        ScaleToWindow(window, PictureHeight) + borderHeight,
        SWP_NOMOVE | SWP_NOZORDER);
}

static void SetUpWindow(HWND window)
{
    // The Overview tab has no list, so the only visible one is the torrent list
    HWND list = FindVisibleChild(window, L"wxDataView");
    HWND tabs = FindVisibleChild(window, L"_wx_SysTabCtl32");

    SetForegroundWindow(window);
    SendMessageW(tabs, TCM_SETCURFOCUS, FilesTab, 0);

    // The click gives the list the focus, End goes to the last row
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
    SendMessageW(list, WM_LBUTTONUP, 0, MAKELPARAM(10, 10));
    SendMessageW(list, WM_KEYDOWN, VK_END, KF_EXTENDED << 16);

    // A double click on the edge of a column fits its width to the names
    HWND header = FindVisibleChild(tabs, WC_HEADERW);
    int edge = ScaleToWindow(window, FileNameWidth);
    SendMessageW(header, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(edge, 10));
}

static void SaveWindow(HWND window, wchar_t const* target)
{
    RECT outer;
    GetWindowRect(window, &outer);
    RECT inner = GetVisibleRect(window);

    Gdiplus::Bitmap picture(outer.right - outer.left, outer.bottom - outer.top, PixelFormat24bppRGB);

    {
        Gdiplus::Graphics graphics(&picture);
        HDC dc = graphics.GetHDC();
        BOOL printed = PrintWindow(window, dc, PW_RENDERFULLCONTENT);
        graphics.ReleaseHDC(dc);

        if (!printed)
        {
            throw std::runtime_error("PrintWindow failed");
        }
    }

    // Cut the invisible borders
    Gdiplus::Bitmap visible(inner.right - inner.left, inner.bottom - inner.top, PixelFormat24bppRGB);
    Gdiplus::Graphics graphics(&visible);
    graphics.DrawImage(
        &picture,
        0,
        0,
        inner.left - outer.left,
        inner.top - outer.top,
        inner.right - inner.left,
        inner.bottom - inner.top,
        Gdiplus::UnitPixel);

    if (visible.Save(target, &PngEncoder) != Gdiplus::Ok)
    {
        throw std::runtime_error("Could not save the picture");
    }
}

static void CaptureWindow(wchar_t const* target)
{
    HWND window = FindWindowW(L"wxWindowNR", L"PicoTorrent");

    if (window == nullptr)
    {
        throw std::runtime_error("PicoTorrent has no window");
    }

    ResizeWindow(window);
    SetUpWindow(window);
    Sleep(UpdateTime);

    if (GetForegroundWindow() != window)
    {
        throw std::runtime_error("Another window became active");
    }

    SaveWindow(window, target);
}

int wmain(int argc, wchar_t* argv[])
{
    if (argc != 2)
    {
        std::fprintf(stderr, "Usage: capture-window <target.png>\n");
        return 1;
    }

    // Otherwise Windows gives sizes for the 100% scale
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);

    try
    {
        CaptureWindow(argv[1]);
    }
    catch (std::exception const& e)
    {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }

    Gdiplus::GdiplusShutdown(token);

    return 0;
}
