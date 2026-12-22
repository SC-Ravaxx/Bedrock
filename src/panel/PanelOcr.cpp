// A row of the panel made ready for Tesseract (forOcr): the ore's name where
// the look named none (readScanPanel).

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

namespace panel_detail {

// One row of the panel, several ways, each blown up and turned dark-on-light
// - which is what Tesseract was trained on. Several, for two reasons:
//
// Brightness alone fails over a lit rock. The panel is drawn over whatever
// is behind it, and on a sunlit face the background is BRIGHTER than the
// glyphs - so a threshold learnt from brightness keeps the rock and throws
// the text away. What holds whatever the ground does is that the glyphs are
// white: neutral, and with no channel missing. The signature locator relies
// on the same property.
//
// And one rendering gives one answer, right or wrong. The same pixels
// thresholded the same way make the same mistake every time (a mass of
// 116,195 read as 118,195 on every look), and a median over repeats cannot
// mend that. Three renderings disagree about different digits, so the one
// they agree on is the one that is there.
std::vector<cv::Mat> forOcr(const cv::Mat& bgr, const cv::Rect& where) {
    std::vector<cv::Mat> out;
    cv::Rect safe = where & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.width < 6 || safe.height < 6) return out;

    std::vector<cv::Mat> planes;
    cv::split(bgr(safe), planes);
    const cv::Mat high = cv::max(planes[0], cv::max(planes[1], planes[2]));
    const cv::Mat low = cv::min(planes[0], cv::min(planes[1], planes[2]));
    cv::Mat neutral = 255 - (high - low);

    // Four times, not two. The glyphs come off the screen about 20 px tall,
    // and a threshold at that size closes the gap in the HUD's 6 - which is
    // exactly how 116,195 was read as 118,195, over and over, by all three
    // renderings at once. Enlarging BEFORE the threshold keeps the gap open,
    // and cubic interpolation is what makes the enlarged stroke smooth
    // enough for the threshold to follow it.
    const double by = (std::max)(4.0, 68.0 / safe.height);
    std::vector<cv::Mat> loosePass;
    for (const cv::Mat& channel : {high, low, neutral}) {
        cv::Mat big;
        cv::resize(channel, big, cv::Size(), by, by, cv::INTER_CUBIC);

        cv::Mat loose;
        const double level =
            cv::threshold(big, loose, 0, 255, cv::THRESH_BINARY_INV | cv::THRESH_OTSU);

        // ...and a tighter cut, on the core of the stroke alone. The HUD draws
        // its glyphs with a glow around them, and Otsu takes the glow with the
        // stroke: at four times the size the digits come out fat enough to
        // close the gap in a 6 and the tail of a 9, which is how 116,195 read
        // as 118,185 through every rendering at once. Raising the level past
        // Otsu leaves the core, and the core has the gaps.
        cv::Mat tight;
        cv::threshold(big, tight, level + (255.0 - level) * 0.35, 255, cv::THRESH_BINARY_INV);

        // Tight first. Where the two disagree the tight one is the one that
        // still has the gaps in its 6 and its 9, and the vote below takes the
        // first answer that two renderings share - so the order is the
        // preference.
        for (cv::Mat cut : {tight, loose}) {
            // Otsu splits whatever is in front of it, so on a row that is
            // mostly background it can come back inverted - the text black on
            // white is what Tesseract wants.
            if (cv::countNonZero(cut) < cut.total() / 2) cut = 255 - cut;
            cv::copyMakeBorder(cut, cut, 8, 8, 8, 8, cv::BORDER_CONSTANT, cv::Scalar(255));
            (cut.data == nullptr ? out : out).push_back(cut);
        }
    }
    (void)loosePass;
    return out;
}

}  // namespace panel_detail

}  // namespace SCMiner
