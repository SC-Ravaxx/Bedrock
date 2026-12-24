// The self-test of the plain tally that decides a 5.0 panel's figures (FiveTally.h; the spec: simple_replay.py's
// tally()), with made-up looks: what a read is, when a row is settled and the rock given, the modifiers and the
// volume that come with it, the three restarts, the log line written from the reads the tally takes, and the figure
// a read counts for by its row's pixels (rows cut out of the Gatac Hyun recording 213016).
#include "SelfTestSupport.h"

#include "FiveLooks.h"
#include "FiveTally.h"
#include "MiningAdvice.h"
#include "MiningHardware.h"
#include "MiningLocations.h"
#include "PanelFive.h"
#include "ScanPanel.h"

#include <string>

namespace selftest_detail {

namespace {

using SCMiner::FiveReads;
using SCMiner::FiveTally;
using SCMiner::RockStats;

std::string shown(bool given, const RockStats& r) {
    if (!given) return "nothing";
    return rockShown(r);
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
        const bool atOnce = oneLook.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true), a);
        allPassed &= check(isRock(atOnce, a) && a.resistanceDelta == 25 && a.instabilityDelta == -35 && a.deltasRead &&
                               a.resistanceAdjusted && a.scu == 0,
                           "5.0 tally: two cuts of each row reading alike give the rock on that look (got " +
                               shown(atOnce, a) + ")");
        const bool first = twoLooks.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST), b);
        const bool second = twoLooks.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST), c);
        allPassed &= check(!first && isRock(second, c),
                           "5.0 tally: one read a row gives nothing, the same on the next look gives the rock (got " +
                               shown(first, b) + ", then " + shown(second, c) + ")");
    }();
    [&] {
        // 2322 twice beside 2822 once holds the mass (3 x 1 > 2); with two reads more it leads threefold
        FiveTally tally;
        RockStats a, b;
        FiveReads contrary = fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true);
        contrary.rows[FiveReads::MASS].line = {"2822", SURE};
        const bool held = tally.add(contrary, a);
        const bool given = tally.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true), b);
        allPassed &= check(!held && isRock(given, b),
                           "5.0 tally: a runner-up above a third of the leader's reads holds the rock, at a third "
                           "it is given (got " + shown(held, a) + ", then " + shown(given, b) + ")");
    }();
    [&] {
        FiveTally tally;
        RockStats r;
        bool given = false;
        for (int look = 0; look < 3; look++) given = tally.add(fiveLook("207", "0%", "0.00", true), r) || given;
        allPassed &= check(!given, "5.0 tally: the game's placeholder, 0 % and 0.00, is never given (got " +
                                       shown(given, r) + ")");
    }();
    [&] {
        // A real rock in the placeholder's shape, a145519's rows as read (bench full2): the game's placeholder at
        // 18.36 SCU (241 kg) and at 16.09 SCU (211 kg) teach the tally the game's 13.12 kg a SCU; 15_251 reads
        // 251 kg / 0 % / 0.00 at 7.71 SCU
        const auto panel = [](const char* mass, const char* volume) {
            FiveReads look = fiveLook(mass, "0%", "0.00", true);
            look.rows[FiveReads::VOLUME].line = {volume, SURE};
            look.rows[FiveReads::VOLUME].label = {volume, SURE};
            return look;
        };
        const FiveReads at1836 = panel("241", "18.36 SCU"), at1609 = panel("211", "16.09 SCU"),
                        rock251 = panel("251", "7.71 SCU");
        FiveTally tally, unlearned;
        RockStats r, p, u;
        bool placeholder = false, unlearnedGiven = false;
        for (const FiveReads* look : {&at1836, &at1609, &at1609}) placeholder = tally.add(*look, p) || placeholder;
        tally.clear();   // (the app: another rock whose figures cannot be read - the counts go, the factor stays)
        const bool real = tally.add(rock251, r);
        for (int look = 0; look < 2; look++) placeholder = tally.add(at1836, p) || placeholder;
        for (int look = 0; look < 2; look++) unlearnedGiven = unlearned.add(rock251, u) || unlearnedGiven;
        allPassed &= check(real && r.mass == 251 && r.resistance == 0 && about(r.instability, 0) && about(r.scu, 7.71),
                           "5.0 tally: a rock in the placeholder's shape is given where its volume x the kilograms a "
                           "SCU learned from two placeholders of the panel is not its mass - a145519's 15_251, 251 kg / "
                           "0 % / 0.00 at 7.71 SCU, after its placeholders at 18.36 and 16.09 SCU (got " +
                               shown(real, r) + ")");
        allPassed &= check(!placeholder, "5.0 tally: the game's placeholder stays withheld while and after its "
                                         "factor is learned - 241 kg at 18.36 SCU, 211 kg at 16.09 SCU, 241 kg again "
                                         "after a restart (got " + shown(placeholder, p) + ")");
        allPassed &= check(!unlearnedGiven, "5.0 tally: a rock in the placeholder's shape is withheld while no "
                                            "placeholder taught the factor (got " + shown(unlearnedGiven, u) + ")");
    }();
    [&] {
        // A rock of Raw Ice prints the placeholder's figures as its own: CUP's of 24 December 2026, 5350 kg / 0 % /
        // 0.00 at 37.45 SCU - 142.857 kg a SCU, the factor the placeholders of his rocks print at. The ore's name above
        // MASS, one read a look, tells it from the placeholder
        const auto panel = [](const char* mass, const char* volume, const char* ore) {
            FiveReads look = fiveLook(mass, "0%", "0.00", true);
            look.rows[FiveReads::VOLUME].line = {volume, SURE};
            look.rows[FiveReads::VOLUME].label = {volume, SURE};
            if (*ore) look.ore = {ore, SURE};
            return look;
        };
        const FiveReads ice = panel("5350", "37.45 SCU", "RAW ICE");
        const auto isIce = [](bool given, const RockStats& r) {
            return given && r.mass == 5350 && r.resistance == 0 && about(r.instability, 0) && about(r.scu, 37.45);
        };
        FiveTally named, taught, torite, unnamed;
        RockStats a, b, t, u;
        const bool first = named.add(ice, a);
        const bool second = named.add(ice, b);
        allPassed &= check(!first && isIce(second, b),
                           "5.0 tally: a rock of Raw Ice in the placeholder's shape is given on the second look that "
                           "reads its ore's name RAW ICE - CUP's 5350 kg / 0 % / 0.00 at 37.45 SCU (got " +
                               shown(first, a) + ", then " + shown(second, b) + ")");
        // ...and so where placeholders before it taught the factor its mass is (3876 kg at 27.13 SCU and 2000 kg at
        // 14.00 SCU: 142.86 kg a SCU), as Torite and Lindinium did in his session
        for (const FiveReads& look : {panel("3876", "27.13 SCU", "TORITE (ORE)"), panel("2000", "14.00 SCU", "")}) {
            taught.add(look, t);
            taught.clear();   // (the app: the next rock)
        }
        bool taughtGiven = false;
        for (int look = 0; look < 2; look++) taughtGiven = taught.add(ice, t);
        const double factor = taught.state().kgPerScu;
        allPassed &= check(factor > 142.8 && factor < 142.9 && isIce(taughtGiven, t),
                           "5.0 tally: a rock of Raw Ice is given by its name where the panel's placeholders taught "
                           "the factor its mass is, 142.86 kg a SCU (got " + std::to_string(factor) + " kg a SCU, " +
                               shown(taughtGiven, t) + ")");
        // the placeholder of a rock of another ore and one whose name is not read stay withheld
        bool toriteGiven = false, unnamedGiven = false;
        for (int look = 0; look < 3; look++) {
            toriteGiven = torite.add(panel("5350", "37.45 SCU", "TORITE (ORE)"), t) || toriteGiven;
            unnamedGiven = unnamed.add(panel("5350", "37.45 SCU", ""), u) || unnamedGiven;
        }
        allPassed &= check(!toriteGiven && !unnamedGiven,
                           "5.0 tally: the placeholder's figures stay withheld where the ore's name reads TORITE (ORE) "
                           "or is not read (got " + shown(toriteGiven, t) + ", " + shown(unnamedGiven, u) + ")");
        // 0 % and 0.00 are those of every rock of ice: after four looks of the 5350 kg rock the next rock's first look
        // (as rec m_075558, 2136 kg at 14.95 SCU after 5095 kg) and a look that reads them alone give no rock - the
        // tally's is still the last one's
        FiveTally cluster;
        RockStats c, n, z;
        for (int look = 0; look < 4; look++) cluster.add(ice, c);
        const bool next = cluster.add(panel("2136", "14.95 SCU", ""), n);
        const bool zeros = cluster.add(fiveLook("", "0%", "0.00", true), z);
        allPassed &= check(isIce(true, c) && !next && !zeros,
                           "5.0 tally: a look of 0 % and 0.00 gives a rock of ice only where it reads its mass - "
                           "2136 kg after four looks of the 5350 kg rock, then no mass (got " + shown(next, n) + ", " +
                               shown(zeros, z) + ")");
    }();
    [&] {
        // What the tally asks the ore's name for: a look in the placeholder's shape, not a rock's figures, and no more
        // once the name is settled
        FiveTally tally;
        RockStats r;
        FiveReads ice = fiveLook("5350", "0%", "0.00", true);
        const bool asksShape = tally.asksOre(ice);
        const bool asksRock = tally.asksOre(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true));
        ice.ore = {"RAW ICE", SURE};
        for (int look = 0; look < 2; look++) tally.add(ice, r);
        const bool asksNamed = tally.asksOre(ice);
        allPassed &= check(asksShape && !asksRock && !asksNamed && tally.state().ore == "Ice",
                           std::string("5.0 tally: the ore's name is asked for on a look of 0 % and 0.00, not on ") +
                               "2322 kg / 88 % / 107.82, and not once two looks named it Ice (got " +
                               (asksShape ? "asked" : "not asked") + ", " + (asksRock ? "asked" : "not asked") +
                               ", " + (asksNamed ? "asked" : "not asked") + ", '" + tally.state().ore + "')");
    }();
    [&] {
        // The game's data that rule stands on: an Ice rock holds ice alone beside the inert rest, ice weighs 1 a unit
        // of volume as the inert rest does, and it prints 0 % and 0.00 - no instability, a resistance under 0
        int parts = 0, others = 0;
        for (const SCMiner::RockPart& part : SCMiner::ROCK_PARTS) {
            if (std::string(part.rock) != "Ice") continue;
            parts++;
            if (std::string(part.ore) != "Ice") others++;
        }
        const SCMiner::MineableElement* ice = nullptr;
        for (const SCMiner::MineableElement& e : SCMiner::MINEABLE_ELEMENTS) {
            if (std::string(e.id) == "ice_raw") ice = &e;
        }
        allPassed &= check(parts > 0 && others == 0 && SCMiner::oreDensity("Ice") == 1.0 && ice &&
                               ice->instability == 0 && ice->resistance <= 0,
                           "5.0 tally: the game's Ice rocks print the placeholder's figures - " +
                               std::to_string(parts) + " parts, " + std::to_string(others) +
                               " of another ore, ice at density 1, ice_raw at no instability and a resistance under 0");
    }();
    [&] {
        FiveReads look = fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true);
        look.rows[FiveReads::VOLUME].line = {"0.00 SCU", SURE};
        look.rows[FiveReads::VOLUME].label = {"15.46 SCU", SURE};
        const FiveTally::Look reads = FiveTally::readsOf(look);
        const std::vector<int>& volume = reads.values[FiveReads::VOLUME];
        allPassed &= check(volume.size() == 1 && volume[0] == 1546,
                           "5.0 tally: '0.00 SCU', the empty panel's volume, counts for nothing beside a read of "
                           "15.46 SCU (got " + std::to_string(volume.size()) + " volume reads)");
    }();
    // What a read is
    [&] {
        FiveTally tally;
        RockStats a, b, c;
        const bool glued = tally.add(fiveLook("283.", "+2558%", "+35%3861.92", true), a);
        const bool once = tally.add(fiveLook("283", "58%", "61.92"), b);
        const bool again = tally.add(fiveLook("283", "58%", "61.92"), c);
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
        const bool both = beside.add(glyphs(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST), "2322"), a);
        const bool glyphsOnly = alone.add(glyphs(none, "2322"), b);
        const bool afterGlyphs = alone.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST), c);
        const bool other = another.add(glyphs(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST), "2822"), d);
        allPassed &= check(isRock(both, a) && !glyphsOnly && !afterGlyphs && !other,
                           "5.0 tally: the glyph reader's value counts beside a line read of it, never alone or "
                           "beside another (got " + shown(both, a) + "; " + shown(glyphsOnly, b) + ", " +
                               shown(afterGlyphs, c) + "; " + shown(other, d) + ")");
    }();
    [&] {
        // (the log prints a certainty to four places: 0.89996 is its 0.9000)
        FiveTally atBar, under;
        RockStats a, b;
        const bool counted = atBar.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true, 0.89996f), a);
        const bool left = under.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true, 0.8999f), b);
        allPassed &= check(isRock(counted, a) && !left,
                           "5.0 tally: a line read counts from the certainty the log prints as 0.9000 (got " +
                               shown(counted, a) + ", " + shown(left, b) + ")");
    }();
    // The modifiers and the volume come with the rock
    [&] {
        FiveTally tally, plain;
        RockStats a, b, c;
        FiveReads look = fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true);
        look.rows[FiveReads::RES].line = {"88%", SURE};
        look.rows[FiveReads::RES].twice = {"+24% 88%", SURE};
        const bool first = tally.add(look, a);
        const bool second = tally.add(fiveLook(ROCK_MASS, "+24% 88%", ROCK_INST, true), b);
        const bool bare = plain.add(fiveLook(ROCK_MASS, "88%", ROCK_INST, true), c);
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
        FiveReads look = fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true);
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
        const bool first = tally.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true), a);
        const bool next = tally.add(fiveLook("815", "61%", "51.30", true), b);
        const bool own = next && b.mass == 815 && b.resistance == 61 && about(b.instability, 51.30) &&
                         b.resistanceDelta == 0;
        allPassed &= check(isRock(first, a) && own,
                           "5.0 tally: a look whose mass and resistance are not the leaders' starts again and gives "
                           "its own rock (got " + shown(first, a) + ", then " + shown(next, b) + ")");
    }();
    [&] {
        FiveTally once, twice;
        RockStats a, b, c;
        once.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true), a);
        const bool held = once.add(fiveLook("2382", ROCK_RES, ROCK_INST), a);
        const bool back = once.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST), b);
        twice.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true), c);
        bool early = twice.add(fiveLook("2382", ROCK_RES, ROCK_INST), c);
        early = twice.add(fiveLook("2382", ROCK_RES, ROCK_INST), c) || early;
        const bool other = twice.add(fiveLook("2382", ROCK_RES, ROCK_INST), c);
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
            tally.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST, true), first);
            for (int i = 0; i < looks; i++) tally.add(i % 2 ? none : FiveReads(), first);
            return tally.add(fiveLook(ROCK_MASS, ROCK_RES, ROCK_INST), rock);
        };
        RockStats a, b;
        const bool kept = afterLooksWithout(SCMiner::FIVE_TALLY_NO_READ_LOOKS - 1, a);
        const bool gone = afterLooksWithout(SCMiner::FIVE_TALLY_NO_READ_LOOKS, b);
        allPassed &= check(isRock(kept, a) && !gone,
                           "5.0 tally: four looks in a row without a read let the rock go, three do not (got " +
                               shown(kept, a) + " after three, " + shown(gone, b) + " after four)");
    }();
    [&] {
        // the Golem of 1 December 2026 with StarStrings' labels, three of its looks as read: the zeros the game shows
        // first, then 2536 kg and 133.30 with the 45 % under the bar, then all three
        const auto rockLook = [](const char* res, float certainty) {
            FiveReads look = fiveLook("2536", res, "+35% 133.30", true);
            look.rows[FiveReads::INST].line = {"+35% 133.30", SURE};
            look.rows[FiveReads::RES].label.certainty = look.rows[FiveReads::RES].twice.certainty = certainty;
            return look;
        };
        FiveReads zeros = fiveLook("0.00", "0%", "0.00", true);
        zeros.rows[FiveReads::INST].twice = {};
        FiveTally tally, zeroRock;
        RockStats a, b, c;
        tally.add(zeros, a);
        const bool early = tally.add(rockLook("+25% 45%", 0.88f), a);
        const bool own = tally.add(rockLook("+25% 45%", SURE), b);
        zeroRock.add(zeros, c);
        const bool zero = zeroRock.add(rockLook("0%", 0.88f), c);
        allPassed &= check(!early && own && b.mass == 2536 && b.resistance == 45 && about(b.instability, 133.30) && zero &&
                               c.mass == 2536 && c.resistance == 0,
                           "5.0 tally: the 0 % the game shows before a rock's figures is not given as the rock's where "
                           "its look reads 45 % there, sure or not; where it reads 0 % it is (got " + shown(early, a) +
                               ", then " + shown(own, b) + "; " + shown(zero, c) + ")");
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
        FiveReads reads = SCMiner::fiveReadsOf(look, false);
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
    // The thin 1: a read counts for the figure its row's pixels show
    [&] {
        auto shownAs = [](FiveReads look, int row, const char* figure) {
            look.rows[row].label.byPixels = look.rows[row].twice.byPixels = figure;
            return look;
        };
        FiveTally counted, open;
        RockStats a, b, c;
        const FiveReads thin = shownAs(fiveLook("17", ROCK_RES, "-35% 7.82", true), FiveReads::MASS, "171");
        const bool one = counted.add(shownAs(thin, FiveReads::INST, "17.82"), a);
        const bool withOne = one && a.mass == 171 && about(a.instability, 17.82) && a.instabilityDelta == -35;
        const bool unclear = open.add(shownAs(fiveLook("17", ROCK_RES, ROCK_INST, true), FiveReads::MASS, "?"), b);
        const bool after = open.add(fiveLook("171", ROCK_RES, ROCK_INST, true), c);
        allPassed &= check(withOne && !unclear && after && c.mass == 171,
                           "5.0 tally: a line read counts for the figure its row's pixels show, with its own "
                           "modifier, and for nothing where they leave it open (got " + shown(one, a) + "; " +
                               shown(unclear, b) + ", then " + shown(after, c) + ")");
    }();
    // (a look of one row cut by label, read `text` by line and by label; where the modifiers end in the cut: the
    // figures then end where PanelFiveChecks.cpp's fiveThinOne checks have them, at 118 and 117)
    auto lookOf = [](const cv::Mat& row, bool mass, double s, double modifiersEnd, const char* text) {
        SCMiner::FiveLook look;
        look.seen = true;
        look.scale = s;
        look.instDeltaAt = cv::Point2d(modifiersEnd, 5);
        SCMiner::FiveFigure& f = mass ? look.mass : look.inst;
        f.labelRow = row;
        f.labelText = f.lineText = text;
        f.labelMean = f.lineMean = SURE;
        return look;
    };
    auto byPixels = [](const SCMiner::FiveLook& look, bool mass) {
        const FiveReads reads = SCMiner::fiveReadsOf(look, true);
        const SCMiner::FiveRowReads& r = reads.rows[mass ? FiveReads::MASS : FiveReads::INST];
        return r.label.byPixels == r.line.byPixels ? r.label.byPixels : std::string("two answers");
    };
    [&] {
        const PanelSwitches restore;
        const cv::Mat m51 = testPicture("five_thin_one_mass51.png", L"SELFTEST_FIVE_THIN_ONE_MASS51"),
                      i1131 = testPicture("five_thin_one_inst1131.png", L"SELFTEST_FIVE_THIN_ONE_INST1131");
        SCMiner::setPanelHyun(true);
        const SCMiner::FiveLook five = lookOf(m51, true, 0.9, 64, "5");
        const std::string m = byPixels(five, true), whole = byPixels(lookOf(m51, true, 0.9, 64, "51"), true),
                          i = byPixels(lookOf(i1131, false, 0.887, 63.5, "-35% 1.31"), false),
                          wholeInst = byPixels(lookOf(i1131, false, 0.887, 63.5, "-35% 11.31"), false);
        const std::string line = SCMiner::fiveLookJson(five, SCMiner::fiveReadsOf(five, true));
        const bool logged = line.find("\"l1\":\"51\"") != std::string::npos &&
                            line.find("\"b1\":\"51\"") != std::string::npos &&
                            SCMiner::fiveLookJson(five).find("1\":\"51\"") == std::string::npos;
        const bool unasked = SCMiner::fiveReadsOf(five, false).rows[FiveReads::MASS].label.byPixels.empty();
        SCMiner::setPanelHyun(false);
        const std::string own = byPixels(five, true);
        allPassed &= check(!m51.empty() && !i1131.empty() && m == "51" && whole.empty() && i == "11.31" &&
                               wholeInst.empty() && logged && unasked && own.empty(),
                           "5.0 look's reads for the tally: in the Gatac Hyun's lettering a read of the mass or the "
                           "instability counts for the figure with the thin 1 its row's pixels show - 51 over '5', "
                           "11.31 over '1.31' on rows cut out of his recording, logged beside the read -, and as read "
                           "where they show its own figure, in the game's own lettering or unasked (got '" + m +
                               "' '" + whole + "' '" + i + "' '" + wholeInst + "' " + std::to_string(logged) +
                               std::to_string(unasked) + " '" + own + "')");
    }();
    [&] {
        const PanelSwitches restore;
        const cv::Mat m171 = testPicture("five_thin_one_mass171.png", L"SELFTEST_FIVE_THIN_ONE_MASS171"),
                      glint = testPicture("five_thin_one_mass171_glint.png", L"SELFTEST_FIVE_THIN_ONE_MASS171_GLINT"),
                      m166 = testPicture("five_thin_one_mass166.png", L"SELFTEST_FIVE_THIN_ONE_MASS166");
        const double s = 0.78 + 0.06 + 0.06;   // (163256's rows at the scale readPanelFive's ladder has 0.9)
        SCMiner::setPanelHyun(true);
        const std::string bold = byPixels(lookOf(m171, true, s, 64, "17"), true),
                          whole = byPixels(lookOf(m171, true, s, 64, "171"), true),
                          overGlint = byPixels(lookOf(glint, true, s, 64, "17"), true),
                          none = byPixels(lookOf(m166, true, s, 64, "166"), true);
        allPassed &= check(!m171.empty() && !glint.empty() && !m166.empty() && bold == "171" && whole.empty() &&
                               overGlint == "?" && none.empty(),
                           "5.0 look's reads for the tally on bright ground: the Gatac Hyun's 171 kg read '17' over "
                           "sunlit stones counts for 171, and for nothing where a stone's glint under its last 1 "
                           "leaves the row with a bar more than the read has 1s; read whole, and a 166, as read (got '" +
                               bold + "' '" + whole + "' '" + overGlint + "' '" + none + "')");
    }();
}

}  // namespace selftest_detail
