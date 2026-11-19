// The seats' panels for the shape reader: where each HUD - the Prospector,
// the MOLE's pilot seat and turret, the Golem, the cockpits - sets its labels
// and figures (PanelLayout), the fonts of its numerals (PanelFont), and which
// layout a label column stands for. No reading here.

#include "ScanPanel.h"
#include "DevSwitch.h"
#include "PanelFive.h"
#include "MiningData.h"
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

constexpr int SHAPE_DIGIT_H = 11;
constexpr int SHAPE_ABOVE = 2;             // sky above a numeral in its shape
constexpr int SHAPE_ADVANCE = 9;           // numeral to numeral, centre to centre
constexpr int SHAPE_STOP_ADVANCE = 13;     // the same across a full stop
constexpr int SHAPE_PCT_ADVANCE = 11;      // last numeral to the per cent sign
constexpr int SHAPE_FIRST_CENTRE = 4;      // first glyph's centre, right of the figure's left edge
constexpr double SHAPE_SCU_LAST_CENTRE = 183.5;  // the volume's last numeral, right of the labels' edge

constexpr int SHAPE_SCU_BOTTOM = 128;      // ...and its bottom, below the MASS label's top

}  // namespace

namespace panel_detail {

const PanelFont PROSPECTOR_FONT{"0123456789%", SHAPE_DIGIT_H, SHAPE_ABOVE, SHAPE_ADVANCE, SHAPE_STOP_ADVANCE,
                                SHAPE_PCT_ADVANCE, SHAPE_FIRST_CENTRE, true};

}  // namespace panel_detail

namespace {

const PanelFont TURRET_FONT{"abcdefghijp", 11.0, 2.0, 8.8, 13.5, 11.3, 3.9, false};
// The Golem writes the turret's numerals, set four per cent tighter against
// its labels' size: measured off 233 glyphs in 26 frames
// (--turretharvest G 4)
const PanelFont GOLEM_FONT{"abcdefghijp", 10.8, 2.0, 8.45, 12.8, 10.9, 3.9, false};

}  // namespace

namespace panel_detail {

const PanelLayout SHORT_PANEL{'L', "short", SHAPE_VALUE_DX, SHAPE_ROW_PITCH, SHAPE_FIRST_BOTTOM, 21.0, 32.0,
                              true, 25.0, 125.5, 205.5, 122.5, SHAPE_SCU_LAST_CENTRE, SHAPE_SCU_BOTTOM};
const PanelLayout LONG_PANEL{'M', "long", 121.3, 26.05, 10.9, 56.0, 33.5,
                             false, 0.0, 0.0, 209.1, 128.1, 189.5, 133.6};
// The MOLE's turret: labels of their own (see SHAPE_TURRET_LABELS) at about 1.54
// of the size, figures in a font of their own. Its places were measured off
// the face reader's glyph boxes on 320 frames: the figures stand four units
// lower than the Prospector's (13 against 9) and each row starts 1.8 further
// left than the one above - 118.7, 116.5, 115.1 - the panel is slightly
// sheared. Its volume, in the same numerals under the EASY bar, ends 172.7
// right of the labels' edge and stands 129.8 below - off 305 of them.
const PanelLayout TURRET_PANEL{'T', "turret", 118.7, 24.7, 13.0, 21.0, 32.0,
                               true, 25.0, 125.5, 205.5, 122.5, 172.7, 129.8,
                               -1.8, &TURRET_FONT};
// ...and the same turret with the game's own labels written out (see
// SHAPE_TURRET_LONG_LABELS, 100 wide). Its places off the face reader's glyph
// boxes on 8 frames: the figures 115.8 right of the labels' edge and 2.2
// further left each row down, the rows 24.3 apart, the mass's bottom 10.9
// below the MASS label's top - two units higher than with the short labels,
// whose column shape is anchored a little differently. Not pinned: it writes
// COMPOSITION for COMP., and no place is known for it. Its volume ends 167.6
// right of the labels' edge and stands 125.5 below, off the same 8 frames.
const PanelLayout TURRET_LONG_PANEL{'W', "turret long", 115.8, 24.3, 10.9, 47.0, 32.0,
                                    false, 0.0, 0.0, 0.0, 0.0, 167.6, 125.5,
                                    -2.2, &TURRET_FONT};
// The Golem: amber labels of their own (see SHAPE_GOLEM_LABELS, 56 wide), the
// figures in the turret's numerals. Its places off the face reader's glyph
// boxes on 26 frames: the figures 114.5 right of the labels' edge in every
// row, the rows 24.5 apart, the mass's bottom 12.65 below the MASS label's
// top. Its size is not pinned - no SCU place is known - so its scale is the
// labels' own. Its HUD is drawn in the world and grows and shrinks with the
// view, from 1.15 to 1.8. Where its volume stands is not known: it is not
// read (0.0).
const PanelLayout GOLEM_PANEL{'G', "golem", 114.5, 24.5, 12.65, 25.0, 32.0,
                              false, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                              0.0, &GOLEM_FONT};
// ...and with the game's own labels written out (see SHAPE_GOLEM_LONG_LABELS,
// 112 wide). Its places measured against that column on 96 frames with white
// figures, the same way as for the short column: the figures 0.4 further
// left, the mass a unit higher, the rows 25.15 apart.
const PanelLayout GOLEM_LONG_PANEL{'H', "golem long", 114.1, 25.15, 11.7, 53.0, 32.0,
                                   false, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                                   0.0, &GOLEM_FONT};
// ...and its pilot seat: the short panel's places exactly, with narrow labels
// (see SHAPE_COCKPIT_LABELS). With the Prospector's column the search found
// the labels a row too high, 0.77, and read the ore's line as the mass.
const PanelLayout COCKPIT_PANEL{'K', "cockpit", SHAPE_VALUE_DX, SHAPE_ROW_PITCH, SHAPE_FIRST_BOTTOM, 21.0, 32.0,
                                true, 25.0, 125.5, 205.5, 122.5, SHAPE_SCU_LAST_CENTRE, SHAPE_SCU_BOTTOM};
// ...and the same seat with the game's own labels written out (see
// SHAPE_COCKPIT_LONG_LABELS, 76 wide). Measured on one snapshot with the
// panel at 0.937: the figures 107 px right of the labels' edge, the rows
// 23 px apart, the mass's bottom 9 px below the MASS label's top - 115.1,
// 24.7 and 9.7 at the size the shape was cut for. The figures are white and
// in the Prospector's numerals, as in the same seat with the short labels.
// Not pinned: it writes COMPOSITION for COMP., and no SCU place is known
// for it.
const PanelLayout COCKPIT_LONG_PANEL{'P', "cockpit long", 115.05, 24.73, 9.68, 38.0, 35.0,
                                     false, 0.0, 0.0, 0.0, 0.0, SHAPE_SCU_LAST_CENTRE, SHAPE_SCU_BOTTOM};
// ...and that seat since 4.10.3, its labels written larger (see
// SHAPE_COCKPIT_LABELS_4103, 78 wide). Its places measured against that
// column on three screenshots at 2,560 x 1,440: the figures 114.8 right of the
// labels' edge, the rows 25 apart, the mass's bottom 8.6 below the MASS
// label's top - from 7.3 to 9.6 as the canopy the HUD is drawn on tilts it.
// Its volume's last numeral stands 179.4 right of the labels' edge and 125.5
// below, four units left of the Prospector's. Not pinned, as above.
const PanelLayout COCKPIT_4103_PANEL{'Q', "cockpit 4.10.3", 114.8, 25.0, 8.6, 39.0, 35.0,
                                     false, 0.0, 0.0, 0.0, 0.0, 179.4, 125.5};

// ...and which of them a label column's shape stands for.
const PanelLayout& layoutOf(char glyph) {
    return glyph == 'T'   ? TURRET_PANEL
           : glyph == 'W' ? TURRET_LONG_PANEL
           : glyph == 'K' ? COCKPIT_PANEL
           : glyph == 'P' ? COCKPIT_LONG_PANEL
           : glyph == 'Q' ? COCKPIT_4103_PANEL
           : glyph == 'G' ? GOLEM_PANEL
           : glyph == 'H' ? GOLEM_LONG_PANEL
           : glyph == 'M' ? LONG_PANEL
                          : SHORT_PANEL;
}

}  // namespace panel_detail

}  // namespace SCMiner
