// The ship's own emission readouts are no signature.
#pragma once

#include <opencv2/core.hpp>
#include <string>

namespace SCMiner {

// In flight the NAV HUD shows the ship's own emissions above the compass band
// - three plates side by side, each an icon and its figures: heat strokes and
// the infrared (IR), a bolt and the electromagnetic (EM), a diamond and the
// cross-section (CS) signature - and a cockpit's radar screen shows IR and EM
// the same way under its ring. The locator takes such a plate for a marker
// (the icon where the pin would be), and the reader reads its figures: on the
// owner's recording of 11 Dec 2026 "10,534" (EM) was shown as a signature 15
// times, and a radar screen's "2,000" (IR) passed as a rock's. The pin
// cannot tell them apart (its match 82 for the EM bolt, 85 and 82.5 for real
// markers), but the row can: a scan marker stands alone, a readout has a row
// of figures of its own height on its line beside it - the next plate.
//
// amongShipReadouts: whether the figures `digits` (their box in `picture`'s
// pixels, BGR) have such a neighbour. Ink: the least of blue, green and red
// less its grey opening by half the box height, at half the 95th percentile
// inside the box. The row's foot: the 70th percentile of the lowest ink of the
// box's columns; its figure height: from the median top of its pieces down to
// the foot; its colour: their mean greatest less least channel. A neighbour
// figure is a piece of ink whose top lies one figure height above a line
// through the foot - tilted by READOUT_TILT at most: the ship rolls (the NAV
// plates of that recording lay up to 0.084 off level), but the heading tape's
// "200" beside a marker over the tape lay 0.19 off - reaching down to that line
// (READOUT_TALL of a figure height above it to twice that below: a comma's
// tail), at most READOUT_HUE more colourful than the row (asteroid specks are
// cyan); a neighbour row is two or more such pieces on one line (slopes within
// 0.06), gaps under 0.9 box heights, READOUT_SPAN box heights long or more,
// starting 1.2 to 5.5 box heights right of the box or ending 1.2 to 7 left of
// it (the plate's own icon stands nearer). On the aim pictures of that
// recording every emission plate the reader read has one, and so has the
// heading tape's "180" under them (its "200" stands beside it); the 67 pictures
// of real markers there and the 174 LIVE pictures of 19 Nov that read a value
// keep their values.
constexpr double READOUT_TILT = 0.12;
constexpr double READOUT_TALL = 0.2;
constexpr double READOUT_SPAN = 1.5;
constexpr double READOUT_HUE = 30.0;
bool amongShipReadouts(const cv::Mat& picture, const cv::Rect& digits);

// UI text is no signature: the second reader's line over the figures holds a bare number or a word - a tooltip's
// "150000", a price's "248", "OUTPUT"; none of 481 real markers' lines (5a5f17a's bench) nor the 8 label clips' did.
constexpr int UI_TEXT_FIGURES = 3;   // a marker shows nothing under 1,000 and sets 1,000 and up apart
constexpr int UI_TEXT_LETTERS = 2;   // other than o O l I (figures to the reader); a pin read as a letter is one
constexpr int UI_TEXT_MARKS = 2;     // a comma misread as signs before its three figures: "7,.200", "17k980" (clips)
bool writtenAsUiText(const std::string& line);

}  // namespace SCMiner
