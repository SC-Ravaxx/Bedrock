#include "LinuxCapture.h"

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xcomposite.h>

// Xlib spells None and Success as preprocessor macros, so every other use of
// those words in the translation unit breaks - here Source::None. Keep the
// values under names of their own, then drop the macros.
namespace {
constexpr Atom kNoAtom = None;
constexpr int kOk = Success;
}  // namespace
#undef None
#undef Success

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>
#include <unistd.h>

namespace SCMiner {
namespace {

// X errors are fatal by default - one BadMatch on a window that closed
// between the search and the read would take the whole program down. They
// are all recoverable here, so they are counted and otherwise ignored.
int g_errors = 0;
int quietHandler(Display*, XErrorEvent*) {
    g_errors++;
    return 0;
}

// What a Star Citizen window looks like from the outside. Wine names the X11
// window after the module, so this is the executable's name rather than the
// CryENGINE class the Windows build looks for.
const char* const GAME_NAMES[] = {
    "starcitizen",      // StarCitizen.exe under Wine/Proton
    "star citizen",     // the window title
    "rsi launcher",     // only to be able to say "that is the launcher, not the game"
};

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

bool looksLikeGame(const std::string& text) {
    if (text.empty()) return false;
    const std::string t = lower(text);
    // the launcher is explicitly not the game
    if (t.find("launcher") != std::string::npos) return false;
    return t.find("starcitizen") != std::string::npos ||
           t.find("star citizen") != std::string::npos;
}

// The command behind a pid, for the cases where neither title nor class says
// anything useful - a Proton window is often just "steam_app_starcitizen".
std::string processOf(unsigned long pid) {
    if (!pid) return {};
    const std::string dir = "/proc/" + std::to_string(pid);
    std::ifstream f(dir + "/comm");
    std::string name;
    if (!f || !std::getline(f, name)) return {};
    std::ifstream c(dir + "/cmdline", std::ios::binary);
    const std::string cmdline((std::istreambuf_iterator<char>(c)), std::istreambuf_iterator<char>());
    return LinuxCapture::programName(name, cmdline);
}

std::string textProperty(Display* d, Window w, const char* name) {
    Atom atom = XInternAtom(d, name, True);
    if (atom == kNoAtom) return {};
    Atom actual = kNoAtom;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(d, w, atom, 0, 1024, False, AnyPropertyType, &actual, &format,
                           &count, &after, &data) != kOk || !data) {
        return {};
    }
    std::string out((const char*)data, count);
    XFree(data);
    return out;
}

unsigned long pidOf(Display* d, Window w) {
    Atom atom = XInternAtom(d, "_NET_WM_PID", True);
    if (atom == kNoAtom) return 0;
    Atom actual = kNoAtom;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(d, w, atom, 0, 1, False, XA_CARDINAL, &actual, &format,
                           &count, &after, &data) != kOk || !data) {
        return 0;
    }
    const unsigned long pid = *(unsigned long*)data;
    XFree(data);
    return pid;
}

}  // namespace

LinuxCapture::LinuxCapture() {
    XSetErrorHandler(quietHandler);
    Display* d = XOpenDisplay(nullptr);
    if (!d) {
        error_ = "no X display (is DISPLAY set? a pure Wayland session has no X server "
                 "unless XWayland is running)";
        return;
    }
    display_ = d;
    root_ = DefaultRootWindow(d);

    int event = 0, err = 0;
    haveComposite_ = XCompositeQueryExtension(d, &event, &err) != 0;
    if (!haveComposite_) {
        error_ = "the X server has no Composite extension - without it a window's "
                 "contents cannot be read while something is in front of it";
    }
}

LinuxCapture::~LinuxCapture() {
    // the server drops this connection's redirect with it
    if (display_) XCloseDisplay((Display*)display_);
}

void LinuxCapture::setWindow(unsigned long id) {
    chosen_ = id;
}

std::string LinuxCapture::programName(const std::string& comm, const std::string& cmdline) {
    // TASK_COMM_LEN is 16 with the NUL: a shorter comm is the whole name
    if (comm.size() < 15) return comm;
    size_t start = 0;
    while (start < cmdline.size()) {
        size_t end = cmdline.find('\0', start);
        if (end == std::string::npos) end = cmdline.size();
        const std::string word = cmdline.substr(start, end - start);
        const size_t slash = word.find_last_of("/\\");
        const std::string file = slash == std::string::npos ? word : word.substr(slash + 1);
        if (file.size() > comm.size() && file.compare(0, comm.size(), comm) == 0) return file;
        start = end + 1;
    }
    return comm;
}

bool LinuxCapture::namesGame(const std::string& text) {
    return looksLikeGame(text);
}

std::vector<LinuxCapture::WindowInfo> LinuxCapture::windows() {
    std::vector<WindowInfo> found;
    if (!display_) return found;
    Display* d = (Display*)display_;

    // The whole tree rather than _NET_CLIENT_LIST: that property only exists
    // where a full EWMH window manager is running, and some compositors
    // (WSLg's, for one) do not provide it at all.
    std::vector<Window> stack{(Window)root_};
    while (!stack.empty()) {
        const Window w = stack.back();
        stack.pop_back();

        Window r = 0, parent = 0, *kids = nullptr;
        unsigned int n = 0;
        if (XQueryTree(d, w, &r, &parent, &kids, &n)) {
            for (unsigned int i = 0; i < n; i++) stack.push_back(kids[i]);
            if (kids) XFree(kids);
        }
        if (w == (Window)root_) continue;

        XWindowAttributes wa;
        if (!XGetWindowAttributes(d, w, &wa)) continue;
        if (!mayShowGame(wa.c_class == InputOnly, wa.map_state == IsViewable, wa.width, wa.height)) continue;

        WindowInfo info;
        info.id = w;
        info.width = wa.width;
        info.height = wa.height;

        char* name = nullptr;
        if (XFetchName(d, w, &name) && name) {
            info.title = name;
            XFree(name);
        }
        if (info.title.empty()) info.title = textProperty(d, w, "_NET_WM_NAME");

        XClassHint hint = {};
        if (XGetClassHint(d, w, &hint)) {
            if (hint.res_class) { info.wmClass = hint.res_class; XFree(hint.res_class); }
            if (hint.res_name) XFree(hint.res_name);
        }
        info.pid = pidOf(d, w);
        info.process = processOf(info.pid);
        // 320x240 is the same floor ScreenCapture::gameViewport() uses
        info.viable = wa.width >= 320 && wa.height >= 240;
        found.push_back(info);
    }
    return found;
}

bool LinuxCapture::mayShowGame(bool inputOnly, bool viewable, int width, int height) {
    return !inputOnly && viewable && width >= 200 && height >= 150;
}

bool LinuxCapture::fairGuess(const WindowInfo& w) {
    return w.viable && (!w.title.empty() || !w.wmClass.empty() || !w.process.empty());
}

bool LinuxCapture::ownWindow(const WindowInfo& w, unsigned long ownPid) {
    return ownPid != 0 && w.pid == ownPid;
}

std::optional<LinuxCapture::WindowInfo> LinuxCapture::gameWindow() {
    std::vector<WindowInfo> all = windows();
    const unsigned long self = static_cast<unsigned long>(getpid());
    all.erase(std::remove_if(all.begin(), all.end(), [self](const WindowInfo& w) { return ownWindow(w, self); }),
              all.end());
    if (all.empty()) return std::nullopt;

    auto named = [](WindowInfo w) {
        w.named = true;
        return w;
    };
    if (chosen_) {
        for (const auto& w : all)
            if (w.id == chosen_) return named(w);
        // the window the caller picked is gone; fall through and search again
    }

    // The process is the strongest claim: a title can be localised and a
    // class is whatever Wine felt like, but the binary is the binary.
    for (const auto& w : all)
        if (w.viable && looksLikeGame(w.process)) return named(w);
    for (const auto& w : all)
        if (w.viable && (looksLikeGame(w.title) || looksLikeGame(w.wmClass))) return named(w);

    // Nothing named itself. If exactly one window is large enough to be a
    // game and says what it is, it is a fair guess - and a wrong guess here
    // is visible at once, because the reader finds no marker in it.
    std::vector<WindowInfo> guesses;
    for (const auto& w : all)
        if (fairGuess(w)) guesses.push_back(w);
    if (guesses.size() == 1) return guesses.front();

    return std::nullopt;
}

std::optional<cv::Rect> LinuxCapture::gameViewport() {
    const auto win = gameWindow();
    if (!win) return std::nullopt;
    // The window's own coordinates: the capture IS the client area, so there
    // is nothing to offset and nothing of the desktop can be in it.
    return cv::Rect(0, 0, win->width, win->height);
}

namespace {

// The pixmap behind the window NOW, named for one reading - 0 without one.
// The server looks it up at the moment of the request, so this follows
// whatever gave the window another pixmap since the last reading: a resize,
// an unmap and map (KWin does that on minimise), Xwayland's own buffers (24.1
// swaps them as it commits) and a game's page flips. A pixmap named once and
// kept stays readable after the window has left it, without an error - the
// picture just stops (measured 06.12.2026 on Xorg and Xwayland 24.1).
Pixmap nameNow(Display* d, Window w) {
    g_errors = 0;
    const Pixmap pm = XCompositeNameWindowPixmap(d, w);
    XSync(d, False);
    // an id the server never bound must not be freed: BadPixmap would land
    // in the middle of a later reading
    return g_errors ? 0 : pm;
}

}  // namespace

cv::Mat LinuxCapture::captureWindow() {
    lastSource_ = Source::None;
    if (!ok()) return {};
    const auto win = gameWindow();
    if (!win) {
        error_ = "no game window found";
        return {};
    }
    return captureRegion(cv::Rect(0, 0, win->width, win->height));
}

cv::Mat LinuxCapture::captureRegion(const cv::Rect& region) {
    lastSource_ = Source::None;
    if (!ok()) return {};
    const auto win = gameWindow();
    if (!win) {
        error_ = "no game window found";
        return {};
    }

    cv::Rect want = region & cv::Rect(0, 0, win->width, win->height);
    if (want.width <= 0 || want.height <= 0) {
        error_ = "the requested region is outside the window";
        return {};
    }

    Display* d = (Display*)display_;
    // Asking for automatic redirection is harmless when a compositor already
    // redirects the window - which, on any desktop that draws shadows, it
    // does. Without one this is what puts the contents somewhere readable.
    // Once per window: the old one's redirect goes (BadWindow if it closed,
    // counted here and not against the naming below).
    if (redirected_ != win->id) {
        if (redirected_) {
            XCompositeUnredirectWindow(d, (Window)redirected_, CompositeRedirectAutomatic);
            XSync(d, False);
        }
        g_errors = 0;
        XCompositeRedirectWindow(d, (Window)win->id, CompositeRedirectAutomatic);
        XSync(d, False);
        // asked again next time if the server refused (the window went)
        redirected_ = g_errors ? 0 : win->id;
    }

    const Pixmap pm = nameNow(d, (Window)win->id);
    Drawable source = 0;
    if (pm) {
        source = (Drawable)pm;
        lastSource_ = Source::Composite;
    } else {
        error_ = "the window has no Composite pixmap - it may have closed, or the "
                 "server may not be redirecting it";
        // Without a pixmap the window itself is still worth a try: on a
        // server that is not compositing, its contents are on screen and
        // readable. Anything in front of it lands in the picture then, which
        // is exactly the failure mode the Composite route avoids.
        source = (Drawable)win->id;
        lastSource_ = Source::Direct;
    }

    g_errors = 0;
    XImage* img = XGetImage(d, source, want.x, want.y, want.width, want.height,
                            AllPlanes, ZPixmap);
    const bool failed = !img || g_errors;
    if (pm) XFreePixmap(d, pm);
    if (failed) {
        if (img) XDestroyImage(img);
        error_ = "XGetImage failed on the window";
        lastSource_ = Source::None;
        return {};
    }

    cv::Mat out;
    if (img->bits_per_pixel == 32) {
        // BGRA in memory on every server worth the name; the alpha byte is
        // undefined for a redirected window, so it is dropped rather than
        // trusted.
        const cv::Mat wrapped(img->height, img->width, CV_8UC4, img->data,
                              (size_t)img->bytes_per_line);
        cv::cvtColor(wrapped, out, cv::COLOR_BGRA2BGR);
    } else if (img->bits_per_pixel == 24) {
        const cv::Mat wrapped(img->height, img->width, CV_8UC3, img->data,
                              (size_t)img->bytes_per_line);
        out = wrapped.clone();
    } else {
        // 16-bit and paletted servers exist but no one runs a game on one;
        // going the slow way keeps it correct rather than guessing at a mask.
        out.create(img->height, img->width, CV_8UC3);
        for (int y = 0; y < img->height; y++) {
            for (int x = 0; x < img->width; x++) {
                const unsigned long p = XGetPixel(img, x, y);
                out.at<cv::Vec3b>(y, x) = cv::Vec3b((uchar)(p & 0xFF),
                                                    (uchar)((p >> 8) & 0xFF),
                                                    (uchar)((p >> 16) & 0xFF));
            }
        }
    }
    XDestroyImage(img);
    error_.clear();
    return out;
}

}  // namespace SCMiner
