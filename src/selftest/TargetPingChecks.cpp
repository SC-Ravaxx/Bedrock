// The self-test of the ping for a target ore (TargetPing.h): the rule for
// when one is due, the WAV's bytes, the line in region_config.txt and what a
// Linux player is started with - there with a stand-in that only writes down
// how it was called. Nothing here plays.
#include "SelfTestSupport.h"
#include "TargetPing.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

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
        const auto u16 = [&](size_t at) { return (unsigned)wav[at] | ((unsigned)wav[at + 1] << 8); };
        const auto u32 = [&](size_t at) { return u16(at) | (u16(at + 2) << 16); };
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
        for (size_t i = 0; i < count; i++) s[i] = (int)(short)u16((size_t)P::WAV_HEADER_BYTES + 2 * i);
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
        const TempFolder temp("bedrock_selftest_targetping");
        const std::filesystem::path& folder = temp.path();
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        const std::filesystem::path file = folder / "region_config.txt";
        bool ok = P::configLine(true) == "targetping=1" && P::configLine(false) == "targetping=0";
        // written as the app writes the file, read back as it reads it; and a
        // file of before the box has no such line: off
        for (int was = 0; was <= 2; was++) {
            {
                std::ofstream out(file, std::ios::trunc);
                out << "sharerocks=1" << std::endl;
                if (was < 2) out << P::configLine(was == 1) << std::endl;
                out << "uex=1" << std::endl;
            }
            bool on = false;
            std::ifstream in(file);
            int lines = 0;
            for (std::string line; std::getline(in, line);) lines += P::readConfigLine(line, on) ? 1 : 0;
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
#ifndef _WIN32
    // ---- Linux: the players looked for, and one started - a stand-in ----
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("bedrock_selftest_targetping_players");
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
        const TempFolder temp("bedrock_selftest_targetping_standin");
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
        const int ended = P::runPlayer(standIn.string(), given);
        std::string said = readFile(record);
        said.erase(std::remove(said.begin(), said.end(), ' '), said.end());
        const bool told = said.find("args1\n") != std::string::npos && said.find("name/proc/self/fd/") != std::string::npos &&
                          said.find("bytes" + std::to_string(P::wav().size()) + "\n") != std::string::npos &&
                          said.find("headRIFF\n") != std::string::npos &&
                          said.find("library/opt/own/lib\n") != std::string::npos;
        allPassed &= check(ended == 0 && told && P::runPlayer(failing.string(), given) == 3 &&
                               P::runPlayer((root / "bin" / "none").string(), given) == -1,
                           "target ping: a player started on Linux - a stand-in that plays nothing - is given the ping "
                           "as its one file, whole, and the cleaned library path; how it ended comes back");
    }();
#endif
}

}  // namespace selftest_detail
