// The 4.10 panel found by its rules: the long horizontal lines, the boxes
// between pairs of them (scanPanelCandidates, findScanPanel), the regions the
// figures are looked for around (figureRegions) and the search drawn for the
// tools. Reading what is in a box is in the reader files beside it.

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

namespace {

// The reference the panel's pixel measurements were taken at. The game
// scales its HUD with the height of the picture, so every search runs on a
// copy resized to this height and the answer is scaled back.
constexpr int REFERENCE_HEIGHT = 1080;

// Measured off tests/scanpanel at 1080p: the panel is 218 wide, and the rule
// under the heading spans nearly all of it.
constexpr int RULE_MIN_W = 120;
constexpr int RULE_MAX_W = 420;

// How many rows of text sit between two rules, inside their own width.
//
// This is what tells the panel from a coincidence. On an ultrawide screen
// the POWER MANAGEMENT bar and the line under RESULTS can pass as top and
// bottom rule: both are long, both start at the same column, and the gap
// between them fits. A panel has its figures between its rules - MASS,
// RES, INST, the ore's name - and that empty stretch of cockpit has none.
int textRowsBetween(const cv::Mat& cut, const PanelRule& a, const PanelRule& b) {
    const int x0 = (std::max)(0, (std::min)(a.x0, b.x0));
    const int x1 = (std::min)(cut.cols, (std::max)(a.x1, b.x1));
    if (x1 - x0 < 20 || b.y - a.y < 12) return 0;
    const int need = (std::max)(3, (x1 - x0) / 20);   // a few glyphs' worth
    // Bands closer together than this are one line of text: a capital and
    // the x-height below it break the run, and counting those separately
    // turned five lines into eight.
    const int JOIN = 5;
    int rows = 0;
    int dark = JOIN + 1;
    for (int y = a.y + 4; y < b.y - 4 && y < cut.rows; y++) {
        if (cv::countNonZero(cut.row(y).colRange(x0, x1)) >= need) {
            if (dark > JOIN) rows++;
            dark = 0;
        } else {
            dark++;
        }
    }
    return rows;
}

}  // namespace

std::vector<PanelRule> findHorizontalRules(const cv::Mat& frame, int minWidth, int maxWidth) {
    const cv::Mat bgr = asBgr(frame);
    const cv::Mat cut = brightStructure(bgr);

    // A run of lit pixels one row tall and at least minWidth long. Opening
    // with a long flat kernel leaves exactly that and erases text, which is
    // the point: every glyph in the panel is narrower than the kernel.
    const cv::Mat flat = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(minWidth, 1));
    cv::Mat rules;
    cv::morphologyEx(cut, rules, cv::MORPH_OPEN, flat);

    std::vector<std::vector<cv::Point>> blobs;
    cv::findContours(rules, blobs, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    std::vector<PanelRule> out;
    for (const auto& blob : blobs) {
        const cv::Rect r = cv::boundingRect(blob);
        if (r.height > 6) continue;                 // a block, not a rule
        if (r.width < minWidth || r.width > maxWidth) continue;
        out.push_back({r.y + r.height / 2, r.x, r.x + r.width});
    }
    std::sort(out.begin(), out.end(), [](const PanelRule& a, const PanelRule& b) {
        return a.y < b.y;
    });
    return out;
}

std::vector<ScanPanel> scanPanelCandidates(const cv::Mat& frame, int most) {
    std::vector<ScanPanel> out;
    if (frame.empty()) return out;

    const double scale = (double)REFERENCE_HEIGHT / (double)frame.rows;
    cv::Mat work;
    if (std::abs(scale - 1.0) < 0.02) {
        work = frame;
    } else {
        cv::resize(frame, work, cv::Size(), scale, scale,
                   scale < 1 ? cv::INTER_AREA : cv::INTER_LINEAR);
    }

    const std::vector<PanelRule> rules = findHorizontalRules(work, RULE_MIN_W, RULE_MAX_W);
    if (rules.size() < 2) {
        ScanPanel none;
        none.note = "rules seen: " + std::to_string(rules.size());
        out.push_back(none);
        return out;
    }
    const cv::Mat cut = brightStructure(asBgr(work));

    for (size_t i = 0; i < rules.size(); i++) {
        for (size_t j = i + 1; j < rules.size(); j++) {
            const PanelRule& a = rules[i];
            const PanelRule& b = rules[j];
            const int gap = b.y - a.y;
            if (gap < 60 || gap > 230) continue;
            const double widthAgreement =
                1.0 - std::abs(a.width() - b.width()) / (double)(std::max)(a.width(), b.width());
            const double edgeAgreement =
                1.0 - std::abs(a.x0 - b.x0) / (double)(std::max)(a.width(), b.width());
            if (widthAgreement < 0.85 || edgeAgreement < 0.90) continue;
            // A panel carries its figures between its rules: the ore, the
            // mass, the resistance, the instability. Three is the floor, and
            // the ceiling keeps out the composition list below, which has
            // more lines than the figures do.
            const int rows = textRowsBetween(cut, a, b);
            if (rows < 3 || rows > 8) continue;

            ScanPanel one;
            const int ruleW = (std::max)(a.width(), b.width());
            const int x0 = (std::max)(0, (std::min)(a.x0, b.x0) - (int)std::lround(ruleW * 0.18));
            const int x1 = (std::min)(work.cols,
                                      (std::max)(a.x1, b.x1) + (int)std::lround(ruleW * 0.22));
            const int top = (std::max)(0, a.y - 26);
            const int bottom = (std::min)(work.rows, b.y + 110);
            one.box = cv::Rect(x0, top, x1 - x0, bottom - top);
            one.headRule = a.y;
            one.bodyRule = b.y;
            one.found = true;
            one.confidence = (widthAgreement + edgeAgreement) / 2;
            one.note = "rules seen: " + std::to_string(rules.size()) + ", pair at " +
                       std::to_string((int)(one.confidence * 100)) + "% over " +
                       std::to_string(rows) + " rows of text";
            if (work.size() != frame.size()) {
                const double back = 1.0 / scale;
                one.box = cv::Rect((int)std::lround(one.box.x * back),
                                   (int)std::lround(one.box.y * back),
                                   (int)std::lround(one.box.width * back),
                                   (int)std::lround(one.box.height * back));
                one.headRule = (int)std::lround(one.headRule * back);
                one.bodyRule = (int)std::lround(one.bodyRule * back);
            }
            out.push_back(one);
        }
    }

    std::sort(out.begin(), out.end(), [](const ScanPanel& x, const ScanPanel& y) {
        return x.confidence > y.confidence;
    });
    if ((int)out.size() > most) out.resize(most);
    if (out.empty()) {
        ScanPanel none;
        none.note = "rules seen: " + std::to_string(rules.size()) + ", no pair held text";
        out.push_back(none);
    }
    return out;
}

ScanPanel findScanPanel(const cv::Mat& frame) {
    return scanPanelCandidates(frame, 1).front();
}

namespace {

// Long rules found without one level for the whole picture. The brightness
// structure the search uses is cut at a level Otsu picks over everything on
// screen, and in front of a bright nebula that level climbs past the panel's
// own hairlines. A vertical top-hat takes the ground away whatever its
// brightness, and a hairline is left standing at the same height over a dark
// sky or a bright one - so a fixed level holds, and the long horizontal
// opening keeps only what is long.
std::vector<PanelRule> steadyRules(const cv::Mat& work) {
    const cv::Mat tophat = channelStructure(asBgr(work), 15);
    cv::Mat cut = tophat > 28;
    cv::Mat rules;
    cv::morphologyEx(cut, rules, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(RULE_MIN_W, 1)));
    std::vector<std::vector<cv::Point>> blobs;
    cv::findContours(rules, blobs, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    std::vector<PanelRule> out;
    for (const auto& blob : blobs) {
        const cv::Rect r = cv::boundingRect(blob);
        if (r.height > 6 || r.width < RULE_MIN_W || r.width > RULE_MAX_W) continue;
        out.push_back({r.y + r.height / 2, r.x, r.x + r.width});
    }
    return out;
}

}  // namespace

// Where to look: around every pair of rules, and around every long rule on
// its own. The figures do not have to sit between the right pair - they only
// have to be near a rule of the panel's own width, and the format finds them.
std::vector<cv::Rect> figureRegions(const cv::Mat& frame) {
    StageClock clock("  figureRegions");
    std::vector<cv::Rect> out;
    const cv::Rect whole(0, 0, frame.cols, frame.rows);
    auto add = [&](const cv::Rect& r) {
        const cv::Rect clipped = r & whole;
        if (clipped.width < 40 || clipped.height < 40) return;
        for (const cv::Rect& had : out) {
            const double shared = (double)(had & clipped).area();
            if (shared > 0.7 * (std::min)(had.area(), clipped.area())) return;
        }
        out.push_back(clipped);
    };
    for (const ScanPanel& c : scanPanelCandidates(frame, 8)) {
        if (!c.found) continue;
        const int w = c.box.width;
        add(cv::Rect(c.box.x - w / 10, c.box.y - c.box.height, w + w / 5, c.box.height * 2));
    }
    const double scale = (double)REFERENCE_HEIGHT / (double)frame.rows;
    cv::Mat work;
    if (std::abs(scale - 1.0) < 0.02) {
        work = frame;
    } else {
        cv::resize(frame, work, cv::Size(), scale, scale, scale < 1 ? cv::INTER_AREA : cv::INTER_LINEAR);
    }
    const double back = 1.0 / scale;
    std::vector<PanelRule> rules = findHorizontalRules(work, RULE_MIN_W, RULE_MAX_W);
    for (const PanelRule& r : steadyRules(work)) rules.push_back(r);
    for (const PanelRule& r : rules) {
        const int w = (int)std::lround(r.width() * back);
        const int x0 = (int)std::lround(r.x0 * back);
        const int y = (int)std::lround(r.y * back);
        add(cv::Rect(x0 - w * 3 / 10, y - w * 7 / 5, w * 8 / 5, w * 11 / 5));
        if (out.size() >= 24) break;
    }
    return out;
}

cv::Mat drawScanPanelSearch(const cv::Mat& frame, const ScanPanel& panel) {
    cv::Mat shown = asBgr(frame).clone();
    const double scale = (double)REFERENCE_HEIGHT / (double)frame.rows;
    cv::Mat work;
    if (std::abs(scale - 1.0) < 0.02) {
        work = asBgr(frame);
    } else {
        cv::resize(asBgr(frame), work, cv::Size(), scale, scale,
                   scale < 1 ? cv::INTER_AREA : cv::INTER_LINEAR);
    }
    for (const PanelRule& r : findHorizontalRules(work, RULE_MIN_W, RULE_MAX_W)) {
        const double back = 1.0 / scale;
        cv::line(shown, cv::Point((int)(r.x0 * back), (int)(r.y * back)),
                 cv::Point((int)(r.x1 * back), (int)(r.y * back)), cv::Scalar(0, 255, 255), 2);
    }
    if (panel.found) cv::rectangle(shown, panel.box, cv::Scalar(0, 0, 255), 3);
    return shown;
}

}  // namespace SCMiner
