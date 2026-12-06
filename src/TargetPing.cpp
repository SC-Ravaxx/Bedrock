// The ping for a target ore, the part that plays nothing: the rule for when
// one is due, the ping as a WAV in memory, its line in region_config.txt and
// the library path a Linux player is started with. Playing is in
// TargetPingSound.cpp.
#include "TargetPing.h"

#include "GameLogPlaces.h"   // toUtf8

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>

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

void wavHeader(std::vector<unsigned char>& out, unsigned channels, unsigned rate, unsigned bits, unsigned dataBytes) {
    const auto text = [&](const char* four) { out.insert(out.end(), four, four + 4); };
    const auto u16 = [&](unsigned v) {
        out.push_back((unsigned char)(v & 0xFF));
        out.push_back((unsigned char)((v >> 8) & 0xFF));
    };
    const auto u32 = [&](unsigned v) {
        u16(v & 0xFFFF);
        u16(v >> 16);
    };
    const unsigned frame = channels * bits / 8;
    text("RIFF");
    u32(WAV_HEADER_BYTES - 8 + dataBytes);
    text("WAVE");
    text("fmt ");
    u32(16);
    u16(1);   // PCM
    u16(channels);
    u32(rate);
    u32(rate * frame);
    u16(frame);
    u16(bits);
    text("data");
    u32(dataBytes);
}

Sound checkSound(const std::vector<unsigned char>& bytes) {
    Sound out;   // a fault until it is whole: not a sound file
    const std::size_t size = bytes.size();
    const auto u16 = [&](std::size_t at) { return (unsigned)bytes[at] | ((unsigned)bytes[at + 1] << 8); };
    const auto u32 = [&](std::size_t at) { return (unsigned long long)u16(at) | ((unsigned long long)u16(at + 2) << 16); };
    const auto word = [&](std::size_t at, const char* four) { return std::memcmp(bytes.data() + at, four, 4) == 0; };
    // no WAV: an MP3, or nothing Bedrock plays
    if (size < 12 || !word(0, "RIFF") || !word(8, "WAVE")) return mp3Sound(bytes);
    unsigned channels = 0, bits = 0, rate = 0;
    bool form = false, sound = false, floats = false;
    std::size_t samplesAt = 0;
    unsigned long long frames = 0;
    // chunk by chunk, each one's 8 bytes there before they are read
    unsigned long long at = 12;
    while (at + 8 <= size) {
        const std::size_t head = (std::size_t)at, body = head + 8;
        const unsigned long long length = u32(head + 4);
        if (word(head, "fmt ")) {
            // (one form, said once: a second one after the samples were
            // measured by the first would have them read by another measure)
            if (form || length < 16 || body + 16 > size) return out;
            unsigned kind = u16(body);
            channels = u16(body + 2);
            rate = (unsigned)u32(body + 4);
            bits = u16(body + 14);
            // the long form names the samples' kind further in
            if (kind == 0xFFFE) {
                if (length < 40 || body + 26 > size) return out;
                kind = u16(body + 24);
            }
            // plain samples, or floats of 32 bits: nothing compressed
            floats = kind == 3;
            if ((kind != 1 && !floats) || channels < 1 || channels > 2 || rate < SOUND_RATE_LEAST ||
                rate > SOUND_RATE_MOST || (!floats && bits != 8 && bits != 16 && bits != 24 && bits != 32) ||
                (floats && bits != 32)) {
                return out;
            }
            form = true;
        } else if (word(head, "data") && !sound) {
            if (!form) return out;
            const unsigned frame = channels * bits / 8;
            frames = length / frame;
            if (frames == 0) return out;
            out.seconds = (double)frames / rate;
            // (said of a file read only to the limit too: its header is there)
            if (out.seconds > SOUND_SECONDS_MOST) {
                out.fault = SoundFault::TooLong;
                return out;
            }
            if (body + frames * frame > size) return out;   // cut off
            samplesAt = body;
            sound = true;
        } else if (word(head, "LIST") && length >= 4 && body + length <= size && word(body, "INFO")) {
            // the name Bedrock keeps with the sound (soundToKeep)
            unsigned long long in = body + 4;
            while (in + 8 <= body + length) {
                const unsigned long long piece = u32((std::size_t)in + 4);
                if (in + 8 + piece > body + length) break;
                if (word((std::size_t)in, "INAM")) {
                    std::string name(bytes.begin() + (std::ptrdiff_t)(in + 8), bytes.begin() + (std::ptrdiff_t)(in + 8 + piece));
                    while (!name.empty() && name.back() == '\0') name.pop_back();
                    out.name = soundName(name);
                }
                in += 8 + piece + (piece & 1);
            }
        }
        at = body + length + (length & 1);
    }
    if (!sound) return out;
    // the samples under a header of Bedrock's own: 8 bits as they are, the
    // rest as 16 - 24 and 32 bits their top 16, floats scaled to it - and
    // over SOUND_RATE_KEPT brought down by a whole factor, each frame kept
    // the mean of that many
    const unsigned each = bits / 8, kept = bits == 8 ? 1 : 2;
    const unsigned step = (rate + SOUND_RATE_KEPT - 1) / SOUND_RATE_KEPT;
    const unsigned long long keptFrames = frames / step;
    if (keptFrames == 0) {
        out.seconds = 0.0;
        return out;
    }
    const auto value = [&](std::size_t at) -> long {
        if (bits == 8) return bytes[at];   // 0 to 255, 128 the silence
        if (floats) {
            const std::uint32_t raw = (std::uint32_t)u32(at);
            float f = 0.0f;
            std::memcpy(&f, &raw, sizeof f);
            if (!(f == f)) f = 0.0f;   // not a number: silence
            f = std::clamp(f, -1.0f, 1.0f);
            return std::lround(f * 32767.0f);
        }
        return (long)(short)(bytes[at + each - 2] | (bytes[at + each - 1] << 8));
    };
    const unsigned long long count = keptFrames * channels;
    out.wav.reserve((std::size_t)(WAV_HEADER_BYTES + count * kept));
    wavHeader(out.wav, channels, rate / step, kept * 8, (unsigned)(count * kept));
    for (unsigned long long f = 0; f < keptFrames; f++) {
        for (unsigned c = 0; c < channels; c++) {
            long sum = 0;
            for (unsigned k = 0; k < step; k++) {
                sum += value(samplesAt + (std::size_t)(((f * step + k) * channels + c) * each));
            }
            const long half = (long)step / 2;
            const long mean = (sum >= 0 ? sum + half : sum - half) / (long)step;
            if (kept == 2) out.wav.push_back((unsigned char)(mean & 0xFF));
            out.wav.push_back((unsigned char)((kept == 2 ? mean >> 8 : mean) & 0xFF));
        }
    }
    out.fault = SoundFault::None;
    return out;
}

std::string soundName(const std::string& fileName) {
    const std::size_t slash = fileName.find_last_of("/\\");
    std::string name;
    for (std::size_t i = slash == std::string::npos ? 0 : slash + 1; i < fileName.size(); i++) {
        const unsigned char c = (unsigned char)fileName[i];
        if (c >= 32 && c != 127) name += (char)c;
    }
    while (!name.empty() && name.back() == ' ') name.pop_back();
    while (!name.empty() && name.front() == ' ') name.erase(name.begin());
    if (name.size() > 80) {
        // not through the middle of a letter of several bytes
        std::size_t cut = 80;
        while (cut > 0 && ((unsigned char)name[cut] & 0xC0) == 0x80) cut--;
        name.resize(cut);
    }
    return name;
}

std::vector<unsigned char> soundToKeep(const Sound& sound) {
    std::vector<unsigned char> out = sound.wav;
    if (out.size() < (std::size_t)WAV_HEADER_BYTES) return out;
    const std::string name = soundName(sound.name);
    if (name.empty()) return out;
    const auto text = [&](const char* four) { out.insert(out.end(), four, four + 4); };
    const auto u32 = [&](unsigned v) {
        for (int k = 0; k < 4; k++) out.push_back((unsigned char)((v >> (8 * k)) & 0xFF));
    };
    if (out.size() & 1) out.push_back(0);
    const unsigned padded = (unsigned)(name.size() + (name.size() & 1));
    text("LIST");
    u32(4 + 8 + padded);
    text("INFO");
    text("INAM");
    u32((unsigned)name.size());
    out.insert(out.end(), name.begin(), name.end());
    if (name.size() & 1) out.push_back(0);
    const unsigned whole = (unsigned)out.size() - 8;
    for (int k = 0; k < 4; k++) out[4 + (std::size_t)k] = (unsigned char)((whole >> (8 * k)) & 0xFF);
    return out;
}

// A file's first bytes, SOUND_BYTES_MOST + 1 of them at most
static std::vector<unsigned char> soundBytes(const std::filesystem::path& file) {
    std::vector<unsigned char> bytes;
    // a plain file and nothing else: no folder, no device, no pipe that never ends
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) return bytes;
    std::ifstream in(file, std::ios::binary);
    if (!in) return bytes;
    // an MP3's tag in front - a cover picture of any size - is not its sound
    unsigned char start[10] = {};
    in.read(reinterpret_cast<char*>(start), 10);
    const std::size_t tag = id3Bytes(start, (std::size_t)in.gcount());
    in.clear();
    in.seekg((std::streamoff)tag, std::ios::beg);
    if (!in) return bytes;
    bytes.resize(SOUND_BYTES_MOST + 1);
    in.read(reinterpret_cast<char*>(bytes.data()), (std::streamsize)bytes.size());
    bytes.resize((std::size_t)in.gcount());
    return bytes;
}

Sound takeSound(const std::filesystem::path& file, const std::filesystem::path& keep) {
    Sound sound = checkSound(soundBytes(file));
    if (sound.fault != SoundFault::None) return sound;
    sound.name = soundName(GameLogPlaces::toUtf8(file.filename()));
    const std::vector<unsigned char> bytes = soundToKeep(sound);
    std::filesystem::path part = keep;
    part += ".part";
    std::error_code ec;
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
        out.close();
        if (!out) {
            std::filesystem::remove(part, ec);
            return sound;   // played from memory this once; nothing is kept
        }
    }
    std::filesystem::rename(part, keep, ec);
    if (ec) std::filesystem::remove(part, ec);
    return sound;
}

Sound keptSound(const std::filesystem::path& keep) {
    return checkSound(soundBytes(keep));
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
