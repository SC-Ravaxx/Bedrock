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

// The 5.0 steadier let go as the bench lets it go (reader round 22). The view
// goes back after eight looks without the panel, counted since the last look
// that read a rock (RockViewHold), and from then on, until a rock was given,
// each look without the panel cleared the steadier with the view (rockGone):
// a new rock lost what its looks had summed whenever one look between them
// missed its panel or saw it only weakly (by colour under the sure bar, by the
// learned finder: such a look's labels are dropped). The bench has let a rock
// go only after eight looks in a row without the panel since 17 November
// (DevTools.cpp, sequence mode), and every gate of the reader was measured so.
// A look counts as the bench counts it: one with the panel's labels (a weak
// look's are kept where it gave a rock, or where the ink's column stood
// elsewhere) or one that gave a rock starts the count again.
struct FiveUnseen {
    int looks = 0;   // looks in a row without the panel
    void look(bool labels, bool gave) { looks = labels || gave ? 0 : looks + 1; }
    // ...and the steadier's rock goes with the view only from the eighth
    bool letsGo() const { return looks >= 8; }
};

}  // namespace SCMiner
