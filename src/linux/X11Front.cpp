// What is in front on a Linux desktop (LinuxWindows::frontNow): Qt's application state for Bedrock, and the window
// X11's window manager names active - _NET_ACTIVE_WINDOW on the root and that window's _NET_WM_PID - read once and
// again only after the root says it changed (PropertyNotify, which Qt selects on the root and hands to native event
// filters, as X11Hotkeys.cpp reads its keys): the overlay asks on every round of its window loop. And the pointer as X
// shows it (LinuxWindows::pointerNow), for the strip that takes the game's pointer.
#include "LinuxWindows.h"
#include "ScreenCapture.h"
#include "Win32ShimInternal.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QGuiApplication>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <sys/uio.h>
#include <unistd.h>

#include <xcb/xcb.h>
#include <xcb/xcbext.h>

namespace {

xcb_atom_t atomNamed(xcb_connection_t* c, const char* name) {
    xcb_intern_atom_reply_t* r =
        xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, (uint16_t)std::strlen(name), name), nullptr);
    const xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
    std::free(r);
    return a;
}

// A 32-bit property of `window`, empty where it has none
std::optional<std::uint32_t> property32(xcb_connection_t* c, xcb_window_t window, xcb_atom_t name, xcb_atom_t type) {
    std::optional<std::uint32_t> value;
    xcb_get_property_reply_t* r = xcb_get_property_reply(c, xcb_get_property(c, 0, window, name, type, 0, 1), nullptr);
    if (r && r->type == type && r->format == 32 && xcb_get_property_value_length(r) >= 4) {
        std::uint32_t v = 0;
        std::memcpy(&v, xcb_get_property_value(r), 4);
        value = v;
    }
    std::free(r);
    return value;
}

// The window named active and its process, read again after the root's PropertyNotify for _NET_ACTIVE_WINDOW
class ActiveWindow : public QAbstractNativeEventFilter {
public:
    ActiveWindow(xcb_connection_t* c, xcb_window_t root)
        : c_(c), root_(root), activeAtom_(atomNamed(c, "_NET_ACTIVE_WINDOW")), pidAtom_(atomNamed(c, "_NET_WM_PID")) {}

    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override {
        if (type != "xcb_generic_event_t") return false;
        const auto* event = static_cast<const xcb_generic_event_t*>(message);
        if ((event->response_type & ~0x80) == XCB_PROPERTY_NOTIFY) {
            const auto* p = reinterpret_cast<const xcb_property_notify_event_t*>(event);
            if (p->window == root_ && p->atom == activeAtom_) stale_ = true;
        }
        return false;   // Qt reads the root's properties too
    }

    // empty: no window manager names one
    const std::optional<std::uint32_t>& window() {
        refresh();
        return window_;
    }
    // ...its _NET_WM_PID, 0 where unknown
    std::uint32_t pid() {
        refresh();
        return pid_;
    }

private:
    void refresh() {
        if (!stale_) return;
        stale_ = false;
        window_ = activeAtom_ ? property32(c_, root_, activeAtom_, XCB_ATOM_WINDOW) : std::nullopt;
        pid_ = 0;
        if (window_ && *window_ && pidAtom_) pid_ = property32(c_, *window_, pidAtom_, XCB_ATOM_CARDINAL).value_or(0);
    }

    xcb_connection_t* c_;
    xcb_window_t root_;
    xcb_atom_t activeAtom_, pidAtom_;
    bool stale_ = true;
    std::optional<std::uint32_t> window_;
    std::uint32_t pid_ = 0;
};

// On Qt's own X11 connection, made at the first question; none where Qt does not run on X11
ActiveWindow* activeWindow() {
    static ActiveWindow* watch = []() -> ActiveWindow* {
        const bedrock_shim::X11Root x = bedrock_shim::qtX11Root();
        if (!x.c || !x.root) return nullptr;
        auto* w = new ActiveWindow(x.c, x.root);
        QCoreApplication::instance()->installNativeEventFilter(w);
        return w;
    }();
    return watch;
}

// The pointer asked for again at most every 100 ms: the window loop asks every round, each answer is two round trips
// (one with the cursor's picture), and the strip follows the game's pointer within a tenth of a second
constexpr auto POINTER_ASK = std::chrono::milliseconds(100);

// XFixes GetCursorImage (minor 4) as a raw request - no library beyond libxcb, as MarkerLabelX11 asks for SHAPE - on
// Qt's connection; false where the server has no XFIXES (asking for it there would end the connection)
bool cursorPicture(xcb_connection_t* c) {
    static xcb_extension_t xfixes = {"XFIXES", 0};
    const xcb_query_extension_reply_t* has = xcb_get_extension_data(c, &xfixes);
    if (!has || !has->present) return false;
    const auto ask = [c](std::uint8_t minor, std::uint8_t* body, std::size_t length) {
        struct iovec parts[3] = {};
        parts[2].iov_base = body;
        parts[2].iov_len = length;
        xcb_protocol_request_t request = {1, &xfixes, minor, 0};
        const unsigned sequence = xcb_send_request(c, XCB_REQUEST_CHECKED, parts + 2, &request);
        return sequence ? static_cast<std::uint8_t*>(xcb_wait_for_reply(c, sequence, nullptr)) : nullptr;
    };
    static const bool versionSaid = [&] {
        std::uint8_t version[12] = {};
        const std::uint32_t major = 4;
        std::memcpy(&version[4], &major, 4);
        std::free(ask(0, version, sizeof(version)));
        return true;
    }();
    (void)versionSaid;
    std::uint8_t body[4] = {};
    std::uint8_t* reply = ask(4, body, sizeof(body));
    if (!reply) return false;
    std::uint16_t width = 0, height = 0;
    std::uint32_t length = 0;
    std::memcpy(&length, reply + 4, 4);
    std::memcpy(&width, reply + 12, 2);
    std::memcpy(&height, reply + 14, 2);
    const std::size_t count = static_cast<std::size_t>(width) * height;
    const bool shown = length >= count && SCMiner::LinuxWindows::cursorShown(
                                              reinterpret_cast<const std::uint32_t*>(reply + 32), count);
    std::free(reply);
    return shown;
}

}  // namespace

namespace SCMiner {
namespace LinuxWindows {

OverlayStrip::Front frontNow() {
    const bool bedrock = QGuiApplication::applicationState() == Qt::ApplicationActive;
    ActiveWindow* active = activeWindow();
    if (!active) return bedrock ? OverlayStrip::Front::Bedrock : OverlayStrip::Front::None;
    return frontOf(bedrock, active->window(), active->pid(), static_cast<std::uint32_t>(getpid()),
                   ScreenCapture::x11GameWindow(), ScreenCapture::portalWay());
}

Pointer pointerNow() {
    static Pointer last;
    static std::chrono::steady_clock::time_point askedAt{};
    const auto now = std::chrono::steady_clock::now();
    if (askedAt.time_since_epoch().count() != 0 && now - askedAt < POINTER_ASK) return last;
    askedAt = now;
    last = Pointer{};
    const bedrock_shim::X11Root x = bedrock_shim::qtX11Root();
    if (!x.c || !x.root) return last;
    if (xcb_query_pointer_reply_t* q = xcb_query_pointer_reply(x.c, xcb_query_pointer(x.c, x.root), nullptr)) {
        last.x = q->root_x;
        last.y = q->root_y;
        std::free(q);
    }
    last.shown = cursorPicture(x.c);
    return last;
}

}  // namespace LinuxWindows
}  // namespace SCMiner
