// The self-test of the signature scan's own loops against what they stand for: the connected parts of a mask against
// OpenCV's labelling (MaskParts.h).
#include "SelfTestSupport.h"

#include "MaskParts.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <random>

namespace selftest_detail {

namespace {

// --- the parts of a mask ---

// A made mask: `share` of 256 of its pixels set, loose ones or lumps like strokes and terrain. A cut out of a larger
// picture that is set all round it, so that a pixel read past the edge shows.
cv::Mat madeMask(std::mt19937& made, int width, int height, int share, bool lumps) {
    cv::Mat noise(height, width, CV_8U);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) noise.at<uchar>(y, x) = static_cast<uchar>(made() >> 24);
    }
    int level = share;
    if (lumps) {
        cv::blur(noise, noise, cv::Size(3, 3));
        level = 128 + (share - 128) / 3;   // the blur draws the values together
    }
    cv::Mat around(height + 3, width + 5, CV_8U, cv::Scalar(255));
    cv::Mat mask = around(cv::Rect(3, 1, width, height));
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const bool set = noise.at<uchar>(y, x) < level;
            mask.at<uchar>(y, x) = set ? static_cast<uchar>(1 + made() % 255) : 0;
        }
    }
    return mask;
}

bool sameRow(const cv::Mat& a, const cv::Mat& b, int y) {
    return std::equal(a.ptr<int>(y), a.ptr<int>(y) + a.cols, b.ptr<int>(y));
}

// Whether maskParts says what OpenCV says: how many parts, the box and the area of each, the picture of the labels -
// and the same parts where nobody asks for that picture
bool partsAsOpenCv(const cv::Mat& mask) {
    cv::Mat labels, stats, centroids, ownLabels, ownStats, statsAlone;
    const int count = cv::connectedComponentsWithStats(mask, labels, stats, centroids, 8, CV_32S);
    if (SCMiner::maskParts(mask, ownStats, &ownLabels) != count || ownStats.size() != stats.size() ||
        ownLabels.size() != labels.size() || SCMiner::maskParts(mask, statsAlone) != count) {
        return false;
    }
    for (int i = 1; i < count; i++) {
        if (!sameRow(ownStats, stats, i) || !sameRow(statsAlone, stats, i)) return false;
    }
    for (int y = 0; y < labels.rows; y++) {
        if (!sameRow(ownLabels, labels, y)) return false;
    }
    return true;
}

void checkMaskParts(bool& allPassed) {
    std::mt19937 made(20261224);
    // the crops the reader labels, of every size and from thin to dense
    constexpr int LARGEST = 48;
    int masks = 0, same = 0;
    for (int height = 1; height <= LARGEST; height++) {
        for (int width = 1; width <= LARGEST; width++) {
            const int share = 8 + static_cast<int>(made() % 240);
            same += partsAsOpenCv(madeMask(made, width, height, share, masks % 2 == 1));
            masks++;
        }
    }
    allPassed &= check(same == masks, "a mask's parts are OpenCV's - count, boxes, areas, labels - on " +
                                          std::to_string(same) + " of " + std::to_string(masks) +
                                          " made masks of every size to " + std::to_string(LARGEST));
    // the locator's: the search near the last marker and the wide one, an odd width and height among them
    bool whole = true;
    for (const cv::Size area : {cv::Size(652, 480), cv::Size(853, 681)}) {
        for (int share : {20, 90, 128, 200}) {
            for (bool lumps : {false, true}) whole &= partsAsOpenCv(madeMask(made, area.width, area.height, share, lumps));
        }
    }
    allPassed &= check(whole, "...and on masks as large as the locator's search areas");
    // shapes that join late: teeth that meet at the bottom row, touching corners, all set, nothing set
    cv::Mat comb(31, 64, CV_8U, cv::Scalar(0)), corners(33, 40, CV_8U, cv::Scalar(0));
    for (int x = 0; x < comb.cols; x += 2) comb.col(x).setTo(255);
    comb.row(comb.rows - 1).setTo(255);
    for (int y = 0; y < corners.rows; y++) {
        for (int x = y % 2; x < corners.cols; x += 2) corners.at<uchar>(y, x) = 255;
    }
    const cv::Mat full(17, 35, CV_8U, cv::Scalar(255)), blank(17, 35, CV_8U, cv::Scalar(0));
    cv::Mat stats;
    allPassed &= check(partsAsOpenCv(comb) && SCMiner::maskParts(comb, stats) == 2 && partsAsOpenCv(corners) &&
                           SCMiner::maskParts(corners, stats) == 2 && partsAsOpenCv(full) && partsAsOpenCv(blank) &&
                           SCMiner::maskParts(blank, stats) == 1,
                       "...and on a comb, touching corners, a mask all set and one with nothing set");
}

}  // namespace

void checkScanKernels(bool& allPassed) {
    checkMaskParts(allPassed);
}

}  // namespace selftest_detail
