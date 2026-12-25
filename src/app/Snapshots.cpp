// Snapshots and the session file: what this machine works from (describeSetup),
// Ctrl+Alt+S's picture and note, the config mirrored into debug.
#include "AppInternal.h"
#include "LocalTime.h"
#ifndef _WIN32
#include "LinuxWindows.h"
#endif

namespace SCMiner {

static const char* sourceName(ScreenCapture::Source source) {
    switch (source) {
        case ScreenCapture::Source::DxgiHdr: return "Desktop Duplication, HDR (tone mapped in the app)";
        case ScreenCapture::Source::Dxgi: return "Desktop Duplication, SDR";
        case ScreenCapture::Source::Gdi: return "GDI BitBlt (duplication unavailable)";
        case ScreenCapture::Source::Composite: return "the game's X11 window (Composite)";
        case ScreenCapture::Source::Portal: return "the window the desktop shares (screen-cast portal, PipeWire)";
        default: return "nothing captured yet";
    }
}
namespace app_detail {

std::string timeStamp(const char* format, std::time_t when) {
    return LocalTime::text(format, when);
}
}  // namespace app_detail

// Everything a scan on this machine works from, for the session file and
// the snapshot note
void Application::describeSetup(std::ostream& out) const {
    out << "Bedrock " << BEDROCK_VERSION << "  " << timeStamp("%Y-%m-%d %H:%M:%S") << "\n";
    out << "commit:  " << BEDROCK_GIT_SHA << "\n";
    // Where the player's things are. First question in every support
    // conversation, and the answer moved in 4.9.
    out << "program: " << AppPaths::program().string() << "\n";
    out << "data:    " << AppPaths::data().string()
        << (AppPaths::portable() ? "  (portable.txt beside the exe)" : "") << "\n";
    out << "virtual screen: " << GetSystemMetrics(SM_XVIRTUALSCREEN) << ","
        << GetSystemMetrics(SM_YVIRTUALSCREEN) << " " << GetSystemMetrics(SM_CXVIRTUALSCREEN) << "x"
        << GetSystemMetrics(SM_CYVIRTUALSCREEN) << ", " << GetSystemMetrics(SM_CMONITORS)
        << " monitor(s)\n";
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM param) -> BOOL {
        MONITORINFOEXA info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoA(monitor, &info)) {
            auto& out = *reinterpret_cast<std::ostream*>(param);
            out << "  " << info.szDevice << ": " << info.rcMonitor.left << "," << info.rcMonitor.top
                << " " << (info.rcMonitor.right - info.rcMonitor.left) << "x"
                << (info.rcMonitor.bottom - info.rcMonitor.top)
                << ((info.dwFlags & MONITORINFOF_PRIMARY) ? " (primary)" : "") << "\n";
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    if (auto viewport = ScreenCapture::gameViewport()) {
        out << "game viewport: " << viewport->width << "x" << viewport->height << " at "
            << viewport->x << "," << viewport->y << "\n";
    } else if (ScreenCapture::gameMinimised()) {
        out << "game viewport: none, the game is minimised\n";
    } else {
        out << "game viewport: not found (no visible CryENGINE window)\n";
    }
    out << "aim box: " << signatureRegion_.x << "," << signatureRegion_.y << " " << signatureRegion_.width
        << "x" << signatureRegion_.height << (aimAuto_ ? " (auto)" : " (manual)") << ", search margin "
        << trackMargin_ << "\n";
    const cv::Rect area = allowedArea();
    out << "search area: " << area.x << "," << area.y << " " << area.width << "x" << area.height << "\n";
    if (gui_) {
        out << "ui scale: " << gui_->uiScale() << " %"
            << (uiScalePercent_ > 0 ? " (from region_config.txt)" : " (worked out from the screen)")
            << "\n";
    } else {
        out << "ui scale: no window in this run"
            << (uiScalePercent_ > 0 ? ", region_config.txt says " + std::to_string(uiScalePercent_) + " %" : "")
            << "\n";
    }
    out << "snapshot hotkey: "
        << ((gui_ && gui_->snapshotHotkeyHeld()) ? "Ctrl+Alt+S held"
                                                 : "NOT held - taken by another program")
        << "\n";
    out << "scan: every " << captureIntervalMs_ << " ms at most, "
        << (easeIdle_ ? "eased when nothing is found" : "never eased (ease=0)")
        << ", " << cv::getNumThreads() << " threads\n";
    out << "hud scale: " << hudScale_ << " (hudscale=" << hudScalePercent_
        << "; 100 = as captured, 0 = follow the picture, reference "
        << GlyphReader::REFERENCE_VIEWPORT_HEIGHT << " px tall)\n";
    out << "capture path: " << sourceName(screenCapture_.lastSource()) << "\n";
    if (!screenCapture_.captureNote().empty()) out << "  duplication: " << screenCapture_.captureNote() << "\n";
    if (capturePathChangeCount_ > static_cast<int>(capturePathChanges_.size())) {
        out << "  changed " << capturePathChangeCount_ << " times this run, the last "
            << capturePathChanges_.size() << ":\n";
    }
    for (const std::string& line : capturePathChanges_) out << "  " << line << "\n";
    if (!screenCapture_.rawStats().empty()) out << "  light: " << screenCapture_.rawStats() << "\n";
    if (!captureStats_.empty()) out << "  picture: " << captureStats_ << "\n";
#ifndef _WIN32
    out << "  portal: " << ScreenCapture::portalNote() << "\n";
    // where the marker label stands over the game, or why it stands nowhere
    out << "  marker label: "
        << (ScreenCapture::x11GameWindow() ? std::string("over the game's X11 window")
                                           : ScreenCapture::portalPlaceNote())
        << "\n";
    out << "  windows: " << LinuxWindows::note() << "\n";
#endif
    out << "templates: " << (glyphReader_.usesEmbeddedTemplates() ? "built in" : "from ./glyphs") << "\n";
    out << "game log: "
        << (library_.gameLog().empty()
                ? std::string("not found (no game running, no launcher log, no gamelog= in region_config.txt)")
                : library_.gameLog().string())
        << (gameLogOverride_.empty() ? "" : " (pinned in region_config.txt)")
        << (library_.channel().empty() ? "" : " - channel " + library_.channel() + ", file " + library_.fileName())
        << "\n";
    if (!logWrittenSince_.empty()) {
        out << "  not the running game's: " << logWrittenSince_.string() << " has been written since\n";
    }
    out << "seat: " << (seated() ? "in a pilot's seat" : "not in a pilot's seat")
        << (telemetrySeat_.known ? " (Game Telemetry)" : logWrittenSince_.empty() ? " (Game.log)" : " (Game.log left behind)")
        << "\n";
    out << "blueprint library: " << library_.ownedCount() << " owned (" << library_.byHandCount()
        << " by hand), " << library_.unknownNames().size() << " received but unknown to this build, "
        << library_.historyRead() << " log files read, "
        << library_.archived() << " evidence lines kept"
        << (library_.historyPending() ? " (still reading)" : "") << "\n";
    out << "ranks: " << library_.contractsKept() << " contracts of the player's own kept, counted from "
        << Reputation::versionName(library_.countsFrom()) << ", old logs checked for the game they are of: "
        << (library_.logsChecked() ? "yes" : "not yet") << "\n";
    for (const auto& [name, stamp] : library_.unknownNames()) {
        out << "  unknown: " << name << " (" << stamp << ")\n";
    }
    out << "recording: " << (recordScans_ ? "on" : "off") << ", live: "
        << (liveModeActive_ ? "on" : "off") << ", last value: " << lastRecognizedSignature_ << "\n";
    // The rock view reads a panel's figures by their shapes and needs nothing
    // for that; only the ore's name wants Tesseract's data beside the exe.
    // Noted here so a "the rock view does nothing" report can be diagnosed.
    {
        std::error_code ec;
        const bool data = std::filesystem::exists("./tessdata/eng.traineddata", ec);
        out << "rock view: on, ore names: "
            << (data ? "read (tessdata beside the program)" : "not read (no tessdata beside the program)") << "\n";
    }
}

// What the capture looked like: a black picture means the capture path
// sees nothing (exclusive full screen, wrong adapter), a white one that HDR
// highlights were clipped - both read as "nothing recognised" otherwise
void Application::noteCapture(const cv::Mat& image) {
    if (image.empty()) {
        captureStats_ = "empty - nothing came back from the capture";
        return;
    }
    cv::Mat gray;
    if (image.channels() == 1) gray = image;
    else cv::cvtColor(image, gray, image.channels() == 4 ? cv::COLOR_BGRA2GRAY : cv::COLOR_BGR2GRAY);
    const double black = 100.0 * cv::countNonZero(gray <= 5) / gray.total();
    const double white = 100.0 * cv::countNonZero(gray >= 250) / gray.total();
    std::ostringstream s;
    s << image.cols << "x" << image.rows << ", mean brightness " << std::fixed << std::setprecision(1)
      << cv::mean(gray)[0] << ", black " << black << " %, white " << white << " %";
    captureStats_ = s.str();
}

void Application::writeSessionInfo() {
    std::error_code ec;
    std::filesystem::create_directories(dataPath("debug"), ec);
    if (ec) return;
    {
        std::ofstream out(dataPath("debug/session.txt"), std::ios::trunc);
        if (out.is_open()) describeSetup(out);
    }
    mirrorConfigToDebug();
}

bool Application::noteCapturePath() {
    const ScreenCapture::Source source = screenCapture_.lastSource();
    if (source == ScreenCapture::Source::None) return false;
    const std::string path = sourceName(source);
    if (path == capturePath_) return false;
    const bool first = capturePath_.empty();
    std::string line = "changed " + timeStamp("%H:%M:%S") + ": " + capturePath_ + " -> " + path;
    if (!screenCapture_.captureNote().empty()) line += " (" + screenCapture_.captureNote() + ")";
    capturePath_ = path;
    if (first) return false;   // the session's own line says it
    capturePathChanges_.push_back(line);
    if (capturePathChanges_.size() > CAPTURE_CHANGES_KEPT) capturePathChanges_.erase(capturePathChanges_.begin());
    capturePathChangeCount_++;
    return true;
}

// The settings are written out with the first session.txt, so debug/ carries them from the first round on, not only
// from the first orderly exit; a capture path that changes later (the duplication refused for a while, and back)
// writes it again with a line
void Application::noteSession() {
    if (!sessionNoted_) {
        sessionNoted_ = true;
        saveRegionConfig();
        writeSessionInfo();
    }
    if (noteCapturePath()) writeSessionInfo();
}

void Application::mirrorConfigToDebug() const {
    std::error_code ec;
    if (!std::filesystem::exists(dataPath(REGION_CONFIG_FILE), ec)) return;
    std::filesystem::create_directories(dataPath("debug"), ec);
    if (ec) return;
    std::filesystem::copy_file(dataPath(REGION_CONFIG_FILE), dataPath(std::string("debug/") + REGION_CONFIG_FILE),
                               std::filesystem::copy_options::overwrite_existing, ec);
}

void Application::snapshotFromConsole() {
    saveSnapshot();
    writeSessionInfo();   // now with the capture path the snapshot used
}

void Application::requestSnapshot() {
    // The hotkey arrives through the message pump, which a running scan
    // drives from inside itself: capturing again in there would cut into
    // the scan's own capture. Taken at the start of the next scan instead.
    if (inScan_) snapshotPending_ = true;
    else saveSnapshot();
}

void Application::takeSnapshotAsked() {
    if (!snapshotPending_) return;
    snapshotPending_ = false;
    saveSnapshot();
}

// The game's picture, whole, for the snapshot. The overlay frame would end
// up in it, so it steps aside.
cv::Mat Application::grabGamePicture(Datarunner::View* view) {
    const cv::Rect picture = pictureFor(signatureRegion_);
    const bool overlayShown = overlayHwnd_ && IsWindowVisible(overlayHwnd_);
    if (overlayShown) {
        ShowWindow(overlayHwnd_, SW_HIDE);
        Sleep(50);
    }
    // ...and what else lies over the game, with the overlay gone
    if (view) {
        std::vector<Datarunner::OverWindow> over;
        const bool known = Datarunner::windowsOver(ScreenCapture::gameWindow(), over);
        *view = Datarunner::viewOf(known, over, picture);
    }
    cv::Mat frame = screenCapture_.captureRegion(regionOf(picture));
    if (overlayShown) ShowWindow(overlayHwnd_, SW_SHOW);
    return frame;
}

void Application::saveSnapshot() {
    std::error_code ec;
    std::filesystem::create_directories(dataPath("debug"), ec);
    if (ec) return;

    // snapshotKeep_ at most (snapshots=, 50 unless said otherwise), the
    // oldest making room: a report needs one or two, and a 4K picture is ten
    // megabytes
    std::vector<std::filesystem::path> older;
    // dataPath("debug"), not "debug": the snapshots are written beside the
    // player data, while a bare relative path points at the folder the exe
    // sits in, where nothing is written and nothing would be pruned.
    for (const auto& entry : std::filesystem::directory_iterator(dataPath("debug"), ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("snapshot_", 0) == 0 && entry.path().extension() == ".png") older.push_back(entry.path());
    }
    std::sort(older.begin(), older.end());
    while (older.size() >= static_cast<size_t>(snapshotKeep_)) {
        std::filesystem::path note = older.front();
        note.replace_extension(".txt");
        std::filesystem::remove(older.front(), ec);
        std::filesystem::remove(note, ec);
        older.erase(older.begin());
    }

    const cv::Rect picture = pictureFor(signatureRegion_);
    // No picture without the game on screen: the screen is then other
    // programs'
    const bool game = gameOnScreen();
    // where Windows has the pointer as the picture is taken: at the kiosk
    // the game draws an arrow of its own, which the picture shows
    POINT cursor{};
    const bool pointed = GetCursorPos(&cursor) != FALSE;
    cv::Mat frame;
    if (game) frame = grabGamePicture();
    noteCapture(frame);   // the note describes THIS picture

    const std::string base = dataPath("debug/snapshot_") + timeStamp("%Y%m%d_%H%M%S");
    std::ofstream note(base + ".txt", std::ios::trunc);
    if (note.is_open()) {
        describeSetup(note);
        const char* what = frame.empty() ? "capture FAILED" : "the game picture";
        if (!game) {
            what = ScreenCapture::gameMinimised() ? "none, Star Citizen is minimised"
                                                  : "none, Star Citizen is not running";
        }
        note << "snapshot: " << what << " at " << picture.x << "," << picture.y << "\n";
        note << snapshotPointerWords(pointed, cursor.x, cursor.y, picture) << "\n";
    }
    bool saved = false;
    if (!frame.empty()) saved = cv::imwrite(base + ".png", frame);
    std::cout << "\n[snapshot] " << base << (saved ? ".png" : ".txt (no picture)") << std::endl;
    MessageBeep(saved ? MB_ICONASTERISK : MB_ICONHAND);
}

}  // namespace SCMiner
