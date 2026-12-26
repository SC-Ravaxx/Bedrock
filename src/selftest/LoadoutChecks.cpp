// The self-test of the loadout: Edit ship's keys, loadout.txt and its fits, and what a
// one-seat ship's mining HUD shows fitted (LoadoutReader).
#include "SelfTestSupport.h"

namespace selftest_detail {

void checkShipFits(bool& allPassed) {
    // Edit ship has the keys while one of its lists is down, so Esc
    // closes the list: past processMessages IsDialogMessage would make
    // it IDCANCEL and close Bedrock (the laser head's list did so). With
    // nothing down or typed into, Esc goes on as before.
    {
        using SCMiner::MinerGUI;
        const bool laserList = MinerGUI::editShipTakesKeys(true, false, false, -1, true);
        const bool moduleList = MinerGUI::editShipTakesKeys(true, false, false, 2, false);
        const bool typed = MinerGUI::editShipTakesKeys(true, true, false, -1, false) &&
                           MinerGUI::editShipTakesKeys(true, false, true, -1, false);
        const bool idle = !MinerGUI::editShipTakesKeys(true, false, false, -1, false) &&
                          !MinerGUI::editShipTakesKeys(false, false, false, -1, false);
        allPassed &= check(laserList && moduleList && typed && idle,
                           "Edit ship keeps the keys while its laser head's or a module's list is down, so Esc "
                           "closes the list and not Bedrock");
    }

    // Edit ship's head panel shows the figures of a head's line one by one
    {
        using SCMiner::MinerGUI;
        const auto three = MinerGUI::laserFacts(L"4,930  \u00B7  30 m  \u00B7  3 slots");
        allPassed &= check(three == std::vector<std::wstring>{L"4,930", L"30 m", L"3 slots"} &&
                               MinerGUI::laserFacts(L"4,930") == std::vector<std::wstring>{L"4,930"},
                           "a laser head's line splits into its power, range and slots");
    }

    // loadout.txt: one [ship] section per fit, the player's own ships.
    // Older files read as fits named after their ship - the one-ship file
    // with no section, and one section per kind of ship - and two
    // Prospectors of one's own, with names and hulls, come back from the
    // file as they went in.
    {
        using SCMiner::MinerGUI;
        std::istringstream before("ship=prospector\nhead=thcn_helix_s1\ncrafted=0\n"
                                  "module=passive_rieger_mk3\nmodule=passive_focus_mk3\n");
        MinerGUI::LoadoutFile file = MinerGUI::readLoadoutFile(before);
        const bool old = file.ship && std::string(file.ship->id) == "prospector" && file.fits.size() == 1 &&
                         file.fits[0].ship == file.ship && file.fits[0].name == "MISC Prospector" &&
                         file.fits[0].heads.size() == 1 && file.fits[0].heads[0].laser &&
                         std::string(file.fits[0].heads[0].laser->id) == "thcn_helix_s1" &&
                         file.fits[0].heads[0].modules.size() == 2;
        allPassed &= check(old, "the one-ship loadout.txt of before is read as a Prospector named after it");
        std::istringstream kinds("ship=mole\n[prospector]\nhead=thcn_helix_s1\ncrafted=0\n[mole]\n"
                                 "head=thcn_helix_s2\nhead=thcn_helix_s2\nhead=thcn_helix_s2\ncrafted=2.5\n");
        const MinerGUI::LoadoutFile perKind = MinerGUI::readLoadoutFile(kinds);
        allPassed &= check(perKind.fits.size() == 2 && perKind.fits[0].name == "MISC Prospector" &&
                               perKind.fits[1].name == "Argo MOLE" && perKind.fits[1].heads.size() == 3 &&
                               std::abs(perKind.fits[1].heads[2].craftedPower - 2.5f) < 0.001f &&
                               perKind.ship == SCMiner::shipById("mole") && perKind.fit.empty(),
                           "...and the file of one section per kind as one ship each, named after it");

        MinerGUI::ShipFit precise;
        precise.ship = SCMiner::shipById("prospector");
        precise.name = "Prospector Hofstede";
        SCMiner::MiningLoadout hofstede;
        hofstede.laser = SCMiner::laserById("shin_hofstede_s1");
        hofstede.craftedPower = 12.5f;
        precise.heads = {hofstede};
        precise.hulls = {"810000000202", "840000000707"};
        precise.last = true;
        file.fits.push_back(precise);
        file.fit = precise.name;
        std::ostringstream written;
        MinerGUI::writeLoadoutFile(written, file);
        std::istringstream again(written.str());
        const MinerGUI::LoadoutFile back = MinerGUI::readLoadoutFile(again);
        const bool both = back.fits.size() == 2 && back.fit == "Prospector Hofstede" && back.ship == file.ship &&
                          back.fits[1].name == "Prospector Hofstede" && back.fits[1].hulls.size() == 2 &&
                          back.fits[1].hulls[1] == "840000000707" && back.fits[1].last && !back.fits[0].last &&
                          back.fits[1].heads.size() == 1 && back.fits[1].heads[0].laser == hofstede.laser &&
                          std::abs(back.fits[1].heads[0].craftedPower - 12.5f) < 0.001f &&
                          back.fits[0].heads[0].modules.size() == 2;
        allPassed &= check(both, "two Prospectors of one's own come back with their names, hulls and heads");
        // A slot emptied in Edit ship before a fitted one stays empty
        // through the file (module=none); a Bedrock of before finds no
        // module by that name, skips it and reads the rest packed
        {
            MinerGUI::LoadoutFile gap;
            MinerGUI::ShipFit mole;
            mole.ship = SCMiner::shipById("mole");
            mole.name = "Gap";
            SCMiner::MiningLoadout left;
            left.laser = SCMiner::laserById("grin_arbor_s2");
            left.modules = {nullptr, SCMiner::moduleById("passive_torrent_mk3")};
            mole.heads = {left};
            gap.fits.push_back(mole);
            std::ostringstream text;
            MinerGUI::writeLoadoutFile(text, gap);
            std::istringstream again(text.str());
            const MinerGUI::LoadoutFile read = MinerGUI::readLoadoutFile(again);
            const bool kept = read.fits.size() == 1 && !read.fits[0].heads.empty() &&
                              read.fits[0].heads[0].modules.size() == 2 && !read.fits[0].heads[0].modules[0] &&
                              read.fits[0].heads[0].modules[1] == left.modules[1];
            allPassed &= check(kept && left.modules[1] &&
                                   text.str().find("module=none\nmodule=passive_torrent_mk3\n") != std::string::npos &&
                                   SCMiner::moduleById("none") == nullptr,
                               "a slot emptied before a fitted one stays empty through loadout.txt (module=none, "
                               "which a Bedrock of before skips)");
        }
        std::istringstream twice("[prospector]\nname=Rock Cracker\n[prospector]\nname=rock cracker\n");
        const MinerGUI::LoadoutFile same = MinerGUI::readLoadoutFile(twice);
        allPassed &= check(same.fits.size() == 2 && same.fits[0].name == "Rock Cracker" &&
                               same.fits[1].name == "rock cracker 2",
                           "two ships of one name are told apart by a number, the first keeping it");
        // a head the ship cannot take is trimmed, not the ship dropped
        std::istringstream odd("ship=mole\n[prospector]\nhead=thcn_helix_s2\n[mole]\nhead=thcn_helix_s2\n");
        const MinerGUI::LoadoutFile trimmed = MinerGUI::readLoadoutFile(odd);
        allPassed &= check(trimmed.fits.size() == 2 && trimmed.fits[0].heads.size() == 1 &&
                               !trimmed.fits[0].heads[0].laser && trimmed.fits[1].heads.size() == 3,
                           "an S2 head written under the Prospector is dropped, and the MOLE gets its three");
        // ...and an S1 head written under the MOLE, whose turrets take S2
        std::istringstream moleFile("ship=mole\n[mole]\nhead=thcn_helix_s1\nhead=thcn_helix_s2\nhead=shin_hofstede_s2\n");
        const MinerGUI::LoadoutFile kept = MinerGUI::readLoadoutFile(moleFile);
        allPassed &= check(kept.fits.size() == 1 && kept.fits[0].heads.size() == 3 && !kept.fits[0].heads[0].laser &&
                               kept.fits[0].heads[1].laser == SCMiner::laserById("thcn_helix_s2") &&
                               kept.fits[0].heads[2].laser == SCMiner::laserById("shin_hofstede_s2"),
                           "...and an S1 head written under the MOLE as well, the other two kept");
    }
}

namespace {

// Star Citizen 5.0's table in extraction mode, three rows under the laser's
// name. Its Head column says nothing of a Rieger or a Focus, so the list is
// taken only with its icons and lines. The picture: the app's of a Prospector
// at 16:56:33 on 23 December 2026, the laser's table and the module list.
void checkExtractionLoadout(bool& allPassed) {
    const SCMiner::MiningLaser* helix = laserNamed("Helix I Mining Laser");
    const SCMiner::MiningLaser* pitman = laserNamed("Pitman Mining Laser");
    const SCMiner::MiningModule* focus3 = moduleNamed("Focus III Module");
    const SCMiner::MiningModule* rieger3 = moduleNamed("Rieger-C3 Module");
    const SCMiner::MiningModule* fltr = moduleNamed("FLTR Module");
    const SCMiner::MiningModule* vaux = moduleNamed("Vaux Module");
    if (!helix || !pitman || !focus3 || !rieger3 || !fltr || !vaux) {
        allPassed &= check(false, "the extraction table's lasers and modules are in the data");
        return;
    }
    const double sure[6] = {0.99, 0.99, 0.99, 0, 0, 0};
    const double greyUnsure[6] = {0.56, 0.99, 0.99, 0, 0, 0};
    const int plain[6] = {100, 100, 70, -1, -1, -1};
    const int filtered[6] = {85, 100, 70, -1, -1, -1};
    const int drawing[6] = {115, 100, 70, -1, -1, -1};
    const int grey[6] = {200, 100, 70, -1, -1, -1};
    const auto agrees = SCMiner::extractionColumnAgrees;
    allPassed &= check(agrees(*helix, {focus3, rieger3}, plain, sure) && agrees(*helix, {}, plain, sure) &&
                           !agrees(*pitman, {}, plain, sure) && !agrees(*helix, {fltr}, plain, sure) &&
                           !agrees(*helix, {fltr}, filtered, sure) && !agrees(*helix, {}, drawing, sure) &&
                           agrees(*helix, {vaux}, drawing, sure) && agrees(*helix, {}, grey, greyUnsure) &&
                           !agrees(*helix, {}, grey, sure),
                       "the extraction table's Head column: EXTRACT PWR, CLUSTERING and INRT MAT LVL as the laser "
                       "and modules make them");
    const cv::Mat cut = testPicture("scanpanel/loadout_prospector_extract.png", L"SELFTEST_LOADOUT_EXTRACT");
    allPassed &= check(!cut.empty(), "the extraction HUD's picture is beside the build or inside the exe");
    SCMiner::TextLineReader* const reader = panelLines();
    if (cut.empty() || !reader) return;
    auto read = [&](std::initializer_list<cv::Rect> paintedOut) {
        cv::Mat picture = cut.clone();
        for (const cv::Rect& r : paintedOut) picture(r).setTo(cv::Scalar::all(0));
        SCMiner::SeenLoadout seen;
        SCMiner::readSeenLoadout(onBlackScreen(picture, 1750, 600), *reader, seen);
        return seen;
    };
    auto said = [](const SCMiner::SeenLoadout& seen) {
        std::string got = std::string(1, seen.tableShape ? seen.tableShape : '-') + " " +
                          (seen.laser ? seen.laser->name : "-");
        for (const SCMiner::MiningModule* m : seen.modules) got += std::string(", ") + m->name;
        return got + (seen.complete() ? ", whole; head " : ", unsure; head ") + std::to_string(seen.head[0]) + "/" +
               std::to_string(seen.head[1]) + "/" + std::to_string(seen.head[2]);
    };
    const SCMiner::SeenLoadout whole = read({});
    allPassed &= check(whole.tableShape == 'E' && whole.complete() && whole.laser == helix &&
                           whole.modules == std::vector<const SCMiner::MiningModule*>{rieger3, focus3} &&
                           whole.head[2] == 70,
                       "...and a Prospector's HUD in extraction mode reads as Helix I with Rieger-C3 and Focus III "
                       "(got " + said(whole) + ")");
    // the icons over the table's two columns, then the Rieger's two lines,
    // then both modules with their icons
    const cv::Rect icons(185, 572, 85, 30);
    const SCMiner::SeenLoadout noIcons = read({icons});
    const SCMiner::SeenLoadout noLines = read({cv::Rect(55, 116, 260, 38)});
    const SCMiner::SeenLoadout bare = read({icons, cv::Rect(0, 65, 390, 230)});
    allPassed &= check(noIcons.laser == helix && !noIcons.complete() && noLines.laser == helix &&
                           !noLines.complete() && bare.laser == helix && !bare.complete(),
                       "...and there a list is not taken without an icon over each module, without a module's "
                       "lines, or empty (got " + said(noIcons) + "; " + said(noLines) + "; " + said(bare) + ")");
    // ...and a frame of the recording made a minute later, where the gauge
    // right of the list stands level with FOCUS III MODULE
    const cv::Mat level = testPicture("scanpanel/loadout_prospector_extract_row.png", L"SELFTEST_LOADOUT_EXTRACT_ROW");
    SCMiner::SeenLoadout row;
    if (!level.empty()) SCMiner::readSeenLoadout(onBlackScreen(level, 1750, 600), *reader, row);
    allPassed &= check(row.complete() && row.laser == helix &&
                           row.modules == std::vector<const SCMiner::MiningModule*>{rieger3, focus3},
                       "...and a module's name is its own row, clear of what stands level with it right of the list "
                       "(got " + said(row) + ")");
    // ...and the list in fracture mode, where its names are what was lost on
    // 23 December. No picture of that was taken: 4.10.3's table and laser line
    // of a Prospector with the same fit, and this list over them.
    const cv::Mat fracture = testPicture("scanpanel/loadout_prospector_4103.png", L"SELFTEST_LOADOUT_4103");
    SCMiner::SeenLoadout both;
    if (!fracture.empty()) {
        cv::Mat screen = onBlackScreen(fracture, 1788, 587);
        screen(cv::Rect(0, 0, screen.cols, 1062)).setTo(cv::Scalar::all(0));
        cut(cv::Rect(0, 0, 400, 488)).copyTo(screen(cv::Rect(1768, 574, 400, 488)));
        SCMiner::readSeenLoadout(screen, *reader, both);
    }
    allPassed &= check(both.tableShape == 'S' && both.complete() && both.laser == helix &&
                           both.modules == std::vector<const SCMiner::MiningModule*>{rieger3, focus3},
                       "...and that list reads under a fracture table too (got " + said(both) + ")");
}

}  // namespace

void checkHudLoadout(bool& allPassed) {
    // What a one-seat ship's mining HUD shows fitted, read as the app reads
    // it (LoadoutReader): the HUD's spellings of names as the second reader
    // gives them back, and a captured Prospector HUD, put back where it was
    // on the screen
    {
        auto laserName = [](const char* line) {
            const SCMiner::MiningLaser* l = SCMiner::laserByHudLine(line);
            return std::string(l ? l->name : "-");
        };
        auto moduleName = [](const char* line) {
            const SCMiner::MiningModule* m = SCMiner::moduleByHudLine(line);
            return std::string(m ? m->name : "-");
        };
        allPassed &= check(laserName("HELIX I MINING LASER") == "Helix I Mining Laser" &&
                               laserName("HELIXIMINING LASER") == "Helix I Mining Laser" &&
                               laserName("PITNAN MINING LASER") == "Pitman Mining Laser" &&
                               laserName("KLEIN-S1 MINING LASER") == "Klein-S1 Mining Laser" &&
                               laserName("BITUAN MTHNSLASER") == "-",
                           "laser names as the HUD writes them, one letter off at most, nothing for less");
        allPassed &= check(moduleName("RIEGER-C3 MODULE") == "Rieger-C3 Module" &&
                               moduleName("FOCUS III MODULE") == "Focus III Module" &&
                               moduleName("MINING MODULES") == "-",
                           "module names as the HUD writes them, and the list's heading names none");
        // Every laser a Prospector or a Golem takes, by its name over the
        // table - and never one of the MOLE's, a letter away from each
        // (HELIX II is a Helix I with its numeral read twice)
        {
            const char* hud[][2] = {
                {"PITMAN MINING LASER", "Pitman Mining Laser"},
                {"HELIX I MINING LASER", "Helix I Mining Laser"},
                {"LANCET MH1 MINING LASER", "Lancet MH1 Mining Laser"},
                {"LANCET MHI MINING LASER", "Lancet MH1 Mining Laser"},
                {"KLEIN-S1 MINING LASER", "Klein-S1 Mining Laser"},
                {"HOFSTEDE-S1 MINING LASER", "Hofstede-S1 Mining Laser"},
                {"HOFSTEDE-SI MINING LASER", "Hofstede-S1 Mining Laser"},
                {"IMPACT I MINING LASER", "Impact I Mining Laser"},
                {"ARBOR MH1 MINING LASER", "Arbor MH1 Mining Laser"},
                {"HELIX II MINING LASER", "Helix I Mining Laser"},
                {"IMPACT II MINING LASER", "Impact I Mining Laser"},
                {"KLEIN-S2 MINING LASER", "Klein-S1 Mining Laser"},
            };
            std::string wrong;
            for (const auto& h : hud) {
                if (laserName(h[0]) != h[1]) wrong += std::string(" ") + h[0] + " -> " + laserName(h[0]) + ";";
            }
            allPassed &= check(wrong.empty(), "every laser a Prospector or a Golem takes, by its name on the HUD, and "
                                              "none of the MOLE's" + (wrong.empty() ? "" : " (got" + wrong + ")"));
        }
        // ...and a line over the table that names a turret's laser - of
        // size 2, or one with its numeral lost that the size 1 shares, as
        // the Linux build reads 5.0's turret line - is no one-seat ship's
        // at all: readSeenLoadout names no laser over it
        allPassed &= check(SCMiner::namesTurretLaser("ARBOR MH2 MINING LASER") &&
                               SCMiner::namesTurretLaser("ARBORMH MININGLASER  SC") &&
                               SCMiner::namesTurretLaser("KLEIN-S MINING LASER") &&
                               SCMiner::namesTurretLaser("HELIX II MINING LASER") &&
                               !SCMiner::namesTurretLaser("ARBOR MH1 MINING LASER") &&
                               !SCMiner::namesTurretLaser("ARBOR MHI MINING LASER") &&
                               !SCMiner::namesTurretLaser("HELIX I MINING LASER") &&
                               !SCMiner::namesTurretLaser("HELIX MINING LASER") &&
                               !SCMiner::namesTurretLaser("PITHAN MINING LASER"),
                           "a line naming a turret's laser, its numeral lost or not, names no one-seat ship's");
        // Every module of 4.10 by its block in the HUD's list: its name, and
        // the lines under it the game prints for what it does - its own
        // texts (hud_mining_modifier_*), for each figure its record shows in
        // the UI. A crafted one is a bought one here: the blueprints of the
        // Deluge, Overrun, Clearcut, Stampede and Torrent III change nothing
        // it does (4.10 game files). Each is that module; cut off where the
        // Prospector's list cuts its lines, 25 letters in ("Optimal Charge
        // Window (+4"), still that module; and with its numeral run together
        // by the second reader, as it writes FOCUS III as FOCUS I, that
        // module or none - never another. "Extraction Rate" is not the
        // optimal charge rate, and the FLTR, XTR, Vaux and Forel are
        // recognised like the rest.
        {
            struct Block {
                const char* name;
                std::vector<std::string> lines;
            };
            const std::vector<Block> blocks = {
                {"Brandt Module", {"Laser Power (+35%)", "Resistance (+15.5%)", "Shatter Damage (-30%)"}},
                {"Clearcut Module", {"Optimal Charge Window (+30%)"}},
                {"Forel Module", {"Extraction Rate (+50%)", "Resistance (+15.5%)", "Overcharge Rate (-60%)"}},
                {"Lifeline Module", {"Instability (-20%)", "Resistance (-15.5%)", "Overcharge Rate (+60%)"}},
                {"Optimum Module", {"Laser Power (-15%)", "Instability (-10%)", "Overcharge Rate (-80%)"}},
                {"Rime Module", {"Laser Power (-15%)", "Resistance (-24.8%)", "Shatter Damage (-10%)"}},
                {"Stampede Module",
                 {"Laser Power (+35%)", "Extraction Rate (-15%)", "Instability (-10%)", "Shatter Damage (-10%)"}},
                {"Surge Module", {"Laser Power (+50%)", "Instability (+10%)", "Resistance (-15.5%)"}},
                {"Torpid Module", {"Optimal Charge Rate (+60%)", "Shatter Damage (+40%)", "Overcharge Rate (-60%)"}},
                {"Deluge Module", {"Resistance (-15.5%)"}},
                {"FLTR Module", {"Extraction Rate (-15%)", "Inert Material Filtering (+20%)"}},
                {"FLTR-L Module", {"Extraction Rate (-10%)", "Inert Material Filtering (+23%)"}},
                {"FLTR-XL Module", {"Extraction Rate (-5%)", "Inert Material Filtering (+24%)"}},
                {"Focus Module", {"Laser Power (-15%)", "Optimal Charge Window (+30%)"}},
                {"Focus II Module", {"Laser Power (-10%)", "Optimal Charge Window (+37%)"}},
                {"Focus III Module", {"Laser Power (-5%)", "Optimal Charge Window (+40%)"}},
                {"Overrun Module", {"Resistance (-24.8%)"}},
                {"Rieger Module", {"Laser Power (+15%)", "Optimal Charge Window (-10%)"}},
                {"Rieger-C2 Module", {"Laser Power (+20%)", "Optimal Charge Window (-3%)"}},
                {"Rieger-C3 Module", {"Laser Power (+25%)", "Optimal Charge Window (-1%)"}},
                {"Torrent Module", {"Optimal Charge Window (-10%)", "Optimal Charge Rate (+30%)"}},
                {"Torrent II Module", {"Optimal Charge Window (-3%)", "Optimal Charge Rate (+35%)"}},
                {"Torrent III Module", {"Optimal Charge Window (-1%)", "Optimal Charge Rate (+45%)"}},
                {"Vaux Module", {"Extraction Rate (+15%)", "Optimal Charge Rate (-20%)"}},
                {"Vaux-C2 Module", {"Extraction Rate (+20%)", "Optimal Charge Rate (-15%)"}},
                {"Vaux-C3 Module", {"Extraction Rate (+25%)", "Optimal Charge Rate (-5%)"}},
                {"XTR Module", {"Extraction Rate (-15%)", "Optimal Charge Window (+15%)", "Inert Material Filtering (+5%)"}},
                {"XTR-L Module",
                 {"Extraction Rate (-10%)", "Optimal Charge Window (+22%)", "Inert Material Filtering (+5.75%)"}},
                {"XTR-XL Module",
                 {"Extraction Rate (-5%)", "Optimal Charge Window (+25%)", "Inert Material Filtering (+6%)"}},
            };
            auto upper = [](std::string s) {
                for (char& ch : s) ch = (char)std::toupper((unsigned char)ch);
                return s;
            };
            auto named = [](const SCMiner::MiningModule* m) { return std::string(m ? m->name : "-"); };
            std::string whole, cut, runTogether;
            int known = 0;
            for (const Block& b : blocks) {
                if (moduleNamed(b.name) != nullptr) known++;
                const std::string name = upper(b.name);
                const std::string got = named(SCMiner::moduleByHudBlock(name, b.lines));
                if (got != b.name) whole += " " + name + " -> " + got + ";";
                std::vector<std::string> clipped;
                for (const std::string& line : b.lines) clipped.push_back(line.substr(0, 25));
                const std::string gotCut = named(SCMiner::moduleByHudBlock(name, clipped));
                if (gotCut != b.name) cut += " " + name + " -> " + gotCut + ";";
                // III and II run together into I
                std::string together = name;
                for (const char* numeral : {" III ", " II "}) {
                    const size_t at = together.find(numeral);
                    if (at != std::string::npos) together.replace(at, std::strlen(numeral), " I ");
                }
                for (const auto& lines : {b.lines, clipped}) {
                    const std::string gotTogether = named(SCMiner::moduleByHudBlock(together, lines));
                    if (gotTogether != b.name && gotTogether != "-") {
                        runTogether += " " + together + " -> " + gotTogether + ";";
                    }
                }
            }
            allPassed &= check(known == SCMiner::MINING_MODULE_COUNT && (int)blocks.size() == known,
                               "the HUD's blocks here are every module there is (" + std::to_string(known) + " of " +
                                   std::to_string(SCMiner::MINING_MODULE_COUNT) + ")");
            allPassed &= check(whole.empty(), "every module of 4.10 by its block on the HUD, crafted ones too" +
                                                  (whole.empty() ? "" : " (got" + whole + ")"));
            allPassed &= check(cut.empty(), "...cut off where the Prospector's list cuts its lines" +
                                                (cut.empty() ? "" : " (got" + cut + ")"));
            allPassed &= check(runTogether.empty(), "...and with a numeral run together, that module or none" +
                                                        (runTogether.empty() ? "" : " (got" + runTogether + ")"));
            // An FLTR whose one line lost a digit - the 1 of -15 % - says
            // it is an FLTR-XL; the Head column cannot tell them apart,
            // so it is neither. A Rieger-C3 read as C2 is put right by
            // its figure as before - the Head column checks that one.
            const std::string fltrMisread = named(SCMiner::moduleByHudBlock("FLTR MODULE", {"Extraction Rate (-5%)"}));
            const std::string fltrWhole = named(SCMiner::moduleByHudBlock("FLTR MODULE", {"Extraction Rate (-15%)"}));
            const std::string riegerMisread =
                named(SCMiner::moduleByHudBlock("RIEGER-C2 MODULE", {"Laser Power (+25%)"}));
            allPassed &= check(fltrMisread == "-" && fltrWhole == "FLTR Module" && riegerMisread == "Rieger-C3 Module",
                               "a name and a figure that say two modules the Head column cannot tell apart are "
                               "neither (got " + fltrMisread + ", " + fltrWhole + ", " + riegerMisread + ")");
        }
        // The table's Head column checks the list: FRACTURE PWR 119 and
        // WINDOW SIZE 83 are a Helix I with a Focus III and a Rieger-C3,
        // and with the Focus III lost to the rock behind it the list
        // says 125 and 59. The HUD's grey 100 the reader may take for
        // another figure, unsure of it - a Golem's FRACTURE PWR can come
        // back 200 at 0.56.
        // (a laser gone from the data fails the check instead of ending the run)
        [&] {
            const std::string label = "the table's Head column agrees with the laser and modules read, and not with a list "
                                      "that lost one; a grey 100 read unsure does not count against it";
            const SCMiner::MiningLaser* helixFound = laserNamed("Helix I Mining Laser");
            const SCMiner::MiningLaser* pitmanFound = laserNamed("Pitman Mining Laser");
            if (!helixFound || !pitmanFound) {
                allPassed &= check(false, label);
                return;
            }
            const SCMiner::MiningLaser& helix = *helixFound;
            const SCMiner::MiningLaser& pitman = *pitmanFound;
            const SCMiner::MiningModule* focus3 = moduleNamed("Focus III Module");
            const SCMiner::MiningModule* focus2 = moduleNamed("Focus II Module");
            const SCMiner::MiningModule* rieger3 = moduleNamed("Rieger-C3 Module");
            const SCMiner::MiningModule* surge = moduleNamed("Surge Module");
            const int helixHud[6] = {119, 70, 100, 100, -1, 83};
            const double sure[6] = {0.99, 0.99, 0.99, 0.99, 0, 0.99};
            const bool helixChecks = SCMiner::headColumnAgrees(helix, {focus3, rieger3}, helixHud, sure) &&
                                     SCMiner::headColumnAgrees(helix, {rieger3, focus3}, helixHud, sure) &&
                                     !SCMiner::headColumnAgrees(helix, {rieger3}, helixHud, sure) &&
                                     !SCMiner::headColumnAgrees(helix, {}, helixHud, sure) &&
                                     !SCMiner::headColumnAgrees(helix, {focus2, rieger3}, helixHud, sure);
            const int pitmanHud[6] = {200, 125, 135, 60, -1, 140};
            const double greyUnsure[6] = {0.56, 0.99, 0.99, 0.99, 0, 0.99};
            const bool pitmanChecks = SCMiner::headColumnAgrees(pitman, {}, pitmanHud, greyUnsure) &&
                                      !SCMiner::headColumnAgrees(pitman, {}, pitmanHud, sure);
            // an active module counts while it fires, which the HUD may show
            const int surgeIdle[6] = {100, 70, 100, 100, -1, 60};
            const int surgeFiring[6] = {150, 59, 110, 100, -1, 60};
            const bool surgeChecks = SCMiner::headColumnAgrees(helix, {surge}, surgeIdle, sure) &&
                                     SCMiner::headColumnAgrees(helix, {surge}, surgeFiring, sure) &&
                                     !SCMiner::headColumnAgrees(helix, {}, surgeFiring, sure);
            allPassed &= check(helixChecks && pitmanChecks && surgeChecks, label);
        }();
        const cv::Mat hud = testPicture("scanpanel/loadout_prospector_1440.jpg", L"SELFTEST_LOADOUT");
        allPassed &= check(!hud.empty(), "the Prospector HUD's picture is beside the build or inside the exe");
        SCMiner::TextLineReader* const reader = panelLines();
        if (!hud.empty() && reader) {
            cv::Mat screen = onBlackScreen(hud, 1772, 590);
            SCMiner::SeenLoadout seen;
            SCMiner::readSeenLoadout(screen, *reader, seen);
            std::string got = seen.laser ? seen.laser->name : "-";
            for (const SCMiner::MiningModule* m : seen.modules) got += std::string(", ") + m->name;
            std::vector<std::string> names;
            for (const SCMiner::MiningModule* m : seen.modules) names.push_back(m->name);
            std::sort(names.begin(), names.end());
            allPassed &= check(seen.complete() && seen.laser && std::string(seen.laser->name) == "Helix I Mining Laser" &&
                                   names == std::vector<std::string>{"Focus III Module", "Rieger-C3 Module"},
                               "...and a Prospector's HUD reads as Helix I with Focus III and Rieger-C3 (got " + got + ")");
            allPassed &= check(seen.tableShape == 'F', "...on the table as the HUD drew it up to Star Citizen 4.10.2 "
                                                       "(got '" + std::string(1, seen.tableShape ? seen.tableShape : '-') +
                                                           "')");
        }
        // ...and the table as Star Citizen 4.10.3 draws it: seven rows, a
        // fifth larger, in a thin face fringed with colour - its own shape
        // ('S') and its own places for the laser's line, the module list,
        // the Head column and the icons (LoadoutReader's TableLayout). Cut
        // from the app's own pictures at 5,120 x 1,440 and put back where
        // they were on a black screen: a Prospector's Helix I with a
        // Rieger-C3 and a Focus III (the list's left edge and what stood
        // left of it, the global chat, blacked out), and a Golem's Pitman
        // with nothing fitted under MINING MODULES. The Head column's
        // coloured figures are read at the new rows; a grey 100 may come
        // back unread.
        {
            const struct {
                const char* file;
                const wchar_t* resource;
                int x, y;
                const char* laser;
                std::vector<std::string> modules;
                int head[6];   // -1: not read; 100: 100 or not read
            } huds[] = {
                {"scanpanel/loadout_prospector_4103.png", L"SELFTEST_LOADOUT_4103", 1788, 587, "Helix I Mining Laser",
                 {"Focus III Module", "Rieger-C3 Module"}, {119, 70, 100, 100, -1, 83}},
                {"scanpanel/loadout_golem_4103.png", L"SELFTEST_LOADOUT_GOLEM_4103", 1644, 397, "Pitman Mining Laser",
                 {}, {100, 125, 135, 60, -1, 140}},
            };
            for (const auto& h : huds) {
                const cv::Mat cut = testPicture(h.file, h.resource);
                allPassed &= check(!cut.empty(), std::string("the 4.10.3 HUD's picture ") + h.file +
                                                     " is beside the build or inside the exe");
                if (cut.empty() || !reader) continue;
                cv::Mat screen = onBlackScreen(cut, h.x, h.y);
                SCMiner::SeenLoadout seen;
                SCMiner::readSeenLoadout(screen, *reader, seen);
                std::vector<std::string> names;
                for (const SCMiner::MiningModule* m : seen.modules) names.push_back(m->name);
                std::sort(names.begin(), names.end());
                std::string got = std::string(1, seen.tableShape ? seen.tableShape : '-') + " " +
                                  (seen.laser ? seen.laser->name : "-");
                for (const std::string& n : names) got += ", " + n;
                bool head = true;
                got += "; head";
                for (int r = 0; r < 6; r++) {
                    got += (r ? "/" : " ") + std::to_string(seen.head[r]);
                    if (h.head[r] == 100) head &= seen.head[r] == 100 || seen.head[r] < 0;
                    else if (h.head[r] >= 0) head &= seen.head[r] == h.head[r];
                }
                allPassed &= check(seen.tableShape == 'S' && seen.complete() && seen.laser &&
                                       std::string(seen.laser->name) == h.laser && names == h.modules && head,
                                   std::string("...and 4.10.3's table reads as ") + h.laser +
                                       (h.modules.empty() ? " with nothing fitted" : " with its modules") +
                                       ", the Head column at its new rows (got " + got + ")");
            }
        }
        // ...and Star Citizen 5.0's, with nothing fitted: the module list's
        // heading, a thin grey MINING MODULES, comes back letters off (the
        // app's picture of a Golem at 08:33:46 on 17 November 2026: SMINING
        // MODUES from Windows' reader, whole from Linux's) or not at all over
        // the rocks in the list's usual ink (a Prospector's at 08:45:05; its
        // pale lettering alone reads MINING MODULE). Cut and put back where
        // they were, the global chat blacked out. Both read whole. And a
        // Golem's from the recording of 17 November 2026 (07:43:30): over
        // the rocks its heading comes back in the pale lettering alone, and
        // four letters off (MIHING MODOVES).
        [&] {
            const struct {
                const char* file;
                const wchar_t* resource;
                int x, y;
                const char* laser;
                const char* how;
            } fives[] = {
                {"scanpanel/loadout_golem_five.png", L"SELFTEST_LOADOUT_GOLEM_FIVE", 1513, 401, "Pitman Mining Laser",
                 "its heading read whole or letters off"},
                {"scanpanel/loadout_prospector_five.png", L"SELFTEST_LOADOUT_PROSPECTOR_FIVE", 1660, 587,
                 "Arbor MH1 Mining Laser", "its heading found in its pale lettering"},
                {"scanpanel/loadout_golem_five_rocks.png", L"SELFTEST_LOADOUT_GOLEM_FIVE_ROCKS", 1489, 274,
                 "Pitman Mining Laser", "its heading in its pale lettering, letters off"},
            };
            auto said = [](const SCMiner::SeenLoadout& seen) {
                std::string got = seen.laser ? seen.laser->name : "-";
                for (const SCMiner::MiningModule* m : seen.modules) got += std::string(", ") + m->name;
                return got + (seen.complete() ? ", whole" : ", unsure");
            };
            for (const auto& h : fives) {
                const cv::Mat cut = testPicture(h.file, h.resource);
                allPassed &= check(!cut.empty(), std::string("the 5.0 HUD's picture ") + h.file +
                                                     " is beside the build or inside the exe");
                if (cut.empty() || !reader) continue;
                cv::Mat screen = onBlackScreen(cut, h.x, h.y);
                SCMiner::SeenLoadout five;
                SCMiner::readSeenLoadout(screen, *reader, five);
                allPassed &= check(five.complete() && five.laser && std::string(five.laser->name) == h.laser &&
                                       five.modules.empty(),
                                   std::string("...and 5.0's reads as ") + h.laser + " with nothing fitted, " + h.how +
                                       " (got " + said(five) + ")");
            }
        }();
        // ...and a MOLE turret's: the line over its table names the head
        // the player flies, a laser of size 2. Three turrets' HUDs at 5120 x
        // 1440, cut and put back where they were on a black screen - the
        // Helix II's with a module's lines above it, read and passed over.
        {
            auto turretName = [](const char* line) {
                const SCMiner::MiningLaser* l = SCMiner::turretLaserByHudLine(line);
                return std::string(l ? l->name : "-");
            };
            allPassed &= check(turretName("HOFSTEDE-S2 MINING LASER") == "Hofstede-S2 Mining Laser" &&
                                   turretName(" HOFSTEDE-S2 MINING LASER ") == "Hofstede-S2 Mining Laser" &&
                                   turretName("HELIX II MINING LASER") == "Helix II Mining Laser" &&
                                   turretName("IMPACT II MINING LASER") == "Impact II Mining Laser" &&
                                   turretName("HELIX U MINING LASER") == "Helix II Mining Laser" &&
                                   turretName("Laser Power (+25%)") == "-" &&
                                   turretName("C\" RIEGER-C3 MODOLE") == "-" &&
                                   turretName("PITMAN MINING LASER") == "-",
                               "a turret's laser line names a laser of size 2, and no other line does");
            const struct {
                const char* file;
                const wchar_t* resource;
                int x, y;
                const char* laser;
            } turrets[] = {
                {"scanpanel/turret_laser_hofstede.png", L"SELFTEST_TURRET_HOFSTEDE", 1310, 1100, "Hofstede-S2 Mining Laser"},
                {"scanpanel/turret_laser_helix.png", L"SELFTEST_TURRET_HELIX", 1320, 930, "Helix II Mining Laser"},
                // ...over bright, rippled sand (8 November 2026), whose ripples
                // stand out as much as letters do (lightRows)
                {"scanpanel/turret_laser_helix_sand.jpg", L"SELFTEST_TURRET_HELIX_SAND", 1356, 918,
                 "Helix II Mining Laser"},
            };
            for (const auto& t : turrets) {
                const cv::Mat cut = testPicture(t.file, t.resource);
                allPassed &= check(!cut.empty(), std::string("the turret HUD's picture ") + t.file +
                                                     " is beside the build or inside the exe");
                if (cut.empty() || !reader) continue;
                cv::Mat screen = onBlackScreen(cut, t.x, t.y);
                std::string line;
                const SCMiner::MiningLaser* laser = SCMiner::readTurretLaser(screen, *reader, &line);
                allPassed &= check(laser && std::string(laser->name) == t.laser,
                                   std::string("...and a turret's HUD reads as ") + t.laser + " (got '" + line + "')");
            }
            // ...and the Hofstede's line where a 16:9 screen has it since
            // 4.10.3, above the band it was looked for in: 885 to 898 down
            // at 2560 x 1440 (andydsm, 16 November 2026)
            {
                const cv::Mat cut = testPicture("scanpanel/turret_laser_hofstede.png", L"SELFTEST_TURRET_HOFSTEDE");
                if (!cut.empty() && reader) {
                    cv::Mat screen = onBlackScreen(cut, 387, 849, cv::Size(2560, 1440));
                    std::string line;
                    const SCMiner::MiningLaser* laser = SCMiner::readTurretLaser(screen, *reader, &line);
                    allPassed &= check(laser && std::string(laser->name) == "Hofstede-S2 Mining Laser",
                                       "...and on a 16:9 screen since 4.10.3, the line higher up (got '" + line + "')");
                }
            }
            // ...and Star Citizen 5.0's turret, whose HUD is a row under
            // the crosshair: the line over the laser's table stands right
            // of both bands, from 2066 across at 5120 x 1440 (the app's own
            // pictures of 17 November 2026, PTU, the row high and low as it
            // sways).
            {
                const struct {
                    const char* file;
                    const wchar_t* resource;
                    int x, y;
                } fives[] = {
                    {"scanpanel/turret_laser_five_high.png", L"SELFTEST_TURRET_FIVE_HIGH", 2000, 960},
                    {"scanpanel/turret_laser_five_low.png", L"SELFTEST_TURRET_FIVE_LOW", 2000, 1080},
                };
                for (const auto& f : fives) {
                    const cv::Mat cut = testPicture(f.file, f.resource);
                    allPassed &= check(!cut.empty(), std::string("the 5.0 turret HUD's picture ") + f.file +
                                                         " is beside the build or inside the exe");
                    if (cut.empty() || !reader) continue;
                    cv::Mat screen = onBlackScreen(cut, f.x, f.y);
                    std::string line;
                    const SCMiner::MiningLaser* laser = SCMiner::readTurretLaser(screen, *reader, &line);
                    allPassed &= check(laser && std::string(laser->name) == "Arbor MH2 Mining Laser",
                                       std::string("...and 5.0's, in the row under the crosshair (") + f.file +
                                           "), reads as Arbor MH2 (got '" + line + "')");
                }
            }
            // ...and that row read as a one-seat ship's HUD, as the app does
            // where the log has the player at a Prospector's or a Golem's
            // controls: its table matches the older shape at 1.18 its size,
            // and the line over it, ARBOR MH2 MINING LASER, names a turret's
            // laser - no one-seat ship's, not the Arbor MH1 a letter away.
            // Cut from the app's picture of 13:43:11 (17 November 2026, PTU),
            // the table and its line, put back where it was.
            {
                const cv::Mat cut =
                    testPicture("scanpanel/loadout_turret_five.png", L"SELFTEST_LOADOUT_TURRET_FIVE");
                allPassed &= check(!cut.empty(), "the 5.0 turret's table picture is beside the build or inside the exe");
                if (!cut.empty() && reader) {
                    cv::Mat screen = onBlackScreen(cut, 1950, 1040);
                    SCMiner::SeenLoadout seen;
                    SCMiner::readSeenLoadout(screen, *reader, seen);
                    allPassed &= check(seen.tableFound && seen.tableShape == 'F' && !seen.laser,
                                       std::string("...and as a one-seat ship's, 5.0's turret table names no laser "
                                                   "(got table ") +
                                           (seen.tableFound ? std::string(1, seen.tableShape ? seen.tableShape : '-')
                                                            : std::string("none")) +
                                           ", '" + seen.laserText + "' -> " + (seen.laser ? seen.laser->name : "-") +
                                           ")");
                }
            }
            if (reader) {
                const cv::Mat blank(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                allPassed &= check(SCMiner::readTurretLaser(blank, *reader) == nullptr,
                                   "...and a screen with no turret's HUD names no laser");
            }
        }
    }
    checkExtractionLoadout(allPassed);
}

}  // namespace selftest_detail
