// Game Telemetry's stream read by Bedrock (TelemetryFeed.h): HTTP/2 and gRPC
// on plain sockets, the messages' few fields read by hand, on a thread of
// its own. Not here: what the balance means (Wallet.cpp).
#include "TelemetryFeed.h"

#include <chrono>
#include <cstdint>
#include <ctime>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
namespace {
using Socket = SOCKET;
constexpr Socket NO_SOCKET = INVALID_SOCKET;
void closeSocket(Socket s) { closesocket(s); }
bool wouldBlock() {
    const int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
void setBlocking(Socket s, bool on) {
    u_long nonBlocking = on ? 0 : 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
}
}  // namespace
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
namespace {
using Socket = int;
constexpr Socket NO_SOCKET = -1;
void closeSocket(Socket s) { ::close(s); }
bool wouldBlock() { return errno == EINPROGRESS || errno == EWOULDBLOCK; }
void setBlocking(Socket s, bool on) {
    const int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, on ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK));
}
}  // namespace
#endif

namespace SCMiner {
namespace Telemetry {

namespace {

// HTTP/2 (RFC 9113): the frames the stream has, their flags
constexpr int DATA = 0, HEADERS = 1, RST_STREAM = 3, SETTINGS = 4, PING = 6, GOAWAY = 7, WINDOW_UPDATE = 8,
              CONTINUATION = 9;
constexpr int END_STREAM = 0x1, ACK = 0x1, END_HEADERS = 0x4, PADDED = 0x8;
// the call's stream: the first a client opens
constexpr unsigned STREAM = 1;
// The largest frame a peer may send without asking (SETTINGS_MAX_FRAME_SIZE
// unchanged), and the largest message taken: the game's are half a kilobyte
constexpr size_t FRAME_MOST = 1u << 14;
constexpr size_t MESSAGE_MOST = 1u << 20;
// Silent this long, the stream is taken for gone
constexpr auto SILENT = std::chrono::seconds(10);

std::string be32(uint32_t v) {
    return std::string{(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v};
}

uint32_t be32At(const std::string& s, size_t at) {
    return ((uint32_t)(unsigned char)s[at] << 24) | ((uint32_t)(unsigned char)s[at + 1] << 16) |
           ((uint32_t)(unsigned char)s[at + 2] << 8) | (uint32_t)(unsigned char)s[at + 3];
}

// HPACK (RFC 7541 5.1): a length on seven bits - from 127 on, what is over
// it in the bytes after, seven bits each, the lowest first
std::string length7(size_t n) {
    if (n < 127) return std::string(1, (char)n);
    std::string out(1, (char)127);
    for (n -= 127; n >= 128; n >>= 7) out += (char)(0x80 | (n & 0x7F));
    return out + (char)n;
}

// HPACK (RFC 7541 6.2.2): a header written out whole, its name new, not
// indexed, no Huffman
std::string literal(const std::string& name, const std::string& value) {
    return std::string(1, '\0') + length7(name.size()) + name + length7(value.size()) + value;
}

// ---- protobuf's wire format, as much as reading needs ----
struct Wire {
    const unsigned char* p;
    const unsigned char* end;
    bool varint(uint64_t& v) {
        v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (p >= end) return false;
            const unsigned char b = *p++;
            v |= (uint64_t)(b & 0x7F) << shift;
            if (!(b & 0x80)) return true;
        }
        return false;
    }
    bool field(uint32_t& number, int& type) {
        uint64_t key = 0;
        if (!varint(key)) return false;
        number = (uint32_t)(key >> 3);
        type = (int)(key & 7);
        return number != 0;
    }
    bool bytes(Wire& inside) {
        uint64_t n = 0;
        if (!varint(n) || n > (uint64_t)(end - p)) return false;
        inside = Wire{p, p + n};
        p += n;
        return true;
    }
    bool text(std::string& out) {
        Wire inside{};
        if (!bytes(inside)) return false;
        out.assign((const char*)inside.p, (size_t)(inside.end - inside.p));
        return true;
    }
    bool skip(int type) {
        switch (type) {
            case 0: {
                uint64_t v = 0;
                return varint(v);
            }
            case 1:
                if (end - p < 8) return false;
                p += 8;
                return true;
            case 2: {
                Wire inside{};
                return bytes(inside);
            }
            case 5:
                if (end - p < 4) return false;
                p += 4;
                return true;
            default:
                return false;   // groups are not in proto3
        }
    }
    // Every field to the end, each handed to `take(number, type)`: it reads
    // the value or skips it, and says whether that went well
    template <class F>
    bool each(F take) {
        while (p < end) {
            uint32_t number = 0;
            int type = 0;
            if (!field(number, type) || !take(number, type)) return false;
        }
        return true;
    }
};

// VehicleFrame { VehicleState state = 2 } - VehicleState { name = 1; class_name = 2 }
bool vehicleFrame(Wire w, Frame& out) {
    return w.each([&](uint32_t n, int t) {
        if (n != 2 || t != 2) return w.skip(t);
        Wire state{};
        if (!w.bytes(state)) return false;
        return state.each([&](uint32_t m, int u) {
            if (m == 1 && u == 2) return state.text(out.vehicleName);
            if (m == 2 && u == 2) return state.text(out.vehicleClass);
            return state.skip(u);
        });
    });
}

// EventsFrame { repeated GameEvent events = 1 } - GameEvent { type = 1 }
bool eventsFrame(Wire w, Frame& out) {
    return w.each([&](uint32_t n, int t) {
        if (n != 1 || t != 2) return w.skip(t);
        Wire event{};
        if (!w.bytes(event)) return false;
        int type = 0;
        const bool read = event.each([&](uint32_t m, int u) {
            if (m != 1 || u != 0) return event.skip(u);
            uint64_t v = 0;
            if (!event.varint(v)) return false;
            type = (int)v;
            return true;
        });
        if (!read) return false;
        out.events.push_back(type);
        return true;
    });
}

// ActorFrame { ActorState state = 2 } - ActorState { locomotion = 1;
// crew_role = 2; seat_name = 3; int64 uec_balance = 4 }
bool actorFrame(Wire w, Frame& out) {
    return w.each([&](uint32_t n, int t) {
        if (n != 2 || t != 2) return w.skip(t);
        Wire state{};
        if (!w.bytes(state)) return false;
        return state.each([&](uint32_t m, int u) {
            if (m == 3 && u == 2) return state.text(out.seat);
            if ((m == 1 || m == 2 || m == 4) && u == 0) {
                uint64_t v = 0;
                if (!state.varint(v)) return false;
                if (m == 1) out.locomotion = (int)v;
                if (m == 2) out.role = (int)v;
                if (m == 4) out.uec = (long long)v;
                return true;
            }
            return state.skip(u);
        });
    });
}

bool netReady() {
#ifdef _WIN32
    static const bool ready = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return ready;
#else
    return true;
#endif
}

bool readable(Socket s, int ms) {
    fd_set ready;
    FD_ZERO(&ready);
    FD_SET(s, &ready);
    timeval wait{};
    wait.tv_sec = ms / 1000;
    wait.tv_usec = (ms % 1000) * 1000;
    return select((int)s + 1, &ready, nullptr, nullptr, &wait) > 0;
}

// This machine's port, given `ms` to answer: Windows tries a refused
// connection on itself again for two seconds
Socket connectTo(int port, int ms) {
    Socket s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == NO_SOCKET) return NO_SOCKET;
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_port = htons((unsigned short)port);
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setBlocking(s, false);
    if (connect(s, reinterpret_cast<const sockaddr*>(&at), sizeof(at)) != 0) {
        if (!wouldBlock()) {
            closeSocket(s);
            return NO_SOCKET;
        }
        fd_set done, failed;
        FD_ZERO(&done);
        FD_ZERO(&failed);
        FD_SET(s, &done);
        FD_SET(s, &failed);
        timeval wait{};
        wait.tv_sec = ms / 1000;
        wait.tv_usec = (ms % 1000) * 1000;
        int error = 0;
        socklen_t size = sizeof(error);
        if (select((int)s + 1, nullptr, &done, &failed, &wait) <= 0 || !FD_ISSET(s, &done) ||
            getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) != 0 || error != 0) {
            closeSocket(s);
            return NO_SOCKET;
        }
    }
    setBlocking(s, true);
    return s;
}

bool sendAll(Socket s, const std::string& bytes) {
    size_t at = 0;
    while (at < bytes.size()) {
#ifdef _WIN32
        const int sent = ::send(s, bytes.data() + at, (int)(bytes.size() - at), 0);
#else
        const int sent = (int)::send(s, bytes.data() + at, bytes.size() - at, MSG_NOSIGNAL);
#endif
        if (sent <= 0) return false;
        at += (size_t)sent;
    }
    return true;
}

}  // namespace

bool decode(const std::string& message, Frame& out) {
    out = Frame();
    Wire w{(const unsigned char*)message.data(), (const unsigned char*)message.data() + message.size()};
    return w.each([&](uint32_t n, int t) {
        // TelemetryStreamResponse { vehicle = 3; weapons = 4; events = 5; actor = 6; ... }
        if (t != 2 || (n != 3 && n != 5 && n != 6)) return w.skip(t);
        Wire inside{};
        if (!w.bytes(inside)) return false;
        if (n == 3) return vehicleFrame(inside, out);
        if (n == 5) return eventsFrame(inside, out);
        out.actor = true;
        return actorFrame(inside, out);
    });
}

std::string frameOf(int type, int flags, unsigned stream, const std::string& payload) {
    const uint32_t n = (uint32_t)payload.size();
    std::string out{(char)(n >> 16), (char)(n >> 8), (char)n, (char)type, (char)flags};
    return out + be32(stream & 0x7FFFFFFFu) + payload;
}

std::string opening(const std::string& authority, const std::string& passphrase) {
    std::string headers = literal(":method", "POST") + literal(":scheme", "http") +
                          literal(":path", "/sc.game.telemetry.v1.GameTelemetryService/TelemetryStream") +
                          literal(":authority", authority) + literal("content-type", "application/grpc") +
                          literal("te", "trailers") + literal("user-agent", "Bedrock");
    if (!passphrase.empty()) headers += literal("authorization", "Bearer " + passphrase);
    // the request's one message: not compressed, empty (TelemetryStreamRequest has no fields)
    const std::string message(5, '\0');
    return std::string("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n") + frameOf(SETTINGS, 0, 0) +
           frameOf(HEADERS, END_HEADERS, STREAM, headers) + frameOf(DATA, END_STREAM, STREAM, message);
}

bool Reader::take(const char* data, size_t size) {
    if (over_) return false;
    buffer_.append(data, size);
    size_t at = 0;
    while (!over_ && buffer_.size() - at >= 9) {
        const size_t length = ((size_t)(unsigned char)buffer_[at] << 16) | ((size_t)(unsigned char)buffer_[at + 1] << 8) |
                              (size_t)(unsigned char)buffer_[at + 2];
        if (length > FRAME_MOST) {
            why = "a frame larger than allowed";
            over_ = true;
            break;
        }
        if (buffer_.size() - at < 9 + length) break;
        const int type = (unsigned char)buffer_[at + 3], flags = (unsigned char)buffer_[at + 4];
        const unsigned stream = be32At(buffer_, at + 5) & 0x7FFFFFFFu;
        const std::string payload = buffer_.substr(at + 9, length);
        at += 9 + length;
        switch (type) {
            case SETTINGS:
                if (!(flags & ACK)) reply += frameOf(SETTINGS, ACK, 0);
                break;
            case PING:
                if (!(flags & ACK)) reply += frameOf(PING, ACK, 0, payload);
                break;
            case GOAWAY:
                why = "the game closed the connection";
                over_ = true;
                break;
            case RST_STREAM:
                if (stream == STREAM) {
                    why = "the game reset the stream";
                    over_ = true;
                }
                break;
            case DATA: {
                if (stream != STREAM) break;
                // the window back, for the connection and the stream - the
                // padding counts too
                if (length > 0) {
                    reply += frameOf(WINDOW_UPDATE, 0, 0, be32((uint32_t)length));
                    reply += frameOf(WINDOW_UPDATE, 0, STREAM, be32((uint32_t)length));
                }
                std::string body = payload;
                if (flags & PADDED) {
                    const size_t pad = body.empty() ? 0 : (unsigned char)body[0];
                    if (body.empty() || pad + 1 > body.size()) {
                        why = "padding larger than its frame";
                        over_ = true;
                        break;
                    }
                    body = body.substr(1, body.size() - 1 - pad);
                }
                data_ += body;
                // gRPC's messages: a byte for compressed, four for the length
                while (data_.size() >= 5) {
                    const size_t n = be32At(data_, 1);
                    if (n > MESSAGE_MOST) {
                        why = "a message larger than allowed";
                        over_ = true;
                        break;
                    }
                    if (data_.size() < 5 + n) break;
                    // (none is compressed: the call did not offer any)
                    if (data_[0] == 0) messages.push_back(data_.substr(5, n));
                    data_.erase(0, 5 + n);
                }
                if (!over_ && (flags & END_STREAM)) {
                    why = "the stream ended";
                    over_ = true;
                }
                break;
            }
            case HEADERS:
            case CONTINUATION:
                // the answer's headers, or its trailers: these end the call
                if (stream == STREAM && (flags & END_STREAM)) {
                    why = "the stream ended";
                    over_ = true;
                }
                break;
            default:
                break;
        }
    }
    buffer_.erase(0, at);
    return !over_;
}

Feed::Feed(int port, int againMs) : port_(port), againMs_(againMs) {}

Feed::~Feed() { stop(); }

void Feed::start() {
    if (thread_.joinable()) return;
    stopping_ = false;
    thread_ = std::thread([this] { run(); });
}

void Feed::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

Feed::State Feed::look() {
    std::lock_guard<std::mutex> lock(mutex_);
    State out = state_;
    state_.events.clear();
    return out;
}

void Feed::setPassphrase(const std::string& passphrase) {
    std::lock_guard<std::mutex> lock(mutex_);
    passphrase_ = passphrase;
}

bool Feed::pause(int ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    wake_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return stopping_.load(); });
    return !stopping_;
}

void Feed::run() {
    if (!netReady()) return;
    while (!stopping_) {
        const Socket s = connectTo(port_, 1000);
        if (s == NO_SOCKET) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                state_.turnedDown = false;
                state_.turnedDownWith.clear();
            }
            if (!pause(againMs_)) break;
            continue;
        }
        std::string passphrase;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            passphrase = passphrase_;
        }
        bool fine = sendAll(s, opening("127.0.0.1:" + std::to_string(port_), passphrase));
        Reader reader;
        bool ended = false, fed = false;   // the game ended the call; a message came
        auto heard = std::chrono::steady_clock::now();
        std::vector<char> chunk(1 << 16);
        while (fine && !stopping_) {
            if (!readable(s, 500)) {
                // nothing for a while: the game is gone, or stuck
                if (std::chrono::steady_clock::now() - heard > SILENT) break;
                continue;
            }
            const int n = (int)recv(s, chunk.data(), (int)chunk.size(), 0);
            if (n <= 0) break;
            fine = reader.take(chunk.data(), (size_t)n);
            if (!fine) ended = true;
            if (!reader.reply.empty()) {
                if (!sendAll(s, reader.reply)) fine = false;
                reader.reply.clear();
            }
            if (reader.messages.empty()) continue;
            heard = std::chrono::steady_clock::now();
            Frame newest;
            bool any = false;
            std::vector<int> events;
            long long count = 0;
            for (const std::string& m : reader.messages) {
                Frame f;
                if (!decode(m, f)) continue;
                count++;
                events.insert(events.end(), f.events.begin(), f.events.end());
                newest = std::move(f);
                any = true;
            }
            reader.messages.clear();
            if (!any) continue;
            fed = true;
            std::lock_guard<std::mutex> lock(mutex_);
            if (!state_.connected) {
                state_.connected = true;
                state_.connectedAt = (long long)std::time(nullptr);
            }
            state_.messages += count;
            state_.last = std::move(newest);
            state_.events.insert(state_.events.end(), events.begin(), events.end());
            state_.turnedDown = false;
            state_.turnedDownWith.clear();
        }
        closeSocket(s);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            state_.connected = false;
            // (the call ended before a message: turned down - as the game does
            // without its passphrase, or with an old one)
            if (ended && !fed) {
                state_.turnedDown = true;
                state_.turnedDownWith = passphrase;
            }
        }
        if (!pause(againMs_)) break;
    }
}

void Startup::line(std::string_view text) {
    if (endpointNext_) {
        endpointNext_ = false;
        const size_t at = text.find("Endpoint '");
        if (at != std::string_view::npos) {
            const size_t colon = text.find(':', at), end = text.find('\'', at + 10);
            int port = 0;
            for (size_t i = colon + 1; colon != std::string_view::npos && i < end && i < text.size(); i++) {
                if (text[i] < '0' || text[i] > '9' || port > 65535) {
                    port = 0;
                    break;
                }
                port = port * 10 + (text[i] - '0');
            }
            if (end != std::string_view::npos && port > 0 && port <= 65535) refused_ = port;
            return;
        }
    }
    if (text.find("Log started on") != std::string_view::npos) {
        refused_ = 0;
    } else if (text.find("<Service Startup Failed>") != std::string_view::npos) {
        refused_ = PORT;
        endpointNext_ = true;
    } else if (text.find("<GameTelemetry> Local services server is running") != std::string_view::npos) {
        refused_ = 0;
    }
}

}  // namespace Telemetry
}  // namespace SCMiner
