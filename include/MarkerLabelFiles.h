// What the marker label's window threads share, on Windows (MarkerLabelWindow.h)
// and on Linux (MarkerLabelX11.h): a rectangle as the dev build's diary writes
// it, and the diary's file and pictures in the data folder. Moved here from
// MarkerLabelWindow.cpp unchanged, so both write the same lines.
#pragma once

#include <opencv2/core.hpp>
#include <string>

namespace SCMiner {
namespace MarkerLabelFiles {

// "x,y wxh"
std::string rectText(const cv::Rect& r);

#ifdef BEDROCK_DEV_TOOLS
// The dev build's diary: debug/marker_label.txt, begun anew each session, the
// time on every line. Only the label's thread writes it.
void writeDiary(const std::string& line);

// ...and two pictures for each of the first sightings, in a ring of
// DIARY_PICTURES: the box as the screen showed it a moment after the label
// went up (with "Show in screen captures" on, the label is in it), and the
// plate's picture three times over with the ink found in it framed in green
constexpr int DIARY_PICTURES = 20;
std::string writeDiaryPictures(int n, const cv::Mat& seen, const cv::Mat& plate, const cv::Rect& ink);
#endif

}  // namespace MarkerLabelFiles
}  // namespace SCMiner
