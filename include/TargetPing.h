#pragma once
// The ping for a target ore: when one is due (a rule, its state in a small
// struct, the time passed in), the ping itself as a WAV in memory, its line
// in region_config.txt and playing it (TargetPingSound.cpp). The rule knows
// nothing of the scan: it is told what is on view, by a key.
#include <array>
#include <cstddef>
#include <filesystem>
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

// ---- an own sound instead of the ping ----

// The longest own sound taken. One still sounding drops the next: with every
// value of the scan logs a target, two pings come 1 s apart once and 9 s or
// more every other time.
inline constexpr double SOUND_SECONDS_MOST = 5.0;
// ...and how much of a file is read at most: 5 s in the largest form taken
// (192 kHz, stereo, 32 bits) are 7,680,000 bytes, the rest is room for the
// header and what else a file carries
inline constexpr std::size_t SOUND_BYTES_MOST = 8 * 1024 * 1024;
// A WAV's rates taken, and the most kept: above it the samples are brought
// down by a whole factor (96 kHz to 48, 88.2 to 44.1, 192 to 48)
inline constexpr unsigned SOUND_RATE_LEAST = 8000;
inline constexpr unsigned SOUND_RATE_MOST = 192000;
inline constexpr unsigned SOUND_RATE_KEPT = 48000;
// An MP3 made from a sound of SOUND_SECONDS_MOST holds more than that: its
// encoder writes an Info frame of silence first (LAME, and ffmpeg through
// it), delays the sound by 576 samples, and pads the end to a whole frame
// and one more - LAME 3.97 put 206,240 samples into 182 frames, 2.97 frames
// more. Four frames more are taken: 0.10 s at 44.1 kHz, 0.29 s at 8 kHz.
inline constexpr int MP3_SLACK_FRAMES = 4;
// ...the longest MP3 taken at a rate, in seconds: 1152 samples a frame from
// 32 kHz up (MPEG 1), 576 below
inline double mp3SecondsMost(int rate) {
    return SOUND_SECONDS_MOST + MP3_SLACK_FRAMES * (rate >= 32000 ? 1152.0 : 576.0) / rate;
}
// The file's one name in Bedrock's data folder
inline constexpr const char* SOUND_FILE = "target_sound.wav";

enum class SoundFault { None, NotSound, TooLong };
struct Sound {
    SoundFault fault = SoundFault::NotSound;
    double seconds = 0.0;
    // the sound as a WAV of Bedrock's own making: a plain header, PCM of 8
    // or 16 bits, the samples and nothing else of the file
    std::vector<unsigned char> wav;
    std::string name;   // the name kept with it (UTF-8); none in a player's own file
};
// A file's bytes looked at before anything is played from them: a WAV with
// plain samples (PCM of 8, 16, 24 or 32 bits or floats of 32 - all but 8
// bits are brought to 16 -, one or two channels, 8 to 192 kHz - over 48
// brought down, SOUND_RATE_KEPT) or an MP3 (mp3Sound), whole,
// SOUND_SECONDS_MOST long at most (an MP3 mp3SecondsMost). Anything else is a fault, whatever the
// bytes are: nothing is read past their end. A file read up to
// SOUND_BYTES_MOST + 1 bytes is enough.
Sound checkSound(const std::vector<unsigned char>& bytes);
// The bytes an ID3v2 tag takes at a file's start, told from its first ten
// (`have` of them there); 0 where there is none
std::size_t id3Bytes(const unsigned char* start, std::size_t have);
// An MP3's frames (MPEG 1, 2 and 2.5, Layer III), found by their headers
// alone before anything is decoded: from the first frame - at the start, or
// behind an ID3v2 tag - one after the other, all of one rate and channel
// count, to the last that is whole. What follows them is not looked at (a
// tag at the end). `cutOff`: the last frame's bytes end before the frame.
struct Mp3Frames {
    bool found = false;        // two frames at least
    bool cutOff = false;
    std::size_t first = 0;     // where the frames begin
    std::size_t end = 0;       // ...and where the last whole one ends
    int frames = 0, rate = 0, channels = 0;
    double seconds = 0.0;      // frames times their samples, by the rate
};
Mp3Frames mp3Frames(const std::vector<unsigned char>& bytes);
// ...and the MP3 decoded to 16-bit samples (SoundMp3.cpp, with dr_mp3):
// only frames mp3Frames found are handed to the decoder, none where the
// count is over mp3SecondsMost or the last is cut off
Sound mp3Sound(const std::vector<unsigned char>& bytes);
// A WAV file's 44 bytes before its samples, PCM: put at the end of `out`
void wavHeader(std::vector<unsigned char>& out, unsigned channels, unsigned rate, unsigned bits, unsigned dataBytes);
// A file's name as it is shown and kept: no folder, no control character,
// 80 bytes of UTF-8 at most
std::string soundName(const std::string& fileName);
// The file as Bedrock keeps it: the sound's wav with its name in it (a LIST
// chunk), which checkSound reads back
std::vector<unsigned char> soundToKeep(const Sound& sound);
// A player's file taken: at most SOUND_BYTES_MOST + 1 bytes of it read -
// from behind an ID3v2 tag, whose cover picture is no sound - and checked;
// with no fault it is written to `keep` (soundToKeep, the name the file's
// own) - under another name first, so that no half copy ever stands there.
// With a fault `keep` is left as it is. Anything but a plain file is a fault.
Sound takeSound(const std::filesystem::path& file, const std::filesystem::path& keep);
// ...and the file kept, read and checked as a player's is
Sound keptSound(const std::filesystem::path& keep);

// ---- region_config.txt ----

// "targetping=1": the Settings' box ticked. No such line: off.
std::string configLine(bool on);
bool readConfigLine(const std::string& line, bool& on);

// ---- playing (TargetPingSound.cpp) ----

// Plays the ping - or the own sound set - without waiting for it; one asked
// for while another still sounds is dropped. False where nothing could be
// started to play it.
bool play();
// What play() plays from here on: an own sound's wav (checkSound), or with
// none the ping again
void setSound(const std::vector<unsigned char>& wav);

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
// Runs `program` with the sound as its one argument - a file in memory - and
// waits for it to end: what it ended with, -1 where it did not start
int runPlayer(const std::string& program, const std::vector<std::string>& environment,
              const std::vector<unsigned char>& sound);
#endif

}  // namespace SCMiner::TargetPing
