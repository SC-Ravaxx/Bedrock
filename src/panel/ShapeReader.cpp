// The shape reader's parts: the label column looked for as a picture in an
// ink (channelGrey, findLabelColumn), the panel's size pinned, and one figure
// read glyph by glyph against the averaged numerals (readShapeRow,
// volumeEndingAt, readResistanceRow). The whole panel: ShapePanel.cpp.

#include "ScanPanel.h"
#include "DevSwitch.h"
#include "PanelFive.h"
#include "PanelShapes.h"
#include "PanelDigits.h"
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

// ---------------------------------------------------------------------------
// The shape reader.
//
// The face reader cuts the panel into ink first and reads the ink, and over a
// bright rock the ink is half rock: the lines run together, a speck on a
// numeral makes it a stranger, a laser's trail joins a label to its figure.
// This one never cuts. The panel's labels are the same three words in every
// frame, so they are looked for as a picture - the averaged column of MASS:,
// RES: and INST: - in the darkest of the three channels, where white text
// stays white and a blue rock or an orange glow goes dark. Where the labels
// are, the figures are too: a fixed step to the right, a line apart. Each
// figure is then matched glyph by glyph against the averaged numerals at the
// places a numeral can be, and the figure's format says where it ends.
// Measured at 1440 lines, the size the shapes were cut at; everything scales
// with the labels.

namespace {

constexpr float SHAPE_GLYPH_FLOOR = 0.45f; // below this there is no glyph at all

}  // namespace

namespace panel_detail {

const PanelShape& shapeFor(char glyph) {
    for (int i = 0; i < PANEL_SHAPE_COUNT; i++) {
        if (PANEL_SHAPES[i].glyph == glyph) return PANEL_SHAPES[i];
    }
    return PANEL_SHAPES[0];
}

cv::Mat shapeSized(const PanelShape& shape, double scale) {
    const cv::Mat grey(shape.height, shape.width, CV_32F, const_cast<float*>(shape.grey));
    if (std::abs(scale - 1.0) < 0.005) return grey.clone();
    cv::Mat out;
    cv::resize(grey, out,
               cv::Size((std::max)(3, (int)std::lround(shape.width * scale)),
                        (std::max)(3, (int)std::lround(shape.height * scale))),
               0, 0, scale < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
    return out;
}

// 0 darkest, 1 brightest, 2 green, 3 red, 4 red over blue (orange lettering),
// 5 white and nothing coloured (LAMP by day), 6 amber (the Golem's lettering,
// green over blue less red over green), 7 dark on bright (red figures on a
// ground LAMP by day has washed nearly white) - as float
cv::Mat channelGrey(const cv::Mat& bgr, int which) {
    std::vector<cv::Mat> planes;
    cv::split(bgr, planes);
    cv::Mat out;
    if (which == 0) out = cv::min(cv::min(planes[0], planes[1]), planes[2]);
    else if (which == 5) {
        // White and nothing coloured: the darkest channel less twice how
        // coloured the pixel is. LAMP by day washes the Prospector's view
        // pale blue - 207/219/240 behind labels of 247/253/255 - and the
        // labels stand out of that ground by 40 in the darkest channel; the
        // HUD itself is not tinted, and in this ink they stand out by 97.
        // Not the ink for everything: the 1080p test picture's lettering has
        // coloured fringes, and in this ink its labels matched 0.48 for 0.98.
        const cv::Mat least = cv::min(cv::min(planes[0], planes[1]), planes[2]);
        const cv::Mat most = cv::max(cv::max(planes[0], planes[1]), planes[2]);
        // least - 2 (most - least) = 3 least - 2 most, in one pass
        cv::Mat f;
        cv::addWeighted(least, 3.0, most, -2.0, 0.0, f, CV_32F);
        return cv::max(f, 0.0);
    }
    else if (which == 1) out = cv::max(cv::max(planes[0], planes[1]), planes[2]);
    else if (which == 4) cv::subtract(planes[2], planes[0], out);   // stops at 0
    else if (which == 7) {
        // Under LAMP by day the Golem's red instability stands on a ground
        // washed to 251/192/134, darker than it in every channel - 248/156/104
        // - and in none of the inks above brighter by enough to read. Turned
        // over, it is lettering on a ground like any other.
        cv::Mat g8, f;
        cv::cvtColor(bgr, g8, cv::COLOR_BGR2GRAY);
        g8.convertTo(f, CV_32F);
        return 255.0 - f;
    }
    else if (which == 6) {
        // The Golem writes its labels in amber - 255/218/128 by day, 255/202/87
        // under its own LAMP - on red rock (153/73/57) or an amber-lit
        // cockpit (81/52/20): as green over blue less red over green the
        // lettering is 63 to 64 and the ground 0 to 5, where red over blue
        // gives 129 against 91. White is 0 in it, and so is the MOLE's orange
        // (241/198/153): 45 less 43.
        cv::Mat f;
        cv::addWeighted(planes[1], 2.0, planes[2], -1.0, 0.0, f, CV_32F);
        cv::Mat b;
        planes[0].convertTo(b, CV_32F);
        f -= b;
        return cv::max(f, 0.0);
    }
    else out = planes[which == 2 ? 1 : 2];
    cv::Mat f;
    out.convertTo(f, CV_32F);
    return f;
}

// The ink over a region of the screen only - the band the HUD stands in and
// wherever a column was last seen - into a buffer the size of the screen
// that is kept from look to look. What is outside the region is stale and
// never read: the searches run over the band, the figures are read beside
// the labels. Over a whole 5,120 x 1,440 screen the darkest channel costs
// 14 to 22 ms a look and whiteness 50 to 68.
cv::Mat channelGreyIn(const cv::Mat& bgr, int which, const cv::Rect& region) {
    static cv::Mat buffers[8];
    cv::Mat& buffer = buffers[which & 7];
    if (buffer.size() != bgr.size() || buffer.type() != CV_32F) buffer = cv::Mat::zeros(bgr.size(), CV_32F);
    const cv::Rect r = region & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (r.area() > 0) channelGrey(bgr(r), which).copyTo(buffer(r));
    return buffer;
}

// Where a label column can stand. Over 67,000 looks - the Prospector's HUD
// and the MOLE's pilot seat and turret, at 1,080 to 2,160 lines - the
// column's left edge stands between 0.23 and 0.64 screen heights right of
// the centre, and its top between 0.23 above and 0.10 below it. The HUD is
// drawn about the centre and sized by the screen's height, so the band is
// too, with room to spare. Searched over a whole 5,120 x 1,440 screen
// instead, a look with no panel on it costs half a second, which the
// signatures wait for.
cv::Rect hudBand(const cv::Size& frame) {
    const double h = frame.height;
    const double cx = frame.width / 2.0, cy = frame.height / 2.0;
    const cv::Rect band((int)std::lround(cx - 0.05 * h), (int)std::lround(cy - 0.45 * h),
                        (int)std::lround(1.05 * h), (int)std::lround(0.85 * h));
    return band & cv::Rect(0, 0, frame.width, frame.height);
}

// ...but a HUD this has not seen may stand elsewhere, so one pass in twelve
// searches the whole screen. Decided as the pass begins, because that pass
// needs its ink over the whole screen where the others need it over the band.
// Over 5,120 x 1,440 the search over all sizes costs 1,070 ms; one pass in
// five would add 134 ms to every look with nothing on screen.
bool takeEverywhereTurn() {
    static int passes = 0;
    return ++passes % 12 == 0;
}

// Every shape of label column the ink can carry, the best one kept
LabelColumn findLabelColumn(const cv::Mat& darkest, const std::vector<double>& scales, double* atGiven /* = nullptr */,
                            const std::string& glyphs /* = "L" */) {
    LabelColumn best;
    double bestAt = -1;
    for (char glyph : glyphs) {
        double at = -1;
        const LabelColumn one = findLabelColumnOf(darkest, scales, glyph, &at);
        if (one.score > best.score) {
            best = one;
            bestAt = at;
        }
    }
    if (atGiven) *atGiven = bestAt;
    return best;
}

LabelColumn findLabelColumnOf(const cv::Mat& darkest, const std::vector<double>& scales, char glyph,
                              double* atGiven) {
    LabelColumn found = findLabelColumnShape(darkest, scales, shapeFor(glyph), atGiven);
    found.glyph = glyph;
    return found;
}

LabelColumn findLabelColumnShape(const cv::Mat& darkest, const std::vector<double>& scales, const PanelShape& column,
                                 double* atGiven) {
    if (atGiven) *atGiven = -1;
    LabelColumn best;
    best.glyph = column.glyph;
    const cv::Rect frame(0, 0, darkest.cols, darkest.rows);
    std::map<int, cv::Mat> shrunk;
    int bestKey = 100;
    for (double scale : scales) {
        // looked for at a size where the column is some twenty pixels wide
        int key = 100;
        // A column fourteen pixels wide still comes out where it is, and the
        // fine search at full size has six pixels of slack about the place.
        // At twenty, the Prospector's column below 0.83 of its size is
        // searched at full size - 141 ms a size on the 5,120-wide band, four
        // sizes in every wide search
        while (key > 25 && column.width * scale * (key / 2) / 100.0 >= 14.0) key /= 2;
        cv::Mat& small = shrunk[key];
        if (small.empty()) {
            StageClock clock("    column: resize");
            if (key == 100) small = darkest;
            else cv::resize(darkest, small, cv::Size(), key / 100.0, key / 100.0, cv::INTER_AREA);
        }
        const cv::Mat templ = shapeSized(column, scale * key / 100.0);
        if (small.cols <= templ.cols || small.rows <= templ.rows) continue;
        cv::Mat result;
        StageClock clock(key == 100 ? "    column: coarse match (full)" : "    column: coarse match (small)");
        cv::matchTemplate(small, templ, result, cv::TM_CCOEFF_NORMED);
        double score = 0;
        cv::Point at;
        cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
        if (score > best.score) {
            best.score = score;
            best.scale = scale;
            best.labels = cv::Point((int)std::lround(at.x * 100.0 / key), (int)std::lround(at.y * 100.0 / key));
            bestKey = key;
        }
    }
    if (best.score < 0) return best;

    // At full size, a few pixels either way and a few per cent either way -
    // further when only one size was asked for: the panel grows into place
    // when it comes up, and a size learned from those frames is some way off
    const int slack = (int)std::ceil(200.0 / bestKey) + 2;
    StageClock fineClock("    column: fine");
    LabelColumn fine;
    // ...and the further the search was brought down, the wider the sizes
    // about the one it picked: at a quarter of the size the Golem's column
    // matches a neighbouring size as well as its own, and the figures are cut
    // a per cent off
    const std::vector<double> steps = scales.size() == 1 || bestKey <= 25
        ? std::vector<double>{0.94, 0.96, 0.98, 1.0, 1.02, 1.04, 1.06}
        : std::vector<double>{0.97, 0.985, 1.0, 1.015, 1.03};
    for (double f : steps) {
        const double scale = best.scale * f;
        const cv::Mat templ = shapeSized(column, scale);
        const cv::Rect window = cv::Rect(best.labels.x - slack, best.labels.y - slack, templ.cols + 2 * slack,
                                         templ.rows + 2 * slack) & frame;
        if (window.width <= templ.cols || window.height <= templ.rows) continue;
        cv::Mat result;
        cv::matchTemplate(darkest(window), templ, result, cv::TM_CCOEFF_NORMED);
        double score = 0;
        cv::Point at;
        cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
        if (atGiven && std::abs(f - 1.0) < 1e-9) *atGiven = score;
        if (score > fine.score) {
            fine.score = score;
            fine.scale = scale;
            fine.labels = window.tl() + at;
        }
    }
    if (fine.score < 0) return best;
    const int inset = (int)std::lround(SHAPE_LABEL_INSET * fine.scale);
    fine.labels += cv::Point(inset, inset);
    fine.glyph = column.glyph;
    return fine;
}

}  // namespace panel_detail

namespace {

// Where a template matches best inside a window, to a fraction of a pixel:
// the peak and a parabola through it and its neighbours, each way
bool peakIn(const cv::Mat& grey, const cv::Rect& window, const cv::Mat& templ, cv::Point2d& at, double& score) {
    const cv::Rect safe = window & cv::Rect(0, 0, grey.cols, grey.rows);
    if (safe.width <= templ.cols || safe.height <= templ.rows) return false;
    cv::Mat result;
    cv::matchTemplate(grey(safe), templ, result, cv::TM_CCOEFF_NORMED);
    cv::Point best;
    cv::minMaxLoc(result, nullptr, &score, nullptr, &best);
    auto offset = [](double before, double peak, double after) {
        const double curve = before - 2 * peak + after;
        return std::abs(curve) < 1e-9 ? 0.0 : (std::max)(-0.5, (std::min)(0.5, (before - after) / (2 * curve)));
    };
    double dx = 0, dy = 0;
    if (best.x > 0 && best.x + 1 < result.cols) {
        dx = offset(result.at<float>(best.y, best.x - 1), score, result.at<float>(best.y, best.x + 1));
    }
    if (best.y > 0 && best.y + 1 < result.rows) {
        dy = offset(result.at<float>(best.y - 1, best.x), score, result.at<float>(best.y + 1, best.x));
    }
    at = cv::Point2d(safe.x + best.x + dx, safe.y + best.y + dy);
    return true;
}

}  // namespace

namespace panel_detail {

// The panel's size, pinned by two fixed words further down. The label column
// is only seventy pixels tall, and the size it matches best at wanders by two
// per cent from one look to the next at 1440 lines and by five at 1080 - four
// pixels off by the time the figures are reached. COMP. and SCU stand a fixed
// way from the labels, up to a hundred and eighty pixels: found where the
// labels' size puts them, the distances between the centres of the three
// give the size to a fraction of a per cent. False when either word is not
// found, or the three disagree, and the labels' own size stands.
bool pinPanelSize(const cv::Mat& darkest, LabelColumn& column, const PanelLayout& layout,
                  const cv::Mat* otherInk /* = nullptr */) {
    const double s0 = column.scale;
    const PanelShape& labels = shapeFor(layout.labels);
    const int inset = (int)std::lround(SHAPE_LABEL_INSET * s0);
    // centres at size 1, from the labels' edge and the MASS label's top
    const double LABELS_CX = layout.labelsCx, LABELS_CY = layout.labelsCy;
    const double COMP_CX = layout.compCx, COMP_CY = layout.compCy;
    const double SCU_CX = layout.scuCx, SCU_CY = layout.scuCy;
    const cv::Point2d centre(column.labels.x - inset + labels.width * s0 / 2.0,
                             column.labels.y - inset + labels.height * s0 / 2.0);
    cv::Point2d found[2];
    const char words[2] = {'C', 'U'};
    const double wordCx[2] = {COMP_CX, SCU_CX}, wordCy[2] = {COMP_CY, SCU_CY};
    for (int w = layout.comp ? 0 : 1; w < 2; w++) {
        const cv::Mat templ = shapeSized(shapeFor(words[w]), s0);
        const double expectX = centre.x + (wordCx[w] - LABELS_CX) * s0;
        const double expectY = centre.y + (wordCy[w] - LABELS_CY) * s0;
        const int slack = (std::max)(4, (int)std::lround(0.07 * 190 * s0));
        const cv::Rect window((int)std::lround(expectX - templ.cols / 2.0) - slack,
                              (int)std::lround(expectY - templ.rows / 2.0) - slack,
                              templ.cols + 2 * slack, templ.rows + 2 * slack);
        cv::Point2d at;
        double score = -1;
        // "SCU" follows the figure in the figure's ink, which on the MOLE's
        // turret is white beside orange labels
        if (!peakIn(darkest, window, templ, at, score) || score < 0.60) {
            if (!otherInk || !peakIn(*otherInk, window, templ, at, score) || score < 0.60) return false;
        }
        found[w] = at + cv::Point2d(templ.cols / 2.0, templ.rows / 2.0);
    }
    const double sx = (found[1].x - centre.x) / (SCU_CX - LABELS_CX);
    const double syScu = (found[1].y - centre.y) / (SCU_CY - LABELS_CY);
    // without COMP. (the long panel) the size stands on SCU alone
    const double syComp = layout.comp ? (found[0].y - centre.y) / (COMP_CY - LABELS_CY) : syScu;
    const double lo = (std::min)({sx, syScu, syComp}), hi = (std::max)({sx, syScu, syComp});
    if (lo <= 0 || hi - lo > 0.03 * hi) return false;
    const double wx = SCU_CX - LABELS_CX, wyU = SCU_CY - LABELS_CY;
    const double wyC = layout.comp ? COMP_CY - LABELS_CY : 0.0;
    const double scale = (sx * wx + syScu * wyU + syComp * wyC) / (wx + wyU + wyC);
    if (std::abs(scale - s0) > 0.08 * s0) return false;
    column.scale = scale;
    column.labels = cv::Point((int)std::lround(centre.x - LABELS_CX * scale),
                              (int)std::lround(centre.y - LABELS_CY * scale));
    return true;
}

// A label column of another shape, looked for right where one was found: the
// short column matches the written-out labels too (0.74 on the test picture),
// and which panel it is shows in which of the two matches better.
LabelColumn labelColumnNear(const cv::Mat& darkest, const LabelColumn& near, char glyph) {
    LabelColumn best;
    const PanelShape& shape = shapeFor(glyph);
    const int inset = (int)std::lround(SHAPE_LABEL_INSET * near.scale);
    const cv::Point from = near.labels - cv::Point(inset, inset);
    const int slack = (std::max)(4, (int)std::lround(8 * near.scale));
    for (double f : {0.94, 0.96, 0.98, 1.0, 1.02, 1.04, 1.06}) {
        const double scale = near.scale * f;
        const cv::Mat templ = shapeSized(shape, scale);
        const cv::Rect window = cv::Rect(from.x - slack, from.y - slack, templ.cols + 2 * slack,
                                         templ.rows + 2 * slack) & cv::Rect(0, 0, darkest.cols, darkest.rows);
        if (window.width <= templ.cols || window.height <= templ.rows) continue;
        cv::Mat result;
        cv::matchTemplate(darkest(window), templ, result, cv::TM_CCOEFF_NORMED);
        double score = 0;
        cv::Point at;
        cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
        if (score > best.score) {
            const int own = (int)std::lround(SHAPE_LABEL_INSET * scale);
            best.score = score;
            best.scale = scale;
            best.labels = window.tl() + at + cv::Point(own, own);
        }
    }
    return best;
}

// Which numeral the cut at `at` is: the nearest of the clustered shapes names
// it, and `likeness` gets the nearest of each numeral's shapes
// A glyph's cell cut out at the shapes' own size, from its top left to a
// fraction of a pixel. Cut at whole pixels, the same numeral came out half a
// pixel one way or the other from look to look, and at eleven pixels - eight
// at 1080 lines - half a pixel is most of what tells a 0 from an 8.
cv::Mat glyphCut(const cv::Mat& grey, const cv::Point2d& at, double scale, int w, int h) {
    const double right = at.x + w * scale, bottom = at.y + h * scale;
    if (at.x < 0 || at.y < 0 || right > grey.cols || bottom > grey.rows) return cv::Mat();
    const cv::Matx23d map(scale, 0, at.x + 0.5 * scale - 0.5, 0, scale, at.y + 0.5 * scale - 0.5);
    cv::Mat cut;
    cv::warpAffine(grey, cut, map, cv::Size(w, h), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
    return cut;
}

}  // namespace panel_detail

namespace {

int nearestDigit(const cv::Mat& grey, const cv::Point2d& at, double scale, std::array<float, 10>& likeness,
                 float& lead) {
    constexpr int W = 9, H = 15;
    static_assert(sizeof(PANEL_DIGITS[0].grey) == sizeof(float) * W * H, "digit shapes are 9 x 15");
    likeness.fill(-2.0f);
    lead = 0;
    cv::Mat patch = glyphCut(grey, at, scale, W, H);
    if (patch.empty()) return -1;
    patch = patch.reshape(1, 1).clone();
    patch -= cv::mean(patch)[0];
    const double length = cv::norm(patch);
    if (length < 1e-6) return -1;
    patch /= length;
    const float* p = patch.ptr<float>(0);
    // For the bench only: SCMINER_DIGITS names a file of other shapes - ones
    // clustered from one recording, to be tried on the other
    static const std::vector<PanelDigitShape> fromFile = [] {
        std::vector<PanelDigitShape> shapes;
        const char* path = DEV_ENV("SCMINER_DIGITS");
        if (!path) return shapes;
        std::ifstream in(path, std::ios::binary);
        int count = 0;
        in.read((char*)&count, sizeof(count));
        for (int i = 0; i < count && in; i++) {
            PanelDigitShape shape{};
            in.read((char*)&shape.digit, sizeof(shape.digit));
            in.read((char*)shape.grey, sizeof(shape.grey));
            shapes.push_back(shape);
        }
        return shapes;
    }();
    // The shapes cut at the size nearest the panel's: full size, or brought
    // down to 1080 lines
    const bool reduced = scale < 0.875;
    const int shapeCount = !fromFile.empty() ? (int)fromFile.size() : reduced ? PANEL_DIGIT_SMALL_COUNT : PANEL_DIGIT_COUNT;
    const PanelDigitShape* shapes = !fromFile.empty() ? fromFile.data() : reduced ? PANEL_DIGITS_SMALL : PANEL_DIGITS;
    for (int i = 0; i < shapeCount; i++) {
        const float* e = shapes[i].grey;
        float dot = 0.0f;
        for (int d = 0; d < W * H; d++) dot += p[d] * e[d];
        float& best = likeness[shapes[i].digit];
        if (dot > best) best = dot;
    }
    int top = 0;
    for (int d = 1; d < 10; d++) {
        if (likeness[d] > likeness[top]) top = d;
    }
    float second = -2.0f;
    for (int d = 0; d < 10; d++) {
        if (d != top && likeness[d] > second) second = likeness[d];
    }
    lead = likeness[top] - second;
    return top;
}

// Which numeral the glyph placed at `at` is, by the font's own averaged
// numerals, for a font without clustered shapes of its own. The turret's 0, 6,
// 8 and 9 share one oval and differ only inside it - the 0's slash, the 6's
// and 9's open corners, the 8's waist - and matched over the whole cell the
// oval swamps that: 103.69 reads as 103.09. So each pixel counts by how much
// the ten numerals differ there, and the cell is cut at the numerals' own
// size to a fraction of a pixel, as the clustered shapes are.
int nearestMean(const cv::Mat& grey, const cv::Point2d& at, double scale, const PanelFont& font,
                std::array<float, 10>& likeness, float& lead) {
    struct Book {
        int w = 0, h = 0;
        std::vector<cv::Mat> numerals;   // weighted-centred, one row each
        std::vector<double> norms;
        cv::Mat weight;
        double weightSum = 0;
    };
    static std::map<const PanelFont*, Book> books;
    Book& book = books[&font];
    if (book.numerals.empty()) {
        const PanelShape& first = shapeFor(font.numerals[0]);
        book.w = first.width;
        book.h = first.height;
        cv::Mat stack(10, book.w * book.h, CV_32F);
        for (int d = 0; d < 10; d++) {
            const PanelShape& shape = shapeFor(font.numerals[d]);
            cv::Mat t = cv::Mat(shape.height, shape.width, CV_32F, const_cast<float*>(shape.grey)).clone().reshape(1, 1);
            t -= cv::mean(t)[0];
            t /= (std::max)(1e-6, cv::norm(t));
            t.copyTo(stack.row(d));
        }
        cv::Mat mean, spread;
        cv::reduce(stack, mean, 0, cv::REDUCE_AVG);
        cv::Mat apart = stack - cv::repeat(mean, 10, 1);
        cv::reduce(apart.mul(apart), spread, 0, cv::REDUCE_AVG);
        cv::sqrt(spread, book.weight);
        book.weight /= (std::max)(1e-9, cv::mean(book.weight)[0]);
        // no pixel counts for nothing: a speck of rock there must still cost
        book.weight = cv::max(book.weight, 0.25);
        book.weightSum = cv::sum(book.weight)[0];
        for (int d = 0; d < 10; d++) {
            cv::Mat t = stack.row(d).clone();
            t -= cv::sum(t.mul(book.weight))[0] / book.weightSum;
            book.norms.push_back(std::sqrt(cv::sum(t.mul(t).mul(book.weight))[0]));
            book.numerals.push_back(t);
        }
    }
    likeness.fill(-2.0f);
    lead = 0;
    cv::Mat patch = glyphCut(grey, at, scale, book.w, book.h);
    if (patch.empty()) return -1;
    patch = patch.reshape(1, 1).clone();
    patch -= cv::sum(patch.mul(book.weight))[0] / book.weightSum;
    const double length = std::sqrt(cv::sum(patch.mul(patch).mul(book.weight))[0]);
    if (length < 1e-6) return -1;
    const cv::Mat weighted = patch.mul(book.weight);
    for (int d = 0; d < 10; d++) {
        if (book.norms[d] < 1e-9) continue;
        likeness[d] = (float)(weighted.dot(book.numerals[d]) / (length * book.norms[d]));
    }
    int top = 0;
    for (int d = 1; d < 10; d++) {
        if (likeness[d] > likeness[top]) top = d;
    }
    float second = -2.0f;
    for (int d = 0; d < 10; d++) {
        if (d != top && likeness[d] > second) second = likeness[d];
    }
    lead = likeness[top] - second;
    return top;
}

// How much brighter than the line's own ground the brightest tenth of a
// patch is
float contrastIn(const cv::Mat& grey, const cv::Rect& where, float ground) {
    const cv::Rect safe = where & cv::Rect(0, 0, grey.cols, grey.rows);
    if (safe.area() <= 0) return 0.0f;
    std::vector<float> v;
    v.reserve(safe.area());
    for (int y = safe.y; y < safe.y + safe.height; y++) {
        const float* p = grey.ptr<float>(y);
        for (int x = safe.x; x < safe.x + safe.width; x++) v.push_back(p[x]);
    }
    const size_t k = v.size() * 9 / 10;
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k] - ground;
}

float medianIn(const cv::Mat& grey, const cv::Rect& where) {
    const cv::Rect safe = where & cv::Rect(0, 0, grey.cols, grey.rows);
    if (safe.area() <= 0) return 0.0f;
    std::vector<float> v;
    v.reserve(safe.area());
    for (int y = safe.y; y < safe.y + safe.height; y++) {
        const float* p = grey.ptr<float>(y);
        for (int x = safe.x; x < safe.x + safe.width; x++) v.push_back(p[x]);
    }
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}

}  // namespace

namespace panel_detail {

// One figure, from its left edge and its bottom. format: 0 whole, 1 per
// cent, 2 two places
ShapeRow readShapeRow(const cv::Mat& grey, const cv::Point& leftBottom, double scale, int format,
                      const PanelFont& font /* = PROSPECTOR_FONT */) {
    StageClock clock("  readShapeRow");
    ShapeRow row;
    static const std::string glyphs = "0123456789%";
    std::vector<cv::Mat> shapes;
    for (int k = 0; k < 11; k++) shapes.push_back(shapeSized(shapeFor(font.numerals[k]), scale));
    const int th = shapes[0].rows;
    const int digitH = (int)std::lround(font.digitH * scale);
    const int expectTop = leftBottom.y - digitH - (int)std::lround(font.above * scale);
    const int slackY = (std::max)(2, (int)std::lround(2 * scale));
    const cv::Rect band = cv::Rect(leftBottom.x - (int)std::lround(10 * scale), expectTop - slackY,
                                   (int)std::lround((font.advance * 9 + 34) * scale), th + 2 * slackY) &
                          cv::Rect(0, 0, grey.cols, grey.rows);
    if (band.height < th + 1 || band.width < shapes.back().cols * 3) return row;

    // for each glyph, its best match over the rows at each left edge
    std::vector<std::vector<float>> columns(shapes.size());
    std::vector<std::vector<int>> tops(shapes.size());
    std::vector<cv::Mat> results(shapes.size());
    for (size_t k = 0; k < shapes.size(); k++) {
        cv::Mat& result = results[k];
        cv::matchTemplate(grey(band), shapes[k], result, cv::TM_CCOEFF_NORMED);
        columns[k].assign(result.cols, -2.0f);
        tops[k].assign(result.cols, 0);
        for (int y = 0; y < result.rows; y++) {
            const float* r = result.ptr<float>(y);
            for (int x = 0; x < result.cols; x++) {
                if (r[x] > columns[k][x]) {
                    columns[k][x] = r[x];
                    tops[k][x] = y;
                }
            }
        }
    }
    const int slackX = (std::max)(2, (int)std::lround(2 * scale));
    // glyph k centred near cx (band coordinates): its best score and centre
    auto match = [&](size_t k, double cx, int slack, double& centre, cv::Point* where = nullptr) {
        const int w = shapes[k].cols;
        const int left = (int)std::lround(cx - w / 2.0);
        float best = -2.0f;
        for (int dx = -slack; dx <= slack; dx++) {
            const int x = left + dx;
            if (x < 0 || x >= (int)columns[k].size()) continue;
            if (columns[k][x] > best) {
                best = columns[k][x];
                centre = x + w / 2.0;
                if (where) *where = cv::Point(band.x + x, band.y + tops[k][x]);
            }
        }
        return best;
    };
    struct Option {
        char glyph = 0;
        float score = -2.0f, runnerUp = -2.0f;
        double centre = 0;
        bool afterStop = false;
        cv::Point at;
        size_t shape = 0;         // which shape placed it
    };
    // the peak of a shape's map at a place, to a fraction of a pixel
    auto finer = [&](const Option& o) {
        const cv::Mat& map = results[o.shape];
        const int x = o.at.x - band.x, y = o.at.y - band.y;
        auto offset = [](double before, double peak, double after) {
            const double curve = before - 2 * peak + after;
            return std::abs(curve) < 1e-9 ? 0.0 : (std::max)(-0.5, (std::min)(0.5, (before - after) / (2 * curve)));
        };
        double dx = 0, dy = 0;
        if (x > 0 && x + 1 < map.cols && y >= 0 && y < map.rows) {
            dx = offset(map.at<float>(y, x - 1), map.at<float>(y, x), map.at<float>(y, x + 1));
        }
        if (y > 0 && y + 1 < map.rows && x >= 0 && x < map.cols) {
            dy = offset(map.at<float>(y - 1, x), map.at<float>(y, x), map.at<float>(y + 1, x));
        }
        return cv::Point2d(o.at.x + dx, o.at.y + dy);
    };
    auto numeral = [&](double cx, int slack) {
        Option o;
        for (size_t k = 0; k < 10; k++) {
            double c = cx;
            cv::Point where;
            const float sc = match(k, cx, slack, c, &where);
            if (sc > o.score) {
                o.runnerUp = o.score;
                o.score = sc;
                o.glyph = glyphs[k];
                o.centre = c;
                o.at = where;
                o.shape = k;
            } else if (sc > o.runnerUp) {
                o.runnerUp = sc;
            }
        }
        return o;
    };

    const double first = leftBottom.x + font.firstCentre * scale - band.x;
    double last = first;
    bool stop = false, ended = false;
    int decimals = 0, count = 0;
    float worst = 2.0f, margin = 2.0f, total = 0.0f;
    // The line's ground, and how far above it the glyphs so far stood. Rock
    // behind the end of a figure still matches a numeral now and then - 7148
    // came back as 714864 - but it is never as bright as the figure.
    const float ground = medianIn(grey, band);
    std::vector<float> lifts;
    std::string trace;
    for (int n = 0; n < 9 && !ended; n++) {
        std::vector<Option> options;
        if (n == 0) {
            options.push_back(numeral(first, slackX + 1));
        } else {
            options.push_back(numeral(last + font.advance * scale, slackX));
            if (format == 2 && !stop) {
                Option o = numeral(last + font.stopAdvance * scale, slackX);
                o.afterStop = true;
                options.push_back(o);
            }
            if (format == 1) {
                Option o;
                double c = last + font.pctAdvance * scale;
                o.score = match(10, last + font.pctAdvance * scale, slackX, c, &o.at);
                o.shape = 10;
                o.glyph = '%';
                o.centre = c;
                options.push_back(o);
            }
        }
        size_t pick = 0;
        for (size_t i = 1; i < options.size(); i++) {
            if (options[i].score > options[pick].score) pick = i;
        }
        Option o = options[pick];
        const int wCell = o.glyph == '%' ? shapes[10].cols : shapes[0].cols;
        const cv::Rect cell(band.x + (int)std::lround(o.centre - wCell / 2.0),
                            expectTop + (int)std::lround(font.above * scale), wCell, digitH);
        const float lift = contrastIn(grey, cell, ground);
        if (!lifts.empty()) {
            std::vector<float> sorted = lifts;
            std::sort(sorted.begin(), sorted.end());
            const float typical = sorted[sorted.size() / 2];
            if (lift < typical * 0.55f) {
                row.ended = "faint";
                break;
            }
        }
        // Bright, but nothing a numeral matches: something is there that
        // cannot be read, and stopping short of it would make 5359 a 53
        if (o.score < SHAPE_GLYPH_FLOOR || (count > 0 && o.score < total / count - 0.20f)) {
            row.ended = lifts.empty() ? "floor" : "unread";
            if (!lifts.empty()) row.text += '?';
            break;
        }
        lifts.push_back(lift);
        // The shapes placed the glyph; the clustered numerals say which it is
        float digitLead = 2.0f;
        std::array<float, 10> likeness{};
        const cv::Point2d fine = finer(o);
        if (o.glyph != '%') {
            const int d = font.clustered ? nearestDigit(grey, fine, scale, likeness, digitLead)
                                         : nearestMean(grey, fine, scale, font, likeness, digitLead);
            if (d >= 0) o.glyph = (char)('0' + d);
            row.likeness.push_back(likeness);
            row.lead = (std::min)(row.lead, digitLead);
        }
        float rival = o.runnerUp;
        for (size_t i = 0; i < options.size(); i++) {
            if (i != pick) rival = (std::max)(rival, options[i].score);
        }
        char part[40];
        std::snprintf(part, sizeof(part), "%s%s%c%.2f/%.3f", trace.empty() ? "" : " ", o.afterStop ? "." : "",
                      o.glyph, o.score, o.glyph == '%' ? o.score - rival : digitLead);
        trace += part;
        if (o.afterStop) {
            row.text += '.';
            stop = true;
        }
        row.text += o.glyph;
        row.at.push_back(fine);
        worst = (std::min)(worst, o.score);
        if (o.glyph == '%' || o.afterStop) margin = (std::min)(margin, o.score - rival);
        total += o.score;
        count++;
        const int w = o.glyph == '%' ? shapes[10].cols : shapes[0].cols;
        const cv::Rect glyphBox(band.x + (int)std::lround(o.centre - w / 2.0), expectTop, w, th);
        row.box = row.box.width == 0 ? glyphBox : (row.box | glyphBox);
        last = o.centre;
        if (stop && o.glyph != '%') decimals++;
        if (o.glyph == '%') ended = true;
        if (format == 2 && decimals == 2) ended = true;
    }
    row.trace = trace;
    row.ground = ground;
    if (!lifts.empty()) {
        std::vector<float> sorted = lifts;
        std::sort(sorted.begin(), sorted.end());
        row.lift = sorted[sorted.size() / 2];
    }
    if (count == 0) return row;
    row.worst = worst;
    row.margin = margin;
    row.mean = total / count;
    static const float least = DEV_ENV("SCMINER_SHAPE_MIN") ? (float)std::atof(DEV_ENV("SCMINER_SHAPE_MIN")) : 0.70f;
    static const float lead = DEV_ENV("SCMINER_SHAPE_LEAD") ? (float)std::atof(DEV_ENV("SCMINER_SHAPE_LEAD")) : 0.005f;
    if (worst < least) return row;
    if (format == 0) row.placed = faceWhole(row.text) >= 0;
    if (format == 1) row.placed = facePercent(row.text) >= 0;
    if (format == 2) row.placed = faceTwoPlaces(row.text, true) >= 0;
    row.read = row.placed && row.lead >= lead;
    return row;
}

// The volume: "COMP.  21.30 SCU", right-aligned against SCU, so its last
// numeral sits at the same place whatever its length. Tried from the
// longest it can be down: started one numeral too far right, 21.30 reads
// as a perfectly good 1.30, but started too far left the first cell is
// empty and the reading fails. `labels` in the coordinates of `scuInk`,
// the white ink the volume is written in; `others` the other white inks,
// for the turret's numerals.
float volumeEndingAt(const cv::Mat& scuInk, const std::function<const cv::Mat&(int)>* others,
                     const cv::Point& labels, double s, const PanelLayout& layout, const PanelFont& font,
                     double lastCentre, ShapeRow& found) {
    for (int whole = 3; whole >= 1; whole--) {
        const double firstCentre = lastCentre - font.advance - font.stopAdvance - font.advance * (whole - 1);
        const cv::Point leftBottom(labels.x + (int)std::lround((firstCentre - font.firstCentre) * s),
                                   labels.y + (int)std::lround(layout.scuBottom * s));
        ShapeRow scu = readShapeRow(scuInk, leftBottom, s, 2, font);
        // ...in the turret's numerals: in each white ink, the clearest
        // reading kept, as for its figures (never dark on bright: the white
        // figures turned over read a bright ground as figures)
        if (!font.clustered && others) {
            for (int which : {5, 1}) {
                ShapeRow other = readShapeRow((*others)(which), leftBottom, s, 2, font);
                if (!other.placed) continue;
                if (!scu.placed || other.worst + other.lead > scu.worst + scu.lead) scu = other;
            }
        }
        if (!scu.placed || scu.text.find('.') != (size_t)whole) continue;
        // ...and a shorter reading only when nothing stands before it: a 5
        // too faint to match over the ice still lifts off the ground, and
        // without it 50.03 was 0.03
        const cv::Rect before((int)std::lround(labels.x + (firstCentre - font.advance - 4.5) * s),
                              leftBottom.y - (int)std::lround(font.digitH * s), (int)std::lround(9 * s),
                              (int)std::lround(font.digitH * s));
        if (whole < 3 && contrastIn(scuInk, before, scu.ground) >= scu.lift * 0.55f) return -1;
        found = scu;
        return faceTwoPlaces(scu.text, true);
    }
    return -1;
}

// Whether a figure's strokes are green or red rather than white. The HUD adds
// its light to what is behind it, and white added to anything is white: all
// three channels run up to the top. Green added to the blue of a bright sky
// is green and blue at the top and red well short of it - 155/250/240 on the
// savrilium rock, which is why asking for green over blue did not work. So:
// the brightest quarter of the box by all three channels together, which is
// the strokes whatever the ground, and how far the weakest channel of those
// falls short of the strongest.
float strokeWhiteness(const cv::Mat& bgr, const cv::Rect& where) {
    const cv::Rect safe = where & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.width < 4 || safe.height < 4) return 1.0f;
    std::vector<std::pair<int, float>> px;          // brightness, weakest over strongest
    for (int y = safe.y; y < safe.y + safe.height; y++) {
        const cv::Vec3b* row = bgr.ptr<cv::Vec3b>(y);
        for (int x = safe.x; x < safe.x + safe.width; x++) {
            const int b = row[x][0], g = row[x][1], r = row[x][2];
            const int top = (std::max)({b, g, r}), least = (std::min)({b, g, r});
            px.push_back({b + g + r, top > 0 ? (float)least / top : 1.0f});
        }
    }
    std::sort(px.begin(), px.end(), [](const std::pair<int, float>& a, const std::pair<int, float>& c) {
        return a.first > c.first;
    });
    const size_t n = (std::max)((size_t)4, px.size() / 4);
    std::vector<float> ratios;
    for (size_t i = 0; i < n && i < px.size(); i++) ratios.push_back(px[i].second);
    std::sort(ratios.begin(), ratios.end());
    return ratios[ratios.size() / 2];
}

// A resistance may be green or red: read in every channel that could carry
// it, and the best-matched reading kept
ShapeRow readResistanceRow(const cv::Mat& bgr, const cv::Mat& darkest, const cv::Point& leftBottom, double scale,
                           cv::Mat* greyUsed, const PanelFont& font /* = PROSPECTOR_FONT */,
                           const std::function<const cv::Mat&(int)>* inks /* = nullptr */) {
    ShapeRow res;
    for (int which = 0; which < 4; which++) {
        // the reader's own inks about the panel when it has them: turned into
        // grey over the whole screen, three of them cost 60 ms a look
        const cv::Mat grey = which == 0 ? darkest : inks ? (*inks)(which) : channelGrey(bgr, which);
        ShapeRow r = readShapeRow(grey, leftBottom, scale, 1, font);
        const bool better = r.placed ? (!res.placed || r.mean > res.mean) : (!res.placed && res.text.empty());
        if (better) {
            res = r;
            if (greyUsed) *greyUsed = grey;
        }
    }
    return res;
}

const std::vector<double>& labelScalesFor(int rows) {
    static std::map<int, std::vector<double>> byRows;
    std::vector<double>& scales = byRows[rows];
    if (scales.empty()) {
        // up to 1.64: from the MOLE's turret the panel stands 1.44 times the
        // size it has in a Prospector on the same 5120 x 1440 screen
        for (double f : {0.70, 0.78, 0.86, 0.94, 1.0, 1.07, 1.16, 1.26, 1.38, 1.50, 1.64}) {
            scales.push_back(rows / 1440.0 * f);
        }
    }
    return scales;
}

}  // namespace panel_detail

ShapeFound findShapeIn(const cv::Mat& frame, const cv::Rect& region, int ink, const PanelShape& shape,
                       const std::vector<double>& scales) {
    ShapeFound found;
    const cv::Mat bgr = asBgr(frame);
    const cv::Rect r = region & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (r.width < 8 || r.height < 8 || scales.empty()) return found;
    const cv::Mat grey = channelGrey(bgr(r), ink);
    const LabelColumn c = findLabelColumnShape(grey, scales, shape, nullptr);
    if (c.score < 0) return found;
    found.at = c.labels + r.tl();
    found.scale = c.scale;
    found.score = c.score;
    return found;
}

bool findPanelLabels(const cv::Mat& frame, cv::Point& labels, double& scale, double& score) {
    const cv::Mat darkest = channelGrey(asBgr(frame), 0);
    const LabelColumn column = findLabelColumn(darkest, labelScalesFor(frame.rows));
    labels = column.labels;
    scale = column.scale;
    score = column.score;
    return column.score >= 0.70;
}

}  // namespace SCMiner
