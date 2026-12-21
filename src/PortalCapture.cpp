// PortalCapture (see PortalCapture.h): the screen-cast portal's handshake
// over D-Bus and the PipeWire stream behind it. The helpers up to the
// BEDROCK_WITH_PORTAL line need neither and are what the self-test checks;
// the rest is built where the headers of libdbus and PipeWire were found.
#include "PortalCapture.h"

#include "DevSwitch.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <thread>

#ifdef BEDROCK_WITH_PORTAL
#include "PortalBus.h"

#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

#include <pipewire/pipewire.h>
#include <spa/buffer/meta.h>
// the buffers' and metas' keys: param.h's own in the PipeWire of the
// package's build root (0.3.48, Ubuntu 22.04), buffers.h's in newer ones
// (1.6), which param.h includes
#include <spa/param/param.h>
#include <spa/param/format-utils.h>
#include <spa/param/video/format-utils.h>
#include <spa/pod/builder.h>
#endif

namespace SCMiner {

// ---- the parts without a desktop ----

bool PortalCapture::waylandSession() {
    const char* display = std::getenv("WAYLAND_DISPLAY");
    return display && *display;
}

cv::Mat PortalCapture::toBgr(const unsigned char* data, int width, int height, int stride, Pixels pixels,
                             const cv::Rect& crop) {
    if (!data || width <= 0 || height <= 0 || stride < width * 4) return {};
    cv::Rect area(0, 0, width, height);
    if (crop.width > 0 && crop.height > 0) area &= crop;
    if (area.width <= 0 || area.height <= 0) return {};
    const cv::Mat whole(height, width, CV_8UC4, const_cast<unsigned char*>(data), (size_t)stride);
    const cv::Mat in = whole(area);
    cv::Mat out;
    switch (pixels) {
        case Pixels::BGRx:
        case Pixels::BGRA:
            cv::cvtColor(in, out, cv::COLOR_BGRA2BGR);
            break;
        case Pixels::RGBx:
        case Pixels::RGBA:
            cv::cvtColor(in, out, cv::COLOR_RGBA2BGR);
            break;
        case Pixels::xRGB:
        case Pixels::ARGB: {
            // bytes x R G B: blue is the fourth, red the second
            out.create(in.size(), CV_8UC3);
            const int fromTo[] = {3, 0, 2, 1, 1, 2};
            cv::mixChannels(&in, 1, &out, 1, fromTo, 3);
            break;
        }
        case Pixels::xBGR:
        case Pixels::ABGR: {
            out.create(in.size(), CV_8UC3);
            const int fromTo[] = {1, 0, 2, 1, 3, 2};
            cv::mixChannels(&in, 1, &out, 1, fromTo, 3);
            break;
        }
    }
    return out;
}

std::string PortalCapture::requestPath(const std::string& uniqueName, const std::string& token) {
    std::string sender = uniqueName;
    if (!sender.empty() && sender.front() == ':') sender.erase(0, 1);
    for (char& c : sender)
        if (c == '.') c = '_';
    return "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
}

bool PortalCapture::wanted(bool wayland, bool x11GameNamed, bool gameUpLongEnough) {
    return wayland && !x11GameNamed && gameUpLongEnough;
}

std::string PortalCapture::why(bool wayland, bool x11GameNamed, bool gameUpLongEnough, State state,
                               const std::string& error) {
    if (!wayland) return "not used - no Wayland desktop (WAYLAND_DISPLAY unset)";
    if (x11GameNamed) return "not used - the game has an X11 window";
    if (!gameUpLongEnough) return "not used - no StarCitizen.exe running for 10 s";
    switch (state) {
        case State::Idle: break;
        case State::Asking: return "asking the desktop to share the game's window";
        case State::Streaming: return "the desktop shares the game's window";
        case State::Refused: return "refused in the desktop's dialog";
        case State::Failed: return "failed - " + (error.empty() ? std::string("no reason given") : error);
    }
    return "about to ask the desktop";
}

std::string PortalCapture::readToken(const std::filesystem::path& file) {
    if (file.empty()) return {};
    std::ifstream in(file);
    std::string token;
    std::getline(in, token);
    while (!token.empty() && (token.back() == '\r' || token.back() == ' ')) token.pop_back();
    return token;
}

bool PortalCapture::writeToken(const std::filesystem::path& file, const std::string& token) {
    if (file.empty() || token.empty() || token.find('\n') != std::string::npos) return false;
    std::ofstream out(file, std::ios::trunc);
    out << token << "\n";
    return (bool)out;
}

namespace {

// Two sizes or places the same, a pixel either way: the desktop's
// coordinates divided by a scale come out rounded
bool near(int a, int b) { return std::abs(a - b) <= 1; }
bool near(const cv::Size& a, const cv::Size& b) { return near(a.width, b.width) && near(a.height, b.height); }
bool near(const cv::Rect& a, const cv::Rect& b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.size(), b.size()); }

// A monitor as large as a stream's picture: the size the desktop gives (its
// own coordinates), or the frame's (pixels)
bool ofItsSize(const cv::Rect& monitor, const PortalCapture::Stream& stream, cv::Size frame) {
    const bool said = stream.size.width > 0 && stream.size.height > 0;
    return (said && near(monitor.size(), stream.size)) || near(monitor.size(), frame);
}

std::string sizeText(cv::Size s) { return std::to_string(s.width) + "x" + std::to_string(s.height); }
std::string areaText(const cv::Rect& r) {
    return sizeText(r.size()) + " at " + std::to_string(r.x) + "," + std::to_string(r.y);
}

}  // namespace

std::optional<cv::Rect> PortalCapture::onRoot(const Stream& stream, cv::Size frame,
                                               const std::vector<cv::Rect>& monitors, int primary) {
    if (frame.width <= 0 || frame.height <= 0 || stream.kind == Stream::VIRTUAL) return std::nullopt;
    const bool said = stream.size.width > 0 && stream.size.height > 0;
    std::vector<cv::Rect> fit;
    auto bySize = [&] {
        for (const cv::Rect& m : monitors) {
            if (ofItsSize(m, stream, frame)) fit.push_back(m);
        }
    };
    if (stream.kind == Stream::WINDOW) {
        bySize();
        // several of its size: the game full screen on the primary one, if it is one of them
        if (fit.size() > 1) {
            const bool primaryFits = primary >= 0 && primary < static_cast<int>(monitors.size()) &&
                                     std::find(fit.begin(), fit.end(), monitors[(size_t)primary]) != fit.end();
            fit = primaryFits ? std::vector<cv::Rect>{monitors[(size_t)primary]} : std::vector<cv::Rect>{};
        }
    } else {
        if (stream.position && said) {
            // XWayland in the desktop's own coordinates...
            for (const cv::Rect& m : monitors) {
                if (near(m, cv::Rect(*stream.position, stream.size))) fit.push_back(m);
            }
            // ...or in pixels, at the monitor's scale
            if (fit.empty()) {
                const double scale = (double)frame.width / stream.size.width;
                const cv::Point at((int)std::lround(stream.position->x * scale),
                                   (int)std::lround(stream.position->y * scale));
                for (const cv::Rect& m : monitors) {
                    if (near(m, cv::Rect(at, frame))) fit.push_back(m);
                }
            }
        }
        if (fit.empty()) bySize();
    }
    if (fit.size() != 1) return std::nullopt;
    return fit.front();
}

bool PortalCapture::carriesOwnWindows(const Stream& stream) {
    return stream.kind != Stream::WINDOW;
}

std::string PortalCapture::placeWords(const Stream& stream, cv::Size frame, const std::vector<cv::Rect>& monitors,
                                      int primary) {
    if (stream.kind == Stream::VIRTUAL) return "none - a virtual screen is shared, not one of the desktop's";
    const bool window = stream.kind == Stream::WINDOW;
    const std::string shared = window ? "the shared window's" : "the shared monitor's";
    int sized = 0;
    std::string all;
    for (std::size_t i = 0; i < monitors.size(); i++) {
        if (ofItsSize(monitors[i], stream, frame)) sized++;
        all += (all.empty() ? "" : ", ") + areaText(monitors[i]) + (static_cast<int>(i) == primary ? " primary" : "");
    }
    const bool otherSize = stream.size.width > 0 && stream.size.height > 0 && stream.size != frame;
    const std::string size = sizeText(frame) + (otherSize ? " (" + sizeText(stream.size) + " on the desktop)" : "");
    if (const auto at = onRoot(stream, frame, monitors, primary)) {
        if (!window) {
            return "on the shared monitor, " + areaText(*at) + " - Bedrock's windows blacked out of its picture";
        }
        return "on the screen " + areaText(*at) +
               (sized > 1 ? ", the primary of " + std::to_string(sized) : ", the one") + " of " + shared + " size";
    }
    if (window && sized > 1) {
        return "none - " + std::to_string(sized) + " screens of " + shared + " size " + size +
               ", none of them the primary";
    }
    return "none - no screen " + std::string(window ? "" : "at its place or ") + "of " + shared + " size " + size +
           " (" + (all.empty() ? std::string("none listed") : all) + ")";
}

cv::Rect PortalCapture::rootToFrame(const cv::Rect& onRootRect, const cv::Rect& onRoot, cv::Size frame) {
    if (onRoot.width <= 0 || onRoot.height <= 0) return {};
    const double sx = (double)frame.width / onRoot.width, sy = (double)frame.height / onRoot.height;
    const int x0 = (int)std::floor((onRootRect.x - onRoot.x) * sx);
    const int y0 = (int)std::floor((onRootRect.y - onRoot.y) * sy);
    const int x1 = (int)std::ceil((onRootRect.x + onRootRect.width - onRoot.x) * sx);
    const int y1 = (int)std::ceil((onRootRect.y + onRootRect.height - onRoot.y) * sy);
    return cv::Rect(x0, y0, x1 - x0, y1 - y0);
}

cv::Rect PortalCapture::frameToRoot(const cv::Rect& inFrame, const cv::Rect& onRoot, cv::Size frame) {
    if (frame.width <= 0 || frame.height <= 0) return {};
    const double sx = (double)onRoot.width / frame.width, sy = (double)onRoot.height / frame.height;
    const int x0 = onRoot.x + (int)std::lround(inFrame.x * sx);
    const int y0 = onRoot.y + (int)std::lround(inFrame.y * sy);
    const int x1 = onRoot.x + (int)std::lround((inFrame.x + inFrame.width) * sx);
    const int y1 = onRoot.y + (int)std::lround((inFrame.y + inFrame.height) * sy);
    return cv::Rect(x0, y0, x1 - x0, y1 - y0);
}

cv::Rect PortalCapture::watchFor(const cv::Rect& box) {
    const int mx = std::max(32, box.width / 4), my = std::max(32, box.height / 4);
    return cv::Rect(box.x - mx, box.y - my, box.width + 2 * mx, box.height + 2 * my);
}

#ifndef BEDROCK_WITH_PORTAL

// Built without the headers: no portal, and the reason in the note
struct PortalCapture::Impl {
    std::filesystem::path tokenFile;
};

PortalCapture::PortalCapture() : impl_(std::make_unique<Impl>()) {}
PortalCapture::~PortalCapture() = default;
void PortalCapture::start() {}
void PortalCapture::stop() {}
PortalCapture::State PortalCapture::state() const { return State::Failed; }
std::string PortalCapture::lastError() const { return "built without the screen-cast portal"; }
std::optional<cv::Size> PortalCapture::frameSize() const { return std::nullopt; }
cv::Mat PortalCapture::captureRegion(const cv::Rect&) const { return {}; }
std::optional<PortalCapture::Stream> PortalCapture::stream() const { return std::nullopt; }
cv::Mat PortalCapture::grabBox(const cv::Rect&, std::uint64_t*) { return {}; }
void PortalCapture::setTokenFile(const std::filesystem::path& file) { impl_->tokenFile = file; }

#else  // BEDROCK_WITH_PORTAL

namespace {

using Clock = std::chrono::steady_clock;

// A frame older than this: the window is not drawn any more (minimised, on
// another workspace, closed) and nothing of it is read
constexpr auto kStale = std::chrono::seconds(5);
// The newest frame is copied at most this often - the scan looks every
// 300 ms, and every copy of a 5120x1440 frame is 30 MB moved
constexpr auto kCopyEvery = std::chrono::milliseconds(100);
// How long the player may leave the desktop's dialog open
constexpr auto kAnswerWithin = std::chrono::minutes(10);

const char* const kDesktop = "org.freedesktop.portal.Desktop";
const char* const kDesktopPath = "/org/freedesktop/portal/desktop";
const char* const kScreenCast = "org.freedesktop.portal.ScreenCast";

// ScreenCast's source types, cursor modes and persist modes
constexpr uint32_t kMonitor = 1;
constexpr uint32_t kWindow = 2;
constexpr uint32_t kCursorHidden = 1;
constexpr uint32_t kPersistUntilRevoked = 2;

// ---- PipeWire, opened at run time ----

// The functions used, each with the headers' own signature (decltype): a
// signature that changes fails the build, not the program
#define BEDROCK_PW_FUNCTIONS(X)                                                                        \
    X(init) X(thread_loop_new) X(thread_loop_destroy) X(thread_loop_start) X(thread_loop_stop)        \
    X(thread_loop_lock) X(thread_loop_unlock) X(thread_loop_get_loop) X(context_new)                  \
    X(context_destroy) X(context_connect_fd) X(core_disconnect) X(stream_new) X(stream_add_listener)  \
    X(stream_connect) X(stream_disconnect) X(stream_destroy) X(stream_dequeue_buffer)                 \
    X(stream_queue_buffer) X(stream_update_params) X(properties_new)

struct PipeWire {
#define BEDROCK_PW_FIELD(name) decltype(&::pw_##name) name = nullptr;
    BEDROCK_PW_FUNCTIONS(BEDROCK_PW_FIELD)
#undef BEDROCK_PW_FIELD
    bool ok = false;
    std::string error;
};

// libpipewire-0.3 for the process, opened once and never closed or freed:
// a session still ending while the program exits uses it after every
// static has gone
const PipeWire& pipeWire() {
    static const PipeWire& loaded = *new PipeWire([] {
        PipeWire pw;
        void* lib = dlopen("libpipewire-0.3.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!lib) {
            pw.error = "PipeWire is not installed (no libpipewire-0.3.so.0)";
            return pw;
        }
#define BEDROCK_PW_LOAD(name)                                                       \
    pw.name = reinterpret_cast<decltype(pw.name)>(dlsym(lib, "pw_" #name));        \
    if (!pw.name && pw.error.empty()) pw.error = "libpipewire-0.3 has no pw_" #name;
        BEDROCK_PW_FUNCTIONS(BEDROCK_PW_LOAD)
#undef BEDROCK_PW_LOAD
        if (!pw.error.empty()) return pw;
        pw.init(nullptr, nullptr);
        pw.ok = true;
        return pw;
    }());
    return loaded;
}

bool pixelsOf(uint32_t format, PortalCapture::Pixels& pixels) {
    using P = PortalCapture::Pixels;
    switch (format) {
        case SPA_VIDEO_FORMAT_BGRx: pixels = P::BGRx; return true;
        case SPA_VIDEO_FORMAT_BGRA: pixels = P::BGRA; return true;
        case SPA_VIDEO_FORMAT_RGBx: pixels = P::RGBx; return true;
        case SPA_VIDEO_FORMAT_RGBA: pixels = P::RGBA; return true;
        case SPA_VIDEO_FORMAT_xRGB: pixels = P::xRGB; return true;
        case SPA_VIDEO_FORMAT_ARGB: pixels = P::ARGB; return true;
        case SPA_VIDEO_FORMAT_xBGR: pixels = P::xBGR; return true;
        case SPA_VIDEO_FORMAT_ABGR: pixels = P::ABGR; return true;
        default: return false;
    }
}

// What frames are taken in: the eight 32-bit layouts, any size, and - in
// the first of the two - at most 30 a second, which the desktop then draws
// no more often than that. The second is the same without the cap, for a
// desktop that offers no maxFramerate to agree on.
const spa_pod* formatParam(spa_pod_builder* b, bool capped) {
    spa_rectangle sizeDefault{1920, 1080}, sizeMin{1, 1}, sizeMax{16384, 16384};
    spa_fraction rateDefault{0, 1}, rateMin{0, 1}, rateMax{360, 1};
    spa_fraction capDefault{10, 1}, capMin{1, 1}, capMax{30, 1};
    spa_pod_frame frame;
    spa_pod_builder_push_object(b, &frame, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
    spa_pod_builder_add(b,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(9,
            SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA,
            SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA, SPA_VIDEO_FORMAT_xRGB,
            SPA_VIDEO_FORMAT_ARGB, SPA_VIDEO_FORMAT_xBGR, SPA_VIDEO_FORMAT_ABGR),
        SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&sizeDefault, &sizeMin, &sizeMax),
        SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_RANGE_Fraction(&rateDefault, &rateMin, &rateMax),
        0);
    if (capped) {
        spa_pod_builder_add(b,
            SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&capDefault, &capMin, &capMax),
            0);
    }
    return static_cast<const spa_pod*>(spa_pod_builder_pop(b, &frame));
}

// A buffer's pixels, readable for one copy. Memory in a file (MemFd) is
// mapped here, read-only, and not by the stream (PW_STREAM_FLAG_MAP_BUFFERS):
// the stream maps with the buffer's own flags, and a desktop may hand the
// memory over without the readable one - xdg-desktop-portal-wlr 0.8.1 on
// PipeWire 1.6 does (flags 8), and the first read of the stream's mapping
// ended the program.
class Mapped {
public:
    explicit Mapped(const spa_data& d) {
        if (d.type == SPA_DATA_MemPtr) {
            data_ = static_cast<const unsigned char*>(d.data);
            size_ = data_ ? d.maxsize : 0;
            return;
        }
        if (d.type != SPA_DATA_MemFd || d.fd < 0) return;
        length_ = (size_t)d.maxsize + d.mapoffset;
        void* p = mmap(nullptr, length_, PROT_READ, MAP_PRIVATE, (int)d.fd, 0);
        if (p == MAP_FAILED) return;
        base_ = p;
        data_ = static_cast<const unsigned char*>(p) + d.mapoffset;
        size_ = d.maxsize;
    }
    ~Mapped() {
        if (base_) munmap(base_, length_);
    }
    Mapped(const Mapped&) = delete;
    Mapped& operator=(const Mapped&) = delete;
    const unsigned char* data() const { return data_; }
    size_t size() const { return size_; }

private:
    void* base_ = nullptr;
    size_t length_ = 0;
    const unsigned char* data_ = nullptr;
    size_t size_ = 0;
};

// ---- D-Bus (PortalBus.h) ----

using portal_bus::lookup;
using portal_bus::Options;
using portal_bus::resultsOf;
using portal_bus::stringIn;
using portal_bus::takeError;

// What the player shared: the first stream of Start's answer
struct Shared {
    uint32_t node = 0;
    int width = 0, height = 0;
    uint32_t sourceType = 0;
    std::optional<cv::Point> position;   // a monitor's, where the desktop says
};

// Two INT32s of a stream's property ("size", "position"), where it has them
bool twoInts(DBusMessageIter stream, const char* key, int* a, int* b) {
    DBusMessageIter v;
    if (!lookup(stream, key, &v) || dbus_message_iter_get_arg_type(&v) != DBUS_TYPE_STRUCT) return false;
    DBusMessageIter ab;
    dbus_message_iter_recurse(&v, &ab);
    dbus_int32_t first = 0, second = 0;
    if (dbus_message_iter_get_arg_type(&ab) != DBUS_TYPE_INT32) return false;
    dbus_message_iter_get_basic(&ab, &first);
    dbus_message_iter_next(&ab);
    if (dbus_message_iter_get_arg_type(&ab) != DBUS_TYPE_INT32) return false;
    dbus_message_iter_get_basic(&ab, &second);
    *a = first;
    *b = second;
    return true;
}

std::optional<Shared> firstStream(DBusMessageIter results) {
    DBusMessageIter v;
    if (!lookup(results, "streams", &v) || dbus_message_iter_get_arg_type(&v) != DBUS_TYPE_ARRAY) {
        return std::nullopt;
    }
    DBusMessageIter streams;
    dbus_message_iter_recurse(&v, &streams);
    if (dbus_message_iter_get_arg_type(&streams) != DBUS_TYPE_STRUCT) return std::nullopt;
    DBusMessageIter stream;
    dbus_message_iter_recurse(&streams, &stream);
    if (dbus_message_iter_get_arg_type(&stream) != DBUS_TYPE_UINT32) return std::nullopt;
    Shared shared;
    dbus_message_iter_get_basic(&stream, &shared.node);
    dbus_message_iter_next(&stream);
    twoInts(stream, "size", &shared.width, &shared.height);
    int x = 0, y = 0;
    if (twoInts(stream, "position", &x, &y)) shared.position = cv::Point(x, y);
    DBusMessageIter type;
    if (lookup(stream, "source_type", &type) && dbus_message_iter_get_arg_type(&type) == DBUS_TYPE_UINT32) {
        dbus_message_iter_get_basic(&type, &shared.sourceType);
    }
    return shared;
}

// The fd of the PipeWire connection the portal opened for the session
int pipeWireRemote(portal_bus::Portal& p, std::string& error) {
    DBusMessage* call = dbus_message_new_method_call(kDesktop, kDesktopPath, kScreenCast, "OpenPipeWireRemote");
    DBusMessageIter args;
    dbus_message_iter_init_append(call, &args);
    const char* handle = p.session().c_str();
    dbus_message_iter_append_basic(&args, DBUS_TYPE_OBJECT_PATH, &handle);
    Options(&args).close();
    DBusError e;
    dbus_error_init(&e);
    DBusMessage* reply = dbus_connection_send_with_reply_and_block(p.bus(), call, 10000, &e);
    dbus_message_unref(call);
    if (!reply) {
        error = "OpenPipeWireRemote: " + takeError(e);
        return -1;
    }
    int fd = -1;
    if (!dbus_message_get_args(reply, &e, DBUS_TYPE_UNIX_FD, &fd, DBUS_TYPE_INVALID)) {
        error = "OpenPipeWireRemote: " + takeError(e);
        fd = -1;
    }
    dbus_message_unref(reply);
    return fd;
}

}  // namespace

struct PortalCapture::Impl {
    std::mutex control;              // start() and stop() one at a time
    mutable std::mutex lock;         // what follows, up to the worker
    State state = State::Idle;
    std::string error;
    std::filesystem::path tokenFile;
    cv::Mat frame;                   // BGR, the newest one copied
    Clock::time_point frameAt{};     // when the desktop last sent one
    Clock::time_point copiedAt{};
    std::optional<Stream> shared;    // what the player shared, while it streams
    std::uint64_t frames = 0;        // every usable frame counted
    std::uint64_t frameNumber = 0;   // ...the copied one's number
    cv::Rect watch;                  // the marker label's box (grabBox), in the frame
    cv::Mat watched;                 // ...as the newest frame has it, and where
    cv::Rect watchedAt;
    std::uint64_t watchedNumber = 0;

    std::thread worker;
    std::atomic<bool> stopping{false};

    // PipeWire's side: touched on its loop's thread, and around it under
    // the loop's lock
    pw_stream* stream = nullptr;
    spa_hook listener{};
    spa_video_info_raw format{};
    bool formatKnown = false;
    bool wasStreaming = false;
    int copies = 0;
    std::atomic<bool> streamEnded{false};

    void set(State s, const std::string& why) {
        {
            std::lock_guard<std::mutex> g(lock);
            state = s;
            error = why;
        }
        // one line per turn in the console, for a player's report
        switch (s) {
            case State::Streaming: std::cout << "[portal] reading the shared window" << std::endl; break;
            case State::Refused: std::cout << "[portal] nothing shared: " << why << std::endl; break;
            case State::Failed: std::cout << "[portal] not available: " << why << std::endl; break;
            default: break;
        }
    }
    void run();
    // PipeWire's callbacks for the stream, each handed this Impl
    static const pw_stream_events& events();
    void onState(pw_stream_state now, const char* why);
    void onParam(uint32_t id, const spa_pod* param);
    void onProcess();
};

const pw_stream_events& PortalCapture::Impl::events() {
    static const pw_stream_events table = [] {
        pw_stream_events ev{};
        ev.version = PW_VERSION_STREAM_EVENTS;
        ev.state_changed = [](void* data, pw_stream_state, pw_stream_state now, const char* why) {
            static_cast<Impl*>(data)->onState(now, why);
        };
        ev.param_changed = [](void* data, uint32_t id, const spa_pod* param) {
            static_cast<Impl*>(data)->onParam(id, param);
        };
        ev.process = [](void* data) { static_cast<Impl*>(data)->onProcess(); };
        return ev;
    }();
    return table;
}

void PortalCapture::Impl::onState(pw_stream_state now, const char* why) {
    if (now == PW_STREAM_STATE_STREAMING) wasStreaming = true;
    if (now == PW_STREAM_STATE_ERROR || (now == PW_STREAM_STATE_UNCONNECTED && wasStreaming)) {
        std::lock_guard<std::mutex> g(lock);
        error = std::string("PipeWire: ") + (why && *why ? why : "the stream ended");
        streamEnded = true;
    }
}

void PortalCapture::Impl::onParam(uint32_t id, const spa_pod* param) {
    if (!param || id != SPA_PARAM_Format) return;
    uint32_t mediaType = 0, mediaSubtype = 0;
    if (spa_format_parse(param, &mediaType, &mediaSubtype) < 0 || mediaType != SPA_MEDIA_TYPE_video ||
        mediaSubtype != SPA_MEDIA_SUBTYPE_raw) {
        return;
    }
    spa_video_info_raw info{};
    if (spa_format_video_raw_parse(param, &info) < 0) return;
    format = info;
    formatKnown = true;

    // Buffers the CPU can read, and the desktop's crop and frame flags
    uint8_t buffer[1024];
    spa_pod_builder b;
    spa_pod_builder_init(&b, buffer, sizeof(buffer));
    const spa_pod* params[3];
    params[0] = static_cast<const spa_pod*>(spa_pod_builder_add_object(&b,
        SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
        SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr))));
    params[1] = static_cast<const spa_pod*>(spa_pod_builder_add_object(&b,
        SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
        SPA_PARAM_META_type, SPA_POD_Id(SPA_META_VideoCrop),
        SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_region))));
    params[2] = static_cast<const spa_pod*>(spa_pod_builder_add_object(&b,
        SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
        SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header),
        SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_header))));
    pipeWire().stream_update_params(stream, params, 3);
}

void PortalCapture::Impl::onProcess() {
    const PipeWire& pw = pipeWire();
    // Only the newest buffer is looked at; older ones go straight back
    pw_buffer* newest = nullptr;
    while (pw_buffer* next = pw.stream_dequeue_buffer(stream)) {
        if (newest) pw.stream_queue_buffer(stream, newest);
        newest = next;
    }
    if (!newest) return;

    spa_buffer* buf = newest->buffer;
    cv::Mat bgr;
    PortalCapture::Pixels pixels = PortalCapture::Pixels::BGRx;
    const auto now = Clock::now();
    bool due = false;
    cv::Rect watch;
    {
        std::lock_guard<std::mutex> g(lock);
        due = now - copiedAt >= kCopyEvery;
        watch = this->watch;
    }
    cv::Mat box;
    cv::Rect boxAt;
    const spa_data* d = buf->n_datas > 0 ? &buf->datas[0] : nullptr;
    const auto* header = static_cast<const spa_meta_header*>(
        spa_buffer_find_meta_data(buf, SPA_META_Header, sizeof(spa_meta_header)));
    const bool usable = formatKnown && d && d->chunk && d->chunk->size > 0 &&
                        (d->type == SPA_DATA_MemFd || d->type == SPA_DATA_MemPtr) &&
                        !(header && (header->flags & SPA_META_HEADER_FLAG_CORRUPTED)) &&
                        pixelsOf(format.format, pixels);
    if (usable && (due || watch.area() > 0)) {
        const int width = (int)format.size.width;
        const int height = (int)format.size.height;
        const int stride = d->chunk->stride > 0 ? d->chunk->stride : width * 4;
        if (DEV_ENV("SCMINER_PORTAL_TRACE")) {
            std::fprintf(stderr, "[portal] type %u flags %u mapoffset %u maxsize %u chunk offset %u size %u stride %d "
                         "format %u %dx%d\n", d->type, d->flags, d->mapoffset, d->maxsize, d->chunk->offset,
                         d->chunk->size, d->chunk->stride, format.format, width, height);
        }
        const Mapped pixelsIn(*d);
        const uint64_t needs = (uint64_t)d->chunk->offset + (uint64_t)stride * (uint64_t)height;
        if (pixelsIn.data() && needs <= pixelsIn.size()) {
            cv::Rect crop;
            const auto* region = static_cast<const spa_meta_region*>(
                spa_buffer_find_meta_data(buf, SPA_META_VideoCrop, sizeof(spa_meta_region)));
            if (region && region->region.size.width > 0 && region->region.size.height > 0) {
                crop = cv::Rect(region->region.position.x, region->region.position.y,
                                (int)region->region.size.width, (int)region->region.size.height);
            }
            if (due) bgr = PortalCapture::toBgr(pixelsIn.data() + d->chunk->offset, width, height, stride, pixels, crop);
            // the label's box, off every frame: a few hundred pixels
            const cv::Rect shown = crop.area() > 0 ? crop & cv::Rect(0, 0, width, height) : cv::Rect(0, 0, width, height);
            boxAt = (watch & cv::Rect(0, 0, shown.width, shown.height));
            if (boxAt.area() > 0) {
                box = PortalCapture::toBgr(pixelsIn.data() + d->chunk->offset, width, height, stride, pixels,
                                           boxAt + shown.tl());
            }
        }
    }
    pw.stream_queue_buffer(stream, newest);

    // (a developer's look at what came through: the first frame, and a few
    // later ones beside it)
    if (const char* dump = DEV_ENV("SCMINER_PORTAL_DUMP"); dump && !bgr.empty()) {
        copies++;
        if (copies == 1) cv::imwrite(dump, bgr);
        if (copies == 10 || copies == 50 || copies == 100 || copies == 200) {
            cv::imwrite(std::string(dump) + "." + std::to_string(copies) + ".png", bgr);
        }
    }
    if (!usable) return;
    std::lock_guard<std::mutex> g(lock);
    frameAt = now;
    frames++;
    if (!bgr.empty()) {
        frame = std::move(bgr);
        copiedAt = now;
        frameNumber = frames;
    }
    if (!box.empty()) {
        watched = std::move(box);
        watchedAt = boxAt;
        watchedNumber = frames;
    }
}

void PortalCapture::Impl::run() {
    std::cout << "[portal] asking the desktop for the game's window" << std::endl;
    const PipeWire& pw = pipeWire();
    if (!pw.ok) return set(State::Failed, pw.error);
    std::filesystem::path keptIn;
    {
        std::lock_guard<std::mutex> g(lock);
        keptIn = tokenFile;
    }

    portal_bus::Portal p(kScreenCast);
    std::string why;
    if (!p.connect(why)) return set(State::Failed, why);
    const uint32_t version = p.property("version", why);
    if (!version) return set(State::Failed, "the desktop has no screen-cast portal (" + why + ")");
    const uint32_t sources = p.property("AvailableSourceTypes", why);
    const uint32_t cursors = p.property("AvailableCursorModes", why);   // not before version 2
    why.clear();

    // What a failed step leaves behind: a closed session, and the reason
    auto give = [&](int code, const std::string& step) {
        p.closeSession();
        if (stopping) return set(State::Idle, {});
        if (code == 1) return set(State::Refused, "the player shared no window");
        set(State::Failed, why.empty() ? step + " failed" : why);
    };

    int code = p.createSession(stopping, why);
    if (code != 0) return give(code, "CreateSession");
    DBusMessage* answer = nullptr;
    DBusMessageIter results;

    // A window, or a whole screen where the desktop shares no windows. Both
    // where it can: a game in full screen is as well read off its monitor.
    uint32_t types = sources & (kWindow | kMonitor);
    if (!types) types = kMonitor;
    const std::string restore = PortalCapture::readToken(keptIn);
    code = p.request("SelectSources", [&](DBusMessageIter* args, const std::string& token) {
        const char* session = p.session().c_str();
        dbus_message_iter_append_basic(args, DBUS_TYPE_OBJECT_PATH, &session);
        Options o(args);
        o.addString("handle_token", token);
        o.addUint("types", types);
        o.addBool("multiple", false);
        if (cursors & kCursorHidden) o.addUint("cursor_mode", kCursorHidden);
        if (version >= 4) {
            o.addUint("persist_mode", kPersistUntilRevoked);
            if (!restore.empty()) o.addString("restore_token", restore);
        }
        o.close();
    }, stopping, std::chrono::seconds(30), &answer, why);
    if (answer) dbus_message_unref(answer);
    answer = nullptr;
    if (code != 0) return give(code, "SelectSources");

    // The desktop's dialog: as long as the player takes
    code = p.request("Start", [&](DBusMessageIter* args, const std::string& token) {
        const char* session = p.session().c_str();
        dbus_message_iter_append_basic(args, DBUS_TYPE_OBJECT_PATH, &session);
        const char* parent = "";
        dbus_message_iter_append_basic(args, DBUS_TYPE_STRING, &parent);
        Options o(args);
        o.addString("handle_token", token);
        o.close();
    }, stopping, kAnswerWithin, &answer, why);
    if (code != 0) {
        if (answer) dbus_message_unref(answer);
        return give(code, "Start");
    }
    std::optional<Shared> shared;
    if (resultsOf(answer, &results)) {
        shared = firstStream(results);
        const std::string kept = stringIn(results, "restore_token");
        if (!kept.empty()) PortalCapture::writeToken(keptIn, kept);
    }
    dbus_message_unref(answer);
    answer = nullptr;
    if (!shared) {
        why = "the desktop shared nothing";
        return give(2, "Start");
    }
    {
        Stream described;
        described.kind = shared->sourceType;
        described.position = shared->position;
        described.size = cv::Size(shared->width, shared->height);
        std::lock_guard<std::mutex> g(lock);
        this->shared = described;
    }
    std::cout << "[portal] shared: " << (shared->sourceType == Stream::MONITOR  ? "a monitor"
                                         : shared->sourceType == Stream::WINDOW ? "a window"
                                                                                 : "kind " + std::to_string(shared->sourceType))
              << ", " << shared->width << "x" << shared->height
              << (shared->position ? " at " + std::to_string(shared->position->x) + "," + std::to_string(shared->position->y)
                                   : std::string())
              << std::endl;

    const int fd = pipeWireRemote(p, why);
    if (fd < 0) return give(2, "OpenPipeWireRemote");

    // PipeWire's loop runs on its own thread; everything set up on it
    // happens under its lock
    pw_thread_loop* loop = pw.thread_loop_new("bedrock-portal", nullptr);
    pw_context* context = loop ? pw.context_new(pw.thread_loop_get_loop(loop), nullptr, 0) : nullptr;
    pw_core* core = nullptr;
    bool connected = false;
    if (context && pw.thread_loop_start(loop) >= 0) {
        pw.thread_loop_lock(loop);
        core = pw.context_connect_fd(context, fd, nullptr, 0);   // the fd is PipeWire's from here
        if (core) {
            stream = pw.stream_new(core, "Bedrock",
                                   pw.properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture",
                                                     PW_KEY_MEDIA_ROLE, "Screen", nullptr));
        }
        if (stream) {
            pw.stream_add_listener(stream, &listener, &events(), this);
            uint8_t buffer[4096];
            spa_pod_builder b;
            spa_pod_builder_init(&b, buffer, sizeof(buffer));
            const spa_pod* params[2] = {formatParam(&b, true), formatParam(&b, false)};
            // no PW_STREAM_FLAG_MAP_BUFFERS: Mapped above says why
            connected = pw.stream_connect(stream, PW_DIRECTION_INPUT, shared->node, PW_STREAM_FLAG_AUTOCONNECT,
                                          params, 2) >= 0;
        }
        pw.thread_loop_unlock(loop);
    } else {
        close(fd);
    }

    if (connected) {
        set(State::Streaming, {});
        // Until stop(), the stream's end, or the desktop's: the player may
        // stop sharing from the desktop's own controls
        bool closed = false;
        while (!stopping && !streamEnded && !closed) {
            while (DBusMessage* m = dbus_connection_pop_message(p.bus())) {
                if (p.closes(m)) closed = true;
                dbus_message_unref(m);
            }
            if (closed) break;
            if (!dbus_connection_read_write(p.bus(), 200)) break;
        }
    }

    if (loop) pw.thread_loop_lock(loop);
    if (stream) {
        spa_hook_remove(&listener);
        pw.stream_disconnect(stream);
        pw.stream_destroy(stream);
        stream = nullptr;
    }
    if (core) pw.core_disconnect(core);
    if (loop) pw.thread_loop_unlock(loop);
    if (loop) pw.thread_loop_stop(loop);
    if (context) pw.context_destroy(context);
    if (loop) pw.thread_loop_destroy(loop);
    formatKnown = false;
    wasStreaming = false;
    streamEnded = false;
    p.closeSession();

    {
        std::lock_guard<std::mutex> g(lock);
        frame.release();
        watched.release();
        watch = cv::Rect();
        this->shared.reset();
    }
    if (stopping) return set(State::Idle, {});
    if (!connected) return set(State::Failed, "PipeWire did not take the stream");
    // Ended from outside: the player stopped sharing, or the window went.
    // Not asked again until the game starts anew.
    std::string ended;
    {
        std::lock_guard<std::mutex> g(lock);
        ended = error;
    }
    set(State::Refused, ended.empty() ? "the desktop stopped sharing the window" : ended);
}

PortalCapture::PortalCapture() : impl_(std::make_unique<Impl>()) {}

PortalCapture::~PortalCapture() { stop(); }

void PortalCapture::start() {
    std::lock_guard<std::mutex> c(impl_->control);
    {
        std::lock_guard<std::mutex> g(impl_->lock);
        if (impl_->state != State::Idle) return;
        impl_->state = State::Asking;
        impl_->error.clear();
    }
    if (impl_->worker.joinable()) impl_->worker.join();
    impl_->stopping = false;
    impl_->worker = std::thread([impl = impl_.get()] { impl->run(); });
}

void PortalCapture::stop() {
    std::lock_guard<std::mutex> c(impl_->control);
    if (!impl_->worker.joinable()) return;
    impl_->stopping = true;
    impl_->worker.join();
    std::lock_guard<std::mutex> g(impl_->lock);
    impl_->state = State::Idle;
    impl_->error.clear();
    impl_->frame.release();
    impl_->watched.release();
    impl_->watch = cv::Rect();
    impl_->shared.reset();
}

PortalCapture::State PortalCapture::state() const {
    std::lock_guard<std::mutex> g(impl_->lock);
    return impl_->state;
}

std::string PortalCapture::lastError() const {
    std::lock_guard<std::mutex> g(impl_->lock);
    return impl_->error;
}

std::optional<cv::Size> PortalCapture::frameSize() const {
    std::lock_guard<std::mutex> g(impl_->lock);
    if (impl_->frame.empty() || Clock::now() - impl_->frameAt > kStale) return std::nullopt;
    return impl_->frame.size();
}

cv::Mat PortalCapture::captureRegion(const cv::Rect& region) const {
    std::lock_guard<std::mutex> g(impl_->lock);
    if (impl_->frame.empty() || Clock::now() - impl_->frameAt > kStale) return {};
    const cv::Rect want = region & cv::Rect(0, 0, impl_->frame.cols, impl_->frame.rows);
    if (want.width <= 0 || want.height <= 0) return {};
    return impl_->frame(want).clone();
}

std::optional<PortalCapture::Stream> PortalCapture::stream() const {
    std::lock_guard<std::mutex> g(impl_->lock);
    if (impl_->state != State::Streaming) return std::nullopt;
    return impl_->shared;
}

cv::Mat PortalCapture::grabBox(const cv::Rect& box, std::uint64_t* frame) {
    if (frame) *frame = 0;
    if (box.width <= 0 || box.height <= 0) return {};
    std::lock_guard<std::mutex> g(impl_->lock);
    if (impl_->frameAt == Clock::time_point{} || Clock::now() - impl_->frameAt > kStale) return {};
    // watched from the next frame on, where this one is not in the box
    if ((impl_->watch & box) != box) impl_->watch = watchFor(box);
    if (!impl_->watched.empty() && (impl_->watchedAt & box) == box) {
        if (frame) *frame = impl_->watchedNumber;
        return impl_->watched(box - impl_->watchedAt.tl()).clone();
    }
    // ...till then the scan's copy, where it is fresh enough
    if (!impl_->frame.empty() && Clock::now() - impl_->copiedAt <= 2 * kCopyEvery &&
        (box & cv::Rect(0, 0, impl_->frame.cols, impl_->frame.rows)) == box) {
        if (frame) *frame = impl_->frameNumber;
        return impl_->frame(box).clone();
    }
    return {};
}

void PortalCapture::setTokenFile(const std::filesystem::path& file) {
    std::lock_guard<std::mutex> g(impl_->lock);
    impl_->tokenFile = file;
}

#endif  // BEDROCK_WITH_PORTAL

}  // namespace SCMiner
