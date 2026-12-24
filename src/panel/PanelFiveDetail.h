#pragma once
// What the 5.0 panel's files in src/panel share, each defined in one of
// them: the layouts and the label column, lines and glyph formats, the bench
// hooks the look calls. Internal; the API is include/PanelFive.h.

#include "PanelFive.h"
#include "PanelLabels.h"
#include "ScanPanel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace SCMiner {

// What was one file's anonymous namespace: declared in five_detail and seen
// unqualified in SCMiner, as the anonymous namespace's members were.
namespace five_detail {}
using namespace five_detail;

namespace five_detail {

constexpr double CAP = 12.0;                 // a label's and a figure's height

constexpr int COLUMN_W = 100;                // the game's label column's shape, from 3 before
constexpr int COLUMN_H = 72;                 // the labels and 3 above MASS
constexpr double COLUMN_INSET = 3.0;
constexpr int LABEL_ROWS_APART = 27;         // the labels' rows, top to top
constexpr int GLYPH_H = 16;                  // a glyph's cell: 2 above the figures' top,
constexpr int GLYPH_ABOVE = 2;               // their 12, and 2 under them
constexpr int CELL_W = 16;                   // ...as harvested, ending where the glyph ends

// Where a panel's parts stand, in units from the labels' left edge and the
// MASS label's top. The list's places are from its shares' left edge.
struct Layout {
    double figuresEnd, deltaEnd;     // the figures end here, and the laser's modifiers
    double volumeTop;                // COMPOSITION's line: the volume and SCU
    double listLeft;                 // the shares' left edge
    double volumeFrom, scuEnd;       // the volume's line from here; SCU ends here
    double listTop, listPitch;
    double listEnd;                  // a list line's lettering ends by here
    double qualityEnd, nameFrom, nameTo;
    double shareEndsFrom, shareEndsTo;   // a share's per cent sign ends between these, from the shares' edge
};

// Where a list line's share, ore's name and quality stand in its whole cut
// `box` (readPanelFive's labelRow), the panel's labels at (L, ...) and size s:
// [from, to) each, in the cut's pixels - the share from 8 units before the
// shares' edge to 4 past where a per cent sign can end, the name 4 units
// either side of where names stand, the quality from 40 units before where
// qualities end to the line's end (FiveListSum, the probe's cuts)
inline std::array<int, 6> fiveListWordsAt(const Layout& lay, int L, double s, const cv::Rect& box) {
    auto X = [&](double u) { return std::clamp((int)std::lround(L + (lay.listLeft + u) * s), box.x, box.x + box.width) - box.x; };
    return {X(-8.0), X(lay.shareEndsTo + 4), X(lay.nameFrom - 4), X(lay.nameTo + 4), X(lay.qualityEnd - 40.0),
            X(lay.listEnd + 12)};
}

// FiveColumn.cpp
bool turretRow(const cv::Point& labels, const cv::Size& frame);
const Layout& layoutOf(const cv::Point& labels, const cv::Size& frame);
cv::Mat bgrOf(const cv::Mat& frame);
cv::Mat inkOf(const cv::Mat& bgr, double s);
// ...into a picture of floats of its size
void inkInto(const cv::Mat& bgr, double s, cv::Mat ink);

// FiveColumn.cpp: a label column the panel is known by, its three words as a
// picture at size 1
struct LabelColumn {
    const char* name;   // for a look's note
    PanelLabels words;
    cv::Mat shape;
    std::array<double, 3> ends{};   // a file's: where each word's colon ends, in units from the labels' left edge
};
// The ones a look searches (setPanelLabels). First the language file's, where
// it has others than the game's, else the game's own; and where those do not
// stand sure (besideColumn, turretColumn) the other: the game's own beside a
// file's, StarStrings' beside the game's - a player's file may be unreadable.
const LabelColumn& firstLabels();
const LabelColumn& otherLabels();
// ...and with a file known the two change places once the other stands on the
// panel: a pack put in while the game runs is on it from its next start only.
// False without a file, where nothing changes
bool otherLabelsFirst();

struct Column {
    cv::Point labels{-1, -1};   // the labels' left edge and the MASS label's top
    double scale = 0;
    double score = -1;
};

// FiveColumn.cpp
cv::Rect bandOf(const cv::Size& frame);
cv::Rect turretBandOf(const cv::Size& frame);
Column findColumn(const cv::Mat& ink, const cv::Rect& part, const std::vector<double>& scales);
Column findColumnOf(const cv::Mat& shape, const cv::Mat& ink, const cv::Rect& part, const std::vector<double>& scales);
// ...the ink at half size, as cv::resize (INTER_AREA) has it
cv::Mat halfSize(const cv::Mat& ink);
// ...its search at half size: each template's best match in the picture, as cv::matchTemplate (TM_CCOEFF_NORMED) and
// cv::minMaxLoc find it - with `tiles` by matchByTiles, and only what that leaves by them. One not smaller than the
// picture is not matched (taken[i] false). How many matchByTiles told
int matchSizes(const cv::Mat& picture, std::vector<cv::Mat> templs, std::vector<double>& scores,
               std::vector<cv::Point>& at, std::vector<char>& taken, bool tiles);

// TileMatch.cpp: the best match of each shape in a picture of floats, one Fourier transform of the picture for all of
// them; not found for a shape it cannot tell it of. Only where net::cpuHasAvx()
struct TileMatch {
    bool found = false;
    double score = 0;
    cv::Point at;
};
std::vector<TileMatch> matchByTiles(const cv::Mat& picture, const std::vector<cv::Mat>& shapes);
// ...and the panel's column beside the reticle: the first labels, or the other ones where the first stand at `bar`
// under `sureBar` and the line reader reads those; `note` says which
Column besideColumn(const cv::Mat& bgr, const cv::Mat& ink, const cv::Rect& band, const std::vector<double>& scales,
                    double bar, double sureBar, TextLineReader* lines, std::string& note);
// ...and the labels' own colour where a column stands sure, and the ink of
// that colour (columnByColour in PanelFive.cpp)
bool labelColourAt(const cv::Mat& bgr, const cv::Mat& ink, const Column& column, cv::Vec3f& colour);
cv::Mat colourInkOf(const cv::Mat& bgr, const cv::Mat& ink, const cv::Vec3f& colour);

// FiveModel.cpp: the learned finder's place (PanelFiveModel.h) refined by
// findColumn's fine stage, and the label words the line reader reads beside
// a column (modelLook in PanelFive.cpp)
Column refineColumnAt(const cv::Mat& ink, const cv::Point2d& at, double scale, double screen);
bool labelWordLike(const std::string& text, const std::string& word);
int labelWordsAt(const cv::Mat& bgr, const cv::Point& labels, double s, TextLineReader& lines,
                 std::string* texts = nullptr, const PanelLabels* words = nullptr);
constexpr int LABEL_WORDS_LEAST = 2;   // ...of the three, for the other labels' column and a language file's

// FiveTurret.cpp: the MOLE turret's row found in its labels' own colour,
// from the column the ink saw there under the turret's bar (readPanelFive)
struct TurretLook {
    bool taken = false;
    Column column;
    std::string note;
};
TurretLook turretByColour(const cv::Mat& bgr, const cv::Mat& ink, const Column& underneath, double screen,
                          const cv::Rect& turretBand, double floorBar, double turretBar, TextLineReader& lines);
// ...and the turret's label column in the turret's band: the first labels, or
// the other ones where the line reader reads them
Column turretColumn(const cv::Mat& bgr, const cv::Mat& ink, const cv::Rect& turretBand,
                    const std::vector<double>& scales, double turretBar, TextLineReader* lines, std::string& note);

// One line of the panel brought to size 1: its ink, the lettering's top and
// bottom, and its pieces of ink in words, left to right. A piece is what is
// lit and joined; pieces over one another are one (a per cent sign is
// three). The words only say where the lettering is - each figure is then
// read glyph by glyph off the line's ink.
struct Line {
    cv::Mat ink;                     // CV_32F, size 1
    cv::Point2d origin;              // where its (0, 0) stands in the frame
    double s = 1;
    int top = -1, bottom = -1;
    double most = 0;
    std::vector<std::vector<cv::Rect>> words;
    cv::Rect inFrame(const cv::Rect& r) const {
        return cv::Rect((int)std::lround(origin.x + r.x * s), (int)std::lround(origin.y + r.y * s),
                        (std::max)(1, (int)std::lround(r.width * s)), (std::max)(1, (int)std::lround(r.height * s)));
    }
    int right(size_t word) const { return words[word].back().x + words[word].back().width; }
    int left(size_t word) const { return words[word].front().x; }
    double unit(double frameX) const { return (frameX - origin.x) / s; }
};

// FiveGlyphs.cpp
Line lineAt(const cv::Mat& ink, const cv::Rect& wanted, double s, double floor);
int textRight(const Line& line, size_t word);
int wordEndingAt(const Line& line, double end, double before = 3.5, double after = 3.5, bool whole = false);

// The glyphs the reader knows: GLYPH_H tall and as wide as the glyph with the
// space before it, the glyph against the right edge
struct Known {
    char c;
    cv::Mat cell;    // CV_32F, size 1
};

// FiveGlyphs.cpp
const std::vector<Known>& knownGlyphs();

// A figure's format from its right end: slots of the glyphs allowed there,
// each so many times
struct Slot {
    const char* glyphs;
    int least, most;
};
using Format = std::vector<Slot>;

// FiveGlyphs.cpp
extern const Format WHOLE;
extern const Format QUALITY;
extern const Format PERCENT;
extern const Format DELTA;
extern const Format TWO_PLACES;
extern const Format VOLUME;
extern const Format SHARE;
extern const Format SCU_WORD;

struct Reading {
    std::string text;
    bool sure = false;
    double least = 1;        // the worst glyph's match
    double margin = 0.5;     // ...and how far the least sure glyph stands from halfway to another
    double zeroEight = 9;    // ...and how far the zero/eight test held at its closest (countersOf), 9 for none
    int left = 0;            // where the figure begins, in the line
    bool cut = false;        // it ended at its leftmost place with ink still going on
    std::vector<cv::Rect> boxes;   // each glyph's cell, in the line
    std::vector<FivePlace> places; // ...and every glyph allowed there, how well it matched (FiveSteadier)
    std::vector<cv::Mat> cells;    // ...and the ink round each glyph (cellAt)
};

constexpr double ZERO_COUNTERS = 0.80;    // a zero from here up
constexpr double EIGHT_COUNTERS = 0.65;   // an eight to here
// A tone-mapped frame (an HDR desktop, the app's own picture: see
// setPanelToneMapped) shows the zeros' counters darker. At the truth's
// places on the app's 55 pictures of 17 November 2026: zeros 0.79 in the
// median (113), eights 0.51 (156) and 0.76 at the most; on the recording of
// the same day zeros 0.84 (312), eights 0.56 (124) and up to 0.84. There a
// zero counts from 0.77 up, over every eight the app's pictures showed. The
// eights keep their limit: the app's zeros reach down to 0.22, and a limit
// under all of them would leave hardly an eight.
constexpr double ZERO_COUNTERS_TONE_MAPPED = 0.77;

// FiveGlyphs.cpp
bool fills(const std::string& backwards, const Format& format);
Reading slide(const Line& line, int right, const Format& format, int firstSlack, double sureScore, double sureMargin,
              int leftmost = -100000);

// The bench's own record of what was cut: every glyph of every figure with the
// figure's text where it is known (SCMINER_FIVE_HARVEST=<csv>,
// SCMINER_FIVE_TRUTH=<csv of file,ore,mass,resdelta,res,instdelta,inst,scu,list>)
struct Harvest {
    std::ofstream out;
    std::map<std::string, std::vector<std::string>> truth;
    std::string file;   // the frame being read
};

// FiveBench.cpp
Harvest* harvest();
// PanelFive.cpp
extern std::string g_listWords;
// FiveBench.cpp
void startDrawing(const cv::Mat& bgr, const cv::Rect& part);
void drawBox(const cv::Rect& r, const cv::Scalar& colour);
void endDrawing();
std::string truthOf(int column);
void harvestForced(const char* field, const Line& line, int right, const std::string& truth, int firstSlack);
void drawRead(const Line& line, const Reading& read);
void writeCells(const char* field, const Reading& read, int words);
// PanelFive.cpp
double envOr(const char* name, double fallback);
// A picture of floats as large as the frame for a look's ink, its memory kept from look to look
class InkCanvas {
public:
    // Black but for the parts given, which the caller writes whole: what was written before and is not among them is
    // made black again
    cv::Mat blackBut(const cv::Size& size, const std::vector<cv::Rect>& parts);

private:
    struct Freed {
        void operator()(float* floats) const { std::free(floats); }
    };
    std::unique_ptr<float[], Freed> floats_;
    cv::Size size_;                    // of the picture in floats_
    std::vector<cv::Rect> written_;    // its parts that may not be black
};
// FiveBench.cpp
std::string wordsOf(const char* name, const Line& line, double labelsX, double s);
// FiveLineText.cpp
bool lineFigure(const std::string& line, FiveRow row, std::string& value, std::string& modifier, std::string* before);
std::string unsignedModifier(const std::string& line, FiveRow row);
bool lineFigureTail(const std::string& line, FiveRow row, std::string& value, std::string& modifier, std::string* before);
bool lineVolumeLoose(const std::string& line, std::string& value);
bool lineFigureHyun(const std::string& line, FiveRow row, std::string& value, std::string& modifier, std::string* before);
std::string signedModifier(const std::string& line, FiveRow row);

}  // namespace five_detail

}  // namespace SCMiner
