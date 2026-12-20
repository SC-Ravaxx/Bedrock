// The Wallet window: the Wallet page (WalletPage.cpp) in a tool window of its own, which the overlay's strip opens -
// in overlay mode the main window is the overlay, and the page cannot show there. The page's drawing, clicks, wheel,
// live updates and Esc; the head the tool windows have. It shows the page's state (one Wallet, wherever it shows);
// what takes a click in it and its pointer are its own.
#include "GuiInternal.h"
#include "Lang.h"

#include <algorithm>
#include <utility>

namespace SCMiner {

namespace {

constexpr const wchar_t* WALLET_CLASS = L"BedrockWallet";

}  // namespace

bool MinerGUI::registerWalletClass(HINSTANCE instance, const WNDCLASSEXW& like) {
    UnregisterClassW(WALLET_CLASS, instance);
    WNDCLASSEXW wc = like;
    wc.lpfnWndProc = WalletProc;
    wc.lpszClassName = WALLET_CLASS;
    wc.hbrBackground = CreateSolidBrush(CR_BG);
    if (RegisterClassExW(&wc)) return true;
    std::cerr << "[GUI] RegisterClassEx (wallet) failed! Error: " << GetLastError() << std::endl;
    return false;
}

// As wide as the page beside the rail and as tall as the main window, no taller than its screen (ToolWindows.cpp)
bool MinerGUI::createWalletWindow() {
    if (walletWindow_) return true;
    const DWORD style = TOOL_STYLE | WS_CLIPCHILDREN;
    const SIZE size = toolWindowSize(style, WINDOW_WIDTH, WINDOW_HEIGHT, 0, workAreaOf(hwnd_));
    walletWindow_ = CreateWindowExW(0, WALLET_CLASS, tr(L"Bedrock · Wallet"), style, CW_USEDEFAULT, CW_USEDEFAULT,
                                    size.cx, size.cy, hwnd_, nullptr, hInstance_, nullptr);
    if (!walletWindow_) {
        std::cerr << "[GUI] wallet window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(walletWindow_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    addToolPage(walletWindow_, WINDOW_WIDTH, WINDOW_HEIGHT);
    placeWalletWindow();
    return true;
}

// To the right of the main window - the overlay - when its screen has room, else to its left
void MinerGUI::placeWalletWindow() {
    if (headless_) {
        SetWindowPos(walletWindow_, HWND_BOTTOM, -32000, -29000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main;
    GetWindowRect(hwnd_, &main);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const SIZE size = fittedToolSize(walletWindow_, mi.rcWork);
    const int w = size.cx, h = size.cy;
    int x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = main.left - w - scale(8);
    if (x < mi.rcWork.left) x = (int)mi.rcWork.left;
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(walletWindow_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

// Opened where shut, shut where open, as the Missions window's toggle: over the game without its keys
// (bringUpOverGame); on a fresh look where the page does not show the Wallet
void MinerGUI::toggleWalletWindow() {
    if (!walletWindow_ && !createWalletWindow()) return;
    walletWindowVisible_ = !walletWindowVisible_;
    if (walletWindowVisible_) {
        if (!walletPageUp()) walletFreshLook();
        placeWalletWindow();
        if (!bringUpOverGame(walletWindow_)) ShowWindow(walletWindow_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(walletWindow_, nullptr, TRUE);
    } else {
        ShowWindow(walletWindow_, SW_HIDE);
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);   // the strip's box shows it open or shut
}

void MinerGUI::walletWindowRepaint() {
    if (walletWindowUp()) InvalidateRect(walletWindow_, nullptr, FALSE);
}

void MinerGUI::walletShownAgain() {
    walletWindowRepaint();
    if (hwnd_ && walletPageUp()) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::walletWindowSwap() {
    std::swap(walletHits_, walletWindowHits_);
    std::swap(walletRowsAt_, walletWindowRowsAt_);
    std::swap(hoverMain_, hoverWallet_);
}

// The head as the tool windows have it, and under it the page as the main window draws it beside the rail
void MinerGUI::paintWalletWindow(HDC hdc) {
    const PageView paged = pageView(walletWindow_);
    const int cw = paged.width, ch = paged.pageH;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);
        drawWalletWindowHead(g);
        walletWindowSwap();
        drawWalletPage(g, cw, ch);
        walletWindowSwap();
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

// The amber square, the page's name as the rail has it, and what it shows
void MinerGUI::drawWalletWindowHead(Gdiplus::Graphics& g) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), accentBrush(COL_ACCENT);
    const float M = (float)scale(MARGIN);
    g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
    g.DrawString(tr(L"Wallet"), -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
    g.DrawString(tr(L"aUEC from Game Telemetry"), -1, &subFont, Gdiplus::PointF(M + scaleF(15), (float)scale(36)),
                 &dimBrush);
}

// Esc: the goal's picker shut first, then the open thing shown - a change's panel, BY ACTIVITY's row -, and with
// nothing open the window itself, as Esc shuts the Missions window
void MinerGUI::walletWindowEsc(HWND hwnd) {
    if (walletGoalPickerUp()) {
        walletGoalKey(hwnd, VK_ESCAPE);
    } else if (!closeWalletOpen()) {
        toggleWalletWindow();
        return;
    }
    walletShownAgain();
}

LRESULT CALLBACK MinerGUI::WalletProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->toolMessage(hwnd, uMsg, wParam, lParam, &MinerGUI::handleWalletMessage);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// What the main window does on the page (MinerGUI.cpp), in page coordinates (toolMessage): the pointer lights what
// it is on, a click and the wheel act as there, the goal's picker takes the keys while it is up
LRESULT MinerGUI::handleWalletMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintWalletWindow(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
            trackHover(hwnd, hoverWallet_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverWallet_);
            return 0;
        case WM_MOUSEWHEEL:
            // the page first, where the window is shorter than it; then what is under the balance
            if (scrollPage(hwnd, GET_WHEEL_DELTA_WPARAM(wParam))) return 0;
            scrollWallet(GET_WHEEL_DELTA_WPARAM(wParam));
            walletShownAgain();
            return 0;
        case WM_LBUTTONDOWN:
            walletWindowSwap();
            pressWallet(hwnd, (float)(short)LOWORD(lParam), (float)(short)HIWORD(lParam));
            walletWindowSwap();
            walletShownAgain();
            return 0;
        case WM_CHAR:
            // what is typed into the goal's picker (Enter and Esc are keys)
            if (!walletGoalPickerUp()) break;
            walletGoalChar(hwnd, (wchar_t)wParam);
            walletShownAgain();
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                walletWindowEsc(hwnd);
                return 0;
            }
            if (walletGoalPickerUp() && walletGoalKey(hwnd, wParam)) {
                walletShownAgain();
                return 0;
            }
            break;
        case WM_CLOSE:
            walletWindowVisible_ = false;
            ShowWindow(hwnd, SW_HIDE);
            if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);   // the strip's box
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void MinerGUI::walletWindowForShot(bool open) {
    if (open != walletWindowUp()) toggleWalletWindow();
}

void MinerGUI::paintWalletWindowTo(HDC hdc) {
    if (walletWindow_) paintWalletWindow(hdc);
}

}  // namespace SCMiner
