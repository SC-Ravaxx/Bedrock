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

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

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

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace SCMiner
