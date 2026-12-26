// The self-test of the Wallet page's figures: Game Telemetry's stream read as
// the game sends it (TelemetryFeed.h) - messages the game sent, only their
// balance made up - and the balance kept in sessions (Wallet.h).
// (the sockets first: windows.h, which the rest brings, would bring the old
// winsock.h in their way)
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "SelfTestSupport.h"
#include "AppPaths.h"
#include "GameFiles.h"
#include "GameLogPlaces.h"
#include "RefineryOrders.h"
#include "TelemetryFeed.h"
#include "Wallet.h"
#include "RefineryWorth.h"
#include "WalletLog.h"
#include "TelemetrySeat.h"
#include "WalletPeriods.h"
#include "WalletActivity.h"
#include "Portability.h"
#include "SaleCheck.h"
#include "UexPrices.h"
#include "WalletCsv.h"
#include "WalletGoal.h"
#include "WalletKinds.h"
#include "WalletSplit.h"
#include "WhereToBuy.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
#include <tuple>

namespace selftest_detail {

namespace {

// A message of the stream as the game sent it on 20 Nov 2026 (5.0 PTU
// 13238477): the player in a Terrapin's pilot seat, its two guns - the
// balance (1,234,567) and the numbers in the names made up
const char* const SHIP_HEX =
    "1a8b021288020a20414e564c5f546572726170696e5f4d656469635f3130303030303030303030341213414e564c5f54"
    "6572726170696e5f4d6564696320013a140801100118012004280230023801400148015001428c010a06080110031801"
    "124f0a04080110011204080110011a04080110012204080110012a0030013a0408011001420208014a02080152040801"
    "10015a0408011001600168017001780182010408011001880101920104080110011a310dff97083815255d7f3f220515"
    "89262f422a051d0000803f35ffff7f7f3decc66f4045f89708384d5199993f553b978f3f4a1008011001180120012801"
    "380140014801520b0d0000803f12040000803f5d0000803f620408021001226a0a0418014001222a0a224b4c57455f4c"
    "6173657252657065617465725f53325f313030303030303030303738100118012001222a0a224b4c57455f4c61736572"
    "52657065617465725f53325f3130303030303030303037371001180120012a04080110302a0408021005328e010a4b0a"
    "0a0da6a3c642150000c842120a0d0000803f150000803f1a0a0d08f89242150000c842220a0d74e72042150000c8422a"
    "0a0d00001242150000c8423d1020714245320b803f4d0000803f1236080310011a2c414e564c5f546572726170696e5f"
    "53434974656d5f536561745f50696c6f745f3130303030303030303033322087ad4b1a070dfdffa7411801";
// ...and on foot, the balance 9,876,543,210 (more than 32 bits hold)
const char* const FOOT_HEX =
    "32600a4b0a0a0da6a3c642150000c842120a0d0000803f150000803f1a0a0d08f89242150000c842220a0d74e7204215"
    "0000c8422a0a0d00001242150000c8423d1020714245320b803f4d0000803f1208080120eaadc0e5241a070dfdffa741"
    "1801";

std::string unhex(const char* h) {
    std::string out;
    for (const char* p = h; p[0] && p[1]; p += 2) out += (char)std::stoi(std::string(p, 2), nullptr, 16);
    return out;
}

// gRPC's frame for a message: not compressed, its length
std::string grpcMessage(const std::string& m) {
    const uint32_t n = (uint32_t)m.size();
    return std::string(1, '\0') + (char)(n >> 24) + (char)(n >> 16) + (char)(n >> 8) + (char)n + m;
}

std::string be32(uint32_t n) { return std::string{(char)(n >> 24), (char)(n >> 16), (char)(n >> 8), (char)n}; }

// The call's headers as Bedrock writes them (Telemetry::opening): each a
// literal with a new name (RFC 7541 6.2.2), its lengths on seven bits and on
// (5.1)
std::map<std::string, std::string> headersOf(const std::string& opening) {
    std::map<std::string, std::string> out;
    size_t at = 24;   // (the preface)
    while (at + 9 <= opening.size()) {
        const size_t length = ((size_t)(unsigned char)opening[at] << 16) |
                              ((size_t)(unsigned char)opening[at + 1] << 8) | (size_t)(unsigned char)opening[at + 2];
        const bool headers = opening[at + 3] == 1;
        const std::string block = opening.substr(at + 9, length);
        at += 9 + length;
        if (!headers) continue;
        size_t i = 0;
        const auto number = [&](size_t& n) {
            if (i >= block.size()) return false;
            n = (unsigned char)block[i++] & 0x7F;
            for (int shift = 0; n >= 127 && i < block.size(); shift += 7) {
                const unsigned char b = (unsigned char)block[i++];
                n += (size_t)(b & 0x7F) << shift;
                if (!(b & 0x80)) return true;
            }
            return n < 127;
        };
        size_t n = 0, v = 0;
        while (i < block.size() && block[i++] == '\0' && number(n) && i + n <= block.size()) {
            const std::string name = block.substr(i, n);
            i += n;
            if (!number(v) || i + v > block.size()) break;
            out[name] = block.substr(i, v);
            i += v;
        }
    }
    return out;
}

// ---- a server on this machine, for the stream's tests ----
#ifdef _WIN32
using Sock = SOCKET;
const Sock NO_SOCK = INVALID_SOCKET;
void shut(Sock s) { closesocket(s); }
#else
using Sock = int;
const Sock NO_SOCK = -1;
void shut(Sock s) { ::close(s); }
#endif

// Listening on a free port of 127.0.0.1, which `port` gets; NO_SOCK where it
// could not
Sock listenHere(int& port) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    const Sock server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == NO_SOCK) return NO_SOCK;
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof(at);
    if (bind(server, reinterpret_cast<sockaddr*>(&at), sizeof(at)) != 0 || listen(server, 1) != 0 ||
        getsockname(server, reinterpret_cast<sockaddr*>(&at), &size) != 0) {
        shut(server);
        return NO_SOCK;
    }
    port = (int)ntohs(at.sin_port);
    return server;
}

// Whether `s` has something within `ms`: bytes, its end, or - listening - a
// call
bool readyWithin(Sock s, int ms) {
    fd_set ready;
    FD_ZERO(&ready);
    FD_SET(s, &ready);
    timeval wait{};
    wait.tv_sec = ms / 1000;
    wait.tv_usec = (ms % 1000) * 1000;
    return select((int)s + 1, &ready, nullptr, nullptr, &wait) > 0;
}

// A call taken within `ms`; NO_SOCK where none came. A stand-in server that
// waits in accept alone keeps the run from ending when Bedrock's client never
// calls - the failure its check is there for.
Sock acceptWithin(Sock server, int ms) {
    return readyWithin(server, ms) ? accept(server, nullptr, nullptr) : NO_SOCK;
}

// A client's call read to its end: the one empty message that ends it
// (Telemetry::opening)
std::string callOf(Sock c) {
    const std::string last = SCMiner::Telemetry::frameOf(0, 1, 1, std::string(5, '\0'));
    std::string got;
    char buffer[4096];
    while ((got.size() < last.size() || got.compare(got.size() - last.size(), last.size(), last) != 0) &&
           readyWithin(c, 2000)) {
        const int n = (int)recv(c, buffer, (int)sizeof buffer, 0);
        if (n <= 0) break;
        got.append(buffer, (size_t)n);
    }
    return got;
}

// A call closed as a server closes it: nothing more sent, what the client
// still sends read to its end - else a reset could take the answer with it
void closeGently(Sock c) {
#ifdef _WIN32
    shutdown(c, SD_SEND);
#else
    shutdown(c, SHUT_WR);
#endif
    char buffer[4096];
    while (readyWithin(c, 1000) && recv(c, buffer, (int)sizeof buffer, 0) > 0) {
    }
    shut(c);
}

}  // namespace

void checkTelemetryFeed(bool& allPassed) {
    namespace T = SCMiner::Telemetry;
    const std::string ship = unhex(SHIP_HEX), foot = unhex(FOOT_HEX);
    // ---- a message: the fields Bedrock uses ----
    T::Frame f;
    allPassed &= check(T::decode(ship, f) && f.actor && f.uec == 1234567 &&
                           f.seat == "ANVL_Terrapin_SCItem_Seat_Pilot_100000000032" && f.role == 1 && f.locomotion == 3 &&
                           f.vehicleClass == "ANVL_Terrapin_Medic" && f.vehicleName == "ANVL_Terrapin_Medic_100000000004" &&
                           f.events.empty(),
                       "Game Telemetry's stream: a message as the game sends it read - the aUEC, the seat and its role, "
                       "the ship");
    T::Frame g;
    allPassed &= check(T::decode(foot, g) && g.actor && g.uec == 9876543210LL && g.seat.empty() && g.role == 0 &&
                           g.locomotion == 1 && g.vehicleClass.empty(),
                       "Game Telemetry's stream: on foot no seat and no ship, a balance past 32 bits whole");
    // the events after everything else, as protobuf allows: a seat taken, a seat left
    T::Frame e;
    allPassed &= check(T::decode(ship + std::string("\x2a\x08\x0a\x02\x08\x03\x0a\x02\x08\x04", 10), e) &&
                           e.events == std::vector<int>{3, 4} && e.uec == 1234567,
                       "Game Telemetry's stream: the events read wherever they come in the message");
    // the seat's operator mode (5.0 PTU 13284307 on) in a second actor part after everything else: mining
    T::Frame m;
    allPassed &= check(T::decode(ship + std::string("\x32\x04\x12\x02\x28\x07", 6), m) &&
                           m.operatorMode == T::MODE_MINING && m.uec == 1234567 && f.operatorMode == 0,
                       "Game Telemetry's stream: the seat's operator mode read (mining), 0 where a message has none");
    // the game's state (the same builds on) in a game part with its mode's name after it: loading
    T::Frame stateFrame;
    allPassed &= check(T::decode(ship + std::string("\x4a\x0f\x08\x02\x1a\x0bSC_Frontend", 17), stateFrame) &&
                           stateFrame.gameState == T::GAME_LOADING && stateFrame.uec == 1234567 && f.gameState == 0,
                       "Game Telemetry's stream: the game's state read (loading), 0 where a message has none");
    T::Frame bad;
    allPassed &= check(!T::decode(ship.substr(0, ship.size() - 3), bad) && !T::decode(std::string("\x32\x7f\x10", 3), bad) &&
                           T::decode(std::string(), bad) && !bad.actor,
                       "Game Telemetry's stream: a message cut short is none; an empty one says nothing");

    // ---- HTTP/2 as the game's server sends it ----
    {
        const std::string a = grpcMessage(ship), b = grpcMessage(foot);
        std::string wire;
        wire += T::frameOf(4, 0, 0, std::string("\x00\x03\x00\x00\x00\x64", 6));   // SETTINGS: 100 streams
        wire += T::frameOf(1, 4, 1, std::string("\x88", 1));                         // HEADERS: 200
        wire += T::frameOf(0, 0, 1, a.substr(0, 200));                               // a message over two frames
        wire += T::frameOf(0, 0, 1, a.substr(200));
        wire += T::frameOf(6, 0, 0, "pingpong");                                     // PING
        wire += T::frameOf(0, 8, 1, std::string(1, '\x04') + b + std::string(4, '\0'));   // padded, four bytes of it
        wire += T::frameOf(1, 5, 1, std::string("\x40\x0bgrpc-status\x01" "0", 15));      // the trailers, END_STREAM
        const auto run = [&](size_t step, T::Reader& r) {
            bool open = true;
            for (size_t at = 0; at < wire.size(); at += step) open = r.take(wire.data() + at, (std::min)(step, wire.size() - at));
            return open;
        };
        T::Reader whole, bytewise;
        const bool wholeOpen = run(wire.size(), whole), byteOpen = run(1, bytewise);
        const auto window = [](uint32_t n) { return T::frameOf(8, 0, 0, be32(n)) + T::frameOf(8, 0, 1, be32(n)); };
        const std::string reply = T::frameOf(4, 1, 0) + window(200) + window((uint32_t)a.size() - 200) +
                                  T::frameOf(6, 1, 0, "pingpong") + window((uint32_t)(1 + b.size() + 4));
        allPassed &= check(whole.messages == std::vector<std::string>{ship, foot} && bytewise.messages == whole.messages,
                           "Game Telemetry's stream: the messages put together however frames and reads cut them, the "
                           "padding taken off");
        allPassed &= check(whole.reply == reply && bytewise.reply == reply,
                           "Game Telemetry's stream: settings and pings answered, the window given back for each DATA "
                           "frame (without, the game stops sending)");
        allPassed &= check(!wholeOpen && !byteOpen && whole.why == "the stream ended" && !whole.take("x", 1),
                           "Game Telemetry's stream: the call's trailers end it");
        T::Reader big, gone;
        const std::string huge = T::frameOf(0, 0, 1, std::string(20000, 'x'));
        const std::string away = T::frameOf(7, 0, 0, std::string(8, '\0'));
        allPassed &= check(!big.take(huge.data(), 9) && big.why == "a frame larger than allowed" &&
                               !gone.take(away.data(), away.size()) && gone.why == "the game closed the connection",
                           "Game Telemetry's stream: a frame larger than allowed, or the game going away, ends it");
        const std::string o = T::opening("127.0.0.1:2942");
        const std::string preface = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n", last = T::frameOf(0, 1, 1, std::string(5, '\0'));
        allPassed &= check(o.compare(0, preface.size(), preface) == 0 &&
                               o.find("/sc.game.telemetry.v1.GameTelemetryService/TelemetryStream") != std::string::npos &&
                               o.find("application/grpc") != std::string::npos && o.size() > last.size() &&
                               o.compare(o.size() - last.size(), last.size(), last) == 0,
                           "Game Telemetry's stream: the call opened as gRPC has it - the preface, the service's path, "
                           "one empty message ending it");
        // the game's passphrase with the call: 128 characters too, its length
        // past one byte as HPACK writes it
        const std::string longest(128, 'q');
        const auto with = headersOf(T::opening("127.0.0.1:2942", "otter-lamp-quartz"));
        const auto withLongest = headersOf(T::opening("127.0.0.1:2942", longest));
        const auto without = headersOf(o);
        allPassed &= check(with.count("authorization") && with.at("authorization") == "Bearer otter-lamp-quartz" &&
                               withLongest.count("authorization") &&
                               withLongest.at("authorization") == "Bearer " + longest && withLongest.size() == 8 &&
                               without.size() == 7 && !without.count("authorization") &&
                               without.count(":path") &&
                               without.at(":path") == "/sc.game.telemetry.v1.GameTelemetryService/TelemetryStream",
                           "Game Telemetry's stream: the game's passphrase sent with the call as \"authorization: Bearer\" "
                           "- 128 characters too -; without one, none");
    }

    // ---- the stream from a server on this machine: up, read, gone ----
    {
        int port = 1;
        const Sock server = listenHere(port);
        const bool listening = server != NO_SOCK;
        std::atomic<bool> asked{false};
        // the time the check gives the whole round, the call included
        const int roundMs = 6000;
        std::thread game([&] {
            if (!listening) return;
            const Sock c = acceptWithin(server, roundMs);
            if (c == NO_SOCK) return;
            // the call, then the answer: settings, headers, a message - and a
            // moment later gone, as the game when it closes
            std::string got;
            char buffer[4096];
            while (got.find("TelemetryStream") == std::string::npos) {
                const int n = (int)recv(c, buffer, (int)sizeof buffer, 0);
                if (n <= 0) break;
                got.append(buffer, (size_t)n);
            }
            asked = got.compare(0, 24, "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n") == 0;
            const std::string answer =
                T::frameOf(4, 0, 0) + T::frameOf(1, 4, 1, std::string("\x88", 1)) + T::frameOf(0, 0, 1, grpcMessage(ship));
            send(c, answer.data(), (int)answer.size(), 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
            shut(c);
        });
        T::Feed feed(port);
        feed.start();
        T::Feed::State seen;
        bool up = false, down = false;
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(roundMs);
        while (std::chrono::steady_clock::now() < until) {
            const T::Feed::State s = feed.look();
            if (s.connected && s.last.uec == 1234567) {
                up = true;
                seen = s;
            }
            if (up && !s.connected) {
                down = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        const auto stopping = std::chrono::steady_clock::now();
        feed.stop();
        const auto stopped = std::chrono::steady_clock::now() - stopping;
        game.join();
        if (listening) shut(server);
        allPassed &= check(listening && asked && up && seen.messages >= 1 && seen.last.vehicleClass == "ANVL_Terrapin_Medic" &&
                               down,
                           "Game Telemetry's stream: Bedrock's own client reads a server's stream on this machine, and "
                           "sees it go");
        allPassed &= check(stopped < std::chrono::seconds(2),
                           "Game Telemetry's stream: its thread ends at once when Bedrock closes, waiting to try again");
    }
    // ---- the game's passphrase (5.0 PTU 13359551 on): a call without it
    // ends at once, its trailers alone (grpc-status 16, unauthenticated) ----
    {
        int port = 1;
        const Sock server = listenHere(port);
        std::atomic<int> turned{0};
        std::atomic<bool> served{false};
        std::thread game([&] {
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (server != NO_SOCK && !served && std::chrono::steady_clock::now() < until) {
                const Sock c = acceptWithin(server, 100);
                if (c == NO_SOCK) continue;
                const bool right = callOf(c).find("Bearer new-pass-word") != std::string::npos;
                const std::string answer =
                    right ? T::frameOf(4, 0, 0) + T::frameOf(1, 4, 1, std::string("\x88", 1)) +
                                T::frameOf(0, 0, 1, grpcMessage(ship))
                          : T::frameOf(4, 0, 0) + T::frameOf(1, 5, 1, std::string("\x88\x40\x0bgrpc-status\x02" "16", 17));
                send(c, answer.data(), (int)answer.size(), 0);
                if (right) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                    served = true;
                } else {
                    turned++;
                }
                closeGently(c);
            }
        });
        T::Feed feed(port, 50);
        feed.setPassphrase("old-pass-word");
        feed.start();
        bool down = false, up = false;
        std::string downWith = "-";
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!up && std::chrono::steady_clock::now() < until) {
            const T::Feed::State s = feed.look();
            if (s.turnedDown && !down) {
                down = true;
                downWith = s.turnedDownWith;
                feed.setPassphrase("new-pass-word");
            }
            up = down && s.connected && !s.turnedDown && s.turnedDownWith.empty() && s.last.uec == 1234567;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        feed.stop();
        game.join();
        if (server != NO_SOCK) shut(server);
        allPassed &= check(server != NO_SOCK && down && downWith == "old-pass-word" && turned >= 1 && up,
                           "Game Telemetry's stream: the game's passphrase sent with the call - turned down with an old "
                           "one, which the stream says, and read once the new one is set");
    }
    // ...and a call that finds no game - it closed - says nothing of the
    // one turned down before it
    {
        int port = 1;
        Sock server = listenHere(port);
        std::atomic<bool> answered{false};
        std::thread game([&] {
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (server != NO_SOCK && std::chrono::steady_clock::now() < until) {
                const Sock c = acceptWithin(server, 100);
                if (c == NO_SOCK) continue;
                callOf(c);
                const std::string answer =
                    T::frameOf(4, 0, 0) + T::frameOf(1, 5, 1, std::string("\x88\x40\x0bgrpc-status\x02" "16", 17));
                send(c, answer.data(), (int)answer.size(), 0);
                closeGently(c);
                answered = true;
                return;
            }
        });
        T::Feed feed(port, 50);
        feed.setPassphrase("old-pass-word");
        feed.start();
        bool down = false, forgotten = false;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        while (!forgotten && std::chrono::steady_clock::now() < until) {
            const T::Feed::State s = feed.look();
            if (!down && s.turnedDown && s.turnedDownWith == "old-pass-word") {
                down = true;
                game.join();
                shut(server);   // the game closed
                server = NO_SOCK;
            }
            forgotten = down && !s.turnedDown && s.turnedDownWith.empty();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        feed.stop();
        if (game.joinable()) game.join();
        if (server != NO_SOCK) shut(server);
        allPassed &= check(answered && down && forgotten,
                           "Game Telemetry's stream: a call turned down is no longer said once a call finds no game - "
                           "it closed");
    }
    {
        // Whether the game's server came up, off its log (5.0 PTU, 21 Nov
        // 2026): not started, the port it could not open off the line after
        // (else 2942); a new log - the game started again - or the server
        // running, nothing refused
        T::Startup up;
        const bool none = up.refusedPort() == 0;
        up.line("<2026-11-21T07:44:23.444Z> Log started on Sat Nov 21 07:44:23 2026");
        up.line("<2026-11-21T07:44:39.806Z> [Notice] <Service Startup> Services started with: [Team_OnlineTech][gRPC]");
        up.line("<2026-11-21T07:44:39.806Z>    Endpoint '127.0.0.1:2942' Secured: False");
        const bool notYet = up.refusedPort() == 0;
        up.line("<2026-11-21T07:44:39.807Z> [Error] <Service Startup Failed> gRPC service server failed to start. The "
                "listening port might already be used by another process. Startup arguments: [Team_OnlineTech][gRPC]");
        up.line("<2026-11-21T07:44:39.807Z>    Endpoint '127.0.0.1:2950' Secured: False");
        up.line("<2026-11-21T07:44:39.807Z>    Service 'sc.game.telemetry.v1.GameTelemetryService'");
        const bool refused = up.refusedPort() == 2950;
        up.line("<2026-11-21T08:43:16.061Z> Log started on Sat Nov 21 08:43:16 2026");
        const bool anew = up.refusedPort() == 0;
        up.line("<2026-11-21T08:43:29.375Z> [Error] <Service Startup Failed> gRPC service server failed to start.");
        up.line("<2026-11-21T08:43:29.376Z> [Notice] <GI Startup> GI not enabled [Team_Graphics][Graphics]");
        const bool assumed = up.refusedPort() == T::PORT;
        up.line("<2026-11-21T08:43:29.375Z> [Notice] <GameTelemetry> Local services server is running on "
                "127.0.0.1:2942 [Team_GameServices][Services]");
        allPassed &= check(none && notYet && refused && anew && assumed && up.refusedPort() == 0,
                           "Game Telemetry's server, off the game's log: not started - the port it could not open, "
                           "off the line after, else 2942 -; the game started again, or the server running, nothing");
    }
}

namespace {

// A change in a made-up session: minutes after its start, the aUEC, what it
// was (none: "")
struct Made {
    int minute;
    long long delta;
    const char* what;
};

// A wallet session from `from` to `to` that starts at `first` aUEC, with its
// changes, each balance the one before plus the change
SCMiner::Wallet::Session sessionOf(long long from, long long to, long long first, const std::vector<Made>& made) {
    SCMiner::Wallet::Session s;
    s.from = from;
    s.to = to;
    s.first = first;
    long long balance = first;
    for (const Made& m : made) {
        SCMiner::Wallet::Change c;
        c.at = from + m.minute * 60LL;
        c.delta = m.delta;
        balance += m.delta;
        c.balance = balance;
        c.what = m.what ? m.what : "";
        s.changes.push_back(c);
    }
    return s;
}

}  // namespace

void checkWallet(bool& allPassed) {
    using SCMiner::Wallet;
    namespace fs = std::filesystem;
    const TempFolder temp("wallet");
    const fs::path& root = temp.path();
    const fs::path file = root / "wallet.txt";
    const long long GAME = 1763650000, T0 = 1763650100;
    {
        Wallet w(file);
        w.load();
        bool ok = w.sessions().empty();
        ok &= w.seen(2480000, T0, GAME);           // the game's first balance
        ok &= !w.seen(2480000, T0 + 10, GAME);     // the same again
        ok &= w.seen(2464350, T0 + 60, GAME);
        ok &= w.seen(2540000, T0 + 120, GAME);
        const auto& s = w.sessions();
        allPassed &= check(ok && s.size() == 1 && s[0].first == 2480000 && s[0].changes.size() == 2 &&
                               s[0].changes[0].delta == -15650 && s[0].changes[1].delta == 75650 &&
                               s[0].last() == 2540000 && s[0].total() == 60000 && s[0].from == T0 && s[0].to == T0 + 120,
                           "Wallet: a game's first balance starts its session, any other is a change, the session's "
                           "total the changes' sum");
    }
    {
        // Bedrock started again while the game runs
        Wallet w(file);
        w.load();
        bool ok = w.sessions().size() == 1 && w.sessions()[0].changes.size() == 2 && w.sessions()[0].to == T0 + 120;
        ok &= !w.seen(2540000, T0 + 400, GAME);
        ok &= w.seen(2530000, T0 + 500, GAME);
        allPassed &= check(ok && w.sessions().size() == 1 && w.sessions()[0].changes.size() == 3 &&
                               w.sessions()[0].changes[2].delta == -10000,
                           "Wallet: read back as written; Bedrock started again while the game runs goes on with the "
                           "session");
        // the game started again
        ok = w.seen(2530000, T0 + 4000, GAME + 3900);
        allPassed &= check(ok && w.sessions().size() == 2 && w.sessions()[1].first == 2530000 &&
                               w.sessions()[1].changes.empty() && w.sessions()[1].total() == 0,
                           "Wallet: the game started again is a new session, even at the balance it was left at");
        w.still(T0 + 4030);
        w.still(T0 + 4070);
        w.still(T0 + 4090);
        w.flush();
    }
    {
        Wallet w(file);
        w.load();
        std::ifstream in(file, std::ios::binary);
        int lines = 0;
        for (std::string line; std::getline(in, line);) lines++;
        // S C C, E C, S E E: the end written once a minute at most, and when Bedrock closes
        allPassed &= check(w.sessions().size() == 2 && w.sessions()[0].to == T0 + 500 && w.sessions()[1].to == T0 + 4090 &&
                               lines == 8,
                           "Wallet: how long a session went on kept - written once a minute at most, and its last "
                           "moment when Bedrock closes");
    }
    {
        Wallet w;   // in memory alone
        const bool ok = w.seen(1000, 100, 0) && w.seen(1500, 700, 0) && w.seen(1500, 700 + Wallet::SAME_SESSION_GAP, 0);
        allPassed &= check(ok && w.sessions().size() == 2 && w.sessions()[0].changes.size() == 1 &&
                               w.sessions()[1].first == 1500,
                           "Wallet: where the game's start cannot be told, a balance within a quarter of an hour of the "
                           "last is the same session, after longer a new one");
    }
    {
        // The sessions by day: one past midnight stays the day it began on,
        // and so does one begun within the hour after it (the game started
        // again); one begun the next evening, and one after midnight long
        // after the day's last ended, days of their own. A day's total is
        // what its sessions came to - not a balance moved while the game was
        // closed -, its time in the game theirs together.
        const auto local = [](int day, int hour, int minute) { return localSeconds(2026, 11, day, hour, minute); };
        const auto session = [](long long from, long long to, long long first, long long delta) {
            return sessionOf(from, to, first, {{1, delta, nullptr}});
        };
        const std::vector<Wallet::Session> sessions = {
            session(local(18, 14, 0), local(18, 15, 0), 1000, 200),
            session(local(18, 20, 0), local(19, 0, 30), 1200, 500),
            session(local(19, 1, 10), local(19, 2, 0), 1750, -100),   // 50 more while the game was closed
            session(local(19, 19, 0), local(19, 20, 0), 1650, 300),
            session(local(20, 0, 15), local(20, 0, 45), 1950, -20),
        };
        const std::vector<SCMiner::WalletDay> days = SCMiner::walletDays(sessions);
        const bool ok = days.size() == 3 && days[0].sessions.size() == 3 && days[0].changes.size() == 3 &&
                        days[0].from() == local(18, 14, 0) && days[0].to() == local(19, 2, 0) &&
                        days[0].first() == 1000 && days[0].last() == 1650 && days[0].total() == 600 &&
                        days[0].played(days[0].to()) == (60 + 270 + 50) * 60LL &&
                        days[0].played(local(19, 2, 30)) == (60 + 270 + 80) * 60LL && days[1].sessions.size() == 1 &&
                        days[1].total() == 300 && days[2].sessions.size() == 1 && days[2].from() == local(20, 0, 15) &&
                        SCMiner::walletDays({}).empty();
        allPassed &= check(ok, "Wallet by day: a session past midnight the day it began on, one begun within the hour "
                               "after it too; the next evening its own day, and one after midnight long after the "
                               "day's last ended; a day's total what its sessions came to, its time theirs");
    }
    {
        const fs::path odd = root / "odd.txt";
        writeFile(odd, "C 5 10\r\nS 0 100 5000\r\nC x\r\nC 160 5200\r\nE 200\r\n");
        Wallet w(odd);
        w.load();
        allPassed &= check(w.sessions().size() == 1 && w.sessions()[0].changes.size() == 1 &&
                               w.sessions()[0].changes[0].delta == 200 && w.sessions()[0].to == 200,
                           "Wallet: a change before any session, or a line broken off, is passed over");
    }
    {
        using SCMiner::shortAuec;
        allPassed &= check(shortAuec(45320) == L"45,320" && shortAuec(99999) == L"99,999" && shortAuec(100000) == L"100 k" &&
                               shortAuec(944999) == L"944 k" && shortAuec(1568400) == L"1.56 Mil" &&
                               shortAuec(1050000) == L"1.05 Mil" && shortAuec(2000000) == L"2.00 Mil" &&
                               shortAuec(9999999) == L"9.99 Mil" && shortAuec(12441750) == L"12.4 Mil" &&
                               shortAuec(153400000) == L"153 Mil" && shortAuec(1534000000) == L"1,534 Mil",
                           "Wallet: the balance under the rail's icon - in full below a hundred thousand, then in k, from "
                           "a million in Mil with three figures, cut and never rounded up");
    }
    {
        SCMiner::Settle settle(3000);
        long long got = 0;
        std::vector<long long> given;
        // a balance; a moment of another; back - and later one that holds
        const long long seen[][2] = {{0, 100},    {1000, 100}, {3000, 100}, {3100, 250},
                                     {3200, 100}, {6300, 100}, {7000, 250}, {10100, 250}};
        for (const auto& s : seen) {
            if (settle.hold(s[1], s[0], got)) given.push_back(got);
        }
        allPassed &= check(given == std::vector<long long>{100, 250},
                           "Wallet: a balance taken once it has held three seconds - one that flickers through another "
                           "for a moment is no change");
    }
}

void checkWalletLog(bool& allPassed) {
    using namespace SCMiner;
    namespace fs = std::filesystem;
    // ---- the log's lines, as the game writes them (the ids made up) ----
    const std::string buy =
        "<2026-11-20T12:11:45.619Z> [Notice] <CEntityComponentShopUIProvider::SendShopBuyRequest> Sending "
        "SShopBuyRequest - playerId[100000000001] shopId[100000000002] shopName[SCShop_Levski_CargoOffice_ITEM] "
        "kioskId[100000000003] client_price[28400.000000] itemClassGUID[00000000-0000-0000-0000-000000000001] "
        "itemName[behr_rifle_ballistic_02_mag_civilian] quantity[200]  [Team_CoreGameplayFeatures][Shops][UI]";
    const std::string module =
        "<2026-11-20T12:12:01.000Z> [Notice] <CEntityComponentShoppingProvider::SendStandardItemBuyRequest> Sending "
        "SShopBuyRequest - playerId[100000000001] shopId[100000000002] shopName[SCShop_Levski_Refinery_Store] "
        "kioskId[100000000003] client_price[3150.000000] itemClassGUID[00000000-0000-0000-0000-000000000002] "
        "itemName[Mining_Modules_Passive_FLTR_MK3] quantity[1] currencyType[UEC] [Team_CoreGameplayFeatures][Shops][UI]";
    const std::string sale =
        "<2026-11-20T12:13:00.000Z> [Notice] <CEntityComponentShopUIProvider::SendShopSellRequest> Sending "
        "SShopSellRequest - playerId[100000000001] shopId[100000000002] shopName[SCShop_Contraband] kioskId[100000000003] "
        "client_price[473.000000] itemClassGUID[00000000-0000-0000-0000-000000000003] itemName[some_item_01] quantity[1]  "
        "[Team_CoreGameplayFeatures][Shops][UI]";
    const std::string refinery =
        "<2026-11-20T12:14:00.000Z> [Notice] <CEntityComponentMiningShopUIProvider::OnRefineryRequest> Sending "
        "SShopRefineryRequest - playerId[100000000001] shopId[100000000002] shopName[SCShop_RefineryAdmin] "
        "kioskId[100000000003] request[] currencyType[UEC] [Team_CoreGameplayFeatures][Shops][UI]";
    const std::string claim = "<2026-11-20T12:15:00.000Z> [Notice] <RmTokenResponseClaim> Received claim response "
                              "[00000000-0000-0000-0000-000000000004] from server, result: Success "
                              "[Team_GameServices][Insurance][Entitlement][ASOP]";
    const std::string claimFailed = "<2026-11-20T12:15:30.000Z> [Notice] <RmTokenResponseClaim> Received claim response "
                                    "[00000000-0000-0000-0000-000000000005] from server, result: Failed [Team_GameServices]";
    const std::string ended = "<2026-11-20T14:01:08.170Z> [Notice] <MissionEnded> Received MissionEnded push message for: "
                              "mission_id 00000000-0000-0000-0000-000000000006 - mission_state MISSION_STATE_COMPLETED "
                              "[Team_GameServices][Missions]";
    const std::string title = "<2026-11-20T14:01:08.180Z> [Notice] <SHUDEvent_OnNotification> Added notification \"Crash "
                              "the Party: \" [77] to queue. New queue size: 1, MissionId: "
                              "[00000000-0000-0000-0000-000000000006], ObjectiveId: [] "
                              "[Team_CoreGameplayFeatures][Missions][Comms]";
    const std::string failed = "<2026-11-20T14:20:00.000Z> [Notice] <MissionEnded> Received MissionEnded push message for: "
                               "mission_id 00000000-0000-0000-0000-000000000007 - mission_state MISSION_STATE_FAILED "
                               "[Team_GameServices][Missions]";
    const TempFolder temp("walletlog");
    const fs::path& root = temp.made();
    writeFile(root / "game_text_LIVE.ini",
              "item_Namebehr_rifle_ballistic_02_mag=P8-ARM Rifle Magazine (30 cap)\r\n"
              "item_Name_behr_rifle_ballistic_02_mag_civilian=P8-ARM Rifle Magazine (30 cap) Civilian\r\n");
    WalletLog log;
    log.setTexts(root / "game_text_LIVE.ini");
    for (const std::string* l : {&buy, &module, &sale, &refinery, &claim, &claimFailed, &ended, &title, &failed}) log.line(*l);
    const auto& ev = log.events();
    const long long base = TradeBook::millisOf("2026-11-20T12:11:45.619");
    const bool lines = ev.size() == 7 && ev[0].ms == base && ev[0].amount == -28400 &&
                       ev[0].what == "Bought 200 \xC3\x97 P8-ARM Rifle Magazine (30 cap) Civilian \xC2\xB7 142 each" &&
                       ev[2].amount == -3150 && ev[2].what == "Bought FLTR-XL Module" && ev[3].amount == 473 &&
                       ev[3].what == "Sold some_item_01" && ev[4].amount == 0 && ev[4].sign == -1 &&
                       ev[4].what == "Refinery order" && ev[5].sign == -1 && ev[5].what == "Insurance claim" &&
                       ev[6].sign == 1 && ev[6].what == "Contract: Crash the Party";
    allPassed &= check(lines, "Wallet: what moved the aUEC, off the game's log - a purchase and a sale at a shop with "
                              "what and how much (the game's name for it), a refinery order, a claim, a contract with "
                              "its title; a failed claim or contract nothing");

    // ---- a contract's title as the game shows it with Bedrock's marks or a
    // language pack's behind it: the wallet has the title alone ----
    {
        const auto labelOfTitle = [&](const std::string& shown) {
            WalletLog one;
            one.line(ended);
            one.line("<2026-11-20T14:01:08.180Z> [Notice] <SHUDEvent_OnNotification> Added notification \"" + shown +
                     ": \" [77] to queue. New queue size: 1, MissionId: [00000000-0000-0000-0000-000000000006], "
                     "ObjectiveId: [] [Team_CoreGameplayFeatures][Missions][Comms]");
            return one.events().size() == 1 ? one.events()[0].what : std::string();
        };
        const std::string bare = "Contract: Remove Hostile Forces";
        const bool ours = labelOfTitle("Remove Hostile Forces \xC2\xB7 Easy \xC2\xB7 50 STD <EM4>[BP]</EM4>") == bare;
        const bool packs = labelOfTitle("Remove Hostile Forces <EM4>[175/400 Rep] [BP]</EM4>") == bare;
        allPassed &= check(ours && packs && labelOfTitle("Remove Hostile Forces") == bare,
                           "Wallet: a contract is named by its title alone, without the marks Bedrock or a language pack "
                           "writes after it in the game");
    }

    // ---- a purchase of several: how many, what one cost - the price taken as
    // all of it, and as one piece's should the balance say so ----
    {
        WalletLog many;
        many.line("<2026-11-20T12:20:00.000Z> [Notice] <CEntityComponentShopUIProvider::SendShopBuyRequest> Sending "
                  "SShopBuyRequest - playerId[100000000001] shopId[100000000002] shopName[SCShop_Cargo_Office] "
                  "kioskId[100000000003] client_price[600.000000] itemClassGUID[00000000-0000-0000-0000-000000000008] "
                  "itemName[some_ammo_01] quantity[1000]  [Team_CoreGameplayFeatures][Shops][UI]");
        const std::vector<MoneyEvent> bought(many.events().begin(), many.events().end());
        const long long at = TradeBook::millisOf("2026-11-20T12:20:01.000") / 1000;
        const std::string all = "Bought 1,000 \xC3\x97 some_ammo_01 \xC2\xB7 0.6 each";
        const std::string each = "Bought 1,000 \xC3\x97 some_ammo_01 \xC2\xB7 600 each";
        allPassed &= check(bought.size() == 2 && bought[0].amount == -600 && bought[0].what == all &&
                               bought[1].amount == -600000 && bought[1].what == each &&
                               whatMade(at, -600, bought) == all && whatMade(at, -600000, bought) == each &&
                               whatMade(at, -6000, bought).empty(),
                           "Wallet: a purchase of several - how many (1,000 \xC3\x97) and what one cost, the log's price "
                           "taken as all of it, or as one piece's where the balance moved by that times the count");
    }

    // ---- the game's name for a purchase read before Bedrock knew where the
    // game's texts are, for texts written after they were first wanted, and
    // for a label that was written with the class ----
    {
        const std::string battery =
            "<2026-11-20T12:30:00.000Z> [Notice] <CEntityComponentShopUIProvider::SendShopBuyRequest> Sending "
            "SShopBuyRequest - playerId[100000000001] shopId[100000000002] shopName[SCShop_Levski_CargoOffice_ITEM] "
            "kioskId[100000000003] client_price[30000.000000] itemClassGUID[00000000-0000-0000-0000-000000000009] "
            "itemName[lbco_rifle_energy_01_mag] quantity[1000]  [Team_CoreGameplayFeatures][Shops][UI]";
        const std::string texts = "item_Namelbco_rifle_energy_01_mag=Skarnov Rifle Battery (30 cap)\r\n";
        const std::string named = "Bought 1,000 \xC3\x97 Skarnov Rifle Battery (30 cap) \xC2\xB7 30 each";
        const std::string unnamed = "Bought 1,000 \xC3\x97 lbco_rifle_energy_01_mag \xC2\xB7 30 each";
        writeFile(root / "game_text_EARLY.ini", texts);
        WalletLog early;
        early.line(battery);
        const bool classFirst = early.events().size() == 2 && early.events()[0].what == unnamed;
        early.setTexts(root / "game_text_EARLY.ini");
        const std::vector<MoneyEvent> labelled = early.named();
        allPassed &= check(classFirst && labelled.size() == 2 && labelled[0].what == named &&
                               labelled[1].what == "Bought 1,000 \xC3\x97 Skarnov Rifle Battery (30 cap) \xC2\xB7 30,000 each",
                           "Wallet: a purchase read before Bedrock knew where the game's texts are gets the game's name "
                           "when its change is labelled, not its class");

        WalletLog notYet;
        notYet.setTexts(root / "game_text_LATER.ini");
        const bool classBefore = notYet.itemName("lbco_rifle_energy_01_mag") == "lbco_rifle_energy_01_mag";
        writeFile(root / "game_text_LATER.ini", texts);
        allPassed &= check(classBefore && notYet.itemName("lbco_rifle_energy_01_mag") == "Skarnov Rifle Battery (30 cap)",
                           "Wallet: the game's texts not there yet when a name is first wanted are read once they are");

        writeFile(root / "wallet_renamed.txt",
                  "S 0 1795000000 500000\n"
                  "C 1795000100 470000\nL 1795000100 " + unnamed + "\n"
                  "C 1795000200 440000\nL 1795000200 Bought 1,000 \xC3\x97 some_ammo_01 \xC2\xB7 30 each\n"
                  "C 1795000300 410000\nL 1795000300 " + named + "\n"
                  "C 1795000400 520000\nL 1795000400 Sold 120 SCU Laranite \xC2\xB7 Shubin Mining SAL-5\n"
                  "C 1795000500 545000\nL 1795000500 Contract: Remove Hostile Forces \xC2\xB7 Easy \xC2\xB7 50 STD "
                  "<EM4>[BP]</EM4>\n");
        Wallet stored(root / "wallet_renamed.txt");
        stored.load();
        const int renamedCount = renameLabels(stored, early);
        const int renamedAgain = renameLabels(stored, early);
        Wallet again(root / "wallet_renamed.txt");
        again.load();
        const std::vector<Wallet::Change> changes =
            again.sessions().size() == 1 ? again.sessions()[0].changes : std::vector<Wallet::Change>();
        allPassed &= check(renamedCount == 2 && renamedAgain == 0 && changes.size() == 5 && changes[0].what == named &&
                               changes[1].what == "Bought 1,000 \xC3\x97 some_ammo_01 \xC2\xB7 30 each" &&
                               changes[2].what == named &&
                               changes[3].what == "Sold 120 SCU Laranite \xC2\xB7 Shubin Mining SAL-5" &&
                               changes[4].what == "Contract: Remove Hostile Forces",
                           "Wallet: a label written with an item's class gets the game's name, one with a contract's marks "
                           "the title alone, in the file too and once - a class the texts do not know, a name and a "
                           "commodity's deal stay as they are");
    }

    // ---- which ship a claim was for: its entitlement, the ship delivered
    // for it, and that ship's class once the log names it ----
    {
        const std::string e1 = "00000000-0000-0000-0000-0000000000a1", e2 = "00000000-0000-0000-0000-0000000000a2",
                          e3 = "00000000-0000-0000-0000-0000000000a3";
        const auto stamp = [](const char* t) { return std::string("<2026-11-20T") + t + "Z> [Notice] "; };
        const std::string claimed = stamp("12:39:17.490") +
            "<Claim request sent> Sending claim request [00000000-0000-0000-0000-000000000011] to server for "
            "entitlement [urn:sc:platform:entitlement:uuid:" + e1 + "]. Expedited: 0 [Team_GameServices][ASOP]";
        const std::string answered = stamp("12:39:18.733") +
            "<RmTokenResponseClaim> Received claim response [00000000-0000-0000-0000-000000000011] from server, "
            "result: Success [Team_GameServices][Insurance][Entitlement][ASOP]";
        const auto spawn = [&](const char* t, const char* id) {
            return stamp(t) + "<CEntityComponentShipListProvider::SetVehicleSpawningInformations> "
                              "SetVehicleSpawningInformations - VehicleEntityId: [" + id + "], LandingArea: Hangar";
        };
        const std::string door = stamp("12:39:30.000") +
            "<CAttachableComponent::GetPortFromId> Attachment [100000000999 (Door_Ship_Exterior_ORIG_890Jump_Hangar_"
            "100000000999 - Class(Door_Ship_Exterior_ORIG_890Jump_Hangar)] failed";
        const std::string hornet = stamp("12:41:00.000") +
            "<Vehicle Control Flow> CVehicleMovementBase::ClearDriver: Local client node [100000000001] releasing "
            "control token for 'ANVL_Hornet_F7CM_Mk2_100000000123' [100000000123] [Team_CGP4][Vehicle]";
        const std::string delivered = stamp("12:50:00.000") +
            "<Deliver request sent> Sending deliver request [00000000-0000-0000-0000-000000000012] to server for "
            "entitlement [urn:sc:platform:entitlement:uuid:" + e2 + "]. [Team_GameServices][ASOP]";
        const std::string prospector = stamp("12:55:00.000") +
            "SPAWN BLOOPER: INVALID SPAWN LOCATION FOR MISC_Prospector_1000000001240, reason: x; and "
            "MISC_Prospector_100000000124 placed";
        {
            std::ofstream ini(root / "game_text_LIVE.ini", std::ios::binary | std::ios::app);
            ini << "vehicle_NameANVL_Hornet_F7CM_Mk2=Anvil F7C-M Super Hornet Mk II\r\n"
                   "vehicle_Namersi_constellation_mk5_andromeda,P=RSI Constellation Mk V Centaurus\r\n";
        }
        WalletLog ships;
        ships.setTexts(root / "game_text_LIVE.ini");
        const int before = ships.shipsLearned();
        for (const std::string& l : {claimed, answered, spawn("12:39:20.275", "100000000123"), door, hornet, delivered,
                                     spawn("12:50:03.000", "100000000124"), prospector,
                                     spawn("13:30:00.000", "100000000125")}) {
            ships.line(l);
        }
        const std::vector<MoneyEvent> named = ships.named();
        bool ok = ships.shipsLearned() == before + 2 && ships.ships().classOf(e1) == "ANVL_Hornet_F7CM_Mk2" &&
                  ships.ships().classOf(e2) == "MISC_Prospector" && ships.ships().ships().size() == 2 &&
                  named.size() == 1 && named[0].what == "Insurance claim \xC2\xB7 Anvil F7C-M Super Hornet Mk II";
        // a claim with nothing delivered: the ship known from before
        WalletLog later;
        later.ships().learn(e3, "RSI_Constellation_Mk5_Centaurus");
        later.line(stamp("14:00:00.000") + "<Claim request sent> Sending claim request [x] to server for entitlement "
                   "[urn:sc:platform:entitlement:uuid:" + e3 + "]. Expedited: 0");
        later.line(stamp("14:00:01.000") + "<RmTokenResponseClaim> Received claim response [x] from server, result: Success");
        const std::vector<MoneyEvent> laterNamed = later.named();
        ok &= laterNamed.size() == 1 && laterNamed[0].what == "Insurance claim \xC2\xB7 RSI Constellation Mk V Centaurus" &&
              shipName("ARGO_MPUV_1T", {}) == "Argo MPUV Tractor" && shipName("ABCD_Some_Ship", {}) == "Some Ship";
        // the older logs read for it
        writeFile(root / "old1.log",
                  delivered + "\r\n" + spawn("12:50:03.000", "100000000124") + "\r\n" + prospector + "\r\n");
        writeFile(root / "old2.log", claimed + "\r\n" + answered + "\r\n" + spawn("12:39:20.275", "100000000123") +
                                         "\r\n" + hornet + "\r\n");
        const auto found = shipsIn({root / "old1.log", root / "old2.log"});
        ok &= found.size() == 2 && found[0] == std::make_pair(e2, std::string("MISC_Prospector")) &&
              found[1] == std::make_pair(e1, std::string("ANVL_Hornet_F7CM_Mk2"));
        allPassed &= check(ok, "Wallet: which ship a claim was for - the ship delivered for its entitlement, named once "
                               "the log names it by its id, or known from before (and from the older logs); a ship "
                               "spawned with none asked for, or another's id, nothing");
    }

    // ---- what made a change: the amount, several together, or the time ----
    const long long T = 1795000000;   // seconds
    std::vector<MoneyEvent> events;
    const auto event = [&](long long ms, long long amount, int sign, const char* what, const char* where) {
        MoneyEvent e;
        e.ms = ms;
        e.amount = amount;
        e.sign = sign;
        e.what = what;
        e.where = where;
        events.push_back(e);
    };
    event(T * 1000 - 2000, 312880, 0, "Sold 35 SCU Quantainium", "ARC-L1 Wide Forest Station");
    event(T * 1000 - 1500, -4230, 0, "Bought MaxLift Tractor Beam", "");
    event((T + 600) * 1000 - 3000, 100000, 0, "Sold 4 SCU Gold", "Levski");
    event((T + 600) * 1000 - 2500, 50000, 0, "Sold 2 SCU Gold", "Levski");
    event((T + 1200) * 1000 + 600, 0, -1, "Insurance claim", "");
    event((T + 1800) * 1000 - 1000, 0, 1, "Contract: Crash the Party", "");
    const bool made =
        whatMade(T, 312880, events) == "Sold 35 SCU Quantainium \xC2\xB7 ARC-L1 Wide Forest Station" &&
        whatMade(T, -4230, events) == "Bought MaxLift Tractor Beam" &&
        whatMade(T + 600, 150000, events) == "Sold 4 SCU Gold, Sold 2 SCU Gold \xC2\xB7 Levski" &&
        whatMade(T + 1200, -15592, events) == "Insurance claim" && whatMade(T + 1200, 15592, events).empty() &&
        whatMade(T + 1800, 126750, events) == "Contract: Crash the Party" && whatMade(T + 60, 312880, events).empty() &&
        whatMade(T, 312881, events).empty();
    allPassed &= check(made, "Wallet: a change's cause - the deal of its amount, two sold one after the other, a claim "
                             "or a contract by the time and the way the money went; nothing a minute off, or a figure "
                             "that fits none");

    // ---- a deal the terminal loads into the ship or out of it: its fee is in no line ----
    {
        const char *SIZE_2 = "12b3419e-8300-4a4e-9dc9-4c2d4469fc11", *SIZE_3 = "393c2115-5ba5-4748-9664-3f5a7998a816",
                   *DECOY = "b2f14f8c-3780-4706-8bc3-7792fc0b00de", *HYDROGEN = "de9f4d03-6b60-429d-9b26-9f2308bae973";
        const auto loaded = [](const char* stamp, const char* resource, double scu, double total, bool sold = false) {
            Trade t;
            t.stamp = stamp;
            t.sold = sold;
            t.resource = resource;
            t.scu = scu;
            t.total = total;
            t.place = "Levski";
            t.loaded = true;
            return t;
        };
        // five purchases at Levski and what the account did at each, by the game's figures of 23 December 2026
        struct Bought {
            Trade deal;
            long long change;
            std::string what;
        };
        const Bought FIVE[] = {
            {loaded("2026-12-23T12:00:47.000", SIZE_2, 32, 228018), -229234, "Bought 32 SCU Ship Ammunition - Size 2"},
            {loaded("2026-12-23T12:01:06.257", SIZE_2, 32, 228018), -229234, "Bought 32 SCU Ship Ammunition - Size 2"},
            {loaded("2026-12-23T12:01:14.682", SIZE_3, 64, 472519), -474743, "Bought 64 SCU Ship Ammunition - Size 3"},
            {loaded("2026-12-23T12:01:26.808", DECOY, 64, 274720), -276944, "Bought 64 SCU Ship Decoy Countermeasures"},
            {loaded("2026-12-23T12:01:47.786", HYDROGEN, 128, 100097), -104337, "Bought 128 SCU Hydrogen Fuel"}};
        std::vector<MoneyEvent> bought;
        for (const Bought& b : FIVE) bought.push_back(eventOf(b.deal));
        bool named = walletKindOf(FIVE[0].what) == WalletKind::COMMODITIES;
        for (const Bought& b : FIVE) {
            named &= whatMade(TradeBook::millisOf(b.deal.stamp) / 1000 + 1, b.change, bought) == b.what + " \xC2\xB7 Levski";
        }
        allPassed &= check(named, "Wallet: a purchase the terminal loads into the ship is a change's cause with the loading fee "
                                  "on its price - ship ammunition, countermeasures and hydrogen fuel, each by its name");

        const long long at = TradeBook::millisOf(FIVE[0].deal.stamp) / 1000;
        const std::string FIRST = FIVE[0].what + " \xC2\xB7 Levski";
        Trade carried = FIVE[0].deal;
        carried.loaded = false;
        const std::vector<Trade> sales = {loaded("2026-12-23T12:00:47.000", HYDROGEN, 608, 277856, true)};
        const std::string SOLD = "Sold 608 SCU Hydrogen Fuel \xC2\xB7 Levski";
        allPassed &= check(whatMade(at, -229234, {eventOf(carried)}).empty() && whatMade(at, -228018, {bought[0]}) == FIRST &&
                               whatMade(at, -228018 + 1, {bought[0]}).empty() && whatMade(at, -228018 - 3000, {bought[0]}).empty() &&
                               whatMade(at + 28, -229234 - 474743, {bought[0], bought[2]}) ==
                                   "Bought 32 SCU Ship Ammunition - Size 2, Bought 64 SCU Ship Ammunition - Size 3 \xC2\xB7 Levski" &&
                               whatMade(at, 277856 - 18298, {eventOf(sales[0])}) == SOLD &&
                               saleBehind(at, 277856 - 18298, SOLD, sales) == &sales[0] &&
                               whatMade(at, 277856 + 1, {eventOf(sales[0])}).empty(),
                           "Wallet: the loading fee only where the terminal loads, never more than twice the game's price "
                           "for it and never the other way; for two purchases together, and off a sale's money");
    }

    // ---- kept with the change ----
    {
        const fs::path file = root / "wallet.txt";
        Wallet w(file);
        bool ok = w.seen(500000, T - 100, 1) && w.seen(484408, T, 1) && w.label(T, "Insurance claim") &&
                  !w.label(T, "Insurance claim") && !w.label(T + 1, "Refinery order");
        Wallet back(file);
        back.load();
        ok &= back.sessions().size() == 1 && back.sessions()[0].changes.size() == 1 &&
              back.sessions()[0].changes[0].what == "Insurance claim";
        SCMiner::Settle settle(3000);
        long long got = 0;
        ok &= !settle.hold(7, 1000, got) && !settle.hold(9, 1200, got) && settle.hold(9, 4300, got) && got == 9 &&
              settle.since() == 1200;
        allPassed &= check(ok, "Wallet: what made a change kept with it in wallet.txt, once; a change dated when its "
                               "figure was first seen, not three seconds on");
    }

    // ---- what the open refinery orders will fetch ----
    {
        const long long now = 1795000000;
        const std::string terminals =
            "{\"status\":\"ok\",\"data\":["
            "{\"id\":90,\"star_system_name\":\"Stanton\",\"planet_name\":\"Crusader\",\"moon_name\":null,\"orbit_name\":"
            "\"Crusader\",\"space_station_name\":null},"
            "{\"id\":507,\"star_system_name\":\"Pyro\",\"planet_name\":\"Pyro V\",\"moon_name\":\"Ignis\",\"orbit_name\":"
            "\"Pyro V\",\"space_station_name\":null}]}";
        std::string rows;
        const auto price = [&](int id, const char* name, const char* commodity, double sell) {
            if (!rows.empty()) rows += ",";
            rows += "{\"id_terminal\":" + std::to_string(id) + ",\"terminal_name\":\"" + name +
                    "\",\"commodity_name\":\"" + commodity + "\",\"price_sell\":" + std::to_string(sell) +
                    ",\"status_sell\":1,\"date_modified\":" + std::to_string(now - 86400) + "}";
        };
        price(90, "TDD Orison", "Quantainium", 170000);
        price(90, "TDD Orison", "Gold", 30000);   // the best anywhere, in Stanton
        price(507, "Ashland", "Gold", 28000);
        UexPrices prices;
        std::string why;
        const bool read = prices.read("{\"status\":\"ok\",\"data\":[" + rows + "]}", terminals, now, why);
        std::vector<RefineryOrder> orders(4);
        orders[0].station = "ARC-L1 Wide Forest Station";   // Stanton
        orders[0].parts = {{"Quantainium (Raw)", 612, 312}, {"Inert Materials", 0, 100}};
        orders[1].station = "Checkmate";                    // Pyro
        orders[1].parts = {{"Gold (Ore)", 553, 41}};
        orders[2].station = "Stanton Gateway (Nyx)";        // Nyx: nobody there buys Gold
        orders[2].parts = {{"Gold (Ore)", 500, 100}};
        orders[3].station = "Levski";
        orders[3].parts = {{"Inert Materials", 0, 400}};
        const RefineryWorth worth = refineryWorth(orders, prices);
        allPassed &= check(read && worth.aUec == 530400 + 11480 + 30000 && worth.orders == 3,
                           "Wallet: the open refinery orders' worth - each part's yield at the best price in its "
                           "refinery's system, the best anywhere where none there buys it; inert material nothing");
    }
}

namespace {

// A local time in November 2026 as Unix seconds, whatever the run's time zone
// - the time the game's log names carry
long long novemberAt(int day, int hour, int minute, int second) {
    return localSeconds(2026, 11, day, hour, minute, second);
}

// " Build(13200001) 20 Nov 26 (13 06 37)": a log's name, as the game writes it
std::string buildStamp(long long build, int day, int hour, int minute, int second) {
    char text[64];
    std::snprintf(text, sizeof text, " Build(%lld) %02d Nov 26 (%02d %02d %02d)", build, day, hour, minute, second);
    return text;
}

// A game channel's folder as the wallet's checks want one: its logbackups and
// an empty Data.p4k
void gameChannel(const std::filesystem::path& channel) {
    std::error_code ec;
    std::filesystem::create_directories(channel / "logbackups", ec);
    writeFile(channel / "Data.p4k", "");
}

// UEX's answer for sell prices as it comes: per row the terminal's id and name
// ("Admin - <name>"), the commodity and its price, sold, changed at `modified`
std::string uexSellAnswer(const std::vector<std::tuple<int, std::string, std::string, int>>& rows, long long modified) {
    std::string data;
    for (const auto& [terminal, name, commodity, price] : rows) {
        if (!data.empty()) data += ",";
        data += "{\"id_terminal\":" + std::to_string(terminal) + ",\"terminal_name\":\"Admin - " + name +
                "\",\"commodity_name\":\"" + commodity + "\",\"price_sell\":" + std::to_string(price) +
                ",\"status_sell\":3,\"date_modified\":" + std::to_string(modified) + "}";
    }
    return "{\"status\":\"ok\",\"data\":[" + data + "]}";
}

// An empty log in a channel's logbackups, named as the game names them
void keptLog(const std::filesystem::path& channel, long long build, int day, int hour, int minute, int second) {
    writeFile(channel / "logbackups" / ("Game" + buildStamp(build, day, hour, minute, second) + ".log"), "");
}

}  // namespace

void checkWalletChannels(bool& allPassed) {
    using SCMiner::Wallet;
    using SCMiner::AppPaths::channelFile;
    using SCMiner::AppPaths::fileChannel;
    namespace fs = std::filesystem;
    namespace P = SCMiner::GameLogPlaces;
    const TempFolder temp("wallet_channels");
    std::error_code ec;
    {
        const bool named = channelFile(Wallet::FILE_NAME, "LIVE") == "wallet.txt" &&
                           channelFile(Wallet::FILE_NAME, "HOTFIX") == "wallet.txt" &&
                           channelFile(Wallet::FILE_NAME, "PTU") == "wallet_PTU.txt" &&
                           channelFile(Wallet::FILE_NAME, "EPTU") == "wallet_EPTU.txt" &&
                           channelFile(Wallet::FILE_NAME, "TECH-PREVIEW") == "wallet_TECH-PREVIEW.txt" &&
                           channelFile(Wallet::FILE_NAME, "ptu") == "wallet_PTU.txt" &&
                           channelFile(Wallet::FILE_NAME, "") == "wallet.txt" && fileChannel("LIVE").empty() &&
                           fileChannel("Hotfix").empty() && fileChannel("").empty() && fileChannel("ptu") == "PTU" &&
                           SCMiner::GameFiles::channelOf(temp.path() / "StarCitizen" / "eptu") == "EPTU" &&
                           SCMiner::GameFiles::channelOf({}).empty();
        allPassed &= check(named, "Wallet: a file per channel - wallet.txt for LIVE and HOTFIX (and no channel known), "
                                  "wallet_PTU.txt, wallet_EPTU.txt, wallet_TECH-PREVIEW.txt; the channel's name beside "
                                  "the balance only where the wallet is not LIVE's");
    }

    // A wallet.txt of before: LIVE's and the PTU's sessions in one file
    const fs::path game = temp.path() / "StarCitizen";
    const fs::path live = game / "LIVE", ptu = game / "PTU";
    for (const fs::path& channel : {live, ptu}) gameChannel(channel);
    keptLog(live, 13100001, 18, 20, 15, 2);
    keptLog(ptu, 13200001, 20, 13, 6, 37);
    keptLog(ptu, 13200001, 24, 10, 3, 0);
    keptLog(ptu, 13200002, 25, 9, 0, 0);
    // (the logs written last: their names in their first lines)
    writeFile(ptu / "Game.log", "<2026-11-22T17:00:05.000Z> BackupNameAttachment=\"" +
                                    buildStamp(13200002, 22, 18, 0, 0) + "\"  -- used by backup system\n");
    writeFile(live / "Game.log", "<2026-11-23T18:00:04.000Z> BackupNameAttachment=\"" +
                                     buildStamp(13100002, 23, 19, 0, 0) + "\"  -- used by backup system\n");
    const auto at = [](int day, int h, int m, int s) { return std::to_string(novemberAt(day, h, m, s)); };
    const auto line = [](const std::string& kind, const std::string& a, const std::string& b = "",
                         const std::string& c = "") {
        return kind + " " + a + (b.empty() ? "" : " " + b) + (c.empty() ? "" : " " + c) + "\n";
    };
    // LIVE's evening (its game started two seconds before its log's name)...
    const std::string liveFirst = line("S", at(18, 20, 15, 0), at(18, 20, 20, 0), "100000") +
                                  line("C", at(18, 20, 30, 0), "104250") + line("E", at(18, 21, 0, 0));
    // ...the PTU's (a kind of line not known to this build goes with it; a
    // label for LIVE's change, written meanwhile, stays with that)...
    const std::string ptuFirst = line("S", at(20, 13, 6, 35), at(20, 13, 10, 0), "2500000") +
                                 line("C", at(20, 13, 20, 0), "2512300") +
                                 line("L", at(20, 13, 20, 0), "Sold 2 SCU Gold") +
                                 line("X", at(20, 13, 20, 0), "Mining");
    const std::string liveLabel = line("L", at(18, 20, 30, 0), "Contract: Crash the Party");
    const std::string ptuFirstEnd = line("E", at(20, 14, 0, 0));
    // ...one with no game known, the PTU's again (by its Game.log), LIVE's
    // again, a label for the PTU's change written in LIVE's, and a game
    // three minutes off the PTU's log
    const std::string unknown = line("S", "0", at(21, 10, 0, 0), "104250") + line("E", at(21, 11, 0, 0));
    const std::string ptuSecond = line("S", at(22, 17, 59, 58), at(22, 18, 5, 0), "2512300") +
                                  line("C", at(22, 18, 30, 0), "2499700") + line("E", at(22, 19, 0, 0));
    const std::string liveSecond = line("S", at(23, 18, 59, 57), at(23, 19, 5, 0), "104250") +
                                   line("C", at(23, 19, 15, 0), "98000") + line("E", at(23, 20, 0, 0));
    const std::string ptuLabel = line("L", at(22, 18, 30, 0), "Refinery order");
    const std::string offLog = line("S", at(24, 10, 0, 0), at(24, 10, 5, 0), "98000") + line("E", at(24, 11, 0, 0));
    const std::string before = liveFirst + ptuFirst + liveLabel + ptuFirstEnd + unknown + ptuSecond + liveSecond +
                               ptuLabel + offLog;
    const fs::path data = temp.path() / "data";
    writeFile(data / "wallet.txt", before);
    const fs::path ptuFile = data / "wallet_PTU.txt", backup = data / Wallet::BEFORE_CHANNELS_FILE;
    {
        const int moved = SCMiner::splitWalletByChannel(data, live);
        const std::string mark = std::string(Wallet::CHANNELS_SPLIT) + "\n";
        Wallet liveWallet(data / "wallet.txt"), ptuWallet(ptuFile);
        liveWallet.load();
        ptuWallet.load();
        const auto& l = liveWallet.sessions();
        const auto& p = ptuWallet.sessions();
        const bool ok = moved == 2 &&
                        readFile(data / "wallet.txt") == liveFirst + liveLabel + unknown + liveSecond + offLog + mark &&
                        readFile(ptuFile) == ptuFirst + ptuFirstEnd + ptuSecond + ptuLabel && l.size() == 4 &&
                        l[0].changes.size() == 1 && l[0].changes[0].what == "Contract: Crash the Party" &&
                        p.size() == 2 && p[0].changes.size() == 1 && p[0].changes[0].what == "Sold 2 SCU Gold" &&
                        p[1].changes.size() == 1 && p[1].changes[0].what == "Refinery order" &&
                        p[1].first == 2512300 && readFile(backup) == before;
        allPassed &= check(ok, "Wallet: a wallet.txt from before the channels split by the logs' starts - a PTU "
                               "session moves with all its lines in their order, a kind not known too (by a kept log's "
                               "name, by Game.log's first line); LIVE's, a game not known and one three minutes off "
                               "any log stay; labels go with their changes");
    }
    {
        // once: a second run moves nothing; without the mark the file is
        // split again, and the file of before is not written over
        const std::string ptuAfter = readFile(ptuFile);
        const int again = SCMiner::splitWalletByChannel(data, live);
        const std::string late = line("S", at(25, 8, 59, 58), at(25, 9, 5, 0), "2499700") + line("E", at(25, 10, 0, 0));
        const std::string split = readFile(data / "wallet.txt");
        const std::string mark = std::string(Wallet::CHANNELS_SPLIT) + "\n";
        writeFile(data / "wallet.txt", split.substr(0, split.size() - mark.size()) + late);
        const int unmarked = SCMiner::splitWalletByChannel(data, live);
        // ...and where nothing moves, nothing is written
        const fs::path liveOnly = temp.path() / "live_only";
        writeFile(liveOnly / "wallet.txt", liveFirst);
        const int none = SCMiner::splitWalletByChannel(liveOnly, live);
        const bool ok = again == 0 && unmarked == 1 && readFile(ptuFile) == ptuAfter + late &&
                        readFile(backup) == before && none == 0 && readFile(liveOnly / "wallet.txt") == liveFirst &&
                        !fs::exists(liveOnly / Wallet::BEFORE_CHANNELS_FILE, ec);
        allPassed &= check(ok, "Wallet: the split runs once - its file ends with \"# channels\", a second run moves "
                               "nothing; the file as it was is kept once, and only where something moved");
    }
    {
        // An older Bedrock on the same data folder adds every channel's
        // sessions after the mark: the next run moves the PTU's. Only what
        // follows the last mark is read - the lines up to it stay as they
        // are, though a log found since names a session there - and the file
        // of before is the first split's alone (put away, it stays away)
        const fs::path older = temp.path() / "older";
        const fs::path olderFile = older / "wallet.txt", olderPtu = older / "wallet_PTU.txt";
        const fs::path olderBackup = older / Wallet::BEFORE_CHANNELS_FILE;
        writeFile(olderFile, before);
        const int first = SCMiner::splitWalletByChannel(older, live);
        const std::string head = readFile(olderFile), ptuHad = readFile(olderPtu);
        const bool backupFirst = readFile(olderBackup) == before;
        fs::remove(olderBackup, ec);
        keptLog(ptu, 13200001, 24, 10, 0, 1);   // the game of `offLog`
        keptLog(live, 13100003, 26, 20, 0, 0);
        const std::string ptuLate = line("S", at(25, 8, 59, 58), at(25, 9, 5, 0), "2499700") +
                                    line("C", at(25, 9, 30, 0), "2507900") +
                                    line("L", at(25, 9, 30, 0), "Sold 1 SCU Gold") + line("E", at(25, 10, 0, 0));
        const std::string oldLabel = line("L", at(23, 19, 15, 0), "Bought ORC-mkX Helmet");
        const std::string liveLate = line("S", at(26, 19, 59, 58), at(26, 20, 5, 0), "98000") +
                                     line("C", at(26, 20, 30, 0), "96500") + line("E", at(26, 21, 0, 0));
        writeFile(olderFile, head + ptuLate + oldLabel + liveLate);
        const int moved = SCMiner::splitWalletByChannel(older, live);
        const std::string after = readFile(olderFile);
        Wallet liveWallet(olderFile);
        liveWallet.load();
        const auto& l = liveWallet.sessions();
        // ...and a run after it writes nothing, not even the same bytes
        const auto hourAgo = fs::file_time_type::clock::now() - std::chrono::hours(1);
        fs::last_write_time(olderFile, hourAgo, ec);
        fs::last_write_time(olderPtu, hourAgo, ec);
        const auto fileTime = fs::last_write_time(olderFile, ec), ptuTime = fs::last_write_time(olderPtu, ec);
        const std::string ptuAfter = readFile(olderPtu);
        const int again = SCMiner::splitWalletByChannel(older, live);
        const std::string mark = std::string(Wallet::CHANNELS_SPLIT) + "\n";
        const bool ok = first == 2 && backupFirst && moved == 1 && after == head + oldLabel + liveLate + mark &&
                        ptuAfter == ptuHad + ptuLate && !fs::exists(olderBackup, ec) && l.size() == 5 &&
                        l[2].changes.size() == 1 && l[2].changes[0].what == "Bought ORC-mkX Helmet" && again == 0 &&
                        readFile(olderFile) == after && readFile(olderPtu) == ptuAfter &&
                        fs::last_write_time(olderFile, ec) == fileTime && fs::last_write_time(olderPtu, ec) == ptuTime;
        allPassed &= check(ok, "Wallet: what an older Bedrock adds after the split moves on the next start - only the "
                               "lines after the last \"# channels\" are read: the PTU's session to the end of "
                               "wallet_PTU.txt, LIVE's and a label for a change before the mark stay; the lines up to "
                               "the mark stay as they were, the file as it was is the first split's alone, and a run "
                               "after it writes nothing");
    }
    {
        // The running game's channel, not the log followed: the PTU's exe
        // while Bedrock still follows LIVE's newer log
        const fs::path root = temp.path() / "Run" / "StarCitizen";
        const TwoChannels game = twoChannels(root);
        const fs::path &liveLog = game.liveLog, &ptuLog = game.ptuLog;
        const auto now = fs::file_time_type::clock::now();
        fs::last_write_time(ptuLog, now - std::chrono::hours(2), ec);
        fs::last_write_time(liveLog, now, ec);
        const std::chrono::seconds slack = P::WRITTEN_SINCE_SLACK;
        const fs::path& ptuExe = game.ptuExe;
        const fs::path byExe = P::runningChannel(liveLog, {ptuExe}, slack);
        const fs::path followed = P::runningChannel(liveLog, {}, slack);
        const fs::path nothingFollowed = P::runningChannel({}, {ptuExe}, slack);
        const fs::path none = P::runningChannel({}, {}, slack);
        fs::last_write_time(ptuLog, now + std::chrono::minutes(5), ec);
        const fs::path since = P::runningChannel(liveLog, {}, slack);
        const auto same = [&](const fs::path& a, const fs::path& b) { return !a.empty() && fs::equivalent(a, b, ec); };
        const bool ok = same(byExe, root / "PTU") && same(followed, root / "LIVE") &&
                        same(nothingFollowed, root / "PTU") && none.empty() && same(since, root / "PTU") &&
                        channelFile(Wallet::FILE_NAME, SCMiner::GameFiles::channelOf(byExe)) == "wallet_PTU.txt";
        allPassed &= check(ok, "Wallet: a balance is of the running game's channel - the PTU's exe while LIVE's log is "
                               "followed -; without an exe of the log written since, else of the one followed; with "
                               "none followed the exe's");
    }
    {
        using SCMiner::RefineryOrderBook;
        const fs::path root = temp.path() / "Orders" / "StarCitizen";
        const bool ok = RefineryOrderBook::fileFor(root / "LIVE" / "Game.log") == "refinery_orders.txt" &&
                        RefineryOrderBook::fileFor(root / "PTU" / "Game.log") == "refinery_orders_PTU.txt" &&
                        RefineryOrderBook::fileFor(root / "tech-preview" / "Game.log") ==
                            "refinery_orders_TECH-PREVIEW.txt" &&
                        RefineryOrderBook::fileFor({}) == "refinery_orders.txt";
        allPassed &= check(ok, "Refinery: the orders kept per channel of the log followed - refinery_orders.txt for "
                               "LIVE's, refinery_orders_PTU.txt for the PTU's");
    }
}

void checkWalletKinds(bool& allPassed) {
    using SCMiner::walletKindOf;
    const bool ok = walletKindOf("Sold 35 SCU Quantainium \xC2\xB7 ARC-L1 Wide Forest Station") == "Commodities" &&
                    walletKindOf("Sold 4 SCU Gold, Sold 2 SCU Gold \xC2\xB7 Levski") == "Commodities" &&
                    walletKindOf("Refinery order \xC2\xB7 Levski") == "Refinery" &&
                    walletKindOf("Contract: Crash the Party") == "Contracts" &&
                    walletKindOf("Insurance claim \xC2\xB7 Anvil F8C Lightning") == "Insurance claims" &&
                    walletKindOf("Bought 200 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 142 each") == "Ammunition" &&
                    walletKindOf("Bought 1,000 \xC3\x97 behr_rifle_ballistic_02_mag_civilian \xC2\xB7 0.6 each") == "Ammunition" &&
                    walletKindOf("Bought P4-AR Rifle") == "Weapons" && walletKindOf("Bought FLTR-XL Module") == "Mining gear" &&
                    walletKindOf("Bought ORC-mkX Helmet") == "Armor" && walletKindOf("Bought CureLife MedPen") == "Medical" &&
                    walletKindOf("Sold some_item_01") == "Items" && walletKindOf("").compare("Not known") == 0;
    allPassed &= check(ok, "Wallet: what kind each change was, for its summary - commodities, refinery, contracts, "
                           "claims, ammunition (a rifle's magazine too), weapons, armor, medical, mining gear, items");
}

void checkTelemetrySeat(bool& allPassed) {
    using namespace SCMiner::Telemetry;
    const auto frame = [](int locomotion, int role, const char* seat, const char* ship) {
        Frame f;
        f.actor = true;
        f.locomotion = locomotion;
        f.role = role;
        f.seat = seat;
        f.vehicleClass = ship;
        return f;
    };
    const Seat pilot = seatOf(frame(3, 1, "MISC_Prospector_SCItem_Seat_100000000001", "MISC_Prospector"), true);
    const Seat front = seatOf(frame(3, 2, "ARGO_MOLE_Turret_Front_100000000002", "ARGO_MOLE"), true);
    const Seat left = seatOf(frame(3, 2, "ARGO_MOLE_Turret_Left_100000000003", "ARGO_MOLE"), true);
    const Seat right = seatOf(frame(3, 2, "ARGO_MOLE_Turret_Right_100000000004", "ARGO_MOLE"), true);
    const Seat molePilot = seatOf(frame(3, 1, "ARGO_MOLE_SCItem_Seat_100000000005", "ARGO_MOLE"), true);
    const Seat walking = seatOf(frame(1, 0, "", ""), true);
    const Seat floating = seatOf(frame(2, 0, "", ""), true);
    const Seat gone = seatOf(frame(3, 1, "MISC_Prospector_SCItem_Seat_100000000001", "MISC_Prospector"), false);
    const Seat other = seatOf(frame(3, 2, "XYZ_Turret_Front_1", "AEGS_Reclaimer"), true);
    const bool ok = pilot.known && pilot.pilot && !pilot.onFoot && pilot.turret == -1 && pilot.ship == "MISC_Prospector" &&
                    front.known && !front.pilot && front.turret == 1 && left.turret == 0 && right.turret == 2 &&
                    molePilot.pilot && molePilot.turret == -1 && walking.known && walking.onFoot && !walking.pilot &&
                    walking.ship.empty() && floating.onFoot && !gone.known && other.turret == -1 && !other.pilot;
    allPassed &= check(ok, "Game Telemetry's seat for the scan: a pilot's seat and the ship, a MOLE's turrets as the "
                           "fit's heads (left 1, front 2, right 3), on foot or floating; nothing without the stream");
    Frame scanning = frame(3, 1, "MISC_Prospector_SCItem_Seat_100000000001", "MISC_Prospector");
    scanning.operatorMode = MODE_SCANNING;
    const Seat scanningSeat = seatOf(scanning, true), scanningGone = seatOf(scanning, false);
    allPassed &= check(scanningSeat.mode == MODE_SCANNING && pilot.mode == 0 && scanningGone.mode == 0,
                       "Game Telemetry's seat for the scan: the seat's operator mode with it (scanning), none where "
                       "the message has none or the stream is gone");
    // the main menu sends no actor, a loading screen one on foot at its end: the menu either way, not in the game
    Frame frontEnd;
    frontEnd.gameState = GAME_FRONT_END;
    Frame loading = frame(1, 0, "", ""), inGame = frame(1, 0, "", "");
    loading.gameState = GAME_LOADING;
    inGame.gameState = 3;
    const Seat frontEndSeat = seatOf(frontEnd, true), loadingSeat = seatOf(loading, true),
               inGameSeat = seatOf(inGame, true), frontEndGone = seatOf(frontEnd, false);
    allPassed &= check(frontEndSeat.menu && !frontEndSeat.known && loadingSeat.menu && loadingSeat.onFoot &&
                           !inGameSeat.menu && !pilot.menu && !frontEndGone.menu,
                       "Game Telemetry's seat for the scan: the main menu and a loading screen told, with an actor or "
                       "without; not in the game, without the state or the stream");
}

// The Wallet's Summary over periods (WalletPeriods.h): the last 7 and 30
// days and all, by local date across summer time; days without play, a
// session past midnight, the day going on; weeks from Monday; the best and the
// worst; an hour's worth; the kinds over a period
void checkWalletPeriods(bool& allPassed) {
    using SCMiner::Wallet;
    using SCMiner::WalletBar;
    using SCMiner::WalletPeriod;
    using SCMiner::WalletPeriodSums;
    // a local time of 2026, whatever the zone - and whether a moment is the
    // noon of such a day
    const auto local = [](int month, int day, int hour, int minute) {
        return localSeconds(2026, month, day, hour, minute);
    };
    const auto noonOf = [](long long t, int month, int day) {
        const std::time_t at = (std::time_t)t;
        std::tm tm{};
        localtime_s(&tm, &at);
        return tm.tm_year == 2026 - 1900 && tm.tm_mon == month - 1 && tm.tm_mday == day && tm.tm_hour == 12 &&
               tm.tm_min == 0 && tm.tm_sec == 0;
    };
    // ...each bar the noon of the day after the one before it
    const auto noons = [](const std::vector<WalletBar>& bars) {
        for (size_t i = 0; i < bars.size(); i++) {
            if (i > 0 && SCMiner::noonAfter(bars[i - 1].at, 1) != bars[i].at) return false;
            const std::time_t at = (std::time_t)bars[i].at;
            std::tm tm{};
            localtime_s(&tm, &at);
            if (tm.tm_hour != 12 || tm.tm_min != 0) return false;
        }
        return !bars.empty();
    };
    const char* const GOLD = "Sold 2 SCU Gold \xC2\xB7 Levski";
    // the 12th; the 17th; the 18th on past midnight, a change on the 19th
    // after it; the 20th going on at 20:00
    const std::vector<SCMiner::WalletDay> days = SCMiner::walletDays({
        sessionOf(local(11, 12, 20, 0), local(11, 12, 21, 0), 100000, {{30, 5000, GOLD}}),
        sessionOf(local(11, 17, 19, 0), local(11, 17, 20, 30), 105000,
                {{40, 200000, "Sold 35 SCU Quantainium \xC2\xB7 Levski"}, {60, -42600, "Refinery order \xC2\xB7 Levski"}}),
        sessionOf(local(11, 18, 21, 0), local(11, 19, 0, 30), 262400,
                {{170, -30000, "Insurance claim \xC2\xB7 Argo MOLE"}, {190, 10000, "Contract: Crash the Party"}}),
        sessionOf(local(11, 20, 18, 0), local(11, 20, 19, 0), 242400, {{20, 40000, GOLD}}),
    });
    const long long now = local(11, 20, 20, 0);
    const WalletPeriodSums week = SCMiner::walletPeriodSums(WalletPeriod::Week, days, now, true);
    {
        const auto& d = week.days;
        const bool ok = days.size() == 4 && d.size() == 7 && noonOf(d[0].at, 11, 14) && noonOf(d[6].at, 11, 20) &&
                        d[0].daysPlayed == 0 && d[0].total == 0 && d[1].daysPlayed == 0 && d[2].daysPlayed == 0 &&
                        d[3].daysPlayed == 1 && d[3].total == 157400 && d[3].played == 90 * 60 && d[4].daysPlayed == 1 &&
                        d[4].total == -20000 && d[4].played == 210 * 60 && d[5].daysPlayed == 0 && d[5].total == 0 &&
                        d[6].total == 40000 && d[6].played == 120 * 60 && week.total == 177400 &&
                        week.played == (90 + 210 + 120) * 60 && week.daysPlayed == 3 && week.changes.size() == 5;
        allPassed &= check(ok, "Wallet over the last 7 days: today and the 6 days before it, a day without play an empty "
                               "day; a session past midnight its evening's, the day going on in the game to now");
    }
    {
        const WalletPeriodSums today = SCMiner::walletPeriodSums(WalletPeriod::Today, days, now, true);
        const WalletPeriodSums closed = SCMiner::walletPeriodSums(WalletPeriod::Today, days, now, false);
        const bool ok = today.days.size() == 1 && noonOf(today.days[0].at, 11, 20) && today.total == 40000 &&
                        today.played == 7200 && today.changes.size() == 1 && closed.played == 3600 &&
                        SCMiner::walletPeriodSums(WalletPeriod::Today, {}, now, true).days.empty();
        allPassed &= check(ok, "Wallet Summary's Today: the last day alone - its time in the game to now while it goes on");
    }
    {
        const WalletPeriodSums month = SCMiner::walletPeriodSums(WalletPeriod::Month, days, now, true);
        const WalletPeriodSums all = SCMiner::walletPeriodSums(WalletPeriod::All, days, now, true);
        const bool ok = month.days.size() == 30 && noonOf(month.days[0].at, 10, 22) && noonOf(month.days[3].at, 10, 25) &&
                        noonOf(month.days[4].at, 10, 26) && noonOf(month.days[29].at, 11, 20) && noons(month.days) &&
                        month.daysPlayed == 4 && month.total == 182400 && all.days.size() == 9 &&
                        noonOf(all.days[0].at, 11, 12) && noonOf(all.days[8].at, 11, 20) && noons(all.days) &&
                        all.total == 182400 && all.daysPlayed == 4 &&
                        SCMiner::walletPeriodSums(WalletPeriod::All, {}, now, true).days.empty();
        allPassed &= check(ok, "Wallet over the last 30 days - to today across the change from summer time - and over "
                               "all, from the wallet's first day to today");
    }
    {
        // nothing played: the 7 days to the night after the change to summer
        // time, and to a morning after the change back
        const WalletPeriodSums march = SCMiner::walletPeriodSums(WalletPeriod::Week, {}, local(4, 1, 0, 30), false);
        const WalletPeriodSums october = SCMiner::walletPeriodSums(WalletPeriod::Week, {}, local(10, 28, 9, 0), false);
        const bool ok = march.days.size() == 7 && noonOf(march.days[0].at, 3, 26) && noonOf(march.days[3].at, 3, 29) &&
                        noonOf(march.days[6].at, 4, 1) && noons(march.days) && march.total == 0 &&
                        march.daysPlayed == 0 && october.days.size() == 7 && noonOf(october.days[0].at, 10, 22) &&
                        noonOf(october.days[3].at, 10, 25) && noonOf(october.days[6].at, 10, 28) &&
                        noons(october.days) && noonOf(SCMiner::noonAfter(local(3, 28, 23, 30), 1), 3, 29) &&
                        noonOf(SCMiner::noonAfter(local(10, 26, 0, 30), -1), 10, 25);
        allPassed &= check(ok, "Wallet periods across summer time: the 7 days to 1 April and to 28 October 2026 are 7 "
                               "calendar days, each day at its noon - stepped by date, not by 86,400 s");
    }
    {
        // a Wednesday, a Sunday, a Monday; a Sunday later; the Friday of now
        const std::vector<SCMiner::WalletDay> spread = SCMiner::walletDays({
            sessionOf(local(10, 7, 20, 0), local(10, 7, 21, 0), 1000, {{10, 1000, GOLD}}),
            sessionOf(local(10, 11, 20, 0), local(10, 11, 21, 0), 2000, {{10, 2000, GOLD}}),
            sessionOf(local(10, 12, 20, 0), local(10, 12, 21, 0), 4000, {{10, 4000, GOLD}}),
            sessionOf(local(11, 8, 20, 0), local(11, 8, 21, 0), 8000, {{10, 8000, GOLD}}),
            sessionOf(local(11, 20, 18, 0), local(11, 20, 19, 0), 16000, {{10, -16000, nullptr}}),
        });
        const WalletPeriodSums all = SCMiner::walletPeriodSums(WalletPeriod::All, spread, now, false);
        bool weeks = false, monthWeeks = true, thirtyWeeks = true;
        const std::vector<WalletBar> bars = SCMiner::walletBars(WalletPeriod::All, all.days, weeks);
        const WalletPeriodSums month = SCMiner::walletPeriodSums(WalletPeriod::Month, spread, now, false);
        SCMiner::walletBars(WalletPeriod::Month, month.days, monthWeeks);
        SCMiner::walletBars(WalletPeriod::All, month.days, thirtyWeeks);
        const int mondays[7][2] = {{10, 5}, {10, 12}, {10, 19}, {10, 26}, {11, 2}, {11, 9}, {11, 16}};
        const long long totals[7] = {3000, 4000, 0, 0, 8000, 0, -16000};
        const int played[7] = {2, 1, 0, 0, 1, 0, 1};
        bool ok = all.days.size() == 45 && weeks && !monthWeeks && !thirtyWeeks && bars.size() == 7;
        for (size_t i = 0; ok && i < 7; i++) {
            ok = noonOf(bars[i].at, mondays[i][0], mondays[i][1]) && bars[i].total == totals[i] &&
                 bars[i].daysPlayed == played[i];
        }
        allPassed &= check(ok, "Wallet: all over more than 30 days by week, Monday to Sunday - the first week's Monday "
                               "before the wallet's first day, a Sunday's play its week's; 30 days still by day");
    }
    {
        const auto bar = [](long long total, int played) {
            WalletBar b;
            b.total = total;
            b.daysPlayed = played;
            return b;
        };
        const std::vector<WalletBar> lost = {bar(0, 0), bar(-5000, 1), bar(-2000, 1), bar(0, 0)};
        const std::vector<WalletBar> won = {bar(0, 0), bar(3000, 1), bar(1000, 1), bar(3000, 1)};
        const std::vector<WalletBar> none = {bar(0, 0), bar(0, 0)};
        const bool ok = SCMiner::walletBest(lost) == 2 && SCMiner::walletWorst(lost) == 1 &&
                        SCMiner::walletBest(won) == 1 && SCMiner::walletWorst(won) == 2 &&
                        SCMiner::walletBest(none) == -1 && SCMiner::walletWorst(none) == -1 &&
                        SCMiner::walletBest(week.days) == 3 && SCMiner::walletWorst(week.days) == 4;
        allPassed &= check(ok, "Wallet: the best and the worst day among those with play - a day without play neither, "
                               "the first of equals");
    }
    {
        using SCMiner::aUecAnHour;
        const bool ok = aUecAnHour(858062, (12 * 60 + 50) * 60) == 66862 && aUecAnHour(177400, 25200) == 25343 &&
                        aUecAnHour(-27650, 6180) == -16107 && aUecAnHour(-1000, 0) == -60000 && aUecAnHour(0, 3600) == 0;
        allPassed &= check(ok, "Wallet: aUEC an hour of the hours in the game, a minute at least, rounded");
    }
    {
        const SCMiner::WalletKinds kinds = SCMiner::walletKinds(week.changes);
        using Rows = std::vector<std::pair<std::string, long long>>;
        const bool ok = kinds.earned == Rows{{"Commodities", 200000 + 40000}, {"Contracts", 10000}} &&
                        kinds.spent == Rows{{"Refinery", -42600}, {"Insurance claims", -30000}};
        allPassed &= check(ok, "Wallet: what the last 7 days earned and spent by kind - their changes alone, the most "
                               "first");
    }
}

// The Wallet's changes up close: kinds set by hand, the CSV export, sales held against UEX's best price in their
// system (WalletKinds.h, WalletCsv.h, SaleCheck.h). Balances and prices made up.
void checkWalletLabels(bool& allPassed) {
    using namespace SCMiner;
    namespace fs = std::filesystem;
    const TempFolder temp("wallet_labels");
    const fs::path file = temp.path() / "wallet.txt";
    const long long GAME = 1797600000, T0 = 1797600100;
    const std::string SOLD = "Sold 35 SCU Quantainium \xC2\xB7 ARC-L1 Wide Forest Station";
    {
        // a change the log does not explain, and one it named
        Wallet w(file);
        w.load();
        bool ok = w.seen(500000, T0, GAME) && w.seen(498850, T0 + 60, GAME) && w.seen(811730, T0 + 120, GAME);
        ok &= w.label(T0 + 120, SOLD);
        ok &= setKindByHand(w, T0 + 60, "Fuel and repair");
        ok &= !setKindByHand(w, T0 + 120, "Fines");          // the log said what it was
        ok &= !setKindByHand(w, T0 + 60, "Groceries");       // no kind of the panel's
        Wallet again(file);
        again.load();
        const auto& c = again.sessions().at(0).changes;
        ok &= c.size() == 2 && c[0].what == "Fuel and repair" && c[1].what == SOLD;
        // ...set again to another kind, as the panel lets it
        ok &= setKindByHand(again, T0 + 60, "Fines");
        Wallet third(file);
        third.load();
        allPassed &= check(ok && third.sessions().at(0).changes[0].what == "Fines" && kindByHand("") &&
                               kindByHand("Other") && !kindByHand(SOLD),
                           "Wallet: a kind set by hand on a change the log does not explain - kept over a reload and "
                           "set again; never on a change the log named, never a word that is no kind");
    }
    {
        const bool ok = labelWanted("", T0, T0 + 179, false, false) && !labelWanted("", T0, T0 + 180, false, false) &&
                        labelWanted("", T0, T0 + 4000, true, false) &&
                        labelWanted("Insurance claim", T0, T0 + 4000, false, true) &&
                        !labelWanted("Insurance claim", T0, T0 + 10, false, false) &&
                        !labelWanted("Fuel and repair", T0, T0 + 10, true, true) && !labelWanted(SOLD, T0, T0 + 10, true, true);
        allPassed &= check(ok, "Wallet: the automatic labelling names a change without a label - three minutes after it, "
                               "the whole session while Bedrock starts - and a claim once a ship is learned; a kind set by "
                               "hand it never names again");
    }
    {
        bool own = true;
        for (const char* kind : HAND_KINDS) own &= walletKindOf(kind) == kind && isHandKind(kind);
        // the Summary's sum by kind, over a day with a kind set by hand
        Wallet w(file);
        w.load();
        std::map<std::string, long long> spent;
        for (const Wallet::Change& c : w.sessions().at(0).changes) {
            if (c.delta < 0) spent[walletKindOf(c.what)] += c.delta;
        }
        allPassed &= check(own && HAND_KIND_COUNT == 7 && spent.size() == 1 && spent["Fines"] == -1150 &&
                               walletKindOf("Medical supplies") == "Items",
                           "Wallet: a kind set by hand counts as itself in the Summary - each of the seven");
    }
    {
        // two days, the later first in the list; labels with the middle dot and the times sign, with quotes and a
        // comma, a kind set by hand, none
        const auto change = [](long long at, long long delta, long long balance, const char* what) {
            Wallet::Change c;
            c.at = at;
            c.delta = delta;
            c.balance = balance;
            c.what = what;
            return c;
        };
        Wallet::Session day19, day18;
        day19.changes = {change(1797687341, 18400, 704320, "Sold 2 SCU Gold \xC2\xB7 ARC-L1 Wide Forest Station"),
                         change(1797708720, -16338, 687982, "Fuel and repair"),
                         change(1797710970, 25000, 712982, "Contract: \"Crash, the Party\""),
                         change(1797711245, -1150, 711832, "")};
        day18.changes = {
            change(1797638399, -4230, 685920, "Bought 30 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 141 each")};
        const auto utc = [](long long at) {
            const std::time_t t = (std::time_t)at;
            std::tm out{};
            gmtime_s(&out, &t);
            return out;
        };
        const std::string want =
            "\xEF\xBB\xBF"
            "Date,Time,Change,Balance,Kind,What\r\n"
            "2026-12-18,23:59:59,-4230,685920,Ammunition,Bought 30 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 141 each\r\n"
            "2026-12-19,13:35:41,18400,704320,Commodities,Sold 2 SCU Gold \xC2\xB7 ARC-L1 Wide Forest Station\r\n"
            "2026-12-19,19:32:00,-16338,687982,Fuel and repair,Fuel and repair\r\n"
            "2026-12-19,20:09:30,25000,712982,Contracts,\"Contract: \"\"Crash, the Party\"\"\"\r\n"
            "2026-12-19,20:14:05,-1150,711832,Not known,\r\n";
        allPassed &= check(walletCsv({day19, day18}, utc) == want && csvField("a\nb") == "\"a\nb\"" && csvField("plain") == "plain",
                           "Wallet: the CSV export byte for byte - a BOM, the header, a row per change oldest first, "
                           "plain integers, the kind, quotes and commas as RFC 4180 has them, CR LF");
    }
    // ---- a sale held against UEX's best price in its system ----
    const long long now = 1797711245;
    UexPrices prices;
    {
        const std::string terminals =
            "{\"status\":\"ok\",\"data\":["
            "{\"id\":1,\"star_system_name\":\"Stanton\",\"space_station_name\":\"ARC-L1 Wide Forest Station\",\"nickname\":\"ARC-L1\"},"
            "{\"id\":2,\"star_system_name\":\"Stanton\",\"space_station_name\":\"CRU-L1 Ambitious Dream Station\",\"nickname\":\"CRU-L1\"},"
            "{\"id\":3,\"star_system_name\":\"Pyro\",\"space_station_name\":\"Ruin Station\",\"nickname\":\"Ruin Station\"}]}";
        std::string why;
        prices.read(uexSellAnswer({{1, "ARC-L1", "Quantainium", 8940},
                                   {1, "ARC-L1", "Gold", 9200},
                                   {2, "CRU-L1", "Gold", 9600},
                                   {3, "Ruin Station", "Gold", 9900}},
                                  now - 86400),
                    terminals, now, why);
    }
    const auto sale = [](const char* stamp, const char* resource, double scu, double total, const char* place) {
        Trade t;
        t.stamp = stamp;
        t.sold = true;
        t.resource = resource;
        t.scu = scu;
        t.total = total;
        t.place = place;
        return t;
    };
    const char* QUANTAINIUM = "bde5a2c8-2ef4-46ac-9403-2fcb79e4016c";
    const char* GOLD = "21825507-7923-4683-9bf3-9cfe316940e3";
    {
        const SaleCheck best = checkSale(sale("2026-12-19T19:32:00.000", QUANTAINIUM, 35, 312880, "ARC-L1 Wide Forest Station"), prices);
        const SaleCheck under = checkSale(sale("2026-12-19T13:35:41.000", GOLD, 2, 18400, "ARC-L1 Wide Forest Station"), prices);
        const SaleCheck close = checkSale(sale("2026-12-19T13:36:00.000", GOLD, 10, 94200, "ARC-L1 Wide Forest Station"), prices);
        const SaleCheck pyro = checkSale(sale("2026-12-19T13:37:00.000", GOLD, 1, 9000, "Ruin Station"), prices);
        allPassed &= check(best.under == 0 && best.system == "Stanton" && salePillWords(best) == L"BEST IN STANTON" &&
                               close.under == 0,
                           "Wallet: a sale within 2 % of UEX's best price in its system, or above it, is the best there "
                           "- BEST IN STANTON");
        allPassed &= check(under.under == 4 && under.terminal == "CRU-L1" && salePillWords(under) == L"4 % UNDER CRU-L1" &&
                               checkSale(sale("2026-12-19T13:38:00.000", GOLD, 10, 94000, "ARC-L1"), prices).under == 2 &&
                               pyro.under == 9 && pyro.system == "Pyro" && pyro.terminal == "Ruin Station",
                           "Wallet: a sale under UEX's best in its system says by how much, rounded, and where the best "
                           "is, by UEX's short name of the terminal - 4 % UNDER CRU-L1; Pyro's prices for a sale in Pyro");
        const SaleCheck noPrice = checkSale(sale("2026-12-19T13:39:00.000", QUANTAINIUM, 1, 9000, "Ruin Station"), prices);
        const SaleCheck nowhere = checkSale(sale("2026-12-19T13:40:00.000", GOLD, 1, 9000, ""), prices);
        const SaleCheck unknown = checkSale(sale("2026-12-19T13:41:00.000", GOLD, 1, 9000, "Somewhere Else"), prices);
        Trade bought = sale("2026-12-19T13:42:00.000", GOLD, 1, 9000, "ARC-L1 Wide Forest Station");
        bought.sold = false;
        allPassed &= check(!noPrice.known() && !nowhere.known() && !unknown.known() && !checkSale(bought, prices).known() &&
                               salePillWords(noPrice).empty(),
                           "Wallet: no check of a sale without a UEX price in its system, or where its system is not "
                           "known, nor of a purchase");
    }
    {
        // the sale that labelled a change, checked and kept with it; read back
        const std::vector<Trade> trades = {
            sale("2026-12-19T13:35:40.000", GOLD, 2, 18400, "ARC-L1 Wide Forest Station"),
            sale("2026-12-19T19:31:59.000", QUANTAINIUM, 35, 312880, "ARC-L1 Wide Forest Station")};
        const long long goldAt = TradeBook::millisOf("2026-12-19T13:35:40.000") / 1000 + 1;
        const long long quantAt = TradeBook::millisOf("2026-12-19T19:31:59.000") / 1000 + 1;
        const std::string goldWhat = "Sold 2 SCU Gold \xC2\xB7 ARC-L1 Wide Forest Station";
        const fs::path sales = temp.path() / "sales.txt";
        const SaleCheck goldCheck = checkSale(trades[0], prices), quantCheck = checkSale(trades[1], prices);
        const auto same = [](const SaleCheck& a, const SaleCheck& b) {
            return a.under == b.under && a.system == b.system && a.terminal == b.terminal;
        };
        bool ok = goldCheck.known() && quantCheck.known();
        {
            Wallet w(sales);
            ok &= w.seen(400000, goldAt - 600, GAME) && w.seen(418400, goldAt, GAME) && w.seen(731280, quantAt, GAME) &&
                  w.seen(730130, quantAt + 60, GAME);
            ok &= w.label(goldAt, goldWhat) && keepSaleCheck(w, goldAt, 18400, goldWhat, trades, prices);
            const std::string quantWhat = "Sold 35 SCU Quantainium \xC2\xB7 ARC-L1 Wide Forest Station";
            ok &= w.label(quantAt, quantWhat) && keepSaleCheck(w, quantAt, 312880, quantWhat, trades, prices);
            // not a sale's change, nor a sale of another amount
            ok &= !keepSaleCheck(w, quantAt + 60, -1150, "", trades, prices) &&
                  saleBehind(goldAt, 18000, goldWhat, trades) == nullptr && saleBehind(goldAt, 18400, goldWhat, trades) == &trades[0];
        }
        Wallet w(sales);
        w.load();
        const auto& c = w.sessions().at(0).changes;
        ok &= c.size() == 3 && same(c[0].sale, goldCheck) && same(c[1].sale, quantCheck) && !c[2].sale.known() &&
              c[0].what == goldWhat;
        const std::string text = readFile(sales);
        ok &= text.find("\nP " + std::to_string(goldAt) + " " + saleLine(goldCheck) + "\n") != std::string::npos &&
              saleLine({4, "Stanton", "CRU-L1"}) == "4 Stanton \xC2\xB7 CRU-L1";
        SaleCheck broken;
        ok &= !readSaleLine("x Stanton \xC2\xB7 CRU-L1", broken) && !readSaleLine("4 Stanton", broken);
        allPassed &= check(ok, "Wallet: a sale's check made when its change is labelled - the sale found by its amount and "
                               "words - kept in the wallet file and read back with its change");
    }
    {
        // a kind set on a change of an earlier session (a day opened from History), and one of the open session
        const fs::path two = temp.path() / "two.txt";
        bool ok = true;
        {
            Wallet w(two);
            ok &= w.seen(500000, T0, GAME) && w.seen(498850, T0 + 60, GAME) && w.seen(497000, T0 + 7200, GAME + 1) &&
                  w.seen(496000, T0 + 7260, GAME + 1);
            ok &= setKindByHand(w, T0 + 60, "Fines") && setKindByHand(w, T0 + 7260, "Medical");
        }
        const std::string text = readFile(two);
        const size_t second = text.find("\nS " + std::to_string(GAME + 1) + " ");
        const size_t fines = text.find("\nL " + std::to_string(T0 + 60) + " Fines\n");
        const size_t medical = text.find("\nL " + std::to_string(T0 + 7260) + " Medical\n");
        Wallet again(two);
        again.load();
        ok &= second != std::string::npos && fines != std::string::npos && fines < second && medical != std::string::npos &&
              medical > second && again.sessions().size() == 2 && again.sessions()[0].changes.at(0).what == "Fines" &&
              again.sessions()[1].changes.at(0).what == "Medical" && !fs::exists(temp.path() / "two.txt.new");
        allPassed &= check(ok, "Wallet: a kind set on a change of an earlier session is written among that session's "
                               "lines, from its S line to the next, as the wallet's split into channels moves them");
    }
}

// Where the Wallet's branches meet: a kind set by hand on an earlier session's change, a sale's check and the time by
// activity are lines of their session's block (its S line to the next), so the split into channels moves them with it
void checkWalletSplitCarriesLabels(bool& allPassed) {
    using namespace SCMiner;
    namespace fs = std::filesystem;
    const TempFolder temp("wallet_split_labels");
    std::error_code ec;
    const fs::path live = temp.path() / "StarCitizen" / "LIVE", ptu = temp.path() / "StarCitizen" / "PTU";
    for (const fs::path& channel : {live, ptu}) gameChannel(channel);
    // LIVE's evening, the PTU's afternoon, LIVE's again; after the split an older Bedrock's PTU morning and LIVE
    // evening - each game started two seconds before its log's name
    keptLog(live, 13100001, 18, 20, 15, 2);
    keptLog(ptu, 13200001, 20, 13, 6, 37);
    keptLog(live, 13100002, 23, 19, 0, 0);
    keptLog(ptu, 13200002, 25, 9, 0, 0);
    keptLog(live, 13100003, 26, 19, 0, 0);
    const long long liveGame = novemberAt(18, 20, 15, 0), ptuGame = novemberAt(20, 13, 6, 35),
                    laterGame = novemberAt(23, 18, 59, 58), olderPtuGame = novemberAt(25, 8, 59, 58),
                    olderLiveGame = novemberAt(26, 18, 59, 58);
    // a session: its first balance five minutes into the game, a sale a minute later labelled and checked at once, a
    // change the log does not explain a minute after that (balances made up)
    const std::string sold = "Sold 2 SCU Gold \xC2\xB7 ARC-L1 Wide Forest Station";
    const auto play = [&sold](Wallet& w, long long game, long long balance, const SaleCheck& check) {
        return w.seen(balance, game + 300, game) && w.seen(balance + 18400, game + 360, game) &&
               w.label(game + 360, sold) && w.keepSale(game + 360, check) && w.seen(balance + 17250, game + 420, game);
    };
    const auto unexplained = [](long long game) { return game + 420; };
    const SaleCheck under = {4, "Stanton", "CRU-L1"}, best = {0, "Stanton", "ARC-L1"};
    // a session's block in a file's text, its S line to the next
    const auto blockOf = [](const std::string& text, long long game) {
        const size_t from = text.find("\nS " + std::to_string(game) + " ");
        const size_t to = from == std::string::npos ? from : text.find("\nS ", from + 1);
        return std::make_pair(from + 1, to + 1);
    };
    const fs::path data = temp.path() / "data", file = data / Wallet::FILE_NAME, ptuFile = data / "wallet_PTU.txt";
    fs::create_directories(data, ec);
    const std::string mark = std::string(Wallet::CHANNELS_SPLIT) + "\n";
    bool ok = true;
    {
        // LIVE's evening in a mining ship, the PTU's afternoon trading: each one's time a T line, written into its
        // session's block as the next session starts
        Wallet w(file);
        ok &= play(w, liveGame, 100000, best);
        w.doing(liveGame + 480, WalletActivity::Mining, "Argo MOLE");
        ok &= play(w, ptuGame, 2500000, under);
        w.doing(ptuGame + 480, WalletActivity::Trading, "");
        ok &= play(w, laterGame, 117250, best);
        // the kinds set by hand while LIVE's later session runs: on the PTU session's change, LIVE's first, its own
        ok &= setKindByHand(w, unexplained(ptuGame), "Fines") && setKindByHand(w, unexplained(liveGame), "Medical") &&
              setKindByHand(w, unexplained(laterGame), "Food and drink");
    }
    const std::string first = readFile(file);
    const auto [ptuFrom, ptuTo] = blockOf(first, ptuGame);
    const std::string ptuBlock = first.substr(ptuFrom, ptuTo - ptuFrom);
    ok &= ptuFrom > 0 && ptuTo > ptuFrom &&
          ptuBlock.find("\nL " + std::to_string(unexplained(ptuGame)) + " Fines\n") != std::string::npos &&
          ptuBlock.find("\nP " + std::to_string(ptuGame + 360) + " ") != std::string::npos &&
          ptuBlock.find("\nT " + std::to_string(ptuGame + 300) + " ") != std::string::npos &&
          first.find("\nT " + std::to_string(liveGame + 300) + " ") < ptuFrom;
    ok &= splitWalletByChannel(data, live) == 1 && readFile(ptuFile) == ptuBlock &&
          readFile(file) == first.substr(0, ptuFrom) + first.substr(ptuTo) + mark;
    // An older Bedrock adds a PTU morning and a LIVE evening after the mark; this one sets kinds while that evening
    // runs - on the PTU morning's change, and on LIVE's change before the mark (its line goes after the mark)
    const std::string head = readFile(file), ptuHad = readFile(ptuFile);
    {
        Wallet older(file);
        ok &= play(older, olderPtuGame, 2517250, under) && play(older, olderLiveGame, 134500, best);
    }
    {
        Wallet w(file);
        w.load();
        ok &= setKindByHand(w, unexplained(olderPtuGame), "Transfers") &&
              setKindByHand(w, unexplained(laterGame), "Other");
    }
    const std::string second = readFile(file);
    const auto [olderFrom, olderTo] = blockOf(second, olderPtuGame);
    const std::string olderBlock = second.substr(olderFrom, olderTo - olderFrom);
    ok &= second.compare(0, head.size(), head) == 0 && olderFrom > head.size() && olderTo > olderFrom &&
          olderBlock.find("\nL " + std::to_string(unexplained(olderPtuGame)) + " Transfers\n") != std::string::npos;
    ok &= splitWalletByChannel(data, live) == 1 && readFile(ptuFile) == ptuHad + olderBlock &&
          readFile(file) == second.substr(0, olderFrom) + second.substr(olderTo) + mark;
    // ...each file read back: every change with its label, kind and check
    Wallet liveWallet(file), ptuWallet(ptuFile);
    liveWallet.load();
    ptuWallet.load();
    const auto reads = [&sold](const Wallet::Session& s, const SaleCheck& check, const std::string& kind) {
        return s.changes.size() == 2 && s.changes[0].what == sold && s.changes[0].sale.under == check.under &&
               s.changes[0].sale.terminal == check.terminal && s.changes[1].what == kind;
    };
    const auto& l = liveWallet.sessions();
    const auto& p = ptuWallet.sessions();
    ok &= p.size() == 2 && reads(p[0], under, "Fines") && reads(p[1], under, "Transfers") && l.size() == 3 &&
          reads(l[0], best, "Medical") && reads(l[1], best, "Other") && reads(l[2], best, "");
    // ...and each one's time: the PTU afternoon's trading in the PTU's file, LIVE's evening mined in LIVE's
    const auto spent = [](const Wallet::Session& s, WalletActivity activity, const std::string& ship) {
        return s.spans.size() == 1 && s.spans[0].activity == activity && s.spans[0].ship == ship;
    };
    ok &= p.size() == 2 && l.size() == 3 && spent(p[0], WalletActivity::Trading, "") && p[1].spans.empty() &&
          spent(l[0], WalletActivity::Mining, "Argo MOLE") && l[1].spans.empty() && l[2].spans.empty();
    allPassed &= check(ok, "Wallet: a session's kinds set by hand, its sale checks and its T lines move with it "
                           "into its channel's file - a kind set later on an earlier PTU session's change, its "
                           "sale's line and its time on the first split, a kind and a sale on one after the mark; "
                           "LIVE's stay, its time and a kind set on a change before the mark too");
}

void checkWalletActivity(bool& allPassed) {
    using SCMiner::ActivityRow;
    using SCMiner::ActivitySums;
    using SCMiner::Wallet;
    using SCMiner::WalletGoods;
    using A = SCMiner::WalletActivity;
    using SCMiner::activityNow;
    {
        const bool ok = activityNow(true, -1, "MISC_Prospector", true, true) == A::Mining &&
                        activityNow(false, -1, "MISC_Prospector", true, true) == A::Trading &&
                        activityNow(true, -1, "DRAK_Caterpillar", true, false) == A::Contracts &&
                        activityNow(false, -1, "", false, false) == A::Other;
        allPassed &= check(ok, "Wallet by activity: a moment goes to one - the seat of a ship that mines before goods "
                               "bought on board, goods on board before a contract running, else Other");
    }
    {
        const bool ok = activityNow(false, 1, "ARGO_MOLE", false, false) == A::Mining &&
                        activityNow(true, -1, "GRIN_ROC_DS", false, false) == A::Mining &&
                        activityNow(true, -1, "Greycat ROC", false, false) == A::Mining &&
                        activityNow(true, -1, "DRAK_Golem_Teach", false, false) == A::Mining &&
                        activityNow(true, -1, "ANVL_Asgard", false, false) == A::Other &&
                        activityNow(false, -1, "ARGO_MOLE", false, false) == A::Other;
        allPassed &= check(ok, "Wallet by activity: Mining in the pilot's seat or a MOLE turret's of a ship that mines, "
                               "the ROC's too - not in the seat of a ship that does not mine, nor aboard a MOLE out of "
                               "its seats");
    }
    const long long T0 = 1795000000;
    const auto takenOf = [](const WalletGoods& goods, long long at) {
        const auto found = goods.taken.find(at);
        return found == goods.taken.end() ? std::vector<double>{-1.0} : found->second;
    };
    const char* const BUY30 = "Bought 30 SCU Agricium \xC2\xB7 Area18 TDD";
    {
        // two buys, a sale of more than the first, an ore sold that was not
        // bought; then the rest of the second buy sold, and more than it
        std::vector<Wallet::Session> wallet = {sessionOf(T0, T0 + 3 * 3600, 900000,
                                                       {{10, -90000, BUY30},
                                                        {20, -60000, "Bought 20 SCU Agricium \xC2\xB7 Area18 TDD"},
                                                        {60, 160000, "Sold 40 SCU Agricium \xC2\xB7 Lorville"},
                                                        {70, 312880, "Sold 35 SCU Quantainium \xC2\xB7 ARC-L1"}})};
        const WalletGoods before = SCMiner::walletGoods(wallet, T0 + 2 * 3600);
        wallet[0].changes.push_back(sessionOf(T0, T0, 0, {{80, 60000, "Sold 15 SCU Agricium \xC2\xB7 Lorville"}}).changes[0]);
        const WalletGoods after = SCMiner::walletGoods(wallet, T0 + 2 * 3600);
        const bool ok = takenOf(before, T0 + 3600) == std::vector<double>{40.0} &&
                        takenOf(before, T0 + 4200) == std::vector<double>{0.0} && before.onBoard &&
                        takenOf(after, T0 + 4800) == std::vector<double>{10.0} && !after.onBoard;
        allPassed &= check(ok, "Wallet goods on board: a sale takes from the buys of its commodity, a sale of part "
                               "leaves the rest on board, an ore not bought takes nothing");
    }
    {
        const std::vector<Wallet::Session> claimed = {sessionOf(T0, T0 + 3600, 900000,
                                                              {{10, -90000, BUY30},
                                                               {30, -26500, "Insurance claim \xC2\xB7 Drake Caterpillar"},
                                                               {50, 120000, "Sold 30 SCU Agricium \xC2\xB7 Lorville"}})};
        const WalletGoods goods = SCMiner::walletGoods(claimed, T0 + 3600);
        const std::vector<Wallet::Session> unclaimed = {sessionOf(T0, T0 + 3600, 900000, {{10, -90000, BUY30}})};
        const bool ok = takenOf(goods, T0 + 3000) == std::vector<double>{0.0} && !goods.onBoard &&
                        SCMiner::walletGoods(unclaimed, T0 + 3600).onBoard;
        allPassed &= check(ok, "Wallet goods on board: an insurance claim takes all goods bought before it off board");
    }
    {
        // 30 SCU bought an hour in, 20 three hours later, 25 sold: the first
        // buy's (the oldest) - its rest is off board four hours of play after
        // it, the second's four hours after it across a day without play
        const long long T1 = T0 + 30 * 3600;
        const std::vector<Wallet::Session> wallet = {
            sessionOf(T0, T0 + 5 * 3600, 900000,
                    {{60, -90000, BUY30},
                     {240, -60000, "Bought 20 SCU Agricium \xC2\xB7 Area18 TDD"},
                     {270, 100000, "Sold 25 SCU Agricium \xC2\xB7 Lorville"}}),
            sessionOf(T1, T1 + 4 * 3600, 850000, {})};
        const std::vector<Wallet::Session> first = {wallet[0]};
        const bool ok = SCMiner::walletGoods(first, T0 + 5 * 3600).onBoard &&
                        SCMiner::walletGoods(wallet, T1 + 150 * 60).onBoard &&
                        !SCMiner::walletGoods(wallet, T1 + 181 * 60).onBoard;
        allPassed &= check(ok, "Wallet goods on board: first in first out, each buy for four hours of play at most - "
                               "the time the game ran, not the days between");
    }
    // A period of every kind of change: its money by activity
    const std::vector<Wallet::Session> period = {
        sessionOf(T0, T0 + 4 * 3600, 900000,
                {{5, 312880, "Sold 35 SCU Quantainium \xC2\xB7 ARC-L1"},
                 {10, 214560, "Sold 24 SCU Taranite (Raw) \xC2\xB7 CRU-L1"},
                 {15, 45000, "Contract: Lrg. Purchase Order: Ship Mined Ore"},
                 {20, -12600, "Refinery order \xC2\xB7 ARC-L1"},
                 {25, -12260, "Refinery order \xC2\xB7 ARC-L1"},
                 {30, -38500, "Bought Helix II Mining Laser"},
                 {35, -12000, "Insurance claim \xC2\xB7 Argo MOLE"},
                 {40, -90000, BUY30},
                 {45, 200000, "Sold 40 SCU Agricium \xC2\xB7 Lorville"},
                 {50, 3600, "Sold 12 SCU Recycled Material Composite \xC2\xB7 Lorville"},
                 {55, 25000, "Contract: Crash the Party"},
                 {60, 36400, "Contract: Covalex Hauling"},
                 {65, 36400, "Contract: Covalex Hauling"},
                 {70, -26500, "Insurance claim \xC2\xB7 Drake Caterpillar"},
                 {75, -4230, "Bought 30 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 141 each"},
                 {80, -1150, nullptr},
                 {85, 100000, "Sold 10 SCU Gold, Sold 10 SCU Bexalite, Sold 10 SCU Beryl \xC2\xB7 ARC-L1"}})};
    const WalletGoods goods = SCMiner::walletGoods(period, T0 + 4 * 3600);
    const ActivitySums sums = SCMiner::activitySums({&period[0]}, goods);
    const auto row = [](const std::vector<ActivityRow>& rows, size_t i, const std::string& name, long long aUec) {
        return i < rows.size() && rows[i].name == name && rows[i].aUec == aUec;
    };
    {
        // ore: Quantainium, Taranite, Gold + Bexalite + Beryl (100,000 over
        // their SCU), and the 10 SCU of Agricium sold beyond the 30 bought
        const long long ore = 312880 + 214560 + 100000 + 50000;
        const bool ok = sums.aUec[(int)A::Mining] == ore + 45000 - 12600 - 12260 - 38500 - 12000 &&
                        sums.oreSold.size() == 6 && row(sums.oreSold, 0, "Quantainium", 312880) &&
                        sums.oreSold[0].scu == 35.0 && row(sums.oreSold, 1, "Taranite (Raw)", 214560) &&
                        row(sums.oreSold, 2, "Agricium", 50000) && sums.oreSold[2].scu == 10.0 &&
                        sums.orders.size() == 1 && row(sums.orders, 0, "Lrg. Purchase Order: Ship Mined Ore", 45000) &&
                        sums.costs.size() == 3 && row(sums.costs, 0, "Mining gear", -38500) &&
                        row(sums.costs, 1, "Refinery", -24860) && sums.costs[1].count == 2 &&
                        row(sums.costs, 2, "Insurance claim", -12000) && sums.costs[2].detail == "Argo MOLE";
        allPassed &= check(ok, "Wallet by activity, Mining's money: ore sold that was not bought, raw or refined, a "
                               "gathering order's reward, less refinery orders, mining gear and claims of ships that "
                               "mine");
    }
    {
        const bool ok = sums.aUec[(int)A::Trading] == -90000 + 150000 && sums.bought.size() == 1 &&
                        row(sums.bought, 0, "Agricium", -90000) && sums.sold.size() == 1 &&
                        row(sums.sold, 0, "Agricium", 150000) && sums.sold[0].scu == 30.0;
        allPassed &= check(ok, "Wallet by activity, Trading's money: goods bought, and of a sale the part bought "
                               "before by its SCU");
    }
    {
        long long all = 0;
        for (const Wallet::Change& c : period[0].changes) all += c.delta;
        const long long four = sums.aUec[0] + sums.aUec[1] + sums.aUec[2] + sums.aUec[3];
        const bool ok = sums.aUec[(int)A::Contracts] == 25000 + 72800 && sums.contracts.size() == 2 &&
                        row(sums.contracts, 0, "Covalex Hauling", 72800) && row(sums.contracts, 1, "Crash the Party", 25000) &&
                        sums.aUec[(int)A::Other] == 3600 - 26500 - 4230 - 1150 && sums.earned.size() == 1 &&
                        row(sums.earned, 0, "Commodities", 3600) && sums.spent.size() == 3 &&
                        row(sums.spent, 0, "Insurance claims", -26500) && row(sums.spent, 1, "Ammunition", -4230) &&
                        row(sums.spent, 2, "Not known", -1150) && four == all && all == period[0].total();
        allPassed &= check(ok, "Wallet by activity: every other contract's reward Contracts', the rest Other's (a sale "
                               "neither bought nor ore, a claim of a ship that does not mine) - the four the period's "
                               "total");
    }
    {
        // a session with its time recorded, one played before: an hour's
        // worth only of the first
        Wallet::Session timed = sessionOf(T0, T0 + 2 * 3600, 900000, {{30, 200000, "Sold 20 SCU Quantainium \xC2\xB7 ARC-L1"}});
        timed.spans.push_back({T0, T0 + 2 * 3600, A::Mining, "MISC Prospector"});
        const Wallet::Session before =
            sessionOf(T0 - 86400, T0 - 86400 + 3600, 400000, {{30, 500000, "Sold 50 SCU Quantainium \xC2\xB7 ARC-L1"}});
        const std::vector<Wallet::Session> both = {before, timed};
        const ActivitySums mixed = SCMiner::activitySums({&both[0], &both[1]}, SCMiner::walletGoods(both, T0 + 7200));
        const ActivitySums old = SCMiner::activitySums({&both[0]}, SCMiner::walletGoods(both, T0 + 7200));
        long long perHour = 0, oldPerHour = 0;
        const bool ok = mixed.aUec[(int)A::Mining] == 700000 && mixed.seconds[(int)A::Mining] == 7200 && mixed.timed &&
                        SCMiner::activityAnHour(mixed, A::Mining, perHour) && perHour == 100000 &&
                        mixed.ships.size() == 1 && mixed.ships[0].name == "MISC Prospector" &&
                        mixed.ships[0].seconds == 7200 && !old.timed &&
                        !SCMiner::activityAnHour(old, A::Mining, oldPerHour) && old.aUec[(int)A::Mining] == 500000;
        allPassed &= check(ok, "Wallet by activity: aUEC an hour only of the sessions with time recorded - a period of "
                               "both shows all its money, an hour's worth of the recorded alone");
    }
    {
        namespace fs = std::filesystem;
        const TempFolder temp("walletactivity");
        const fs::path file = temp.path() / "wallet.txt";
        const long long GAME = T0 - 300;
        Wallet w(file);
        w.load();
        w.seen(500000, T0, GAME);
        w.doing(T0 + 5, A::Mining, "Argo MOLE");
        w.doing(T0 + 60, A::Mining, "Argo MOLE");
        w.flush();
        w.doing(T0 + 120, A::Mining, "Argo MOLE");
        w.doing(T0 + 125, A::Trading, "Argo MOLE");
        w.seen(512000, T0 + 130, GAME);
        w.doing(T0 + 180, A::Trading, "");
        w.flush();
        const auto spansAre = [&](const std::vector<Wallet::Span>& spans) {
            return spans.size() == 2 && spans[0].from == T0 && spans[0].to == T0 + 120 && spans[0].activity == A::Mining &&
                   spans[0].ship == "Argo MOLE" && spans[1].from == T0 + 120 && spans[1].to == T0 + 180 &&
                   spans[1].activity == A::Trading && spans[1].ship.empty();
        };
        const bool kept = w.sessions().size() == 1 && spansAre(w.sessions()[0].spans);
        const std::string text = readFile(file);
        const std::string t0 = std::to_string(T0);
        const bool written = text.find("T " + t0 + " " + std::to_string(T0 + 60) + " mining Argo MOLE\n") != std::string::npos &&
                             text.find("T " + t0 + " " + std::to_string(T0 + 120) + " mining Argo MOLE\n") != std::string::npos &&
                             text.find("T " + std::to_string(T0 + 120) + " " + std::to_string(T0 + 180) + " trading\n") !=
                                 std::string::npos;
        Wallet again(file);
        again.load();
        const bool reloaded = again.sessions().size() == 1 && spansAre(again.sessions()[0].spans) &&
                              again.sessions()[0].changes.size() == 1 && again.sessions()[0].changes[0].delta == 12000;
        // a line of a kind a build does not know is passed over - as one
        // before this build passes over the T lines
        {
            std::ofstream out(file, std::ios::binary | std::ios::app);
            out << "Z " << T0 + 190 << " a kind of line to come\n";
        }
        Wallet later(file);
        later.load();
        const bool passed = later.sessions().size() == 1 && spansAre(later.sessions()[0].spans) &&
                            later.sessions()[0].changes.size() == 1 && later.sessions()[0].to == again.sessions()[0].to;
        allPassed &= check(kept && written && reloaded && passed,
                           "Wallet by activity: the time as T lines - a span from the session's start, written as it "
                           "grows and when it ends, read back as one, the ship for mining alone; a kind of line not "
                           "known passed over");
    }
}

// An income split among the crew (WalletSplit.h): which panel a change opens, the refinery bill that goes with an
// income, the share and the digits Copy puts on the clipboard. Amounts made up.
void checkWalletSplit(bool& allPassed) {
    using namespace SCMiner;
    const std::string DOT = " \xC2\xB7 ", ARC = "ARC-L1 Wide Forest Station";
    const long long DAY = 24 * 3600, T0 = 1797708720;
    const auto change = [](long long at, long long delta, const std::string& what) {
        Wallet::Change c;
        c.at = at;
        c.delta = delta;
        c.what = what;
        return c;
    };
    const auto oneDay = [](std::vector<Wallet::Change> changes) {
        std::vector<Wallet::Session> days(1);
        days[0].changes = std::move(changes);
        return days;
    };
    const Wallet::Change sale = change(T0, 312880, "Sold 35 SCU Quantainium" + DOT + ARC);
    {
        const bool ok = changePanel(change(T0, 25000, "")) == ChangePanel::Kind &&
                        changePanel(change(T0, -1150, "")) == ChangePanel::Kind &&
                        changePanel(change(T0, 5000, "Transfers")) == ChangePanel::Kind &&
                        changePanel(sale) == ChangePanel::Split &&
                        changePanel(change(T0, 25000, "Contract: Crash the Party")) == ChangePanel::Split &&
                        changePanel(change(T0, -7650, "Bought P4-AR Rifle")) == ChangePanel::None;
        allPassed &= check(ok, "Wallet: a change opens KIND where the log does not say what made it - an income too - "
                               "or a kind was set by hand, SPLIT where the log named an income, nothing where it "
                               "named a spend");
    }
    // ---- the refinery bill that goes with an income ----
    const std::string REFINED = "Refinery order" + DOT + ARC;
    {
        // one the day before, one 45 minutes before, one after the sale
        std::vector<Wallet::Session> days(2);
        days[0].changes = {change(T0 - DAY - 5400, -9800, REFINED)};
        days[1].changes = {change(T0 - 2700, -12600, REFINED), sale, change(T0 + 480, -7000, REFINED)};
        const Wallet::Change* bill = refineryBillFor(sale, days);
        allPassed &= check(bill && bill->at == T0 - 2700,
                           "Wallet: the refinery bill that goes with an income is the latest one of its station "
                           "before it - not an earlier one, none after it");
    }
    {
        const std::string CRU = "CRU-L1 Ambitious Dream Station";
        const std::vector<Wallet::Session> days =
            oneDay({change(T0 - 2700, -12600, REFINED), change(T0 - 1920, -5200, "Refinery order" + DOT + CRU), sale});
        const Wallet::Change* bill = refineryBillFor(sale, days);
        allPassed &= check(bill && bill->at == T0 - 2700 &&
                               !refineryBillFor(change(T0, 9000, "Sold 1 SCU Gold" + DOT + "Ruin Station"), days),
                           "Wallet: a refinery bill of another station never goes with an income");
    }
    {
        const auto billed = [&](long long before) {
            return refineryBillFor(sale, oneDay({change(T0 - before, -9800, REFINED), sale})) != nullptr;
        };
        allPassed &= check(billed(SPLIT_BILL_WITHIN) && !billed(SPLIT_BILL_WITHIN + 1) && SPLIT_BILL_WITHIN == 7 * DAY,
                           "Wallet: a refinery bill goes with an income of its station for 7 days, not a second "
                           "longer");
    }
    {
        // a contract's reward, a refinery order before it whose place the log did not say
        const Wallet::Change reward = change(T0, 25000, "Contract: Crash the Party");
        const std::vector<Wallet::Session> days =
            oneDay({change(T0 - 2700, -12600, REFINED), change(T0 - 600, -3000, "Refinery order"), reward});
        allPassed &= check(!refineryBillFor(reward, days), "Wallet: no refinery bill goes with an income whose label "
                                                           "names no place - a contract's reward");
    }
    {
        const Wallet::Change* bill =
            refineryBillFor(sale, oneDay({change(T0 - 2700, -12600, "Refinery order" + DOT + "ARC-L1"), sale}));
        allPassed &= check(bill && bill->delta == -12600, "Wallet: a refinery bill's station and an income's are one "
                                                          "by where they stand - ARC-L1 is ARC-L1 Wide Forest Station");
    }
    // ---- the share, the players, the digits ----
    allPassed &= check(splitShare(312880, -12600, 3) == 100093 && splitShare(312880, 0, 3) == 104293 &&
                           splitShare(10000, -12600, 3) == 0,
                       "Wallet: an income's share - its refinery bill taken off while ticked, 0 where the bill is "
                       "bigger than the income");
    allPassed &= check(splitShare(101, 0, 3) == 33 && splitShare(300280, 0, 2) == 150140 &&
                           splitShare(300280, 0, 20) == 15014,
                       "Wallet: an income's share is rounded down - among 2 players and among 20");
    allPassed &= check(SPLIT_PLAYERS_MIN == 2 && SPLIT_PLAYERS_MAX == 20 && splitPlayers(2, -1) == 2 &&
                           splitPlayers(2, 1) == 3 && splitPlayers(19, 1) == 20 && splitPlayers(20, 1) == 20,
                       "Wallet: the players an income is split among step from 2 to 20, never past either");
    allPassed &= check(splitDigits(99760) == L"99760" && splitDigits(1234567) == L"1234567" && splitDigits(0) == L"0",
                       "Wallet: Copy puts a share on the clipboard as digits alone - 99760, what the game's "
                       "transfer field takes");
}

// Where the channels meet the sale check: UEX's prices are LIVE's economy, so a sale is checked and its pill drawn in
// LIVE's wallet alone - what WalletService asks before a check is kept, and what the page draws
void checkWalletSaleLiveOnly(bool& allPassed) {
    using namespace SCMiner;
    const SaleCheck best = {0, "Stanton", "ARC-L1"}, under = {4, "Stanton", "CRU-L1"};
    const std::string live = AppPaths::fileChannel("LIVE"), hotfix = AppPaths::fileChannel("HOTFIX"),
                      ptu = AppPaths::fileChannel("PTU"), preview = AppPaths::fileChannel("TECH-PREVIEW");
    allPassed &= check(saleCheckFor(live) && saleCheckFor(hotfix) && !saleCheckFor(ptu) && !saleCheckFor(preview) &&
                           salePillIn(live, best) == L"BEST IN STANTON" &&
                           salePillIn(live, under) == L"4 % UNDER CRU-L1" && salePillIn(ptu, best).empty() &&
                           salePillIn(ptu, under).empty(),
                       "Wallet: a sale is held against UEX's prices, LIVE's economy, in LIVE's wallet alone - a "
                       "LIVE sale gets its check and pill, a PTU one neither");
}

// The Wallet's savings goal (WalletGoal.h): how far the balance is towards it, its file, a sum typed, UEX's ship
// prices, the picker's lists, LIVE's wallet alone. Prices and balances made up.
void checkWalletGoal(bool& allPassed) {
    using namespace SCMiner;
    namespace fs = std::filesystem;
    {
        const bool ok = goalShare(986062, 1476000) == 67 && goalShare(1475000, 1476000) == 99 &&
                        goalShare(1476000, 1476000) == 100 && goalShare(2000000, 1476000) == 100 &&
                        goalShare(0, 1476000) == 0 && goalShare(5000, 0) == 0;
        allPassed &= check(ok, "Wallet goal: the share of its price the balance holds - whole per cent, 99 just short "
                               "of it, 100 once reached and above");
    }
    {
        const bool ok = goalHours(986062, 1476000, 66862) == 7 && goalHours(1470000, 1476000, 66862) == 1 &&
                        goalHours(986062, 1476000, 0) == -1 && goalHours(986062, 1476000, -16107) == -1 &&
                        goalHours(1476000, 1476000, 66862) == -1 && goalHours(2000000, 1476000, 66862) == -1;
        allPassed &= check(ok, "Wallet goal: the hours left at the aUEC an hour - rounded, one at least; none at a "
                               "rate of 0 or below, once reached, above it");
    }
    {
        // the last 7 days' pace: 150,000 in 3 h; a day before them; a change
        // in a session of no length - no time played
        const auto local = [](int day, int hour) { return localSeconds(2026, 11, day, hour); };
        const auto session = [](long long from, long long to, long long first, long long delta) {
            return sessionOf(from, to, first, {{0, delta, nullptr}});
        };
        const long long now = local(20, 20);
        const std::vector<WalletDay> days = walletDays({session(local(2, 19), local(2, 23), 0, 900000),
                                                        session(local(17, 19), local(17, 21), 900000, 100000),
                                                        session(local(19, 20), local(19, 21), 1000000, 50000)});
        const std::vector<WalletDay> none = walletDays({session(local(2, 19), local(2, 23), 0, 900000),
                                                        session(local(18, 20), local(18, 20), 900000, 20000)});
        const long long pace = goalPerHour(walletPeriodSums(WalletPeriod::Week, days, now, false));
        const long long idle = goalPerHour(walletPeriodSums(WalletPeriod::Week, none, now, false));
        const bool ok = pace == 50000 && idle == 0 && goalHours(100000, 400000, pace) == 6 &&
                        goalHours(100000, 400000, idle) == -1;
        allPassed &= check(ok, "Wallet goal: the pace is the last 7 days' aUEC an hour, their total over their time "
                               "in the game - none where no time was played in them");
    }
    {
        const TempFolder temp("wallet_goal");
        const fs::path file = temp.made() / WALLET_GOAL_FILE;
        WalletGoal ship, gear, sum;
        ship.kind = GoalKind::Ship;
        ship.name = "Drake Golem";
        ship.price = 1476000;
        ship.uexId = 251;
        gear.kind = GoalKind::Gear;
        gear.name = "Helix II Mining Laser";
        gear.price = 108000;
        sum.kind = GoalKind::Amount;
        sum.price = 1500000;
        const auto same = [](const WalletGoal& a, const WalletGoal& b) {
            return a.kind == b.kind && a.name == b.name && a.price == b.price && a.uexId == b.uexId;
        };
        bool ok = !readWalletGoal(file).set();
        for (const WalletGoal& goal : {ship, gear, sum}) {
            ok &= writeWalletGoal(file, goal) && same(readWalletGoal(file), goal) &&
                  readFile(file).find('\r') == std::string::npos;
        }
        for (const char* bad : {"kind ship\nname Drake Golem\n", "kind boat\nname Drake Golem\nprice 1476000\n",
                                "kind ship\nprice 1476000\nuex 251\n", "kind amount\nprice lots\n"}) {
            writeFile(file, bad);
            ok &= !readWalletGoal(file).set();
        }
        writeFile(file, "# by hand\r\nkind amount\r\nprice 250000\r\n");
        ok &= readWalletGoal(file).price == 250000 && readWalletGoal(file).kind == GoalKind::Amount;
        ok &= writeWalletGoal(file, WalletGoal()) && !fs::exists(file);
        allPassed &= check(ok, "Wallet goal file: a ship with its UEX id, an item, a sum written and read back the "
                               "same, in LF; none where it is missing; a bad one - no price, an unknown kind, a ship "
                               "without a name - no goal; no goal removes it");
    }
    {
        const bool ok = parseGoalAmount("1,476,000") == 1476000 && parseGoalAmount("1476000") == 1476000 &&
                        parseGoalAmount("1.476.000") == 1476000 && parseGoalAmount("1 476 000") == 1476000 &&
                        parseGoalAmount("1,476,000 aUEC") == 1476000 && parseGoalAmount("1.5m") == 1500000 &&
                        parseGoalAmount("1,5m") == 1500000 && parseGoalAmount("2 mil") == 2000000 &&
                        parseGoalAmount("250k") == 250000 && parseGoalAmount("12.5K") == 12500 &&
                        parseGoalAmount("") == 0 && parseGoalAmount("0") == 0 && parseGoalAmount("lots") == 0 &&
                        parseGoalAmount("1.5") == 0 && parseGoalAmount("14,76,000") == 0 &&
                        parseGoalAmount("1.2.3m") == 0 && parseGoalAmount("-5000") == 0 &&
                        parseGoalAmount("3000000000") == 0 && parseGoalAmount("m") == 0;
        allPassed &= check(ok, "Wallet goal amount: 1,476,000, 1476000, 1.476.000, 1 476 000, with aUEC after it; "
                               "1.5m, 1,5m, 2 mil, 250k - none for nothing, 0, words, 1.5, groups not of three, two "
                               "points, a minus, more than 2 billion");
    }
    {
        // UEX's answer, made up from the fields it sent on 19 Dec 2026
        const auto row = [](int id, int vehicle, int terminal, long long price, const char* name, const char* shop) {
            return "{\"id\":" + std::to_string(id) + ",\"id_vehicle\":" + std::to_string(vehicle) +
                   ",\"id_terminal\":" + std::to_string(terminal) + ",\"price_buy\":" + std::to_string(price) +
                   ",\"date_added\":1755382472,\"date_modified\":1794520587,\"vehicle_name\":\"" + name +
                   "\",\"terminal_name\":\"" + shop + "\"}";
        };
        const std::string answer = "{\"status\":\"ok\",\"http_code\":200,\"data\":[" +
                                   row(328, 251, 149, 1476000, "Drake Golem", "New Deal Lorville") + "," +
                                   row(362, 251, 791, 1550000, "Drake Golem", "Teach's Levski") + "," +
                                   row(12, 168, 791, 181000, "Greycat ROC", "Teach's Levski") + "," +
                                   row(11, 168, 149, 172000, "Greycat ROC", "New Deal Lorville") + "," +
                                   row(40, 999, 149, 0, "Unpriced Hull", "New Deal Lorville") + "],\"message\":\"\"}";
        std::vector<GoalItem> ships, refused;
        std::string why;
        bool ok = readUexShipPrices(answer, ships, why) && ships.size() == 2;
        for (const GoalItem& s : ships) {
            ok &= (s.uexId == 251 && s.name == "Drake Golem" && s.price == 1476000) ||
                  (s.uexId == 168 && s.name == "Greycat ROC" && s.price == 172000);
        }
        ok &= !readUexShipPrices("{\"status\":\"error\",\"message\":\"nope\"}", refused, why) &&
              !readUexShipPrices("<html>", refused, why) && refused.empty();
        allPassed &= check(ok, "UEX ship prices: each ship once, at its cheapest shop; one without a price left out; "
                               "an answer not ok or not JSON refused (fields as UEX sent them on 19 Dec 2026)");
    }
    {
        const std::vector<GoalItem> six = {{"Argo MOLE", 5130000, 122},       {"Drake Golem", 1476000, 251},
                                           {"Greycat ROC", 172000, 168},      {"Argo RAFT", 1610000, 151},
                                           {"MISC Prospector", 2061000, 148}, {"Drake Vulture", 1610000, 201}};
        const auto names = [](const std::vector<GoalItem>& list) {
            std::string s;
            for (const GoalItem& item : list) s += item.name + ";";
            return s;
        };
        bool ok = names(goalItemsShown(six, "")) ==
                      "Greycat ROC;Drake Golem;Argo RAFT;Drake Vulture;MISC Prospector;Argo MOLE;" &&
                  names(goalItemsShown(six, "drake")) == "Drake Golem;Drake Vulture;" &&
                  names(goalItemsShown(six, "ARGO mo")) == "Argo MOLE;" && goalItemsShown(six, "hull").empty();
        // the Gear page's items at the cheapest of their shops; one not of
        // its lists, and those no shop sells, not there
        UexShops shops;
        std::string why;
        ok &= shops.read("{\"status\":\"ok\",\"data\":["
                         "{\"item_name\":\"Helix II Mining Laser\",\"price_buy\":108000,\"terminal_name\":\"Refinery "
                         "Shop - ARC-L1\",\"star_system_name\":\"Stanton\",\"date_modified\":1794096000},"
                         "{\"item_name\":\"Helix II Mining Laser\",\"price_buy\":99000,\"terminal_name\":\"Dumper's "
                         "Depot - Area 18\",\"star_system_name\":\"Stanton\",\"date_modified\":1794096000},"
                         "{\"item_name\":\"BoreMax\",\"price_buy\":32000,\"terminal_name\":\"Refinery Shop - "
                         "ARC-L1\",\"star_system_name\":\"Stanton\",\"date_modified\":1794096000},"
                         "{\"item_name\":\"Not Mining Gear\",\"price_buy\":5,\"terminal_name\":\"Refinery Shop - "
                         "ARC-L1\",\"star_system_name\":\"Stanton\",\"date_modified\":1794096000}]}",
                         why);
        ok &= names(goalItemsShown(gearGoalItems(shops), "")) == "BoreMax;Helix II Mining Laser;" &&
              goalItemsShown(gearGoalItems(shops), "helix").at(0).price == 99000;
        allPassed &= check(ok, "Wallet goal lists: cheapest first, equal prices by name; what is typed keeps the "
                               "names holding every word, any case; the Gear page's items at their cheapest shop, "
                               "those no shop sells left out");
    }
    {
        WalletGoal ship;
        ship.kind = GoalKind::Ship;
        ship.name = "Drake Golem";
        ship.price = 1476000;
        ship.uexId = 251;
        WalletGoal gone = ship, gear, sum;
        gone.uexId = 777;
        gone.name = "Retired Hull";
        gear.kind = GoalKind::Gear;
        gear.name = "Helix II Mining Laser";
        gear.price = 108000;
        sum.kind = GoalKind::Amount;
        sum.price = 1500000;
        std::vector<GoalItem> fresh = {{"Drake Golem", 1399000, 251}, {"Greycat ROC", 172000, 168}};
        bool ok = refreshGoalPrice(ship, GoalKind::Ship, fresh) && ship.price == 1399000 &&
                  !refreshGoalPrice(ship, GoalKind::Ship, fresh);
        fresh[0].name = "Golem";   // UEX's new name: still the ship of its id
        ok &= refreshGoalPrice(ship, GoalKind::Ship, fresh) && ship.name == "Golem" && ship.price == 1399000;
        ok &= !refreshGoalPrice(gear, GoalKind::Ship, fresh) &&
              refreshGoalPrice(gear, GoalKind::Gear, {{"Helix II Mining Laser", 99000, 0}}) && gear.price == 99000;
        ok &= !refreshGoalPrice(sum, GoalKind::Amount, {{"", 5, 0}}) && sum.price == 1500000;
        ok &= !refreshGoalPrice(gone, GoalKind::Ship, fresh) && gone.price == 1476000;
        allPassed &= check(ok, "Wallet goal price from a list fetched anew: a ship's by its UEX id (with a new name), "
                               "an item's by its name; a sum keeps its own, a goal not in the list the price it had");
    }
    {
        const bool ok = walletGoalShown("") && !walletGoalShown("PTU") && !walletGoalShown("EPTU") &&
                        !walletGoalShown("TECH-PREVIEW");
        allPassed &= check(ok, "Wallet goal: shown with LIVE's wallet alone, not with PTU's or another channel's");
    }
}

// The Wallet page's lists at its scroll views' edges (MinerGUI::wholeLineSpan): a line the edge would cut by more than
// a pixel is left out whole; one inside, cut by a pixel or less, or wholly outside keeps the view
void checkWalletWholeLines(bool& allPassed) {
    using SCMiner::MinerGUI;
    // a view from 100 to 400, lines 20 px tall
    const auto spanOf = [](float top) { return MinerGUI::wholeLineSpan(100.0f, 400.0f, top, top + 20.0f); };
    const auto is = [](const std::pair<float, float>& span, float from, float to) {
        return span.first == from && span.second == to;
    };
    const bool inside = is(spanOf(100.0f), 100.0f, 400.0f) && is(spanOf(240.0f), 100.0f, 400.0f) &&
                        is(spanOf(380.0f), 100.0f, 400.0f);
    const bool foot = is(spanOf(385.5f), 100.0f, 385.0f) && is(spanOf(399.0f), 100.0f, 399.0f);
    const bool head = is(spanOf(85.0f), 105.0f, 400.0f) && is(spanOf(81.5f), 102.0f, 400.0f);
    const bool tolerated = is(spanOf(380.8f), 100.0f, 400.0f) && is(spanOf(99.2f), 100.0f, 400.0f);
    const bool outside = is(spanOf(410.0f), 100.0f, 400.0f) && is(spanOf(60.0f), 100.0f, 400.0f);
    allPassed &= check(inside && foot && head && tolerated && outside,
                       "Wallet page: a line its scroll view's edge would cut by more than a pixel is left out whole, at "
                       "the foot and at the head; one inside, cut by a pixel or less, or wholly outside keeps the view");
}

// One Esc on the Wallet page (MinerGUI::walletEscCloses): the open thing of what is shown - a change's panel on the
// day shown, BY ACTIVITY's row on Summary; what another tab or day holds open stays
void checkWalletEsc(bool& allPassed) {
    using namespace SCMiner;
    using Esc = MinerGUI::WalletEsc;
    Wallet::Change sold, fined;   // (made up: a sale today, a fine the day before)
    sold.at = 1766160000;
    fined.at = 1766073600;
    WalletDay today, yesterday;
    today.changes = {sold};
    yesterday.changes = {fined};
    const bool day = MinerGUI::walletEscCloses(0, &today, sold.at, 2) == Esc::Panel &&
                     MinerGUI::walletEscCloses(0, &today, 0, 2) == Esc::Nothing;
    const bool summary = MinerGUI::walletEscCloses(1, nullptr, sold.at, 2) == Esc::Activity &&
                         MinerGUI::walletEscCloses(1, nullptr, sold.at, -1) == Esc::Nothing;
    const bool history = MinerGUI::walletEscCloses(2, &yesterday, fined.at, 2) == Esc::Panel &&
                         MinerGUI::walletEscCloses(2, &yesterday, sold.at, -1) == Esc::Nothing &&
                         MinerGUI::walletEscCloses(2, nullptr, fined.at, 2) == Esc::Nothing;
    allPassed &= check(day && summary && history,
                       "Wallet page: one Esc closes the open thing of what is shown - a change's panel on the day "
                       "shown, BY ACTIVITY's row on Summary; a panel left open on another tab or day, or Summary's "
                       "row on another tab, stays");
}

// The Wallet page's panels (WalletPage.cpp): a change's label as facts, the room they get on their row, and when the
// day's change takes a line of its own under the balance. Labels and widths made up.
void checkWalletCockpit(bool& allPassed) {
    using SCMiner::MinerGUI;
    using Kind = MinerGUI::WalletFactKind;
    const auto is = [](const char* what, const std::vector<std::pair<Kind, std::wstring>>& want) {
        const std::vector<MinerGUI::WalletFact> got = MinerGUI::walletFacts(what);
        bool same = got.size() == want.size();
        for (size_t i = 0; same && i < want.size(); i++) same = got[i].kind == want[i].first && got[i].words == want[i].second;
        return same;
    };
    const bool places = is("Sold 35 SCU Quantainium \xC2\xB7 ARC-L1 Wide Forest Station",
                           {{Kind::Cube, L"Sold 35 SCU Quantainium"}, {Kind::Pin, L"ARC-L1 Wide Forest Station"}}) &&
                        is("Refinery order \xC2\xB7 ARC-L1 Wide Forest Station",
                           {{Kind::Flask, L"Refinery order"}, {Kind::Pin, L"ARC-L1 Wide Forest Station"}}) &&
                        is("Insurance claim \xC2\xB7 Anvil F7C-M Super Hornet Mk II",
                           {{Kind::Shield, L"Insurance claim"}, {Kind::Ship, L"Anvil F7C-M Super Hornet Mk II"}});
    const bool others = is("Bought 30 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 141 each",
                           {{Kind::Cart, L"Bought 30 \u00D7 P8-ARM Rifle Magazine (30 cap)"}, {Kind::Coin, L"141 each"}}) &&
                        is("Contract: Haul \xC2\xB7 Two Stops", {{Kind::Document, L"Contract: Haul \u00B7 Two Stops"}}) &&
                        is("Fuel and repair", {{Kind::Document, L"Fuel and repair"}}) &&
                        is("Sold P4-AR Rifle", {{Kind::Cube, L"Sold P4-AR Rifle"}});
    allPassed &= check(places && others,
                       "Wallet page: what made a change as facts - a sale and a refinery order with their place, a claim "
                       "with its ship, a buy with the price of each, a contract's title whole with its dots");

    const auto rooms = [](float room) { return MinerGUI::walletFactRooms({100.0f, 100.0f}, 16.0f, room, 60.0f); };
    const bool fit = rooms(216.0f) == std::vector<float>{100.0f, 100.0f};
    const bool firstGives = rooms(196.0f) == std::vector<float>{80.0f, 100.0f};
    const bool thenSecond = rooms(150.0f) == std::vector<float>{60.0f, 74.0f};
    allPassed &= check(fit && firstGives && thenSecond,
                       "Wallet page: facts too wide for their row - the first gives way first, down to its least, then "
                       "the next");

    const bool beside = !MinerGUI::walletChangeWraps(200.0f, 212.0f, 428.0f, 16.0f);
    const bool under = MinerGUI::walletChangeWraps(200.0f, 213.0f, 428.0f, 16.0f);
    allPassed &= check(beside && under,
                       "Wallet page: the day's change takes a line of its own where it would come closer to the balance "
                       "than the gap between them");
}

// A sale in LIVE's wallet that waits for its check has UEX's prices fetched, under the Ore Finder's rules
// (walletWantsUexPrices), and gets its check once young ones come - its session's alone. Prices and balances made up.
void checkWalletSaleFetch(bool& allPassed) {
    using namespace SCMiner;
    namespace fs = std::filesystem;
    const std::string live = AppPaths::fileChannel("LIVE"), ptu = AppPaths::fileChannel("PTU");
    const long long OLD = UEX_PRICES_MINUTES * 60;
    const bool wants = walletWantsUexPrices(live, true, -1, true) && walletWantsUexPrices(live, true, OLD, true);
    const bool young = !walletWantsUexPrices(live, true, OLD - 1, true) && !walletWantsUexPrices(live, true, 0, true);
    const bool others = !walletWantsUexPrices(ptu, true, -1, true) && !walletWantsUexPrices(live, true, -1, false) &&
                        !walletWantsUexPrices(live, false, -1, true);
    allPassed &= check(wants && young && others,
                       "Wallet: a sale waiting for its check in LIVE's wallet has UEX's prices fetched where there are "
                       "none or they are half an hour old - not for PTU's, not while younger ones are there, not with "
                       "UEX off, not with no sale waiting");

    // UEX's prices as they come once fetched: one station's
    const long long now = 1797711245;
    UexPrices prices;
    {
        const std::string terminals =
            "{\"status\":\"ok\",\"data\":[{\"id\":1,\"star_system_name\":\"Stanton\",\"space_station_name\":"
            "\"ARC-L1 Wide Forest Station\",\"nickname\":\"ARC-L1\"}]}";
        std::string why;
        prices.read(uexSellAnswer({{1, "ARC-L1", "Gold", 9600}, {1, "ARC-L1", "Quantainium", 8940}}, now - 86400),
                    terminals, now, why);
    }
    // a gold sale in an earlier session and a quantainium sale in the open one, both labelled before the prices came
    const auto sale = [](const char* stamp, const char* resource, double scu, double total) {
        Trade t;
        t.stamp = stamp;
        t.sold = true;
        t.resource = resource;
        t.scu = scu;
        t.total = total;
        t.place = "ARC-L1 Wide Forest Station";
        return t;
    };
    const char* GOLD = "21825507-7923-4683-9bf3-9cfe316940e3";
    const char* QUANTAINIUM = "bde5a2c8-2ef4-46ac-9403-2fcb79e4016c";
    const std::vector<Trade> trades = {sale("2026-12-18T20:10:00.000", GOLD, 2, 18400),
                                       sale("2026-12-19T19:31:59.000", QUANTAINIUM, 35, 312880)};
    const long long goldAt = TradeBook::millisOf("2026-12-18T20:10:00.000") / 1000 + 1;
    const long long quantAt = TradeBook::millisOf("2026-12-19T19:31:59.000") / 1000 + 1;
    const long long GAME = 1797600000;
    const TempFolder temp("wallet_sale_fetch");
    const fs::path file = temp.path() / "wallet.txt";
    Wallet w(file);
    bool made = w.seen(400000, goldAt - 600, GAME) && w.seen(418400, goldAt, GAME) &&
                w.label(goldAt, "Sold 2 SCU Gold \xC2\xB7 ARC-L1 Wide Forest Station");
    made &= w.seen(500000, quantAt - 600, GAME + 1) && w.seen(812880, quantAt, GAME + 1) &&
            w.label(quantAt, "Sold 35 SCU Quantainium \xC2\xB7 ARC-L1 Wide Forest Station");
    // what WalletService does: the waiting sales found, then held against the prices on each update
    std::vector<long long> waiting = salesUnchecked(w, trades);
    const std::vector<long long> found = waiting;
    const bool notYet = !checkSalesWaiting(w, waiting, trades, prices, OLD);   // only half an hour old ones there
    const bool waited = std::count(waiting.begin(), waiting.end(), quantAt) == 1;
    const bool arrived = checkSalesWaiting(w, waiting, trades, prices, 60);
    const bool emptied = waiting.empty();
    const bool second = checkSalesWaiting(w, waiting, trades, prices, 60) || !salesUnchecked(w, trades).empty();
    const std::string text = readFile(file);
    const auto lines = [&text](long long at) {
        const std::string mark = "\nP " + std::to_string(at) + " ";
        int n = 0;
        for (size_t p = text.find(mark); p != std::string::npos; p = text.find(mark, p + 1)) n++;
        return n;
    };
    Wallet again(file);
    again.load();
    const bool loaded = again.sessions().size() == 2 && again.sessions()[0].changes.size() == 1 &&
                        again.sessions()[1].changes.size() == 1;
    const SaleCheck want = checkSale(trades[1], prices);
    const bool keptRight = loaded && want.known() && again.sessions()[1].changes[0].sale.under == want.under &&
                           again.sessions()[1].changes[0].sale.terminal == want.terminal;
    const bool waitedFor = std::count(found.begin(), found.end(), quantAt) == 1 && notYet && waited;
    allPassed &= check(made && waitedFor && arrived && emptied && !second && lines(quantAt) == 1 && keptRight,
                       "Wallet: a sale labelled before UEX's prices came gets its check once they come, exactly once - "
                       "not from prices half an hour old, and the next update writes no second line");
    allPassed &= check(made && loaded && std::count(found.begin(), found.end(), goldAt) == 0 && lines(goldAt) == 0 &&
                           !again.sessions()[0].changes[0].sale.known(),
                       "Wallet: a sale of an earlier session stays without a check when UEX's prices come - only the "
                       "open session's sales wait for theirs");
}

}  // namespace selftest_detail
