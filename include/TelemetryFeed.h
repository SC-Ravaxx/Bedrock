#pragma once
// Star Citizen's Game Telemetry, read by Bedrock (5.0 on). While the option
// is on (GameTelemetry.h) the game serves it at 127.0.0.1:2942: gRPC over
// HTTP/2 without TLS, a message about every 50 ms. Bedrock asks for the
// stream with a client of its own - sockets, no gRPC library - and reads the
// few fields it uses out of each message: the player's aUEC, their seat and
// role, the seat's operator mode, the ship.
//
// What the game sends, and what it does not (nothing of mining: no laser, no
// scan, no rock), is in the notes of 20 Nov 2026 (5.0 PTU 13238477).
//
// Since 5.0 PTU 13359551 the game takes a call only with the passphrase it
// keeps in its settings (GameTelemetry::passphrase), sent as
// "authorization: Bearer <passphrase>"; without it the call ends at once.
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace SCMiner {
namespace Telemetry {

constexpr int PORT = 2942;
// A stream that is not up is tried again this often
constexpr int AGAIN_MS = 3000;
// The seat's operator modes Bedrock asks about (ActorOperatorMode, 5.0 PTU
// 13284307 on); 0 is none sent
constexpr int MODE_TURRET = 4, MODE_SCANNING = 6, MODE_MINING = 7;
// ...and the game's states without a HUD (GameState, the same builds on): the
// main menu and a loading screen; 3 is in the game, 0 none sent
constexpr int GAME_FRONT_END = 1, GAME_LOADING = 2;

// What a message of the stream says, of what Bedrock uses
struct Frame {
    bool actor = false;          // the player is in it
    long long uec = 0;           // their aUEC (0: none sent)
    std::string seat;            // the seat they sit in, "" on foot
    int role = 0;                // 1 pilot, 2 gunner, 3 crew
    int locomotion = 0;          // 1 on foot, 2 EVA, 3 seated
    std::string vehicleClass;    // the ship's class (MISC_Prospector), "" none
    std::string vehicleName;     // ...and its own name, with its number
    std::vector<int> events;     // 1 spawn, 2 dead, 3 seat taken, 4 seat left, 5 respawn, 6 downed
    int operatorMode = 0;        // the seat's mode: 2 flight, 4 turret, 6 scanning, 7 mining, ...; 0 none sent
    int gameState = 0;           // the game's: 1 the main menu, 2 loading, 3 in the game; 0 none sent
};
// A message's bytes read (protobuf, TelemetryStreamResponse); false where
// they are not one
bool decode(const std::string& message, Frame& out);

// ---- HTTP/2, as much as the stream needs ----
// A frame: its type, flags, stream and payload
std::string frameOf(int type, int flags, unsigned stream, const std::string& payload = std::string());
// The connection's start and the call: the preface, settings, the call's
// headers - the passphrase among them, where there is one - and its one
// empty message
std::string opening(const std::string& authority, const std::string& passphrase = std::string());
// What arrives, taken apart as it comes: the messages of the call's DATA put
// together however they are cut, and what is owed in answer - settings and
// pings acknowledged, the window given back for what was read
class Reader {
public:
    // Bytes in. False once the stream is over (`why` says how).
    bool take(const char* data, size_t size);
    std::vector<std::string> messages;   // whole messages, for the caller to take
    std::string reply;                   // bytes owed to the game, for the caller to send
    std::string why;

private:
    std::string buffer_, data_;
    bool over_ = false;
};

// The stream, on a thread of its own: up while the game serves it, tried
// again every few seconds while it does not
class Feed {
public:
    struct State {
        bool connected = false;      // messages are coming
        long long messages = 0;      // read since the start
        long long connectedAt = 0;   // Unix seconds the stream came up
        Frame last;                  // the newest message
        std::vector<int> events;     // the events since the last look
        // The game ended the last call before a message - as it does without
        // its passphrase, or with an old one -, and the passphrase that call
        // sent ("" none). A call that finds no game - it closed - clears both.
        bool turnedDown = false;
        std::string turnedDownWith;
    };
    explicit Feed(int port = PORT, int againMs = AGAIN_MS);
    ~Feed();
    Feed(const Feed&) = delete;
    Feed& operator=(const Feed&) = delete;
    void start();
    void stop();
    // How it stands, and the events gathered since the last look
    State look();
    // The game's passphrase, sent from the next call on; "" none
    void setPassphrase(const std::string& passphrase);

private:
    void run();
    bool pause(int ms);   // false: stopping
    int port_;
    int againMs_;
    std::string passphrase_;
    std::thread thread_;
    std::atomic<bool> stopping_{false};
    std::mutex mutex_;
    std::condition_variable wake_;
    State state_;
};

// Whether the game's Game Telemetry server came up, as its log says when the
// game starts (5.0 PTU, 21 Nov 2026):
//   <..> [Notice] <GameTelemetry> Local services server is running on 127.0.0.1:2942 [..]
// or, the port held by another program or kept by Windows for itself (a
// range Windows excludes, as for Hyper-V):
//   <..> [Error] <Service Startup Failed> gRPC service server failed to start. The listening
//   port might already be used by another process. Startup arguments: [Team_OnlineTech][gRPC]
//   <..>    Endpoint '127.0.0.1:2942' Secured: False
// A new log ("Log started on": the game started again) begins anew.
class Startup {
public:
    // A line of the live log
    void line(std::string_view text);
    // The port the server could not open; 0 it did, or nothing said so
    int refusedPort() const { return refused_; }

private:
    int refused_ = 0;
    bool endpointNext_ = false;   // the line after the failure names the port
};

}  // namespace Telemetry
}  // namespace SCMiner
