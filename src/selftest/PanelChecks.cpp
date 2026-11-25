// The self-test of the 4.10 scan panel: what a rock is made of, the composition list,
// the panel found by structure, the Golem's written-out labels, the shape reader and
// looks read as one. The 5.0 panel is in PanelFiveChecks.cpp.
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

// The app's own picture of a 4.10 panel (PanelKeep.h): the panel's figure
// lines, its heading (60 above the MASS label) and its composition list
// (rockContentsRegion) inside it, and no more than 300 x 400 at the labels'
// size
static bool panelCutHolds(const SCMiner::ScanPanel& panel, const cv::Size& screen, std::string& got) {
    const cv::Rect cut = SCMiner::PanelKeep::cut(panel, screen);
    got = std::to_string(cut.x) + "," + std::to_string(cut.y) + " " + std::to_string(cut.width) + "x" +
          std::to_string(cut.height);
    const double s = panel.labelScale;
    bool holds = cut.area() > 0 && s > 0 && cut.y <= panel.labels.y - 60 * s && cut.width <= 300 * s + 1 &&
                 cut.height <= 400 * s + 1;
    const std::vector<cv::Rect> lines = SCMiner::panelFigureLines(panel, screen);
    if (!holds) got += "; size or top";
    holds = holds && lines.size() == 4;
    for (size_t i = 0; i < lines.size(); i++) {
        // the ore's name line ends where the second reader's room for a long
        // name ends, past the panel's own right edge (the rule's hook at 222)
        const cv::Rect line = i == 0 ? cv::Rect(lines[i].x, lines[i].y, (std::min)(lines[i].width, cut.br().x - lines[i].x),
                                                lines[i].height)
                                     : lines[i];
        if ((line & cut) != line) {
            holds = false;
            got += "; line " + std::to_string(line.x) + "," + std::to_string(line.y) + " " + std::to_string(line.width) +
                   "x" + std::to_string(line.height);
        }
    }
    const cv::Rect list = SCMiner::rockContentsRegion(panel, screen);
    if ((list & cut) != list) {
        got += "; list " + std::to_string(list.x) + "," + std::to_string(list.y) + " " + std::to_string(list.width) + "x" +
               std::to_string(list.height);
    }
    got += "; labels " + std::to_string(panel.labels.x) + "," + std::to_string(panel.labels.y) + " x" +
           std::to_string(s).substr(0, 5);
    return holds && list.area() > 0 && (list & cut) == list;
}

// The 1080p frame of tests/scanpanel: whole where it lies beside the build -
// 3.7 MB, too much to carry - and otherwise the region around its panel out of
// the exe, put back where it was on a black screen. The panel is found at the
// same box and read to the same figures either way.
static cv::Mat testFrame1080() {
    for (const char* up : {"", "../", "../../", "../../../"}) {
        const std::string path = std::string(up) + "tests/scanpanel/scan_fullscreen_1080.png";
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) continue;
        cv::Mat whole = cv::imread(path, cv::IMREAD_COLOR);
        if (!whole.empty()) return whole;
    }
    const cv::Mat region = testPicture("scanpanel/scan_panel_1080_region.png", L"SELFTEST_PANEL_1080");
    if (region.empty()) return cv::Mat();
    cv::Mat screen(1080, 1920, CV_8UC3, cv::Scalar(0, 0, 0));
    region.copyTo(screen(cv::Rect(1229, 335, region.cols, region.rows)));
    return screen;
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

void checkPanelFinder(bool& allPassed) {
    // The SCAN RESULTS panel, found by structure rather than by place.
    // It is anchored to the rock in 3D and slides with the view, so there
    // is no crop to take - the search looks for the one arrangement no
    // landscape and no other part of the HUD produces: two long
    // horizontal rules of the same width, at the same left edge, a
    // panel's height apart.
    //
    // The frame is tests/scanpanel/scan_fullscreen_1080.png and the box
    // is the one its README measured by template matching, 1349,435
    // 218x278. Where the frame is not beside the build - a packaged exe
    // - its panel's region comes out of the exe: see testFrame1080.
    {
        const cv::Mat frame = testFrame1080();
        allPassed &= check(!frame.empty(), "the 1080p scan panel frame is beside the build or inside the exe");
        if (!frame.empty()) {
            const SCMiner::ScanPanel found = SCMiner::findScanPanel(frame);
            allPassed &= check(found.found, "the scan panel is found in a whole 1080p frame");
            if (found.found) {
                const int dx = std::abs(found.box.x - 1349);
                const int dy = std::abs(found.box.y - 435);
                const int dw = std::abs(found.box.width - 218);
                const int dh = std::abs(found.box.height - 278);
                allPassed &= check(dx <= 8 && dw <= 12,
                                   "...across the right columns (x off by " + std::to_string(dx) +
                                       ", width by " + std::to_string(dw) + ")");
                allPassed &= check(dy <= 16 && dh <= 20,
                                   "...and the right rows (y off by " + std::to_string(dy) +
                                       ", height by " + std::to_string(dh) + ")");
                allPassed &= check(found.confidence >= 0.9,
                                   "...on a pair of rules that agree (" +
                                       std::to_string((int)(found.confidence * 100)) + " %)");
            }
            // ...and on a taller frame, which is the case that matters: a 1440-tall
            // capture, such as a 5120x1440 ultrawide, comes in above the reference
            // height and is brought DOWN to it. This only proves the scaling back and
            // forth is right - a real ultrawide capture would also put the panel
            // somewhere else entirely, because it hangs off the rock.
            //
            // The other direction has a floor. Below the reference height
            // the rules are thinner than a pixel and do not survive the
            // downscale: at 960x540 this frame yields two rules and no
            // pair. Blowing such a frame back up does not put the structure
            // back, so the search says "not found" rather than guessing.
            cv::Mat tall;
            cv::resize(frame, tall, cv::Size(), 4.0 / 3, 4.0 / 3, cv::INTER_LINEAR);
            const SCMiner::ScanPanel big = SCMiner::findScanPanel(tall);
            allPassed &= check(big.found &&
                                   std::abs((int)std::lround(big.box.x * 0.75) - found.box.x) <= 24,
                               "...and again on a 1440-tall frame, in the same place");
        }
    }
}

void checkGolemLabels(bool& allPassed) {
    // The Golem with the game's own labels written out - MASS:,
    // RESISTANCE:, INSTABILITY: - which run on under the first numerals
    // of their figures. The short column alone clears its bar on only 22
    // of 154 looks at such a panel. A captured panel, put back where it
    // was on the screen.
    {
        const cv::Mat golemCrop = testPicture("scanpanel/panel_golem_long_1440.png", L"SELFTEST_GOLEM");
        allPassed &= check(!golemCrop.empty(), "the long Golem panel's picture is beside the build or inside the exe");
        if (!golemCrop.empty()) {
            cv::Mat golemScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            golemCrop.copyTo(golemScreen(cv::Rect(3150, 480, golemCrop.cols, golemCrop.rows)));
            // a few looks, as the app takes them: the orange pass, where
            // the Golem's amber column is looked for, comes every other look
            SCMiner::ScanPanel golem;
            bool golemSure = false;
            for (int look = 0; look < 4 && !golem.found; look++) {
                golem = SCMiner::ScanPanel();
                golemSure = SCMiner::readPanelByShape(golemScreen, golem);
            }
            const SCMiner::RockStats& g = golem.stats;
            allPassed &= check(golem.found && golemSure && golem.labelGlyph == 'H' && g.mass == 4627.0f &&
                                   g.resistance == 56.0f && !g.resistanceAdjusted &&
                                   std::abs(g.instability - 64.16f) < 0.005f,
                               "...and the Golem's, its labels written out over the figures (got " +
                                   std::string(1, golem.labelGlyph ? golem.labelGlyph : '-') + ", " +
                                   std::to_string((int)g.mass) + ", " + std::to_string((int)g.resistance) +
                                   " %, " + std::to_string(g.instability) + ")");
        }
    }
}

void checkShapeReader(bool& allPassed) {
    // The shape reader, on a captured panel put back where it was on a
    // 5120 x 1440 screen: the labels found as a picture, the figures read
    // glyph by glyph where the labels say they are, the volume
    // right-aligned against SCU.
    {
        const cv::Mat crop = testPicture("scanpanel/panel_prospector_1440.png", L"SELFTEST_PROSPECTOR");
        allPassed &= check(!crop.empty(), "the Prospector's panel picture is beside the build or inside the exe");
        if (!crop.empty()) {
            cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            crop.copyTo(screen(cv::Rect(2977, 578, crop.cols, crop.rows)));
            SCMiner::ScanPanel shape;
            const bool sure = SCMiner::readPanelByShape(screen, shape);
            allPassed &= check(shape.found, "the shape reader finds the panel's labels and places its figures");
            const SCMiner::RockStats& r = shape.stats;
            allPassed &= check(sure && r.mass == 2895.0f && r.resistance == 0.0f && !r.resistanceAdjusted &&
                                   std::abs(r.instability - 3.58f) < 0.005f && std::abs(r.scu - 2.57f) < 0.005f,
                               "...and reads 2,895 kg, 0 % in white, 3.58 and 2.57 SCU (got " +
                                   std::to_string((int)r.mass) + ", " + std::to_string((int)r.resistance) +
                                   " %, " + std::to_string(r.instability) + ", " + std::to_string(r.scu) + ")");

            // The MOLE's pilot seat writes the labels in a narrow orange
            // face beside white figures: a captured panel, put back where
            // it was on the screen
            const cv::Mat cockpit = testPicture("scanpanel/panel_mole_cockpit_1440.png", L"SELFTEST_MOLE");
            allPassed &= check(!cockpit.empty(),
                               "the MOLE cockpit's panel picture is beside the build or inside the exe");
            if (!cockpit.empty()) {
                cv::Mat moleScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                cockpit.copyTo(moleScreen(cv::Rect(2960, 560, cockpit.cols, cockpit.rows)));
                // a few looks, as the app takes them: the orange ink is
                // looked in every other look while nothing is found
                SCMiner::ScanPanel mole;
                bool moleSure = false;
                for (int look = 0; look < 4 && !mole.found; look++) {
                    mole = SCMiner::ScanPanel();
                    moleSure = SCMiner::readPanelByShape(moleScreen, mole);
                }
                const SCMiner::RockStats& o = mole.stats;
                allPassed &= check(mole.found && moleSure && o.mass == 25005.0f && o.resistance == 36.0f &&
                                       !o.resistanceAdjusted && std::abs(o.instability - 302.71f) < 0.005f &&
                                       std::abs(o.scu - 32.38f) < 0.005f,
                                   "...and the MOLE cockpit's, orange labels and white figures (got " +
                                       std::to_string((int)o.mass) + ", " + std::to_string((int)o.resistance) +
                                       " %, " + std::to_string(o.instability) + ", " + std::to_string(o.scu) + ")");
                // The composition lists under those two panels: the
                // MOLE's Taranite rock part by part, named by the rock's
                // kind and again by reading the names off a cut-out the
                // way the app hands it over; and the Prospector's piece
                // of an Iron rock, one line whose 100.00% runs into its
                // name.
                if (SCMiner::TextLineReader* const second = panelLines()) {
                    const std::vector<PartWanted> taranite = {{"Taranite", 9.37f, 957}, {"Taranite", 38.51f, 310},
                                                              {"", 52.11f, 0}};
                    SCMiner::RockContents holds;
                    SCMiner::readRockContents(moleScreen, mole, "Taranite", *second, holds);
                    allPassed &= check(partsAre(holds, taranite),
                                       "the MOLE's composition list reads as 9.37 % Taranite at 957, 38.51 % at 310 "
                                       "and 52.11 % inert (got " + partsAs(holds) + "; " + holds.note + ")");
                    const cv::Rect part = SCMiner::rockContentsRegion(mole, moleScreen.size());
                    SCMiner::ScanPanel moved = mole;
                    moved.labels -= part.tl();
                    SCMiner::RockContents again;
                    if (part.area() > 0) SCMiner::readRockContents(moleScreen(part).clone(), moved, "", *second, again);
                    allPassed &= check(partsAre(again, taranite),
                                       "...and the same off the cut-out the app reads, the names read too (got " +
                                           partsAs(again) + "; " + again.note + ")");
                    SCMiner::RockContents pieceRead;
                    SCMiner::readRockContents(screen, shape, "Iron", *second, pieceRead);
                    allPassed &= check(partsAre(pieceRead, {{"Iron", 100.0f, 325}}),
                                       "...and a piece of an Iron rock as one line, all of it Iron at 325 (got " +
                                           partsAs(pieceRead) + "; " + pieceRead.note + ")");
                }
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
                // The MOLE's turret by its own numerals, and the volume
                // under its EASY bar with them, in the same numerals:
                // COMP.  19.35 SCU. Not read before 20 October 2026 - the
                // turret's rocks came in per cents, not SCU (andydsm).
                const cv::Mat copper =
                    testPicture("scanpanel/panel_turret_copper.png", L"SELFTEST_TURRET_VOLUME");
                allPassed &= check(!copper.empty(),
                                   "the MOLE turret's panel with its volume is beside the build or inside the exe");
                if (!copper.empty()) {
                    cv::Mat towerScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    copper.copyTo(towerScreen(cv::Rect(3395, 515, copper.cols, copper.rows)));
                    SCMiner::ScanPanel tower;
                    for (int look = 0; look < 4 && !tower.found; look++) {
                        tower = SCMiner::ScanPanel();
                        SCMiner::readPanelByShape(towerScreen, tower);
                    }
                    const SCMiner::RockStats& c = tower.stats;
                    allPassed &= check(tower.found && c.mass == 21126.0f && c.resistance == 0.0f &&
                                           std::abs(c.instability - 23.23f) < 0.005f &&
                                           std::abs(c.scu - 19.35f) < 0.005f,
                                       "...and the turret's figures by their shapes, its volume with them: 21126, "
                                       "0 %, 23.23 and 19.35 SCU (got " + std::to_string((int)c.mass) + ", " +
                                           std::to_string((int)c.resistance) + " %, " +
                                           std::to_string(c.instability) + ", " + std::to_string(c.scu) + ")");
                }
                // ...and a rock under one SCU, whose volume the turret
                // writes in thousandths: COMP.  582.28m SCU. Not read
                // before 21 October 2026 - its parts came in per cents
                // (andydsm); the m puts every numeral an m's width
                // further left.
                const cv::Mat milli =
                    testPicture("scanpanel/panel_turret_milli.png", L"SELFTEST_TURRET_MILLI");
                allPassed &= check(!milli.empty(),
                                   "the MOLE turret's panel of a rock under one SCU is beside the build or "
                                   "inside the exe");
                if (!milli.empty()) {
                    cv::Mat towerScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    milli.copyTo(towerScreen(cv::Rect(3395, 430, milli.cols, milli.rows)));
                    SCMiner::ScanPanel tower;
                    for (int look = 0; look < 4 && !tower.found; look++) {
                        tower = SCMiner::ScanPanel();
                        SCMiner::readPanelByShape(towerScreen, tower);
                    }
                    const SCMiner::RockStats& c = tower.stats;
                    allPassed &= check(tower.found && c.mass == 745.0f && std::abs(c.scu - 0.58228f) < 0.000005f,
                                       "...and a volume in thousandths: 745 kg and 582.28m SCU, 0.58228 SCU (got " +
                                           std::to_string((int)c.mass) + " kg, " + std::to_string(c.scu) + ")");
                }
                // ...and since 4.10.3, drawn smaller: at 5120 x 1440 the
                // labels stand at 1.27 where they stood at 1.53 to 1.59, at
                // 2560 x 1440 at 1.08 where they stood at 1.35. Looked for
                // from 1.35 up, the panel went unread, its volume and list
                // with it (andydsm, 16 November 2026).
                const cv::Mat turret4103 = testPicture("scanpanel/panel_turret_4103.png", L"SELFTEST_TURRET_4103");
                allPassed &= check(!turret4103.empty(),
                                   "the MOLE turret's panel of 4.10.3 is beside the build or inside the exe");
                if (!turret4103.empty()) {
                    cv::Mat towerScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    turret4103.copyTo(towerScreen(cv::Rect(3240, 500, turret4103.cols, turret4103.rows)));
                    SCMiner::ScanPanel tower;
                    for (int look = 0; look < 4 && !tower.found; look++) {
                        tower = SCMiner::ScanPanel();
                        SCMiner::readPanelByShape(towerScreen, tower);
                    }
                    const SCMiner::RockStats& c = tower.stats;
                    allPassed &= check(tower.found && c.mass == 13923.0f && c.resistance == 15.0f &&
                                           std::abs(c.instability - 491.9f) < 0.005f &&
                                           std::abs(c.scu - 44.98f) < 0.005f,
                                       "...and at its 4.10.3 size: 13923, 15 %, 491.90 and 44.98 SCU (got " +
                                           std::to_string((int)c.mass) + ", " + std::to_string((int)c.resistance) +
                                           " %, " + std::to_string(c.instability) + ", " + std::to_string(c.scu) + ")");
                    std::string cutAt;
                    const bool held = tower.found && panelCutHolds(tower, towerScreen.size(), cutAt);
                    allPassed &= check(held, "...and the app's own picture of it: the panel with its heading and its "
                                             "composition list, no more (got " + cutAt + ")");
                }
                // The Prospector's white panel after a turret's orange one,
                // the search held back as the app holds it: the size the
                // turret's panel was read at is not the white panel's.
                // Before, the white panel was then looked for at the
                // turret's size alone and at the others every fortieth look,
                // and a Prospector's rocks after a MOLE went unread (16
                // November 2026). Its volume stands a little further left
                // since 4.10.3 at 5120 x 1440: 54.65 SCU.
                const cv::Mat prospector4103 =
                    testPicture("scanpanel/panel_prospector_4103.png", L"SELFTEST_PROSPECTOR_4103");
                allPassed &= check(!prospector4103.empty(),
                                   "the Prospector's panel of 4.10.3 is beside the build or inside the exe");
                if (!prospector4103.empty() && !copper.empty()) {
                    cv::Mat prospectorScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    prospector4103.copyTo(
                        prospectorScreen(cv::Rect(3060, 600, prospector4103.cols, prospector4103.rows)));
                    cv::Mat towerScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    copper.copyTo(towerScreen(cv::Rect(3395, 515, copper.cols, copper.rows)));
                    auto lookAt = [](const cv::Mat& screen, int looks) {
                        SCMiner::ScanPanel panel;
                        for (int look = 0; look < looks && !panel.found; look++) {
                            panel = SCMiner::ScanPanel();
                            SCMiner::readPanelByShape(screen, panel);
                        }
                        return panel;
                    };
                    const SCMiner::ScanPanel first = lookAt(prospectorScreen, 4);
                    const SCMiner::ScanPanel second = lookAt(prospectorScreen, 4);
                    SCMiner::throttlePanelSearch(true);
                    int towerLooks = 0;
                    for (int i = 0; i < 3; i++) towerLooks += lookAt(towerScreen, 4).found ? 1 : 0;
                    const SCMiner::ScanPanel after = lookAt(prospectorScreen, 2);
                    SCMiner::throttlePanelSearch(false);
                    allPassed &= check(first.found && second.found && towerLooks == 3 && after.found &&
                                           after.stats.mass == 74277.0f,
                                       "...and found again at once after a MOLE turret's panel, the search held "
                                       "back as in the app (got " +
                                           std::to_string(towerLooks) + " turret looks, then " +
                                           std::to_string((int)after.stats.mass) + " kg)");
                    allPassed &= check(first.found && std::abs(first.stats.scu - 54.65f) < 0.005f,
                                       "...and its volume a little further left since 4.10.3: 54.65 SCU (got " +
                                           std::to_string(first.stats.scu) + ")");
                }
                // The MOLE's pilot seat since 4.10.3: its labels written
                // larger, the figures where they were. Found by the column
                // before, every figure lost its first numeral - 199 kg,
                // 1 %, 79.69 - and the volume went unread (andydsm, 16
                // November 2026).
                const cv::Mat pilot4103 = testPicture("scanpanel/panel_pilot_4103.png", L"SELFTEST_PILOT_4103");
                allPassed &= check(!pilot4103.empty(),
                                   "the MOLE pilot seat's panel of 4.10.3 is beside the build or inside the exe");
                if (!pilot4103.empty()) {
                    cv::Mat seatScreen(1440, 2560, CV_8UC3, cv::Scalar(0, 0, 0));
                    pilot4103.copyTo(seatScreen(cv::Rect(1740, 640, pilot4103.cols, pilot4103.rows)));
                    SCMiner::ScanPanel seat;
                    for (int look = 0; look < 4 && !seat.found; look++) {
                        seat = SCMiner::ScanPanel();
                        SCMiner::readPanelByShape(seatScreen, seat);
                    }
                    const SCMiner::RockStats& c = seat.stats;
                    allPassed &= check(seat.found && seat.labelGlyph == 'Q' && c.mass == 20199.0f &&
                                           c.resistance == 51.0f && std::abs(c.instability - 279.69f) < 0.005f &&
                                           std::abs(c.scu - 28.99f) < 0.005f,
                                       "...and the pilot seat's of 4.10.3, its labels larger: 20199, 51 %, 279.69 "
                                       "and 28.99 SCU (got " +
                                           std::string(1, seat.labelGlyph ? seat.labelGlyph : '-') + ", " +
                                           std::to_string((int)c.mass) + ", " + std::to_string((int)c.resistance) +
                                           " %, " + std::to_string(c.instability) + ", " + std::to_string(c.scu) +
                                           ")");
                    std::string cutAt;
                    const bool held = seat.found && panelCutHolds(seat, seatScreen.size(), cutAt);
                    allPassed &= check(held, "...and the app's own picture of the pilot seat's: the panel with its "
                                             "heading and its composition list, no more (got " + cutAt + ")");
                }
                // The Golem on an HDR desktop: the picture comes tone
                // mapped, its lettering orange where an SDR capture has it
                // amber, and in amber the column is not found at all
                // (the app's own snapshot, 16 November 2026)
                const cv::Mat golemHdr = testPicture("scanpanel/panel_golem_hdr.png", L"SELFTEST_GOLEM_HDR");
                allPassed &= check(!golemHdr.empty(),
                                   "the Golem's panel off an HDR desktop is beside the build or inside the exe");
                if (!golemHdr.empty()) {
                    cv::Mat golemScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    golemHdr.copyTo(golemScreen(cv::Rect(3160, 520, golemHdr.cols, golemHdr.rows)));
                    const auto look = [&](bool toneMapped) {
                        const PanelSwitches keep;
                        SCMiner::setPanelToneMapped(toneMapped);
                        SCMiner::ScanPanel golem;
                        for (int n = 0; n < 4 && !golem.found; n++) {
                            golem = SCMiner::ScanPanel();
                            SCMiner::readPanelByShape(golemScreen, golem);
                        }
                        return golem;
                    };
                    // (as an SDR picture first: once the column is known,
                    // the little that amber sees of it is tried at its spot)
                    const SCMiner::ScanPanel asSdr = look(false);
                    allPassed &= check(!asSdr.found,
                                       "...the Golem's off an HDR desktop, its lettering orange: nothing taken "
                                       "for an SDR picture, where it is amber (got " +
                                           std::to_string((int)asSdr.stats.mass) + ")");
                    const SCMiner::ScanPanel golem = look(true);
                    const SCMiner::RockStats& g = golem.stats;
                    allPassed &= check(golem.found && (golem.labelGlyph == 'G' || golem.labelGlyph == 'H') &&
                                           g.mass == 4097.0f && golem.figures[1].placed && g.resistance == 0.0f &&
                                           golem.figures[2].placed && g.instability == 0.0f,
                                       "...and told the picture is tone mapped: 4097, 0 % and 0.00 (got " +
                                           std::string(1, golem.labelGlyph ? golem.labelGlyph : '-') + ", " +
                                           std::to_string((int)g.mass) + ", '" + golem.figures[1].text + "', '" +
                                           golem.figures[2].text + "')");
                }
                // The MOLE's pilot seat on his 5,120 x 1,440 HDR screen,
                // as the app saw it (17 November 2026, 13:49:20): the
                // shapes find the labels and read none of the mass, and
                // the second reader read the whole row as 111,294, a
                // fringe of the 1s read as a numeral of its own, and no
                // volume. Counted off its ink the mass has five numerals,
                // and the row cut where they end reads 11,294; the volume
                // is read by line as well.
                const cv::Mat pilotHdr =
                    testPicture("scanpanel/panel_pilot_4103_hdr.png", L"SELFTEST_PILOT_4103_HDR");
                allPassed &= check(!pilotHdr.empty(),
                                   "the MOLE pilot seat's panel off his HDR screen is beside the build or inside "
                                   "the exe");
                if (SCMiner::TextLineReader* const second = panelLines(); second && !pilotHdr.empty()) {
                    cv::Mat seatScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    pilotHdr.copyTo(seatScreen(cv::Rect(3020, 620, pilotHdr.cols, pilotHdr.rows)));
                    // the app's way: the shapes, then the second reader on
                    // the rows their labels place
                    SCMiner::ScanPanel seat;
                    for (int look = 0; look < 4 && !seat.found; look++) {
                        seat = SCMiner::ScanPanel();
                        SCMiner::readPanelByShape(seatScreen, seat);
                        if (!seat.found && (seat.labels.x >= 0 || seat.tryLabels.x >= 0)) {
                            SCMiner::readPanelByLines(seatScreen, *second, seat);
                        }
                    }
                    const SCMiner::RockStats& c = seat.stats;
                    allPassed &= check(seat.found && c.mass == 11294.0f && c.resistance == 50.0f &&
                                           std::abs(c.instability - 513.44f) < 0.005f,
                                       "...its mass by line with the numerals its ink shows: 11294, 50 %, 513.44 "
                                       "(got " + std::to_string((int)c.mass) + ", " +
                                           std::to_string((int)c.resistance) + " %, " +
                                           std::to_string(c.instability) + "; " + seat.note + ")");
                    allPassed &= check(seat.found && std::abs(c.scu - 33.38f) < 0.005f,
                                       "...and its volume by line: 33.38 SCU (got " + std::to_string(c.scu) + ")");
                    // ...and the same through the app's look given both line
                    // readers: a 4.10 game's panel is read with the shipped
                    // model - with the one fine-tuned on 5.0's lettering
                    // this look loses the volume
                    [&] {
                        SCMiner::OCREngine never;
                        SCMiner::GlyphReader templates;
                        templates.loadTemplates("./glyphs");
                        templates.loadMfdTemplates("./glyphs");
                        const PanelSwitches keep;
                        SCMiner::setPanelGeneration(4);
                        SCMiner::ScanPanel app;
                        for (int look = 0; look < 4 && !app.found; look++) {
                            app = SCMiner::readScanPanel(seatScreen, never, &templates, panelLines(), panelLinesFive());
                        }
                        const SCMiner::RockStats& a = app.stats;
                        allPassed &= check(app.found && a.mass == 11294.0f && a.resistance == 50.0f &&
                                               std::abs(a.instability - 513.44f) < 0.005f &&
                                               std::abs(a.scu - 33.38f) < 0.005f,
                                           "...and so does the app's look, given both line readers, at 4.10: 11294, "
                                           "50 %, 513.44, 33.38 SCU (got " + std::to_string((int)a.mass) + ", " +
                                               std::to_string((int)a.resistance) + " %, " +
                                               std::to_string(a.instability) + ", " + std::to_string(a.scu) + ")");
                    }();
                    // A Prospector's panel off his HDR screen whose mass the
                    // shapes read short (the app's own picture, 17 November
                    // 2026, 18:58:30): the panel shows 2125 kg and 5.40 SCU,
                    // the shapes read 2 and kept no volume, and the view
                    // showed 2 kg. The volume the panel shows comes back with
                    // the look, and the view's check holds the mass against it.
                    const cv::Mat readShort =
                        testPicture("scanpanel/panel_prospector_short_hdr.png", L"SELFTEST_PROSPECTOR_SHORT");
                    allPassed &= check(!readShort.empty(),
                                       "the Prospector's panel whose mass was read short is beside the build or inside "
                                       "the exe");
                    if (!readShort.empty()) {
                        cv::Mat shortScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                        readShort.copyTo(shortScreen(cv::Rect(3068, 635, readShort.cols, readShort.rows)));
                        SCMiner::ScanPanel cut;
                        for (int look = 0; look < 4 && !cut.found; look++) {
                            const PanelSwitches keep;
                            SCMiner::setPanelToneMapped(true);
                            cut = SCMiner::ScanPanel();
                            SCMiner::readPanelByShape(shortScreen, cut);
                        }
                        SCMiner::RockScans::LookCheck view;
                        const std::string why = view.notTaken(cut.stats, cut.volumeShown);
                        allPassed &= check(cut.found && cut.stats.mass == 2.0f && cut.stats.scu == 0.0f &&
                                               std::abs(cut.volumeShown - 5.40f) < 0.005f &&
                                               why == "lighter than the volume shown",
                                           "...a Prospector's mass read short, 2 kg for 2125: the volume the panel "
                                           "shows, 5.40 SCU, comes with the look and the view holds the mass (got " +
                                               std::to_string((int)cut.stats.mass) + " kg, " +
                                               std::to_string(cut.volumeShown) + " shown, '" + why + "')");
                    }
                }
                // The MOLE's TURRET, over a sunlit red rock: its figures
                // are the largest on the screen and no shapes are cut for
                // that face, so nothing reads them glyph by glyph. The
                // second reader does, and what proves three lines a panel
                // is the labels it reads back with them.
                const cv::Mat turret =
                    testPicture("scanpanel/panel_turret_stileron.png", L"SELFTEST_TURRET");
                allPassed &= check(!turret.empty(),
                                   "the MOLE turret's panel picture is beside the build or inside the exe");
                SCMiner::TextLineReader* const reader = panelLines();
                allPassed &= check(reader != nullptr, "the second reader loads out of the exe");
                if (!turret.empty() && reader) {
                    cv::Mat turretScreen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    turret.copyTo(turretScreen(cv::Rect(3430, 505, turret.cols, turret.rows)));
                    const cv::Rect around =
                        cv::Rect(3400, 480, turret.cols + 60, turret.rows + 60) & cv::Rect(0, 0, 5120, 1440);
                    const std::vector<SCMiner::FigureLines> shapes =
                        SCMiner::figureLineCandidates(turretScreen, around, 3);
                    allPassed &= check(!shapes.empty(),
                                       "three even lines with a label and a figure are found in the turret");
                    SCMiner::ScanPanel tower;
                    const SCMiner::FigureLines* worked = nullptr;
                    for (const SCMiner::FigureLines& f : shapes) {
                        tower = SCMiner::ScanPanel();
                        if (SCMiner::readPanelRows(turretScreen, *reader, f.rows, f.values, tower)) {
                            worked = &f;
                            break;
                        }
                    }
                    const SCMiner::RockStats& t = tower.stats;
                    allPassed &= check(tower.found && t.mass == 173.0f && t.resistance == 56.0f &&
                                           !t.resistanceAdjusted && std::abs(t.instability - 5.81f) < 0.005f &&
                                           t.ore == "Stileron",
                                       "...and the second reader reads 173 kg, 56 % in white, 5.81, Stileron"
                                       " (got " + std::to_string((int)t.mass) + ", " +
                                           std::to_string((int)t.resistance) + " %, " +
                                           std::to_string(t.instability) + ", '" + t.ore + "')");
                    if (worked) {
                        // What the app is handed decides which way a reading
                        // goes: a mass that still carries the shapes' likeness
                        // is sent to the PanelSteadier, which sums the very
                        // reading that failed. A line reading must leave none.
                        auto clearly = [](int digit) {
                            std::array<float, 10> l{};
                            l[digit] = 0.9f;
                            return l;
                        };
                        SCMiner::ScanPanel mixed;
                        mixed.figures[0].text = "17";
                        mixed.figures[0].likeness = {clearly(1), clearly(7)};
                        mixed.figures[1].text = "5";
                        mixed.figures[1].likeness = {clearly(5)};
                        const bool mixedRead =
                            SCMiner::readPanelRows(turretScreen, *reader, worked->rows, worked->values, mixed);
                        allPassed &= check(mixedRead && mixed.figures[0].likeness.empty() &&
                                               mixed.figures[1].likeness.empty(),
                                           "a line reading leaves no shape likeness behind for the app to steady");
                        // ...a numeral the shapes are sure of is not read over:
                        // this HUD's slashed zero is an 8 to a general reader
                        SCMiner::ScanPanel sure;
                        sure.figures[0].text = "179";
                        sure.figures[0].likeness = {clearly(1), clearly(7), clearly(9)};
                        allPassed &= check(
                            !SCMiner::readPanelRows(turretScreen, *reader, worked->rows, worked->values, sure),
                            "...a numeral the shapes are sure of is not read over by the second reader");
                        // ...one they only led by 0.05 is
                        SCMiner::ScanPanel unsure;
                        unsure.figures[0].text = "179";
                        unsure.figures[0].likeness = {clearly(1), clearly(7), clearly(9)};
                        unsure.figures[0].likeness[2][3] = 0.85f;
                        // (read first: the order C++ works out a call's
                        // arguments in is not fixed, and the message must
                        // not be built before the reading it reports)
                        const bool unsureRead =
                            SCMiner::readPanelRows(turretScreen, *reader, worked->rows, worked->values, unsure);
                        allPassed &= check(unsureRead && unsure.stats.mass == 173.0f,
                                           "...but one they only led by 0.05 is (got " +
                                               std::to_string((int)unsure.stats.mass) + ")");
                        // ...and a panel whose mass runs off the screen is not
                        // read by line: a cut mass is still a whole number
                        std::array<cv::Rect, 4> atEdge = worked->rows;
                        atEdge[1].width = turretScreen.cols - atEdge[1].x;
                        SCMiner::ScanPanel edge;
                        allPassed &= check(
                            !SCMiner::readPanelRows(turretScreen, *reader, atEdge, worked->values, edge),
                            "...and a panel whose mass runs off the screen is not read by line");
                    }
                }
                // ...and the white one again after it
                SCMiner::ScanPanel back;
                bool backSure = false;
                for (int look = 0; look < 4 && !back.found; look++) {
                    back = SCMiner::ScanPanel();
                    backSure = SCMiner::readPanelByShape(screen, back);
                }
                allPassed &= check(back.found && backSure && back.stats.mass == 2895.0f,
                                   "...and the white one again after it");
            }

            // ...and the whole look the app takes at a frame, with no
            // Tesseract at all: an engine that never started, which is
            // what every release package runs with. The app must still
            // look then; measuring beside a tessdata folder hides that case.
            {
                SCMiner::GlyphReader templates;
                templates.loadTemplates("./glyphs");
                templates.loadMfdTemplates("./glyphs");
                SCMiner::OCREngine never;
                SCMiner::ScanPanel whole;
                for (int look = 0; look < 4 && !whole.found; look++) {
                    whole = SCMiner::readScanPanel(screen, never, &templates, panelLines(), panelLinesFive());
                }
                const SCMiner::RockStats& w = whole.stats;
                allPassed &= check(whole.found && w.mass == 2895.0f && w.resistance == 0.0f &&
                                       std::abs(w.instability - 3.58f) < 0.005f,
                                   "the app's own look reads the rock with no Tesseract beside the exe (got " +
                                       std::to_string((int)w.mass) + " kg, " + std::to_string((int)w.resistance) +
                                       " %, " + std::to_string(w.instability) + ")");
                // A 5.0 game: only the 5.0 reader looks, and it takes this
                // 4.10 panel for none of its own; back at 4.10 it reads again.
                // (The look at 5.0 starts from a game known as 4.10, so that
                // what it leaves behind shows: it set the generation to 0
                // after it whatever it had found, and with
                // BEDROCK_PANEL_GENERATION set every later check read at 0.)
                SCMiner::ScanPanel five;
                int generationLeft = -1;
                {
                    const PanelSwitches before;
                    SCMiner::setPanelGeneration(4);
                    {
                        const PanelSwitches keep;
                        SCMiner::setPanelGeneration(5);
                        five = SCMiner::readScanPanel(screen, never, &templates, panelLines(), panelLinesFive());
                    }
                    generationLeft = SCMiner::panelGeneration();
                }
                SCMiner::ScanPanel again;
                for (int look = 0; look < 4 && !again.found; look++) {
                    again = SCMiner::readScanPanel(screen, never, &templates, panelLines(), panelLinesFive());
                }
                allPassed &= check(five.note.rfind("five:", 0) == 0 && !five.found && five.stats.mass == 0 &&
                                       again.found && again.stats.mass == 2895.0f,
                                   "...a 5.0 game's look leaves the 4.10 panel unread, a 4.10 game's reads it (got " +
                                       std::to_string((int)five.stats.mass) + " kg, then " +
                                       std::to_string((int)again.stats.mass) + " kg; " + five.note + ")");
                allPassed &= check(generationLeft == 4,
                                   "...and the look at 5.0 leaves the generation it found, a 4.10 game's (got " +
                                       std::to_string(generationLeft) + ")");
            }
        }
    }

    // ...and on the panel that writes its labels out (RESISTANCE:,
    // INSTABILITY:, COMPOSITION), with its rows a little wider apart: the
    // older 1080p test picture, a Tin rock
    {
        const cv::Mat frame = testFrame1080();
        allPassed &= check(!frame.empty(), "the long-label panel's frame is beside the build or inside the exe");
        if (!frame.empty()) {
            // a few looks, as the app takes them: the reader tries its inks
            // by turns, and the tests before this one may have left it in
            // another
            SCMiner::ScanPanel shape;
            bool sure = false;
            for (int look = 0; look < 6 && !shape.found; look++) {
                shape = SCMiner::ScanPanel();
                sure = SCMiner::readPanelByShape(frame, shape);
            }
            const SCMiner::RockStats& r = shape.stats;
            allPassed &= check(shape.found && shape.note.find(" long") != std::string::npos,
                               "the shape reader knows the panel with the labels written out");
            allPassed &= check(sure && r.mass == 22593.0f && r.resistance == 0.0f && !r.resistanceAdjusted &&
                                   std::abs(r.instability - 3.52f) < 0.005f && std::abs(r.scu - 30.21f) < 0.005f,
                               "...and reads 22,593 kg, 0 %, 3.52 and 30.21 SCU off it (got " +
                                   std::to_string((int)r.mass) + ", " + std::to_string((int)r.resistance) +
                                   " %, " + std::to_string(r.instability) + ", " + std::to_string(r.scu) + ")");
            // ...and its composition list, at 1080 lines: two parts of
            // Tin, one of Copper, the rest inert
            if (SCMiner::TextLineReader* const second = panelLines()) {
                SCMiner::RockContents holds;
                SCMiner::readRockContents(frame, shape, "Tin", *second, holds);
                allPassed &= check(partsAre(holds, {{"Tin", 10.99f, 537}, {"Tin", 63.84f, 340}, {"Copper", 8.36f, 652},
                                                    {"", 16.79f, 0}}),
                                   "...and its composition list: Tin at 537 and at 340, Copper at 652 (got " +
                                       partsAs(holds) + "; " + holds.note + ")");
            }
        }
    }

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

void checkLooksAsOne(bool& allPassed) {
    // Looks at one panel read as one: a numeral too close to call in one
    // look settles once the looks add up, and a look that is sure of other
    // numerals is another rock
    {
        auto look = [](const std::string& mass, int unsureAt, float unsureLead) {
            SCMiner::ScanPanel p;
            p.found = true;
            p.pinned = true;
            p.labelScale = 1.0;
            const std::string texts[3] = {mass, "0%", "0.00"};
            for (int f = 0; f < 3; f++) {
                p.figures[f].text = texts[f];
                p.figures[f].placed = true;
                int g = 0;
                for (char c : texts[f]) {
                    if (c < '0' || c > '9') continue;
                    std::array<float, 10> like{};
                    like.fill(0.70f);
                    const int d = c - '0';
                    like[d] = 0.95f;
                    // the runner-up: an 8 for a 0 and a 0 for anything else
                    const int rival = d == 0 ? 8 : 0;
                    like[rival] = 0.95f - (f == 0 && g == unsureAt ? unsureLead : 0.2f);
                    p.figures[f].likeness.push_back(like);
                    g++;
                }
            }
            return p;
        };
        SCMiner::PanelSteadier steadier;
        SCMiner::RockStats rock;
        int looksToSettle = 0;
        for (int i = 1; i <= 6 && looksToSettle == 0; i++) {
            if (steadier.add(look("7148", 3, 0.004f), rock)) looksToSettle = i;
        }
        allPassed &= check(looksToSettle == 4 && rock.mass == 7148.0f,
                           "an 8 only 0.004 ahead of a 0 settles on the fourth look (" +
                               std::to_string(looksToSettle) + ")");
        const bool other = steadier.add(look("5359", -1, 0.0f), rock);
        allPassed &= check(other && rock.mass == 5359.0f, "...and a sure look at another rock is taken at once");
        // ...also at another size: the HUD sways with the camera, and it
        // came back from a firing run at 0.91 of where it had settled
        SCMiner::ScanPanel swayed = look("1276", -1, 0.0f);
        swayed.labelScale = 0.91;
        const bool resized = steadier.add(swayed, rock);
        allPassed &= check(resized && rock.mass == 1276.0f,
                           "...and so is one at another size, as the HUD comes back from a firing run");
    }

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
