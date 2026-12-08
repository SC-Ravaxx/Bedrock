// The overlay window: its procedure (drag, resize, paint), creating, placing and
// destroying it. What it draws is MinerGUI's (src/gui/Overlay.cpp).
#include "AppInternal.h"
#include "Lang.h"

namespace SCMiner {

// Overlay window procedure - draggable and resizable
LRESULT CALLBACK Application::OverlayProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);

            RECT rect;
            GetClientRect(hwnd, &rect);

            // Fill the background with the color key (turns transparent)
            HBRUSH bgBrush = CreateSolidBrush(RGB(0, 0, 0));
            FillRect(hdc, &rect, bgBrush);
            DeleteObject(bgBrush);

            // Cyan frame, 2px (matches the app theme, easy to grab)
            HPEN framePen = CreatePen(PS_SOLID, 2, RGB(56, 211, 255));
            HPEN oldPen = (HPEN)SelectObject(hdc, framePen);
            HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));

            Rectangle(hdc, 0, 0, rect.right, rect.bottom);

            // Label only when the region is large enough that the text does
            // not cover the content being aligned underneath
            if (rect.right >= 160 && rect.bottom >= 60) {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(56, 211, 255));
                HFONT font = CreateFontA(14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                         CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
                HFONT oldFont = (HFONT)SelectObject(hdc, font);
#ifdef _WIN32
                const std::wstring region = tr(L"SCAN REGION");
                TextOutW(hdc, 6, 4, region.c_str(), (int)region.size());
#else
                TextOutA(hdc, 6, 4, "SCAN REGION", 11);   // (the Linux shim draws narrow text only)
#endif
                SelectObject(hdc, oldFont);
                DeleteObject(font);
            }

            // Resize handle marker (bottom right)
            HBRUSH cornerBrush = CreateSolidBrush(RGB(255, 166, 87));
            const int cs = 10;
            RECT corner = {rect.right - cs, rect.bottom - cs, rect.right, rect.bottom};
            FillRect(hdc, &corner, cornerBrush);
            DeleteObject(cornerBrush);

            SelectObject(hdc, oldPen);
            SelectObject(hdc, oldBrush);
            DeleteObject(framePen);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_NCHITTEST: {
            // Enables dragging and resizing
            POINT pt = screenPointOf(lParam);
            ScreenToClient(hwnd, &pt);

            RECT rect;
            GetClientRect(hwnd, &rect);

            const int borderSize = 10;

            // Bottom right = resize both
            if (pt.x >= rect.right - borderSize && pt.y >= rect.bottom - borderSize) {
                return HTBOTTOMRIGHT;
            }
            // Right = resize width
            if (pt.x >= rect.right - borderSize) {
                return HTRIGHT;
            }
            // Bottom = resize height
            if (pt.y >= rect.bottom - borderSize) {
                return HTBOTTOM;
            }
            // Anywhere else = drag
            return HTCAPTION;
        }

        case WM_MOVE:
        case WM_SIZE: {
            // Report position/size back to the application
            if (g_appInstance) {
                RECT rect;
                GetWindowRect(hwnd, &rect);
                g_appInstance->onOverlayMoved(rect.left, rect.top,
                    rect.right - rect.left, rect.bottom - rect.top);
            }
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }

        case WM_DESTROY:
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void Application::onOverlayMoved(int x, int y, int w, int h) {
    signatureRegion_.x = x;
    signatureRegion_.y = y;
    signatureRegion_.width = w;
    signatureRegion_.height = h;

    // Update the GUI
    if (gui_) {
        gui_->setRegionValues(x, y, w, h);
    }

    // Persist the region
    saveRegionConfig();
}

void Application::createOverlayWindow(HINSTANCE hInstance) {
    // Register the window class
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = OverlayProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "SCMinerOverlay";
    wc.hbrBackground = nullptr;
    wc.hCursor = LoadCursor(nullptr, IDC_SIZEALL);
    RegisterClassExA(&wc);

    // Create the window - WITHOUT WS_EX_TRANSPARENT so mouse clicks work
    overlayHwnd_ = CreateWindowExA(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        "SCMinerOverlay",
        "Overlay",
        WS_POPUP,
        signatureRegion_.x, signatureRegion_.y,
        signatureRegion_.width, signatureRegion_.height,
        nullptr, nullptr, hInstance, nullptr
    );

    if (overlayHwnd_) {
        // Color-key transparency - black becomes see-through
        SetLayeredWindowAttributes(overlayHwnd_, RGB(0, 0, 0), 0, LWA_COLORKEY);
        ShowWindow(overlayHwnd_, SW_SHOW);
    }
}

void Application::updateOverlayPosition() {
    if (overlayHwnd_) {
        SetWindowPos(overlayHwnd_, HWND_TOPMOST,
            signatureRegion_.x, signatureRegion_.y,
            signatureRegion_.width, signatureRegion_.height,
            SWP_SHOWWINDOW);
        InvalidateRect(overlayHwnd_, nullptr, TRUE);
    }
}

void Application::destroyOverlay() {
    if (overlayHwnd_) {
        DestroyWindow(overlayHwnd_);
        overlayHwnd_ = nullptr;
    }
}

}  // namespace SCMiner
