// The connected parts of a mask, worked out from the runs of its rows on the calling thread: the numbers
// cv::connectedComponentsWithStats gives for eight neighbours, in its order.
//
// OpenCV hands every picture of twelve rows and more to its thread pool there (twice the six threads the app runs
// with). A signature scan labels hundreds of digit crops, and waking the pool for each of them was two thirds of the
// scan's processor time: 304 ms a scan with OpenCV's call, 123 with this one (48 mining scans, 24 Dec 2026).
#pragma once

#include <opencv2/core.hpp>

namespace SCMiner {

// `mask`: 8 bits a pixel, set where not 0. `stats` is filled as OpenCV fills it - a row a label, its columns
// cv::CC_STAT_LEFT to cv::CC_STAT_AREA in whole numbers - but for label 0, the ground, whose row stays 0. `labels`,
// where given, becomes the picture of the labels (CV_32S). Returns how many labels there are, the ground's included.
int maskParts(const cv::Mat& mask, cv::Mat& stats, cv::Mat* labels = nullptr);

}  // namespace SCMiner
