// The marker label on Linux: its window and the thread that keeps it under the
// game's signal marker, for a game read through X11 - an X11 or XWayland
// window, the usual way (LinuxCapture.h). The same label as Windows'
// (MarkerLabelWindow.h), the same pure part (MarkerLabel.h: the follower, the
// figures, the place, the diary), another window system under it.
//
// The thread owns its OWN connection to the X server, through xcb: not Qt's
// (Qt's widgets belong to the main thread, and the scan holds that thread for
// up to a third of a second per look), not Xlib's (XSetErrorHandler is the
// whole process's, and LinuxCapture counts its errors through its own). On it
// the thread makes an override-redirect window - a 32-bit ARGB one where a
// compositor runs (it owns _NET_WM_CM_S<n>), else an opaque card cut to its
// rounded shape with the SHAPE extension - whose input region is empty, so a
// click goes through to the game, and which is raised over the game with each
// move. Its frames: the follower's box out of the game window's own pixmap
// (Composite, named for each grab, as LinuxCapture names it), in the window's
// own coordinates; where the window stands on the root says where the label
// goes. The extensions are spoken through libxcb's own request interface
// (xcbext.h): no library beyond the libxcb the build links already.
//
// Nothing keeps the label out of captures on Linux. For a game read through
// X11 nothing needs to: the scan reads the game's window itself, never the
// screen, so the label is never in its picture (keepOutOfCaptures does
// nothing here).
//
// A game on the Wayland desktop itself is read through the screen-cast portal
// (PortalCapture.h). Where the player shared the whole screen the game is on,
// or the game's window in full screen, the label stands over it all the same:
// the label's window bypasses the window manager, and every Wayland desktop
// keeps such a window over the others (LinuxWindows.h), the game in full
// screen too. The portal's frame is the scan's coordinates and the follower's
// then; where the frame stands on the X11 root (ScreenCapture::portalPlace)
// says where the label goes - a window's stream says nothing of that, so it
// is the screen of its size, the primary among several (PortalCapture::onRoot)
// - and its boxes come off the portal's frames (ScreenCapture::portalBox). A
// monitor's frame shows the label itself, a few frames late: it is blacked
// out of the follower's boxes where it stood lately (Trail), and out of the
// scan's pictures (LinuxDesktop.h) - it shows the very figures the scan looks
// for. Where the frame has no place, no label (Application::markerLabelAllowed),
// and Settings says so.
#pragma once
#ifndef _WIN32

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <opencv2/core.hpp>

#include "MarkerLabel.h"

namespace SCMiner {

// What the X11 window does, as plain values - what the thread sends the server
// is made here, and the self-test checks it without a server
namespace MarkerLabelX11 {

// Where the label stands on the root: placeFor's place in the game window's own
// pixels (the scan's and the follower's coordinates on Linux), moved by where
// that window's origin stands on the root (TranslateCoordinates)
cv::Rect onRoot(const cv::Rect& inWindow, const cv::Point& windowOnRoot);

// The picture for a 32-bit ARGB window (a compositor runs): the painted picture
// as it is - premultiplied, as compositors take an ARGB window's pixels - in
// the server's byte order (blue, green, red, alpha on x86), rows of 4 x width
std::vector<std::uint8_t> argbBytes(const MarkerLabel::Picture& picture);

// Without a compositor nothing shows through a window: an opaque card instead,
// each pixel's colour taken out of its premultiplication (blue, green, red, an
// unused byte), cut to the card's rounded shape - the spans of each run of
// rows whose alpha is SHAPE_ALPHA and over, as SHAPE's rectangles
constexpr int SHAPE_ALPHA = 128;
std::vector<std::uint8_t> opaqueBytes(const MarkerLabel::Picture& picture);
std::vector<cv::Rect> shapeOf(const MarkerLabel::Picture& picture);

// SHAPE's Rectangles request (minor opcode 1) setting the `kind` of region of
// `window` to `rects`: its bytes, the 4-byte header included (xcb sets the
// major opcode and the length again as it sends them). SHAPE_INPUT with no
// rectangle at all: the input region empty, every click goes through.
constexpr std::uint8_t SHAPE_BOUNDING = 0;
constexpr std::uint8_t SHAPE_INPUT = 2;
std::vector<std::uint8_t> shapeRectangles(std::uint32_t window, std::uint8_t kind, const std::vector<cv::Rect>& rects);
// The window's input region: no rectangle - every click goes through to the game
std::vector<cv::Rect> inputRegion();

// ConfigureWindow's value mask and values: a move to `at` and up over every
// other window (stack mode Above) - sent with each move, so a game raised
// since is under the label again; shown with a new picture, its size too
struct Configure {
    std::uint16_t mask = 0;
    std::vector<std::uint32_t> values;
};
Configure moveAbove(const cv::Point& at);
Configure placeAbove(const cv::Rect& at);

// Whether the game counts as in front (Windows' gameInFront): the window the
// window manager names active (_NET_ACTIVE_WINDOW) is the game, or one of
// Bedrock's own (its _NET_WM_PID is this process's) - the overlay is switched
// from Bedrock's window. Another program's, or none, takes it down; so does the
// game's window not viewable (minimised: unmapped). Where no window manager
// names an active window at all (`active` empty), nothing says another program
// is in front: up while the game is viewable.
bool gameInFront(const std::optional<std::uint32_t>& active, std::uint32_t game, bool gameViewable,
                 std::uint32_t activePid, std::uint32_t ownPid);

// The window X11 names active as the rules here take it: 0, none, also for one no window manager manages
// (`overrideRedirect`) and that is not Bedrock's (`ours`). KWin from 6.5 and Mutter 49 name such a window of their own
// while one on Wayland itself has the keyboard; up to KWin 6.4 and in sway X11 names none then.
std::uint32_t programActive(std::uint32_t active, bool overrideRedirect, bool ours);

// ...for a game on the Wayland desktop itself, read through the portal:
// X11's window manager names no window of its own active while a Wayland
// window has the keyboard (_NET_ACTIVE_WINDOW None, or no window manager
// naming one at all), and the game is in front then - or while one of
// Bedrock's own is. An X11 program's window takes it down.
bool waylandGameInFront(const std::optional<std::uint32_t>& active, std::uint32_t activePid, std::uint32_t ownPid);

// The label's picture (`bitmap`, the root's pixels) in the portal's frame's
// pixels, the frame standing at `onRoot`: placeFor places it in the frame
cv::Size sizeInFrame(cv::Size bitmap, const cv::Rect& onRoot, cv::Size frame);

// Where the label stood on the root lately. The portal's frames show it a
// few frames late, so a frame may show it where it was: the scan's pictures
// and the follower's boxes black out every place it stood within `keepS`.
class Trail {
public:
    void at(const cv::Rect& rect, double nowS);   // shown at `rect`, or moved there
    void hidden(double nowS);
    // where it is, and where it stood until `keepS` ago
    std::vector<cv::Rect> recent(double nowS, double keepS) const;

private:
    std::optional<cv::Rect> now_;
    std::vector<std::pair<double, cv::Rect>> left_;   // when it left each place
};
// How long a place stays on the trail: the scan's copies of the portal's
// frame come a tenth of a second apart, the desktop's frames a few late
constexpr double TRAIL_S = 0.4;
// The label's trail, of every label of the process (the label's thread
// writes it, the scan's look at the desktop reads it)
std::vector<cv::Rect> recentOnRoot();

// The selection a compositor owns on screen `screen`
std::string compositorSelection(int screen);

// Whether a grab of `box` (`view`) shows another frame than the last one of
// `lastBox` did: a pixel differs where the two overlap (or they do not). X11
// counts no frames as Desktop Duplication does; a step taken twice on one
// frame would count its figures' match twice (MarkerLabel::Figures).
bool newFrame(const cv::Mat& last, const cv::Rect& lastBox, const cv::Mat& view, const cv::Rect& box);

}  // namespace MarkerLabelX11

// The label's window and thread on Linux - the same calls as Windows'
// MarkerLabelWindow, which the app makes with the first reading it is for
class MarkerLabelWindow {
public:
    // The game's X11 window (0: none, or the game not read through X11), asked
    // by the label's thread about once a second - so it must be safe to call
    // from there (ScreenCapture::x11GameWindow: what the scan found last).
    // Without one the label follows a game read through the portal, where
    // ScreenCapture::portalPlace says where its frame stands.
    using GameWindow = std::function<std::uint32_t()>;
    // `displayHz`: the display's rate; the label steps at it, 30 to 60 a second
    MarkerLabelWindow(GameWindow game, double displayHz);
    ~MarkerLabelWindow();   // the thread ends and takes the window and its connection with it
    MarkerLabelWindow(const MarkerLabelWindow&) = delete;
    MarkerLabelWindow& operator=(const MarkerLabelWindow&) = delete;

    // As Windows' (MarkerLabelWindow.h): an accepted reading of `value` - the
    // plate, the crop and where it stands, the viewport, the figures' row - in
    // the game window's own coordinates here
    void sighted(int value, const cv::Rect& plate, const cv::Mat& crop, const cv::Point& cropAt,
                 const cv::Rect& viewport, const cv::Rect& digits = cv::Rect());
    // The picture to show, premultiplied BGRA rows (MinerGUI::paintMarkerLabel)
    void setPicture(int width, int height, std::vector<std::uint32_t> pixels);
    // Whether it may be up, and the value the overlay shows now
    void allow(bool allowed, int valueOnShow, const char* why = nullptr);
    // Nothing on Linux: the scan reads the game's window, where the label is
    // not; a monitor's picture through the portal is blacked out where the
    // label stood (Trail)
    void keepOutOfCaptures(bool) {}
    std::optional<std::chrono::steady_clock::time_point> upSince() const;
    // For the signature on show (ShownSignature.h): the value whose marker the
    // follower follows now (0: none), and the value whose marker it lost last -
    // unseen for LOST_AFTER_S - and when
    struct Following {
        int value = 0;
        int lost = 0;
        std::chrono::steady_clock::time_point lostAt{};
    };
    Following following() const;

    struct Cost {
        long long steps = 0;
        double stepMs = 0.0, worstMs = 0.0;
        long long ticks = 0;
    };
    Cost cost() const;

private:
    struct X;   // the thread's connection and window (xcb's types stay out of this header)
    void run();
    void tick(X& x);
    void note(const std::string& kind, const std::function<std::string()>& detail);

    GameWindow game_;
    std::chrono::microseconds tick_{16667};   // how often it steps (the display's rate, 30 to 60 a second)
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::mutex wakeLock_;
    std::condition_variable wake_;
    bool woken_ = false;            // under wakeLock_: a reading came

    mutable std::mutex lock_;
    // ---- under lock_: what the main thread hands over (as Windows') ----
    bool allowed_ = false;
    bool armed_ = false;
    bool newSighting_ = false;
    int value_ = 0;
    cv::Rect plate_;
    std::optional<cv::Rect> renewedAt_;
    MarkerLabel::Pictures platePictures_;
    cv::Rect ink_;
    cv::Rect row_;
    cv::Rect viewport_;
    std::vector<std::uint32_t> pixels_;
    cv::Size pictureSize_;
    bool pictureNew_ = false;
    std::optional<std::chrono::steady_clock::time_point> upSince_;
    Cost cost_;
    long long sighting_ = 0;
    bool followedLately_ = false;
    bool widenOnce_ = false;
    std::string notAllowed_;
    std::string disarmed_;
    Following following_;          // (following())

    // ---- the thread's own ----
    bool shown_ = false;
    cv::Rect at_;                  // where the window stands, on the root
    MarkerLabel::Follower follower_;
    MarkerLabel::Figures figures_;
    int changedValue_ = 0;
    std::uint32_t gameWindow_ = 0;
    std::chrono::steady_clock::time_point gameAsked_{};
    std::chrono::steady_clock::time_point raisedAt_{};
    cv::Size bitmapSize_;           // the picture in the window
    MarkerLabel::Picture picture_;  // ...as handed over
    MarkerLabel::Diary diary_;
    cv::Rect sightedAt_;
    int found_ = 0, missed_ = 0, emptyGrabs_ = 0;
    double lastScore_ = 0.0;
    cv::Mat lastView_;
    cv::Rect lastBox_;
    std::uint64_t portalFrame_ = 0;   // the portal's frame the last box came off
    bool pictured_ = false;
    int pictures_ = 0;
};

}  // namespace SCMiner

#endif  // !_WIN32
