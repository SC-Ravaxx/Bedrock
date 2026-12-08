// The marker label's window and its follower thread (MarkerLabelWindow.h).
#ifdef _WIN32
#include "MarkerLabelWindow.h"

#include "MarkerLabel.h"

#include <algorithm>
#include <cstring>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002   // (Windows 10 1803 on; older SDK headers lack it)
#endif

namespace SCMiner {

namespace {

const wchar_t* const LABEL_CLASS = L"BedrockMarkerLabel";
// Woken by a reading (sighted) while nothing is followed; otherwise at the
// display's rate
constexpr UINT WM_LABEL_WAKE = WM_APP + 1;
constexpr DWORD IDLE_WAIT_MS = 100;

// How often a step is due: the display's rate, 30 to 60 a second
long long tickHundredNs(const cv::Rect& viewport) {
    int hz = 60;
    const RECT r{viewport.x, viewport.y, viewport.x + (std::max)(1, viewport.width),
                 viewport.y + (std::max)(1, viewport.height)};
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &info)) {
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1) {
            hz = static_cast<int>(mode.dmDisplayFrequency);
        }
    }
    hz = std::clamp(hz, 30, 60);
    return 10000000LL / hz;
}

double seconds(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double>(t.time_since_epoch()).count();
}

}  // namespace

MarkerLabelWindow::MarkerLabelWindow(Grab grab, GameWindow game) : grab_(std::move(grab)), game_(std::move(game)) {
    thread_ = std::thread([this] { run(); });
}

MarkerLabelWindow::~MarkerLabelWindow() {
    stop_ = true;
    if (threadId_) PostThreadMessageW(threadId_, WM_LABEL_WAKE, 0, 0);
    if (thread_.joinable()) thread_.join();
}

void MarkerLabelWindow::sighted(int value, const cv::Rect& plate, const cv::Mat& crop, const cv::Point& cropAt,
                                const cv::Rect& viewport) {
    const cv::Rect inCrop = cv::Rect(plate.tl() - cropAt, plate.size()) & cv::Rect(0, 0, crop.cols, crop.rows);
    if (crop.empty() || inCrop.width < 4 || inCrop.height < 4) return;
    {
        std::lock_guard<std::mutex> hold(lock_);
        const bool again = armed_ && value == value_ && upSince_.has_value() && !platePicture_.empty();
        if (!again) {
            // a new sighting: up at the reading's place, its ten seconds from
            // the moment it shows
            plate_ = cv::Rect(inCrop.tl() + cropAt, inCrop.size());
            platePicture_ = crop(inCrop).clone();
            ink_ = MarkerLabel::inkBox(platePicture_);
            upSince_.reset();
            newSighting_ = true;
        } else {
            // the same one read again: its picture renewed from this reading's
            // crop at the sighting's own size. The place the follower holds is
            // newer than the reading's (taken when the scan's look began) -
            // kept, unless the follower has not seen the marker lately
            renewedAt_.reset();
            if (const auto at = MarkerLabel::renewIn(crop, platePicture_)) {
                platePicture_ = crop(*at).clone();
                if (!followedLately_) renewedAt_ = cv::Rect(at->tl() + cropAt, at->size());
            }
            widenOnce_ = true;
        }
        armed_ = true;
        value_ = value;
        viewport_ = viewport;
        sighting_++;
    }
    if (threadId_) PostThreadMessageW(threadId_, WM_LABEL_WAKE, 0, 0);
}

void MarkerLabelWindow::setPicture(int width, int height, std::vector<std::uint32_t> pixels) {
    if (width <= 0 || height <= 0 || pixels.size() != static_cast<size_t>(width) * height) return;
    std::lock_guard<std::mutex> hold(lock_);
    pixels_ = std::move(pixels);
    pictureSize_ = cv::Size(width, height);
    pictureNew_ = true;
}

void MarkerLabelWindow::allow(bool allowed, int valueOnShow) {
    std::lock_guard<std::mutex> hold(lock_);
    allowed_ = allowed;
    // not allowed, or the overlay shows another value (or none): down until
    // the next reading puts it up
    if (!allowed || valueOnShow != value_) {
        armed_ = false;
        upSince_.reset();
    }
}

void MarkerLabelWindow::keepOutOfCaptures(bool out) {
    std::lock_guard<std::mutex> hold(lock_);
    keepOut_ = out;
}

std::optional<std::chrono::steady_clock::time_point> MarkerLabelWindow::upSince() const {
    std::lock_guard<std::mutex> hold(lock_);
    return upSince_;
}

MarkerLabelWindow::Cost MarkerLabelWindow::cost() const {
    std::lock_guard<std::mutex> hold(lock_);
    return cost_;
}

HWND MarkerLabelWindow::makeWindow() {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = inst;
    wc.lpszClassName = LABEL_CLASS;
    RegisterClassExW(&wc);   // (a second label finds it there: harmless)
    // Layered with a picture of its own, the mouse going through it, never
    // activated, not in the taskbar or Alt+Tab, over the game; hidden
    return CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                           LABEL_CLASS, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
}

bool MarkerLabelWindow::putPicture(HWND hwnd, HBITMAP bitmap, const cv::Size& size, const cv::Point& at) {
    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    HGDIOBJ was = SelectObject(memory, bitmap);
    POINT to{at.x, at.y};
    SIZE extent{size.width, size.height};
    POINT from{0, 0};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    const BOOL done = UpdateLayeredWindow(hwnd, screen, &to, &extent, memory, &from, 0, &blend, ULW_ALPHA);
    SelectObject(memory, was);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return done != FALSE;
}

bool MarkerLabelWindow::excludeFromCaptures(HWND hwnd, bool out) {
    return SetWindowDisplayAffinity(hwnd, out ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE) != FALSE;
}

bool MarkerLabelWindow::gameInFront(HWND front, HWND game) {
    if (!game || !front || IsIconic(game)) return false;
    if (front == game) return true;
    DWORD process = 0;
    return GetWindowThreadProcessId(front, &process) != 0 && process == GetCurrentProcessId();
}

void MarkerLabelWindow::run() {
    threadId_ = GetCurrentThreadId();
    HWND hwnd = makeWindow();
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    long long period = tickHundredNs(cv::Rect());
    cv::Rect periodFor;
    while (!stop_) {
        bool busy = false;
        cv::Rect viewport;
        {
            std::lock_guard<std::mutex> hold(lock_);
            busy = armed_ && allowed_;
            viewport = viewport_;
        }
        if (viewport != periodFor) {
            periodFor = viewport;
            period = tickHundredNs(viewport);
            tick_ = std::chrono::microseconds(period / 10);
        }
        DWORD wait = IDLE_WAIT_MS;
        if (busy && timer) {
            LARGE_INTEGER due;
            due.QuadPart = -period;
            SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
            wait = INFINITE;
        }
        if (busy && timer) {
            MsgWaitForMultipleObjects(1, &timer, FALSE, wait, QS_ALLINPUT);
        } else {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, wait, QS_ALLINPUT);
        }
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) stop_ = true;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (stop_ || !hwnd) break;
        tick(hwnd);
    }
    if (hwnd) DestroyWindow(hwnd);
    if (timer) CloseHandle(timer);
    if (bitmap_) DeleteObject(bitmap_);
    bitmap_ = nullptr;
}

void MarkerLabelWindow::tick(HWND hwnd) {
    const auto now = std::chrono::steady_clock::now();
    // what the main thread handed over
    bool allowed = false, armed = false, fresh = false, keepOut = false, pictureNew = false, widen = false;
    long long sighting = 0;
    cv::Rect plate, viewport, ink;
    std::optional<cv::Rect> renewedAt;
    cv::Mat picture;
    cv::Size size;
    std::vector<std::uint32_t> pixels;
    {
        std::lock_guard<std::mutex> hold(lock_);
        allowed = allowed_;
        armed = armed_;
        fresh = newSighting_;
        newSighting_ = false;
        widen = widenOnce_;
        widenOnce_ = false;
        renewedAt = renewedAt_;
        renewedAt_.reset();
        keepOut = keepOut_;
        plate = plate_;
        viewport = viewport_;
        picture = platePicture_;
        ink = ink_;
        sighting = sighting_;
        size = pictureSize_;
        if (pictureNew_) {
            pixels = pixels_;
            pictureNew = true;
            pictureNew_ = false;
        }
    }
    if (keepOut != keptOut_) {
        excludeFromCaptures(hwnd, keepOut);
        keptOut_ = keepOut;
    }
    if (pictureNew) {
        // the picture into a DIB of its own, top-down, premultiplied
        if (bitmap_) DeleteObject(bitmap_);
        bitmap_ = nullptr;
        bits_ = nullptr;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = size.width;
        info.bmiHeader.biHeight = -size.height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        bitmap_ = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits_, nullptr, 0);
        if (bitmap_ && bits_) std::memcpy(bits_, pixels.data(), pixels.size() * sizeof(std::uint32_t));
        bitmapSize_ = size;
    }
    auto down = [&](bool disarm) {
        takeDown(hwnd);
        std::lock_guard<std::mutex> hold(lock_);
        upSince_.reset();
        if (disarm && sighting == sighting_) armed_ = false;
    };
    const double nowS = seconds(now);
    if (fresh) {
        // the reading's place is as old as the scan's look (a tenth to a third
        // of a second): the first step looks three times as far, on whatever
        // frame is there
        follower_.sighted(plate, nowS);
        lastFrame_ = 0;
    } else if (widen) {
        follower_.renewed(renewedAt);
    }
    if (!allowed || !armed || !bitmap_ || bitmapSize_.area() <= 0) {
        follower_.takeDown();   // nothing to follow: no grab, no search until the next reading
        if (shown_) down(false);
        return;
    }
    // the game in front - or Bedrock's own window, the overlay above all -
    // and not minimised (its window asked for once a second)
    if (!gameHwnd_ || now - gameAsked_ > std::chrono::seconds(1)) {
        gameHwnd_ = game_ ? game_() : nullptr;
        gameAsked_ = now;
    }
    const bool inFront = gameInFront(GetForegroundWindow(), gameHwnd_);

    // one step on a new frame, while the label is up (the follower says where)
    const std::optional<cv::Rect> box = inFront ? follower_.searchNow(nowS, viewport) : std::nullopt;
    if (box) {
        std::uint64_t frame = 0;
        const auto t0 = std::chrono::steady_clock::now();
        const cv::Mat view =
            (box->width > picture.cols && box->height > picture.rows) ? grab_(*box, &frame, tick_) : cv::Mat();
        if (!view.empty() && view.size() == box->size() && frame != lastFrame_) {
            lastFrame_ = frame;
            const MarkerLabel::Step step = MarkerLabel::followStep(view, box->tl(), picture, follower_.plate());
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            follower_.stepped(step, nowS);
            std::lock_guard<std::mutex> hold(lock_);
            cost_.steps++;
            cost_.stepMs += ms;
            cost_.worstMs = (std::max)(cost_.worstMs, ms);
            if (sighting == sighting_) followedLately_ = step.found;
        }
    }
    {
        std::lock_guard<std::mutex> hold(lock_);
        cost_.ticks++;
    }

    MarkerLabel::Conditions c;
    c.settingOn = c.live = allowed;   // (the setting, live and the rock's panel come folded in `allowed`)
    c.rockInView = false;
    c.gameInFront = inFront;
    c.sighted = armed && follower_.up();
    c.sinceSeen = follower_.sinceSeen(nowS);
    if (!MarkerLabel::shown(c)) {
        follower_.takeDown();
        down(true);
        return;
    }
    // under the marker as the player sees it, not under the reader's plate
    const cv::Rect at = MarkerLabel::placeFor(ink + follower_.plate().tl(), bitmapSize_, viewport);
    if (!shown_ || pictureNew) {
        showPicture(hwnd, at);
    } else if (at != at_) {
        SetWindowPos(hwnd, HWND_TOPMOST, at.x, at.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    at_ = at;
    if (!shown_) {
        shown_ = true;
        std::lock_guard<std::mutex> hold(lock_);
        if (sighting == sighting_ && !upSince_) upSince_ = now;
    } else {
        std::lock_guard<std::mutex> hold(lock_);
        if (sighting == sighting_ && !upSince_) upSince_ = now;
    }
}

void MarkerLabelWindow::showPicture(HWND hwnd, const cv::Rect& at) {
    putPicture(hwnd, bitmap_, bitmapSize_, at.tl());
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
}

void MarkerLabelWindow::takeDown(HWND hwnd) {
    if (!shown_) return;
    ShowWindow(hwnd, SW_HIDE);
    shown_ = false;
}

}  // namespace SCMiner

#endif  // _WIN32
