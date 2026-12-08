// Where the 5.0 panel stands: its layouts beside the reticle and in the MOLE
// turret's row, the ink it is looked for in, the label column found as a
// picture (findColumn), and the regions cut from it for the list and the
// panel's picture. No figure is read here.

#include "PanelFive.h"

#include "DevSwitch.h"
#include "MiningHardware.h"
#include "MiningLocations.h"
#include "PanelFiveShapes.h"
#include "RockContents.h"
#include "ScanPanel.h"
#include "TextLineReader.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "PanelFiveDetail.h"

namespace SCMiner {

namespace {

constexpr double FIGURES_END = 233.5;        // the figures end here, right-aligned
constexpr double DELTA_END = 173.5;          // ...and the laser's modifiers here
constexpr double VOLUME_TOP = 123.0;         // COMPOSITION's line: the volume and SCU
constexpr double LIST_TOP = 205.0;           // the list's first line
constexpr double LIST_PITCH = 21.3;
constexpr double QUALITY_END = 229.5;        // a line's quality ends here
constexpr double NAME_FROM = 70.0;           // ...and its name stands between these
constexpr double NAME_TO = 192.0;
constexpr double SHARE_ENDS_FROM = 40.0;     // a share's per cent sign ends between these:
constexpr double SHARE_ENDS_TO = 66.0;       // "8.57%" at 46, "100.00%" at 61 to 62 (17 November 2026)

// The panel beside the reticle: Prospector, Golem, the MOLE's pilot seat
constexpr Layout BESIDE{FIGURES_END, DELTA_END, VOLUME_TOP, 0.0, 128.0, FIGURES_END, LIST_TOP, LIST_PITCH,
                        FIGURES_END, QUALITY_END, NAME_FROM, NAME_TO, SHARE_ENDS_FROM, SHARE_ENDS_TO};
// The MOLE turret's: one row under the reticle - its laser table, the
// panel's labels with their figures, and to their right COMPOSITION and the
// list. Measured on the app's own snapshots of 17 November 2026 08:55:14 and
// 08:55:17 (5120x1440; the column found at size 1.096, labels from x 2388,
// MASS's top at y 1162 and 1175): the figures end at 236.3 on all three
// rows, a marker after the mass from 246.4, the modifier -35% at 176.1; the
// ore's name above MASS as beside the reticle; COMPOSITION's line from
// -67.5; the shares from x 323.9 to 326.6, the list's lines from 16.4 and
// 21.0 apart. From the shares' left edge (322.5) the names stand from 79 to
// 201 (INERT MATERIALS), the qualities end at 235 to 237 and SCU at 242 to
// 243. Its lettering is 4 to 8 per cent wider for its labels' size than
// beside the reticle (14.57% ends at 60.7 there, 53.4 beside it), so its
// shares end from 44 to 73; the lines measure their glyphs by their own
// height.
constexpr Layout TURRET{236.3, 176.1, -67.0, 322.5, 128.0, 241.0, 16.4, 21.0, 245.0, 233.0, 74.0, 205.0, 44.0, 73.0};

}  // namespace

namespace five_detail {

// The turret's row stands under the reticle: its labels at cy + 0.31h on
// both snapshots; the panel beside it has them from cy - 0.14h (Golem) to
// cy (Prospector, MOLE pilot seat) on the recording and the app's pictures
bool turretRow(const cv::Point& labels, const cv::Size& frame) {
    return labels.y > frame.height / 2.0 + 0.15 * frame.height;
}
const Layout& layoutOf(const cv::Point& labels, const cv::Size& frame) {
    return turretRow(labels, frame) ? TURRET : BESIDE;
}

cv::Mat bgrOf(const cv::Mat& frame) {
    if (frame.channels() == 4) {
        cv::Mat bgr;
        cv::cvtColor(frame, bgr, cv::COLOR_BGRA2BGR);
        return bgr;
    }
    return frame;
}

// What stands brighter than the ground around it, in the brightest channel:
// the lettering in any of its colours, white, yellow, red or green. The
// ground is an opening over a square wider than a numeral, so a numeral's
// body is kept whole, and a filled bar goes with the ground.
cv::Mat inkOf(const cv::Mat& bgr, double s) {
    std::vector<cv::Mat> planes;
    cv::split(bgr, planes);
    const cv::Mat high = cv::max(cv::max(planes[0], planes[1]), planes[2]);
    const int k = (std::max)(9, (int)std::lround(15 * s) | 1);
    cv::Mat ground, ink, out;
    cv::morphologyEx(high, ground, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k)));
    cv::subtract(high, ground, ink);
    ink.convertTo(out, CV_32F);
    return out;
}

}  // namespace five_detail

namespace {

const FiveShape* shapeOf(char glyph) {
    for (int i = 0; i < FIVE_SHAPE_COUNT; i++) {
        if (FIVE_SHAPES[i].glyph == glyph && FIVE_SHAPES[i].width > 0) return &FIVE_SHAPES[i];
    }
    return nullptr;
}

}  // namespace

namespace five_detail {

// The label column - MASS:, RESISTANCE:, INSTABILITY: - as a picture at size
// 1: the generated one, or for the bench one cut off a frame
// (SCMINER_FIVE_SEED=<frame>|<labels x>|<MASS top>)
const cv::Mat& columnShape() {
    static const cv::Mat shape = [] {
        if (const char* seed = DEV_ENV("SCMINER_FIVE_SEED")) {
            std::string spec(seed);
            const size_t a = spec.find('|'), b = spec.rfind('|');
            if (a != std::string::npos && b != a) {
                const cv::Mat frame = cv::imread(spec.substr(0, a), cv::IMREAD_COLOR);
                const int x = std::atoi(spec.substr(a + 1, b - a - 1).c_str());
                const int y = std::atoi(spec.substr(b + 1).c_str());
                const cv::Rect cut(x - (int)COLUMN_INSET, y - (int)COLUMN_INSET, COLUMN_W, COLUMN_H);
                const cv::Rect around = cut + cv::Point(-20, -20) + cv::Size(40, 40);
                if (!frame.empty() && (around & cv::Rect(0, 0, frame.cols, frame.rows)) == around) {
                    return cv::Mat(inkOf(frame(around), 1.0)(cv::Rect(20, 20, COLUMN_W, COLUMN_H))).clone();
                }
            }
            std::cerr << "[five] seed not usable: " << spec << std::endl;
        }
        if (const FiveShape* s = shapeOf('L')) {
            return cv::Mat(s->height, s->width, CV_32F, const_cast<float*>(s->grey)).clone();
        }
        return cv::Mat();
    }();
    return shape;
}

}  // namespace five_detail

namespace {

cv::Mat sized(const cv::Mat& shape, double s) {
    if (std::abs(s - 1.0) < 0.005) return shape;
    cv::Mat out;
    cv::resize(shape, out,
               cv::Size((std::max)(3, (int)std::lround(shape.cols * s)), (std::max)(3, (int)std::lround(shape.rows * s))),
               0, 0, s < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
    return out;
}

// findColumn's matches side by side (speed round 1, 8 December 2026): each
// template matched in its own part of the ink on a thread of its own - an
// OpenCV loop met inside another runs on the thread it is met on - its best
// score and place; the caller takes them in the order it always did, so the
// column found is the one the matches one after the other found. A template
// not smaller than its part is not matched (taken[i] false).
void matchSideBySide(const std::vector<cv::Mat>& parts, const std::vector<cv::Mat>& templs, std::vector<double>& scores,
                     std::vector<cv::Point>& at, std::vector<char>& taken) {
    const int n = (int)templs.size();
    scores.assign((size_t)n, 0);
    at.assign((size_t)n, cv::Point());
    taken.assign((size_t)n, 0);
    cv::parallel_for_(cv::Range(0, n), [&](const cv::Range& range) {
        for (int i = range.start; i < range.end; i++) {
            const cv::Mat& part = parts[(size_t)i];
            const cv::Mat& templ = templs[(size_t)i];
            if (templ.empty() || templ.cols >= part.cols || templ.rows >= part.rows) continue;
            cv::Mat result;
            cv::matchTemplate(part, templ, result, cv::TM_CCOEFF_NORMED);
            cv::minMaxLoc(result, nullptr, &scores[(size_t)i], nullptr, &at[(size_t)i]);
            taken[(size_t)i] = 1;
        }
    }, (double)n);
}

}  // namespace

namespace five_detail {

// Where the HUD stands: about the middle of the screen and to its right, sized
// by the screen's height (as ScanPanel's band, with room for 5.0's panel)
cv::Rect bandOf(const cv::Size& frame) {
    const double h = frame.height, cx = frame.width / 2.0, cy = frame.height / 2.0;
    const cv::Rect band((int)std::lround(cx - 0.05 * h), (int)std::lround(cy - 0.45 * h), (int)std::lround(1.05 * h),
                        (int)std::lround(0.85 * h));
    return band & cv::Rect(0, 0, frame.width, frame.height);
}

// ...and where the MOLE turret's row has its labels, under the reticle and
// left of the band: from x 2387 (cx - 0.12h) and y 1164-1176 (cy + 0.31h) on
// the snapshots of 17 November 2026, with room round them
cv::Rect turretBandOf(const cv::Size& frame) {
    const double h = frame.height, cx = frame.width / 2.0, cy = frame.height / 2.0;
    const cv::Rect part((int)std::lround(cx - 0.22 * h), (int)std::lround(cy + 0.17 * h), (int)std::lround(0.30 * h),
                        (int)std::lround(0.30 * h));
    return part & cv::Rect(0, 0, frame.width, frame.height);
}

// The label column over a part of the frame's ink, at the sizes given:
// coarse at half size, then about the best place at full size
Column findColumn(const cv::Mat& ink, const cv::Rect& part, const std::vector<double>& scales) {
    Column best;
    const cv::Mat& shape = columnShape();
    if (shape.empty() || part.width < 60 || part.height < 60) return best;
    constexpr double COARSE = 0.5;
    cv::Mat half;
    cv::resize(ink(part), half, cv::Size(), COARSE, COARSE, cv::INTER_AREA);
    double coarseScale = 0;
    cv::Point coarseAt;
    double coarseScore = -1;
    // every size side by side, then taken in turn (matchSideBySide)
    std::vector<cv::Mat> templs, parts;
    for (double s : scales) {
        templs.push_back(sized(shape, s * COARSE));
        parts.push_back(half);
    }
    std::vector<double> scores;
    std::vector<cv::Point> places;
    std::vector<char> taken;
    matchSideBySide(parts, templs, scores, places, taken);
    for (size_t i = 0; i < scales.size(); i++) {
        const double s = scales[i];
        if (!taken[i]) continue;
        const double score = scores[i];
        const cv::Point at = places[i];
        if (score > coarseScore) {
            coarseScore = score;
            coarseScale = s;
            coarseAt = cv::Point((int)std::lround(at.x / COARSE), (int)std::lround(at.y / COARSE)) + part.tl();
        }
    }
    if (coarseScore < 0) return best;
    const int slack = 5;
    // the five sizes side by side too, then taken in turn
    const double fine[5] = {0.97, 0.985, 1.0, 1.015, 1.03};
    std::vector<cv::Rect> windows;
    templs.clear();
    parts.clear();
    for (double f : fine) {
        const double s = coarseScale * f;
        const cv::Mat templ = sized(shape, s);
        const cv::Rect window =
            cv::Rect(coarseAt.x - slack, coarseAt.y - slack, templ.cols + 2 * slack, templ.rows + 2 * slack) &
            cv::Rect(0, 0, ink.cols, ink.rows);
        windows.push_back(window);
        const bool fits = !(window.width <= templ.cols || window.height <= templ.rows);
        templs.push_back(fits ? templ : cv::Mat());
        parts.push_back(fits ? ink(window) : cv::Mat());
    }
    matchSideBySide(parts, templs, scores, places, taken);
    for (size_t i = 0; i < 5; i++) {
        const double s = coarseScale * fine[i];
        const cv::Rect window = windows[i];
        if (!taken[i]) continue;
        const double score = scores[i];
        const cv::Point at = places[i];
        if (score > best.score) {
            best.score = score;
            best.scale = s;
            best.labels = window.tl() + at + cv::Point((int)std::lround(COLUMN_INSET * s), (int)std::lround(COLUMN_INSET * s));
        }
    }
    return best;
}

// The labels' own colour where a column stands sure: the median of each
// channel over the labels' stroke cores - where the label column's shape,
// at the column's size and place, is 180 or more and the ink at least half
// its 99th percentile in the column's box. False under 30 such pixels. On
// the live sessions of 1 December 2026 (RGB, dark ground): the Prospector's
// 222/232/78, the Hyun's 129/178/244, the Golem's 243/216/100, the MOLE's
// 244/170/84; on bright ground the same hues, paler.
bool labelColourAt(const cv::Mat& bgr, const cv::Mat& ink, const Column& column, cv::Vec3f& colour) {
    const double s = column.scale;
    const cv::Rect box((int)std::lround(column.labels.x - COLUMN_INSET * s),
                       (int)std::lround(column.labels.y - COLUMN_INSET * s), (int)std::lround(COLUMN_W * s),
                       (int)std::lround(COLUMN_H * s));
    if (s <= 0 || box.area() < 100 || (box & cv::Rect(0, 0, bgr.cols, bgr.rows)) != box ||
        (box & cv::Rect(0, 0, ink.cols, ink.rows)) != box || bgr.type() != CV_8UC3 || ink.type() != CV_32F)
        return false;
    cv::Mat shape;
    cv::resize(columnShape(), shape, box.size(), 0, 0, s < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
    std::vector<float> inks;
    for (int y = 0; y < box.height; y++) {
        const float* row = ink.ptr<float>(box.y + y) + box.x;
        inks.insert(inks.end(), row, row + box.width);
    }
    auto percentile = [](std::vector<float>& v, double q) {
        const size_t i = (std::min)(v.size() - 1, (size_t)std::floor(q * (double)(v.size() - 1)));
        std::nth_element(v.begin(), v.begin() + (std::ptrdiff_t)i, v.end());
        return (double)v[i];
    };
    const double half = 0.5 * percentile(inks, 0.99);
    std::vector<float> channels[3];
    for (int y = 0; y < box.height; y++) {
        for (int x = 0; x < box.width; x++) {
            if (shape.at<float>(y, x) < 180 || ink.at<float>(box.y + y, box.x + x) < half) continue;
            const cv::Vec3b p = bgr.at<cv::Vec3b>(box.y + y, box.x + x);
            for (int c = 0; c < 3; c++) channels[c].push_back(p[c]);
        }
    }
    if (channels[0].size() < 30) return false;
    for (int c = 0; c < 3; c++) colour[c] = (float)percentile(channels[c], 0.5);
    return true;
}

// The ink above where a pixel, or one beside it, has the labels' colour:
// each pixel's ink weighed by how near its chroma - its colour over its
// brightest channel - stands to the labels' (1 at the same, 0 from 0.35
// away), the weight widened by a pixel each way (the Hyun's lettering has
// red and blue fringes). A pixel darker than 16 keeps its ink. Sunlit ground
// of another colour loses its ink, the labels keep theirs; ground of the
// labels' own colour keeps its ink, as in the ink above. 0.35 of the
// replica's 0.25 / 0.35 / 0.50 (reader round 9): as many columns found on
// bright ground as the others, none at a wrong place on any set or
// hue-turned copy, and it leaves the Prospector's yellow-green labels their
// ink while orange and beige sand (0.33 and more away) lose theirs.
cv::Mat colourInkOf(const cv::Mat& bgr, const cv::Mat& ink, const cv::Vec3f& colour) {
    constexpr float FAR = 0.35f;
    const float most = (std::max)({colour[0], colour[1], colour[2], 1.0f});
    const cv::Vec3f labels(colour[0] / most, colour[1] / most, colour[2] / most);
    cv::Mat weight(bgr.size(), CV_32F);
    for (int y = 0; y < bgr.rows; y++) {
        const cv::Vec3b* p = bgr.ptr<cv::Vec3b>(y);
        float* w = weight.ptr<float>(y);
        for (int x = 0; x < bgr.cols; x++) {
            const float b = p[x][0], g = p[x][1], r = p[x][2];
            const float m = (std::max)({b, g, r});
            if (m < 16) {
                w[x] = 1;
                continue;
            }
            const float db = b / m - labels[0], dg = g / m - labels[1], dr = r / m - labels[2];
            w[x] = (std::max)(0.0f, 1.0f - std::sqrt(db * db + dg * dg + dr * dr) / FAR);
        }
    }
    cv::Mat wide;
    cv::dilate(weight, wide, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
    return ink.mul(wide);
}

}  // namespace five_detail

cv::Rect fiveContentsRegion(const ScanPanel& panel, const cv::Size& frame) {
    if (panel.labels.x < 0 || panel.labelScale <= 0) return cv::Rect();
    const double s = panel.labelScale;
    const Layout& lay = layoutOf(panel.labels, frame);
    const cv::Rect wanted(cv::Point((int)std::lround(panel.labels.x + (lay.listLeft - 12) * s),
                                    (int)std::lround(panel.labels.y + (lay.listTop - 8) * s)),
                          cv::Point((int)std::lround(panel.labels.x + (lay.listLeft + lay.listEnd + 12) * s),
                                    (int)std::lround(panel.labels.y + (lay.listTop + 7 * lay.listPitch) * s)));
    return wanted & cv::Rect(0, 0, frame.width, frame.height);
}

cv::Rect fivePanelCut(const ScanPanel& panel, const cv::Size& frame) {
    if (panel.labels.x < 0 || panel.labelScale <= 0) return cv::Rect();
    const double s = panel.labelScale;
    const Layout& lay = layoutOf(panel.labels, frame);
    auto X = [&](double u) { return (int)std::lround(panel.labels.x + u * s); };
    auto Y = [&](double u) { return (int)std::lround(panel.labels.y + u * s); };
    // the turret's row is wide and low: its list stands right of the figures
    return cv::Rect(cv::Point(X(-60), Y((std::min)(-90.0, lay.volumeTop - 30))),
                    cv::Point(X(lay.listLeft + lay.scuEnd + 60), Y(lay.listTop + 8 * lay.listPitch))) &
           cv::Rect(0, 0, frame.width, frame.height);
}

}  // namespace SCMiner
