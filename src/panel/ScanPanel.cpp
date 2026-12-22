// The scan panel's look: readScanPanel hands it to PanelFive and names the
// ore where that look named none; the Hyun and tone-map switches.

#include "ScanPanel.h"
#include "DevSwitch.h"
#include "PanelFive.h"
#include "MiningData.h"
#include "TextLineReader.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <fstream>
#include <functional>
#include <map>

#include "ScanPanelDetail.h"

namespace SCMiner {

namespace panel_detail {

cv::Mat asBgr(const cv::Mat& frame) {
    if (frame.channels() == 4) {
        cv::Mat bgr;
        cv::cvtColor(frame, bgr, cv::COLOR_BGRA2BGR);
        return bgr;
    }
    return frame;
}

}  // namespace panel_detail

namespace {

bool g_panelHyun = [] {
    const char* set = DEV_ENV("BEDROCK_PANEL_HYUN");
    return set && std::atoi(set) != 0;
}();

}  // namespace

void setPanelHyun(bool hyun) {
    g_panelHyun = hyun;
}

bool panelHyun() {
    return g_panelHyun;
}

namespace {

bool g_panelToneMapped = [] {
    const char* set = DEV_ENV("BEDROCK_PANEL_HDR");
    return set && std::atoi(set) != 0;
}();

}  // namespace

void setPanelToneMapped(bool toneMapped) {
    g_panelToneMapped = toneMapped;
}

bool panelToneMapped() {
    return g_panelToneMapped;
}

ScanPanel readScanPanel(const cv::Mat& frame, OCREngine& ocr, TextLineReader* lines, TextLineReader* fiveLines) {
    // SCMINER_NO_PANELLINES for the bench: the second reader kept off the
    // ore's name
    static const bool noLines = DEV_ENV("SCMINER_NO_PANELLINES") != nullptr;
    // The ore's name for a panel whose look named none: where Tesseract is
    // there it is asked, then the second reader. Without this a panel can
    // lose its ore name.
    auto nameTheOre = [&](ScanPanel& panel, TextLineReader* reader) {
        if (!panel.stats.ore.empty() || panel.oreRow.width <= 0) return;
        std::map<std::string, int> votes;
        for (const cv::Mat& shot : forOcr(asBgr(frame), panel.oreRow)) {
            const std::string ore = snapOreName(ocr.recognizeLine(shot, "ABCDEFGHIJKLMNOPQRSTUVWXYZ() -"));
            if (!ore.empty()) votes[ore]++;
        }
        int most = 0;
        for (const auto& v : votes) {
            if (v.second > most) {
                most = v.second;
                panel.stats.ore = v.first;
            }
        }
        if (panel.stats.ore.empty() && reader && !noLines) panel.stats.ore = oreByLine(frame, panel.oreRow, *reader);
        panel.figuresRead = 3 + (panel.stats.ore.empty() ? 0 : 1);
    };
    // The 5.0 panel has a reader of its own, PanelFive. Its lines are read
    // with the 5.0 model where the caller has it.
    TextLineReader* const fiveReader = fiveLines ? fiveLines : lines;
    ScanPanel five;
    if (readPanelFive(frame, five, fiveReader)) {
        const int figures = five.figuresRead;
        if (five.found) nameTheOre(five, fiveReader);
        five.figuresRead = figures + (five.stats.ore.empty() ? 0 : 1);
    }
    return five;
}

}  // namespace SCMiner
