// The marker label's window and its follower thread on Linux (MarkerLabelX11.h):
// an X11 window on the thread's own xcb connection, the steps as Windows'
// MarkerLabelWindow.cpp takes them.
#ifndef _WIN32
#include "MarkerLabelX11.h"

#include <sys/uio.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <opencv2/imgproc.hpp>

#include "LinuxWindows.h"
#include "MarkerLabelFiles.h"
#include "PortalCapture.h"
#include "ScreenCapture.h"

namespace SCMiner {

using MarkerLabelFiles::rectText;
#ifdef BEDROCK_DEV_TOOLS
using MarkerLabelFiles::writeDiary;
using MarkerLabelFiles::writeDiaryPictures;
#endif

// ---- the pure part: what goes to the server ----

namespace MarkerLabelX11 {

cv::Rect onRoot(const cv::Rect& inWindow, const cv::Point& windowOnRoot) {
    return cv::Rect(inWindow.tl() + windowOnRoot, inWindow.size());
}

std::vector<std::uint8_t> argbBytes(const MarkerLabel::Picture& picture) {
    std::vector<std::uint8_t> out(picture.pixels.size() * 4);
    for (size_t i = 0; i < picture.pixels.size(); i++) {
        const std::uint32_t px = picture.pixels[i];
        out[i * 4 + 0] = static_cast<std::uint8_t>(px & 0xFF);
        out[i * 4 + 1] = static_cast<std::uint8_t>((px >> 8) & 0xFF);
        out[i * 4 + 2] = static_cast<std::uint8_t>((px >> 16) & 0xFF);
        out[i * 4 + 3] = static_cast<std::uint8_t>(px >> 24);
    }
    return out;
}

std::vector<std::uint8_t> opaqueBytes(const MarkerLabel::Picture& picture) {
    std::vector<std::uint8_t> out(picture.pixels.size() * 4, 0);
    for (size_t i = 0; i < picture.pixels.size(); i++) {
        const std::uint32_t px = picture.pixels[i];
        const int a = static_cast<int>(px >> 24);
        if (a == 0) continue;
        for (int k = 0; k < 3; k++) {
            const int c = static_cast<int>((px >> (8 * k)) & 0xFF);
            out[i * 4 + k] = static_cast<std::uint8_t>((std::min)(255, (c * 255 + a / 2) / a));
        }
        out[i * 4 + 3] = 0xFF;
    }
    return out;
}

std::vector<cv::Rect> shapeOf(const MarkerLabel::Picture& picture) {
    std::vector<cv::Rect> out;
    if (picture.width <= 0 || picture.height <= 0 ||
        picture.pixels.size() != static_cast<size_t>(picture.width) * picture.height) {
        return out;
    }
    // runs of rows with the same spans make one band of rectangles
    std::vector<std::pair<int, int>> band;
    int bandFrom = 0;
    auto close = [&](int to) {
        for (const auto& s : band) out.emplace_back(s.first, bandFrom, s.second - s.first, to - bandFrom);
    };
    for (int y = 0; y < picture.height; y++) {
        std::vector<std::pair<int, int>> spans;
        const std::uint32_t* line = picture.pixels.data() + static_cast<size_t>(y) * picture.width;
        int x = 0;
        while (x < picture.width) {
            while (x < picture.width && static_cast<int>(line[x] >> 24) < SHAPE_ALPHA) x++;
            const int begin = x;
            while (x < picture.width && static_cast<int>(line[x] >> 24) >= SHAPE_ALPHA) x++;
            if (x > begin) spans.emplace_back(begin, x);
        }
        if (y == 0 || spans != band) {
            if (y > 0) close(y);
            band = spans;
            bandFrom = y;
        }
    }
    close(picture.height);
    return out;
}

std::vector<std::uint8_t> shapeRectangles(std::uint32_t window, std::uint8_t kind, const std::vector<cv::Rect>& rects) {
    std::vector<std::uint8_t> out(16 + rects.size() * 8, 0);
    auto put16 = [&](size_t at, std::uint16_t v) { std::memcpy(&out[at], &v, 2); };
    auto put32 = [&](size_t at, std::uint32_t v) { std::memcpy(&out[at], &v, 4); };
    out[0] = 0;   // SHAPE's major opcode, the server's: xcb puts it in
    out[1] = 1;   // Rectangles
    put16(2, static_cast<std::uint16_t>(out.size() / 4));
    out[4] = 0;   // Set
    out[5] = kind;
    out[6] = 0;   // Unsorted: the server orders them
    put32(8, window);
    // x and y offset 0
    for (size_t i = 0; i < rects.size(); i++) {
        const cv::Rect& r = rects[i];
        put16(16 + i * 8 + 0, static_cast<std::uint16_t>(static_cast<std::int16_t>(r.x)));
        put16(16 + i * 8 + 2, static_cast<std::uint16_t>(static_cast<std::int16_t>(r.y)));
        put16(16 + i * 8 + 4, static_cast<std::uint16_t>(r.width));
        put16(16 + i * 8 + 6, static_cast<std::uint16_t>(r.height));
    }
    return out;
}

std::vector<cv::Rect> inputRegion() {
    return {};
}

Configure moveAbove(const cv::Point& at) {
    Configure c;
    c.mask = XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_STACK_MODE;
    c.values = {static_cast<std::uint32_t>(at.x), static_cast<std::uint32_t>(at.y), XCB_STACK_MODE_ABOVE};
    return c;
}

Configure placeAbove(const cv::Rect& at) {
    Configure c;
    c.mask = XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT |
             XCB_CONFIG_WINDOW_STACK_MODE;
    c.values = {static_cast<std::uint32_t>(at.x), static_cast<std::uint32_t>(at.y),
                static_cast<std::uint32_t>((std::max)(1, at.width)), static_cast<std::uint32_t>((std::max)(1, at.height)),
                XCB_STACK_MODE_ABOVE};
    return c;
}

bool gameInFront(const std::optional<std::uint32_t>& active, std::uint32_t game, bool gameViewable,
                 std::uint32_t activePid, std::uint32_t ownPid) {
    if (!game || !gameViewable) return false;
    if (!active) return true;
    if (*active == game) return true;
    return *active != 0 && activePid != 0 && activePid == ownPid;
}

std::uint32_t programActive(std::uint32_t active, bool overrideRedirect, bool ours) {
    return overrideRedirect && !ours ? 0 : active;
}

bool waylandGameInFront(const std::optional<std::uint32_t>& active, std::uint32_t activePid, std::uint32_t ownPid) {
    if (!active || *active == 0) return true;
    return activePid != 0 && activePid == ownPid;
}

cv::Size sizeInFrame(cv::Size bitmap, const cv::Rect& onRoot, cv::Size frame) {
    if (onRoot.width <= 0 || onRoot.height <= 0 || frame.width <= 0 || frame.height <= 0) return bitmap;
    return cv::Size(static_cast<int>(std::lround(static_cast<double>(bitmap.width) * frame.width / onRoot.width)),
                    static_cast<int>(std::lround(static_cast<double>(bitmap.height) * frame.height / onRoot.height)));
}

void Trail::at(const cv::Rect& rect, double nowS) {
    if (now_ && *now_ != rect) left_.emplace_back(nowS, *now_);
    now_ = rect;
    // places older than any trail is kept for go
    left_.erase(std::remove_if(left_.begin(), left_.end(), [&](const auto& l) { return nowS - l.first > 2.0; }),
                left_.end());
}

void Trail::hidden(double nowS) {
    if (now_) left_.emplace_back(nowS, *now_);
    now_.reset();
}

std::vector<cv::Rect> Trail::recent(double nowS, double keepS) const {
    std::vector<cv::Rect> out;
    if (now_) out.push_back(*now_);
    for (const auto& [left, rect] : left_) {
        if (nowS - left <= keepS) out.push_back(rect);
    }
    return out;
}

std::string compositorSelection(int screen) {
    return "_NET_WM_CM_S" + std::to_string(screen);
}

bool newFrame(const cv::Mat& last, const cv::Rect& lastBox, const cv::Mat& view, const cv::Rect& box) {
    const cv::Rect both = lastBox & box;
    if (last.empty() || view.empty() || both.area() <= 0 || last.size() != lastBox.size() || view.size() != box.size() ||
        last.type() != view.type()) {
        return true;
    }
    return cv::norm(last(both - lastBox.tl()), view(both - box.tl()), cv::NORM_INF) > 0.0;
}

}  // namespace MarkerLabelX11

// ---- the thread's connection ----

namespace {

xcb_extension_t compositeExtension = {"Composite", 0};
xcb_extension_t shapeExtension = {"SHAPE", 0};

// An extension's request through libxcb's own interface (xcbext.h): `bytes`
// with their 4-byte header, padded to 4. The sequence number, 0 when not sent.
unsigned sendExtension(xcb_connection_t* c, xcb_extension_t* ext, std::uint8_t opcode, std::vector<std::uint8_t> bytes,
                       bool isVoid, bool checked) {
    bytes.resize((bytes.size() + 3) & ~static_cast<size_t>(3), 0);
    if (bytes.size() < 4) return 0;
    // two slots before the request's own: xcb's, as its generated requests leave them
    struct iovec parts[3] = {};
    parts[2].iov_base = bytes.data();
    parts[2].iov_len = bytes.size();
    xcb_protocol_request_t request{};
    request.count = 1;
    request.ext = ext;
    request.opcode = opcode;
    request.isvoid = isVoid ? 1 : 0;
    return xcb_send_request(c, checked ? XCB_REQUEST_CHECKED : 0, parts + 2, &request);
}

std::vector<std::uint8_t> windowRequest(std::uint8_t minor, std::uint32_t window, std::uint32_t more) {
    std::vector<std::uint8_t> out(12, 0);
    out[1] = minor;
    out[2] = 3;
    std::memcpy(&out[4], &window, 4);
    std::memcpy(&out[8], &more, 4);
    return out;
}

double seconds(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double>(t.time_since_epoch()).count();
}

// The label's trail (MarkerLabelX11::recentOnRoot)
std::mutex g_trailLock;
MarkerLabelX11::Trail g_trail;

void trailAt(const cv::Rect& at) {
    std::lock_guard<std::mutex> hold(g_trailLock);
    g_trail.at(at, seconds(std::chrono::steady_clock::now()));
}

void trailHidden() {
    std::lock_guard<std::mutex> hold(g_trailLock);
    g_trail.hidden(seconds(std::chrono::steady_clock::now()));
}

}  // namespace

std::vector<cv::Rect> MarkerLabelX11::recentOnRoot() {
    std::lock_guard<std::mutex> hold(g_trailLock);
    return g_trail.recent(seconds(std::chrono::steady_clock::now()), TRAIL_S);
}

struct MarkerLabelWindow::X {
    xcb_connection_t* c = nullptr;
    xcb_window_t root = 0, window = 0;
    xcb_visualid_t visual = 0;
    std::uint8_t depth = 0;
    xcb_colormap_t colormap = 0;
    xcb_pixmap_t picture = 0;      // the label's picture: the window's background
    bool argb = false;             // a compositor runs: a 32-bit ARGB window
    bool shape = false;            // SHAPE 1.1: the input region, the opaque card's shape
    bool composite = false;        // Composite 0.2: the game window's pixmap
    xcb_atom_t activeAtom = 0, pidAtom = 0;
    xcb_window_t redirected = 0;   // the game window this connection asked to have redirected
    std::string problem;           // why there is no window (the diary)
    cv::Mat lastView;              // the last box grabbed, and where (a new frame or not)
    cv::Rect lastBox;

    // What the server says about the game this tick
    struct Game {
        std::optional<std::uint32_t> active;   // _NET_ACTIVE_WINDOW; empty: no window manager names one
        std::uint32_t activePid = 0;           // ...its _NET_WM_PID, where it is not the game
        bool viewable = false;                 // the game's window mapped and shown
        bool placed = false;                   // ...and where it stands on the root known
        cv::Point origin;
    };

    ~X() { close(); }
    bool ok() const { return c && window && !xcb_connection_has_error(c); }

    xcb_atom_t atom(const std::string& name) {
        xcb_intern_atom_reply_t* r =
            xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, static_cast<std::uint16_t>(name.size()), name.c_str()), nullptr);
        const xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
        free(r);
        return a;
    }

    bool open() {
        int screenNumber = 0;
        c = xcb_connect(nullptr, &screenNumber);
        if (!c || xcb_connection_has_error(c)) {
            problem = "no X display to talk to (DISPLAY)";
            if (c) xcb_disconnect(c);
            c = nullptr;
            return false;
        }
        xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(c));
        for (int i = 0; i < screenNumber && it.rem; i++) xcb_screen_next(&it);
        if (!it.rem) {
            problem = "the display has no screen " + std::to_string(screenNumber);
            close();
            return false;
        }
        const xcb_screen_t* screen = it.data;
        root = screen->root;

        const xcb_query_extension_reply_t* has = xcb_get_extension_data(c, &compositeExtension);
        if (has && has->present) {
            std::vector<std::uint8_t> ask(12, 0);
            ask[2] = 3;
            const std::uint32_t major = 0, minor = 4;
            std::memcpy(&ask[4], &major, 4);
            std::memcpy(&ask[8], &minor, 4);
            const unsigned seq = sendExtension(c, &compositeExtension, 0, ask, false, false);
            std::uint8_t* r = seq ? static_cast<std::uint8_t*>(xcb_wait_for_reply(c, seq, nullptr)) : nullptr;
            if (r) {
                std::uint32_t gotMajor = 0, gotMinor = 0;
                std::memcpy(&gotMajor, r + 8, 4);
                std::memcpy(&gotMinor, r + 12, 4);
                composite = gotMajor > 0 || gotMinor >= 2;   // NameWindowPixmap came with 0.2
            }
            free(r);
        }
        has = xcb_get_extension_data(c, &shapeExtension);
        if (has && has->present) {
            std::vector<std::uint8_t> ask(4, 0);
            ask[2] = 1;
            const unsigned seq = sendExtension(c, &shapeExtension, 0, ask, false, false);
            std::uint8_t* r = seq ? static_cast<std::uint8_t*>(xcb_wait_for_reply(c, seq, nullptr)) : nullptr;
            if (r) {
                std::uint16_t gotMajor = 0, gotMinor = 0;
                std::memcpy(&gotMajor, r + 8, 2);
                std::memcpy(&gotMinor, r + 10, 2);
                shape = gotMajor > 1 || (gotMajor == 1 && gotMinor >= 1);   // input regions came with 1.1
            }
            free(r);
        }
        activeAtom = atom("_NET_ACTIVE_WINDOW");
        pidAtom = atom("_NET_WM_PID");

        // a compositor: it owns _NET_WM_CM_S<n>; then a 32-bit TrueColor visual
        bool compositing = false;
        if (const xcb_atom_t cm = atom(MarkerLabelX11::compositorSelection(screenNumber))) {
            xcb_get_selection_owner_reply_t* owner =
                xcb_get_selection_owner_reply(c, xcb_get_selection_owner(c, cm), nullptr);
            compositing = owner && owner->owner != XCB_NONE;
            free(owner);
        }
        if (compositing) {
            for (xcb_depth_iterator_t d = xcb_screen_allowed_depths_iterator(screen); d.rem && !visual;
                 xcb_depth_next(&d)) {
                if (d.data->depth != 32) continue;
                for (xcb_visualtype_iterator_t v = xcb_depth_visuals_iterator(d.data); v.rem; xcb_visualtype_next(&v)) {
                    if (v.data->_class == XCB_VISUAL_CLASS_TRUE_COLOR) {
                        visual = v.data->visual_id;
                        break;
                    }
                }
            }
        }
        window = xcb_generate_id(c);
        if (visual) {
            argb = true;
            depth = 32;
            colormap = xcb_generate_id(c);
            xcb_create_colormap(c, XCB_COLORMAP_ALLOC_NONE, colormap, root, visual);
            // background and border clear, out of the window manager's hands
            const std::uint32_t values[] = {0, 0, 1, colormap};
            xcb_create_window(c, depth, window, root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, visual,
                              XCB_CW_BACK_PIXEL | XCB_CW_BORDER_PIXEL | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_COLORMAP,
                              values);
        } else {
            visual = screen->root_visual;
            depth = screen->root_depth;
            const std::uint32_t values[] = {screen->black_pixel, 1};
            xcb_create_window(c, XCB_COPY_FROM_PARENT, window, root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                              XCB_COPY_FROM_PARENT, XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT, values);
        }
        const std::string name = "Bedrock marker label";
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, window, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8,
                            static_cast<std::uint32_t>(name.size()), name.c_str());
        const char wmClass[] = "bedrock-label\0Bedrock";
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, window, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, sizeof(wmClass),
                            wmClass);
        const std::uint32_t pid = static_cast<std::uint32_t>(getpid());
        if (pidAtom) xcb_change_property(c, XCB_PROP_MODE_REPLACE, window, pidAtom, XCB_ATOM_CARDINAL, 32, 1, &pid);
        // gamescope (SteamOS's game mode) shows it over the game only so (LinuxWindows.h)
        if (const xcb_atom_t overlay = atom(LinuxWindows::GAMESCOPE_OVERLAY)) {
            const std::uint32_t on = 1;
            xcb_change_property(c, XCB_PROP_MODE_REPLACE, window, overlay, XCB_ATOM_CARDINAL, 32, 1, &on);
        }
        // no input region: every click goes through to the game
        if (shape) {
            sendExtension(c, &shapeExtension, 1,
                          MarkerLabelX11::shapeRectangles(window, MarkerLabelX11::SHAPE_INPUT, MarkerLabelX11::inputRegion()),
                          true, false);
        }
        xcb_flush(c);
        if (xcb_connection_has_error(c)) {
            problem = "the X connection broke while the window was made";
            close();
            return false;
        }
        return true;
    }

    void close() {
        if (!c) return;
        if (picture) xcb_free_pixmap(c, picture);
        if (window) xcb_destroy_window(c, window);
        if (colormap) xcb_free_colormap(c, colormap);
        xcb_flush(c);
        xcb_disconnect(c);
        c = nullptr;
        window = picture = colormap = 0;
    }

    // what came in without being asked for: errors of requests nobody waits
    // on (the game's window gone between two steps), events
    void drain() {
        while (xcb_generic_event_t* e = xcb_poll_for_event(c)) free(e);
    }

    void putPicture(const MarkerLabel::Picture& p) {
        if (!ok() || p.width <= 0 || p.height <= 0 || p.pixels.size() != static_cast<size_t>(p.width) * p.height) return;
        if (picture) xcb_free_pixmap(c, picture);
        picture = xcb_generate_id(c);
        xcb_create_pixmap(c, depth, picture, window, static_cast<std::uint16_t>(p.width), static_cast<std::uint16_t>(p.height));
        const xcb_gcontext_t gc = xcb_generate_id(c);
        xcb_create_gc(c, gc, picture, 0, nullptr);
        const std::vector<std::uint8_t> bytes = argb ? MarkerLabelX11::argbBytes(p) : MarkerLabelX11::opaqueBytes(p);
        const size_t row = static_cast<size_t>(p.width) * 4;
        // in requests the server takes without BIG-REQUESTS
        const size_t room = (std::min<size_t>)(static_cast<size_t>(xcb_get_maximum_request_length(c)) * 4, 262140) - 64;
        const int rows = static_cast<int>((std::max<size_t>)(1, room / row));
        for (int y = 0; y < p.height; y += rows) {
            const int n = (std::min)(rows, p.height - y);
            xcb_put_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, picture, gc, static_cast<std::uint16_t>(p.width),
                          static_cast<std::uint16_t>(n), 0, static_cast<std::int16_t>(y), 0, depth,
                          static_cast<std::uint32_t>(n * row), bytes.data() + static_cast<size_t>(y) * row);
        }
        xcb_free_gc(c, gc);
        xcb_change_window_attributes(c, window, XCB_CW_BACK_PIXMAP, &picture);
        // no compositor: the card's rounded shape is the window's
        if (!argb && shape) {
            sendExtension(c, &shapeExtension, 1,
                          MarkerLabelX11::shapeRectangles(window, MarkerLabelX11::SHAPE_BOUNDING, MarkerLabelX11::shapeOf(p)),
                          true, false);
        }
        xcb_flush(c);
    }

    void show(const cv::Rect& at) {
        const MarkerLabelX11::Configure place = MarkerLabelX11::placeAbove(at);
        xcb_configure_window(c, window, place.mask, place.values.data());
        xcb_map_window(c, window);
        xcb_clear_area(c, 0, window, 0, 0, 0, 0);
        xcb_flush(c);
    }

    void move(const cv::Point& at) {
        const MarkerLabelX11::Configure place = MarkerLabelX11::moveAbove(at);
        xcb_configure_window(c, window, place.mask, place.values.data());
        xcb_flush(c);
    }

    void hide() {
        xcb_unmap_window(c, window);
        xcb_flush(c);
    }

    // Where the window really stands, as the server has it (the diary)
    cv::Rect where() {
        xcb_get_geometry_reply_t* g = xcb_get_geometry_reply(c, xcb_get_geometry(c, window), nullptr);
        const cv::Rect r = g ? cv::Rect(g->x, g->y, g->width, g->height) : cv::Rect();
        free(g);
        return r;
    }

    Game look(std::uint32_t game) {
        Game out;
        const xcb_get_property_cookie_t active = xcb_get_property(c, 0, root, activeAtom, XCB_ATOM_WINDOW, 0, 1);
        xcb_get_window_attributes_cookie_t attributes{};
        xcb_translate_coordinates_cookie_t where{};
        if (game) {
            attributes = xcb_get_window_attributes(c, game);
            where = xcb_translate_coordinates(c, game, root, 0, 0);
        }
        if (xcb_get_property_reply_t* r = xcb_get_property_reply(c, active, nullptr)) {
            if (r->type == XCB_ATOM_WINDOW && r->format == 32 && xcb_get_property_value_length(r) >= 4) {
                std::uint32_t id = 0;
                std::memcpy(&id, xcb_get_property_value(r), 4);
                out.active = id;
            }
            free(r);
        }
        if (game) {
            if (xcb_get_window_attributes_reply_t* a = xcb_get_window_attributes_reply(c, attributes, nullptr)) {
                out.viewable = a->map_state == XCB_MAP_STATE_VIEWABLE;
                free(a);
            }
            if (xcb_translate_coordinates_reply_t* w = xcb_translate_coordinates_reply(c, where, nullptr)) {
                out.placed = w->same_screen != 0;
                out.origin = cv::Point(w->dst_x, w->dst_y);
                free(w);
            }
        }
        if (out.active && *out.active && *out.active != game && pidAtom) {
            xcb_get_property_reply_t* r =
                xcb_get_property_reply(c, xcb_get_property(c, 0, *out.active, pidAtom, XCB_ATOM_CARDINAL, 0, 1), nullptr);
            if (r && r->format == 32 && xcb_get_property_value_length(r) >= 4) {
                std::memcpy(&out.activePid, xcb_get_property_value(r), 4);
            }
            free(r);
            xcb_get_window_attributes_reply_t* a =
                xcb_get_window_attributes_reply(c, xcb_get_window_attributes(c, *out.active), nullptr);
            const bool ours = out.activePid == static_cast<std::uint32_t>(getpid());
            out.active = MarkerLabelX11::programActive(*out.active, a && a->override_redirect, ours);
            free(a);
        }
        return out;
    }

    // The follower's box out of the game window's own pixmap, named for this
    // grab (LinuxCapture's way: a pixmap kept stops following the window),
    // as BGR; empty when the window could not be read. Where the window has
    // no pixmap to name, the window itself, as LinuxCapture falls back - and
    // its redirection is asked for again at the next grab: a game that came
    // back under the id of the one before (the X server hands a new client
    // the same ids) is another window. `fresh`: the box shows another frame
    // than the last grab did where the two overlap.
    cv::Mat grab(std::uint32_t game, const cv::Rect& box, bool* fresh) {
        if (fresh) *fresh = false;
        if (!ok() || !composite || !game || box.width <= 0 || box.height <= 0) return {};
        if (redirected != game) {
            // the scan's own connection redirects it as well; asked here too,
            // once a window, so this one's naming never hangs on that one
            const unsigned seq = sendExtension(c, &compositeExtension, 1, windowRequest(1, game, 0), true, true);
            xcb_generic_error_t* e = seq ? xcb_request_check(c, xcb_void_cookie_t{seq}) : nullptr;
            redirected = (seq && !e) ? game : 0;
            free(e);
            if (!redirected) return {};
        }
        const xcb_pixmap_t pixmap = xcb_generate_id(c);
        const unsigned named = sendExtension(c, &compositeExtension, 6, windowRequest(6, game, pixmap), true, true);
        const xcb_get_image_cookie_t asked =
            xcb_get_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, pixmap, static_cast<std::int16_t>(box.x),
                          static_cast<std::int16_t>(box.y), static_cast<std::uint16_t>(box.width),
                          static_cast<std::uint16_t>(box.height), ~0u);
        xcb_generic_error_t* error = nullptr;
        xcb_get_image_reply_t* reply = xcb_get_image_reply(c, asked, &error);
        xcb_generic_error_t* namingError = named ? xcb_request_check(c, xcb_void_cookie_t{named}) : nullptr;
        // an id the server never bound is not freed
        if (named && !namingError) xcb_free_pixmap(c, pixmap);
        if (!named || namingError) {
            redirected = 0;
            if (reply) free(reply);
            free(error);
            error = nullptr;
            reply = xcb_get_image_reply(
                c,
                xcb_get_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, game, static_cast<std::int16_t>(box.x),
                              static_cast<std::int16_t>(box.y), static_cast<std::uint16_t>(box.width),
                              static_cast<std::uint16_t>(box.height), ~0u),
                &error);
        }
        free(namingError);
        free(error);
        cv::Mat out;
        if (reply) {
            // 32 bits a pixel at depth 24 and 32, rows padded to 32 bits: none
            if (xcb_get_image_data_length(reply) >= box.width * box.height * 4) {
                const cv::Mat bgra(box.height, box.width, CV_8UC4, xcb_get_image_data(reply));
                cv::cvtColor(bgra, out, cv::COLOR_BGRA2BGR);
            }
            free(reply);
        }
        if (!out.empty()) {
            if (fresh) *fresh = MarkerLabelX11::newFrame(lastView, lastBox, out, box);
            lastView = out;
            lastBox = box;
        }
        return out;
    }
};

// ---- the label: what the main thread hands over ----

MarkerLabelWindow::MarkerLabelWindow(GameWindow game, double displayHz) : game_(std::move(game)) {
    const double hz = std::clamp(displayHz > 1.0 ? displayHz : 60.0, 30.0, 60.0);
    tick_ = std::chrono::microseconds(static_cast<long long>(1000000.0 / hz));
    thread_ = std::thread([this] { run(); });
}

MarkerLabelWindow::~MarkerLabelWindow() {
    stop_ = true;
    {
        std::lock_guard<std::mutex> hold(wakeLock_);
        woken_ = true;
    }
    wake_.notify_one();
    if (thread_.joinable()) thread_.join();
}

void MarkerLabelWindow::sighted(int value, const cv::Rect& plate, const cv::Mat& crop, const cv::Point& cropAt,
                                const cv::Rect& viewport, const cv::Rect& digits) {
    const cv::Rect inCrop = cv::Rect(plate.tl() - cropAt, plate.size()) & cv::Rect(0, 0, crop.cols, crop.rows);
    if (crop.empty() || inCrop.width < 4 || inCrop.height < 4) return;
    {
        std::lock_guard<std::mutex> hold(lock_);
        const bool again = armed_ && value == value_ && upSince_.has_value() && !platePictures_.empty();
        if (!again) {
            plate_ = cv::Rect(inCrop.tl() + cropAt, inCrop.size());
            platePictures_.begin(crop(inCrop));
            ink_ = MarkerLabel::inkAbout(crop, inCrop, digits.area() > 0 ? digits - cropAt : cv::Rect());
            row_ = digits.area() > 0 ? (digits - cropAt - inCrop.tl()) & cv::Rect(0, 0, inCrop.width, inCrop.height)
                                     : cv::Rect();
            upSince_.reset();
            newSighting_ = true;
        } else {
            renewedAt_.reset();
            if (const auto at = platePictures_.renew(crop)) {
                if (!followedLately_) renewedAt_ = cv::Rect(at->tl() + cropAt, at->size());
            }
            widenOnce_ = true;
        }
        armed_ = true;
        value_ = value;
        viewport_ = viewport;
        sighting_++;
    }
    {
        std::lock_guard<std::mutex> hold(wakeLock_);
        woken_ = true;
    }
    wake_.notify_one();
}

void MarkerLabelWindow::setPicture(int width, int height, std::vector<std::uint32_t> pixels) {
    if (width <= 0 || height <= 0 || pixels.size() != static_cast<size_t>(width) * height) return;
    std::lock_guard<std::mutex> hold(lock_);
    pixels_ = std::move(pixels);
    pictureSize_ = cv::Size(width, height);
    pictureNew_ = true;
}

void MarkerLabelWindow::allow(bool allowed, int valueOnShow, const char* why) {
    std::lock_guard<std::mutex> hold(lock_);
    allowed_ = allowed;
    if (!allowed && why && notAllowed_ != why) notAllowed_ = why;
    if (!allowed || valueOnShow != value_) {
        if (armed_ || (!allowed && why)) {
            disarmed_ = !allowed ? (why ? std::string(why) : std::string("not allowed"))
                                 : "the overlay shows " + std::to_string(valueOnShow) + ", the label was for " +
                                       std::to_string(value_);
        }
        armed_ = false;
        upSince_.reset();
    }
}

std::optional<std::chrono::steady_clock::time_point> MarkerLabelWindow::upSince() const {
    std::lock_guard<std::mutex> hold(lock_);
    return upSince_;
}

MarkerLabelWindow::Following MarkerLabelWindow::following() const {
    std::lock_guard<std::mutex> hold(lock_);
    return following_;
}

MarkerLabelWindow::Cost MarkerLabelWindow::cost() const {
    std::lock_guard<std::mutex> hold(lock_);
    return cost_;
}

void MarkerLabelWindow::note(const std::string& kind, const std::function<std::string()>& detail) {
#ifdef BEDROCK_DEV_TOOLS
    if (!diary_.due(kind)) return;
    if (const auto line = diary_.note(kind, detail ? detail() : std::string())) writeDiary(*line);
#else
    (void)kind;
    (void)detail;
#endif
}

// ---- the thread ----

void MarkerLabelWindow::run() {
    X x;
    if (!x.open()) note("down: no window - " + x.problem, nullptr);
    auto next = std::chrono::steady_clock::now();
    while (!stop_) {
        bool busy = false;
        {
            std::lock_guard<std::mutex> hold(lock_);
            busy = armed_ && allowed_;
        }
        {
            // at the display's rate while there is something to follow, else
            // woken by a reading (or a tenth of a second)
            std::unique_lock<std::mutex> hold(wakeLock_);
            const auto now = std::chrono::steady_clock::now();
            if (busy) {
                next += tick_;
                if (next < now) next = now;
                wake_.wait_until(hold, next, [&] { return woken_ || stop_.load(); });
            } else {
                wake_.wait_for(hold, std::chrono::milliseconds(100), [&] { return woken_ || stop_.load(); });
                next = std::chrono::steady_clock::now();
            }
            woken_ = false;
        }
        if (stop_) break;
        if (!x.ok()) continue;   // no display: nothing to show (the diary said why)
        x.drain();
        tick(x);
    }
}

void MarkerLabelWindow::tick(X& x) {
    const auto now = std::chrono::steady_clock::now();
    bool allowed = false, armed = false, fresh = false, pictureNew = false, widen = false;
    long long sighting = 0;
    int value = 0;
    std::string notAllowed, disarmed;
    cv::Rect plate, viewport, ink, row;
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
        plate = plate_;
        viewport = viewport_;
        picture = platePictures_.now();
        ink = ink_;
        row = row_;
        sighting = sighting_;
        value = value_;
        notAllowed = notAllowed_;
        disarmed = disarmed_;
        size = pictureSize_;
        if (pictureNew_) {
            pixels = pixels_;
            pictureNew = true;
            pictureNew_ = false;
        }
    }
    // what the follower follows as this tick ends, for the signature on show (following())
    struct Publish {
        MarkerLabelWindow& w;
        int value;
        ~Publish() {
            std::lock_guard<std::mutex> hold(w.lock_);
            w.following_.value = w.follower_.up() ? value : 0;
        }
    } publish{*this, value};
    if (pictureNew) {
        picture_.width = size.width;
        picture_.height = size.height;
        picture_.pixels = std::move(pixels);
        x.putPicture(picture_);
        bitmapSize_ = size;
    }
    auto down = [&](bool disarm, const std::string& why) {
        if (shown_) {
            x.hide();
            trailHidden();
            shown_ = false;
        }
        std::lock_guard<std::mutex> hold(lock_);
        upSince_.reset();
        if (disarm && sighting == sighting_) {
            armed_ = false;
            disarmed_ = why;
        }
    };
    const double nowS = seconds(now);
    if (fresh) {
        follower_.sighted(plate, nowS);
        figures_.begin(value == changedValue_);
        changedValue_ = 0;
        sightedAt_ = plate;
        found_ = missed_ = emptyGrabs_ = 0;
        lastScore_ = 0.0;
        pictured_ = false;
        lastView_.release();
        x.lastView.release();   // the next grab is a new frame for this sighting
        portalFrame_ = 0;
    } else if (widen) {
        follower_.renewed(renewedAt);
    }
    if (!allowed || !armed || bitmapSize_.area() <= 0) {
        follower_.takeDown();   // nothing to follow: no grab, no search until the next reading
        if (shown_) down(false, std::string());
        if (!allowed) {
            note("down: " + (notAllowed.empty() ? std::string("not allowed") : notAllowed), nullptr);
        } else if (!armed) {
            note("down: " + (disarmed.empty() ? std::string("no reading yet") : disarmed), nullptr);
        } else {
            note("down: no picture", nullptr);
        }
        return;
    }
    // the game's window (asked once a second), whether it - or a window of
    // Bedrock's own - is the active one and it is viewable, where it stands
    if (!gameWindow_ || now - gameAsked_ > std::chrono::seconds(1)) {
        gameWindow_ = game_ ? game_() : 0;
        gameAsked_ = now;
    }
    // ...or, without one, where the portal's frame of a game on the Wayland
    // desktop itself stands on the root
    const std::optional<ScreenCapture::PortalPlace> portal =
        gameWindow_ ? std::nullopt : ScreenCapture::portalPlace();
    const std::uint32_t ownPid = static_cast<std::uint32_t>(getpid());
    const X::Game game = x.look(gameWindow_);
    const bool inFront =
        portal ? MarkerLabelX11::waylandGameInFront(game.active, game.activePid, ownPid)
               : game.placed &&
                     MarkerLabelX11::gameInFront(game.active, gameWindow_, game.viewable, game.activePid, ownPid);
    auto frontText = [&] {
        if (!game.active) return std::string("no window manager names an active window");
        if (!*game.active) return std::string("none");
        char id[24];
        std::snprintf(id, sizeof(id), "0x%x", *game.active);
        return std::string("window ") + id +
               (*game.active == gameWindow_ ? " (the game's)"
                                            : game.activePid == ownPid ? " (Bedrock's)" : " (another program's)");
    };

    // one step on a new frame, while the label is up (the follower says where)
    const std::optional<cv::Rect> box = inFront ? follower_.searchNow(nowS, viewport) : std::nullopt;
    bool figuresChanged = false;
    if (box) {
        const auto t0 = std::chrono::steady_clock::now();
        bool newFrame = false;
        cv::Mat view;
        if (box->width > picture.cols && box->height > picture.rows) {
            if (portal) {
                // off the portal's frames, the label blacked out where it stood
                // lately - out of a monitor's picture (maskOwn: a window's has no label in it)
                std::uint64_t frame = 0;
                view = ScreenCapture::portalBox(*box, &frame);
                newFrame = frame != 0 && frame != portalFrame_;
                if (!view.empty()) {
                    portalFrame_ = frame;
                    ScreenCapture::maskOwn(view, *box, portal, MarkerLabelX11::recentOnRoot());
                }
            } else {
                view = x.grab(gameWindow_, *box, &newFrame);
            }
        }
        if (view.empty()) emptyGrabs_++;
        if (!view.empty() && view.size() == box->size() && newFrame) {
            const MarkerLabel::Step step = MarkerLabel::followStep(view, box->tl(), picture, follower_.plate());
            figuresChanged = step.found ? figures_.found(MarkerLabel::figuresMatch(view, step.place.tl() - box->tl(),
                                                                                   picture, row))
                                        : figures_.missed();
            (step.found ? found_ : missed_)++;
            lastScore_ = step.score;
#ifdef BEDROCK_DEV_TOOLS
            if (step.found && !pictured_) {
                lastView_ = view;
                lastBox_ = *box;
            }
#endif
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
    if (figuresChanged) {
        note("down: the figures changed", [&] {
            char score[16];
            std::snprintf(score, sizeof(score), "%.2f", figures_.last());
            return "the row's last match " + std::string(score) + ", the label was for " + std::to_string(value) +
                   ", plate " + rectText(follower_.plate()) + ", the reading's " + rectText(sightedAt_);
        });
        follower_.takeDown();
        changedValue_ = value;
        down(true, "the figures changed");
        return;
    }

    MarkerLabel::Conditions c;
    c.settingOn = c.live = allowed;   // (the setting, live and the rock's panel come folded in `allowed`)
    c.rockInView = false;
    c.gameInFront = inFront;
    c.sighted = armed && follower_.up();
    c.sinceSeen = follower_.sinceSeen(nowS);
    if (!MarkerLabel::shown(c)) {
        const std::string why = inFront ? std::string("the marker lost") : "the game not in front, " + frontText() + " is";
        if (!inFront) {
            note("down: " + why, [&] {
                if (portal) return std::string("the game read through the screen-cast portal");
                return std::string("game window ") +
                       (gameWindow_ ? (game.viewable ? (game.placed ? "up" : "not on the root's screen")
                                                     : "not viewable (minimised or unmapped)")
                                    : "not found, and no place on the root for the portal's picture");
            });
        } else {
            note("down: " + why, [&] {
                char score[16];
                std::snprintf(score, sizeof(score), "%.2f", lastScore_);
                char unseen[16];
                std::snprintf(unseen, sizeof(unseen), "%.2f", c.sinceSeen);
                return "unseen " + std::string(unseen) + " s; since the reading " + std::to_string(found_) +
                       " steps found, " + std::to_string(missed_) + " missed (last score " + score + "), " +
                       std::to_string(emptyGrabs_) + " grabs empty; last place " + rectText(follower_.plate()) +
                       ", the reading's " + rectText(sightedAt_);
            });
            // the marker lost: the signature on show goes with it (following())
            std::lock_guard<std::mutex> hold(lock_);
            following_.lost = value;
            following_.lostAt = now;
        }
        follower_.takeDown();
        down(true, why);
        return;
    }
    // under the marker as the player sees it, in the game window's pixels -
    // and on the root where that window stands
    // (through the portal: in the frame's pixels, the picture as large there
    // as it shows on the root, and on the root where the frame stands)
    const cv::Rect inWindow = MarkerLabel::placeFor(
        ink + follower_.plate().tl(),
        portal ? MarkerLabelX11::sizeInFrame(bitmapSize_, portal->onRoot, portal->frame) : bitmapSize_, viewport);
    const cv::Rect at =
        portal ? cv::Rect(PortalCapture::frameToRoot(inWindow, portal->onRoot, portal->frame).tl(), bitmapSize_)
               : MarkerLabelX11::onRoot(inWindow, game.origin);
    if (!shown_ || pictureNew) {
        x.show(at);
        raisedAt_ = now;
    } else if (at != at_ || now - raisedAt_ > std::chrono::milliseconds(250)) {
        // moved - or still, and up over the game again now and then: a game
        // raised since would cover it
        x.move(at.tl());
        raisedAt_ = now;
    }
    trailAt(at);
    at_ = at;
#ifdef BEDROCK_DEV_TOOLS
    {
        std::optional<std::chrono::steady_clock::time_point> since;
        {
            std::lock_guard<std::mutex> hold(lock_);
            since = upSince_;
        }
        if (!pictured_ && since && now - *since > std::chrono::milliseconds(300) && !lastView_.empty() &&
            pictures_ < 1000) {
            pictured_ = true;
            const std::string files = writeDiaryPictures(pictures_++, lastView_, picture, ink);
            if (const auto line = diary_.extra("pictures " + files + " - the box at " + rectText(lastBox_) +
                                               ", the label at " + rectText(inWindow) + ", ink " +
                                               rectText(ink + follower_.plate().tl()) + " (the game window's pixels)")) {
                writeDiary(*line);
            }
        }
    }
#endif
    note("up " + std::to_string(value), [&] {
        const cv::Rect real = x.where();
        const cv::Rect onScreen = ink + follower_.plate().tl();
        const bool whole = ink == cv::Rect(0, 0, picture.cols, picture.rows);
        return "label " + rectText(inWindow) + " in the game window, " + rectText(at) + " on the root (window " +
               rectText(real) + (x.argb ? ", ARGB" : ", opaque and shaped") + "), ink " + rectText(onScreen) +
               (whole ? " = the whole plate (no ink found)" : "") + ", plate " + rectText(follower_.plate()) +
               ", the reading's " + rectText(sightedAt_) + ", " + std::to_string(found_) + " steps found, viewport " +
               rectText(viewport) +
               (portal ? ", the portal's frame " + std::to_string(portal->frame.width) + "x" +
                             std::to_string(portal->frame.height) + " at " + rectText(portal->onRoot) + " on the root"
                       : ", the game window at " + std::to_string(game.origin.x) + "," + std::to_string(game.origin.y)) +
               ", front " + frontText();
    });
    shown_ = true;
    std::lock_guard<std::mutex> hold(lock_);
    if (sighting == sighting_ && !upSince_) upSince_ = now;
}

}  // namespace SCMiner

#endif  // !_WIN32
