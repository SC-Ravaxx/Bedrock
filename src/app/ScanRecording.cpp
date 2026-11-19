// Recording the scan: the rolling record of the screen, and the session
// recording (Ctrl+Alt+R, dev builds on Windows).
#include "AppInternal.h"

namespace SCMiner {

namespace {

// Appends one line per live scan to debug/scan_log.csv. The image ring
// buffer only holds the last 40 captures, so this log is the durable
// record of what was read, and why it was shown or held back.
std::uintmax_t folderBytes(const std::filesystem::path& folder) {
    std::uintmax_t total = 0;
    std::error_code ec;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, ec)) {
        std::error_code fec;
        if (entry.is_regular_file(fec)) total += entry.file_size(fec);
    }
    return total;
}
}  // namespace

namespace app_detail {

// Free space on the drive a folder lives on; 0 when it cannot be told
std::uintmax_t freeBytesAt(const std::string& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto info = std::filesystem::space(dir, ec);
    return ec ? 0 : info.available;
}
}  // namespace app_detail

void Application::keepRecording() {
    const std::string dir = dataPath("debug/recording");
    const bool wasRunning = recorder_.active();

    // Nothing is being recorded, so the clips on disk are from some earlier
    // session. Copying those and beeping success is worse than doing nothing:
    // it hands over a folder that looks like the moment just captured and is
    // not.
    if (!wasRunning) {
        std::cout << "\n[recorder] not running - nothing to keep. "
                     "Live mode records; turn it on first." << std::endl;
        Beep(400, 160);
        Beep(300, 320);
        return;
    }

    // Finalise the clip being written: the most recent seconds - the ones
    // worth keeping - are still inside ffmpeg until its input is closed.
    recorder_.stop();

    std::time_t now = std::time(nullptr);
    std::tm parts{};
    localtime_s(&parts, &now);
    char stamp[32] = {};
    std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &parts);
    const std::string target = dir + "/keep_" + stamp;

    std::error_code ec;

    // Room for the copy? The ring is up to ~450 MB, and a drive filled by
    // a diagnostic recording is worse than a recording lost.
    std::uintmax_t ringBytes = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        std::error_code fec;
        if (entry.is_regular_file(fec) && entry.path().extension() == ".mkv") ringBytes += entry.file_size(fec);
    }
    if (freeBytesAt(dir) < ringBytes + 512ull * 1024 * 1024) {
        std::cout << "\n[recorder] not enough free space to keep the recording" << std::endl;
        Beep(400, 160);
        Beep(300, 320);
        recorder_.start(dir, 1000.0 / (std::max)(1, captureIntervalMs_),
                        RECORD_SEGMENT_SECONDS, RECORD_SEGMENTS);
        return;
    }

    std::filesystem::create_directories(target, ec);

    int kept = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".mkv") continue;
        std::filesystem::copy_file(entry.path(),
                                   target + "/" + entry.path().filename().string(),
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (!ec) kept++;
    }

    // The copies are capped - see maxKeeps_. Oldest first: the stamp in the
    // name sorts them.
    std::vector<std::filesystem::path> keeps;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        std::error_code fec;
        if (entry.is_directory(fec) && entry.path().filename().string().rfind("keep_", 0) == 0) {
            keeps.push_back(entry.path());
        }
    }
    std::sort(keeps.begin(), keeps.end());
    std::uintmax_t total = 0;
    for (const auto& keep : keeps) total += folderBytes(keep);
    const std::uintmax_t keepBudget = static_cast<std::uintmax_t>(maxKeepGb_) << 30;
    while (keeps.size() > 1 &&
           (static_cast<int>(keeps.size()) > maxKeeps_ || total > keepBudget)) {
        total -= folderBytes(keeps.front());
        std::filesystem::remove_all(keeps.front(), ec);
        std::cout << "[recorder] dropped old " << keeps.front().filename().string() << std::endl;
        keeps.erase(keeps.begin());
    }

    // Audible, because the whole point is not having to leave the game to see
    // whether it worked: two rising notes for saved, two falling for nothing.
    std::cout << "\n[recorder] kept " << kept << " clip(s) in " << target << std::endl;
    if (kept > 0) {
        Beep(1200, 90);
        Beep(1600, 90);
    } else {
        Beep(400, 160);
        Beep(300, 320);
    }

    recorder_.start(dir, 1000.0 / (std::max)(1, captureIntervalMs_),
                    RECORD_SEGMENT_SECONDS, RECORD_SEGMENTS);
}

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
// --- Ctrl+Alt+R: the session recording (dev builds) -----------------------
std::string Application::sessionRoot() const {
    return recordDir_.empty() ? dataPath("debug/recording/sessions") : recordDir_;
}

void Application::fillSessionReading(SessionRecorder::Reading& reading) const {
    reading.signatureShown = lastRecognizedSignature_;
    reading.game = panelGeneration();
    reading.ship = g_ship;
    reading.place = g_place;
}

void Application::toggleSessionRecording() {
    if (session_.active()) {
        stopSessionRecording("Ctrl+Alt+R", true);
        return;
    }
    SessionRecorder::Options options;
    options.root = sessionRoot();
    options.ffmpeg = SessionRecorder::findFfmpeg();
    options.fps = recordFps_ > 0 ? recordFps_ : 2.0;
    options.note = (recordFps_ > 0 ? "full pictures at least " + std::to_string(recordFps_) + " a second"
                                   : std::string("full pictures at the looks only")) +
                   ", a scan every " + std::to_string(captureIntervalMs_) + " ms at most";
    if (!session_.start(options, std::chrono::system_clock::now(), std::chrono::steady_clock::now())) {
        std::cout << "\n[record] " << session_.lastError() << std::endl;
        Beep(400, 160);
        Beep(300, 320);
        return;
    }
    lastFullPicture_ = {};   // the first full picture at once
    recLabelSeconds_ = -1;
    std::cout << "\n[record] session recording to " << session_.folder() << " - Ctrl+Alt+R stops it" << std::endl;
    Beep(1200, 90);
    Beep(1600, 90);
}

void Application::stopSessionRecording(const std::string& why, bool beep) {
    if (!session_.active()) return;
    session_.stop(why);
    std::cout << "\n[record] stopped (" << why << ") after " << (int)session_.seconds(std::chrono::steady_clock::now())
              << " s: " << session_.folder() << "\n"
              << session_.summary() << std::flush;
    if (gui_) gui_->setRecordingLabel(L"");
    recLabelSeconds_ = -1;
    if (beep) Beep(900, 160);
}

void Application::tendSessionRecording() {
    if (sessionToggle_) {
        sessionToggle_ = false;
        toggleSessionRecording();
    }
    if (!session_.active()) return;
    const auto now = std::chrono::steady_clock::now();
    // the drive under 20 GB, or an encoder that gave up: stopped, every file finished
    if (!session_.tend(now)) {
        std::cout << "\n[record] stopped by itself (" << session_.stopReason() << "): " << session_.folder() << "\n"
                  << session_.summary() << std::flush;
        if (gui_) gui_->setRecordingLabel(L"");
        recLabelSeconds_ = -1;
        Beep(400, 160);
        Beep(300, 320);
        return;
    }
    // REC and its time first in the window's status line, once a second
    const int seconds = (int)session_.seconds(now);
    if (seconds != recLabelSeconds_ && gui_) {
        recLabelSeconds_ = seconds;
        wchar_t text[32];
        if (seconds >= 3600) {
            std::swprintf(text, 32, L"REC %d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
        } else {
            std::swprintf(text, 32, L"REC %02d:%02d", seconds / 60, seconds % 60);
        }
        gui_->setRecordingLabel(text);
    }
    // The steady minimum: a full picture where the looks leave a gap (they
    // come every 0.7 s with a panel up, 1.5 s without), through the looks'
    // own capture, while the game is on screen - the screen is other
    // programs' otherwise
    if (recordFps_ <= 0 || now - lastFullPicture_ < std::chrono::milliseconds(1000 / recordFps_)) return;
    if (inScan_ || !gameOnScreen()) return;
    const auto viewport = ScreenCapture::gameViewport();
    if (!viewport) return;
    CaptureRegion whole;
    whole.x = viewport->x;
    whole.y = viewport->y;
    whole.width = viewport->width;
    whole.height = viewport->height;
    whole.autoDetect = false;
    const auto wall = std::chrono::system_clock::now();
    const auto grab = std::chrono::steady_clock::now();
    const cv::Mat frame = screenCapture_.captureRegion(whole);
    const double grabMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - grab).count();
    lastFullPicture_ = grab;
    if (frame.empty()) return;
    SessionRecorder::Reading reading;
    fillSessionReading(reading);
    reading.captureMs = grabMs;
    session_.offer(session_.take("view", frame, wall, grab), "fill", reading);
}

void Application::noteLookPanel(const ScanPanel& panel) {
    lookRead_.panel = panel.found ? "found" : (panel.labels.x >= 0 ? "labels" : "none");
    lookRead_.figures = panel.figuresRead;
    if (panel.found) {
        lookRead_.hasFigures = true;
        lookRead_.mass = panel.stats.mass;
        lookRead_.resistance = panel.stats.resistance;
        lookRead_.instability = panel.stats.instability;
        lookRead_.scu = panel.stats.scu;
        lookRead_.ore = panel.stats.ore;
    }
}

void Application::recordLook(SessionRecorder::Picture&& picture, double captureMs) {
    if (picture.empty()) return;
    SessionRecorder::Reading reading = lookRead_;
    fillSessionReading(reading);
    reading.captureMs = captureMs;
    lastFullPicture_ = picture.at;
    session_.offer(std::move(picture), "view", reading);
}

void Application::recordAim() {
    if (aimPicture_.empty()) return;
    SessionRecorder::Reading reading;
    fillSessionReading(reading);
    reading.signature = g_recValue;
    reading.signatureResult = g_recResult;
    reading.captureMs = g_captureMs;
    session_.offer(std::move(aimPicture_), "aim", reading);
    aimPicture_ = SessionRecorder::Picture();
}
#endif

}  // namespace SCMiner
