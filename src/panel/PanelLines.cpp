// The ore's name read off its row by line with the TextLineReader
// (oreByLine). Not the glyph readers.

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

namespace {

// How sure a name has to read to be taken: it has no format to be gated by
constexpr double LINE_ORE_SURE = 0.70;

}  // namespace

std::string oreByLine(const cv::Mat& frame, const cv::Rect& row, TextLineReader& lines) {
    // The last name is kept while the row looks the same. Reading it costs as
    // much as a figure, and an ore's name does not change while the rock does
    // not - the Tesseract path keeps it the same way.
    static cv::Mat lastRow;
    static std::string lastOre;
    static int reused = 0;
    if (!lines.ready()) return "";
    const cv::Mat bgr = asBgr(frame);
    const cv::Rect safe = row & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.width < 24 || safe.height < 8) return "";
    cv::Mat small;
    cv::cvtColor(bgr(safe), small, cv::COLOR_BGR2GRAY);
    cv::resize(small, small, cv::Size(128, 12), 0, 0, cv::INTER_AREA);
    small.convertTo(small, CV_32F);
    // A row that read as no name is kept for three looks, not eight: a name
    // lost to a glint should come back soon, but one that never reads - a
    // short form no mineral begins with - should not cost a line every look.
    if (!lastRow.empty() && reused < (lastOre.empty() ? 3 : 8) &&
        cv::norm(small, lastRow, cv::NORM_L1) / (double)small.total() < 6.0) {
        reused++;
        return lastOre;
    }
    const TextLineReader::Line name = lines.read(bgr(safe));
    lastOre = name.mean >= LINE_ORE_SURE ? snapOreName(name.text) : std::string();
    if (DEV_ENV("SCMINER_PANELLINES_TRACE")) {
        std::cerr << "  [lines] ore row " << safe << " read '" << name.text << "' mean " << name.mean << " -> '"
                  << lastOre << "'" << std::endl;
    }
    lastRow = small;
    reused = 0;
    return lastOre;
}

}  // namespace SCMiner
