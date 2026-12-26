// Tool windows on any screen. Blueprints, Ore Finder, Refinery, Missions,
// Settings and the news open no taller than the work area of their screen
// and take a new height by an edge (never a new width); a window shorter than
// the page it draws scrolls the page under a bar along its right edge, the
// figures in PageScroll.h. Every one of their procedures hands its messages
// through toolMessage, which keeps the bar and turns the pointer's window
// coordinates into page coordinates: painters and hit lists stay in page
// coordinates throughout.
#include "GuiInternal.h"
#include "PageScroll.h"

namespace SCMiner {

using namespace gui_detail;

namespace {

// The strip along the right edge that takes the bar's clicks, inside the
// margin every page keeps clear (MARGIN, 16)
constexpr int BAR_STRIP = 14;
constexpr int BAR_INSET = 4;         // the bar off the window's edges
constexpr float BAR_THIN = 3.0f;     // as the Ore Finder's list of places has it...
constexpr float BAR_WIDE = 6.0f;     // ...and wider under the pointer, to be taken hold of
constexpr int THUMB_LEAST = 28;      // the Ore Finder's least thumb, too
// A wheel notch: three 20 px lines, as Windows scrolls a list
constexpr int WHEEL_STEP = 60;
// A click on the track beside the thumb keeps this much of what was in view
constexpr int STEP_OVERLAP = 40;
// The least a tool window can be dragged to: its title and a few rows
constexpr int TOOL_LEAST_H = 240;
// The Blueprints list fits its two lists to the window - fewer rows, the
// wheel walks the rest - down to a window that still shows the filters and a
// few recipes under them
constexpr int CRAFT_LIST_LEAST = 600;

// An edge that would change the width answers as a plain border, a corner as
// the edge above or below it
LRESULT heightOnly(LRESULT hit) {
    switch (hit) {
        case HTLEFT:
        case HTRIGHT:
            return HTBORDER;
        case HTTOPLEFT:
        case HTTOPRIGHT:
            return HTTOP;
        case HTBOTTOMLEFT:
        case HTBOTTOMRIGHT:
            return HTBOTTOM;
        default:
            return hit;
    }
}

POINT pointOf(LPARAM lParam) { return {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)}; }

// The same point `down` pixels further down: a window's point as the page's
LPARAM movedDown(LPARAM lParam, int down) {
    return MAKELPARAM(LOWORD(lParam), (WORD)(short)((short)HIWORD(lParam) + down));
}

int outerHeightOf(HWND hwnd) {
    RECT r{};
    GetWindowRect(hwnd, &r);
    return r.bottom - r.top;
}

}  // namespace

void MinerGUI::addToolPage(HWND hwnd, int designW, int designH) {
    if (!hwnd || toolPageOf(hwnd)) return;
    ToolPage page;
    page.hwnd = hwnd;
    page.designW = designW;
    page.designH = designH;
    toolPages_.push_back(page);
}

MinerGUI::ToolPage* MinerGUI::toolPageOf(HWND hwnd) {
    for (ToolPage& page : toolPages_) {
        if (page.hwnd == hwnd) return &page;
    }
    return nullptr;
}

// The work area of the screen a window is on (the main window's, for one
// not made yet)
RECT MinerGUI::workAreaOf(HWND hwnd) const {
    MONITORINFO mi = {sizeof(mi)};
    if (GetMonitorInfoW(MonitorFromWindow(hwnd ? hwnd : hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) return mi.rcWork;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    return work;
}

SIZE MinerGUI::outerSize(DWORD style, int clientW, int clientH) const {
    RECT r = {0, 0, clientW, clientH};
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi_);
    return {r.right - r.left, r.bottom - r.top};
}

// Windows leaves part of a sizable window's frame transparent: a few pixels
// at the left, right and bottom take the pointer and show nothing (DWM's
// extended frame). A tool window may reach that far below the work area, so
// that its visible edge meets the taskbar: 7 px more of the page at 96 DPI.
// Measured on the main window, which has the same frame; 0 where it has none
// (the overlay).
int MinerGUI::unseenFrameBelow() const {
#ifdef _WIN32
    RECT outer{}, seen{};
    if (!hwnd_ || !GetWindowRect(hwnd_, &outer) ||
        FAILED(DwmGetWindowAttribute(hwnd_, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof(seen)))) {
        return 0;
    }
    return std::clamp((int)(outer.bottom - seen.bottom), 0, MulDiv(16, (int)dpi_, 96));
#else
    return 0;
#endif
}

SIZE MinerGUI::toolWindowSize(DWORD style, int designW, int designH, int chosenH, const RECT& work) const {
    SIZE size = outerSize(style, scale(designW), scale(designH));
    size.cy = PageScroll::openHeight((int)size.cy, chosenH, (int)(work.bottom - work.top) + unseenFrameBelow());
    return size;
}

// The size a tool window is put back at when it opens: its page, or the
// height the player dragged it to, on the screen it opens on
SIZE MinerGUI::fittedToolSize(HWND hwnd, const RECT& work) {
    const ToolPage* page = toolPageOf(hwnd);
    if (!page) {
        RECT r{};
        GetWindowRect(hwnd, &r);
        return {r.right - r.left, r.bottom - r.top};
    }
    return toolWindowSize((DWORD)GetWindowLongPtr(hwnd, GWL_STYLE), page->designW, page->designH, page->chosenH,
                          work);
}

// A zoom step: every tool window measured again at the new size (the
// player's own height went with the old one) and kept on its screen. The
// pictures' windows (--screenshot) stay off the screens.
void MinerGUI::refitToolPages() {
    for (ToolPage& page : toolPages_) {
        page.chosenH = 0;
        page.top = 0;
        const RECT work = workAreaOf(page.hwnd);
        const SIZE size = toolWindowSize((DWORD)GetWindowLongPtr(page.hwnd, GWL_STYLE), page.designW, page.designH,
                                         0, work);
        RECT now{};
        GetWindowRect(page.hwnd, &now);
        UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
        int x = now.left, y = now.top;
        if (headless_) {
            flags |= SWP_NOMOVE;
        } else {
            x = (std::max)((int)work.left, (std::min)(x, (int)work.right - (int)size.cx));
            y = (std::max)((int)work.top, (std::min)(y, (int)work.bottom - (int)size.cy));
        }
        SetWindowPos(page.hwnd, nullptr, x, y, size.cx, size.cy, flags);
        InvalidateRect(page.hwnd, nullptr, TRUE);
    }
}

// A page drawn for one height keeps it and scrolls in a shorter window; a
// page of lists that fit themselves to the window scrolls only below its least
int MinerGUI::leastPageHeight(HWND hwnd) {
    const ToolPage* page = toolPageOf(hwnd);
    if (!page) return 0;
    if (hwnd == crafting_ && craftOpen_ < 0) return scale(CRAFT_LIST_LEAST);
    if (hwnd == walletWindow_) return scale(WALLET_PAGE_LEAST);
    if (hwnd == planner_) return (std::max)(scale(page->designH), plannerPageH_);
    if (hwnd == settings_) return (std::max)(scale(page->designH), settingsPageNeeds_);
    return scale(page->designH);
}

MinerGUI::PageView MinerGUI::pageView(HWND hwnd) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    PageView view;
    view.hwnd = hwnd;
    view.width = rc.right;
    view.viewH = rc.bottom;
    view.pageH = (std::max)(view.viewH, leastPageHeight(hwnd));
    if (ToolPage* page = toolPageOf(hwnd)) {
        page->top = PageScroll::clampTop(page->top, view.pageH, view.viewH);
        view.top = page->top;
    }
    return view;
}

MinerGUI::PageBar MinerGUI::pageBar(const PageView& view) const {
    PageBar bar;
    bar.trackTop = scale(BAR_INSET);
    bar.trackH = (std::max)(0, view.viewH - 2 * bar.trackTop);
    const PageScroll::Thumb thumb = PageScroll::thumbOf(bar.trackH, view.pageH, view.viewH, view.top, scale(THUMB_LEAST));
    bar.thumbY = thumb.y;
    bar.thumbH = thumb.h;
    return bar;
}

void MinerGUI::showPage(HDC hdc, HDC memDC, const PageView& view) {
    if (view.pageH > view.viewH) {
        // wider to be taken hold of
        const ToolPage* page = toolPageOf(view.hwnd);
        const bool wide = page && (page->barHot || page->grabbedAt >= 0);
        const PageBar bar = pageBar(view);
        const float w = scaleF(wide ? BAR_WIDE : BAR_THIN);
        const float x = (float)view.width - scaleF((float)BAR_INSET) - w;
        const float y = (float)(view.top + bar.trackTop);   // on the page, where the window shows it
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        scrollBar(g, Gdiplus::RectF(x, y, w, (float)bar.trackH), (float)bar.thumbY, (float)bar.thumbH, wide);
    }
    BitBlt(hdc, 0, 0, view.width, view.viewH, memDC, 0, view.top, SRCCOPY);
}

bool MinerGUI::scrollPage(HWND hwnd, int wheelDelta) {
    ToolPage* page = toolPageOf(hwnd);
    if (!page) return false;
    const PageView view = pageView(hwnd);
    // by the wheel's own measure, so a touchpad's small turns move it too
    const int top = PageScroll::clampTop(view.top - wheelDelta * scale(WHEEL_STEP) / WHEEL_DELTA, view.pageH,
                                         view.viewH);
    if (top == page->top) return false;
    page->top = top;
    InvalidateRect(hwnd, nullptr, FALSE);
    pointAgain(hwnd);
    return true;
}

void MinerGUI::toolHeightForShot(HWND hwnd, int designH, bool atEnd) {
    ToolPage* page = toolPageOf(hwnd);
    if (!page) return;
    const SIZE size = designH > 0 ? outerSize((DWORD)GetWindowLongPtr(hwnd, GWL_STYLE), scale(page->designW),
                                              scale(designH))
                                  : fittedToolSize(hwnd, workAreaOf(hwnd));
    SetWindowPos(hwnd, nullptr, 0, 0, size.cx, size.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    const PageView view = pageView(hwnd);
    page->top = atEnd ? PageScroll::maxTop(view.pageH, view.viewH) : 0;
    InvalidateRect(hwnd, nullptr, FALSE);
}

// The page moved under a pointer that did not: the window is told what is
// under it now, so the row it lights is the one under it
void MinerGUI::pointAgain(HWND hwnd) {
    if (headless_) return;
    POINT at{};
    RECT rc{};
    if (!GetCursorPos(&at) || !ScreenToClient(hwnd, &at) || !GetClientRect(hwnd, &rc)) return;
    if (at.x < 0 || at.y < 0 || at.x >= rc.right || at.y >= rc.bottom) return;
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM((WORD)(short)at.x, (WORD)(short)at.y));
}

// A part of the page painted again, where the window shows it now
void MinerGUI::invalidatePageRect(HWND hwnd, RECT rect) {
    if (const ToolPage* page = toolPageOf(hwnd)) OffsetRect(&rect, 0, -page->top);
    InvalidateRect(hwnd, &rect, TRUE);
}

bool MinerGUI::onPageBar(HWND hwnd, POINT at) {
    const PageView view = pageView(hwnd);
    return view.pageH > view.viewH && at.x >= view.width - scale(BAR_STRIP) && at.x < view.width && at.y >= 0 &&
           at.y < view.viewH;
}

// A press on the bar: on the thumb it is taken hold of, beside it the page
// moves a window's height towards the press
void MinerGUI::pressPageBar(HWND hwnd, ToolPage& page, int y) {
    const PageView view = pageView(hwnd);
    const PageBar bar = pageBar(view);
    const int along = y - bar.trackTop;
    if (along >= bar.thumbY && along < bar.thumbY + bar.thumbH) {
        page.grabbedAt = along - bar.thumbY;
        SetCapture(hwnd);
    } else {
        page.top = PageScroll::stepTowards(view.top, along > bar.thumbY, view.pageH, view.viewH, scale(STEP_OVERLAP));
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::dragPageBar(HWND hwnd, ToolPage& page, int y) {
    const PageView view = pageView(hwnd);
    const PageBar bar = pageBar(view);
    const int top = PageScroll::topForThumb(y - bar.trackTop - page.grabbedAt, bar.trackH, bar.thumbH, view.pageH,
                                            view.viewH);
    if (top == page.top) return;
    page.top = top;
    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT MinerGUI::toolMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, MessageHandler handler) {
    ToolPage* page = toolPageOf(hwnd);
    if (!page) return (this->*handler)(hwnd, msg, wParam, lParam);
    switch (msg) {
        case WM_GETMINMAXINFO: {
            // The width the page is drawn for; the height from a few rows
            // to the whole page
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            const DWORD style = (DWORD)GetWindowLongPtr(hwnd, GWL_STYLE);
            const SIZE whole = outerSize(style, scale(page->designW), scale(page->designH));
            const SIZE least = outerSize(style, scale(page->designW), scale(TOOL_LEAST_H));
            const RECT work = workAreaOf(hwnd);
            mmi->ptMinTrackSize = {whole.cx, fitToWork((int)least.cy, (int)(work.bottom - work.top))};
            mmi->ptMaxTrackSize = {whole.cx, whole.cy};
            return 0;
        }
        case WM_NCHITTEST:
            return heightOnly(DefWindowProcW(hwnd, msg, wParam, lParam));
        case WM_ENTERSIZEMOVE:
            page->sizingFrom = outerHeightOf(hwnd);
            break;
        case WM_EXITSIZEMOVE:
            // a height dragged to is the player's: the window opens at it again
            if (outerHeightOf(hwnd) != page->sizingFrom) page->chosenH = outerHeightOf(hwnd);
            break;
        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        case WM_MOUSEWHEEL: {
            POINT at = pointOf(lParam);
            ScreenToClient(hwnd, &at);
            if (onPageBar(hwnd, at)) {
                scrollPage(hwnd, GET_WHEEL_DELTA_WPARAM(wParam));
                return 0;
            }
            // (a point on the screen: ScreenToClient finds it on the page)
            lParam = movedDown(lParam, page->top);
            break;
        }
        case WM_LBUTTONDOWN:
            if (onPageBar(hwnd, pointOf(lParam))) {
                pressPageBar(hwnd, *page, pointOf(lParam).y);
                return 0;
            }
            lParam = movedDown(lParam, page->top);
            break;
        case WM_MOUSEMOVE: {
            if (page->grabbedAt >= 0) {
                dragPageBar(hwnd, *page, pointOf(lParam).y);
                return 0;
            }
            const bool hot = onPageBar(hwnd, pointOf(lParam));
            if (hot != page->barHot) {
                page->barHot = hot;
                if (hot) {
                    // ...and thin again when the pointer leaves the window from it
                    TRACKMOUSEEVENT leave = {sizeof(leave), TME_LEAVE, hwnd, 0};
                    TrackMouseEvent(&leave);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            lParam = movedDown(lParam, page->top);
            break;
        }
        case WM_LBUTTONUP:
            if (page->grabbedAt >= 0) {
                page->grabbedAt = -1;
                ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            lParam = movedDown(lParam, page->top);
            break;
        case WM_CAPTURECHANGED:
            if (page->grabbedAt >= 0) {
                page->grabbedAt = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            break;
        case WM_MOUSELEAVE:
            if (page->barHot) {
                page->barHot = false;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            break;
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
            lParam = movedDown(lParam, page->top);
            break;
        default:
            break;
    }
    return (this->*handler)(hwnd, msg, wParam, lParam);
}

}  // namespace SCMiner
