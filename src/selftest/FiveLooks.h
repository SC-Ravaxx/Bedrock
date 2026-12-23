// The 5.0 checks' made-up looks (FiveTallyChecks.cpp, FiveAsMinedChecks.cpp): a look whose rows by label read the
// three figures, the rock as those checks print it, and the tolerance its figures are compared with.
#pragma once

#include "FiveTally.h"
#include "MiningAdvice.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace selftest_detail {

// the certainty the checks give a line read they take as sure
constexpr float SURE = 0.98f;

// A look whose rows by label read the three figures at `certainty` - one read a row -, or where `twice` with the
// tighter cuts the same: two. A row whose text is empty is left unread.
inline SCMiner::FiveReads fiveLook(const std::string& mass, const std::string& res, const std::string& inst,
                                   bool twice = false, float certainty = SURE) {
    SCMiner::FiveReads look;
    look.seen = true;
    const std::string* texts[3] = {&mass, &res, &inst};
    for (int k = 0; k < 3; k++) {
        if (texts[k]->empty()) continue;
        look.rows[k].label = {*texts[k], certainty};
        if (twice) look.rows[k].twice = look.rows[k].label;
    }
    return look;
}

// a rock as the 5.0 checks print it: mass / resistance with its modifier / instability with its modifier / volume
inline std::string rockShown(const SCMiner::RockStats& r) {
    char text[120];
    std::snprintf(text, sizeof(text), "%.0f / %+.0f%% %.0f%% / %+.0f%% %.2f / %.2f SCU", r.mass, r.resistanceDelta,
                  r.resistance, r.instabilityDelta, r.instability, r.scu);
    return text;
}

// a figure as the panel prints it, to its two places
inline bool about(double a, double b) {
    return std::fabs(a - b) < 0.005;
}

}  // namespace selftest_detail
