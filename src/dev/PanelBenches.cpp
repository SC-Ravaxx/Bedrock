// Benches of the rock panel on saved frames: what a look costs, the panel
// search on single pictures, a label column's shape grown from one cut, and the
// loadout a one-seat ship's mining HUD shows. --panelbench and --gaugebench are
// in DevTools.cpp, --scanpanel on the live screen in main.cpp.

#include <iostream>
#include "CsvText.h"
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
#include "../panel/ScanPanelDetail.h"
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
#include "resource.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "CraftingData.h"
#include "BlueprintLibrary.h"
#include "GameTexts.h"
#include "NoteBook.h"
#include "DataBackup.h"
#include "GameFiles.h"
#include "DevCommands.h"

#ifdef BEDROCK_DEV_TOOLS

// --paneltiming <frame> <times>: how long a look costs, on one frame looked
// at again and again (as the app does)
int runPanelTiming(const std::string& file, int times) {
    const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
    if (frame.empty()) return 1;
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    if (!ocr.initialize(cfg)) return 1;
    auto clock = [](const std::function<void()>& work, int n) {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n; i++) work();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / n;
    };
    // the first look searches every size; the ones after know where to look
    SCMiner::ScanPanel first;
    const double firstMs = clock([&] { first = SCMiner::readScanPanel(frame, ocr, panelLines(), panelLinesFive()); }, 1);
    std::cout << "first look " << firstMs << " ms, found " << first.found << std::endl;
    SCMiner::ScanPanel p;
    std::cout << "whole look " << clock([&] { p = SCMiner::readScanPanel(frame, ocr, panelLines(), panelLinesFive()); }, times) << " ms" << std::endl;
    cv::Mat none = frame.clone();
    none.setTo(cv::Scalar(20, 20, 20));
    std::cout << "no panel on screen " << clock([&] { p = SCMiner::readScanPanel(none, ocr, panelLines(), panelLinesFive()); }, times) << " ms" << std::endl;
    return 0;
}

// What the SCAN RESULTS look makes of a picture.
//
//   Bedrock.exe --scanpanel shot.png [more.png ...]
int runScanPanel(const std::vector<std::string>& files) {
    std::cout << "=== SCAN RESULTS panel ===" << std::endl;
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    const bool ocrReady = ocr.initialize(cfg);
    if (!ocrReady) std::cout << "(no tessdata, as on a fresh install)" << std::endl;
    int found = 0;
    for (const std::string& file : files) {
        cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) {
            std::cout << file << ": cannot read" << std::endl;
            continue;
        }
        // read either way: an engine that did not start answers with nothing
        const SCMiner::ScanPanel panel = SCMiner::readScanPanel(frame, ocr, panelLines(), panelLinesFive());
        std::cout << "\n" << file << "  " << frame.cols << "x" << frame.rows << std::endl;
        std::cout << "  " << panel.note << std::endl;
        if (panel.found) {
            found++;
            std::cout << "  box " << panel.box.x << "," << panel.box.y << "  "
                      << panel.box.width << "x" << panel.box.height
                      << "   of the viewport: x " << (double)panel.box.x / frame.cols
                      << "  y " << (double)panel.box.y / frame.rows
                      << "  w " << (double)panel.box.width / frame.cols
                      << "  h " << (double)panel.box.height / frame.rows << std::endl;
            std::cout << "  read: mass " << panel.stats.mass << "  res " << panel.stats.resistance
                      << (panel.stats.resistanceAdjusted ? " % in colour (the laser is in it)"
                                                         : " % white (the rock's own)")
                      << "  inst " << panel.stats.instability << "  scu " << panel.stats.scu
                      << "  ore " << panel.stats.ore << std::endl;
        }
    }
    std::cout << "\n" << found << " of " << files.size() << " frames had a panel" << std::endl;
    return found == (int)files.size() ? 0 : 1;
}

// --labelboot <seed frame> <x> <y> <scale> <w1> <h1> <ink> <min score> <frames dir> <prefix> <out dir>:
// a label column's shape grown from one cut at (x, y) of a frame
// where the column stands at <scale>, <w1> x <h1> at size 1
// (args: the eleven of the usage line - main.cpp hands it no fewer)
int runLabelBoot(const std::vector<std::string>& args) {
    const std::string seedFile = args[0];
    const double x = std::atof(args[1].c_str()), y = std::atof(args[2].c_str()), scale = std::atof(args[3].c_str());
    const int w1 = std::atoi(args[4].c_str()), h1 = std::atoi(args[5].c_str());
    const int ink = std::atoi(args[6].c_str());
    const double minScore = std::atof(args[7].c_str());
    const std::string dir = args[8], prefix = args[9], outDir = args[10];
    const cv::Mat seedFrame = cv::imread(seedFile, cv::IMREAD_COLOR);
    if (seedFrame.empty()) return 1;
    // the seed: the column cut at its size and brought to size 1, in the
    // ink bootstrapLabelShape looks for it in on the frames
    const cv::Mat grey = SCMiner::panel_detail::channelGrey(seedFrame, ink);
    const cv::Matx23d map(scale, 0, x - 3.0 * scale + 0.5 * scale - 0.5, 0, scale, y - 3.0 * scale + 0.5 * scale - 0.5);
    cv::Mat seed;
    cv::warpAffine(grey, seed, map, cv::Size(w1, h1), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
    {
        double lo, hi;
        cv::minMaxLoc(seed, &lo, &hi);
        seed = (seed - lo) * (230.0 / (std::max)(1e-6, hi - lo)) + 12.0;
    }
    const std::vector<std::string> files = picturesIn(dir, prefix, false, false);
    std::error_code ec;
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

// --loadoutread <pictures...>: the laser and modules a one-seat
// ship's mining HUD shows, as the app would read them
int runLoadoutRead(const std::vector<std::string>& args) {
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    // a folder for its pictures, and a shard and a shard count to
    // split it: --loadoutread <folder> [shard shards]
    std::vector<std::string> files;
    if (std::filesystem::is_directory(args[0])) {
        files = picturesIn(args[0]);
        if (args.size() > 2) {
            const int shard = std::atoi(args[1].c_str()), shards = (std::max)(1, std::atoi(args[2].c_str()));
            std::vector<std::string> mine;
            for (size_t f = 0; f < files.size(); f++) {
                if ((int)(f % (size_t)shards) == shard) mine.push_back(files[f]);
            }
            files = mine;
        }
    } else {
        files = args;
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

#endif  // BEDROCK_DEV_TOOLS
