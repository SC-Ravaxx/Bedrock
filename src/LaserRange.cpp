// The laser range gauge read: its pointer and figure, 4.10 by picture, 5.0 by
// line.
#include "LaserRange.h"

#include "DevSwitch.h"
#include "GaugeDigits.h"
#include "PanelFive.h"
#include "ScanPanel.h"
#include "TextLineReader.h"
#include "ToneMap.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <vector>

namespace SCMiner {

namespace {

constexpr double PI = 3.14159265358979323846;

// Everything below is in label units - the scan panel's label size, one
// pixel at size 1 on a 1440-line screen - about the triangle's centre.
// Upright, the triangle points left and the figure follows it on its line:
// the numerals 9.2 units high, their cells 7.4 apart.
constexpr double PX = 2.5;                    // pixels to a unit, cut upright
constexpr double STRIP_X = -6.0, STRIP_Y = -8.0, STRIP_W = 36.0, STRIP_H = 16.0;
constexpr double CELL_Y = -5.6;               // the cells' top
constexpr double ADVANCE = 7.4;

// One HUD's gauge.
struct GaugeHud {
    const char* name;
    const char* glyphs;       // the label columns of its scan panel
    cv::Rect2d window;        // where the triangle can stand, from the labels
    double firstX;            // the first numeral's cell, right of the centre
    double tiltLo, tiltHi;    // how far the figure stands turned, degrees
    // Where the triangle stands for a figure, and how far off that a reading
    // may be: the panel's labels are a long way off, and their place and
    // size come with an error the gauge's place multiplies. Where the
    // figure's lean tells the figure too, that is checked as well.
    double (*offTrack)(const cv::Point2d& unitsFromLabels, int metres, double tilt);
    double tolerance;
    double likeEnough;  // how like its picture a numeral must be to read
    double fourLead;    // ...and how far ahead a 4 must be (0: as any other)
    // How far a place is from where the triangle stands for any figure at
    // all, to put by the blobs that stand nowhere near before any is read;
    // null where every blob of the window is tried.
    double (*fromTrack)(const cv::Point2d& unitsFromLabels);
};

// The Prospector: the triangle rides a circle about a point 717.7 units
// left of the labels and 38.4 above them, 143.2 across - fitted against the
// MAX mark in September, with a Helix I - and the square root of the metres
// grows with the angle: 4 m at -130.7 degrees, 45 m at -161.5, 82 m at
// -176.8, 113 m past -180 (68 figures read by eye, 1.0 degrees rms from the
// labels' place). The current patch's HUD, whose panel writes RESISTANCE:
// and INSTABILITY: out, puts the same circle 21 units further left of the
// labels (71 figures from 19 to 115 m off recordings of 29.10.2026, 1.5
// degrees rms): either place will do.
double prospectorOffTrack(const cv::Point2d& p, int metres, double) {
    const double expected = (-17.9876 - std::sqrt((double)metres)) / 0.15297;
    double off = 1e9;
    for (const double centreX : {-717.7, -738.7}) {
        const double angle = std::atan2(p.y + 38.4, p.x - centreX) * 180.0 / PI;
        off = std::min(off, std::abs(std::remainder(angle - expected, 360.0)));
    }
    return off;
}

// The MOLE's turret seats: here the arc runs near straight, from 830 units
// left of the labels and 91 above them at 3 m down to 879 left and 15 below
// at 100 m, and the square root of the metres grows evenly along it, 0.0707
// a unit (87 figures read by eye over six sessions, 2.9 units rms along
// it). The distance is in units along that line.
double turretOffTrack(const cv::Point2d& p, int metres, double) {
    const double dx = p.x + 854.0, dy = p.y + 39.0;
    const double along = -0.4223 * dx + 0.9065 * dy;
    const double across = -0.9065 * dx - 0.4223 * dy;
    if (std::abs(across) > 20.0) return 1e9;
    const double expected = (std::sqrt((double)metres) - 5.79397) / 0.070667;
    return std::abs(along - expected);
}

// The Golem, with either of its label columns: the triangle runs down the
// inside of the left arc, from 775 units left of the labels and 15 below
// them at 1 m to 877 left and 307 below at 362 m, both quadratic in the
// square root of the metres; and the figure leans with it, 50 degrees less
// 3.25 a square root of a metre (121 figures from 10 to 362 m read by eye
// over two sessions: 11 units rms off that place, 35 at most, and 1.4
// degrees rms off that lean, 5.8 at most). The labels' size wavers here, so
// the place is held loosely and the lean decides: a figure read short, or
// the THRUST box's text, leans 13 degrees or more off. A lone numeral is
// not taken - the 1 of a 10 m whose 0 went unread leans and stands close
// enough to 1 m.
cv::Point2d golemPlace(int metres) {
    const double q = std::sqrt((double)metres);
    return cv::Point2d(-758.24 - 17.74 * q + 0.605 * q * q, 3.04 + 12.19 * q + 0.2 * q * q);
}

double golemOffTrack(const cv::Point2d& p, int metres, double tilt) {
    if (metres < 10) return 1e9;
    if (std::abs(tilt - (50.05 - 3.25 * std::sqrt((double)metres))) > 8.0) return 1e9;
    const cv::Point2d at = golemPlace(metres);
    return std::hypot(p.x - at.x, p.y - at.y);
}

// The window also holds the THRUST and VEL boxes' text and the rock's
// specks: a third of its triangle-like blobs stand within reach of the
// track (199 of 636 in 282 frames), and only those are read.
double golemFromTrack(const cv::Point2d& p) {
    double best = 1e9;
    for (int metres = 10; metres <= 999; metres++) {
        const cv::Point2d at = golemPlace(metres);
        best = std::min(best, std::hypot(p.x - at.x, p.y - at.y));
    }
    return best;
}

// The MOLE's turret on 5.0: its panel is a row under the reticle, and the
// gauge stands above it to the left; the triangle runs near straight down
// as the square root of the metres grows, 14.36 units to it - 4.10's turret
// rate (14.15) - from 125 units left of the labels and 525 above them at
// 40 m to 172 left and 341 above at 365 m (5.0 label units at 1.07; fitted
// on 21 figures of 40-305 m read by line and by eye: the app's 6 HDR
// snapshots of 08:55 and 13:43 on 17 November 2026 and 15 frames of the
// recording at 15:19 and 15:24 - fitted on the 6 alone, the 15 stood 14
// units off at most). The distance is from that place.
cv::Point2d turretFivePlace(int metres) {
    const double q = std::sqrt((double)metres);
    return cv::Point2d(-124.8 - 2.49 * q, -615.8 + 14.36 * q);
}

double turretFiveOffTrack(const cv::Point2d& p, int metres, double) {
    const cv::Point2d at = turretFivePlace(metres);
    return std::hypot(p.x - at.x, p.y - at.y);
}

// A numeral reads when it is this like its picture and this far ahead of
// the next likeliest; the figure ends at a cell that is like none of them or
// holds little ink against the first. Anything between is a numeral not sure
// which: in the first cell nothing is read, after it the figure read so far
// stands only where the triangle's place rules out a longer one.
constexpr double LIKE_ENOUGH = 0.80;
constexpr double LEAD_ENOUGH = 0.06;
constexpr double LIKE_NONE = 0.60;
constexpr double MASS_NONE = 0.35;
// The Golem's figures are drawn pale and soft on its canopy, and there an 8
// whose loops fill in is likelier a 4 than an 8: a 78 matched the 4's
// picture at 0.82 (the 8's at 0.67), a 118 at 0.87, both 0.09 and 0.10
// ahead of a 3. So there a numeral must match at 0.85 and a 4 lead by 0.15
// - the 36 4s read right lead by 0.22 to 0.39, and the figures read right
// match at 0.82 to 0.97 (of 108 readings 8 fall away, the two wrong ones
// among them).
constexpr double LIKE_ENOUGH_GOLEM = 0.85;
constexpr double FOUR_LEAD_GOLEM = 0.15;

const GaugeHud HUDS[] = {
    {"prospector", "LM", cv::Rect2d(-910, -170, 125, 155), 8.5, 0.0, 56.0, prospectorOffTrack, 5.0, LIKE_ENOUGH, 0.0,
     nullptr},
    {"turret", "TW", cv::Rect2d(-905, -120, 115, 170), 7.0, 10.0, 46.0, turretOffTrack, 10.0, LIKE_ENOUGH, 0.0,
     nullptr},
    {"golem", "GH", cv::Rect2d(-1000, -100, 260, 420), 7.0, -16.0, 52.0, golemOffTrack, 40.0, LIKE_ENOUGH_GOLEM,
     FOUR_LEAD_GOLEM, golemFromTrack},
};

const GaugeHud* hudOf(char glyph) {
    if (!glyph) return nullptr;
    for (const GaugeHud& h : HUDS) {
        for (const char* g = h.glyphs; *g; g++) {
            if (*g == glyph) return &h;
        }
    }
    return nullptr;
}

// 5.0 draws one scan panel for every ship (FIVE_PANEL), so the ship comes
// from the log (hudShipOf); its gauge stands where 4.10's did, placed from
// the 5.0 labels, whose size unit is FIVE_LABEL_UNITS of 4.10's. Fitted on
// the 17 November 2026 PTU pictures (round 3, 36 Golem triangles from 94 to
// 424 m): the Golem's 4.10 track at 1.07 lies 9.7 units rms off them (1.05:
// 19.8, 1.09: 21.5); the Prospector's one figure inside its 4.10 window,
// 100 m, stands on its place from 1.05. The MOLE's turret runs another way
// on 5.0 and has an entry of its own (turretFivePlace).
constexpr double FIVE_LABEL_UNITS = 1.07;

// The turret's figure on 5.0 leans less as the range grows, past 235 m 8
// degrees the other way (the line read best there at -8 on all 13 figures
// of 235-365 m); 4.10's turret range began at 10, and from there the ink
// found a wrong lean on 298-365 m and the line read nothing.
const GaugeHud TURRET_FIVE = {"turret", "", cv::Rect2d(-243, -598, 187, 280), 7.0, -16.0, 46.0, turretFiveOffTrack, 20.0,
                              LIKE_ENOUGH, 0.0, nullptr};

// The log cannot tell a MOLE's pilot seat from its turret (no line for
// either; moving to the turret even reads as leaving the seat), the panel's
// place can: the turret's row stands under the reticle, its labels lower
// than 0.65 of the screen's height (PanelFive's turretRow); the pilot
// seat's panel beside the reticle, and the pilot has no laser.
bool turretRowFive(const ScanPanel& panel, int frameRows) {
    return panel.labels.y > 0.65 * frameRows;
}

const GaugeHud* hudOfShip(const char* ship, const ScanPanel& panel, int frameRows) {
    if (!ship) return nullptr;
    const std::string s = ship;
    if (s == "golem") return hudOf('H');
    if (s == "prospector") return hudOf('L');
    if (s == "mole") return turretRowFive(panel, frameRows) ? &TURRET_FIVE : nullptr;
    return nullptr;
}

// How sure the line reader must be of a 5.0 figure: its mean certainty
// over the characters - TextLineReader's own bar for overruling a glyph
// reading of a signature (0.93, set on MOLE footage). On round 3's 104 PTU
// pictures of 17 November 2026 every figure it read at that or over was
// right: 32 of the 63 figures (the Golem's 31 of 36; the Prospector's past
// 115 m stand outside its window). Under it came the one wrong figure,
// 294 for 284 (0.86-0.89, the labels' size taken 2-4 % off), and on 4.10's
// live HDR set 18 for 10 (0.82).
constexpr double LINE_SURE = 0.93;

// A line costs 50-60 ms, so a look reads at most two triangles by line. Of
// the 32 figures read on round 3's frames 31 came from the likeliest
// triangle and one from the second; with another ship's gauge named, up to
// four were read for nothing (a median 250 ms a look).
constexpr int LINE_TRIES = 2;

// The digits' pictures, each with its mean taken off and its length, for
// the likeness below - and the soft ones where there are.
struct DigitPictures {
    cv::Mat centred[10];
    double norm[10];
    cv::Mat soft[10];  // empty where the numeral has none
    double softNorm[10] = {};
    DigitPictures() {
        const auto take = [](const float* values, cv::Mat& centred, double& norm) {
            cv::Mat m(GAUGE_DIGIT_H, GAUGE_DIGIT_W, CV_32F);
            std::copy(values, values + GAUGE_DIGIT_W * GAUGE_DIGIT_H, m.ptr<float>(0));
            const double mean = cv::mean(m)[0];
            centred = m - mean;
            norm = std::sqrt(centred.dot(centred));
        };
        for (int d = 0; d < 10; d++) take(GAUGE_DIGITS[d], centred[d], norm[d]);
        for (int i = 0; GAUGE_SOFT_NUMERALS[i]; i++) {
            const int d = GAUGE_SOFT_NUMERALS[i] - '0';
            take(GAUGE_SOFT_DIGITS[i], soft[d], softNorm[d]);
        }
    }
};

const DigitPictures& digitPictures() {
    static const DigitPictures pictures;
    return pictures;
}

// ToneMap::sdrLevel of every eight-bit level, for cv::LUT
const cv::Mat& sdrLevels() {
    static const cv::Mat levels = [] {
        cv::Mat m(1, 256, CV_8U);
        for (int i = 0; i < 256; i++) m.at<uchar>(0, i) = ToneMap::sdrLevel(i);
        return m;
    }();
    return levels;
}

double median(std::vector<float>& v) {
    if (v.empty()) return 0;
    const size_t mid = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + mid, v.end());
    return v[mid];
}

// How much each pixel is the figure's colour rather than the ground's, 0 to
// 255: the ground is the median colour right of the triangle, the figure's
// the median of the pixels whose hue stands furthest from the ground's. The
// figures are green, yellow, orange or red; the rock behind them grey, or
// red where its own colour is weaker than theirs, and space blue - bluer
// than a red figure is red, so the most coloured pixels there are the
// ground's own.
cv::Mat inkAbout(const cv::Mat& frame, const cv::Point2d& centre, double s, cv::Point& corner) {
    const cv::Rect want((int)std::floor(centre.x - 6 * s), (int)std::floor(centre.y - 14 * s), (int)std::ceil(40 * s),
                        (int)std::ceil(48 * s));
    const cv::Rect box = want & cv::Rect(0, 0, frame.cols, frame.rows);
    corner = box.tl();
    if (box.width < 8 || box.height < 8) return cv::Mat();
    const cv::Mat bgr = frame(box);
    const int from = std::max(0, (int)std::lround(centre.x + 4 * s) - box.x);
    std::vector<float> b, g, r;
    const size_t n = (size_t)(box.width - std::min(from, box.width)) * box.height;
    b.reserve(n);
    g.reserve(n);
    r.reserve(n);
    for (int y = 0; y < bgr.rows; y++) {
        const cv::Vec3b* px = bgr.ptr<cv::Vec3b>(y);
        for (int x = from; x < bgr.cols; x++) {
            b.push_back(px[x][0]);
            g.push_back(px[x][1]);
            r.push_back(px[x][2]);
        }
    }
    if (b.size() < 20) return cv::Mat();
    // (median() reorders what it is given, and b, g and r must stay in step)
    std::vector<float> mb = b, mg = g, mr = r;
    const double ground[3] = {median(mb), median(mg), median(mr)};
    // hue without lightness: red against green, yellow against blue - each
    // pixel's distance from the ground's, and the pixels from the 94th
    // percentile of that on
    const double groundRg = ground[2] - ground[1], groundYb = (ground[2] + ground[1]) / 2 - ground[0];
    std::vector<float> apart(b.size());
    for (size_t i = 0; i < b.size(); i++) {
        const double rg = r[i] - g[i] - groundRg, yb = (r[i] + g[i]) / 2 - b[i] - groundYb;
        apart[i] = (float)std::sqrt(rg * rg + yb * yb);
    }
    std::vector<float> sorted = apart;
    const size_t at = (size_t)(0.94 * (double)(sorted.size() - 1));
    std::nth_element(sorted.begin(), sorted.begin() + at, sorted.end());
    const float cut = sorted[at];
    std::vector<float> cb, cg, cr;
    for (size_t i = 0; i < apart.size(); i++) {
        if (apart[i] >= cut) {
            cb.push_back(b[i]);
            cg.push_back(g[i]);
            cr.push_back(r[i]);
        }
    }
    const double ink[3] = {median(cb), median(cg), median(cr)};
    const double span = std::max(1.0, std::sqrt((ink[0] - ground[0]) * (ink[0] - ground[0]) +
                                                (ink[1] - ground[1]) * (ink[1] - ground[1]) +
                                                (ink[2] - ground[2]) * (ink[2] - ground[2])));
    cv::Mat out(bgr.size(), CV_32F);
    for (int y = 0; y < bgr.rows; y++) {
        const cv::Vec3b* px = bgr.ptr<cv::Vec3b>(y);
        float* o = out.ptr<float>(y);
        for (int x = 0; x < bgr.cols; x++) {
            double dg = 0, di = 0;
            for (int c = 0; c < 3; c++) {
                dg += (px[x][c] - ground[c]) * (px[x][c] - ground[c]);
                di += (px[x][c] - ink[c]) * (px[x][c] - ink[c]);
            }
            const double v = (std::sqrt(dg) - std::sqrt(di)) / span;
            o[x] = (float)(255.0 * std::min(1.0, std::max(0.0, v)));
        }
    }
    return out;
}

// The ink about the triangle cut upright at PX pixels to the unit: the strip
// STRIP_X..+STRIP_W along the figure's line, STRIP_Y..+STRIP_H across it.
cv::Mat upright(const cv::Mat& ink, const cv::Point& corner, const cv::Point2d& centre, double s, double tilt) {
    const double a = tilt * PI / 180.0, c = std::cos(a), sn = std::sin(a);
    const cv::Matx23d toInk(c * s / PX, -sn * s / PX, centre.x - corner.x + (c * STRIP_X - sn * STRIP_Y) * s,
                            sn * s / PX, c * s / PX, centre.y - corner.y + (sn * STRIP_X + c * STRIP_Y) * s);
    cv::Mat out;
    cv::warpAffine(ink, out, cv::Mat(toInk), cv::Size((int)(STRIP_W * PX), (int)(STRIP_H * PX)),
                   cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_CONSTANT, cv::Scalar(0));
    return out;
}

// The tilt at which the figure's ink lies in the numerals' band rather than
// above or below it, in steps of two degrees.
double levelTilt(const cv::Mat& ink, const cv::Point& corner, const cv::Point2d& centre, double s, const GaugeHud& hud) {
    const int x0 = (int)((hud.firstX - 1 - STRIP_X) * PX), x1 = (int)((hud.firstX + 3 * ADVANCE - STRIP_X) * PX);
    const int b0 = (int)((CELL_Y + 0.5 - STRIP_Y) * PX), b1 = (int)((CELL_Y + 9.0 - STRIP_Y) * PX);
    double best = -1e18, bestTilt = hud.tiltLo;
    for (double t = hud.tiltLo; t <= hud.tiltHi + 1e-6; t += 2.0) {
        const cv::Mat strip = upright(ink, corner, centre, s, t);
        const cv::Mat part = strip.colRange(std::max(0, x0), std::min(strip.cols, x1));
        const double inside = cv::sum(part.rowRange(b0, b1))[0];
        const double outside = cv::sum(part.rowRange(0, b0))[0] + cv::sum(part.rowRange(b1, part.rows))[0];
        const double v = inside - 1.5 * outside;
        if (v > best) {
            best = v;
            bestTilt = t;
        }
    }
    return bestTilt;
}

struct Numeral {
    int digit = -1;
    double likeness = -1;   // normalised cross-correlation with its picture
    double lead = 0;        // ...over the next likeliest numeral's
    double mass = 0;        // the cell's mean ink
};

// A soft picture is like any blob of its size, so it counts for this much
// less than a sharp one: enough that a filled 6 or 0 on grey rock does not
// read as a soft 4, not so much that a red 43 on blue goes unread.
constexpr double SOFT_PENALTY = 0.08;

// The numeral in cell i of the upright strip, its place searched a unit
// and a bit either way.
Numeral numeralAt(const cv::Mat& strip, int i, double firstX) {
    const DigitPictures& pictures = digitPictures();
    double best[10];
    std::fill(best, best + 10, -2.0);
    Numeral out;
    cv::Mat cell;
    for (int sy = -3; sy <= 3; sy++) {
        for (int sx = -3; sx <= 3; sx++) {
            const double x = (firstX + i * ADVANCE + sx * 0.4 - STRIP_X) * PX;
            const double y = (CELL_Y + sy * 0.4 - STRIP_Y) * PX;
            const cv::Matx23d shift(1, 0, -x, 0, 1, -y);
            cv::warpAffine(strip, cell, cv::Mat(shift), cv::Size(GAUGE_DIGIT_W, GAUGE_DIGIT_H), cv::INTER_LINEAR,
                           cv::BORDER_CONSTANT, cv::Scalar(0));
            const double mean = cv::mean(cell)[0];
            if (sx == 0 && sy == 0) out.mass = mean;
            const cv::Mat centred = cell - mean;
            const double norm = std::sqrt(centred.dot(centred));
            if (norm < 1e-6) continue;
            for (int d = 0; d < 10; d++) {
                const double v = centred.dot(pictures.centred[d]) / (norm * pictures.norm[d]);
                if (v > best[d]) best[d] = v;
                if (pictures.soft[d].empty()) continue;
                const double w = centred.dot(pictures.soft[d]) / (norm * pictures.softNorm[d]) - SOFT_PENALTY;
                if (w > best[d]) best[d] = w;
            }
        }
    }
    int first = 0;
    for (int d = 1; d < 10; d++) {
        if (best[d] > best[first]) first = d;
    }
    double second = -2.0;
    for (int d = 0; d < 10; d++) {
        if (d != first && best[d] > second) second = best[d];
    }
    out.digit = first;
    out.likeness = best[first];
    out.lead = best[first] - second;
    return out;
}

// The figure beside the triangle for the line reader: cut upright in colour
// from the frame, from just past the triangle's right edge (2.4 units right
// of its centre) to room for four numerals, and a numeral's height with a
// third of it above and below, LINE_PX pixels to the unit.
constexpr double LINE_X0 = 4.5, LINE_Y0 = -8.6, LINE_Y1 = 6.6;
constexpr double LINE_PX = 4.0;

cv::Mat figureUpright(const cv::Mat& img, const cv::Point2d& centre, double s, double tilt, double firstX) {
    const double x1 = firstX + 4 * ADVANCE + 2.0;
    const double a = tilt * PI / 180.0, c = std::cos(a), sn = std::sin(a);
    const cv::Matx23d toImg(c * s / LINE_PX, -sn * s / LINE_PX, centre.x + (c * LINE_X0 - sn * LINE_Y0) * s,
                            sn * s / LINE_PX, c * s / LINE_PX, centre.y + (sn * LINE_X0 + c * LINE_Y0) * s);
    cv::Mat out;
    cv::warpAffine(img, out, cv::Mat(toImg),
                   cv::Size((int)std::lround((x1 - LINE_X0) * LINE_PX), (int)std::lround((LINE_Y1 - LINE_Y0) * LINE_PX)),
                   cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
    return out;
}

// The metres a line writes: one to three figures, the first not a 0, and
// nothing else but spaces around them; 0 for anything else. An 'o' is the
// recogniser's 0.
int metresWritten(const std::string& text) {
    std::string digits;
    for (char ch : text) {
        if (ch == ' ') continue;
        if (ch == 'o' || ch == 'O') ch = '0';
        if (ch < '0' || ch > '9') return 0;
        digits += ch;
    }
    if (digits.empty() || digits.size() > 3 || digits[0] == '0') return 0;
    return std::atoi(digits.c_str());
}

}  // namespace

const char* gaugeShipOf(const std::string& logShip, bool inSeat) {
    std::string ship = logShip;
    for (char& ch : ship) ch = (char)std::tolower((unsigned char)ch);
    if (ship.find("mole") != std::string::npos) return "mole";
    if (!inSeat) return nullptr;
    if (ship.find("prospector") != std::string::npos) return "prospector";
    if (ship.find("golem") != std::string::npos) return "golem";
    return nullptr;
}

LaserRangeLook readLaserRange(const cv::Mat& frame, const ScanPanel& panel, bool toneMapped, TextLineReader* lines,
                              const char* ship) {
    LaserRangeLook look;
    if (frame.empty() || frame.type() != CV_8UC3) {
        look.note = "no frame";
        return look;
    }
    if (panel.labels.x < 0 || panel.labelScale <= 0) {
        look.note = "no labels";
        return look;
    }
    // 5.0's panel is the same for every ship: the log's ship names the gauge
    const bool five = panel.labelGlyph == FIVE_PANEL;
    const GaugeHud* hud = five ? hudOfShip(ship, panel, frame.rows) : hudOf(panel.labelGlyph);
    if (!hud) {
        look.note = std::string("no gauge known beside the '") + (panel.labelGlyph ? panel.labelGlyph : '?') + "' labels" +
                    (five ? std::string(" of ") + (ship ? ship : "no ship") : std::string());
        return look;
    }
    // ...and its figure is read by line: the 4.10 numerals' pictures read
    // under half of 5.0's (round 3)
    if (five && !(lines && lines->ready())) {
        look.note = "a 5.0 gauge is read by line, and the line reader is not there";
        return look;
    }
    const double s = panel.labelScale * (five ? FIVE_LABEL_UNITS : 1.0);
    // (the bench: another window in label units, SCMINER_RANGE_WINDOW=x,y,w,h)
    cv::Rect2d inUnits = hud->window;
    if (const char* given = DEV_ENV("SCMINER_RANGE_WINDOW")) {
        double v[4] = {};
        const char* at = given;
        int got = 0;
        for (; got < 4; got++) {
            char* end = nullptr;
            v[got] = std::strtod(at, &end);
            if (end == at) break;
            at = *end == ',' ? end + 1 : end;
        }
        if (got == 4) inUnits = cv::Rect2d(v[0], v[1], v[2], v[3]);
    }
    const cv::Rect window = cv::Rect((int)std::floor(panel.labels.x + inUnits.x * s),
                                     (int)std::floor(panel.labels.y + inUnits.y * s),
                                     (int)std::ceil(inUnits.width * s), (int)std::ceil(inUnits.height * s)) &
                            cv::Rect(0, 0, frame.cols, frame.rows);
    if (window.width < 10 || window.height < 10) {
        look.note = "gauge off the screen";
        return look;
    }

    // A tone-mapped HDR frame is first turned back into what an SDR capture
    // holds, as far as the reader looks: the window and the figures' reach
    // beyond it. The thresholds and pictures below are of SDR captures, the
    // triangle above 185 in every channel; tone mapping puts the HUD's white
    // at 180 to 190, and the triangle was found in none of 170 such looks.
    cv::Mat sdr;
    cv::Point origin(0, 0);
    if (toneMapped) {
        const int reach = (int)std::ceil(40 * s) + 2;
        const cv::Rect around = cv::Rect(window.x - reach, window.y - reach, window.width + 2 * reach,
                                         window.height + 2 * reach) &
                                cv::Rect(0, 0, frame.cols, frame.rows);
        cv::LUT(frame(around), sdrLevels(), sdr);
        origin = around.tl();
    }
    const cv::Mat& src = toneMapped ? sdr : frame;
    const cv::Point2d shift(origin);

    // The triangle: white - every channel bright and close together - and
    // filled, the size of one, and brighter than what is round it.
    const cv::Mat part = src(window - origin);
    cv::Mat white(part.size(), CV_8U), luma(part.size(), CV_8U);
    for (int y = 0; y < part.rows; y++) {
        const cv::Vec3b* px = part.ptr<cv::Vec3b>(y);
        uchar* w = white.ptr<uchar>(y);
        uchar* l = luma.ptr<uchar>(y);
        for (int x = 0; x < part.cols; x++) {
            const int lo = std::min({px[x][0], px[x][1], px[x][2]}), hi = std::max({px[x][0], px[x][1], px[x][2]});
            w[x] = (lo >= 185 && hi - lo <= 55) ? 255 : 0;
            l[x] = (uchar)((px[x][0] + px[x][1] + px[x][2]) / 3);
        }
    }
    cv::Mat labelsOf, stats, centroids;
    const int n = cv::connectedComponentsWithStats(white, labelsOf, stats, centroids, 8, CV_32S);
    struct Candidate {
        cv::Point2d centre;
        double off;
    };
    std::vector<Candidate> candidates;
    for (int i = 1; i < n; i++) {
        const int w = stats.at<int>(i, cv::CC_STAT_WIDTH), h = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        const int area = stats.at<int>(i, cv::CC_STAT_AREA);
        const double units = area / (s * s);
        if (units < 14 || units > 55 || w > 13 * s || h > 13 * s || w < 3 || h < 3) continue;
        // about as wide as high, turned as it may be: a bracket or a 1 of a
        // marker's text nearby is under two-thirds
        if (w < 0.7 * h) continue;
        const double fill = (double)area / (w * h);
        if (fill < 0.40 || fill > 0.85) continue;
        // brighter than a ring two pixels round it
        const cv::Rect box(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP), w, h);
        const cv::Rect around = cv::Rect(box.x - 2, box.y - 2, box.width + 4, box.height + 4) & cv::Rect(0, 0, part.cols, part.rows);
        double inside = 0, ring = 0;
        int inCount = 0, ringCount = 0;
        for (int y = around.y; y < around.y + around.height; y++) {
            const int* lab = labelsOf.ptr<int>(y);
            const uchar* l = luma.ptr<uchar>(y);
            for (int x = around.x; x < around.x + around.width; x++) {
                if (lab[x] == i) {
                    inside += l[x];
                    inCount++;
                } else if (!white.at<uchar>(y, x)) {
                    ring += l[x];
                    ringCount++;
                }
            }
        }
        if (inCount == 0 || ringCount == 0 || inside / inCount - ring / ringCount < 30) continue;
        Candidate c;
        c.centre = cv::Point2d(window.x + centroids.at<double>(i, 0), window.y + centroids.at<double>(i, 1));
        c.off = std::abs(units - 30.0);
        if (hud->fromTrack &&
            hud->fromTrack(cv::Point2d((c.centre.x - panel.labels.x) / s, (c.centre.y - panel.labels.y) / s)) >
                hud->tolerance)
            continue;
        candidates.push_back(c);
    }
    if (candidates.empty()) {
        look.note = "no pointer";
        return look;
    }
    // the likeliest first - the size of a triangle - and four at most: in
    // the window there is only the one, and a busy ground adds specks
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.off < b.off; });
    if (candidates.size() > 4) candidates.resize(4);

    // A 5.0 gauge's figure is the line reader's: read where the glyph reader
    // places it - beside the triangle, turned by the tilt the ink gives -
    // and taken where the line is sure of it (LINE_SURE) and the triangle
    // stands on its place for it. The glyphs are its second voice: where
    // they read another figure for sure, on its place too, that triangle is
    // passed by. On 4.10's gauges the glyphs read as before.
    // The bench's switches (dev builds): the line read and taken on 4.10's
    // gauges too (SCMINER_RANGE_BY=line) or only traced there
    // (SCMINER_RANGE_LINES410), every candidate read and traced
    // (SCMINER_RANGE_ALL), the line cut from the SDR levels or the ink map
    // instead of the frame (SCMINER_RANGE_LINE=sdr / ink), another bar
    // (SCMINER_RANGE_LINE_SURE)
    const char* by = DEV_ENV("SCMINER_RANGE_BY");
    const bool byLine = five || (lines && by && std::string(by) == "line");
    const bool readLines = lines && lines->ready() && (byLine || DEV_ENV("SCMINER_RANGE_LINES410") != nullptr);
    const bool everyOne = lines && DEV_ENV("SCMINER_RANGE_ALL") != nullptr;
    const char* lineFrom = DEV_ENV("SCMINER_RANGE_LINE");
    const std::string cutFrom = lineFrom ? lineFrom : "";
    const char* sureGiven = DEV_ENV("SCMINER_RANGE_LINE_SURE");
    const double lineSure = sureGiven ? std::atof(sureGiven) : LINE_SURE;

    std::string tried, takenAs;
    bool taken = false;
    int linesRead = 0;
    for (const Candidate& c : candidates) {
        cv::Point corner;
        const cv::Point2d at = c.centre - shift;   // in src
        const cv::Mat ink = inkAbout(src, at, s, corner);
        if (ink.empty()) continue;
        const double tilt = levelTilt(ink, corner, at, s, *hud);
        const cv::Mat strip = upright(ink, corner, at, s, tilt);
        Numeral numerals[3];
        for (int i = 0; i < 3; i++) numerals[i] = numeralAt(strip, i, hud->firstX);
        std::string text;
        bool unsure = false;
        int unsureAt = -1;
        double least = 1, lead = 1;
        for (int i = 0; i < 3; i++) {
            const Numeral& u = numerals[i];
            if (i > 0 && (u.likeness < LIKE_NONE || u.mass < MASS_NONE * numerals[0].mass)) break;
            if (u.likeness < hud->likeEnough || u.lead < LEAD_ENOUGH || (u.digit == 4 && u.lead < hud->fourLead)) {
                unsure = true;
                unsureAt = i;
                break;
            }
            text += (char)('0' + u.digit);
            least = std::min(least, u.likeness);
            lead = std::min(lead, u.lead);
        }
        char trace[160];
        std::snprintf(trace, sizeof(trace), "%s%.0f,%.0f t%.0f [%d:%.2f/%.2f %d:%.2f/%.2f %d:%.2f/%.2f]", tried.empty() ? "" : "; ",
                      c.centre.x, c.centre.y, tilt, numerals[0].digit, numerals[0].likeness, numerals[0].lead,
                      numerals[1].digit, numerals[1].likeness, numerals[1].lead, numerals[2].digit, numerals[2].likeness,
                      numerals[2].lead);
        tried += trace;
        const cv::Point2d fromLabels((c.centre.x - panel.labels.x) / s, (c.centre.y - panel.labels.y) / s);
        // the glyphs' figure
        int glyphMetres = 0;
        if (!text.empty() && text[0] != '0') {
            const int metres = std::atoi(text.c_str());
            bool stands = true;
            // A cell after sure numerals that may or may not hold one: the
            // figure as read so far stands when the triangle is where it
            // belongs and nowhere near where any longer one - ten times the
            // metres and more - would be
            if (unsure && unsureAt > 0) {
                bool longer = false;
                for (int d = 0; d <= 9 && !longer; d++)
                    longer = hud->offTrack(fromLabels, metres * 10 + d, tilt) <= 2 * hud->tolerance;
                if (longer) stands = false;
                else tried += " short";
            }
            if (stands) {
                const double off = hud->offTrack(fromLabels, metres, tilt);
                if (off > hud->tolerance) {
                    char why[64];
                    std::snprintf(why, sizeof(why), " %d m off its place by %.1f", metres, off);
                    tried += why;
                    stands = false;
                }
            }
            if (stands) glyphMetres = metres;
        }
        // ...and the line's
        int lineMetres = 0;
        TextLineReader::Line line;
        if (readLines && (everyOne || linesRead < LINE_TRIES)) {
            linesRead++;
            cv::Mat cut;
            if (cutFrom == "ink") {
                cv::Mat grey;
                ink.convertTo(grey, CV_8U);
                cv::Mat bgr;
                cv::cvtColor(grey, bgr, cv::COLOR_GRAY2BGR);
                cut = figureUpright(bgr, at - cv::Point2d(corner), s, tilt, hud->firstX);
            } else if (cutFrom == "sdr") {
                cut = figureUpright(src, at, s, tilt, hud->firstX);
            } else {
                cut = figureUpright(frame, c.centre, s, tilt, hud->firstX);
            }
            line = lines->read(cut);
            const int written = metresWritten(line.text);
            const double off = written > 0 ? hud->offTrack(fromLabels, written, tilt) : -1.0;
            if (written > 0 && off <= hud->tolerance && line.mean >= lineSure) lineMetres = written;
            std::string shown = line.text;
            for (char& ch : shown) {
                if (ch == '[' || ch == ']' || ch == ';' || ch == '"' || ch == '\'') ch = '_';
            }
            char said[96];
            std::snprintf(said, sizeof(said), " %.3f/%.3f %d off %.1f G%d g%s u%.1f,%.1f", line.mean, line.least,
                          written, std::min(off, 9999.0), glyphMetres, text.empty() ? "-" : text.c_str(), fromLabels.x,
                          fromLabels.y);
            tried += " L[" + shown + "]" + said;
        }
        int metres = glyphMetres;
        if (byLine) {
            metres = lineMetres;
            if (lineMetres > 0 && glyphMetres > 0 && glyphMetres != lineMetres) {
                tried += " glyphs differ";
                metres = 0;
            }
        }
        if (metres > 0 && !taken) {
            taken = true;
            look.metres = metres;
            look.pointer = cv::Point2f((float)c.centre.x, (float)c.centre.y);
            look.tilt = (float)tilt;
            look.least = (float)(byLine ? line.least : least);
            look.lead = (float)(byLine ? line.mean : lead);
            takenAs = std::string(hud->name) + " " + std::to_string(metres) + " m: ";
            if (!everyOne) break;
        }
    }
    look.note = taken ? takenAs + tried : std::string(hud->name) + " not read: " + tried;
    return look;
}

}  // namespace SCMiner
