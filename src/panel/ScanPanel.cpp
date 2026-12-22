// The scan panel's look: readScanPanel hands it to PanelFive and names the
// ore where that look named none; the Hyun and tone-map switches and the
// bench's stage clock.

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

// For the bench: what each stage of a look costs, added up until asked for
// (SCMINER_PANELSTAGES=1)

namespace panel_detail {

std::map<std::string, std::pair<double, int>> g_stages;
const bool g_stagesOn = DEV_ENV("SCMINER_PANELSTAGES") != nullptr;

}  // namespace panel_detail

void reportPanelStages(std::ostream& out, int looks) {
    for (const auto& kv : g_stages) {
        out << "    " << std::left << std::setw(28) << kv.first << std::right << std::fixed << std::setprecision(1)
            << std::setw(8) << kv.second.first / (std::max)(1, looks) << " ms a look  (" << kv.second.second << " calls, "
            << std::setprecision(2) << kv.second.first / (std::max)(1, kv.second.second) << " ms each)" << std::endl;
    }
    g_stages.clear();
}

namespace panel_detail {

cv::Mat asBgr(const cv::Mat& frame) {
    StageClock clock("asBgr");
    if (frame.channels() == 4) {
        cv::Mat bgr;
        cv::cvtColor(frame, bgr, cv::COLOR_BGRA2BGR);
        return bgr;
    }
    return frame;
}

// What the panel is drawn in, whatever colour that is: a thin bright line on a
// darker ground. A top-hat keeps small bright structures and throws away the
// background level, so no absolute brightness is assumed. The signature
// locator works the same way, since colour alone is not reliable in the field.
cv::Mat brightStructure(const cv::Mat& bgr) {
    std::vector<cv::Mat> planes;
    cv::split(bgr, planes);
    const cv::Mat high = cv::max(planes[0], cv::max(planes[1], planes[2]));

    // taller than a rule, shorter than the panel: a rule survives, a lit
    // rock face does not
    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, 15));
    cv::Mat tophat;
    cv::morphologyEx(high, tophat, cv::MORPH_TOPHAT, kernel);

    cv::Mat cut;
    cv::threshold(tophat, cut, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);
    return cut;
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

namespace panel_detail {

bool g_panelToneMapped = [] {
    const char* set = DEV_ENV("BEDROCK_PANEL_HDR");
    return set && std::atoi(set) != 0;
}();

}  // namespace panel_detail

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
