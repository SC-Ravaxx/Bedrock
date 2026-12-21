#pragma once
// Reading the game through the desktop's screen-cast portal, for a game that
// is no X11 window at all. Wine's Wayland driver (Wine 10 and later with
// DISPLAY unset, Proton builds with PROTON_ENABLE_WAYLAND=1) puts Star
// Citizen on the Wayland desktop itself, out of every X11 client's sight:
// LinuxCapture finds nothing then.
//
// Wayland lets no program look at another one's window on its own. The way
// in is org.freedesktop.portal.ScreenCast: the desktop asks the player which
// window or screen to share, and the pictures come through PipeWire. Where
// the desktop supports it, the choice is kept (a restore token in the data
// folder) and the question does not come again at the next start.
//
// Everything slow runs on a thread of its own - the handshake waits for the
// player's answer, PipeWire delivers frames at the desktop's pace. The scan
// only takes the newest frame, under a lock.
//
// PipeWire is opened at run time, not linked: the program starts on a
// machine without it and simply has no portal capture there.

#include <opencv2/core.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace SCMiner {

class PortalCapture {
public:
    PortalCapture();
    ~PortalCapture();
    PortalCapture(const PortalCapture&) = delete;
    PortalCapture& operator=(const PortalCapture&) = delete;

    // Idle: no session. Asking: the desktop's dialog is up (or about to be).
    // Streaming: a window is shared. Refused and Failed hold until stop():
    // a player who said no is not asked again at every scan.
    enum class State { Idle, Asking, Streaming, Refused, Failed };

    // A Wayland desktop at all: WAYLAND_DISPLAY is set
    static bool waylandSession();

    // Asks the desktop for the game's window, unless a session runs or is
    // being asked for, or the last one was refused or failed
    void start();
    // Ends the session - the game closed. The next start() asks again.
    void stop();

    State state() const;
    std::string lastError() const;

    // The newest frame's size, while frames still come; nothing once the
    // last one is older than a few seconds (the window is minimised, on
    // another workspace, or gone)
    std::optional<cv::Size> frameSize() const;
    // A piece of the newest frame (BGR, clipped to it), or empty
    cv::Mat captureRegion(const cv::Rect& region) const;

    // What the player shared, as the desktop's answer to Start describes it
    struct Stream {
        enum : std::uint32_t { MONITOR = 1, WINDOW = 2, VIRTUAL = 4 };
        std::uint32_t kind = 0;              // 0: the desktop did not say
        std::optional<cv::Point> position;   // a monitor's place, in the desktop's own (logical) coordinates
        cv::Size size;                       // as the desktop shows it, in those coordinates; empty: not said
    };
    // ...while it streams
    std::optional<Stream> stream() const;

    // A small box of the newest frame for the marker label's follower,
    // taken off every frame the desktop sends - the scan's copies come ten
    // times a second at most, the follower steps at the display's rate. The
    // box asked for is watched from then on (padded, watchFor), so the first
    // ask of a box elsewhere may come back empty. `frame` counts the frames:
    // the same number again means nothing new.
    cv::Mat grabBox(const cv::Rect& box, std::uint64_t* frame);

    // Where the desktop's restore token is kept between runs
    void setTokenFile(const std::filesystem::path& file);

    // ---- the parts without a desktop, public for the self-test ----

    // The 32-bit layouts PipeWire hands frames over in, by byte order
    enum class Pixels { BGRx, BGRA, RGBx, RGBA, xRGB, ARGB, xBGR, ABGR };
    // One frame as BGR: `crop` (the desktop's own crop of the buffer, empty
    // for the whole of it) clipped to the buffer, rows `stride` bytes apart
    static cv::Mat toBgr(const unsigned char* data, int width, int height, int stride, Pixels pixels,
                         const cv::Rect& crop);
    // The object path the portal answers a request on: the caller's unique
    // bus name without its colon, dots made underscores
    static std::string requestPath(const std::string& uniqueName, const std::string& token);
    // Whether the portal is the way to the game: a Wayland desktop, no X11
    // window that names itself the game's, and the game running long enough
    // to have a window to pick
    static bool wanted(bool wayland, bool x11GameNamed, bool gameUpLongEnough);
    // The session file's word on the portal: why it is not the way to the
    // game, or how far it got
    static std::string why(bool wayland, bool x11GameNamed, bool gameUpLongEnough, State state,
                           const std::string& error);
    // The restore token kept in `file` (first line), and keeping one
    static std::string readToken(const std::filesystem::path& file);
    static bool writeToken(const std::filesystem::path& file, const std::string& token);

    // Where a stream's `frame` stands on the X11 root - XWayland's
    // coordinates, which Bedrock's own windows have on a Wayland desktop:
    // the one monitor of `monitors` (XRandR's, on the root) it shows. A
    // monitor's stream is found by its place and size in the desktop's
    // coordinates - XWayland's own on sway and on GNOME, X11's pixels where
    // XWayland draws at the monitor's scale (KDE's "Apply scaling
    // themselves") - or, without a place, by its size; a window's, a game in
    // full screen being as large as its monitor, by its size alone - the
    // primary (`primary`: its index in `monitors`, -1 for none) where several
    // have that size. None where no monitor or more than one fits.
    static std::optional<cv::Rect> onRoot(const Stream& stream, cv::Size frame, const std::vector<cv::Rect>& monitors,
                                          int primary = -1);
    // Whether Bedrock's own windows can be in a stream's picture, to be
    // blacked out of it: a monitor's carries all that is on the monitor (one
    // the desktop did not say the kind of counts as a monitor's), a window's
    // the window alone
    static bool carriesOwnWindows(const Stream& stream);
    // Where onRoot puts the frame and how, or why nowhere, in words: the
    // session file's line on where the marker label stands
    static std::string placeWords(const Stream& stream, cv::Size frame, const std::vector<cv::Rect>& monitors,
                                  int primary);
    // A rectangle on the root as the frame shows it (`onRoot`: where the
    // frame stands), grown to whole pixels; and a rectangle of the frame on
    // the root
    static cv::Rect rootToFrame(const cv::Rect& onRootRect, const cv::Rect& onRoot, cv::Size frame);
    static cv::Rect frameToRoot(const cv::Rect& inFrame, const cv::Rect& onRoot, cv::Size frame);
    // The box grabBox watches for an ask of `box`: a quarter of its size
    // more on every side, 32 px at least, so the follower's next steps fall
    // in it
    static cv::Rect watchFor(const cv::Rect& box);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace SCMiner
