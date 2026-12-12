// The self-test of the plain tally that decides a 5.0 panel's figures (FiveTally.h; the spec: simple_replay.py's
// tally()), with made-up looks: what a read is, when a row is settled and the rock given, the modifiers and the
// volume that come with it, the three restarts, and the log line written from the reads the tally takes.
#include "SelfTestSupport.h"

#include "FiveTally.h"
#include "MiningAdvice.h"
#include "PanelFive.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace selftest_detail {

namespace {

using SCMiner::FiveReads;
using SCMiner::FiveTally;
using SCMiner::RockStats;

constexpr float SURE = 0.98f;

// a look whose rows by label read the three figures, sure
FiveReads looked(const std::string& mass, const std::string& res, const std::string& inst, float certainty = SURE) {
    FiveReads look;
    look.seen = true;
    look.rows[FiveReads::MASS].label = {mass, certainty};
    look.rows[FiveReads::RES].label = {res, certainty};
    look.rows[FiveReads::INST].label = {inst, certainty};
    return look;
}

// ...and the tighter cuts the same: two reads a row
FiveReads lookedTwice(const std::string& mass, const std::string& res, const std::string& inst,
                      float certainty = SURE) {
    FiveReads look = looked(mass, res, inst, certainty);
    for (int k = 0; k < 3; k++) look.rows[k].twice = look.rows[k].label;
    return look;
}

bool about(float a, double b) {
    return std::fabs((double)a - b) < 0.005;
}

std::string shown(bool given, const RockStats& r) {
    if (!given) return "nothing";
    char text[120];
    std::snprintf(text, sizeof(text), "%.0f / %+.0f%% %.0f%% / %+.0f%% %.2f / %.2f SCU", r.mass, r.resistanceDelta,
                  r.resistance, r.instabilityDelta, r.instability, r.scu);
    return text;
}

// the rock of the looks below, as its rows read: 2322 kg, +25% 88%, -35% 107.82, 15.46 SCU
const char* const ROCK_MASS = "2322";
const char* const ROCK_RES = "+25% 88%";
const char* const ROCK_INST = "-35% 107.82";

bool isRock(bool given, const RockStats& r) {
    return given && r.mass == 2322 && r.resistance == 88 && about(r.instability, 107.82);
}

}  // namespace

void checkFiveTally(bool& allPassed) {
    // What settles a row and gives the rock
    [&] {
        FiveTally oneLook, twoLooks;
        RockStats a, b, c;
        const bool atOnce = oneLook.add(lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST), a);
        allPassed &= check(isRock(atOnce, a) && a.resistanceDelta == 25 && a.instabilityDelta == -35 && a.deltasRead &&
                               a.resistanceAdjusted && a.scu == 0,
                           "5.0 tally: two cuts of each row reading alike give the rock on that look (got " +
                               shown(atOnce, a) + ")");
        const bool first = twoLooks.add(looked(ROCK_MASS, ROCK_RES, ROCK_INST), b);
        const bool second = twoLooks.add(looked(ROCK_MASS, ROCK_RES, ROCK_INST), c);
        allPassed &= check(!first && isRock(second, c),
                           "5.0 tally: one read a row gives nothing, the same on the next look gives the rock (got " +
                               shown(first, b) + ", then " + shown(second, c) + ")");
    }();
    [&] {
        // 2322 twice beside 2822 once holds the mass (3 x 1 > 2); with two reads more it leads threefold
        FiveTally tally;
        RockStats a, b;
        FiveReads contrary = lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST);
        contrary.rows[FiveReads::MASS].line = {"2822", SURE};
        const bool held = tally.add(contrary, a);
        const bool given = tally.add(lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST), b);
        allPassed &= check(!held && isRock(given, b),
                           "5.0 tally: a runner-up above a third of the leader's reads holds the rock, at a third "
                           "it is given (got " + shown(held, a) + ", then " + shown(given, b) + ")");
    }();
    [&] {
        FiveTally tally;
        RockStats r;
        bool given = false;
        for (int look = 0; look < 3; look++) given = tally.add(lookedTwice("207", "0%", "0.00"), r) || given;
        allPassed &= check(!given, "5.0 tally: the game's placeholder, 0 % and 0.00, is never given (got " +
                                       shown(given, r) + ")");
    }();
    // What a read is
    [&] {
        FiveTally tally;
        RockStats a, b, c;
        const bool glued = tally.add(lookedTwice("283.", "+2558%", "+35%3861.92"), a);
        const bool once = tally.add(looked("283", "58%", "61.92"), b);
        const bool again = tally.add(looked("283", "58%", "61.92"), c);
        const bool read = again && c.mass == 283 && c.resistance == 58 && about(c.instability, 61.92);
        allPassed &= check(!glued && !once && read,
                           "5.0 tally: '283.', '+2558%' and '+35%3861.92' are no reads (got " + shown(glued, a) + ", " +
                               shown(once, b) + ", then " + shown(again, c) + ")");
    }();
    [&] {
        auto glyphs = [](FiveReads look, const char* mass) {
            const char* texts[3] = {mass, "88%", "107.82"};
            for (int k = 0; k < 3; k++) {
                look.rows[k].seen = look.rows[k].whole = true;
                look.rows[k].text = texts[k];
            }
            return look;
        };
        FiveReads none;
        none.seen = true;
        FiveTally beside, alone, another;
        RockStats a, b, c, d;
        const bool both = beside.add(glyphs(looked(ROCK_MASS, ROCK_RES, ROCK_INST), "2322"), a);
        const bool glyphsOnly = alone.add(glyphs(none, "2322"), b);
        const bool afterGlyphs = alone.add(looked(ROCK_MASS, ROCK_RES, ROCK_INST), c);
        const bool other = another.add(glyphs(looked(ROCK_MASS, ROCK_RES, ROCK_INST), "2822"), d);
        allPassed &= check(isRock(both, a) && !glyphsOnly && !afterGlyphs && !other,
                           "5.0 tally: the glyph reader's value counts beside a line read of it, never alone or "
                           "beside another (got " + shown(both, a) + "; " + shown(glyphsOnly, b) + ", " +
                               shown(afterGlyphs, c) + "; " + shown(other, d) + ")");
    }();
    [&] {
        // (the log prints a certainty to four places: 0.89996 is its 0.9000)
        FiveTally atBar, under;
        RockStats a, b;
        const bool counted = atBar.add(lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST, 0.89996f), a);
        const bool left = under.add(lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST, 0.8999f), b);
        allPassed &= check(isRock(counted, a) && !left,
                           "5.0 tally: a line read counts from the certainty the log prints as 0.9000 (got " +
                               shown(counted, a) + ", " + shown(left, b) + ")");
    }();
    // The modifiers and the volume come with the rock
    [&] {
        FiveTally tally, plain;
        RockStats a, b, c;
        FiveReads look = lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST);
        look.rows[FiveReads::RES].line = {"88%", SURE};
        look.rows[FiveReads::RES].twice = {"+24% 88%", SURE};
        const bool first = tally.add(look, a);
        const bool second = tally.add(lookedTwice(ROCK_MASS, "+24% 88%", ROCK_INST), b);
        const bool bare = plain.add(lookedTwice(ROCK_MASS, "88%", ROCK_INST), c);
        const bool most = isRock(first, a) && a.resistanceDelta == 25 && isRock(second, b) && b.resistanceDelta == 24 &&
                          b.instabilityDelta == -35;
        const bool none = isRock(bare, c) && c.resistanceDelta == 0 && !c.resistanceAdjusted && c.deltasRead &&
                          c.instabilityDelta == -35;
        allPassed &= check(most && none,
                           "5.0 tally: the modifier is the one most line reads of the settled figure carry, the one "
                           "read first among equals, none where none carries one (got " + shown(first, a) + "; " +
                               shown(second, b) + "; " + shown(bare, c) + ")");
    }();
    [&] {
        FiveTally settled, once, apart;
        RockStats a, b, c;
        FiveReads look = lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST);
        look.rows[FiveReads::VOLUME].label = {"COMPOSITION 15.46 SCU", SURE};
        const bool oneRead = once.add(look, b);
        look.rows[FiveReads::VOLUME].line = {"15.48 SCU", SURE};
        const bool twoApart = apart.add(look, c);
        look.rows[FiveReads::VOLUME].line = {"15.46 SCU", SURE};
        const bool both = settled.add(look, a);
        allPassed &= check(isRock(both, a) && about(a.scu, 15.46) && isRock(oneRead, b) && b.scu == 0 &&
                               isRock(twoApart, c) && c.scu == 0,
                           "5.0 tally: the volume comes with the rock where two reads settle it and never holds the "
                           "rock back (got " + shown(both, a) + "; " + shown(oneRead, b) + "; " + shown(twoApart, c) +
                               ")");
    }();
    // The restarts
    [&] {
        FiveTally tally;
        RockStats a, b;
        const bool first = tally.add(lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST), a);
        const bool next = tally.add(lookedTwice("815", "61%", "51.30"), b);
        const bool own = next && b.mass == 815 && b.resistance == 61 && about(b.instability, 51.30) &&
                         b.resistanceDelta == 0;
        allPassed &= check(isRock(first, a) && own,
                           "5.0 tally: a look whose mass and resistance are not the leaders' starts again and gives "
                           "its own rock (got " + shown(first, a) + ", then " + shown(next, b) + ")");
    }();
    [&] {
        FiveTally once, twice;
        RockStats a, b, c;
        once.add(lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST), a);
        const bool held = once.add(looked("2382", ROCK_RES, ROCK_INST), a);
        const bool back = once.add(looked(ROCK_MASS, ROCK_RES, ROCK_INST), b);
        twice.add(lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST), c);
        bool early = twice.add(looked("2382", ROCK_RES, ROCK_INST), c);
        early = twice.add(looked("2382", ROCK_RES, ROCK_INST), c) || early;
        const bool other = twice.add(looked("2382", ROCK_RES, ROCK_INST), c);
        allPassed &= check(!held && isRock(back, b) && !early && other && c.mass == 2382 && c.resistance == 88,
                           "5.0 tally: one row off its leader twice running with the same value starts again, once it "
                           "does not (got " + shown(back, b) + " after one, " + shown(other, c) + " after two)");
    }();
    [&] {
        FiveReads none;
        none.seen = true;
        auto afterLooksWithout = [&](int looks, RockStats& rock) {
            FiveTally tally;
            RockStats first;
            tally.add(lookedTwice(ROCK_MASS, ROCK_RES, ROCK_INST), first);
            for (int i = 0; i < looks; i++) tally.add(i % 2 ? none : FiveReads(), first);
            return tally.add(looked(ROCK_MASS, ROCK_RES, ROCK_INST), rock);
        };
        RockStats a, b;
        const bool kept = afterLooksWithout(SCMiner::FIVE_TALLY_NO_READ_LOOKS - 1, a);
        const bool gone = afterLooksWithout(SCMiner::FIVE_TALLY_NO_READ_LOOKS, b);
        allPassed &= check(isRock(kept, a) && !gone,
                           "5.0 tally: four looks in a row without a read let the rock go, three do not (got " +
                               shown(kept, a) + " after three, " + shown(gone, b) + " after four)");
    }();
    // The log line is written from the reads the tally takes
    [&] {
        SCMiner::FiveLook look;
        look.seen = true;
        look.mass.seen = look.mass.whole = true;
        look.mass.text = "2322";
        look.mass.lineText = "2322";
        look.mass.lineMean = 0.97f;
        look.res.labelText = ROCK_RES;
        look.res.labelMean = 0.95f;
        look.tight.resize(3);
        look.tight[2].text = ROCK_INST;
        look.tight[2].mean = 0.93f;
        look.third.resize(6);
        look.third[1].text = "2322";
        look.third[1].mean = 0.91f;
        FiveReads reads = SCMiner::fiveReadsOf(look);
        const SCMiner::FiveRowReads& mass = reads.rows[FiveReads::MASS];
        const SCMiner::FiveRowReads& res = reads.rows[FiveReads::RES];
        const bool taken = reads.seen && mass.seen && mass.whole && mass.text == "2322" && mass.line.text == "2322" &&
                           mass.line.certainty == 0.97f && mass.label.certainty < 0 && mass.third.text == "2322" &&
                           res.label.text == ROCK_RES && res.third.certainty < 0 &&
                           reads.rows[FiveReads::INST].twice.text == ROCK_INST &&
                           reads.rows[FiveReads::VOLUME].twice.certainty < 0;
        const std::string line = SCMiner::fiveLookJson(look);
        const bool same = line == SCMiner::fiveLookJson(look, reads);
        reads.rows[FiveReads::MASS].line.text = "999";
        const bool written = SCMiner::fiveLookJson(look, reads).find("\"lt\":\"999\"") != std::string::npos &&
                             line.find("\"lt\":\"2322\",\"lm\":0.9700") != std::string::npos &&
                             line.find("\"third\":{\"mass\":{\"f2\":\"2322\",\"f2m\":0.9100}}") != std::string::npos;
        allPassed &= check(taken && same && written,
                           "5.0 look's reads for the tally are its rows' cuts as read, and the bench's log line is "
                           "written from them (got " + line.substr(0, 60) + ")");
    }();
}

}  // namespace selftest_detail
