#pragma once
// How far the mining laser reaches, off the LASER RANGE gauge of the mining
// HUD.
//
// Left of the crosshair the HUD draws an arc for the laser's range; a white
// triangle rides it, pointing at the arc, with the beam's length in whole
// metres beside it - green, yellow, orange or red with the band it is in,
// the figure turned along the line from the triangle away from the arc. The
// OPTIMAL and MAX marks on the arc are the fitted laser's own ranges and
// move with the laser; the triangle's place does not - the same metres stand
// at the same place for a Helix II and a Hofstede-S2 - but it is placed from
// the scan panel's labels, a long way off, and stands where it does to a few
// metres only. So the figure is what is read - by line, its numerals'
// pictures a second voice - and the triangle's place only has to agree with
// it.

#include <opencv2/core.hpp>

#include <string>

namespace SCMiner {

struct ScanPanel;
class TextLineReader;

struct LaserRangeLook {
    int metres = 0;               // 0: not read for sure
    cv::Point2f pointer{-1, -1};  // the triangle's centre, in the frame
    float tilt = 0;               // degrees the figure stands turned, clockwise
    float least = 0;              // the line's least certainty of a character, 0..1
    float lead = 0;               // ...and its mean certainty
    std::string note;             // for the tools: what was read, or why not
};

// The gauge beside the 5.0 scan panel found in this frame: placed from the
// panel's labels and their size. Only on ships whose gauge is known - see
// LaserRange.cpp; a MOLE's pilot seat has no laser and no gauge.
// toneMapped: the frame is an HDR desktop brought down to eight bits by
// DxgiCapture (ToneMap.h), where the HUD's white sits near 190 instead of
// 255; the gauge is then read off what an SDR capture of it holds.
// lines: the line reader (TextLineReader), which reads the figure - nothing
// is read without it.
// ship: whose gauge the panel's labels place - gaugeShipOf: 5.0 draws the
// same panel for every ship. Nothing is read without it, nor beside a MOLE's
// panel but in its turret.
LaserRangeLook readLaserRange(const cv::Mat& frame, const ScanPanel& panel, bool toneMapped = false,
                              TextLineReader* lines = nullptr, const char* ship = nullptr);

// Whose gauge a 5.0 panel's labels place, by the log's ship and seat:
// "mole" for a MOLE whatever the seat (the log writes no line for taking
// the turret, and moving to it reads as leaving the pilot seat; the panel's
// place tells the turret), "prospector" or "golem" at their controls, else
// nullptr.
const char* gaugeShipOf(const std::string& logShip, bool inSeat);

}  // namespace SCMiner
