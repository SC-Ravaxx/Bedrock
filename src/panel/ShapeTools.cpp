// The shape reader's workshop for the developer tools: a label column's shape
// grown from one cut (bootstrapLabelShape), the inks probed (probePanelInks)
// and a frame's figures cut into samples (shapeSamplesOf). No look uses it.

#include "ScanPanel.h"
#include "DevSwitch.h"
#include "PanelFive.h"
#include "PanelShapes.h"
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

// A label column's averaged shape, grown from one cut: the seed is looked for
// in every frame, and where it matches well enough the column is cut at the
// size it was found at and added in. Two passes, the second with the first's
// average. Returns the average at size 1, 12 to 242 like the shapes in
// PanelShapes.h, and lists what was found where.
cv::Mat bootstrapLabelShape(const cv::Mat& seed, const std::vector<std::string>& files, int ink, double minScore,
                            std::vector<std::tuple<std::string, double, double, int, int>>& found, int passes) {
    cv::Mat templ = seed.clone();
    for (int pass = 0; pass < passes; pass++) {
        found.clear();
        PanelShape shape{'?', templ.cols, templ.rows, templ.ptr<float>(0)};
        cv::Mat sum = cv::Mat::zeros(templ.size(), CV_32F);
        int count = 0;
        std::vector<double> scales;
        for (double k = 0.85; k <= 1.95; k *= 1.05) scales.push_back(k);
        for (const std::string& file : files) {
            const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
            if (frame.empty()) continue;
            const cv::Mat grey = channelGrey(asBgr(frame), ink);
            // SCMINER_BOOT_LEFT: the band mirrored to the left of the middle,
            // where the mining HUD lists the laser and its modules
            cv::Rect band = hudBand(grey.size());
            if (DEV_ENV("SCMINER_BOOT_LEFT")) {
                band.x = (std::max)(0, grey.cols - band.x - band.width);
                band &= cv::Rect(0, 0, grey.cols, grey.rows);
            }
            LabelColumn c = findLabelColumnShape(grey(band), scales, shape, nullptr);
            c.labels += band.tl();
            if (c.score < minScore) continue;
            const double sc = c.scale;
            const cv::Point2d at(c.labels.x - SHAPE_LABEL_INSET * sc, c.labels.y - SHAPE_LABEL_INSET * sc);
            cv::Mat cut = glyphCut(grey, at, sc, templ.cols, templ.rows);
            if (cut.empty()) continue;
            cv::Scalar mean, dev;
            cv::meanStdDev(cut, mean, dev);
            if (dev[0] < 1e-3) continue;
            sum += (cut - mean[0]) / dev[0];
            count++;
            found.emplace_back(file, c.score, sc, c.labels.x, c.labels.y);
        }
        if (count == 0) return cv::Mat();
        cv::Mat avg = sum / count;
        double lo, hi;
        cv::minMaxLoc(avg, &lo, &hi);
        templ = (avg - lo) * (230.0 / (std::max)(1e-6, hi - lo)) + 12.0;
        templ = templ.clone();
    }
    return templ;
}

void probePanelInks(const cv::Mat& frame, std::ostream& out) {
    const cv::Mat bgr = asBgr(frame);
    const double r = frame.rows / 1440.0;
    const bool all = DEV_ENV("SCMINER_PROBE_ALL") != nullptr;
    std::vector<double> scales;
    for (double k = all ? 0.60 : 0.80; k <= (all ? 1.80 : 1.35); k *= 1.05) scales.push_back(k * r);
    const cv::Scalar mean = cv::mean(bgr);
    out << "  channel means b " << mean[0] << " g " << mean[1] << " r " << mean[2] << std::endl;
    const cv::Mat darkest = channelGrey(bgr, 0);
    const cv::Mat brightest = channelGrey(bgr, 1);
    // white and nothing else: the darkest channel less how coloured the pixel is
    const cv::Mat whiteness = darkest - 2.0 * (brightest - darkest);
    auto topHat = [&](const cv::Mat& grey, int size) {
        cv::Mat hat;
        const int k = (std::max)(3, (int)std::lround(size * r)) | 1;
        cv::morphologyEx(grey, hat, cv::MORPH_TOPHAT, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k)));
        return hat;
    };
    const struct {
        const char* name;
        cv::Mat grey;
    } inks[] = {
        {"darkest", darkest},
        {"red over blue", channelGrey(bgr, 4)},
        {"whiteness", whiteness},
        {"darkest top-hat 7", topHat(darkest, 7)},
        {"darkest top-hat 11", topHat(darkest, 11)},
        {"whiteness top-hat 9", topHat(whiteness, 9)},
    };
    // SCMINER_PROBE_GLYPHS=K and SCMINER_PROBE_INK="red over blue" narrow the
    // probe to one column and one ink, which is what a run over a whole set
    // of frames wants
    const char* onlyGlyphs = DEV_ENV("SCMINER_PROBE_GLYPHS");
    const char* onlyInk = DEV_ENV("SCMINER_PROBE_INK");
    for (const auto& ink : inks) {
        if (onlyInk && *onlyInk && std::string(ink.name) != onlyInk) continue;
        for (char glyph : std::string(onlyGlyphs && *onlyGlyphs ? onlyGlyphs : (all ? "LTK" : "L"))) {
            const auto t0 = std::chrono::steady_clock::now();
            const LabelColumn c = findLabelColumn(ink.grey, scales, nullptr, std::string(1, glyph));
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            out << "  " << ink.name << " " << glyph << ": " << std::fixed << std::setprecision(3) << c.score << " at "
                << c.labels << " x" << std::setprecision(3) << c.scale / r << " (" << std::setprecision(0) << ms
                << " ms)" << std::endl;
        }
    }
}

bool shapeSamplesOf(const cv::Mat& frame, std::string texts[3], std::vector<std::vector<cv::Mat>> patches[3],
                    int jitter) {
    const cv::Mat bgr = asBgr(frame);
    const cv::Mat darkest = channelGrey(bgr, 0);
    static double known = 0;
    LabelColumn column;
    if (known > 0) column = findLabelColumn(darkest, {known});
    if (column.score < 0.70) column = findLabelColumn(darkest, labelScalesFor(frame.rows));
    if (column.score < 0.70) return false;
    known = column.scale;
    const double s = column.scale;
    const int left = column.labels.x + (int)std::lround(SHAPE_VALUE_DX * s);
    const cv::Size size((int)std::lround(PANEL_SHAPES[1].width * s), (int)std::lround(PANEL_SHAPES[1].height * s));
    for (int r = 0; r < 3; r++) {
        const cv::Point leftBottom(left, column.labels.y + (int)std::lround((SHAPE_FIRST_BOTTOM + SHAPE_ROW_PITCH * r) * s));
        cv::Mat grey = darkest;
        const ShapeRow row = r == 1 ? readResistanceRow(bgr, darkest, leftBottom, s, &grey)
                                    : readShapeRow(darkest, leftBottom, s, r == 0 ? 0 : 2);
        texts[r] = row.text;
        patches[r].clear();
        for (const cv::Point2d& p : row.at) {
            std::vector<cv::Mat> around;
            for (int dy = -jitter; dy <= jitter; dy++) {
                for (int dx = -jitter; dx <= jitter; dx++) {
                    const cv::Mat patch = glyphCut(grey, p + cv::Point2d(dx * 0.5, dy * 0.5), s,
                                                   PANEL_SHAPES[1].width, PANEL_SHAPES[1].height);
                    if (!patch.empty()) around.push_back(patch);
                }
            }
            patches[r].push_back(around);
        }
    }
    return true;
}

}  // namespace SCMiner
