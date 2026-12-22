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
#include "GameState.h"
#include "GamePlaces.h"
#include "ScanPanel.h"
#include "PanelShapes.h"
#include "TextLineReader.h"
#include "LoadoutReader.h"
#include "RockContents.h"
#include "MiningHardware.h"
#include "DevTools.h"
#include "DevShots.h"
#include "SelfTest.h"
#include "OCREngine.h"
#include "MiningLocations.h"
#include "AppPaths.h"
#include "Updater.h"
#include "LauncherStart.h"
#include "resource.h"
#include "MiningLocations.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "CraftingData.h"
#include "BlueprintLibrary.h"
#include "GameTexts.h"
#include "NoteBook.h"
#include "DataBackup.h"
#include "GameFiles.h"
#include "dev/DevCommands.h"
#include "dev/NetAgainstDnn.h"

namespace {

// The second reader, for the tools that read a rock panel: the same
// reader the app gives readScanPanel, loaded once and only when a tool
// actually asks for it. nullptr when the exe carries no model.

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
// Grabs the game's own viewport and looks for the panel in it, so the search
// can be measured against the HUD the player is actually looking at rather
// than against a test frame from another version with another colour. Writes
// the capture and what the search made of it beside the exe.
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

    SCMiner::GlyphReader glyphs;
    glyphs.loadTemplates("./glyphs");
    glyphs.loadMfdTemplates("./glyphs");
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    const SCMiner::ScanPanel panel = ocr.initialize(cfg)
        ? SCMiner::readScanPanel(frame, ocr, &glyphs, panelLines(), panelLinesFive())
        : SCMiner::findScanPanel(frame);
    std::cout << "Glyph fonts   : " << glyphs.templateCount() << " canopy, "
              << glyphs.templateCount(true) << " panel" << std::endl;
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
    const std::string shown = outDir + "/scanpanel_live_search.png";
    cv::imwrite(raw, frame);
    cv::imwrite(shown, SCMiner::drawScanPanelSearch(frame, panel));
    std::cout << "Written       : " << raw << std::endl;
    std::cout << "                " << shown << std::endl;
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
    std::string netCompareFrom;   // --netcompare; leaves together with dnn
    int netCompareShard = 0, netCompareShards = 1;
    std::string gaugeBenchDir, gaugeBenchPrefix, gaugeBenchOut;
    std::vector<std::string> panelGlyphArgs;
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
        else if (arg == "--panelglyphs") {
            for (int j = i + 1; j < __argc; j++) {
                panelGlyphArgs.push_back(__argv[j]);
            }
            break;
        }
        else if (arg == "--firing" && i + 4 < __argc) {
            setupConsole(true);
            const std::string dump = i + 5 < __argc ? __argv[i + 5] : "";
            const double angle = i + 6 < __argc ? std::atof(__argv[i + 6]) : 27.0;
            return runFiring(__argv[i + 1], __argv[i + 2], __argv[i + 3], __argv[i + 4], dump, angle);
        }
        else if (arg == "--cutlong" && i + 5 < __argc) {
            setupConsole(true);
            return runCutLong(__argv[i + 1], std::atof(__argv[i + 2]), std::atof(__argv[i + 3]),
                              std::atof(__argv[i + 4]), __argv[i + 5]);
        }
        else if (arg == "--shapeprobe" && i + 1 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 1; k < __argc; k++) files.push_back(__argv[k]);
            return runShapeProbe(files);
        }
        else if (arg == "--labelboot" && i + 11 < __argc) {
            // --labelboot <seed frame> <x> <y> <scale> <w1> <h1> <ink> <min score> <frames dir> <prefix> <out dir>:
            // a label column's shape grown from one cut at (x, y) of a frame
            // where the column stands at <scale>, <w1> x <h1> at size 1
            setupConsole(true);
            const std::string seedFile = __argv[i + 1];
            const double x = std::atof(__argv[i + 2]), y = std::atof(__argv[i + 3]), scale = std::atof(__argv[i + 4]);
            const int w1 = std::atoi(__argv[i + 5]), h1 = std::atoi(__argv[i + 6]);
            const int ink = std::atoi(__argv[i + 7]);
            const double minScore = std::atof(__argv[i + 8]);
            const std::string dir = __argv[i + 9], prefix = __argv[i + 10], outDir = __argv[i + 11];
            const cv::Mat seedFrame = cv::imread(seedFile, cv::IMREAD_COLOR);
            if (seedFrame.empty()) return 1;
            // the seed: the column cut at its size and brought to size 1, in the ink
            std::vector<cv::Mat> planes;
            const cv::Mat grey = [&] {
                cv::Mat g;
                // channelGrey is internal to src/panel/; the probe's inks match it
                std::vector<cv::Mat> pl;
                cv::split(seedFrame, pl);
                cv::Mat r, gg, b;
                pl[2].convertTo(r, CV_32F);
                pl[1].convertTo(gg, CV_32F);
                pl[0].convertTo(b, CV_32F);
                if (ink == 6) g = cv::max(2.0 * gg - r - b, 0.0);
                else if (ink == 4) g = cv::max(r - b, 0.0);
                else g = cv::min(cv::min(r, gg), b);
                return g;
            }();
            const cv::Matx23d map(scale, 0, x - 3.0 * scale + 0.5 * scale - 0.5, 0, scale, y - 3.0 * scale + 0.5 * scale - 0.5);
            cv::Mat seed;
            cv::warpAffine(grey, seed, map, cv::Size(w1, h1), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
            {
                double lo, hi;
                cv::minMaxLoc(seed, &lo, &hi);
                seed = (seed - lo) * (230.0 / (std::max)(1e-6, hi - lo)) + 12.0;
            }
            std::vector<std::string> files;
            std::error_code ec;
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                const std::string name = entry.path().filename().string();
                if (name.rfind(prefix, 0) == 0 && entry.path().extension() == ".jpg") files.push_back(entry.path().string());
            }
            std::sort(files.begin(), files.end());
            std::filesystem::create_directories(outDir, ec);
            std::vector<std::tuple<std::string, double, double, int, int>> found;
            const cv::Mat avg = SCMiner::bootstrapLabelShape(seed, files, ink, minScore, found, 2);
            if (avg.empty()) {
                std::cout << "nothing matched the seed" << std::endl;
                return 1;
            }
            std::ofstream list(outDir + "/found.csv", std::ios::trunc);
            list << "file,score,scale,x,y" << std::endl;
            for (const auto& f : found) {
                list << std::filesystem::path(std::get<0>(f)).filename().string() << "," << std::get<1>(f) << ","
                     << std::get<2>(f) << "," << std::get<3>(f) << "," << std::get<4>(f) << std::endl;
            }
            std::ofstream inc(outDir + "/labels.inc", std::ios::trunc);
            inc << "inline const float SHAPE_BOOT_LABELS[] = {";
            for (int k = 0; k < avg.rows * avg.cols; k++) {
                char num[16];
                std::snprintf(num, sizeof(num), "%.1ff", avg.at<float>(k / avg.cols, k % avg.cols));
                inc << (k ? "," : "") << num;
            }
            inc << "};  // " << avg.cols << " x " << avg.rows << ", " << found.size() << " frames" << std::endl;
            cv::Mat view, seedView;
            avg.convertTo(view, CV_8U);
            seed.convertTo(seedView, CV_8U);
            cv::resize(view, view, cv::Size(), 6, 6, cv::INTER_NEAREST);
            cv::resize(seedView, seedView, cv::Size(), 6, 6, cv::INTER_NEAREST);
            cv::imwrite(outDir + "/labels_avg.png", view);
            cv::imwrite(outDir + "/labels_seed.png", seedView);
            std::cout << found.size() << " of " << files.size() << " frames taken in" << std::endl;
            return 0;
        }
        else if (arg == "--turretharvest" && i + 2 < __argc) {
            // --turretharvest <truth.csv> <out dir> [glyph] [ink]
            setupConsole(true);
            const char glyph = i + 3 < __argc ? __argv[i + 3][0] : 'T';
            const int ink = i + 4 < __argc ? std::atoi(__argv[i + 4]) : 4;
            return runTurretHarvest(__argv[i + 1], __argv[i + 2], glyph, ink);
        }
        else if (arg == "--refineryreplay" && i + 4 < __argc) {
            setupConsole(true);
            return runRefineryReplay(__argv[i + 1], __argv[i + 2], std::atoll(__argv[i + 3]), std::atof(__argv[i + 4]),
                                     i + 5 < __argc ? std::atoi(__argv[i + 5]) : 4);
        }
        else if (arg == "--refineryshare" && i + 2 < __argc) {
            setupConsole(true);
            return runRefineryShare(__argv[i + 1], __argv[i + 2]);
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
                    std::vector<std::string> found;
                    for (const auto& entry : std::filesystem::directory_iterator(a)) {
                        const std::string ext = entry.path().extension().string();
                        if (ext == ".jpg" || ext == ".png") found.push_back(entry.path().string());
                    }
                    std::sort(found.begin(), found.end());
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
                    for (const auto& entry : std::filesystem::directory_iterator(a)) {
                        const std::string ext = entry.path().extension().string();
                        if (ext == ".jpg" || ext == ".png") files.push_back(entry.path().string());
                    }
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
        else if (arg == "--contents" && i + 1 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            if (std::filesystem::is_directory(__argv[i + 1])) {
                for (const auto& entry : std::filesystem::directory_iterator(__argv[i + 1])) {
                    const std::string ext = entry.path().extension().string();
                    if (ext == ".jpg" || ext == ".png") files.push_back(entry.path().string());
                }
                std::sort(files.begin(), files.end());
                if (i + 3 < __argc) {
                    const int shard = std::atoi(__argv[i + 2]), shards = (std::max)(1, std::atoi(__argv[i + 3]));
                    std::vector<std::string> mine;
                    for (size_t f = 0; f < files.size(); f++) {
                        if ((int)(f % (size_t)shards) == shard) mine.push_back(files[f]);
                    }
                    files = mine;
                }
            } else {
                for (int k = i + 1; k < __argc; k++) files.push_back(__argv[k]);
            }
            return runContents(files);
        }
#ifdef _WIN32
        else if (arg == "--hidecheck") {
            setupConsole(true);
            return runHideCheck();
        }
#endif
        else if (arg == "--loadoutread" && i + 1 < __argc) {
            // --loadoutread <pictures...>: the laser and modules a one-seat
            // ship's mining HUD shows, as the app would read them
            setupConsole(true);
            SCMiner::TextLineReader* lines = panelLines();
            if (!lines) return 1;
            // a folder for its pictures, and a shard and a shard count to
            // split it: --loadoutread <folder> [shard shards]
            std::vector<std::string> files;
            if (std::filesystem::is_directory(__argv[i + 1])) {
                for (const auto& entry : std::filesystem::directory_iterator(__argv[i + 1])) {
                    const std::string ext = entry.path().extension().string();
                    if (ext == ".jpg" || ext == ".png") files.push_back(entry.path().string());
                }
                std::sort(files.begin(), files.end());
                if (i + 3 < __argc) {
                    const int shard = std::atoi(__argv[i + 2]), shards = (std::max)(1, std::atoi(__argv[i + 3]));
                    std::vector<std::string> mine;
                    for (size_t f = 0; f < files.size(); f++) {
                        if ((int)(f % (size_t)shards) == shard) mine.push_back(files[f]);
                    }
                    files = mine;
                }
            } else {
                for (int k = i + 1; k < __argc; k++) files.push_back(__argv[k]);
            }
            for (const std::string& file : files) {
                const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
                if (frame.empty()) continue;
                const auto started = std::chrono::steady_clock::now();
                SCMiner::SeenLoadout seen;
                SCMiner::readSeenLoadout(frame, *lines, seen);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
                std::cout << std::filesystem::path(file).filename().string() << ": table "
                          << (seen.tableFound ? "" : "not ") << "found " << seen.score << " at " << seen.table.x << ","
                          << seen.table.y << " x" << seen.scale << "; laser '" << seen.laserText << "' -> "
                          << (seen.laser ? seen.laser->name : "-") << "; modules" << (seen.modulesRead ? "" : " (unsure)") << ":";
                for (size_t m = 0; m < seen.moduleTexts.size(); m++) {
                    std::cout << " '" << seen.moduleTexts[m] << "'";
                }
                std::cout << " ->";
                for (const SCMiner::MiningModule* mod : seen.modules) std::cout << " " << mod->name;
                std::cout << "; columns " << seen.moduleColumns << (seen.iconPastList ? " past" : "") << "; head";
                for (int r = 0; r < 6; r++) std::cout << (r ? "/" : " ") << seen.head[r];
                std::cout << (seen.headAgrees ? " agrees" : " differs") << "; " << (int)ms << " ms" << std::endl;
                // ...and a MOLE turret's laser, where no one-seat ship's laser
                // was named (a turret's table is one, its laser is not)
                if (!seen.laser) {
                    std::string line;
                    const auto turretStarted = std::chrono::steady_clock::now();
                    const SCMiner::MiningLaser* turret = SCMiner::readTurretLaser(frame, *lines, &line);
                    const double turretMs =
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - turretStarted).count();
                    std::cout << "  turret laser '" << line << "' -> " << (turret ? turret->name : "-") << "; "
                              << (int)turretMs << " ms" << std::endl;
                }
            }
            return 0;
        }
        else if (arg == "--inkprobe" && i + 1 < __argc) {
            // --inkprobe <pictures...>: every label column in every ink
            setupConsole(true);
            for (int k = i + 1; k < __argc; k++) {
                const cv::Mat frame = cv::imread(__argv[k], cv::IMREAD_COLOR);
                if (frame.empty()) continue;
                std::cout << __argv[k] << std::endl;
                SCMiner::probePanelInks(frame, std::cout);
            }
            return 0;
        }
        else if (arg == "--paneltiming" && i + 2 < __argc) {
            setupConsole(true);
            return runPanelTiming(__argv[i + 1], std::atoi(__argv[i + 2]));
        }
        else if (arg == "--grabtiming" && i + 3 < __argc) {
            setupConsole(true);
            return runGrabTiming(std::atoi(__argv[i + 1]), std::atoi(__argv[i + 2]), std::atoi(__argv[i + 3]));
        }
        else if (arg == "--compmean" && i + 3 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 3; k < __argc; k++) files.push_back(__argv[k]);
            return runCompMean(__argv[i + 1], __argv[i + 2], files);
        }
        else if (arg == "--steadybench" && i + 4 < __argc) {
            setupConsole(true);
            return runSteadyBench(__argv[i + 1], __argv[i + 2], std::atoi(__argv[i + 3]), __argv[i + 4]);
        }
        else if (arg == "--digiteval" && i + 1 < __argc) {
            setupConsole(true);
            return runDigitEval(__argv[i + 1], i + 2 < __argc ? __argv[i + 2] : "");
        }
        else if (arg == "--truthcheck" && i + 2 < __argc) {
            setupConsole(true);
            return runTruthCheck(__argv[i + 1], __argv[i + 2]);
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
        else if (arg == "--glyphmean" && i + 6 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 6; k < __argc; k++) files.push_back(__argv[k]);
            return runGlyphMean(__argv[i + 1], __argv[i + 2], std::atoi(__argv[i + 3]), std::atoi(__argv[i + 4]),
                                std::atoi(__argv[i + 5]), files);
        }
        else if (arg == "--glyphcompare" && i + 1 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 1; k < __argc; k++) files.push_back(__argv[k]);
            return runGlyphCompare(files);
        }
        else if (arg == "--glyphpair" && i + 1 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 1; k < __argc; k++) files.push_back(__argv[k]);
            return runGlyphPair(files);
        }
        else if (arg == "--digittrain" && i + 3 < __argc) {
            setupConsole(true);
            return runDigitTrain(__argv[i + 1], __argv[i + 2], __argv[i + 3]);
        }
        else if (arg == "--shapebook" && i + 2 < __argc) {
            setupConsole(true);
            return runShapeBook(__argv[i + 1], __argv[i + 2]);
        }
        else if (arg == "--labelsearch" && i + 2 < __argc) {
            setupConsole(true);
            std::vector<std::string> files;
            for (int k = i + 2; k < __argc; k++) files.push_back(__argv[k]);
            return runLabelSearch(__argv[i + 1], files);
        }
        else if (arg == "--shapeharvest" && i + 3 < __argc) {
            setupConsole(true);
            return runShapeHarvest(__argv[i + 1], __argv[i + 2], __argv[i + 3]);
        }
        else if (arg == "--facewhy" && i + 3 < __argc) {
            setupConsole(true);
            const int shard = (i + 5 < __argc) ? std::atoi(__argv[i + 4]) : 0;
            const int shards = (i + 5 < __argc) ? std::atoi(__argv[i + 5]) : 1;
            return runFaceWhy(__argv[i + 1], __argv[i + 2], __argv[i + 3], shard, shards);
        }
        else if (arg == "--faceharvest" && i + 3 < __argc) {
            setupConsole(true);
            return runFaceHarvest2(__argv[i + 1], __argv[i + 2], __argv[i + 3]);
        }
        else if (arg == "--facedebug" && i + 2 < __argc) {
            setupConsole(true);
            return runFaceDebug(__argv[i + 1], __argv[i + 2]);
        }
        else if (arg == "--panelharvest" && i + 3 < __argc) {
            setupConsole(true);
            return runPanelHarvest(__argv[i + 1], __argv[i + 2], __argv[i + 3]);
        }
        else if (arg == "--textmap" && i + 6 < __argc) {
            setupConsole(true);
            return runTextMap(__argv[i + 1], __argv[i + 2], std::atoi(__argv[i + 3]),
                              std::atoi(__argv[i + 4]), std::atoi(__argv[i + 5]),
                              std::atoi(__argv[i + 6]));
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
        else if (arg == "--netcompare" && i + 1 < __argc) {
            // --netcompare <list file or folder> [shard shards]: dnn against Bedrock's own engine on the
            // rows of saved pictures; leaves together with dnn (dev/NetAgainstDnn.h)
            netCompareFrom = __argv[i + 1];
            i += 1;
            if (i + 2 < __argc && std::isdigit((unsigned char)__argv[i + 1][0]) &&
                std::isdigit((unsigned char)__argv[i + 2][0])) {
                netCompareShard = std::atoi(__argv[i + 1]);
                netCompareShards = (std::max)(1, std::atoi(__argv[i + 2]));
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
            // an empty list must not fall through to starting the app
            if (followFiles.empty()) {
                setupConsole(true);
                std::cout << "--follow <frames...>: the frames to follow the marker over" << std::endl;
                return 2;
            }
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

    // The diagnostics below spread over every core unless told otherwise,
    // while the live scan is capped at a quarter of them (see
    // Application::run). To measure what a scan really costs, the tools
    // have to run under the same cap: SCMINER_CV_THREADS=6.
    if (const char* threadCap = DEV_ENV("SCMINER_CV_THREADS")) {
        const int want = std::atoi(threadCap);
        if (want > 0) cv::setNumThreads(want);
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
    if (!panelGlyphArgs.empty()) {
        setupConsole(true);
        return runPanelGlyphs(panelGlyphArgs);
    }
#endif  // BEDROCK_DEV_TOOLS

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
    if (!netCompareFrom.empty()) {
        setupConsole(true);
        return runNetCompare(netCompareFrom, netCompareShard, netCompareShards);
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
        SCMiner::GlyphReader reader;
        const int loaded = reader.loadTemplates("./glyphs");
        const int removed = reader.pruneTemplates(true);
        std::cout << "Pruned " << removed << " of " << loaded << " templates." << std::endl;
        return 0;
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
        int saved = 0;
        SCMiner::GlyphReader pinReader;   // the value check reads with the sets it has
        pinReader.loadTemplates("./glyphs");
        SCMiner::ScreenCapture pinCapture;
        const std::string pinDir = harvestPinMfd ? "./glyphs_mfd" : "./glyphs";
        for (const auto& file : harvestPinFiles) {
            cv::Mat image = cv::imread(file, cv::IMREAD_COLOR);
            const std::filesystem::path path(file);
            const std::string tag = path.parent_path().filename().string() + "_" + path.stem().string();
            if (image.empty()) {
                std::cout << file << " -> could not load" << std::endl;
                continue;
            }
            bool got = false;
            if (image.cols > 400 && !harvestPinValue.empty()) {
                // A whole search area: every candidate the locator offers,
                // read with its row hint, and the pin cut where the value
                // comes out. A snapshot's own area and aim, as in the
                // digit harvest, when the sidecar has them.
                const cv::Rect whole(0, 0, image.cols, image.rows);
                cv::Rect area = whole;
                cv::Point aim(image.cols / 2, image.rows / 2);
                if (const auto geometry = sidecarGeometry(file)) {
                    const cv::Rect inside = geometry->area & whole;
                    if (inside.width > 10 && inside.height > 6) {
                        area = inside;
                        aim = cv::Point(geometry->aim.x + geometry->aim.width / 2,
                                        geometry->aim.y + geometry->aim.height / 2);
                    }
                }
                const cv::Point aimInArea(aim.x - area.x, aim.y - area.y);
                cv::Mat search = image(area);
                auto labels = pinCapture.locateSignatureLabels(search, 12);
                std::stable_sort(labels.begin(), labels.end(), [&](const cv::Rect& a, const cv::Rect& b) {
                    const cv::Point ca(a.x + a.width / 2, a.y + a.height / 2);
                    const cv::Point cb(b.x + b.width / 2, b.y + b.height / 2);
                    return cv::norm(ca - aimInArea) < cv::norm(cb - aimInArea);
                });
                for (const auto& label : labels) {
                    cv::Rect rowHint;
                    if (auto row = pinCapture.rowOf(label)) {
                        rowHint = cv::Rect(row->x - label.x, row->y - label.y, row->width, row->height);
                    }
                    if (pinReader.harvestPin(search(label), pinDir, tag, harvestPinValue,
                                             rowHint.area() > 0 ? &rowHint : nullptr)) {
                        got = true;
                        break;
                    }
                }
            } else {
                got = pinReader.harvestPin(image, pinDir, tag, harvestPinValue);
            }
            if (got) {
                saved++;
            } else {
                std::cout << file << " -> no row reading " << (harvestPinValue.empty() ? "as a number" : harvestPinValue)
                          << " with a usable pin strip, nothing harvested" << std::endl;
            }
        }
        std::cout << "Harvested " << saved << " pin template(s)." << std::endl;
        return 0;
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
