#pragma once
// Reading the game's picture under X11 - what ScreenCapture does on Windows.
//
// The shape of the problem is different enough that this is not a port of
// ScreenCapture but its counterpart, and the difference is worth stating
// because it decides the whole design:
//
// On Windows the capture takes the WHOLE desktop and then crops to the game's
// client rectangle, because that is what BitBlt on the desktop DC gives you.
// Under X11 that route does not work at all on a Wayland session: the root
// window has no readable contents there, and XGetImage on it comes back with
// BadMatch - measured, not assumed. What does work is addressing the window
// itself through the Composite extension, which names the pixmap behind the
// window at the moment of the request.
//
// That turns out to be the better source anyway:
//   - nothing can be in front of it, so no overlay and no notification can
//     end up in a reading
//   - the coordinates are the window's own, so the viewport is simply
//     (0, 0, width, height) and the whole business of mapping screen
//     coordinates into the client area falls away
//
// Star Citizen on Linux runs under Wine or Proton, so its window is an
// XWayland or X11 client like any other. Wine does not carry the CryENGINE
// class across to X11 - it sets WM_CLASS from the module name - so the window
// is identified by title, class and the process behind _NET_WM_PID instead.

#include <opencv2/opencv.hpp>

#include <optional>
#include <string>
#include <vector>

namespace SCMiner {

class LinuxCapture {
public:
    LinuxCapture();
    ~LinuxCapture();
    LinuxCapture(const LinuxCapture&) = delete;
    LinuxCapture& operator=(const LinuxCapture&) = delete;

    // False when there is no display to talk to, or no Composite extension.
    // lastError() then says which.
    bool ok() const { return display_ != nullptr && haveComposite_; }
    const std::string& lastError() const { return error_; }

    // One window the search found, for diagnostics and for letting a person
    // pick when several match.
    struct WindowInfo {
        unsigned long id = 0;
        int width = 0, height = 0;
        std::string title;
        std::string wmClass;
        std::string process;     // from _NET_WM_PID, via /proc
        unsigned long pid = 0;   // its _NET_WM_PID, 0 where it has none
        bool viable = false;     // big enough to be a game window
        // found by its process, title or class (or set by setWindow), not
        // only because it was the one window big enough: a native Wayland
        // game leaves XWayland with a single big window that is not it -
        // Steam's, for one - and only a named window rules the portal out
        bool named = false;
    };

    // Every mapped window of a usable size, outermost first.
    std::vector<WindowInfo> windows();

    // Whether a window could show the game: viewable, 200x150 at the least, and
    // one that shows anything - an InputOnly window only takes input, and
    // XGetImage fails on it
    static bool mayShowGame(bool inputOnly, bool viewable, int width, int height);
    // Whether the one window big enough may be taken for the game (gameWindow,
    // step 4): one that says what it is, by a title, a class or a process. A
    // window without any is the desktop's own: on a KDE Plasma Wayland desktop
    // whose game was no X11 window, one as big as both screens together, with
    // neither name nor class, was the only big window, and XGetImage failed on it
    static bool fairGuess(const WindowInfo& w);
    // Whether a window is one of Bedrock's own, its _NET_WM_PID `ownPid`: never the game. With no game up the one big
    // window with a title was Bedrock's - the overlay, the full window - and the scan read it (21 Dec 2026)
    static bool ownWindow(const WindowInfo& w, unsigned long ownPid);

    // The game's window. Tried in this order, because each step is a weaker
    // claim than the one before it:
    //   1. what setWindow() was told to use, if it is still there
    //   2. a process whose name looks like the game's
    //   3. a title or class that does
    //   4. when exactly one window is big enough to be a game, that one
    // Never a window of Bedrock's own (ownWindow). Empty when nothing convincing is up.
    std::optional<WindowInfo> gameWindow();

    // Use this window and no other, until it goes away (0 to go back to
    // searching). For a picker in the UI, and for the odd install whose
    // window is named something the list below does not know.
    void setWindow(unsigned long id);

    // The drawing surface, in the window's own coordinates - so always at
    // the origin. Kept as a rect so callers read the same as on Windows.
    std::optional<cv::Rect> gameViewport();

    // The window's picture, as BGR. Empty when there is no window, or when
    // it could not be read this time.
    cv::Mat captureWindow();

    // A piece of it, in the same coordinates gameViewport() reports.
    cv::Mat captureRegion(const cv::Rect& region);

    // Which route the last capture took, so a caller can say what it is
    // looking at - the same idea as ScreenCapture::lastSource().
    enum class Source { None, Composite, Direct };
    Source lastSource() const { return lastSource_; }

    // The program behind a window's pid, as /proc tells it. comm holds 15
    // characters at most - StarCitizen_Launcher.exe is "StarCitizen_Lau" there,
    // which would pass for the game - so a name cut that short is taken whole
    // from the command line, where Wine puts the Windows path of the .exe:
    // the first word whose file name starts with comm and is longer.
    // cmdline is /proc/<pid>/cmdline as read, its words ended by NULs.
    static std::string programName(const std::string& comm, const std::string& cmdline);
    // Whether a process name, title or class names the game (never the launcher).
    static bool namesGame(const std::string& text);

private:
    void* display_ = nullptr;          // Display*, kept opaque to spare callers Xlib.h
    unsigned long root_ = 0;
    bool haveComposite_ = false;
    std::string error_;

    unsigned long chosen_ = 0;         // setWindow
    // The window this connection asked the server to redirect. Asked once per
    // window: each request leaves a record on the server until we disconnect.
    unsigned long redirected_ = 0;
    Source lastSource_ = Source::None;
};

}  // namespace SCMiner
