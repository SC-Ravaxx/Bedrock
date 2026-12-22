#pragma once

// Dev builds on Windows only: a release build and the Linux build compile
// none of this.
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)

#include <opencv2/core.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace SCMiner {

// Ctrl+Alt+R: a session recording of exactly the pictures the scan takes -
// the full game picture of each look (what the rock panel and HUD readers
// read, after the app's own HDR handling), the signature search crop, and
// full pictures at a steady minimum rate between the looks - each kind and
// size as a lossless video of its own (ffv1 through a pipe to ffmpeg, like
// FrameRecorder), with a CSV beside it: when each picture was taken and what
// the app read on it. Material for benches and the line reader's training
// rows, replayed with the app's own readings beside each frame.
//
// One folder per session, segments of five minutes, nothing deleted. It
// stops by itself when the drive has less than 20 GB left, and on exit.
//
// The scan never waits for it: a picture is copied into a spare buffer and
// queued, and an encoder that lags loses the picture - counted - rather than
// holding the scan up.
class SessionRecorder {
public:
    // What the app made of the picture. Empty fields stay empty in the CSV.
    struct Reading {
        int signature = -1;            // aim: what this scan read (0 nothing); -1 not a scan's picture
        std::string signatureResult;   // aim: the scan log's word for it (accepted, held-back, no-read ...)
        int signatureShown = 0;        // the signature the window shows
        std::string panel;             // view: "none", "labels" (no figures), "found"
        int figures = -1;              // view: figures read on the look
        bool hasFigures = false;       // the look's own figures below are filled in
        float mass = 0, resistance = 0, instability = 0, scu = 0;
        std::string ore;
        int settled = -1;              // 1 the look's figures went to the view, 0 they did not, -1 nothing read
        bool hasSteady = false;        // the steadied figures below are filled in
        float steadyMass = 0, steadyResistance = 0, steadyInstability = 0, steadyScu = 0;
        std::string notTaken;          // why the figures were not taken, where the app said
        int game = 0;                  // which game's panel: 5 (older builds wrote 4, or 0 for not known)
        std::string ship, place;
        double captureMs = -1;         // the screen grab of this picture, where it was timed
    };

    // A picture taken: copied out of the scan's frame at once (the readers
    // see the frame after this, and nothing they do can reach the copy) and
    // handed over with its reading once the look has read it.
    struct Picture {
        cv::Mat bgr;
        std::string stream;            // "view_5120x1440"
        double copyMs = 0;
        std::chrono::system_clock::time_point wall;
        std::chrono::steady_clock::time_point at;
        bool empty() const { return bgr.empty(); }
    };

    // Where a stream's frames go: ffmpeg in the app, a stand-in in the
    // self-test. One segment file at a time.
    class Sink {
    public:
        virtual ~Sink() = default;
        virtual bool open(const std::string& file, cv::Size size, double fps) = 0;
        virtual bool write(const cv::Mat& bgr) = 0;   // may block while the encoder is busy
        virtual void close() = 0;                     // the file is finished and plays
        virtual void abort() {}                       // ends a write that hangs (another thread)
        virtual std::string error() const { return {}; }
    };
    using SinkMaker = std::function<std::unique_ptr<Sink>()>;

    struct Options {
        std::string root;                       // the sessions go in folders under it
        std::string ffmpeg;                     // empty: there is none - start() says so and records nothing
        int segmentSeconds = 300;               // about five minutes a file
        double fps = 2.0;                       // the rate written into the files; the CSV has the real times
        std::uintmax_t minFreeBytes = 20ull << 30;
        int queueFrames = 3;                    // waiting per stream; one more is dropped and counted
        int maxStreams = 8;                     // kinds x sizes; a picture of a ninth size is dropped
        int freeCheckSeconds = 10;
        std::function<std::uintmax_t(const std::string&)> freeBytes;   // empty: the drive's own figure
        SinkMaker sink;                         // empty: ffmpeg at `ffmpeg`
        std::string note;                       // a line for session.txt: what the app records besides
    };

    SessionRecorder() = default;
    ~SessionRecorder();
    SessionRecorder(const SessionRecorder&) = delete;
    SessionRecorder& operator=(const SessionRecorder&) = delete;

    // A new session folder and nothing in it yet; false with lastError() when
    // there is no ffmpeg, no folder or too little room
    bool start(const Options& options, std::chrono::system_clock::time_point wall,
               std::chrono::steady_clock::time_point at);
    // Every frame queued is written, every file closed; idempotent
    void stop(const std::string& why);
    bool active() const { return active_; }

    // Copies the frame for the stream `kind_WxH` - nothing while not recording
    Picture take(const std::string& kind, const cv::Mat& frame, std::chrono::system_clock::time_point wall,
                 std::chrono::steady_clock::time_point at);
    // Queues the picture with what was read on it; false when it was dropped
    // (not recording, the encoder behind, too many streams)
    bool offer(Picture&& picture, const std::string& kind, const Reading& reading);

    // The drive's free space every freeCheckSeconds, and an encoder that
    // gave up: stops the recording and says why. True while it records.
    bool tend(std::chrono::steady_clock::time_point now);

    const std::string& folder() const { return folder_; }
    const std::string& lastError() const { return lastError_; }
    const std::string& stopReason() const { return stopReason_; }
    double seconds(std::chrono::steady_clock::time_point now) const;

    struct Totals {
        long long frames = 0;          // handed over and queued
        long long written = 0;         // in the files
        long long dropped = 0;
        int streams = 0;
        double handOverMsSum = 0, handOverMsMax = 0;
    };
    Totals totals() const;
    // One line per stream and the totals, as written to session.txt
    std::string summary() const;

    // Names: session_20261119_201503 (an existing one gets _2, _3 ...),
    // view_5120x1440, view_5120x1440_000.mkv, view_5120x1440.csv
    static std::string folderName(std::chrono::system_clock::time_point wall);
    static std::string streamName(const std::string& kind, cv::Size size);
    static std::string segmentName(const std::string& stream, int segment);
    static std::string csvHeader();
    // `frame` within the stream, `segment` and the frame within it
    static std::string csvLine(long long frame, int segment, int segmentFrame,
                               std::chrono::system_clock::time_point wall, double steadyMs, const std::string& kind,
                               cv::Size size, double handOverMs, const Reading& reading);
    // A wall-clock time as the CSV writes it: 2026-11-19 20:15:03.123
    static std::string wallText(std::chrono::system_clock::time_point wall);

    // ffmpeg beside the exe, on PATH or at the known places (FrameRecorder),
    // and ffprobe beside it ("" where there is none)
    static std::string findFfmpeg();
    static std::string ffprobeBeside(const std::string& ffmpeg);
    // The ffmpeg sink the app uses
    static std::unique_ptr<Sink> ffmpegSink(const std::string& ffmpeg);

private:
    struct Item {
        cv::Mat bgr;
        std::string kind;
        Reading reading;
        long long frame = 0;
        int segment = 0;
        int segmentFrame = 0;
        std::chrono::system_clock::time_point wall;
        double steadyMs = 0;
        double handOverMs = 0;
    };
    struct Stream {
        std::string name;
        cv::Size size;
        std::mutex mutex;
        std::condition_variable wake;
        std::deque<Item> queue;
        std::vector<cv::Mat> spare;      // buffers back from the writer, for the next copies
        bool closing = false;
        bool failed = false;
        std::string error;
        std::atomic<bool> done{false};
        std::unique_ptr<Sink> sink;
        std::thread writer;
        // the scan's side
        long long frames = 0;
        long long dropped = 0;
        int segment = 0;
        int segmentFrame = 0;
        std::chrono::steady_clock::time_point segmentStart{};
        bool started = false;
        double handOverMsSum = 0, handOverMsMax = 0;
        double captureMsSum = 0;
        long long captureCount = 0;
        // the writer's side
        std::atomic<long long> written{0};
    };

    Stream* streamFor(const std::string& name, cv::Size size);
    void writeLoop(Stream* stream);
    void writeSummary(const std::string& state) const;

    Options options_;
    bool active_ = false;
    std::string folder_;
    std::string lastError_;
    std::string stopReason_;
    std::chrono::system_clock::time_point startWall_{};
    std::chrono::steady_clock::time_point startAt_{};
    std::chrono::steady_clock::time_point stopAt_{};
    std::chrono::steady_clock::time_point freeCheckedAt_{};
    std::vector<std::unique_ptr<Stream>> streams_;
    long long droppedNoStream_ = 0;
};

}  // namespace SCMiner

#endif  // BEDROCK_DEV_TOOLS
