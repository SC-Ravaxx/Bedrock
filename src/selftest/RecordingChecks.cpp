// The self-test of the session recording (Ctrl+Alt+R, dev builds on Windows) and its
// stand-in for ffmpeg. Empty in other builds.
#include "SelfTestSupport.h"

#include "FiveLooks.h"

namespace {

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
// --- The session recording (Ctrl+Alt+R, dev builds): a stand-in for ffmpeg
// that keeps what it was given and can hang in a write like an encoder that
// lags, and the CSV read back field by field ---
struct RecSinkLog {
    std::mutex mutex;
    std::vector<std::string> opened;   // the files' names, in the order opened
    int closed = 0;
    long long frames = 0;
    std::atomic<bool> hold{false};     // a write waits while set (5 s at most)
    std::atomic<bool> inWrite{false};
};

class RecTestSink : public SCMiner::SessionRecorder::Sink {
public:
    explicit RecTestSink(std::shared_ptr<RecSinkLog> log) : log_(std::move(log)) {}
    bool open(const std::string& file, cv::Size, double) override {
        std::lock_guard<std::mutex> lock(log_->mutex);
        log_->opened.push_back(std::filesystem::path(file).filename().string());
        return true;
    }
    bool write(const cv::Mat&) override {
        log_->inWrite = true;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (log_->hold && std::chrono::steady_clock::now() < until) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::lock_guard<std::mutex> lock(log_->mutex);
        log_->frames++;
        return true;
    }
    void close() override {
        std::lock_guard<std::mutex> lock(log_->mutex);
        log_->closed++;
    }

private:
    std::shared_ptr<RecSinkLog> log_;
};

std::vector<std::string> recLines(const std::filesystem::path& file) {
    std::vector<std::string> lines;
    std::ifstream in(file, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    return lines;
}

// The fields of a CSV line, split at the commas outside quotes
std::vector<std::string> recFields(const std::string& line) {
    std::vector<std::string> fields(1);
    bool inQuotes = false;
    for (char c : line) {
        if (c == '"') inQuotes = !inQuotes;
        if (c == ',' && !inQuotes) {
            fields.emplace_back();
            continue;
        }
        fields.back() += c;
    }
    return fields;
}

std::string recJoined(const std::vector<std::string>& fields) {
    std::string out;
    for (size_t i = 0; i < fields.size(); i++) out += (i ? "," : "") + fields[i];
    return out;
}

// A line with its hand-over time (field 8, measured) put as <H>, or "" where
// that field is no time
std::string recMasked(const std::string& line) {
    std::vector<std::string> fields = recFields(line);
    if (fields.size() < 9) return "";
    char* end = nullptr;
    const double ms = std::strtod(fields[8].c_str(), &end);
    if (fields[8].empty() || !end || *end != 0 || ms < 0) return "";
    fields[8] = "<H>";
    return recJoined(fields);
}

// 2026-11-19 20:15:03 on this machine's clock
std::chrono::system_clock::time_point recWall() {
    return std::chrono::system_clock::from_time_t((std::time_t)localSeconds(2026, 11, 19, 20, 15, 3));
}

// A recorder's options for a check: its folder, the test sink where a log is
// given (else the real writer), and 500 GB free; the check sets the rest
SCMiner::SessionRecorder::Options recOptions(const std::filesystem::path& root, std::shared_ptr<RecSinkLog> log) {
    SCMiner::SessionRecorder::Options options;
    options.root = root.string();
    if (log) options.sink = [log]() { return std::make_unique<RecTestSink>(log); };
    options.freeBytes = [](const std::string&) { return std::uintmax_t(500) << 30; };
    return options;
}

// A tool's run, its output to a file; the exit code, -1 where it did not start
// or did not end within its minute - it is ended then, not left running
int recRun(const std::string& command, const std::string& output) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE out = CreateFileA(output.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) return -1;
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = out;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi{};
    std::string mutableCommand = command;
    if (!CreateProcessA(nullptr, mutableCommand.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                        &si, &pi)) {
        CloseHandle(out);
        return -1;
    }
    const bool ended = WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0;
    DWORD code = 1;
    if (ended) {
        GetExitCodeProcess(pi.hProcess, &code);
    } else {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 5000);   // its files let go before the check's folder goes
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(out);
    return ended ? static_cast<int>(code) : -1;
}
#endif  // BEDROCK_DEV_TOOLS

}  // namespace

namespace selftest_detail {

void checkSessionRecording(bool& allPassed) {
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // --- The session recording (Ctrl+Alt+R, dev builds on Windows): every picture the
    //     scan takes to a lossless video per kind and size, a CSV beside each
    //     with what was read on it, one folder per session (SessionRecorder).
    //     Each check in a lambda of its own (see SelfTestSupport.h) ---
    using RecClock = std::chrono::steady_clock;
    using Rec = SCMiner::SessionRecorder;

    // Start, stop, start again: a folder per session, a stop twice is one,
    // nothing taken while it is off
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("sessionrec_toggle");
        const fs::path& root = temp.path();
        auto log = std::make_shared<RecSinkLog>();
        Rec::Options options = recOptions(root, log);
        const auto wall = recWall();
        const auto at = RecClock::now();
        const cv::Mat frame(48, 64, CV_8UC3, cv::Scalar(10, 20, 30));
        Rec rec;
        const bool first = rec.start(options, wall, at);
        const bool on1 = rec.active();
        const std::string folderA = rec.folder();
        const bool took1 = rec.offer(rec.take("view", frame, wall, at), "view", Rec::Reading());
        rec.stop("key");
        const bool off1 = !rec.active();
        rec.stop("key again");
        const bool second = rec.start(options, wall, at + std::chrono::seconds(1));
        const bool on2 = rec.active();
        const std::string folderB = rec.folder();
        const bool took2 = rec.offer(rec.take("view", frame, wall, at + std::chrono::seconds(1)), "view", Rec::Reading());
        rec.stop("key");
        const bool idle = rec.take("view", frame, wall, at).empty() && !rec.offer(Rec::Picture(), "view", Rec::Reading());
        const std::string sessionA = readFile(fs::path(folderA) / "session.txt");
        const std::string base = (root / Rec::folderName(wall)).string();
        allPassed &= check(first && on1 && took1 && off1 && second && on2 && took2 && !rec.active() && idle &&
                               folderA == base && folderB == base + "_2" &&
                               recLines(fs::path(folderA) / "view_64x48.csv").size() == 2 &&
                               recLines(fs::path(folderB) / "view_64x48.csv").size() == 2 &&
                               sessionA.find("\nstopped: key after ") != std::string::npos &&
                               sessionA.find("key again") == std::string::npos && log->closed == 2,
                           "Ctrl+Alt+R's recording: on, off, on again - a folder per session, the second in the same "
                           "second as _2, a second stop changes nothing, nothing taken while off (got " +
                               fs::path(folderA).filename().string() + " / " + fs::path(folderB).filename().string() +
                               ")");
    }();

    // The CSV beside each stream: one line per frame in the video, its time,
    // kind and size, and what was read on it
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("sessionrec_csv");
        const fs::path& root = temp.path();
        auto log = std::make_shared<RecSinkLog>();
        Rec::Options options = recOptions(root, log);
        options.queueFrames = 16;   // the writer may start late; nothing here is to be dropped
        const auto wall = recWall() + std::chrono::milliseconds(123);
        const auto at = RecClock::now();
        using std::chrono::milliseconds;
        Rec rec;
        const bool started = rec.start(options, wall, at);
        const cv::Mat frame(48, 64, CV_8UC3, cv::Scalar(10, 20, 30));
        const cv::Mat crop(16, 32, CV_8UC3, cv::Scalar(200, 100, 0));
        const std::string ship = "MISC Prospector", place = "Stanton - ARC-L1, Wide Forest";
        // a look whose rock the view took
        Rec::Reading look;
        look.signatureShown = 7200;
        look.panel = "found";
        look.figures = 4;
        look.hasFigures = true;
        look.mass = 11294;
        look.resistance = 23;
        look.instability = 4.56f;
        look.scu = 15.77f;
        look.ore = "Quantainium";
        look.settled = 1;
        look.hasSteady = true;
        look.steadyMass = 11290;
        look.steadyResistance = 23;
        look.steadyInstability = 4.5f;
        look.steadyScu = 15.77f;
        look.game = 5;
        look.ship = ship;
        look.place = place;
        look.captureMs = 21.5;
        // a full picture at the steady rate between two looks
        Rec::Reading fill;
        fill.signatureShown = 7200;
        fill.game = 5;
        fill.ship = ship;
        fill.place = place;
        fill.captureMs = 19.0;
        // the scan's crop, its reading held back, a quote in a note
        Rec::Reading aim;
        aim.signature = 7200;
        aim.signatureResult = "held-back";
        aim.notTaken = "say \"why\", once";
        aim.game = 5;
        aim.ship = ship;
        aim.place = place;
        aim.captureMs = 3.2;
        const bool a = rec.offer(rec.take("view", frame, wall + milliseconds(1500), at + milliseconds(1500)), "view", look);
        const bool b = rec.offer(rec.take("view", frame, wall + milliseconds(2000), at + milliseconds(2000)), "fill", fill);
        const bool c = rec.offer(rec.take("aim", crop, wall + milliseconds(2100), at + milliseconds(2100)), "aim", aim);
        rec.stop("check");
        const auto view = recLines(fs::path(rec.folder()) / "view_64x48.csv");
        const auto aims = recLines(fs::path(rec.folder()) / "aim_32x16.csv");
        const std::string qShip = "\"MISC Prospector\"", qPlace = "\"Stanton - ARC-L1, Wide Forest\"";
        const std::string wantLook = recJoined({"0", "0", "0", "2026-11-19 20:15:04.623", "1500.0", "view", "64", "48", "<H>",
                                                "21.5", "", "", "7200", "found", "4", "11294", "23", "4.56", "15.77",
                                                "\"Quantainium\"", "1", "11290", "23", "4.50", "15.77", "", "5", qShip, qPlace});
        const std::string wantFill = recJoined({"1", "0", "1", "2026-11-19 20:15:05.123", "2000.0", "fill", "64", "48", "<H>",
                                                "19.0", "", "", "7200", "", "", "", "", "", "", "", "", "", "", "", "", "",
                                                "5", qShip, qPlace});
        const std::string wantAim = recJoined({"0", "0", "0", "2026-11-19 20:15:05.223", "2100.0", "aim", "32", "16", "<H>",
                                               "3.2", "7200", "held-back", "0", "", "", "", "", "", "", "", "", "", "", "",
                                               "", "\"say 'why', once\"", "5", qShip, qPlace});
        const bool lines = view.size() == 3 && aims.size() == 2 && view[0] == Rec::csvHeader() && aims[0] == Rec::csvHeader() &&
                           recFields(Rec::csvHeader()).size() == 29 && recFields(view[1]).size() == 29 &&
                           recMasked(view[1]) == wantLook && recMasked(view[2]) == wantFill && recMasked(aims[1]) == wantAim;
        allPassed &= check(started && a && b && c && lines,
                           "beside each stream a CSV: frame and segment numbers, wall-clock time with ms, ms since the "
                           "start, kind, size, hand-over and capture time, the signature read and shown, the panel's "
                           "figures and whether the view took them, game, ship, place (got " +
                               (view.size() > 1 ? view[1] : std::string("no line")) + ")");
        if (!lines) {
            for (const auto& line : view) std::cout << "    " << line << std::endl;
            for (const auto& line : aims) std::cout << "    " << line << std::endl;
        }
    }();

    // The names: session_<date>_<time>, a stream per kind and size, segments
    // of five minutes by the pictures' own times
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("sessionrec_names");
        const fs::path& root = temp.path();
        auto log = std::make_shared<RecSinkLog>();
        Rec::Options options = recOptions(root, log);
        options.queueFrames = 16;   // the writer may start late; nothing here is to be dropped
        const auto wall = recWall();
        const auto at = RecClock::now();
        Rec rec;
        const bool started = rec.start(options, wall, at);
        const cv::Mat big(48, 64, CV_8UC3, cv::Scalar(1, 2, 3));
        const cv::Mat other(24, 32, CV_8UC3, cv::Scalar(4, 5, 6));
        const cv::Mat crop(16, 32, CV_8UC3, cv::Scalar(7, 8, 9));
        int taken = 0;
        for (int s : {0, 100, 299, 300, 650}) {
            const auto when = at + std::chrono::seconds(s);
            taken += rec.offer(rec.take("view", big, wall, when), s == 100 ? "fill" : "view", Rec::Reading()) ? 1 : 0;
        }
        taken += rec.offer(rec.take("view", other, wall, at + std::chrono::seconds(10)), "view", Rec::Reading()) ? 1 : 0;
        taken += rec.offer(rec.take("aim", crop, wall, at + std::chrono::seconds(5)), "aim", Rec::Reading()) ? 1 : 0;
        const std::string folder = fs::path(rec.folder()).filename().string();
        rec.stop("check");
        std::vector<std::string> opened;
        {
            std::lock_guard<std::mutex> lock(log->mutex);
            opened = log->opened;
        }
        std::sort(opened.begin(), opened.end());
        std::string segments;
        const auto lines = recLines(fs::path(rec.folder()) / "view_64x48.csv");
        for (size_t i = 1; i < lines.size(); i++) {
            const auto fields = recFields(lines[i]);
            if (fields.size() > 2) segments += fields[1] + "." + fields[2] + " ";
        }
        std::string all;
        for (const auto& name : opened) all += name + " ";
        const bool named = Rec::streamName("view", cv::Size(5120, 1440)) == "view_5120x1440" &&
                           Rec::segmentName("view_5120x1440", 12) == "view_5120x1440_012.mkv" &&
                           folder == "session_20261119_201503";
        allPassed &= check(started && taken == 7 && named &&
                               all == "aim_32x16_000.mkv view_32x24_000.mkv view_64x48_000.mkv view_64x48_001.mkv "
                                      "view_64x48_002.mkv " &&
                               log->closed == 5 && segments == "0.0 0.1 0.2 1.0 2.0 " &&
                               fs::exists(fs::path(rec.folder()) / "view_32x24.csv") &&
                               fs::exists(fs::path(rec.folder()) / "aim_32x16.csv"),
                           "a session's folder is session_<date>_<time>, each kind and size a stream of its own "
                           "(view_<w>x<h>_<n>.mkv), a new file every five minutes by the pictures' times, the CSV "
                           "saying which file and frame (got " + folder + ": " + all + "| " + segments + ")");
    }();

    // No ffmpeg: a message, no folder, no copy of any picture - the scan's
    // own pictures go on as before
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("sessionrec_noffmpeg");
        const fs::path& root = temp.path();
        Rec::Options options;
        options.root = root.string();
        options.ffmpeg.clear();
        const auto at = RecClock::now();
        Rec rec;
        const bool started = rec.start(options, recWall(), at);
        const cv::Mat frame(48, 64, CV_8UC3, cv::Scalar(10, 20, 30));
        Rec::Picture picture = rec.take("view", frame, recWall(), at);
        const bool none = picture.empty();
        const bool offered = rec.offer(std::move(picture), "view", Rec::Reading());
        const bool tended = rec.tend(at + std::chrono::minutes(1));
        allPassed &= check(!started && !rec.active() && rec.lastError().find("ffmpeg not found") == 0 && none &&
                               !offered && !tended && !fs::exists(root) && frame.at<cv::Vec3b>(0, 0)[2] == 30,
                           "no ffmpeg: Ctrl+Alt+R says so and records nothing - no folder, no copy of a picture, the "
                           "scan's own pictures as they were (" + rec.lastError() + ")");
    }();

    // The drive: under 20 GB free it stops by itself, every file finished,
    // and with less than that it does not start
    [&] {
        namespace fs = std::filesystem;
        std::error_code ec;
        const TempFolder temp("sessionrec_disk");
        const fs::path& root = temp.path();
        auto log = std::make_shared<RecSinkLog>();
        auto free = std::make_shared<std::uintmax_t>(std::uintmax_t(25) << 30);
        Rec::Options options = recOptions(root, log);
        options.freeBytes = [free](const std::string&) { return *free; };
        const auto at = RecClock::now();
        const cv::Mat frame(48, 64, CV_8UC3, cv::Scalar(10, 20, 30));
        Rec rec;
        const bool started = rec.start(options, recWall(), at);
        const bool took = rec.offer(rec.take("view", frame, recWall(), at + std::chrono::seconds(1)), "view", Rec::Reading());
        *free = std::uintmax_t(19) << 30;
        const bool at5 = rec.tend(at + std::chrono::seconds(5));     // not looked at again yet
        const bool at11 = rec.tend(at + std::chrono::seconds(11));   // looked at: 19 GB
        const std::string session = readFile(fs::path(rec.folder()) / "session.txt");
        Rec again;
        const bool startedLow = again.start(options, recWall() + std::chrono::seconds(5), at);
        int folders = 0;
        for (fs::directory_iterator it(root, ec), done; !ec && it != done; it.increment(ec)) folders++;
        allPassed &= check(started && took && at5 && !at11 && !rec.active() && log->closed == 1 && log->frames == 1 &&
                               session.find("\nstopped: only 19.0 GB free on the drive, 20.0 GB kept after ") !=
                                   std::string::npos &&
                               !startedLow && again.lastError().find("only 19.0 GB free") == 0 && folders == 1,
                           "under 20 GB free on its drive the session recording stops by itself, its files finished, "
                           "and does not start (" + rec.stopReason() + " / " +
                               again.lastError().substr(0, again.lastError().find(" at ")) + ")");
    }();

    // An encoder that lags: the picture is dropped and counted, the scan does
    // not wait for it
    [&] {
        namespace fs = std::filesystem;
        const TempFolder temp("sessionrec_drop");
        const fs::path& root = temp.path();
        auto log = std::make_shared<RecSinkLog>();
        log->hold = true;
        Rec::Options options = recOptions(root, log);
        options.queueFrames = 3;
        const auto at = RecClock::now();
        const cv::Mat frame(1440, 5120, CV_8UC3, cv::Scalar(10, 20, 30));   // a 32:9 screen's picture
        Rec rec;
        const bool started = rec.start(options, recWall(), at);
        int taken = rec.offer(rec.take("view", frame, recWall(), at), "view", Rec::Reading()) ? 1 : 0;
        const auto until = RecClock::now() + std::chrono::seconds(3);
        while (!log->inWrite && RecClock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        const auto handStart = RecClock::now();
        std::vector<double> each;
        for (int i = 1; i < 10; i++) {
            const auto one = RecClock::now();
            taken += rec.offer(rec.take("view", frame, recWall(), at + std::chrono::milliseconds(100 * i)), "view",
                               Rec::Reading()) ? 1 : 0;
            each.push_back(std::chrono::duration<double, std::milli>(RecClock::now() - one).count());
        }
        const double handMs = std::chrono::duration<double, std::milli>(RecClock::now() - handStart).count();
        // what a picture costs the scan: the first copies into new buffers,
        // the last five into buffers the dropped ones gave back - the case
        // once a recording runs
        std::vector<double> warm(each.end() - 5, each.end());
        std::sort(warm.begin(), warm.end());
        char costs[96];
        std::snprintf(costs, sizeof(costs), "; a 5120x1440 picture handed over in %.1f ms, %.1f into a new buffer",
                      warm[2], each[0]);
        log->hold = false;
        rec.stop("check");
        const Rec::Totals totals = rec.totals();
        const auto lines = recLines(fs::path(rec.folder()) / "view_5120x1440.csv");
        const bool numbered = lines.size() == 5 && recFields(lines[4]).size() > 2 && recFields(lines[4])[0] == "3";
        allPassed &= check(started && taken == 4 && handMs < 2000.0 && totals.frames == 4 && totals.written == 4 &&
                               totals.dropped == 6 && log->frames == 4 && numbered &&
                               rec.summary().find("4 pictures, 4 written, 6 dropped") != std::string::npos,
                           "an encoder that lags loses pictures, counted, and never holds the scan: ten handed over "
                           "to a writer stuck in a write, three wait, six are dropped (got " + std::to_string(taken) +
                               " taken, " + std::to_string(totals.dropped) + " dropped in " +
                               std::to_string((int)handMs) + " ms" + costs + ")");
    }();

    // Through the real ffmpeg: the frames come back out of the file bit for
    // bit, as many as went in. Skipped where there is no ffmpeg.
    [&] {
        namespace fs = std::filesystem;
        const std::string ffmpeg = Rec::findFfmpeg();
        if (ffmpeg.empty()) {
            std::cout << "  [SKIP] no ffmpeg here: the session recording's lossless round trip is not checked"
                      << std::endl;
            return;
        }
        const TempFolder temp("sessionrec_ffmpeg");
        const fs::path& root = temp.path();
        Rec::Options options = recOptions(root, nullptr);
        options.ffmpeg = ffmpeg;
        options.queueFrames = 16;
        const auto at = RecClock::now();
        Rec rec;
        const bool started = rec.start(options, recWall(), at);
        cv::RNG rng(1117);
        std::vector<cv::Mat> frames;
        int taken = 0;
        for (int i = 0; i < 5; i++) {
            cv::Mat frame(64, 96, CV_8UC3);
            rng.fill(frame, cv::RNG::UNIFORM, 0, 256);
            frames.push_back(frame);
            taken += rec.offer(rec.take("view", frame, recWall(), at + std::chrono::milliseconds(500 * i)), "view",
                               Rec::Reading()) ? 1 : 0;
        }
        rec.stop("check");
        const fs::path video = fs::path(rec.folder()) / "view_96x64_000.mkv";
        // how many frames, and the codec, by ffprobe where it lies beside ffmpeg
        int counted = -1;
        std::string codec;
        const std::string ffprobe = Rec::ffprobeBeside(ffmpeg);
        if (!ffprobe.empty()) {
            const fs::path probed = root / "probe.txt";
            recRun("\"" + ffprobe + "\" -v error -count_frames -select_streams v:0 -show_entries "
                   "stream=codec_name,nb_read_frames -of default=noprint_wrappers=1 \"" + video.string() + "\"",
                   probed.string());
            for (const auto& line : recLines(probed)) {
                std::string text = line;
                while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.pop_back();
                if (text.rfind("nb_read_frames=", 0) == 0) counted = std::atoi(text.c_str() + 15);
                if (text.rfind("codec_name=", 0) == 0) codec = text.substr(11);
            }
        }
        // ...and the frames themselves, decoded back to the bytes that went in
        const fs::path raw = root / "decoded.bgr";
        const int decoded = recRun("\"" + ffmpeg + "\" -nostdin -y -v error -i \"" + video.string() +
                                       "\" -f rawvideo -pix_fmt bgr24 \"" + raw.string() + "\"",
                                   (root / "decode.txt").string());
        const std::string bytes = readFile(raw);
        std::string wanted;
        for (const auto& frame : frames) wanted.append(reinterpret_cast<const char*>(frame.data), frame.total() * 3);
        const int framesBack = static_cast<int>(bytes.size() / (96 * 64 * 3));
        const bool probedRight = ffprobe.empty() || (counted == 5 && codec == "ffv1");
        allPassed &= check(started && taken == 5 && decoded == 0 && probedRight && bytes == wanted &&
                               recLines(fs::path(rec.folder()) / "view_96x64.csv").size() == 6,
                           "the session recording through ffmpeg is lossless: five frames of noise come back out of "
                           "the file bit for bit (" + std::string(ffprobe.empty() ? "no ffprobe, " : "ffprobe: ") +
                               (ffprobe.empty() ? "" : std::to_string(counted) + " frames, " + codec + ", ") +
                               std::to_string(framesBack) + " decoded)");
    }();
#endif

    // The checks' own temp folders: bedrock_selftest_<name> under the temp dir,
    // and where the system gives none that can be used - an error, with a path
    // or without - under bedrock_selftest_tmp in the working directory, never
    // a bare name there
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        const TempFolder bare("probe"), whole("bedrock_selftest_probe");
        const fs::path given = fs::path("given") / "temp", own = fs::absolute("bedrock_selftest_tmp", ec);
        const fs::path none = tempFolderBase({}, std::make_error_code(std::errc::no_such_file_or_directory));
        const fs::path missing = tempFolderBase(given, std::make_error_code(std::errc::not_a_directory));
        allPassed &= check(bare.path().filename() == "bedrock_selftest_probe" && whole.path() == bare.path() &&
                               tempFolderBase(given, {}) == given && none == own && missing == own,
                           "a check's temp folder is bedrock_selftest_<name>, and with no usable temp dir it goes under "
                           "bedrock_selftest_tmp in the working directory (got " + none.filename().string() + ", " +
                               missing.filename().string() + ")");
    }
    // ...and the ids a check names, looked up before it uses them
    allPassed &= check(notInTables({"thcn_helix_s1", "passive_rieger_mk3", "shin_sabir", "prospector"}).empty() &&
                           notInTables({"thcn_helix_s1", "no_such_head", "active_surge", "no_such_module"}) ==
                               "no_such_head, no_such_module",
                       "the ids a check names are looked up in the tables of lasers, modules, gadgets and ships, the "
                       "missing ones named");
    // ...and the guards a check sets the data folder and the fits generation
    // with: its own inside the block, as they were after it
    {
        const std::filesystem::path dataBefore = SCMiner::AppPaths::data();
        const int fitsBefore = SCMiner::fitsGeneration(), other = fitsBefore == 5 ? 4 : 5;
        const TempFolder temp("guards");
        bool inside = false;
        {
            const DataFolder ownData(temp.path());
            const FitsGeneration asked(other);
            inside = SCMiner::AppPaths::data() == temp.path() && SCMiner::fitsGeneration() == other;
        }
        allPassed &= check(inside && SCMiner::AppPaths::data() == dataBefore && SCMiner::fitsGeneration() == fitsBefore,
                           "a check's data folder and fits generation are its own inside its block, and as they were "
                           "after it");
    }
    // ...a blueprint's row by its name as the table spells it
    const int pistol = blueprintRow("S-38 Pistol");
    allPassed &= check(pistol >= 0 && std::string(SCMiner::CRAFT_BLUEPRINTS[pistol].name) == "S-38 Pistol" &&
                           blueprintRow("s-38 pistol") < 0 && blueprintRow("") < 0,
                       "a blueprint's row is found by its name as the table spells it, none by another spelling");
    // ...and a game install's two channels, each with its Bin64 and a log
    // naming it, no exe written
    {
        const TempFolder temp("two_channels");
        const TwoChannels game = twoChannels(temp.path() / "StarCitizen");
        std::error_code ec;
        allPassed &= check(readFile(game.liveLog) == "<LIVE>\n" && readFile(game.ptuLog) == "<PTU>\n" &&
                               std::filesystem::is_directory(game.liveExe.parent_path(), ec) &&
                               std::filesystem::is_directory(game.ptuExe.parent_path(), ec) &&
                               !std::filesystem::exists(game.liveExe, ec) && !std::filesystem::exists(game.ptuExe, ec) &&
                               game.ptuExe.parent_path().parent_path() == game.ptuLog.parent_path(),
                           "a game install's two channels for the checks: LIVE and PTU, each a Bin64 and a Game.log "
                           "naming its channel, no exe written");
    }
    // ...and a local time for the checks, in winter and in summer time
    {
        const auto onClock = [](long long seconds) {
            const std::time_t at = (std::time_t)seconds;
            std::tm t{};
#ifdef _WIN32
            localtime_s(&t, &at);
#else
            localtime_r(&at, &t);
#endif
            char text[32];
            std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", &t);
            return std::string(text);
        };
        const std::string winter = onClock(localSeconds(2026, 11, 19, 20, 15, 3)),
                          summer = onClock(localSeconds(2026, 7, 1, 12));
        allPassed &= check(winter == "2026-11-19 20:15:03" && summer == "2026-07-01 12:00:00",
                           "a local time for the checks is that time on this machine's clock, in winter and in summer "
                           "time (got " + winter + ", " + summer + ")");
    }
    // ...and a box's line round region_config.txt for the checks
    {
        const TempFolder temp("config_round");
        const auto onOff = [](const std::string& line, bool& on) {
            if (line.rfind("box=", 0) != 0) return false;
            on = line == "box=1";
            return true;
        };
        bool on = false, off = true;
        const int taken = readBackConfig(temp.made() / "region_config.txt", {"a=1", "box=1", "b=2"}, onOff, on);
        const int none = readBackConfig(temp.path() / "region_config.txt", {"a=1"}, onOff, off);
        allPassed &= check(taken == 1 && on && none == 0 && off,
                           "a box's line round region_config.txt for the checks: written as the app writes the file, "
                           "each line read back as the app reads it, the lines taken counted");
    }
    // ...and a log line fed to a game state for the checks
    {
        SCMiner::GameState fed;
        gamelog::feed(fed, "not a line of the game's log");
        const bool untouched = fed.place().empty();
        gamelog::feed(fed, "<2026-11-15T10:39:50.343Z>   planet cells:   70 [16384] meshes:   38 [ 2048] name: nyx1");
        allPassed &= check(untouched && fed.place() == "Nyx I",
                           "a log line fed to a game state for the checks is applied as the app applies it, one of no "
                           "event changes nothing (got " + fed.place() + ")");
    }
    // ...and a 5.0 look made up for the 5.0 checks, and the rock as they print it
    {
        using SCMiner::FiveReads;
        const FiveReads once = fiveLook("2322", "+25% 88%", "");
        const FiveReads twice = fiveLook("2322", "", "-35% 107.82", true, 0.9f);
        const bool byLabel = once.seen && once.rows[FiveReads::MASS].label.text == "2322" &&
                             once.rows[FiveReads::MASS].label.certainty == SURE &&
                             once.rows[FiveReads::RES].label.text == "+25% 88%" &&
                             once.rows[FiveReads::MASS].twice.certainty < 0 &&
                             once.rows[FiveReads::INST].label.certainty < 0;
        const bool tighter = twice.rows[FiveReads::INST].twice.text == "-35% 107.82" &&
                             twice.rows[FiveReads::INST].twice.certainty == 0.9f &&
                             twice.rows[FiveReads::RES].label.certainty < 0 &&
                             twice.rows[FiveReads::RES].twice.certainty < 0;
        SCMiner::RockStats rock;
        rock.mass = 2322;
        rock.resistanceDelta = 25;
        rock.resistance = 88;
        rock.instabilityDelta = -35;
        rock.instability = 107.82f;
        rock.scu = 15.46f;
        const std::string printed = rockShown(rock);
        allPassed &= check(byLabel && tighter && printed == "2322 / +25% 88% / -35% 107.82 / 15.46 SCU" &&
                               about(rock.instability, 107.824) && !about(rock.instability, 107.83),
                           "a 5.0 look made up for the checks: its figures read by label, sure, the tighter cuts the "
                           "same where asked, a row of no text unread; the rock printed as they print it, its figures "
                           "the same to two places (got " + printed + ")");
    }
}

}  // namespace selftest_detail
