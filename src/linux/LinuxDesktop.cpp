// Bedrock's side of the X11 desktop for the scan's portal picture
// (LinuxDesktop.h): asked on Qt's own connection, on the GUI's thread.
#ifndef _WIN32
#include "LinuxDesktop.h"

#include "MarkerLabelX11.h"
#include "ScreenCapture.h"
#include "Win32ShimInternal.h"

#include <QApplication>
#include <QGuiApplication>
#include <QWidget>

#include <sys/uio.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <cstring>

namespace SCMiner {
namespace LinuxDesktop {

std::vector<cv::Rect> monitorsOf(const std::uint8_t* bytes, std::size_t length, int* primary) {
    std::vector<cv::Rect> out;
    if (primary) *primary = -1;
    int named = -1;   // the primary's index in `out`
    // the reply's 32 bytes: its count of monitors at 12
    if (!bytes || length < 32 || bytes[0] != 1) return out;
    std::uint32_t count = 0;
    std::memcpy(&count, bytes + 12, 4);
    std::size_t at = 32;
    for (std::uint32_t i = 0; i < count; i++) {
        // MONITORINFO: name 4, primary 1, automatic 1, its outputs' count 2,
        // x 2, y 2, width 2, height 2, millimetres 4 + 4, the outputs 4 each
        if (at + 24 > length) return {};
        std::uint16_t outputs = 0, width = 0, height = 0;
        std::int16_t x = 0, y = 0;
        const bool isPrimary = bytes[at + 4] != 0;
        std::memcpy(&outputs, bytes + at + 6, 2);
        std::memcpy(&x, bytes + at + 8, 2);
        std::memcpy(&y, bytes + at + 10, 2);
        std::memcpy(&width, bytes + at + 12, 2);
        std::memcpy(&height, bytes + at + 14, 2);
        at += 24 + static_cast<std::size_t>(outputs) * 4;
        if (at > length) return {};
        if (width > 0 && height > 0) {
            if (isPrimary) named = static_cast<int>(out.size());
            out.emplace_back(x, y, width, height);
        }
    }
    if (primary) *primary = named;
    return out;
}

cv::Rect onTop(const cv::Rect& inside, const int frame[4], bool overrideRedirect, bool bedrockFocused) {
    if (inside.width <= 0 || inside.height <= 0) return {};
    if (overrideRedirect) return inside;
    if (!bedrockFocused) return {};
    // the window manager's frame round it: its title bar is Bedrock's too
    const int left = frame ? (std::max)(0, frame[0]) : 0, right = frame ? (std::max)(0, frame[1]) : 0;
    const int top = frame ? (std::max)(0, frame[2]) : 0, bottom = frame ? (std::max)(0, frame[3]) : 0;
    return cv::Rect(inside.x - left, inside.y - top, inside.width + left + right, inside.height + top + bottom);
}

namespace {

xcb_extension_t randrExtension = {"RANDR", 0};

// RandR 1.5's GetMonitors (minor opcode 42) of `root`: the monitors on the
// root, active ones only, and which of them is the primary (monitorsOf).
// Empty where the server has no RandR 1.5.
std::vector<cv::Rect> askMonitors(xcb_connection_t* c, xcb_window_t root, int* primary) {
    *primary = -1;
    const xcb_query_extension_reply_t* randr = xcb_get_extension_data(c, &randrExtension);
    if (!randr || !randr->present) return {};
    std::uint8_t request[12] = {};
    request[1] = 42;
    const std::uint16_t words = 3;
    std::memcpy(request + 2, &words, 2);
    std::memcpy(request + 4, &root, 4);
    request[8] = 1;   // get_active
    struct iovec parts[3] = {};
    parts[2].iov_base = request;
    parts[2].iov_len = sizeof(request);
    xcb_protocol_request_t asked{};
    asked.count = 1;
    asked.ext = &randrExtension;
    asked.opcode = 42;
    asked.isvoid = 0;
    const unsigned sequence = xcb_send_request(c, XCB_REQUEST_CHECKED, parts + 2, &asked);
    if (!sequence) return {};
    xcb_generic_error_t* error = nullptr;
    void* reply = xcb_wait_for_reply(c, sequence, &error);
    free(error);
    if (!reply) return {};
    std::uint32_t more = 0;
    std::memcpy(&more, static_cast<const std::uint8_t*>(reply) + 4, 4);
    const std::vector<cv::Rect> monitors =
        monitorsOf(static_cast<const std::uint8_t*>(reply), 32 + static_cast<std::size_t>(more) * 4, primary);
    free(reply);
    return monitors;
}

xcb_atom_t atomNamed(xcb_connection_t* c, const char* name) {
    xcb_intern_atom_reply_t* r =
        xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, static_cast<std::uint16_t>(std::strlen(name)), name), nullptr);
    const xcb_atom_t atom = r ? r->atom : 0;
    free(r);
    return atom;
}

struct Look {
    xcb_connection_t* c = nullptr;
    xcb_window_t root = 0;
    xcb_atom_t frameExtents = 0;
    std::vector<cv::Rect> monitors;
    int primary = -1;
    std::chrono::steady_clock::time_point monitorsAsked{};

    ScreenCapture::Desktop operator()() {
        ScreenCapture::Desktop out;
        // the monitors every two seconds: they change when the player plugs one in
        const auto now = std::chrono::steady_clock::now();
        if (monitors.empty() || now - monitorsAsked > std::chrono::seconds(2)) {
            monitorsAsked = now;
            monitors = askMonitors(c, root, &primary);
            if (monitors.empty()) {
                // no RandR 1.5: the root as the one monitor
                if (xcb_get_geometry_reply_t* g = xcb_get_geometry_reply(c, xcb_get_geometry(c, root), nullptr)) {
                    monitors.emplace_back(0, 0, g->width, g->height);
                    free(g);
                }
            }
        }
        out.monitors = monitors;
        out.primary = primary;

        // Bedrock's windows on the screen: all the questions first, one wait
        const bool focused = QGuiApplication::focusWindow() != nullptr;
        struct Asked {
            xcb_window_t window;
            xcb_get_window_attributes_cookie_t attributes;
            xcb_get_geometry_cookie_t geometry;
            xcb_translate_coordinates_cookie_t where;
            xcb_get_property_cookie_t frame;
        };
        std::vector<Asked> asked;
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (!w || !w->isVisible() || w->isMinimized() || !w->testAttribute(Qt::WA_WState_Created)) continue;
            // not the frame round the search area: put away before every look
            const HWND h = bedrock_shim::handleOf(w);
            if (h && h->className == L"SCMinerOverlay") continue;
            const auto id = static_cast<xcb_window_t>(w->winId());
            if (!id) continue;
            xcb_get_property_cookie_t frame{};
            if (frameExtents) frame = xcb_get_property(c, 0, id, frameExtents, XCB_ATOM_CARDINAL, 0, 4);
            asked.push_back({id, xcb_get_window_attributes(c, id), xcb_get_geometry(c, id),
                             xcb_translate_coordinates(c, id, root, 0, 0), frame});
        }
        for (const Asked& a : asked) {
            bool overrideRedirect = false, viewable = false;
            if (xcb_get_window_attributes_reply_t* r = xcb_get_window_attributes_reply(c, a.attributes, nullptr)) {
                overrideRedirect = r->override_redirect != 0;
                viewable = r->map_state == XCB_MAP_STATE_VIEWABLE;
                free(r);
            }
            cv::Size size;
            if (xcb_get_geometry_reply_t* g = xcb_get_geometry_reply(c, a.geometry, nullptr)) {
                size = cv::Size(g->width, g->height);
                free(g);
            }
            cv::Point at;
            bool placed = false;
            if (xcb_translate_coordinates_reply_t* t = xcb_translate_coordinates_reply(c, a.where, nullptr)) {
                at = cv::Point(t->dst_x, t->dst_y);
                placed = t->same_screen != 0;
                free(t);
            }
            int frame[4] = {0, 0, 0, 0};
            if (xcb_get_property_reply_t* p = a.frame.sequence ? xcb_get_property_reply(c, a.frame, nullptr) : nullptr) {
                if (p->format == 32 && xcb_get_property_value_length(p) >= 16) {
                    std::uint32_t extents[4];
                    std::memcpy(extents, xcb_get_property_value(p), 16);
                    for (int i = 0; i < 4; i++) frame[i] = static_cast<int>((std::min)(extents[i], 4096u));
                }
                free(p);
            }
            if (!viewable || !placed) continue;
            const cv::Rect r = onTop(cv::Rect(at, size), frame, overrideRedirect, focused);
            if (r.area() > 0) out.ownOnTop.push_back(r);
        }
        // ...and the marker label, on a connection of its own, where it stood lately
        for (const cv::Rect& r : MarkerLabelX11::recentOnRoot()) out.ownOnTop.push_back(r);
        return out;
    }
};

}  // namespace

void install() {
    auto* x11 = qApp ? qApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr;
    xcb_connection_t* c = x11 ? x11->connection() : nullptr;
    if (!c) return;
    const xcb_setup_t* setup = xcb_get_setup(c);
    xcb_screen_iterator_t screens = xcb_setup_roots_iterator(setup);
    if (!screens.rem) return;
    auto look = std::make_shared<Look>();
    look->c = c;
    look->root = screens.data->root;
    look->frameExtents = atomNamed(c, "_NET_FRAME_EXTENTS");
    xcb_prefetch_extension_data(c, &randrExtension);
    ScreenCapture::setDesktop([look] { return (*look)(); });
}

}  // namespace LinuxDesktop
}  // namespace SCMiner

#endif
