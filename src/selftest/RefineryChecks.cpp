// The self-test of the refinery: the REFINEMENT CENTER read off the screen, work
// orders as calendar entries and their keys, the station table and the refining
// methods against the game's words. Not the Refinery window's drawing.
#include "SelfTestSupport.h"
#include "RefineryView.h"

namespace selftest_detail {

namespace {

// A refining material's and a refinery's index in the generated tables by
// name, the first of that name; -1 where there is none
int materialIndex(const char* name) {
    for (int m = 0; m < SCMiner::REFINERY_MATERIAL_COUNT; m++) {
        if (std::string_view(SCMiner::REFINERY_MATERIALS[m]) == name) return m;
    }
    return -1;
}

int refineryIndex(const char* name) {
    for (int s = 0; s < SCMiner::REFINERY_COUNT; s++) {
        if (std::string_view(SCMiner::REFINERIES[s].name) == name) return s;
    }
    return -1;
}

}  // namespace

void checkRefineryTerminal(bool& allPassed) {
    // --- The refinery's terminal: a work order writes nothing
    //     to the game's log, so the REFINEMENT CENTER is read off the
    //     screen - its figures, its names, its panels, and the book the
    //     orders go into ---
    {
        const bool figures =
            SCMiner::parseRefineryCount("874") == 874 && SCMiner::parseRefineryCount(".234") == 234 &&
            SCMiner::parseRefineryCount(" 874 ") == 874 && SCMiner::parseRefineryCount("--") == -1 &&
            SCMiner::parseRefineryCount("O") == 0 && SCMiner::parseRefineryCount("IRON") == -1 &&
            SCMiner::parseRefineryTime("7m 22s") == 442 && SCMiner::parseRefineryTime("  7m 3s") == 423 &&
            SCMiner::parseRefineryTime("1h 2m 3s") == 3723 && SCMiner::parseRefineryTime("45s") == 45 &&
            SCMiner::parseRefineryTime("--") == -1 && SCMiner::parseRefineryTime("7") == -1 &&
            std::abs(SCMiner::parseRefineryAmount("194.00") - 194.0) < 1e-9 &&
            std::abs(SCMiner::parseRefineryAmount("1.63") - 1.63) < 1e-9 && SCMiner::parseRefineryAmount("--") < 0;
        allPassed &= check(figures, "the refinery terminal's figures read: a count with a stray mark at its edge, a time "
                                    "in hours, minutes and seconds, an amount with its stop - and \"--\" as none");
        bool inert = false;
        const bool names =
            SCMiner::refiningMethodIn(" PYROMETRIC CHROMALYSIS ") == "Pyrometric Chromalysis" &&
            SCMiner::refiningMethodIn("SELECT AN OPTION ") == "" &&
            SCMiner::refineryMaterialIn("IRON (ORE] >") == "Iron (Ore)" &&
            SCMiner::refineryMaterialIn("IRON\xEF\xBC\x9A\xEF\xBC\x8E") == "Iron (Ore)" &&
            SCMiner::refineryMaterialIn("INERT MATERIALE", &inert) == "" && inert &&
            SCMiner::refineryMaterialIn("Warning:Accepting this work") == "" &&
            SCMiner::refineryStationAt("Levski", "Nyx") == "Levski" &&
            SCMiner::refineryStationAt("Pyro Gateway", "Nyx") == "Pyro Gateway (Nyx)" &&
            SCMiner::refineryStationAt("Monox", "Pyro") == "" &&
            SCMiner::refineryStationNamed("LEVSKI", "Nyx") == "Levski" &&
            SCMiner::refineryStationNamed("LEVSK1", "") == "Levski" &&
            SCMiner::refineryStationNamed("HUR-L1 GREEN GLADE STATION", "Stanton") == "HUR-L1 Green Glade Station" &&
            SCMiner::refineryStationNamed("PYRO GATEWAY", "Nyx") == "Pyro Gateway (Nyx)" &&
            SCMiner::refineryStationNamed("REFINEMENT CENTER", "Nyx") == "";
        allPassed &= check(names, "...the method and the material a line names, the inert rest, a warning box's line as "
                                  "none of them; the refinery at the place the log names, and the one the terminal's "
                                  "header names - a gateway's by the system");

        // The station's workload, off its REFINERY CAPACITY - as read on the
        // terminals at Checkmate, Pyro Gateway and Levski
        using SCMiner::refineryWorkloadIn;
        const bool workload =
            SCMiner::parseRefineryPercent("103%") == 103 && SCMiner::parseRefineryPercent("42804% ") == 42804 &&
            SCMiner::parseRefineryPercent("CURRENT CAPACITY 952%") == 952 &&
            SCMiner::parseRefineryPercent("1O3 %") == 103 && SCMiner::parseRefineryPercent("103") == -1 &&
            SCMiner::parseRefineryPercent("%") == -1 &&
            refineryWorkloadIn("Refinery currently has a light workload. No surcharge at this time.") == 0 &&
            refineryWorkloadIn("REFINERY CURRENTLY HAS A MODERATE") == 1 &&
            refineryWorkloadIn("REINERYCURRENTLYHASAMODERATE") == 1 &&
            refineryWorkloadIn("Refinery currently has a heavy workload. A moderate surcharge will be added.") == 2 &&
            refineryWorkloadIn("Refinery currently has an extreme workload. A large surcharge will be added.") == 3 &&
            refineryWorkloadIn("Refinerycurenty haanextm") == 3 &&
            refineryWorkloadIn("Workoad.largeurcharewil") == 3 &&
            refineryWorkloadIn("WORKLOAD. A MODERATE SURCHARGE WILL BE") == 2 &&
            refineryWorkloadIn("Refinery currently has a modrte workoad. A small surcharge will be added.") == 1 &&
            refineryWorkloadIn("Refinery currently has a hcavv workload. A moderate surcharge will be added.") == 2 &&
            refineryWorkloadIn("A SURCHARGE WILL BE ADDED") == -1 &&
            refineryWorkloadIn("// REFINERY CAPACITY") == -1 &&
            std::string(SCMiner::refineryWorkloadName(3)) == "extreme" && std::string(SCMiner::refineryWorkloadName(4)).empty() &&
            SCMiner::refineryMaterialIn(" CONSTRUCTION MA") == "Construction Salvage" &&
            SCMiner::refineryMaterialIn("CONSTRUCTION MATERIALS") == "Construction Salvage" &&
            SCMiner::refineryMaterialIn("CONSTRUCTION SALVAGE") == "Construction Salvage";
        allPassed &= check(workload, "a refinery's workload reads: CURRENT CAPACITY's figure, and the game's sentence on "
                                     "it by its word or, misread, by the surcharge's; the salvage's refined name");
        // ...in the words of the German pack and the Italian one a heavy
        // workload brings a "moderater Aufschlag", a "supplemento moderato"
        const bool translated =
            refineryWorkloadIn("Derzeit starke Auslastung. Es wird ein moderater Aufschlag erhoben.") == -1 &&
            refineryWorkloadIn("Derzeit geringe Auslastung. Es wird kein Aufschlag erhoben.") == -1 &&
            refineryWorkloadIn("carico di lavoro pesante. Supplemento moderato") == -1;
        allPassed &= check(translated, "a refinery's workload in a translated game: none rather than a wrong one, a heavy "
                                       "one is not moderate by its surcharge");
        // ...and salvage's three forms by their names scrolled through
        // SETUP's column, as the terminal shows every one of them (CRU-L1,
        // 22 November 2026): ten letters or more name the form they are a
        // piece of, where no other holds them as well
        const bool forms = SCMiner::refineryMaterialIn("TRUCTION PIECES") == "Construction Pieces" &&
                           SCMiner::refineryMaterialIn("NSTRUCTION PIECI") == "Construction Pieces" &&
                           SCMiner::refineryMaterialIn("ISTRUCTION PIECE") == "Construction Pieces" &&
                           SCMiner::refineryMaterialIn("CONSTRUCTION PI") == "Construction Pieces" &&
                           SCMiner::refineryMaterialIn("TRUCTION RUBBLE") == "Construction Rubble" &&
                           SCMiner::refineryMaterialIn("NSTRUCTION SALVA") == "Construction Salvage" &&
                           SCMiner::refineryMaterialIn("CONSTRUCTION M") == "Construction Salvage" &&
                           SCMiner::refineryMaterialIn("CONSTRUCTION").empty();
        allPassed &= check(forms, "salvage's three forms scrolled through SETUP's column: TRUCTION PIECES is "
                                  "Construction Pieces, TRUCTION RUBBLE Construction Rubble, CONSTRUCTION M the "
                                  "refined name, CONSTRUCTION alone none of them");
        // ...and the other refined names that are not the material's: what
        // PROCESSING lists for raw ice and raw silicon
        const bool refined = SCMiner::refineryMaterialIn("PRESSURIZED ICE") == "Raw Ice" &&
                             SCMiner::refineryMaterialIn("PRESSURIZED lCE") == "Raw Ice" &&
                             SCMiner::refineryMaterialIn("PRESSURIZEDICE") == "Raw Ice" &&
                             SCMiner::refineryMaterialIn("RAW ICE") == "Raw Ice" &&
                             SCMiner::refineryMaterialIn("SILICON") == "Raw Silicon" &&
                             SCMiner::refineryMaterialIn("RAW SILICON") == "Raw Silicon" &&
                             SCMiner::refineryMaterialIn("PRESSURE") == "";
        allPassed &= check(refined, "the refined names that are not the raw material's: PRESSURIZED ICE for raw ice, "
                                    "SILICON for raw silicon");
        // ...and SETUP's names that are not the table's: the game's for raw
        // ouratite, a language pack's (StarStrings, ExoAE) for three more
        const bool otherRaw = SCMiner::refineryMaterialIn("RAW OURATITE") == "Ouratite (Raw)" &&
                              SCMiner::refineryMaterialIn("OURATITE (RAW)") == "Ouratite (Raw)" &&
                              SCMiner::refineryMaterialIn("ICE (RAW)") == "Raw Ice" &&
                              SCMiner::refineryMaterialIn("lCE (RAW)") == "Raw Ice" &&
                              SCMiner::refineryMaterialIn("SILICON (RAW)") == "Raw Silicon" &&
                              SCMiner::refineryMaterialIn("HEPH (RAW)") == "Hephaestanite" &&
                              SCMiner::refineryMaterialIn("HEPHAESTANITE (R)") == "Hephaestanite" &&
                              SCMiner::refineryMaterialIn("BERYL (RAW)") == "Beryl (Raw)";
        allPassed &= check(otherRaw, "raw materials by the game's names and a language pack's: RAW OURATITE, ICE (RAW), "
                                     "SILICON (RAW), HEPH (RAW)");

        // ...and shared (RefineryShare): the report as the service takes it,
        // its answer, and when a reading goes again
        namespace S = SCMiner::RefineryShare;
        S::Reading r;
        r.station = "HUR-L1 Green Glade Station";
        r.observed = 1791709800;
        r.capacity = 106;
        r.workload = 1;
        r.method = "DINYX_SOLVENTATION";
        r.cost = 4210.4;
        r.seconds = 23040;
        r.items = {{"Iron (Ore)", 1050, 874, 958}, {"Gold \"(Ore)\"", 20, -1, 17}};
        S::Reading bare;
        bare.station = "Checkmate";
        bare.observed = 5;
        bare.workload = 0;
        std::map<std::string, S::StationState> states;
        std::string why;
        const bool readsBack = S::readStations(
            "{\"generated\":1,\"stations\":[{\"station\":\"Checkmate\",\"capacity\":103,\"workload\":\"moderate\","
            "\"observed\":1791713037,\"fresh\":true,\"sources\":2,\"confirmed\":true,\"seen_24h\":5,\"quotes_24h\":0},"
            "{\"station\":\"Levski\",\"capacity\":null,\"workload\":\"extreme\",\"observed\":7,\"sources\":0,"
            "\"confirmed\":false}]}", states, why);
        const bool shared =
            S::body(r, "2.6.7", 41002, "LIVE") ==
                "{\"v\":1,\"bedrock\":\"2.6.7\",\"game\":\"4.10.2\",\"channel\":\"LIVE\",\"observed\":1791709800,"
                "\"station\":\"HUR-L1 Green Glade Station\",\"capacity\":106,\"workload\":\"moderate\",\"quote\":{"
                "\"method\":\"DINYX_SOLVENTATION\",\"cost\":4210,\"seconds\":23040,\"items\":["
                "{\"material\":\"Iron (Ore)\",\"quantity\":1050,\"quality\":874,\"yield\":958},"
                "{\"material\":\"Gold \\\"(Ore)\\\"\",\"quantity\":20,\"yield\":17}]}}" &&
            S::body(bare, "2.6.7", 0, "") ==
                "{\"v\":1,\"bedrock\":\"2.6.7\",\"observed\":5,\"station\":\"Checkmate\",\"workload\":\"light\"}" &&
            readsBack && states.size() == 2 && states["Checkmate"].capacity == 103 && states["Checkmate"].workload == 1 &&
            states["Checkmate"].sources == 2 && states["Checkmate"].confirmed && states["Levski"].capacity == -1 &&
            states["Levski"].workload == 3 && !states["Levski"].confirmed &&
            !S::readStations("{\"stations\":5}", states, why) &&
            S::worthSending(106, 1, 1000, -1, -1, 0) && !S::worthSending(106, 1, 1100, 106, 1, 1000) &&
            !S::worthSending(103, 1, 1100, 106, 1, 1000) && S::worthSending(101, 1, 1100, 106, 1, 1000) &&
            S::worthSending(106, 2, 1100, 106, 1, 1000) && !S::worthSending(-1, 1, 1100, 106, 1, 1000) &&
            !S::worthSending(-1, 1, 1000 + S::RESEND_SECONDS, 106, 1, 1000) &&
            S::worthSending(-1, 2, 1100, 106, 1, 1000) && S::worthSending(106, 1, 1100, -1, 1, 1000) &&
            !S::worthSending(106, -1, 1100, 106, 1, 1000) &&
            S::worthSending(106, 1, 1000 + S::RESEND_SECONDS, 106, 1, 1000) &&
            !S::worthSending(-1, -1, 9999, 1, 1, 1);
        allPassed &= check(shared, "refinery workloads shared: the report as the service takes it, with a quote and "
                                   "without, the stations it hands back, and a reading sent again at once when its "
                                   "level changed or it moved five points, else ten minutes on - and never one "
                                   "that says less than the last");

        // "Cheapest": a capacity alone stands for its step (light under 100 %,
        // moderate under 200, heavy under 300), a level read beats it; the
        // lower surcharge goes first even at more aUEC per SCU, then the fewer
        // aUEC per SCU, without cargo the newer reading; never read goes last
        {
            auto rank = [](int level, double perScu, long long observed) {
                S::PriceRank p;
                p.level = level;
                p.perScu = perScu;
                p.observed = observed;
                return p;
            };
            const bool cheapest =
                S::surchargeLevel(781, 3) == 3 && S::surchargeLevel(31, -1) == 0 && S::surchargeLevel(99, -1) == 0 &&
                S::surchargeLevel(100, -1) == 1 && S::surchargeLevel(245, -1) == 2 &&
                S::surchargeLevel(304, -1) == 3 && S::surchargeLevel(278, 1) == 1 && S::surchargeLevel(-1, 0) == 0 &&
                S::surchargeLevel(-1, -1) == -1 &&
                S::cheaperFirst(rank(0, 520.0, 0), rank(3, 480.0, 0), true) &&
                !S::cheaperFirst(rank(3, 480.0, 0), rank(0, 520.0, 0), true) &&
                S::cheaperFirst(rank(0, 518.0, 0), rank(0, 523.0, 0), true) &&
                !S::cheaperFirst(rank(0, 523.0, 0), rank(0, 518.0, 0), true) &&
                !S::cheaperFirst(rank(1, 518.001, 0), rank(1, 518.0, 0), true) &&
                !S::cheaperFirst(rank(1, 518.0, 0), rank(1, 518.001, 0), true) &&
                S::cheaperFirst(rank(3, 900.0, 0), rank(-1, 100.0, 0), true) &&
                !S::cheaperFirst(rank(-1, 100.0, 0), rank(3, 900.0, 0), true) &&
                S::cheaperFirst(rank(1, 0.0, 2000), rank(1, 0.0, 1000), false) &&
                !S::cheaperFirst(rank(1, 0.0, 1000), rank(1, 0.0, 2000), false) &&
                S::cheaperFirst(rank(0, 0.0, 1000), rank(1, 0.0, 2000), false) &&
                !S::cheaperFirst(rank(-1, 0.0, 0), rank(-1, 0.0, 0), false) &&
                !S::cheaperFirst(rank(2, 1e12, 0), rank(2, 1e12, 0), true);
            allPassed &= check(cheapest, "refinery \"Cheapest\": the lighter workload first, even at more aUEC per "
                                         "SCU refined, then the fewer aUEC per SCU (or the newer reading with nothing "
                                         "ticked), a capacity alone by its step of 100 %, and never read last");
        }

        // The percent under a station's yield: one material alone comes to
        // the station's own modifier at every station, several to what the
        // station makes of them; coloured from the best of the twenty for the
        // hold to the worst - a player's Corundum (3 December 2026), +8 at
        // Levski green, +2 and 0 yellow, -3 orange, -5 and -9 red
        {
            const int levski = refineryIndex("Levski");
            bool alone = true;
            for (int s = 0; s < SCMiner::REFINERY_COUNT; s++) {
                for (int m = 0; m < SCMiner::REFINERY_MATERIAL_COUNT; m++) {
                    const int v = SCMiner::refineryYield(s, m);
                    const std::optional<int> p = S::holdPercent(s, {{m, 1.0f}}, 0);
                    if (!p || *p != (v == SCMiner::REFINERY_NONE ? 0 : v)) alone = false;
                }
            }
            const int corundum = materialIndex("Corundum (Raw)"), gold = materialIndex("Gold (Ore)"),
                      agricium = materialIndex("Agricium (Ore)"), aluminum = materialIndex("Aluminum (Ore)");
            const std::optional<int> same = S::holdPercent(levski, {{agricium, 5.0f}, {aluminum, 3.0f}}, 0);
            const std::optional<int> mixed = S::holdPercent(levski, {{corundum, 1.0f}, {gold, 1.0f}}, 0);
            const bool percent =
                levski >= 0 && corundum >= 0 && gold >= 0 && agricium >= 0 && aluminum >= 0 && alone &&
                SCMiner::refineryYield(levski, corundum) == 8 && SCMiner::refineryYield(levski, gold) == 5 &&
                same && *same == 8 && mixed && *mixed > 5 && *mixed < 8 && !S::holdPercent(levski, {}, 0) &&
                !S::holdPercent(levski, {{corundum, 0.0f}}, 0) && S::yieldStep(8, 8, -9) == 0 &&
                S::yieldStep(6, 8, -9) == 0 && S::yieldStep(2, 8, -9) == 1 && S::yieldStep(0, 8, -9) == 1 &&
                S::yieldStep(-3, 8, -9) == 2 && S::yieldStep(-4, 8, -9) == 2 && S::yieldStep(-5, 8, -9) == 3 &&
                S::yieldStep(-9, 8, -9) == 3 && S::yieldStep(-5, -5, -5) == -1;
            allPassed &= check(percent, "the percent under a refinery's yield: one material alone its modifier at "
                                        "every station, several what the station makes of them, coloured from the "
                                        "best of the twenty to the worst - Corundum's +8 at Levski green, +2 and 0 "
                                        "yellow, -3 orange, -5 and -9 red; all alike, no colour");
        }

        // The bars over the panels, drawn the size and colour they have at
        // 5120x1440: a SETUP's red band under one, a PROCESSING's amber, the
        // station's own panel with its orange heading under it and no band,
        // a thin rule of the HUD
        cv::Mat frame(1440, 5120, CV_8UC3, cv::Scalar(30, 34, 30));
        auto bar = [&](int x, int y, int w, int h, const cv::Scalar& band) {
            cv::rectangle(frame, cv::Rect(x, y, w, h), cv::Scalar(190, 192, 188), cv::FILLED);
            cv::putText(frame, "WORK ORDER", cv::Point(x + 12, y + h - 4), cv::FONT_HERSHEY_SIMPLEX, 0.4,
                        cv::Scalar(40, 40, 40), 1);
            if (band[0] >= 0) cv::rectangle(frame, cv::Rect(x, y + h + 4, w, 36), band, cv::FILLED);
        };
        bar(1962, 274, 446, 18, cv::Scalar(41, 46, 79));
        bar(2462, 274, 444, 18, cv::Scalar(40, 77, 89));
        bar(1584, 274, 340, 18, cv::Scalar(-1, 0, 0));
        cv::putText(frame, "// MATERIAL SPECIALIZATIONS", cv::Point(1590, 322), cv::FONT_HERSHEY_SIMPLEX, 0.6,
                    cv::Scalar(40, 160, 230), 1);
        bar(4676, 46, 444, 8, cv::Scalar(8, 32, 71));
        // (in other light a bar more may come up - the station's own panel,
        // its heading tinted into a band - which its title turns away)
        const auto barsIn = [](const cv::Mat& picture, double k, bool only) {
            const std::vector<SCMiner::RefineryBar> bars = SCMiner::findRefineryBars(picture);
            const auto at = [&](int x, int width, SCMiner::RefineryBar::Band band) {
                return std::any_of(bars.begin(), bars.end(), [&](const SCMiner::RefineryBar& b) {
                    return b.band == band && std::abs(b.bar.x - x * k) <= 2 + 2 * k &&
                           std::abs(b.bar.width - width * k) <= 4 + 4 * k;
                });
            };
            return (!only || bars.size() == 2) && at(1962, 446, SCMiner::RefineryBar::Band::Setup) &&
                   at(2462, 444, SCMiner::RefineryBar::Band::Processing);
        };
        allPassed &= check(barsIn(frame, 1.0, true), "the work orders' bars found by their shape and the band under them: a "
                                               "SETUP's, a PROCESSING's, and neither the station's own panel nor a "
                                               "thin rule of the HUD");

        // ...and as other screens and other light show them: smaller (a
        // 1080 screen, or further off) and larger (4K), a little blurred,
        // darker, under a tint
        const auto madeOver = [](const cv::Mat& picture, double scale, double sigma, double gain, const cv::Scalar& tint) {
            cv::Mat out;
            cv::resize(picture, out, cv::Size(), scale, scale, scale < 1 ? cv::INTER_AREA : cv::INTER_CUBIC);
            if (sigma > 0) cv::GaussianBlur(out, out, cv::Size(), sigma);
            std::vector<cv::Mat> ch;
            cv::split(out, ch);
            for (int c = 0; c < 3; c++) ch[c].convertTo(ch[c], -1, gain * tint[c]);
            cv::merge(ch, out);
            return out;
        };
        const cv::Scalar plain(1, 1, 1), warmTint(0.92, 1.0, 1.07);
        const bool barsEverywhere = barsIn(madeOver(frame, 0.6, 0, 1, plain), 0.6, false) &&
                                    barsIn(madeOver(frame, 1.7, 0, 1, plain), 1.7, false) &&
                                    barsIn(madeOver(frame, 1.0, 1.2, 1, plain), 1.0, false) &&
                                    barsIn(madeOver(frame, 1.0, 0, 0.65, plain), 1.0, false) &&
                                    barsIn(madeOver(frame, 1.0, 0, 1, warmTint), 1.0, false);
        allPassed &= check(barsEverywhere, "...at 0.6 and 1.7 times the size, blurred, two thirds as light, and tinted "
                                           "warm");

        // Pyro's dress: a hatched block at a panel's top left, red stripes for
        // SETUP and orange for PROCESSING on near black (Checkmate) - and an
        // orange patch of the same size without stripes, as sand is, is none
        cv::Mat pyro(1440, 5120, CV_8UC3, cv::Scalar(26, 24, 30));
        auto hatch = [&](int x, int y, const cv::Scalar& ink) {
            for (int d = -40; d < 181 + 40; d += 7) {
                cv::line(pyro, cv::Point(x + d, y + 31), cv::Point(x + d + 31, y), ink, 3);
            }
            cv::rectangle(pyro, cv::Rect(x - 40, y - 2, 40, 35), cv::Scalar(26, 24, 30), cv::FILLED);
            cv::rectangle(pyro, cv::Rect(x + 181, y - 2, 40, 35), cv::Scalar(26, 24, 30), cv::FILLED);
        };
        hatch(1972, 285, cv::Scalar(42, 32, 127));
        hatch(2447, 280, cv::Scalar(68, 119, 203));
        hatch(2922, 280, cv::Scalar(106, 196, 180));
        cv::rectangle(pyro, cv::Rect(3200, 600, 181, 31), cv::Scalar(70, 110, 170), cv::FILLED);
        const auto blocksIn = [](const cv::Mat& picture, double k) {
            const std::vector<SCMiner::RefineryBar> blocks = SCMiner::findRefineryBars(picture);
            return blocks.size() == 3 && blocks[0].theme == SCMiner::RefineryBar::Theme::Pyro &&
                   blocks[0].band == SCMiner::RefineryBar::Band::Setup &&
                   blocks[1].band == SCMiner::RefineryBar::Band::Processing &&
                   blocks[2].band == SCMiner::RefineryBar::Band::Completed &&
                   std::abs(blocks[0].bar.x - 1964 * k) <= 4 + 4 * k && std::abs(blocks[0].bar.width - 446 * k) <= 8 + 8 * k;
        };
        allPassed &= check(blocksIn(pyro, 1.0), "...and Pyro's hatched blocks, red for SETUP, orange for PROCESSING and "
                                                "yellow-green for COMPLETED, taken for the bars they stand for - not an "
                                                "orange patch without stripes");
        const bool blocksEverywhere = blocksIn(madeOver(pyro, 0.6, 0, 1, plain), 0.6) &&
                                      blocksIn(madeOver(pyro, 1.7, 0, 1, plain), 1.7) &&
                                      blocksIn(madeOver(pyro, 1.0, 1.2, 1, plain), 1.0) &&
                                      blocksIn(madeOver(pyro, 1.0, 0, 0.65, plain), 1.0) &&
                                      blocksIn(madeOver(pyro, 1.0, 0, 1, warmTint), 1.0);
        allPassed &= check(blocksEverywhere, "...the blocks at 0.6 and 1.7 times the size, blurred, two thirds as light, "
                                             "and tinted warm");

        // Pyro Gateway's (Stanton): the same blocks paler, on a
        // warm ground lit between the stripes - none of it near black
        const cv::Scalar warm(48, 56, 66);
        cv::Mat gateway(1440, 5120, CV_8UC3, warm);
        auto hatchOn = [&](int x, int y, const cv::Scalar& ink) {
            for (int d = -40; d < 181 + 40; d += 7) {
                cv::line(gateway, cv::Point(x + d, y + 31), cv::Point(x + d + 31, y), ink, 3);
            }
            cv::rectangle(gateway, cv::Rect(x - 40, y - 2, 40, 35), warm, cv::FILLED);
            cv::rectangle(gateway, cv::Rect(x + 181, y - 2, 40, 35), warm, cv::FILLED);
        };
        hatchOn(2008, 280, cv::Scalar(40, 30, 130));
        hatchOn(2492, 280, cv::Scalar(60, 100, 170));
        cv::rectangle(gateway, cv::Rect(3200, 600, 181, 31), cv::Scalar(60, 100, 170), cv::FILLED);
        const std::vector<SCMiner::RefineryBar> pale = SCMiner::findRefineryBars(gateway);
        const bool paleFound = pale.size() == 2 && pale[0].band == SCMiner::RefineryBar::Band::Setup &&
                               pale[1].band == SCMiner::RefineryBar::Band::Processing;
        allPassed &= check(paleFound, "...Pyro Gateway's paler blocks on a ground lit between the stripes as well - "
                                      "and still no patch without stripes");

        // The book: a quote read once, the order it became read twice - then
        // a minute later, a garbled reading, another station, a second order
        using SCMiner::RefineryBar;
        using SCMiner::RefineryPanel;
        using SCMiner::RefineryScreen;
        auto row = [](const char* material, int quality, int quantity, int yield) {
            SCMiner::RefineryRow r;
            r.material = material;
            r.quality = quality;
            r.quantity = quantity;
            r.yield = yield;
            return r;
        };
        RefineryPanel setup;
        setup.kind = RefineryBar::Band::Setup;
        setup.method = "Pyrometric Chromalysis";
        setup.cost = 194;
        setup.seconds = 442;
        setup.rows = {row("Iron (Ore)", 325, 236, -1), row("Iron (Ore)", 874, 484, 235)};
        RefineryPanel running;
        running.kind = RefineryBar::Band::Processing;
        running.order = 1;
        running.rows = {row("Iron (Ore)", 874, -1, 235)};
        auto screen = [](std::vector<RefineryPanel> panels) {
            RefineryScreen s;
            s.panels = std::move(panels);
            return s;
        };
        auto at = [](RefineryPanel p, int seconds) {
            p.seconds = seconds;
            return p;
        };
        const long long t0 = 1791304360;
        SCMiner::RefineryOrderBook book;
        book.take("Levski", screen({setup}), t0);
        const bool once = !book.take("Levski", screen({at(running, 440)}), t0 + 4) && book.orders().empty();
        const bool twice = book.take("Levski", screen({at(running, 439)}), t0 + 5) && book.orders().size() == 1;
        const SCMiner::RefineryOrder first = book.orders().empty() ? SCMiner::RefineryOrder() : book.orders()[0];
        const bool quoted = first.number == 1 && first.due == t0 + 444 && first.method == "Pyrometric Chromalysis" &&
                            first.cost == 194 && first.seconds == 442 && first.placed == t0 + 2 && first.yieldTotal() == 235 &&
                            first.parts.size() == 1 && first.parts[0].quantity == 484 && first.complete();
        book.take("Levski", screen({at(running, 380)}), t0 + 64);
        const bool later = !book.take("Levski", screen({at(running, 379)}), t0 + 65) && book.orders().size() == 1;
        RefineryPanel garbled = at(running, 378);
        garbled.rows[0].quality = -1;
        const bool notGarbled = !book.take("Levski", screen({garbled}), t0 + 66) &&
                                !book.take("Levski", screen({garbled}), t0 + 67) && book.orders().size() == 1;
        const bool notElsewhere = !book.take("Checkmate", screen({at(running, 300)}), t0 + 144) &&
                                  book.orders().size() == 1;
        RefineryPanel second = running;
        second.order = 2;
        second.rows = {row("Iron (Ore)", 325, -1, 114)};
        book.take("Levski", screen({at(running, 300), at(second, 209)}), t0 + 144);
        book.take("Levski", screen({at(running, 299), at(second, 208)}), t0 + 145);
        const bool another = book.orders().size() == 2 && book.sorted()[0].number == 2 && book.sorted()[0].method.empty();
        const TempFolder orders("refinery_orders");
        const std::filesystem::path file = orders.made() / "refinery_orders.txt";
        SCMiner::RefineryOrderBook again;
        const bool handed = book.markHanded(0, t0 + 500) && !book.markHanded(0, t0 + 501);
        const bool kept = handed && book.save(file) && again.load(file) && again.orders().size() == 2 &&
                          again.orders()[0].parts.size() == 1 && again.orders()[0].parts[0].material == "Iron (Ore)" &&
                          again.orders()[0].parts[0].quantity == 484 && again.orders()[0].handed == t0 + 500 &&
                          !again.orders()[1].complete() &&
                          again.orders()[0].cost == 194 && again.orders()[0].due == t0 + 444 && again.remove(0) &&
                          again.orders().size() == 1 && again.orders()[0].number == 2;
        // A long list scrolls: an order of four parts looked at in two halves,
        // its quote's list showing the last rows only - one order, four parts,
        // the quote on it; and an Iron quality Iron does not come in dropped
        SCMiner::RefineryOrderBook scrolled;
        RefineryPanel bigQuote = setup;
        bigQuote.cost = 1210;
        bigQuote.seconds = 3600;
        bigQuote.rows = {row("Gold (Ore)", 553, 120, 54), row("Copper (Ore)", 652, 300, 135)};
        RefineryPanel top = running;
        top.order = 3;
        top.rows = {row("Quantainium (Raw)", 669, -1, 210), row("Bexalite (Raw)", 756, -1, 88)};
        RefineryPanel bottom = top;
        bottom.rows = {row("Gold (Ore)", 553, -1, 54), row("Copper (Ore)", 652, -1, 135)};
        scrolled.take("Checkmate", screen({bigQuote}), t0);
        scrolled.take("Checkmate", screen({at(top, 3597)}), t0 + 3);
        scrolled.take("Checkmate", screen({at(top, 3596)}), t0 + 4);
        scrolled.take("Checkmate", screen({at(bottom, 3594)}), t0 + 6);
        scrolled.take("Checkmate", screen({at(bottom, 3593)}), t0 + 7);
        // Done and collected (Checkmate): COMPLETED marks both
        // orders done; one left off a look stays without the notice; under
        // "WORK ORDER DELIVERED", with the other moved up to number 1, the
        // first comes off on the second look - and the last over an empty
        // list, while an order still running stays
        SCMiner::RefineryOrderBook pickup;
        RefineryPanel one = running;
        RefineryPanel two = running;
        two.order = 2;
        two.rows = {row("Iron (Ore)", 664, -1, 52), row("Torite (Ore)", 873, -1, 31)};
        RefineryPanel three = running;
        three.order = 3;
        three.rows = {row("Gold (Ore)", 553, -1, 54)};
        pickup.take("Checkmate", screen({at(one, 300), at(two, 200), at(three, 4000)}), t0);
        pickup.take("Checkmate", screen({at(one, 299), at(two, 199), at(three, 3999)}), t0 + 1);
        auto done = [](RefineryPanel p, int number) {
            p.kind = RefineryBar::Band::Completed;
            p.order = number;
            p.seconds = -1;
            return p;
        };
        pickup.take("Checkmate", screen({done(one, 1), done(two, 2)}), t0 + 400);
        pickup.take("Checkmate", screen({done(one, 1), done(two, 2)}), t0 + 401);
        const bool bothDone = pickup.orders().size() == 3 && pickup.orders()[0].completed == t0 + 401 &&
                              pickup.orders()[1].completed == t0 + 401 && pickup.orders()[2].completed == 0 &&
                              pickup.anyDone(t0 + 401);
        pickup.take("Checkmate", screen({done(two, 1)}), t0 + 402);
        pickup.take("Checkmate", screen({done(two, 1)}), t0 + 403);
        const bool notWithoutNotice = pickup.orders().size() == 3;
        // ...under the notice with neither panel read, no telling which of
        // the two went: both stay; the other read, the first comes off
        RefineryScreen unread;
        unread.delivered = true;
        pickup.take("Checkmate", unread, t0 + 404);
        const bool notOnOneLook = pickup.orders().size() == 3;
        pickup.take("Checkmate", unread, t0 + 405);
        const bool notWhenUnsure = pickup.orders().size() == 3;
        RefineryScreen delivered = screen({done(two, 1)});
        delivered.delivered = true;
        pickup.take("Checkmate", delivered, t0 + 406);
        const bool firstOff = pickup.orders().size() == 2 && pickup.orders()[0].parts.size() == 2 &&
                              pickup.orders()[0].number == 1;
        // ...and one notice takes one: the last stays while it stands
        pickup.take("Checkmate", unread, t0 + 407);
        pickup.take("Checkmate", unread, t0 + 408);
        const bool oneEach = pickup.orders().size() == 2;
        RefineryScreen emptied;
        emptied.delivered = true;
        pickup.take("Checkmate", emptied, t0 + 430);
        pickup.take("Checkmate", emptied, t0 + 431);
        const bool lastOff = pickup.orders().size() == 1 && pickup.orders()[0].completed == 0 &&
                             pickup.orders()[0].parts[0].material == "Gold (Ore)";
        allPassed &= check(bothDone && notWithoutNotice && notOnOneLook && notWhenUnsure && firstOff && oneEach && lastOff,
                           "work orders done and collected: COMPLETED marks them done; under WORK ORDER DELIVERED "
                           "the one the list no longer shows comes off on the second look - one for each notice, "
                           "none while there is no telling which - the last one over an empty list; not without "
                           "the notice, nor one still running");
        const bool oneOrder = scrolled.orders().size() == 1 && scrolled.orders()[0].parts.size() == 4 &&
                              scrolled.orders()[0].yieldTotal() == 487 && scrolled.orders()[0].cost == 1210 &&
                              scrolled.orders()[0].method == "Pyrometric Chromalysis";
        const bool bands = SCMiner::refineryQualityFits("Iron (Ore)", 874) &&
                           !SCMiner::refineryQualityFits("Iron (Ore)", 674) &&
                           SCMiner::refineryQualityFits("Aluminum (Ore)", 511) &&
                           SCMiner::refineryQualityFits("Raw Ice", 561) &&
                           SCMiner::refineryQualityFits("Construction Rubble", 123);
        allPassed &= check(oneOrder && bands, "a long list scrolled through: one order of all its parts, with the quote "
                                              "whose list showed only some of them; a quality its ore does not come in "
                                              "is no reading");
        // Two set up one after the other, the second's quote read before the
        // first order was: each order its own quote - not the newest for both
        // (one job went to UEX, the other did not, 15 October 2026)
        SCMiner::RefineryOrderBook pair;
        RefineryPanel quoteB = setup;
        quoteB.cost = 201;
        quoteB.seconds = 470;
        quoteB.rows = {row("Iron (Ore)", 874, 500, 243)};
        RefineryPanel orderB = running;
        orderB.order = 2;
        orderB.rows = {row("Iron (Ore)", 874, -1, 243)};
        pair.take("Levski", screen({setup}), t0);
        pair.take("Levski", screen({quoteB}), t0 + 22);
        pair.take("Levski", screen({at(running, 415), at(orderB, 464)}), t0 + 30);
        pair.take("Levski", screen({at(running, 414), at(orderB, 463)}), t0 + 31);
        const bool eachOwn = pair.orders().size() == 2 && pair.orders()[0].cost == 194 && pair.orders()[0].complete() &&
                             pair.orders()[0].placed == t0 + 3 && pair.orders()[1].cost == 201 &&
                             pair.orders()[1].complete() && pair.orders()[1].placed == t0 + 24;
        // ...the same job set up twice: two quotes, an order each
        SCMiner::RefineryOrderBook twin;
        RefineryPanel running2 = running;
        running2.order = 2;
        twin.take("Levski", screen({setup}), t0);
        twin.take("Levski", screen({at(running, 440)}), t0 + 4);
        twin.take("Levski", screen({at(running, 439)}), t0 + 5);
        twin.take("Levski", screen({at(running, 430), setup}), t0 + 14);
        twin.take("Levski", screen({at(running, 425), at(running2, 440)}), t0 + 19);
        twin.take("Levski", screen({at(running, 424), at(running2, 439)}), t0 + 20);
        const bool twins = twin.orders().size() == 2 && twin.orders()[0].complete() && twin.orders()[1].complete() &&
                           twin.orders()[1].placed == t0 + 17;
        // ...an order first read five minutes after it was placed, the player
        // gone at once: its quote by its time and a part in common - none
        // without one, and the record says why
        SCMiner::RefineryOrderBook late;
        late.take("Levski", screen({setup}), t0);
        late.take("Levski", screen({at(running, 145)}), t0 + 300);
        late.take("Levski", screen({at(running, 144)}), t0 + 301);
        const bool lateQuoted = late.orders().size() == 1 && late.orders()[0].complete() && late.orders()[0].placed == t0 + 3;
        SCMiner::RefineryOrderBook stranger;
        RefineryPanel gold = running;
        gold.rows = {row("Gold (Ore)", 553, -1, 54)};
        stranger.take("Levski", screen({setup}), t0);
        stranger.take("Levski", screen({at(gold, 145)}), t0 + 300);
        stranger.take("Levski", screen({at(gold, 144)}), t0 + 301);
        const std::vector<std::string> notes = stranger.takeNotes();
        const bool unquoted = stranger.orders().size() == 1 && stranger.orders()[0].method.empty() && notes.size() == 2 &&
                          notes[0].find("quote at Levski: Pyrometric Chromalysis, 194 aUEC, 442 s") == 0 &&
                          notes[1].find("without a quote (1 quote at the station, none fits its time)") !=
                              std::string::npos &&
                          notes[1].find("lacks its method") != std::string::npos && stranger.takeNotes().empty();
        allPassed &= check(eachOwn && twins && lateQuoted && unquoted,
                           "quotes kept for their orders: two set up one after the other each to its own, the same job "
                           "twice two, an order read five minutes on still its own - not one without a part in common, "
                           "and the record says why");
        // From an hour up the terminal gives the time left to the nearest
        // minute. Checkmate, 8 November 2026: an order read as number 2,
        // 24 s later as number 1 (the one before it collected) with its time
        // 23 s on - one order, not a second beside it; the other order read
        // then its own
        SCMiner::RefineryOrderBook rounded;
        RefineryPanel quoteBig = setup;
        quoteBig.cost = 133210;
        quoteBig.seconds = 15240;
        quoteBig.rows = {row("Stileron (Ore)", 330, 5916, 2662), row("Stileron (Ore)", 517, 622, 279),
                         row("Stileron (Ore)", 681, 612, 275)};
        RefineryPanel big = running;
        big.order = 2;
        big.rows = {row("Stileron (Ore)", 330, -1, 2662), row("Stileron (Ore)", 517, -1, 279),
                    row("Stileron (Ore)", 681, -1, 275)};
        RefineryPanel quoteSmall = setup;
        quoteSmall.cost = 10474;
        quoteSmall.seconds = 1854;
        quoteSmall.rows = {row("Stileron (Ore)", 747, 558, 253)};
        RefineryPanel small2 = running;
        small2.order = 2;
        small2.rows = {row("Stileron (Ore)", 747, -1, 253)};
        const long long t1 = 1794139300;
        rounded.take("Checkmate", screen({quoteBig}), t1);
        rounded.take("Checkmate", screen({at(big, 15180)}), t1 + 48);
        rounded.take("Checkmate", screen({at(big, 15180)}), t1 + 49);
        rounded.take("Checkmate", screen({quoteSmall}), t1 + 60);
        RefineryPanel bigUp = big;
        bigUp.order = 1;
        rounded.take("Checkmate", screen({at(bigUp, 15180), at(small2, 1844)}), t1 + 72);
        rounded.take("Checkmate", screen({at(bigUp, 15180), at(small2, 1843)}), t1 + 73);
        const auto& roundedOrders = rounded.orders();
        const bool oneEachRounded = roundedOrders.size() == 2 && roundedOrders[0].number == 1 &&
                                    roundedOrders[0].due == t1 + 49 + 15180 && roundedOrders[0].cost == 133210 &&
                                    roundedOrders[1].number == 2 && roundedOrders[1].cost == 10474;
        // ...its quote although the two roundings put it placed 39 s before
        // the quote was last seen (from 15 s it went without)
        SCMiner::RefineryOrderBook early;
        RefineryPanel quoteIron = setup;
        quoteIron.seconds = 7260;
        quoteIron.rows = {row("Iron (Ore)", 874, 484, 235)};
        early.take("Levski", screen({quoteIron}), t1);
        early.take("Levski", screen({at(running, 7200)}), t1 + 20);
        early.take("Levski", screen({at(running, 7200)}), t1 + 21);
        const bool roundedQuote = early.orders().size() == 1 && early.orders()[0].complete() &&
                                  early.orders()[0].placed == t1 - 39;
        // ...two alike set up half a minute apart still two, each with its
        // quote; and a long list scrolled to other parts half a minute on
        // still the one order
        SCMiner::RefineryOrderBook alike;
        RefineryPanel running2Long = running;
        running2Long.order = 2;
        alike.take("Levski", screen({quoteIron}), t1);
        alike.take("Levski", screen({at(running, 7260)}), t1 + 5);
        alike.take("Levski", screen({at(running, 7260)}), t1 + 6);
        alike.take("Levski", screen({quoteIron}), t1 + 30);
        alike.take("Levski", screen({at(running, 7200), at(running2Long, 7260)}), t1 + 35);
        alike.take("Levski", screen({at(running, 7200), at(running2Long, 7260)}), t1 + 36);
        const bool alikeTwo = alike.orders().size() == 2 && alike.orders()[0].number == 1 &&
                              alike.orders()[1].number == 2 && alike.orders()[0].complete() &&
                              alike.orders()[1].complete();
        SCMiner::RefineryOrderBook scrolledLong;
        RefineryPanel topLong = running;
        topLong.order = 3;
        topLong.rows = {row("Quantainium (Raw)", 669, -1, 210), row("Bexalite (Raw)", 756, -1, 88)};
        RefineryPanel bottomLong = topLong;
        bottomLong.rows = {row("Gold (Ore)", 553, -1, 54), row("Copper (Ore)", 652, -1, 135)};
        scrolledLong.take("Checkmate", screen({at(topLong, 7200)}), t1);
        scrolledLong.take("Checkmate", screen({at(topLong, 7200)}), t1 + 1);
        scrolledLong.take("Checkmate", screen({at(bottomLong, 7140)}), t1 + 40);
        scrolledLong.take("Checkmate", screen({at(bottomLong, 7140)}), t1 + 41);
        const bool scrolledOne = scrolledLong.orders().size() == 1 && scrolledLong.orders()[0].parts.size() == 4;
        allPassed &= check(oneEachRounded && roundedQuote && alikeTwo && scrolledOne,
                           "work orders of an hour and more, their time to the minute: one read under a smaller number "
                           "half a minute on still one, scrolled to other parts too; its quote despite the rounding; "
                           "two alike set up one after the other still two");
        allPassed &= check(once && twice && quoted && later && notGarbled && notElsewhere && another && kept,
                           "the work orders' book: an order taken on the second reading that agrees, with the quote "
                           "read before it and what went in; the same order later only kept; a garbled reading, "
                           "another station's nothing; a second order beside it, not whole without a quote; saved "
                           "with its handover to UEX, loaded and one ticked off");
        // Salvage: the Vulture's, the Fortune's and the Salvation's go in as
        // Construction Rubble, the Reclaimer's as Construction Salvage, and
        // PROCESSING names both CONSTRUCTION MATERIALS, read as Construction
        // Salvage. An order of rubble under the quote's name for it, read at
        // once or five minutes on, one part at every look and when done; an
        // order of both, at one quality (salvage has none: 0), two parts that
        // stay apart
        RefineryPanel rubbleQuote = setup;
        rubbleQuote.cost = 2190;
        rubbleQuote.seconds = 1824;
        rubbleQuote.rows = {row("Construction Rubble", 0, 4560, 684)};
        RefineryPanel rubbleOrder = running;
        rubbleOrder.rows = {row("Construction Salvage", 0, -1, 684)};
        RefineryPanel rubbleDone = rubbleOrder;
        rubbleDone.kind = RefineryBar::Band::Completed;
        SCMiner::RefineryOrderBook rubble;
        rubble.take("Levski", screen({rubbleQuote}), t0);
        rubble.take("Levski", screen({at(rubbleOrder, 1822)}), t0 + 4);
        rubble.take("Levski", screen({at(rubbleOrder, 1821)}), t0 + 5);
        rubble.take("Levski", screen({at(rubbleOrder, 1760)}), t0 + 66);
        rubble.take("Levski", screen({at(rubbleOrder, 1759)}), t0 + 67);
        rubble.take("Levski", screen({rubbleDone}), t0 + 1900);
        rubble.take("Levski", screen({rubbleDone}), t0 + 1901);
        const bool rubbleOne = rubble.orders().size() == 1 && rubble.orders()[0].complete() &&
                               rubble.orders()[0].completed == t0 + 1901 && rubble.orders()[0].parts.size() == 1 &&
                               rubble.orders()[0].parts[0].material == "Construction Rubble" &&
                               rubble.orders()[0].parts[0].quantity == 4560;
        SCMiner::RefineryOrderBook rubbleLate;
        rubbleLate.take("Levski", screen({rubbleQuote}), t0);
        rubbleLate.take("Levski", screen({at(rubbleOrder, 1527)}), t0 + 300);
        rubbleLate.take("Levski", screen({at(rubbleOrder, 1526)}), t0 + 301);
        const bool rubbleLater = rubbleLate.orders().size() == 1 && rubbleLate.orders()[0].complete() &&
                                 rubbleLate.orders()[0].parts.size() == 1 &&
                                 rubbleLate.orders()[0].parts[0].material == "Construction Rubble";
        RefineryPanel bothQuote = rubbleQuote;
        bothQuote.rows = {row("Construction Salvage", 0, 9120, 1368), row("Construction Rubble", 0, 4560, 684)};
        RefineryPanel bothOrder = rubbleOrder;
        bothOrder.rows = {row("Construction Salvage", 0, -1, 1368), row("Construction Salvage", 0, -1, 684)};
        SCMiner::RefineryOrderBook both;
        both.take("Levski", screen({bothQuote}), t0);
        both.take("Levski", screen({at(bothOrder, 1822)}), t0 + 4);
        both.take("Levski", screen({at(bothOrder, 1821)}), t0 + 5);
        both.take("Levski", screen({at(bothOrder, 1760)}), t0 + 66);
        const bool bothKept = !both.take("Levski", screen({at(bothOrder, 1759)}), t0 + 67);
        const std::vector<SCMiner::RefineryOrder::Part> bothParts =
            both.orders().size() == 1 ? both.orders()[0].parts : std::vector<SCMiner::RefineryOrder::Part>();
        auto onePart = [&](const char* material, int quantity, int yield) {
            int n = 0;
            for (const SCMiner::RefineryOrder::Part& p : bothParts) {
                if (p.material == material && p.quantity == quantity && p.yield == yield) n++;
            }
            return n == 1;
        };
        const bool bothTwo = bothKept && bothParts.size() == 2 && both.orders()[0].complete() &&
                             onePart("Construction Rubble", 4560, 684) && onePart("Construction Salvage", 9120, 1368);
        allPassed &= check(rubbleOne && rubbleLater && bothTwo,
                           "salvage, CONSTRUCTION MATERIALS under PROCESSING: an order of Construction Rubble under "
                           "the name its quote gives it, read at once or five minutes on, one part at every look and "
                           "when done; one of rubble and salvage alike two parts that stay apart");
        // Construction Pieces, salvage's third form, the same way; and an
        // order whose quote was read without its rows - a material left
        // out, the game's warning laid over the list as the bill came up
        // (CRU-L1, 22 November 2026) - named by the one form of salvage the
        // list held before, with its amount; with two forms on the list, no
        // telling which
        const std::string cru = "CRU-L1 Ambitious Dream Station";
        RefineryPanel piecesQuote = rubbleQuote;
        piecesQuote.cost = 383;
        piecesQuote.seconds = 524;
        piecesQuote.rows = {row("Construction Pieces", 0, 800, 160)};
        RefineryPanel piecesOrder = running;
        piecesOrder.rows = {row("Construction Salvage", 0, -1, 160)};
        SCMiner::RefineryOrderBook pieces;
        pieces.take(cru, screen({piecesQuote}), t0);
        pieces.take(cru, screen({at(piecesOrder, 521)}), t0 + 3);
        pieces.take(cru, screen({at(piecesOrder, 520)}), t0 + 4);
        auto onlyPart = [](const SCMiner::RefineryOrderBook& b, const char* material, int quantity) {
            return b.orders().size() == 1 && b.orders()[0].parts.size() == 1 &&
                   b.orders()[0].parts[0].material == material && b.orders()[0].parts[0].quantity == quantity &&
                   b.orders()[0].parts[0].yield == 160;
        };
        RefineryPanel listed = setup;
        listed.method.clear();
        listed.cost = -1;
        listed.seconds = -1;
        listed.rows = {row("Construction Pieces", 0, 800, -1), row("Raw Silicon", 310, 223, -1)};
        RefineryPanel covered = piecesQuote;
        covered.rows.clear();
        SCMiner::RefineryOrderBook named;
        named.take(cru, screen({listed}), t0 - 10);
        named.take(cru, screen({covered}), t0);
        named.take(cru, screen({at(piecesOrder, 521)}), t0 + 3);
        named.take(cru, screen({at(piecesOrder, 520)}), t0 + 4);
        RefineryPanel listedTwo = listed;
        listedTwo.rows = {row("Construction Pieces", 0, 800, -1), row("Construction Rubble", 0, 400, -1)};
        SCMiner::RefineryOrderBook unnamed;
        unnamed.take(cru, screen({listedTwo}), t0 - 10);
        unnamed.take(cru, screen({covered}), t0);
        unnamed.take(cru, screen({at(piecesOrder, 521)}), t0 + 3);
        unnamed.take(cru, screen({at(piecesOrder, 520)}), t0 + 4);
        allPassed &= check(onlyPart(pieces, "Construction Pieces", 800) && pieces.orders()[0].complete() &&
                               onlyPart(named, "Construction Pieces", 800) && named.orders()[0].cost == 383 &&
                               onlyPart(unnamed, "Construction Salvage", -1),
                           "salvage's third form, Construction Pieces, as the rubble; an order whose quote was read "
                           "without its rows named by the one form of salvage the list held, with its amount, and "
                           "not where the list held two");
    }

    // --- A work order as a calendar entry for the phone's camera
    //     (refineryOrderEvent, the Refinery window's QR code): the moment it
    //     is done in UTC, a reminder then, small enough to scan ---
    {
        SCMiner::RefineryOrder order;
        order.station = "Checkmate";
        order.number = 1;
        order.parts = {{"Quantainium (Raw)", 612, 312}, {"Gold (Ore)", 553, 41}};
        order.due = 1794055440;   // 7 November 2026, 12:44:00 UTC: 13:44 in Berlin, winter time
        const std::string entry = SCMiner::refineryOrderEvent(order);
        const bool exact = entry == "BEGIN:VEVENT\r\n"
                                    "SUMMARY:Checkmate: Quantainium\\, Gold ready\r\n"
                                    "DTSTART:20261107T124400Z\r\n"
                                    "DTEND:20261107T125900Z\r\n"
                                    "BEGIN:VALARM\r\n"
                                    "TRIGGER:PT0M\r\n"
                                    "ACTION:DISPLAY\r\n"
                                    "DESCRIPTION:Refinery work order\r\n"
                                    "END:VALARM\r\n"
                                    "END:VEVENT";
        // summer time, and a quarter of an hour into the next day, month, year
        SCMiner::RefineryOrder summer = order;
        summer.station = "Levski";
        summer.parts = {{"Iron (Ore)", 874, 235}};
        summer.due = 1785541800;   // 31 July 2026, 23:50 UTC: 1:50 on 1 August in Berlin, summer time
        const std::string july = SCMiner::refineryOrderEvent(summer);
        SCMiner::RefineryOrder newYear = order;
        newYear.due = 1798761570;  // 31 December 2026, 23:59:30 UTC
        const std::string december = SCMiner::refineryOrderEvent(newYear);
        const bool utc =
            july.find("\r\nSUMMARY:Levski: Iron ready\r\nDTSTART:20260731T235000Z\r\nDTEND:20260801T000500Z\r\n") !=
                std::string::npos &&
            december.find("\r\nDTSTART:20261231T235930Z\r\nDTEND:20270101T001430Z\r\n") != std::string::npos;
        // many materials: as many named as fit, the rest counted - for the
        // longest station's name eight long ones, one of them named
        SCMiner::RefineryOrder many = summer;
        many.parts.clear();
        for (const char* m : {"Agricium (Ore)", "Beryl (Raw)", "Gold (Ore)", "Laranite (Raw)", "Taranite (Raw)",
                              "Bexalite (Raw)", "Borase (Ore)"}) {
            many.parts.push_back({m, 500, 100});
        }
        const std::string seven = SCMiner::refineryOrderEvent(many);
        SCMiner::RefineryOrder longest = many;
        longest.station = "MIC-L1 Shallow Frontier Station";
        longest.parts.clear();
        for (const char* m : {"Construction Salvage", "Construction Rubble", "Hephaestanite", "Quantainium (Raw)",
                              "Lindinium (Ore)", "Savrilium (Ore)", "Stileron (Ore)", "Aslarite (Raw)"}) {
            longest.parts.push_back({m, 500, 100});
        }
        const std::string eight = SCMiner::refineryOrderEvent(longest);
        const bool counted =
            seven.find("\r\nSUMMARY:Levski: Agricium\\, Beryl\\, Gold\\, Laranite\\, Taranite +2 ready\r\n") !=
                std::string::npos &&
            eight.find("\r\nSUMMARY:MIC-L1 Shallow Frontier Station: Construction Salvage +7 ready\r\n") !=
                std::string::npos;
        // every line ended by CRLF but the last, none longer than 75 octets
        // (RFC 5545 folds longer ones), no stray CR or LF
        bool lines = true;
        size_t count = 0;
        for (const std::string& e : {entry, july, december, seven, eight}) {
            size_t start = 0;
            while (true) {
                const size_t end = e.find("\r\n", start);
                const std::string line = e.substr(start, end == std::string::npos ? std::string::npos : end - start);
                lines = lines && !line.empty() && line.size() <= 75 && line.find_first_of("\r\n") == std::string::npos;
                count++;
                if (end == std::string::npos) break;
                start = end + 2;
            }
        }
        // ...and a code a camera reads off the screen at ECC MEDIUM: 57
        // modules a side for the example (version 10), 61 at most (11)
        int n = 0, most = 0;
        SCMiner::PhoneServer::qrCode(entry, n);
        for (const std::string& e : {seven, eight}) {
            int side = 0;
            SCMiner::PhoneServer::qrCode(e, side);
            most = (side > 0 && most >= 0) ? (std::max)(most, side) : -1;
        }
        allPassed &= check(exact, "a work order as a calendar entry for the phone: a VEVENT done at its moment, a quarter "
                                  "of an hour long, a reminder at its start");
        allPassed &= check(utc, "...its times in UTC, whatever the clock here: in summer time, and a quarter of an hour "
                                "into the next day, month and year");
        allPassed &= check(counted && lines && count == 50 && eight.size() <= 251 && n == 57 && most > 0 && most <= 61,
                           "...as many materials named as fit, the rest counted; lines in CRLF, none over 75 octets; a "
                           "QR code of " + std::to_string(n) + " modules a side, " + std::to_string(most) +
                               " at most (" + std::to_string(eight.size()) + " bytes)");
    }

    // --- Which work order a Calendar button in the Refinery window is for
    //     (refineryOrderKey): two at one station read under the same number,
    //     as at Checkmate on 8 November 2026, are two; one looked at again -
    //     its number moved up, its time read a minute off, a part more - is
    //     the same ---
    {
        SCMiner::RefineryOrder big;
        big.station = "Checkmate";
        big.number = 2;
        big.placed = 1794139337;
        big.due = 1794154577;
        big.parts = {{"Stileron (Ore)", 330, 2662}, {"Stileron (Ore)", 517, 279}, {"Stileron (Ore)", 681, 275}};
        SCMiner::RefineryOrder quick;
        quick.station = "Checkmate";
        quick.number = 2;
        quick.placed = 1794139363;
        quick.due = 1794141217;
        quick.parts = {{"Stileron (Ore)", 747, 253}};
        SCMiner::RefineryOrder later = big;
        later.number = 1;
        later.due += 60;
        later.parts[0].yield = 2660;
        later.parts.push_back({"Stileron (Ore)", 874, 12});
        // ...and two read without their quote, so with no time placed: told
        // apart by when they are done
        SCMiner::RefineryOrder bare = big, bareToo = big;
        bare.placed = bareToo.placed = 0;
        bareToo.due += 3600;
        const std::string key = SCMiner::refineryOrderKey(big);
        const bool two = key != SCMiner::refineryOrderKey(quick) &&
                         SCMiner::refineryOrderKey(bare) != SCMiner::refineryOrderKey(bareToo);
        const bool same = key == SCMiner::refineryOrderKey(later);
        allPassed &= check(two && same, "which work order a Calendar button is for: two at one station under the same "
                                        "number are two, one looked at again - another number, a minute off, a part "
                                        "more - is the same");
    }
}

void checkRefineryTables(bool& allPassed) {
    // --- refinery table ---
    // The station bonuses are the one table in the app that is not in the
    // game files, so what can be checked is checked: that every station
    // points at a profile that exists, that the lookup cannot walk off
    // either end, and that a value picked by hand is still where it was.
    {
        int bad = 0;
        for (int s = 0; s < SCMiner::REFINERY_COUNT; s++) {
            const int p = SCMiner::REFINERIES[s].profile;
            if (p < 0 || p >= SCMiner::REFINERY_PROFILE_COUNT) bad++;
        }
        allPassed &= check(bad == 0, "Every refinery points at a profile that exists");
        allPassed &= check(
            SCMiner::refineryYield(-1, 0) == SCMiner::REFINERY_NONE &&
            SCMiner::refineryYield(SCMiner::REFINERY_COUNT, 0) == SCMiner::REFINERY_NONE &&
            SCMiner::refineryYield(0, -1) == SCMiner::REFINERY_NONE &&
            SCMiner::refineryYield(0, SCMiner::REFINERY_MATERIAL_COUNT) == SCMiner::REFINERY_NONE,
            "Refinery lookup answers NONE outside the table");
        const int titanium = materialIndex("Titanium (Ore)"), icarus = refineryIndex("MIC-L5 Modern Icarus Station");
        allPassed &= check(titanium >= 0 && icarus >= 0 &&
                           SCMiner::refineryYield(icarus, titanium) == 13,
                           "MIC-L5 still refines Titanium at +13");
        // ...and the three the extract leaves out and the terminal shows
        // (gen_refineries.py CORRECTIONS): Lindinium is best at MIC-L5, not
        // at Levski's +4
        {
            const int lindinium = materialIndex("Lindinium (Ore)"), savrilium = materialIndex("Savrilium (Ore)"),
                      torite = materialIndex("Torite (Ore)");
            int best = -1, bestValue = SCMiner::REFINERY_NONE;
            for (int s = 0; s < SCMiner::REFINERY_COUNT && lindinium >= 0; s++) {
                const int v = SCMiner::refineryYield(s, lindinium);
                if (v != SCMiner::REFINERY_NONE && (bestValue == SCMiner::REFINERY_NONE || v > bestValue)) {
                    bestValue = v;
                    best = s;
                }
            }
            allPassed &= check(icarus >= 0 && lindinium >= 0 && savrilium >= 0 && torite >= 0 &&
                                   SCMiner::refineryYield(icarus, lindinium) == 7 &&
                                   SCMiner::refineryYield(icarus, savrilium) == 6 &&
                                   SCMiner::refineryYield(icarus, torite) == 8 && best == icarus,
                               "MIC-L5 refines Lindinium +7, Savrilium +6, Torite +8 as its terminal does, and is "
                               "the best for Lindinium");
        }
        // Every Pyro station runs one profile - the shape that says these
        // are the game's own numbers rather than somebody's measurements
        int pyroProfile = -1, pyroOdd = 0;
        for (int s = 0; s < SCMiner::REFINERY_COUNT; s++) {
            if (std::string(SCMiner::REFINERIES[s].system) != "Pyro") continue;
            if (pyroProfile < 0) pyroProfile = SCMiner::REFINERIES[s].profile;
            else if (SCMiner::REFINERIES[s].profile != pyroProfile) pyroOdd++;
        }
        allPassed &= check(pyroProfile >= 0 && pyroOdd == 0, "Every Pyro refinery shares one profile");
    }

    // --- refining: the numbers against the game's own words ---
    //
    // The factors come from Regolith Co.'s tables, which nothing here can
    // verify directly. What CAN be verified is that they say the same thing
    // as global.ini, which rates every method in words - and they do, on all
    // three axes for all nine. That agreement is the whole reason these
    // numbers are in the app, so it is asserted rather than remembered.
    {
        // The three tiers the rebalance left intact: yield 1 / 0.85 / 0.70,
        // cost 1 / 2 / 6, and nine time steps from 0.125 to 12. Measured off
        // nine in-game work orders and unchanged from the source tables, which
        // is why those tables are still worth having.
        {
            std::set<int> yields, costs;
            for (int i = 0; i < SCMiner::REFINING_METHOD_COUNT; i++) {
                yields.insert((int)std::lround(SCMiner::REFINING_METHODS[i].yield * 100));
                costs.insert((int)std::lround(SCMiner::REFINING_METHODS[i].cost));
            }
            allPassed &= check(yields == std::set<int>{70, 85, 100} &&
                               costs == std::set<int>{1, 2, 6},
                               "The method tiers are yield 1/0.85/0.70 and cost 1/2/6");
        }

        // The slowest method really is the slowest, and the fastest fastest
        float slowest = 0.0f, fastest = 1e9f;
        const char* slowName = "";
        for (int i = 0; i < SCMiner::REFINING_METHOD_COUNT; i++) {
            const auto& m = SCMiner::REFINING_METHODS[i];
            if (m.time > slowest) { slowest = m.time; slowName = m.name; }
            fastest = (std::min)(fastest, m.time);
        }
        allPassed &= check(std::string(slowName) == "Dinyx Solventation" && slowest == 12.0f &&
                           fastest == 0.125f,
                           "Dinyx is the slowest at x12, XCR the fastest at x0.125");

        // ...and the inverse really is the inverse: what oreNeeded asks for,
        // put through refine(), comes back out as what was wanted
        const int titanium = materialIndex("Titanium (Ore)"), icarus = refineryIndex("MIC-L5 Modern Icarus Station");
        bool roundTrips = titanium >= 0 && icarus >= 0;
        if (roundTrips) {
            for (int i = 0; i < SCMiner::REFINING_METHOD_COUNT && roundTrips; i++) {
                const float want = 250.0f;   // cSCU of refined titanium
                const float raw = SCMiner::oreNeeded(want, icarus, titanium, i);
                const float back = SCMiner::refine(raw, icarus, titanium, i).yield;
                if (std::abs(back - want) > 0.01f) roundTrips = false;
            }
        }
        allPassed &= check(roundTrips,
                           "oreNeeded is the exact inverse of the yield, for every method");

        // ---- a real work order, reproduced to the unit ----
        //
        // Nine screenshots of the refinery terminal at Levski: the same load of
        // aluminium in three qualities, run through every method in turn. This
        // is the only check of the refining arithmetic against the game rather
        // than against another table.
        const int levski = refineryIndex("Levski"), aluminium = materialIndex("Aluminum (Ore)");
        const int loaded[3] = {2263, 996, 426};        // quality 614, 783, 896
        struct Order { const char* method; int got[3]; };
        const Order seen[] = {
            {"DINYX_SOLVENTATION",     {1100, 484, 207}},
            {"FERRON_EXCHANGE",        {1100, 484, 207}},
            {"PYROMETRIC_CHROMALYSIS", {1100, 484, 207}},
            {"THERMONATIC_DEPOSITION", { 935, 411, 176}},
            {"ELECTROSTAROLYSIS",      { 935, 411, 176}},
            {"GASKIN_PROCESS",         { 935, 411, 176}},
            {"KAZEN_WINNOWING",        { 770, 339, 144}},
            {"CORMACK",                { 770, 339, 144}},
            {"XCR_REACTION",           { 770, 339, 144}},
        };
        int off = 0, checked = 0;
        if (levski >= 0 && aluminium >= 0) {
            for (const auto& order : seen) {
                int method = -1;
                for (int i = 0; i < SCMiner::REFINING_METHOD_COUNT; i++) {
                    if (std::string(SCMiner::REFINING_METHODS[i].key) == order.method) method = i;
                }
                if (method < 0) { off++; continue; }
                for (int q = 0; q < 3; q++) {
                    const float got =
                        SCMiner::refine((float)loaded[q], levski, aluminium, method).yield;
                    // the terminal shows whole units; a hair either way is fine
                    if (std::abs(got - (float)order.got[q]) > 1.0f) {
                        off++;
                        std::cout << "        " << order.method << " q" << loaded[q]
                                  << ": " << (int)std::lround(got) << " against " << order.got[q]
                                  << " observed" << std::endl;
                    }
                    checked++;
                }
            }
        }
        allPassed &= check(levski >= 0 && aluminium >= 0 && checked == 27 && off == 0,
                           "A real Levski work order comes back exactly, all 27 figures");

        // ...and its bill and its clock, from the same screenshots
        if (levski >= 0 && aluminium >= 0) {
            const float whole = 2263.0f + 996.0f + 426.0f;
            int dinyx = -1, electro = -1;
            for (int i = 0; i < SCMiner::REFINING_METHOD_COUNT; i++) {
                const std::string k = SCMiner::REFINING_METHODS[i].key;
                if (k == "DINYX_SOLVENTATION") dinyx = i;
                if (k == "ELECTROSTAROLYSIS") electro = i;
            }
            const float bill = SCMiner::refine(whole, levski, aluminium, dinyx).cost;
            const float wait = SCMiner::refine(whole, levski, aluminium, electro).seconds;
            allPassed &= check(std::abs(bill - 195.0f) < 1.0f && std::abs(wait - 2751.0f) < 5.0f,
                               "...and its bill (" + std::to_string((int)std::lround(bill)) +
                               " aUEC, seen 195) and its clock (" +
                               std::to_string((int)std::lround(wait / 60.0f)) +
                               " min, seen 46)");
        }
    }
}

void checkRefineryWindow(bool& allPassed) {
    namespace V = SCMiner::refineryview;
    // --- The Refinery window's own rules: the order of its work orders,
    //     their progress and time left, and the station rows that fit ---
    std::vector<SCMiner::RefineryOrder> orders(4);
    orders[0].due = 90;     // ready
    orders[1].due = 200;    // running
    orders[2].due = 300;    // running
    orders[3].due = 80;     // ready, given last
    allPassed &= check(V::ordersReadyFirst(orders, 100) == std::vector<int>({0, 3, 1, 2}),
                       "the Refinery window lists the ready work orders first, each group as given");
    allPassed &= check(V::runningFraction(100, 500, 200) == 0.25 && V::runningFraction(100, 500, 50) == 0.0 &&
                           V::runningFraction(100, 500, 900) == 1.0 && V::runningFraction(0, 500, 200) < 0.0 &&
                           V::runningFraction(500, 500, 200) < 0.0,
                       "...a running one's bar goes from placed to ready, and none where the start is unknown");
    using Parts = std::vector<std::pair<long long, V::TimeUnit>>;
    const auto H = V::TimeUnit::Hours;
    const auto M = V::TimeUnit::Minutes;
    allPassed &= check(V::timeLeftParts(362) == Parts({{7, M}}) && V::timeLeftParts(89 * 60) == Parts({{89, M}}) &&
                           V::timeLeftParts(134 * 60) == Parts({{2, H}, {14, M}}) &&
                           V::timeLeftParts(50 * 3600) == Parts({{2, V::TimeUnit::Days}, {2, H}}),
                       "...its time left counts a started minute, then hours and minutes, then days and hours");
    // the sheet's list: rows of 33 from 202 on a page 800 high, 28 px kept below them
    allPassed &= check(V::stationRowsFit(800.0f, 202.0f, 33.0f, 28.0f) == 17 &&
                           V::stationRowsFit(200.0f, 202.0f, 33.0f, 28.0f) == 0,
                       "...and seventeen station rows fit its page");
    // "YIELD" keeps the System column 44 px off; a word 50 px wide over Yield pushes it 62 px off
    allPassed &= check(V::systemColumnRight(500.0f, 30.0f, 44.0f, 12.0f) == 456.0f &&
                           V::systemColumnRight(500.0f, 50.0f, 44.0f, 12.0f) == 438.0f,
                       "...and the System column steps aside for a wider word over Yield");
}

}  // namespace selftest_detail
