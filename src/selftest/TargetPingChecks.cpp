// The self-test of the ping for a target ore (TargetPing.h): the rule for
// when one is due, the WAV's bytes, the line in region_config.txt, an own
// sound file checked and taken - made-up WAVs and MP3 frames - and what a
// Linux player is started with, there with a stand-in that only writes down
// how it was called. Nothing here plays.
#include "SelfTestSupport.h"
#include "TargetPing.h"
#include "DebugZip.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace {

// A WAV's little-endian fields: 16 and 32 bits at a byte, and its i-th 16-bit
// sample after the header
unsigned le16(const std::vector<unsigned char>& bytes, std::size_t at) {
    return (unsigned)bytes[at] | ((unsigned)bytes[at + 1] << 8);
}

unsigned le32(const std::vector<unsigned char>& bytes, std::size_t at) {
    return le16(bytes, at) | (le16(bytes, at + 2) << 16);
}

int sampleOf(const std::vector<unsigned char>& wav, std::size_t i) {
    return (int)(short)le16(wav, (std::size_t)SCMiner::TargetPing::WAV_HEADER_BYTES + 2 * i);
}

}  // namespace

namespace selftest_detail {

void checkTargetPing(bool& allPassed) {
    namespace P = SCMiner::TargetPing;
    // ---- the rule: made-up readings, the time passed in ----
    {
        // a marker read four times a second for a minute
        P::Heard heard;
        const bool first = P::onView(heard, 3900, 100.0);
        int more = 0;
        for (int i = 1; i < 240; i++) more += P::onView(heard, 3900, 100.0 + i * 0.25) ? 1 : 0;
        allPassed &= check(first && more == 0,
                           "target ping: one ping when a target comes on view, none while it stays (240 readings in a "
                           "minute)");
    }
    {
        // silences as the scan logs have them inside one run of a value - 7 s,
        // 29 s - and one right at the limit; then really gone
        P::Heard heard;
        const bool came = P::onView(heard, 1912, 0.0);
        const bool back7 = P::onView(heard, 1912, 7.0);
        const bool back29 = P::onView(heard, 1912, 36.0);
        const bool atLimit = P::onView(heard, 1912, 36.0 + P::GONE_SECONDS);
        const bool gone = P::onView(heard, 1912, 36.0 + 2 * P::GONE_SECONDS + 0.5);
        const bool stays = P::onView(heard, 1912, 36.0 + 2 * P::GONE_SECONDS + 0.8);
        allPassed &= check(came && !back7 && !back29 && !atLimit && gone && !stays,
                           "target ping: lost for 7 s, 29 s or 45 s and back, no ping; gone for longer, a ping again");
    }
    {
        // two markers taken in turn: each pings once, neither again while the
        // other is read between; each for itself once it had gone
        P::Heard heard;
        const bool a = P::onView(heard, 21450, 0.0), b = P::onView(heard, 26400, 1.0);
        const bool aBack = P::onView(heard, 21450, 2.0), bBack = P::onView(heard, 26400, 3.0);
        const bool aLate = P::onView(heard, 21450, 40.0);    // 38 s after its last reading
        const bool bGone = P::onView(heard, 26400, 50.0);    // 47 s after its last
        const bool aStill = P::onView(heard, 21450, 60.0);
        allPassed &= check(a && b && !aBack && !bBack && !aLate && bGone && !aStill,
                           "target ping: another signature pings, the first one back within the time does not; each "
                           "is gone by its own last reading");
    }
    {
        // more targets than are kept in mind: the one seen longest ago makes room
        P::Heard heard;
        int pings = 0;
        for (int k = 1; k <= P::REMEMBERED + 1; k++) pings += P::onView(heard, 1000 + k, (double)k) ? 1 : 0;
        int again = 0;
        for (int k = 2; k <= P::REMEMBERED + 1; k++) again += P::onView(heard, 1000 + k, 20.0 + k) ? 1 : 0;
        const bool forgotten = P::onView(heard, 1001, 40.0);
        allPassed &= check(pings == P::REMEMBERED + 1 && again == 0 && forgotten,
                           "target ping: nine targets in turn ping once each, the eight kept in mind not again; the one "
                           "that made room pings when it is back");
    }
    // ---- the ping: a WAV in memory ----
    {
        const std::vector<unsigned char> wav = P::makeWav();
        const auto u16 = [&](size_t at) { return le16(wav, at); };
        const auto u32 = [&](size_t at) { return le32(wav, at); };
        const auto word = [&](size_t at, const char* four) { return std::memcmp(wav.data() + at, four, 4) == 0; };
        const bool whole = wav.size() > (size_t)P::WAV_HEADER_BYTES && (wav.size() - P::WAV_HEADER_BYTES) % 2 == 0;
        const size_t count = whole ? (wav.size() - P::WAV_HEADER_BYTES) / 2 : 0;
        allPassed &= check(whole && word(0, "RIFF") && u32(4) == wav.size() - 8 && word(8, "WAVE") && word(12, "fmt ") &&
                               u32(16) == 16 && u16(20) == 1 && u16(22) == 1 && u32(24) == (unsigned)P::SAMPLE_RATE &&
                               u32(28) == (unsigned)P::SAMPLE_RATE * 2 && u16(32) == 2 && u16(34) == 16 &&
                               word(36, "data") && u32(40) == count * 2,
                           "target ping: the bytes are a WAV file - RIFF and WAVE, PCM, mono, 44100 Hz, 16 bits, the "
                           "sizes its header names are the sizes it has");
        const double seconds = (double)count / P::SAMPLE_RATE;
        allPassed &= check(seconds >= 0.15 && seconds <= 0.25 && P::wav() == wav,
                           "target ping: " + std::to_string((int)std::lround(seconds * 1000)) +
                               " ms long (0.15 to 0.25 s), and the bytes kept for playing are the same");
        std::vector<int> s(count);
        for (size_t i = 0; i < count; i++) s[i] = sampleOf(wav, i);
        int peak = 0, step = 0, tail = 0;
        for (size_t i = 0; i < count; i++) {
            peak = (std::max)(peak, std::abs(s[i]));
            if (i + 1 < count) step = (std::max)(step, std::abs(s[i + 1] - s[i]));
            if (i + 10 >= count) tail = (std::max)(tail, std::abs(s[i]));
        }
        // the largest step a sine of this pitch and peak takes by itself
        const double own = peak * 2.0 * 3.14159265358979 * P::PING_HERTZ / P::SAMPLE_RATE;
        allPassed &= check(count > 20 && peak >= 0.2 * 32767 && peak <= 0.3 * 32767 && s[0] == 0 &&
                               std::abs(s[1]) <= peak / 100 && std::abs(s[count - 1]) <= 1 && tail <= peak / 100 &&
                               step <= own * 1.1 + 2,
                           "target ping: well below full scale (peak " + std::to_string(peak) +
                               " of 32767), it starts and ends at nothing and takes no step a sine of its pitch would "
                               "not take - no click");
        // the pitch by the rises through zero in the first half, the decay by
        // the last quarter against the first
        std::vector<size_t> rises;
        for (size_t i = 0; i + 1 < count / 2; i++) {
            if (s[i] < 0 && s[i + 1] >= 0) rises.push_back(i);
        }
        const double hertz = rises.size() > 1 ? (double)(rises.size() - 1) * P::SAMPLE_RATE / (double)(rises.back() - rises.front())
                                              : 0.0;
        long long early = 0, late = 0;
        for (size_t i = 0; i < count / 4; i++) {
            early += std::abs(s[i]);
            late += std::abs(s[count - 1 - i]);
        }
        allPassed &= check(std::abs(hertz - P::PING_HERTZ) <= P::PING_HERTZ * 0.01 && early > 0 && late * 10 < early,
                           "target ping: a tone of " + std::to_string((int)std::lround(hertz)) +
                               " Hz that dies away fast - its last quarter under a tenth of its first");
    }
    // ---- its line in region_config.txt ----
    [&] {
        const TempFolder temp("targetping");
        const std::filesystem::path& folder = temp.made();
        const std::filesystem::path file = folder / "region_config.txt";
        bool ok = P::configLine(true) == "targetping=1" && P::configLine(false) == "targetping=0";
        // written as the app writes the file, read back as it reads it; and a
        // file of before the box has no such line: off
        for (int was = 0; was <= 2; was++) {
            std::vector<std::string> written = {"sharerocks=1"};
            if (was < 2) written.push_back(P::configLine(was == 1));
            written.push_back("uex=1");
            bool on = false;
            const int lines = readBackConfig(file, written, P::readConfigLine, on);
            ok &= lines == (was < 2 ? 1 : 0) && on == (was == 1);
        }
        bool on = false, kept = true;
        ok &= P::readConfigLine("targetping=1\r", on) && on;
        ok &= P::readConfigLine("targetping=yes", on) && !on;
        ok &= !P::readConfigLine("sharerocks=0", kept) && kept && !P::readConfigLine("targetpings=1", kept);
        allPassed &= check(ok, "target ping: the box survives a save and a load of region_config.txt - targetping=1 on, "
                               "0 off, no line off - and no other key is taken for it");
    }();
    // ---- a Linux player's library path: the AppImage's own folders out of it ----
    {
        const std::string app = "/tmp/.mount_BedrocAbCdEf";
        const std::vector<std::string> own = {"PATH=/usr/bin", "APPDIR=" + app,
                                              "LD_LIBRARY_PATH=" + app + "/usr/lib:/opt/own/lib:" + app, "HOME=/home/miner"};
        const std::vector<std::string> given = P::playerEnvironment(own);
        const std::vector<std::string> allGone =
                P::playerEnvironment({"APPDIR=" + app + "/", "LD_LIBRARY_PATH=" + app + "/usr/lib", "HOME=/home/miner"});
        const std::vector<std::string> noApp = {"LD_LIBRARY_PATH=/opt/own/lib", "HOME=/home/miner"};
        allPassed &= check(P::outsideAppDir(app + "/usr/lib:/usr/lib/x86_64-linux-gnu:" + app + "2/lib", app) ==
                                   "/usr/lib/x86_64-linux-gnu:" + app + "2/lib" &&
                               P::outsideAppDir("/opt/own/lib", "") == "/opt/own/lib" &&
                               given == std::vector<std::string>{"PATH=/usr/bin", "APPDIR=" + app,
                                                                 "LD_LIBRARY_PATH=/opt/own/lib", "HOME=/home/miner"} &&
                               allGone == std::vector<std::string>{"APPDIR=" + app + "/", "HOME=/home/miner"} &&
                               P::playerEnvironment(noApp) == noApp,
                           "target ping: a player on Linux is started without the AppImage's own folders in its "
                           "library path, with everything else as Bedrock has it");
    }
    // ---- an own sound in the ping's place: a file's bytes looked at before anything is played ----
    // a made-up WAV: PCM by default, `frames` frames of a ramp
    const auto le = [](std::vector<unsigned char>& out, unsigned long long v, int bytes) {
        for (int k = 0; k < bytes; k++) out.push_back((unsigned char)((v >> (8 * k)) & 0xFF));
    };
    const auto chunk = [&](std::vector<unsigned char>& out, const char* id, const std::vector<unsigned char>& body) {
        out.insert(out.end(), id, id + 4);
        le(out, body.size(), 4);
        out.insert(out.end(), body.begin(), body.end());
        if (body.size() & 1) out.push_back(0);
    };
    const auto ramp = [](std::size_t bytes) {
        std::vector<unsigned char> out(bytes);
        for (std::size_t i = 0; i < bytes; i++) out[i] = (unsigned char)((i * 37 + 11) & 0xFF);
        return out;
    };
    const auto form = [&](unsigned kind, unsigned channels, unsigned rate, unsigned bits, unsigned inner = 0) {
        std::vector<unsigned char> out;
        le(out, kind, 2);
        le(out, channels, 2);
        le(out, rate, 4);
        le(out, (unsigned long long)rate * channels * bits / 8, 4);
        le(out, channels * bits / 8, 2);
        le(out, bits, 2);
        if (kind == 0xFFFE) {   // the long form: the samples' kind further in
            le(out, 22, 2);
            le(out, bits, 2);
            le(out, 0, 4);
            le(out, inner, 2);
            const unsigned char rest[14] = {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};
            out.insert(out.end(), rest, rest + 14);
        }
        return out;
    };
    const auto riff = [&](const std::vector<unsigned char>& chunks) {
        std::vector<unsigned char> out = {'R', 'I', 'F', 'F'};
        le(out, chunks.size() + 4, 4);
        out.insert(out.end(), {'W', 'A', 'V', 'E'});
        out.insert(out.end(), chunks.begin(), chunks.end());
        return out;
    };
    const auto wavOf = [&](unsigned kind, unsigned channels, unsigned rate, unsigned bits, std::size_t frames,
                           unsigned inner = 0) {
        std::vector<unsigned char> chunks;
        chunk(chunks, "fmt ", form(kind, channels, rate, bits, inner));
        chunk(chunks, "data", ramp(frames * channels * bits / 8));
        return riff(chunks);
    };
    using Fault = P::SoundFault;
    {
        const std::vector<unsigned char> plain = wavOf(1, 1, 22050, 16, 11025), bytes8 = wavOf(1, 2, 8000, 8, 400);
        const P::Sound a = P::checkSound(plain), b = P::checkSound(bytes8);
        // 24 and 32 bits come down to their top 16
        const std::vector<unsigned char> deep = wavOf(1, 2, 48000, 24, 100), deeper = wavOf(1, 1, 44100, 32, 100);
        const P::Sound c = P::checkSound(deep), d = P::checkSound(deeper);
        bool top = c.fault == Fault::None && d.fault == Fault::None && c.wav == P::checkSound(c.wav).wav &&
                   c.wav.size() == 44 + 100 * 2 * 2 && d.wav.size() == 44 + 100 * 2 && c.wav[22] == 2 && c.wav[34] == 16 &&
                   d.wav[34] == 16;
        for (std::size_t i = 0; top && i < 200; i++) top = c.wav[44 + 2 * i] == deep[44 + 3 * i + 1] && c.wav[45 + 2 * i] == deep[44 + 3 * i + 2];
        for (std::size_t i = 0; top && i < 100; i++) top = d.wav[44 + 2 * i] == deeper[44 + 4 * i + 2] && d.wav[45 + 2 * i] == deeper[44 + 4 * i + 3];
        // the long form of the header, other chunks before the samples (one of odd length), a second data chunk
        std::vector<unsigned char> chunks;
        chunk(chunks, "fmt ", form(0xFFFE, 2, 44100, 16, 1));
        chunk(chunks, "LIST", {'I', 'N', 'F', 'O', 'I', 'S', 'F', 'T', 3, 0, 0, 0, 'a', 'b', 'c', 0});
        chunk(chunks, "junk", {1, 2, 3});
        chunk(chunks, "data", ramp(400));
        chunk(chunks, "data", ramp(80));
        const P::Sound e = P::checkSound(riff(chunks));
        const P::Sound atMost = P::checkSound(wavOf(1, 1, 8000, 8, 40000));
        allPassed &= check(a.fault == Fault::None && a.wav == plain && std::abs(a.seconds - 0.5) < 1e-9 && a.name.empty() &&
                               b.fault == Fault::None && b.wav == bytes8 && top && e.fault == Fault::None &&
                               e.wav == wavOf(1, 2, 44100, 16, 100) && atMost.fault == Fault::None &&
                               std::abs(atMost.seconds - P::SOUND_SECONDS_MOST) < 1e-9,
                           "own sound: a WAV with plain samples is taken - 8 and 16 bits as they are, 24 and 32 brought "
                           "to their top 16, the long header form, other chunks passed over, 5 s exactly - under a "
                           "header written anew");
    }
    {
        // every prefix of a good file, and bytes changed all over it: nothing is read past the end
        P::Sound named = P::checkSound(wavOf(1, 1, 8000, 8, 101));
        named.name = "sonar ping.wav";
        const std::vector<unsigned char> kept = P::soundToKeep(named);
        const P::Sound back = P::checkSound(kept);
        bool ok = back.fault == Fault::None && back.wav == named.wav && back.name == "sonar ping.wav" &&
                  kept.size() % 2 == 0 && kept.size() > named.wav.size();
        const std::size_t whole = 44 + 101;
        for (std::size_t n = 0; ok && n < kept.size(); n++) {
            const P::Sound part = P::checkSound(std::vector<unsigned char>(kept.begin(), kept.begin() + (std::ptrdiff_t)n));
            ok = n < whole ? part.fault == Fault::NotSound && part.wav.empty() : part.fault == Fault::None && part.wav == named.wav;
        }
        unsigned seed = 20261205u;
        for (int round = 0; ok && round < 4000; round++) {
            std::vector<unsigned char> bent = kept;
            for (int k = 0; k < 3; k++) {
                seed = seed * 1664525u + 1013904223u;
                bent[(seed >> 8) % 60] = (unsigned char)(seed >> 24);
            }
            const P::Sound got = P::checkSound(bent);
            ok = got.fault == Fault::None ? got.wav.size() > 44 && got.seconds <= P::SOUND_SECONDS_MOST : got.wav.empty();
        }
        allPassed &= check(ok, "own sound: the file as Bedrock keeps it carries its name and reads back the same; cut "
                               "short anywhere it is refused, and 4,000 files with bytes of the header changed are "
                               "taken or refused without a byte read past their end");
    }
    {
        std::vector<unsigned char> noForm, shortForm, hugeChunk, twoForms, cut = wavOf(1, 1, 22050, 16, 1000);
        chunk(noForm, "data", ramp(400));
        // (100 bytes measured as 8 bits mono, then called 32 bits stereo: eight times as many would be read)
        chunk(twoForms, "fmt ", form(1, 1, 22050, 8));
        chunk(twoForms, "data", ramp(100));
        chunk(twoForms, "fmt ", form(1, 2, 22050, 32));
        chunk(shortForm, "fmt ", {1, 0, 1, 0, 0x22, 0x56, 0, 0});
        chunk(shortForm, "data", ramp(400));
        chunk(hugeChunk, "fmt ", form(1, 1, 22050, 16));
        hugeChunk.insert(hugeChunk.end(), {'L', 'I', 'S', 'T', 0xFF, 0xFF, 0xFF, 0xFF, 'I', 'N', 'F', 'O'});
        cut.resize(44 + 800);
        std::vector<unsigned char> avi = wavOf(1, 1, 22050, 16, 100), rifx = avi;
        std::memcpy(avi.data() + 8, "AVI ", 4);
        std::memcpy(rifx.data(), "RIFX", 4);
        const std::string words = "This is no sound at all, only a text of some length.";
        const std::vector<std::vector<unsigned char>> none = {
                {},
                {'R', 'I', 'F', 'F', 4, 0, 0, 0, 'W', 'A'},
                avi,
                rifx,
                std::vector<unsigned char>(words.begin(), words.end()),
                wavOf(2, 1, 22050, 4, 400),            // ADPCM
                wavOf(85, 2, 44100, 16, 400),          // MP3 inside a WAV
                wavOf(3, 1, 44100, 64, 400),           // floats of 64 bits
                wavOf(0xFFFE, 1, 44100, 64, 400, 3),   // ...and in the long form
                wavOf(1, 3, 44100, 16, 400),
                wavOf(1, 1, 200000, 16, 400),
                wavOf(1, 1, 4000, 16, 400),
                wavOf(1, 1, 22050, 12, 400),
                wavOf(1, 1, 22050, 16, 0),
                riff(noForm),
                riff(shortForm),
                riff(hugeChunk),
                riff(twoForms),
                cut,
        };
        bool ok = true;
        for (const std::vector<unsigned char>& bytes : none) {
            const P::Sound got = P::checkSound(bytes);
            ok &= got.fault == Fault::NotSound && got.wav.empty();
        }
        allPassed &= check(ok && none.size() == 19,
                           "own sound: 19 files that are no plain WAV are refused - too short, not RIFF or not "
                           "WAVE, text, ADPCM, MP3 in a WAV, floats of 64 bits, three channels, 200 and 4 kHz, 12 bits, no "
                           "samples, no format before them, a format cut short, a chunk longer than the file, a "
                           "second format after the samples, the samples cut off");
    }
    {
        // 5.01 s, all there; and a minute by its header with only the file's first bytes read
        const P::Sound over = P::checkSound(wavOf(1, 1, 8000, 8, 40080));
        std::vector<unsigned char> minute = wavOf(1, 2, 48000, 16, 1000);
        const unsigned declared = 60u * 48000u * 4u;
        for (int k = 0; k < 4; k++) minute[40 + (std::size_t)k] = (unsigned char)((declared >> (8 * k)) & 0xFF);
        const P::Sound read = P::checkSound(minute);
        allPassed &= check(over.fault == Fault::TooLong && over.wav.empty() && read.fault == Fault::TooLong &&
                               std::abs(read.seconds - 60.0) < 1e-9 && P::SOUND_SECONDS_MOST * P::SOUND_RATE_MOST * 2 * 4 < P::SOUND_BYTES_MOST,
                           "own sound: longer than 5 s is too long - also where only the file's first bytes were "
                           "read and its header says a minute; 5 s of the largest form taken are under the most "
                           "that is read");
    }
    {
        // floats of 32 bits, scaled to 16; rates over 48 kHz brought down by a whole factor, each frame kept the
        // mean of that many
        const auto floatWav = [&](unsigned kind, unsigned channels, unsigned rate, const std::vector<float>& values) {
            std::vector<unsigned char> data;
            for (float v : values) {
                std::uint32_t raw = 0;
                std::memcpy(&raw, &v, sizeof raw);
                le(data, raw, 4);
            }
            std::vector<unsigned char> chunks;
            chunk(chunks, "fmt ", form(kind, channels, rate, 32, kind == 0xFFFE ? 3 : 0));
            chunk(chunks, "data", data);
            return riff(chunks);
        };
        const auto pcm16 = [&](unsigned channels, unsigned rate, const std::vector<int>& values) {
            std::vector<unsigned char> data;
            for (int v : values) le(data, (unsigned long long)(unsigned short)(short)v, 2);
            std::vector<unsigned char> chunks;
            chunk(chunks, "fmt ", form(1, channels, rate, 16));
            chunk(chunks, "data", data);
            return riff(chunks);
        };
        const auto samples = [](const P::Sound& s) {
            std::vector<int> out;
            for (std::size_t i = 0; P::WAV_HEADER_BYTES + 2 * i + 1 < s.wav.size(); i++) out.push_back(sampleOf(s.wav, i));
            return out;
        };
        const auto rateOf = [](const P::Sound& s) {
            return s.wav.size() < 28 ? 0u : le32(s.wav, 24);
        };
        const std::vector<float> values = {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 2.0f, -2.0f, std::nanf("")};
        const std::vector<int> scaled = {0, 16384, -16384, 32767, -32767, 32767, -32767, 0};
        const P::Sound plain = P::checkSound(floatWav(3, 1, 44100, values)), longForm = P::checkSound(floatWav(0xFFFE, 1, 44100, values));
        const P::Sound twice = P::checkSound(pcm16(1, 96000, {100, 300, -100, -300, 7, 8}));
        std::vector<unsigned char> bytes8;
        {
            std::vector<unsigned char> chunks;
            chunk(chunks, "fmt ", form(1, 2, 88200, 8));
            chunk(chunks, "data", {10, 20, 30, 40});
            bytes8 = riff(chunks);
        }
        const P::Sound eight = P::checkSound(bytes8);
        const P::Sound most = P::checkSound(floatWav(3, 2, 192000, std::vector<float>(192000u * 5u * 2u, 0.25f)));
        bool fives = most.fault == Fault::None && rateOf(most) == 48000 && most.wav.size() == 44 + 240000u * 4u &&
                     std::abs(most.seconds - 5.0) < 1e-9;
        for (std::size_t i = 44; fives && i + 1 < most.wav.size(); i += 2) fives = most.wav[i] == 0x00 && most.wav[i + 1] == 0x20;
        allPassed &= check(plain.fault == Fault::None && samples(plain) == scaled && plain.wav[34] == 16 && rateOf(plain) == 44100 &&
                               longForm.fault == Fault::None && longForm.wav == plain.wav && twice.fault == Fault::None &&
                               rateOf(twice) == 48000 && samples(twice) == std::vector<int>{200, -200, 8} &&
                               eight.fault == Fault::None && rateOf(eight) == 44100 && eight.wav.size() == 46 &&
                               eight.wav[34] == 8 && eight.wav[44] == 20 && eight.wav[45] == 30 && fives,
                           "own sound: a WAV of floats is taken, scaled to 16 bits (too loud held at full scale, not a "
                           "number silent), and one of up to 192 kHz is brought down by a whole factor to 48 or 44.1 "
                           "kHz, each frame the mean - 5 s at 192 kHz, stereo, floats too");
    }
    {
        const std::string longName = std::string(78, 'a') + "\xC3\xA4\xC3\xB6.wav";   // 78 letters, then two of two bytes
        allPassed &= check(P::soundName("C:\\Games\\Sounds\\sonar ping.wav") == "sonar ping.wav" &&
                               P::soundName("/home/miner/sounds/b.wav") == "b.wav" &&
                               P::soundName("  two\tlines\r\n.wav ") == "twolines.wav" &&
                               P::soundName(longName) == std::string(78, 'a') + "\xC3\xA4" && P::soundName("").empty(),
                           "own sound: the name shown is the file's own - no folder, no control character, 80 bytes "
                           "at most and never half a letter");
    }
    // ---- an MP3: its frames found before anything is decoded, then decoded ----
    // made-up frames of silence: a header, then side info and data of zeros
    const auto silentFrames = [](int count, bool two = false) {
        // MPEG 1, 44.1 kHz, 32 kbit/s, mono: 104 bytes, 1152 samples; MPEG 2, 16 kHz, 8 kbit/s: 36 bytes, 576
        const unsigned char head1[4] = {0xFF, 0xFB, 0x10, 0xC0}, head2[4] = {0xFF, 0xF3, 0x18, 0xC0};
        std::vector<unsigned char> out;
        for (int f = 0; f < count; f++) {
            out.insert(out.end(), two ? head2 : head1, (two ? head2 : head1) + 4);
            out.insert(out.end(), two ? 32 : 100, 0);
        }
        return out;
    };
    {
        const std::vector<unsigned char> twenty = silentFrames(20);
        const P::Mp3Frames plain = P::mp3Frames(twenty);
        // an ID3v2 tag of 300 bytes in front (zeros after it), an ID3v1 tag behind
        std::vector<unsigned char> tagged = {'I', 'D', '3', 4, 0, 0, 0, 0, 2, 44};
        tagged.insert(tagged.end(), 300, 'x');
        tagged.insert(tagged.end(), 8, 0);
        tagged.insert(tagged.end(), twenty.begin(), twenty.end());
        const std::size_t behind = tagged.size();
        tagged.insert(tagged.end(), {'T', 'A', 'G'});
        tagged.insert(tagged.end(), 125, ' ');
        const P::Mp3Frames inTags = P::mp3Frames(tagged);
        std::vector<unsigned char> cut = twenty, cutHead = twenty, mixed = silentFrames(3), second = silentFrames(3, true);
        cut.resize(cut.size() - 50);
        cutHead.insert(cutHead.end(), {0xFF, 0xFB});
        mixed.insert(mixed.end(), second.begin(), second.end());
        const P::Mp3Frames low = P::mp3Frames(silentFrames(10, true)), stops = P::mp3Frames(mixed);
        std::vector<unsigned char> freeForm = twenty, layerTwo = twenty;
        for (std::size_t f = 0; f < 20; f++) {
            freeForm[f * 104 + 2] = 0x00;
            layerTwo[f * 104 + 1] = 0xFD;
        }
        allPassed &= check(plain.found && !plain.cutOff && plain.frames == 20 && plain.rate == 44100 && plain.channels == 1 &&
                               plain.first == 0 && plain.end == 20 * 104 && std::abs(plain.seconds - 20 * 1152 / 44100.0) < 1e-9 &&
                               inTags.found && inTags.frames == 20 && inTags.first == 318 && inTags.end == behind &&
                               P::mp3Frames(cut).cutOff && P::mp3Frames(cut).frames == 19 && P::mp3Frames(cutHead).cutOff &&
                               low.found && low.rate == 16000 && low.frames == 10 && low.end == 360 &&
                               std::abs(low.seconds - 0.36) < 1e-9 && stops.frames == 3 && stops.end == 312 && !stops.cutOff &&
                               !P::mp3Frames(silentFrames(1)).found && !P::mp3Frames(freeForm).found &&
                               !P::mp3Frames(layerTwo).found && !P::mp3Frames({}).found && !P::mp3Frames({0xFF, 0xFB, 0x10}).found,
                           "own sound: an MP3's frames are found by their headers before anything is decoded - behind "
                           "an ID3 tag, up to a tag at the end, MPEG 1 and 2, a last frame cut off seen; one frame "
                           "alone, free format and Layer II are no MP3 here");
        // ...and decoded: silence in, silence out, frame for frame
        const P::Sound quiet = P::checkSound(twenty), same = P::checkSound(tagged);
        bool silent = quiet.fault == Fault::None && quiet.wav.size() == 44 + 20 * 1152 * 2 && same.wav == quiet.wav &&
                      std::abs(quiet.seconds - 20 * 1152 / 44100.0) < 1e-9 && quiet.wav[22] == 1 && quiet.wav[34] == 16 &&
                      quiet.wav[24] == 0x44 && quiet.wav[25] == 0xAC;
        for (std::size_t i = 44; silent && i < quiet.wav.size(); i++) silent = quiet.wav[i] == 0;
        const P::Sound lowSound = P::checkSound(silentFrames(10, true));
        allPassed &= check(silent && lowSound.fault == Fault::None && lowSound.wav.size() == 44 + 10 * 576 * 2 &&
                               lowSound.wav[24] == 0x80 && lowSound.wav[25] == 0x3E,
                           "own sound: an MP3 is decoded once into the same plain WAV - 20 made-up frames of silence "
                           "give 23,040 samples of silence at 44.1 kHz, tags or none; MPEG 2 at 16 kHz likewise");
        // ...and a tone, written bit by bit (no encoder): each granule holds one spectral line of 1, line 80
        // of 576, which is 80 * 22050 / 576 = 3062.5 Hz; a global gain of 190 makes it 2^-5 of full scale
        const auto toneFrames = [](int count) {
            std::vector<unsigned char> one = {0xFF, 0xFB, 0x10, 0xC0};
            one.resize(104, 0);
            std::size_t bit = 32;
            const auto put = [&](unsigned value, int bits) {
                for (int k = bits - 1; k >= 0; k--, bit++) {
                    if ((value >> k) & 1) one[bit / 8] |= (unsigned char)(0x80 >> (bit % 8));
                }
            };
            const int pairs = 80 / 2 + 1;
            put(0, 9 + 5 + 4);   // nothing borrowed from the frame before, no private bits, no scale factors shared
            for (int granule = 0; granule < 2; granule++) {
                put((unsigned)(pairs - 1 + 3), 12);   // the bits of its data
                put((unsigned)pairs, 9);              // pairs of lines, up to the one with the 1
                put(190, 8);                          // global gain
                put(0, 4 + 1);                        // no scale factor bits, long blocks
                put(1, 5);                            // Huffman table 1 for the first region...
                put(0, 5 + 5);
                put(15, 4);                           // ...which reaches to line 162
                put(0, 3 + 1 + 1 + 1);
            }
            for (int granule = 0; granule < 2; granule++) {
                for (int pair = 0; pair < pairs - 1; pair++) put(1, 1);   // (0,0)
                put(1, 2);                                                // (1,0)
                put(0, 1);                                                // its sign: plus
            }
            std::vector<unsigned char> out;
            for (int f = 0; f < count; f++) out.insert(out.end(), one.begin(), one.end());
            return out;
        };
        const P::Sound tone = P::checkSound(toneFrames(20));
        bool sounds = tone.fault == Fault::None && tone.wav.size() == 44 + 20 * 1152 * 2;
        int rising = 0, peak = 0;
        double squares = 0.0;
        const std::size_t from = 2 * 1152, to = 20 * 1152;   // (the first frame swings in)
        const auto sample = [&](std::size_t i) { return sampleOf(tone.wav, i); };
        for (std::size_t i = from; sounds && i < to; i++) {
            const int now = sample(i);
            if (i > from && sample(i - 1) < 0 && now >= 0) rising++;
            peak = std::max(peak, std::abs(now));
            squares += (double)now * now;
        }
        const double hertz = rising * 44100.0 / (double)(to - from), rms = std::sqrt(squares / (double)(to - from));
        allPassed &= check(sounds && std::abs(hertz - 3062.5) < 30.0 && peak >= 1014 && peak <= 1034 && std::abs(rms - 724.1) < 8.0,
                           "own sound: an MP3 with a tone in it - made up bit by bit, one spectral line at 3062.5 Hz "
                           "and 2^-5 of full scale - is decoded to that tone: " +
                                   std::to_string((int)(hertz + 0.5)) + " Hz, peak " + std::to_string(peak) +
                                   " of 32767, RMS " + std::to_string((int)(rms + 0.5)) + " (a sine's: 724)");
        // too long by its frames alone; cut off; read only to the limit; and frames of noise
        const P::Sound longOne = P::checkSound(silentFrames(196)), cutOne = P::checkSound(cut);
        std::vector<unsigned char> toLimit = silentFrames((int)(P::SOUND_BYTES_MOST / 104) + 1);
        toLimit.resize(P::SOUND_BYTES_MOST + 1);
        bool ok = longOne.fault == Fault::TooLong && longOne.wav.empty() && P::checkSound(silentFrames(195)).fault == Fault::None &&
                  cutOne.fault == Fault::NotSound && cutOne.wav.empty() && P::checkSound(toLimit).fault == Fault::TooLong &&
                  P::checkSound(freeForm).fault == Fault::NotSound;
        unsigned seed = 5120u;
        for (int round = 0; ok && round < 200; round++) {
            std::vector<unsigned char> noise = silentFrames(12);
            for (std::size_t i = 0; i < noise.size(); i++) {
                seed = seed * 1664525u + 1013904223u;
                if (i % 104 >= 4) noise[i] = (unsigned char)(seed >> 24);
            }
            const P::Sound got = P::checkSound(noise);
            ok = got.fault == Fault::None ? got.wav.size() > 44 && got.wav.size() <= 44 + 12 * 1152 * 2 : got.wav.empty();
        }
        allPassed &= check(ok, "own sound: an MP3 of 196 frames (5.12 s) is too long and one of 195 is not, one read "
                               "only to the limit is too long, one with its last frame cut off is refused; 200 MP3s "
                               "of noise inside their frames are decoded or refused, never more than their frames hold");
        // 5 s of sound as an encoder writes it: an Info frame, 576 samples of delay, the end padded - 194 frames,
        // 5.07 s. Taken, and brought to 5 s (the silence in front first), so that the copy kept reads back.
        std::vector<unsigned char> encoded = silentFrames(1), tones = toneFrames(193);
        encoded.insert(encoded.end(), tones.begin(), tones.end());
        const P::Sound five = P::checkSound(encoded);
        const P::Sound keptFive = P::checkSound(P::soundToKeep(five));
        // (what went in front: the Info frame's 1152 samples and the tone's own first silent ones, 2,988 at most)
        std::size_t z = 0;
        while (44 + 2 * z + 1 < tone.wav.size() && tone.wav[44 + 2 * z] == 0 && tone.wav[45 + 2 * z] == 0) z++;
        const std::size_t skip = std::min<std::size_t>(1152 + z, 194u * 1152u - 220500u) - 1152;
        bool frontGone = five.wav.size() == 44 + 220500u * 2u && skip + 2304 <= 20 * 1152;
        for (std::size_t i = 0; frontGone && i < 2304; i++) {
            frontGone = five.wav[44 + 2 * i] == tone.wav[44 + 2 * (skip + i)] && five.wav[45 + 2 * i] == tone.wav[45 + 2 * (skip + i)];
        }
        allPassed &= check(five.fault == Fault::None && five.wav.size() == 44 + 220500u * 2u &&
                               std::abs(five.seconds - 5.0) < 1e-9 && frontGone && keptFive.fault == Fault::None &&
                               keptFive.wav == five.wav,
                           "own sound: an MP3 of 5 s with its encoder's frames (an Info frame in front, delay and "
                           "padding: 194 frames, 5.07 s) is taken and kept at 5 s, its silent first frame gone - "
                           "the copy reads back at the next start");
    }
    // ---- the file taken into the data folder, and never into a bug report ----
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("targetsound");
        const fs::path& root = temp.path();
        const fs::path keep = root / "data" / P::SOUND_FILE, part = root / "data" / (std::string(P::SOUND_FILE) + ".part");
        const std::vector<unsigned char> good = wavOf(1, 2, 44100, 24, 500), bad = wavOf(85, 2, 44100, 16, 400);
        writeFile(root / "data" / "region_config.txt", "x=1\n");
        writeFile(root / "from" / "my sonar.wav", std::string(good.begin(), good.end()));
        writeFile(root / "from" / "song.wav", std::string(bad.begin(), bad.end()));
        const std::vector<unsigned char> mp3 = silentFrames(20);
        writeFile(root / "from" / "quiet.mp3", std::string(mp3.begin(), mp3.end()));
        const P::Sound none = P::keptSound(keep);
        const P::Sound taken = P::takeSound(root / "from" / "my sonar.wav", keep);
        const P::Sound kept = P::keptSound(keep);
        std::error_code ec;
        bool ok = none.fault == Fault::NotSound && taken.fault == Fault::None && taken.name == "my sonar.wav" &&
                  kept.fault == Fault::None && kept.wav == taken.wav && kept.name == "my sonar.wav" &&
                  taken.wav == P::checkSound(good).wav && !fs::exists(part, ec);
        // a file refused leaves the one kept as it is; one that is not there is refused
        const P::Sound refused = P::takeSound(root / "from" / "song.wav", keep);
        const P::Sound missing = P::takeSound(root / "from" / "none.wav", keep);
        ok &= refused.fault == Fault::NotSound && missing.fault == Fault::NotSound && P::keptSound(keep).wav == taken.wav;
        // an MP3 is kept as the WAV it decodes to, under the same one name
        const P::Sound fromMp3 = P::takeSound(root / "from" / "quiet.mp3", keep);
        const std::string onDisk = readFile(keep);
        ok &= fromMp3.fault == Fault::None && fromMp3.name == "quiet.mp3" && onDisk.compare(0, 4, "RIFF") == 0 &&
              P::keptSound(keep).wav == fromMp3.wav && P::keptSound(keep).name == "quiet.mp3";
        // a cover picture of 9 MB in the MP3's tag is passed over as the file is read; a folder is no file
        std::string cover = "ID3\x04";
        cover.append(2, '\0');
        for (int k = 3; k >= 0; k--) cover += (char)((9000000 >> (7 * k)) & 0x7F);
        cover.append(9000000, 'p');
        cover.append(mp3.begin(), mp3.end());
        writeFile(root / "from" / "cover.mp3", cover);
        const P::Sound behindTag = P::takeSound(root / "from" / "cover.mp3", keep);
        ok &= cover.size() > P::SOUND_BYTES_MOST && behindTag.fault == Fault::None && behindTag.wav == fromMp3.wav &&
              P::keptSound(keep).name == "cover.mp3" && P::takeSound(root / "from", keep).fault == Fault::NotSound;
        int files = 0;
        for (fs::directory_iterator it(root / "data", ec), done; !ec && it != done; it.increment(ec)) files++;
        allPassed &= check(ok && files == 2,
                           "own sound: a file chosen is copied into the data folder under one name, with its own "
                           "name inside - a WAV as plain samples, an MP3 decoded, its tag with a cover picture of "
                           "9 MB passed over; a file refused or a folder leaves the one kept alone, and no half "
                           "copy stays");
        // the debug folder's zip takes named files alone: a sound lying even there does not go
        namespace D = SCMiner::DebugZip;
        writeFile(root / "debug" / "session.txt", "Bedrock 3.1\n");
        writeFile(root / "debug" / P::SOUND_FILE, onDisk);
        writeFile(root / "debug" / (std::string(P::SOUND_FILE) + ".part"), onDisk);
        const std::vector<D::Entry> picked = D::pick(root / "debug", D::Masks{}, 64 * 1024 * 1024);
        bool carried = false;
        for (const D::Entry& e : picked) carried |= e.name.find("target_sound") != std::string::npos || e.data.find("RIFF") == 0;
        allPassed &= check(picked.size() == 1 && !carried,
                           "own sound: the debug folder's zip does not carry the sound file, not even one lying in "
                           "that folder");
    }();
#ifndef _WIN32
    // ---- Linux: the players looked for, and one started - a stand-in ----
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("targetping_players");
        const fs::path& root = temp.path();
        const std::string script = "#!/bin/sh\nexit 0\n";
        writeFile(root / "a" / "aplay", script);
        writeFile(root / "b" / "pw-play", script);
        writeFile(root / "b" / "paplay", script);
        std::error_code ec;
        fs::create_directories(root / "c" / "paplay", ec);   // a folder of that name is no player
        chmod((root / "a" / "aplay").c_str(), 0755);
        chmod((root / "b" / "pw-play").c_str(), 0755);
        chmod((root / "b" / "paplay").c_str(), 0644);         // not to be run: passed over
        const std::string path = (root / "c").string() + ":" + (root / "a").string() + "::" + (root / "b").string();
        const std::vector<std::string> two = P::findPlayers(path);
        chmod((root / "b" / "paplay").c_str(), 0755);
        const std::vector<std::string> three = P::findPlayers(path);
        allPassed &= check(two == std::vector<std::string>{(root / "b" / "pw-play").string(), (root / "a" / "aplay").string()} &&
                               three == std::vector<std::string>{(root / "b" / "paplay").string(),
                                                                 (root / "b" / "pw-play").string(),
                                                                 (root / "a" / "aplay").string()} &&
                               P::findPlayers((root / "c").string()).empty() && P::findPlayers("").empty(),
                           "target ping: Linux's players are looked for along a path - paplay before pw-play before "
                           "aplay, only files that can be run, none where there is none");
    }();
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("targetping_standin");
        const fs::path& root = temp.path();
        const fs::path record = root / "called.txt", standIn = root / "bin" / "paplay", failing = root / "bin" / "pw-play";
        // the stand-in writes down how it was called and what it was given; it plays nothing
        writeFile(standIn, "#!/bin/sh\n{\necho \"args $#\"\necho \"name $1\"\necho \"bytes $(wc -c < \"$1\")\"\n"
                           "echo \"head $(head -c 4 \"$1\")\"\necho \"library ${LD_LIBRARY_PATH-unset}\"\n} > '" +
                                   record.string() + "'\nexit 0\n");
        writeFile(failing, "#!/bin/sh\nexit 3\n");
        chmod(standIn.c_str(), 0755);
        chmod(failing.c_str(), 0755);
        const std::string app = (root / "app").string();
        const std::vector<std::string> given = P::playerEnvironment(
                {"PATH=/usr/bin:/bin", "APPDIR=" + app, "LD_LIBRARY_PATH=" + app + "/usr/lib:/opt/own/lib"});
        const int ended = P::runPlayer(standIn.string(), given, P::wav());
        std::string said = readFile(record);
        said.erase(std::remove(said.begin(), said.end(), ' '), said.end());
        const bool told = said.find("args1\n") != std::string::npos && said.find("name/proc/self/fd/") != std::string::npos &&
                          said.find("bytes" + std::to_string(P::wav().size()) + "\n") != std::string::npos &&
                          said.find("headRIFF\n") != std::string::npos &&
                          said.find("library/opt/own/lib\n") != std::string::npos;
        // ...and an own sound the same way, whole
        const std::vector<unsigned char> own = P::checkSound(wavOf(1, 2, 44100, 16, 3000)).wav;
        const int endedOwn = P::runPlayer(standIn.string(), given, own);
        std::string saidOwn = readFile(record);
        saidOwn.erase(std::remove(saidOwn.begin(), saidOwn.end(), ' '), saidOwn.end());
        allPassed &= check(ended == 0 && told && P::runPlayer(failing.string(), given, P::wav()) == 3 &&
                               P::runPlayer((root / "bin" / "none").string(), given, P::wav()) == -1 && endedOwn == 0 &&
                               own.size() == 44 + 12000 &&
                               saidOwn.find("bytes" + std::to_string(own.size()) + "\n") != std::string::npos,
                           "target ping: a player started on Linux - a stand-in that plays nothing - is given the ping "
                           "as its one file, whole, and the cleaned library path; how it ended comes back; an own "
                           "sound goes the same way");
    }();
#endif
}

}  // namespace selftest_detail
