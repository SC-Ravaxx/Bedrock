#include "SessionRecorder.h"

// Dev builds on Windows only, like the header: a release build and the Linux
// build compile an empty file.
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)

#include "FrameRecorder.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include <Windows.h>

namespace SCMiner {

namespace {

namespace fs = std::filesystem;
using std::chrono::steady_clock;
using std::chrono::system_clock;

double msBetween(steady_clock::time_point from, steady_clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

// A name or a note may hold a comma: quoted, a quote inside made an
// apostrophe, as rock_readings.csv does
std::string quoted(std::string text) {
    if (text.empty()) return {};
    for (char& c : text) {
        if (c == '"') c = '\'';
        if (c == '\n' || c == '\r') c = ' ';
    }
    return "\"" + text + "\"";
}

std::string fixed(double value, int decimals) {
    char text[48];
    std::snprintf(text, sizeof(text), "%.*f", decimals, value);
    return text;
}

std::tm localParts(std::time_t seconds) {
    std::tm parts{};
    localtime_s(&parts, &seconds);
    return parts;
}

std::string gigabytes(std::uintmax_t bytes) {
    return fixed(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 1) + " GB";
}

// The drive's free space; "unknown" never stops a recording
std::uintmax_t driveFree(const std::string& folder) {
    std::error_code ec;
    const auto info = fs::space(folder, ec);
    return ec ? UINTMAX_MAX : info.available;
}

// ffmpeg through a pipe, one process per segment file. ffv1 is lossless, so
// what is replayed later is exactly what the readers were given; -g 1 makes
// every frame stand alone, so a file cut short by a crash still plays up to
// its last whole frame. On eight 5120x1440 pictures of the app's own (HDR,
// tone mapped) with the game running: 4.6 MB a frame; 0.43 s of CPU a frame
// with the Golomb-Rice coder against 0.63 s with the range coder (0.5 MB
// smaller); 16 slices on 4 threads 0.22 s a frame. Below normal priority,
// under the game, like the app itself.
class FfmpegSink : public SessionRecorder::Sink {
public:
    explicit FfmpegSink(std::string ffmpeg) : ffmpeg_(std::move(ffmpeg)) {}
    ~FfmpegSink() override { close(); }

    bool open(const std::string& file, cv::Size size, double fps) override {
        close();
        char rate[32];
        std::snprintf(rate, sizeof(rate), "%g", fps > 0 ? fps : 2.0);
        const std::string command = "\"" + ffmpeg_ + "\" -y -hide_banner -loglevel error -f rawvideo -pixel_format bgr24"
                                    " -video_size " + std::to_string(size.width) + "x" + std::to_string(size.height) +
                                    " -framerate " + rate +
                                    " -i - -an -c:v ffv1 -level 3 -coder 0 -g 1 -slices 16 -threads 4 \"" + file + "\"";
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE readEnd = nullptr;
        HANDLE writeEnd = nullptr;
        if (!CreatePipe(&readEnd, &writeEnd, &sa, 1 << 20)) {
            error_ = "could not make the pipe to ffmpeg";
            return false;
        }
        // the child must not hold our end, or it never sees the end of input
        SetHandleInformation(writeEnd, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = readEnd;
        si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION process{};
        std::string mutableCommand = command;
        if (!CreateProcessA(nullptr, mutableCommand.data(), nullptr, nullptr, TRUE,
                            CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &process)) {
            CloseHandle(readEnd);
            CloseHandle(writeEnd);
            error_ = "could not start " + ffmpeg_;
            return false;
        }
        CloseHandle(readEnd);
        CloseHandle(process.hThread);
        {
            std::lock_guard<std::mutex> lock(processMutex_);
            process_ = process.hProcess;
        }
        pipe_ = writeEnd;
        return true;
    }

    bool write(const cv::Mat& bgr) override {
        if (!pipe_) return false;
        const cv::Mat whole = bgr.isContinuous() ? bgr : bgr.clone();
        const unsigned char* at = whole.data;
        size_t left = whole.total() * whole.elemSize();
        while (left > 0) {
            const DWORD part = static_cast<DWORD>((std::min)(left, static_cast<size_t>(1) << 24));
            DWORD written = 0;
            if (!WriteFile(pipe_, at, part, &written, nullptr) || written == 0) {
                error_ = "ffmpeg stopped taking frames";
                return false;
            }
            at += written;
            left -= written;
        }
        return true;
    }

    void close() override {
        if (pipe_) {
            CloseHandle(pipe_);   // the end of input: ffmpeg finishes the file
            pipe_ = nullptr;
        }
        HANDLE process = nullptr;
        {
            std::lock_guard<std::mutex> lock(processMutex_);
            process = process_;
        }
        if (process) {
            if (WaitForSingleObject(process, 30000) == WAIT_TIMEOUT) {
                TerminateProcess(process, 1);
                error_ = "ffmpeg did not finish the file in 30 s";
            }
            std::lock_guard<std::mutex> lock(processMutex_);
            CloseHandle(process_);
            process_ = nullptr;
        }
    }

    void abort() override {
        // from another thread, while a write hangs: the pipe breaks and the write returns
        std::lock_guard<std::mutex> lock(processMutex_);
        if (process_) TerminateProcess(process_, 1);
    }

    std::string error() const override { return error_; }

private:
    std::string ffmpeg_;
    std::string error_;
    HANDLE pipe_ = nullptr;
    HANDLE process_ = nullptr;
    std::mutex processMutex_;
};

}  // namespace

std::unique_ptr<SessionRecorder::Sink> SessionRecorder::ffmpegSink(const std::string& ffmpeg) {
    return std::make_unique<FfmpegSink>(ffmpeg);
}

std::string SessionRecorder::findFfmpeg() {
    return FrameRecorder::findFfmpeg();
}

std::string SessionRecorder::ffprobeBeside(const std::string& ffmpeg) {
    if (ffmpeg.empty()) return {};
    std::error_code ec;
    const fs::path probe = fs::path(ffmpeg).parent_path() / "ffprobe.exe";
    return fs::exists(probe, ec) ? probe.string() : std::string();
}

SessionRecorder::~SessionRecorder() {
    stop("closed");
}

std::string SessionRecorder::wallText(system_clock::time_point wall) {
    const std::time_t seconds = system_clock::to_time_t(wall);
    long long millis = std::chrono::duration_cast<std::chrono::milliseconds>(wall.time_since_epoch()).count() % 1000;
    if (millis < 0) millis += 1000;
    const std::tm parts = localParts(seconds);
    char text[48] = {};
    std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &parts);
    char ms[8];
    std::snprintf(ms, sizeof(ms), ".%03d", static_cast<int>(millis));
    return std::string(text) + ms;
}

std::string SessionRecorder::folderName(system_clock::time_point wall) {
    const std::tm parts = localParts(system_clock::to_time_t(wall));
    char text[48] = {};
    std::strftime(text, sizeof(text), "session_%Y%m%d_%H%M%S", &parts);
    return text;
}

std::string SessionRecorder::streamName(const std::string& kind, cv::Size size) {
    return kind + "_" + std::to_string(size.width) + "x" + std::to_string(size.height);
}

std::string SessionRecorder::segmentName(const std::string& stream, int segment) {
    char number[16];
    std::snprintf(number, sizeof(number), "%03d", segment);
    return stream + "_" + number + ".mkv";
}

std::string SessionRecorder::csvHeader() {
    return "frame,segment,segment_frame,wall_time,steady_ms,kind,width,height,hand_over_ms,capture_ms,"
           "signature,signature_result,signature_shown,"
           "panel,figures,mass,resistance,instability,scu,ore,settled,"
           "steady_mass,steady_resistance,steady_instability,steady_scu,not_taken,"
           "game,ship,place";
}

std::string SessionRecorder::csvLine(long long frame, int segment, int segmentFrame, system_clock::time_point wall,
                                     double steadyMs, const std::string& kind, cv::Size size, double handOverMs,
                                     const Reading& r) {
    std::string line;
    line.reserve(256);
    line += std::to_string(frame) + "," + std::to_string(segment) + "," + std::to_string(segmentFrame) + ",";
    line += wallText(wall) + "," + fixed(steadyMs, 1) + "," + kind + ",";
    line += std::to_string(size.width) + "," + std::to_string(size.height) + ",";
    line += fixed(handOverMs, 2) + "," + (r.captureMs >= 0 ? fixed(r.captureMs, 1) : std::string()) + ",";
    line += (r.signature >= 0 ? std::to_string(r.signature) : std::string()) + "," + r.signatureResult + ",";
    line += std::to_string(r.signatureShown) + ",";
    line += r.panel + "," + (r.figures >= 0 ? std::to_string(r.figures) : std::string()) + ",";
    if (r.hasFigures) {
        line += fixed(r.mass, 0) + "," + fixed(r.resistance, 0) + "," + fixed(r.instability, 2) + "," +
                fixed(r.scu, 2) + "," + quoted(r.ore) + ",";
    } else {
        line += ",,,,,";
    }
    line += (r.settled >= 0 ? std::to_string(r.settled) : std::string()) + ",";
    if (r.hasSteady) {
        line += fixed(r.steadyMass, 0) + "," + fixed(r.steadyResistance, 0) + "," + fixed(r.steadyInstability, 2) +
                "," + fixed(r.steadyScu, 2) + ",";
    } else {
        line += ",,,,";
    }
    line += quoted(r.notTaken) + ",";
    line += std::to_string(r.game) + "," + quoted(r.ship) + "," + quoted(r.place);
    return line;
}

bool SessionRecorder::start(const Options& options, system_clock::time_point wall, steady_clock::time_point at) {
    stop("a new session");
    streams_.clear();
    droppedNoStream_ = 0;
    lastError_.clear();
    stopReason_.clear();
    folder_.clear();
    options_ = options;
    options_.queueFrames = (std::max)(1, options_.queueFrames);
    options_.segmentSeconds = (std::max)(1, options_.segmentSeconds);
    options_.maxStreams = (std::max)(1, options_.maxStreams);

    // Nothing without an encoder - and nothing made on disk for it either
    if (!options_.sink) {
        if (options_.ffmpeg.empty()) {
            lastError_ = "ffmpeg not found (beside the exe, on PATH or at a known place) - nothing recorded";
            return false;
        }
        const std::string ffmpeg = options_.ffmpeg;
        options_.sink = [ffmpeg]() { return ffmpegSink(ffmpeg); };
    }
    if (!options_.freeBytes) options_.freeBytes = driveFree;

    std::error_code ec;
    fs::create_directories(options_.root, ec);
    if (ec || !fs::is_directory(options_.root, ec)) {
        lastError_ = "cannot make " + options_.root + " - nothing recorded";
        return false;
    }
    const std::uintmax_t free = options_.freeBytes(options_.root);
    if (free < options_.minFreeBytes) {
        lastError_ = "only " + gigabytes(free) + " free at " + options_.root + ", " +
                     gigabytes(options_.minFreeBytes) + " wanted - nothing recorded";
        return false;
    }
    // one folder per session; a second start in the same second gets _2
    const std::string base = (fs::path(options_.root) / folderName(wall)).string();
    std::string folder = base;
    for (int n = 2; fs::exists(folder, ec) && n < 1000; n++) folder = base + "_" + std::to_string(n);
    if (!fs::create_directory(folder, ec) || ec) {
        lastError_ = "cannot make " + folder + " - nothing recorded";
        return false;
    }
    folder_ = folder;
    startWall_ = wall;
    startAt_ = at;
    freeCheckedAt_ = at;
    active_ = true;
    writeSummary("recording");
    return true;
}

SessionRecorder::Stream* SessionRecorder::streamFor(const std::string& name, cv::Size size) {
    for (auto& stream : streams_) {
        if (stream->name == name) return stream.get();
    }
    if (static_cast<int>(streams_.size()) >= options_.maxStreams) return nullptr;
    auto stream = std::make_unique<Stream>();
    stream->name = name;
    stream->size = size;
    stream->sink = options_.sink();
    if (!stream->sink) return nullptr;
    Stream* raw = stream.get();
    raw->writer = std::thread([this, raw]() { writeLoop(raw); });
    streams_.push_back(std::move(stream));
    return raw;
}

SessionRecorder::Picture SessionRecorder::take(const std::string& kind, const cv::Mat& frame,
                                               system_clock::time_point wall, steady_clock::time_point at) {
    Picture picture;
    if (!active_ || frame.empty() || frame.depth() != CV_8U) return picture;
    const auto copyStart = steady_clock::now();
    picture.stream = streamName(kind, frame.size());
    // a buffer the writer is done with: the copy goes into memory already
    // mapped, at the speed of a memcpy
    cv::Mat buffer;
    for (auto& stream : streams_) {
        if (stream->name != picture.stream) continue;
        std::lock_guard<std::mutex> lock(stream->mutex);
        if (!stream->spare.empty()) {
            buffer = std::move(stream->spare.back());
            stream->spare.pop_back();
        }
        break;
    }
    if (frame.channels() == 3) frame.copyTo(buffer);
    else if (frame.channels() == 4) cv::cvtColor(frame, buffer, cv::COLOR_BGRA2BGR);
    else if (frame.channels() == 1) cv::cvtColor(frame, buffer, cv::COLOR_GRAY2BGR);
    else return Picture();
    picture.bgr = buffer;
    picture.wall = wall;
    picture.at = at;
    picture.copyMs = msBetween(copyStart, steady_clock::now());
    return picture;
}

bool SessionRecorder::offer(Picture&& picture, const std::string& kind, const Reading& reading) {
    if (!active_ || picture.empty()) return false;
    const auto handStart = steady_clock::now();
    Stream* stream = streamFor(picture.stream, picture.bgr.size());
    if (!stream) {
        droppedNoStream_++;
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(stream->mutex);
        if (stream->failed || stream->closing ||
            static_cast<int>(stream->queue.size()) >= options_.queueFrames) {
            // the encoder is behind: this picture goes, the scan does not wait
            stream->dropped++;
            if (static_cast<int>(stream->spare.size()) <= options_.queueFrames) {
                stream->spare.push_back(std::move(picture.bgr));
            }
            return false;
        }
        // about five minutes a file, by the pictures' own times
        if (!stream->started) {
            stream->started = true;
            stream->segmentStart = picture.at;
        } else if (picture.at - stream->segmentStart >= std::chrono::seconds(options_.segmentSeconds)) {
            stream->segment++;
            stream->segmentFrame = 0;
            stream->segmentStart = picture.at;
        }
        Item item;
        item.frame = stream->frames++;
        item.segment = stream->segment;
        item.segmentFrame = stream->segmentFrame++;
        item.kind = kind;
        item.reading = reading;
        item.wall = picture.wall;
        item.steadyMs = msBetween(startAt_, picture.at);
        item.handOverMs = picture.copyMs + msBetween(handStart, steady_clock::now());
        stream->handOverMsSum += item.handOverMs;
        stream->handOverMsMax = (std::max)(stream->handOverMsMax, item.handOverMs);
        if (reading.captureMs >= 0) {
            stream->captureMsSum += reading.captureMs;
            stream->captureCount++;
        }
        item.bgr = std::move(picture.bgr);
        stream->queue.push_back(std::move(item));
    }
    stream->wake.notify_one();
    return true;
}

void SessionRecorder::writeLoop(Stream* stream) {
    std::ofstream csv;
    int openSegment = -1;
    bool broken = false;
    for (;;) {
        Item item;
        {
            std::unique_lock<std::mutex> lock(stream->mutex);
            stream->wake.wait(lock, [stream]() { return !stream->queue.empty() || stream->closing; });
            if (stream->queue.empty()) break;   // closing, and everything handed over is written
            item = std::move(stream->queue.front());
            stream->queue.pop_front();
        }
        if (!broken) {
            std::string error;
            if (item.segment != openSegment) {
                if (openSegment >= 0) stream->sink->close();
                const std::string file = (fs::path(folder_) / segmentName(stream->name, item.segment)).string();
                if (stream->sink->open(file, stream->size, options_.fps)) {
                    openSegment = item.segment;
                } else {
                    broken = true;
                    error = stream->sink->error();
                    if (error.empty()) error = "could not open " + file;
                }
            }
            if (!broken && !stream->sink->write(item.bgr)) {
                broken = true;
                error = stream->sink->error();
                if (error.empty()) error = "the encoder stopped taking frames";
            }
            if (!broken) {
                // the line goes in once the frame is in the file, and at once:
                // a crash leaves a CSV as long as the video
                if (!csv.is_open()) {
                    csv.open(fs::path(folder_) / (stream->name + ".csv"), std::ios::binary);
                    csv << csvHeader() << "\n";
                }
                csv << csvLine(item.frame, item.segment, item.segmentFrame, item.wall, item.steadyMs, item.kind,
                               stream->size, item.handOverMs, item.reading)
                    << "\n";
                csv.flush();
                stream->written++;
            } else {
                std::lock_guard<std::mutex> lock(stream->mutex);
                stream->failed = true;
                stream->error = error;
            }
        }
        // the buffer goes back for the next copy
        std::lock_guard<std::mutex> lock(stream->mutex);
        if (static_cast<int>(stream->spare.size()) <= options_.queueFrames) stream->spare.push_back(std::move(item.bgr));
    }
    if (openSegment >= 0) stream->sink->close();
    if (csv.is_open()) csv.close();
    stream->done = true;
}

bool SessionRecorder::tend(steady_clock::time_point now) {
    if (!active_) return false;
    std::string failed;
    for (auto& stream : streams_) {
        std::lock_guard<std::mutex> lock(stream->mutex);
        if (stream->failed) {
            failed = stream->name + ": " + stream->error;
            break;
        }
    }
    if (!failed.empty()) {
        lastError_ = failed;
        stop("the encoder failed - " + failed);
        return false;
    }
    if (now - freeCheckedAt_ >= std::chrono::seconds(options_.freeCheckSeconds)) {
        freeCheckedAt_ = now;
        const std::uintmax_t free = options_.freeBytes(folder_);
        if (free < options_.minFreeBytes) {
            lastError_ = "only " + gigabytes(free) + " free on the drive";
            stop("only " + gigabytes(free) + " free on the drive, " + gigabytes(options_.minFreeBytes) + " kept");
            return false;
        }
    }
    return true;
}

void SessionRecorder::stop(const std::string& why) {
    if (!active_ && streams_.empty()) return;
    const bool wasActive = active_;
    active_ = false;
    for (auto& stream : streams_) {
        {
            std::lock_guard<std::mutex> lock(stream->mutex);
            stream->closing = true;
        }
        stream->wake.notify_all();
    }
    // every picture handed over is written and each file finished; a writer
    // hung in a write (an encoder that stopped reading) is cut off after 20 s
    for (auto& stream : streams_) {
        const auto deadline = steady_clock::now() + std::chrono::seconds(20);
        while (!stream->done && steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (!stream->done && stream->sink) stream->sink->abort();
        if (stream->writer.joinable()) stream->writer.join();
    }
    if (wasActive) {
        stopReason_ = why;
        stopAt_ = steady_clock::now();
        writeSummary("stopped: " + why);
    }
}

double SessionRecorder::seconds(steady_clock::time_point now) const {
    if (folder_.empty()) return 0.0;
    return std::chrono::duration<double>((active_ ? now : stopAt_) - startAt_).count();
}

SessionRecorder::Totals SessionRecorder::totals() const {
    Totals totals;
    totals.dropped = droppedNoStream_;
    for (const auto& stream : streams_) {
        totals.frames += stream->frames;
        totals.written += stream->written;
        totals.dropped += stream->dropped;
        totals.handOverMsSum += stream->handOverMsSum;
        totals.handOverMsMax = (std::max)(totals.handOverMsMax, stream->handOverMsMax);
        totals.streams++;
    }
    return totals;
}

std::string SessionRecorder::summary() const {
    std::ostringstream out;
    for (const auto& stream : streams_) {
        out << "stream " << stream->name << ": " << stream->frames << " pictures, " << stream->written << " written, "
            << stream->dropped << " dropped, " << (stream->segment + 1) << " file(s), hand-over "
            << fixed(stream->frames > 0 ? stream->handOverMsSum / static_cast<double>(stream->frames) : 0.0, 2)
            << " ms on average, " << fixed(stream->handOverMsMax, 2) << " at most";
        if (stream->captureCount > 0) {
            out << ", capture " << fixed(stream->captureMsSum / static_cast<double>(stream->captureCount), 1)
                << " ms on average";
        }
        if (!stream->error.empty()) out << ", " << stream->error;
        out << "\n";
    }
    const Totals all = totals();
    out << "all: " << all.frames << " pictures in " << all.streams << " stream(s), " << all.written << " written, "
        << all.dropped << " dropped";
    if (droppedNoStream_ > 0) out << " (" << droppedNoStream_ << " of a size past stream " << options_.maxStreams << ")";
    out << "\n";
    return out.str();
}

void SessionRecorder::writeSummary(const std::string& state) const {
    if (folder_.empty()) return;
    std::ofstream out(fs::path(folder_) / "session.txt", std::ios::binary);
    if (!out.is_open()) return;
    out << "session " << folder_ << "\n";
    out << "started " << wallText(startWall_) << "\n";
    out << state;
    if (state != "recording") {
        out << " after " << fixed(std::chrono::duration<double>(stopAt_ - startAt_).count(), 1) << " s";
    }
    out << "\n";
    out << "segments of " << options_.segmentSeconds << " s, files written at " << fixed(options_.fps, 1)
        << " frames a second (the real times are in the CSV), stop below " << gigabytes(options_.minFreeBytes)
        << " free\n";
    if (!options_.ffmpeg.empty()) out << "ffmpeg " << options_.ffmpeg << "\n";
    if (!options_.note.empty()) out << options_.note << "\n";
    out << summary();
}

}  // namespace SCMiner

#endif  // BEDROCK_DEV_TOOLS
