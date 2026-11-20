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
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "SelfTestSupport.h"
#include "TelemetryFeed.h"
#include "Wallet.h"

#include <atomic>
#include <chrono>
#include <thread>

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
    }

    // ---- the stream from a server on this machine: up, read, gone ----
    {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
        using Sock = SOCKET;
        const Sock NONE = INVALID_SOCKET;
        const auto shut = [](Sock s) { closesocket(s); };
#else
        using Sock = int;
        const Sock NONE = -1;
        const auto shut = [](Sock s) { ::close(s); };
#endif
        const Sock server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in at{};
        at.sin_family = AF_INET;
        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof(at);
        const bool listening = server != NONE && bind(server, reinterpret_cast<sockaddr*>(&at), sizeof(at)) == 0 &&
                               listen(server, 1) == 0 && getsockname(server, reinterpret_cast<sockaddr*>(&at), &size) == 0;
        std::atomic<bool> asked{false};
        std::thread game([&] {
            if (!listening) return;
            const Sock c = accept(server, nullptr, nullptr);
            if (c == NONE) return;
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
        T::Feed feed(listening ? (int)ntohs(at.sin_port) : 1);
        feed.start();
        T::Feed::State seen;
        bool up = false, down = false;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(6);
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
        if (server != NONE) shut(server);
        allPassed &= check(listening && asked && up && seen.messages >= 1 && seen.last.vehicleClass == "ANVL_Terrapin_Medic" &&
                               down,
                           "Game Telemetry's stream: Bedrock's own client reads a server's stream on this machine, and "
                           "sees it go");
        allPassed &= check(stopped < std::chrono::seconds(2),
                           "Game Telemetry's stream: its thread ends at once when Bedrock closes, waiting to try again");
    }
}

void checkWallet(bool& allPassed) {
    using SCMiner::Wallet;
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "bedrock_selftest_wallet";
    fs::remove_all(root, ec);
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
        const fs::path odd = root / "odd.txt";
        {
            std::ofstream out(odd, std::ios::binary);
            out << "C 5 10\r\nS 0 100 5000\r\nC x\r\nC 160 5200\r\nE 200\r\n";
        }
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
    fs::remove_all(root, ec);
}

}  // namespace selftest_detail
