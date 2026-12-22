#pragma once

#define NOMINMAX
#include <opencv2/opencv.hpp>
#include <array>
#include <deque>
#include <string>
#include <vector>

#include "MiningAdvice.h"
#include "OCREngine.h"
#include "GlyphReader.h"

#include <ostream>
#include <tuple>

namespace SCMiner {

class TextLineReader;

// The game's SCAN RESULTS panel: the rock's own figures, which is everything
// the break question needs about the rock.
//
// It is not at a fixed place on the screen. The panel is anchored to the rock
// in 3D and slides with the view, exactly the way the signature marker does -
// so it is SEARCHED for, not cropped (PanelFive.h).
// One figure as the shape reader saw it in one look: what it made of it, and
// for every numeral how near it came to each of 0 to 9 - which is what lets
// several looks be read as one (see PanelSteadier).
struct PanelFigure {
    std::string text;
    std::vector<std::array<float, 10>> likeness;
    bool placed = false;       // every glyph found, and the figure has its format
};

struct ScanPanel {
    bool found = false;
    cv::Rect box;              // in the coordinates of the picture passed in
    double confidence = 0;     // 0..1, how well the two rules agreed
    // The two rules the box was built from, in the same coordinates. The
    // figures are the rows BETWEEN them: the heading sits above the first, and
    // rows taken from the top of the box would count the heading as the ore's
    // name and shift everything down one.
    int headRule = 0;
    int bodyRule = 0;
    RockStats stats;           // what was read out of it; zeroes when nothing was
    // How many of the four figures came back - the ore, the mass, the
    // resistance, the instability. Below three this is not a panel, and the
    // caller must not treat it as one: "found" alone means a pair of rules
    // was seen, and a cockpit has plenty of those.
    int figuresRead = 0;
    std::string note;          // for the tools: why it failed, or what it read
    cv::Rect oreRow;           // where the ore's name was, when the face found it
    // The shape reader's own account of the mass, the resistance and the
    // instability, filled whenever it found the labels - also when a figure
    // was too close to call in this one look
    PanelFigure figures[3];
    cv::Point labels{-1, -1};  // the shape reader's label column: left edge, MASS label's top
    // A column that was SEEN and not trusted: under its bar, with figures
    // the shapes could not place, so nothing is learned from it and it is
    // not reported as a panel's labels. The line reader is given it all the
    // same - it proves a panel by the label word, the colon and the three
    // formats, which the shapes cannot do at a column they cannot read.
    cv::Point tryLabels{-1, -1};
    double tryScale = 0;
    char tryGlyph = 0;
    double labelScale = 0;     // ...and its size against a 1440-line frame
    int ink = 0;               // ...and the channel it was found in: 0 white lettering, 4 orange
    char labelGlyph = 0;       // ...and which label column's shape it matched
    // The panel matched clearly better at another size than the one it was
    // last read at for sure: it is growing into place, and its figures are
    // not to be trusted yet
    bool resizing = false;
    // COMP. and SCU were found where the labels put them, and pinned the size
    bool pinned = false;
    // The volume as the panel shows it, read at its place where it does not
    // fit the mass read with it: stats.scu stays 0 then, and the view holds
    // that mass against it (RockScans::LookCheck). A mass read short - 34
    // for 3,413 kg, 2 for 2,125 - fits no volume the panel shows.
    float volumeShown = 0;
};

// When the window goes back from a rock to the signatures. Eight looks in a
// row that find nothing on screen, so that a look that misses a panel still
// there does not flick the window between the two layouts - or at once, when
// a signature is read after a look that found nothing: the player is
// scanning again. While the panel or its labels are on screen, no signature
// takes the rock off.
class RockViewHold {
public:
    static constexpr int MISSES = 8;
    // A look that read the panel's figures
    void read() {
        misses_ = 0;
        empty_ = false;
    }
    // ...that found its labels and read none of them: the panel is there
    void seen() { empty_ = false; }
    // ...that found nothing to read. True: the view goes back.
    bool missed() {
        empty_ = true;
        return ++misses_ >= MISSES;
    }
    // A signature was read. True: the view goes back now.
    bool signatureRead() const { return empty_; }
    // The view went back
    void gone() {
        if (misses_ < MISSES) misses_ = MISSES;
        empty_ = true;
    }
    int misses() const { return misses_; }

private:
    int misses_ = 0;
    bool empty_ = false;
};

// The game's 5.0 scan panel read off a frame (PanelFive), and the ore's name
// where that look named none.
//
// `ocr` has to be an initialised engine; it is left as it was found.
// `fiveLines` is the reader the panel is read with: the 5.0 model
// (TextLineReader::Model::Five). Without it the panel is read with `lines`.
ScanPanel readScanPanel(const cv::Mat& frame, OCREngine& ocr, TextLineReader* lines = nullptr,
                        TextLineReader* fiveLines = nullptr);

// An ore's name as Tesseract read it, snapped to the nearest mineral the game
// has and written as the app writes it ("Ice"); empty when nothing is near
// enough.
std::string snapOreName(const std::string& read);

// ...and the same name read off its row by the second reader, snapped the
// same way. The download carries no Tesseract data, so on a fresh install
// that reader is the only one there is for the ore's name; this one is in
// the exe. The last name is kept while the row looks unchanged.
std::string oreByLine(const cv::Mat& frame, const cv::Rect& row, TextLineReader& lines);

// Whether the player sits in a Gatac Hyun, as the game log has it. Its HUD
// draws the panel's lettering with a split of colour, red to one side and
// blue to the other, that 5.0's glyph shapes were not cut for: on the
// app's recording of 22 November 2026 (PTU 5.0, Nyx I, on the ground) they
// read 3.97 as 3.07 and 1644 as 1544, sure of the wrong numeral in its
// place, where the line reader read the figures right. In the Hyun the
// glyphs hold a figure only where they read it sure as a whole
// (FiveSteadier). For the bench and the tools: BEDROCK_PANEL_HYUN=1.
void setPanelHyun(bool hyun);
bool panelHyun();

// Whether the pictures come off an HDR desktop, tone mapped in the app
// (ToneMap.h): the Golem's lettering has another colour there than in an SDR
// capture, and is looked for in another ink. For the bench and the tools,
// which are given such a picture as a file: BEDROCK_PANEL_HDR=1.
void setPanelToneMapped(bool toneMapped);
bool panelToneMapped();

// A shape of the label-column kind (PanelShapes.h) looked for over a region
// of the frame in one of the panel reader's inks (0 darkest, 5 whiteness,
// ...): where its first word's left edge and top stand, at which size, and
// how well it matched (-1: nowhere to look). For the loadout reader, whose
// laser table is such a column too.
struct ShapeFound {
    cv::Point at;
    double scale = 0;
    double score = -1;
};
struct PanelShape;
ShapeFound findShapeIn(const cv::Mat& frame, const cv::Rect& region, int ink, const PanelShape& shape,
                       const std::vector<double>& scales);

// For the tools: a label column's averaged shape grown from one cut (see the
// definition); `found` lists file, score, size, x, y of every frame taken in
cv::Mat bootstrapLabelShape(const cv::Mat& seed, const std::vector<std::string>& files, int ink, double minScore,
                            std::vector<std::tuple<std::string, double, double, int, int>>& found, int passes);

}  // namespace SCMiner
