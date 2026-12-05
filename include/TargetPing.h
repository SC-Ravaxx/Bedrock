#pragma once
// The ping for a target ore: when one is due (a rule, its state in a small
// struct, the time passed in), the ping itself as a WAV in memory, its line
// in region_config.txt and playing it (TargetPingSound.cpp). The rule knows
// nothing of the scan: it is told what is on view, by a key.
#include <array>
#include <string>
#include <vector>

namespace SCMiner::TargetPing {

// ---- the rule ----

// A target not on view for longer than this has gone, and pings again when
// it is back. Measured on two scan logs (178 accepted readings, 15 runs of a
// value): a marker on screen is read up to four times a second, a run has
// silences of up to 7 s and one of 29 s.
inline constexpr double GONE_SECONDS = 45.0;
// Targets kept in mind at once: twice the most values the logs show within
// GONE_SECONDS
inline constexpr int REMEMBERED = 8;

// The targets lately on view
struct Heard {
    struct Mark {
        long long key = 0;
        double seen = 0.0;   // when it was last on view
        bool held = false;
    };
    std::array<Mark, REMEMBERED> marks{};
};

// A target is on view at `now`, in seconds of a clock that only goes
// forward: whether to ping for it. Once when it comes on view; not while it
// stays, nor when it is back within GONE_SECONDS; again once it had gone.
// `key` tells one target from another - the scan's signature.
bool onView(Heard& heard, long long key, double now);

// ---- the ping ----

inline constexpr int SAMPLE_RATE = 44100;       // mono, 16 bits
inline constexpr double PING_SECONDS = 0.2;
inline constexpr double PING_HERTZ = 1320.0;
inline constexpr double PING_LEVEL = 0.3;       // of full scale, before the decay
inline constexpr double PING_DECAY_SECONDS = 0.045;   // to 1/e
inline constexpr double PING_RISE_SECONDS = 0.004;    // eased in from nothing
inline constexpr double PING_FALL_SECONDS = 0.015;    // ...and out to nothing at the end
inline constexpr int WAV_HEADER_BYTES = 44;

// A sine eased in, dying away fast and eased out to nothing, as a WAV file's
// bytes
std::vector<unsigned char> makeWav();
// ...made once and kept as long as the program runs: a player may still read
// them when the program ends
const std::vector<unsigned char>& wav();

// ---- region_config.txt ----

// "targetping=1": the Settings' box ticked. No such line: off.
std::string configLine(bool on);
bool readConfigLine(const std::string& line, bool& on);

// ---- playing (TargetPingSound.cpp) ----

// Plays the ping without waiting for it; one asked for while another still
// sounds is dropped. False where nothing could be started to play it.
bool play();

// Linux's players, in the order they are tried: PulseAudio's first - it
// plays through PipeWire too, where pw-play alone can wait for ever on a
// system that has PipeWire for the screen and PulseAudio for the sound
inline constexpr const char* const PLAYERS[] = {"paplay", "pw-play", "aplay"};
// A library path (LD_LIBRARY_PATH) without the folders of an AppImage
// mounted at appDir: the system's player is to load the system's libraries
std::string outsideAppDir(const std::string& libraryPath, const std::string& appDir);
// What a player is started with: this program's own environment ("NAME=
// value" each), the library path as outsideAppDir leaves it by APPDIR - gone
// where nothing is left of it
std::vector<std::string> playerEnvironment(const std::vector<std::string>& own);
#ifndef _WIN32
// Those of PLAYERS that the folders of `path` (as PATH lists them) hold to
// be run, in PLAYERS' order
std::vector<std::string> findPlayers(const std::string& path);
// Runs `program` with the ping as its one argument - a file in memory - and
// waits for it to end: what it ended with, -1 where it did not start
int runPlayer(const std::string& program, const std::vector<std::string>& environment);
#endif

}  // namespace SCMiner::TargetPing
