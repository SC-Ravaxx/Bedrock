#pragma once
// The 5.0 panel's learned finder (resources/panel_finder.onnx): where the
// label column stands in the band beside the reticle (five_detail::bandOf),
// from the panel's layout - its labels, rows and frame - whatever the ground's
// brightness. readPanelFive asks it only on looks whose column the ink and
// the labels' colour leave under the sure bar (see modelLook in PanelFive.cpp).
// The MOLE turret's row under the reticle is not in its picture.

#include <opencv2/core.hpp>

#include <cstddef>
#include <cstdint>

namespace SCMiner {

struct FiveModelFind {
    float confidence = 0;            // the best cell's, 0 to 1
    cv::Point2d labels{-1, -1};      // the labels' left edge and the MASS label's top, in the frame
    double scale = 0;                // the column's size, as Column::scale
};

// The model's best find in a frame: false where the model is not loaded or
// the frame has no band. Loaded once, on the first call; one find at a time,
// on the calling thread at the app's thread count (cv::setNumThreads).
bool fiveModelFind(const cv::Mat& frame, FiveModelFind& find);

// The model the program carries (PANEL_FINDER_MODEL; for the bench another
// one from SCMINER_FIVE_MODEL_FILE): whether it loaded and runs, its size and
// its bytes' FNV-1a hash (0 for none), for the self-test
bool fiveModelReady();
size_t fiveModelBytes();
std::uint64_t fiveModelHash();

}  // namespace SCMiner
