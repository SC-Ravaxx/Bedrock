// Benches of the rock panel on saved frames: a recording looked at in order as
// the app looks, the composition list, what a look costs, the laser's firing
// off a recording and the panel search on single pictures. --panelbench and
// --gaugebench are in DevTools.cpp, --scanpanel on the live screen in main.cpp.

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

// --contents <pictures, or a folder [shard shards]>: the rock's composition
// list as the app would read it - the panel found, then every line's share
// and quality, the names by the rock's kind or read, and whether it holds
int runContents(const std::vector<std::string>& files) {
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    if (!ocr.initialize(cfg)) std::cout << "no tessdata, as on a fresh install" << std::endl;
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    int panels = 0, whole = 0;
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        const SCMiner::ScanPanel panel = SCMiner::readScanPanel(frame, ocr, lines, panelLinesFive());
        std::cout << std::filesystem::path(file).filename().string() << ": ";
        if (!panel.found || panel.labels.x < 0) {
            std::cout << "no panel" << std::endl;
            continue;
        }
        panels++;
        SCMiner::RockContents contents;
        SCMiner::readRockContents(frame, panel, panel.stats.ore, *lines, contents);
        if (contents.whole) whole++;
        std::cout << "'" << panel.stats.ore << "' " << panel.stats.mass << " kg, labels " << panel.labelGlyph << " at "
                  << panel.labels.x << "," << panel.labels.y << " x" << panel.labelScale << " |";
        for (const SCMiner::RockPartRead& part : contents.parts) {
            std::cout << " [" << part.shareText << " -> " << part.percent << " % | "
                      << (part.inert ? std::string("inert") : part.ore.empty() ? "?" + part.nameText : part.ore) << " | "
                      << part.qualityText << " -> " << part.quality << "]";
        }
        std::cout << " | " << (contents.whole ? "WHOLE" : "not whole") << " sum " << contents.sum << "; " << contents.note
                  << "; " << (int)contents.ms << " ms | scu " << panel.stats.scu << std::endl;
    }
    std::cout << files.size() << " pictures, " << panels << " with a panel, " << whole << " lists whole" << std::endl;
    return 0;
}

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

#endif  // BEDROCK_DEV_TOOLS
