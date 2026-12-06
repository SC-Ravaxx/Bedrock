// An MP3 as the sound for target ores (TargetPing.h): its frames found by
// their headers before anything is decoded, then decoded to 16-bit samples
// by dr_mp3 (third_party/dr_mp3) - whose implementation is compiled here and
// nowhere else. Nothing here plays.
#include "TargetPing.h"

#include <algorithm>
#include <cstring>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../third_party/dr_mp3/dr_mp3.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace SCMiner::TargetPing {

namespace {

// What a frame's four header bytes say (ISO 11172-3, 13818-3), Layer III
// alone: `bytes` 0 where they are no such header. A header that leaves the
// frame's length open (free format) is none.
struct FrameHead {
    int bytes = 0, samples = 0, rate = 0, channels = 0, version = 0;
};

FrameHead frameHead(const unsigned char* h) {
    static const int KBPS_1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
    static const int KBPS_2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
    static const int RATE_1[3] = {44100, 48000, 32000};
    FrameHead out;
    if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) return out;
    const int version = (h[1] >> 3) & 3;   // 3: MPEG 1, 2: MPEG 2, 0: MPEG 2.5
    const int layer = (h[1] >> 1) & 3;     // 1: Layer III
    const int rate = (h[2] >> 2) & 3, kbps = h[2] >> 4;
    if (version == 1 || layer != 1 || rate == 3 || kbps == 0 || kbps == 15) return out;
    const bool one = version == 3;
    out.version = version;
    out.rate = RATE_1[rate] >> (one ? 0 : version == 2 ? 1 : 2);
    out.samples = one ? 1152 : 576;
    out.channels = (h[3] >> 6) == 3 ? 1 : 2;
    out.bytes = (one ? 144 : 72) * (one ? KBPS_1 : KBPS_2)[kbps] * 1000 / out.rate + ((h[2] >> 1) & 1);
    return out;
}

}  // namespace

std::size_t id3Bytes(const unsigned char* start, std::size_t have) {
    // "ID3", two bytes of version, one of flags, the length in four bytes of
    // seven bits each; ten more where the flags name a footer
    if (have < 10 || std::memcmp(start, "ID3", 3) != 0 || ((start[6] | start[7] | start[8] | start[9]) & 0x80)) return 0;
    return 10 + (((std::size_t)start[6] << 21) | ((std::size_t)start[7] << 14) | ((std::size_t)start[8] << 7) | start[9]) +
           ((start[5] & 0x10) ? 10 : 0);
}

Mp3Frames mp3Frames(const std::vector<unsigned char>& bytes) {
    Mp3Frames out;
    const std::size_t size = bytes.size();
    std::size_t at = id3Bytes(bytes.data(), size);
    // (some writers leave nothing but zeros between the tag and the sound)
    for (int zeros = 0; at < size && bytes[at] == 0 && zeros < 4096; zeros++) at++;
    if (at >= size || size - at < 4) return out;
    const FrameHead first = frameHead(&bytes[at]);
    if (first.bytes == 0) return out;
    out.first = at;
    out.rate = first.rate;
    out.channels = first.channels;
    long long samples = 0;
    while (size - at >= 4) {
        const FrameHead head = frameHead(&bytes[at]);
        // what follows the frames is not theirs: a tag, or nothing of a sound
        if (head.bytes == 0 || head.version != first.version || head.rate != first.rate ||
            head.channels != first.channels) {
            break;
        }
        if ((std::size_t)head.bytes > size - at) {
            out.cutOff = true;
            break;
        }
        at += (std::size_t)head.bytes;
        out.frames++;
        samples += head.samples;
    }
    // ...a header begun in the last three bytes is a frame cut off too
    if (!out.cutOff && at < size && size - at < 4 && bytes[at] == 0xFF) out.cutOff = true;
    out.end = at;
    out.seconds = (double)samples / out.rate;
    out.found = out.frames >= 2;
    return out;
}

Sound mp3Sound(const std::vector<unsigned char>& bytes) {
    Sound out;   // a fault until it is decoded: not a sound file
    const Mp3Frames frames = mp3Frames(bytes);
    if (!frames.found) return out;
    out.seconds = frames.seconds;
    // (said of a file read only to the limit too: its frames go on past it;
    // an encoder's own frames are allowed for)
    if (frames.seconds > mp3SecondsMost(frames.rate)) {
        out.fault = SoundFault::TooLong;
        return out;
    }
    if (frames.cutOff) return out;
    // frame by frame: the decoder is handed the frames found and nothing else
    drmp3dec decoder;
    drmp3dec_init(&decoder);
    drmp3_int16 frame[DRMP3_MAX_SAMPLES_PER_FRAME];
    std::vector<unsigned char> samples;
    samples.reserve((std::size_t)(frames.seconds * frames.rate + 1) * 2 * (std::size_t)frames.channels);
    std::size_t at = frames.first;
    while (at < frames.end) {
        drmp3dec_frame_info info;
        std::memset(&info, 0, sizeof info);
        const int got = drmp3dec_decode_frame(&decoder, bytes.data() + at, (int)(frames.end - at), frame, &info);
        if (info.frame_bytes <= 0) break;
        if (got > 0) {
            // not what its headers said: no sound of one kind
            if (info.channels != frames.channels || info.sample_rate != frames.rate) return out;
            for (int i = 0; i < got * info.channels; i++) {
                samples.push_back((unsigned char)(frame[i] & 0xFF));
                samples.push_back((unsigned char)((frame[i] >> 8) & 0xFF));
            }
        }
        at += (std::size_t)info.frame_bytes;
    }
    const std::size_t each = 2 * (std::size_t)frames.channels;
    if (samples.size() < each) return out;
    out.seconds = (double)(samples.size() / each) / frames.rate;
    if (out.seconds > mp3SecondsMost(frames.rate)) {
        out.fault = SoundFault::TooLong;
        return out;
    }
    // Longer than SOUND_SECONDS_MOST by the encoder's own frames: brought to
    // it, the silence in front first (the Info frame, the delay), then the
    // end - kept as a WAV, the sound is read again as one at the next start
    const std::size_t most = (std::size_t)(SOUND_SECONDS_MOST * frames.rate);
    const std::size_t total = samples.size() / each;
    if (total > most) {
        std::size_t lead = 0;
        while (lead < total - most &&
               std::all_of(samples.begin() + (std::ptrdiff_t)(lead * each), samples.begin() + (std::ptrdiff_t)((lead + 1) * each),
                           [](unsigned char b) { return b == 0; })) {
            lead++;
        }
        samples.erase(samples.begin(), samples.begin() + (std::ptrdiff_t)(lead * each));
        samples.resize(most * each);
        out.seconds = (double)most / frames.rate;
    }
    wavHeader(out.wav, (unsigned)frames.channels, (unsigned)frames.rate, 16, (unsigned)samples.size());
    out.wav.insert(out.wav.end(), samples.begin(), samples.end());
    out.fault = SoundFault::None;
    return out;
}

}  // namespace SCMiner::TargetPing
