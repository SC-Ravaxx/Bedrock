// When the next look at a rock's panel comes - see Application::lookForRock.
#pragma once

#include "PanelFive.h"
#include "ScanPanel.h"

namespace SCMiner {

// A 5.0 panel whose labels stand sure and on which no rock was given: the
// game's zeros while its scan runs, or a rock the steadier holds for the look
// that agrees. The app's scan round ends with such a look, and the next round
// looks again at once. With a panel up a look came every 0.85 s in the
// median - the look 0.44 s of it, the signature's scan 0.17 s - and a rock's
// figures waited that long for their first look and as long again for the
// look that agrees (recording of 1 December 2026, Nyx I).
inline bool fivePanelWaits(const ScanPanel& panel) {
    // the column's score: a cockpit's or a turret row's false columns match
    // at 0.4 to 0.67, a panel at 0.9 and more
    static constexpr double SURE_COLUMN = 0.85;
    return panel.labelGlyph == FIVE_PANEL && panel.labels.x >= 0 && !panel.found && panel.confidence >= SURE_COLUMN;
}

// The glance at a 5.0 panel's last place asks for the full look at once
// from this score up: the column where a panel stands (fivePanelWaits)
inline constexpr double FIVE_GLANCE_BAR = 0.85;

// A look at a rock the 5.0 steadier holds (waiting) whose panel this look saw
// weakly - by colour under the sure bar or by the learned finder, whose labels
// the app then drops (RockFeed.cpp) - or with its column under the sure bar
// (reader round 22). Such a look waited for the rest of the scan round, a weak
// one 0.7 s from its start, or 1.5 s once the view's misses were four: on the
// yardstick's dense sets the app's schedule costs the 17 bright rocks 38 s
// over their looks back to back, the 64 dark ones 7 s (sched22.py of the
// round). The next look now comes at once, as after a held look whose labels
// stood sure (fivePanelWaits), within the same twelve quick looks - only while
// no rock is on view: a weak look is a miss of the view, and quicker misses
// would take a rock on view off sooner than its eight (RockViewHold). With the
// app's forgetting: bright rocks 87 -> 79 s, dark 87 -> 86 s, none later.
inline bool fiveHeldLookAgain(const ScanPanel& panel, const FiveLook& look, bool waiting, bool rockOnView) {
    return waiting && !rockOnView && panel.labelGlyph == FIVE_PANEL && look.seen && !panel.found;
}

// The view goes back at its eighth miss (RockViewHold) with what was read of
// the rock (rockGone), and each miss after it cleared the 5.0 steadier's sums
// again until a look read a rock - a look that saw the panel weakly too (by
// colour under the sure bar, by the learned finder: its labels dropped, a
// miss of the view), so a new rock's clean looks were wiped by a weak one
// between them, and the MOLE turret's looks by colour never came to two. Past
// the eighth such a look now leaves the steadier its sums; a look without any
// panel clears them, and the eighth itself clears them whatever the look. On
// the 13 truth sets (reader round 22, the bench playing the app:
// SCMINER_BENCH_APP_MISSES=4 against =1) 181 sightings of 204 against 175,
// bright 40 of 51 against 34, none later or lost, no new wrong value or flip;
// dark and mixed unchanged.
inline bool fiveKeptOverMiss(const ScanPanel& panel, const FiveLook& look, int misses) {
    return misses > RockViewHold::MISSES && panel.labelGlyph == FIVE_PANEL && look.seen;
}

// ...by the look as the 5.0 steadier took it (reader round 22b): a look the
// reader saw the panel on that the steadier took as no look - the learned
// finder's look it does not read, one seen by a look before's mass only -
// clears the sums as a look without any panel. Kept over the miss, such a
// look's sums held a misread instability on the hold-out of reader round 22
// (111830: a bright rock never given). On the 13 truth sets (the bench:
// SCMINER_BENCH_APP_MISSES=5 against =1) 180 sightings of 204 against 175,
// bright 39 of 51 against 34, none later or lost, no new wrong value or
// flip; one bright sighting fewer than with such looks kept (=4: d232327
// 02_1051, a MOLE turret's rock between the learned finder's looks).
inline bool fiveKeptOverMiss(const ScanPanel& panel, const FiveSteadier& five, int misses) {
    return fiveKeptOverMiss(panel, five.lastLook(), misses);
}

// ...and one the steadier took as no look keeps them too where its sums hold
// no two line readings of a figure one numeral apart (reader round 23): such
// a contrary - 8.99 beside 8.39, the hold-out's 429 kg rock of reader round
// 22 - holds the next look's rock on for good, sums read alike do not. The
// MOLE turret's 1051 kg rock between the learned finder's looks (232327, the
// dense set) comes to view again.
inline bool fiveKeptOverMissAgreeing(const ScanPanel& panel, const FiveSteadier& five, int misses) {
    return fiveKeptOverMiss(panel, five, misses) ||
           (misses > RockViewHold::MISSES && panel.labelGlyph == FIVE_PANEL && !five.linesOneNumeralApart());
}

// The place of a look's 5.0 panel whose labels stood sure, for the glance;
// not known for any other look
inline FiveSpot fiveSpotOf(const ScanPanel& panel) {
    FiveSpot spot;
    if (panel.labelGlyph != FIVE_PANEL || panel.labels.x < 0 || panel.confidence < FIVE_GLANCE_BAR ||
        panel.labelScale <= 0) {
        return spot;
    }
    spot.known = true;
    spot.labels = panel.labels;
    spot.scale = panel.labelScale;
    return spot;
}

}  // namespace SCMiner
