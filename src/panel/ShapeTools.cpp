// For the developer tools: a shape of the label-column kind grown from one
// cut (bootstrapLabelShape, --labelboot) - the loadout reader's laser tables in
// PanelShapes.h were grown so. No look uses it.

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

// A label column's averaged shape, grown from one cut: the seed is looked for
// in every frame, and where it matches well enough the column is cut at the
// size it was found at and added in. Two passes, the second with the first's
// average. Returns the average at size 1, 12 to 242 like the shapes in
// PanelShapes.h, and lists what was found where.
cv::Mat bootstrapLabelShape(const cv::Mat& seed, const std::vector<std::string>& files, int ink, double minScore,
                            std::vector<std::tuple<std::string, double, double, int, int>>& found, int passes) {
    cv::Mat templ = seed.clone();
    for (int pass = 0; pass < passes; pass++) {
        found.clear();
        PanelShape shape{'?', templ.cols, templ.rows, templ.ptr<float>(0)};
        cv::Mat sum = cv::Mat::zeros(templ.size(), CV_32F);
        int count = 0;
        std::vector<double> scales;
        for (double k = 0.85; k <= 1.95; k *= 1.05) scales.push_back(k);
        for (const std::string& file : files) {
            const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
            if (frame.empty()) continue;
            const cv::Mat grey = channelGrey(asBgr(frame), ink);
            // SCMINER_BOOT_LEFT: the band mirrored to the left of the middle,
            // where the mining HUD lists the laser and its modules
            cv::Rect band = hudBand(grey.size());
            if (DEV_ENV("SCMINER_BOOT_LEFT")) {
                band.x = (std::max)(0, grey.cols - band.x - band.width);
                band &= cv::Rect(0, 0, grey.cols, grey.rows);
            }
            LabelColumn c = findLabelColumnShape(grey(band), scales, shape, nullptr);
            c.labels += band.tl();
            if (c.score < minScore) continue;
            const double sc = c.scale;
            const cv::Point2d at(c.labels.x - SHAPE_LABEL_INSET * sc, c.labels.y - SHAPE_LABEL_INSET * sc);
            cv::Mat cut = glyphCut(grey, at, sc, templ.cols, templ.rows);
            if (cut.empty()) continue;
            cv::Scalar mean, dev;
            cv::meanStdDev(cut, mean, dev);
            if (dev[0] < 1e-3) continue;
            sum += (cut - mean[0]) / dev[0];
            count++;
            found.emplace_back(file, c.score, sc, c.labels.x, c.labels.y);
        }
        if (count == 0) return cv::Mat();
        cv::Mat avg = sum / count;
        double lo, hi;
        cv::minMaxLoc(avg, &lo, &hi);
        templ = (avg - lo) * (230.0 / (std::max)(1e-6, hi - lo)) + 12.0;
        templ = templ.clone();
    }
    return templ;
}

}  // namespace SCMiner
