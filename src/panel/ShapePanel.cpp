// The 4.10 panel read by shapes: the ink and label column - white, orange,
// the Golem's - the layout and size, every row read (readPanelByShape,
// readPanelByShapeInk), and where the last panel stood (panel spot, glance).
// The parts it reads with are in ShapeReader.cpp and SeatLayouts.cpp.

#include "ScanPanel.h"
#include "DevSwitch.h"
#include "PanelFive.h"
#include "PanelShapes.h"
#include "MiningData.h"
#include "RockScans.h"
#include "TextLineReader.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <fstream>
#include <functional>
#include <map>

#include "ScanPanelDetail.h"

namespace SCMiner {

namespace {

bool g_panelSearchThrottled = false;

}  // namespace

void throttlePanelSearch(bool throttled) {
    g_panelSearchThrottled = throttled;
}

namespace {

bool readPanelByShapeInk(const cv::Mat& frame, const cv::Mat& bgr, int ink, ScanPanel& panel);

}  // namespace

// The lettering's own ink. The Prospector's HUD writes the panel in white,
// which the darkest of the three channels keeps and every coloured ground
// loses; the MOLE's writes it in orange, which the darkest channel loses
// together with the ground. Measured on the MOLE's labels over grey
// rock, in standard deviations of the ground: 1.1 in the darkest channel,
// 4.3 in the brightest and 7.3 in red over blue - rock is as red as it is
// blue, orange lettering is not. The Prospector's white labels: 27 in the
// darkest channel, nothing in red over blue.
//
// So the ink the last panel was found in is tried first, and when it finds
// no panel the other one is. Only these two: the brightest channel finds a
// white panel too, but reads its figures worse - it reads the 1080p test
// panel's 22,593 as 22,503 - and once it has found one it is the ink tried
// first. Red over blue never finds a white panel, the darkest channel never
// an orange one over rock, so neither can take the other's place.
// the ink tried first - the last panel's, or what preferPanelInk asked for
static int g_homeInk = 0;

bool readPanelByShape(const cv::Mat& frame, ScanPanel& panel) {
    const cv::Mat bgr = asBgr(frame);
    int& ink = g_homeInk;
    const bool sure = readPanelByShapeInk(frame, bgr, ink, panel);
    panel.note += " ink " + std::to_string(ink);
    panel.ink = ink;
    // Whiteness stands in for the darkest channel and is not a home: it reads
    // a clean white panel as well as the darkest channel does, but lettering
    // with coloured fringes - the 1080p test picture's - not at all. So while
    // it is the ink, every fourth look with a panel tries the darkest channel
    // again and goes back to it as soon as it reads.
    if (ink == 5 && (panel.found || panel.labels.x >= 0)) {
        static int homeTry = 0;
        if (++homeTry % 4 == 0) {
            ScanPanel home;
            const bool homeSure = readPanelByShapeInk(frame, bgr, 0, home);
            if (home.found) {
                home.note += " ink 0";
                home.ink = 0;
                ink = 0;
                panel = home;
                return homeSure;
            }
        }
    }
    if (panel.found) return sure;
    // Labels found and their figures not read is still a panel in this ink -
    // the MOLE turret's, whose figures go to the face reader - and the other
    // ink has nothing to add but its cost
    if (panel.labels.x >= 0) return sure;
    // ...and the other ink on every look while nothing is found: over the band
    // it costs the ink image and the column search, 7 ms and 2 to 10 ms on a
    // 5,120 x 1,440 screen (--paneltiming). Tried only every fourth look, the
    // MOLE's pilot-seat panel goes unnoticed for twenty seconds.
    // The inks a panel can be written in, one of the others tried a turn:
    // white in the darkest channel (0), the MOLE's orange in red over blue
    // (4), and white and nothing coloured (5) for LAMP by day, where the
    // Prospector's labels match 0.44 to 0.75 in the darkest channel and
    // 0.76 to 0.89 in this one. One other ink a look, so three cost what two do.
    // From the darkest channel the two others by turns; from either of the
    // others the darkest channel first, then the third: it is the ink of
    // every panel but the MOLE's and LAMP's, and the one to get back to.
    static int turn = 0;
    const bool second_ = (turn++ % 2) == 1;
    const int other = ink == 0 ? (second_ ? 5 : 4) : (second_ ? (ink == 4 ? 5 : 4) : 0);
    ScanPanel second;
    const bool secondSure = readPanelByShapeInk(frame, bgr, other, second);
    second.note += " ink " + std::to_string(other);
    second.ink = other;
    if (second.found || (second.labels.x >= 0 && panel.labels.x < 0)) {
        // a column found in another ink is followed on the next look too, read
        // or not: the turret's figures go to the face reader, and the quick
        // looks after labels without figures look in the ink that found them
        if (second.found || other != 0) ink = other;
        panel = second;
        return secondSure;
    }
    return sure;
}

namespace {

// The orange label columns, looked for in red over blue. Each comes in at a
// size of its own - the turret's at about 1.54, the pilot seat's at about
// 0.92 - so each is looked for only about that size; and where one was found,
// the next look searches about it at its size first, as the white search does.
// Its own memory, apart from the white search's: a turret whose figures the
// shapes cannot read would never teach that one where to look.
LabelColumn g_orangeLast;

// Where the last panel stood, whichever ink it was written in - see
// lastPanelSpot
PanelSpot g_panelSpot;

// How far under its bar a column is still tried where the last panel stood.
// In the pilot seat under Nyx's bright sky the written-out labels can match
// 0.57 to 0.62 for a minute while every numeral under them reads at 0.86 to
// 0.95, and half those looks fall under the twelve hundredths allowed
// anywhere else. What makes it a panel is still what is read under it - see
// readPanelByShapeInk. SCMINER_TRY_AT_SPOT for the bench.
double tryAtSpot() {
    static const double under = DEV_ENV("SCMINER_TRY_AT_SPOT") ? std::atof(DEV_ENV("SCMINER_TRY_AT_SPOT")) : 0.20;
    return under;
}

// The same column as the last panel's: the same shape, in the same ink,
// within sixty pixels of where it stood (at its size - the labels wandered
// thirty between one rock and the next) and within eight per cent of its size
bool atPanelSpot(const LabelColumn& column, int ink) {
    const PanelSpot& spot = g_panelSpot;
    if (!spot.known || column.score < 0 || column.glyph != spot.glyph) return false;
    if ((spot.ink == 6 ? 4 : spot.ink) != ink) return false;
    const double reach = 60 * spot.scale;
    return std::abs(column.labels.x - spot.labels.x) <= reach && std::abs(column.labels.y - spot.labels.y) <= reach &&
           std::abs(column.scale - spot.scale) <= spot.scale * 0.08;
}

// where the orange search will look first: about the column last seen
cv::Rect orangeNearRect(const cv::Size& size) {
    if (g_orangeLast.score <= 0) return cv::Rect();
    const double s = g_orangeLast.scale;
    return cv::Rect(g_orangeLast.labels.x - (int)std::lround(160 * s), g_orangeLast.labels.y - (int)std::lround(110 * s),
                    (int)std::lround(380 * s), (int)std::lround(300 * s)) & cv::Rect(0, 0, size.width, size.height);
}

// What an orange column has to match to be taken as one.
//
// The turret's and the Golem's are long - three words one under the other -
// and a real one matches 0.92 to 0.99, so 0.85 is a bar only a panel clears.
// The pilot seat's is the short column, MASS over RES. over INST., and the
// same panel matches it anywhere from 0.79 to 0.95 as the HUD slides over
// the rock behind it: on 400 cockpit frames, 0.85 took 62 of them and left
// the rest to the face reader, so a rock in front of the MOLE's pilot seat
// was read about once a minute. Fewer letters cannot match as hard, so the
// short column gets the lower bar - and nothing is taken on the column
// alone: the figures still have to be found and read where it says they
// are.
double orangeBar(char glyph) {
    // The pilot seat's written-out column, the shortest of them, matches its
    // own panel at 0.80 to 0.85 as the ground behind it changes, where the
    // best thing that is not a panel reaches 0.58 in the sizes this column is
    // looked for at (four pilot-seat snapshots and the turret, Golem and
    // Prospector benches). A bar between the two rather than on top of the
    // good readings; and a column alone still reads nothing - the figures
    // have to be found where it says they are. The same for its larger
    // letters since 4.10.3.
    if (glyph == 'P' || glyph == 'Q') return 0.72;
    return glyph == 'K' ? 0.80 : 0.85;
}

// How well the short Golem column must match for the long one to be looked
// for in its place: the long labels match it at 0.65 and better
constexpr double GOLEM_LONG_NEAR = 0.55;

// The ink the Golem's lettering is looked for in. An SDR capture has it
// amber (6, see channelGrey). An HDR desktop's picture, tone mapped in the
// app (ToneMap.h), has it orange - 172/108/49 over dark ground, snapshots of
// 16 November 2026 - which amber sees at 13 of 255 and red over blue at 123:
// there the column is looked for in red over blue (4), the orange pass's own
// ink. In amber the column was found in none of those five snapshots. Not
// seen yet off an HDR desktop: the lettering over red rock or in the
// amber-lit cockpit, where red over blue serves an SDR capture badly (129
// against 91, see channelGrey).
int golemInk() {
    return g_panelToneMapped ? 4 : 6;
}

LabelColumn findOrangeColumn(const cv::Mat& ink, const cv::Mat& bgr, int rows, bool everywhere) {
    LabelColumn& last = g_orangeLast;
    static int looksSinceWide = 1000;
    constexpr double ORANGE_MIN = 0.85;
    // LAMP, the night vision, washes the MOLE's cockpit yellow, and the orange
    // labels stand out of the yellow ground by a third of what they stand out
    // of rock: they match 0.85 to 0.90 live, and under 0.85 in every look of a
    // recording whose colour is stored at half the resolution. Where one was
    // found a moment ago - there, at that size, in that shape - less is still
    // that column.
    constexpr double TRACKED_MIN = 0.75;
    const cv::Rect frame(0, 0, ink.cols, ink.rows);
    LabelColumn column;
    if (last.score > 0) {
        const double s = last.scale;
        const cv::Rect near = cv::Rect(last.labels.x - (int)std::lround(160 * s), last.labels.y - (int)std::lround(110 * s),
                                       (int)std::lround(380 * s), (int)std::lround(300 * s)) & frame;
        if (near.width > 60 && near.height > 80) {
            // the Golem's column in its own ink: amber, or on an HDR desktop
            // the orange pass's
            const bool amber = (last.glyph == 'G' || last.glyph == 'H') && golemInk() == 6;
            const cv::Mat nearInk = amber ? channelGrey(bgr(near), 6) : ink(near);
            column = findLabelColumn(nearInk, {s}, nullptr, std::string(1, last.glyph));
            column.labels += near.tl();
            column.tracked = column.score >= TRACKED_MIN;
        }
    }
    // On every try: the orange ink is tried in every other look while nothing
    // is found, so the labels are found within two looks of sitting down;
    // every second try makes the pilot seat's panel come in four looks later
    // on the bench. Each column is almost always at about one size - 1.53 to
    // 1.57 in the turrets, 0.92 to 0.95 in the pilot seat - which the fine
    // search about the best place widens by six per cent; the Golem's HUD is
    // drawn in the world and comes in anywhere from 1.15 to 1.8. Since 4.10.3
    // the turret's panel is drawn smaller, and how much smaller goes with the
    // screen's shape: 1.30 to 1.35 at 5,120 x 1,440 (1.53 to 1.59 before),
    // 1.08 at 2,560 x 1,440 (1.35 before). The searches
    // run on the band brought down to where a column is twenty pixels wide,
    // so all of them together cost a look without a panel a few milliseconds.
    static int wideTries = 0;
    (void)wideTries;
    if (column.score < orangeBar(column.glyph) && (!g_panelSearchThrottled || ++looksSinceWide >= 1)) {
        looksSinceWide = 0;
        const double r = rows / 1440.0;
        const cv::Rect where = everywhere ? frame : hudBand(ink.size());
        // ...and all of the sizes on every try. One size in four tries is
        // 8 ms cheaper a look and costs half a minute: the pilot seat's panel
        // sits at 0.93 one look and 0.95 the next as the rock drifts, and
        // the one-size pass at 0.93 misses the other one.
        const bool allSizes = true;
        // (twelve per cent apart, as the fine search reaches six either way)
        const std::vector<double> turretSizes =
            allSizes ? std::vector<double>{1.02 * r, 1.14 * r, 1.27 * r, 1.44 * r, 1.54 * r, 1.64 * r}
                     : std::vector<double>{1.54 * r};
        const std::vector<double> cockpitSizes =
            allSizes ? std::vector<double>{0.86 * r, 0.92 * r, 0.98 * r, 1.05 * r} : std::vector<double>{0.93 * r};
        // the turret's labels short (a language pack's) or written out (the game's own)
        StageClock* tw = new StageClock(where.width == frame.width ? "  orange: T W (everywhere)" : "  orange: T W");
        LabelColumn turret = findLabelColumn(ink(where), turretSizes, nullptr, "TW");
        delete tw;
        // the pilot seat's labels short (a language pack's) or written out -
        // before 4.10.3 or since, when they are written larger
        StageClock* kc = new StageClock("  orange: K P Q");
        LabelColumn cockpit = findLabelColumn(ink(where), cockpitSizes, nullptr, "KPQ");
        delete kc;
        turret.labels += where.tl();
        cockpit.labels += where.tl();
        if (turret.score > column.score) column = turret;
        if (cockpit.score > column.score) column = cockpit;
        // ...and the Golem's, in its own ink, at the sizes its HUD comes in
        // ...six per cent apart, as the fine search reaches three either way:
        // at 1.5 and 1.7 a column at 1.63 falls between them
        // - for the picture's height as it is now: sizes made once would stay at
        // the first height when the game changes resolution or moves to a taller
        // screen
        const std::vector<double> golemSizes{1.15 * r, 1.22 * r, 1.29 * r, 1.37 * r, 1.45 * r,
                                             1.54 * r, 1.63 * r, 1.73 * r, 1.83 * r};
        cv::Mat lettering = ink(where);
        if (golemInk() == 6) {
            StageClock amberClock("  orange: amber image");
            lettering = channelGrey(bgr(where), 6);
        }
        StageClock* gClock = new StageClock("  orange: G");
        LabelColumn golem = findLabelColumn(lettering, golemSizes, nullptr, "G");
        delete gClock;
        // ...and with the game's own labels written out, where the short
        // column was found: MASS: and the first letters of the other two are
        // the same words, and the short column finds the long one at 0.65 to
        // 0.88. Searched over the band at every size beside the short one, the
        // long column - twice as wide - costs 30 to 50 ms a look with no Golem
        // on the screen.
        if (golem.score >= GOLEM_LONG_NEAR) {
            StageClock hClock("  orange: H near G");
            LabelColumn longer = labelColumnNear(lettering, golem, 'H');
            longer.glyph = 'H';
            if (longer.score > golem.score) golem = longer;
        }
        golem.labels += where.tl();
        if (golem.score > column.score) column = golem;
    }
    if (column.score >= orangeBar(column.glyph) || column.tracked) last = column;
    return column;
}

bool readPanelByShapeInk(const cv::Mat& frame, const cv::Mat& bgr, int ink, ScanPanel& panel) {
    StageClock clockAll(ink == 0 ? "pass ink 0 (all)" : ink == 4 ? "pass ink 4 (all)" : "pass ink 5 (all)");
    const std::string glyphs = "L";

    // Only a panel read in full teaches the size: otherwise a column of three
    // words matched at a third of its size somewhere in the cockpit holds the
    // search at that size for every frame after it. At that size it is
    // looked for where it last was, then everywhere; the whole range of sizes
    // costs a third of a second on a 5120 x 1440 frame, and the app, which
    // looks every second and a half with nothing on screen most of the time,
    // tries that only every fourth look - every fortieth once it has read one.
    // Kept apart for the white panels and the orange ones: a MOLE turret's
    // panel read at 1.30 taught the white search that size, and the
    // Prospector's white panel at 1.0 after it was looked for at 1.30 alone,
    // and at the other sizes only every fortieth look.
    struct SizeMemory {
        double known = 0, sure = 0;
        cv::Point last{-1, -1};
        int looksSinceWide = 1000;
        int unplaced = 0;
    };
    static SizeMemory memory[2];
    SizeMemory& mine = memory[ink == 4 ? 1 : 0];
    double& knownScale = mine.known;
    double& sureScale = mine.sure;
    cv::Point& lastLabels = mine.last;
    int& looksSinceWide = mine.looksSinceWide;
    const bool everywhere = takeEverywhereTurn();
    const cv::Rect screen(0, 0, bgr.cols, bgr.rows);
    cv::Rect inkRegion = everywhere ? screen : hudBand(bgr.size());
    if (!everywhere) {
        if (ink != 4 && knownScale > 0 && lastLabels.x >= 0) {
            inkRegion |= cv::Rect(lastLabels.x - (int)std::lround(320 * knownScale),
                                  lastLabels.y - (int)std::lround(220 * knownScale),
                                  (int)std::lround(700 * knownScale), (int)std::lround(520 * knownScale)) & screen;
        }
        if (ink == 4) {
            const cv::Rect near = orangeNearRect(bgr.size());
            if (near.area() > 0) inkRegion |= near;
        }
    }
    const cv::Mat darkest = [&] {
        StageClock clock(ink == 0 ? "ink 0 image" : ink == 4 ? "ink 4 image" : "ink 5 image");
        return channelGreyIn(bgr, ink, inkRegion);
    }();
    // Three label columns are tried in orange, and the more shapes are tried
    // the likelier one of them lines up with something that is not a panel:
    // the cockpit's column found 0.76 in a turret frame and, being over 0.70,
    // kept the turret's own from being looked for at all. Real orange panels
    // matched 0.92 to 0.99.
    LabelColumn column;
    if (ink == 4) {
        StageClock clock("orange column search");
        column = findOrangeColumn(darkest, bgr, frame.rows, everywhere);
    }
    // (a tracked column's bar is never above its own: the pilot seat's is
    // 0.72, and a column tracked at 0.73 was refused by the 0.75 meant to
    // let a tracked turret column in)
    const double LABELS_MIN =
        ink != 4 ? 0.70 : (column.tracked ? (std::min)(0.75, orangeBar(column.glyph)) : orangeBar(column.glyph));
    // A column a little under its bar is tried all the same, and is a panel
    // only if the figures where it says they are read sure - every numeral
    // clear of the next likeliest. With the panel on screen the pilot seat's
    // column can stand at 0.63 to 0.71 for many looks running; the best column
    // at that spot with no panel there reached 0.58. Twelve hundredths under
    // the bar, then, and the reading decides; a column that does not read is
    // not reported as labels either, so the app neither waits on it nor
    // looks again at once. SCMINER_TRY_UNDER for the bench.
    static const double TRY_UNDER = DEV_ENV("SCMINER_TRY_UNDER") ? std::atof(DEV_ENV("SCMINER_TRY_UNDER")) : 0.12;
    // ...and further under it where the last panel stood (see tryAtSpot)
    const double LABELS_TRY = LABELS_MIN - (atPanelSpot(column, ink) ? tryAtSpot() : TRY_UNDER);
    // the searches over the whole screen at one size go over the HUD's band
    const cv::Rect band = hudBand(darkest.size());
    auto overBand = [&](const cv::Rect& where, const std::vector<double>& scales, double* at) {
        LabelColumn found = findLabelColumn(darkest(where), scales, at, glyphs);
        found.labels += where.tl();
        return found;
    };
    // At the size last read for sure the column matches a little better or
    // worse from one look to the next - 0.997 and 1.017 of it by turns on a
    // panel that was not moving - and the figures were placed by that noise.
    // So the size stays where it was unless another fits clearly better.
    double atKnown = -1;
    StageClock* whiteClock = ink != 4 ? new StageClock("white column search") : nullptr;
    if (ink != 4 && knownScale > 0 && lastLabels.x >= 0) {
        const cv::Rect near = cv::Rect(lastLabels.x - (int)std::lround(320 * knownScale),
                                       lastLabels.y - (int)std::lround(220 * knownScale),
                                       (int)std::lround(700 * knownScale), (int)std::lround(520 * knownScale)) &
                              cv::Rect(0, 0, darkest.cols, darkest.rows);
        if (near.width > 60 && near.height > 80) {
            column = findLabelColumn(darkest(near), {knownScale}, &atKnown, glyphs);
            column.labels += near.tl();
        }
    }
    if (ink != 4 && column.score < LABELS_MIN && knownScale > 0) {
        const LabelColumn whole = overBand(band, {knownScale}, &atKnown);
        if (whole.score > column.score) column = whole;
    }
    constexpr double CLEARLY = 0.05;
    if (ink != 4 && column.score >= LABELS_MIN && knownScale > 0 && atKnown >= LABELS_MIN &&
        column.score - atKnown < CLEARLY && std::abs(column.scale - knownScale) > 1e-9) {
        // the same search again at exactly the known size, for its position
        const cv::Mat templ = shapeSized(shapeFor(column.glyph), knownScale);
        const int inset = (int)std::lround(SHAPE_LABEL_INSET * column.scale);
        const cv::Point from = column.labels - cv::Point(inset, inset);
        const cv::Rect window = cv::Rect(from.x - 4, from.y - 4, templ.cols + 8, templ.rows + 8) &
                                cv::Rect(0, 0, darkest.cols, darkest.rows);
        if (window.width > templ.cols && window.height > templ.rows) {
            cv::Mat result;
            cv::matchTemplate(darkest(window), templ, result, cv::TM_CCOEFF_NORMED);
            double score = 0;
            cv::Point at;
            cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
            const int keep = (int)std::lround(SHAPE_LABEL_INSET * knownScale);
            column.labels = window.tl() + at + cv::Point(keep, keep);
            column.scale = knownScale;
            column.score = score;
        }
    }
    // A size once read for sure, or the one the frame's height gives, before
    // the whole range: the panel comes back at the size it went away at
    const double fallback = sureScale > 0 ? sureScale : frame.rows / 1440.0;
    if (ink != 4 && column.score < LABELS_MIN && std::abs(fallback - knownScale) > 0.01) {
        StageClock clock("  white: fallback size");
        const LabelColumn whole = overBand(band, {fallback}, nullptr);
        if (whole.score > column.score) column = whole;
    }
    // Once a panel has been read for sure its size is known, and the whole
    // range is only worth a look now and then - a change of seat or of field
    // of view; before that, every fourth look
    if (ink != 4 && column.score < LABELS_MIN &&
        (!g_panelSearchThrottled || ++looksSinceWide >= (sureScale > 0 ? 40 : 4))) {
        looksSinceWide = 0;
        const cv::Rect where = everywhere ? screen : band;
        StageClock clock(where.width == band.width ? "  white: wide (band)" : "  white: wide (everywhere)");
        const LabelColumn wide = overBand(where, labelScalesFor(frame.rows), nullptr);
        if (wide.score > column.score) column = wide;
    }
    delete whiteClock;
    // The size pinned by COMP. and SCU where they can be seen; a panel seen
    // for the first time, or at a size clearly off the last one, is still
    // growing in
    const double searched = column.scale;
    const PanelLayout* layout = column.glyph == 'T'   ? &TURRET_PANEL
                                : column.glyph == 'W' ? &TURRET_LONG_PANEL
                                : column.glyph == 'K' ? &COCKPIT_PANEL
                                : column.glyph == 'P' ? &COCKPIT_LONG_PANEL
                                : column.glyph == 'Q' ? &COCKPIT_4103_PANEL
                                : column.glyph == 'G' ? &GOLEM_PANEL
                                : column.glyph == 'H' ? &GOLEM_LONG_PANEL
                                                      : &SHORT_PANEL;
    if (column.score >= LABELS_MIN && column.glyph == 'L') {
        const LabelColumn longer = labelColumnNear(darkest, column, 'M');
        if (longer.score > column.score + 0.03) {
            column = longer;
            layout = &LONG_PANEL;
        }
    }
    // The figures need not be in the labels' ink. The MOLE's turret writes the
    // labels in orange, the mass in white, the resistance in green and the
    // instability in red - so a figure the labels' ink shows nothing of is
    // looked for in the other inks, the labels' own always first, so a white
    // panel reads as it would in its one ink.
    //
    // The other inks only about the panel, and only when asked for: turning
    // each into grey over a whole 5120x1440 screen costs a turret look 550 ms
    // before the face reader has even started.
    std::map<int, cv::Mat> otherInks;
    const cv::Rect panelArea = column.score < LABELS_TRY
        ? cv::Rect()
        : cv::Rect((int)std::lround(column.labels.x - 40 * column.scale), (int)std::lround(column.labels.y - 60 * column.scale),
                   (int)std::lround(300 * column.scale), (int)std::lround(220 * column.scale)) &
              cv::Rect(0, 0, darkest.cols, darkest.rows);
    auto inkImage = [&](int which) -> const cv::Mat& {
        if (which == ink) return darkest;
        auto it = otherInks.find(which);
        if (it == otherInks.end()) {
            cv::Mat full = cv::Mat::zeros(darkest.size(), CV_32F);
            if (panelArea.area() > 0) channelGrey(bgr(panelArea), which).copyTo(full(panelArea));
            it = otherInks.emplace(which, full).first;
        }
        return it->second;
    };
    // (a layout with no SCU place is not pinned: its scale is the labels' own)
    StageClock* pinClock = new StageClock("pin");
    bool pinned = column.score >= LABELS_MIN && layout->scuCx > 0 && pinPanelSize(darkest, column, *layout);
    if (!pinned && column.score >= LABELS_MIN && ink == 4 && layout->scuCx > 0) {
        pinned = pinPanelSize(darkest, column, *layout, &inkImage(1));
    }
    delete pinClock;
    panel.pinned = pinned;
    panel.resizing = knownScale <= 0 ||
                     (pinned ? std::abs(column.scale - knownScale) > knownScale * 0.025
                             : std::abs(searched - knownScale) > 1e-9);
    char note[160];
    std::snprintf(note, sizeof(note), "shape: labels %.2f at %d,%d x%.3f%s%s", column.score, column.labels.x,
                  column.labels.y, column.scale, pinned ? " pinned" : "", layout == &LONG_PANEL ? " long" : "");
    panel.note = note;
    const bool trial = column.score < LABELS_MIN;
    if (column.score < LABELS_TRY) return false;
    // Seen, whatever comes of the figures below
    panel.tryLabels = column.labels;
    panel.tryScale = column.scale;
    panel.tryGlyph = column.glyph;

    const double s = column.scale;
    const PanelFont& font = layout->font ? *layout->font : PROSPECTOR_FONT;
    // Whiteness finds the labels, but takes the waist out of a small 8: at
    // 1080 lines it read the savrilium's 365.81 as 365.01 in looks the
    // darkest channel had lost the labels in. Below 0.86 - numerals under ten
    // pixels - the figures are read in the darkest channel; LAMP by day at
    // 1440 lines stands at 0.93 and over, and reads in whiteness.
    const cv::Mat& rowInk = (ink == 5 && s < 0.86) ? inkImage(0) : darkest;
    const int left = column.labels.x + (int)std::lround(layout->valueDx * s);
    auto leftOf = [&](int r) { return left + (int)std::lround(layout->valueShear * r * s); };
    auto bottomOf = [&](int r) {
        return column.labels.y + (int)std::lround((layout->firstBottom + layout->rowPitch * r) * s);
    };
    auto readAnyInk = [&](const cv::Point& leftBottom, int format) {
        ShapeRow row = readShapeRow(rowInk, leftBottom, s, format, font);
        // The turret's figures: every ink, and the clearest reading kept, not the
        // first ink that reads at all: red over blue - where the turret's labels
        // are found - reads its red instability over red rock as ovals: 724.99
        // came back 724.09, the 9 a 0 by 0.006.
        if (!font.clustered) {
            // SCMINER_INKONLY for the bench: read in that one ink only
            static const int onlyInk = DEV_ENV("SCMINER_INKONLY") ? std::atoi(DEV_ENV("SCMINER_INKONLY")) : -1;
            for (int which : {0, 5, 1, 3, 2, 7}) {
                if (which == ink) continue;
                if (onlyInk >= 0 && which != onlyInk) continue;
                // dark on bright only for the instability, which is red: the
                // white figures turned over read a bright ground as figures
                if (which == 7 && format != 2) continue;
                ShapeRow other = readShapeRow(inkImage(which), leftBottom, s, format, font);
                if (!other.placed) continue;
                // ...by the least-matched glyph and the lead, not the mean: red
                // over blue is blurred on a recording, and read the Golem's 61.78
                // as 01.70 with a 1 at 0.74 and the rest at 0.8 to 0.93, where the
                // brightest channel had all four at 0.89 and better
                if (!row.placed || other.worst + other.lead > row.worst + row.lead) row = other;
            }
            return row;
        }
        if (row.placed && row.read) return row;
        // The other inks when the labels' own did not read sure. Under LAMP by
        // day the darkest channel finds the Prospector's labels at 0.81 to 0.90
        // but reads its figures at 0.60 to 0.78, below the floor. Whiteness (5)
        // is left out here: at 1080 lines it placed the savrilium's 365.81 as
        // 305.01 where no other ink placed anything.
        for (int which : {0, 4, 3, 2, 1}) {
            if (which == ink) continue;
            ShapeRow other = readShapeRow(inkImage(which), leftBottom, s, format, font);
            if (!other.placed) continue;
            // A figure placed in the labels' own ink stands, sure or not,
            // unless another ink's reading is sure AND clearer glyph for glyph:
            // whiteness read the savrilium's 365.81 as 365.01 with a lead of
            // its own where the darkest channel had it right without one, and
            // the looks that follow settle that
            if (row.placed && !(other.read && other.worst > row.worst + 0.03f)) continue;
            if (other.read) return other;
            if (!row.placed) row = other;
        }
        return row;
    };
    StageClock* rowsClock = new StageClock("rows");
    const ShapeRow mass = readAnyInk(cv::Point(leftOf(0), bottomOf(0)), 0);
    const std::function<const cv::Mat&(int)> panelInks = [&](int which) -> const cv::Mat& { return inkImage(which); };
    const ShapeRow res = readResistanceRow(bgr, rowInk, cv::Point(leftOf(1), bottomOf(1)), s, nullptr, font, &panelInks);
    const ShapeRow inst = readAnyInk(cv::Point(leftOf(2), bottomOf(2)), 2);
    delete rowsClock;

    panel.note += "; m [" + mass.trace + "] " + mass.ended + " r [" + res.trace + "] " + res.ended + " i [" +
                  inst.trace + "] " + inst.ended;
    const ShapeRow* rows[3] = {&mass, &res, &inst};
    for (int r = 0; r < 3; r++) {
        panel.figures[r].text = rows[r]->text;
        panel.figures[r].likeness = rows[r]->likeness;
        panel.figures[r].placed = rows[r]->placed;
    }
    const bool placed = mass.placed && res.placed && inst.placed;
    const bool sure = placed && mass.read && res.read && inst.read;
    // A column under its bar is a panel when what stands under it is: every
    // figure in its place and its format, and every numeral looking like one
    // of the font's - 0.80 and better, where a bright ground behind them (the
    // sun behind the figures) brings them to 0.55 to 0.70. Not "sure of every
    // numeral": whether one is an 8 or a 9 in a single look is what the
    // steadier settles over several, and asking it of one look throws away
    // looks at 0.66 to 0.68 whose numerals stand at 0.86 to 0.95. Anything
    // else is not a panel: nothing is learned from it, and no labels are
    // reported.
    static const float TRIAL_GLYPHS =
        DEV_ENV("SCMINER_TRIAL_GLYPHS") ? (float)std::atof(DEV_ENV("SCMINER_TRIAL_GLYPHS")) : 0.80f;
    const bool clean = placed && (std::min)({mass.worst, res.worst, inst.worst}) >= TRIAL_GLYPHS;
    if (trial && !sure && !clean) return false;
    // The size is learned from a look that was sure of its figures, or from
    // any placed look while none is known; labels found at a size where the
    // figures will not place three looks running mean the size is wrong.
    int& unplaced = mine.unplaced;
    panel.labels = column.labels;
    panel.labelScale = column.scale;
    panel.labelGlyph = column.glyph;
    if (!placed) {
        if (++unplaced >= 3) {
            knownScale = sureScale;
            unplaced = 0;
        }
        return false;
    }
    unplaced = 0;
    // The size follows the panel as it grows; only a look at a size that held
    // is taken as the size it has for sure
    knownScale = column.scale;
    if (sure && !panel.resizing) sureScale = column.scale;
    lastLabels = column.labels;

    // Found: every figure in its place and its format. Whether this one look
    // is sure of every numeral is the return value; the steadier can make
    // use of the look either way.
    panel.found = true;
    g_panelSpot.known = true;
    g_panelSpot.labels = column.labels;
    g_panelSpot.scale = column.scale;
    g_panelSpot.glyph = column.glyph;
    // the Golem's columns are found in an ink of their own (golemInk)
    g_panelSpot.ink = column.glyph == 'G' || column.glyph == 'H' ? golemInk() : ink;
    // a column read under its bar is followed from here like one found over it
    if (ink == 4 && trial) g_orangeLast = column;
    panel.stats.mass = faceWhole(mass.text);
    panel.stats.resistance = facePercent(res.text);
    panel.stats.instability = faceTwoPlaces(inst.text, true);
    // Asked against the mass and the instability, which are always white, in
    // the same face and on much the same ground: at 1080 lines a white 0 %
    // on the turquoise glow of an ice rock fell to 0.72 on its own and read
    // as green. Green over blue is 0.6, over black a third.
    // With the Golem's labels written out, the E of RESISTANCE: stands at the
    // start of the figure's box - amber, its brightest a ratio of 0.6 - and
    // makes a white 7 % look coloured, the laser's. There the box starts past
    // it.
    cv::Rect resBox = res.box;
    if (layout == &GOLEM_LONG_PANEL) {
        const int pastE = column.labels.x + (int)std::lround(118 * s);
        const int right = resBox.x + resBox.width;
        if (pastE > resBox.x && right - pastE >= 4) resBox = cv::Rect(pastE, resBox.y, right - pastE, resBox.height);
    }
    const float resWhite = strokeWhiteness(bgr, resBox);
    const float refWhite = (std::max)(strokeWhiteness(bgr, mass.box), strokeWhiteness(bgr, inst.box));
    panel.stats.resistanceAdjusted = resWhite < 0.80f && resWhite < refWhite - 0.12f;
    panel.box = cv::Rect(column.labels, cv::Point((std::max)({mass.box.x + mass.box.width, res.box.x + res.box.width,
                                                              inst.box.x + inst.box.width}),
                                                  bottomOf(2)));
    panel.headRule = column.labels.y;
    panel.bodyRule = bottomOf(2);
    panel.oreRow = cv::Rect(column.labels.x - (int)std::lround(3 * s), column.labels.y - (int)std::lround(30 * s),
                            (int)std::lround(215 * s), (int)std::lround(17 * s)) &
                   cv::Rect(0, 0, frame.cols, frame.rows);

    // (the Golem's volume stands where it is not known, and is not read)
    if (layout->scuLastCentre <= 0) return sure;
    StageClock scuClock("scu");
    // the volume is written in white on the MOLE too, beside orange labels
    const cv::Mat& scuInk = ink == 4 ? inkImage(0) : darkest;
    const std::function<const cv::Mat&(int)> scuOthers = [&](int which) -> const cv::Mat& { return inkImage(which); };
    auto volumeEndingAt = [&](double lastCentre, ShapeRow& found) -> float {
        return SCMiner::volumeEndingAt(scuInk, &scuOthers, column.labels, s, *layout, font, lastCentre, found);
    };
    // (SCMINER_SCU_PROBE: every shift tried, for measuring one)
    if (DEV_ENV("SCMINER_SCU_PROBE")) {
        std::cout << "PROBE mass " << panel.stats.mass << " glyph " << layout->labels << " scale " << s << ":";
        for (int tenth = -30; tenth <= 200; tenth += 5) {
            ShapeRow at;
            const float v = volumeEndingAt(layout->scuLastCentre - tenth / 10.0, at);
            if (v > 0) std::cout << " " << tenth / 10.0 << "=" << at.text << "/" << at.worst << "/" << at.lead;
        }
        std::cout << std::endl;
    }
    ShapeRow scu;
    const float read = volumeEndingAt(layout->scuLastCentre, scu);
    // ...and held against the mass: a volume no rock of this mass has is a
    // misreading, kept out
    const float volume = volumeOfMass(read, panel.stats.mass, false, false);
    if (volume > 0) {
        panel.stats.scu = volume;
        panel.note += " s [" + scu.trace + "]";
        return sure;
    }
    // ...or the mass is: read short, 34 for 3,413 kg, it fits no volume, and
    // given out with none beside it nothing held it (17 November 2026: 90
    // looks on view). The volume read there is kept as the panel shows it
    // for the view to hold the mass against (RockScans::LookCheck) - not in
    // the MOLE's pilot seat, where the place itself is off (below), and not
    // past the largest rock, which is thousandths read without their m.
    if (read > 0 && read <= RockScans::LARGEST_ROCK_SCU + 0.08f && layout != &COCKPIT_4103_PANEL) {
        panel.volumeShown = read;
        char shown[24];
        std::snprintf(shown, sizeof(shown), " s? %.2f [", read);
        panel.note += shown + scu.trace + "]";
    }
    // A volume read there that does not fit the mass is a misreading, and
    // in the MOLE's pilot seat it is the place that is off: on his 5,120 x
    // 1,440 screen the last numeral stood 176.0 to 178.6 right of the
    // labels' edge, where the 2,560 x 1,440 screenshots had it at 179.4, and
    // read there 14.98 came back with its 9 and 8 clear by 0.018. So the
    // places further left below are tried after it as well; the thousandths
    // are not - an m does not stand where a numeral was read.
    const bool misfit = read > 0;
    if (misfit && layout != &COCKPIT_4103_PANEL) return sure;
    // Under one SCU in thousandths, "364.01m SCU": the m stands between the
    // last numeral and SCU, so every numeral stands an m's width further
    // left. Taken only where the mass says it is a thousandth of an SCU.
    if (!misfit) {
        ShapeRow milli;
        const float thousandths = volumeEndingAt(layout->scuLastCentre - SHAPE_M_SHIFT, milli);
        const float small = volumeOfMass(thousandths, panel.stats.mass, true, false);
        if (small > 0) {
            panel.stats.scu = small;
            panel.note += " s m [" + milli.trace + "]";
            return sure;
        }
    }
    // Since 4.10.3 the Prospector's volume stood 2 to 5.5 further left than
    // this on a 5,120 x 1,440 screen (54.65 SCU, 16 November 2026). A little
    // further left is tried - never right, where a numeral too few reads as a
    // volume all the same (21.30 as 1.30).
    for (const double shift : {2.5, 5.0}) {
        ShapeRow moved;
        float v = volumeOfMass(volumeEndingAt(layout->scuLastCentre - shift, moved), panel.stats.mass, false, false);
        const bool inThousandths = v <= 0 && !misfit;
        if (inThousandths) {
            v = volumeOfMass(volumeEndingAt(layout->scuLastCentre - SHAPE_M_SHIFT - shift, moved), panel.stats.mass,
                             true, false);
        }
        if (v > 0) {
            panel.stats.scu = v;
            char at[24];
            std::snprintf(at, sizeof(at), " s%s -%.1f [", inThousandths ? " m" : "", shift);
            panel.note += at + moved.trace + "]";
            break;
        }
    }
    return sure;
}

}  // namespace

PanelSpot lastPanelSpot() {
    return g_panelSpot;
}

void setPanelSpot(const PanelSpot& spot) {
    g_panelSpot = spot;
}

void preferPanelInk(int ink) {
    // the Golem's amber column is found inside the orange pass
    g_homeInk = ink == 6 ? 4 : ink;
}

cv::Rect panelSpotWindow(const PanelSpot& spot, const cv::Size& frame) {
    if (!spot.known) return cv::Rect();
    const PanelShape& shape = shapeFor(spot.glyph);
    // The labels wander thirty pixels between one rock and the next in the
    // pilot seat, and further while the laser fires and the HUD sways: eighty
    // each way, at the panel's size
    const int room = (int)std::lround(80 * spot.scale);
    const int inset = (int)std::lround(SHAPE_LABEL_INSET * spot.scale);
    return cv::Rect(spot.labels.x - inset - room, spot.labels.y - inset - room,
                    (int)std::lround(shape.width * spot.scale) + 2 * room,
                    (int)std::lround(shape.height * spot.scale) + 2 * room) &
           cv::Rect(0, 0, frame.width, frame.height);
}

double glanceBar(const PanelSpot& spot) {
    if (!spot.known) return 2;
    // the column's own bar in its ink, less what the full look allows at the
    // spot (see tryAtSpot)
    return (spot.ink == 4 || spot.ink == 6 ? orangeBar(spot.glyph) : 0.70) - tryAtSpot();
}

double glanceAtPanelSpot(const PanelSpot& spot, const cv::Mat& window) {
    if (!spot.known || window.empty()) return -1;
    // (the Golem's column in the ink it has in this picture, whichever the
    // spot was kept with: a desktop can have changed between SDR and HDR)
    const int in = spot.glyph == 'G' || spot.glyph == 'H' ? golemInk() : spot.ink;
    const cv::Mat ink = channelGrey(asBgr(window), in);
    // one size, and the fine search's six per cent either way about it
    const LabelColumn column = findLabelColumnOf(ink, {spot.scale}, spot.glyph, nullptr);
    return column.score;
}

}  // namespace SCMiner
