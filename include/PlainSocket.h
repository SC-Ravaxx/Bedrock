#pragma once

// Plain sockets, the Windows and the POSIX way written once, for the phone
// page's server (PhoneServer.cpp) and Game Telemetry's stream
// (TelemetryFeed.cpp); what each speaks over them stays in its file.
// winsock2.h has to come before windows.h: include this ahead of any header
// that brings windows.h in.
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
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstddef>
#include <string>

namespace SCMiner {
namespace PlainSocket {

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket NO_SOCKET = INVALID_SOCKET;
inline void closeSocket(Socket s) { closesocket(s); }
// The last call on a non-blocking socket has only started
inline bool wouldBlock() {
    const int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
inline void setBlocking(Socket s, bool on) {
    u_long nonBlocking = on ? 0 : 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
}
#else
using Socket = int;
constexpr Socket NO_SOCKET = -1;
inline void closeSocket(Socket s) { ::close(s); }
inline bool wouldBlock() { return errno == EINPROGRESS || errno == EWOULDBLOCK; }
inline void setBlocking(Socket s, bool on) {
    const int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, on ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK));
}
#endif

// Windows wants its sockets started, once, before the first is made
inline bool netReady() {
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

// How long one receive and one send on `s` may wait
inline void setTimeouts(Socket s, int ms) {
#ifdef _WIN32
    const DWORD t = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof(t));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&t), sizeof(t));
#else
    timeval t{};
    t.tv_sec = ms / 1000;
    t.tv_usec = (ms % 1000) * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof(t));
#endif
}

// Whether something comes in on `s` within `ms`
inline bool readable(Socket s, int ms) {
    fd_set ready;
    FD_ZERO(&ready);
    FD_SET(s, &ready);
    timeval wait{};
    wait.tv_sec = ms / 1000;
    wait.tv_usec = (ms % 1000) * 1000;
    return select((int)s + 1, &ready, nullptr, nullptr, &wait) > 0;
}

// All of it, a megabyte per send at most (Windows' send counts in int)
inline bool sendAll(Socket s, const char* data, std::size_t size) {
    while (size > 0) {
        const int chunk = (int)(std::min)(size, (std::size_t)1 << 20);
#ifdef _WIN32
        const int sent = ::send(s, data, chunk, 0);
#else
        // (a peer gone mid-answer is an error here, not a SIGPIPE that ends
        // Bedrock)
        const int sent = (int)::send(s, data, (std::size_t)chunk, MSG_NOSIGNAL);
#endif
        if (sent <= 0) return false;
        data += sent;
        size -= (std::size_t)sent;
    }
    return true;
}

inline bool sendAll(Socket s, const std::string& bytes) { return sendAll(s, bytes.data(), bytes.size()); }

inline int recvSome(Socket s, char* into, int room) {
#ifdef _WIN32
    return ::recv(s, into, room, 0);
#else
    return (int)::recv(s, into, (std::size_t)room, 0);
#endif
}

}  // namespace PlainSocket
}  // namespace SCMiner
