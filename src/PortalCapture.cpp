// PortalCapture (see PortalCapture.h): the screen-cast portal's handshake
// over D-Bus and the PipeWire stream behind it. The helpers up to the
// BEDROCK_WITH_PORTAL line need neither and are what the self-test checks;
// the rest is built where the headers of libdbus and PipeWire were found.
#include "PortalCapture.h"

#include "DevSwitch.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <thread>

#ifdef BEDROCK_WITH_PORTAL
#include <dbus/dbus.h>
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

#include <pipewire/pipewire.h>
#include <spa/buffer/meta.h>
#include <spa/param/buffers.h>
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
const char* const kRequest = "org.freedesktop.portal.Request";
const char* const kSession = "org.freedesktop.portal.Session";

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

// ---- D-Bus ----

std::string takeError(DBusError& e) {
    std::string text = e.message ? e.message : "unknown D-Bus error";
    dbus_error_free(&e);
    return text;
}

// The a{sv} of options every portal call takes. Named adders, not
// overloads: a string literal would pick the bool one.
class Options {
public:
    explicit Options(DBusMessageIter* args) : args_(args) {
        dbus_message_iter_open_container(args_, DBUS_TYPE_ARRAY, "{sv}", &dict_);
    }
    void addString(const char* key, const std::string& value) {
        const char* s = value.c_str();
        entry(key, DBUS_TYPE_STRING, DBUS_TYPE_STRING_AS_STRING, &s);
    }
    void addUint(const char* key, uint32_t value) {
        entry(key, DBUS_TYPE_UINT32, DBUS_TYPE_UINT32_AS_STRING, &value);
    }
    void addBool(const char* key, bool value) {
        const dbus_bool_t b = value ? TRUE : FALSE;
        entry(key, DBUS_TYPE_BOOLEAN, DBUS_TYPE_BOOLEAN_AS_STRING, &b);
    }
    void close() { dbus_message_iter_close_container(args_, &dict_); }

private:
    void entry(const char* key, int type, const char* signature, const void* value) {
        DBusMessageIter entry, variant;
        dbus_message_iter_open_container(&dict_, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
        dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, signature, &variant);
        dbus_message_iter_append_basic(&variant, type, value);
        dbus_message_iter_close_container(&entry, &variant);
        dbus_message_iter_close_container(&dict_, &entry);
    }
    DBusMessageIter* args_;
    DBusMessageIter dict_;
};

// Steps into the variant under `key` in the a{sv} `dict` stands on
bool lookup(DBusMessageIter dict, const char* key, DBusMessageIter* value) {
    if (dbus_message_iter_get_arg_type(&dict) != DBUS_TYPE_ARRAY) return false;
    DBusMessageIter entries;
    dbus_message_iter_recurse(&dict, &entries);
    for (; dbus_message_iter_get_arg_type(&entries) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&entries)) {
        DBusMessageIter entry;
        dbus_message_iter_recurse(&entries, &entry);
        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_STRING) continue;
        const char* name = nullptr;
        dbus_message_iter_get_basic(&entry, &name);
        if (!name || std::strcmp(name, key) != 0) continue;
        dbus_message_iter_next(&entry);
        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_VARIANT) return false;
        dbus_message_iter_recurse(&entry, value);
        return true;
    }
    return false;
}

std::string stringIn(DBusMessageIter dict, const char* key) {
    DBusMessageIter v;
    if (!lookup(dict, key, &v)) return {};
    const int type = dbus_message_iter_get_arg_type(&v);
    if (type != DBUS_TYPE_STRING && type != DBUS_TYPE_OBJECT_PATH) return {};
    const char* s = nullptr;
    dbus_message_iter_get_basic(&v, &s);
    return s ? s : "";
}

// What the player shared: the first stream of Start's answer
struct Shared {
    uint32_t node = 0;
    int width = 0, height = 0;
    uint32_t sourceType = 0;
};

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
    DBusMessageIter size;
    if (lookup(stream, "size", &size) && dbus_message_iter_get_arg_type(&size) == DBUS_TYPE_STRUCT) {
        DBusMessageIter wh;
        dbus_message_iter_recurse(&size, &wh);
        dbus_int32_t w = 0, h = 0;
        if (dbus_message_iter_get_arg_type(&wh) == DBUS_TYPE_INT32) {
            dbus_message_iter_get_basic(&wh, &w);
            dbus_message_iter_next(&wh);
        }
        if (dbus_message_iter_get_arg_type(&wh) == DBUS_TYPE_INT32) dbus_message_iter_get_basic(&wh, &h);
        shared.width = w;
        shared.height = h;
    }
    DBusMessageIter type;
    if (lookup(stream, "source_type", &type) && dbus_message_iter_get_arg_type(&type) == DBUS_TYPE_UINT32) {
        dbus_message_iter_get_basic(&type, &shared.sourceType);
    }
    return shared;
}

// One conversation with the portal: the bus, who we are on it, the session
struct Portal {
    DBusConnection* bus = nullptr;
    std::string sender;
    std::string session;
    uint32_t version = 0;
    int requests = 0;

    ~Portal() {
        if (!bus) return;
        dbus_connection_close(bus);
        dbus_connection_unref(bus);
    }

    // A ScreenCast property, 0 when there is none - then `error` says why
    uint32_t property(const char* name, std::string& error) {
        DBusMessage* call = dbus_message_new_method_call(kDesktop, kDesktopPath,
                                                         "org.freedesktop.DBus.Properties", "Get");
        const char* iface = kScreenCast;
        dbus_message_append_args(call, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
        DBusError e;
        dbus_error_init(&e);
        DBusMessage* reply = dbus_connection_send_with_reply_and_block(bus, call, 5000, &e);
        dbus_message_unref(call);
        if (!reply) {
            error = takeError(e);
            return 0;
        }
        uint32_t value = 0;
        DBusMessageIter it, v;
        if (dbus_message_iter_init(reply, &it) && dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT) {
            dbus_message_iter_recurse(&it, &v);
            if (dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_UINT32) dbus_message_iter_get_basic(&v, &value);
        }
        dbus_message_unref(reply);
        return value;
    }

    // One request: the call, then the Response signal on the request's
    // path. `fill` appends the call's arguments, handed the request's
    // handle_token. Returns the response - 0 done, 1 cancelled by the
    // player, 2 failed - with the signal in `answer` (the caller unrefs
    // it); -1 when no answer came, `error` saying why.
    int request(const char* method, const std::function<void(DBusMessageIter*, const std::string&)>& fill,
                const std::atomic<bool>& stopping, Clock::duration within, DBusMessage** answer,
                std::string& error) {
        const std::string token = "bedrock" + std::to_string(getpid()) + "_" + std::to_string(++requests);
        std::string path = PortalCapture::requestPath(sender, token);
        // watched before the call: the answer may come before the reply
        auto ruleFor = [](const std::string& p) {
            return "type='signal',interface='" + std::string(kRequest) + "',member='Response',path='" + p + "'";
        };
        std::string rule = ruleFor(path);
        DBusError e;
        dbus_error_init(&e);
        dbus_bus_add_match(bus, rule.c_str(), &e);
        if (dbus_error_is_set(&e)) {
            error = std::string(method) + ": " + takeError(e);
            return -1;
        }

        DBusMessage* call = dbus_message_new_method_call(kDesktop, kDesktopPath, kScreenCast, method);
        DBusMessageIter args;
        dbus_message_iter_init_append(call, &args);
        fill(&args, token);
        DBusMessage* reply = dbus_connection_send_with_reply_and_block(bus, call, 30000, &e);
        dbus_message_unref(call);
        if (!reply) {
            error = std::string(method) + ": " + takeError(e);
            dbus_bus_remove_match(bus, rule.c_str(), nullptr);
            return -1;
        }
        // A portal older than handle_token answers on a path of its own
        const char* handle = nullptr;
        if (dbus_message_get_args(reply, nullptr, DBUS_TYPE_OBJECT_PATH, &handle, DBUS_TYPE_INVALID) && handle &&
            path != handle) {
            dbus_bus_remove_match(bus, rule.c_str(), nullptr);
            path = handle;
            rule = ruleFor(path);
            dbus_bus_add_match(bus, rule.c_str(), nullptr);
        }
        dbus_message_unref(reply);

        int code = -1;
        const auto until = Clock::now() + within;
        while (code < 0 && !stopping) {
            while (DBusMessage* m = dbus_connection_pop_message(bus)) {
                const char* at = dbus_message_get_path(m);
                if (code < 0 && dbus_message_is_signal(m, kRequest, "Response") && at && path == at) {
                    DBusMessageIter it;
                    uint32_t response = 2;
                    if (dbus_message_iter_init(m, &it) && dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_UINT32) {
                        dbus_message_iter_get_basic(&it, &response);
                    }
                    code = (int)response;
                    *answer = m;
                    continue;
                }
                dbus_message_unref(m);
            }
            if (code >= 0) break;
            if (Clock::now() > until) {
                error = std::string(method) + ": no answer from the desktop";
                break;
            }
            if (!dbus_connection_read_write(bus, 100)) {
                error = "the D-Bus session bus went away";
                break;
            }
        }
        dbus_bus_remove_match(bus, rule.c_str(), nullptr);
        return code;
    }

    // The fd of the PipeWire connection the portal opened for the session
    int pipeWireRemote(std::string& error) {
        DBusMessage* call = dbus_message_new_method_call(kDesktop, kDesktopPath, kScreenCast, "OpenPipeWireRemote");
        DBusMessageIter args;
        dbus_message_iter_init_append(call, &args);
        const char* handle = session.c_str();
        dbus_message_iter_append_basic(&args, DBUS_TYPE_OBJECT_PATH, &handle);
        Options(&args).close();
        DBusError e;
        dbus_error_init(&e);
        DBusMessage* reply = dbus_connection_send_with_reply_and_block(bus, call, 10000, &e);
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

    void closeSession() {
        if (session.empty() || !bus) return;
        DBusMessage* call = dbus_message_new_method_call(kDesktop, session.c_str(), kSession, "Close");
        dbus_connection_send(bus, call, nullptr);
        dbus_connection_flush(bus);
        dbus_message_unref(call);
        session.clear();
    }
};

// The results a{sv} of a Response signal (u response, a{sv} results)
bool resultsOf(DBusMessage* answer, DBusMessageIter* results) {
    if (!dbus_message_iter_init(answer, results)) return false;
    return dbus_message_iter_next(results) && dbus_message_iter_get_arg_type(results) == DBUS_TYPE_ARRAY;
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
    {
        std::lock_guard<std::mutex> g(lock);
        due = now - copiedAt >= kCopyEvery;
    }
    const spa_data* d = buf->n_datas > 0 ? &buf->datas[0] : nullptr;
    const auto* header = static_cast<const spa_meta_header*>(
        spa_buffer_find_meta_data(buf, SPA_META_Header, sizeof(spa_meta_header)));
    const bool usable = formatKnown && d && d->chunk && d->chunk->size > 0 &&
                        (d->type == SPA_DATA_MemFd || d->type == SPA_DATA_MemPtr) &&
                        !(header && (header->flags & SPA_META_HEADER_FLAG_CORRUPTED)) &&
                        pixelsOf(format.format, pixels);
    if (usable && due) {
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
            bgr = PortalCapture::toBgr(pixelsIn.data() + d->chunk->offset, width, height, stride, pixels, crop);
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
    if (!bgr.empty()) {
        frame = std::move(bgr);
        copiedAt = now;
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

    dbus_threads_init_default();
    Portal p;
    DBusError e;
    dbus_error_init(&e);
    p.bus = dbus_bus_get_private(DBUS_BUS_SESSION, &e);
    if (!p.bus) return set(State::Failed, "no D-Bus session bus: " + takeError(e));
    // libdbus ends the whole program when the bus goes, unless told not to
    dbus_connection_set_exit_on_disconnect(p.bus, FALSE);
    p.sender = dbus_bus_get_unique_name(p.bus);

    std::string why;
    p.version = p.property("version", why);
    if (!p.version) return set(State::Failed, "the desktop has no screen-cast portal (" + why + ")");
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

    DBusMessage* answer = nullptr;
    DBusMessageIter results;
    const std::string sessionToken = "bedrock" + std::to_string(getpid());
    int code = p.request("CreateSession", [&](DBusMessageIter* args, const std::string& token) {
        Options o(args);
        o.addString("handle_token", token);
        o.addString("session_handle_token", sessionToken);
        o.close();
    }, stopping, std::chrono::seconds(30), &answer, why);
    if (code != 0) {
        if (answer) dbus_message_unref(answer);
        return give(code, "CreateSession");
    }
    if (resultsOf(answer, &results)) p.session = stringIn(results, "session_handle");
    dbus_message_unref(answer);
    answer = nullptr;
    if (p.session.empty()) return give(2, "CreateSession");
    const std::string closedRule = "type='signal',interface='" + std::string(kSession) +
                                   "',member='Closed',path='" + p.session + "'";
    dbus_bus_add_match(p.bus, closedRule.c_str(), nullptr);

    // A window, or a whole screen where the desktop shares no windows. Both
    // where it can: a game in full screen is as well read off its monitor.
    uint32_t types = sources & (kWindow | kMonitor);
    if (!types) types = kMonitor;
    const std::string restore = PortalCapture::readToken(keptIn);
    code = p.request("SelectSources", [&](DBusMessageIter* args, const std::string& token) {
        const char* session = p.session.c_str();
        dbus_message_iter_append_basic(args, DBUS_TYPE_OBJECT_PATH, &session);
        Options o(args);
        o.addString("handle_token", token);
        o.addUint("types", types);
        o.addBool("multiple", false);
        if (cursors & kCursorHidden) o.addUint("cursor_mode", kCursorHidden);
        if (p.version >= 4) {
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
        const char* session = p.session.c_str();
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

    const int fd = p.pipeWireRemote(why);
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
            while (DBusMessage* m = dbus_connection_pop_message(p.bus)) {
                const char* at = dbus_message_get_path(m);
                if (dbus_message_is_signal(m, kSession, "Closed") && at && p.session == at) closed = true;
                dbus_message_unref(m);
            }
            if (closed) break;
            if (!dbus_connection_read_write(p.bus, 200)) break;
        }
        if (closed) p.session.clear();   // nothing left to close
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

void PortalCapture::setTokenFile(const std::filesystem::path& file) {
    std::lock_guard<std::mutex> g(impl_->lock);
    impl_->tokenFile = file;
}

#endif  // BEDROCK_WITH_PORTAL

}  // namespace SCMiner
