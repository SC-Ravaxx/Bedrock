#pragma once
// What GlyphReader's files in src/panel share, each defined in one of them:
// the stage clock, the reader's measured constants used in more than one,
// the scene, the pin's caches and scores. Internal; the API is
// include/GlyphReader.h.

#include "GlyphLanes.h"
#include "GlyphReader.h"

#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace SCMiner {

// What was one file's anonymous namespace: declared in glyph_detail and seen
// unqualified in SCMiner, as the anonymous namespace's members were.
namespace glyph_detail {}
using namespace glyph_detail;

namespace glyph_detail {

// GlyphReader.cpp
extern std::map<std::string, std::pair<double, int>> g_readerStages;
extern const bool g_readerStagesOn;

struct ReaderClock {
    const char* name;
    std::chrono::steady_clock::time_point start;
    explicit ReaderClock(const char* n)
        : name(n), start(g_readerStagesOn ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point()) {}
    ~ReaderClock() {
        if (!g_readerStagesOn) return;
        auto& slot = g_readerStages[name];
        slot.first += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        slot.second++;
    }
};

// The plate must hold something at least this far above its own level for
// digits to exist; below it Otsu is splitting the plate's own noise
constexpr int MIN_DIGIT_CONTRAST = 40;

// A glyph must be about as tall as the tallest one (drops the comma and the
// pin's hole) and must not be wider than a digit ever is
constexpr double MIN_RELATIVE_HEIGHT = 0.6;

// GlyphRows.cpp
int fontForced();

constexpr int MIN_GLYPH_HEIGHT = 5;
// A pin template has to have contrast. A blank strip - harvested from a
// crop whose black margin the strip fell into - correlates with anything
// and makes every pin score 100 %.
constexpr double MIN_PIN_STDDEV = 12.0;

// The pin glyph owns the left part of the plate; the digits never start there
constexpr double PIN_ZONE = 0.20;

// GlyphSegment.cpp
cv::Mat normaliseGlyph(const cv::Mat& crop);
bool greaterLevel8u(double t, int* level, bool* all);
std::pair<int, int> cutDigitRow(const uchar* values, const uchar* plate, int from, int to, int level, uchar* mask);
double otsuLevel(const int* h, int count);
double learnThreshold(const cv::Mat& channel, const cv::Mat& mask, const cv::Rect& within, double above = -1.0);
std::vector<GlyphReader::Glyph> segmentChannel(const cv::Mat& channel, const cv::Mat& roi,
                                               const cv::Rect& plate, double threshold,
                                               const cv::Mat& chroma);
bool plausibleRow(const std::vector<GlyphReader::Glyph>& glyphs);
void trimToRow(std::vector<GlyphReader::Glyph>& found);
std::vector<std::vector<GlyphReader::Glyph>> rowsByBaseline(
        const std::vector<GlyphReader::Glyph>& glyphs);
bool hasThousandsSeparator(const cv::Mat& channel, double threshold,
                           const std::vector<GlyphReader::Glyph>& row);
// GlyphPins.cpp
cv::Rect pinStripFor(const std::vector<GlyphReader::Glyph>& row, const cv::Size& size);
cv::Rect pinStripForPlate(const cv::Rect& plate, const cv::Size& size);
cv::Mat normalisePin(const cv::Mat& chromaStrip, int margin = 0);
cv::Rect grownStrip(const cv::Rect& strip, const cv::Size& bounds, int margin);

}  // namespace glyph_detail

// A picture with its mean taken out, as a flat vector, and that vector's
// length - the two things a normalised correlation needs from each side
struct Centred {
    std::vector<float> values;
    double norm = 0.0;
};

// A set of pin templates with their means taken out, index for index with its
// pictures: each for itself, and all side by side for a strip's correlations
struct CentredPins {
    std::vector<Centred> each;
    GlyphLanes lanes;
    void add(Centred pin);
    void clear();
};

// GlyphPins.cpp
Centred centre(const cv::Mat& input);
extern CentredPins g_pinCentred;
extern CentredPins g_mfdPinCentred;
extern std::map<std::string, std::vector<cv::Mat>> g_rawFamilyPins;
extern std::map<std::string, std::vector<cv::Mat>> g_familyPins;
extern std::map<std::string, CentredPins> g_familyPinCentred;
std::string familyToken(const std::string& name);
double pinScore(const std::vector<cv::Mat>& strips, const std::vector<cv::Mat>& templates,
                double* centred = nullptr,
                const CentredPins* cache = &g_pinCentred);

namespace glyph_detail {

// Everything extractGlyphs and markerLikely share: the colour channels and
// the plate
using ProfClock = std::chrono::steady_clock;

// GlyphScene.cpp
double profMs(ProfClock::time_point since);

struct Scene {
    cv::Mat bgr;
    cv::Mat white, bright, chroma, whiteness, green;
    cv::Rect plate;
    cv::Mat roi;
    bool valid = false;
    double scale = 1.0;   // magnification applied before analysis
    int pad = 0;          // margin added around the crop before that
    bool wholeCrop = false; // the crop itself stands in for a plate nothing found
    bool lifted = false;    // the plate was dark and got opened up
    bool forcedLift = false; // ...because the caller insisted (a panel retry)
    double gain = 1.0;      // by this factor - 1 when it was not
    // The plate's own brightness as captured, lift taken back out: the
    // mean of the bright channel over the plate mask (digits punched out)
    // divided by the gain. This, not the crop's exposure, says which font
    // drew the marker: the Prospector's plate is light, the Drake's is dark
    // wherever it sits - inside the radar screen or out on the canopy, over
    // black space or a lit planet. Judged by the crop's p90 instead, a
    // Drake canopy marker over a bright planet went to the canopy set and a
    // Prospector's over dark sky would go to the panel's.
    double plateLuma = 0.0;
    double plateStd = 0.0;  // texture inside the plate: a translucent plate shows what is behind it
    bool panel = false;     // plateLuma under PANEL_PLATE_LUMA
    bool hinted = false;    // the region came from the caller's row hint
};

// GlyphScene.cpp
bool lumaOnly();
std::vector<cv::Mat> pinViews(const Scene& scene, const cv::Rect& strip);
Scene analyseScene(const cv::Mat& input, bool wholePlate, bool forceLift = false,
                   const cv::Rect* rowHint = nullptr, const Scene* from = nullptr);

}  // namespace glyph_detail

// One digit row a channel produced, with everything the caller needs to
// judge it against the rows the other channels produced
struct RowCandidate {
    std::vector<GlyphReader::Glyph> glyphs;
    const char* channel = "";
    int threshold = 0;
    double pinScore = 0.0;
    bool separator = false;
    bool pinSlid = false;   // the pin only cleared the bar once it could slide
    cv::Mat pinStrip;       // the chroma strip the pin was scored in, PIN_H x PIN_W
    double digitChroma = 0.0;   // mean chroma of the digit strokes
    double pinChroma = 0.0;     // 90th percentile of chroma in the pin strip
    double commaGap = 0.0;      // widest gap between neighbours, in row heights
    bool panelFont = false;     // scored against the panel set and its pins
    std::string family;         // the template family of the plate's colour, "" = legacy only
    // The scene the glyph boxes are in: padded, then magnified - and, for a
    // row of the doubled pass, cut from a picture that was the crop doubled
    // (sceneOuter 2). Each row carries its own.
    double sceneScale = 1.0;
    int scenePad = 0;
    double sceneOuter = 1.0;
};

// One look at a crop: the scene made of it and the pinned rows found in that
struct Look {
    Scene scene;
    std::vector<RowCandidate> rows;
};

// What a probe made of its crop (extractGlyphs with a row hint), look by look
// as it took them. A read of the same crop with the same hint and the same bar
// for the pin would make the same again, so it goes on from here.
struct ProbedCrop {
    cv::Size size;
    cv::Rect hint;
    double pinBar = 0.0;
    Look plate;                  // the plate round the hinted row
    std::optional<Look> whole;   // the whole crop, where that gave no row
    std::optional<Look> panel;   // the crop lifted as a panel, where neither did
};

// What the first pass of a read leaves to the second: all that does not depend
// on the row hint
struct PassShare {
    std::optional<Scene> seen;      // the crop's channels, under the first pass's plate
    std::optional<Scene> lifted;    // ...those of the crop lifted as a panel
    cv::Mat doubledImage;           // the crop at double size
    std::optional<Scene> doubled;   // ...and its channels
    std::optional<Look> whole;      // the whole crop as the plate, with its rows at both sizes
    bool gridFailed[2] = {false, false};   // the grid gave no value in the canopy's font, in the panel's
};

namespace glyph_detail {

// GlyphRows.cpp
const std::vector<cv::Mat>& pinsFor(const Scene& scene);
const CentredPins* pinCacheFor(const Scene& scene);

}  // namespace glyph_detail

// GlyphRows.cpp
std::vector<RowCandidate> collectRows(const Scene& scene, bool requirePin, double minPinScore,
                                      const std::vector<cv::Mat>& pinTemplates,
                                      const CentredPins* pinCache);

}  // namespace SCMiner
