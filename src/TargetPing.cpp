// The ping for a target ore, the part that plays nothing: the rule for when
// one is due, the ping as a WAV in memory, its line in region_config.txt and
// the library path a Linux player is started with. Playing is in
// TargetPingSound.cpp.
#include "TargetPing.h"

#include <cmath>

namespace SCMiner::TargetPing {

bool onView(Heard& heard, long long key, double now) {
    Heard::Mark* place = nullptr;
    for (Heard::Mark& mark : heard.marks) {
        if (mark.held && mark.key == key) {
            const bool gone = now - mark.seen > GONE_SECONDS;
            mark.seen = now;
            return gone;
        }
        // a new one's place: a free one, else the one seen longest ago
        if (!place || (place->held && !mark.held) || (place->held == mark.held && mark.seen < place->seen)) {
            place = &mark;
        }
    }
    *place = Heard::Mark{key, now, true};
    return true;
}

std::vector<unsigned char> makeWav() {
    const double pi = 3.14159265358979323846;
    const int count = (int)std::lround(SAMPLE_RATE * PING_SECONDS);
    const int rise = (int)std::lround(SAMPLE_RATE * PING_RISE_SECONDS);
    const int fall = (int)std::lround(SAMPLE_RATE * PING_FALL_SECONDS);
    const unsigned dataBytes = (unsigned)count * 2;
    std::vector<unsigned char> out;
    out.reserve(WAV_HEADER_BYTES + dataBytes);
    const auto text = [&](const char* four) { out.insert(out.end(), four, four + 4); };
    const auto u16 = [&](unsigned v) {
        out.push_back((unsigned char)(v & 0xFF));
        out.push_back((unsigned char)((v >> 8) & 0xFF));
    };
    const auto u32 = [&](unsigned v) {
        u16(v & 0xFFFF);
        u16(v >> 16);
    };
    text("RIFF");
    u32(WAV_HEADER_BYTES - 8 + dataBytes);
    text("WAVE");
    text("fmt ");
    u32(16);
    u16(1);                  // PCM
    u16(1);                  // mono
    u32(SAMPLE_RATE);
    u32(SAMPLE_RATE * 2);    // bytes a second
    u16(2);                  // bytes a sample
    u16(16);                 // bits a sample
    text("data");
    u32(dataBytes);
    for (int i = 0; i < count; i++) {
        const double t = (double)i / SAMPLE_RATE;
        double level = PING_LEVEL * std::exp(-t / PING_DECAY_SECONDS);
        // no click: up from nothing, and down to nothing at the last sample
        if (i < rise) level *= 0.5 - 0.5 * std::cos(pi * i / rise);
        if (i >= count - fall) level *= 0.5 + 0.5 * std::cos(pi * (i - (count - fall) + 1) / fall);
        const long sample = std::lround(32767.0 * level * std::sin(2.0 * pi * PING_HERTZ * t));
        u16((unsigned)(sample & 0xFFFF));
    }
    return out;
}

const std::vector<unsigned char>& wav() {
    static const std::vector<unsigned char>* const kept = new std::vector<unsigned char>(makeWav());
    return *kept;
}

std::string configLine(bool on) {
    return std::string("targetping=") + (on ? "1" : "0");
}

bool readConfigLine(const std::string& line, bool& on) {
    const std::string key = "targetping=";
    if (line.compare(0, key.size(), key) != 0) return false;
    std::string value = line.substr(key.size());
    while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
    on = value == "1";
    return true;
}

std::string outsideAppDir(const std::string& libraryPath, const std::string& appDir) {
    std::string root = appDir;
    while (root.size() > 1 && root.back() == '/') root.pop_back();
    if (root.empty()) return libraryPath;
    std::string out;
    size_t at = 0;
    while (at <= libraryPath.size()) {
        const size_t colon = libraryPath.find(':', at);
        const size_t end = colon == std::string::npos ? libraryPath.size() : colon;
        const std::string folder = libraryPath.substr(at, end - at);
        const bool inside = folder == root || folder.compare(0, root.size() + 1, root + "/") == 0;
        if (!folder.empty() && !inside) out += (out.empty() ? "" : ":") + folder;
        if (colon == std::string::npos) break;
        at = colon + 1;
    }
    return out;
}

std::vector<std::string> playerEnvironment(const std::vector<std::string>& own) {
    const std::string appKey = "APPDIR=", pathKey = "LD_LIBRARY_PATH=";
    std::string appDir;
    for (const std::string& entry : own) {
        if (entry.compare(0, appKey.size(), appKey) == 0) appDir = entry.substr(appKey.size());
    }
    std::vector<std::string> out;
    for (const std::string& entry : own) {
        if (entry.compare(0, pathKey.size(), pathKey) != 0) {
            out.push_back(entry);
            continue;
        }
        const std::string left = outsideAppDir(entry.substr(pathKey.size()), appDir);
        if (!left.empty()) out.push_back(pathKey + left);
    }
    return out;
}

}  // namespace SCMiner::TargetPing
