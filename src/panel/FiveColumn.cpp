// Where the 5.0 panel stands: its layouts beside the reticle and in the MOLE
// turret's row, the ink it is looked for in, the label column found as a
// picture (findColumn), and the regions cut from it for the list and the
// panel's picture. No figure is read here.

#include "PanelFive.h"

#include "DevSwitch.h"
#include "MiningHardware.h"
#include "MiningLocations.h"
#include "PanelFiveLetters.h"
#include "PanelFiveShapes.h"
#include "PanelLabels.h"
#include "RockContents.h"
#include "ScanPanel.h"
#include "TextLineReader.h"
#include "TextTools.h"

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
#include "../net/NetKernels.h"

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
// Before and after the opening a strip of rows at a time, so that what the
// steps hand on stays in the processor's cache: whole pictures of it were more
// than half of the ink's 6.3 ms at 1440 lines (24 December 2026).
void inkInto(const cv::Mat& bgr, double s, cv::Mat ink) {
    constexpr int STRIP = 32;
    cv::Mat high(bgr.size(), bgr.depth()), ground, over;
    std::vector<cv::Mat> planes;
    for (int y = 0; y < bgr.rows; y += STRIP) {
        const cv::Range rows(y, (std::min)(y + STRIP, bgr.rows));
        cv::Mat brightest = high.rowRange(rows);
        cv::split(bgr.rowRange(rows), planes);
        cv::max(planes[0], planes[1], brightest);
        cv::max(brightest, planes[2], brightest);
    }
    const int k = (std::max)(9, (int)std::lround(15 * s) | 1);
    cv::morphologyEx(high, ground, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k)));
    for (int y = 0; y < bgr.rows; y += STRIP) {
        const cv::Range rows(y, (std::min)(y + STRIP, bgr.rows));
        cv::Mat floats = ink.rowRange(rows);
        cv::subtract(high.rowRange(rows), ground.rowRange(rows), over);
        over.convertTo(floats, CV_32F);
    }
}

cv::Mat inkOf(const cv::Mat& bgr, double s) {
    cv::Mat ink(bgr.size(), CV_32F);
    inkInto(bgr, s, ink);
    return ink;
}

}  // namespace five_detail

namespace {

const FiveShape* shapeOf(char glyph) {
    for (int i = 0; i < FIVE_SHAPE_COUNT; i++) {
        if (FIVE_SHAPES[i].glyph == glyph && FIVE_SHAPES[i].width > 0) return &FIVE_SHAPES[i];
    }
    return nullptr;
}

// The game's label column - MASS:, RESISTANCE:, INSTABILITY: - as a picture at
// size 1: the generated one, or for the bench one cut off a frame
// (SCMINER_FIVE_SEED=<frame>|<labels x>|<MASS top>)
const cv::Mat& gameColumnShape() {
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

// A cut of the game's column: `height` units of a row from its top, the
// columns `from` to `to`
cv::Mat gameCut(int row, int from, int to, int height) {
    return gameColumnShape()(cv::Rect(from, row * LABEL_ROWS_APART, to - from, height));
}

// A label column is set of pieces - cuts of the game's, and letters it has not
// (PanelFiveLetters.h) - on the game's bare ground
struct LabelPiece {
    cv::Mat ink;
    int row, x;
};

cv::Mat columnOfPieces(const std::vector<LabelPiece>& pieces, int width) {
    constexpr float LABEL_GROUND = 5.4f;   // the median of what is under 20 in the game's column
    cv::Mat column(COLUMN_H, width, CV_32F, cv::Scalar(LABEL_GROUND));
    for (const LabelPiece& p : pieces)
        p.ink.copyTo(column(cv::Rect(p.x, p.row * LABEL_ROWS_APART, p.ink.cols, p.ink.rows)));
    return column;
}

// A letter of a label, or its colon, with the gap before it: the game's column
// has thirteen - its three words are these cuts side by side, to the unit
cv::Mat labelLetter(char letter) {
    struct Cut {
        char letter;
        int row, from, to;
    };
    static constexpr Cut CUTS[] = {{'M', 0, 1, 13},  {'S', 0, 33, 43}, {':', 0, 43, 50}, {'R', 1, 1, 11},
                                   {'E', 1, 11, 21}, {'N', 1, 64, 74}, {'C', 1, 74, 83}, {'T', 2, 26, 34},
                                   {'A', 2, 34, 44}, {'B', 2, 44, 54}, {'I', 2, 54, 59}, {'L', 2, 59, 67},
                                   {'Y', 2, 80, 89}};
    for (const Cut& c : CUTS) {
        if (c.letter == letter) return gameCut(c.row, c.from, c.to, FIVE_LETTER_HEIGHT);
    }
    cv::Mat grey;
    for (const FiveLetter& l : FIVE_LETTERS) {
        if (l.letter == letter)
            cv::Mat(FIVE_LETTER_HEIGHT, l.width, CV_8U, const_cast<unsigned char*>(l.grey)).convertTo(grey, CV_32F);
    }
    return grey;
}

// The column of any three words (A to Z), letter by letter, each with its
// colon: at least as wide as the game's, for the bare ground behind a short
// word tells it from a longer one. On 82 recorded looks with their labels set
// anew in seven wordings (23 December 2026) a wording's own column stood at
// 0.90 to 0.93 in the pilot seats, 0.65 to 0.70 over bright ground and 0.67 to
// 0.71 in the MOLE's turret - the game's at 0.92, 0.70 and 0.71 on its own
// labels, and on the others' at 0.59 to 0.88, 0.40 to 0.67 and 0.46 to 0.67.
LabelColumn columnOfWords(const char* name, const PanelLabels& words) {
    constexpr int LABELS_FROM = 1;   // the first letter's cut begins a unit from the shape's edge
    LabelColumn column{name, words, cv::Mat()};
    std::vector<LabelPiece> pieces;
    int width = COLUMN_W;
    for (int row = 0; row < (int)words.size(); row++) {
        int x = LABELS_FROM;
        for (const char letter : words[(size_t)row] + ":") {
            pieces.push_back({labelLetter(letter), row, x});
            x += pieces.back().ink.cols;
        }
        column.ends[(size_t)row] = x - COLUMN_INSET;
        width = (std::max)(width, x + (int)COLUMN_INSET);
    }
    column.shape = columnOfPieces(pieces, width);
    return column;
}

// StarStrings' MASS:, RES:, INST:, known without a file, as a player's
// snapshots of 20 December 2026 have them: MASS: as it is; the R and E of
// RESISTANCE: and the S: of MASS:; the INST of INSTABILITY: and the colon of
// MASS:, two units after the T
cv::Mat columnOfShortLabels() {
    constexpr int ROW = LABEL_ROWS_APART, LAST_ROW = COLUMN_H - 2 * LABEL_ROWS_APART;
    return columnOfPieces({{gameCut(0, 0, COLUMN_W, ROW), 0, 0},
                           {gameCut(1, 0, 22, ROW), 1, 0},
                           {gameCut(0, 34, 50, ROW), 1, 22},
                           {gameCut(2, 0, 34, LAST_ROW), 2, 0},
                           {gameCut(0, 43, 50, LAST_ROW), 2, 36}},
                          COLUMN_W);
}

// The language file's labels, all three empty without, and the columns a look
// searches with them (firstLabels, otherLabels)
struct LabelsKnown {
    PanelLabels ofFile;
    LabelColumn first, other;
};

LabelsKnown labelsKnownWith(const PanelLabels& ofFile) {
    const LabelColumn game = {"game's", gamePanelLabels(), gameColumnShape()};
    if (game.shape.empty()) return {ofFile, game, game};
    if (ofFile != PanelLabels{}) return {ofFile, columnOfWords("file's", ofFile), game};
    return {ofFile, game, {"short labels", {"MASS", "RES", "INST"}, columnOfShortLabels()}};
}

LabelsKnown& labelsKnown() {
    static LabelsKnown known = [] {
        const char* set = DEV_ENV("BEDROCK_PANEL_LABELS");
        std::vector<std::string> texts = TextTools::split(set ? set : "", ',');
        texts.resize(3);
        return labelsKnownWith(panelLabelsOf({texts[0], texts[1], texts[2]}));
    }();
    return known;
}

}  // namespace

const PanelLabels& panelLabels() {
    return labelsKnown().ofFile;
}

namespace five_detail {

const LabelColumn& firstLabels() {
    return labelsKnown().first;
}

const LabelColumn& otherLabels() {
    return labelsKnown().other;
}

bool otherLabelsFirst() {
    LabelsKnown& known = labelsKnown();
    if (known.ofFile == PanelLabels{}) return false;
    std::swap(known.first, known.other);
    return true;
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

// Whether a template is matched in a part of the ink: one smaller than the part
bool smallerThan(const cv::Mat& part, const cv::Mat& templ) {
    return !templ.empty() && templ.cols < part.cols && templ.rows < part.rows;
}

// findColumn's matches: each template in its own part of the ink, its best
// score and place - `sideBySide` on a thread of its own (speed round 1,
// 8 December 2026; an OpenCV loop met inside another runs on the thread it is
// met on), else one after the other on the caller's. The caller takes them in
// the order it always did, so the column found is the same either way. A
// template not smaller than its part is not matched (taken[i] false).
void matchEach(const std::vector<cv::Mat>& parts, const std::vector<cv::Mat>& templs, std::vector<double>& scores,
               std::vector<cv::Point>& at, std::vector<char>& taken, bool sideBySide) {
    const int n = (int)templs.size();
    scores.assign((size_t)n, 0);
    at.assign((size_t)n, cv::Point());
    taken.assign((size_t)n, 0);
    const auto match = [&](const cv::Range& range) {
        for (int i = range.start; i < range.end; i++) {
            const cv::Mat& part = parts[(size_t)i];
            const cv::Mat& templ = templs[(size_t)i];
            if (!smallerThan(part, templ)) continue;
            cv::Mat result;
            cv::matchTemplate(part, templ, result, cv::TM_CCOEFF_NORMED);
            cv::minMaxLoc(result, nullptr, &scores[(size_t)i], nullptr, &at[(size_t)i]);
            taken[(size_t)i] = 1;
        }
    };
    if (sideBySide) cv::parallel_for_(cv::Range(0, n), match, (double)n);
    else match(cv::Range(0, n));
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

// In pieces that cv::resize does not deal out to OpenCV's threads (it does so
// over 2^16 pixels, for 2.3 ms of the processor instead of 0.5), an even number
// of rows each: a last odd one is then rounded as the whole picture's is.
cv::Mat halfSize(const cv::Mat& ink) {
    constexpr double HALF = 0.5;
    constexpr int PIECE = 1 << 16;
    cv::Mat half(cvRound(ink.rows * HALF), cvRound(ink.cols * HALF), ink.type());
    const int rows = (std::max)(2, (PIECE / (std::max)(1, half.cols)) & ~1);
    for (int y = 0; y < half.rows; y += rows) {
        cv::Mat piece = half.rowRange(y, (std::min)(y + rows, half.rows));
        cv::resize(ink.rowRange(2 * y, (std::min)(2 * (y + rows), ink.rows)), piece, cv::Size(), HALF, HALF, cv::INTER_AREA);
    }
    return half;
}

int matchSizes(const cv::Mat& picture, std::vector<cv::Mat> templs, std::vector<double>& scores,
               std::vector<cv::Point>& at, std::vector<char>& taken, bool tiles) {
    const size_t n = templs.size();
    std::vector<TileMatch> found(n);
    if (tiles) found = matchByTiles(picture, templs);
    int told = 0;
    bool left = false;   // whether one is still to be matched
    for (size_t i = 0; i < n; i++) {
        if (found[i].found) {
            templs[i] = cv::Mat();
            told++;
        }
        left = left || smallerThan(picture, templs[i]);
    }
    scores.assign(n, 0);
    at.assign(n, cv::Point());
    taken.assign(n, 0);
    if (left) matchEach(std::vector<cv::Mat>(n, picture), templs, scores, at, taken, !tiles);
    for (size_t i = 0; i < n; i++) {
        if (!found[i].found) continue;
        scores[i] = found[i].score;
        at[i] = found[i].at;
        taken[i] = 1;
    }
    return told;
}

// The label column over a part of the frame's ink, at the sizes given:
// coarse at half size, then about the best place at full size
Column findColumn(const cv::Mat& ink, const cv::Rect& part, const std::vector<double>& scales) {
    return findColumnOf(firstLabels().shape, ink, part, scales);
}

// ...in another shape of the column (otherLabels)
Column findColumnOf(const cv::Mat& shape, const cv::Mat& ink, const cv::Rect& part, const std::vector<double>& scales) {
    Column best;
    if (shape.empty() || part.width < 60 || part.height < 60) return best;
    constexpr double COARSE = 0.5;
    const cv::Mat half = halfSize(ink(part));
    double coarseScale = 0;
    cv::Point coarseAt;
    double coarseScore = -1;
    // every size matched, then taken in turn (matchSizes): by tiles where the
    // CPU has AVX, and then on the look's own thread - six took 51 ms of the
    // processor for 17 of time where one takes 29 for 27 (24 December 2026)
    static const bool tiles = net::cpuHasAvx();
    std::vector<cv::Mat> templs, parts;
    for (double s : scales) templs.push_back(sized(shape, s * COARSE));
    std::vector<double> scores;
    std::vector<cv::Point> places;
    std::vector<char> taken;
    matchSizes(half, templs, scores, places, taken, tiles);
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
    // the five sizes, then taken in turn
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
    matchEach(parts, templs, scores, places, taken, !tiles);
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

// The panel's labels as a language pack writes them - MASS:, RES:, INST:, as
// StarStrings does - beside the reticle, where its file is not known.
// Feedback 9 (20 December 2026, his MOLE pilot seat, SDR 2560x1440): the
// game's column matched his labels at 0.56 to 0.59 - its RESISTANCE: and
// INSTABILITY: run on over bare ground. On his four panel cuts put back and
// made a little softer (the frame at 0.8, at 0.8 and back up, at 0.9, blurred
// by 0.7 px) no rock came in three looks on 7 of 16: the column at 0.51 to
// 0.61 on the list's rows, at a smaller size, or unread. The short column
// stood at 0.81 to 0.95 at his labels on all 20, the cuts as they were with
// them, and each rock came within two looks - 4 of the 13 that came before a
// look later: its size a step under the game's column's.
// Taken as the turret's (turretColumn): at that column's bar, over the game's
// score, where the line reader reads two of MASS, RES and INST beside it. Only
// where the game's column stands at the panel's bar under the sure one, so a
// look on the game's own labels read sure pays nothing.
// That search is a second one over the whole band at nine sizes: side by side
// with bbfacec on the turret's set t03a, 106 of its 152 looks had the game's
// column at 0.50 to 0.85 and took 308 -> 424 ms (31.8 % of the gate's 8,871
// looks stand so, mostly the cockpit's false columns). So until a look of the
// run took a language pack's labels it searches one such look in eight: with
// a panel up a look comes every 0.85 s (RockLookPace.h), so a language pack's
// first panel waits 7 s at most instead of minutes, and a player without one
// pays an eighth. The same with the game's own labels where the file's are
// searched first (otherLabels): the game may not have read the file yet.
constexpr double OTHER_LABELS_BAR = 0.75;   // the turret's bar, for the same shape
constexpr int OTHER_LABELS_SEARCH_EVERY = 8;

}  // namespace five_detail

namespace {

// The run's other labels (setPanelOtherLabels), and the looks since the run
// began, or since it was set, that might have searched for them
struct OtherLabels {
    bool seen = false;
    int eligible = 0;
};
OtherLabels g_otherLabels;

// Whether this look searches for the other labels (besideColumn)
bool searchOtherLabels() {
    if (g_otherLabels.seen) return true;
    return g_otherLabels.eligible++ % five_detail::OTHER_LABELS_SEARCH_EVERY == 0;
}

}  // namespace

void setPanelOtherLabels(bool seen) {
    g_otherLabels = OtherLabels{seen, 0};
}

bool panelOtherLabels() {
    return g_otherLabels.seen;
}

void setPanelLabels(const PanelLabels& labels) {
    labelsKnown() = labelsKnownWith(labels);
    setPanelOtherLabels(false);
}

namespace five_detail {

Column besideColumn(const cv::Mat& bgr, const cv::Mat& ink, const cv::Rect& band, const std::vector<double>& scales,
                    double bar, double sureBar, TextLineReader* lines, std::string& note) {
    note.clear();
    const Column first = findColumn(ink, band, scales);
    if (first.score < bar || first.score >= sureBar || !lines || !lines->ready() || DEV_ENV("SCMINER_FIVE_NO_LINES") ||
        bgr.type() != CV_8UC3 || !searchOtherLabels())
        return first;
    const LabelColumn& labels = otherLabels();
    const Column other = findColumnOf(labels.shape, ink, band, scales);
    if (other.score < OTHER_LABELS_BAR || other.score <= first.score) return first;
    const int words = labelWordsAt(bgr, other.labels, other.scale, *lines, nullptr, &labels.words);
    if (words < LABEL_WORDS_LEAST) return first;
    char text[96];
    std::snprintf(text, sizeof(text), "; by %s (%s %.2f) words %d", labels.name, firstLabels().name, first.score,
                  words);
    note = text;
    g_otherLabels.seen = !otherLabelsFirst();
    return other;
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
    const cv::Mat& labels = firstLabels().shape;
    const cv::Rect box((int)std::lround(column.labels.x - COLUMN_INSET * s),
                       (int)std::lround(column.labels.y - COLUMN_INSET * s), (int)std::lround(labels.cols * s),
                       (int)std::lround(COLUMN_H * s));
    if (s <= 0 || box.area() < 100 || (box & cv::Rect(0, 0, bgr.cols, bgr.rows)) != box ||
        (box & cv::Rect(0, 0, ink.cols, ink.rows)) != box || bgr.type() != CV_8UC3 || ink.type() != CV_32F)
        return false;
    cv::Mat shape;
    cv::resize(labels, shape, box.size(), 0, 0, s < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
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

// Reader round 24 (11 December 2026): on sunlit orange sand (his session of
// 2 December, 145519) the line reader dropped the instability modifier's
// minus on every covering cut of 63 of 318 bright looks ('35%7.02' for
// -35% 7.02; 2 of 716 dark ones), and 20_1656 waited 15 s for a look that
// read it - while the bar stood on the panel, whitish on the orange. This
// voice reads the bar's own pixels, never a text and never a colour table.
// Measured on the 13 truth sets' rows (the modifier right-aligned at the
// layout's deltaEnd dE in lettering about 0.9 of the figures'): the minus a
// bar from dE - 34.5 to dE - 29.5 units, 0.9 units below its numerals'
// centre; a plus a bar from dE - 37 to dE - 29.5 with an arm from 3 units
// above to 3.5 below it. The ink: each of the brightest, the dimmest and
// the three channels less its opening (inkOf); the one whose numerals
// (dE - 21 .. dE - 1, 1 unit above the row's top to 12 below) stand
// clearest over the empty row left of the modifier (dE - 70 .. dE - 40):
// their 90th percentile N at least twice that ground's 98th E. The bar: the
// run of columns between dE - 38 and dE - 29 nearest dE - 31.75 whose ink
// 1.25 units about the bar's height (the numerals' centroid + 0.9) reaches
// max(N / 2, 1.15 E); 2.5 to 5 units long, from dE - 35.75 on, its middle
// column inked over at most 4.5 units, its own row's mean of the column
// peaks 0.6 N or more; clean (under max(0.35 N, E)) 2 to 3.6 units above
// and below its middle (a plus' arm), and 1 to 3.5 units left of it in its
// rows. On the bench rows (i56): seen on 709 of 1000 looks whose cuts read
// the minus, 16 of 68 that dropped it - and on none of 915 rows with a plus
// (74 instability, 841 resistance; 43 of them with the plus dropped)
bool fiveMinusBefore(const cv::Mat& labelRow, double s, cv::Point2d at) {
    if (labelRow.empty() || labelRow.type() != CV_8UC3 || s <= 0 || at.x <= 0 || at.y < 0) return false;
    const int w = labelRow.cols, h = labelRow.rows;
    auto ix = [&](double u) { return (int)std::floor(at.x + u * s + 0.5); };
    auto iy = [&](double v) { return (int)std::floor(at.y + v * s + 0.5); };
    auto near = [](double v) { return (int)std::floor(v + 0.5); };
    const int xa = (std::max)(0, ix(-21)), xb = (std::min)(w, ix(-1) + 1);
    const int ya = (std::max)(0, iy(-1)), yb = (std::min)(h, iy(12) + 1);
    const int ga = (std::max)(0, ix(-70)), gb = (std::min)(w, ix(-40) + 1);
    if (xb - xa < 4 || yb - ya < 4 || gb - ga < 4) return false;
    auto percentile = [](const cv::Mat& m, double q) {
        std::vector<float> v;
        v.reserve(m.total());
        for (int y = 0; y < m.rows; y++) v.insert(v.end(), m.ptr<float>(y), m.ptr<float>(y) + m.cols);
        std::sort(v.begin(), v.end());
        const double pos = q * (double)(v.size() - 1);
        const size_t lo = (size_t)pos;
        return lo + 1 < v.size() ? v[lo] + (v[lo + 1] - v[lo]) * (pos - (double)lo) : (double)v[lo];
    };
    std::vector<cv::Mat> planes;
    cv::split(labelRow, planes);
    const cv::Mat chans[5] = {cv::max(cv::max(planes[0], planes[1]), planes[2]),
                              cv::min(cv::min(planes[0], planes[1]), planes[2]), planes[0], planes[1], planes[2]};
    const int k = (std::max)(9, (int)std::lround(15 * s) | 1);
    const cv::Mat square = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k));
    cv::Mat ink;
    double N = 0, E = 0, clearest = -1;
    for (const cv::Mat& c : chans) {
        cv::Mat ground, diff, f;
        cv::morphologyEx(c, ground, cv::MORPH_OPEN, square);
        cv::subtract(c, ground, diff);
        diff.convertTo(f, CV_32F);
        const double n = percentile(f(cv::Rect(xa, ya, xb - xa, yb - ya)), 0.90);
        const double e = percentile(f(cv::Rect(ga, 0, gb - ga, h)), 0.98);
        if (n / (std::max)(e, 4.0) > clearest) {
            clearest = n / (std::max)(e, 4.0);
            ink = f;
            N = n;
            E = e;
        }
    }
    if (N < 12 || clearest < 2.0) return false;
    const double on = (std::max)(0.5 * N, 1.15 * E), off = (std::max)(0.35 * N, E);
    auto at_ = [&](int y, int x) { return (double)ink.at<float>(y, x); };
    double mass = 0, moment = 0;
    for (int y = ya; y < yb; y++) {
        for (int x = xa; x < xb; x++) {
            if (at_(y, x) >= on) {
                mass += at_(y, x);
                moment += at_(y, x) * y;
            }
        }
    }
    if (mass <= 0) return false;
    const double yc = moment / mass + 0.9 * s;
    const int ma = (std::max)(0, near(yc - 1.25 * s)), mb = (std::min)(h, near(yc + 1.25 * s) + 1);
    if (mb <= ma) return false;
    std::vector<double> mid((size_t)w, 0.0);
    for (int x = 0; x < w; x++) {
        for (int y = ma; y < mb; y++) mid[(size_t)x] = (std::max)(mid[(size_t)x], at_(y, x));
    }
    const int sa = (std::max)(0, ix(-38)), sb = (std::min)(w, ix(-29) + 1);
    const double want = at.x - 31.75 * s;
    int a = -1, b = -1;
    for (int x = sa; x < sb;) {
        if (mid[(size_t)x] < on) {
            x++;
            continue;
        }
        int y = x;
        while (y + 1 < sb && mid[(size_t)y + 1] >= on) y++;
        if (a < 0 || std::fabs((x + y) / 2.0 - want) < std::fabs((a + b) / 2.0 - want)) {
            a = x;
            b = y;
        }
        x = y + 1;
    }
    if (a < 0) return false;
    const double length = (b - a + 1) / s;
    if (length < 2.5 || length > 5.0 || (a - at.x) / s < -35.75) return false;
    // its middle column inked over at most 4.5 units about the bar's height
    const int cc = near((a + b) / 2.0), m0 = near(yc), reach = (int)std::lround(1.5 * s);
    int lo = -1, hi = -1;
    for (int y = (std::max)(0, m0 - reach); y < (std::min)(h, m0 + reach + 1); y++) {
        if (at_(y, cc) >= on) {
            if (lo < 0) lo = y;
            hi = y;
        }
    }
    if (lo < 0) return false;
    while (lo - 1 >= 0 && at_(lo - 1, cc) >= on) lo--;
    while (hi + 1 < h && at_(hi + 1, cc) >= on) hi++;
    if ((hi - lo + 1) / s > 4.5) return false;
    // the bar's own row, and its strength there
    const int r0 = (std::max)(0, near(yc - 2.5 * s)), r1 = (std::min)(h, near(yc + 2.5 * s) + 1);
    if (r1 <= r0) return false;
    int row = r0;
    double best = -1;
    for (int y = r0; y < r1; y++) {
        double sum = 0;
        for (int x = a; x <= b; x++) sum += at_(y, x);
        if (sum / (b - a + 1) > best) {
            best = sum / (b - a + 1);
            row = y;
        }
    }
    double strength = 0;
    for (int x = a; x <= b; x++) {
        double peak = 0;
        for (int y = (std::max)(0, row - 1); y < (std::min)(h, row + 2); y++) peak = (std::max)(peak, at_(y, x));
        strength += peak;
    }
    if (strength / (b - a + 1) < 0.6 * N) return false;
    // clean above and below its middle third, and left of it
    auto most = [&](int y0, int y1, int x0, int x1) {   // [y0, y1) x [x0, x1), -1 where empty
        double m = -1;
        for (int y = (std::max)(0, y0); y < (std::min)(h, y1); y++) {
            for (int x = (std::max)(0, x0); x < (std::min)(w, x1); x++) m = (std::max)(m, at_(y, x));
        }
        return m;
    };
    const int third = (std::max)(1, (int)std::nearbyint((b - a + 1) / 3.0)), one = (std::max)(1, (int)std::lround(s));
    int za = (std::max)(0, a + third - one), zb = (std::min)(w, b - third + one + 1);
    if (zb <= za) {
        za = (std::max)(0, cc - one);
        zb = (std::min)(w, cc + one + 1);
    }
    const double up = most(near(row - 3.6 * s), near(row - 2.0 * s) + 1, za, zb);
    const double down = most(near(row + 2.0 * s), near(row + 3.6 * s) + 1, za, zb);
    const double left = most(near(row - 1.25 * s), near(row + 1.25 * s) + 1, a - (int)std::lround(3.5 * s),
                             (std::max)(0, a - (int)std::lround(1.0 * s)));
    return up >= 0 && up < off && down >= 0 && down < off && left >= 0 && left < off;
}

// Reader round 32 (12 December 2026): fiveMinusBefore's twin for the plus.
// On sunlit ground the line reader drops the modifiers' plus as it drops the
// minus ('24%51%' for +24% 51%), or reads it as a numeral ('424%1%', '724%63%'
// for +24%): the plus stands on the panel all the same. Its own pixels in the
// row cut by label, as fiveMinusBefore reads the minus' - the same inks (each
// of the brightest, the dimmest and the three channels less its opening; the
// one whose numerals stand clearest over the empty row left of the modifier,
// N at least twice E, N 12 or more), the same height (the numerals' centroid
// + 0.9 units) -, and a plus is: the run of columns between dE - 40 and
// dE - 28.5 nearest dE - 33.25 whose ink 1.25 units about that height
// reaches max(N / 2, 1.15 E), 4 to 9.5 units long, from dE - 39 on; its own
// row's column peaks 0.6 N or more; an upright arm through its middle (the
// best of its middle column and one either side) inked unbroken at least 1.6
// units above and 1.6 below that row (a minus' 1.1 at most); the bar's
// columns more than 1.5 units from its middle clean (under max(N / 2,
// 1.15 E)) 2 to 3.6 units above and below it - no numeral's bowl or stem, no
// box -, and its rows clean (under max(0.35 N, E)) 1 to 3.5 units left of it. Replica over round 24's crops
// of the 13 truth sets' rows by label (round32\plus32.py v4): seen on 730 of
// 1020 rows whose modifier has a plus, on none of 1088 with a minus and none
// of 1165 with no modifier
bool fivePlusBefore(const cv::Mat& labelRow, double s, cv::Point2d at) {
    if (labelRow.empty() || labelRow.type() != CV_8UC3 || s <= 0 || at.x <= 0 || at.y < 0) return false;
    const int w = labelRow.cols, h = labelRow.rows;
    auto ix = [&](double u) { return (int)std::floor(at.x + u * s + 0.5); };
    auto iy = [&](double v) { return (int)std::floor(at.y + v * s + 0.5); };
    auto near = [](double v) { return (int)std::floor(v + 0.5); };
    auto whole = [](double v) { return (int)std::floor(v + 0.5); };
    const int xa = (std::max)(0, ix(-21)), xb = (std::min)(w, ix(-1) + 1);
    const int ya = (std::max)(0, iy(-1)), yb = (std::min)(h, iy(12) + 1);
    const int ga = (std::max)(0, ix(-70)), gb = (std::min)(w, ix(-40) + 1);
    if (xb - xa < 4 || yb - ya < 4 || gb - ga < 4) return false;
    auto percentile = [](const cv::Mat& m, double q) {
        std::vector<float> v;
        v.reserve(m.total());
        for (int y = 0; y < m.rows; y++) v.insert(v.end(), m.ptr<float>(y), m.ptr<float>(y) + m.cols);
        std::sort(v.begin(), v.end());
        const double pos = q * (double)(v.size() - 1);
        const size_t lo = (size_t)pos;
        return lo + 1 < v.size() ? v[lo] + (v[lo + 1] - v[lo]) * (pos - (double)lo) : (double)v[lo];
    };
    std::vector<cv::Mat> planes;
    cv::split(labelRow, planes);
    const cv::Mat chans[5] = {cv::max(cv::max(planes[0], planes[1]), planes[2]),
                              cv::min(cv::min(planes[0], planes[1]), planes[2]), planes[0], planes[1], planes[2]};
    const int k = (std::max)(9, (int)std::lround(15 * s) | 1);
    const cv::Mat square = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k));
    cv::Mat ink;
    double N = 0, E = 0, clearest = -1;
    for (const cv::Mat& c : chans) {
        cv::Mat ground, diff, f;
        cv::morphologyEx(c, ground, cv::MORPH_OPEN, square);
        cv::subtract(c, ground, diff);
        diff.convertTo(f, CV_32F);
        const double n = percentile(f(cv::Rect(xa, ya, xb - xa, yb - ya)), 0.90);
        const double e = percentile(f(cv::Rect(ga, 0, gb - ga, h)), 0.98);
        if (n / (std::max)(e, 4.0) > clearest) {
            clearest = n / (std::max)(e, 4.0);
            ink = f;
            N = n;
            E = e;
        }
    }
    if (N < 12 || clearest < 2.0) return false;
    const double on = (std::max)(0.5 * N, 1.15 * E), off = (std::max)(0.35 * N, E);
    auto at_ = [&](int y, int x) { return (double)ink.at<float>(y, x); };
    double mass = 0, moment = 0;
    for (int y = ya; y < yb; y++) {
        for (int x = xa; x < xb; x++) {
            if (at_(y, x) >= on) {
                mass += at_(y, x);
                moment += at_(y, x) * y;
            }
        }
    }
    if (mass <= 0) return false;
    const double yc = moment / mass + 0.9 * s;
    const int ma = (std::max)(0, near(yc - 1.25 * s)), mb = (std::min)(h, near(yc + 1.25 * s) + 1);
    if (mb <= ma) return false;
    std::vector<double> mid((size_t)w, 0.0);
    for (int x = 0; x < w; x++) {
        for (int y = ma; y < mb; y++) mid[(size_t)x] = (std::max)(mid[(size_t)x], at_(y, x));
    }
    // the bar: the run nearest the plus' centre
    const int sa = (std::max)(0, ix(-40)), sb = (std::min)(w, ix(-28.5) + 1);
    const double want = at.x - 33.25 * s;
    int a = -1, b = -1;
    for (int x = sa; x < sb;) {
        if (mid[(size_t)x] < on) {
            x++;
            continue;
        }
        int y = x;
        while (y + 1 < sb && mid[(size_t)y + 1] >= on) y++;
        if (a < 0 || std::fabs((x + y) / 2.0 - want) < std::fabs((a + b) / 2.0 - want)) {
            a = x;
            b = y;
        }
        x = y + 1;
    }
    if (a < 0) return false;
    const double length = (b - a + 1) / s;
    if (length < 4.0 || length > 9.5 || (a - at.x) / s < -39.0) return false;
    // its own row and its strength there
    const int r0 = (std::max)(0, near(yc - 2.5 * s)), r1 = (std::min)(h, near(yc + 2.5 * s) + 1);
    if (r1 <= r0) return false;
    int row = r0;
    double best = -1;
    for (int y = r0; y < r1; y++) {
        double sum = 0;
        for (int x = a; x <= b; x++) sum += at_(y, x);
        if (sum / (b - a + 1) > best) {
            best = sum / (b - a + 1);
            row = y;
        }
    }
    double strength = 0;
    for (int x = a; x <= b; x++) {
        double peak = 0;
        for (int y = (std::max)(0, row - 1); y < (std::min)(h, row + 2); y++) peak = (std::max)(peak, at_(y, x));
        strength += peak;
    }
    if (strength / (b - a + 1) < 0.6 * N) return false;
    // the upright arm through its middle, unbroken above and below its row
    const int cc = near((a + b) / 2.0);
    double up = 0, down = 0;
    for (int x = cc - 1; x <= cc + 1; x++) {
        if (x < 0 || x >= w) continue;
        int top = row, bottom = row;
        while (top - 1 >= 0 && at_(top - 1, x) >= on) top--;
        while (bottom + 1 < h && at_(bottom + 1, x) >= on) bottom++;
        const double u = (row - top) / s, d = (bottom - row) / s;
        if ((std::min)(u, d) > (std::min)(up, down)) {
            up = u;
            down = d;
        }
    }
    if (up < 1.6 || down < 1.6) return false;
    // clean away from the arm above and below the bar, and left of it
    auto most = [&](int y0, int y1, int x0, int x1) {   // [y0, y1) x [x0, x1), -1 where empty
        double m = -1;
        for (int y = (std::max)(0, y0); y < (std::min)(h, y1); y++) {
            for (int x = (std::max)(0, x0); x < (std::min)(w, x1); x++) m = (std::max)(m, at_(y, x));
        }
        return m;
    };
    const int gap = (std::max)(1, whole(1.5 * s));
    const int ua = near(row - 3.6 * s), ub = near(row - 2.0 * s) + 1, da = near(row + 2.0 * s), db = near(row + 3.6 * s) + 1;
    const double ends = (std::max)((std::max)(most(ua, ub, a, cc - gap), most(ua, ub, cc + gap + 1, b + 1)),
                                   (std::max)(most(da, db, a, cc - gap), most(da, db, cc + gap + 1, b + 1)));
    const double left = most(near(row - 1.25 * s), near(row + 1.25 * s) + 1, a - whole(3.5 * s), a - whole(1.0 * s));
    return ends >= 0 && ends < on && left >= 0 && left < off;
}

// fiveThinOne's measures in units of the lettering, set on its replica (round31\voice31.py) over every given look
// of the ten Gatac Hyun sets: a 1 put in where none stands on 0 of 7,001 figures, a dropped 1 back on 105 of 644
namespace {

constexpr double THIN_CUT_FROM = 102.0;    // the row is cut from the labels' 102 units (readPanelFive)
constexpr double THIN_GROUND_FROM = 104;   // the ground: the empty row 104 - 136 units...
constexpr double THIN_GROUND_TO = 136;
constexpr double THIN_GROUND_Q = 0.98;     // ...its 98th percentile E
constexpr double THIN_GROUND_FLOOR = 4.0;
constexpr double THIN_INK_LEFT = 20;       // the figure: 20 units left of its end to 1 past it...
constexpr double THIN_INK_BELOW = 12;      // ...from 1 unit above the row's top to 12 below
constexpr double THIN_INK_Q = 0.90;        // its 90th percentile N
constexpr double THIN_INK_MIN = 12;        // N at least, and at least twice E:
constexpr double THIN_CLEAR_MIN = 2.0;
constexpr double THIN_OPEN = 15;           // the opening's square: 15 units, 9 pixels at least
constexpr int THIN_OPEN_MIN = 9;
constexpr double THIN_LIT_N = 0.5;         // lit: max(N / 2, 1.15 E)
constexpr double THIN_LIT_E = 1.15;
constexpr double THIN_FAINT = 0.6;         // faint: 0.6 of lit (a 7's bar, a 0's joins)
constexpr double THIN_ROWS_FROM = 1.5;     // the figure's rows 1.5 to 10.5 units below its top, halves at 6
constexpr double THIN_ROWS_MID = 6;
constexpr double THIN_ROWS_TO = 10.5;
constexpr int THIN_ROWS_MIN = 4;
constexpr double THIN_MASS_FROM = 104.0;   // figures from 104 (mass) or 176 units (instability), to 236.5
constexpr double THIN_INST_FROM = 176.0;
constexpr double THIN_FIGURES_TO = 236.5;
constexpr double THIN_COLUMN = 0.4;        // a column of the figure: 0.4 of its rows lit
constexpr double THIN_POINT_TO = 12.5;     // a point: lit 10.5 to 12.5 units below the top
constexpr double THIN_TOP_FROM = 0.5;      // the top: 0.5 units above it to 2 below
constexpr double THIN_TOP_TO = 2.0;
constexpr double THIN_END_LEFT = 5;        // last piece: ends <= 5 units left of the figures' end, starts <= 2 right
constexpr double THIN_END_RIGHT = 2;
constexpr double THIN_GAP = 4.5;           // pieces of one figure: gaps under 4.5 units, 8 with a point in the gap
constexpr double THIN_POINT_GAP = 8.0;
constexpr double THIN_ABOVE_FROM = 2.5;    // clean above (2.5 to 0.8 units over the top) and below (12.8 to 14.5)
constexpr double THIN_ABOVE_TO = 0.8;
constexpr double THIN_BELOW_FROM = 12.8;
constexpr double THIN_BELOW_TO = 14.5;
constexpr double THIN_CLEAN_MAX = 0.25;    // ...where at most 0.25 of it is lit
constexpr double THIN_ARM_FROM = 4;        // a 4's arm: rows 4 to 9 units below the top
constexpr double THIN_ARM_TO = 9;
constexpr double THIN_ZERO_GAP = 4.5;      // a 0's sides: joined at top and bottom across 4.5 units at most
constexpr double THIN_WIDTH = 3.6;         // a 1: 3.6 units wide at most...
constexpr double THIN_STEM = 0.85;         // ...lit on 0.85 of each half's rows
constexpr double THIN_SEVEN_BAR = 3.0;     // no 7's bar over 3 units
constexpr double THIN_FOUR_ARM = 2.5;      // no 4's arm over 2.5 units
constexpr double THIN_MAYBE_STEM = 0.6;    // a narrow piece lit so that is no 1 leaves it open
// ...and the tally's on any ground (fiveThinRow; every look of the seven Hyun sets beside round 31's rows, 4,607
// figures: a 1 put in where none stands at 0 of 13,838 places, a dropped 1 back on 319 of 1,424 - 263 with the above)
constexpr double THIN_BAR_WIDTH = 4.5;     // bold lettering: a 1 is a straight bar up to 4.5 units wide (163256: 4.4)...
constexpr int THIN_BAR_PARTIAL = 1;        // ...all its columns but one lit in both halves (a 7's stroke there: 1 or 2 of 5)

}  // namespace

cv::Point2d fiveThinOneEnd(const FiveLook& look, bool mass) {
    constexpr double CUT_ABOVE_TOP = 5.0;     // readPanelFive cuts the rows by label 5 units above their tops
    constexpr double PAST_MODIFIERS = 60.0;   // the figures end 60 units right of the modifiers' (233.5 - 173.5)
    const double s = look.scale;
    if (look.instDeltaAt.x <= 0 || s <= 0) return cv::Point2d(-1, -1);
    // whole pixels as the replica rounds them
    return cv::Point2d(std::floor(look.instDeltaAt.x + PAST_MODIFIERS * s + 0.5),
                       mass ? -std::floor(0.5 - CUT_ABOVE_TOP * s) : std::floor(look.instDeltaAt.y + 0.5));
}

namespace {

// The pieces of a row's figure at the figures' end, as fiveThinOne reads them. `anyGround`: the tally's measures
// (fiveThinRow) - the faint level kept over the ground's own level, a bold 1 a straight bar; else round 31's
FiveThinRow thinRowOf(const cv::Mat& labelRow, double s, cv::Point2d end, bool mass, bool anyGround) {
    FiveThinRow row;
    row.why = "cut";
    if (labelRow.empty() || labelRow.type() != CV_8UC3 || s <= 0 || end.x <= 0 || end.y < 0) return row;
    const int w = labelRow.cols, h = labelRow.rows;
    // whole pixels as the replica rounds them (a half to the even one), the
    // measures to the hundredth as it took them
    auto px = [](double v) { return (int)std::nearbyint(v); };
    auto hundredths = [](double v) { return std::nearbyint(v * 100.0) / 100.0; };
    const double xe = end.x, yt = end.y;
    auto ux = [&](double u) { return (u - THIN_CUT_FROM) * s; };
    const int ga = (std::max)(0, px(ux(THIN_GROUND_FROM))), gb = (std::min)(w, px(ux(THIN_GROUND_TO)));
    const int na = (std::max)(0, px(xe - THIN_INK_LEFT * s)), nb = (std::min)(w, px(xe + s) + 1);
    const int ya = (std::max)(0, px(yt - s)), yb = (std::min)(h, px(yt + THIN_INK_BELOW * s) + 1);
    if (gb - ga < 1 || nb - na < 1 || yb - ya < 1) return row;
    auto percentile = [](const cv::Mat& m, double q) {
        std::vector<float> v;
        v.reserve(m.total());
        for (int y = 0; y < m.rows; y++) v.insert(v.end(), m.ptr<float>(y), m.ptr<float>(y) + m.cols);
        std::sort(v.begin(), v.end());
        const double pos = q * (double)(v.size() - 1);
        const size_t lo = (size_t)pos;
        return lo + 1 < v.size() ? v[lo] + (v[lo + 1] - v[lo]) * (pos - (double)lo) : (double)v[lo];
    };
    std::vector<cv::Mat> planes;
    cv::split(labelRow, planes);
    const cv::Mat chans[5] = {cv::max(cv::max(planes[0], planes[1]), planes[2]),
                              cv::min(cv::min(planes[0], planes[1]), planes[2]), planes[0], planes[1], planes[2]};
    const int k = (std::max)(THIN_OPEN_MIN, px(THIN_OPEN * s) | 1);
    const cv::Mat square = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k));
    cv::Mat ink, green;
    double N = 0, E = 0, clearest = -1, gN = 0, gE = 0, gq = -1;
    for (int c = 0; c < 5; c++) {
        cv::Mat ground, diff, f;
        cv::morphologyEx(chans[c], ground, cv::MORPH_OPEN, square);
        cv::subtract(chans[c], ground, diff);
        diff.convertTo(f, CV_32F);
        const double n = percentile(f(cv::Rect(na, ya, nb - na, yb - ya)), THIN_INK_Q);
        const double e = percentile(f(cv::Rect(ga, 0, gb - ga, h)), THIN_GROUND_Q);
        const double q = n / (std::max)(e, THIN_GROUND_FLOOR);
        if (q > clearest) {
            clearest = q;
            ink = f;
            N = n;
            E = e;
        }
        if (c == 3) {
            green = f;
            gN = n;
            gE = e;
            gq = q;
        }
    }
    // the green - the fringe's core - where the figure stands clear in it
    if (gN >= THIN_INK_MIN && gq >= THIN_CLEAR_MIN) {
        ink = green;
        N = gN;
        E = gE;
        clearest = gq;
    }
    if (N < THIN_INK_MIN || clearest < THIN_CLEAR_MIN) {
        row.why = "ink";
        return row;
    }
    // (on bright stones 0.6 of lit lies under the ground's own level and the ground joins the pieces: 163256's 171)
    const double on = (std::max)(THIN_LIT_N * N, THIN_LIT_E * E),
                 soft = anyGround ? (std::max)(THIN_FAINT * on, THIN_LIT_E * E) : THIN_FAINT * on;
    auto lit = [&](int y, int x) { return ink.at<float>(y, x) >= on; };
    auto faint = [&](int y, int x) { return ink.at<float>(y, x) >= soft; };
    const int r0 = (std::max)(0, px(yt + THIN_ROWS_FROM * s)), rm = px(yt + THIN_ROWS_MID * s),
              r1 = (std::min)(h, px(yt + THIN_ROWS_TO * s) + 1);
    if (r1 - r0 < THIN_ROWS_MIN || rm <= r0 || rm >= r1) return row;
    std::vector<double> cov((size_t)w), up((size_t)w), lo((size_t)w);
    for (int x = 0; x < w; x++) {
        int a = 0, b = 0;
        for (int y = r0; y < rm; y++) a += lit(y, x);
        for (int y = rm; y < r1; y++) b += lit(y, x);
        cov[(size_t)x] = (double)(a + b) / (r1 - r0);
        up[(size_t)x] = (double)a / (rm - r0);
        lo[(size_t)x] = (double)b / (r1 - rm);
    }
    const int xa = (std::max)(0, (int)std::floor(ux(mass ? THIN_MASS_FROM : THIN_INST_FROM))),
              xb = (std::min)(w, (int)std::ceil(ux(THIN_FIGURES_TO)));
    std::vector<std::pair<int, int>> pieces;
    for (int x = xa; x < xb; x++) {
        if (cov[(size_t)x] < THIN_COLUMN) continue;
        if (!pieces.empty() && x == pieces.back().second + 1) pieces.back().second = x;
        else pieces.emplace_back(x, x);
    }
    const int ba = (std::max)(0, px(yt + THIN_ROWS_TO * s)), bb = (std::min)(h, px(yt + THIN_POINT_TO * s) + 1);
    const int ta = (std::max)(0, px(yt - THIN_TOP_FROM * s)), tb = (std::min)(h, px(yt + THIN_TOP_TO * s) + 1);
    auto anyIn = [&](int y0, int y1, int x, bool weak) {
        for (int y = y0; y < y1; y++) {
            if (weak ? faint(y, x) : lit(y, x)) return true;
        }
        return false;
    };
    // the word at the figures' end, leftwards while the gaps stay short (a point's gap longer)
    std::vector<std::pair<int, int>> word;
    for (auto p = pieces.rbegin(); p != pieces.rend(); ++p) {
        if (word.empty()) {
            if (p->second >= xe - THIN_END_LEFT * s && p->first <= xe + THIN_END_RIGHT * s) word.push_back(*p);
            continue;
        }
        const int gap = word.back().first - p->second - 1;
        bool point = false;
        for (int x = p->second + 1; x < word.back().first && !point && bb > ba; x++) point = anyIn(ba, bb, x, false);
        if (gap <= THIN_GAP * s || (point && gap <= THIN_POINT_GAP * s)) word.push_back(*p);
        else break;
    }
    if (word.empty()) {
        row.why = "word";
        return row;
    }
    row.why = "";
    std::reverse(word.begin(), word.end());
    const int aa = (std::max)(0, px(yt - THIN_ABOVE_FROM * s)), ab = (std::max)(0, px(yt - THIN_ABOVE_TO * s));
    const int da = (std::min)(h, px(yt + THIN_BELOW_FROM * s)), db = (std::min)(h, px(yt + THIN_BELOW_TO * s) + 1);
    const int m0 = (std::max)(0, px(yt + THIN_ARM_FROM * s)), m1 = (std::min)(h, px(yt + THIN_ARM_TO * s) + 1);
    struct Piece {
        double width = 0, stem = 0, over = 0, arm = 0;
        int columns = 0, full = 0;   // ...of them lit in both halves
        bool clean = true, zero = false, arcs = false;
    };
    std::vector<Piece> got(word.size());
    for (size_t i = 0; i < word.size(); i++) {
        const int x0 = word[i].first, x1 = word[i].second;
        Piece& p = got[i];
        p.width = hundredths((x1 - x0 + 1) / s);
        p.columns = x1 - x0 + 1;
        for (int x = x0; x <= x1; x++) {
            const double both = (std::min)(up[(size_t)x], lo[(size_t)x]);
            p.stem = (std::max)(p.stem, both);
            p.full += both >= THIN_STEM;
        }
        p.stem = hundredths(p.stem);
        for (const auto& band : {std::make_pair(aa, ab), std::make_pair(da, db)}) {
            if (band.second <= band.first) continue;
            int n = 0;
            for (int y = band.first; y < band.second; y++) {
                for (int x = x0; x <= x1; x++) n += lit(y, x);
            }
            if ((double)n / ((band.second - band.first) * (x1 - x0 + 1)) > THIN_CLEAN_MAX) p.clean = false;
        }
        int over = 0;   // a 7's bar: the top lit left of the stem over empty columns
        for (int x = x0 - 1; x >= 0 && tb > ta && anyIn(ta, tb, x, true) && cov[(size_t)x] < THIN_COLUMN; x--) over++;
        int arm = 0;    // a 4's arm: a row at mid-height lit from the stem leftwards
        for (int y = m0; y < m1; y++) {
            int n = 0;
            for (int x = x0 - 1; x >= 0 && lit(y, x); x--) n++;
            arm = (std::max)(arm, n);
        }
        p.over = hundredths(over / s);
        p.arm = hundredths(arm / s);
    }
    // the sides of a 0: two pieces joined at the top and the bottom across a short gap
    for (size_t i = 0; i + 1 < word.size(); i++) {
        const int g0 = word[i].second + 1, g1 = word[i + 1].first - 1;
        if (g1 < g0 || g1 - g0 + 1 > THIN_ZERO_GAP * s) continue;
        bool top = tb > ta, bottom = bb > ba;
        for (int x = g0; x <= g1 && (top || bottom); x++) {
            top = top && anyIn(ta, tb, x, true);
            bottom = bottom && anyIn(ba, bb, x, true);
        }
        if (!top || !bottom) continue;
        got[i].zero = got[i + 1].zero = true;
        // ...by ink lit like the strokes at both ends: a 0's own arcs (a 7's bar joins the 1 after it at the top alone)
        bool arcs = true;
        for (int x = g0; x <= g1 && arcs; x++) arcs = anyIn(ta, tb, x, false) && anyIn(ba, bb, x, false);
        if (arcs) got[i].arcs = got[i + 1].arcs = true;
    }
    bool open = false;
    for (const Piece& p : got) {
        const bool bold = anyGround && p.width <= THIN_BAR_WIDTH && p.columns - p.full <= THIN_BAR_PARTIAL;
        const bool bar = (p.width <= THIN_WIDTH || bold) && p.stem >= THIN_STEM && p.over <= THIN_SEVEN_BAR &&
                         p.arm <= THIN_FOUR_ARM;
        const bool one = bar && p.clean && !p.zero;
        // (a bar whatever lies above and below it; joined like a 0's side only where no arcs join it)
        if (bar && (!p.zero || !p.arcs)) row.bars++;
        if (!one && p.width <= THIN_WIDTH && p.stem >= THIN_MAYBE_STEM && !p.zero) open = true;   // a missed 1?
        const char c = one ? 'I' : 'W';
        if (c == 'W' && !row.seen.empty() && row.seen.back() == 'W') continue;
        row.seen += c;
    }
    if (open) {
        row.seen.clear();
        row.why = "open";
    }
    return row;
}

}  // namespace

bool fiveThinOneIn(const std::string& seen, const std::string& shorter, const std::string& longer) {
    bool oneMore = false;
    if (longer.size() == shorter.size() + 1) {
        for (size_t p = 0; p < longer.size() && !oneMore; p++)
            oneMore = longer[p] == '1' && longer.substr(0, p) + longer.substr(p + 1) == shorter;
    }
    if (!oneMore) return false;
    // the texts as pieces: each 1 an I, any other numeral a W (a run of them one), the point nothing
    auto patternOf = [](const std::string& t) {
        std::string out;
        for (char c : t) {
            if (c == '.') continue;
            if (c < '0' || c > '9') return std::string();
            const char p = c == '1' ? 'I' : 'W';
            if (p == 'W' && !out.empty() && out.back() == 'W') continue;
            out += p;
        }
        return out;
    };
    const std::string want = patternOf(longer), other = patternOf(shorter);
    return !want.empty() && !other.empty() && want != other && seen == want;
}

// A thin 1 the line reader dropped beside its neighbour in the Gatac Hyun's lettering, read by its own pixels
// (213016: 51 read '5' on 20 of 43 looks, 11.31 '1.31' on 9 of 28 by label); never a 1 that is not there
bool fiveThinOne(const cv::Mat& labelRow, double s, cv::Point2d end, bool mass, const std::string& shorter,
                 const std::string& longer) {
    return fiveThinOneIn(thinRowOf(labelRow, s, end, mass, false).seen, shorter, longer);
}

FiveThinRow fiveThinRow(const cv::Mat& labelRow, double s, cv::Point2d end, bool mass) {
    return thinRowOf(labelRow, s, end, mass, true);
}

}  // namespace SCMiner
