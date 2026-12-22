// The marker label: under the game's signal marker - the pin with the figures -
// the ore its signature stands for, in a row of the compact overlay's look,
// following the marker as the view moves. This is its pure part, the same on
// both platforms and what the self-test checks: which words it says, whether
// its rim is lit, where it stands, whether it is up, and one step of following
// the marker on a picture. The window and the thread that moves it are
// Windows' (MarkerLabelWindow.h) and, for a game read through X11, Linux's
// (MarkerLabelX11.h).
#pragma once

#include <opencv2/core.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "MiningData.h"

namespace SCMiner {
namespace MarkerLabel {

// What it says: the first row of the matches, where the compact overlay draws
// that row as its green-framed best - an exact match (difference under 1) and
// not dimmed as out of place. Nothing for no exact match, for a first row
// greyed out as not of this place, for no rows at all ("Probable misread").
// The name as the overlay's row writes it (groupNameW) and " ×N" for a cluster.
struct Words {
    std::wstring text;      // "Savrilium", "Torite ×3"
    std::string mineral;    // the row's name, for its colour (getMineralColor)
};
std::optional<Words> wordsFor(const std::vector<AnalysisResult>& results, bool outOfPlace);

// The red rim of an ore the list wants (MinerGUI::blinkFor): lit on the
// overlay's beat (pulseOn) for the first WANTED_SECONDS of a sighting, never
// after it - card, dot and words stay as they are either way
constexpr double WANTED_SECONDS = 10.0;
bool rimOn(bool wanted, double secondsShown, bool pulseOn);

// Its type: 18 px at 100 %, through the overlay's text size and the UI scale
// like the overlay's own lines (textF)
constexpr float FONT_PX = 18.0f;

// Where it stands, in screen pixels: centred under the marker as the player
// sees it (inkBox: the pin and the figures) with half its own height
// between them; above the marker where the viewport's bottom edge would cut
// it; pushed in at the sides. Always inside the viewport where it fits there.
cv::Rect placeFor(const cv::Rect& marker, const cv::Size& label, const cv::Rect& viewport);

// The marker as the player sees it inside the plate's picture (cut at the
// reading): the pin's and the figures' ink - the strokes that carry red
// (INK_RED and over: the orange pin, the white figures; the sky and the
// space about the marker carry little) across the picture's middle, off its
// edges. The reader's plate reaches well past it - 12 to 15 px below it at
// 1440p on the owner's recording - and a label placed from the plate stood
// 20-25 px under the marker. The whole picture where no such ink is found.
// Where the reader says where it read the figures (`digits`, in the
// picture's pixels), only what stands on their row counts - its middle within
// half a row height of the row, and reaching into the room from PIN_ROOM row
// heights left of the figures to half a row height past their end: on a
// planet the ground carries red too. The pin ends 0.4 row heights before the
// figures and begins 1.8 to 2.25 before them on the self-test's markers: it
// reaches into the room, what lies left of it does not.
constexpr int INK_RED = 150;
constexpr double PIN_ROOM = 1.5;
cv::Rect inkBox(const cv::Mat& plate, const cv::Rect& digits = cv::Rect());

// The marker's ink about the reader's `plate` in the reading's `crop`: inkBox
// over the plate widened by its height at the sides and half of it above and
// below, on the figures' row (`digits`, in the crop's pixels) - handed back in
// the plate's own pixels, so it may reach past the plate. The reader's plate
// begins inside the pin at times (tests/five_marker_6000.png: the plate from
// x 53, the pin from 48): in the plate's picture alone the pin touched the
// edge and was dropped, specks of the ground beside the pin or a dot beside
// the figures came in - on a recording of 17 Nov the label stood 6 to 14 px
// beside the marker's middle in 3 of 13 sightings. The row itself counts as
// ink too: where the reader read the figures, they are, also where their ink
// ran into the HUD's own bright figures across the marker and was left out
// with them. Without the row: inkBox over the plate's picture, as before.
cv::Rect inkAbout(const cv::Mat& crop, const cv::Rect& plate, const cv::Rect& digits);

// Whether it is up. A reading put it up (sighted) and its value still stands;
// gone with the setting, live mode, the rock's scan panel, the game not in
// front or minimised, and the marker not found for LOST_AFTER_S
constexpr double LOST_AFTER_S = 0.5;
struct Conditions {
    bool settingOn = false;     // marker_label=1 in region_config.txt
    bool live = false;          // Bedrock is scanning
    bool rockInView = false;    // the scan panel is up
    bool gameInFront = false;   // the game is the window in front, not minimised
    bool sighted = false;       // an accepted reading put it up, its value still on show
    double sinceSeen = 1e9;     // seconds since the follower last found the marker
};
bool shown(const Conditions& c);

// Following: where to look for the plate next - the last place and REACH plate
// heights about it, REACH_WIDE after a miss - cut to `bounds` (the viewport)
constexpr double REACH = 1.0;
constexpr double REACH_WIDE = 3.0;
cv::Rect searchBox(const cv::Rect& last, bool widened, const cv::Rect& bounds);

// One step: the plate's picture (cut from the frame of the reading that put
// the label up) matched over `box`, a picture of the screen whose top left is
// `boxOrigin`. Found at MIN_SCORE and over; a best match within a pixel of the
// last place that is not better than the last place by HOLD_MARGIN keeps the
// last place, so two equal places do not take turns. Integer pixels, nothing
// smoothed.
// Where the picture does not match at MIN_SCORE, its bright strokes alone
// may: the plate is see-through, and its picture carries what stood behind it
// at the reading. A far marker over a mountain's face, the ridge and the sky
// sliding behind it at 215 m/s (the recording of 11 Dec, 1,920 at 21:36:38 and
// 21:38:03), matched 0.37-0.48 while it stood there; its strokes - the
// whiteness less its grey opening by STROKE_PX: the figures and the pin
// without the wider sky and ground - 0.64-0.84, and 0.25-0.39 on the pictures
// where the game had taken the marker away.
constexpr double MIN_SCORE = 0.65;
constexpr int STROKE_PX = 5;
constexpr double HOLD_MARGIN = 0.02;
struct Step {
    bool found = false;
    bool held = false;      // the last place kept (see above)
    cv::Rect place;         // the plate on screen now; the last place when lost
    double score = 0.0;     // the best match over the box
};
Step followStep(const cv::Mat& box, const cv::Point& boxOrigin, const cv::Mat& plate, const cv::Rect& last);

// The marker read again while it is followed: where the sighting's picture
// stands in that reading's crop, so the picture is renewed from it at the size
// the sighting began with. The reader's plate grows and shrinks from look to
// look (84x44 to 170x64 on the owner's recording); taken as it comes, each
// renewal moved the label by up to 25 px. Nothing where it matches under
// MIN_SCORE - then the old picture stays.
std::optional<cv::Rect> renewIn(const cv::Mat& crop, const cv::Mat& picture);

// The figures under the label still the ones it was put up for. The game's
// marker under the aim changes its figures where it stands while the view
// sweeps over other rocks: the pin and the plate stay, the follower matching
// the whole plate keeps finding it, and the label kept the old ore until the
// next accepted reading of the new value - on two recordings of 17 Nov
// "Bexalite x4" stood 9 frames under 17,200, "Torite x3" 33 frames under 2,000.
// figuresMatch: how alike the figures' row of the plate's picture (`row`, its
// pixels) is to the same row of `view` (the box followed in) with the plate
// found at `at` there - in whiteness (the least of blue, green and red: the
// figures are white; the HUD's yellow bars across them, the orange pin and a
// blue sky are not), TM_CCOEFF_NORMED of each row-high piece of the row (half
// overlapping) within 2 px, the worst piece: one other glyph of five is
// enough (3,200 and 7,200). 1 where the row is not known or not in the view.
// The better of that and the same on the row's bright strokes (the whiteness
// less its grey opening by STROKE_PX, as followStep's second look): the plate
// is see-through, and a far 1,920 with a brighter slope sliding behind its
// figures (21:36:36 on the recording of 11 Dec, at 215 m/s) matched 0.45-0.73
// in whiteness while they stood there - the label went down as "the figures
// changed"; their strokes matched 0.62-0.77. On round 4's 8 stretches the
// label stays the same on every frame.
double figuresMatch(const cv::Mat& view, const cv::Point& at, const cv::Mat& picture, const cv::Rect& row);

// Whether the figures changed, from the steps of one sighting. Bright ice
// behind the marker's see-through plate, the aim's cross over it and a blur
// pull a single step's match as low as another value's figures do, and a
// label taken down stays down until the next accepted reading - so it takes
// two found steps in a row: both under FIGURES_GONE; or both under
// FIGURES_DROP and FIGURES_FALL under the median of the found steps before
// them (at most FIGURES_RECENT; a glyph that changed: 3,200 and 7,200 match
// 0.6 to 0.67, their own figures 0.8 and more); or three found steps in a row
// under FIGURES_DROP, on average FIGURES_FALL_THREE under it (another glyph
// matches the same on every step; ice and blur do not); or one under
// FIGURES_LOST and the plate not found at the next step (the figures changed
// so much that the plate went). One found step tells it alone after
// FIGURES_MISSES steps that did not find the plate, under FIGURES_GONE (the
// figures changed while the plate was lost), and as the first step of a
// sighting of the value just taken down for its figures (begin).
// Measured on 8 stretches of two recordings of 17 Nov (the label's round 4).
constexpr double FIGURES_GONE = 0.50;
constexpr double FIGURES_DROP = 0.68;
constexpr double FIGURES_FALL = 0.15;
constexpr double FIGURES_FALL_THREE = 0.13;
constexpr double FIGURES_LOST = 0.56;
constexpr int FIGURES_RECENT = 10;
constexpr int FIGURES_MISSES = 2;
class Figures {
public:
    // A sighting: nothing seen of its figures yet. `doubted`: of the value
    // whose figures were just seen changing - a reading made before the change
    // that reached the label after it: its first found step under
    // FIGURES_GONE tells it alone
    void begin(bool doubted = false);
    // A step that found the plate, its figuresMatch: true when the figures
    // changed - the label goes down
    bool found(double match);
    // A step that did not find the plate: true when the step before had the
    // row under FIGURES_LOST
    bool missed();
    double last() const { return matches_.empty() ? 1.0 : matches_.back(); }

private:
    // the median of the found steps' matches before the last `n`, at most
    // FIGURES_RECENT of them; -1 with fewer than 3
    double levelBefore(int n) const;

    std::vector<double> matches_;   // the found steps' matches, the last FIGURES_RECENT + 3
    bool lastFound_ = false;        // the step before was a found one
    int run_ = 0;                   // found steps in a row
    int misses_ = 0;                // steps in a row that did not find the plate
    bool doubted_ = false;          // see begin
};

// The pictures of one sighting: the one it began with, and the one the
// follower matches now. A reading of the same value renews the second from
// that reading's crop where the FIRST stands in it (renewIn). Measured
// against the last renewed picture instead, each renewal passed its own
// rounding on to the next - up to half a pixel a time - and over the hundreds
// of readings while a rock is looked at for minutes the label walked off the
// marker's middle: its ink is found once, in the first picture.
class Pictures {
public:
    void begin(const cv::Mat& plate);
    // The reading's crop: where the new picture was cut in it, or nothing
    // (not found at MIN_SCORE: the picture stays as it was)
    std::optional<cv::Rect> renew(const cv::Mat& crop);
    const cv::Mat& now() const { return now_; }
    bool empty() const { return now_.empty(); }

private:
    cv::Mat first_, now_;
};

// The follower between two readings, as MarkerLabelWindow's thread and
// --labelreplay drive it. It searches only while the label is up - from an
// accepted reading until the marker has gone unseen for LOST_AFTER_S or
// something took the label down - and does nothing at all after that, no
// grab and no search, until the next accepted reading. Times in seconds on
// the caller's clock.
class Follower {
public:
    // An accepted reading put the label up at the plate it found. That place
    // is as old as the scan's look: the first search looks wide.
    void sighted(const cv::Rect& plate, double now);
    // The same value read again while it is up: the next search looks wide,
    // from `plate` where one is given (the follower had not seen the marker
    // lately), else from where it stands
    void renewed(const std::optional<cv::Rect>& plate);
    // Where to search on this tick - nothing while it is down. Down it goes
    // here once the marker has been unseen for LOST_AFTER_S.
    std::optional<cv::Rect> searchNow(double now, const cv::Rect& viewport);
    // A step's outcome: found - the plate there, seen now; missed - the next
    // search looks wide
    void stepped(const Step& step, double now);
    // Taken down from outside (the setting, live, the rock's panel, another
    // value, the game behind): nothing until the next sighted()
    void takeDown() { up_ = false; }
    bool up() const { return up_; }
    double sinceSeen(double now) const { return now - seenAt_; }
    const cv::Rect& plate() const { return plate_; }

private:
    bool up_ = false;
    bool widened_ = false;
    cv::Rect plate_;
    double seenAt_ = 0.0;
};

// A dev build's diary of the label (MarkerLabelWindow writes it to
// debug/marker_label.txt): one line each time its state changes - why it is
// down, or where it went up - and no more than DIARY_LINES a session, the last
// of them saying so. A run in the game then shows why the label was not there
// without the file growing.
constexpr int DIARY_LINES = 2000;
class Diary {
public:
    // Whether `kind` is another state than the last one written and there is
    // room left: only then is the line worth making
    bool due(const std::string& kind) const;
    // The line for `kind` and its `detail` when it is due, else nothing; the
    // last line there is room for says that nothing more follows
    std::optional<std::string> note(const std::string& kind, const std::string& detail);
    // A line beside the states (which pictures were taken), counted like
    // them, the state left as it was
    std::optional<std::string> extra(const std::string& line);

private:
    std::string last_;
    int lines_ = 0;
};

// Its picture (src/gui/MarkerLabelPaint.cpp): the overlay's card at cardAlpha
// with the overlay's rounded corners, the ore's colour dot and the words in the
// overlay's face (markFamily), both opaque, and the red rim when `rim` - as
// premultiplied BGRA rows, the way a layered window takes them (and an X11
// ARGB window). Linux paints it through the shim's GDI+ (QPainter).
struct Paint {
    float fontPx = FONT_PX;          // textFont(FONT_PX) at the game monitor's DPI
    float scale = 1.0f;              // scaleF(1) there: the corners and the rim
    int cardAlpha = 235;             // the overlay's opacity (92 %)
    std::uint32_t dot = 0xC8C8C8;    // the ore's colour (getMineralColor), RGB
    bool rim = false;
};
struct Picture {
    int width = 0, height = 0;
    std::vector<std::uint32_t> pixels;
};
Picture paint(const Words& words, const Paint& how);

}  // namespace MarkerLabel
}  // namespace SCMiner
