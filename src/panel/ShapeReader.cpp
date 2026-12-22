// A shape of the label-column kind looked for as a picture in an ink
// (channelGrey, findLabelColumnShape, findShapeIn): the loadout reader's laser
// table, and the tools' shapes grown from one cut (ShapeTools.cpp).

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

namespace panel_detail {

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
            if (key == 100) small = darkest;
            else cv::resize(darkest, small, cv::Size(), key / 100.0, key / 100.0, cv::INTER_AREA);
        }
        const cv::Mat templ = shapeSized(column, scale * key / 100.0);
        if (small.cols <= templ.cols || small.rows <= templ.rows) continue;
        cv::Mat result;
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

}  // namespace SCMiner
