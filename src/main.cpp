#include <iostream>
#include "DevSwitch.h"
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <thread>
#include <fstream>
#include <string>
#include <vector>
#include <filesystem>
#include <map>
#include <array>
#include <functional>
#include <cstring>
#include <Windows.h>
#include <opencv2/opencv.hpp>
#include "Application.h"
#include "ScanPanel.h"
#include "TextLineReader.h"
#include "DevTools.h"
#include "DevShots.h"
#include "SelfTest.h"
#include "OCREngine.h"
#include "MiningLocations.h"
#include "AppPaths.h"
#include "Updater.h"
#include "LauncherStart.h"
#include "resource.h"
#include "dev/DevCommands.h"

namespace {

// Returns the folder containing the executable
std::string getExecutableDir() {
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string exePath(path);
    size_t lastSlash = exePath.find_last_of("\\/");
    if (lastSlash != std::string::npos) {
        return exePath.substr(0, lastSlash);
    }
    return ".";
}

// Attaches to the parent console (when started from a terminal) or creates
// one (forceAlloc). Does nothing if stdout is already redirected to a file/pipe.
void setupConsole(bool forceAlloc) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != nullptr && out != INVALID_HANDLE_VALUE &&
        GetFileType(out) != FILE_TYPE_UNKNOWN) {
        return;  // stdout is redirected - keep it
    }

    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        if (!forceAlloc || !AllocConsole()) {
            return;
        }
    }

    FILE* fp;
    freopen_s(&fp, "CONOUT$", "w", stdout);
    freopen_s(&fp, "CONOUT$", "w", stderr);
    freopen_s(&fp, "CONIN$", "r", stdin);
    SetConsoleOutputCP(CP_UTF8);
}


#ifdef BEDROCK_DEV_TOOLS
// Grabs the game's own viewport and looks for the panel in it, so the look
// can be measured against the HUD the player is actually looking at rather
// than against a test frame from another version with another colour. Writes
// the capture beside the exe.
int runScanPanelLive(const std::string& outDir) {
    // A countdown, because whoever starts this is looking at a console and
    // the thing to be measured is behind it. Desktop Duplication hands back
    // what is actually on the screen, so the game has to be the thing on it.
    for (int left = 6; left > 0; left--) {
        std::cout << "Switch to Star Citizen - capturing in " << left << " ... " << std::flush;
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    std::cout << "                                          " << std::flush;

    SCMiner::ScreenCapture capture;
    cv::Rect area(GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                  GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));
    if (auto viewport = SCMiner::ScreenCapture::gameViewport()) {
        area = *viewport;
        std::cout << "Game viewport : " << area.width << "x" << area.height
                  << " at " << area.x << "," << area.y << std::endl;
    } else {
        std::cout << "Game viewport : not found - Star Citizen does not seem to be up."
                  << std::endl;
        std::cout << "                Measuring the whole desktop instead." << std::endl;
    }

    SCMiner::CaptureRegion region;
    region.x = area.x;
    region.y = area.y;
    region.width = area.width;
    region.height = area.height;
    cv::Mat frame = capture.captureRegion(region);
    if (frame.empty()) {
        std::cout << "Capture       : FAILED - nothing came back" << std::endl;
        return 1;
    }
    std::cout << "Capture       : " << frame.cols << "x" << frame.rows << std::endl;

    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    ocr.initialize(cfg);   // (an engine that did not start answers with nothing)
    const SCMiner::ScanPanel panel = SCMiner::readScanPanel(frame, ocr, panelLines(), panelLinesFive());
    std::cout << "Search        : " << panel.note << std::endl;
    if (panel.found) {
        std::cout << "Panel         : " << panel.box.x << "," << panel.box.y << "  "
                  << panel.box.width << "x" << panel.box.height
                  << "   of the viewport: x " << (double)panel.box.x / frame.cols
                  << "  y " << (double)panel.box.y / frame.rows
                  << "  w " << (double)panel.box.width / frame.cols
                  << "  h " << (double)panel.box.height / frame.rows << std::endl;
    } else {
        std::cout << "Panel         : NOT FOUND" << std::endl;
    }

    const std::string raw = outDir + "/scanpanel_live.png";
    cv::imwrite(raw, frame);
    std::cout << "Written       : " << raw << std::endl;
    return panel.found ? 0 : 1;
}

#endif  // BEDROCK_DEV_TOOLS

// The tools behind the other options live in src/dev/, a file for each
// kind - see src/dev/DevCommands.h

// The screenshot run lives in src/dev/, so the Linux build can take
// the same pictures - see include/DevShots.h

// The self-test lives in src/selftest/, so the Linux build runs the same
// checks - see include/SelfTest.h


} // namespace

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // Started by Windows at sign-in to wait for the RSI Launcher: nothing of
    // the app is wanted, not even its data moved over (LauncherStart.h)
    for (int i = 1; i < __argc; i++) {
        if (!std::strcmp(__argv[i], SCMiner::LauncherStart::FLAG)) return SCMiner::LauncherStart::wait();
    }

    // First thing of all, before any flag is looked at: bring across
    // whatever an older copy left beside the exe. Copied, never moved -
    // see AppPaths.h. Every path in the app resolves under AppPaths::data()
    // from here on, so this has to happen before anything reads a file.
    SCMiner::AppPaths::migrateFromProgramFolder();

    // Crisp rendering on high-DPI displays (per-monitor aware)
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Set the working directory to the exe folder so that tessdata,
    // region_config.txt and debug output resolve consistently
    SetCurrentDirectoryA(getExecutableDir().c_str());

    // The diagnostics below spread over every core unless told otherwise,
    // while the live scan is capped at a quarter of them (see
    // Application::run). To measure what a scan really costs, the tools
    // have to run under the same cap: SCMINER_CV_THREADS=6. Set before the
    // options are read: most tools run and return while they are.
    if (const char* threadCap = DEV_ENV("SCMINER_CV_THREADS")) {
        const int want = std::atoi(threadCap);
        if (want > 0) cv::setNumThreads(want);
    }

    // Parse the command line
    bool consoleMode = false;
    bool debugConsole = false;
    bool selfTest = false;
    std::vector<std::string> ocrFiles;
    std::vector<std::string> locateFiles;
    std::vector<std::string> analyzeValues;
    std::vector<std::string> glyphFiles;
    std::vector<std::string> pipelineFiles;
    std::vector<std::string> harvestFiles;
    bool harvestMfd = false;
    std::vector<std::string> harvestPinFiles;
    std::string harvestPinValue;
    bool harvestPinMfd = false;
    std::string gameLogFile;   // --gamelog <Game.log>: replay what the app would know
    std::string harvestValue;
    bool glyphPrune = false;
    bool showViewport = false;
    std::string screenshotDir;
    std::vector<std::string> scanPanelFiles;
    bool scanPanelLive = false;
    std::string panelBenchDir, panelBenchOut;
    int panelBenchShard = 0, panelBenchShards = 1;
    std::string gaugeBenchDir, gaugeBenchPrefix, gaugeBenchOut;
    std::string updateCheckUrl;
    bool updateCheckAsked = false;
    bool checkCapture = false;
    bool takeSnapshot = false;
    bool craftTest = false;
    int motionSeconds = 0;
    std::vector<std::string> followFiles;
    for (int i = 1; i < __argc; i++) {
        const std::string arg = __argv[i];
        if (arg == "--console" || arg == "-c") consoleMode = true;
        else if (arg == "--debug") debugConsole = true;
        else if (arg == "--selftest" || arg == "--test") selfTest = true;
#ifdef BEDROCK_DEV_TOOLS
        else if (arg == "--ocr") {
            // every following argument is an image file
            for (int j = i + 1; j < __argc; j++) {
                ocrFiles.push_back(__argv[j]);
            }
            break;
        }
        else if (arg == "--locate") {
            for (int j = i + 1; j < __argc; j++) {
                locateFiles.push_back(__argv[j]);
            }
            break;
        }
        else if (arg == "--analyze") {
            for (int j = i + 1; j < __argc; j++) {
                analyzeValues.push_back(__argv[j]);
            }
            break;
        }
        else if (arg == "--labelboot" && i + 11 < __argc) {
            setupConsole(true);
            std::vector<std::string> args;
            for (int k = i + 1; k < __argc; k++) args.push_back(__argv[k]);
            return runLabelBoot(args);
        }
        else if (arg == "--refineryreplay" && i + 4 < __argc) {
            setupConsole(true);
            return runRefineryReplay(__argv[i + 1], __argv[i + 2], std::atoll(__argv[i + 3]), std::atof(__argv[i + 4]),
                                     i + 5 < __argc ? std::atoi(__argv[i + 5]) : 4);
        }
        else if (arg == "--refineryshare" && i + 2 < __argc) {
            setupConsole(true);
            return runRefineryShare(__argv[i + 1], __argv[i + 2], i + 3 < __argc ? __argv[i + 3] : "");
        }
        else if (arg == "--plugin-check" && i + 2 < __argc) {
            // --plugin-check <plugin folder> <game folder> [state folder]
            setupConsole(true);
            return runPluginCheck(__argv[i + 1], __argv[i + 2], i + 3 < __argc ? __argv[i + 3] : "");
        }
        else if (arg == "--plugin-manifest" && i + 2 < __argc) {
            // --plugin-manifest <plugin folder> <file>
            setupConsole(true);
            return runPluginManifest(__argv[i + 1], __argv[i + 2]);
        }
        else if (arg == "--pack-plugin" && i + 2 < __argc) {
            // --pack-plugin <plugin folder> <package> [signature file]
            setupConsole(true);
            return runPackPlugin(__argv[i + 1], __argv[i + 2], i + 3 < __argc ? __argv[i + 3] : "");
        }
        else if (arg == "--datarunner" && i + 1 < __argc) {
            // --datarunner <pictures, or a folder>
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 1; k < __argc; k++) {
                const std::string a = __argv[k];
                if (std::filesystem::is_directory(a)) {
                    const std::vector<std::string> found = picturesIn(a);
                    files.insert(files.end(), found.begin(), found.end());
                } else {
                    files.push_back(a);
                }
            }
            return runDatarunner(files);
        }
        else if (arg == "--refinery" && i + 1 < __argc) {
            // --refinery <pictures, or a folder> [--draw <dir>]
            setupConsole(true);
            std::vector<std::string> files;
            std::string drawDir;
            for (int k = i + 1; k < __argc; k++) {
                const std::string a = __argv[k];
                if (a == "--draw" && k + 1 < __argc) {
                    drawDir = __argv[++k];
                } else if (std::filesystem::is_directory(a)) {
                    const std::vector<std::string> found = picturesIn(a);
                    files.insert(files.end(), found.begin(), found.end());
                } else {
                    files.push_back(a);
                }
            }
            std::sort(files.begin(), files.end());
            return runRefinery(files, drawDir);
        }
        else if (arg == "--fabricator" && i + 3 < __argc) {
            // --fabricator <picture> <x> <y>: the fabrication kiosk read off a
            // picture with the pointer at x,y
            setupConsole(true);
            return runFabricator(__argv[i + 1], std::atoi(__argv[i + 2]), std::atoi(__argv[i + 3]));
        }
        else if (arg == "--fabricator-margins" && i + 1 < __argc) {
            // --fabricator-margins <list>: the weighing of names a letter apart
            // on pictures whose tooltip is known (src/dev/FabricatorMargins.cpp)
            setupConsole(true);
            return runFabricatorMargins(__argv[i + 1]);
        }
#ifdef _WIN32
        else if (arg == "--hidecheck") {
            setupConsole(true);
            return runHideCheck();
        }
#endif
        else if (arg == "--loadoutread" && i + 1 < __argc) {
            setupConsole(true);
            std::vector<std::string> args;
            for (int k = i + 1; k < __argc; k++) args.push_back(__argv[k]);
            return runLoadoutRead(args);
        }
        else if (arg == "--paneltiming" && i + 2 < __argc) {
            setupConsole(true);
            return runPanelTiming(__argv[i + 1], std::atoi(__argv[i + 2]));
        }
        else if (arg == "--grabtiming" && i + 3 < __argc) {
            setupConsole(true);
            return runGrabTiming(std::atoi(__argv[i + 1]), std::atoi(__argv[i + 2]), std::atoi(__argv[i + 3]));
        }
        else if (arg == "--gametexts" && i + 2 < __argc) {
            setupConsole(true);
            return runGameTexts(__argv[i + 1], __argv[i + 2], i + 3 < __argc ? __argv[i + 3] : "");
        }
        else if (arg == "--gamenames" && i + 2 < __argc) {
            setupConsole(true);
            return runGameNames(__argv[i + 1], __argv[i + 2]);
        }
        else if (arg == "--pingwav") {
            // --pingwav <file.wav>: the bytes of the ping for a target ore
            // written to a file to be measured, never played. With no file
            // named it says so and ends: the app does not start.
            setupConsole(true);
            return runPingWav(i + 1 < __argc ? __argv[i + 1] : "");
        }
        else if (arg == "--payouts" && i + 1 < __argc) {
            setupConsole(true);
            return runPayouts(__argv[i + 1]);
        }
        else if (arg == "--ranks" && i + 1 < __argc) {
            setupConsole(true);
            return runRanks(__argv[i + 1]);
        }
        else if (arg == "--uexprobe" && i + 1 < __argc) {
            setupConsole(true);
            return runUexProbe(__argv[i + 1]);
        }
        else if (arg == "--trades" && i + 1 < __argc) {
            setupConsole(true);
            return runTrades(__argv[i + 1]);
        }
        else if (arg == "--rankcheck" && i + 2 < __argc) {
            setupConsole(true);
            return runRankCheck(__argv[i + 1], __argv[i + 2]);
        }
        else if (arg == "--backupcheck" && i + 2 < __argc) {
            setupConsole(true);
            return runBackupCheck(__argv[i + 1], __argv[i + 2]);
        }
        else if (arg == "--locatecrop" && i + 5 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 5; k < __argc; k++) files.push_back(__argv[k]);
            return runLocateCrop(cv::Rect(std::atoi(__argv[i + 1]), std::atoi(__argv[i + 2]), std::atoi(__argv[i + 3]),
                                          std::atoi(__argv[i + 4])),
                                 files);
        }
        else if (arg == "--panelbench" && i + 2 < __argc) {
            // --panelbench <folder> <out.csv> [shard shards]
            panelBenchDir = __argv[i + 1];
            panelBenchOut = __argv[i + 2];
            i += 2;
            if (i + 2 < __argc && std::isdigit((unsigned char)__argv[i + 1][0]) &&
                std::isdigit((unsigned char)__argv[i + 2][0])) {
                panelBenchShard = std::atoi(__argv[i + 1]);
                panelBenchShards = (std::max)(1, std::atoi(__argv[i + 2]));
                i += 2;
            }
        }
        else if (arg == "--gaugebench" && i + 3 < __argc) {
            // --gaugebench <folder> <prefix> <out.csv>: the LASER RANGE gauge
            // on every frame whose name starts with <prefix>
            gaugeBenchDir = __argv[i + 1];
            gaugeBenchPrefix = __argv[i + 2];
            gaugeBenchOut = __argv[i + 3];
            i += 3;
        }
        else if (arg == "--scanpanel") {
            // With files: those. Without: whatever is on the screen right now,
            // which is the only way to measure the search against the HUD the
            // player has in front of them.
            scanPanelLive = (i + 1 >= __argc);
            for (int j = i + 1; j < __argc; j++) {
                scanPanelFiles.push_back(__argv[j]);
            }
            break;
        }
        else if (arg == "--glyphprune") glyphPrune = true;
#endif  // BEDROCK_DEV_TOOLS
        else if (arg == "--viewport") showViewport = true;
#ifdef BEDROCK_DEV_TOOLS
        else if (arg == "--screenshot" && i + 1 < __argc) { screenshotDir = __argv[i + 1]; i++; }
#endif  // BEDROCK_DEV_TOOLS
        else if (arg == "--capture") checkCapture = true;
        else if (arg == "--snapshot") takeSnapshot = true;
#ifdef BEDROCK_DEV_TOOLS
        else if (arg == "--crafttest") craftTest = true;
#endif  // BEDROCK_DEV_TOOLS
        else if (arg == "--updatecheck") {
            updateCheckUrl = (i + 1 < __argc && __argv[i + 1][0] != '-') ? __argv[++i] : "";
            updateCheckAsked = true;
        }
#ifdef BEDROCK_DEV_TOOLS
        else if (arg == "--scanstages" && i + 1 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 1; k < __argc; k++) files.push_back(__argv[k]);
            return runScanStages(files);
        }
        else if (arg == "--motion") {
            motionSeconds = 10;
            if (i + 1 < __argc) {
                try { motionSeconds = std::stoi(__argv[i + 1]); } catch (...) {}
            }
        }
        else if (arg == "--follow") {
            for (int j = i + 1; j < __argc; j++) followFiles.push_back(__argv[j]);
            break;
        }
#ifdef _WIN32
        else if (arg == "--labelreplay") {
            // (an empty list is refused there, before anything starts)
            setupConsole(true);
            std::vector<std::string> args;
            for (int k = i + 1; k < __argc; k++) args.push_back(__argv[k]);
            return runLabelReplay(args);
        }
#endif
#endif  // BEDROCK_DEV_TOOLS
        else if (arg == "--gamelog" && i + 1 < __argc) {
            gameLogFile = __argv[i + 1];
            i++;
        }
#ifdef BEDROCK_DEV_TOOLS
        else if (arg == "--pipeline") {
            for (int j = i + 1; j < __argc; j++) {
                pipelineFiles.push_back(__argv[j]);
            }
            break;
        }
        else if (arg == "--glyph") {
            for (int j = i + 1; j < __argc; j++) {
                glyphFiles.push_back(__argv[j]);
            }
            break;
        }
        else if (arg == "--harvestpin" || arg == "--harvestpin-mfd") {
            // --harvestpin [value] <files>: with a value, only the pin beside
            // a row that reads as that value is taken. A file wider than a
            // marker crop is searched with the locator first, and the pin is
            // then cut from the candidate that reads as the value, the way
            // the live scan sees it. -mfd files the pins with the panel set.
            harvestPinMfd = (arg == "--harvestpin-mfd");
            for (int j = i + 1; j < __argc; j++) {
                const std::string a = __argv[j];
                if (j == i + 1 && !a.empty() && std::all_of(a.begin(), a.end(), [](unsigned char c) { return std::isdigit(c); })) {
                    harvestPinValue = a;
                    continue;
                }
                harvestPinFiles.push_back(__argv[j]);
            }
            break;
        }
        else if ((arg == "--harvest" || arg == "--harvest-mfd") && i + 1 < __argc) {
            // --harvest-mfd feeds the instrument-panel set (glyphs_mfd),
            // --harvest the canopy set. Two fonts, two folders: mixed into
            // one pool the wide panel zeros stole a canopy 6 and turned a
            // real 60,000 into 80,000.
            harvestMfd = (arg == "--harvest-mfd");
            harvestValue = __argv[i + 1];
            for (int j = i + 2; j < __argc; j++) {
                harvestFiles.push_back(__argv[j]);
            }
            break;
        }
#endif  // BEDROCK_DEV_TOOLS
    }

    if (selfTest) {
        setupConsole(true);
        return runSelfTest();
    }

    if (updateCheckAsked) {
        setupConsole(true);
        SCMiner::Updater updater;
        const std::string url = updateCheckUrl.empty() ? std::string(BEDROCK_UPDATE_URL)
                                                       : updateCheckUrl;
        std::cout << "this build is " << BEDROCK_VERSION << "\n";
        std::cout << "asking " << url << "\n";
        updater.configure(url, true);
        updater.checkInBackground();
        for (int i = 0; i < 400 && (updater.state() == SCMiner::Updater::State::Checking ||
                                    updater.state() == SCMiner::Updater::State::Idle);
             i++) {
            Sleep(100);
        }
        switch (updater.state()) {
            case SCMiner::Updater::State::Available:
                std::cout << "NEWER: " << updater.latest().version << "\n  "
                          << updater.latest().notes << "\n  " << updater.latest().url << "\n";
                break;
            case SCMiner::Updater::State::UpToDate:
                std::cout << "up to date (the file offers " << updater.latest().version << ")\n";
                break;
            case SCMiner::Updater::State::Failed:
                std::cout << "FAILED: " << updater.couldNotSay() << "\n";
                break;
            default:
                std::cout << "no answer in 40 seconds, or checking is switched off\n";
                break;
        }
        return 0;
    }

#ifdef BEDROCK_DEV_TOOLS
    if (scanPanelLive) {
        setupConsole(true);
        // into debug\: pictures beside the player's data go into every backup
        // (two 9 MB pictures turn a half-megabyte backup into 30 MB)
        std::error_code ec;
        std::filesystem::create_directories(SCMiner::AppPaths::data() / "debug", ec);
        return runScanPanelLive((SCMiner::AppPaths::data() / "debug").string());
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!scanPanelFiles.empty()) {
        setupConsole(true);
        return runScanPanel(scanPanelFiles);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!panelBenchDir.empty()) {
        setupConsole(true);
        return runPanelBench(panelBenchDir, panelBenchOut, panelBenchShard, panelBenchShards);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!gaugeBenchDir.empty()) {
        setupConsole(true);
        return runGaugeBench(gaugeBenchDir, gaugeBenchPrefix, gaugeBenchOut);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!screenshotDir.empty()) {
        setupConsole(true);
        return runScreenshots(screenshotDir);
    }
#endif  // BEDROCK_DEV_TOOLS

    if (!gameLogFile.empty()) {
        setupConsole(true);
        return runGameLog(gameLogFile);
    }

#ifdef BEDROCK_DEV_TOOLS
    if (!pipelineFiles.empty()) {
        setupConsole(true);
        return runPipelineOnFiles(pipelineFiles);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!followFiles.empty()) {
        setupConsole(true);
        return runFollowOnFiles(followFiles);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!glyphFiles.empty()) {
        setupConsole(true);
        return runGlyphOnFiles(glyphFiles);
    }
#endif  // BEDROCK_DEV_TOOLS

    // Reports the rectangle the search is pinned to. Worth having on hand:
    // when the scan finds nothing at all, the first question is whether it is
    // even looking at the game.
    if (checkCapture) {
        setupConsole(true);
        return runCaptureCheck();
    }

#ifdef BEDROCK_DEV_TOOLS
    if (craftTest) {
        setupConsole(true);
        return runCraftTest();
    }
#endif  // BEDROCK_DEV_TOOLS

    if (takeSnapshot) {
        setupConsole(true);
        SCMiner::Application app;
        if (!app.initialize()) return 1;
        app.snapshotFromConsole();
        return 0;
    }

#ifdef BEDROCK_DEV_TOOLS
    if (motionSeconds > 0) {
        setupConsole(true);
        return runMotionCheck(motionSeconds);
    }
#endif  // BEDROCK_DEV_TOOLS

    if (showViewport) {
        setupConsole(true);
        if (auto viewport = SCMiner::ScreenCapture::gameViewport()) {
            std::cout << "Game viewport: " << viewport->width << "x" << viewport->height
                      << " at " << viewport->x << "," << viewport->y << std::endl;
            int margin = 0;
            const auto box = SCMiner::Application::defaultAimBox(*viewport, &margin);
            std::cout << "Automatic aim box: " << box.x << "," << box.y << " " << box.width << "x"
                      << box.height << ", search margin " << margin << " px" << std::endl;
            std::cout << "HUD scale: "
                      << static_cast<double>(viewport->height) / SCMiner::GlyphReader::REFERENCE_VIEWPORT_HEIGHT
                      << " (reference " << SCMiner::GlyphReader::REFERENCE_VIEWPORT_HEIGHT << " px tall)" << std::endl;
        } else {
            std::cout << "Game viewport: not found - Star Citizen is not running, "
                         "so the search falls back to the monitor" << std::endl;
        }
        return 0;
    }

#ifdef BEDROCK_DEV_TOOLS
    if (glyphPrune) {
        setupConsole(true);
        return runGlyphPrune();
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!harvestFiles.empty()) {
        setupConsole(true);
        return runHarvest(harvestValue, harvestFiles, harvestMfd ? "./glyphs_mfd" : "./glyphs");
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!harvestPinFiles.empty()) {
        setupConsole(true);
        return runHarvestPin(harvestPinValue, harvestPinFiles, harvestPinMfd);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!ocrFiles.empty()) {
        setupConsole(true);
        return runOcrOnFiles(ocrFiles);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!locateFiles.empty()) {
        setupConsole(true);
        return runLocateOnFiles(locateFiles);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    if (!analyzeValues.empty()) {
        setupConsole(true);
        return runAnalyze(analyzeValues);
    }
#endif  // BEDROCK_DEV_TOOLS

#ifdef BEDROCK_DEV_TOOLS
    // Every tool that got what it needs has run and returned by here: a tool
    // option still on the command line came without its arguments, or with
    // none it could use. Refused - the app would start a second Bedrock on the
    // player's data folder.
    if (const ToolOption* tool = toolOptionIn(__argc, __argv)) {
        setupConsole(true);
        std::cout << "usage: " << tool->option << " " << tool->arguments << std::endl;
        return 2;
    }
#endif  // BEDROCK_DEV_TOOLS

    if (consoleMode || debugConsole) {
        setupConsole(true);
    }

    SCMiner::Application app;

    if (!app.initialize()) {
        if (consoleMode || debugConsole) {
            std::cerr << "\nInitialization failed! Press Enter to exit..." << std::endl;
            std::cin.get();
        }
        return 1;
    }

    if (consoleMode) {
        app.run();
    } else {
        app.runWithGUI(hInstance);
    }

    return 0;
}
