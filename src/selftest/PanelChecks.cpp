// The self-test of what the scan panel says: what a rock is made of, the composition
// list, the ore's name put right, and the rock view handing back to the signatures. The
// 5.0 panel's reader is in PanelFiveChecks.cpp.
#include "SelfTestSupport.h"

namespace {

// A rock's composition list as one line, and whether it is the list expected
struct PartWanted { const char* ore; float percent; int quality; };   // ore "" for the inert rest
std::string partsAs(const SCMiner::RockContents& contents) {
    std::string out;
    char text[64];
    for (const SCMiner::RockPartRead& part : contents.parts) {
        std::snprintf(text, sizeof(text), "%s%s %.2f%%@%d", out.empty() ? "" : ", ",
                      part.inert ? "inert" : part.ore.empty() ? "?" : part.ore.c_str(), part.percent, part.quality);
        out += text;
    }
    return out.empty() ? "nothing" : out;
}
bool partsAre(const SCMiner::RockContents& contents, const std::vector<PartWanted>& wanted) {
    if (!contents.whole || contents.parts.size() != wanted.size()) return false;
    for (size_t i = 0; i < wanted.size(); i++) {
        const SCMiner::RockPartRead& part = contents.parts[i];
        const bool rest = wanted[i].ore[0] == 0;
        if (part.inert != rest || (!rest && part.ore != wanted[i].ore) || part.quality != wanted[i].quality ||
            std::abs(part.percent - wanted[i].percent) > 0.005f) {
            return false;
        }
    }
    return true;
}

}  // namespace

namespace selftest_detail {

void checkRockContents(bool& allPassed) {
    // --- What a rock is made of: the parts of a rock of each ore
    //     and the eight values an ore's quality comes out at, checked against
    //     a Tin rock read off the scan panel - 10.99 % Tin at 537,
    //     63.84 % Tin at 340, 8.38 % Copper at 652 ---
    {
        auto bandOf = [](const char* ore, int quality) {
            for (int b = 0; b < SCMiner::ORE_BANDS_COUNT; b++) {
                if (std::string(SCMiner::ORE_BANDS[b].ore) != ore) continue;
                for (int k = 0; k < 8; k++) {
                    if (SCMiner::ORE_BANDS[b].bands[k] == quality) return k;
                }
            }
            return -1;
        };
        std::vector<const SCMiner::RockPart*> tin;
        for (int i = 0; i < SCMiner::ROCK_PART_COUNT; i++) {
            if (std::string(SCMiner::ROCK_PARTS[i].rock) == "Tin") tin.push_back(&SCMiner::ROCK_PARTS[i]);
        }
        const bool parts = tin.size() == 3 && std::string(tin[0]->ore) == "Tin" && tin[0]->qualityScale == 1.0f &&
                           std::string(tin[1]->ore) == "Tin" && tin[1]->most > 60.0f &&
                           std::string(tin[2]->ore) == "Copper";
        const bool inReach = parts && tin[0]->least <= 10.99f && 10.99f <= tin[0]->most &&
                             tin[1]->least <= 63.84f && 63.84f <= tin[1]->most &&
                             tin[2]->least <= 8.38f && 8.38f <= tin[2]->most &&
                             bandOf("Tin", 537) >= 0 && bandOf("Tin", 537) <= SCMiner::topQualityBand(tin[0]->qualityScale) &&
                             bandOf("Tin", 340) >= 0 && bandOf("Tin", 340) <= SCMiner::topQualityBand(tin[1]->qualityScale) &&
                             bandOf("Copper", 652) >= 0 &&
                             bandOf("Copper", 652) <= SCMiner::topQualityBand(tin[2]->qualityScale);
        allPassed &= check(SCMiner::topQualityBand(1.0f) == 7 && SCMiner::topQualityBand(0.789f) == 3 &&
                               SCMiner::topQualityBand(0.49f) == 1 && inReach,
                           "a rock is built of parts: a little of its ore at any quality, the bulk out of the two "
                           "lowest bands, a side ore out of the four lowest - as a scanned Tin rock reads");
        // ...and its quality roll is 501 and up, mostly just over it
        // (crafting/qualitydistribution): a Gold rock's little Gold is never
        // under 553, the bulk nearly always 264
        const SCMiner::RockPart* small = nullptr;
        const SCMiner::RockPart* bulk = nullptr;
        const SCMiner::RockPart* borase = nullptr;
        for (int i = 0; i < SCMiner::ROCK_PART_COUNT; i++) {
            const SCMiner::RockPart& p = SCMiner::ROCK_PARTS[i];
            if (std::string(p.rock) != "Gold") continue;
            if (std::string(p.ore) == "Gold" && p.qualityScale == 1.0f) small = &p;
            if (std::string(p.ore) == "Gold" && p.qualityScale < 0.5f) bulk = &p;
            if (std::string(p.ore) == "Borase") borase = &p;
        }
        bool oddsWhole = small && bulk && borase;
        for (const SCMiner::RockPart* p : {small, bulk, borase}) {
            if (!p) continue;
            double sum = 0;
            for (double o : SCMiner::MinerGUI::qualityOdds(*p)) sum += o;
            oddsWhole &= std::abs(sum - 1.0) < 1e-6;
        }
        allPassed &= check(oddsWhole && SCMiner::lowestQualityBand(*small) == 1 && SCMiner::lowestQualityBand(*bulk) == 0 &&
                               SCMiner::MinerGUI::rockPartQuality(*small) ==
                                   L"553–1000 · Mostly 553 or 644" &&
                               SCMiner::MinerGUI::rockPartQuality(*bulk) == L"Quality 264, rarely 553" &&
                               SCMiner::MinerGUI::rockPartQuality(*borase) == L"Mostly 584 · 359–743",
                           "a rock's little part of its ore is 501 and up, its bulk nearly always the lowest band - "
                           "the Ore Finder says so of a Gold rock (got " +
                               [](std::wstring w) {
                                   std::string s;
                                   for (wchar_t c : w) s += c < 128 ? (char)c : c == 0x2013 ? '-' : c == 0xB7 ? '.' : '?';
                                   return s;
                               }((small ? SCMiner::MinerGUI::rockPartQuality(*small) : L"-") + L" | " +
                                 (bulk ? SCMiner::MinerGUI::rockPartQuality(*bulk) : L"-") + L" | " +
                                 (borase ? SCMiner::MinerGUI::rockPartQuality(*borase) : L"-")) + ")");
    }
}

void checkCompositionList(bool& allPassed) {
    // --- The panel's composition list: what the reader makes of
    //     a share and a quality, which line is which ore, and when a list
    //     hangs together ---
    {
        using SCMiner::RockContents;
        float share = 0;
        int quality = 0;
        const bool shares = SCMiner::parseShare("10.55%", share) && std::abs(share - 10.55f) < 0.001f &&
                            SCMiner::parseShare("1055%", share) && std::abs(share - 10.55f) < 0.001f &&
                            SCMiner::parseShare("B.06%", share) && std::abs(share - 8.06f) < 0.001f &&
                            SCMiner::parseShare("100.00", share) && std::abs(share - 100.0f) < 0.001f &&
                            SCMiner::parseShare("3.71% SI", share) && std::abs(share - 3.71f) < 0.001f &&
                            !SCMiner::parseShare("105.5%", share) && !SCMiner::parseShare("5%", share) &&
                            !SCMiner::parseShare("LOCK", share) && !SCMiner::parseShare("100.01%", share);
        allPassed &= check(shares, "a share reads to two places with its stop or without, and nothing else is one");
        const bool qualities = SCMiner::parseQuality("664", quality) && quality == 664 &&
                               SCMiner::parseQuality("S04", quality) && quality == 504 &&
                               SCMiner::parseQuality("1000", quality) && quality == 1000 &&
                               !SCMiner::parseQuality("1001", quality) && !SCMiner::parseQuality("", quality) &&
                               SCMiner::qualityOfOre("Iron", 664) && !SCMiner::qualityOfOre("Iron", 654) &&
                               !SCMiner::qualityOfOre("Iron", 0);
        allPassed &= check(qualities, "a quality is a whole number up to 1000, and one of its ore's eight values");

        // a Bexalite rock as a Golem's panel lists it: Gold before Borase,
        // where the files have Borase first
        RockContents bexalite;
        bexalite.parts = {{"", false, 7.42f, 597}, {"", false, 57.0f, 302}, {"", false, 4.85f, 553},
                          {"", false, 4.36f, 676}, {"", true, 26.34f, 0}};
        const bool named = SCMiner::nameContentsByRock("Bexalite", bexalite) && SCMiner::contentsHold(bexalite) &&
                           partsAre(bexalite, {{"Bexalite", 7.42f, 597}, {"Bexalite", 57.0f, 302}, {"Gold", 4.85f, 553},
                                               {"Borase", 4.36f, 676}, {"", 26.34f, 0}});
        // a piece broken off an Iron rock: one line, all of it the bulk
        RockContents piece;
        piece.parts = {{"", false, 100.0f, 325}};
        const bool pieceNamed = SCMiner::nameContentsByRock("Iron", piece) && SCMiner::contentsHold(piece) &&
                                partsAre(piece, {{"Iron", 100.0f, 325}});
        // Hephaestanite and Quartz both begin at 330. His rock of 12 November
        // (17,080 kg, 51.39 SCU) has its Quartz at 522, so its 330 is the
        // Hephaestanite's bulk
        RockContents heph;
        heph.parts = {{"", false, 4.65f, 510}, {"", false, 3.90f, 572}, {"", false, 51.56f, 330},
                      {"", false, 2.66f, 522}, {"", true, 37.20f, 0}};
        const bool byParts = SCMiner::nameContentsByRock("Hephaestanite", heph) && SCMiner::contentsHold(heph) &&
                             SCMiner::contentsFitRock("Hephaestanite", heph) &&
                             partsAre(heph, {{"Silicon", 4.65f, 510}, {"Hephaestanite", 3.90f, 572},
                                             {"Hephaestanite", 51.56f, 330}, {"Quartz", 2.66f, 522}, {"", 37.20f, 0}});
        // ...both at 330: the rock's weight says which is the bulk (344.6 kg
        // an SCU named so, 303.7 the other way round)
        RockContents both;
        both.parts = {{"", false, 4.0f, 510}, {"", false, 4.5f, 572}, {"", false, 55.0f, 330}, {"", false, 3.0f, 330},
                      {"", true, 33.5f, 0}};
        const bool byWeight = SCMiner::nameContentsByRock("Hephaestanite", both, 344.6) && SCMiner::contentsHold(both) &&
                              partsAre(both, {{"Silicon", 4.0f, 510}, {"Hephaestanite", 4.5f, 572},
                                              {"Hephaestanite", 55.0f, 330}, {"Quartz", 3.0f, 330}, {"", 33.5f, 0}});
        // ...a piece all at 330, Hephaestanite's 3.2 to Quartz's 2.65; and not where
        // the weight cannot tell - 3 % of a piece moves it under 2 % - or is not known
        RockContents heavy, light, small, unweighed;
        heavy.parts = {{"", false, 100.0f, 330}};
        light.parts = heavy.parts;
        unweighed.parts = heavy.parts;
        small.parts = {{"", false, 3.0f, 330}, {"", true, 97.0f, 0}};
        const bool pieceByWeight =
            SCMiner::nameContentsByRock("Hephaestanite", heavy, 457.0) && heavy.parts[0].ore == "Hephaestanite" &&
            SCMiner::nameContentsByRock("Hephaestanite", light, 378.6) && light.parts[0].ore == "Quartz";
        const bool twoOres = !SCMiner::nameContentsByRock("Hephaestanite", small, 152.3) &&
                             !SCMiner::nameContentsByRock("Hephaestanite", unweighed);
        // ...and a quality no ore of the rock has names nothing
        RockContents wrong;
        wrong.parts = {{"", false, 10.55f, 654}, {"", false, 36.1f, 325}, {"", true, 53.33f, 0}};
        const bool noOre = !SCMiner::nameContentsByRock("Iron", wrong);
        // an Ice rock's bulk read as 922 for 322: a value Ice has, and a
        // second line of it above what the bulk comes to
        RockContents ice;
        ice.parts = {{"", false, 11.4f, 659}, {"", false, 76.61f, 922}, {"", true, 11.97f, 0}};
        const bool twoBest = SCMiner::nameContentsByRock("Ice", ice) && SCMiner::contentsHold(ice) &&
                             !SCMiner::contentsFitRock("Ice", ice) && SCMiner::contentsFitRock("Bexalite", bexalite) &&
                             SCMiner::contentsFitRock("Iron", piece) && SCMiner::contentsFitRock("Nothing", ice);
        allPassed &= check(twoBest, "two lines of a rock's ore above what its bulk comes to are not that rock's lines");
        allPassed &= check(named && pieceNamed && twoOres && noOre,
                           "a line is the ore whose value its quality is, in any order and at any share - and has "
                           "to be read by name where two ores of the rock share the value (got " + partsAs(bexalite) + ")");
        allPassed &= check(byParts && byWeight && pieceByWeight,
                           "...unless the rock's other lines or its weight leave one: Hephaestanite's bulk at 330 "
                           "beside its Quartz at 522, or the heavier way to name two lines at 330 (got " +
                               partsAs(heph) + " | " + partsAs(both) + ")");
        // two Beryl rocks as his panel listed them on 18 December 2026 (5.0
        // PTU 13461600, Nyx I): their Beryl at 854, 575 and 287 - Aslarite's
        // values, which the game gives Beryl
        RockContents beryl, beryl2;
        beryl.parts = {{"", false, 7.82f, 854}, {"", false, 85.53f, 287}, {"", true, 6.63f, 0}};
        beryl2.parts = {{"", false, 11.31f, 575}, {"", false, 65.48f, 287}, {"", true, 23.2f, 0}};
        const bool berylNamed =
            SCMiner::nameContentsByRock("Beryl", beryl) && SCMiner::contentsHold(beryl) &&
            SCMiner::contentsFitRock("Beryl", beryl) &&
            partsAre(beryl, {{"Beryl", 7.82f, 854}, {"Beryl", 85.53f, 287}, {"", 6.63f, 0}}) &&
            SCMiner::nameContentsByRock("Beryl", beryl2) && SCMiner::contentsHold(beryl2) &&
            partsAre(beryl2, {{"Beryl", 11.31f, 575}, {"Beryl", 65.48f, 287}, {"", 23.2f, 0}});
        allPassed &= check(berylNamed, "a Beryl rock's list reads at the values the game gives Beryl, Aslarite's (got " +
                                           partsAs(beryl) + ")");

        auto holds = [](std::vector<SCMiner::RockPartRead> parts) {
            RockContents c;
            c.parts = std::move(parts);
            return SCMiner::contentsHold(c);
        };
        const bool sums = holds({{"Iron", false, 10.55f, 664}, {"Iron", false, 36.1f, 325}, {"", true, 53.33f, 0}}) &&
                          !holds({{"Iron", false, 10.58f, 664}, {"Iron", false, 36.1f, 325}, {"", true, 53.33f, 0}}) &&
                          !holds({{"Iron", false, 10.05f, 664}, {"Iron", false, 36.1f, 325}, {"", true, 53.33f, 0}}) &&
                          !holds({{"Iron", false, 10.55f, 654}, {"Iron", false, 36.1f, 325}, {"", true, 53.33f, 0}}) &&
                          !holds({{"", false, 10.55f, 664}, {"Iron", false, 36.1f, 325}, {"", true, 53.33f, 0}}) &&
                          !holds({{"Iron", false, 10.55f, 664}, {"Iron", false, 36.1f, 325}}) &&
                          holds({{"Iron", false, 100.0f, 325}}) && holds({{"Iron", false, 99.99f, 325}});
        allPassed &= check(sums, "a list holds when its shares add up to the rock - a few hundredths under 100, cut "
                                 "off and not rounded - and every quality is one its ore has");
    }
}

void checkOreNames(bool& allPassed) {
    // The ore's name as each reader writes it. Tesseract
    // gives "IRON (ORE)"; the second reader loses the
    // opening bracket, reads it as a C, or writes the
    // full-width one its alphabet carries - and some HUDs
    // shorten the name itself (the Golem: HEPH (RAW)).
    allPassed &= check(SCMiner::snapOreName("IRON (ORE)") == "Iron" &&
                           SCMiner::snapOreName("IRON ORE）") == "Iron" &&
                           SCMiner::snapOreName("IRONCORE)") == "Iron" &&
                           SCMiner::snapOreName("HEPH (RAW)") == "Hephaestanite",
                       "the ore's name is snapped however the reader wrote its brackets");
    allPassed &= check(SCMiner::snapOreName("").empty() && SCMiner::snapOreName("XQZ").empty() &&
                           SCMiner::snapOreName("TARGET").empty(),
                       "...and a word that is no mineral is still no name");
    // The ore's name as Tesseract read it, put right against the minerals
    // the game has - and left out when it is too far off to put right
    allPassed &= check(SCMiner::snapOreName("JCE (RAW)") == "Ice", "JCE (RAW) is Ice");
    allPassed &= check(SCMiner::snapOreName("SAVRILIUM (OFZ)") == "Savrilium", "SAVRILIUM (OFZ) is Savrilium");
    allPassed &= check(SCMiner::snapOreName("ALUMINUM (ORE)") == "Aluminium", "ALUMINUM (ORE) is Aluminium");
    allPassed &= check(SCMiner::snapOreName("RAW ICE") == "Ice" && SCMiner::snapOreName("RAWICE") == "Ice" &&
                           SCMiner::snapOreName("RAW").empty(),
                       "RAW ICE, as the game's own English has it, is Ice");
    allPassed &= check(SCMiner::snapOreName("BGE (RAW)").empty(), "BGE (RAW) is too far from any mineral to be one");
    allPassed &= check(SCMiner::snapOreName("G ORE)").empty(), "a line with no name in it names nothing");
}

void checkRockViewHold(bool& allPassed) {
    // From the rock back to the signatures: a signature read after a look
    // that found nothing takes the window back at once. In a session of
    // 7 rocks the first signature came 2.5 to 7 s after the last panel,
    // the eight looks took some 10 s.
    {
        SCMiner::RockViewHold hold;
        hold.read();
        const bool early = hold.missed();
        allPassed &= check(!early && hold.signatureRead(),
                           "a signature read after a look that found no panel takes the window back at once");
        hold.read();
        allPassed &= check(!hold.signatureRead(), "...not while the last look read the panel");
        hold.missed();
        hold.seen();
        allPassed &= check(!hold.signatureRead(), "...nor once a look found its labels again");
        hold.read();
        int back = 0;
        for (int i = 1; i <= 10 && back == 0; i++) {
            if (hold.missed()) back = i;
        }
        allPassed &= check(back == 8, "...and without a signature, eight looks that find nothing take it back (" +
                                          std::to_string(back) + ")");
    }
}

}  // namespace selftest_detail
