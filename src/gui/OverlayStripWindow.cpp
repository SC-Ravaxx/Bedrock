// The overlay's strip of Bedrock's windows in a window of its own (OverlayStrip.h): topmost over the game with the
// overlay's opacity, never activated - a click from the game leaves the game in front with its keys -, beside the
// overlay's card or at a place of its own. What it draws, where it stands and what a click does are
// OverlayStripPaint.cpp's.
#include "GuiInternal.h"

namespace SCMiner {

namespace {

constexpr const wchar_t* STRIP_CLASS = L"BedrockOverlayStrip";

}  // namespace

LRESULT CALLBACK MinerGUI::StripProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handleStripMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// With the overlay: made the first time - layered at the overlay's opacity, topmost, out of the taskbar and Alt-Tab,
// never activated, owned by the main window and so above its card -, placed and shown without the keys; hidden with
// it. Pictures keep it off every screen, as the overlay.
void MinerGUI::showStripWindow(bool shown) {
    if (!shown) {
        if (strip_) ShowWindow(strip_, SW_HIDE);
        return;
    }
    if (!strip_) {
        static bool registered = false;
        if (!registered) {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = StripProc;
            wc.hInstance = hInstance_;
            wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
            wc.lpszClassName = STRIP_CLASS;
            registered = RegisterClassExW(&wc) != 0;
        }
        strip_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, STRIP_CLASS, L"",
                                 WS_POPUP, -32000, -32000, overlayStripPx(), stripWindowH(), hwnd_, nullptr,
                                 hInstance_, nullptr);
        if (!strip_) return;
    }
    SetLayeredWindowAttributes(strip_, 0, overlayAlpha(), LWA_ALPHA);
    keepOutOfCaptures();
    placeStripWindow();
    SetWindowPos(strip_, headless_ ? HWND_BOTTOM : HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    updateStripClickThrough();
    InvalidateRect(strip_, nullptr, FALSE);
}

LRESULT MinerGUI::handleStripMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintStripWindow(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;   // (painted whole)
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;   // what is in front stays there - the game, with its keys
        case WM_NCHITTEST:
            return HTCLIENT;   // never a caption: Windows' drag by it brings the window in front
        case WM_MOUSEMOVE:
            trackHover(hwnd, stripHover_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, stripHover_);
            return 0;
        case WM_LBUTTONDOWN:
            pressOverlayStrip((short)LOWORD(lParam), (short)HIWORD(lParam));
            return 0;
#ifdef _WIN32
        // Another screen's DPI: no new size - it is drawn at the overlay's scale, so it hands no DPI back and forth
        // (the hang of 19 Dec 2026) -; screens added, gone or resized: whole on its screen again, as it stands
        case WM_DPICHANGED:
        case WM_DISPLAYCHANGE:
            placeStripWindow();
            return 0;
#endif
        case WM_CLOSE:
            return 0;   // it goes with the overlay, not on its own
        case WM_DESTROY:
            if (hwnd == strip_) strip_ = nullptr;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// Drawn at the overlay's zoom as the overlay is (drawOverlayStrip), framed with it while Bedrock is in front
void MinerGUI::paintStripWindow(HWND hwnd, HDC hdc) {
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bitmap = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ was = SelectObject(memDC, bitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        g.ScaleTransform(overlayZoom_, overlayZoom_);
        const float w = rc.right / overlayZoom_, h = rc.bottom / overlayZoom_;
        drawOverlayStrip(g, w, h);
        drawOverlayFrame(g, w, h);
    }
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, was);
    DeleteObject(bitmap);
    DeleteDC(memDC);
}

}  // namespace SCMiner
