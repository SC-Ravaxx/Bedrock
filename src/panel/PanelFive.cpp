// The 5.0 panel's look: readPanelFive finds the label column, reads every
// figure by glyphs and by line and the list, and keeps the last look for the
// tools (lastFiveLook). The parts it reads with are in the files beside it;
// steadying over looks is FiveSteadier.cpp.

#include "PanelFive.h"

#include "DevSwitch.h"
#include "MiningHardware.h"
#include "MiningLocations.h"
#include "PanelFiveModel.h"
#include "RockContents.h"
#include "ScanPanel.h"
#include "TextLineReader.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "PanelFiveDetail.h"

namespace SCMiner {

namespace {

// Places at size 1, from the labels' left edge and the MASS label's top.
// Size 1 is the panel at 1440 lines as the Prospector showed it on Nyx I at
// 13:19:46 on 15 November 2026, its rows 27 pixels apart.
constexpr double ROW_PITCH = 27.0;           // MASS, RESISTANCE, INSTABILITY
constexpr double ORE_TOP = -27.0;            // the ore's name

}  // namespace

namespace five_detail {

std::string g_listWords; // the list's lines as cut, for the bench (SCMINER_FIVE_WORDS)

}  // namespace five_detail

namespace {

FiveLook g_lastLook;     // the last look's figures, sure or not (lastFiveLook)
// Where a look last found the label column sure, on a frame of that size
// (inkAtLastColumn) - kept over the looks after it that found none or none
// sure, until one finds it sure elsewhere
struct LastColumn {
    bool known = false;
    cv::Size frame;
    cv::Point labels{-1, -1};
    double scale = 0;
};
LastColumn g_lastColumn;
// The labels' own colour as the last column the ink found sure beside the
// reticle showed it (labelColourAt), for columnByColour
struct LabelColour {
    bool known = false;
    cv::Vec3f bgr;
};
LabelColour g_labelColour;
// The MASS row the line read sure at the right edge of a look whose ink found
// no word there (massByLine), where, and how many looks ago (fiveEdgeAgreed)
struct LastEdge {
    std::string text;
    FiveSpot spot;
    int looks = 0;
};
LastEdge g_lastEdge;
// A look's ink: the whole search's, that at the last column's place and that
// in the labels' colour
five_detail::InkCanvas g_wholeInk, g_inkAtLast, g_colouredInk;

}  // namespace

namespace five_detail {

double envOr(const char* name, double fallback) {
    const char* set = DEV_ENV(name);
    return set ? std::atof(set) : fallback;
}

// Made anew for every look, 29.5 MB at 5120x1440, they were 5 ms of one with
// no panel, 15 once the run had seen one (24 December 2026). calloc's memory
// costs nothing where nobody writes.
cv::Mat InkCanvas::blackBut(const cv::Size& size, const std::vector<cv::Rect>& parts) {
    if (size != size_) {
        size_ = cv::Size();
        written_.clear();
        floats_.reset(static_cast<float*>(std::calloc((size_t)size.width * size.height, sizeof(float))));
        if (!floats_) CV_Error(cv::Error::StsNoMem, "no memory for a look's ink");
        size_ = size;
    }
    cv::Mat ink(size, CV_32F, floats_.get());
    for (const cv::Rect& part : written_) {
        if (std::find(parts.begin(), parts.end(), part) == parts.end()) ink(part).setTo(0);
    }
    written_ = parts;
    return ink;
}

}  // namespace five_detail

namespace {

// A panel that stood sure on the last look is looked for there first: the
// ink of only the part of the frame its panel can stand in - its cut with
// eighty units of room for the HUD's sway each way, inside the band - and
// its column in that room at the sizes of the whole search. The search over
// the whole band at nine sizes is most of a look without a panel (0.16 s on
// the recording of 1 December 2026); a waiting rock needs it only when the
// panel has moved. Each pixel the reading takes lies twice the ink's
// opening inside that part, and the part starts on the band's even pixels
// (the coarse search halves it), so the ink, the column and every figure
// read are the whole search's. Empty, and the column unknown, where no look
// found the column sure yet or it does not stand there sure.
// Also after looks with no panel, or none sure: most rocks of 1 December 2026
// (105752) showed their figures on the panel's first picture, the look
// before it had found nothing there (or a column of 0.50 to 0.60 elsewhere
// on the HUD), and that first look of the figures searched the whole band -
// in 9 of 14 rocks the look that began the rock's time to the view.
cv::Mat inkAtLastColumn(const cv::Mat& bgr, double screen, const cv::Rect& band, const std::vector<double>& scales,
                        double sure, Column& column) {
    const LastColumn last = g_lastColumn;
    column = Column();
    if (!last.known || last.frame != bgr.size() || turretRow(last.labels, bgr.size())) return cv::Mat();
    const double s = last.scale;
    constexpr double ROOM = 80;
    const int reach = 2 * (std::max)(9, (int)std::lround(15 * screen) | 1);
    auto onBand = [&](cv::Rect r) {
        // from the band's even pixels, inside the band
        const int x = band.x + ((r.x - band.x) & ~1), y = band.y + ((r.y - band.y) & ~1);
        r = cv::Rect(x, y, r.width + (r.x - x), r.height + (r.y - y));
        return r & band;
    };
    ScanPanel at;
    at.labels = last.labels;
    at.labelScale = s;
    const int room = (int)std::lround(ROOM * s);
    const cv::Rect cut = fivePanelCut(at, bgr.size());
    const cv::Rect part = onBand(cv::Rect(cut.x - room - reach, cut.y - room - reach, cut.width + 2 * (room + reach),
                                          cut.height + 2 * (room + reach)));
    const cv::Rect where = onBand(cv::Rect((int)std::lround(last.labels.x - (COLUMN_INSET + ROOM) * s),
                                           (int)std::lround(last.labels.y - (COLUMN_INSET + ROOM) * s),
                                           (int)std::lround((firstLabels().shape.cols + 2 * ROOM) * s),
                                           (int)std::lround((COLUMN_H + 2 * ROOM) * s)));
    if (part.area() <= 0 || where.area() <= 0) return cv::Mat();
    cv::Mat ink = g_inkAtLast.blackBut(bgr.size(), {part});
    inkOf(bgr(part), screen).copyTo(ink(part));
    const Column found = findColumn(ink, where, scales);
    if (found.score < sure) return cv::Mat();
    column = found;
    return ink;
}

// Sunlit ground is as bright as the labels and its pebbles as large as their
// strokes, so the ink above finds no sure column on much of it: of his
// Prospector session of 2 December 2026, 6 of the 8 rocks the view never
// took had no look with a sure column. The labels' colour stays theirs
// (paler on bright ground): where a look finds no sure column, the column
// is looked for again where the last sure one stood (the room of
// inkAtLastColumn) in the ink of the labels' own colour (colourInkOf) - the
// colour of the last column the ink found sure, so a HUD of any colour is
// its own measure and no ship needs a table. Only the place comes from it:
// every figure and list line is read on the picture as before. Reader round
// 9's replica over every look of every set and their hue-turned copies:
// no column at a wrong place. A column the ink found sure keeps the colour.
// SCMINER_FIVE_NO_COLOUR=1: never (the bench, for comparing).
Column columnByColour(const cv::Mat& bgr, const cv::Mat& ink, const Column& found, double screen, const cv::Rect& band,
                      const std::vector<double>& scales, double sure, bool& byColour) {
    byColour = false;
    if (found.score >= sure) {
        cv::Vec3f colour;
        if (!turretRow(found.labels, bgr.size()) && labelColourAt(bgr, ink, found, colour))
            g_labelColour = LabelColour{true, colour};
        return found;
    }
    const LastColumn last = g_lastColumn;
    if (DEV_ENV("SCMINER_FIVE_NO_COLOUR") || !g_labelColour.known || !last.known || last.frame != bgr.size() ||
        turretRow(last.labels, bgr.size()))
        return found;
    const double s = last.scale;
    constexpr double ROOM = 80;
    const int reach = 2 * (std::max)(9, (int)std::lround(15 * screen) | 1);
    auto onBand = [&](cv::Rect r) {
        const int x = band.x + ((r.x - band.x) & ~1), y = band.y + ((r.y - band.y) & ~1);
        r = cv::Rect(x, y, r.width + (r.x - x), r.height + (r.y - y));
        return r & band;
    };
    const cv::Rect where = onBand(cv::Rect((int)std::lround(last.labels.x - (COLUMN_INSET + ROOM) * s),
                                           (int)std::lround(last.labels.y - (COLUMN_INSET + ROOM) * s),
                                           (int)std::lround((firstLabels().shape.cols + 2 * ROOM) * s),
                                           (int)std::lround((COLUMN_H + 2 * ROOM) * s)));
    const cv::Rect part =
        onBand(cv::Rect(where.x - reach, where.y - reach, where.width + 2 * reach, where.height + 2 * reach));
    if (where.area() <= 0 || part.area() <= 0 || (part & cv::Rect(0, 0, ink.cols, ink.rows)) != part) return found;
    cv::Mat coloured = g_colouredInk.blackBut(bgr.size(), {part});
    colourInkOf(bgr(part), ink(part), g_labelColour.bgr).copyTo(coloured(part));
    const Column there = findColumn(coloured, where, scales);
    // From 0.65 on (reader round 12): on his session of 2 December 2026
    // (145519) the colour's column stood at the panel's own place at 0.69 to
    // 0.84 on the rows the view never showed, and of every look of every set
    // (and their hue-turned copies) whose column so found stood more than 20
    // pixels from a sure look nearby, each of the 35 was at the panel (the
    // HUD's sway); where the ink stood sure, none was elsewhere. A look seen
    // so, by colour only, only agrees (FiveLook::colourBelowBar,
    // FiveSteadier::add). SCMINER_FIVE_COLOUR_BAR: another bar (the bench).
    static const double colourBar = envOr("SCMINER_FIVE_COLOUR_BAR", 0.65);
    if (there.score < (std::min)(sure, colourBar)) return found;
    byColour = true;
    return there;
}

// The MASS row read by line where its label stands - the cut the steadier
// reads it by label on (FiveFigure::labelRow) - for a column the ink leaves
// in doubt: its whole text a whole number, the mass at the panel's right
// edge, and the line sure of itself. On his live test of 1 December 2026
// (Gatac Hyun, Nyx I) a rock stood 30 s before sunlit pale rock and grass,
// its label column matched at 0.66 to 0.82 and the mass line's ink ran into
// the rock's, so no word ended at the right edge and the panel was no panel
// on any look; read by line its rows were whole.
bool massByLine(const cv::Mat& bgr, const cv::Rect& box, TextLineReader& lines, TextLineReader::Line& read) {
    if (box.width < 8 || box.height < 6) return false;
    read = lines.read(bgr(box).clone());
    static const std::regex whole("^ *[0-9]{1,7} *$");
    static const double sure = envOr("SCMINER_FIVE_EDGE_LINE_SURE", 0.90);
    return read.mean >= sure && std::regex_match(read.text, whole);
}

// Whether the ink alone would have shown the panel where the colour found
// its column (readPanelFive): its own column there - within 6 pixels of a
// 1440-line screen and 0.02 of the size - at the bar, and the right-edge
// test a column not sure must pass (a word ends at the panel's right edge
// on the MASS line, or from 0.60 its row reads a mass by line). A look the
// ink would not have shown is seen by colour only (FiveLook::byColourOnly):
// on the bank of 15 November 2026 the ink stood on the list's rows where the
// colour found a panel covered by sunlit leaves (1451 read for 1151), on his
// session of 2 December 2026 (145519) the ink left the game's zeros unseen.
bool inkEdgeShows(const cv::Mat& bgr, const cv::Mat& ink, const Column& found, TextLineReader* lines);

bool inkShowsPanel(const cv::Mat& bgr, const cv::Mat& ink, const Column& found, const Column& column, double screen,
                   double bar, bool fits, TextLineReader* lines) {
    if (found.score < bar || !fits) return false;
    if (std::abs(found.labels.x - column.labels.x) > 6 * screen || std::abs(found.labels.y - column.labels.y) > 6 * screen ||
        std::fabs(found.scale - column.scale) > 0.02 * screen)
        return false;
    return inkEdgeShows(bgr, ink, found, lines);
}

// ...the right-edge test at the ink's own column, wherever it stands (reader
// round 12: a look whose colour's column under the sure bar is taken where
// the ink's stood elsewhere was seen before only where the ink's passed it)
bool inkEdgeShows(const cv::Mat& bgr, const cv::Mat& ink, const Column& found, TextLineReader* lines) {
    const double s = found.scale;
    const int L = found.labels.x, T = found.labels.y;
    const Layout& lay = layoutOf(found.labels, bgr.size());
    auto X = [&](double u) { return (int)std::lround(L + u * s); };
    auto Y = [&](double u) { return (int)std::lround(T + u * s); };
    const Line massLine = lineAt(ink, cv::Rect(cv::Point(X(60), Y(-4)), cv::Point(X(lay.figuresEnd + 8), Y(CAP + 4))), s, 12.0);
    if (wordEndingAt(massLine, massLine.unit(X(lay.figuresEnd)), 3.5, 3.5, true) >= 0) return true;
    static const double edgeBar = envOr("SCMINER_FIVE_EDGE_LINE_BAR", 0.60);
    const cv::Rect massBox = cv::Rect(cv::Point(X(102), Y(-5)), cv::Point(X(244), Y(CAP + 5))) & cv::Rect(0, 0, bgr.cols, bgr.rows);
    TextLineReader::Line edge;
    return found.score >= edgeBar && lines && lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES") &&
           massByLine(bgr, massBox, *lines, edge);
}

// The learned finder (PanelFiveModel.h) on a look whose column neither the
// ink nor the labels' colour found sure: its place refined by the column's
// fine search (refineColumnAt) and taken where the model stands at 0.5 or
// more (SCMINER_FIVE_MODEL_BAR) and the line reader reads two of MASS,
// RESISTANCE and INSTABILITY beside it (labelWordsAt) - on his sessions of
// 2 December 2026 (145519, Prospector) and 1 December (232327, MOLE), held
// out of its training, and their JPEG and hue-turned copies: no find off a
// panel, none at a wrong place. Where the look's own column showed the panel
// (the right-edge test) it is kept if it stands at the model's place or
// reads the words itself. A look so found is weak, as one by colour below
// the sure bar (FiveLook::colourBelowBar): it agrees only. SCMINER_FIVE_MODEL=0:
// never (the bench, for comparing). SCMINER_FIVE_MODEL_FULL=1 (the bench, a
// measurement): a strong find - from 0.75 (SCMINER_FIVE_MODEL_FULL_BAR), the
// fine search's column at the model's own place - is a clean look.
struct ModelLook {
    bool taken = false;         // its column is the look's
    bool clean = false;         // ...as a clean look (SCMINER_FIVE_MODEL_FULL)
    bool shownBefore = false;   // the look's own column showed the panel (the right-edge test)
    Column column;
    std::string note;
};

ModelLook modelLook(const cv::Mat& bgr, const cv::Mat& ink, const Column& own, bool ownFits, double screen, double bar,
                    TextLineReader& lines) {
    ModelLook look;
    static const bool on = [] {
        const char* set = DEV_ENV("SCMINER_FIVE_MODEL");
        return !set || std::atoi(set) != 0;
    }();
    FiveModelFind find;
    if (!on || !fiveModelFind(bgr, find)) return look;
    char note[200];
    static const double modelBar = envOr("SCMINER_FIVE_MODEL_BAR", 0.5);
    if (find.confidence < modelBar) {
        std::snprintf(note, sizeof(note), "; model %.2f", find.confidence);
        look.note = note;
        return look;
    }
    const Column refined = refineColumnAt(ink, find.labels, find.scale, screen);
    std::snprintf(note, sizeof(note), "; model %.2f at %d,%d x%.3f (ink %.2f)", find.confidence, refined.labels.x,
                  refined.labels.y, refined.scale, refined.score);
    look.note = note;
    if (refined.score < -0.5 || turretRow(refined.labels, bgr.size())) return look;
    const bool near = std::abs(own.labels.x - refined.labels.x) <= 6 * screen &&
                      std::abs(own.labels.y - refined.labels.y) <= 6 * screen;
    look.shownBefore = own.score >= bar && ownFits && inkEdgeShows(bgr, ink, own, &lines);
    if (look.shownBefore && near) {
        look.note += " the look's own";
        return look;
    }
    if (look.shownBefore && labelWordsAt(bgr, own.labels, own.scale, lines) >= 2) {
        look.note += " the look's own reads the words";
        return look;
    }
    const int words = labelWordsAt(bgr, refined.labels, refined.scale, lines);
    if (words < 2) {
        look.note += " words " + std::to_string(words);
        return look;
    }
    look.taken = true;
    look.column = refined;
    static const bool full = [] {
        const char* set = DEV_ENV("SCMINER_FIVE_MODEL_FULL");
        return set && std::atoi(set) != 0;
    }();
    static const double fullBar = envOr("SCMINER_FIVE_MODEL_FULL_BAR", 0.75);
    look.clean = full && find.confidence >= fullBar && std::abs(refined.labels.x - find.labels.x) <= 6 * screen &&
                 std::abs(refined.labels.y - find.labels.y) <= 6 * screen;
    std::snprintf(note, sizeof(note), " by model %.2f words %d%s", find.confidence, words, look.clean ? " clean" : "");
    look.note = note;
    return look;
}

// The rows a look cut, in the groups the steadier reads together, for the
// line reader to read side by side (TextLineReader::expectRows; speed round
// 1, 8 December 2026): the figures' own rows, their rows by label, the
// tighter cuts, the stretched cuts from 180 units, the list's first four
// lines and its last three. On every bench of the day (25,555 looks) a look
// that read rows read 6.3 of them, one after the other; of the looks that
// read a row by label 4,807 of 8,069 read all four, and the first look of a
// rock reads the four own rows, the four by label and three list lines. The
// readings are the same as read alone (TextLineReader), only sooner.
void expectFiveRows(const FiveLook& seen, TextLineReader& lines) {
    std::vector<std::vector<cv::Mat>> groups(6);
    for (const FiveFigure* f : {&seen.mass, &seen.res, &seen.inst, &seen.volume}) {
        groups[0].push_back(f->row);
        groups[1].push_back(f->labelRow);
    }
    for (const FiveLook::Tight& t : seen.tight) groups[2].push_back(t.row);
    for (size_t k = 1; k < seen.third.size(); k += 2) groups[3].push_back(seen.third[k].row);
    for (size_t k = 0; k < seen.list.size(); k++) groups[k < 4 ? 4 : 5].push_back(seen.list[k].labelRow);
    lines.expectRows(groups);
}

// A row's values are cut from 102 units right of the labels' left edge, and a
// language file's label may end behind that: INESTABILIDAD: at 118, and the
// line reader read "D:+35% 133.30". Its end in the cut - `columns` from the
// left - is painted over with the ground right behind it.
void paintOverLabel(cv::Mat& cut, int columns, double s) {
    const int ground = (std::max)(1, (int)std::lround(4 * s));
    if (columns <= 0 || columns + ground > cut.cols) return;
    cut.colRange(0, columns).setTo(cv::mean(cut.colRange(columns, columns + ground)));
}

}  // namespace

bool fiveInkAtColourPlace(const FiveSpot& ink, const FiveSpot& colour, double screen) {
    return std::abs(ink.labels.x - colour.labels.x) <= 6 * screen && std::abs(ink.labels.y - colour.labels.y) <= 6 * screen;
}

bool fiveEdgeAgreed(const std::string& text, const FiveSpot& here, const std::string& before, const FiveSpot& there,
                    int looksSince, double screen) {
    static const std::regex whole("^ *[0-9]{1,7} *$");
    auto bare = [](const std::string& t) {
        const size_t a = t.find_first_not_of(' '), b = t.find_last_not_of(' ');
        return a == std::string::npos ? std::string() : t.substr(a, b - a + 1);
    };
    if (!here.known || !there.known || looksSince < 1 || looksSince > 3) return false;
    if (!std::regex_match(text, whole) || bare(text) != bare(before)) return false;
    return std::abs(here.labels.x - there.labels.x) <= 40 * screen && std::abs(here.labels.y - there.labels.y) <= 40 * screen &&
           std::fabs(here.scale - there.scale) <= 0.08 * screen;
}

bool readPanelFive(const cv::Mat& frame, ScanPanel& panel, TextLineReader* lines, FiveLook* look) {
    g_lastLook = FiveLook();
    if (look) *look = FiveLook();
    if (frame.empty() || firstLabels().shape.empty()) return false;
    g_lastEdge.looks++;
    const cv::Mat bgr = bgrOf(frame);
    const double screen = frame.rows / 1440.0;
    const cv::Rect band = bandOf(frame.size());
    const cv::Rect turretBand = turretBandOf(frame.size());
    std::vector<double> scales;
    for (double f = 0.78; f <= 1.27; f += 0.06) scales.push_back(screen * f);
    // where the last look's panel stood sure, first (inkAtLastColumn)
    static const double sureColumn = envOr("SCMINER_FIVE_SURE_COLUMN", 0.85);
    Column atLast;
    const cv::Mat inkThere = inkAtLastColumn(bgr, screen, band, scales, sureColumn, atLast);
    const bool there = !inkThere.empty();
    const cv::Mat ink = there ? inkThere : [&] {
        cv::Mat all = g_wholeInk.blackBut(bgr.size(), {turretBand, band});
        if (turretBand.area() > 0) inkOf(bgr(turretBand), screen).copyTo(all(turretBand));
        inkOf(bgr(band), screen).copyTo(all(band));
        return all;
    }();
    // the panel beside the reticle, or the MOLE turret's row under it. The
    // turret's labels must match well: on the 3,600 frames of 15 November
    // 2026 (a Prospector, no turret) the row under the reticle matched them
    // at 0.30 to 0.67, the turret's own at 0.82 and 0.85 (17 November 2026)
    static const double turretBar = envOr("SCMINER_FIVE_TURRET_BAR", 0.75);
    static const double bar = envOr("SCMINER_FIVE_BAR", 0.5);
    std::string otherBeside;   // (besideColumn: the other labels beside the reticle)
    const Column beside =
        there ? atLast : besideColumn(bgr, ink, band, scales, bar, sureColumn, lines, otherBeside);
    std::string otherTurret;   // (turretColumn: the other labels in the turret's row)
    const Column underneath =
        there ? Column() : turretColumn(bgr, ink, turretBand, scales, turretBar, lines, otherTurret);
    // where the labels stand says the layout (layoutOf): a column in the
    // turret's row is one only at the turret's bar, whichever part found it
    auto fits = [&](const Column& c) { return !turretRow(c.labels, frame.size()) || c.score >= turretBar; };
    const Column found = fits(underneath) && (!fits(beside) || underneath.score > beside.score) ? underneath : beside;
    // ...or, where neither stands sure, in the labels' own colour - not for
    // the other labels' column: that search is the first labels' shape
    const bool byOtherBeside = !otherBeside.empty() && found.labels == beside.labels;
    bool byColour = false;
    Column column = byOtherBeside && found.score < sureColumn
                        ? found
                        : columnByColour(bgr, ink, found, screen, band, scales, sureColumn, byColour);
    // ...under the sure bar only where the ink's own column does not stand at
    // the bar at the colour's place (within 6 pixels of a 1440-line screen,
    // whatever the size: fiveInkAtColourPlace): where it does, the ink's
    // column as before (reader round 12: there the colour's column read the
    // looks otherwise - on 224632 the Golem's laser-off values of 07_1200
    // once more, on 222229 and 222823 the rock later); where it stood
    // elsewhere - on 145519 the list's rows, the HUD's top, 20_1656's rows -
    // the colour's
    const bool inkAtBar = found.score >= bar && fits(found);
    if (byColour && column.score < sureColumn && inkAtBar &&
        fiveInkAtColourPlace(FiveSpot{true, found.labels, found.scale}, FiveSpot{true, column.labels, column.scale}, screen)) {
        column = found;
        byColour = false;
    }
    // ...or, where neither stands sure, by the learned finder (modelLook): a
    // look the panel was seen on before - its own column passed the
    // right-edge test, and not by colour below the bar where the ink saw none
    // (see inkElsewhere below) - stays one for the hold
    ModelLook model;
    if (column.score < sureColumn && lines && lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES")) {
        model = modelLook(bgr, ink, column, fits(column), screen, bar, *lines);
        if (model.taken) {
            const bool ownWeak = byColour && !inkShowsPanel(bgr, ink, found, column, screen, bar, fits(found), lines);
            model.shownBefore = model.shownBefore && (!ownWeak || (inkAtBar && inkEdgeShows(bgr, ink, found, lines)));
            column = model.column;
            byColour = false;
        }
    }
    // ...or, nothing sure, the MOLE turret's row in its labels' own colour
    // (turretByColour): weak, as a look by colour under the sure bar
    TurretLook turret;
    if (!model.taken && !there && column.score < sureColumn && lines && lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES")) {
        turret = turretByColour(bgr, ink, underneath, screen, turretBand, bar, turretBar, *lines);
        if (turret.taken) column = turret.column;
    }
    char note[320];
    std::snprintf(note, sizeof(note), "five: column %.2f at %d,%d x%.3f%s", column.score, column.labels.x, column.labels.y,
                  column.scale, turretRow(column.labels, frame.size()) ? " turret" : "");
    panel.note = note;
    if (there) panel.note += " where it stood";
    if (byColour) panel.note += " by colour";
    panel.note += model.note;
    panel.note += otherBeside;
    panel.note += otherTurret;
    panel.note += turret.note;
    // (the turret's row in its labels' colour stands on the label words the
    // line reader read there, under the turret's bar too: turretByColour)
    if (!model.taken && !turret.taken && (column.score < bar || !fits(column))) return false;
    // ...seen only so where the ink alone would not have shown the panel
    // there, or by the model (weak unless SCMINER_FIVE_MODEL_FULL takes it clean)
    const bool weakModel = model.taken && !model.clean;
    const bool byColourOnly =
        weakModel || turret.taken || (byColour && !inkShowsPanel(bgr, ink, found, column, screen, bar, fits(found), lines));
    // ...from a column under the sure bar: taken by label only
    const bool colourBelowBar = weakModel || turret.taken || (byColourOnly && column.score < sureColumn);
    // ...and kept for the next look where it stands sure (never the model's)
    if (column.score >= sureColumn && !model.taken && !turret.taken)
        g_lastColumn = LastColumn{true, frame.size(), column.labels, column.scale};
    const double s = column.scale;
    const int L = column.labels.x, T = column.labels.y;
    const Layout& lay = layoutOf(column.labels, frame.size());
    auto X = [&](double u) { return (int)std::lround(L + u * s); };
    auto Y = [&](double u) { return (int)std::lround(T + u * s); };
    // a line of the panel at its place, from `from` to `to` right of the labels
    auto lineOf = [&](double top, double from, double to) {
        return lineAt(ink, cv::Rect(cv::Point(X(from), Y(top - 4)), cv::Point(X(to), Y(top + CAP + 4))), s, 12.0);
    };
    // the word of a line that ends at `end` right of the labels; -1 for none
    auto endingAt = [&](const Line& line, double end) { return wordEndingAt(line, line.unit(X(end))); };
    // A 5.0 panel, not 4.10's with the same labels: 4.10 writes its figures
    // after the labels, 5.0 at the panel's right edge, and there a word ends
    // on the MASS line - or the column is 5.0's beyond doubt, and the
    // panel is one whose mass is lost to the ground behind it. Here the
    // word's own end counts, a short last glyph and all: on the 3,600
    // frames of 15 November 2026, measured by its lettering alone
    // (textRight), 599 of the 694 with a panel passed and 81 of the 2,906
    // without one; by the word's own end 592 and 70 (the reader before 17
    // November 2026: 592 and 73).
    const Line massLine = lineOf(0, 60, lay.figuresEnd + 8);
    // ...or, from a column of 0.60, the MASS row by line reads a mass there
    // (massByLine), kept for the steadier's row by label
    TextLineReader::Line edge;
    bool edgeByLine = false, agreed = false;
    if (!model.taken && !turret.taken && wordEndingAt(massLine, massLine.unit(X(lay.figuresEnd)), 3.5, 3.5, true) < 0 &&
        column.score < sureColumn) {
        static const double edgeBar = envOr("SCMINER_FIVE_EDGE_LINE_BAR", 0.60);
        const cv::Rect massBox =
            cv::Rect(cv::Point(X(102), Y(-5)), cv::Point(X(244), Y(CAP + 5))) & cv::Rect(0, 0, bgr.cols, bgr.rows);
        edgeByLine = column.score >= edgeBar && lines && lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES") &&
                     massByLine(bgr, massBox, *lines, edge);
        // ...or, the line not sure of it, the mass a look before read there
        // sure (fiveEdgeAgreed; SCMINER_FIVE_NO_EDGE_AGREE: not so, the bench)
        // - a look seen only so is one seen by colour under the sure bar: it
        // only agrees (below)
        const FiveSpot here{true, column.labels, column.scale};
        if (edgeByLine) {
            g_lastEdge = LastEdge{edge.text, here, 0};
        } else if (column.score >= edgeBar && !edge.text.empty() && !DEV_ENV("SCMINER_FIVE_NO_EDGE_AGREE") &&
                   fiveEdgeAgreed(edge.text, here, g_lastEdge.text, g_lastEdge.spot, g_lastEdge.looks, screen)) {
            edgeByLine = agreed = true;
        }
        if (!edgeByLine) {
            panel.note += "; nothing at the right edge";
            if (!edge.text.empty()) {
                char by[64];
                std::snprintf(by, sizeof(by), " (by line '%.16s' %.2f)", edge.text.c_str(), edge.mean);
                panel.note += by;
            }
            return false;
        }
        panel.note += agreed ? "; the mass by line at the right edge, as a look before read it" : "; the mass by line at the right edge";
    }
    // ...and a language file's labels under the sure bar, whose column may be
    // little more than bare ground, are the panel's where the line reader reads
    // them: on 61 recorded looks without a panel over bright ground (23
    // December 2026) StarStrings' column stood at 0.52 to 0.60 on 4 with
    // something at the right edge, a German pack's on 1, the game's on none
    if (!model.taken && !turret.taken && column.score < sureColumn && panelLabels() != PanelLabels{} && lines &&
        lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES")) {
        const int words = labelWordsAt(bgr, column.labels, column.scale, *lines);
        panel.note += "; words " + std::to_string(words);
        if (words < LABEL_WORDS_LEAST) return false;
    }
    startDrawing(bgr, cv::Rect(cv::Point(X(-10), Y((std::min)(-55.0, lay.volumeTop - 10))),
                               cv::Point(X(lay.listLeft + lay.scuEnd + 15), Y(lay.listTop + 6 * lay.listPitch))));
    drawBox(cv::Rect(L, T, (int)std::lround(95 * s), (int)std::lround((2 * ROW_PITCH + CAP) * s)), cv::Scalar(255, 255, 0));
    // the label column as found, at size 1, for averaging into its shape
    if (Harvest* h = harvest()) {
        const cv::Rect cut((int)std::lround(L - COLUMN_INSET * s), (int)std::lround(T - COLUMN_INSET * s),
                           (int)std::lround(COLUMN_W * s), (int)std::lround(COLUMN_H * s));
        if ((cut & cv::Rect(0, 0, ink.cols, ink.rows)) == cut) {
            cv::Mat one;
            cv::resize(ink(cut), one, cv::Size(COLUMN_W, COLUMN_H), 0, 0, cv::INTER_AREA);
            h->out << h->file << ",column,0,L," << column.score << "," << s;
            for (int k = 0; k < COLUMN_W * COLUMN_H; k++) h->out << "," << one.at<float>(k / COLUMN_W, k % COLUMN_W);
            h->out << "\n";
        }
    }

    // A glyph is taken where it matches at 0.80 or better and stands 0.3 of
    // the way from halfway to the likeliest other glyph: at 0.2 a slashed
    // zero passed for an 8 twice on the recording of 15 November 2026
    // (0.82 read 0.02, 20.38 read 28.38), at 0.3 nothing checked by eye did.
    static const double sureScore = envOr("SCMINER_FIVE_SCORE", 0.80);
    static const double sureMargin = envOr("SCMINER_FIVE_MARGIN", 0.3);
    struct Figure {
        Reading read;
        int word = -1;
    };
    auto figure = [&](const Line& line, double end, const Format& format, bool draw = true) {
        Figure f;
        f.word = endingAt(line, end);
        if (f.word < 0) return f;
        f.read = slide(line, textRight(line, (size_t)f.word), format, 2, sureScore, sureMargin);
        if (draw) drawRead(line, f.read);
        return f;
    };
    // The laser's modifier in front of a figure: none where nothing stands
    // left of the figure, read where one word does and ends where modifiers
    // end; anything else leaves the figure unknown, as its own value could
    // not be told. `words` says which for the steadier, sure or not: 0 none,
    // 1 the modifier (read into `seen`), 2 neither can be told.
    auto modifier = [&](const Line& line, const Figure& value, Figure& delta, Figure& seen, int& words) {
        words = -1;
        if (value.word < 0) return false;
        std::vector<int> before;
        for (size_t w = 0; w < line.words.size(); w++) {
            if (line.right(w) <= value.read.left + 1) before.push_back((int)w);
        }
        words = (std::min)((int)before.size(), 2);
        if (before.size() == 1) {
            seen = figure(line, lay.deltaEnd, DELTA, false);
            if (seen.word != before[0]) words = 2;
        }
        if (!value.read.sure) return false;
        if (before.empty()) return true;
        if (before.size() != 1) return false;
        delta = seen;
        if (delta.word >= 0) drawRead(line, delta.read);
        return delta.word == before[0] && delta.read.sure;
    };
    const Line resLine = lineOf(ROW_PITCH, 100, lay.figuresEnd + 8);
    const Line instLine = lineOf(2 * ROW_PITCH, 100, lay.figuresEnd + 8);
    const Figure mass = figure(massLine, lay.figuresEnd, WHOLE);
    const Figure res = figure(resLine, lay.figuresEnd, PERCENT);
    const Figure inst = figure(instLine, lay.figuresEnd, TWO_PLACES);
    Figure resDelta, instDelta, resDeltaSeen, instDeltaSeen;
    int resWords = -1, instWords = -1;
    const bool resOwn = modifier(resLine, res, resDelta, resDeltaSeen, resWords);
    const bool instOwn = modifier(instLine, inst, instDelta, instDeltaSeen, instWords);
    // the volume, left of SCU at the line's end. SCU is the line's last word
    // and can end a little further right than the figures: up to 239 on
    // the Prospector and the MOLE, to 241 on the Golem (17 November 2026)
    Figure volume, scuWord;
    const double volumeEnd = lay.listLeft + lay.scuEnd;
    const Line volumeLine = lineOf(lay.volumeTop, lay.listLeft + lay.volumeFrom, volumeEnd + 8);
    scuWord.word = wordEndingAt(volumeLine, volumeLine.unit(X(volumeEnd)), 3.5, 8.0);
    if (scuWord.word >= 0) {
        scuWord.read = slide(volumeLine, textRight(volumeLine, (size_t)scuWord.word), SCU_WORD, 2, sureScore, sureMargin);
        drawRead(volumeLine, scuWord.read);
        if (scuWord.read.sure && scuWord.read.text == "SCU") {
            // S's shape holds the space before it, so the volume ends where it begins
            volume.read = slide(volumeLine, scuWord.read.left, VOLUME, 3, sureScore, sureMargin);
            volume.word = scuWord.word;
            drawRead(volumeLine, volume.read);
        }
    }
    // the bench's glyph cells, every figure the steadier may take
    // (SCMINER_FIVE_CELLS)
    if (DEV_ENV("SCMINER_FIVE_CELLS")) {
        auto cells = [&](const char* field, const Figure& f, int words) {
            if (f.word >= 0) writeCells(field, f.read, words);
        };
        cells("mass", mass, -1);
        cells("res", res, resWords);
        cells("inst", inst, instWords);
        cells("volume", volume, -1);
        cells("resDelta", resDeltaSeen, resWords);
        cells("instDelta", instDeltaSeen, instWords);
    }
    // Each figure's row cut for the second reader too, on the box the glyph
    // reader found - from the laser's modifier in front of the figure, or
    // the figure, to where its lettering ends - and the volume with its SCU.
    // The steadier reads the rows the rock still needs (FiveSteadier::add)
    // and takes their text where the glyphs' sums cannot tell the round
    // numerals apart. On the app's own pictures of 17 November 2026 (241,
    // HDR, tone mapped) it read 686 of 692 figures right - mass,
    // resistance, instability, volume - where the glyph reader's single
    // look read 359 of 690; of 387 slashed zeros it read none as an eight.
    // SCMINER_FIVE_NO_LINES=1: none cut (the bench, for comparing).
    cv::Mat massRow, resRow, instRow, volumeRow, oreRow;
    const cv::Rect oreBox =
        cv::Rect(cv::Point(X(-4), Y(ORE_TOP - 3)), cv::Point(X(lay.figuresEnd + 4), Y(ORE_TOP + CAP + 3))) &
        cv::Rect(0, 0, frame.cols, frame.rows);
    if (lines && lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES")) {
        auto rowOf = [&](const Line& line, int left, int right) {
            if (line.top < 0 || right <= left) return cv::Mat();
            const double tall = line.bottom - line.top;
            const cv::Rect units((int)std::floor(left - 0.4 * tall), (int)std::floor(line.top - 0.4 * tall),
                                 (int)std::ceil(right - left + 0.65 * tall), (int)std::ceil(1.8 * tall));
            const cv::Rect box = line.inFrame(units) & cv::Rect(0, 0, bgr.cols, bgr.rows);
            if (box.width < 8 || box.height < 6) return cv::Mat();
            return bgr(box).clone();
        };
        // ...from the first word left of the figure that begins where a
        // modifier may
        auto figureRow = [&](const Line& line, const Figure& f, bool modifiers) {
            if (f.word < 0) return cv::Mat();
            const double from = line.unit(X(lay.deltaEnd - 50));
            int left = f.read.left;
            for (size_t w = 0; modifiers && w < line.words.size(); w++) {
                if (line.right(w) <= f.read.left + 1 && line.left(w) >= from) left = (std::min)(left, line.left(w));
            }
            return rowOf(line, left, textRight(line, (size_t)f.word));
        };
        massRow = figureRow(massLine, mass, false);
        resRow = figureRow(resLine, res, true);
        instRow = figureRow(instLine, inst, true);
        if (volume.word >= 0) volumeRow = rowOf(volumeLine, volume.read.left, volumeLine.right((size_t)volume.word));
        // ...and the ore's name, for the steadier's guard against the scan's
        // stand-in (FiveSteadier::add); read only where that needs it
        if (oreBox.width >= 24 && oreBox.height >= 8) oreRow = bgr(oreBox & cv::Rect(0, 0, bgr.cols, bgr.rows)).clone();
    }
    // the bench's harvest: each figure by the truth, glyph by glyph
    if (harvest()) {
        auto take = [&](const char* field, const Line& line, int word, const std::string& truth, int slack) {
            if (word >= 0) harvestForced(field, line, textRight(line, (size_t)word), truth, slack);
        };
        take("mass", massLine, endingAt(massLine, lay.figuresEnd), truthOf(2), 2);
        take("res", resLine, endingAt(resLine, lay.figuresEnd), truthOf(4), 2);
        take("resdelta", resLine, endingAt(resLine, lay.deltaEnd), truthOf(3), 2);
        take("inst", instLine, endingAt(instLine, lay.figuresEnd), truthOf(6), 2);
        take("instdelta", instLine, endingAt(instLine, lay.deltaEnd), truthOf(5), 2);
        if (!truthOf(7).empty()) take("scu", volumeLine, endingAt(volumeLine, volumeEnd), truthOf(7) + "SCU", 2);
        std::vector<std::string> parts;
        {
            std::stringstream ss(truthOf(8));
            std::string p;
            while (std::getline(ss, p, ';')) parts.push_back(p);
        }
        for (int row = 0; row < (int)parts.size(); row++) {
            const Line line =
                lineOf(lay.listTop + row * lay.listPitch, lay.listLeft - 8, lay.listLeft + lay.listEnd + 8);
            if (line.words.size() < 2) continue;
            // share|name|quality|colour
            std::vector<std::string> f;
            {
                std::stringstream ss(parts[(size_t)row]);
                std::string cell;
                while (std::getline(ss, cell, '|')) f.push_back(cell);
            }
            if (f.size() < 3) continue;
            if (std::abs(line.left(0) - line.unit(X(lay.listLeft))) <= 4) take("share", line, 0, f[0] + "%", 2);
            if (!f[2].empty()) take("quality", line, endingAt(line, lay.listLeft + lay.qualityEnd), f[2], 2);
        }
    }

    RockStats& r = panel.stats;
    r = RockStats();
    r.resistance = -1;
    r.instability = -1;
    r.deltasRead = true;
    float v = 0;
    if (mass.read.sure && fiveWhole(mass.read.text, v) && v > 0) r.mass = v;
    if (resOwn && fivePercent(res.read.text, v) &&
        (resDelta.word < 0 || fiveDelta(resDelta.read.text, r.resistanceDelta))) {
        r.resistance = v;
        r.resistanceAdjusted = r.resistanceDelta != 0;
    }
    if (instOwn && fiveTwoPlaces(inst.read.text, v) &&
        (instDelta.word < 0 || fiveDelta(instDelta.read.text, r.instabilityDelta))) {
        r.instability = v;
    }
    if (volume.read.sure && fiveVolume(volume.read.text, v) && v > 0) r.scu = v;
    if (r.resistance < 0) r.resistanceDelta = 0;
    if (r.instability < 0) r.instabilityDelta = 0;
    panel.found = r.mass > 0 && r.resistance >= 0 && r.instability >= 0;
    panel.figuresRead = (r.mass > 0) + (r.resistance >= 0) + (r.instability >= 0);
    auto shown = [](const Figure& f) {
        if (f.word < 0) return std::string("-");
        char text[64];
        std::snprintf(text, sizeof(text), "%s%s(%.2f/%.2f/%.2f)", f.read.text.c_str(), f.read.sure ? "" : "?",
                      f.read.least, f.read.margin, f.read.zeroEight);
        return std::string(text);
    };
    panel.note += "; read " + shown(mass) + " " + shown(resDelta) + "/" + shown(res) + " " + shown(instDelta) + "/" +
                  shown(inst) + " " + shown(volume);
    auto delta = [](float figure, float d) { return figure < 0 ? std::string("-") : std::to_string((int)std::lround(d)); };
    panel.note += "; delta r" + delta(r.resistance, r.resistanceDelta) + " i" + delta(r.instability, r.instabilityDelta);
    panel.note += wordsOf("mass", massLine, L, s) + wordsOf("res", resLine, L, s) + wordsOf("inst", instLine, L, s) +
                  wordsOf("vol", volumeLine, L, s);
    // For the bench: the list too, its qualities narrowed by the ore the
    // second reader names (SCMINER_FIVE_LIST)
    if (DEV_ENV("SCMINER_FIVE_LIST") && lines && lines->ready()) {
        ScanPanel placed = panel;
        placed.labels = column.labels;
        placed.labelScale = s;
        const std::string ore = oreByLine(frame, panel.oreRow.area() > 0 ? panel.oreRow
                                                   : cv::Rect(cv::Point(X(-4), Y(ORE_TOP - 3)),
                                                              cv::Point(X(lay.figuresEnd + 4), Y(ORE_TOP + CAP + 3))) &
                                                         cv::Rect(0, 0, frame.cols, frame.rows), *lines);
        const std::vector<int> values = fiveQualities(ore);
        panel.note += "; ore '" + ore + "' list";
        for (const FiveListLine& row : readFiveList(frame, placed, &values)) {
            // the name as the list's reader reads it (the inert rest is known
            // by it), spaces as '_'
            std::string name = row.name.area() > 0 ? lines->read(frame(row.name)).text : std::string();
            std::replace(name.begin(), name.end(), ' ', '_');
            panel.note += " " + row.shareText + (row.shareSure ? "" : "?") + "|" +
                          (row.byValues ? std::to_string(row.quality) + "v" : row.qualityText + (row.qualitySure ? "" : "?")) +
                          (row.dim ? "d" : "") + "|n=" + name;
        }
        panel.note += g_listWords;
    }
    panel.massText = mass.word >= 0 ? mass.read.text : std::string();
    panel.labels = column.labels;
    panel.labelScale = s;
    panel.labelGlyph = FIVE_PANEL;
    panel.confidence = column.score;
    panel.box = cv::Rect(cv::Point(X(-6), Y((std::min)(-50.0, lay.volumeTop - 6))),
                         cv::Point(X(lay.listLeft + lay.scuEnd + 12), Y(lay.listTop + 5 * lay.listPitch))) &
                cv::Rect(0, 0, frame.cols, frame.rows);
    panel.oreRow = oreBox;
    // every figure as read, sure or not, for the steadier
    {
        auto taken = [](const Figure& f, const Format& format) {
            FiveFigure out;
            if (f.word < 0) return out;
            out.seen = true;
            out.sure = f.read.sure;
            out.text = f.read.text;
            out.whole = fills(std::string(f.read.text.rbegin(), f.read.text.rend()), format) && !f.read.cut;
            out.places = f.read.places;
            return out;
        };
        FiveLook& seen = g_lastLook;
        seen.seen = true;
        // (a look seen only by a look before's mass at the right edge,
        // fiveEdgeAgreed, as one seen by colour under the sure bar - the app
        // holds no panel on it - and kept unread by the steadier, a second
        // voice only (FiveSteadier::add) - reader round 18: taken as clean
        // looks, such looks of the 1051 kg rock of the MOLE session of 1
        // December 2026 (232327) read '1851' by line and held the rock's next
        // sighting: 'the line read the mass 1851 too')
        seen.byColourOnly = byColourOnly || agreed;
        seen.colourBelowBar = colourBelowBar || agreed;
        seen.edgeAgreed = agreed;
        seen.edgeMass.clear();
        if (agreed) {
            const size_t a = edge.text.find_first_not_of(' '), b = edge.text.find_last_not_of(' ');
            if (a != std::string::npos) seen.edgeMass = edge.text.substr(a, b - a + 1);
        }
        seen.inkElsewhere = model.taken ? weakModel && model.shownBefore
                                        : !turret.taken && colourBelowBar && inkAtBar && inkEdgeShows(bgr, ink, found, lines);
        seen.byModel = model.taken;
        seen.toneMapped = panelToneMapped();
        seen.scale = s;
        seen.instDeltaAt = cv::Point2d(-1, -1);
        seen.resDeltaAt = cv::Point2d(-1, -1);
        seen.mass = taken(mass, WHOLE);
        seen.res = taken(res, PERCENT);
        seen.inst = taken(inst, TWO_PLACES);
        seen.volume = taken(volume, VOLUME);
        seen.resWords = resWords;
        seen.instWords = instWords;
        if (resWords == 1) seen.resDelta = taken(resDeltaSeen, DELTA);
        if (instWords == 1) seen.instDelta = taken(instDeltaSeen, DELTA);
        seen.mass.row = massRow;
        seen.res.row = resRow;
        seen.inst.row = instRow;
        seen.volume.row = volumeRow;
        seen.ore.row = oreRow;
        // Each row as it stands beside its label too, whatever the glyph
        // reader found there - from right of the label column (102 units) to
        // past the figures' right edge (244, short of the marker the turret
        // sets after the mass at 246) - and the volume on its line where the
        // layout has it, for the steadier's reading by label
        // (FiveSteadier::readByLabel). The bench's full log reads every cut
        // on a reader of its own (fiveCutsJson).
        if (lines && lines->ready() && !DEV_ENV("SCMINER_FIVE_NO_LINES")) {
            auto byLabel = [&](FiveFigure& into, double top, double from, double to) {
                const cv::Rect box = cv::Rect(cv::Point(X(from), Y(top - 5)), cv::Point(X(to), Y(top + CAP + 5))) &
                                     cv::Rect(0, 0, bgr.cols, bgr.rows);
                if (box.width < 8 || box.height < 6) return;
                into.labelRow = bgr(box).clone();
            };
            const auto labelIn = [&](size_t row) { return X(firstLabels().ends[row]) - (std::max)(0, X(102)); };
            byLabel(seen.mass, 0, 102, 244);
            if (edgeByLine && seen.mass.labelMean < 0) {
                seen.mass.labelText = edge.text;
                seen.mass.labelMean = (float)edge.mean;
                seen.mass.labelLeast = (float)edge.least;
            }
            byLabel(seen.res, ROW_PITCH, 102, 244);
            byLabel(seen.inst, 2 * ROW_PITCH, 102, 244);
            paintOverLabel(seen.mass.labelRow, labelIn(0), s);
            paintOverLabel(seen.res.labelRow, labelIn(1), s);
            paintOverLabel(seen.inst.labelRow, labelIn(2), s);
            // ...where the modifiers end and that row tops in its cut, for
            // its modifier's sign (fiveMinusBefore)
            if (!seen.inst.labelRow.empty())
                seen.instDeltaAt = cv::Point2d(L + lay.deltaEnd * s - (std::max)(0, X(102)),
                                               T + 2 * ROW_PITCH * s - (std::max)(0, Y(2 * ROW_PITCH - 5)));
            // ...and the resistance's, for its modifier's plus (fivePlusBefore)
            if (!seen.res.labelRow.empty())
                seen.resDeltaAt = cv::Point2d(L + lay.deltaEnd * s - (std::max)(0, X(102)),
                                              T + ROW_PITCH * s - (std::max)(0, Y(ROW_PITCH - 5)));
            // ...and those three rows cut three units tighter above and below
            // - another cut and, as the reader brings every row to one height,
            // another scale - for a second reading where one look needs it
            // (FiveSteadier::byTwoReadings)
            seen.tight.assign(3, FiveLook::Tight());
            for (int k = 0; k < 3; k++) {
                const double top = k * ROW_PITCH;
                const cv::Rect box = cv::Rect(cv::Point(X(102), Y(top - 2)), cv::Point(X(244), Y(top + CAP + 2))) &
                                     cv::Rect(0, 0, bgr.cols, bgr.rows);
                if (box.width < 8 || box.height < 6) continue;
                seen.tight[(size_t)k].row = bgr(box).clone();
                paintOverLabel(seen.tight[(size_t)k].row, labelIn((size_t)k), s);
            }
            // ...and a third time, on two cuts each stretched to twice its
            // width: the row's right part from 160 units and the figure's
            // own part from 180 - more of the reader's steps for each
            // numeral where both cuts above drop a narrow 0 ('%' for '0%'),
            // and the specks left of 180 left out. The second is read where
            // two readings need a third voice (byTwoReadings)
            seen.third.clear();
            {
                static const double FROM[2] = {160, 180};
                for (int k = 0; k < 3; k++) {
                    for (int v = 0; v < 2; v++) {
                        FiveLook::Tight t;
                        const double top = k * ROW_PITCH;
                        const cv::Rect box = cv::Rect(cv::Point(X(FROM[v]), Y(top - 5)), cv::Point(X(244), Y(top + CAP + 5))) &
                                             cv::Rect(0, 0, bgr.cols, bgr.rows);
                        if (box.width >= 8 && box.height >= 6)
                            cv::resize(bgr(box), t.row, cv::Size(), 2.0, 1.0, cv::INTER_CUBIC);
                        seen.third.push_back(t);
                    }
                }
            }
            byLabel(seen.volume, lay.volumeTop, lay.listLeft + lay.volumeFrom, lay.listLeft + lay.scuEnd + 10);
            // ...and the composition's lines, each whole - its share, its
            // ore's name and its quality - where the list's lines stand
            static const bool readList = DEV_ENV("SCMINER_FIVE_LIST_ROWS") != nullptr;
            for (int row = 0; row < 7; row++) {
                const double top = lay.listTop + row * lay.listPitch;
                FiveFigure line;
                const cv::Rect box = cv::Rect(cv::Point(X(lay.listLeft - 8), Y(top - 5)),
                                              cv::Point(X(lay.listLeft + lay.listEnd + 12), Y(top + CAP + 5))) &
                                     cv::Rect(0, 0, bgr.cols, bgr.rows);
                seen.listWords.push_back({0, 0, 0, 0, 0, 0});
                if (box.width >= 8 && box.height >= 6) {
                    line.labelRow = bgr(box).clone();
                    seen.listWords.back() = fiveListWordsAt(lay, L, s, box);
                    if (readList) {
                        const TextLineReader::Line read = lines->read(line.labelRow);
                        line.labelText = read.text;
                        line.labelMean = (float)read.mean;
                        line.labelLeast = (float)read.least;
                    }
                }
                seen.list.push_back(line);
            }
            expectFiveRows(seen, *lines);
        }
        if (look) *look = seen;
    }
    endDrawing();
    return true;
}

const FiveLook& lastFiveLook() {
    return g_lastLook;
}

// A few hundred pixels about the spot, at its size and a step either way:
// the full look searches the whole band at nine sizes (0.16 s of a look
// without a panel), this a part of it at three
cv::Rect fiveGlanceWindow(const FiveSpot& spot, const cv::Size& frame) {
    if (!spot.known || spot.scale <= 0) return cv::Rect();
    // eighty units each way: the labels wander between one rock and the next
    // and while the HUD sways
    constexpr double ROOM = 80;
    const double s = spot.scale;
    const cv::Rect window((int)std::lround(spot.labels.x - (COLUMN_INSET + ROOM) * s),
                          (int)std::lround(spot.labels.y - (COLUMN_INSET + ROOM) * s),
                          (int)std::lround((firstLabels().shape.cols + 2 * ROOM) * s),
                          (int)std::lround((COLUMN_H + 2 * ROOM) * s));
    return window & cv::Rect(0, 0, frame.width, frame.height);
}

double glanceAtFiveSpot(const FiveSpot& spot, const cv::Mat& window, int frameRows) {
    if (!spot.known || window.empty() || firstLabels().shape.empty() || frameRows <= 0) return -1;
    const cv::Mat ink = inkOf(bgrOf(window), frameRows / 1440.0);
    const Column column =
        findColumn(ink, cv::Rect(0, 0, ink.cols, ink.rows), {spot.scale * 0.94, spot.scale, spot.scale * 1.06});
    return column.score;
}

}  // namespace SCMiner
