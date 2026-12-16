// The self-test of the 5.0 panel's figures as mined (FiveAsMined.h; the spec: simple_replay.py's as_mined()), with
// made-up gives and looks: what passes as it is, what a give without a modifier is answered with and what confirms
// it, the read that stands in before a give carried a modifier, and what drops the kept figures.
#include "SelfTestSupport.h"

#include "FiveAsMined.h"
#include "MiningAdvice.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace selftest_detail {

namespace {

using SCMiner::FiveAsMined;
using SCMiner::FiveReads;
using SCMiner::FiveTally;
using SCMiner::RockStats;

// a give as the tally makes it; a modifier of 0 = none, a volume of 0 = none
RockStats give(int mass, int res, int resModifier, double inst, int instModifier, double scu = 0) {
    RockStats r;
    r.deltasRead = true;
    r.mass = (float)mass;
    r.resistance = (float)res;
    r.instability = (float)inst;
    r.scu = (float)scu;
    r.resistanceDelta = (float)resModifier;
    r.instabilityDelta = (float)instModifier;
    r.resistanceAdjusted = resModifier != 0;
    return r;
}

// what leaves the unit for a give on a look that reads nothing more
RockStats passed(FiveAsMined& mined, RockStats rock) {
    mined.add(FiveReads(), true, rock);
    return rock;
}

// a look whose rows by label read the three figures, sure - one read a row -, or with the tighter cuts the same: two
FiveReads looked(const std::string& mass, const std::string& res, const std::string& inst, bool twice = false) {
    FiveReads look;
    look.seen = true;
    const std::string* texts[3] = {&mass, &res, &inst};
    for (int k = 0; k < 3; k++) {
        look.rows[k].label = {*texts[k], 0.98f};
        if (twice) look.rows[k].twice = look.rows[k].label;
    }
    return look;
}

// one look through the tally and then the unit, as the bench and the app take it
bool through(FiveTally& tally, FiveAsMined& mined, const FiveReads& look, RockStats& rock) {
    const bool given = tally.add(look, rock);
    mined.add(look, given, rock);
    return given;
}

bool is(const RockStats& r, int mass, int res, int resModifier, double inst, int instModifier, double scu = 0) {
    return r.mass == mass && r.resistance == res && r.resistanceDelta == resModifier &&
           std::fabs((double)r.instability - inst) < 0.005 && r.instabilityDelta == instModifier &&
           r.resistanceAdjusted == (resModifier != 0) && std::fabs((double)r.scu - scu) < 0.005;
}

std::string shown(const RockStats& r) {
    char text[120];
    std::snprintf(text, sizeof(text), "%.0f / %+.0f%% %.0f%% / %+.0f%% %.2f / %.2f SCU", r.mass, r.resistanceDelta,
                  r.resistance, r.instabilityDelta, r.instability, r.scu);
    return text;
}

}  // namespace

void checkFiveAsMined(bool& allPassed) {
    // The rock of these checks (recording 224632, 07_1200): 1200 kg, +25% 58% / +35% 143.61 on one look, then
    // 46% / 106.38 for eight seconds
    [&] {
        FiveAsMined mined;
        const RockStats a = passed(mined, give(1200, 58, 25, 143.61, 35, 13.03));
        const RockStats b = passed(mined, give(1200, 58, 24, 143.61, 35));
        allPassed &= check(is(a, 1200, 58, 25, 143.61, 35, 13.03) && is(b, 1200, 58, 24, 143.61, 35),
                           "5.0 figures as mined: a give with a modifier passes as it is (got " + shown(a) + "; " +
                               shown(b) + ")");
    }();
    [&] {
        FiveAsMined mined;
        passed(mined, give(1200, 58, 25, 143.61, 35, 13.03));
        const RockStats plain = passed(mined, give(1200, 46, 0, 106.38, 0));
        const RockStats own = passed(mined, give(1200, 46, 0, 106.38, 0, 13.05));
        const RockStats bare = passed(mined, give(1200, 58, 0, 143.61, 0));
        allPassed &= check(is(plain, 1200, 58, 25, 143.61, 35, 13.03) && is(own, 1200, 58, 25, 143.61, 35, 13.05) &&
                               is(bare, 1200, 58, 25, 143.61, 35, 13.03),
                           "5.0 figures as mined: a give without a modifier, of the kept mass, whose figures are the "
                           "kept ones / (1 + modifier) or the kept ones is given the kept figures and modifiers, with "
                           "the kept volume where it has none (got " + shown(plain) + "; " + shown(own) + "; " +
                               shown(bare) + ")");
    }();
    [&] {
        // 118.09 / (1 - 0.34) is 178.92 and 100 / 1.24 is 80.65: only the modifier one further from 0 fits 181.69
        // (181.68) and 79 (80.00); two further (-33 read) fits nothing
        FiveAsMined cut, wide, beyond;
        passed(cut, give(1692, 58, 24, 118.09, -34));
        const RockStats a = passed(cut, give(1692, 46, 0, 181.69, 0));
        passed(wide, give(1692, 100, 24, 118.09, -34));
        const RockStats b = passed(wide, give(1692, 79, 0, 181.69, 0));
        passed(beyond, give(1692, 58, 24, 118.09, -33));
        const RockStats c = passed(beyond, give(1692, 46, 0, 181.69, 0));
        allPassed &= check(is(a, 1692, 58, 24, 118.09, -34) && is(b, 1692, 100, 24, 118.09, -34) &&
                               is(c, 1692, 46, 0, 181.69, 0),
                           "5.0 figures as mined: the game's +24 for +25 and -34 for -35 still confirm - the modifier "
                           "as read or one further from 0, no more (got " + shown(a) + "; " + shown(b) + "; " +
                               shown(c) + ")");
    }();
    [&] {
        FiveAsMined mined;
        passed(mined, give(1200, 58, 25, 143.61, 35));
        const RockStats res = passed(mined, give(1200, 50, 0, 106.38, 0));
        const RockStats inst = passed(mined, give(1200, 46, 0, 106.45, 0, 13.03));
        allPassed &= check(is(res, 1200, 50, 0, 106.38, 0) && is(inst, 1200, 46, 0, 106.45, 0, 13.03),
                           "5.0 figures as mined: a give without a modifier whose resistance or instability does "
                           "not fit the kept ones passes as it is (got " + shown(res) + "; " + shown(inst) + ")");
    }();
    [&] {
        FiveAsMined mined, cleared;
        passed(mined, give(1200, 58, 25, 143.61, 35));
        const RockStats other = passed(mined, give(1202, 46, 0, 106.38, 0));
        const RockStats back = passed(mined, give(1200, 46, 0, 106.38, 0));
        passed(cleared, give(1200, 58, 25, 143.61, 35));
        cleared.clear();
        const RockStats after = passed(cleared, give(1200, 46, 0, 106.38, 0));
        allPassed &= check(is(other, 1202, 46, 0, 106.38, 0) && is(back, 1200, 46, 0, 106.38, 0) &&
                               is(after, 1200, 46, 0, 106.38, 0),
                           "5.0 figures as mined: a give of another mass drops what was kept, and so does the reader "
                           "starting over (got " + shown(other) + ", then " + shown(back) + "; " + shown(after) + ")");
    }();
    [&] {
        // one read a row gives nothing in the tally (it needs two); the plain figures read twice are then given
        FiveTally tally, tallyTwo, tallyOther;
        FiveAsMined mined, minedTwo, minedOther;
        RockStats first, a, b, c;
        const bool early = through(tally, mined, looked("1200", "+25% 58%", "+35% 143.61"), first);
        const bool stoodIn = through(tally, mined, looked("1200", "46%", "106.38", true), a);
        // ...a look whose resistance reads two values is no such read...
        FiveReads twoValues = looked("1200", "+25% 58%", "+35% 143.61");
        twoValues.rows[FiveReads::RES].line = {"+25% 56%", 0.98f};
        through(tallyTwo, minedTwo, twoValues, first);
        through(tallyTwo, minedTwo, looked("1200", "46%", "106.38", true), b);
        // ...and a read of another mass stands in for its own rock only
        through(tallyOther, minedOther, looked("1202", "+25% 58%", "+35% 143.61"), first);
        through(tallyOther, minedOther, looked("1200", "46%", "106.38", true), c);
        allPassed &= check(!early && stoodIn && is(a, 1200, 58, 25, 143.61, 35) && is(b, 1200, 46, 0, 106.38, 0) &&
                               is(c, 1200, 46, 0, 106.38, 0),
                           "5.0 figures as mined: ONE look that reads one value a row with a modifier stands in "
                           "before any give carried one - not a look with two values in a row, not one of another "
                           "mass (got " + shown(a) + "; " + shown(b) + "; " + shown(c) + ")");
    }();
    [&] {
        FiveTally tally;
        FiveAsMined mined;
        RockStats a, b;
        const bool atOnce = through(tally, mined, looked("815", "61%", "51.30", true), a);
        const bool again = through(tally, mined, looked("815", "61%", "51.30", true), b);
        allPassed &= check(atOnce && is(a, 815, 61, 0, 51.30, 0) && again && is(b, 815, 61, 0, 51.30, 0),
                           "5.0 figures as mined: a rock whose panel never prints a modifier is given plain at once "
                           "(got " + shown(a) + ", then " + shown(b) + ")");
    }();
    [&] {
        // 46 x 1.25 is 57.5 and 106.38 x 1.35 is 143.61: the look is given what was READ, 57 and 143.59
        FiveAsMined mined;
        passed(mined, give(1200, 57, 25, 143.59, 35));
        const RockStats a = passed(mined, give(1200, 46, 0, 106.38, 0));
        allPassed &= check(is(a, 1200, 57, 25, 143.59, 35),
                           "5.0 figures as mined: nothing computed is given - the arithmetic confirms, the look "
                           "leaves with the figures read from the panel (got " + shown(a) + ")");
    }();
}

}  // namespace selftest_detail
