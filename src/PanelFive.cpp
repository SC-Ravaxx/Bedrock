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

namespace SCMiner {

namespace {

// Places at size 1, from the labels' left edge and the MASS label's top.
// Size 1 is the panel at 1440 lines as the Prospector showed it on Nyx I at
// 13:19:46 on 15 November 2026, its rows 27 pixels apart.
constexpr double ROW_PITCH = 27.0;           // MASS, RESISTANCE, INSTABILITY
constexpr double ORE_TOP = -27.0;            // the ore's name
constexpr double CAP = 12.0;                 // a label's and a figure's height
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
constexpr int COLUMN_W = 100;                // the label column's shape, from 3 before
constexpr int COLUMN_H = 72;                 // the labels and 3 above MASS
constexpr double COLUMN_INSET = 3.0;
constexpr int GLYPH_H = 16;                  // a glyph's cell: 2 above the figures' top,
constexpr int GLYPH_ABOVE = 2;               // their 12, and 2 under them
constexpr int CELL_W = 16;                   // ...as harvested, ending where the glyph ends
constexpr int GLYPH_CELL_W = 12;             // a place's cell as the glyph classifier sees it, ending
constexpr int GLYPH_CELL_BORDER = 2;         // where the glyph ends, with a border for shifts
constexpr double WORD_GAP = 4.5;             // wider than this between two pieces: two words
constexpr int LINE_BORDER = 6;               // nothing round a line's ink

// Where a panel's parts stand, in units from the labels' left edge and the
// MASS label's top. The list's places are from its shares' left edge.
struct Layout {
    double figuresEnd, deltaEnd;     // the figures end here, and the laser's modifiers
    double volumeTop;                // COMPOSITION's line: the volume and SCU
    double listLeft;                 // the shares' left edge
    double volumeFrom, scuEnd;       // the volume's line from here; SCU ends here
    double listTop, listPitch;
    double listEnd;                  // a list line's lettering ends by here
    double qualityEnd, nameFrom, nameTo;
    double shareEndsFrom, shareEndsTo;   // a share's per cent sign ends between these, from the shares' edge
};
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

const FiveShape* shapeOf(char glyph) {
    for (int i = 0; i < FIVE_SHAPE_COUNT; i++) {
        if (FIVE_SHAPES[i].glyph == glyph && FIVE_SHAPES[i].width > 0) return &FIVE_SHAPES[i];
    }
    return nullptr;
}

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

cv::Mat sized(const cv::Mat& shape, double s) {
    if (std::abs(s - 1.0) < 0.005) return shape;
    cv::Mat out;
    cv::resize(shape, out,
               cv::Size((std::max)(3, (int)std::lround(shape.cols * s)), (std::max)(3, (int)std::lround(shape.rows * s))),
               0, 0, s < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
    return out;
}

struct Column {
    cv::Point labels{-1, -1};   // the labels' left edge and the MASS label's top
    double scale = 0;
    double score = -1;
};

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
    for (double s : scales) {
        const cv::Mat templ = sized(shape, s * COARSE);
        if (templ.cols >= half.cols || templ.rows >= half.rows) continue;
        cv::Mat result;
        cv::matchTemplate(half, templ, result, cv::TM_CCOEFF_NORMED);
        double score = 0;
        cv::Point at;
        cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
        if (score > coarseScore) {
            coarseScore = score;
            coarseScale = s;
            coarseAt = cv::Point((int)std::lround(at.x / COARSE), (int)std::lround(at.y / COARSE)) + part.tl();
        }
    }
    if (coarseScore < 0) return best;
    const int slack = 5;
    for (double f : {0.97, 0.985, 1.0, 1.015, 1.03}) {
        const double s = coarseScale * f;
        const cv::Mat templ = sized(shape, s);
        const cv::Rect window =
            cv::Rect(coarseAt.x - slack, coarseAt.y - slack, templ.cols + 2 * slack, templ.rows + 2 * slack) &
            cv::Rect(0, 0, ink.cols, ink.rows);
        if (window.width <= templ.cols || window.height <= templ.rows) continue;
        cv::Mat result;
        cv::matchTemplate(ink(window), templ, result, cv::TM_CCOEFF_NORMED);
        double score = 0;
        cv::Point at;
        cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
        if (score > best.score) {
            best.score = score;
            best.scale = s;
            best.labels = window.tl() + at + cv::Point((int)std::lround(COLUMN_INSET * s), (int)std::lround(COLUMN_INSET * s));
        }
    }
    return best;
}

// One line of the panel brought to size 1: its ink, the lettering's top and
// bottom, and its pieces of ink in words, left to right. A piece is what is
// lit and joined; pieces over one another are one (a per cent sign is
// three). The words only say where the lettering is - each figure is then
// read glyph by glyph off the line's ink.
struct Line {
    cv::Mat ink;                     // CV_32F, size 1
    cv::Point2d origin;              // where its (0, 0) stands in the frame
    double s = 1;
    int top = -1, bottom = -1;
    double most = 0;
    std::vector<std::vector<cv::Rect>> words;
    cv::Rect inFrame(const cv::Rect& r) const {
        return cv::Rect((int)std::lround(origin.x + r.x * s), (int)std::lround(origin.y + r.y * s),
                        (std::max)(1, (int)std::lround(r.width * s)), (std::max)(1, (int)std::lround(r.height * s)));
    }
    int right(size_t word) const { return words[word].back().x + words[word].back().width; }
    int left(size_t word) const { return words[word].front().x; }
    double unit(double frameX) const { return (frameX - origin.x) / s; }
};

Line lineAt(const cv::Mat& ink, const cv::Rect& wanted, double s, double floor) {
    Line line;
    line.s = s;
    const cv::Rect area = wanted & cv::Rect(0, 0, ink.cols, ink.rows);
    if (area.width < 8 || area.height < 8) return line;
    line.origin = cv::Point2d(area.x, area.y);
    if (std::abs(s - 1.0) < 0.004) {
        line.ink = ink(area).clone();
    } else {
        cv::resize(ink(area), line.ink, cv::Size((int)std::lround(area.width / s), (int)std::lround(area.height / s)), 0,
                   0, s > 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
    }
    // a border of nothing round it, so that a glyph's cell near the edge is whole
    cv::copyMakeBorder(line.ink, line.ink, LINE_BORDER, LINE_BORDER, LINE_BORDER, LINE_BORDER, cv::BORDER_CONSTANT, 0);
    line.origin -= cv::Point2d(LINE_BORDER * s, LINE_BORDER * s);
    cv::minMaxLoc(line.ink, nullptr, &line.most);
    if (line.most < floor) return line;
    cv::Mat on;
    cv::threshold(line.ink, on, 0.4 * line.most, 255, cv::THRESH_BINARY);
    on.convertTo(on, CV_8U);
    cv::Mat labels, stats, centres;
    const int count = cv::connectedComponentsWithStats(on, labels, stats, centres, 8, CV_32S);
    std::vector<cv::Rect> pieces;
    for (int i = 1; i < count; i++) {
        const cv::Rect r(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP),
                         stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        if (stats.at<int>(i, cv::CC_STAT_AREA) < 2) continue;
        if (r.height > 17 || r.width > 60) continue;   // a bar or a rule, no letter
        pieces.push_back(r);
    }
    std::vector<int> tops, bottoms;
    for (const cv::Rect& r : pieces) {
        if (r.height >= 8) {
            tops.push_back(r.y);
            bottoms.push_back(r.y + r.height);
        }
    }
    if (tops.empty()) return line;
    std::sort(tops.begin(), tops.end());
    std::sort(bottoms.begin(), bottoms.end());
    line.top = tops[tops.size() / 2];
    line.bottom = bottoms[bottoms.size() / 2];
    std::vector<cv::Rect> mine;
    for (const cv::Rect& r : pieces) {
        const double mid = r.y + r.height / 2.0;
        if (mid >= line.top - 2 && mid <= line.bottom + 2) mine.push_back(r);
    }
    std::sort(mine.begin(), mine.end(), [](const cv::Rect& a, const cv::Rect& b) { return a.x < b.x; });
    std::vector<cv::Rect> glyphs;
    for (const cv::Rect& r : mine) {
        if (!glyphs.empty()) {
            cv::Rect& last = glyphs.back();
            const int overlap = (std::min)(last.x + last.width, r.x + r.width) - (std::max)(last.x, r.x);
            if (overlap >= 2 || overlap >= (std::min)(last.width, r.width) / 2 + 1) {
                last |= r;
                continue;
            }
        }
        glyphs.push_back(r);
    }
    for (const cv::Rect& r : glyphs) {
        if (!line.words.empty() && r.x - (line.words.back().back().x + line.words.back().back().width) <= WORD_GAP) {
            line.words.back().push_back(r);
        } else {
            line.words.push_back({r});
        }
    }
    return line;
}

// Where a word's lettering ends: without a last glyph much shorter than the
// lettering - the small triangle 5.0 sets after the figure it points at. On
// the recording of 17 November 2026 it stands 8 to 9 units tall against the
// numerals' 13, 6 to 7 wide, its left 8 to 9 units after the figure on the
// Prospector and the MOLE, and on the Golem (larger numerals) 2 to 6 - near
// enough there to join the figure's word. A dot never ends a figure.
int textRight(const Line& line, size_t word) {
    const std::vector<cv::Rect>& w = line.words[word];
    const int tall = line.bottom - line.top;
    if (w.size() >= 2 && tall > 0 && w.back().height < 0.75 * tall) return w[w.size() - 2].x + w[w.size() - 2].width;
    return line.right(word);
}

// The word of a line whose lettering ends at `end` (in the line's units), up
// to `before` short of it or `after` past it; -1 for none. `whole`: the
// word's own end, with whatever short glyph it ends in.
int wordEndingAt(const Line& line, double end, double before = 3.5, double after = 3.5, bool whole = false) {
    for (int w = (int)line.words.size() - 1; w >= 0; w--) {
        const int right = whole ? line.right((size_t)w) : textRight(line, (size_t)w);
        if (right >= end - before && right <= end + after) return w;
        if (right < end - before) break;
    }
    return -1;
}

// The glyphs the reader knows: GLYPH_H tall and as wide as the glyph with the
// space before it, the glyph against the right edge
struct Known {
    char c;
    cv::Mat cell;    // CV_32F, size 1
};
const std::vector<Known>& knownGlyphs() {
    static const std::vector<Known> known = [] {
        std::vector<Known> out;
        // For the bench: the glyphs from a file instead (SCMINER_FIVE_SHAPES),
        // a line each: glyph width height and the values, row by row
        if (const char* from = DEV_ENV("SCMINER_FIVE_SHAPES")) {
            std::ifstream in(from);
            std::string glyph;
            int w = 0, h = 0;
            while (in >> glyph >> w >> h) {
                cv::Mat cell(h, w, CV_32F);
                for (int k = 0; k < w * h; k++) in >> cell.at<float>(k / w, k % w);
                if (in && h == GLYPH_H && w >= 2 && glyph.size() == 1) out.push_back({glyph[0], cell});
            }
            std::cerr << "[five] " << out.size() << " glyphs from " << from << std::endl;
            return out;
        }
        for (int i = 0; i < FIVE_SHAPE_COUNT; i++) {
            const FiveShape& s = FIVE_SHAPES[i];
            if (s.glyph == 'L' || s.height != GLYPH_H || s.width < 2) continue;
            out.push_back({s.glyph, cv::Mat(s.height, s.width, CV_32F, const_cast<float*>(s.grey)).clone()});
        }
        return out;
    }();
    return known;
}

// How alike two glyphs' shapes are as the matching sees them: b's best score
// on a clean cut of a - a's shape on blank ground, its right edge where the
// place ends - over the shifts the matching allows there (slackLeft to the
// left, slackRight to the right, a pixel up or down). Taken at one alignment,
// right edges together, the shifts raised the other glyph's score and not
// its likeness: a clean cut of a 6 stood (1 - shifted) / (2 (1 - aligned))
// from halfway to an 8, under the 0.5 every clean cut stands now, and on the
// app's pictures of 17 November 2026 the figures' margins came to 0.06-0.14
// in the median. Worked out once for every pair and slack up to 3.
constexpr int MOST_SLACK = 3;
double shiftedLikeness(const cv::Mat& a, const cv::Mat& b, int slackLeft, int slackRight) {
    const int right = (std::max)(a.cols, b.cols + slackLeft);
    double ground = 0;
    cv::minMaxLoc(a, &ground);
    cv::Mat clean(GLYPH_H + 2, right + slackRight, CV_32F, cv::Scalar(ground));
    a.copyTo(clean(cv::Rect(right - a.cols, 1, a.cols, GLYPH_H)));
    cv::Mat result;
    cv::matchTemplate(clean(cv::Rect(right - b.cols - slackLeft, 0, b.cols + slackLeft + slackRight, GLYPH_H + 2)), b,
                      result, cv::TM_CCOEFF_NORMED);
    double best = 0;
    cv::minMaxLoc(result, nullptr, &best);
    return best;
}
double likeness(const Known& a, const Known& b, int slackLeft, int slackRight) {
    const std::vector<Known>& known = knownGlyphs();
    const size_t n = known.size();
    static const std::vector<double> table = [&known, n] {
        std::vector<double> t((MOST_SLACK + 1) * (MOST_SLACK + 1) * n * n, 1.0);
        for (int l = 0; l <= MOST_SLACK; l++) {
            for (int r = 0; r <= MOST_SLACK; r++) {
                for (size_t i = 0; i < n; i++) {
                    for (size_t j = 0; j < n; j++) {
                        t[((size_t)(l * (MOST_SLACK + 1) + r) * n + i) * n + j] =
                            shiftedLikeness(known[i].cell, known[j].cell, l, r);
                    }
                }
            }
        }
        return t;
    }();
    const size_t i = (size_t)(&a - known.data()), j = (size_t)(&b - known.data());
    if (slackLeft < 0 || slackRight < 0 || slackLeft > MOST_SLACK || slackRight > MOST_SLACK || i >= n || j >= n) {
        return shiftedLikeness(a.cell, b.cell, (std::max)(slackLeft, 0), (std::max)(slackRight, 0));
    }
    return table[((size_t)(slackLeft * (MOST_SLACK + 1) + slackRight) * n + i) * n + j];
}

// A figure's format from its right end: slots of the glyphs allowed there,
// each so many times
struct Slot {
    const char* glyphs;
    int least, most;
};
using Format = std::vector<Slot>;
const char* const DIGITS = "0123456789";
const Format WHOLE{{DIGITS, 1, 7}};
const Format QUALITY{{DIGITS, 1, 4}};
const Format PERCENT{{"%", 1, 1}, {DIGITS, 1, 3}};
const Format DELTA{{"%", 1, 1}, {DIGITS, 1, 3}, {"+-", 1, 1}};
const Format TWO_PLACES{{DIGITS, 2, 2}, {".", 1, 1}, {DIGITS, 1, 5}};
const Format VOLUME{{"m", 0, 1}, {DIGITS, 2, 2}, {".", 1, 1}, {DIGITS, 1, 3}};
const Format SHARE{{"%", 1, 1}, {DIGITS, 2, 2}, {".", 1, 1}, {DIGITS, 1, 3}};
const Format SCU_WORD{{"U", 1, 1}, {"C", 1, 1}, {"S", 1, 1}};

struct Reading {
    std::string text;
    bool sure = false;
    double least = 1;        // the worst glyph's match
    double margin = 0.5;     // ...and how far the least sure glyph stands from halfway to another
    double zeroEight = 9;    // ...and how far the zero/eight test held at its closest (countersOf), 9 for none
    int left = 0;            // where the figure begins, in the line
    bool cut = false;        // it ended at its leftmost place with ink still going on
    std::vector<cv::Rect> boxes;   // each glyph's cell, in the line
    std::vector<FivePlace> places; // ...and every glyph allowed there, how well it matched (FiveSteadier)
    std::vector<cv::Mat> cells;    // ...and the ink round each glyph (cellAt)
};

// The ink round a place's glyph: GLYPH_CELL_W wide ending where the glyph
// ends, GLYPH_H tall from where it matched, and GLYPH_CELL_BORDER more on
// every side; nothing where the line ends
cv::Mat cellAt(const cv::Mat& ink, const cv::Rect& box) {
    const cv::Rect r(box.x + box.width - GLYPH_CELL_W - GLYPH_CELL_BORDER, box.y - GLYPH_CELL_BORDER,
                     GLYPH_CELL_W + 2 * GLYPH_CELL_BORDER, GLYPH_H + 2 * GLYPH_CELL_BORDER);
    cv::Mat cell(r.size(), CV_32F, cv::Scalar(0));
    const cv::Rect in = r & cv::Rect(0, 0, ink.cols, ink.rows);
    if (in.area() > 0) ink(in).copyTo(cell(in - r.tl()));
    return cell;
}

// The slashed zero against the eight, where the glyph was found: how dark the
// lighter of its two counters is, against the glyph's own range. An eight
// shows both counters dark, one over its waist and one under it; the zero's
// slash cuts its counter in two, and at this size the glow fills at least one
// half. Its waist does not tell them apart: the outer columns at mid-height
// hold 1.00 of their ink above and below in eights and 1.01 in zeros. On the
// recording of 15 November 2026: eights 0.53 in the median and nine in ten
// under 0.65, zeros 0.83 and three in four over 0.72, and the five eights
// misread as zeros that were checked by eye 0.58 to 0.72.
double countersOf(const cv::Mat& ink, const cv::Rect& box) {
    const int w = 9;   // a numeral's advance
    const cv::Rect r(box.x + box.width - w, box.y, w, GLYPH_H);
    if (box.width < w || (r & cv::Rect(0, 0, ink.cols, ink.rows)) != r) return 0.7;
    const cv::Mat cell = ink(r);
    double lo = 0, hi = 0;
    cv::minMaxLoc(cell, &lo, &hi);
    if (hi - lo < 1e-6) return 0.7;
    double upper = 0, lower = 0;
    cv::minMaxLoc(cell(cv::Rect(2, 4, 4, 3)), &upper);
    cv::minMaxLoc(cell(cv::Rect(2, 8, 5, 4)), &lower);
    return ((std::max)(upper, lower) - lo) / (hi - lo);
}
constexpr double ZERO_COUNTERS = 0.80;    // a zero from here up
constexpr double EIGHT_COUNTERS = 0.65;   // an eight to here
// A tone-mapped frame (an HDR desktop, the app's own picture: see
// setPanelToneMapped) shows the zeros' counters darker. At the truth's
// places on the app's 55 pictures of 17 November 2026: zeros 0.79 in the
// median (113), eights 0.51 (156) and 0.76 at the most; on the recording of
// the same day zeros 0.84 (312), eights 0.56 (124) and up to 0.84. There a
// zero counts from 0.77 up, over every eight the app's pictures showed. The
// eights keep their limit: the app's zeros reach down to 0.22, and a limit
// under all of them would leave hardly an eight.
constexpr double ZERO_COUNTERS_TONE_MAPPED = 0.77;
double zeroCounters() {
    return panelToneMapped() ? ZERO_COUNTERS_TONE_MAPPED : ZERO_COUNTERS;
}

// Whether a text read backwards fills its format: every slot at least as
// often as it must be, none more often than it may
bool fills(const std::string& backwards, const Format& format) {
    if (backwards.empty()) return false;
    size_t k = 0;
    int had = 0;
    for (char c : backwards) {
        while (k < format.size() && !(std::strchr(format[k].glyphs, c) && had < format[k].most)) {
            if (had < format[k].least) return false;
            k++;
            had = 0;
        }
        if (k == format.size()) return false;
        had++;
    }
    if (had < format[k].least) return false;
    for (size_t j = k + 1; j < format.size(); j++) {
        if (format[j].least > 0) return false;
    }
    return true;
}

// A figure read from its right end, glyph by glyph: at each place every glyph
// its format allows there is matched a pixel or two either way and the best
// taken. It ends where the format is whole and no ink follows, or where the
// next glyph would begin left of `leftmost` - and then it is not sure: the
// ink runs on, and what it is was not read. `right` is where its last glyph
// ends in the line.
Reading slide(const Line& line, int right, const Format& format, int firstSlack, double sureScore, double sureMargin,
              int leftmost = -100000) {
    Reading out;
    if (line.ink.empty() || line.top < 0 || knownGlyphs().empty()) return out;
    const int baseTop = line.top - GLYPH_ABOVE;
    size_t slot = 0;
    int inSlot = 0;
    int x = right;
    bool first = true;
    std::string backwards;
    auto blankBefore = [&](int at) {
        const cv::Rect r =
            cv::Rect(at - 5, line.top, 4, line.bottom - line.top) & cv::Rect(0, 0, line.ink.cols, line.ink.rows);
        if (r.width <= 0 || r.height <= 0) return true;
        double most = 0;
        cv::minMaxLoc(line.ink(r), nullptr, &most);
        return most < 0.3 * line.most;
    };
    for (int guard = 0; guard < 16; guard++) {
        // what may stand here: more of this slot, or of the slots after it
        // as far as the first that must have one
        std::string allowed;
        bool mayEnd = true;
        for (size_t k = slot; k < format.size(); k++) {
            const int had = k == slot ? inSlot : 0;
            if (had < format[k].most) allowed += format[k].glyphs;
            if (had < format[k].least) {
                mayEnd = false;
                break;
            }
        }
        if (allowed.empty()) break;
        if (mayEnd && !first && blankBefore(x)) break;
        double best = -2;
        char bestC = 0;
        cv::Rect bestBox;
        std::vector<std::pair<const Known*, double>> tried;
        const int slackLeft = first ? firstSlack : 2, slackRight = first ? firstSlack : 1;
        // every shape of every glyph allowed here - a glyph can have several,
        // as the recording and the app's own picture draw it
        const Known* mine = nullptr;
        for (const Known& k : knownGlyphs()) {
            if (allowed.find(k.c) == std::string::npos) continue;
            const cv::Rect window(x - k.cell.cols - slackLeft, baseTop - 1, k.cell.cols + slackLeft + slackRight,
                                  GLYPH_H + 2);
            if ((window & cv::Rect(0, 0, line.ink.cols, line.ink.rows)) != window) continue;
            cv::Mat result;
            cv::matchTemplate(line.ink(window), k.cell, result, cv::TM_CCOEFF_NORMED);
            double score = 0;
            cv::Point at;
            cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
            tried.push_back({&k, score});
            if (score > best) {
                best = score;
                bestC = k.c;
                mine = &k;
                bestBox = cv::Rect(window.x + at.x, window.y + at.y, k.cell.cols, GLYPH_H);
            }
        }
        if (!bestC) break;
        // nothing like a glyph where the format could end: the figure ends
        if (mayEnd && best < 0.5) break;
        // ...and nothing is read left of where the figure can begin. A
        // glyph's likeness there ends the figure unsure: on the MOLE's
        // picture of 17 November 2026 08:54:15 a blurred 44.92% stood 6 left
        // of the list's edge and was read 4.92%, sure.
        if (bestBox.x < leftmost) {
            out.cut = true;
            break;
        }
        // how much nearer its own shape the glyph is than each other glyph's
        for (const auto& [other, score] : tried) {
            if (other->c == bestC) continue;
            const double apart = 2.0 * (1.0 - likeness(*mine, *other, slackLeft, slackRight));
            if (apart > 1e-6) out.margin = (std::min)(out.margin, (best - score) / apart);
        }
        // a zero or an eight where either may stand: their counters say which
        const bool zeroOrEightHere =
            allowed.find('0') != std::string::npos && allowed.find('8') != std::string::npos;
        if ((bestC == '0' || bestC == '8') && zeroOrEightHere) {
            const double c = countersOf(line.ink, bestBox);
            out.zeroEight = (std::min)(out.zeroEight, bestC == '0' ? c - zeroCounters() : EIGHT_COUNTERS - c);
        }
        // ...and every glyph allowed here at its best shape, for reading
        // several looks as one (FiveSteadier)
        {
            FivePlace place;
            std::vector<const Known*> shapes;
            for (const auto& [k, score] : tried) {
                const size_t at = place.glyphs.find(k->c);
                if (at == std::string::npos) {
                    place.glyphs += k->c;
                    place.scores.push_back((float)score);
                    shapes.push_back(k);
                } else if (score > place.scores[at]) {
                    place.scores[at] = (float)score;
                    shapes[at] = k;
                }
            }
            const size_t n = shapes.size();
            place.apart.assign(n * n, 0.0f);
            for (size_t i = 0; i < n; i++) {
                for (size_t j = 0; j < n; j++) {
                    if (i != j) place.apart[i * n + j] = (float)(2.0 * (1.0 - likeness(*shapes[i], *shapes[j], slackLeft, slackRight)));
                }
            }
            if (zeroOrEightHere) place.counters = (float)countersOf(line.ink, bestBox);
            out.places.push_back(std::move(place));
            out.cells.push_back(cellAt(line.ink, bestBox));
        }
        backwards += bestC;
        out.boxes.push_back(bestBox);
        out.least = (std::min)(out.least, best);
        x = bestBox.x;
        first = false;
        while (slot < format.size()) {
            if (std::strchr(format[slot].glyphs, bestC) && inSlot < format[slot].most) {
                inSlot++;
                break;
            }
            slot++;
            inSlot = 0;
        }
    }
    out.text.assign(backwards.rbegin(), backwards.rend());
    std::reverse(out.boxes.begin(), out.boxes.end());
    std::reverse(out.places.begin(), out.places.end());
    std::reverse(out.cells.begin(), out.cells.end());
    out.left = x;
    out.sure = fills(backwards, format) && out.least >= sureScore && out.margin >= sureMargin &&
               out.zeroEight >= 0 && !out.cut;
    return out;
}

// The bench's own record of what was cut: every glyph of every figure with the
// figure's text where it is known (SCMINER_FIVE_HARVEST=<csv>,
// SCMINER_FIVE_TRUTH=<csv of file,ore,mass,resdelta,res,instdelta,inst,scu,list>)
struct Harvest {
    std::ofstream out;
    std::map<std::string, std::vector<std::string>> truth;
    std::string file;   // the frame being read
};
Harvest* harvest() {
    static Harvest* h = []() -> Harvest* {
        const char* to = DEV_ENV("SCMINER_FIVE_HARVEST");
        if (!to) return nullptr;
        Harvest* made = new Harvest;
        made->out.open(to, std::ios::app);
        if (const char* t = DEV_ENV("SCMINER_FIVE_TRUTH")) {
            std::ifstream in(t);
            std::string row;
            std::getline(in, row);
            while (std::getline(in, row)) {
                if (!row.empty() && row.back() == '\r') row.pop_back();
                std::vector<std::string> f;
                std::stringstream ss(row);
                std::string cell;
                while (std::getline(ss, cell, ',')) f.push_back(cell);
                if (!f.empty()) made->truth[f[0]] = f;
            }
        }
        return made;
    }();
    return h;
}

// ...and a picture of the panel with what was cut, four times its size, for
// looking at (SCMINER_FIVE_DRAW=<folder>)
struct Drawing {
    cv::Mat picture;     // the panel's part of the frame
    cv::Point origin;
    std::vector<std::pair<cv::Rect, cv::Scalar>> boxes;
};
Drawing g_drawing;
std::string g_file;      // the frame being read, for the bench
std::string g_listWords; // the list's lines as cut, for the bench (SCMINER_FIVE_WORDS)
FiveLook g_lastLook;     // the last look's figures, sure or not (lastFiveLook)
Drawing* drawing() {
    static const bool on = DEV_ENV("SCMINER_FIVE_DRAW") != nullptr;
    return on && !g_drawing.picture.empty() ? &g_drawing : nullptr;
}
void startDrawing(const cv::Mat& bgr, const cv::Rect& part) {
    g_drawing.picture.release();
    g_drawing.boxes.clear();
    if (!DEV_ENV("SCMINER_FIVE_DRAW")) return;
    const cv::Rect safe = part & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.area() <= 0) return;
    g_drawing.picture = bgr(safe).clone();
    g_drawing.origin = safe.tl();
}
void drawBox(const cv::Rect& r, const cv::Scalar& colour) {
    if (Drawing* d = drawing()) d->boxes.push_back({r - d->origin, colour});
}
void endDrawing() {
    const char* dir = DEV_ENV("SCMINER_FIVE_DRAW");
    if (!dir || g_drawing.picture.empty()) return;
    cv::Mat big;
    cv::resize(g_drawing.picture, big, cv::Size(), 4, 4, cv::INTER_NEAREST);
    for (const auto& [r, colour] : g_drawing.boxes) {
        cv::rectangle(big, cv::Rect(r.x * 4, r.y * 4, r.width * 4, r.height * 4), colour, 1);
    }
    cv::imwrite(std::string(dir) + "/" + (g_file.empty() ? std::string("frame") : g_file) + ".png", big);
    g_drawing.picture.release();
}

std::string truthOf(int column) {
    Harvest* h = harvest();
    if (!h) return "";
    const auto it = h->truth.find(h->file);
    if (it == h->truth.end() || (int)it->second.size() <= column) return "";
    return it->second[(size_t)column];
}

// The bench's harvest by the truth: a figure's glyphs placed from its right
// end one by one, each where its own shape matches best a pixel or two
// either way. The reading is not asked, so a glyph the shapes misread is cut
// where it stands. One line per glyph: file,field,index,glyph,score,right,
// top, then its cell, CELL_W wide ending where the glyph ends and GLYPH_H
// tall from where it matched.
void harvestForced(const char* field, const Line& line, int right, const std::string& truth, int firstSlack) {
    Harvest* h = harvest();
    if (!h || truth.empty() || line.ink.empty() || line.top < 0) return;
    const int baseTop = line.top - GLYPH_ABOVE;
    std::vector<std::pair<cv::Rect, double>> placed(truth.size());
    int x = right;
    for (size_t i = truth.size(); i-- > 0;) {
        const bool first = i + 1 == truth.size();
        const int slackLeft = first ? firstSlack : 2, slackRight = first ? firstSlack : 1;
        double best = -2;
        cv::Rect bestBox;
        for (const Known& k : knownGlyphs()) {
            if (k.c != truth[i]) continue;
            const cv::Rect window(x - k.cell.cols - slackLeft, baseTop - 1, k.cell.cols + slackLeft + slackRight,
                                  GLYPH_H + 2);
            if ((window & cv::Rect(0, 0, line.ink.cols, line.ink.rows)) != window) continue;
            cv::Mat result;
            cv::matchTemplate(line.ink(window), k.cell, result, cv::TM_CCOEFF_NORMED);
            double score = 0;
            cv::Point at;
            cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
            if (score > best) {
                best = score;
                bestBox = cv::Rect(window.x + at.x, window.y + at.y, k.cell.cols, GLYPH_H);
            }
        }
        if (best < -1) return;   // no shape for it, or off the line
        placed[i] = {bestBox, best};
        x = bestBox.x;
    }
    for (size_t i = 0; i < truth.size(); i++) {
        const cv::Rect& b = placed[i].first;
        const cv::Rect cell(b.x + b.width - CELL_W, b.y, CELL_W, GLYPH_H);
        if ((cell & cv::Rect(0, 0, line.ink.cols, line.ink.rows)) != cell) continue;
        h->out << h->file << "," << field << "," << i << "," << truth[i] << "," << placed[i].second << ","
               << b.x + b.width << "," << b.y - line.top;
        for (int k = 0; k < CELL_W * GLYPH_H; k++) h->out << "," << line.ink(cell).at<float>(k / CELL_W, k % CELL_W);
        h->out << "\n";
    }
    h->out << std::flush;
}

// A figure as read, drawn: green where sure
void drawRead(const Line& line, const Reading& read) {
    for (const cv::Rect& b : read.boxes) drawBox(line.inFrame(b), read.sure ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 0, 255));
}

// For the bench: every glyph cell of a figure as the matcher saw it, for
// learning the glyphs from (SCMINER_FIVE_CELLS=<csv>, appended). One line a
// place: file, figure, place from the left, tone mapped, the figure's text,
// the glyphs allowed there, the words before the figure, the matcher's best
// three glyphs with their scores, then the cell (cellAt) row by row.
void writeCells(const char* field, const Reading& read, int words) {
    const char* to = DEV_ENV("SCMINER_FIVE_CELLS");
    if (!to) return;
    static std::ofstream out(to, std::ios::app);
    for (size_t i = 0; i < read.places.size() && i < read.cells.size(); i++) {
        const FivePlace& p = read.places[i];
        std::vector<size_t> order(p.glyphs.size());
        for (size_t k = 0; k < order.size(); k++) order[k] = k;
        std::sort(order.begin(), order.end(), [&p](size_t a, size_t b) { return p.scores[a] > p.scores[b]; });
        out << g_file << "," << field << "," << i << "," << (panelToneMapped() ? 1 : 0) << "," << read.text << ","
            << p.glyphs << "," << words;
        for (size_t k = 0; k < 3; k++) {
            if (k < order.size()) out << "," << p.glyphs[order[k]] << "," << p.scores[order[k]];
            else out << ",,";
        }
        const cv::Mat& cell = read.cells[i];
        char value[24];
        for (int k = 0; k < cell.rows * cell.cols; k++) {
            std::snprintf(value, sizeof(value), ",%.1f", cell.at<float>(k / cell.cols, k % cell.cols));
            out << value;
        }
        out << "\n";
    }
    out << std::flush;
}

// How well a text fits a figure's glyphs, placed from its right end one by
// one as the harvest places them: the worst glyph's match, -1 where a glyph
// has no shape or falls off the line
double fitOf(const Line& line, int right, const std::string& text) {
    if (line.ink.empty() || line.top < 0 || text.empty()) return -1;
    const int baseTop = line.top - GLYPH_ABOVE;
    int x = right;
    double worst = 1;
    for (size_t i = text.size(); i-- > 0;) {
        const bool first = i + 1 == text.size();
        const int slackLeft = 2, slackRight = first ? 2 : 1;
        double best = -2;
        int at = x;
        for (const Known& k : knownGlyphs()) {
            if (k.c != text[i]) continue;
            const cv::Rect window(x - k.cell.cols - slackLeft, baseTop - 1, k.cell.cols + slackLeft + slackRight,
                                  GLYPH_H + 2);
            if ((window & cv::Rect(0, 0, line.ink.cols, line.ink.rows)) != window) continue;
            cv::Mat result;
            cv::matchTemplate(line.ink(window), k.cell, result, cv::TM_CCOEFF_NORMED);
            double score = 0;
            cv::Point p;
            cv::minMaxLoc(result, nullptr, &score, nullptr, &p);
            if (score > best) {
                best = score;
                at = window.x + p.x;
            }
        }
        if (best < -1) return -1;
        worst = (std::min)(worst, best);
        x = at;
    }
    return worst;
}

// Whether a figure is written in green (Positive, 64,224,49; about
// 207,254,117 in the recordings): its brightest pixels well greener than red
// and blue. White writing has the three alike.
bool greenOf(const cv::Mat& bgr, const cv::Rect& word) {
    const cv::Rect r = word & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (r.area() <= 0) return false;
    std::vector<cv::Vec3b> px;
    for (int y = r.y; y < r.y + r.height; y++) {
        for (int x = r.x; x < r.x + r.width; x++) px.push_back(bgr.at<cv::Vec3b>(y, x));
    }
    std::sort(px.begin(), px.end(), [](const cv::Vec3b& a, const cv::Vec3b& b) {
        return (std::max)({a[0], a[1], a[2]}) > (std::max)({b[0], b[1], b[2]});
    });
    const size_t n = (std::max)((size_t)1, px.size() * 3 / 10);
    double b = 0, g = 0, red = 0;
    for (size_t i = 0; i < n; i++) {
        b += px[i][0];
        g += px[i][1];
        red += px[i][2];
    }
    return (g - (std::max)(red, b)) / (double)n > 25.0;
}

double envOr(const char* name, double fallback) {
    const char* set = DEV_ENV(name);
    return set ? std::atof(set) : fallback;
}

// For the bench: a line's lettering top and bottom and its words, in units
// from the labels' left edge (SCMINER_FIVE_WORDS)
std::string wordsOf(const char* name, const Line& line, double labelsX, double s) {
    if (!DEV_ENV("SCMINER_FIVE_WORDS")) return "";
    char text[64];
    std::snprintf(text, sizeof(text), "; %s %d-%d", name, line.top, line.bottom);
    std::string out = text;
    for (size_t w = 0; w < line.words.size(); w++) {
        std::snprintf(text, sizeof(text), " %.1f-%.1f", (line.origin.x + line.left(w) * line.s - labelsX) / s,
                      (line.origin.x + line.right(w) * line.s - labelsX) / s);
        out += text;
    }
    return out;
}

}  // namespace

bool fiveWhole(const std::string& text, float& value) {
    if (text.empty() || text.size() > 7) return false;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
    }
    if (text.size() > 1 && text[0] == '0') return false;
    value = (float)std::atof(text.c_str());
    return true;
}

bool fivePercent(const std::string& text, float& value) {
    if (text.size() < 2 || text.back() != '%') return false;
    float v = 0;
    if (!fiveWhole(text.substr(0, text.size() - 1), v) || v > 100) return false;
    value = v;
    return true;
}

bool fiveDelta(const std::string& text, float& value) {
    if (text.size() < 3 || (text[0] != '+' && text[0] != '-')) return false;
    float v = 0;
    if (!fivePercent(text.substr(1), v)) return false;
    value = text[0] == '-' ? -v : v;
    return true;
}

bool fiveTwoPlaces(const std::string& text, float& value) {
    const size_t stop = text.find('.');
    if (stop == std::string::npos || stop == 0 || stop + 3 != text.size()) return false;
    float whole = 0;
    if (!fiveWhole(text.substr(0, stop), whole)) return false;
    for (size_t i = stop + 1; i < text.size(); i++) {
        if (text[i] < '0' || text[i] > '9') return false;
    }
    value = whole + (float)std::atoi(text.substr(stop + 1).c_str()) / 100.0f;
    return true;
}

bool fiveVolume(const std::string& text, float& scu) {
    if (!text.empty() && text.back() == 'm') {
        float milli = 0;
        if (!fiveTwoPlaces(text.substr(0, text.size() - 1), milli) || milli >= 1000.0f) return false;
        scu = milli / 1000.0f;
        return true;
    }
    return fiveTwoPlaces(text, scu);
}

bool fiveShare(const std::string& text, float& value) {
    if (text.size() < 5 || text.back() != '%') return false;
    float v = 0;
    if (!fiveTwoPlaces(text.substr(0, text.size() - 1), v) || v <= 0 || v > 100) return false;
    value = v;
    return true;
}

void fiveHarvestFile(const std::string& file) {
    g_file = file;
    if (Harvest* h = harvest()) h->file = file;
}

namespace {
// fiveLineFigure, and what stands in front of the figure and its modifier
// in the row's text (its letters made numerals as the figure's are)
bool lineFigure(const std::string& line, FiveRow row, std::string& value, std::string& modifier, std::string* before) {
    value.clear();
    modifier.clear();
    if (before) before->clear();
    // the full-width signs and dashes such a reader's alphabet has, as ASCII
    std::string t = line;
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x85", '%'}, {"\xEF\xBC\x8E", '.'},
                                      {"\xEF\xBC\x8C", ','}, {"\xEF\xBC\x8B", '+'}, {"\xEF\xBC\x8D", '-'},
                                      {"\xE2\x80\x94", '-'}, {"\xE2\x80\x93", '-'}, {"\xE3\x80\x82", '.'}}) {
        for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::strlen(wide), 1, plain);
    }
    for (char& c : t) {
        if (c == 'o' || c == 'O' || c == '@') c = '0';
        else if (c == 'l' || c == 'I' || c == '|') c = '1';
        else if (c == 'B') c = '8';
    }
    static const std::regex mass("([0-9]{1,7}) *$");
    static const std::regex res("(?:([+-][0-9]{1,3}%) *)?([0-9]{1,3}%) *$");
    static const std::regex inst("(?:([+-][0-9]{1,3}%) *)?([0-9]{1,5}\\.[0-9][0-9]) *$");
    static const std::regex volume("([0-9]{1,3}\\.[0-9][0-9])(m?) *SCU *$", std::regex::icase);
    std::smatch m;
    switch (row) {
        case FiveRow::MASS:
            if (!std::regex_search(t, m, mass)) return false;
            value = m[1].str();
            break;
        case FiveRow::RES:
        case FiveRow::INST:
            if (!std::regex_search(t, m, row == FiveRow::RES ? res : inst)) return false;
            value = m[2].str();
            modifier = m[1].matched ? m[1].str() : std::string();
            break;
        case FiveRow::VOLUME:
            if (!std::regex_search(t, m, volume)) return false;
            value = m[1].str() + m[2].str();
            break;
        default:
            return false;
    }
    if (before) *before = t.substr(0, (size_t)m.position(0));
    return true;
}

// The numerals and per cent sign of a modifier whose sign the row's text
// dropped ("35%145.70" for -35% 145.70): an unsigned "35%" right before the
// figure, where the row reads no signed modifier; empty otherwise
std::string unsignedModifier(const std::string& line, FiveRow row) {
    std::string value, modifier, before;
    if ((row != FiveRow::RES && row != FiveRow::INST) || !lineFigure(line, row, value, modifier, &before) ||
        !modifier.empty())
        return std::string();
    static const std::regex digits("(?:^|[^+0-9-])([0-9]{1,3}%) *$");
    std::smatch m;
    return std::regex_search(before, m, digits) ? m[1].str() : std::string();
}

// lineFigure, and where the row ends in one character more that is no
// numeral - a speck or the turret's marker after the figure ("4359.",
// "4314<", "12.03<") - the figure before it; the resistance's per cent sign
// is no such character
bool lineFigureTail(const std::string& line, FiveRow row, std::string& value, std::string& modifier, std::string* before) {
    if (lineFigure(line, row, value, modifier, before)) return true;
    std::string t = line;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t.empty()) return false;
    size_t at = t.size() - 1;
    while (at > 0 && (static_cast<unsigned char>(t[at]) & 0xC0) == 0x80) at--;
    const std::string last = t.substr(at);
    if (last.size() == 1) {
        // a numeral, as lineFigure reads them, is part of the figure
        if ((last[0] >= '0' && last[0] <= '9') || std::strchr("oO@lI|B", last[0])) return false;
        if (row == FiveRow::RES && last[0] == '%') return false;
    } else if (row == FiveRow::RES && last == "\xEF\xBC\x85") {
        return false;
    }
    t.erase(at);
    return lineFigure(t, row, value, modifier, before);
}

// The volume as lineFigure reads it, and where the line reads the U of
// SCU as a 0 or an O (" 30.20 sc0")
bool lineVolumeLoose(const std::string& line, std::string& value) {
    std::string modifier;
    if (lineFigure(line, FiveRow::VOLUME, value, modifier, nullptr)) return true;
    std::string t = line;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t.size() < 3) return false;
    const char s = t[t.size() - 3], c = t[t.size() - 2];
    if ((s != 'S' && s != 's') || (c != 'C' && c != 'c') || !std::strchr("0oO@", t.back())) return false;
    t.back() = 'U';
    return lineFigure(t, FiveRow::VOLUME, value, modifier, nullptr);
}

// The modifier in front of the figure, specks between them or not
// ("-34%.4.10", "-34% . 4.10"): the row's own, else the last signed one
// before the figure; empty for none
std::string signedModifier(const std::string& line, FiveRow row) {
    std::string value, modifier, before;
    if ((row != FiveRow::RES && row != FiveRow::INST) || !lineFigure(line, row, value, modifier, &before))
        return std::string();
    if (!modifier.empty()) return modifier;
    static const std::regex sign("[+-][0-9]{1,3}%");
    std::string last;
    for (std::sregex_iterator it(before.begin(), before.end(), sign), end; it != end; ++it) last = it->str();
    return last;
}
}  // namespace

bool fiveLineFigure(const std::string& line, FiveRow row, std::string& value, std::string& modifier) {
    return lineFigure(line, row, value, modifier, nullptr);
}

int fiveLineWords(const std::string& line, FiveRow row, const std::string& figure, std::string& modifier) {
    std::string value, before;
    if ((row != FiveRow::RES && row != FiveRow::INST) || !lineFigure(line, row, value, modifier, &before)) {
        modifier.clear();
        return -1;
    }
    if (figure.empty() || value.size() != figure.size()) {
        modifier.clear();
        return -1;
    }
    if (!modifier.empty()) return 1;
    return before.find_first_of("0123456789%+-") == std::string::npos ? 0 : -1;
}

bool fiveListByLine(const std::string& line, float& share, std::string& ore) {
    share = 0;
    ore.clear();
    std::string t = line;
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x85", '%'}, {"\xEF\xBC\x8E", '.'},
                                      {"\xEF\xBC\x8C", ','}, {"\xE3\x80\x82", '.'}}) {
        for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::strlen(wide), 1, plain);
    }
    // the share at the line's start - a speck or two may stand before it -
    // with its two places and its per cent sign, then the name and the quality
    static const std::regex row("^ *[^0-9]{0,3}?([0-9]{1,3})[.,]([0-9]{2}) *% *(.*?) *$");
    std::smatch m;
    if (!std::regex_search(t, m, row)) return false;
    const std::string rest = m[3].str();
    std::string letters;
    for (char c : rest) {
        const char up = (char)std::toupper((unsigned char)c);
        if (up >= 'A' && up <= 'Z') letters += up;
    }
    if (letters.find("NERT") != std::string::npos || letters.find("MATER") != std::string::npos)
        ore = "Inert";
    else
        ore = snapOreName(rest);
    if (ore.empty()) return false;
    share = (float)std::atof((m[1].str() + "." + m[2].str()).c_str());
    return true;
}

int fiveMassFits(float mass, float scu, const std::vector<std::pair<float, std::string>>& list) {
    if (mass <= 0 || scu <= 0 || list.empty()) return -1;
    // the ores whose density the sources disagree on (scmdb's 5.0 export,
    // Bedrock's measured 4.10 values): on the bank of 15 November 2026 gold
    // and savrilium rocks weigh 2.2 to 2.4 per cent more than the table says,
    // every iron, torite, ice and inert rock of 17 November within 0.1
    static const char* doubtful[] = {"Gold", "Savrilium", "Bexalite", "Borase", "Aslarite", "Tin", "Quartz", "Silicon"};
    double sum = 0, density = 0;
    bool wide = false, exact = true;
    for (const auto& [share, ore] : list) {
        const double d = ore == "Inert" ? 1.0 : oreDensity(ore);
        if (d <= 0) return -1;
        sum += share;
        density += share / 100.0 * d;
        for (const char* o : doubtful) wide = wide || ore == o;
        exact = exact && d == 1.0;
    }
    // each share is cut after its second place: 100 less a hundredth a line, to 100
    if (!(sum > 100.0 - 0.01 * (double)list.size() - 0.006 && sum < 100.006) || density <= 0) return -1;
    // Ice and the inert rest weigh exactly one unit a unit of volume: a rock
    // of nothing else weighs its volume to the kilogram and the volume's last
    // place (the shares' own sum taken as the whole), not to 0.3 per cent. At
    // the app's look times the Golem's mass of a rock of ice was read 5648
    // for 5646 kg at 39.52 SCU on one look by both readers - 0.04 per cent
    // off; every rock of ice and inert of the truth fits to the rounding
    // (NOTES_five_glyph, round 11)
    if (exact) density /= sum / 100.0;
    const double slack = (exact ? 0.0001 : wide ? 0.03 : 0.003) + 0.5 / (std::max)(1.0, (double)mass) +
                         0.005 / (std::max)(0.01, (double)scu);
    for (const RockModel* model : {&ROCKS_USUAL, &ROCKS_V5}) {
        if (std::fabs(mass / (scu * density * model->kgPerScuAtDensityOne) - 1.0) <= slack) return 1;
    }
    return 0;
}

bool readPanelFive(const cv::Mat& frame, ScanPanel& panel, TextLineReader* lines, FiveLook* look) {
    g_lastLook = FiveLook();
    if (look) *look = FiveLook();
    if (frame.empty() || columnShape().empty()) return false;
    const cv::Mat bgr = bgrOf(frame);
    const double screen = frame.rows / 1440.0;
    const cv::Rect band = bandOf(frame.size());
    const cv::Rect turretBand = turretBandOf(frame.size());
    const cv::Mat ink = [&] {
        cv::Mat all = cv::Mat::zeros(bgr.size(), CV_32F);
        if (turretBand.area() > 0) inkOf(bgr(turretBand), screen).copyTo(all(turretBand));
        inkOf(bgr(band), screen).copyTo(all(band));
        return all;
    }();
    std::vector<double> scales;
    for (double f = 0.78; f <= 1.27; f += 0.06) scales.push_back(screen * f);
    // the panel beside the reticle, or the MOLE turret's row under it. The
    // turret's labels must match well: on the 3,600 frames of 15 November
    // 2026 (a Prospector, no turret) the row under the reticle matched them
    // at 0.30 to 0.67, the turret's own at 0.82 and 0.85 (17 November 2026)
    static const double turretBar = envOr("SCMINER_FIVE_TURRET_BAR", 0.75);
    const Column beside = findColumn(ink, band, scales);
    const Column underneath = findColumn(ink, turretBand, scales);
    // where the labels stand says the layout (layoutOf): a column in the
    // turret's row is one only at the turret's bar, whichever part found it
    auto fits = [&](const Column& c) { return !turretRow(c.labels, frame.size()) || c.score >= turretBar; };
    const Column column = fits(underneath) && (!fits(beside) || underneath.score > beside.score) ? underneath : beside;
    static const double bar = envOr("SCMINER_FIVE_BAR", 0.5);
    char note[320];
    std::snprintf(note, sizeof(note), "five: column %.2f at %d,%d x%.3f%s", column.score, column.labels.x, column.labels.y,
                  column.scale, turretRow(column.labels, frame.size()) ? " turret" : "");
    panel.note = note;
    if (column.score < bar || !fits(column)) return false;
    const double s = column.scale;
    const int L = column.labels.x, T = column.labels.y;
    const Layout& lay = layoutOf(column.labels, frame.size());
    auto X = [&](double u) { return (int)std::lround(L + u * s); };
    auto Y = [&](double u) { return (int)std::lround(T + u * s); };
    // a line of the panel at its place, from `from` to `to` right of the labels
    auto lineOf = [&](double top, double from, double to) {
        return lineAt(ink, cv::Rect(cv::Point(X(from), Y(top - 4)), cv::Point(X(to), Y(top + CAP + 4))), s, 12.0);
    };
    // the word of a line that ends at `end` right of the labels; -1 for none
    auto endingAt = [&](const Line& line, double end) { return wordEndingAt(line, line.unit(X(end))); };
    // A 5.0 panel, not 4.10's with the same labels: 4.10 writes its figures
    // after the labels, 5.0 at the panel's right edge, and there a word ends
    // on the MASS line - or the column is 5.0's beyond doubt, and the
    // panel is one whose mass is lost to the ground behind it. Here the
    // word's own end counts, a short last glyph and all: on the 3,600
    // frames of 15 November 2026, measured by its lettering alone
    // (textRight), 599 of the 694 with a panel passed and 81 of the 2,906
    // without one; by the word's own end 592 and 70 (the reader before 17
    // November 2026: 592 and 73).
    static const double sureColumn = envOr("SCMINER_FIVE_SURE_COLUMN", 0.85);
    const Line massLine = lineOf(0, 60, lay.figuresEnd + 8);
    if (wordEndingAt(massLine, massLine.unit(X(lay.figuresEnd)), 3.5, 3.5, true) < 0 && column.score < sureColumn) {
        panel.note += "; nothing at the right edge";
        return false;
    }
    startDrawing(bgr, cv::Rect(cv::Point(X(-10), Y((std::min)(-55.0, lay.volumeTop - 10))),
                               cv::Point(X(lay.listLeft + lay.scuEnd + 15), Y(lay.listTop + 6 * lay.listPitch))));
    drawBox(cv::Rect(L, T, (int)std::lround(95 * s), (int)std::lround((2 * ROW_PITCH + CAP) * s)), cv::Scalar(255, 255, 0));
    // the label column as found, at size 1, for averaging into its shape
    if (Harvest* h = harvest()) {
        const cv::Rect cut((int)std::lround(L - COLUMN_INSET * s), (int)std::lround(T - COLUMN_INSET * s),
                           (int)std::lround(COLUMN_W * s), (int)std::lround(COLUMN_H * s));
        if ((cut & cv::Rect(0, 0, ink.cols, ink.rows)) == cut) {
            cv::Mat one;
            cv::resize(ink(cut), one, cv::Size(COLUMN_W, COLUMN_H), 0, 0, cv::INTER_AREA);
            h->out << h->file << ",column,0,L," << column.score << "," << s;
            for (int k = 0; k < COLUMN_W * COLUMN_H; k++) h->out << "," << one.at<float>(k / COLUMN_W, k % COLUMN_W);
            h->out << "\n";
        }
    }

    // A glyph is taken where it matches at 0.80 or better and stands 0.3 of
    // the way from halfway to the likeliest other glyph: at 0.2 a slashed
    // zero passed for an 8 twice on the recording of 15 November 2026
    // (0.82 read 0.02, 20.38 read 28.38), at 0.3 nothing checked by eye did.
    static const double sureScore = envOr("SCMINER_FIVE_SCORE", 0.80);
    static const double sureMargin = envOr("SCMINER_FIVE_MARGIN", 0.3);
    struct Figure {
        Reading read;
        int word = -1;
    };
    auto figure = [&](const Line& line, double end, const Format& format, bool draw = true) {
        Figure f;
        f.word = endingAt(line, end);
        if (f.word < 0) return f;
        f.read = slide(line, textRight(line, (size_t)f.word), format, 2, sureScore, sureMargin);
        if (draw) drawRead(line, f.read);
        return f;
    };
    // The laser's modifier in front of a figure: none where nothing stands
    // left of the figure, read where one word does and ends where modifiers
    // end; anything else leaves the figure unknown, as its own value could
    // not be told. `words` says which for the steadier, sure or not: 0 none,
    // 1 the modifier (read into `seen`), 2 neither can be told.
    auto modifier = [&](const Line& line, const Figure& value, Figure& delta, Figure& seen, int& words) {
        words = -1;
        if (value.word < 0) return false;
        std::vector<int> before;
        for (size_t w = 0; w < line.words.size(); w++) {
            if (line.right(w) <= value.read.left + 1) before.push_back((int)w);
        }
        words = (std::min)((int)before.size(), 2);
        if (before.size() == 1) {
            seen = figure(line, lay.deltaEnd, DELTA, false);
            if (seen.word != before[0]) words = 2;
        }
        if (!value.read.sure) return false;
        if (before.empty()) return true;
        if (before.size() != 1) return false;
        delta = seen;
        if (delta.word >= 0) drawRead(line, delta.read);
        return delta.word == before[0] && delta.read.sure;
    };
    const Line resLine = lineOf(ROW_PITCH, 100, lay.figuresEnd + 8);
    const Line instLine = lineOf(2 * ROW_PITCH, 100, lay.figuresEnd + 8);
    const Figure mass = figure(massLine, lay.figuresEnd, WHOLE);
    const Figure res = figure(resLine, lay.figuresEnd, PERCENT);
    const Figure inst = figure(instLine, lay.figuresEnd, TWO_PLACES);
    Figure resDelta, instDelta, resDeltaSeen, instDeltaSeen;
    int resWords = -1, instWords = -1;
    const bool resOwn = modifier(resLine, res, resDelta, resDeltaSeen, resWords);
    const bool instOwn = modifier(instLine, inst, instDelta, instDeltaSeen, instWords);
    // the volume, left of SCU at the line's end. SCU is the line's last word
    // and can end a little further right than the figures: up to 239 on
    // the Prospector and the MOLE, to 241 on the Golem (17 November 2026)
    Figure volume, scuWord;
    const double volumeEnd = lay.listLeft + lay.scuEnd;
    const Line volumeLine = lineOf(lay.volumeTop, lay.listLeft + lay.volumeFrom, volumeEnd + 8);
    scuWord.word = wordEndingAt(volumeLine, volumeLine.unit(X(volumeEnd)), 3.5, 8.0);
    if (scuWord.word >= 0) {
        scuWord.read = slide(volumeLine, textRight(volumeLine, (size_t)scuWord.word), SCU_WORD, 2, sureScore, sureMargin);
        drawRead(volumeLine, scuWord.read);
        if (scuWord.read.sure && scuWord.read.text == "SCU") {
            // S's shape holds the space before it, so the volume ends where it begins
            volume.read = slide(volumeLine, scuWord.read.left, VOLUME, 3, sureScore, sureMargin);
            volume.word = scuWord.word;
            drawRead(volumeLine, volume.read);
        }
    }
    // the bench's glyph cells, every figure the steadier may take
    // (SCMINER_FIVE_CELLS)
    if (DEV_ENV("SCMINER_FIVE_CELLS")) {
        auto cells = [&](const char* field, const Figure& f, int words) {
            if (f.word >= 0) writeCells(field, f.read, words);
        };
        cells("mass", mass, -1);
        cells("res", res, resWords);
        cells("inst", inst, instWords);
        cells("volume", volume, -1);
        cells("resDelta", resDeltaSeen, resWords);
        cells("instDelta", instDeltaSeen, instWords);
    }
    // Each figure's row cut for the second reader too, on the box the glyph
    // reader found - from the laser's modifier in front of the figure, or
    // the figure, to where its lettering ends - and the volume with its SCU.
    // The steadier reads the rows the rock still needs (FiveSteadier::add)
    // and takes their text where the glyphs' sums cannot tell the round
    // numerals apart. On the app's own pictures of 17 November 2026 (241,
    // HDR, tone mapped) it read 686 of 692 figures right - mass,
    // resistance, instability, volume - where the glyph reader's single
    // look read 359 of 690; of 387 slashed zeros it read none as an eight.
    // SCMINER_FIVE_NO_LINES=1: none cut (the bench, for comparing).
    cv::Mat massRow, resRow, instRow, volumeRow, oreRow;
    const cv::Rect oreBox =
        cv::Rect(cv::Point(X(-4), Y(ORE_TOP - 3)), cv::Point(X(lay.figuresEnd + 4), Y(ORE_TOP + CAP + 3))) &
        cv::Rect(0, 0, frame.cols, frame.rows);
    if (lines && lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES")) {
        auto rowOf = [&](const Line& line, int left, int right) {
            if (line.top < 0 || right <= left) return cv::Mat();
            const double tall = line.bottom - line.top;
            const cv::Rect units((int)std::floor(left - 0.4 * tall), (int)std::floor(line.top - 0.4 * tall),
                                 (int)std::ceil(right - left + 0.65 * tall), (int)std::ceil(1.8 * tall));
            const cv::Rect box = line.inFrame(units) & cv::Rect(0, 0, bgr.cols, bgr.rows);
            if (box.width < 8 || box.height < 6) return cv::Mat();
            return bgr(box).clone();
        };
        // ...from the first word left of the figure that begins where a
        // modifier may
        auto figureRow = [&](const Line& line, const Figure& f, bool modifiers) {
            if (f.word < 0) return cv::Mat();
            const double from = line.unit(X(lay.deltaEnd - 50));
            int left = f.read.left;
            for (size_t w = 0; modifiers && w < line.words.size(); w++) {
                if (line.right(w) <= f.read.left + 1 && line.left(w) >= from) left = (std::min)(left, line.left(w));
            }
            return rowOf(line, left, textRight(line, (size_t)f.word));
        };
        massRow = figureRow(massLine, mass, false);
        resRow = figureRow(resLine, res, true);
        instRow = figureRow(instLine, inst, true);
        if (volume.word >= 0) volumeRow = rowOf(volumeLine, volume.read.left, volumeLine.right((size_t)volume.word));
        // ...and the ore's name, for the steadier's guard against the scan's
        // stand-in (FiveSteadier::add); read only where that needs it
        if (oreBox.width >= 24 && oreBox.height >= 8) oreRow = bgr(oreBox & cv::Rect(0, 0, bgr.cols, bgr.rows)).clone();
    }
    // the bench's harvest: each figure by the truth, glyph by glyph
    if (harvest()) {
        auto take = [&](const char* field, const Line& line, int word, const std::string& truth, int slack) {
            if (word >= 0) harvestForced(field, line, textRight(line, (size_t)word), truth, slack);
        };
        take("mass", massLine, endingAt(massLine, lay.figuresEnd), truthOf(2), 2);
        take("res", resLine, endingAt(resLine, lay.figuresEnd), truthOf(4), 2);
        take("resdelta", resLine, endingAt(resLine, lay.deltaEnd), truthOf(3), 2);
        take("inst", instLine, endingAt(instLine, lay.figuresEnd), truthOf(6), 2);
        take("instdelta", instLine, endingAt(instLine, lay.deltaEnd), truthOf(5), 2);
        if (!truthOf(7).empty()) take("scu", volumeLine, endingAt(volumeLine, volumeEnd), truthOf(7) + "SCU", 2);
        std::vector<std::string> parts;
        {
            std::stringstream ss(truthOf(8));
            std::string p;
            while (std::getline(ss, p, ';')) parts.push_back(p);
        }
        for (int row = 0; row < (int)parts.size(); row++) {
            const Line line =
                lineOf(lay.listTop + row * lay.listPitch, lay.listLeft - 8, lay.listLeft + lay.listEnd + 8);
            if (line.words.size() < 2) continue;
            // share|name|quality|colour
            std::vector<std::string> f;
            {
                std::stringstream ss(parts[(size_t)row]);
                std::string cell;
                while (std::getline(ss, cell, '|')) f.push_back(cell);
            }
            if (f.size() < 3) continue;
            if (std::abs(line.left(0) - line.unit(X(lay.listLeft))) <= 4) take("share", line, 0, f[0] + "%", 2);
            if (!f[2].empty()) take("quality", line, endingAt(line, lay.listLeft + lay.qualityEnd), f[2], 2);
        }
    }

    RockStats& r = panel.stats;
    r = RockStats();
    r.resistance = -1;
    r.instability = -1;
    r.deltasRead = true;
    float v = 0;
    if (mass.read.sure && fiveWhole(mass.read.text, v) && v > 0) r.mass = v;
    if (resOwn && fivePercent(res.read.text, v) &&
        (resDelta.word < 0 || fiveDelta(resDelta.read.text, r.resistanceDelta))) {
        r.resistance = v;
        r.resistanceAdjusted = r.resistanceDelta != 0;
    }
    if (instOwn && fiveTwoPlaces(inst.read.text, v) &&
        (instDelta.word < 0 || fiveDelta(instDelta.read.text, r.instabilityDelta))) {
        r.instability = v;
    }
    if (volume.read.sure && fiveVolume(volume.read.text, v) && v > 0) r.scu = v;
    if (r.resistance < 0) r.resistanceDelta = 0;
    if (r.instability < 0) r.instabilityDelta = 0;
    panel.found = r.mass > 0 && r.resistance >= 0 && r.instability >= 0;
    panel.figuresRead = (r.mass > 0) + (r.resistance >= 0) + (r.instability >= 0);
    auto shown = [](const Figure& f) {
        if (f.word < 0) return std::string("-");
        char text[64];
        std::snprintf(text, sizeof(text), "%s%s(%.2f/%.2f/%.2f)", f.read.text.c_str(), f.read.sure ? "" : "?",
                      f.read.least, f.read.margin, f.read.zeroEight);
        return std::string(text);
    };
    panel.note += "; read " + shown(mass) + " " + shown(resDelta) + "/" + shown(res) + " " + shown(instDelta) + "/" +
                  shown(inst) + " " + shown(volume);
    auto delta = [](float figure, float d) { return figure < 0 ? std::string("-") : std::to_string((int)std::lround(d)); };
    panel.note += "; delta r" + delta(r.resistance, r.resistanceDelta) + " i" + delta(r.instability, r.instabilityDelta);
    panel.note += wordsOf("mass", massLine, L, s) + wordsOf("res", resLine, L, s) + wordsOf("inst", instLine, L, s) +
                  wordsOf("vol", volumeLine, L, s);
    // For the bench: the list too, its qualities narrowed by the ore the
    // second reader names (SCMINER_FIVE_LIST)
    if (DEV_ENV("SCMINER_FIVE_LIST") && lines && lines->ready()) {
        ScanPanel placed = panel;
        placed.labels = column.labels;
        placed.labelScale = s;
        const std::string ore = oreByLine(frame, panel.oreRow.area() > 0 ? panel.oreRow
                                                   : cv::Rect(cv::Point(X(-4), Y(ORE_TOP - 3)),
                                                              cv::Point(X(lay.figuresEnd + 4), Y(ORE_TOP + CAP + 3))) &
                                                         cv::Rect(0, 0, frame.cols, frame.rows), *lines);
        const std::vector<int> values = fiveQualities(ore);
        panel.note += "; ore '" + ore + "' list";
        for (const FiveListLine& row : readFiveList(frame, placed, &values)) {
            // the name as the list's reader reads it (the inert rest is known
            // by it), spaces as '_'
            std::string name = row.name.area() > 0 ? lines->read(frame(row.name)).text : std::string();
            std::replace(name.begin(), name.end(), ' ', '_');
            panel.note += " " + row.shareText + (row.shareSure ? "" : "?") + "|" +
                          (row.byValues ? std::to_string(row.quality) + "v" : row.qualityText + (row.qualitySure ? "" : "?")) +
                          (row.dim ? "d" : "") + "|n=" + name;
        }
        panel.note += g_listWords;
    }
    panel.figures[0].text = mass.word >= 0 ? mass.read.text : std::string();
    panel.labels = column.labels;
    panel.labelScale = s;
    panel.labelGlyph = FIVE_PANEL;
    panel.confidence = column.score;
    panel.box = cv::Rect(cv::Point(X(-6), Y((std::min)(-50.0, lay.volumeTop - 6))),
                         cv::Point(X(lay.listLeft + lay.scuEnd + 12), Y(lay.listTop + 5 * lay.listPitch))) &
                cv::Rect(0, 0, frame.cols, frame.rows);
    panel.oreRow = oreBox;
    // every figure as read, sure or not, for the steadier
    {
        auto taken = [](const Figure& f, const Format& format) {
            FiveFigure out;
            if (f.word < 0) return out;
            out.seen = true;
            out.sure = f.read.sure;
            out.text = f.read.text;
            out.whole = fills(std::string(f.read.text.rbegin(), f.read.text.rend()), format) && !f.read.cut;
            out.places = f.read.places;
            return out;
        };
        FiveLook& seen = g_lastLook;
        seen.seen = true;
        seen.toneMapped = panelToneMapped();
        seen.scale = s;
        seen.mass = taken(mass, WHOLE);
        seen.res = taken(res, PERCENT);
        seen.inst = taken(inst, TWO_PLACES);
        seen.volume = taken(volume, VOLUME);
        seen.resWords = resWords;
        seen.instWords = instWords;
        if (resWords == 1) seen.resDelta = taken(resDeltaSeen, DELTA);
        if (instWords == 1) seen.instDelta = taken(instDeltaSeen, DELTA);
        seen.mass.row = massRow;
        seen.res.row = resRow;
        seen.inst.row = instRow;
        seen.volume.row = volumeRow;
        seen.ore.row = oreRow;
        // Each row as it stands beside its label too, whatever the glyph
        // reader found there - from right of the label column (102 units) to
        // past the figures' right edge (244, short of the marker the turret
        // sets after the mass at 246) - and the volume on its line where the
        // layout has it, for the steadier's reading by label
        // (FiveSteadier::readByLabel). For the bench all four read here
        // (SCMINER_FIVE_LABEL_ROWS).
        if (lines && lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES")) {
            static const bool readAll = DEV_ENV("SCMINER_FIVE_LABEL_ROWS") != nullptr;
            auto byLabel = [&](FiveFigure& into, double top, double from, double to) {
                const cv::Rect box = cv::Rect(cv::Point(X(from), Y(top - 5)), cv::Point(X(to), Y(top + CAP + 5))) &
                                     cv::Rect(0, 0, bgr.cols, bgr.rows);
                if (box.width < 8 || box.height < 6) return;
                into.labelRow = bgr(box).clone();
                if (!readAll) return;
                const TextLineReader::Line read = lines->read(into.labelRow);
                into.labelText = read.text;
                into.labelMean = (float)read.mean;
                into.labelLeast = (float)read.least;
            };
            byLabel(seen.mass, 0, 102, 244);
            byLabel(seen.res, ROW_PITCH, 102, 244);
            byLabel(seen.inst, 2 * ROW_PITCH, 102, 244);
            // ...and those three rows cut three units tighter above and below
            // - another cut and, as the reader brings every row to one height,
            // another scale - for a second reading where one look needs it
            // (FiveSteadier::byTwoReadings); for the bench read here
            // (SCMINER_FIVE_LABEL_TWICE)
            static const bool twice = DEV_ENV("SCMINER_FIVE_LABEL_TWICE") != nullptr;
            seen.tight.assign(3, FiveLook::Tight());
            for (int k = 0; k < 3; k++) {
                const double top = k * ROW_PITCH;
                const cv::Rect box = cv::Rect(cv::Point(X(102), Y(top - 2)), cv::Point(X(244), Y(top + CAP + 2))) &
                                     cv::Rect(0, 0, bgr.cols, bgr.rows);
                if (box.width < 8 || box.height < 6) continue;
                FiveLook::Tight& t = seen.tight[(size_t)k];
                t.row = bgr(box).clone();
                if (!twice || !readAll) continue;
                const TextLineReader::Line again = lines->read(t.row);
                t.text = again.text;
                t.mean = (float)again.mean;
            }
            // ...and a third time, on two cuts each stretched to twice its
            // width: the row's right part from 160 units and the figure's
            // own part from 180 - more of the reader's steps for each
            // numeral where both cuts above drop a narrow 0 ('%' for '0%'),
            // and the specks left of 180 left out. The second is read where
            // two readings need a third voice (byTwoReadings); for the bench
            // both are read here (SCMINER_FIVE_LABEL_THIRD)
            static const bool third = DEV_ENV("SCMINER_FIVE_LABEL_THIRD") != nullptr;
            seen.third.clear();
            {
                static const double FROM[2] = {160, 180};
                for (int k = 0; k < 3; k++) {
                    for (int v = 0; v < 2; v++) {
                        FiveLook::Tight t;
                        const double top = k * ROW_PITCH;
                        const cv::Rect box = cv::Rect(cv::Point(X(FROM[v]), Y(top - 5)), cv::Point(X(244), Y(top + CAP + 5))) &
                                             cv::Rect(0, 0, bgr.cols, bgr.rows);
                        if (box.width >= 8 && box.height >= 6) {
                            cv::resize(bgr(box), t.row, cv::Size(), 2.0, 1.0, cv::INTER_CUBIC);
                            if (third && readAll) {
                                const TextLineReader::Line r3 = lines->read(t.row);
                                t.text = r3.text;
                                t.mean = (float)r3.mean;
                            }
                        }
                        seen.third.push_back(t);
                    }
                }
            }
            byLabel(seen.volume, lay.volumeTop, lay.listLeft + lay.volumeFrom, lay.listLeft + lay.scuEnd + 10);
            // ...and the composition's lines, each whole - its share, its
            // ore's name and its quality - where the list's lines stand
            static const bool readList = DEV_ENV("SCMINER_FIVE_LIST_ROWS") != nullptr;
            for (int row = 0; row < 7; row++) {
                const double top = lay.listTop + row * lay.listPitch;
                FiveFigure line;
                const cv::Rect box = cv::Rect(cv::Point(X(lay.listLeft - 8), Y(top - 5)),
                                              cv::Point(X(lay.listLeft + lay.listEnd + 12), Y(top + CAP + 5))) &
                                     cv::Rect(0, 0, bgr.cols, bgr.rows);
                if (box.width >= 8 && box.height >= 6) {
                    line.labelRow = bgr(box).clone();
                    if (readList) {
                        const TextLineReader::Line read = lines->read(line.labelRow);
                        line.labelText = read.text;
                        line.labelMean = (float)read.mean;
                        line.labelLeast = (float)read.least;
                    }
                }
                seen.list.push_back(line);
            }
        }
        if (look) *look = seen;
    }
    endDrawing();
    return true;
}

const FiveLook& lastFiveLook() {
    return g_lastLook;
}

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

std::vector<FiveListLine> readFiveList(const cv::Mat& frame, const ScanPanel& panel, const std::vector<int>* qualities) {
    std::vector<FiveListLine> out;
    if (frame.empty() || panel.labels.x < 0 || panel.labelScale <= 0 || knownGlyphs().empty()) return out;
    const double s = panel.labelScale;
    const int L = panel.labels.x, T = panel.labels.y;
    const Layout& lay = layoutOf(panel.labels, frame.size());
    auto X = [&](double u) { return (int)std::lround(L + u * s); };
    auto Y = [&](double u) { return (int)std::lround(T + u * s); };
    // the list's ink, and its lines cut out of it
    const cv::Rect part = cv::Rect(cv::Point(X(lay.listLeft - 16), Y(lay.listTop - 12)),
                                   cv::Point(X(lay.listLeft + lay.listEnd + 16), Y(lay.listTop + 7.5 * lay.listPitch))) &
                          cv::Rect(0, 0, frame.cols, frame.rows);
    if (part.width < 100 * s || part.height < 2 * lay.listPitch * s) return out;
    const cv::Mat ink = inkOf(bgrOf(frame)(part), s);
    auto lineOf = [&](double top) {
        const cv::Rect r = cv::Rect(cv::Point(X(lay.listLeft - 8), Y(top - 4)),
                                    cv::Point(X(lay.listLeft + lay.listEnd + 8), Y(top + CAP + 4))) -
                           part.tl();
        return lineAt(ink, r, s, 12.0);
    };
    static const double sureScore = envOr("SCMINER_FIVE_SCORE", 0.80);
    static const double sureMargin = envOr("SCMINER_FIVE_MARGIN", 0.3);
    double brightest = 0;
    g_listWords.clear();
    for (int row = 0; row < 7; row++) {
        const Line line = lineOf(lay.listTop + row * lay.listPitch);
        g_listWords += wordsOf(("row" + std::to_string(row)).c_str(), line, X(lay.listLeft) - part.x, s);
        // A line of the list begins with its share at the labels' edge. Over a
        // bright rock the ground's ink can join the share's word on its left
        // (6 to 12 units on the MOLE, 17 November 2026), and the inert rest's
        // long name scrolls back and forth in its column until it touches
        // the share ("100.00%NERT MATERIALS" one word). So the share's word is
        // the first that reaches past the edge by 3 - a speck can stand
        // before it, and the faint inert share breaks into pieces as short as
        // 4 of 41.78% ending 5.5 after the edge (the MOLE's pilot seat, 17
        // November 2026 08:54) - beginning up to 16 units before the edge or
        // 8 after it (the Golem's shares begin 2 to 6 after it, the others' 0
        // to 4); nothing is read left of the edge less 4; and where the word
        // runs on past where shares end, or ends short of them, the share ends
        // at the glyph that reads best as one.
        const double edgeOfLine = line.unit(X(lay.listLeft) - part.x);
        auto shareWordOf = [&](const Line& l, double edge) {
            for (size_t w = 0; w < l.words.size(); w++) {
                if (l.right(w) < edge + 3) continue;   // a speck before it
                if (l.left(w) <= edge + 8 && l.left(w) >= edge - 16) return (int)w;
                break;
            }
            return -1;
        };
        // The inert rest's share is drawn faint beside its white name, and
        // the line's ink, cut at 0.4 of its brightest, leaves of it a few
        // specks (41.78% as 12-14 and 25-31 on the Golem, 17 November 2026):
        // so where the line has no share, the share's own stretch is looked
        // at alone - if a name follows it on the line.
        const Line* sl = &line;
        Line shareOnly;
        double edge = edgeOfLine;
        int sw = shareWordOf(line, edge);
        if (sw < 0) {
            shareOnly = lineAt(ink,
                               cv::Rect(cv::Point(X(lay.listLeft - 8), Y(lay.listTop + row * lay.listPitch - 4)),
                                        cv::Point(X(lay.listLeft + lay.shareEndsTo + 6),
                                                  Y(lay.listTop + row * lay.listPitch + CAP + 4))) -
                                   part.tl(),
                               s, 12.0);
            const double e = shareOnly.unit(X(lay.listLeft) - part.x);
            const int w = shareWordOf(shareOnly, e);
            // a name: a word of some length right of where shares end
            bool named = false;
            for (size_t k = 0; k < line.words.size(); k++) {
                named = named || (line.left(k) > edgeOfLine + lay.shareEndsTo && line.right(k) - line.left(k) >= 12);
            }
            if (w >= 0 && named) {
                sl = &shareOnly;
                sw = w;
                edge = e;
            }
        }
        const int leftmost = (int)std::floor(edge - 4);
        if (sw < 0 || (sl == &line && (size_t)sw + 1 == line.words.size() && line.right((size_t)sw) <= edge + lay.shareEndsTo))
            break;
        FiveListLine entry;
        int shareEnd = sl->right((size_t)sw);
        Reading share;
        if (shareEnd >= edge + lay.shareEndsFrom && shareEnd <= edge + lay.shareEndsTo) {
            share = slide(*sl, shareEnd, SHARE, 2, sureScore, sureMargin, leftmost);
        } else {
            // joined to the name, or broken by a gap: every glyph that ends
            // where shares end is tried, and every fourth unit there (a per
            // cent sign touching the name's first letter is one piece with it)
            std::vector<int> ends;
            for (size_t w = (size_t)sw; w < sl->words.size() && sl->left(w) < edge + lay.shareEndsTo; w++) {
                for (const cv::Rect& g : sl->words[w]) ends.push_back(g.x + g.width);
            }
            for (double u = lay.shareEndsFrom; u <= lay.shareEndsTo; u += 4) ends.push_back((int)std::lround(edge + u));
            double best = -2;
            for (const int end : ends) {
                if (end < edge + lay.shareEndsFrom || end > edge + lay.shareEndsTo) continue;
                const Reading r = slide(*sl, end, SHARE, 2, sureScore, sureMargin, leftmost);
                const double score = fills(std::string(r.text.rbegin(), r.text.rend()), SHARE) ? r.least : r.least - 1;
                if (score > best) {
                    best = score;
                    share = r;
                    shareEnd = r.boxes.empty() ? end : r.boxes.back().x + r.boxes.back().width;
                }
            }
        }
        entry.shareText = share.text;
        entry.shareSure =
            share.sure && share.left <= (std::max)(sl->left((size_t)sw), (int)std::lround(edge + 4)) + 2;
        float v = 0;
        if (entry.shareSure && fiveShare(share.text, v)) entry.share = v;
        else entry.shareSure = false;
        // the quality, the line's last word: it ends at 229 to 233 on the
        // Prospector and the MOLE and at 234 to 241 on the Golem's larger
        // numerals (17 November 2026); well right of the share
        const int q = wordEndingAt(line, line.unit(X(lay.listLeft + lay.qualityEnd) - part.x), 3.5, 12.0);
        if (q >= 0 && line.left((size_t)q) > edgeOfLine + lay.shareEndsTo) {
            const int qRight = textRight(line, (size_t)q);
            const Reading quality = slide(line, qRight, QUALITY, 2, sureScore, sureMargin);
            entry.qualityText = quality.text;
            entry.qualitySure = quality.sure && quality.left <= line.left((size_t)q) + 2;
            if (entry.qualitySure && fiveWhole(quality.text, v)) entry.quality = (int)v;
            else if (entry.qualitySure && quality.text == "0") entry.quality = 0;
            else entry.qualitySure = false;
            // Not sure numeral by numeral: a quality is one of the values the
            // rock's ores come in, and its colour narrows them - green from
            // 700, white from 300 to 699. Taken where exactly one of those
            // fits every glyph at 0.80 or better.
            if (!entry.qualitySure && qualities && !qualities->empty() && quality.boxes.size() >= 3) {
                const cv::Rect word = line.inFrame(cv::Rect(cv::Point(quality.left, line.top),
                                                            cv::Point(qRight, line.bottom))) +
                                      part.tl();
                const bool green = greenOf(bgrOf(frame), word);
                int fits = 0, chosen = -1;
                for (int value : *qualities) {
                    if (green ? value < 700 : (value < 300 || value >= 700)) continue;
                    if (fitOf(line, qRight, std::to_string(value)) >= sureScore) {
                        fits++;
                        chosen = value;
                    }
                }
                if (fits == 1) {
                    entry.quality = chosen;
                    entry.qualitySure = true;
                    entry.byValues = true;
                }
            }
        }
        // how bright the share is: the inert rest's line is drawn faint
        double most = 0;
        const cv::Rect shareBox = cv::Rect(cv::Point((std::max)(share.left, sl->left((size_t)sw)), sl->top),
                                           cv::Point(shareEnd, sl->bottom)) &
                                  cv::Rect(0, 0, sl->ink.cols, sl->ink.rows);
        if (shareBox.area() > 0) cv::minMaxLoc(sl->ink(shareBox), nullptr, &most);
        entry.bright = most;
        brightest = (std::max)(brightest, most);
        const double top = lay.listTop + row * lay.listPitch;
        entry.name = (cv::Rect(cv::Point(X(lay.listLeft + lay.nameFrom), Y(top - 3)),
                               cv::Point(X(lay.listLeft + lay.nameTo), Y(top + CAP + 3)))) &
                     cv::Rect(0, 0, frame.cols, frame.rows);
        out.push_back(entry);
        // The list ends where its shares add up to the rock (cut after the
        // second place: 100 less a hundredth a line, to 100 - as
        // readRockContents takes them): a line under it is the ground's ink
        double sum = 0;
        bool all = true;
        for (const FiveListLine& e : out) {
            float p = 0;
            if (fiveShare(e.shareText, p)) sum += p;
            else all = false;
        }
        if (all && sum > 100.0 - 0.01 * (double)out.size() - 0.006 && sum < 100.006) break;
    }
    for (FiveListLine& entry : out) entry.dim = entry.bright < 0.7 * brightest;
    return out;
}

std::vector<int> fiveQualities(const std::string& rockOre) {
    auto same = [](const char* a, const std::string& b) {
        if (std::strlen(a) != b.size()) return false;
        for (size_t i = 0; i < b.size(); i++) {
            if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
        }
        return true;
    };
    std::vector<int> out;
    for (int i = 0; i < ROCK_PART_COUNT; i++) {
        const RockPart& part = ROCK_PARTS[i];
        if (!same(part.rock, rockOre)) continue;
        for (int b = 0; b < ORE_BANDS_COUNT; b++) {
            if (!same(ORE_BANDS[b].ore, part.ore)) continue;
            for (int band = lowestQualityBand(part); band <= topQualityBand(part.qualityScale); band++) {
                out.push_back(ORE_BANDS[b].bands[band]);
            }
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

char zeroOrEight(const cv::Mat& cell) {
    const double c = countersOf(cell, cv::Rect(0, 0, cell.cols, cell.rows));
    return c >= zeroCounters() ? '0' : c <= EIGHT_COUNTERS ? '8' : 0;
}

int numeralsOff(const std::string& a, const std::string& b) {
    const size_t n = (std::max)(a.size(), b.size());
    int off = 0;
    for (size_t i = 0; i < n; i++) {
        const char x = i < a.size() ? a[a.size() - 1 - i] : 0;
        const char y = i < b.size() ? b[b.size() - 1 - i] : 0;
        if (x != y) off++;
    }
    return off;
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

std::string fiveLookJson(const FiveLook& look) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(4);
    auto text = [](const std::string& t) {
        std::string q = "\"";
        for (char c : t) {
            if (c == '"' || c == '\\') q += '\\';
            q += c;
        }
        return q + "\"";
    };
    auto figure = [&](const char* name, const FiveFigure& f) {
        out << ",\"" << name << "\":{\"seen\":" << f.seen << ",\"sure\":" << f.sure << ",\"whole\":" << f.whole
            << ",\"text\":" << text(f.text) << ",\"p\":[";
        for (size_t i = 0; i < f.places.size(); i++) {
            const FivePlace& p = f.places[i];
            out << (i ? "," : "") << "{\"g\":" << text(p.glyphs) << ",\"c\":" << p.counters << ",\"s\":[";
            for (size_t k = 0; k < p.scores.size(); k++) out << (k ? "," : "") << p.scores[k];
            out << "],\"a\":[";
            for (size_t k = 0; k < p.apart.size(); k++) out << (k ? "," : "") << p.apart[k];
            out << "]}";
        }
        out << "]";
        if (f.lineMean >= 0) out << ",\"lt\":" << text(f.lineText) << ",\"lm\":" << f.lineMean << ",\"ll\":" << f.lineLeast;
        if (f.labelMean >= 0)
            out << ",\"bt\":" << text(f.labelText) << ",\"bm\":" << f.labelMean << ",\"bl\":" << f.labelLeast;
        out << "}";
    };
    out << "{\"seen\":" << look.seen << ",\"tm\":" << look.toneMapped << ",\"scale\":" << look.scale
        << ",\"rw\":" << look.resWords << ",\"iw\":" << look.instWords;
    figure("mass", look.mass);
    figure("res", look.res);
    figure("inst", look.inst);
    figure("volume", look.volume);
    figure("resDelta", look.resDelta);
    figure("instDelta", look.instDelta);
    // the figures' rows on the tighter cut, where read (byTwoReadings, or
    // for the bench SCMINER_FIVE_LABEL_TWICE)
    {
        std::ostringstream twice;
        twice.setf(std::ios::fixed);
        twice.precision(4);
        bool any = false;
        static const char* names[3] = {"mass", "res", "inst"};
        for (size_t k = 0; k < look.tight.size() && k < 3; k++) {
            const FiveLook::Tight& t = look.tight[k];
            if (t.mean < 0) continue;
            twice << (any ? "," : "") << "\"" << names[k] << "\":{\"t\":" << text(t.text) << ",\"m\":" << t.mean << "}";
            any = true;
        }
        if (any) out << ",\"twice\":{" << twice.str() << "}";
    }
    // the third readings, where read (byTwoReadings reads the second cut; for
    // the bench SCMINER_FIVE_LABEL_THIRD reads both)
    if (look.third.size() == 6 &&
        std::any_of(look.third.begin(), look.third.end(), [](const FiveLook::Tight& t) { return t.mean >= 0; })) {
        static const char* names[3] = {"mass", "res", "inst"};
        static const char* cuts[2] = {"x2", "f2"};
        out << ",\"third\":{";
        bool anyFigure = false;
        for (int k = 0; k < 3; k++) {
            bool anyCut = false;
            for (int v = 0; v < 2; v++) {
                const FiveLook::Tight& t = look.third[(size_t)(k * 2 + v)];
                if (t.mean < 0) continue;
                if (!anyCut) out << (anyFigure ? "," : "") << "\"" << names[k] << "\":{";
                out << (anyCut ? "," : "") << "\"" << cuts[v] << "\":" << text(t.text) << ",\"" << cuts[v] << "m\":" << t.mean;
                anyCut = anyFigure = true;
            }
            if (anyCut) out << "}";
        }
        out << "}";
    }
    // the composition's lines as read by line, where they were
    if (std::any_of(look.list.begin(), look.list.end(), [](const FiveFigure& f) { return f.labelMean >= 0; })) {
        out << ",\"list\":[";
        for (size_t i = 0; i < look.list.size(); i++) {
            const FiveFigure& f = look.list[i];
            out << (i ? "," : "") << "{";
            if (f.labelMean >= 0)
                out << "\"bt\":" << text(f.labelText) << ",\"bm\":" << f.labelMean << ",\"bl\":" << f.labelLeast;
            out << "}";
        }
        out << "]";
    }
    out << "}";
    return out.str();
}

namespace {
// A figure's shape: its text with each numeral a D and the modifier's sign
// an S - the same shape over the looks of one rock
std::string shapeOfText(const std::string& text) {
    std::string shape;
    for (char c : text) shape += (c >= '0' && c <= '9') ? 'D' : (c == '+' || c == '-') ? 'S' : c;
    return shape;
}
double steadyEnv(const char* name, double fallback) {
    const char* set = DEV_ENV(name);
    return set ? std::atof(set) : fallback;
}
}  // namespace

void FiveSteadier::clear() {
    for (Figure& f : figures_) f = Figure();
    resWords_ = -1;
    instWords_ = -1;
    words_[0].clear();
    words_[1].clear();
    flips_[0].clear();
    flips_[1].clear();
    heard_.clear();
    heardLooks_ = 0;
    ore_.clear();
    list_.clear();
    for (std::vector<LineText>& l : labels_) l.clear();
    looks_ = 0;
}

bool FiveSteadier::listOf() {
    if (!list_.empty()) return true;
    std::vector<std::pair<float, std::string>> read;
    double sum = 0;
    for (FiveFigure& line : last_.list) {
        if (line.labelMean < 0 && lines_ && lines_->ready() && !line.labelRow.empty()) {
            const TextLineReader::Line r = lines_->read(line.labelRow);
            line.labelText = r.text;
            line.labelMean = (float)r.mean;
            line.labelLeast = (float)r.least;
            size_t cut = (std::min)(line.labelText.size(), (size_t)24);
            while (cut > 0 && cut < line.labelText.size() && (static_cast<unsigned char>(line.labelText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += " c'" + line.labelText.substr(0, cut) + "'";
        }
        float share = 0;
        std::string ore;
        if (line.labelMean < 0 || !fiveListByLine(line.labelText, share, ore)) return false;
        read.emplace_back(share, ore);
        sum += share;
        if (sum > 100.0 - 0.01 * (double)read.size() - 0.006 && sum < 100.006) {
            list_ = read;
            return true;
        }
        if (sum >= 100.006) return false;
    }
    return false;
}

int FiveSteadier::massFits(float mass, float scu) {
    int fit = listOf() ? fiveMassFits(mass, scu, list_) : -1;
    if (fit == 0) {
        list_.clear();
        fit = listOf() ? fiveMassFits(mass, scu, list_) : -1;
    }
    return fit;
}

bool FiveSteadier::byOneLook(const FiveLook& look, RockStats& rock) {
    static const char* tags[] = {"bm", "br", "bi", "bv"};
    FiveFigure* rows[4] = {&last_.mass, &last_.res, &last_.inst, &last_.volume};
    const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
    std::string value[4], modifier[4], before[4];
    float x[4] = {};
    // the mass and the volume first, then the list, then the resistance and
    // the instability: a row that reads no figure ends it
    for (int k : {MASS, VOLUME, RES, INST}) {
        FiveFigure& row = *rows[k];
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            size_t cut = (std::min)(row.labelText.size(), (size_t)24);
            while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += std::string(" ") + tags[k] + "'" + row.labelText.substr(0, cut) + "'";
        }
        if (row.labelMean < 0 || !lineFigure(row.labelText, kinds[k], value[k], modifier[k], &before[k])) return false;
        if (!(k == MASS ? fiveWhole(value[k], x[k]) : k == RES ? fivePercent(value[k], x[k])
              : k == INST ? fiveTwoPlaces(value[k], x[k]) : fiveVolume(value[k], x[k])))
            return false;
        if (k == VOLUME) {
            if (x[MASS] <= 0 || x[VOLUME] <= 0 || massFits(x[MASS], x[VOLUME]) != 1) return false;
            if (std::all_of(list_.begin(), list_.end(), [](const auto& l) { return l.second == "Inert"; })) return false;
        }
    }
    // the words in front of the resistance and the instability as the
    // glyphs see them on this look: none where they saw none and the row
    // has nothing before the figure that could be part of one, the very
    // modifier they read where they saw one. Where they see two words they
    // cannot tell apart (specks beside the figure, or a speck and the
    // modifier), the row by label and the figure's own row by line must
    // read the same signed modifier right before the figure, or both
    // nothing before it that could be part of one (as fiveLineWords takes
    // none: "* 0%" is a speck before 0%); on the seven bench sets this
    // settled 4 more of 146 with one look, none wrong (NOTES_five_glyph,
    // round 6). Where the glyphs find no figure, nothing.
    float deltas[2] = {0, 0};
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST;
        const int words = row == 0 ? look.resWords : look.instWords;
        const FiveFigure& own = row == 0 ? look.resDelta : look.instDelta;
        if (words == 0) {
            if (!modifier[k].empty() || before[k].find_first_of("0123456789%+-") != std::string::npos) return false;
        } else if (words == 1) {
            if (modifier[k].empty() || modifier[k] != own.text || !fiveDelta(own.text, deltas[row])) return false;
        } else if (words == 2) {
            const FiveFigure& figureRow = *rows[k];
            std::string ownValue, ownModifier, ownBefore;
            if (figureRow.lineMean < 0 || !lineFigure(figureRow.lineText, kinds[k], ownValue, ownModifier, &ownBefore))
                return false;
            if (!modifier[k].empty()) {
                if (ownModifier != modifier[k] || !fiveDelta(modifier[k], deltas[row])) return false;
            } else if (!ownModifier.empty() || before[k].find_first_of("0123456789%+-") != std::string::npos ||
                       ownBefore.find_first_of("0123456789%+-") != std::string::npos) {
                return false;
            }
        } else {
            return false;
        }
    }
    // ...and each figure's own row by line - cut on the box the glyph reader
    // found, read where the rock was open - reads as its row by label: the
    // composition cannot tell a mass's last numerals (8 for 6 in 2136 kg is
    // 0.09 per cent), and nothing but a second reading checks a resistance
    // or an instability (0.87 read 8.87 by label on the bank of 15 November)
    for (int k : {MASS, RES, INST}) {
        const FiveFigure& row = *rows[k];
        std::string own, ownModifier;
        if (row.lineMean < 0 || !fiveLineFigure(row.lineText, kinds[k], own, ownModifier) || own != value[k]) return false;
    }
    RockStats r;
    r.deltasRead = true;
    r.mass = x[MASS];
    r.resistance = x[RES];
    r.instability = x[INST];
    r.resistanceDelta = deltas[0];
    r.instabilityDelta = deltas[1];
    r.resistanceAdjusted = r.resistanceDelta != 0;
    r.scu = x[VOLUME];
    rock = r;
    return true;
}

bool FiveSteadier::byTwoReadings(const FiveLook& look, RockStats& rock) {
    static const char* tags[] = {"bm", "br", "bi", "bv"};
    static const char* tightTags[] = {"tm", "tr", "ti"};
    static const char* thirdTags[] = {"fm", "fr", "fi"};
    FiveFigure* rows[4] = {&last_.mass, &last_.res, &last_.inst, &last_.volume};
    const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
    auto note = [&](const char* tag, const std::string& text) {
        size_t cut = (std::min)(text.size(), (size_t)24);
        while (cut > 0 && cut < text.size() && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) cut--;
        lastRows_ += std::string(" ") + tag + "'" + text.substr(0, cut) + "'";
    };
    // a figure's readings: its row by label, its own row by line on the
    // glyphs' box (where the steadier read it) and its row by label on the
    // tighter cut, each read here only where needed
    struct Reading {
        bool ok = false;
        std::string value, modifier, before, text;
    };
    auto parse = [&](int k, const std::string& text) {
        Reading r;
        r.text = text;
        r.ok = lineFigureTail(text, kinds[k], r.value, r.modifier, &r.before);
        return r;
    };
    auto byLabel = [&](int k) {
        FiveFigure& row = *rows[k];
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            note(tags[k], row.labelText);
        }
        return row.labelMean < 0 ? Reading() : parse(k, row.labelText);
    };
    auto own = [&](int k) {
        const FiveFigure& row = *rows[k];
        return row.lineMean < 0 ? Reading() : parse(k, row.lineText);
    };
    auto tight = [&](int k) {
        if (k >= (int)last_.tight.size()) return Reading();
        FiveLook::Tight& row = last_.tight[(size_t)k];
        if (row.mean < 0 && lines_ && lines_->ready() && !row.row.empty()) {
            const TextLineReader::Line read = lines_->read(row.row);
            row.text = read.text;
            row.mean = (float)read.mean;
            note(tightTags[k], row.text);
        }
        return row.mean < 0 ? Reading() : parse(k, row.text);
    };
    // The pairs that may stand for a figure, in turn: its row by label and
    // its own row reading the same figure; the tighter cut and its own row
    // reading the same figure and modifier (where the row by label reads
    // a speck as a numeral or does not parse - the two cuts of one span
    // fail alike, the own row starts where the glyphs found the figure);
    // where there is no own row, the row by label and the tighter cut the
    // same, unless the third reading reads another figure. Then the third
    // voice: the figure's own part read stretched (FiveLook::third) and the
    // row by label the same, or it and the tighter cut where the row by
    // label does not read another figure - or does, but the own row reads
    // what these two read; the modifier from the row by label or the
    // tighter cut (the stretched cut starts right of it). `take` judges a
    // pair; the first it takes is the figure.
    auto third = [&](int k) {
        const size_t at = (size_t)k * 2 + 1;
        if (at >= last_.third.size()) return Reading();
        FiveLook::Tight& row = last_.third[at];
        if (row.mean < 0 && lines_ && lines_->ready() && !row.row.empty()) {
            const TextLineReader::Line read = lines_->read(row.row);
            row.text = read.text;
            row.mean = (float)read.mean;
            note(thirdTags[k], row.text);
        }
        return row.mean < 0 ? Reading() : parse(k, row.text);
    };
    bool viaThird = false;
    auto figureOf = [&](int k, const auto& take, Reading& got) {
        const bool hasOwn = rows[k]->lineMean >= 0;
        const Reading o = hasOwn ? own(k) : Reading();
        const Reading b = byLabel(k);
        if (o.ok) {
            if (b.ok && b.value == o.value && take(b, o)) {
                got = b;
                return true;
            }
            // (the tighter cut and the row by label are two cuts of one span:
            // where the row by label reads another figure than the own row,
            // the tighter cut does not outvote it - on the bank of 15
            // November the tighter cut and the own row read the second 6 of
            // +24% 66% as a B, the row by label read it right)
            if (!b.ok || b.value == o.value) {
                const Reading t = tight(k);
                if (t.ok && t.value == o.value && t.modifier == o.modifier && take(t, o)) {
                    got = t;
                    return true;
                }
            }
        } else if (!hasOwn && b.ok) {
            const Reading t = tight(k);
            if (t.ok && t.value == b.value && t.modifier == b.modifier) {
                // (app, 17 November: '40%' by label and on the tighter cut
                // for 0%, a bright spot of the rock right left of the 0; the
                // stretched cut read it as a letter, '- A0%')
                const Reading f = k != INST ? third(k) : Reading();
                if (!(f.ok && f.value != b.value) && take(b, t)) {
                    got = b;
                    return true;
                }
            }
        }
        // (not for the instability: on the bank of 15 November its modifier
        // stood white on a white rock, the row by label read 7.21 alone, and
        // the stretched cut, which starts right of any modifier, agreed)
        if (k == INST) return false;
        const Reading f = third(k);
        if (!f.ok) return false;
        if (b.ok && b.value == f.value && (f.modifier.empty() || f.modifier == b.modifier) && take(b, f)) {
            got = b;
            viaThird = true;
            return true;
        }
        const Reading t = tight(k);
        if (t.ok && t.value == f.value && (f.modifier.empty() || f.modifier == t.modifier) &&
            (!b.ok || b.value == f.value || (o.ok && o.value == f.value && t.modifier == o.modifier)) && take(t, f)) {
            got = t;
            viaThird = true;
            return true;
        }
        return false;
    };
    auto any = [](const Reading&, const Reading&) { return true; };
    float x[4] = {};
    Reading mass;
    if (!figureOf(MASS, any, mass) || !fiveWhole(mass.value, x[MASS])) return false;
    // the volume by label (a U of SCU read as a 0 too), then the mass
    // against the composition as byOneLook has it
    {
        FiveFigure& row = *rows[VOLUME];
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            note(tags[VOLUME], row.labelText);
        }
        std::string value;
        if (row.labelMean < 0 || !lineVolumeLoose(row.labelText, value) || !fiveVolume(value, x[VOLUME])) return false;
    }
    if (x[MASS] <= 0 || x[VOLUME] <= 0 || massFits(x[MASS], x[VOLUME]) != 1) return false;
    if (std::all_of(list_.begin(), list_.end(), [](const auto& l) { return l.second == "Inert"; })) return false;
    // The words in front of the resistance and the instability: where the
    // glyphs read the modifier, the pair's is theirs; where they see none,
    // the pair has none and nothing before the figure that could be part of
    // one; where they cannot tell (two words, or none counted), the pair's
    // signed modifier both read, or none and nothing such before it in both
    float deltas[2] = {0, 0};
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST;
        const int words = row == 0 ? look.resWords : look.instWords;
        const FiveFigure& glyphs = row == 0 ? look.resDelta : look.instDelta;
        auto clean = [](const Reading& r) { return r.before.find_first_of("0123456789%+-") == std::string::npos; };
        // ...where they see none and the own row reads the figure with
        // nothing before it, a speck the row by label reads as a numeral
        // ('1 0%', '* 0%') is outvoted: it stands apart from the figure and
        // holds no sign or per cent sign of a modifier. On the six tuning
        // sets such a pair stood on 18 looks, the truth's modifier none on
        // each; of the 42 looks where the glyphs saw no word before a
        // modifier the truth has (the bank's -35 % mostly), none had such a
        // pair; it settled 3 more sightings of 132, none wrong
        // (NOTES_five_glyph, round 8).
        auto speck = [](const Reading& r) {
            return !r.before.empty() && r.before.back() == ' ' && r.before.find_first_of("%+-") == std::string::npos;
        };
        const bool ownRow = rows[k]->lineMean >= 0;
        auto take = [&](const Reading& a, const Reading& b) {
            if (words == 1) return !a.modifier.empty() && a.modifier == glyphs.text;
            if (words == 0) {
                if (!a.modifier.empty()) return false;
                if (clean(a) && clean(b)) return true;
                const Reading o = ownRow ? own(k) : Reading();
                return o.ok && o.modifier.empty() && clean(o) && (clean(a) || speck(a)) && (clean(b) || speck(b));
            }
            if (words == 2 || words == -1)
                return a.modifier.empty() ? b.modifier.empty() && clean(a) && clean(b) : b.modifier == a.modifier;
            return false;
        };
        Reading got;
        if (!figureOf(k, take, got)) return false;
        if (!(k == RES ? fivePercent(got.value, x[k]) : fiveTwoPlaces(got.value, x[k]))) return false;
        if (!got.modifier.empty() && !fiveDelta(got.modifier, deltas[row])) return false;
    }
    // A look the third voice opens: its stretched cut reads the mass the
    // same - the mass check cannot see a last numeral, and on the recording
    // of 17 November the row by label, the tighter cut and the own row all
    // read the last 6 of 5646 as a B (made an 8) where the stretched cut
    // read 5646. On the six tuning sets the third voice settled 6 more
    // sightings of 132 (93 -> 99), none wrong (NOTES_five_glyph, round 8).
    if (viaThird) {
        const Reading f = third(MASS);
        if (!f.ok || f.value != mass.value) return false;
    }
    RockStats r;
    r.deltasRead = true;
    r.mass = x[MASS];
    r.resistance = x[RES];
    r.instability = x[INST];
    r.resistanceDelta = deltas[0];
    r.instabilityDelta = deltas[1];
    r.resistanceAdjusted = r.resistanceDelta != 0;
    r.scu = x[VOLUME];
    rock = r;
    return true;
}

int FiveSteadier::wordsOf(int row, std::string& lineModifier) const {
    lineModifier.clear();
    const int glyphs = row == 0 ? resWords_ : instWords_;
    if (glyphs >= 0 && glyphs <= 1) return glyphs;
    // the second reader's votes, as its texts of a figure are taken
    // (judge): on two looks or more, three times the rest, and a modifier
    // only off a line sure of itself
    static const int least = (int)steadyEnv("SCMINER_FIVE_STEADY_LOOKS", 2);
    static const double lineSure = steadyEnv("SCMINER_FIVE_LINE_SURE", 0.90);
    static const double lineOver = steadyEnv("SCMINER_FIVE_LINE_OVER", 3.0);
    const std::vector<LineText>& votes = words_[row];
    if (votes.empty()) return -1;
    const LineText* best = &votes[0];
    double all = 0;
    for (const LineText& v : votes) {
        all += v.weight;
        if (v.weight > best->weight) best = &v;
    }
    const double rest = all - best->weight;
    if (best->looks < least || (rest > 0 && best->weight < lineOver * rest)) return -1;
    if (!best->text.empty() && best->certainty / best->looks < lineSure) return -1;
    lineModifier = best->text;
    return best->text.empty() ? 0 : 1;
}

bool FiveSteadier::open(const Place& p, char glyph, double weight) const {
    static const double margin = steadyEnv("SCMINER_FIVE_STEADY_MARGIN", 0.3);
    const size_t n = p.glyphs.size();
    if (n == 0 || p.sums.size() != n || p.apart.size() != n * n) return false;
    size_t b = 0;
    for (size_t i = 1; i < n; i++) {
        if (p.sums[i] > p.sums[b]) b = i;
    }
    if (p.glyphs[b] == glyph) return true;
    const size_t d = p.glyphs.find(glyph);
    if (d == std::string::npos) return false;
    if (p.apart[b * n + d] > 1e-6 * weight && (p.sums[b] - p.sums[d]) / p.apart[b * n + d] < margin) return true;
    // a zero or an eight whose counters do not say which
    const char c = p.glyphs[b];
    if ((c == '0' || c == '8') && (glyph == '0' || glyph == '8') && p.countersWeight > 0) {
        const double counters = p.counters / p.countersWeight;
        const double zero = toneMapped_ ? ZERO_COUNTERS_TONE_MAPPED : ZERO_COUNTERS;
        if ((c == '0' ? counters - zero : EIGHT_COUNTERS - counters) < 0) return true;
    }
    return false;
}

void FiveSteadier::judge(Figure& f) const {
    // The bars a single look must pass, on the sums: each place's likeliest
    // glyph matching at 0.80 or better on average, 0.3 of the way from
    // halfway to every other glyph allowed there, a zero's or an eight's
    // counters on their side of the limits - and two looks at the least.
    static const double score = steadyEnv("SCMINER_FIVE_STEADY_SCORE", 0.80);
    static const double margin = steadyEnv("SCMINER_FIVE_STEADY_MARGIN", 0.3);
    static const int least = (int)steadyEnv("SCMINER_FIVE_STEADY_LOOKS", 2);
    f.text.clear();
    f.settled = false;
    f.byLine = false;
    if (f.looks == 0 || f.weight <= 0) return;
    double worst = 1, nearest = 0.5, zeroEight = 9;
    for (const Place& p : f.places) {
        const size_t n = p.glyphs.size();
        if (n == 0 || p.sums.size() != n || p.apart.size() != n * n) return;
        size_t b = 0;
        for (size_t i = 1; i < n; i++) {
            if (p.sums[i] > p.sums[b]) b = i;
        }
        worst = (std::min)(worst, p.sums[b] / f.weight);
        for (size_t d = 0; d < n; d++) {
            if (d == b || p.apart[b * n + d] <= 1e-6 * f.weight) continue;
            nearest = (std::min)(nearest, (p.sums[b] - p.sums[d]) / p.apart[b * n + d]);
        }
        const char c = p.glyphs[b];
        if ((c == '0' || c == '8') && p.countersWeight > 0) {
            const double counters = p.counters / p.countersWeight;
            const double zero = toneMapped_ ? ZERO_COUNTERS_TONE_MAPPED : ZERO_COUNTERS;
            zeroEight = (std::min)(zeroEight, c == '0' ? counters - zero : EIGHT_COUNTERS - counters);
        }
        f.text += c;
    }
    f.settled = f.looks >= least && worst >= score && nearest >= margin && zeroEight >= 0;
    f.byLine = false;
    // The second reader's text, where the sums do not settle the figure
    // and their least sure place still matches at the bar: the text it read
    // on two looks or more and three times as often (faded) as any other
    // text of the figure, and either the sums' own reading or, where the
    // line is sure of itself (0.90 on average), one the sums' margin leaves
    // open at every place. On the 17 November pictures and recording and
    // the 15 November bank this settled 43 of 128 rocks and none wrong,
    // the glyphs' sums alone none (NOTES_five_glyph).
    static const double lineSure = steadyEnv("SCMINER_FIVE_LINE_SURE", 0.90);
    static const double lineOver = steadyEnv("SCMINER_FIVE_LINE_OVER", 3.0);
    // A modifier whose sums' least sure place matches under the bar, from
    // 0.70: where the line reads the sums' own text, sure of itself. On the
    // app's HDR pictures the modifiers' glyphs match at 0.68 to 0.79 where
    // the line reads them the same on two to five looks at 0.95 to 0.99;
    // this settled 2 more rocks of the hold-out and 2 of the afternoon's,
    // 1 of the snapshots', none wrong (NOTES_five_glyph, round 2).
    static const double modifierBar = steadyEnv("SCMINER_FIVE_MODIFIER_LEAST", 0.70);
    const bool modifier = &f == &figures_[RES_DELTA] || &f == &figures_[INST_DELTA];
    if (f.settled || f.lines.empty()) return;
    // A figure with one look in its sums: the line's text of that look,
    // where the line is sure of itself (0.98) and reads the glyphs' own
    // text or one their margin leaves open at every place, their least sure
    // place at the bar. Most sightings on the app's pictures are one or two
    // looks long; this settled 26 more rocks of 146 on the seven sets, 17 of
    // them on the afternoon's hold-out, none wrong; at 0.95 one wrong, an
    // instability whose first numeral a rock in front hid from both readers
    // (NOTES_five_glyph, round 4).
    static const double firstSure = steadyEnv("SCMINER_FIVE_FIRST_SURE", 0.98);
    if (f.looks < least) {
        if (f.looks != 1 || worst < score || f.lines.size() != 1 || f.lines[0].looks != 1) return;
        const LineText& once = f.lines[0];
        if (once.certainty < firstSure) return;
        if (once.text != f.text) {
            if (once.text.size() != f.places.size()) return;
            for (size_t i = 0; i < f.places.size(); i++) {
                if (!open(f.places[i], once.text[i], f.weight)) return;
            }
        }
        f.text = once.text;
        f.settled = true;
        f.byLine = true;
        return;
    }
    if (worst < score && !(modifier && worst >= modifierBar)) return;
    const LineText* best = &f.lines[0];
    double all = 0;
    for (const LineText& l : f.lines) {
        all += l.weight;
        if (l.weight > best->weight) best = &l;
    }
    const double rest = all - best->weight;
    if (best->looks < least || (rest > 0 && best->weight < lineOver * rest)) return;
    if (worst < score) {
        if (best->text != f.text || best->certainty / best->looks < lineSure) return;
    } else if (best->text != f.text) {
        if (best->text.size() != f.places.size() || best->certainty / best->looks < lineSure) return;
        for (size_t i = 0; i < f.places.size(); i++) {
            if (!open(f.places[i], best->text[i], f.weight)) return;
        }
    }
    f.text = best->text;
    f.settled = true;
    f.byLine = true;
}

// One look, and its rock given only on independent evidence (twoVoices).
// Round 9 found the panel at every size, but under softer lettering (a
// 1080-line screen resampled, strokes a pixel bolder, the panel 5 % smaller,
// another hue, a JPEG re-encode) the line reader read round numerals wrong
// (8 as 0, 6 as the B it makes an 8, 9 as 0) on every cut of a row alike -
// the cuts are crops of the same pixels read by one reader - and the rules
// that settle on one look took two such cuts as two voices: 39 sightings
// given wrong over the variants. So the rock is given only where
//  - the resistance and the instability each have two voices: this look's
//    line reading (every cut of its row together one), this look's glyphs
//    reading it whole (another reader), each earlier look of the rock that
//    read it - or the glyph sums settled on it over two looks or more; the
//    mass has its composition beside it (massFits);
//  - no line reading of the rock, on this look or an earlier one, has the
//    figure one numeral off at its length: the round numerals are in doubt
//    for this rock then;
//  - this look's glyphs, where they read the figure whole at its length, are
//    sure of no other numeral in it (0.80, 0.3 of the way from halfway);
//  - a reading with a B in its figure (the line reader's 6 or 8) counts for
//    neither (NOTES_five_glyph, round 10).
bool FiveSteadier::add(const FiveLook& look, RockStats& rock) {
    RockStats r;
    const bool given = addLook(look, r);
    if (!look.seen) return false;
    std::vector<Heard> now;
    hear(now);
    bool ok = given;
    if (ok && twoVoices_) {
        std::string why;
        ok = evidence(r, now, why);
        if (!ok) held_ = why;
    }
    for (Heard& h : now) {
        h.look = heardLooks_;
        heard_.push_back(h);
    }
    heardLooks_++;
    if (ok) rock = r;
    return ok;
}

void FiveSteadier::hear(std::vector<Heard>& into) const {
    const FiveFigure* figs[3] = {&last_.mass, &last_.res, &last_.inst};
    const FiveRow kinds[3] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST};
    for (int k = 0; k < 3; k++) {
        const FiveFigure& f = *figs[k];
        // every cut of the row this look carries read: its own row, its row
        // by label, the tighter cut, the two stretched cuts
        std::vector<const std::string*> texts;
        if (f.lineMean >= 0) texts.push_back(&f.lineText);
        if (f.labelMean >= 0) texts.push_back(&f.labelText);
        if ((size_t)k < last_.tight.size() && last_.tight[(size_t)k].mean >= 0) texts.push_back(&last_.tight[(size_t)k].text);
        for (size_t v = 0; v < 2; v++) {
            const size_t at = (size_t)k * 2 + v;
            if (at < last_.third.size() && last_.third[at].mean >= 0) texts.push_back(&last_.third[at].text);
        }
        for (const std::string* t : texts) {
            std::string value, modifier;
            if (!lineFigure(*t, kinds[k], value, modifier, nullptr)) continue;
            // a B read as a 6 must give the same figure as read as an 8
            if (t->find('B') != std::string::npos) {
                std::string six = *t, other;
                std::replace(six.begin(), six.end(), 'B', '6');
                if (!lineFigure(six, kinds[k], other, modifier, nullptr) || other != value) continue;
            }
            into.push_back(Heard{0, k, (float)std::atof(value.c_str()), false});
        }
        // the glyphs' text, where they read the figure whole
        if (f.seen && f.whole && !f.text.empty()) {
            std::string digits;
            for (char c : f.text) {
                if (c != '%') digits += c;
            }
            static const std::regex number("^[0-9]+(\\.[0-9]+)?$");
            if (std::regex_match(digits, number)) into.push_back(Heard{0, k, (float)std::atof(digits.c_str()), true});
        }
    }
}

bool FiveSteadier::evidence(const RockStats& rock, const std::vector<Heard>& now, std::string& why) const {
    static const char* names[3] = {"mass", "resistance", "instability"};
    const float value[3] = {rock.mass, rock.resistance, rock.instability};
    auto same = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    auto textOf = [](int k, float v) {
        char t[32];
        std::snprintf(t, sizeof(t), k == 0 ? "%.0f" : k == 1 ? "%.0f%%" : "%.2f", (double)v);
        return std::string(t);
    };
    // two voices for the resistance and the instability
    for (int k = 1; k < 3; k++) {
        const Figure& f = figures_[k == 1 ? RES : INST];
        if (f.settled && !f.byLine) {
            std::string digits;
            for (char c : f.text) {
                if (c != '%') digits += c;
            }
            if (!digits.empty() && same((float)std::atof(digits.c_str()), value[k])) continue;
        }
        bool line = false, glyph = false;
        for (const Heard& h : now) {
            if (h.figure != k || !same(h.value, value[k])) continue;
            (h.glyph ? glyph : line) = true;
        }
        int voices = (line ? 1 : 0) + (glyph ? 1 : 0);
        int last = -1;
        for (const Heard& h : heard_) {
            if (h.figure != k || !same(h.value, value[k]) || h.look == last) continue;
            last = h.look;
            voices++;
        }
        if (voices < 2) {
            why = std::string("one voice for the ") + names[k];
            return false;
        }
    }
    // a line reading one numeral off at the figure's length, on any look
    for (int k = 0; k < 3; k++) {
        const std::string t = textOf(k, value[k]);
        for (const std::vector<Heard>* from : {&heard_, &now}) {
            for (const Heard& h : *from) {
                if (h.figure != k || h.glyph || same(h.value, value[k])) continue;
                const std::string o = textOf(k, h.value);
                if (o.size() != t.size()) continue;
                int off = 0;
                for (size_t i = 0; i < t.size(); i++) off += o[i] != t[i];
                if (off == 1) {
                    why = std::string("the line read the ") + names[k] + " " + o + " too";
                    return false;
                }
            }
        }
    }
    // this look's glyphs sure of another numeral
    const FiveFigure* figs[3] = {&last_.mass, &last_.res, &last_.inst};
    for (int k = 0; k < 3; k++) {
        const FiveFigure& f = *figs[k];
        if (!f.seen || !f.whole || f.places.empty()) continue;
        const std::string t = textOf(k, value[k]);
        if (f.text.size() != t.size() || f.places.size() != t.size()) continue;
        for (size_t i = 0; i < t.size(); i++) {
            const FivePlace& p = f.places[i];
            const size_t n = p.glyphs.size();
            if (n == 0 || p.scores.size() != n || p.apart.size() != n * n) continue;
            size_t b = 0;
            for (size_t j = 1; j < n; j++) {
                if (p.scores[j] > p.scores[b]) b = j;
            }
            if (p.glyphs[b] == t[i]) continue;
            const size_t d = p.glyphs.find(t[i]);
            const bool sure = d == std::string::npos ||
                              (p.scores[b] >= 0.80f && p.apart[b * n + d] > 1e-6f &&
                               (p.scores[b] - p.scores[d]) / p.apart[b * n + d] >= 0.3f);
            if (sure) {
                why = std::string("the glyphs read the ") + names[k] + " " + f.text;
                return false;
            }
        }
    }
    return true;
}

bool FiveSteadier::addLook(const FiveLook& look, RockStats& rock) {
    last_ = look;
    lastRows_.clear();
    held_.clear();
    labelled_.clear();
    if (!look.seen) return false;
    // how much an older look still counts, as in PanelSteadier
    static const double fade = steadyEnv("SCMINER_FIVE_FADE", 0.75);
    // A look clearly of another glyph somewhere is of another rock: its own
    // glyph that far from halfway to the one the sums read there, and the
    // sums as far the other way
    static const double change = steadyEnv("SCMINER_FIVE_CHANGE", 0.3);
    const FiveFigure* in[FIGURES] = {&look.mass, &look.res, &look.inst, &look.volume, &look.resDelta, &look.instDelta};
    auto best = [](const std::vector<float>& v) {
        size_t b = 0;
        for (size_t i = 1; i < v.size(); i++) {
            if (v[i] > v[b]) b = i;
        }
        return b;
    };
    // Another shape is another rock only where every glyph of it matches at
    // the bar a sure glyph must pass. On the app's pictures and the
    // recordings of 17 November 2026 a leading glyph that is not there
    // (716782 and 918782 for 18782, 10% for 0%) matched at 0.50 to 0.71
    // and started the sums again at every such look. A look with a figure
    // of another shape not so clearly read is left out: it is neither
    // another rock nor surely this one.
    static const double clearGlyph = steadyEnv("SCMINER_FIVE_STEADY_SCORE", 0.80);
    auto clearlyRead = [](const FiveFigure& f) {
        for (const FivePlace& p : f.places) {
            if (p.scores.empty() || *std::max_element(p.scores.begin(), p.scores.end()) < clearGlyph) return false;
        }
        return !f.places.empty();
    };
    bool unclear = false;
    std::string why = looks_ == 0 ? "first" : "";
    // the laser's modifier come or gone: the figures carry it, so they change
    if (look.resWords >= 0 && look.resWords <= 1 && resWords_ >= 0 && resWords_ <= 1 && look.resWords != resWords_)
        why = "res modifier";
    if (look.instWords >= 0 && look.instWords <= 1 && instWords_ >= 0 && instWords_ <= 1 &&
        look.instWords != instWords_)
        why = "inst modifier";
    for (int k = 0; k < FIGURES && why.empty(); k++) {
        const FiveFigure& f = *in[k];
        const Figure& was = figures_[k];
        if (!f.seen || !f.whole || was.looks == 0) continue;
        if (shapeOfText(f.text) != was.shape) {
            if (!clearlyRead(f)) {
                unclear = true;
                continue;
            }
            why = "shape " + f.text;
            break;
        }
        for (size_t g = 0; g < f.places.size() && g < was.places.size(); g++) {
            const FivePlace& now = f.places[g];
            const Place& then = was.places[g];
            const size_t n = now.glyphs.size();
            if (now.glyphs != then.glyphs || now.scores.size() != n || now.apart.size() != n * n ||
                then.sums.size() != n)
                continue;
            const size_t a = best(now.scores);
            size_t b = 0;
            for (size_t i = 1; i < n; i++) {
                if (then.sums[i] > then.sums[b]) b = i;
            }
            if (a == b || now.apart[a * n + b] <= 1e-6f || then.apart[b * n + a] <= 1e-6) continue;
            const double nowMargin = (now.scores[a] - now.scores[b]) / now.apart[a * n + b];
            const double thenMargin = (then.sums[b] - then.sums[a]) / then.apart[b * n + a];
            if (nowMargin >= change && thenMargin >= change * fade) {
                why = std::string("glyph ") + now.glyphs[a] + " for " + then.glyphs[b];
                break;
            }
        }
    }
    if (why.empty() && unclear) return false;
    if (!why.empty()) {
        // the rows' texts by label keep their own say on another rock
        std::vector<LineText> kept[4];
        if (byLabel_) {
            for (int k = 0; k < 4; k++) kept[k].swap(labels_[k]);
        }
        clear();
        if (byLabel_) {
            for (int k = 0; k < 4; k++) labels_[k].swap(kept[k]);
        }
        if (why != "first") restarts_++;
        why_ = why;
    }
    looks_++;
    toneMapped_ = look.toneMapped;
    // Words that are neither none nor the one modifier say nothing about it.
    // On the recording of 17 November 2026 the Golem's resistance line had
    // two words before its figure on 17 of its 27 looks, and each such look
    // kept the rock from being given - unless the row's text by line tells
    // (wordsOf).
    if (look.resWords >= 0 && look.resWords <= 1) resWords_ = look.resWords;
    if (look.instWords >= 0 && look.instWords <= 1) instWords_ = look.instWords;
    // which figures this look went into: the rock is given only on a look
    // that went into all three, so a rock settled earlier is not given again
    // on a look of something else
    bool took[FIGURES] = {};
    for (int k = 0; k < FIGURES; k++) {
        const FiveFigure& f = *in[k];
        Figure& fig = figures_[k];
        if (!f.seen || !f.whole || f.places.empty()) continue;
        // one shape to the sums of a figure
        if (fig.looks > 0 && shapeOfText(f.text) != fig.shape) continue;
        if (fig.looks == 0) {
            fig = Figure();
            fig.shape = shapeOfText(f.text);
            for (const FivePlace& p : f.places) {
                Place place;
                place.glyphs = p.glyphs;
                place.sums.assign(p.glyphs.size(), 0.0);
                place.apart.assign(p.glyphs.size() * p.glyphs.size(), 0.0);
                fig.places.push_back(place);
            }
        }
        // a place whose glyphs could not all be tried this time leaves the
        // look out of this figure
        bool fits = f.places.size() == fig.places.size();
        for (size_t g = 0; fits && g < f.places.size(); g++) {
            fits = f.places[g].glyphs == fig.places[g].glyphs && f.places[g].scores.size() == f.places[g].glyphs.size() &&
                   f.places[g].apart.size() == fig.places[g].apart.size();
        }
        if (!fits) continue;
        for (size_t g = 0; g < f.places.size(); g++) {
            const FivePlace& p = f.places[g];
            Place& sum = fig.places[g];
            for (size_t i = 0; i < sum.sums.size(); i++) sum.sums[i] = sum.sums[i] * fade + p.scores[i];
            for (size_t i = 0; i < sum.apart.size(); i++) sum.apart[i] = sum.apart[i] * fade + p.apart[i];
            if (p.counters >= 0) {
                sum.counters = sum.counters * fade + p.counters;
                sum.countersWeight = sum.countersWeight * fade + 1;
            }
        }
        fig.weight = fig.weight * fade + 1;
        fig.looks++;
        took[k] = true;
    }
    // The second reader's texts of each figure that took the look fade with
    // its sums, and so do the votes on the words in front of it
    for (int k = 0; k < FIGURES; k++) {
        if (!took[k]) continue;
        for (LineText& l : figures_[k].lines) l.weight *= fade;
    }
    for (int row = 0; row < 2; row++) {
        if (!took[row == 0 ? RES : INST]) continue;
        for (LineText& v : words_[row]) v.weight *= fade;
    }
    for (Figure& f : figures_) judge(f);
    // ...and then the rows the rock still needs, read by line where the
    // look carries them unread: the mass, the resistance and the
    // instability only while the rock is not settled, each where its figure
    // took the look and is open (rowOpen), and none after the rock settles;
    // the volume, for the rock's SCU, wherever it took the look and is not
    // settled. A row costs the second reader 50-60 ms, and the app looks
    // every 0.7 s; reading all four on every look took the bench's looks
    // from 340 to 580-640 ms. On the bench sets this read 1.1 to 3.0 rows
    // per look where all were 2.7 to 3.6, settled the same rocks and kept
    // the volume with them (NOTES_five_glyph, round 2).
    auto readRow = [&](int k) {
        FiveFigure& row = k == MASS ? last_.mass : k == RES ? last_.res : k == INST ? last_.inst : last_.volume;
        if (row.lineMean < 0 && lines_ && lines_->ready() && !row.row.empty()) {
            const TextLineReader::Line read = lines_->read(row.row);
            row.lineText = read.text;
            row.lineMean = (float)read.mean;
            row.lineLeast = (float)read.least;
        }
        if (row.lineMean < 0) return;
        static const char* names[] = {"m", "r", "i", "v"};
        // the text for the note, cut short where no character is cut in two
        size_t cut = (std::min)(row.lineText.size(), (size_t)24);
        while (cut > 0 && cut < row.lineText.size() && (static_cast<unsigned char>(row.lineText[cut]) & 0xC0) == 0x80) cut--;
        lastRows_ += std::string(" ") + names[k] + "'" + row.lineText.substr(0, cut) + "'";
        takeRow(k, row, took, k == RES ? look.resWords : k == INST ? look.instWords : -1);
        judge(figures_[k]);
        if (k == RES) judge(figures_[RES_DELTA]);
        if (k == INST) judge(figures_[INST_DELTA]);
    };
    RockStats settled;
    bool volumeTried = false;
    if (!rockOf(settled)) {
        for (int k : {MASS, RES, INST, VOLUME}) {
            if (!rowOpen(k, took)) continue;
            volumeTried = volumeTried || k == VOLUME;
            readRow(k);
            if (rockOf(settled)) break;
        }
    }
    if (!volumeTried && rowOpen(VOLUME, took)) readRow(VOLUME);

    // A modifier the panel changes within one rock: on the bank of 15
    // November 2026 a 929 kg rock's instability read -34%, -35% and -34%
    // again within a minute, and its settled text held until the sums
    // started again. So where this look's own glyphs read the modifier
    // otherwise than the rock has it, its row is read again (its text adds
    // no vote), and where the line reads what the glyphs read, sure of
    // itself, that is the rock's modifier from now on. While such a change
    // holds, a look with no modifier glyphs of its own has its row read too,
    // and the line's modifier, if it is the settled text or the changed one,
    // is the newest. On the bench sets this changed no settled rock and no
    // look with a truth (NOTES_five_glyph, round 3).
    static const double flipSure = steadyEnv("SCMINER_FIVE_LINE_SURE", 0.90);
    auto rowText = [&](int k) -> const FiveFigure& {
        FiveFigure& row = k == RES ? last_.res : last_.inst;
        if (row.lineMean < 0 && lines_ && lines_->ready() && !row.row.empty()) {
            const TextLineReader::Line read = lines_->read(row.row);
            row.lineText = read.text;
            row.lineMean = (float)read.mean;
            row.lineLeast = (float)read.least;
            size_t cut = (std::min)(row.lineText.size(), (size_t)24);
            while (cut > 0 && cut < row.lineText.size() && (static_cast<unsigned char>(row.lineText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += std::string(" ") + (k == RES ? "r" : "i") + "'" + row.lineText.substr(0, cut) + "'";
        }
        return row;
    };
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST, d = row == 0 ? RES_DELTA : INST_DELTA;
        const Figure& f = figures_[d];
        const FiveFigure& own = row == 0 ? look.resDelta : look.instDelta;
        float v = 0;
        if (!took[d] || !f.settled || !fiveDelta(own.text, v)) continue;
        if (own.text == (flips_[row].empty() ? f.text : flips_[row])) continue;
        const FiveFigure& read = rowText(k);
        std::string value, modifier;
        if (read.lineMean < 0 || !fiveLineFigure(read.lineText, row == 0 ? FiveRow::RES : FiveRow::INST, value, modifier))
            continue;
        if (modifier == own.text && read.lineMean >= flipSure)
            flips_[row] = own.text == f.text ? std::string() : own.text;
    }
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST, d = row == 0 ? RES_DELTA : INST_DELTA;
        const Figure& f = figures_[d];
        if (flips_[row].empty() || !f.settled || !took[k] || (row == 0 ? look.resWords : look.instWords) == 1) continue;
        const FiveFigure& read = rowText(k);
        if (read.lineMean < 0) continue;
        const std::string modifier = signedModifier(read.lineText, row == 0 ? FiveRow::RES : FiveRow::INST);
        if ((modifier == f.text || modifier == flips_[row]) && modifier != flips_[row] && read.lineMean >= flipSure)
            flips_[row] = modifier == f.text ? std::string() : modifier;
    }

    // The rock: given on a look that went into all three figures
    RockStats r;
    const bool built = took[MASS] && took[RES] && took[INST] && rockOf(r);
    // ...or, read by label (readByLabel), on a look that gives no rock
    // otherwise. The rows of the figures the sums have not settled or that
    // missed this look, and the volume while open, are read by line where
    // their labels stand, whatever the glyphs found there
    // (FiveFigure::labelRow), and each text is tallied over the rock's looks,
    // fading as the sums do. The tallies are kept when the sums start again
    // - the glyphs' figures come and go with the light - and emptied where a
    // mass read sure differs from their best by more than one numeral or in
    // length. A figure the sums leave open is taken from its tally: the text
    // read on two looks or more, three times as often (faded) as any other,
    // the line sure of itself at 0.85 on average, and every glyph of it open
    // in the sums where those have the figure; one the sums settled that
    // missed this look only where this look's row says the same. The
    // modifiers come from the glyphs and the rows as before (rockOf), and the
    // stand-in is held as below. On the seven bench sets this settled 3 more
    // rocks of 138 - one each of the recording, the bank and the pm hold-out
    // - none wrong; at 0.80 two more and one wrong, an instability the sums
    // had settled before its modifier came (NOTES_five_glyph, round 5).
    bool viaLabel = false;
    std::string labelVolume;   // this look's volume by label, for the checks below
    if (!built && byLabel_) {
        static const double labelSure = steadyEnv("SCMINER_FIVE_LABEL_SURE", 0.85);
        static const double lineOver = steadyEnv("SCMINER_FIVE_LINE_OVER", 3.0);
        static const int least = (int)steadyEnv("SCMINER_FIVE_STEADY_LOOKS", 2);
        static const char* tags[] = {"bm", "br", "bi", "bv"};
        FiveFigure* rows[4] = {&last_.mass, &last_.res, &last_.inst, &last_.volume};
        const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
        std::string value[4];
        float sure[4] = {-1, -1, -1, -1};
        for (int k : {MASS, RES, INST, VOLUME}) {
            if (figures_[k].settled && (k == VOLUME || took[k])) continue;
            FiveFigure& row = *rows[k];
            if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
                const TextLineReader::Line read = lines_->read(row.labelRow);
                row.labelText = read.text;
                row.labelMean = (float)read.mean;
                row.labelLeast = (float)read.least;
                size_t cut = (std::min)(row.labelText.size(), (size_t)24);
                while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
                lastRows_ += std::string(" ") + tags[k] + "'" + row.labelText.substr(0, cut) + "'";
            }
            std::string v, modifier;
            float x = 0;
            if (row.labelMean < 0 || !fiveLineFigure(row.labelText, kinds[k], v, modifier) || v.empty()) continue;
            if (!(k == MASS ? fiveWhole(v, x) : k == RES ? fivePercent(v, x) : k == INST ? fiveTwoPlaces(v, x) : fiveVolume(v, x)))
                continue;
            value[k] = v;
            sure[k] = row.labelMean;
        }
        auto bestOf = [](const std::vector<LineText>& texts, double& rest) -> const LineText* {
            const LineText* best = nullptr;
            double all = 0;
            for (const LineText& l : texts) {
                all += l.weight;
                if (!best || l.weight > best->weight) best = &l;
            }
            rest = best ? all - best->weight : 0;
            return best;
        };
        if (sure[MASS] >= labelSure) {
            double rest = 0;
            const LineText* best = bestOf(labels_[MASS], rest);
            if (best && best->text != value[MASS] &&
                (best->text.size() != value[MASS].size() || numeralsOff(best->text, value[MASS]) > 1)) {
                for (std::vector<LineText>& l : labels_) l.clear();
            }
        }
        for (int k = 0; k < 4; k++) {
            if (sure[k] < 0) continue;
            for (LineText& l : labels_[k]) l.weight *= fade;
            auto it = std::find_if(labels_[k].begin(), labels_[k].end(), [&](const LineText& l) { return l.text == value[k]; });
            if (it == labels_[k].end()) {
                labels_[k].push_back(LineText{value[k]});
                it = labels_[k].end() - 1;
            }
            it->weight += 1;
            it->looks++;
            it->certainty += sure[k];
        }
        if (sure[VOLUME] >= 0) labelVolume = value[VOLUME];
        // the tally's text of a figure where it stands and the sums leave
        // every glyph of it open, where they have the figure; "" where not
        auto standing = [&](int k) -> std::string {
            double rest = 0;
            const LineText* best = bestOf(labels_[k], rest);
            if (!best || best->looks < least || (rest > 0 && best->weight < lineOver * rest) ||
                best->certainty / best->looks < labelSure)
                return "";
            const Figure& f = figures_[k];
            if (f.looks > 0 && !f.places.empty()) {
                if ((f.settled && f.text != best->text) || best->text.size() != f.places.size()) return "";
                for (size_t i = 0; i < f.places.size(); i++) {
                    if (!open(f.places[i], best->text[i], f.weight)) return "";
                }
            }
            return best->text;
        };
        bool ok = true;
        std::string text[3];
        for (int k : {MASS, RES, INST}) {
            const Figure& f = figures_[k];
            // the look carries each figure: its glyphs took it, or its row by
            // label read one; a figure settled before that this look's glyphs
            // missed, where its row says the same
            if (!took[k] && sure[k] < 0)
                ok = false;
            else if (f.settled)
                ok = took[k] || value[k] == f.text;
            else
                ok = !(text[k] = standing(k)).empty();
            if (!ok) break;
        }
        if (ok) {
            std::string savedText[3], by;
            bool savedSettled[3] = {};
            for (int k : {MASS, RES, INST}) {
                savedText[k] = figures_[k].text;
                savedSettled[k] = figures_[k].settled;
                if (figures_[k].settled) continue;
                figures_[k].text = text[k];
                figures_[k].settled = true;
                by += std::string(by.empty() ? "" : ",") + (k == MASS ? "m" : k == RES ? "r" : "i");
            }
            viaLabel = rockOf(r);
            for (int k : {MASS, RES, INST}) {
                figures_[k].text = savedText[k];
                figures_[k].settled = savedSettled[k];
            }
            if (viaLabel) {
                labelled_ = by;
                float v = 0;
                const std::string volume = r.scu > 0 ? std::string() : standing(VOLUME);
                if (!volume.empty() && fiveVolume(volume, v) && v > 0) r.scu = v;
            }
        }
    }
    // ...or, read by label, on this one look alone where its composition
    // vouches for it (byOneLook): the mass, the volume, the resistance and
    // the instability as their rows by label read, where the composition's
    // lines read by line add up to 100 and the mass is the volume times
    // their densities (fiveMassFits) - which a numeral too many, a rock
    // behind or a figure of the stand-in does not pass -, the words in
    // front of the resistance and the instability as the glyphs see them on
    // this look, and each figure's own row by line the same. Most sightings
    // are one or two looks long: on the seven bench sets this settled 13 more
    // of 146 (96), 12 of them on the app's own pictures, none wrong; without
    // the own rows 5 wrong, the bank's 8 for 0 among them (NOTES_five_glyph,
    // round 6).
    // Where that gives nothing, the same on two readings of each figure that
    // agree: its row by label, its own row, its row by label on a cut three
    // units tighter (another cut and scale), read only here (byTwoReadings)
    // - a speck after the figure left out, a speck read as a numeral before
    // it outvoted by the two other readings, a row the glyphs found no
    // figure in read alike on both cuts. On the six tuning sets this
    // settled 7 more of 128 sightings (83 -> 90), none wrong (four looks
    // of other rocks inside the bank's truth ranges show what their panels
    // show); the hold-out none more of 18 (NOTES_five_glyph, round 7).
    bool oneLook = false;
    if (!built && !viaLabel && byLabel_) {
        oneLook = byOneLook(look, r);
        if (oneLook) labelled_ = "one look";
        else if ((oneLook = byTwoReadings(look, r))) labelled_ = "two readings";
    }
    if (!built && !viaLabel && !oneLook) return false;
    // ...and only where the panel stands as large as the readers read it
    // right at. On the bench frames resampled to a 16:9 screen of 1920x1080
    // the panels stood at 0.68 to 0.83 of the Prospector's at 1440 lines and
    // the readers misread the round numerals there - with the rules above
    // (independent evidence, the exact ice check) still 26102 for 26182 at
    // 0.731 and 98% for 96% at 0.720, and nothing wrong from 0.74 on, in two
    // layouts, at one look a second and at the app's own look times; the
    // smallest panel a native set settled is 0.853. So 0.74 (round 10's
    // calibration: the resampled frames are harsher than the game's own
    // 1080 lines; it was 0.845 before, NOTES_five_glyph rounds 9-11). Under
    // that size the look still counts in the sums, but no rock is given on
    // it: quiet, not wrong.
    static const double smallest = steadyEnv("SCMINER_FIVE_SMALLEST", 0.74);
    if (look.scale > 0 && look.scale < smallest) {
        held_ = "a panel too small to read";
        return false;
    }
    // ...where its figures can be a rock's (a resistance over 100 % fivePercent
    // takes from neither reader). Before the game has worked out what a rock
    // holds, the panel shows a stand-in: the rock's volume as its mass - its
    // SCU times the kilograms of an SCU at density 1, 142.857 or Nyx I's
    // 13.141 - and 0 % and 0.00, for a second or two, at times half a minute
    // (RockScans::notScannedYet). A rock of Raw Ice shows the same figures
    // and is one, so the ore's row is read by line once the figures look so,
    // and a name of another ore holds the rock; no name read holds nothing,
    // as in the 4.10 view. On the seven bench sets this held 11 looks the
    // steadier gave: four rocks of the bank (Tin 245 kg at 18.67 SCU,
    // Aslarite, Titanium, Laranite), one of the hold-out, three whose truth
    // records the stand-in; the 0 % / 0.00 ice rocks all passed, their ore
    // read as ice (NOTES_five_glyph, round 5).
    float scu = r.scu;
    if (scu <= 0) {
        // this look's volume: its row by label where the rock was read so,
        // its row by line where read, else its glyphs where sure
        std::string value, modifier;
        float v = 0;
        if (viaLabel && !labelVolume.empty() && fiveVolume(labelVolume, v))
            scu = v;
        else if (last_.volume.lineMean >= 0 && fiveLineFigure(last_.volume.lineText, FiveRow::VOLUME, value, modifier) &&
                 fiveVolume(value, v))
            scu = v;
        else if (look.volume.sure && fiveVolume(look.volume.text, v))
            scu = v;
    }
    const bool noneOfThem = r.resistance < 0.5f && r.instability < 0.005f && r.resistanceDelta == 0 && r.instabilityDelta == 0;
    if (scu <= 0) {
        // ...and where none of those has it, the volume's row where its label
        // stands, read by line now: on the app's pictures the Golem's
        // stand-in (3755 kg, 0 %, 0.00) was given on a look whose volume the
        // glyphs did not find (NOTES_five_glyph, round 5); the composition's
        // check below wants it as well
        FiveFigure& row = last_.volume;
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            size_t cut = (std::min)(row.labelText.size(), (size_t)24);
            while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += " bv'" + row.labelText.substr(0, cut) + "'";
        }
        std::string value, modifier;
        float v = 0;
        if (row.labelMean >= 0 && fiveLineFigure(row.labelText, FiveRow::VOLUME, value, modifier) && fiveVolume(value, v))
            scu = v;
    }
    bool volumeAsMass = false;
    if (scu > 0 && noneOfThem) {
        for (const RockModel* model : {&ROCKS_USUAL, &ROCKS_V5}) {
            volumeAsMass = volumeAsMass || std::fabs(r.mass - scu * model->kgPerScuAtDensityOne) <=
                                               (std::max)(1.5f, 0.006f * r.mass);
        }
    }
    if (volumeAsMass) {
        // a name as oreByLine takes one (LINE_ORE_SURE): a name has no format to gate it
        static constexpr double ORE_SURE = 0.70;
        FiveFigure& oreRow = last_.ore;
        if (ore_.empty() && oreRow.lineMean < 0 && lines_ && lines_->ready() && !oreRow.row.empty()) {
            const TextLineReader::Line read = lines_->read(oreRow.row);
            oreRow.lineText = read.text;
            oreRow.lineMean = (float)read.mean;
            oreRow.lineLeast = (float)read.least;
            size_t cut = (std::min)(oreRow.lineText.size(), (size_t)24);
            while (cut > 0 && cut < oreRow.lineText.size() && (static_cast<unsigned char>(oreRow.lineText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += " o'" + oreRow.lineText.substr(0, cut) + "'";
        }
        if (ore_.empty() && oreRow.lineMean >= ORE_SURE) ore_ = snapOreName(oreRow.lineText);
        if (!ore_.empty() && ore_ != "Ice") {
            held_ = "the scan's stand-in, " + ore_;
            return false;
        }
    }
    // ...and where its mass is its volume times its composition's densities
    // (fiveMassFits) by the list's lines read by line - a mass read wrong, a
    // rock behind or the figures of two rocks are held, and so is the
    // stand-in whose list is the inert rest alone. The list is read once for
    // the rock and again where it does not fit (the list of a rock the sums
    // did not part from); where the lines give no list adding up to 100,
    // nothing is held. On the app's pictures of 17 November 2026 the lines
    // by line read 97 per cent of the shares right and named no ore wrong;
    // on the seven bench sets the check rejected none of 533 looks whose
    // mass and SCU by label were right, and caught 24 of 29 masses one look
    // by label read wrong on the app's pictures (NOTES_five_glyph, round 6).
    if (scu > 0 && r.mass > 0) {
        if (massFits(r.mass, scu) == 0) {
            held_ = "the mass against the composition";
            return false;
        }
        const bool inertOnly = !list_.empty() && std::all_of(list_.begin(), list_.end(), [](const auto& l) { return l.second == "Inert"; });
        if (volumeAsMass && inertOnly) {
            held_ = "the scan's stand-in, by its list";
            return false;
        }
    }
    rock = r;
    return true;
}

void FiveSteadier::takeRow(int k, const FiveFigure& read, const bool* took, int lookWords) {
    auto vote = [](std::vector<LineText>& votes, const std::string& text, double certainty) {
        auto it = std::find_if(votes.begin(), votes.end(), [&text](const LineText& l) { return l.text == text; });
        if (it == votes.end()) {
            votes.push_back(LineText{text});
            it = votes.end() - 1;
        }
        it->weight += 1;
        it->looks++;
        it->certainty += certainty;
    };
    const FiveRow kind = k == MASS ? FiveRow::MASS : k == RES ? FiveRow::RES : k == INST ? FiveRow::INST : FiveRow::VOLUME;
    const int delta = k == RES ? RES_DELTA : k == INST ? INST_DELTA : -1;
    // the figure's own text from its row, a modifier's from the row it
    // stands in
    std::string value, modifier;
    if (fiveLineFigure(read.lineText, kind, value, modifier)) {
        if (took[k] && !value.empty()) vote(figures_[k].lines, value, read.lineMean);
        if (delta >= 0 && took[delta] && !modifier.empty()) vote(figures_[delta].lines, modifier, read.lineMean);
    }
    // The row often drops the modifier's sign ("35%145.70" for -35% 145.70,
    // on about half the looks of a rock of 15 November 2026). An unsigned
    // modifier right before the figure votes for the modifier the glyphs'
    // sums read, where those read a sign and the same numerals: the
    // numerals by line, the sign by the glyphs. On the bank this settled 2
    // rocks more, none wrong, and nothing else changed (NOTES_five_glyph,
    // round 3).
    if (delta >= 0 && took[delta] && modifier.empty()) {
        const std::string numerals = unsignedModifier(read.lineText, kind);
        std::string sums;
        for (const Place& p : figures_[delta].places) {
            const size_t n = p.glyphs.size();
            if (n == 0 || p.sums.size() != n) {
                sums.clear();
                break;
            }
            size_t b = 0;
            for (size_t i = 1; i < n; i++) {
                if (p.sums[i] > p.sums[b]) b = i;
            }
            sums += p.glyphs[b];
        }
        if (!numerals.empty() && sums.size() >= 3 && (sums[0] == '+' || sums[0] == '-') && sums.substr(1) == numerals)
            vote(figures_[delta].lines, sums, read.lineMean);
    }
    // ...and where the glyph reader saw two words in front of the
    // resistance or the instability, what the row's text says of them
    // (fiveLineWords), tallied with the figure. On the recording of 17
    // November 2026 such looks held 15 of its 27 rocks: specks before the
    // Golem's figures ("* 0%", "~0.00"), each read by line with nothing in
    // front of the figure.
    if (delta >= 0 && took[k] && lookWords == 2) {
        std::string said;
        if (fiveLineWords(read.lineText, kind, read.text, said) >= 0) vote(words_[k == RES ? 0 : 1], said, read.lineMean);
    }
}

bool FiveSteadier::rowOpen(int k, const bool* took) const {
    if (k == MASS || k == VOLUME) return took[k] && !figures_[k].settled;
    const int delta = k == RES ? RES_DELTA : INST_DELTA;
    if (!took[k] && !took[delta]) return false;
    std::string lineModifier;
    const int words = wordsOf(k == RES ? 0 : 1, lineModifier);
    return !figures_[k].settled || words < 0 || (words == 1 && lineModifier.empty() && !figures_[delta].settled);
}

bool FiveSteadier::rockOf(RockStats& rock) const {
    // the three figures settled, and the modifier in front of the
    // resistance and the instability settled where one stands
    const Figure& mass = figures_[MASS];
    const Figure& res = figures_[RES];
    const Figure& inst = figures_[INST];
    if (!mass.settled || !res.settled || !inst.settled) return false;
    std::string resLine, instLine;
    const int resWords = wordsOf(0, resLine), instWords = wordsOf(1, instLine);
    if (resWords < 0 || instWords < 0) return false;
    if (resWords == 1 && resLine.empty() && !figures_[RES_DELTA].settled) return false;
    if (instWords == 1 && instLine.empty() && !figures_[INST_DELTA].settled) return false;
    RockStats r;
    r.deltasRead = true;
    float v = 0;
    if (!fiveWhole(mass.text, v) || v <= 0) return false;
    r.mass = v;
    if (!fivePercent(res.text, r.resistance) || !fiveTwoPlaces(inst.text, r.instability)) return false;
    // the glyphs' modifier, or the newest the panel changed it to (add)
    const std::string& resGlyphs = flips_[0].empty() ? figures_[RES_DELTA].text : flips_[0];
    const std::string& instGlyphs = flips_[1].empty() ? figures_[INST_DELTA].text : flips_[1];
    if (resWords == 1 && !fiveDelta(resLine.empty() ? resGlyphs : resLine, r.resistanceDelta)) return false;
    if (instWords == 1 && !fiveDelta(instLine.empty() ? instGlyphs : instLine, r.instabilityDelta)) return false;
    r.resistanceAdjusted = r.resistanceDelta != 0;
    if (figures_[VOLUME].settled && fiveVolume(figures_[VOLUME].text, v) && v > 0) r.scu = v;
    rock = r;
    return true;
}

std::string FiveSteadier::note() const {
    std::string out = "steady " + std::to_string(looks_) + " looks";
    const char* names[FIGURES] = {"m", "r", "i", "v", "rd", "id"};
    for (int k = 0; k < FIGURES; k++) {
        const Figure& f = figures_[k];
        if (f.looks == 0) continue;
        out += std::string(" ") + names[k] + "=" + f.text + (f.settled ? "" : "?") + "/" + std::to_string(f.looks);
    }
    std::string byLine;
    for (int k = 0; k < FIGURES; k++) {
        if (figures_[k].looks > 0 && figures_[k].byLine) byLine += std::string(byLine.empty() ? "" : ",") + names[k];
    }
    if (!byLine.empty()) out += " by line " + byLine;
    if (!labelled_.empty()) out += " by label " + labelled_;
    out += " w" + std::to_string(resWords_) + std::to_string(instWords_);
    for (int row = 0; row < 2; row++) {
        std::string modifier;
        const int glyphs = row == 0 ? resWords_ : instWords_;
        if ((glyphs < 0 || glyphs > 1) && wordsOf(row, modifier) >= 0)
            out += std::string(" line words ") + (row == 0 ? "r " : "i ") + (modifier.empty() ? "none" : modifier);
    }
    for (int row = 0; row < 2; row++) {
        if (!flips_[row].empty()) out += std::string(" changed ") + (row == 0 ? "rd " : "id ") + flips_[row];
    }
    if (!why_.empty()) out += " (" + why_ + ", " + std::to_string(restarts_) + " again)";
    if (!held_.empty()) out += " held: " + held_;
    if (!lastRows_.empty()) out += "; lines" + lastRows_;
    return out;
}

}  // namespace SCMiner
