#pragma once
// What the scan panel's files in src/panel share, each defined in one of
// them: a frame as BGR, a row made ready for Tesseract, and a shape looked for
// as a picture in an ink. Internal; the API is include/ScanPanel.h.

#include "ScanPanel.h"

#include <vector>

#include "PanelShapes.h"

namespace SCMiner {

// What was one file's anonymous namespace: declared in panel_detail and seen
// unqualified in SCMiner, as the anonymous namespace's members were.
namespace panel_detail {}
using namespace panel_detail;

namespace panel_detail {

// ScanPanel.cpp
cv::Mat asBgr(const cv::Mat& frame);
// PanelOcr.cpp
std::vector<cv::Mat> forOcr(const cv::Mat& bgr, const cv::Rect& where);

constexpr int SHAPE_LABEL_INSET = 3;      // the label shape starts this far before the labels

// ShapeReader.cpp
cv::Mat shapeSized(const PanelShape& shape, double scale);
cv::Mat channelGrey(const cv::Mat& bgr, int which);

struct LabelColumn {
    cv::Point labels;        // the labels' left edge and the MASS label's top
    double scale = 0;
    double score = -1;
    char glyph = 'L';        // which label column's shape it was
    bool tracked = false;    // found where, at the size and in the shape, one was a moment ago
};

// ShapeReader.cpp
cv::Rect hudBand(const cv::Size& frame);
LabelColumn findLabelColumnShape(const cv::Mat& darkest, const std::vector<double>& scales, const PanelShape& column,
                                 double* atGiven);
cv::Mat glyphCut(const cv::Mat& grey, const cv::Point2d& at, double scale, int w, int h);

}  // namespace panel_detail

}  // namespace SCMiner
