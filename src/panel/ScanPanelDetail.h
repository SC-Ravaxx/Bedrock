#pragma once
// What the 4.10 scan panel's files in src/panel share, each defined in one of
// them: the stage clock, the seats' layouts and fonts, the shape reader's
// parts and the figure parsers. Internal; the API is include/ScanPanel.h.

#include "ScanPanel.h"

#include <array>
#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "PanelShapes.h"

namespace SCMiner {

// What was one file's anonymous namespace: declared in panel_detail and seen
// unqualified in SCMiner, as the anonymous namespace's members were.
namespace panel_detail {}
using namespace panel_detail;

namespace panel_detail {

// ScanPanel.cpp
extern std::map<std::string, std::pair<double, int>> g_stages;
extern const bool g_stagesOn;

struct StageClock {
    const char* name;
    std::chrono::steady_clock::time_point start;
    explicit StageClock(const char* n) : name(n), start(std::chrono::steady_clock::now()) {}
    ~StageClock() {
        if (!g_stagesOn) return;
        auto& slot = g_stages[name];
        slot.first += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        slot.second++;
    }
};

// ScanPanel.cpp
cv::Mat asBgr(const cv::Mat& frame);
cv::Mat brightStructure(const cv::Mat& bgr);
// PanelFaceReader.cpp
cv::Mat channelStructure(const cv::Mat& bgr, int tall);
// PanelOcr.cpp
std::vector<cv::Mat> forOcr(const cv::Mat& bgr, const cv::Rect& where);
bool printedInColour(const cv::Mat& bgr, const cv::Rect& where);
// PanelFaceReader.cpp
float faceWhole(const std::string& read);
float facePercent(const std::string& read);
float volumeOfMass(float volume, float mass, bool thousandths, bool orThousandths);
float faceTwoPlaces(const std::string& read, bool exact);

constexpr int SHAPE_LABEL_INSET = 3;      // the label shape starts this far before the labels
constexpr int SHAPE_VALUE_DX = 118;        // a figure's left edge, right of the labels' left edge
constexpr int SHAPE_ROW_PITCH = 25;
constexpr int SHAPE_FIRST_BOTTOM = 9;      // the mass figure's bottom, below the MASS label's top

// ...and how much further left it stands under one SCU, where an m comes
// between it and SCU ("364.01m SCU"), at the panel's size: tried from 2 to 20
// (SCMINER_SCU_PROBE), the numerals read from 8.5 to 14.5 further left over
// 82 turret frames and from 4.5 to 15.5 over 4 cockpit ones (21 October 2026)
constexpr double SHAPE_M_SHIFT = 11.5;

// The numerals a panel is written in: which shapes, how tall, how far apart.
// The Prospector's HUD and the MOLE's pilot seat share one font; the MOLE's
// turrets write theirs wider and rounder, at almost the same places -
// measured off 3,241 glyphs (--turretharvest).
struct PanelFont {
    const char* numerals;      // the shapes of 0 to 9, then the per cent sign
    double digitH, above, advance, stopAdvance, pctAdvance, firstCentre;
    bool clustered;            // named by the clustered numerals (PanelDigits.h) or by its own averages
};

// SeatLayouts.cpp
extern const PanelFont PROSPECTOR_FONT;

// Where things sit on a panel, at size 1, from the labels' left edge and the
// MASS label's top. Two panels are known. The short one writes MASS: RES:
// INST: and COMP.; the long one writes its labels out - RESISTANCE:,
// INSTABILITY:, COMPOSITION - and spaces its rows a little wider (26 against
// 25), with the figures three pixels further right. The long panel is
// measured on a single 1080p picture, so it is less sure than the short one.
struct PanelLayout {
    char labels;                       // the label column's shape
    const char* name;
    double valueDx, rowPitch, firstBottom;
    double labelsCx, labelsCy;         // the centre of the label column's shape
    bool comp;                         // COMP. is there to pin the size by
    double compCx, compCy;
    double scuCx, scuCy;               // the centre of the word SCU
    double scuLastCentre, scuBottom;   // the volume's last numeral
    double valueShear = 0;             // how much further left each row's figure starts than the one above
    const PanelFont* font = nullptr;   // nullptr: the Prospector's
};

// SeatLayouts.cpp
extern const PanelLayout SHORT_PANEL;
extern const PanelLayout LONG_PANEL;
extern const PanelLayout TURRET_PANEL;
extern const PanelLayout TURRET_LONG_PANEL;
extern const PanelLayout GOLEM_PANEL;
extern const PanelLayout GOLEM_LONG_PANEL;
extern const PanelLayout COCKPIT_PANEL;
extern const PanelLayout COCKPIT_LONG_PANEL;
extern const PanelLayout COCKPIT_4103_PANEL;
const PanelLayout& layoutOf(char glyph);
// ShapeReader.cpp
const PanelShape& shapeFor(char glyph);
cv::Mat shapeSized(const PanelShape& shape, double scale);
cv::Mat channelGrey(const cv::Mat& bgr, int which);
cv::Mat channelGreyIn(const cv::Mat& bgr, int which, const cv::Rect& region);

struct LabelColumn {
    cv::Point labels;        // the labels' left edge and the MASS label's top
    double scale = 0;
    double score = -1;
    char glyph = 'L';        // which label column's shape it was
    bool tracked = false;    // found where, at the size and in the shape, one was a moment ago
};

// ShapeReader.cpp
cv::Rect hudBand(const cv::Size& frame);
bool takeEverywhereTurn();
LabelColumn findLabelColumn(const cv::Mat& darkest, const std::vector<double>& scales, double* atGiven = nullptr,
                            const std::string& glyphs = "L");
LabelColumn findLabelColumnOf(const cv::Mat& darkest, const std::vector<double>& scales, char glyph,
                              double* atGiven);
LabelColumn findLabelColumnShape(const cv::Mat& darkest, const std::vector<double>& scales, const PanelShape& column,
                                 double* atGiven);
bool pinPanelSize(const cv::Mat& darkest, LabelColumn& column, const PanelLayout& layout,
                  const cv::Mat* otherInk = nullptr);
LabelColumn labelColumnNear(const cv::Mat& darkest, const LabelColumn& near, char glyph);

struct ShapeRow {
    std::string text;
    float worst = -2;        // the least-matched glyph
    float margin = -2;       // the least lead a glyph had over what else it could be
    float mean = 0;
    cv::Rect box;
    bool read = false;
    std::string trace;       // glyph:score/lead for each, for the tools
    std::string ended;       // why the figure ended where it did
    bool placed = false;     // glyphs all found and in the figure's format, sure or not
    float ground = 0;        // the line's ground...
    float lift = 0;          // ...and how far above it its glyphs typically stand
    std::vector<cv::Point2d> at; // each glyph's shape's top left, full stops left out
    float lead = 2;              // the least lead of a numeral over the next likeliest
    // for each numeral, in order, how near it came to each of 0 to 9
    std::vector<std::array<float, 10>> likeness;
};

// ShapeReader.cpp
cv::Mat glyphCut(const cv::Mat& grey, const cv::Point2d& at, double scale, int w, int h);
ShapeRow readShapeRow(const cv::Mat& grey, const cv::Point& leftBottom, double scale, int format,
                      const PanelFont& font = PROSPECTOR_FONT);
float volumeEndingAt(const cv::Mat& scuInk, const std::function<const cv::Mat&(int)>* others,
                     const cv::Point& labels, double s, const PanelLayout& layout, const PanelFont& font,
                     double lastCentre, ShapeRow& found);
float strokeWhiteness(const cv::Mat& bgr, const cv::Rect& where);
ShapeRow readResistanceRow(const cv::Mat& bgr, const cv::Mat& darkest, const cv::Point& leftBottom, double scale,
                           cv::Mat* greyUsed, const PanelFont& font = PROSPECTOR_FONT,
                           const std::function<const cv::Mat&(int)>* inks = nullptr);
const std::vector<double>& labelScalesFor(int rows);
// ScanPanel.cpp
extern bool g_panelToneMapped;

}  // namespace panel_detail

// PanelOcr.cpp
// Reads one candidate box in place; see readScanPanel for why there is more
// than one candidate.
void readOnePanel(const cv::Mat& frame, ScanPanel& panel, OCREngine& ocr, GlyphReader* glyphs);

}  // namespace SCMiner
