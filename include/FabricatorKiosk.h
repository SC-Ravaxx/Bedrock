#pragma once
// The FABRICATION KIOSK's blueprint list read off the screen. The game writes
// nothing about the kiosk to Game.log, and a tile shows only a picture and its
// tier: a blueprint's name stands only in the tooltip the game shows beside the
// pointer over a tile. Read here: whether the list is up, its Owned filter, its
// page counter, and the tooltip's name as a row of CRAFT_BLUEPRINTS - never as
// free text. Pure functions on one picture; when to look is the app's.
//
// The kiosk is a screen in the world, as large on the picture as the player
// stands near: every place is measured from what the picture shows - the
// filter and the page counter from the bar of the page's first section, the
// lines from the tooltip's own box, whose width the game keeps fixed. It is
// as light as the room it stands in, too: its bar is found by how it stands
// out of its ground, and its part of the picture brought to the light the
// reader's levels were measured in before anything is read (kioskInLight).

#include <opencv2/core.hpp>

#include <limits>
#include <string>
#include <vector>

namespace SCMiner {

class TextLineReader;

enum class KioskCertainty { None, Likely, Sure };
enum class KioskFilter { Unknown, Off, On };

// The list's frame: the teal bar of the page's first section (AMMO, ARMOR,
// WEAPONS ...), the filter chips above it, the page counter below
struct KioskList {
    bool found = false;          // the bar, and the filter row or the page counter read
    cv::Rect bar;                // in the picture's pixels
    KioskFilter owned = KioskFilter::Unknown;
    double ownedFill = 0;        // the Owned chip's green over the bar's: filled when on
    std::string filterText;      // the filter row as read ("Show: Affordable Owned X")
    int page = -1, pages = -1;   // "1/35"
    std::string pageText;
    // The kiosk's light: each channel of its part of the picture times this
    // brings it to the light the reader's levels were measured in (the bar's
    // green 49); 1 for a kiosk within a tenth of it
    double gain = 1.0;
    // A kiosk in a colour of its own, seen at an angle or from further away
    // (aboard a ship): its part of the picture turned straight round its bar,
    // as large as the station's kiosk and in its colours - `bar` and all read
    // after it stand on this view, and `toView` (2x3) maps the picture's
    // points onto it. Empty where the list was found on the picture as it is.
    cv::Mat view;
    // ...and the view a tooltip's box is looked for on: its lettering's soft
    // edges brought towards white, as the station draws it (the lettering is
    // read on `view`)
    cv::Mat shapes;
    cv::Mat toView;
    double tilt = 0;             // the bar's turn on the picture, degrees, + for its right end lower
};

// A piece of a tooltip the line reader read: where it was cut, the tooltip's
// line it belongs to, and what the net wrote for it, untrimmed
struct KioskPiece {
    cv::Rect where;
    int line = 0;
    std::string text;
};

// A name a letter away from the one a tooltip reads whole, weighed by the
// line reader's own probabilities on the piece where the two differ: ln P(the
// piece as read) - ln P(the same written as this name writes it), in each
// reading; NaN where it cannot be weighed (the letters that differ are not in
// one piece, or a character is not in the reader's alphabet)
struct KioskNeighbour {
    int blueprint = -1;
    double first = std::numeric_limits<double>::quiet_NaN();
    double second = std::numeric_limits<double>::quiet_NaN();
};

struct KioskTooltip {
    bool found = false;                 // a tooltip's box at the pointer
    cv::Rect box;
    std::vector<std::string> lines;     // as read, top to bottom
    std::vector<std::string> second;    // the same lines read a second way
    int blueprint = -1;                 // row of CRAFT_BLUEPRINTS, -1 for none
    std::string name;                   // ...as the table spells it
    KioskCertainty certainty = KioskCertainty::None;
    std::string why;                    // for the tools: how it was decided
    // The pieces each reading read: the lines whole; their word groups
    std::vector<KioskPiece> firstPieces, secondPieces;
    // A whole name with others a letter away: each weighed (weighKioskNeighbour)
    std::vector<KioskNeighbour> neighbours;
};

// Where a reading's tooltip was found: at the pointer, or - the pointer not
// known or no tooltip there - as the one box beside the list like its tooltip
enum class KioskTooltipAt { Nowhere, Pointer, BesideList };

struct KioskReading {
    KioskList list;
    KioskTooltip tooltip;
    double ms = 0;
    cv::Point pointer{-1, -1};                        // the pointer it was read with; -1,-1 for not known
    KioskTooltipAt tooltipAt = KioskTooltipAt::Nowhere;
    int boxesBesideList = -1;                         // boxes like a tooltip there; -1 for not looked
};

// Everything at once: the list, then its tooltip (readKioskTooltipOf). The
// app reads the tooltip only where the list shows the Owned filter on
// (FabricatorWatch::look).
KioskReading readFabricatorKiosk(const cv::Mat& bgr, const cv::Point& pointer, TextLineReader& reader);
// The tooltip of the list `reading` holds, in the light its bar says the
// kiosk is in: at the pointer where it is on the picture, else (or none
// there) the one beside the list, weighed against the list (fitTooltipToList)
void readKioskTooltipOf(const cv::Mat& bgr, const cv::Point& pointer, TextLineReader& reader, KioskReading& reading);

// The list's bar, filter and page counter; found false where no list is up.
// `lastBar`: where the bar stood the last time - looked at first, the whole
// picture only where no list is found there.
KioskList readKioskList(const cv::Mat& bgr, TextLineReader& reader, const cv::Rect& lastBar = cv::Rect());
// The picture with the list's kiosk in the light the reader's levels were
// measured in: its part (from the bar, a quarter of its width left and above,
// twice it right and below - the tiles, the page counter, the tooltip) times
// the list's gain; the picture as it is where the gain is 1 or no list found
cv::Mat kioskInLight(const cv::Mat& bgr, const KioskList& list);
// The sections' bars in a part of the picture (the whole for an empty one),
// the highest first: solid teal standing out of the ground above and below it
// as a bar does in any light, 12 to 26 times as long as high, at least a fifth
// of the picture's height long and a ninetieth high (the kiosk half as large
// as on the snapshots). Pixels only, nothing read - the look the app takes
// once a second, whether a kiosk is up or not.
std::vector<cv::Rect> findKioskBars(const cv::Mat& bgr, const cv::Rect& within = cv::Rect());
// The sections' bars in any colour and turned up to 12 degrees, down to 0.15
// of the picture's height long - aboard a ship the kiosk is olive-grey or a
// darker teal, with the screen's pixel grid over it, veiled blue in the
// Greycat MFC, and stands in a console seen from aside or further off:
// strips with more colour than the ground above and below them, looked for at
// a quarter of the size and each measured on the picture along its own edges,
// 12 to 26 times as long as high, a heading at the left end and the filter
// row's two chips over it. The highest first. Pixels only, nothing read.
std::vector<cv::RotatedRect> findKioskBarsAnyColour(const cv::Mat& bgr, const cv::Rect& within = cv::Rect());
// The list where readKioskList finds none on the picture as it is, or one
// over a bar that is turned or found in part: over each bar in any colour,
// the picture turned straight round it and the kiosk's part brought from its
// own size, bar and ground to the station's, the filter row, Owned chip and
// page counter read on that view (KioskList::view)
KioskList readKioskListAnyColour(const cv::Mat& bgr, TextLineReader& reader, const cv::Rect& lastBar = cv::Rect());
// A point of the picture on the list's view; the point itself where the list
// has none, (-1,-1) kept
cv::Point kioskPointOnView(const KioskList& list, const cv::Point& p);
// ...and back: a point of the view, and the list's bar, on the picture
cv::Point kioskPointOnPicture(const KioskList& list, const cv::Point& p);
cv::Rect kioskBarOnPicture(const KioskList& list);
// A tooltip read beside a list: the game makes its box 0.58 of the bar's
// width on both kiosks seen; a box of another size is not that list's
// tooltip, and a sure name off it is likely only
void fitTooltipToList(KioskTooltip& tip, const KioskList& list);

// The tooltip without the pointer - Windows' pointer may not follow the
// arrow the game draws at the kiosk. The boxes in a part of the picture that
// look like the tooltip of a list whose bar is `barWidth` wide: solid teal,
// a light line down either side, 0.5 to 0.66 of the bar's width, and
// lettering on each line its height has room for
std::vector<cv::Rect> kioskTooltipBoxes(const cv::Mat& bgr, const cv::Rect& area, int barWidth);
// ...beside a list: in the list's part of the picture, the box's top left
// corner on its tiles, where the game sets it right below the pointer
std::vector<cv::Rect> kioskTooltipsBesideList(const cv::Mat& bgr, const cv::Rect& bar);
// A reading's tooltip where the pointer gave none: the one box beside the
// list like its tooltip, read as at the pointer (put where the game's arrow
// stands for that box) and decided by the same rules. None where there are
// two or more. Kept as it is where the tooltip at the pointer names a
// blueprint. `pointer`: -1,-1 for not known.
void readTooltipBesideList(const cv::Mat& bgr, const cv::Point& pointer, KioskReading& reading,
                           TextLineReader& reader);

// The tooltip's box at the pointer: a teal box with a corner within a fifth of
// its width of the pointer (right below it, as the game sets it, or turned to
// another side). An empty rectangle where there is none. `wide`: how wide its
// list's bar says it is, 0 for not known.
cv::Rect findKioskTooltip(const cv::Mat& bgr, const cv::Point& pointer, int wide = 0);
// ...its lines read twice and the blueprint they name. `shapes`: a picture
// of the same size the box is looked for on instead (KioskList::shapes)
KioskTooltip readKioskTooltip(const cv::Mat& bgr, const cv::Point& pointer, TextLineReader& reader,
                              const cv::Mat& shapes = cv::Mat(), int wide = 0);

// The blueprint a tooltip's lines name, read once: the lines joined (a long
// name wraps), put the way BlueprintLibrary::normalise puts names, characters
// the reader mistakes for each other folded together. Sure only for the whole
// text equal to one name that no other name lies a letter away from and not
// written in capitals (a heading); likely for one name a letter or two off,
// clearly nearer than any other; none otherwise. A tag after a ship part's
// name ("(Ind/2/B)") has to agree with its size and grade.
struct KioskName {
    int blueprint = -1;
    KioskCertainty certainty = KioskCertainty::None;
    std::string why;
    // A whole name, sure but for the names a letter away from it: their rows
    // (each name once), to be weighed on the picture
    std::vector<int> aLetterAway;
};
KioskName kioskNameOf(const std::vector<std::string>& lines);

// "1/35" -> 1 and 35; false for anything else
bool parseKioskPage(const std::string& text, int& page, int& pages);

// A name a letter away weighed on the picture: how much less likely the
// line reader finds the pieces of a reading of blueprint `read` written as
// blueprint `other` writes its name - the piece where the two differ, its
// text with read's differing letters as other's name has them. A whole name
// is sure only where every name a letter away is at least
// kioskNeighbourMargin() less likely, in both readings. Not weighed (false):
// letters that differ in two pieces, and a letter more or less (Deadbolt II
// and III, Suckerpunch-L and -XL Cannon), which the line reader can lose and
// stay sure.
struct KioskVariant {
    int piece = -1;      // which of the pieces
    std::string text;    // its text as `other` would read
};
bool kioskVariant(const std::vector<KioskPiece>& pieces, int read, int other, KioskVariant& out);
// Whether the letters two names differ in are all ones the kiosk's tooltips
// have shown: only then is one weighed against the other - a glyph never
// seen in this font may be read as another with any certainty
bool kioskLettersSeen(int read, int other);
double kioskNeighbourMargin();
// ln P(as read) - ln P(as other) on the picture; NaN where it cannot be weighed
double weighKioskNeighbour(const cv::Mat& bgr, const std::vector<KioskPiece>& pieces, int read, int other,
                           TextLineReader& reader);

}  // namespace SCMiner
