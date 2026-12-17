#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#pragma comment(lib, "dwmapi.lib")

#include <cstdlib>
#include <initializer_list>
#include <string>

using namespace std;

class ModernWindow
{
public:
    static constexpr LPCWSTR ClassName = L"ModernWindow";

    static void registerWindowClass(HINSTANCE hInst)
    {
        WNDCLASSEX wc = { 0 };
        wc.cbSize = sizeof(WNDCLASSEX);
        wc.hInstance = hInst;
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = windowProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOWFRAME);
        wc.lpszClassName = ClassName;
        RegisterClassEx(&wc);
    }

    ModernWindow()
        : hwnd_(NULL)
        , dragMoveArea_{ 0 }
        , snapLayoutsArea_{ 0 }
    {
    
    }

    bool create(HINSTANCE hinst, LPCWSTR title)
    {
        hwnd_ = CreateWindowEx(0, ClassName, title, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, hinst, nullptr);
        if (hwnd_)
        {
            SetWindowLongPtr(hwnd_, GWLP_USERDATA, (LONG_PTR)this); // bind this
            if (getWindowsVersion() >= WindowsVersion::Windows11)
            {
                // Keep WS_CAPTION from WS_OVERLAPPEDWINDOW for themed frame
                // painting. Removing it can let WM_NCPAINT draw a classic strip
                // over the client when a window moves back on screen.
                // WM_NCCALCSIZE below removes only the caption height.
                MARGINS margins = { 0,0,0,0 };
                DwmExtendFrameIntoClientArea(hwnd_, &margins);
            }
            else
            {
                // Windows 10
                SetWindowLongPtr(hwnd_, GWL_STYLE, WS_POPUP | WS_THICKFRAME | WS_MAXIMIZEBOX); // change style (after default pos and size or direct set pos and size)
                MARGINS margins = { 0,0,1,0 };
                DwmExtendFrameIntoClientArea(hwnd_, &margins);
            }
            SetWindowPos(hwnd_, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER | SWP_FRAMECHANGED);
        }
        return hwnd_ != NULL;
    }

    void show()
    {
        ShowWindow(hwnd_, SW_SHOWNORMAL);
        UpdateWindow(hwnd_);
    }

    // Run after the first paint, before any client repaint can hide a frame overwrite.
    int checkFrameRepaint() const
    {
        RECT client = {};
        if (getWindowsVersion() < WindowsVersion::Windows11 ||
            !GetClientRect(hwnd_, &client) || client.right < 32 || client.bottom < 7)
            return 2;

        // Sample below the outer edge and away from the rounded corners.
        const int x = client.right / 2;
        const COLORREF marker = RGB(27, 30, 36);
        auto checkPixels = [&](bool initialize) {
            HDC dc = GetDC(hwnd_);
            if (!dc)
                return 2;
            int result = 0;
            for (int y : { 1, 3, 6 })
            {
                if (initialize)
                    SetPixel(dc, x, y, marker);
                const COLORREF pixel = GetPixel(dc, x, y);
                if (pixel != marker)
                {
                    result = (initialize || pixel == CLR_INVALID) ? 2 : 1;
                    break;
                }
            }
            ReleaseDC(hwnd_, dc);
            return result;
        };

        if (checkPixels(true) != 0)
            return 2;
        SendMessage(hwnd_, WM_NCPAINT, 1, 0); // Repaint the entire frame.
        return checkPixels(false);
    }

    void update()
    {
        InvalidateRect(hwnd_, NULL, FALSE);
        UpdateWindow(hwnd_);
    }
    
private:
    static LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        auto self = (ModernWindow*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
        if (self && self->hwnd_ == hwnd)
            return self->thisWindowProc(msg, wParam, lParam); // dispatch this
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }

    LRESULT thisWindowProc(UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_WINDOWPOSCHANGED:
        {
            RECT window = { 0 };
            GetClientRect(hwnd_, &window);

            int width = window.right - window.left;
            constexpr int SnapAreaWidth = 100;
            constexpr int SnapAreaHeight = 50;
            constexpr int DragMoveAreaHeight = 50;

            dragMoveArea_.left = 0;
            dragMoveArea_.right = width - SnapAreaWidth;
            dragMoveArea_.top = 0;
            dragMoveArea_.bottom = DragMoveAreaHeight;

            snapLayoutsArea_.left = dragMoveArea_.right;
            snapLayoutsArea_.right = snapLayoutsArea_.left + SnapAreaWidth;
            snapLayoutsArea_.top = 0;
            snapLayoutsArea_.bottom = SnapAreaHeight;

            break;
        }
        case WM_GETMINMAXINFO:
        {
            RECT rect = getMonitorWorkRect(hwnd_, MONITOR_DEFAULTTONEAREST, RECT{ 0 });
            int width = rect.right - rect.left;
            int height = rect.bottom - rect.top;
            if (width && height)
            {
                MINMAXINFO* info = (MINMAXINFO*)lp;
                info->ptMaxPosition.x = 0;
                info->ptMaxPosition.y = 0;
                info->ptMaxSize.x = width;
                info->ptMaxSize.y = height;
            }
            return 0;
        }
        case WM_NCCALCSIZE:
        {
            if (wp)
            {
                NCCALCSIZE_PARAMS* params = (NCCALCSIZE_PARAMS*)lp;
                if (IsMaximized(hwnd_))
                {
                    // use monitor rect for maximized
                    params->rgrc[0] = getMonitorWorkRect(hwnd_, MONITOR_DEFAULTTONEAREST, params->rgrc[0]);
                    return 0;
                }

                RECT origin = params->rgrc[0]; // origin is borderless
                LRESULT defRet = DefWindowProc(hwnd_, msg, wp, lp);

                // restore top borderless
                if (getWindowsVersion() >= WindowsVersion::Windows11)
                    params->rgrc[0].top = origin.top;
                else
                    params->rgrc[0].top = origin.top + 1;

                return defRet;
            }
            break;
        }
        case WM_ACTIVATE:
        {
            update();
            break;
        }
        case WM_NCLBUTTONDOWN:
        {
            update();
            //fallthrough
        }
        case WM_NCLBUTTONUP:
        {
            if (wp == HTMAXBUTTON)
            {
                // translate to normal mouse button event (reject maximize button)
                POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
                ScreenToClient(hwnd_, &pt);
                SendMessage(hwnd_, msg == WM_NCLBUTTONDOWN ? WM_LBUTTONDOWN : WM_LBUTTONUP, MK_LBUTTON, MAKELPARAM(pt.x, pt.y));
                return 0;
            }
            break;
        }
        case WM_NCHITTEST:
        {
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            ScreenToClient(hwnd_, &pt);

            RECT window = { 0 };
            GetClientRect(hwnd_, &window);

            constexpr int borderWidth = 8; // TODO: dynamic get with GetSystemMetrics(SM_CXFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER)
            constexpr int borderHeight = 8; // TODO: dynamic get with GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYPADDEDBORDER)

            LRESULT defRet = DefWindowProc(hwnd_, msg, wp, lp);
            if (defRet == HTTOPLEFT || defRet == HTTOPRIGHT)
            {
                if (window.top + borderHeight < pt.y)
                    return defRet == HTTOPLEFT ? HTLEFT : HTRIGHT; // fix corner resize
                return defRet;
            }

            if (pt.y <= window.top + borderHeight && !IsMaximized(hwnd_))
            {
                if (pt.x <= window.left + borderWidth)
                    return HTTOPLEFT; // top-left resize
                if (window.right - borderWidth <= pt.x)
                    return HTTOPRIGHT; // top-right resize
                return HTTOP; // top resize
            }

            if (PtInRect(&dragMoveArea_, pt))
                return HTCAPTION; // title bar (drag move, double-click maximize)

            if (PtInRect(&snapLayoutsArea_, pt))
                return HTMAXBUTTON; // maximize button (hover snap-layous, click rejected by WM_NCLBUTTONUP)

            break;
        }
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd_, &ps);

            // fill title area background
            RECT titleArea = { 0, 0, snapLayoutsArea_.right, snapLayoutsArea_.bottom };
            HBRUSH bgBrush = (HBRUSH)(COLOR_WINDOWFRAME);
            FillRect(hdc, &titleArea, bgBrush);

            HPEN pen = CreatePen(PS_SOLID, 1, RGB(188, 188, 188));
            HGDIOBJ oldPen = SelectObject(hdc, pen);

            LOGFONT font = { 0 };
            font.lfHeight = 16;
            wcscpy_s(font.lfFaceName, 16, L"Times New Roman");
            HFONT hfont = CreateFontIndirect(&font);
            HGDIOBJ oldFont = SelectObject(hdc, hfont);
            
            DrawText(hdc, L"Drag move", -1, &dragMoveArea_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawText(hdc, L"Snap layouts", -1, &snapLayoutsArea_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            
            SelectObject(hdc, oldFont);
            SelectObject(hdc, oldPen);
            DeleteObject(pen);
            DeleteObject(hfont);

            EndPaint(hwnd_, &ps);
        }
        break;
        case WM_DESTROY:
            PostQuitMessage(0);
            break;
        }
        return DefWindowProc(hwnd_, msg, wp, lp);
    }

    static RECT getMonitorWorkRect(HWND hwnd, int defMon, RECT defRect)
    {
        HMONITOR monitor = MonitorFromWindow(hwnd, defMon);
        if (monitor)
        {
            MONITORINFO info = { 0 };
            info.cbSize = sizeof(MONITORINFO);
            if (GetMonitorInfo(monitor, &info))
                return info.rcWork;
        }
        return defRect;
    }

    static void debugPrint(LPCWSTR fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        WCHAR buf[512];
        int len = wvsprintf(buf, fmt, args);
        OutputDebugString(buf);
        va_end(args);
    }

    enum class WindowsVersion
    {
        Unknown,
        Windows7,
        Windows8,
        Windows8_1,
        Windows10,
        Windows11
    };

    static WindowsVersion getWindowsVersion()
    {
        static auto version = []()->WindowsVersion
            {
                int buildNumber = getWindowsBuildNumber();
                if (buildNumber >= 22000) return WindowsVersion::Windows11;  // Win11
                if (buildNumber >= 10240) return WindowsVersion::Windows10;  // Win10
                if (buildNumber >= 9600)  return WindowsVersion::Windows8_1; // Win8.1
                if (buildNumber >= 9200)  return WindowsVersion::Windows8;   // Win8
                if (buildNumber >= 7600)  return WindowsVersion::Windows7;   // Win7
                return WindowsVersion::Unknown;
            }();
        return version;
    }

    static int getWindowsBuildNumber()
    {
        HKEY hKey;
        WCHAR data[8];
        DWORD dataSize = sizeof(data);
        int buildNumber = 0;

        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &hKey) == ERROR_SUCCESS)
        {
            if (RegQueryValueExW(hKey, L"CurrentBuildNumber", NULL, NULL, (LPBYTE)data, &dataSize) == ERROR_SUCCESS)
                buildNumber = wcstol(data, nullptr, 10);
            RegCloseKey(hKey);
        }

        return buildNumber;
    }

private:
    HWND hwnd_;
    RECT dragMoveArea_;
    RECT snapLayoutsArea_;
};

int WINAPI wWinMain(HINSTANCE hInstance,
                     HINSTANCE hPrevInstance,
                     LPWSTR    lpCmdLine,
                     int       nCmdShow)
{
    ModernWindow::registerWindowClass(hInstance);
    ModernWindow window;
    if (!window.create(hInstance, L"ModernWindow DEMO"))
        return 2;
    window.show();
    if (__argc == 2 && wcscmp(__wargv[1], L"--check-frame") == 0)
        return window.checkFrameRepaint();

    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}
