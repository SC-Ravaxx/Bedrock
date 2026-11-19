// Benches of the rock panel on saved frames: a recording looked at in order as
// the app looks, the composition list, what a look costs, the laser's firing
// off a recording and the panel search on single pictures. --panelbench and
// --gaugebench are in DevTools.cpp, --scanpanel on the live screen in main.cpp.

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

// --steadybench <frames> <out.csv> <step> <prefix>: the frames of one
// recording in order, every `step`-th one looked at the way the app looks,
// and for every frame what the app would be showing at that moment - the last
// settled rock, until eight looks in a row found no panel. Written in the
// columns of --panelbench, so the same score reads both.
int runSteadyBench(const std::string& dir, const std::string& outCsv, int step, const std::string& prefix) {
    std::vector<std::string> files;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind(prefix, 0) == 0 && entry.path().extension() == ".jpg") files.push_back(entry.path().string());
    }
    std::sort(files.begin(), files.end());
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    // without tessdata, as every install runs: the shapes and the second
    // reader alone
    if (!ocr.initialize(cfg)) std::cout << "no tessdata - reading by the shapes alone" << std::endl;
    SCMiner::GlyphReader glyphs;
    SCMiner::throttlePanelSearch(true);
    std::ofstream out(outCsv, std::ios::trunc);
    out << "file,found,figures,ore,mass,res,res_printed,inst,scu,box_x,box_y,box_w,box_h,head,body,ms,note" << std::endl;
    auto quoted = [](std::string text) {
        for (char& c : text) {
            if (c == '"') c = '\'';
        }
        return "\"" + text + "\"";
    };
    SCMiner::PanelSteadier steadier;
    SCMiner::RockStats shown;
    bool showing = false;
    int misses = 0;
    std::string lastNote;
    int lastMs = 0;
    for (size_t i = 0; i < files.size(); i++) {
        if (i % (size_t)step == 0) {
            const cv::Mat frame = cv::imread(files[i], cv::IMREAD_COLOR);
            const auto started = std::chrono::steady_clock::now();
            SCMiner::ScanPanel look;
            if (!frame.empty()) look = SCMiner::readScanPanel(frame, ocr, &glyphs, panelLines(), panelLinesFive());
            SCMiner::RockStats rock;
            bool settled = false;
            if (look.found) {
                misses = 0;
                settled = steadier.add(look, rock);
                if (settled) {
                    shown = rock;
                    showing = true;
                }
            } else if (++misses >= 8) {
                steadier.clear();
                showing = false;
            }
            lastMs = (int)std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            lastNote = std::string(look.found ? (settled ? "settled" : "unsettled") : "no panel") + " after " +
                       std::to_string(steadier.looks()) + " looks; " + look.note;
        }
        char figures[160];
        std::snprintf(figures, sizeof(figures), "%.0f,%.0f,%s,%.2f,%.2f", shown.mass, shown.resistance,
                      shown.resistanceAdjusted ? "colour" : "white", shown.instability, shown.scu);
        out << std::filesystem::path(files[i]).filename().string() << "," << (showing ? 1 : 0) << ","
            << (showing ? 4 : 0) << "," << quoted(showing ? shown.ore : "") << "," << figures << ",0,0,0,0,0,0,"
            << lastMs << "," << quoted(lastNote) << std::endl;
    }
    return 0;
}

// --contents <pictures, or a folder [shard shards]>: the rock's composition
// list as the app would read it - the panel found, then every line's share
// and quality, the names by the rock's kind or read, and whether it holds
int runContents(const std::vector<std::string>& files) {
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    if (!ocr.initialize(cfg)) std::cout << "no tessdata - reading by the shapes alone" << std::endl;
    SCMiner::GlyphReader glyphs;
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    int panels = 0, whole = 0;
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        const SCMiner::ScanPanel panel = SCMiner::readScanPanel(frame, ocr, &glyphs, lines, panelLinesFive());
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

// --paneltiming <frame> <times>: how long a look costs, read in full and by
// the shapes alone, on one frame looked at again and again (as the app does)
int runPanelTiming(const std::string& file, int times) {
    const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
    if (frame.empty()) return 1;
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    if (!ocr.initialize(cfg)) return 1;
    SCMiner::GlyphReader glyphs;
    SCMiner::throttlePanelSearch(true);
    auto clock = [](const std::function<void()>& work, int n) {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n; i++) work();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / n;
    };
    // the first look searches every size; the ones after know where to look
    SCMiner::ScanPanel first;
    const double firstMs = clock([&] { first = SCMiner::readScanPanel(frame, ocr, &glyphs, panelLines(), panelLinesFive()); }, 1);
    std::cout << "first look " << firstMs << " ms, found " << first.found << std::endl;
    // the glance, where the first look found the panel
    if (const SCMiner::PanelSpot spot = SCMiner::lastPanelSpot(); spot.known) {
        const cv::Rect window = SCMiner::panelSpotWindow(spot, frame.size());
        double score = 0;
        const double glanceMs = clock([&] { score = SCMiner::glanceAtPanelSpot(spot, frame(window)); }, times);
        std::cout << "glance " << glanceMs << " ms, score " << score << " against " << SCMiner::glanceBar(spot)
                  << ", window " << window.width << "x" << window.height << std::endl;
    }
    SCMiner::ScanPanel p;
    SCMiner::reportPanelStages(std::cout, 1);
    std::cout << "shapes alone " << clock([&] { SCMiner::readPanelByShape(frame, p); }, times) << " ms" << std::endl;
    SCMiner::reportPanelStages(std::cout, times);
    std::cout << "whole look " << clock([&] { p = SCMiner::readScanPanel(frame, ocr, &glyphs, panelLines(), panelLinesFive()); }, times) << " ms" << std::endl;
    SCMiner::reportPanelStages(std::cout, times);
    cv::Mat none = frame.clone();
    none.setTo(cv::Scalar(20, 20, 20));
    std::cout << "no panel on screen " << clock([&] { p = SCMiner::readScanPanel(none, ocr, &glyphs, panelLines(), panelLinesFive()); }, times) << " ms" << std::endl;
    return 0;
}

// --firing <frames dir> <prefix> <out.csv> <max.png> [dump dir] [angle]: for
// measuring what breaks a rock. Every frame of a recording whose name starts
// with <prefix>: the rock off the panel, the throttle off "NN% LASER IN", how
// far the charge bar is filled and how far out the beam reaches, off the LASER
// RANGE gauge left of the crosshair: a white pointer rides its arc with the
// beam's length in whole metres in small figures beside it - green, yellow,
// orange or red with the band the beam is in - and the yellow MAX label
// stands still. The pointer's place against that label is
// the length too, finer than whole metres. The mining HUD is not fixed on the
// screen - it sits nearer or further with the camera - so every cut is placed
// from where the panel's labels were found and how big, against a reference
// frame where the labels stood at 3086,695 at size 1. <max.png> is the MAX
// label cut from that frame; a dump dir gets each frame's levelled figures
// for checking by eye. Where the bar holds still at a throttle, the rock gives
// back what the laser puts in.
namespace {
const cv::Point FIRING_REF_LABELS(3086, 695);

// The cut of a place given at size 1 against the labels, brought to size 1.
cv::Mat firingCut(const cv::Mat& frame, cv::Point labels, double scale, cv::Rect ref) {
    const cv::Rect src(
        (int)std::lround(labels.x + (ref.x - FIRING_REF_LABELS.x) * scale),
        (int)std::lround(labels.y + (ref.y - FIRING_REF_LABELS.y) * scale),
        (int)std::lround(ref.width * scale), (int)std::lround(ref.height * scale));
    if ((src & cv::Rect(0, 0, frame.cols, frame.rows)) != src) return cv::Mat();
    cv::Mat out;
    cv::resize(frame(src), out, ref.size(), 0, 0, scale > 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
    return out;
}

cv::Mat yellowness(const cv::Mat& bgr) {
    cv::Mat out(bgr.size(), CV_8U);
    for (int y = 0; y < bgr.rows; y++) {
        const cv::Vec3b* px = bgr.ptr<cv::Vec3b>(y);
        for (int x = 0; x < bgr.cols; x++) out.at<uchar>(y, x) = (uchar)std::max(0, std::min(px[x][1], px[x][2]) - px[x][0]);
    }
    return out;
}
}  // namespace

int runFiring(const std::string& dir, const std::string& prefix, const std::string& outCsv,
              const std::string& maxPng, const std::string& dump, double angle) {
    std::vector<std::string> files;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind(prefix, 0) == 0 && entry.path().extension() == ".jpg") files.push_back(entry.path().string());
    }
    std::sort(files.begin(), files.end());
    const cv::Mat maxLabel = cv::imread(maxPng, cv::IMREAD_COLOR);
    if (maxLabel.empty()) {
        std::cout << "cannot read " << maxPng << std::endl;
        return 1;
    }
    const cv::Mat maxTemplate = yellowness(maxLabel);
    // Tesseract reads the two figures, the throttle and the beam's whole
    // metres. Without it - a build with BEDROCK_WITH_TESSERACT off, or no
    // tessdata where the tool runs - they stay empty (throttle -1, no
    // digits) and the rest is read by shape all the same.
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    if (!ocr.initialize(cfg)) std::cout << "no OCR - the throttle and range figures stay empty" << std::endl;
    // the whole range of sizes only every fourth frame, as the app looks
    SCMiner::throttlePanelSearch(true);
    if (!dump.empty()) std::filesystem::create_directories(dump, ec);
    std::ofstream out(outCsv, std::ios::trunc);
    out << "file,found,mass,res,res_printed,inst,labels_x,labels_y,scale,anchor_age,throttle,charge_top,charge_deg,"
           "throttle_top,throttle_deg,charge_px,max_score,max_x,max_y,pointer_dx,pointer_dy,pointer_deg,pointer_area,colour_px,digits,others"
        << std::endl;
    // the places at size 1 against the labels, all off the reference frame
    const cv::Rect THROTTLE(2945, 840, 110, 38);
    const cv::Rect CHARGE(2780, 560, 230, 480);
    const cv::Rect GAUGE(2130, 460, 270, 230);
    cv::Point labels(-1, -1);
    double scale = 0;
    int anchorAge = 1000;
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        SCMiner::ScanPanel panel;
        SCMiner::readPanelByShape(frame, panel);
        if (panel.found && panel.labelScale > 0) {
            labels = panel.labels;
            scale = panel.labelScale;
            anchorAge = 0;
        } else {
            anchorAge++;
        }
        const SCMiner::RockStats& r = panel.stats;
        out << std::filesystem::path(file).filename().string() << "," << (panel.found ? 1 : 0) << "," << r.mass
            << "," << r.resistance << "," << (r.resistanceAdjusted ? "colour" : "white") << "," << r.instability
            << "," << labels.x << "," << labels.y << "," << scale << "," << anchorAge;
        if (scale <= 0 || anchorAge > 40) {
            out << ",-1,-1,0,-1,0,0,0,-1,-1,0,0,0,0,0,,0" << std::endl;
            continue;
        }

        // the throttle: white digits, right-aligned against the per cent sign
        int throttle = -1;
        const cv::Mat thr = firingCut(frame, labels, scale, THROTTLE);
        if (!thr.empty()) {
            std::vector<cv::Mat> planes;
            cv::split(thr, planes);
            cv::Mat low = cv::min(cv::min(planes[0], planes[1]), planes[2]), big, bin;
            cv::resize(low, big, cv::Size(), 3, 3, cv::INTER_CUBIC);
            cv::threshold(big, bin, 0, 255, cv::THRESH_BINARY_INV | cv::THRESH_OTSU);
            const std::string text = ocr.recognizeLine(bin, "0123456789%");
            const size_t pct = text.find('%');
            if (pct != std::string::npos && pct > 0) {
                size_t start = pct;
                while (start > 0 && std::isdigit((unsigned char)text[start - 1])) start--;
                if (start < pct) throttle = std::atoi(text.substr(start, pct - start).c_str());
                if (throttle > 100) throttle = -1;
            }
        }

        // The CHARGE LEVEL arc carries two green bars up from its foot, both
        // riding one circle: the throttle bar outside - as long as the
        // throttle is set - and the charge fill some 20 px inside it. Told
        // apart by their radius from the circle's centre, fitted on the
        // throttle bar at full throttle: centre -157.9,197.0 and radius 344.0
        // in this 230 x 480 cut, to a third of a pixel. Each bar's top is the
        // highest row of the run up from the foot, in rows and as the angle
        // round the centre - the foot lies at about 45 degrees below the
        // horizontal, the top of the arc above it.
        const double ARC_CX = -157.9, ARC_CY = 197.0, ARC_R = 344.0;
        int top = -1, throttleTop = -1, pixels = 0;
        double chargeDeg = 0, throttleDeg = 0;
        const cv::Mat arc = firingCut(frame, labels, scale, CHARGE);
        if (!arc.empty()) {
            std::vector<int> inner(arc.rows, 0), outer(arc.rows, 0);
            for (int y = 0; y < arc.rows; y++) {
                const cv::Vec3b* px = arc.ptr<cv::Vec3b>(y);
                for (int x = 0; x < arc.cols; x++) {
                    // Green over bright rock washes out: the thin throttle bar
                    // comes to 190,250,120 there, green only 55 above red, and
                    // its dashed foot to 25 above. Inside the narrow bands of
                    // the two bars nothing else is green at all.
                    const int b = px[x][0], g = px[x][1], r2 = px[x][2];
                    if (!(g >= 120 && g - (std::max)(r2, b) >= 20)) continue;
                    // the HUD leans a little with the camera, so the bars
                    // stray a few pixels off the fitted circle
                    const double d = std::hypot(x - ARC_CX, y - ARC_CY) - ARC_R;
                    if (std::abs(d) <= 8.0) outer[y]++;
                    else if (d >= -30.0 && d <= -11.0) inner[y]++;
                }
                pixels += inner[y];
            }
            // A bar grows from the foot, at row 441 of the cut (450-453 in
            // the recordings of 29.10.2026): green that starts higher up -
            // the OPTIMAL window's box sits at about the charge bar's radius -
            // is no bar, and an empty bar is none. The scan starts just below
            // the foot, at row 462: the CHARGE LEVEL label under it (rows
            // 473-479 there) reads as green, and a scan from the cut's bottom
            // ended at the gap above it, with both bars read at the foot.
            const auto topOf = [&](const std::vector<int>& rows) {
                int y = (std::min)((int)rows.size() - 1, 462);
                while (y >= 0 && rows[y] == 0) y--;           // up to the foot
                if (y < 415) return -1;
                int found = -1, gap = 0;
                for (; y >= 0; y--) {
                    if (rows[y] > 0) {
                        found = y;
                        gap = 0;
                    } else if (++gap > 8) {
                        break;
                    }
                }
                return found;
            };
            const auto degreesAt = [&](int row) {
                const double dy = row - ARC_CY;
                return std::atan2(dy, std::sqrt(std::max(0.0, ARC_R * ARC_R - dy * dy))) * 180.0 / 3.14159265358979;
            };
            const int chargeRow = topOf(inner), throttleRow = topOf(outer);
            if (chargeRow >= 0) {
                top = CHARGE.y + chargeRow;
                chargeDeg = degreesAt(chargeRow);
            }
            if (throttleRow >= 0) {
                throttleTop = CHARGE.y + throttleRow;
                throttleDeg = degreesAt(throttleRow);
            }
        }

        // the gauge: the MAX label, then the pointer against it
        double maxScore = 0, maxX = -1, maxY = -1, pdx = 0, pdy = 0, pdeg = 0;
        int pointerArea = 0, greenBeside = 0, others = 0;
        std::string digits;
        const cv::Mat gauge = firingCut(frame, labels, scale, GAUGE);
        if (!gauge.empty()) {
            // MAX stands at 2180,593 in the reference frame - 50,133 in this
            // cut - and the anchor is good to a few pixels, so it is looked
            // for only thereabouts: OPTIMAL above it is yellow lettering too
            const cv::Rect window = cv::Rect(28 - 30, 120 - 30, maxTemplate.cols + 60, maxTemplate.rows + 60) & cv::Rect(0, 0, gauge.cols, gauge.rows);
            cv::Mat match;
            cv::matchTemplate(yellowness(gauge(window)), maxTemplate, match, cv::TM_CCOEFF_NORMED);
            cv::Point where;
            cv::minMaxLoc(match, nullptr, &maxScore, nullptr, &where);
            maxX = window.x + where.x + maxTemplate.cols / 2.0;
            maxY = window.y + where.y + maxTemplate.rows / 2.0;
            // the figures take the band's colour, so colour itself marks them
            cv::Mat white(gauge.size(), CV_8U, cv::Scalar(0)), coloured(gauge.size(), CV_8U, cv::Scalar(0)),
                chroma(gauge.size(), CV_8U, cv::Scalar(0));
            for (int y = 0; y < gauge.rows; y++) {
                const cv::Vec3b* px = gauge.ptr<cv::Vec3b>(y);
                for (int x = 0; x < gauge.cols; x++) {
                    const int b = px[x][0], g = px[x][1], r2 = px[x][2];
                    const int lo = std::min(b, std::min(g, r2)), hi = std::max(b, std::max(g, r2));
                    if (lo >= 190 && hi - lo <= 50) white.at<uchar>(y, x) = 255;
                    if (hi >= 140 && hi - lo >= 70) coloured.at<uchar>(y, x) = 255;
                    chroma.at<uchar>(y, x) = (uchar)(hi - lo);
                }
            }
            // The pointer: a filled white triangle with coloured figures to
            // its right, riding a circle of radius 143.2 round a centre 190.3
            // right of and 65.6 below the MAX label - fitted through fifteen
            // readings between 8 and 40 m, to a pixel. Anything white off that
            // circle - the THRUST figures, a rock's label - is not it.
            const double POINTER_CX = 190.3, POINTER_CY = 65.6, POINTER_R = 143.2;
            cv::Mat cc, stats, centroids;
            const int n = cv::connectedComponentsWithStats(white, cc, stats, centroids, 8);
            int best = -1, bestGreen = -1;
            cv::Rect bestBox;
            for (int i = 1; i < n; i++) {
                const int w = stats.at<int>(i, cv::CC_STAT_WIDTH), h = stats.at<int>(i, cv::CC_STAT_HEIGHT);
                const int area = stats.at<int>(i, cv::CC_STAT_AREA);
                if (area < 18 || area > 240 || w < 6 || w > 24 || h < 5 || h > 20) continue;
                const double fill = (double)area / (w * h);
                if (fill < 0.30 || fill > 0.85) continue;
                const double dx = centroids.at<double>(i, 0) - maxX, dy = centroids.at<double>(i, 1) - maxY;
                if (dx < 30 || dx > 130 || dy < -100 || dy > 50) continue;
                if (std::abs(std::hypot(dx - POINTER_CX, dy - POINTER_CY) - POINTER_R) > 6.0) continue;
                // ...and between the ends of its scale, 0 m at -130 and 45 m at -165 degrees
                const double deg = std::atan2(dy - POINTER_CY, dx - POINTER_CX) * 180.0 / 3.14159265358979;
                if (deg > -128.0 || deg < -167.0) continue;
                const cv::Rect box(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP), w, h);
                const cv::Rect beside = cv::Rect(box.x + box.width + 2, box.y - 10, 44, box.height + 20) & cv::Rect(0, 0, gauge.cols, gauge.rows);
                const int greenHere = beside.area() > 0 ? cv::countNonZero(coloured(beside)) : 0;
                others++;
                if (greenHere > bestGreen) {
                    bestGreen = greenHere;
                    best = i;
                    bestBox = box;
                }
            }
            if (best > 0) {
                pdx = centroids.at<double>(best, 0) - maxX;
                pdy = centroids.at<double>(best, 1) - maxY;
                pdeg = std::atan2(pdy - POINTER_CY, pdx - POINTER_CX) * 180.0 / 3.14159265358979;
                pointerArea = stats.at<int>(best, cv::CC_STAT_AREA);
                greenBeside = bestGreen;
                // the figures: turned level, blown up, read
                const cv::Rect cut = cv::Rect(bestBox.x + bestBox.width - 2, bestBox.y - 14, 56, bestBox.height + 30) & cv::Rect(0, 0, gauge.cols, gauge.rows);
                cv::Mat level, big, bin;
                const cv::Point2f centre(cut.width / 2.0f, cut.height / 2.0f);
                cv::warpAffine(chroma(cut), level, cv::getRotationMatrix2D(centre, angle, 1.0), cut.size(), cv::INTER_CUBIC, cv::BORDER_CONSTANT, cv::Scalar(0));
                cv::resize(level, big, cv::Size(), 4, 4, cv::INTER_CUBIC);
                cv::threshold(big, bin, 60, 255, cv::THRESH_BINARY_INV);
                cv::copyMakeBorder(bin, bin, 12, 12, 12, 12, cv::BORDER_CONSTANT, cv::Scalar(255));
                digits = ocr.recognizeLine(bin, "0123456789");
                digits.erase(std::remove_if(digits.begin(), digits.end(), [](unsigned char c) { return !std::isdigit(c); }), digits.end());
                if (!dump.empty()) {
                    const std::string stem = std::filesystem::path(file).stem().string();
                    cv::imwrite(dump + "/" + stem + "_lvl.png", bin);
                    cv::Mat raw;
                    cv::resize(gauge(cut), raw, cv::Size(), 4, 4, cv::INTER_NEAREST);
                    cv::imwrite(dump + "/" + stem + "_raw.png", raw);
                }
            }
        }
        out << "," << throttle << "," << top << "," << chargeDeg << "," << throttleTop << "," << throttleDeg << "," << pixels
            << "," << maxScore << "," << maxX << "," << maxY << ","
            << pdx << "," << pdy << "," << pdeg << "," << pointerArea << "," << greenBeside << "," << digits << "," << others << std::endl;
    }
    return 0;
}

// What the SCAN RESULTS search makes of a picture, and a copy of it with
// every rule the search considered drawn on. The panel slides with the rock,
// so there is no crop to check it against - only whether the structure it
// looks for is there and whether anything else in the frame fakes it.
//
//   Bedrock.exe --scanpanel shot.png [more.png ...]
//
// Writes <name>_panel.png beside each input.
int runScanPanel(const std::vector<std::string>& files) {
    std::cout << "=== SCAN RESULTS panel ===" << std::endl;
    SCMiner::GlyphReader glyphs;
    glyphs.loadTemplates("./glyphs");
    glyphs.loadMfdTemplates("./glyphs");
    std::cout << "glyph fonts: " << glyphs.templateCount() << " canopy, "
              << glyphs.templateCount(true) << " panel" << std::endl;
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    const bool ocrReady = ocr.initialize(cfg);
    if (!ocrReady) std::cout << "(no tessdata - the shapes read alone, as on a fresh install)" << std::endl;
    int found = 0;
    for (const std::string& file : files) {
        cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) {
            std::cout << file << ": cannot read" << std::endl;
            continue;
        }
        // read either way: an engine that did not start answers with nothing,
        // and the shapes do not ask it
        const SCMiner::ScanPanel panel = SCMiner::readScanPanel(frame, ocr, &glyphs, panelLines(), panelLinesFive());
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
        const size_t dot = file.find_last_of('.');
        const std::string out = (dot == std::string::npos ? file : file.substr(0, dot)) + "_panel.png";
        cv::imwrite(out, SCMiner::drawScanPanelSearch(frame, panel));
        std::cout << "  drawn to " << out << std::endl;
    }
    std::cout << "\n" << found << " of " << files.size() << " frames had a panel" << std::endl;
    return found == (int)files.size() ? 0 : 1;
}

#endif  // BEDROCK_DEV_TOOLS
