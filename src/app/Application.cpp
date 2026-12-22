// Application's core: the start (initialize), the main loop (run, runWithGUI), the
// scan's pace, the hotkey, the settings (region_config.txt) and what's new. The
// services the loop calls are in the other files of src/app/.
#include "AppInternal.h"
#ifdef _WIN32
#include "MarkerLabelWindow.h"
#else
#include "MarkerLabelX11.h"
#endif
#include "Crews.h"
#include "Lang.h"
#include "LauncherStart.h"
#include "RailOrder.h"
#include "WalletKinds.h"

namespace SCMiner {

namespace app_detail {

// Everything the app writes goes under AppPaths::data() - %LOCALAPPDATA%\Bedrock,
// or beside the exe when portable.txt says so. Never simply beside the exe:
// a program folder gets replaced or deleted on an update, and the player's
// library, notes and settings must not be in the way when it does.
std::string dataPath(const std::string& name) {
    return (AppPaths::data() / name).string();
}

bool openDebugCsv(std::ofstream& out, const DebugCsv& log, bool lookAtOld, const std::filesystem::path& folder) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const std::filesystem::path path = folder / (std::string(log.name) + ".csv");
    if (lookAtOld && std::filesystem::exists(path, ec)) {
        bool stale = log.maxBytes > 0 && std::filesystem::file_size(path, ec) > log.maxBytes;
        if (!stale) {
            std::ifstream in(path);
            std::string first;
            std::getline(in, first);
            while (!first.empty() && (first.back() == '\r' || first.back() == '\n')) first.pop_back();
            stale = first != log.header;
        }
        if (stale) std::filesystem::rename(path, folder / (std::string(log.name) + ".old.csv"), ec);
    }
    const bool fresh = !std::filesystem::exists(path, ec);
    out.open(path, std::ios::app);
    if (fresh && out.is_open()) out << log.header << std::endl;
    return out.is_open();
}

std::string clockMillis(const char* format) {
    const auto clock = std::chrono::system_clock::now();
    const int millis =
        (int)(std::chrono::duration_cast<std::chrono::milliseconds>(clock.time_since_epoch()).count() % 1000);
    char ms[8] = {};
    std::snprintf(ms, sizeof(ms), ".%03d", millis);
    return timeStamp(format, std::chrono::system_clock::to_time_t(clock)) + ms;
}

std::string csvSafe(std::string text, std::size_t most) {
    if (text.size() > most) text.resize(most);
    for (char& c : text) {
        if (c == '"') c = '\'';
        if (c == '\n' || c == '\r') c = ' ';
    }
    return text;
}
}  // namespace app_detail

namespace {

// Debug pictures follow the recording switch - see recordScans_
static bool g_debugImages = false;

// The program's end after a close that left requests behind (leaveRequestsAtClose): where one is still on its way,
// the static objects are not torn down under it. All of Bedrock's own is written by then; its streams are flushed here.
void endLeavingRequests() {
    if (worksLeftRunning() == 0) return;   // all of them ended meanwhile: the end as always
    std::cout.flush();
    std::cerr.flush();
    std::fflush(nullptr);
    std::_Exit(0);   // (what main returns after a run)
}
}  // namespace

namespace app_detail {

void saveDebugCapture(const std::string& name, const cv::Mat& image) {
    if (!g_debugImages) return;
    std::error_code ec;
    std::filesystem::create_directories(dataPath("debug"), ec);
    if (!ec) {
        cv::imwrite(dataPath("debug/" + name), image);
    }
}

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
// What logScan said of the scan being made, for its picture in a session
// recording (Ctrl+Alt+R): the result word and the value, -1 none logged yet
std::string g_recResult;
int g_recValue = -1;
#endif
// The one Application, for the overlay's window procedure
Application* g_appInstance = nullptr;
}  // namespace app_detail

Application::Application() {
    g_appInstance = this;
}

Application::~Application() {
    stop();
    markerLabel_.reset();   // its thread first: it reads the screen through screenCapture_ (Windows)
    // the stream's thread ends; the wallet's session has its last moment written
    if (telemetryFeed_) telemetryFeed_->stop();
    walletShipStop_->store(true);   // (the older logs' reading ends at its next line)
    walletShipScan_.finish();
    if (wallet_) wallet_->flush();
    rockScans_.gone();
    keepRockScans(true);
    destroyOverlay();
    g_appInstance = nullptr;
    leaveRequestsAtClose();   // last: all is written, and nothing shows any more
}

// Each request on its way gets until CLOSE_REQUESTS_MS from now, and one with no answer by then is left behind
// (AppJob::leaveBehindAfter). None of them uses the Application - each works on copies of its own -, and the only
// files they write are UEX's lists, each written beside it and moved into place (keepFile): a list cut short by the
// program's end leaves the one kept before. The jobs on the player's own computer are waited for, as before.
void Application::leaveRequestsAtClose() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(CLOSE_REQUESTS_MS);
    const int left = leaveJobsBehindAfter(deadline, pluginJob_, feedbackJob_, crewListJob_, crewJob_, linkJob_,
                                          linkAskJob_, rockShareJob_, shareJob_, stationsJob_, uexJob_, uexShopsJob_,
                                          goalShipsJob_, uexSendJob_, uexDirectoryJob_, uexMarketJob_, uexThreadsJob_,
                                          uexVersionsJob_);
    if (left == 0) return;
    std::cout << "[close] " << left << " request(s) left without their answer" << std::endl;
    std::atexit(endLeavingRequests);
}

bool Application::initialize() {
    // Load the saved capture region first
    loadRegionConfig();
    // (developer builds: BEDROCK_LANG goes before region_config.txt's language)
    Lang::fromEnvironment();
    g_debugImages = recordScans_;

    // How much of the machine one scan may take at once. Left alone,
    // OpenCV spreads across every core there is, and measured on a
    // sixteen-core machine that came to nearly eight cores held down for
    // as long as the program ran - beside a game that wants those cores
    // itself. A quarter of the cores, never fewer than two, never more
    // than six: the scan takes a little longer and the game keeps its
    // frame times. On a four-core machine this is the difference between
    // leaving it two cores and leaving it none.
    {
        const int cores = (std::max)(1, (int)std::thread::hardware_concurrency());
        const int want = scanThreads_ > 0 ? scanThreads_
                                          : std::clamp(cores / 4, 2, 6);
        cv::setNumThreads(want);
        std::cout << "[cpu] " << cores << " cores, scan uses " << want << std::endl;
    }
    refreshAutoAim(true);
    refreshHudScale();

    // The blueprint library: what was ticked and read so far, then the
    // game's log - its backups are read one per tick from here on
    library_.load();
    followGameLog();

    // Ask once, in the background, whether there is a newer version.
    // Nothing is downloaded by asking and nothing is installed without
    // being asked; update=0 in region_config.txt stops it entirely.
    updater_.configure(updateUrl_.empty() ? BEDROCK_UPDATE_URL : updateUrl_, updateCheck_);
    // ...with the install's own number, so that installs are counted rather
    // than addresses - unless stats=0 (see Updater::installId). The refinery
    // workloads carry it too: the service holds back an install that sends
    // too many readings that do not fit.
    installId_ = statsWanted_ ? Updater::installId(AppPaths::file(INSTALL_ID_FILE)) : std::string();
    rockSession_ = RockScans::newSession();
    updater_.setInstallId(installId_);
    updater_.checkInBackground();
    lastUpdateCheck_ = std::chrono::steady_clock::now();

    std::cout << "=========================================" << std::endl;
    std::cout << "  BEDROCK" << std::endl;
    std::cout << "  Mining Companion for Star Citizen" << std::endl;
    std::cout << "=========================================\n" << std::endl;

    // Initialize the OCR engine
    OCRConfig ocrConfig;
    ocrConfig.tessdataPath = "./tessdata";
    ocrConfig.language = "eng";
    ocrConfig.pageSegMode = 8;      // PSM 8 = single word (best for lone numbers)
    ocrConfig.minConfidence = 20.0; // low threshold, we add a consistency check on top

#ifdef BEDROCK_TESSERACT
    std::cout << "Initializing Tesseract OCR..." << std::endl;
    std::cout << "tessdata path: " << ocrConfig.tessdataPath << std::endl;
#endif

    // Digit templates for the OCR-free reader, harvested from real captures
    const int glyphTemplates = glyphReader_.loadTemplates("./glyphs");
    std::cout << "Loaded " << glyphTemplates << " glyph templates." << std::endl;

    // Tesseract is opt-in (SCMINER_OCR=1) and its data is not shipped; without
    // it the app simply has no OCR, which is the normal state
    ocrAvailable_ = ocrEngine_.initialize(ocrConfig);
#ifdef BEDROCK_TESSERACT
    if (!ocrAvailable_) std::cout << "OCR: no tessdata beside the exe - off (the reader does not need it)" << std::endl;
#endif
    std::cout << (glyphReader_.usesEmbeddedTemplates() ? "Templates: built in" : "Templates: from ./glyphs") << std::endl;

    // The second reader. Without it the scan runs on the glyph reader alone;
    // SCMINER_NO_TEXTLINE=1 asks for that on purpose.
    if (!DEV_ENV("SCMINER_NO_TEXTLINE")) {
        const auto lineStart = std::chrono::steady_clock::now();
        const bool lines = textLines_.loadEmbedded();
        std::cout << "Second reader: " << (lines ? "ready" : "could not be loaded - the glyph reader reads alone")
                  << " (" << static_cast<int>(std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - lineStart).count())
                  << " ms)" << std::endl;
        // ...and its 5.0 model, for the 5.0 panel and its list (fiveLines_)
        const auto fiveStart = std::chrono::steady_clock::now();
        const bool five = fiveLines_.loadEmbedded(TextLineReader::Model::Five);
        std::cout << "Second reader for 5.0 panels: "
                  << (five ? "ready" : "could not be loaded - they are read with the other model")
                  << " (" << static_cast<int>(std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - fiveStart).count())
                  << " ms)" << std::endl;
    }

    analyzer_.setSystemFilter(currentSystem_);
    writeSessionInfo();

    std::cout << "\nControls:" << std::endl;
    std::cout << "  L        - toggle live mode" << std::endl;
    std::cout << "  S / F9   - single scan" << std::endl;
    std::cout << "  M        - manual signature input (console)" << std::endl;
    std::cout << "  R        - re-detect the capture region" << std::endl;
    std::cout << "  +/-      - adjust the scan interval" << std::endl;
    std::cout << "  Q/ESC    - quit" << std::endl;
    std::cout << "  Ctrl+Alt+S (anywhere) - snapshot of the game picture to debug/" << std::endl;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    std::cout << "  Ctrl+Alt+R (anywhere) - session recording on / off (dev build)" << std::endl;
#endif
    std::cout << "\n=========================================\n" << std::endl;

    return true;
}

TextLineReader* Application::fiveReader() {
    if (fiveLines_.ready()) return &fiveLines_;
    return textLines_.ready() ? &textLines_ : nullptr;
}

void Application::run() {
    running_ = true;

    std::cout << "Press 'L' for live mode or 'M' for manual input...\n" << std::endl;

    lastScanTime_ = std::chrono::steady_clock::now();

    while (running_) {
        // Poll keyboard input
        if (_kbhit()) {
            int key = _getch();

            switch (key) {
                case 'l':
                case 'L':
                    toggleLiveMode();
                    break;

                case 'm':
                case 'M': {
                    // Pause live mode for manual input
                    bool wasLive = liveModeActive_;
                    liveModeActive_ = false;

                    std::cout << "\nEnter signature value: ";
                    int manualValue = 0;
                    if (!(std::cin >> manualValue)) {
                        std::cin.clear();
                        std::cin.ignore(1024, '\n');
                        manualValue = 0;
                    }

                    if (manualValue > 0) {
                        std::string report = analyzer_.generateReport(manualValue);
                        std::cout << report << std::endl;
                    }

                    // Resume live mode if it was active
                    if (wasLive) {
                        liveModeActive_ = true;
                        std::cout << "\n[LIVE] mode resumed..." << std::endl;
                    }
                    break;
                }

                case 's':
                case 'S':
                    triggerScan();
                    break;

                case 'r':
                case 'R':
                    lastRecognizedSignature_ = 0;
                    std::cout << "\nThe region will be re-detected on the next scan..." << std::endl;
                    break;

                case '+':
                case '=':
                    captureIntervalMs_ = (std::max)(100, captureIntervalMs_ - 100);
                    std::cout << "\nScan interval: " << captureIntervalMs_ << "ms" << std::endl;
                    break;

                case '-':
                case '_':
                    captureIntervalMs_ = (std::min)(3000, captureIntervalMs_ + 100);
                    std::cout << "\nScan interval: " << captureIntervalMs_ << "ms" << std::endl;
                    break;

                case 'q':
                case 'Q':
                case 27:  // ESC
                    running_ = false;
                    break;

                case 0:
                case 224: {
                    // Function keys (extended key code)
                    int fKey = _getch();
                    if (fKey == 67) {  // F9
                        triggerScan();
                    }
                    break;
                }

                default:
                    break;
            }
        }

        // Live mode: automatic scan at a fixed interval
        if (liveModeActive_) {
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastScanTime_).count();

            if (elapsed >= captureIntervalMs_) {
                lastScanTime_ = now;
                if (gameOnScreen()) processScanLive();
            }
        }

        // Manual scan if requested
        if (scanRequested_) {
            scanRequested_ = false;
            if (gameOnScreen()) processScan();
        }

        // Short sleep to spare the CPU
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::cout << "\nApplication closed." << std::endl;
}

void Application::runWithGUI(HINSTANCE hInstance) {
    running_ = true;

    // Below normal priority: a reading waits for a core the game leaves free
    // rather than taking one from it - the second reader keeps several busy
    // for most of a second, enough to make the game stutter. The scan is light
    // and gets what it needs; on a full machine it only comes a moment later.
#ifdef _WIN32
    if (!DEV_ENV("SCMINER_NORMAL_PRIORITY")) SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#endif

    // Create the GUI
    gui_ = std::make_unique<MinerGUI>();
    if (!gui_->initialize(hInstance)) {
        std::cerr << "Failed to create the GUI!" << std::endl;
        MessageBoxW(nullptr, tr(L"Failed to create the GUI!"), L"Bedrock", MB_ICONERROR);
        return;
    }

    // The capture region overlay, only when asked for (overlay=1); every
    // use of overlayHwnd_ below is guarded, so without it nothing shows
    if (overlayEnabled_) createOverlayWindow(hInstance);

    // System selection callback
    gui_->setSystemChangedCallback([this](const std::string& system) {
        currentSystem_ = system;
        analyzer_.setSystemFilter(system);
        // The wider choice, made on purpose: the place filter steps back
        // until the log names a new place (see applyGameState) - and so do
        // the rocks around a station: at Levski, Nyx picked by hand counts
        // Nyx I's rocks again beside the usual ones
        if (!analyzer_.placeFilter().empty()) {
            analyzer_.setPlaceFilter("");
            if (gui_) gui_->setPlace(placeLine_, "");
        }
        analyzer_.setRocksAround("");
        std::cout << "System switched to: " << system << std::endl;

        // Re-run the analysis for the current signature with the new filter
        reshowSignature();
    });

    // Live mode callback
    gui_->setPlaceOverrideCallback([this](const std::string& place) { setPlaceOverride(place); });
    // The Blueprints window's box that puts the marks into the game's texts,
    // and the one beside it for the names
    gui_->setGameTexts(gameTextsWanted_, gameTextsNote_);
    gui_->setGameNames(gameNamesWanted_);
    // Reporting to UEX: the player's key, where they gave one, and what the
    // window says of it
    uexKey_ = UexKey::load();
    gui_->setUexAccountCallback([this](int action, const std::string& text) { uexAccountAction(action, text); });
    // The rail in the player's order, and a new one kept
    gui_->setRailOrder(railOrder_);
    gui_->setRailOrderCallback([this](const std::vector<std::string>& order) {
        railOrder_ = order;
        saveRegionConfig();
    });
    gui_->setDatarunnerCallback([this](int action, int shot, int row, int value) {
        datarunnerAction(action, shot, row, value);
    });
    pushUexAccount();
    gui_->setGameTextsCallback([this](bool on) { setGameTextsWanted(on); });
    gui_->setGameNamesCallback([this](bool on) { setGameNamesWanted(on); });
    // The Refinery window's box that shares refinery workloads
    gui_->setRefineryShare(refineryShare_, !refineryServiceUrl().empty());
    gui_->setRefineryShareCallback([this](bool on) { setRefineryShare(on); });
    // ...and the Settings window's box that shares rock scans
    gui_->setRockShare(rockShare_, !refineryServiceUrl().empty());
    gui_->setRockShareCallback([this](bool on) { setRockShare(on); });
    // ...the Settings' Start box and Star Citizen page
    setupSettings();
    // ...and its box for a sound when the scan finds a target ore
    setupTargetPing();
    // ...and the Feedback page, in the rail under the same condition: what
    // Send does, and what the page says goes along
    gui_->setFeedbackCallback([this](const std::string& text, const std::string& name, bool debugFolder) {
        sendFeedback(text, name, debugFolder);
    });
    // ...and the Wallet page's kinds set by hand on its changes (WalletKinds.h)
    gui_->setWalletKindCallback([this](long long at, const std::string& kind) {
        if (wallet_) setKindByHand(*wallet_, at, kind);
    });
    serviceFeedback();
    // ...and the Community page's crews, under the same condition
    {
        MinerGUI::CrewCalls calls;
        calls.list = [this] { askCrews(); };
        calls.post = [this](const std::string& discord, const std::string& name, const std::string& text) {
            postCrew(discord, name, text);
        };
        calls.own = [this](const std::string& what) { ownCrew(what); };
        calls.report = [this](const std::string& id) { reportCrew(id); };
        gui_->setCrewCalls(std::move(calls));
        gui_->setCrewDiscord(crewDiscord_);
    }
    // ...the Discord link on it; the page itself where the build has a
    // community address - its own, or the refinery service's
    {
        MinerGUI::LinkCalls calls;
        calls.link = [this](const std::string& code) { sendLinkCode(code); };
        calls.ask = [this](const std::string& handle) { askLink(handle); };
        gui_->setLinkCalls(std::move(calls));
        gui_->setCommunity(Crews::shownWith(communityServiceUrl(), refineryServiceUrl()).page);
    }
    loadPlaceOverride();
    gui_->setLiveModeCallback([this](bool active) { applyLiveMode(active); });
    // The update strip: one click fetches, the next installs. Nothing
    // happens without one, and the app only quits once the script that
    // replaces it has actually started.
    gui_->setUpdateActionCallback([this] {
        switch (updater_.state()) {
            case Updater::State::Available:
                updater_.downloadInBackground();
                break;
            case Updater::State::Ready:
                // The waiter for the RSI Launcher holds the exe the update
                // writes over: it goes first, and the Bedrock the update
                // starts brings it back (LauncherStart)
                LauncherStart::stopWaiter();
                if (updater_.apply()) {
                    if (gui_) PostMessage(gui_->windowHandle(), WM_CLOSE, 0, 0);
                } else {
                    LauncherStart::keep();
                }
                break;
            case Updater::State::Downloading:
            case Updater::State::Checking:
                break;      // already busy; let it finish
            default:
                updater_.checkInBackground();   // ask again, now
                break;
        }
    });

    // Manual signature input callback
    gui_->setManualAnalyzeCallback([this](int signature) {
        std::cout << "Manual signature: " << signature << std::endl;
        lastRecognizedSignature_ = signature;
        auto results = analyzer_.analyzeSignature(signature);
        gui_->updateResults(signature, results, -1.0, analyzer_.outOfPlace());
        signatureReadAt_.reset();   // typed: no marker it goes with (ShownSignature.h)
        displayResultsCompact(results, signature);
    });

    // Single scan callback (SCAN button / S key)
    gui_->setScanRequestedCallback([this]() {
        triggerScan();
    });

    // Auto-tracking toggle
    gui_->setTrackModeCallback([this](bool enabled) {
        setAutoTrack(enabled);
    });

    // The zoom, if this machine has been told one before
    if (uiScalePercent_ > 0) gui_->setUiScale(uiScalePercent_);
    gui_->setUiScaleCallback([this](int percent) {
        uiScalePercent_ = percent;
        saveRegionConfig();
    });

    // A rank picked in the Grind Planner, or the logs' word taken again
    gui_->setRankSetCallback([this](int faction, int ladder, int rank) {
        library_.setRank(faction, ladder, rank);
        pushRanks();
    });

    // A blueprint ticked or unticked by hand in the Blueprints window
    gui_->setOwnedToggleCallback([this](int blueprint, bool owned) {
        library_.setByHand(blueprint, owned);
        pushLibrary();
        // ...and into the game's texts, a moment later: ticks come in runs
        gameTextsDue_ = true;
        gameTextsDueAt_ = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    });

    // A backup put back in the Your data card. What it wrote is the truth
    // from here on: the library is read again at once - left alone, its next
    // save would put the one in memory back over it - and the settings file
    // stays as the backup has it until the next start reads it. It is
    // written on every close, so without the hold it would never be read.
    gui_->setDataRestoredCallback([this]() {
        library_.load();
        const std::filesystem::path log = library_.gameLog();
        library_.setGameLog(log);
        pushLibrary();
        gameTextsDue_ = true;
        gameTextsDueAt_ = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        settingsHeld_ = true;
        // ...and the plugins, from what the backup put back
        if (plugins_) {
            plugins_->load();
            for (const auto& info : plugins_->found()) plugins_->restart(info.id);
            pushPlugins();
        }
    });

    // The plugins: found, started, and handed the window
    setUpPlugins();

    // Ctrl+Alt+K, system-wide: keep the last few minutes of recording -
    // only while recording is on at all; otherwise the key stays free
    if (recordScans_) {
        gui_->setKeepRecordingCallback([this]() {
            keepRecording();
        });
    } else {
        gui_->releaseKeepHotkey();
    }
    // Ctrl+Alt+S, system-wide, always: the picture as the scan sees it
    gui_->setSnapshotCallback([this]() { requestSnapshot(); });
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // Ctrl+Alt+R, system-wide (dev builds): a session recording on or off.
    // The key can come while a scan pumps the messages; it is acted on
    // between two scans (tendSessionRecording).
    gui_->setSessionRecordingCallback([this]() { sessionToggle_ = true; });
#endif

    // The scan pumps the window's messages at every expensive step, so the
    // window stays draggable while live mode works; otherwise a scan holds the
    // thread, and the title bar with it, for 0.6-2.7 s.
    auto breathe = [this]() { if (gui_ && inScan_) gui_->processMessages(); };
    screenCapture_.setYield(breathe);
    ocrEngine_.setYield(breathe);

    // Capture region callback - applies the region and runs a test scan
    // AUTO: back to the box derived from the game's viewport
    gui_->setRegionAutoCallback([this]() {
        aimAuto_ = true;
        aimViewport_ = cv::Rect();
        if (!refreshAutoAim(true) && gui_) gui_->setRegionAuto(true);
        saveRegionConfig();
        updateOverlayPosition();
    });

    gui_->setRegionChangedCallback([this](int x, int y, int w, int h) {
        signatureRegion_.x = x;
        signatureRegion_.y = y;
        signatureRegion_.width = w;
        signatureRegion_.height = h;
        // Typed by hand: the box stays where it was put
        aimAuto_ = false;
        aimViewport_ = cv::Rect();
        if (gui_) gui_->setRegionAuto(false);
        saveRegionConfig();
        std::cout << "Region set: " << x << "," << y << " (" << w << "x" << h << ")" << std::endl;

        // Hide the overlay so its frame is not captured
        if (overlayHwnd_) {
            ShowWindow(overlayHwnd_, SW_HIDE);
            Sleep(100);
        }

        dropLock();   // the aim point moved, restart tracking
        cv::Rect takenFrom;
        cv::Mat signatureImage = captureSignatureImage(&takenFrom);

        if (!signatureImage.empty()) {
            saveDebugCapture("region_apply.png", signatureImage);
            if (autoTrack_) {
                std::cout << (lastScanTracked_
                                  ? "[label found at " + std::to_string(takenFrom.x) + "," +
                                        std::to_string(takenFrom.y) + "]"
                                  : "[no label found - using the fixed region]")
                          << std::endl;
            }

            auto candidates = screenCapture_.preprocessCandidates(signatureImage);
            auto recognizedValue = ocrEngine_.recognizeBest(
                candidates, readingPolicy());

            if (recognizedValue) {
    int scannedValue = *recognizedValue;   // already repaired by the reading policy
                std::cout << "[OCR recognized: " << scannedValue << "]" << std::endl;
                lastRecognizedSignature_ = scannedValue;
                auto results = analyzer_.analyzeSignature(scannedValue);
                gui_->updateResults(scannedValue, results, ocrEngine_.getLastConfidence(), analyzer_.outOfPlace());
                signatureReadAt_ = std::chrono::steady_clock::now();
                displayResultsCompact(results, scannedValue);
            } else {
                std::cout << "[OCR failed - check debug/region_apply.png]" << std::endl;
            }
        }

        // Show the overlay again for further adjustments
        if (overlayHwnd_) {
            ShowWindow(overlayHwnd_, SW_SHOW);
        }

        saveRegionConfig();
    });

    // Hand the loaded region values (from initialize()) to the GUI
    gui_->setRegionValues(signatureRegion_.x, signatureRegion_.y,
                          signatureRegion_.width, signatureRegion_.height);
    gui_->setRegionAuto(aimAuto_);
    gui_->setTrackingStatus(autoTrack_, false, signatureRegion_.x, signatureRegion_.y);
    updateOverlayPosition();

    // The work orders read off refinery terminals before - the followed log's
    // channel's -, and the window's "Collected" taking one off the list
    followRefineryChannel();
    gui_->setRefineryOrderDoneCallback([this](const RefineryOrder& done) {
        const auto& all = refineryOrders_.orders();
        for (size_t i = 0; i < all.size(); i++) {
            if (all[i].station == done.station && all[i].number == done.number && all[i].due == done.due) {
                refineryOrders_.remove(i);
                refineryOrders_.save(refineryOrdersFile_);
                std::cout << "\n[refinery] " << done.station << ": work order " << done.number << " collected" << std::endl;
                break;
            }
        }
        pushRefineryOrders();
    });
    pushRefineryOrders();

    gui_->show();

    // ...and, once, what changed since the version they had - and Bedrock explained, once per install, remembered
    // as soon as it is open, however it was opened
    gui_->setExplainedShownCallback([this]() {
        if (explainedShown_) return;
        explainedShown_ = true;
        saveRegionConfig();
    });
    maybeShowWhatsNew();
    // UEX, offered once: at the first start, when nobody has a key in yet.
    // It waits for the window to be free. A build without Bedrock's app token
    // can do nothing with an account.
    if (uexWanted_ && !uexOffered_ && uexKey_.empty() && !uexToken().empty()) gui_->offerUex();

    // Come back scanning if that is how the app was left. An instance that
    // starts idle looks exactly like one that is working, and the difference
    // only surfaces much later - in a saved recording that turns out to be
    // minutes old, or in readings that never arrive.
    if (startLive_) {
        applyLiveMode(true);
        gui_->setLiveModeActive(true);
    }

    lastScanTime_ = std::chrono::steady_clock::now();

    // Main loop with GUI
    while (running_ && gui_->isOpen()) {
        // Pump Windows messages
        if (!gui_->processMessages()) {
            break;
        }

        // Poll console input (when a console is attached)
        if (_kbhit()) {
            int key = _getch();

            switch (key) {
                case 'l':
                case 'L':
                    toggleLiveMode();
                    gui_->setLiveModeActive(liveModeActive_);
                    break;

                case 's':
                case 'S':
                    triggerScan();
                    break;

                case 'r':
                case 'R':
                    lastRecognizedSignature_ = 0;
                    std::cout << "The region will be re-detected..." << std::endl;
                    break;

                case 'q':
                case 'Q':
                case 27:
                    running_ = false;
                    break;
            }
        }

        // The blueprint library follows the game's log
        pollLibrary();
        // ...and the plugins with it: their older logs a while each round
        servicePlugins();
        // ...the Datarunner the game's ScreenShots folder, more often, and the
        // commodity terminal in use
        if (watchScreenshots()) pushDatarunner();
        if (watchTerminal()) pushDatarunner();
        // ...and a refinery's terminal, at a station that has one
        lookForRefinery();
        // ...and the fabrication kiosk's blueprint list, on foot
        lookForFabricator();
        handRefineryOrdersToUex();
        serviceRefineryShare();
        tendRockScans();
        // ...and a 5.0 list's rows the moment their job has read them, not at the next look (fiveListLook)
        if (fiveTallyDecides()) takeFiveListLook();
        serviceRockShare();
        serviceFeedback();
        serviceCommunity();
        // ...and what the Settings' Star Citizen page asked of the game's files
        serviceGameTelemetry();
        // ...and a sound file chosen there for target ores
        serviceTargetSound();
        // ...and the aUEC balance from the game's own stream, for the Wallet page
        serviceWallet();
        // ...and the label under the game's marker: up while it may be, its rim on the beat
        tendMarkerLabel();
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
        tendSessionRecording();
        tendCursorLog();
#endif

        // Live mode
        if (liveModeActive_) {
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastScanTime_).count();

            // The wait is never shorter than captureIntervalMs_, and working
            // it out walks every window on the desktop: asked only once that
            // much has passed, not on every round of this loop
            if (elapsed >= captureIntervalMs_) {
                const int wait = effectiveIntervalMs();
                if (elapsed >= wait) {
                    intervalMs_ = (double)wait;   // logged, so it can be checked
                    lastScanTime_ = now;
                    // ...while the game is on screen: without it the screen is
                    // other programs', and nothing on it is Bedrock's to read
                    if (gameOnScreen()) processScanWithGUI();
                }
            }
        }

        // Single scan
        if (scanRequested_) {
            scanRequested_ = false;
            if (gameOnScreen()) processScanWithGUI();
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // A session recording ends with the app: every file finished, so each plays
    stopSessionRecording("exit", false);
    cursorLog_.stop();
#endif
    // the player's crew off the Community page's list as Bedrock closes
    removeCrewAtClose();
    std::cout << "Application closed." << std::endl;
}

// Whether Star Citizen runs: its window on screen, or else its process - a
// minimised game is still running, and a game whose window class changed in
// a patch is still found by its process. The process list is gone through
// every two seconds at the most.
bool Application::gameUp() {
    if (ScreenCapture::gameViewport()) return true;
    return gameProcessUp();
}

// ...and whether any of it is on the screen: nothing reads the screen
// without it. Minimised, the game is all other programs' there. A game whose
// window is not found at all is still read while its process runs.
bool Application::gameOnScreen() {
    if (ScreenCapture::gameViewport()) return true;
    if (ScreenCapture::gameMinimised()) return false;
    return gameProcessUp();
}

bool Application::gameProcessUp() {
    const auto now = std::chrono::steady_clock::now();
    if (now - gameProcessChecked_ >= std::chrono::seconds(2)) {
        gameProcessChecked_ = now;
        gameProcess_ = GameFiles::gameRunning();
    }
    return gameProcess_;
}
namespace app_detail {

// Whether the window in front lies over the game. Not when it is the game,
// one of this app's own windows, or the desktop and the taskbar behind
// everything - and not when it is on another screen: the game is in full
// view there and still being played, and a chat open on a second monitor
// must not slow the scan down.
bool gameCovered(HWND game) {
#ifdef _WIN32
    HWND front = GetForegroundWindow();
    if (!front || front == game) return false;
    DWORD process = 0;
    GetWindowThreadProcessId(front, &process);
    if (process == GetCurrentProcessId()) return false;
    char cls[64] = {};
    GetClassNameA(front, cls, sizeof(cls));
    for (const char* shell : {"Progman", "WorkerW", "Shell_TrayWnd", "Shell_SecondaryTrayWnd"}) {
        if (std::strcmp(cls, shell) == 0) return false;
    }
    if (IsIconic(front) || !IsWindowVisible(front)) return false;
    RECT f{}, g{}, both{};
    if (!GetWindowRect(front, &f) || !GetWindowRect(game, &g)) return true;
    if (!IntersectRect(&both, &f, &g)) return false;
    const long long overlap = (long long)(both.right - both.left) * (both.bottom - both.top);
    const long long whole = (long long)(g.right - g.left) * (g.bottom - g.top);
    return whole > 0 && overlap > whole / 20;   // more than a twentieth of it
#else
    (void)game;
    return false;
#endif
}
}  // namespace app_detail

// How long to wait before the next scan. The base is what the player
// set; on top of it comes what the situation allows.
//
// Three things stretch it:
//
//  - The game is not the window in front. Then there is nothing on
//    screen to read at all and the scan is pure heat.
//  - The player is on foot, as Game Telemetry says: there is no ship's
//    scan to read.
//  - The player is in a ship or vehicle without a mining laser and
//    nothing was read for a minute: there is nothing to mine.
//
// The ceiling is deliberately low. Two seconds saves nearly everything
// there is to save; ten would save a little more and would now and then
// lose the first sight of a signature, which is the one thing this
// program is for. And nothing here returns zero scans: the slowest
// setting still looks four times a minute, so a wrong guess about what
// the player is doing shows up as latency, never as a dead program.
// The steps are ScanPace's (signatureWaitMs); here what the app knows.
int Application::effectiveIntervalMs() const {
    if (!easeIdle_) return captureIntervalMs_;
    PaceScene scene = paceScene();

    // Is the game in view? Only meaningful when one was actually FOUND:
    // with none, this says nothing about whether the game is running, and
    // guessing from silence is how a scanner talks itself into never
    // scanning. In view unless another window lies over it (gameCovered) -
    // not merely "in front", which a window on another screen is too.
    const HWND game = ScreenCapture::gameWindow();
    scene.watching = !game || !gameCovered(game);

    // Cost per scan on six threads: a sweep of the whole search area ~740 ms
    // of CPU, the area around the crosshair ~155 ms. With near sweeps doing
    // most of the work, 300 ms between quiet scans costs about 3/4 of a core
    // and sees a new marker within ~1/3 s. So while the game is in view a
    // quiet stretch slows the scan only in a ship that cannot mine: anywhere
    // else a deeper step would only add a wait after every rock.
    // A signature sometimes flashes up for a moment and is gone - that is
    // what accepted-flash is for, and it is a real reading. While the game
    // is in front, one second is as slow as this gets, so a flash is still
    // caught; once the window is behind something else there is nothing on
    // screen to flash at all, and two seconds is free.
    return signatureWaitMs(captureIntervalMs_, scene);
}

// Where the player is, for the pace of both scans (ScanPace.h); whether the
// game is in view is the signature scan's to ask
PaceScene Application::paceScene() const {
    PaceScene scene;
    scene.ship = seatShip();
    scene.onFoot = onFoot();
    scene.quietS = std::chrono::duration<double>(std::chrono::steady_clock::now() - lastFind_).count();
    return scene;
}

void Application::reshowSignature() {
    if (!gui_ || lastRecognizedSignature_ <= 0) return;
    auto results = analyzer_.analyzeSignature(lastRecognizedSignature_);
    gui_->updateResults(lastRecognizedSignature_, results, -1.0, analyzer_.outOfPlace());
}

OCREngine::ReadingPolicy Application::readingPolicy() {
    return makeReadingPolicy(analyzer_);
}

void Application::stop() {
    running_ = false;
}

void Application::triggerScan() {
    scanRequested_ = true;
    loadoutLookAgain();
}

void Application::toggleLiveMode() {
    liveModeActive_ = !liveModeActive_;

    if (liveModeActive_) {
        loadoutLookAgain();
        lastRecognizedSignature_ = 0;  // reset for a fresh detection
        lastScanTime_ = std::chrono::steady_clock::now();
        std::cout << "\n========================================" << std::endl;
        std::cout << "  [LIVE] mode ENABLED" << std::endl;
        std::cout << "  Scan interval: " << captureIntervalMs_ << "ms" << std::endl;
        std::cout << "  Press 'L' to stop" << std::endl;
        std::cout << "========================================\n" << std::endl;
    } else {
        std::cout << "\n[LIVE] mode DISABLED\n" << std::endl;
    }
}

void Application::setAutoTrack(bool enabled) {
    autoTrack_ = enabled;
    dropLock();
    std::cout << "Auto-tracking: " << (enabled ? "ON" : "OFF") << std::endl;
    saveRegionConfig();
}

// What changed, put up once on the first start after an update. The marker
// lives beside the player's things, not beside the exe: the program folder
// is what an update replaces, and a note that reappeared after every update
// would be exactly the thing it is trying not to be.
//
// A first-ever run is not an update. Nothing is new about a program someone
// is opening for the first time, so the first start only writes the marker -
// and offers Bedrock explained, as every start does until it was open once
// (startShows), new install or update alike.
// region_config.txt is the tell - it is written as soon as anything is
// changed or the app is closed, so anyone who has used Bedrock before has one.
void Application::maybeShowWhatsNew() {
    if (!gui_) return;
    const std::string marker = dataPath("seen_version.txt");
    std::string seen;
    {
        std::ifstream in(marker);
        if (in.is_open()) std::getline(in, seen);
    }
    while (!seen.empty() && (seen.back() == '\r' || seen.back() == ' '))
        seen.pop_back();
    std::error_code ec;
    const bool firstEverRun =
        seen.empty() && !std::filesystem::exists(dataPath(REGION_CONFIG_FILE), ec);
    const StartShows shows = startShows(seen, BEDROCK_VERSION, firstEverRun, explainedShown_);
    // Bedrock explained whatever the version: it opens once what comes up below is closed (tickStartCards)
    if (shows.explained) gui_->offerExplained();
    if (seen == BEDROCK_VERSION) return;

    {
        std::ofstream out(marker, std::ios::trunc);
        if (out.is_open()) out << BEDROCK_VERSION << std::endl;
    }
    switch (shows.whatsNew) {
        case WhatsNew::Tour:
            gui_->showTour();
            break;
        case WhatsNew::News:
            gui_->showNews();
            break;
        case WhatsNew::Thanks:
            gui_->showThanks();
            break;
        case WhatsNew::Card:
            gui_->showWhatsNew();
            break;
        case WhatsNew::Nothing:
            break;
    }
}

Application::StartShows Application::startShows(const std::string& seen, const std::string& version,
                                                bool firstEverRun, bool explainedShown) {
    StartShows shows;
    shows.whatsNew = whatsNewAfter(seen, version, firstEverRun);
    shows.explained = !explainedShown;
    return shows;
}

Application::WhatsNew Application::whatsNewAfter(const std::string& seen, const std::string& version,
                                                 bool firstEverRun) {
    if (seen == version || firstEverRun) return WhatsNew::Nothing;
    int major = 0, minor = 0, patch = 0;
    {
        size_t at = 0;
        while (at < seen.size() && std::isdigit((unsigned char)seen[at])) major = major * 10 + (seen[at++] - '0');
        if (at < seen.size() && seen[at] == '.') at++;
        while (at < seen.size() && std::isdigit((unsigned char)seen[at])) minor = minor * 10 + (seen[at++] - '0');
        if (at < seen.size() && seen[at] == '.') at++;
        while (at < seen.size() && std::isdigit((unsigned char)seen[at])) patch = patch * 10 + (seen[at++] - '0');
    }
    // 3.0 shows what it is, page by page in the news window, to everyone
    // coming from before it; the card is a link on its last page. A hotfix
    // of it does not show it twice, and the release after it no longer at all.
    if ((version == "3.0" || version.rfind("3.0.", 0) == 0) && major < 3) return WhatsNew::Tour;
    // ...and 3.1's, for Star Citizen 5.0, the same way: to everyone coming
    // from before it, first of all Game Telemetry and the RSI Launcher
    if ((version == "3.1" || version.rfind("3.1.", 0) == 0) && (major < 3 || (major == 3 && minor < 1)))
        return WhatsNew::Tour;
    // Coming from anything before 2.5 (1.x, 2.0.x, or a build older than the
    // marker): the news window, since the rock view and the game's contract
    // texts change what the window is for and a scrolling card would bury
    // them. From 2.5 on: the What's New card.
    const bool before25 = seen.empty() || major < 2 || (major == 2 && minor < 5);
    // 2.6.7 says thank you first, in the news window, to everyone coming
    // from before it - the card follows when that is closed. A hotfix of it
    // does not say it twice, and the release after it no longer at all.
    const bool thanks = version.rfind("2.6.7", 0) == 0 &&
                        (major < 2 || (major == 2 && (minor < 6 || (minor == 6 && patch < 7))));
    if (before25) return WhatsNew::News;
    if (thanks) return WhatsNew::Thanks;
    return WhatsNew::Card;
}

void Application::saveRegionConfig() {
    // After a restore the file is the backup's until the next start
    if (settingsHeld_) return;
    // Under AppPaths::data() (dataPath)
    std::ofstream file(dataPath(REGION_CONFIG_FILE));
    if (file.is_open()) {
        file << "x=" << signatureRegion_.x << std::endl;
        file << "y=" << signatureRegion_.y << std::endl;
        file << "width=" << signatureRegion_.width << std::endl;
        file << "height=" << signatureRegion_.height << std::endl;
        file << "autotrack=" << (autoTrack_ ? 1 : 0) << std::endl;
        file << "trackmargin=" << trackMargin_ << std::endl;
        // Written for the reader above; the box is automatic unless this
        // file says otherwise on purpose
        file << "fixedaim=" << (aimAuto_ ? 0 : 1) << std::endl;
        // The frame on screen, off unless asked for - see overlayEnabled_
        file << "overlay=" << (overlayEnabled_ ? 1 : 0) << std::endl;
        file << "record=" << (recordScans_ ? 1 : 0) << std::endl;
        file << "ease=" << (easeIdle_ ? 1 : 0) << std::endl;
        file << LabelSetting::configLine(markerLabelOn_) << std::endl;
        file << "threads=" << scanThreads_ << std::endl;
        file << "keeps=" << maxKeeps_ << std::endl;
        file << "snapshots=" << snapshotKeep_ << std::endl;
        file << "keepgb=" << maxKeepGb_ << std::endl;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
        // Ctrl+Alt+R's folder and its steady minimum of full pictures a second
        if (!recordDir_.empty()) file << "recorddir=" << recordDir_ << std::endl;
        file << "recordfps=" << recordFps_ << std::endl;
#endif
        // 100: pictures are read as captured (measured best); 0: the HUD scale
        // follows the game picture (1.5 on 4K); another number forces it
        file << "hudscale=" << hudScalePercent_ << std::endl;
        // How big the app draws itself, as set with Ctrl+plus / Ctrl+minus
        file << "uiscale=" << uiScalePercent_ << std::endl;
        // gamelog=<path to Game.log> pins the log the blueprint library
        // reads; normally it is found from the running game or the launcher
        if (!gameLogOverride_.empty()) file << "gamelog=" << gameLogOverride_ << std::endl;
        // ...and the one found last, for a start with neither the game nor
        // the launcher's log to say where it is
        if (!gameLogFound_.empty()) file << "gamelog_found=" << gameLogFound_ << std::endl;
        // Whether the scan was running when the app was last closed. A restart
        // that comes back idle looks identical to one that is working, and the
        // difference only shows up much later - in a recording that turns out
        // to be minutes old.
        file << "live=" << (liveModeActive_ ? 1 : 0) << std::endl;
        // Written back, not only read: this file is rewritten on every close, so
        // a value set by hand (update=0) would otherwise last one session.
        file << "update=" << (updateCheck_ ? 1 : 0) << std::endl;
        // stats=0: the update check goes without install_id.txt's number
        file << "stats=" << (statsWanted_ ? 1 : 0) << std::endl;
        file << "gametexts=" << (gameTextsWanted_ ? 1 : 0) << std::endl;
        file << "gamenames=" << (gameNamesWanted_ ? 1 : 0) << std::endl;
        // sharerefinery=0: the box in the Refinery window unticked - see
        // RefineryShare. On until then; an earlier test build's
        // "refineryshare" was off before anyone could choose, and is let go.
        file << "sharerefinery=" << (refineryShare_ ? 1 : 0) << std::endl;
        // sharerocks=0: the box in Settings unticked - see RockScans
        file << "sharerocks=" << (rockShare_ ? 1 : 0) << std::endl;
        // targetping=1: the Settings' box for a sound on a target ore ticked
        file << TargetPing::configLine(targetPing_) << std::endl;
        // uex=0: the Ore Finder never asks uexcorp.space for prices
        file << "uex=" << (uexWanted_ ? 1 : 0) << std::endl;
        // The Discord name typed for a crew on the Community page, for the
        // next one: as it went (Crews::discordName)
        if (!crewDiscord_.empty()) file << "crew_discord=" << crewDiscord_ << std::endl;
        // The language of Bedrock's own texts, lang/<code>.tsv (Lang.h); no line = English
        if (!Lang::configured().empty()) file << "language=" << Lang::configured() << std::endl;
        // The plugins whose Show box is unticked: not on the rail
        {
            std::string hidden;
            for (const std::string& id : pluginsHidden_) hidden += (hidden.empty() ? "" : ",") + id;
            file << "railhidden=" << hidden << std::endl;
        }
        // ...and the order the rail's tools and plugins were dragged into
        file << "railorder=" << RailOrder::text(railOrder_) << std::endl;
        // Reporting to UEX: 0, or when the player agreed to it (on a UEX
        // card); the key is not here but in uex_key.dat
        file << "uexreport=" << uexReportSince_ << std::endl;
        // ...and whether the first start's offer of it was made
        file << "uexoffered=" << (uexOffered_ ? 1 : 0) << std::endl;
        // ...and whether Bedrock explained was open once: it comes up by itself until then (startShows)
        file << "explained_shown=" << (explainedShown_ ? 1 : 0) << std::endl;
        // UEX Datarunner: 0, or when the player turned it on (on the UEX card)
        file << "datarunner=" << datarunnerSince_ << std::endl;
        // ...whether its pages final and sure go without a click: off until
        // the player switches that on too (datarunner_auto=1)
        file << Datarunner::autoSendLine(datarunnerAuto_.on) << std::endl;
        // ...and whether its introduction comes up when the rail opens it
        file << "datarunnerintro=" << (datarunnerIntroOff_ ? 0 : 1) << std::endl;
        if (!updateUrl_.empty()) file << "updateurl=" << updateUrl_ << std::endl;
        // The viewport the aim point was picked in. The point was chosen by
        // eye against the HUD, and the HUD is laid out in the viewport, not on
        // the desktop - so noting the viewport lets the point be carried over
        // when the game is later drawn at a different size or place.
        if (auto viewport = ScreenCapture::gameViewport()) {
            file << "viewx=" << viewport->x << std::endl;
            file << "viewy=" << viewport->y << std::endl;
            file << "vieww=" << viewport->width << std::endl;
            file << "viewh=" << viewport->height << std::endl;
        }
    }
    mirrorConfigToDebug();
}

void Application::loadRegionConfig() {
    std::ifstream file(dataPath(REGION_CONFIG_FILE));
    cv::Rect storedViewport;   // the viewport the saved aim point belongs to
    if (file.is_open()) {
        std::string line;
        while (std::getline(file, line)) {
            size_t pos = line.find('=');
            if (pos != std::string::npos) {
                std::string key = line.substr(0, pos);
                // The one key whose value is a path, not a number
                if (key == "gamelog") {
                    gameLogOverride_ = line.substr(pos + 1);
                    continue;
                }
                if (key == "gamelog_found") {
                    gameLogFound_ = line.substr(pos + 1);
                    continue;
                }
                if (key == "updateurl") {
                    updateUrl_ = line.substr(pos + 1);
                    continue;
                }
                // sending without a click: on only where the file says 1, off
                // where it has no such line (Datarunner::readAutoSendLine)
                if (Datarunner::readAutoSendLine(line, datarunnerAuto_.on)) continue;
                // a sound for target ores: on only where the file says 1
                // (TargetPing::readConfigLine)
                if (TargetPing::readConfigLine(line, targetPing_)) continue;
                // the label under the game's signal marker: on unless the
                // file says 0 (LabelSetting::readConfigLine)
                if (LabelSetting::readConfigLine(line, markerLabelOn_)) continue;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
                // recorddir=Z:\Resources\Videos\...: where Ctrl+Alt+R's
                // sessions go; quotes and blanks around it are let go
                if (key == "recorddir") {
                    std::string dir = line.substr(pos + 1);
                    while (!dir.empty() && (dir.back() == '\r' || dir.back() == ' ' || dir.back() == '"')) dir.pop_back();
                    while (!dir.empty() && (dir.front() == ' ' || dir.front() == '"')) dir.erase(dir.begin());
                    recordDir_ = dir;
                    continue;
                }
#endif
                if (key == "railorder") {
                    // (one saved before the Missions window: Missions under
                    // Blueprints, as on a rail never dragged)
                    railOrder_ = RailOrder::added(RailOrder::parse(line.substr(pos + 1)), "missions", "blueprints");
                    continue;
                }
                // the Discord name typed for the last crew; one out of form is let go
                if (key == "crew_discord") {
                    crewDiscord_ = Crews::discordName(line.substr(pos + 1));
                    if (!Crews::discordFits(crewDiscord_)) crewDiscord_.clear();
                    continue;
                }
                if (key == "language") {
                    Lang::configure(line.substr(pos + 1));
                    continue;
                }
                // the plugins kept off the rail, by id: "wikelo,blackbox"
                if (key == "railhidden") {
                    pluginsHidden_.clear();
                    std::stringstream ids(line.substr(pos + 1));
                    std::string id;
                    while (std::getline(ids, id, ',')) {
                        while (!id.empty() && (id.back() == '\r' || id.back() == ' ')) id.pop_back();
                        if (!id.empty()) pluginsHidden_.insert(id);
                    }
                    continue;
                }
                // a Unix second, past what an int holds in 2038
                if (key == "uexreport" || key == "datarunner") {
                    long long& since = key == "uexreport" ? uexReportSince_ : datarunnerSince_;
                    try {
                        since = std::stoll(line.substr(pos + 1));
                    } catch (const std::exception&) {
                        since = 0;
                    }
                    continue;
                }
                int value = 0;
                try {
                    value = std::stoi(line.substr(pos + 1));
                } catch (const std::exception&) {
                    continue;
                }

                if (key == "x") signatureRegion_.x = value;
                else if (key == "y") signatureRegion_.y = value;
                else if (key == "width") signatureRegion_.width = value;
                else if (key == "height") signatureRegion_.height = value;
                // "autotrack" is read for compatibility and ignored: tracking is
                // always on.
                else if (key == "autotrack") autoTrack_ = true;
                else if (key == "trackmargin") trackMargin_ = std::clamp(value, 50, 2000);
                // "aimauto" is read and dropped: an older file can hold a manual
                // setting with no button left to switch it back. The automatic box
                // is the right one.
                else if (key == "aimauto") { /* ignored */ }
                // A fixed box is still possible, but it has to be asked for
                // on purpose: fixedaim=1 with x/y/width/height below.
                else if (key == "fixedaim") aimAuto_ = (value == 0);
                else if (key == "overlay") overlayEnabled_ = (value != 0);
                // record=0 turns the rolling recording off. It is lossless and
                // therefore large - about 90 MB per minute of scanning, ~460 MB
                // for the full ring of five.
                else if (key == "record") recordScans_ = (value != 0);
                // ease=0 makes the scan run flat out. threads= caps how much of the
                // machine one scan may take at once; 0 works it out from the core count.
                else if (key == "ease") easeIdle_ = (value != 0);
                else if (key == "threads") scanThreads_ = std::clamp(value, 0, 64);
                else if (key == "keeps") maxKeeps_ = std::clamp(value, 1, 1000);
                else if (key == "snapshots") snapshotKeep_ = std::clamp(value, 1, 1000);
                else if (key == "keepgb") maxKeepGb_ = std::clamp(value, 1, 10000);
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
                else if (key == "recordfps") recordFps_ = std::clamp(value, 0, 30);
#endif
                else if (key == "live") startLive_ = (value != 0);
                else if (key == "update") updateCheck_ = (value != 0);
                else if (key == "stats") statsWanted_ = (value != 0);
                else if (key == "uex") uexWanted_ = (value != 0);
                else if (key == "uexoffered") uexOffered_ = (value != 0);
                else if (key == "explained_shown") explainedShown_ = (value != 0);
                else if (key == "datarunnerintro") datarunnerIntroOff_ = (value == 0);
                // gametexts=1: the box in the Blueprints window - see GameTexts
                else if (key == "gametexts") gameTextsWanted_ = (value != 0);
                // gamenames=1: the box beside it, for the components' names
                else if (key == "gamenames") gameNamesWanted_ = (value != 0);
                else if (key == "sharerefinery") refineryShare_ = (value != 0);
                else if (key == "sharerocks") rockShare_ = (value != 0);
                else if (key == "hudscale") hudScalePercent_ = std::clamp(value, 0, 500);
                else if (key == "uiscale") uiScalePercent_ = std::clamp(value, 0, 250);
                else if (key == "viewx") storedViewport.x = value;
                else if (key == "viewy") storedViewport.y = value;
                else if (key == "vieww") storedViewport.width = value;
                else if (key == "viewh") storedViewport.height = value;
            }
        }
        // Carry the aim point into the viewport the game is drawing right now.
        // Absolute desktop coordinates picked in a 5120x1440 session mean
        // nothing in a 2560x1440 one, or after the game moved to another
        // monitor; the same fraction of the viewport still points at the same
        // spot on the HUD.
        // A typed box is carried over to a viewport of another size; an
        // automatic one is simply made again for it
        if (!aimAuto_ && storedViewport.width > 0 && storedViewport.height > 0) {
            if (auto viewport = ScreenCapture::gameViewport()) {
                if (*viewport != storedViewport) {
                    const double sx = static_cast<double>(viewport->width) / storedViewport.width;
                    const double sy = static_cast<double>(viewport->height) / storedViewport.height;
                    signatureRegion_.x = viewport->x + static_cast<int>(std::lround(
                        (signatureRegion_.x - storedViewport.x) * sx));
                    signatureRegion_.y = viewport->y + static_cast<int>(std::lround(
                        (signatureRegion_.y - storedViewport.y) * sy));
                    signatureRegion_.width = (std::max)(20, static_cast<int>(std::lround(
                        signatureRegion_.width * sx)));
                    signatureRegion_.height = (std::max)(10, static_cast<int>(std::lround(
                        signatureRegion_.height * sy)));
                    std::cout << "Viewport changed (" << storedViewport.width << "x"
                              << storedViewport.height << " -> " << viewport->width << "x"
                              << viewport->height << ") - aim point carried over" << std::endl;
                }
            }
        }

        std::cout << "Region loaded: " << signatureRegion_.x << "," << signatureRegion_.y
                  << " (" << signatureRegion_.width << "x" << signatureRegion_.height << ")" << std::endl;
    } else {
        // Defaults when no config exists yet
        signatureRegion_.x = 100;
        signatureRegion_.y = 100;
        signatureRegion_.width = 200;
        signatureRegion_.height = 50;
    }
}

}  // namespace SCMiner
