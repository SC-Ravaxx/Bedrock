// The self-test of what a look for the 5.0 panel does to spare the processor, each against the plain way of doing it.
// The label column's search by tiles (matchSizes in src/panel/FiveColumn.cpp; TileMatch.cpp, TileSumsAvx.cpp): each
// size's best match on ink made in code - the sizes, bands and column shapes of a look at three heights of the screen -
// against cv::matchTemplate and cv::minMaxLoc, score and place alike; on pictures whose sizes the tiles leave to those
// two; and without the tiles, as on a CPU that has no AVX.
#include "SelfTestSupport.h"

#include "../net/NetKernels.h"
#include "../panel/PanelFiveDetail.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace selftest_detail {

namespace {

namespace five = SCMiner::five_detail;

// Whole numbers from a linear congruential generator: the same on every system
class Made {
public:
    explicit Made(std::uint32_t seed) : state_(seed) {}
    int below(int n) {
        state_ = state_ * 1664525u + 1013904223u;
        return static_cast<int>((static_cast<std::uint64_t>(state_) * static_cast<std::uint64_t>(n)) >> 32);
    }

private:
    std::uint32_t state_;
};

// The nine sizes of a label column a look searches at half size on a screen of so many lines (readPanelFive's scales)
std::vector<cv::Mat> nineSizes(const cv::Mat& column, double lines) {
    std::vector<cv::Mat> sizes;
    for (int k = 0; k < 9; k++) {
        const double s = (0.78 + 0.06 * k) * lines / 1440 / 2;
        cv::Mat shape;
        cv::resize(column, shape, cv::Size((int)std::lround(column.cols * s), (int)std::lround(column.rows * s)), 0, 0,
                   s < 1 ? cv::INTER_AREA : cv::INTER_LINEAR);
        sizes.push_back(shape);
    }
    return sizes;
}

// Ink as a look has it at half size, quarters of a brightness: faint ground, bright strokes and, faded, a column
cv::Mat madeInk(const cv::Size& size, const cv::Mat& column, std::uint32_t seed) {
    Made made(seed);
    cv::Mat ink = cv::Mat::zeros(size, CV_32F);
    for (int y = 0; y < ink.rows; y++) {
        for (int x = 0; x < ink.cols; x++) ink.at<float>(y, x) = made.below(3) ? 0.0f : made.below(48) / 4.0f;
    }
    for (int k = size.area() / 2000; k > 0; k--) {
        const cv::Rect stroke(made.below(size.width), made.below(size.height), 1 + made.below(12), 1 + made.below(5));
        ink(stroke & cv::Rect({0, 0}, size)).setTo((80 + made.below(840)) / 4.0f);
    }
    if (column.cols < size.width && column.rows < size.height) {
        const cv::Rect at(made.below(size.width - column.cols), made.below(size.height - column.rows), column.cols, column.rows);
        ink(at) += 0.4 * column;
    }
    return ink;
}

// How many of the shapes the tiles told, where matchSizes finds each one's best match where cv::matchTemplate and
// cv::minMaxLoc do, at the same score, and leaves those not smaller than the ink alone; -1 where it does not
int toldAsOpenCv(const cv::Mat& ink, const std::vector<cv::Mat>& shapes, bool tiles) {
    std::vector<double> scores;
    std::vector<cv::Point> at;
    std::vector<char> taken;
    const int told = five::matchSizes(ink, shapes, scores, at, taken, tiles);
    if (scores.size() != shapes.size() || at.size() != shapes.size() || taken.size() != shapes.size()) return -1;
    for (size_t i = 0; i < shapes.size(); i++) {
        if (shapes[i].cols >= ink.cols || shapes[i].rows >= ink.rows) {
            if (taken[i]) return -1;
            continue;
        }
        cv::Mat matches;
        double score = 0;
        cv::Point place;
        cv::matchTemplate(ink, shapes[i], matches, cv::TM_CCOEFF_NORMED);
        cv::minMaxLoc(matches, nullptr, &score, nullptr, &place);
        if (!taken[i] || scores[i] != score || at[i] != place) return -1;
    }
    return told;
}

void checkLabelColumnTiles(bool& allPassed) {
    const bool avx = SCMiner::net::cpuHasAvx();
    const std::string noAvx = avx ? "" : " (no AVX on this CPU: cv::matchTemplate itself)";
    // the parts of a frame a look searches, at half size: the band beside the reticle, the turret's, the last place's room
    struct Part {
        cv::Size size;
        double lines;
    };
    const Part parts[] = {{{756, 612}, 1440}, {{216, 216}, 1440}, {{127, 113}, 1440}, {{567, 459}, 1080}, {{1134, 918}, 2160}};
    const cv::Mat columns[] = {five::firstLabels().shape, five::otherLabels().shape};
    int sizes = 0, told = 0, plain = 0;
    std::uint32_t seed = 24;
    for (const Part& part : parts) {
        const std::vector<cv::Mat> shapes = nineSizes(columns[seed % 2], part.lines);
        const cv::Mat ink = madeInk(part.size, shapes[seed % 9], seed);
        sizes += static_cast<int>(shapes.size());
        told += toldAsOpenCv(ink, shapes, avx);
        plain += std::abs(toldAsOpenCv(ink, shapes, false));
        seed++;
    }
    allPassed &= check(told == (avx ? sizes : 0),
                       "the label column's " + std::to_string(sizes) + " sizes in five parts of a screen: the tiles find "
                       "each one's best match where cv::matchTemplate does, at the same score" + noAvx);

    // the same stripes everywhere match alike in thousands of places; a shape past half a tile, one of one brightness and
    // one wider than the ink
    const std::vector<cv::Mat> nine = nineSizes(columns[0], 1440);
    const std::vector<cv::Mat> odd = {nine[4], nineSizes(columns[0], 4320).back(), cv::Mat(20, 30, CV_32F, cv::Scalar(7)),
                                      madeInk({400, 20}, nine[4], 3)};
    cv::Mat stripes(300, 400, CV_32F);
    for (int x = 0; x < stripes.cols; x++) stripes.col(x).setTo(x % 8 < 3 ? 60 : 0);
    const cv::Mat ground = madeInk({300, 240}, nine[4], 7);
    allPassed &= check(toldAsOpenCv(stripes, odd, avx) == 0 && toldAsOpenCv(ground, odd, avx) == (avx ? 1 : 0),
                       "...and the sizes the tiles cannot tell are cv::matchTemplate's own" + noAvx);

    // a match of 1 in two places: the first of them; nothing but black: 0 at the first place
    cv::Mat twice = cv::Mat::zeros(240, 320, CV_32F);
    for (const cv::Point& p : {cv::Point(200, 40), cv::Point(30, 150)}) nine[4].copyTo(twice(cv::Rect(p, nine[4].size())));
    const int all = avx ? static_cast<int>(nine.size()) : 0;
    allPassed &= check(toldAsOpenCv(twice, nine, avx) == all && toldAsOpenCv(cv::Mat::zeros(240, 320, CV_32F), nine, avx) == all,
                       "...the first place of two that match alike, and a black picture" + noAvx);
    allPassed &= check(plain == 0 && toldAsOpenCv(stripes, odd, false) == 0 && toldAsOpenCv(ground, odd, false) == 0,
                       "...and with no AVX every size is cv::matchTemplate's");
}

}  // namespace

void checkLookCost(bool& allPassed) {
    checkLabelColumnTiles(allPassed);
}

}  // namespace selftest_detail
