// PanelSteadier: the 4.10 readings of one rock held over its looks, each
// figure taken once the looks agree on it. No reading of the picture.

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

// ---------------------------------------------------------------------------

void PanelSteadier::clear() {
    for (Figure& f : figures_) f = Figure();
    scus_.clear();
    ores_.clear();
    looks_ = 0;
    pinnedLooks_ = 0;
}


bool PanelSteadier::add(const ScanPanel& look, RockStats& rock) {
    // How sure one look has to be of a numeral to say the rock has changed,
    // how much an older look still counts, and how far ahead of the next
    // likeliest numeral the sums have to be. Leads between a 0 and an 8 in
    // one look run from nothing to 0.05; between numerals that do not look
    // alike they are 0.1 and more. With the numerals of one half of a test
    // run read against the other, at 0.01 no figure is given out wrong; at
    // 0.005 four are.
    static const float CHANGED = DEV_ENV("SCMINER_CHANGED") ? (float)std::atof(DEV_ENV("SCMINER_CHANGED")) : 0.06f;
    static const float FADE = DEV_ENV("SCMINER_FADE") ? (float)std::atof(DEV_ENV("SCMINER_FADE")) : 0.75f;
    static const float SETTLED = DEV_ENV("SCMINER_SETTLED") ? (float)std::atof(DEV_ENV("SCMINER_SETTLED")) : 0.01f;
    // for the bench: how many looks in a row a new size needs when COMP. and
    // SCU did not pin it (see below)
    static const int SIZELOOKS = DEV_ENV("SCMINER_SIZELOOKS") ? std::atoi(DEV_ENV("SCMINER_SIZELOOKS")) : 5;

    // The panel grows into place when it comes up, and an eight read at the
    // wrong size is a zero: an ice rock's panel can sit at 0.93 of its size
    // for three seconds and read 7148 as 7140 all that time. So a look at a
    // size other than the one the figures last settled at is left out until
    // five in a row find the new one. Four per cent either way is the same
    // size: the size a single look finds wanders by two, and a panel growing
    // in can be seven short.
    //
    // Except a look whose size COMP. and SCU pinned. The whole mining HUD
    // sways with the camera - from 1.02 to 1.20 while the laser fires - and
    // can come back from a firing run at 1.03 where it had settled at 1.13;
    // waiting out five looks there leaves rocks unread. Those looks are nearly
    // all pinned and the growing panel's are not: believing every size
    // outright shows 7140 for nine frames at 1080 lines.
    if (!look.found) return false;
    // What counts as the same size. The pilot seat's written-out labels, the
    // ones before 4.10.3 and the larger ones since, give
    // their size to four per cent either way from one look to the next -
    // 0.92 to 1.00 over a rock that did not move - and nothing pins it: no
    // SCU place is known for them. At four per cent, the rock after one that
    // settled at 0.998 waited five looks at 0.94 - seven seconds. For them
    // eight per cent is the same size; for every other column, four.
    const double same = look.labelGlyph == 'P' || look.labelGlyph == 'Q' ? 0.08 : 0.04;
    // ...and a size a quarter or more away is another HUD altogether - the
    // MOLE's turret's panel at 1.54 after its pilot seat's at 0.93 - not the
    // panel growing in or the HUD swaying: five looks there would keep the
    // turret's first rock off the view for three seconds and more
    if (settledScale_ > 0 && std::abs(look.labelScale - settledScale_) > settledScale_ * 0.25) {
        settledScale_ = look.labelScale;
    }
    if (settledScale_ > 0 && std::abs(look.labelScale - settledScale_) > settledScale_ * same && !look.pinned) {
        if (offScale_ > 0 && std::abs(look.labelScale - offScale_) <= offScale_ * same) {
            offLooks_++;
        } else {
            offScale_ = look.labelScale;
            offLooks_ = 1;
        }
        if (offLooks_ < SIZELOOKS) return false;
        settledScale_ = look.labelScale;
    }
    if (look.pinned) settledScale_ = look.labelScale;
    offLooks_ = 0;
    auto shapeOf = [](const PanelFigure& f, bool coloured) {
        std::string shape;
        for (char c : f.text) shape += (c >= '0' && c <= '9') ? 'D' : c;
        return shape + (coloured ? "c" : "");
    };
    auto best = [](const std::array<float, 10>& v, float& lead) {
        int top = 0;
        for (int d = 1; d < 10; d++) {
            if (v[d] > v[top]) top = d;
        }
        float second = -1e9f;
        for (int d = 0; d < 10; d++) {
            if (d != top && v[d] > second) second = v[d];
        }
        lead = v[top] - second;
        return top;
    };

    // Is this another rock? A figure of another shape, or a numeral this look
    // is sure of that the sums are sure is something else.
    // ...and looks at two sizes are not summed: the panel was still growing
    bool another = looks_ == 0 || std::abs(look.labelScale - stateScale_) > stateScale_ * same;
    for (int r = 0; r < 3 && !another; r++) {
        const PanelFigure& f = look.figures[r];
        const Figure& was = figures_[r];
        if (shapeOf(f, r == 1 && look.stats.resistanceAdjusted) != was.shape ||
            f.likeness.size() != was.sums.size()) {
            another = true;
            break;
        }
        for (size_t g = 0; g < f.likeness.size(); g++) {
            float nowLead = 0, thenLead = 0;
            const int now = best(f.likeness[g], nowLead);
            const int then = best(was.sums[g], thenLead);
            if (now != then && nowLead >= CHANGED && thenLead >= CHANGED * FADE) {
                another = true;
                break;
            }
        }
    }
    if (another) {
        clear();
        stateScale_ = look.labelScale;
    }

    if (look.pinned) pinnedLooks_++;
    for (int r = 0; r < 3; r++) {
        const PanelFigure& f = look.figures[r];
        Figure& fig = figures_[r];
        fig.shape = shapeOf(f, r == 1 && look.stats.resistanceAdjusted);
        fig.text = f.text;
        if (fig.sums.size() != f.likeness.size()) fig.sums.assign(f.likeness.size(), std::array<float, 10>{});
        for (size_t g = 0; g < f.likeness.size(); g++) {
            for (int d = 0; d < 10; d++) fig.sums[g][d] = fig.sums[g][d] * FADE + f.likeness[g][d];
        }
        fig.looks++;
    }
    looks_++;
    if (look.stats.scu > 0) scus_.push_back(look.stats.scu);
    if (!look.stats.ore.empty()) ores_.push_back(look.stats.ore);
    while (scus_.size() > 5) scus_.pop_front();
    while (ores_.size() > 5) ores_.pop_front();

    // Settled when every numeral is clear of the next likeliest - and never
    // on one look alone: when a scan comes up the figures count up from
    // nought, and a single look at 40 on its way to 31949 is sure of its 40
    // A look whose place COMP. and SCU confirmed may settle on its own; one
    // they could not - a blurred look in the middle of turning to the next
    // rock, labels found twenty pixels off - needs a second look to agree
    static const int LEAST_LOOKS = DEV_ENV("SCMINER_MINLOOKS") ? std::atoi(DEV_ENV("SCMINER_MINLOOKS")) : 1;
    if (looks_ < LEAST_LOOKS || (pinnedLooks_ == 0 && looks_ < 2)) return false;
    std::string texts[3];
    for (int r = 0; r < 3; r++) {
        const Figure& fig = figures_[r];
        size_t g = 0;
        for (char c : fig.text) {
            if (c < '0' || c > '9') {
                texts[r] += c;
                continue;
            }
            if (g >= fig.sums.size()) return false;
            float lead = 0;
            const int d = best(fig.sums[g++], lead);
            // Twice the lead while no look of this rock was pinned, on a HUD
            // whose COMP. and SCU can pin one: the Prospector's panel grows
            // in unpinned, and at 1080 lines the ICE rock's 7148 read 7140 in
            // two such looks, with a lead of 0.006 each - enough between them.
            // The pinned look that followed read the 8 at 0.013.
            // The turret's and the Golem's panels are never pinned; their
            // numerals, named by weighted shapes, lead by 0.03 and more.
            const bool pinnable = look.labelGlyph == 'L' || look.labelGlyph == 'M' || look.labelGlyph == 'K';
            if (lead < (pinnable && pinnedLooks_ == 0 ? 2 * SETTLED : SETTLED)) return false;
            texts[r] += (char)('0' + d);
        }
    }
    const float mass = faceWhole(texts[0]);
    const float res = facePercent(texts[1]);
    const float inst = faceTwoPlaces(texts[2], true);
    if (mass < 1 || res < 0 || inst < 0) return false;
    settledScale_ = look.labelScale;
    rock = RockStats();
    rock.mass = mass;
    rock.resistance = res;
    rock.instability = inst;
    rock.resistanceAdjusted = look.stats.resistanceAdjusted;
    if (!scus_.empty()) {
        std::vector<float> v(scus_.begin(), scus_.end());
        std::sort(v.begin(), v.end());
        rock.scu = v[v.size() / 2];
    }
    std::map<std::string, int> votes;
    for (const std::string& o : ores_) votes[o]++;
    int most = 0;
    for (const auto& v : votes) {
        if (v.second > most) {
            most = v.second;
            rock.ore = v.first;
        }
    }
    return true;
}

}  // namespace SCMiner
