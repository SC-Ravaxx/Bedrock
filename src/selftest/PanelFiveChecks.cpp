// The self-test of the 5.0 scan panel (PanelFive, FiveSteadier): the panel's own
// writing, its looks summed and steadied.
#include "FiveListSum.h"
#include "FiveTally.h"
#include "PanelLabels.h"
#include "SelfTestSupport.h"
#include "PanelFiveModel.h"
#include "RockLookPace.h"

#include "../panel/PanelFiveDetail.h"

namespace selftest_detail {

// Feedback 9 (20 December 2026, 5.0 LIVE, Linux, SDR 2560x1440): the MOLE
// turret's row with a language pack's labels - RESULTS, MASS:, RES:, INST:,
// COMP. -, a cut of his snapshot 115116 put back at its place: Quantainium,
// 3092 kg, +10% 72%, -10% 25.82, 2.23 SCU. Without the line reader nothing is
// seen (the game's label column stands at 0.52 there, under the turret's
// bar); with it the short labels' column stands at the bar at the labels, the
// look as one the game's column found there (not weak), and two looks give
// the rock by line.
void checkFiveTurretShortLabels(bool& allPassed) {
    [&] {
        const cv::Mat cut = testPicture("scanpanel/panel5_turret_short.png", L"SELFTEST_FIVE_TURRET_SHORT");
        const PanelSwitches keep;
        SCMiner::setPanelToneMapped(false);
        const cv::Mat screen = cut.empty() ? cv::Mat() : onBlackScreen(cut, 1086, 1048, cv::Size(2560, 1440));
        SCMiner::TextLineReader* const lines = panelLinesFive();
        SCMiner::ScanPanel bare, read;
        const bool bareSees = !cut.empty() && SCMiner::readPanelFive(screen, bare, nullptr);
        const bool linesSee = !cut.empty() && lines && lines->ready() && SCMiner::readPanelFive(screen, read, lines);
        const SCMiner::FiveLook look = SCMiner::lastFiveLook();
        SCMiner::FiveSteadier steady;   // (as the app's: RockFeed.cpp - the steadier reads, the tally gives)
        steady.readRowsWith(lines);
        steady.readByLabel(true);
        steady.twoVoices(true);
        SCMiner::FiveTally tally;
        SCMiner::RockStats rock;
        bool given = false;
        for (int i = 0; i < 2 && linesSee; i++) {
            SCMiner::ScanPanel p;
            SCMiner::FiveLook l;
            SCMiner::readPanelFive(screen, p, lines, &l);
            SCMiner::RockStats steadied;
            steady.add(l, steadied);
            given = tally.add(SCMiner::fiveReadsOf(steady.lastLook(), true), rock);
        }
        allPassed &= check(!bareSees && linesSee && std::abs(read.labels.x - 1116) <= 6 &&
                               std::abs(read.labels.y - 1140) <= 6 && look.seen && !look.byColourOnly &&
                               !look.colourBelowBar && read.note.find("turret by short labels") != std::string::npos &&
                               given && rock.mass == 3092.0f && rock.resistance == 72.0f &&
                               std::abs(rock.instability - 25.82f) < 1e-3f,
                           "5.0 panel on the MOLE turret with a language pack's labels (MASS: RES: INST:): nothing "
                           "without the line reader; with it the short labels' column at the turret's bar, a clean "
                           "look, and two looks give 3092, 72%, 25.82 by line (got " + bare.note.substr(0, 60) +
                               " / " + read.note.substr(0, 150) + " / " + steady.note() + ")");
    }();
}

// Feedback 9 again: his MOLE pilot seat with the language pack's labels - a cut
// of his panel5_1 (Aslarite, 995 kg, 47%, 41.84, 3.10 SCU) blurred by 0.7 px,
// a picture a little softer than X11's, put back at its place. Without the line
// reader the game's column stands on the list's rows at a smaller size and
// nothing is read; with it the short labels' column stands at his labels, the
// look as one the game's column found there, and two looks give the rock.
void checkFiveBesideShortLabels(bool& allPassed) {
    [&] {
        const cv::Mat cut = testPicture("scanpanel/panel5_pilot_short_soft.png", L"SELFTEST_FIVE_PILOT_SHORT_SOFT");
        const PanelSwitches keep;
        SCMiner::setPanelToneMapped(false);
        // no language pack seen yet: the first look that may searches (put back below)
        const bool otherLabelsBefore = SCMiner::panelOtherLabels();
        SCMiner::setPanelOtherLabels(false);
        const cv::Mat screen = cut.empty() ? cv::Mat() : onBlackScreen(cut, 1725, 594, cv::Size(2560, 1440));
        SCMiner::TextLineReader* const lines = panelLinesFive();
        SCMiner::ScanPanel bare, read;
        const bool bareSees = !cut.empty() && SCMiner::readPanelFive(screen, bare, nullptr);
        const bool linesSee = !cut.empty() && lines && lines->ready() && SCMiner::readPanelFive(screen, read, lines);
        const SCMiner::FiveLook look = SCMiner::lastFiveLook();
        SCMiner::FiveSteadier steady;   // (as the app's: RockFeed.cpp - the steadier reads, the tally gives)
        steady.readRowsWith(lines);
        steady.readByLabel(true);
        steady.twoVoices(true);
        SCMiner::FiveTally tally;
        SCMiner::RockStats rock;
        bool given = false;
        for (int i = 0; i < 2 && linesSee; i++) {
            SCMiner::ScanPanel p;
            SCMiner::FiveLook l;
            SCMiner::readPanelFive(screen, p, lines, &l);
            SCMiner::RockStats steadied;
            steady.add(l, steadied);
            given = tally.add(SCMiner::fiveReadsOf(steady.lastLook(), true), rock) || given;
        }
        SCMiner::setPanelOtherLabels(otherLabelsBefore);
        allPassed &= check(!bareSees && linesSee && std::abs(read.labels.x - 1780) <= 6 &&
                               std::abs(read.labels.y - 677) <= 6 && look.seen && !look.byColourOnly &&
                               !look.colourBelowBar && read.note.find("; by short labels") != std::string::npos &&
                               given && rock.mass == 995.0f && rock.resistance == 47.0f &&
                               std::abs(rock.instability - 41.84f) < 1e-3f,
                           "5.0 panel in the MOLE pilot seat with a language pack's labels, a little softer: nothing "
                           "without the line reader; with it the short labels' column at his labels, a clean look, "
                           "and two looks give 995, 47%, 41.84 (got " + bare.note.substr(0, 60) + " / " +
                               read.note.substr(0, 150) + " / " + steady.note() + ")");
    }();
}

// The scan panel's labels as a player's language file has them (PanelLabels.h): what of them the panel reader is
// given, when it is given none, and out of which file
void checkPanelLabelsOfFile(bool& allPassed) {
    using SCMiner::PanelLabels;
    using SCMiner::PanelLabelsFile;
    const auto file = [](const std::string& mass, const std::string& resistance, const std::string& instability) {
        return "\xEF\xBB\xBFhud_mining_scanning_depositmass=" + mass + "\r\nhud_scanning_info_mass=Other\r\n" +
               "HUD_Mining_Scanning_Instability,P=" + instability + "\r\nhud_mining_scanning_resistance=" + resistance;
    };
    const auto labels = [&file](const std::string& mass, const std::string& resistance, const std::string& instability) {
        return SCMiner::panelLabelsIn(file(mass, resistance, instability));
    };
    const PanelLabels none{}, german = {"MASSE", "WIDERSTAND", "INSTBLT"}, starStrings = {"MASS", "RES", "INST"};
    const PanelLabels french = labels("Masse :", "R\xC3\x89sistance:", "<EM4>Instabilit\xC3\x89</EM4> :");
    const PanelLabels polish = labels("Masa:", "Op\xC3\xB3r:", "Niestabilno\xC5\x9B\xC4\x87:");
    allPassed &= check(labels("Masse:", "Widerstand:", "Instblt.:") == german &&
                           french == PanelLabels{"MASSE", "RESISTANCE", "INSTABILITE"} &&
                           polish == PanelLabels{"MASA", "OPOR", "NIESTABILNOSC"},
                       "the scan panel's labels out of a language file, in the letters the line reader tells apart: no "
                       "colon, dot, colour or accent (got " + french[1] + ", " + french[2] + ", " + polish[2] + ")");
    const std::string mass = "\xEB\x8C\x80\xEB\x9F\x89\xEC\x9D\x98:", resistance = "\xEC\xA0\x80\xED\x95\xAD:";
    allPassed &= check(labels("Mass:", "Resistance:", "Instability:") == none, "...the game's own words set nothing");
    allPassed &= check(labels(mass, resistance, "Inst:") == none && labels("Mass:", "Re.:", "Inst:") == none &&
                           SCMiner::panelLabelsIn("hud_mining_scanning_depositmass=Masse:\n") == none,
                       "...nor do three of which one is not there or has fewer than three such letters");

    const TempFolder folder("panellabels");
    const std::filesystem::path channel = folder.path() / "LIVE";
    const auto pack = [&channel](const char* language, const std::string& text) {
        writeFile(channel / "data" / "Localization" / language / "global.ini", text);
    };
    const auto look = [&channel](const std::string& cfg, const PanelLabelsFile& last) {
        writeFile(channel / "user.cfg", cfg + "\r\n");
        return SCMiner::panelLabelsFile(channel, last);
    };
    pack("english", file("Mass:", "Res:", "Inst:"));
    pack("german_(germany)", file("Masse:", "Widerstand:", "Instblt.:"));
    const std::string inGerman = "g_language = german_(germany)";
    const PanelLabelsFile first = look(inGerman, {});
    const PanelLabelsFile again = look(inGerman, PanelLabelsFile{first.version, starStrings});
    pack("german_(germany)", file("Masse:", "Widerstand:", "Instabilit\xC3\xA4t:"));
    const PanelLabelsFile changed = look(inGerman, first);
    const PanelLabelsFile english = look("g_language = english", changed);
    const PanelLabelsFile unset = look("r_width = 2560", english), absent = look("g_language = french_(france)", english);
    allPassed &= check(first.labels == german && again.labels == starStrings &&
                           changed.labels == PanelLabels{"MASSE", "WIDERSTAND", "INSTABILITAT"} &&
                           english.labels == starStrings && unset.labels == none && absent.labels == none,
                       "...they are the ones of the file the game reads, by user.cfg's language, read once a version "
                       "of it and anew when it changes; none where the game reads none (got " + first.labels[2] + ", " +
                           changed.labels[2] + ", " + english.labels[1] + ")");
}

// The label column set letter by letter for the words a language file has (columnOfWords, FiveColumn.cpp)
void checkFiveLabelColumn(bool& allPassed) {
    const SCMiner::PanelLabels before = SCMiner::panelLabels();
    const auto columnWith = [](const SCMiner::PanelLabels& words) {
        SCMiner::setPanelLabels(words);
        return SCMiner::five_detail::firstLabels().shape;
    };
    const cv::Mat game = columnWith({}), anew = columnWith(SCMiner::gamePanelLabels());
    cv::Mat alike(1, 1, CV_32F, cv::Scalar(0));
    if (!game.empty() && anew.rows == game.rows && anew.cols >= game.cols)
        cv::matchTemplate(game, anew.colRange(0, game.cols), alike, cv::TM_CCOEFF_NORMED);
    std::string without;   // (a letter is 5 units wide at least: thirty of one run past the game's column)
    for (char letter = 'A'; letter <= 'Z'; letter++) {
        if (columnWith({std::string(30, letter), "RES", "INST"}).cols < 150) without += letter;
    }
    SCMiner::setPanelLabels(before);
    allPassed &= check(alike.at<float>(0, 0) > 0.98f && without.empty(),
                       "5.0 label column set letter by letter: the game's own three words come out as its column (got " +
                           std::to_string(alike.at<float>(0, 0)) + "), and every letter A to Z has its cut (without: '" +
                           without + "')");
}

// Panels with a language pack's labels, cut out of his recordings of 1 December 2026 with the labels set anew in the
// panel's own letters: the Golem's over bright ground (824 kg, 23 %, 17.45) and the MOLE turret's over sunlit grass
// (1051 kg, 51 %, 45.81), each in a German pack's words and in StarStrings'. By the game's words the reader sees no
// panel there; with the language file's it stands at the labels, and the three rows read right. Over bright ground
// the German column stands in the ink itself: a clean look, which counts.
void checkFivePackLabels(bool& allPassed) {
    using SCMiner::FiveReads;
    using SCMiner::PanelLabels;
    struct Panel {
        const char* what;
        const char* picture;
        const wchar_t* resource;
        cv::Point cut, labels;
        PanelLabels words;
        const char* figures;
        bool clean;   // (FiveLook::colourBelowBar)
    };
    const PanelLabels german = {"MASSE", "WIDERSTAND", "INSTBLT"}, starStrings = {"MASS", "RES", "INST"};
    const PanelLabels before = SCMiner::panelLabels();
    const PanelSwitches keep;
    SCMiner::setPanelToneMapped(true);
    SCMiner::TextLineReader* const lines = panelLinesFive();
    for (const Panel& p : {Panel{"over bright ground with a German pack's labels", "scanpanel/panel5_golem_german.png",
                                 L"SELFTEST_FIVE_GOLEM_GERMAN", {3170, 443}, {3210, 543}, german, "824 23 17.45", true},
                           Panel{"over bright ground with StarStrings' labels", "scanpanel/panel5_golem_short.png",
                                 L"SELFTEST_FIVE_GOLEM_SHORT", {3160, 438}, {3200, 538}, starStrings, "824 23 17.45",
                                 false},
                           Panel{"on the MOLE turret with a German pack's labels", "scanpanel/panel5_turret_german.png",
                                 L"SELFTEST_FIVE_TURRET_GERMAN", {2359, 1122}, {2389, 1182}, german, "1051 51 45.81",
                                 false},
                           Panel{"on the MOLE turret with StarStrings' labels", "scanpanel/panel5_turret_short_lit.png",
                                 L"SELFTEST_FIVE_TURRET_SHORT_LIT", {2359, 1122}, {2389, 1182}, starStrings,
                                 "1051 51 45.81", false}}) {
        const cv::Mat cut = testPicture(p.picture, p.resource);
        const cv::Mat screen = cut.empty() ? cv::Mat() : onBlackScreen(cut, p.cut.x, p.cut.y);
        SCMiner::ScanPanel bare, read;
        SCMiner::FiveLook look;
        SCMiner::setPanelLabels({});
        const bool ready = !cut.empty() && lines && lines->ready();
        const bool gameSees = ready && SCMiner::readPanelFive(screen, bare, lines);
        SCMiner::setPanelLabels(p.words);
        const bool packSees = ready && SCMiner::readPanelFive(screen, read, lines, &look);
        std::string figures;
        for (const auto& [row, figure] : {std::pair{FiveReads::MASS, &look.mass}, std::pair{FiveReads::RES, &look.res},
                                          std::pair{FiveReads::INST, &look.inst}}) {
            std::string text = "-";   // (the row's cut by label, which the steadier reads: FiveFigure::labelRow)
            if (packSees) SCMiner::fiveTallyFigure(row, lines->read(figure->labelRow).text, text);
            figures += (row ? " " : "") + text;
        }
        allPassed &= check(!gameSees && packSees && std::abs(read.labels.x - p.labels.x) <= 6 &&
                               std::abs(read.labels.y - p.labels.y) <= 6 && figures == p.figures &&
                               (!p.clean || !look.colourBelowBar),
                           std::string("5.0 panel ") + p.what + ": none by the game's words; found by the language "
                               "file's, its rows " + p.figures + " (got " + bare.note.substr(0, 90) + " / " +
                               read.note.substr(0, 110) + " / " + figures + ")");
    }
    // ...and a column of the file's under the sure bar is no panel where the line reader does not read its words: three
    // that look much like the German on the panel, so that their column stands at the labels too
    const cv::Mat cut = testPicture("scanpanel/panel5_golem_german.png", L"SELFTEST_FIVE_GOLEM_GERMAN");
    SCMiner::setPanelLabels({"NABSF", "WLDFRBTAMD", "TMBTFLT"});
    SCMiner::ScanPanel unread;
    const bool sees = cut.empty() || !lines || !lines->ready() ||
                      SCMiner::readPanelFive(onBlackScreen(cut, 3170, 443), unread, lines);
    SCMiner::setPanelLabels(before);
    allPassed &= check(!sees && unread.note.find("; words ") != std::string::npos,
                       "5.0 panel: a language file's label column under the sure bar whose words the line reader does "
                       "not read there is none (got " + unread.note.substr(0, 200) + ")");
}

// A pack put in while the game runs: the panel still says the game's words. The look that finds them, with the German
// ones known, has them searched first from there on (otherLabelsFirst), until another file is set
void checkFiveFileNotReadYet(bool& allPassed) {
    using SCMiner::five_detail::firstLabels;
    const cv::Mat cut = testPicture("scanpanel/panel5_turret.png", L"SELFTEST_FIVE_TURRET");
    const SCMiner::PanelLabels before = SCMiner::panelLabels(), german = {"MASSE", "WIDERSTAND", "INSTBLT"};
    const PanelSwitches keep;
    SCMiner::TextLineReader* const lines = panelLinesFive();
    const cv::Mat screen = cut.empty() ? cv::Mat() : onBlackScreen(cut, 2311, 1056);
    SCMiner::ScanPanel found, again;
    SCMiner::setPanelLabels(german);
    const bool fileFirst = firstLabels().words == german;
    const bool seen = !cut.empty() && lines && lines->ready() && SCMiner::readPanelFive(screen, found, lines);
    const bool gameFirst = firstLabels().words == SCMiner::gamePanelLabels();
    const bool seenAgain = seen && SCMiner::readPanelFive(screen, again, lines);
    SCMiner::setPanelLabels({"MASS", "RES", "INST"});
    const bool nextFileFirst = firstLabels().words[1] == "RES";
    SCMiner::setPanelLabels(before);
    allPassed &= check(fileFirst && seen && found.note.find("; turret by game's (file's ") != std::string::npos && gameFirst &&
                           seenAgain && again.note.find("(file's ") == std::string::npos && nextFileFirst,
                       "5.0 panel: a language file the game has not read yet: the game's labels, once found on the panel, "
                       "are searched first until another file is set (got " + found.note.substr(0, 110) + " / " +
                           again.note.substr(0, 60) + ")");
}

// A label that runs into the cut its row's values are read from is painted over there (paintOverLabel): the
// Prospector's 665 kg, 35 %, 119.17 of 1 December 2026 with the Spanish labels, INESTABILIDAD: as far as 118 units
void checkFiveLongLabel(bool& allPassed) {
    const cv::Mat cut = testPicture("scanpanel/panel5_pilot_spanish.png", L"SELFTEST_FIVE_PILOT_SPANISH");
    const SCMiner::PanelLabels before = SCMiner::panelLabels();
    const PanelSwitches keep;
    SCMiner::setPanelToneMapped(true);
    SCMiner::TextLineReader* const lines = panelLinesFive();
    SCMiner::ScanPanel panel;
    SCMiner::FiveLook look;
    SCMiner::setPanelLabels({"MASA", "RESISTENCIA", "INESTABILIDAD"});
    const bool seen = !cut.empty() && lines && lines->ready() &&
                      SCMiner::readPanelFive(onBlackScreen(cut, 3083, 654), panel, lines, &look);
    SCMiner::setPanelLabels(before);
    const std::string row = seen ? lines->read(look.inst.labelRow).text : std::string();
    std::string figure;
    allPassed &= check(SCMiner::fiveTallyFigure(SCMiner::FiveReads::INST, row, figure) && figure == "119.17",
                       "5.0 panel: a label as long as INESTABILIDAD: is not read with its row's values: -34% 119.17 (got "
                       "'" + row + "', " + panel.note.substr(0, 60) + ")");
}

void checkFivePanel(bool& allPassed) {
    // 5.0 prints the laser's modifier in front of the figure, and the
    // figure already carries it: 88 % at +25 % is a rock of 70.4 %
    // (Nyx I, 13:19:46 on 15 November 2026). The panel's own writing
    // is taken as it stands, the volume with its SI prefix included,
    // and nothing else.
    {
        float res = 0, delta = 0, inst = 0, scu = 0, little = 0, minus = 0, junk = 0;
        const bool parsed = SCMiner::fivePercent("88%", res) && SCMiner::fiveDelta("+25%", delta) &&
                            SCMiner::fiveTwoPlaces("107.82", inst) && SCMiner::fiveVolume("15.46", scu) &&
                            std::abs(inst - 107.82f) < 1e-4f && std::abs(scu - 15.46f) < 1e-4f;
        const bool milli = SCMiner::fiveVolume("754.38m", little) && std::abs(little - 0.75438f) < 1e-6f;
        const bool negative = SCMiner::fiveDelta("-35%", minus) && minus == -35.0f;
        const bool refused = !SCMiner::fiveVolume("754.3m", junk) && !SCMiner::fiveDelta("25%", junk) &&
                             !SCMiner::fivePercent("101%", junk) && !SCMiner::fiveWhole("0232", junk) &&
                             !SCMiner::fiveShare("15.3%", junk);
        const float own = SCMiner::rockOwnResistance(res, delta != 0, 1.0f + delta / 100.0f);
        allPassed &= check(parsed && milli && negative && refused && std::abs(own - 70.4f) < 0.01f,
                           "5.0 panel: 88 % at +25 % is a rock of 70.4 %, 754.38m SCU is 0.75438 SCU");
        // ...and its list goes into 4.10's lines: Savrilium twice, each
        // with its own quality, Gold, and the inert rest at 0
        SCMiner::RockContents list;
        for (const auto& [share, quality] : {std::pair<float, int>{15.30f, 580}, {38.80f, 322}, {6.54f, 553}, {39.34f, 0}}) {
            SCMiner::RockPartRead part;
            part.percent = share;
            part.quality = quality;
            part.inert = quality == 0;
            list.parts.push_back(part);
        }
        const bool named = SCMiner::nameContentsByRock("Savrilium", list) && SCMiner::contentsHold(list);
        allPassed &= check(named && list.parts.size() == 4 && list.parts[0].ore == "Savrilium" &&
                               list.parts[1].ore == "Savrilium" && list.parts[2].ore == "Gold" && list.parts[3].inert,
                           "5.0 list: Savrilium 580 and 322 stay two lines, Gold 553, the inert rest");
        // (how many numerals two masses differ in, set right-aligned)
        const bool counted = SCMiner::numeralsOff("2322", "2382") == 1 && SCMiner::numeralsOff("2322", "1139") == 4;
        // The slashed zero against the eight: an eight shows both its
        // counters dark, the zero's slash fills one of them; a glyph
        // halfway between the two is neither
        {
            // the built-in shapes, a numeral's advance (9) from their right edge
            auto shapeOf = [](char glyph) {
                for (int i = 0; i < SCMiner::FIVE_SHAPE_COUNT; i++) {
                    const SCMiner::FiveShape& s = SCMiner::FIVE_SHAPES[i];
                    if (s.glyph == glyph && s.height == 16 && s.width >= 9) {
                        const cv::Mat all(s.height, s.width, CV_32F, const_cast<float*>(s.grey));
                        return cv::Mat(all(cv::Rect(s.width - 9, 0, 9, 16)).clone());
                    }
                }
                return cv::Mat(16, 9, CV_32F, cv::Scalar(0));
            };
            const cv::Mat zero = shapeOf('0'), eight = shapeOf('8');
            const cv::Mat between = (zero + eight) / 2;
            allPassed &= check(SCMiner::zeroOrEight(zero) == '0' && SCMiner::zeroOrEight(eight) == '8' &&
                                   SCMiner::zeroOrEight(between) == 0,
                               "5.0 panel: the slashed zero and the eight told apart by their counters, "
                               "a glyph between them left unread");
        }
        allPassed &= check(counted && SCMiner::numeralsOff("954", "1954") == 1 &&
                               SCMiner::numeralsOff("88", "1139") == 4,
                           "5.0 panel: how many numerals two masses differ in, set right-aligned");
        // Where the 5.0 reader lands on the Golem's panel, the MOLE
        // pilot seat's (PTU recording of 17 November 2026) and the
        // MOLE turret's row under the reticle (the app's own snapshot
        // of 08:55:14): the label column, the figures' words, the
        // list's lines. Which glyphs it reads there is not checked: a
        // recording does not tell the thin numerals apart well enough
        // (PanelFive.cpp).
        {
            const cv::Mat golemCut = testPicture("scanpanel/panel5_golem.png", L"SELFTEST_FIVE_GOLEM");
            const cv::Mat moleCut = testPicture("scanpanel/panel5_mole_pilot.png", L"SELFTEST_FIVE_MOLE");
            const cv::Mat turretCut = testPicture("scanpanel/panel5_turret.png", L"SELFTEST_FIVE_TURRET");
            allPassed &= check(!golemCut.empty() && !moleCut.empty() && !turretCut.empty(),
                               "the 5.0 panels of the Golem, the MOLE pilot seat and the MOLE turret are beside "
                               "the build or inside the exe");
            const cv::Mat golemScreen = onBlackScreen(golemCut, 3086, 413),
                          moleScreen = onBlackScreen(moleCut, 3018, 582);
            SCMiner::ScanPanel golem, mole;
            const bool golemSeen = !golemCut.empty() && SCMiner::readPanelFive(golemScreen, golem, nullptr);
            const bool moleSeen = !moleCut.empty() && SCMiner::readPanelFive(moleScreen, mole, nullptr);
            // the Golem: 5646 with the triangle close after it, 39.52 SCU
            allPassed &= check(golemSeen && golem.labelGlyph == SCMiner::FIVE_PANEL &&
                                   std::abs(golem.labels.x - 3165) <= 6 && std::abs(golem.labels.y - 526) <= 6 &&
                                   golem.massText.size() == 4 &&
                                   golem.note.find(" -; delta") == std::string::npos,
                               "5.0 panel on the Golem: its column, the mass's four numerals before the triangle, "
                               "the volume (got " + golem.note.substr(0, 140) + ")");
            // the MOLE pilot seat: 27519, and three lines - 14.57% 521,
            // 51.80% 325, 33.62% and INERT MATERIALS scrolled to its end
            const std::vector<SCMiner::FiveListLine> rows =
                moleSeen ? SCMiner::readFiveList(moleScreen, mole) : std::vector<SCMiner::FiveListLine>();
            std::string taken;
            bool shares = rows.size() == 3;
            for (const SCMiner::FiveListLine& row : rows) {
                shares &= row.shareText.size() == 6 && row.shareText.back() == '%';
                taken += " " + row.shareText + "|" + row.qualityText;
            }
            allPassed &= check(moleSeen && std::abs(mole.labels.x - 3086) <= 6 && std::abs(mole.labels.y - 678) <= 6 &&
                                   mole.massText.size() == 5 && shares && rows[0].qualityText.size() == 3 &&
                                   rows[1].qualityText.size() == 3,
                               "5.0 panel on the MOLE pilot seat: its column, the mass's five numerals, three list "
                               "lines, each share whole and nothing more (got " + mole.massText + taken + ")");
            // the MOLE turret: its row under the reticle - 27519, 0%,
            // -35% 20.83, 34.63 SCU right of the figures, and the same
            // three lines with INERT MATERIAL cut by its scroll
            const cv::Mat turretScreen = onBlackScreen(turretCut, 2311, 1056);
            SCMiner::ScanPanel turret;
            const bool turretSeen = !turretCut.empty() && SCMiner::readPanelFive(turretScreen, turret, nullptr);
            const std::vector<SCMiner::FiveListLine> turretRows =
                turretSeen ? SCMiner::readFiveList(turretScreen, turret) : std::vector<SCMiner::FiveListLine>();
            std::string turretTaken;
            bool turretShares = turretRows.size() == 3;
            for (const SCMiner::FiveListLine& row : turretRows) {
                turretShares &= row.shareText.size() == 6 && row.shareText.back() == '%';
                turretTaken += " " + row.shareText + "|" + row.qualityText;
            }
            allPassed &= check(turretSeen && std::abs(turret.labels.x - 2388) <= 6 &&
                                   std::abs(turret.labels.y - 1162) <= 6 && turret.massText.size() == 5 &&
                                   turret.note.find(" -; delta") == std::string::npos && turretShares &&
                                   turretRows[0].qualityText.size() == 3 && turretRows[1].qualityText.size() == 3,
                               "5.0 panel on the MOLE turret: its column under the reticle, the mass's five "
                               "numerals, the volume right of them, three list lines (got " +
                                   turret.note.substr(0, 120) + turretTaken + ")");
            // The same turret made up on sunlit grass (turret round 1, after
            // the MOLE's 1051 kg rock of 1 December 2026, 232327): yellow-
            // green tufts as large as the strokes and nearly as bright as the
            // labels in the brightest channel, the lettering laid over them.
            // The ink alone finds no turret column at the turret's bar; in
            // the labels' own colour (turretByColour) the column stands at
            // its place, the line reader reads the label words there, and
            // the look is weak - by colour under the sure bar. The lettering
            // in the grass's own colour, and the grass alone: no look.
            {
                auto grass = [](int x, int y) {
                    const int cx = x / 6, cy = y / 6;
                    const int h = (int)(((long long)cx * 7919 + (long long)cy * 104729 + (long long)cx * cy * 31) % 100);
                    if (h < 35) {
                        const int lx = x - cx * 6 - h % 3, ly = y - cy * 6 - (h / 3) % 3;
                        if (lx >= 0 && lx < 4 && ly >= 0 && ly < 4) return cv::Vec3b(90, 235, 225);
                    }
                    return cv::Vec3b(40, 120, 110);
                };
                auto onGrass = [&](bool withCut, bool grassColoured) {
                    cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                    for (int y = 950; y < 1420; y++) {
                        for (int x = 2200; x < 3150; x++) {
                            cv::Vec3b g = grass(x, y);
                            const int cx = x - 2311, cy = y - 1056;
                            if (withCut && !turretCut.empty() && cx >= 0 && cx < turretCut.cols && cy >= 0 &&
                                cy < turretCut.rows) {
                                cv::Vec3b c = turretCut.at<cv::Vec3b>(cy, cx);
                                const int m = (std::max)({(int)c[0], (int)c[1], (int)c[2]});
                                const double a = (std::min)(1.0, (std::max)(0.0, (m - 140) / 70.0));
                                if (grassColoured && a > 0)
                                    c = cv::Vec3b((uchar)(m * 90 / 235), (uchar)m, (uchar)(m * 225 / 235));
                                for (int k = 0; k < 3; k++) g[k] = (uchar)std::lround(a * c[k] + (1 - a) * g[k]);
                            }
                            screen.at<cv::Vec3b>(y, x) = g;
                        }
                    }
                    return screen;
                };
                SCMiner::TextLineReader* const lines = panelLinesFive();
                const cv::Mat sunlit = onGrass(true, false);
                SCMiner::ScanPanel byInk, byColour, inGrassColour, grassAlone;
                const bool inkSees = SCMiner::readPanelFive(sunlit, byInk, nullptr);
                const bool colourSees = lines && lines->ready() && SCMiner::readPanelFive(sunlit, byColour, lines);
                const SCMiner::FiveLook weak = SCMiner::lastFiveLook();
                const bool grassColourSees = lines && SCMiner::readPanelFive(onGrass(true, true), inGrassColour, lines);
                const bool grassSees = lines && SCMiner::readPanelFive(onGrass(false, false), grassAlone, lines);
                allPassed &= check(!inkSees && colourSees && std::abs(byColour.labels.x - 2388) <= 6 &&
                                       std::abs(byColour.labels.y - 1162) <= 6 && weak.seen && weak.byColourOnly &&
                                       weak.colourBelowBar &&
                                       byColour.note.find("turret by colour") != std::string::npos &&
                                       !grassColourSees && !grassSees,
                                   "5.0 panel on the MOLE turret on sunlit grass: found in its labels' own colour where "
                                   "the line reader reads the label words, a weak look; the lettering in the grass's "
                                   "colour and the grass alone give none (got " + byInk.note.substr(0, 60) + " / " +
                                       byColour.note.substr(0, 150) + " / " + inGrassColour.note.substr(0, 60) + " / " +
                                       grassAlone.note.substr(0, 60) + ")");
            }
            // His turret snapshot of 18 December 2026 (5.0 PTU 13461600,
            // 110630, HDR desktop, tone mapped): the row over sunlit rock,
            // its labels pale, a Torite rock of 51 kg, 31%, 8.38, 1.65 SCU.
            // The ink alone and the labels' own colour stand at 0.64 there,
            // under the turret's bar, and the line reader reads all three
            // label words: a weak look at the place. (The figures and the
            // list come by line over the looks, as in the app: --panelbench.)
            {
                const cv::Mat cut = testPicture("scanpanel/panel5_turret_1218.png", L"SELFTEST_FIVE_TURRET_1218");
                const PanelSwitches keep;
                SCMiner::setPanelToneMapped(true);
                const cv::Mat screen = cut.empty() ? cv::Mat() : onBlackScreen(cut, 2300, 1090);
                SCMiner::TextLineReader* const lines = panelLinesFive();
                SCMiner::ScanPanel byInk, byWords;
                const bool inkSees = !cut.empty() && SCMiner::readPanelFive(screen, byInk, nullptr);
                const bool wordsSee =
                    !cut.empty() && lines && lines->ready() && SCMiner::readPanelFive(screen, byWords, lines);
                const SCMiner::FiveLook weak = SCMiner::lastFiveLook();
                allPassed &= check(!inkSees && wordsSee && std::abs(byWords.labels.x - 2389) <= 6 &&
                                       std::abs(byWords.labels.y - 1179) <= 6 && weak.seen && weak.colourBelowBar &&
                                       byWords.note.find("turret by colour") != std::string::npos,
                                   "5.0 panel on the MOLE turret's row over sunlit rock: under the turret's bar, "
                                   "taken where the line reader reads all three label words, a weak look; the ink "
                                   "alone gives none (got " + byInk.note.substr(0, 60) + " / " +
                                       byWords.note.substr(0, 150) + ")");
            }
            checkFiveTurretShortLabels(allPassed);
            checkFiveBesideShortLabels(allPassed);
            checkPanelLabelsOfFile(allPassed);
            checkFiveLabelColumn(allPassed);
            checkFivePackLabels(allPassed);
            checkFiveFileNotReadYet(allPassed);
            checkFiveLongLabel(allPassed);
            // The app's own picture of a Torite rock on the PTU (17
            // November 2026 12:15:04, MOLE pilot seat, HDR desktop, tone
            // mapped): 4975, 24%, 168.58, 15.04 SCU. The resistance reads
            // sure: 0.31 from halfway to the likeliest other glyph with
            // the glyphs' likeness taken over the matching's own shifts,
            // 0.27 at one alignment.
            const cv::Mat toriteCut = testPicture("scanpanel/panel5_torite.png", L"SELFTEST_FIVE_TORITE");
            SCMiner::ScanPanel torite;
            bool toriteSeen = false;
            {
                const PanelSwitches keep;
                SCMiner::setPanelToneMapped(true);
                toriteSeen =
                    !toriteCut.empty() && SCMiner::readPanelFive(onBlackScreen(toriteCut, 3001, 596), torite, nullptr);
            }
            allPassed &= check(toriteSeen && torite.note.find(" -/24%(") != std::string::npos,
                               "5.0 panel on the app's picture of a Torite rock: the resistance 24% sure (got " +
                                   torite.note.substr(0, 160) + ")");
            // The app's own picture of the Golem's panel (17 November
            // 2026 08:33:50, HDR desktop, tone mapped): 18782, 0%, +35%
            // 28.80, 26.28 SCU. The resistance's zero reads sure: its
            // counters measure 0.78, a zero on a tone-mapped frame from
            // 0.77 up, elsewhere from 0.80.
            const cv::Mat golemAppCut = testPicture("scanpanel/panel5_golem_app.png", L"SELFTEST_FIVE_GOLEM_APP");
            SCMiner::ScanPanel golemApp;
            bool golemAppSeen = false;
            {
                const PanelSwitches keep;
                SCMiner::setPanelToneMapped(true);
                golemAppSeen = !golemAppCut.empty() &&
                               SCMiner::readPanelFive(onBlackScreen(golemAppCut, 3133, 462), golemApp, nullptr);
            }
            allPassed &= check(golemAppSeen && golemApp.note.find(" -/0%(") != std::string::npos,
                               "5.0 panel on the app's picture of the Golem: the resistance 0% sure (got " +
                                   golemApp.note.substr(0, 160) + ")");
            // Two looks of the recording of 17 November 2026 (07:58:11
            // and 07:58:12, MOLE pilot seat, 27519 kg): neither is sure
            // of the mass - its least sure numeral 0.20 and 0.25 of the
            // way from halfway on the recording - and the steadier
            // settles it over both
            SCMiner::FiveSteadier recorded;
            bool eachUnsure = true;
            std::string lookTexts;
            for (const auto& [file, resource] :
                 {std::pair<const char*, const wchar_t*>{"scanpanel/panel5_mole_075811.png", L"SELFTEST_FIVE_MOLE_811"},
                  {"scanpanel/panel5_mole_075812.png", L"SELFTEST_FIVE_MOLE_812"}}) {
                const cv::Mat cut = testPicture(file, resource);
                SCMiner::ScanPanel p;
                SCMiner::FiveLook l;
                const bool seen = !cut.empty() && SCMiner::readPanelFive(onBlackScreen(cut, 3018, 582), p, nullptr, &l);
                eachUnsure = eachUnsure && seen && l.mass.seen && !l.mass.sure && l.mass.text == "27519";
                lookTexts += " " + l.mass.text + (l.mass.sure ? "" : "?");
                SCMiner::RockStats unused;
                recorded.add(l, unused);
            }
            allPassed &= check(eachUnsure && recorded.note().find(" m=27519/2") != std::string::npos,
                               "5.0 panel over two looks of the recording: neither sure of 27519, the steadier "
                               "settles it (looks" + lookTexts + ", got " + recorded.note() + ")");
            // The app's own picture of the Golem read with the second
            // reader as the app reads it: each figure's row by line
            // (the instability with its modifier), and two such looks
            // give the rock 18782 kg, 0%, +35% 28.80 - the glyphs'
            // sums alone do not settle it. (The app reads a 5.0
            // panel's rows with the 5.0 model.)
            SCMiner::TextLineReader rowReader;
            const bool rowReaderReady = rowReader.loadEmbedded(SCMiner::TextLineReader::Model::Five);
            SCMiner::FiveSteadier golemLines;
            SCMiner::FiveSteadier golemGlyphs;
            golemLines.readRowsWith(&rowReader);
            SCMiner::RockStats golemRock, glyphsRock;
            // The summed list's shares weighed on the app's own Golem picture:
            // every share's ln P off the tree of their characters
            // (fiveShareLikelihoods) is the reader's own forward pass
            // (TextLineReader::logLikelihood) on 6.24% or 624%, whichever is likelier
            [&] {
                if (!rowReaderReady || golemAppCut.empty()) return;
                const PanelSwitches keep;
                SCMiner::setPanelToneMapped(true);
                SCMiner::ScanPanel p;
                SCMiner::FiveLook l;
                SCMiner::readPanelFive(onBlackScreen(golemAppCut, 3133, 462), p, &rowReader, &l);
                bool cut = !l.list.empty() && l.listWords.size() == l.list.size() && !l.list[0].labelRow.empty();
                double most = 0, top = -1e300;
                int compared = 0;
                if (cut) {
                    const std::array<int, 6>& w = l.listWords[0];
                    const cv::Mat probs =
                        rowReader.probabilities(l.list[0].labelRow(cv::Range::all(), cv::Range(w[0], w[1])));
                    const std::vector<double> ll = SCMiner::fiveShareLikelihoods(probs, rowReader);
                    cut = ll.size() == 10001;
                    std::vector<double> want(10001, -1e300);
                    for (int h = 1; cut && h <= 10000; h += 7) {
                        char text[16];
                        std::vector<int> c;
                        std::snprintf(text, sizeof(text), "%d.%02d%%", h / 100, h % 100);
                        rowReader.classesOf(text, c);
                        want[h] = SCMiner::TextLineReader::logLikelihood(probs, c);
                        if (h >= 100) {
                            std::snprintf(text, sizeof(text), "%d%02d%%", h / 100, h % 100);
                            rowReader.classesOf(text, c);
                            want[h] = (std::max)(want[h], SCMiner::TextLineReader::logLikelihood(probs, c));
                        }
                        top = (std::max)(top, want[h]);
                    }
                    for (int h = 1; cut && h <= 10000; h += 7) {
                        if (want[h] > top - 500) {
                            most = (std::max)(most, std::abs(ll[h] - want[h]));
                            compared++;
                        } else if (ll[h] > top - 400) {
                            most = (std::max)(most, 1.0);
                        }
                    }
                }
                allPassed &= check(cut && compared > 100 && most < 1e-6,
                                   "5.0 summed list: every share's ln P on a list line of the app's Golem picture is "
                                   "the reader's own (" + std::to_string(compared) + " shares, off by at most " +
                                       std::to_string(most) + ")");
            }();
            bool golemGiven = false, glyphsGiven = false;
            std::string golemRows;
            for (int i = 0; i < 2 && rowReaderReady && !golemAppCut.empty(); i++) {
                const PanelSwitches keep;
                SCMiner::setPanelToneMapped(true);
                SCMiner::ScanPanel p;
                SCMiner::FiveLook l;
                SCMiner::readPanelFive(onBlackScreen(golemAppCut, 3133, 462), p, &rowReader, &l);
                golemGiven = golemLines.add(l, golemRock);
                if (i == 0) {
                    const SCMiner::FiveLook& read = golemLines.lastLook();
                    golemRows = "'" + read.mass.lineText + "' '" + read.res.lineText + "' '" + read.inst.lineText +
                                "' '" + read.volume.lineText + "'";
                }
                SCMiner::FiveLook bare = l;
                for (SCMiner::FiveFigure* f : {&bare.mass, &bare.res, &bare.inst, &bare.volume}) f->lineMean = -1;
                glyphsGiven = golemGlyphs.add(bare, glyphsRock);
            }
            allPassed &= check(rowReaderReady && golemGiven && golemRock.mass == 18782.0f &&
                                   golemRock.resistance == 0.0f && std::abs(golemRock.instability - 28.80f) < 1e-3f &&
                                   golemRock.instabilityDelta == 35.0f && !glyphsGiven,
                               "5.0 panel on the app's picture of the Golem, its rows read by line: two looks "
                               "give 18782, 0%, +35% 28.80 (rows " + golemRows + ", got " + golemLines.note() +
                                   "; the glyphs alone " + golemGlyphs.note() + ")");
            // ...and by line only the rows the rock still needs (a row
            // costs the second reader 50-60 ms, the app looks every
            // 0.7 s): readPanelFive cuts the rows and reads none, the
            // steadier reads the four on the first look, on the
            // second the mass, the instability and the volume its
            // glyphs leave open (the resistance's settled), none once
            // the rock and its volume are settled
            SCMiner::FiveSteadier golemCost;
            golemCost.readRowsWith(&rowReader);
            std::string rowsRead;
            bool cutNotRead = true, givenThird = false;
            for (int i = 0; i < 3 && rowReaderReady && !golemAppCut.empty(); i++) {
                const PanelSwitches keep;
                SCMiner::setPanelToneMapped(true);
                SCMiner::ScanPanel p;
                SCMiner::FiveLook l;
                SCMiner::readPanelFive(onBlackScreen(golemAppCut, 3133, 462), p, &rowReader, &l);
                for (const SCMiner::FiveFigure* f : {&l.mass, &l.res, &l.inst, &l.volume})
                    cutNotRead = cutNotRead && f->lineMean < 0 && !f->row.empty();
                SCMiner::RockStats r;
                givenThird = golemCost.add(l, r) && r.mass == 18782.0f;
                const SCMiner::FiveLook& read = golemCost.lastLook();
                int n = 0;
                for (const SCMiner::FiveFigure* f : {&read.mass, &read.res, &read.inst, &read.volume})
                    n += f->lineMean >= 0 ? 1 : 0;
                rowsRead += std::to_string(n);
            }
            allPassed &= check(rowReaderReady && cutNotRead && rowsRead == "430" && givenThird,
                               "5.0 panel on the app's picture of the Golem: the rows read by line only while "
                               "the rock needs them, 4, 3 and 0 on three looks (got " + rowsRead + ", " +
                                   golemCost.note() + ")");
            // ...and the ore's row cut for the steadier's guard
            // against the scan's stand-in: IRON (ORE) by line
            std::string golemOre = "-";
            if (rowReaderReady && !golemAppCut.empty()) {
                const PanelSwitches keep;
                SCMiner::setPanelToneMapped(true);
                SCMiner::ScanPanel p;
                SCMiner::FiveLook l;
                SCMiner::readPanelFive(onBlackScreen(golemAppCut, 3133, 462), p, &rowReader, &l);
                golemOre = l.ore.row.empty() ? "no row" : SCMiner::snapOreName(rowReader.read(l.ore.row).text);
            }
            allPassed &= check(golemOre == "Iron", "5.0 panel on the app's picture of the Golem: the ore's row "
                                                   "cut for the steadier reads Iron by line (got " + golemOre + ")");
            // The Gatac Hyun's 5.0 panel (the app's recording of 22 November
            // 2026, PTU 5.0, Nyx I, on the ground): 925 kg, 0%, -35% 3.97,
            // 14.10 SCU in its lettering split in colour. The glyphs read
            // 935, 3.07 and 0.30, sure of the 0 in the 9's place; the rows by
            // label read every figure right. Outside the Hyun the glyphs hold
            // the rock over four looks; in it (setPanelHyun) the second look
            // gives it, its volume too.
            [&] {
                const cv::Mat hyunCut = testPicture("scanpanel/panel5_hyun_ground.png", L"SELFTEST_FIVE_HYUN");
                const PanelSwitches keep;
                SCMiner::FiveSteadier outside, inside;
                for (SCMiner::FiveSteadier* s : {&outside, &inside}) {
                    s->readRowsWith(&rowReader);
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats insideRock;
                bool outsideGiven = false;
                int insideAt = 0;
                SCMiner::setPanelToneMapped(true);
                for (int i = 1; i <= 4 && rowReaderReady && !hyunCut.empty(); i++) {
                    SCMiner::ScanPanel p;
                    SCMiner::FiveLook l;
                    SCMiner::readPanelFive(onBlackScreen(hyunCut, 3015, 525), p, &rowReader, &l);
                    SCMiner::RockStats r;
                    SCMiner::setPanelHyun(false);
                    outsideGiven = outside.add(l, r) || outsideGiven;
                    SCMiner::setPanelHyun(true);
                    if (inside.add(l, r) && insideAt == 0) {
                        insideAt = i;
                        insideRock = r;
                    }
                }
                allPassed &= check(!hyunCut.empty() && rowReaderReady && !outsideGiven && insideAt == 2 &&
                                       insideRock.mass == 925.0f && insideRock.resistance == 0.0f &&
                                       std::abs(insideRock.instability - 3.97f) < 1e-3f &&
                                       insideRock.instabilityDelta == -35.0f && std::abs(insideRock.scu - 14.10f) < 1e-3f,
                                   "5.0 panel of the Gatac Hyun, its lettering split in colour: outside the Hyun its "
                                   "glyphs (3.07 for 3.97) hold it over four looks, in it the second look gives 925, "
                                   "0%, -35% 3.97 and 14.10 SCU (outside " +
                                       outside.note().substr(0, 120) + "; in it at look " + std::to_string(insideAt) +
                                       ", " + inside.note().substr(0, 120) + ")");
            }();
            // ...and before sunlit pale rock (his live test of 1 December
            // 2026, 222229, the panel stood 30 s and no look read it): its
            // label column matches under the sure bar and the ink finds no
            // word at the panel's right edge, where the MASS row read by
            // line is 455 - the look reads the panel, the row kept for the
            // steadier's reading by label (massByLine)
            [&] {
                const cv::Mat brightCut = testPicture("scanpanel/panel5_hyun_bright.png", L"SELFTEST_FIVE_HYUN_BRIGHT");
                const PanelSwitches keep;
                SCMiner::setPanelToneMapped(true);
                SCMiner::ScanPanel p;
                SCMiner::FiveLook l;
                const bool read = rowReaderReady && !brightCut.empty() &&
                                  SCMiner::readPanelFive(onBlackScreen(brightCut, 2950, 510), p, &rowReader, &l);
                std::string mass = l.mass.labelText;
                mass.erase(0, (std::min)(mass.size(), mass.find_first_not_of(' ')));
                while (!mass.empty() && mass.back() == ' ') mass.pop_back();
                allPassed &= check(read && l.seen && p.note.find("the mass by line at the right edge") != std::string::npos &&
                                       mass == "455" && l.mass.labelMean >= 0.90f,
                                   "5.0 panel of the Gatac Hyun before sunlit rock: a column under the sure bar with no "
                                   "word at its right edge by ink reads the panel where the MASS row by line reads 455 "
                                   "(got '" + mass + "', " + p.note.substr(0, 140) + ")");
            }();
            // The line reader's two models as their owners load them:
            // the shipped one for the HUD and the terminals, the one
            // fine-tuned on 5.0's lettering
            // (resources/textline_five.onnx) for the 5.0 panel and its
            // list - each by its size and its bytes' FNV-1a hash
            [&] {
                using Model = SCMiner::TextLineReader::Model;
                SCMiner::TextLineReader* const shipped = panelLines();
                SCMiner::TextLineReader* const five = panelLinesFive();
                const std::uint64_t shippedHash = shipped ? shipped->modelHash() : 0;
                const std::uint64_t fiveHash = five ? five->modelHash() : 0;
                char got[96];
                std::snprintf(got, sizeof(got), "%016llx %zu, %016llx %zu", (unsigned long long)shippedHash,
                              shipped ? shipped->modelBytes() : 0, (unsigned long long)fiveHash,
                              five ? five->modelBytes() : 0);
                allPassed &= check(shipped && five && shipped->model() == Model::Shipped &&
                                       five->model() == Model::Five && shipped->modelBytes() == 10822280 &&
                                       five->modelBytes() == 10822280 && shippedHash == 0xe7e82f9922c0acebull &&
                                       fiveHash == 0x38a4b263c76b0baeull,
                                   std::string("the line reader's two models: the shipped one for the HUD and "
                                               "the terminals, the fine-tuned one for the 5.0 panel and its list "
                                               "(got ") + got + ")");
            }();
            // ...and the 5.0 panel's rows as the app's look cuts them
            // (readScanPanel at 5.0, given both readers), read with the
            // 5.0 model: the MOLE turret's resistance cut tighter (the
            // second reading, FiveSteadier::byTwoReadings) reads 0%
            // where the shipped model reads 10%, and the Golem's mass
            // stretched from 180 units (the third reading) 5646 where
            // it reads 56467
            [&] {
                SCMiner::OCREngine never;
                SCMiner::TextLineReader* const shipped = panelLines();
                SCMiner::TextLineReader* const five = panelLinesFive();
                auto cutOf = [&](const cv::Mat& screen, bool stretched, size_t k) {
                    SCMiner::readScanPanel(screen, never, shipped, five);
                    const SCMiner::FiveLook& l = SCMiner::lastFiveLook();
                    const std::vector<SCMiner::FiveLook::Tight>& cuts = stretched ? l.third : l.tight;
                    return k < cuts.size() ? cuts[k].row.clone() : cv::Mat();
                };
                const cv::Mat turretRes = cutOf(onBlackScreen(turretCut, 2311, 1056), false, 1);
                const cv::Mat golemMass = cutOf(onBlackScreen(golemCut, 3086, 413), true, 1);
                auto text = [](SCMiner::TextLineReader* reader, const cv::Mat& row) {
                    if (!reader || row.empty()) return std::string("-");
                    std::string read = reader->read(row).text;
                    const size_t from = read.find_first_not_of(' ');
                    const size_t to = read.find_last_not_of(' ');
                    return from == std::string::npos ? std::string() : read.substr(from, to + 1 - from);
                };
                const std::string fiveRes = text(five, turretRes), shippedRes = text(shipped, turretRes);
                const std::string fiveMass = text(five, golemMass), shippedMass = text(shipped, golemMass);
                allPassed &= check(fiveRes == "0%" && shippedRes != fiveRes && fiveMass == "5646" &&
                                       shippedMass != fiveMass,
                                   "5.0 panel's rows read with the 5.0 model: the MOLE turret's resistance "
                                   "cut tighter 0%, the Golem's mass stretched 5646 (got '" + fiveRes + "' '" +
                                       fiveMass + "', the shipped model '" + shippedRes + "' '" + shippedMass + "')");
            }();
        }
        // Several looks at one 5.0 panel read as one (FiveSteadier),
        // on made-up looks: each glyph place with the scores of the
        // glyphs allowed there and how far apart they are (2 (1 -
        // likeness), as the margin takes it)
        {
            auto place = [](const std::string& glyphs, std::vector<float> scores, float apart) {
                SCMiner::FivePlace p;
                p.glyphs = glyphs;
                p.scores = std::move(scores);
                const size_t n = glyphs.size();
                p.apart.assign(n * n, 0.0f);
                for (size_t i = 0; i < n; i++) {
                    for (size_t j = 0; j < n; j++) {
                        if (i != j) p.apart[i * n + j] = apart;
                    }
                }
                return p;
            };
            auto figure = [](const std::string& text, std::vector<SCMiner::FivePlace> places) {
                SCMiner::FiveFigure f;
                f.seen = true;
                f.whole = true;
                f.text = text;
                f.places = std::move(places);
                return f;
            };
            // the mass 68: its six against an eight in the first
            // place, its eight against a six in the second, each 0.2
            // apart; 22% and 1.25 read clearly, no modifiers
            auto look = [&](float six, float eight, float sixLast, float eightLast) {
                SCMiner::FiveLook l;
                l.seen = true;
                l.toneMapped = true;
                l.scale = 1.0;
                l.mass = figure("68", {place("68", {six, eight}, 0.2f), place("68", {sixLast, eightLast}, 0.2f)});
                l.res = figure("22%", {place("27", {0.95f, 0.5f}, 1.0f), place("27", {0.95f, 0.5f}, 1.0f),
                                       place("%", {0.95f}, 0.0f)});
                l.inst = figure("1.25", {place("17", {0.95f, 0.5f}, 1.0f), place(".", {0.95f}, 0.0f),
                                         place("27", {0.95f, 0.5f}, 1.0f), place("5", {0.95f}, 0.0f)});
                l.resWords = 0;
                l.instWords = 0;
                return l;
            };
            const SCMiner::FiveLook sure = look(0.95f, 0.80f, 0.80f, 0.95f);
            SCMiner::RockStats rock;
            // neither look is sure of the mass - 0.2 and 0.25 of the
            // way from halfway, under the bar 0.3 - and their sums
            // stand 0.40 from it
            SCMiner::FiveSteadier sums;
            const bool firstGiven = sums.add(look(0.90f, 0.86f, 0.80f, 0.92f), rock);
            const bool waitedOnFirst = sums.waiting();
            const bool secondGiven = sums.add(look(0.92f, 0.80f, 0.87f, 0.92f), rock);
            allPassed &= check(!firstGiven && secondGiven && rock.mass == 68.0f && rock.resistance == 22.0f &&
                                   std::abs(rock.instability - 1.25f) < 1e-4f,
                               "5.0 panel over several looks: two looks, neither sure of the mass, settle 68 "
                               "together (got " + sums.note() + ")");
            // the app looks again on the next scan while the steadier waits
            const bool waitedOnGiven = sums.waiting();
            sums.clear();
            allPassed &= check(waitedOnFirst && !waitedOnGiven && !sums.waiting(),
                               "5.0 panel over several looks: a rock held and not given yet is waited for, a rock "
                               "given and an empty steadier are not");
            // another rock: a look clearly an eight where the sums of
            // four looks read a six starts them again, and the last
            // rock's 68 is not given on it - summed on, it would be
            SCMiner::FiveSteadier other;
            bool aGiven = false;
            for (int i = 0; i < 4; i++) aGiven = other.add(sure, rock);
            const float aMass = rock.mass;
            rock = SCMiner::RockStats();
            const bool bGiven = other.add(look(0.84f, 0.95f, 0.80f, 0.95f), rock);
            allPassed &= check(aGiven && aMass == 68.0f && !bGiven && rock.mass == 0.0f,
                               "5.0 panel over several looks: a look clearly of another glyph starts the sums "
                               "again, the rock before is not given on it (got " + other.note() + ")");
            // ...but not where it is seen by colour only from a column under
            // the sure bar (light round 12: the game's zeros before 145519
            // 23_707's values, found so, started the sums again): it starts
            // nothing, gives nothing, and the next look gives the rock
            [&] {
                SCMiner::FiveSteadier weak;
                SCMiner::RockStats weakR;
                for (int i = 0; i < 4; i++) weak.add(sure, weakR);
                SCMiner::FiveLook eightByColour = look(0.84f, 0.95f, 0.80f, 0.95f);
                eightByColour.byColourOnly = true;
                eightByColour.colourBelowBar = true;
                weakR = SCMiner::RockStats();
                const bool eightGiven = weak.add(eightByColour, weakR);
                const std::string afterEight = weak.note();
                weakR = SCMiner::RockStats();
                const bool nextGiven = weak.add(sure, weakR);
                allPassed &= check(!eightGiven && afterEight.find(", 0 again") != std::string::npos && nextGiven &&
                                       weakR.mass == 68.0f && weak.note().find(", 0 again") != std::string::npos,
                                   "5.0 panel over several looks: a look clearly of another glyph seen by colour only "
                                   "below the sure bar starts nothing - the sums go on and the next look gives the "
                                   "rock (got " + afterEight + "; " + weak.note() + ")");
            }();
            // ...unless its rows by label read the rock as before: then the
            // glyphs misread (before Nyx I's ground, 23 November 2026), and
            // the look keeps the rock by label, the glyphs in doubt; where
            // the rows read the other mass too, the sums start again
            auto labelled = [](SCMiner::FiveLook l, const std::string& mass) {
                l.mass.labelText = mass;
                l.mass.labelMean = 0.95f;
                l.res.labelText = "22%";
                l.res.labelMean = 0.95f;
                l.inst.labelText = "1.25";
                l.inst.labelMean = 0.95f;
                return l;
            };
            SCMiner::FiveSteadier misread, otherMass;
            for (SCMiner::FiveSteadier* s : {&misread, &otherMass}) {
                s->readByLabel(true);
                for (int i = 0; i < 4; i++) s->add(labelled(sure, "68"), rock);
            }
            const SCMiner::FiveLook eight = look(0.84f, 0.95f, 0.80f, 0.95f);
            rock = SCMiner::RockStats();
            const bool keptGiven = misread.add(labelled(eight, "68"), rock);
            const float keptMass = rock.mass;
            rock = SCMiner::RockStats();
            const bool otherGiven = otherMass.add(labelled(eight, "88"), rock);
            allPassed &= check(keptGiven && keptMass == 68.0f &&
                                   misread.note().find("glyphs doubted") != std::string::npos && !otherGiven &&
                                   rock.mass == 0.0f,
                               "5.0 panel over several looks: a look whose glyphs clearly read another mass keeps "
                               "the rock where its rows by label read the rock's mass, and starts again where they "
                               "read the other (got " + misread.note() + "; " + otherMass.note() + ")");
            // a leading glyph that is not there, matching at 0.60,
            // makes a figure of another shape but not another rock:
            // the sums go on, and the next look gives the rock
            SCMiner::FiveSteadier lead;
            lead.add(sure, rock);
            SCMiner::FiveLook spurious = sure;
            spurious.mass = figure("168", {place("17", {0.60f, 0.30f}, 1.0f), place("68", {0.95f, 0.80f}, 0.2f),
                                           place("68", {0.80f, 0.95f}, 0.2f)});
            rock = SCMiner::RockStats();
            const bool onSpurious = lead.add(spurious, rock);
            const bool afterSpurious = lead.add(sure, rock);
            allPassed &= check(!onSpurious && afterSpurious && rock.mass == 68.0f,
                               "5.0 panel over several looks: a leading glyph matching at 0.60 does not start "
                               "the sums again (got " + lead.note() + ")");
            // ...and where such unclear looks' rows by label read another
            // mass (unclearByLabel; his live test of 1 December 2026, the
            // Gatac Hyun: the stand-in's tally held the rock's 530 kg). A
            // look whose glyphs read 530 unclearly starts the sums again
            // where its row by label reads 530 sure and the tally 68, and
            // the next look gives it; and in the Hyun's lettering
            // (setPanelHyun) such a look whose row reads the tally's text of
            // one look is its second reading and gives it by label - left
            // out, neither look counted and no rock came
            [&] {
                const PanelSwitches keep;
                auto unclear530 = [&](SCMiner::FiveLook l) {
                    l.mass = figure("530", {place("56", {0.70f, 0.40f}, 0.5f), place("38", {0.75f, 0.30f}, 0.5f),
                                            place("06", {0.72f, 0.20f}, 0.5f)});
                    return labelled(l, "530");
                };
                SCMiner::FiveSteadier stale, second;
                stale.readByLabel(true);
                second.readByLabel(true);
                SCMiner::RockStats r;
                SCMiner::setPanelHyun(false);
                for (int i = 0; i < 2; i++) stale.add(labelled(sure, "68"), r);
                r = SCMiner::RockStats();
                const bool onRestart = stale.add(unclear530(sure), r);
                const std::string restartNote = stale.note();
                const bool afterRestart = stale.add(unclear530(sure), r);
                const float restartMass = r.mass;
                SCMiner::setPanelHyun(true);
                second.add(labelled(look(0.90f, 0.86f, 0.80f, 0.92f), "68"), r);
                SCMiner::FiveLook noMass = labelled(sure, "530");
                noMass.mass.seen = false;
                r = SCMiner::RockStats();
                const bool onNoMass = second.add(noMass, r);
                const bool onSecondReading = second.add(unclear530(sure), r);
                allPassed &= check(!onRestart && restartNote.find("mass by label 530") != std::string::npos &&
                                       afterRestart && restartMass == 530.0f && !onNoMass && onSecondReading &&
                                       r.mass == 530.0f && r.resistance == 22.0f,
                                   "5.0 panel over several looks: unclear looks whose rows by label read another mass "
                                   "start the sums again, and in the Hyun's lettering count as the tally's second "
                                   "reading (got " + restartNote + "; " + stale.note() + "; " + second.note() + ")");
            }();
            // ...the mass row only: an unclear look whose instability by
            // label reads the tally's text of one look is no second reading
            // of it - on his live test of 1 December 2026 the Golem's
            // instability by label read 861.92 for 161.92 on two looks.
            // Counted, the look would give the rock by label with the
            // instability its rows misread (7.25 for 1.25 here)
            [&] {
                const PanelSwitches keep;
                SCMiner::setPanelHyun(true);
                auto speck = [&](SCMiner::FiveLook l) {
                    l = labelled(l, "68");
                    l.inst.labelText = "7.25";
                    return l;
                };
                SCMiner::FiveSteadier oneInst;
                oneInst.readByLabel(true);
                SCMiner::RockStats r;
                oneInst.add(speck(look(0.90f, 0.86f, 0.80f, 0.92f)), r);
                SCMiner::FiveLook unclearInst = speck(look(0.90f, 0.86f, 0.80f, 0.92f));
                unclearInst.inst = figure("11.25", {place("17", {0.70f, 0.60f}, 0.5f), place("17", {0.72f, 0.50f}, 0.5f),
                                                    place(".", {0.75f}, 0.0f), place("27", {0.70f, 0.50f}, 0.5f),
                                                    place("5", {0.72f}, 0.0f)});
                unclearInst.inst.labelText = "7.25";
                unclearInst.inst.labelMean = 0.95f;
                r = SCMiner::RockStats();
                const bool onUnclear = oneInst.add(unclearInst, r);
                allPassed &= check(!onUnclear && r.instability == 0.0f &&
                                       oneInst.note().find("i 7.25 one look") != std::string::npos,
                                   "5.0 panel over several looks: an unclear look whose instability by label reads the "
                                   "tally's text of one look is not its second reading, only the mass's is (got " +
                                       oneInst.note() + ")");
            }();
            // two words before the resistance say nothing of its
            // modifier: the rock is given on that look too
            SCMiner::FiveSteadier words;
            words.add(sure, rock);
            words.add(sure, rock);
            SCMiner::FiveLook twoWords = sure;
            twoWords.resWords = 2;
            rock = SCMiner::RockStats();
            const bool withTwoWords = words.add(twoWords, rock);
            allPassed &= check(withTwoWords && rock.mass == 68.0f && rock.resistance == 22.0f,
                               "5.0 panel over several looks: two words before the resistance leave the "
                               "modifier as the looks before read it (got " + words.note() + ")");
            // a look without the mass gives no rock: the sums of the
            // looks before are not this look's
            SCMiner::FiveSteadier stale;
            stale.add(sure, rock);
            const bool settledBefore = stale.add(sure, rock);
            SCMiner::FiveLook noMass = sure;
            noMass.mass = SCMiner::FiveFigure();
            rock = SCMiner::RockStats();
            const bool onNoMass = stale.add(noMass, rock);
            allPassed &= check(settledBefore && !onNoMass && rock.mass == 0.0f,
                               "5.0 panel over several looks: the rock only on a look that went into the "
                               "mass, the resistance and the instability (got " + stale.note() + ")");
            // The second reader's text of a row decides where the
            // sums stay under the margin: two looks whose mass the
            // glyphs leave open between 6 and 8 at both places (0.1
            // of the way from halfway) settle what the line read on
            // both - its row with a speck in front (", 68") - or 88
            // where it read that, sure of itself; not on the first
            auto lined = [&](const SCMiner::FiveLook& base, const std::string& massRow, float mean) {
                SCMiner::FiveLook l = base;
                l.mass.lineText = massRow;
                l.mass.lineMean = mean;
                l.mass.lineLeast = mean;
                return l;
            };
            auto twice = [](const SCMiner::FiveLook& l, SCMiner::FiveSteadier& s, SCMiner::RockStats& r) {
                const bool first = s.add(l, r);
                return !first && s.add(l, r);
            };
            const SCMiner::FiveLook open68 = look(0.90f, 0.88f, 0.88f, 0.90f);
            SCMiner::FiveSteadier agreeing, deciding;
            SCMiner::RockStats agreed, decided;
            const bool byAgreeing = twice(lined(open68, ", 68", 0.95f), agreeing, agreed);
            const bool byDeciding = twice(lined(open68, "88", 0.95f), deciding, decided);
            allPassed &= check(byAgreeing && agreed.mass == 68.0f && byDeciding && decided.mass == 88.0f &&
                                   agreeing.note().find("by line m") != std::string::npos,
                               "5.0 panel over several looks: where the glyphs' sums leave 6 and 8 open, the "
                               "row's text by line settles the mass on the second look (got " + agreeing.note() +
                                   "; " + deciding.note() + ")");
            // ...and not a text it is unsure of where the sums read
            // another, nor one with a glyph the sums rule out (the
            // first place clearly a 6, 1.75 from halfway)
            SCMiner::FiveSteadier unsure, ruledOut;
            SCMiner::RockStats unsureRock, ruledRock;
            const bool byUnsure = twice(lined(open68, "88", 0.70f), unsure, unsureRock);
            const bool byRuledOut = twice(lined(look(0.95f, 0.60f, 0.88f, 0.90f), "88", 0.95f), ruledOut, ruledRock);
            allPassed &= check(!byUnsure && !byRuledOut,
                               "5.0 panel over several looks: no mass off a line unsure of itself against the "
                               "sums, nor off one the sums rule out (got " + unsure.note() + "; " +
                                   ruledOut.note() + ")");
            // One look whose rows the line reads sure of itself (0.99)
            // as the glyphs do, or as their margin leaves open, their
            // least sure place at the bar: the rock on that look; not
            // where the line is less sure (0.97), nor where it reads a
            // glyph the glyphs rule out
            auto allLined = [&](const SCMiner::FiveLook& base, const std::string& massRow, float mean) {
                SCMiner::FiveLook l = lined(base, massRow, mean);
                l.res.lineText = "22%";
                l.res.lineMean = mean;
                l.res.lineLeast = mean;
                l.inst.lineText = "1.25";
                l.inst.lineMean = mean;
                l.inst.lineLeast = mean;
                return l;
            };
            SCMiner::FiveSteadier firstAgreeing, firstOpen, firstUnsure, firstRuledOut;
            SCMiner::RockStats firstAgreed, firstOpened, firstUnsureRock, firstRuledRock;
            const bool onFirstAgreeing = firstAgreeing.add(allLined(open68, "68", 0.99f), firstAgreed);
            const bool onFirstOpen = firstOpen.add(allLined(open68, "88", 0.99f), firstOpened);
            const bool onFirstUnsure = firstUnsure.add(allLined(open68, "68", 0.97f), firstUnsureRock);
            const bool onFirstRuledOut =
                firstRuledOut.add(allLined(look(0.95f, 0.60f, 0.88f, 0.90f), "88", 0.99f), firstRuledRock);
            allPassed &= check(onFirstAgreeing && firstAgreed.mass == 68.0f && firstAgreed.resistance == 22.0f &&
                                   std::abs(firstAgreed.instability - 1.25f) < 1e-4f && onFirstOpen &&
                                   firstOpened.mass == 88.0f && !onFirstUnsure && !onFirstRuledOut,
                               "5.0 panel over several looks: one look, its rows by line sure of themselves "
                               "(0.99) as the glyphs read them or leave open, gives the rock; not at 0.97, nor "
                               "off a glyph the glyphs rule out (got " + firstAgreeing.note() + "; " +
                                   firstOpen.note() + "; " + firstUnsure.note() + "; " + firstRuledOut.note() + ")");
            // The scan's stand-in: 3755 kg at 26.28 SCU is the volume
            // at density 1 (142.857 kg to the SCU), with 0% and 0.00 -
            // held where the ore's row names Iron, given where it
            // names Raw Ice (such a rock is one) or nothing; 18782 kg
            // with the same figures is a rock
            auto clearFigure = [&](const std::string& text) {
                std::vector<SCMiner::FivePlace> places;
                for (char c : text) {
                    if (c >= '0' && c <= '9') {
                        std::vector<float> scores(10, 0.5f);
                        scores[(size_t)(c - '0')] = 0.95f;
                        places.push_back(place("0123456789", scores, 1.0f));
                    } else {
                        places.push_back(place(std::string(1, c), {0.95f}, 0.0f));
                    }
                }
                return figure(text, places);
            };
            auto scanned = [&](const std::string& mass, const std::string& oreRow) {
                SCMiner::FiveLook l;
                l.seen = true;
                l.toneMapped = true;
                l.scale = 1.0;
                l.mass = clearFigure(mass);
                l.res = clearFigure("0%");
                l.inst = clearFigure("0.00");
                l.volume = clearFigure("26.28");
                l.volume.sure = true;
                l.resWords = 0;
                l.instWords = 0;
                if (!oreRow.empty()) {
                    l.ore.lineText = oreRow;
                    l.ore.lineMean = 0.99f;
                    l.ore.lineLeast = 0.99f;
                }
                return l;
            };
            SCMiner::FiveSteadier ironStandIn, iceRock, unnamed, heavier;
            SCMiner::RockStats ironR, iceR, unnamedR, heavierR;
            const bool ironGiven = twice(scanned("3755", "IRON (ORE)"), ironStandIn, ironR);
            const bool iceGiven = twice(scanned("3755", "RAW ICE"), iceRock, iceR);
            const bool unnamedGiven = twice(scanned("3755", ""), unnamed, unnamedR);
            const bool heavierGiven = twice(scanned("18782", "IRON (ORE)"), heavier, heavierR);
            allPassed &= check(!ironGiven && ironStandIn.note().find("stand-in, Iron") != std::string::npos &&
                                   iceGiven && iceR.mass == 3755.0f && unnamedGiven && heavierGiven &&
                                   heavierR.mass == 18782.0f,
                               "5.0 panel over several looks: the scan's stand-in (the volume as the mass, 0% "
                               "and 0.00) is held where the ore's row names another ore than ice (got " +
                                   ironStandIn.note() + "; " + iceRock.note() + "; " + unnamed.note() + "; " +
                                   heavier.note() + ")");
            // ...also where the glyphs find no volume on the look: the
            // volume's row where its label stands tells it (26.28 SCU)
            auto noVolume = [&](const std::string& oreRow) {
                SCMiner::FiveLook l = scanned("3755", oreRow);
                l.volume = SCMiner::FiveFigure();
                l.volume.labelText = "26.28 SCU";
                l.volume.labelMean = 0.93f;
                l.volume.labelLeast = 0.93f;
                return l;
            };
            SCMiner::FiveSteadier ironUnseen, iceUnseen;
            SCMiner::RockStats ironUnseenR, iceUnseenR;
            const bool ironUnseenGiven = twice(noVolume("IRON (ORE)"), ironUnseen, ironUnseenR);
            const bool iceUnseenGiven = twice(noVolume("RAW ICE"), iceUnseen, iceUnseenR);
            allPassed &= check(!ironUnseenGiven && ironUnseen.note().find("stand-in, Iron") != std::string::npos &&
                                   iceUnseenGiven && iceUnseenR.mass == 3755.0f,
                               "5.0 panel over several looks: the scan's stand-in is held where the glyphs find "
                               "no volume, the volume's row by label giving the SCU (got " + ironUnseen.note() +
                                   "; " + iceUnseen.note() + ")");
            // The composition by line: a line's share and ore (the
            // inert rest by its name), and the mass against SCU x the
            // shares x each ore's density (142.857 kg to the SCU at
            // density 1): 18782 kg at 26.28 SCU of 58.20% iron and the
            // inert rest fits, 78782 (a numeral more) does not, and a
            // list short of 100 cannot say
            float shareA = 0, shareB = 0, shareC = 0, shareD = 0;
            std::string oreA, oreB, oreC, oreD;
            const bool lineA = SCMiner::fiveListByLine("13.28% IRON(ORE) , 521 ", shareA, oreA);
            const bool lineB = SCMiner::fiveListByLine("41.78% INERT MATERIAI 0.", shareB, oreB);
            const bool lineC = SCMiner::fiveListByLine(". 12.40% RAW ICE  0", shareC, oreC);
            const bool lineD = SCMiner::fiveListByLine("45.0% IRON (ORE) 521", shareD, oreD);
            const std::vector<std::pair<float, std::string>> ironList = {
                {13.28f, "Iron"}, {44.92f, "Iron"}, {41.78f, "Inert"}};
            allPassed &= check(lineA && std::abs(shareA - 13.28f) < 1e-4f && oreA == "Iron" && lineB &&
                                   oreB == "Inert" && lineC && oreC == "Ice" && std::abs(shareC - 12.40f) < 1e-4f &&
                                   !lineD && SCMiner::fiveMassFits(18782, 26.28f, ironList) == 1 &&
                                   SCMiner::fiveMassFits(78782, 26.28f, ironList) == 0 &&
                                   SCMiner::fiveMassFits(18782, 26.28f, {{13.28f, "Iron"}, {44.92f, "Iron"}}) == -1,
                               "5.0 panel: a composition line by line gives its share and ore, and the mass is "
                               "checked against the volume x the shares x the densities (got " + oreA + " " +
                                   oreB + " " + oreC + ")");
            // A 5.0 rock's composition off its list read by line
            // (readFiveContents): the lines from the top while they
            // add up, each ore's quality one of its values, the inert
            // rest's 0 by its name, the rock's mass and SCU fitting it
            auto fiveRows = [](const std::vector<std::string>& texts) {
                std::vector<SCMiner::FiveFigure> rows;
                for (const std::string& text : texts) {
                    SCMiner::FiveFigure line;
                    line.labelText = text;
                    line.labelMean = 0.97f;
                    rows.push_back(line);
                }
                return rows;
            };
            [&] {
                SCMiner::TextLineReader unread;
                SCMiner::RockContents iron;
                const bool shown = SCMiner::readFiveContents(
                    fiveRows({"13.28% IRON(ORE) , 521 ", "44.92% IRON (ORE) 325", "41.78% INERT MATERIAI",
                              "O LOCK O TARG  AUTO"}),
                    "Iron", 18782, 26.28f, unread, iron);
                allPassed &= check(shown && iron.whole && iron.parts.size() == 3 && iron.parts[0].ore == "Iron" &&
                                       iron.parts[0].quality == 521 && iron.parts[1].quality == 325 &&
                                       std::abs(iron.parts[1].percent - 44.92f) < 1e-4f && iron.parts[2].inert &&
                                       iron.parts[2].quality == 0,
                                   "5.0 composition by line: an iron rock's lines are given with their shares, "
                                   "ores and qualities, the line past the list left out (got " + iron.note + ")");
            }();
            // ...and where a share's point did not read (his live test of 1
            // December 2026, the Gatac Hyun: a Torite rock's second line read
            // "4134%" on every look after its first): its two places are its
            // last two numerals
            [&] {
                SCMiner::TextLineReader unread;
                SCMiner::RockContents torite;
                const bool shown = SCMiner::readFiveContents(
                    fiveRows({"12.92% TORITE(ORE)785", "4134% TORITE(ORE)262", "45.73% INERTMATERIALS0"}), "Torite",
                    477, 18.36f, unread, torite);
                float share = 0;
                std::string ore;
                const bool noPlaces = SCMiner::fiveListByLine("4134 TORITE(ORE)262", share, ore) ||
                                      SCMiner::fiveListByLine("34% TORITE(ORE)262", share, ore);
                allPassed &= check(shown && torite.parts.size() == 3 &&
                                       std::abs(torite.parts[1].percent - 41.34f) < 1e-4f &&
                                       torite.parts[1].quality == 262 && !noPlaces,
                                   "5.0 composition by line: a share whose point did not read (4134% for 41.34%) "
                                   "is read by its two places, one with no per cent sign or two numerals is not "
                                   "(got " + torite.note + ")");
            }();
            [&] {
                SCMiner::TextLineReader unread;
                SCMiner::RockContents sum, broken, mended, standIn, heavier, noScu;
                const std::vector<std::string> iron = {"13.28% IRON(ORE) 521", "44.92% IRON (ORE) 325",
                                                       "41.78% INERT MATERIALS 0"};
                // 44.98 for 44.92 breaks the sum
                const bool a = SCMiner::readFiveContents(
                    fiveRows({"13.28% IRON(ORE) 521", "44.98% IRON (ORE) 325", "41.78% INERT MATERIALS 0"}), "Iron",
                    18782, 26.28f, unread, sum);
                // 646.0% for 6.46% (a long name scrolling over the share), and the same list read right
                const bool b = SCMiner::readFiveContents(
                    fiveRows({"6.76% CORUNDUM (RAW) 504", "646.0% ALUMINUM (ORE) 511", "66.64% ALUMINUM (ORE) 318",
                              "20.12% INERT MATERIALS 0"}),
                    "Aluminium", 10510, 30.06f, unread, broken);
                const bool b2 = SCMiner::readFiveContents(
                    fiveRows({"6.76% CORUNDUM (RAW) 504", "6.46% ALUMINUM (ORE) 511", "66.64% ALUMINUM (ORE) 318",
                              "20.12% INERT MATERIALS 0"}),
                    "Aluminium", 10510, 30.06f, unread, mended);
                // the scan's stand-in: the inert rest alone
                const bool c = SCMiner::readFiveContents(fiveRows({"100.00% INERT MATERIALS 0"}), "", 3754, 26.28f,
                                                         unread, standIn);
                // a mass the list does not weigh at that volume, and no SCU to weigh it by
                const bool d = SCMiner::readFiveContents(fiveRows(iron), "Iron", 18882, 26.28f, unread, heavier);
                const bool e = SCMiner::readFiveContents(fiveRows(iron), "Iron", 18782, 0.0f, unread, noScu);
                allPassed &= check(!a && !sum.whole && !b && !broken.whole && b2 && mended.whole && !c &&
                                       !standIn.whole && !d && !heavier.whole && !e && !noScu.whole,
                                   "5.0 composition by line: held where a share breaks the sum, a share reads "
                                   "646.0%, the list is the stand-in's inert rest, the mass does not fit it or no "
                                   "SCU is known (got " + sum.note + "; " + broken.note + "; " + mended.note + "; " +
                                       standIn.note + "; " + heavier.note + "; " + noScu.note + ")");
            }();
            [&] {
                SCMiner::TextLineReader unread;
                SCMiner::RockContents off;
                // 500 is none of iron's values (325 521 664 ...): two numerals of 521 misread (one numeral
                // off one value, as 520, is mended - fiveListMended)
                const bool given = SCMiner::readFiveContents(
                    fiveRows({"13.28% IRON(ORE) 500", "44.92% IRON (ORE) 325", "41.78% INERT MATERIALS 0"}), "Iron",
                    18782, 26.28f, unread, off);
                allPassed &= check(!given && !off.whole,
                                   "5.0 composition by line: held where a quality is none of its ore's values (got " +
                                       off.note + ")");
            }();
            // A line that failed by one known fault of the Gatac Hyun's fringed
            // lettering, whose thin 1 drops out tight against its neighbour, is
            // mended where one edit of one line fits (fiveListMended): the real
            // lines of his recording of 11 December 2026 (Nyx I, Aslarite) -
            // the 57 kg rock's "56" for Titanium's 516 among shares whose
            // points did not read, the 221 kg rock's "516.." and "508" for
            // Agricium's 588, the 51 kg rock's "267" for Aslarite's 287, the
            // 56 kg rock's "7.85%" for 71.85%, which the list's sum asks
            [&] {
                SCMiner::TextLineReader unread;
                SCMiner::RockContents dropped, point, share;
                const bool a = SCMiner::readFiveContents(
                    fiveRows({"444%ASLARITE(RAW) 575", "7708% ASLARITE(AW) 287", "290%AGRICUM(ORE) 588",
                              "2.38%  TTANUM(ORE)56", "13.18%INERTMATERIALS", ""}),
                    "Aslarite", 57, 1.88f, unread, dropped);
                const bool b = SCMiner::readFiveContents(
                    fiveRows({"3.51% ASLARITE(RAW) 602", "68.63%ASLARITE(RAW) 287", "254% AGRICUM(ORE) 588",
                              "4.50%TTANUM(ORE) 516..", "20.79% INERTMATERIALS", ""}),
                    "Aslarite", 221, 7.46f, unread, point);
                const bool d = SCMiner::readFiveContents(
                    fiveRows({"6.13% ASLARITE(RAW) 575", "7.85%  ASLARITE(RAW) 287", "2.12% AGRICIUM(ORE) 588",
                              "3.57%  TTANIUM(ORE) 516", "16.30%INERTMATERIAL0", ""}),
                    "Aslarite", 56, 1.88f, unread, share);
                bool qx = true;
                std::string qxNotes;
                {
                    SCMiner::RockContents agricium, aslarite287;
                    const bool c = SCMiner::readFiveContents(
                        fiveRows({"3.51%ASLARITE(RAW) 602", "68.63%ASLARITE(RAW) 287", "254% AGRICUM(ORE) 508",
                                  "4.50% TITANIUM(ORE) 516", "20.79% INERTMATERIAL 0", ""}),
                        "Aslarite", 221, 7.46f, unread, agricium);
                    const bool e = SCMiner::readFiveContents(
                        fiveRows({"5.17% ASLARITE(RAW) 602", "60.15%ASLARITE(RAW) 267", "245% AGRICIUM(ORE) 588",
                                  "2.01% TIANIUM(ORE) 516", "3019%INERTMATERIAE0", ""}),
                        "Aslarite", 51, 1.88f, unread, aslarite287);
                    qx = c && agricium.whole && agricium.parts.size() == 5 && agricium.parts[2].quality == 588 && e &&
                         aslarite287.whole && aslarite287.parts.size() == 5 && aslarite287.parts[1].quality == 287;
                    // ...and two rows of a look failed at once, each by one fault
                    // (the 221 kg rock's "267" and "56", v_1559)
                    SCMiner::RockContents two;
                    const bool f = SCMiner::readFiveContents(
                        fiveRows({"3.51%ASLARTE(RAW) 602", "68.63%ASLARTE(RAW) 267", "254%AGRICUM(ORE) 588",
                                  "4.50% TITANUM(ORE) 56", "20.79%ERTMATERIAL", ""}),
                        "Aslarite", 221, 7.46f, unread, two);
                    qx = qx && f && two.whole && two.parts.size() == 5 && two.parts[1].quality == 287 &&
                         two.parts[3].quality == 516 && std::abs(two.parts[4].percent - 20.79f) < 1e-3f;
                    qxNotes = "; " + agricium.note + "; " + aslarite287.note + "; " + two.note;
                }
                const auto mended = [](const SCMiner::RockContents& r, size_t line, int quality, float percent) {
                    return r.whole && r.note == "5.0: by line, a line mended" && r.parts.size() == 5 &&
                           line < r.parts.size() && r.parts[line].quality == quality &&
                           std::abs(r.parts[line].percent - percent) < 1e-3f;
                };
                allPassed &= check(a && mended(dropped, 3, 516, 2.38f) && std::abs(dropped.parts[0].percent - 4.44f) < 1e-3f &&
                                       std::abs(dropped.parts[1].percent - 77.08f) < 1e-3f && b &&
                                       mended(point, 3, 516, 4.50f) && d && mended(share, 1, 287, 71.85f) &&
                                       share.lines.size() == 6 && qx,
                                   "5.0 composition by line: a line failed by one known fault - a 1 dropped from a "
                                   "quality or a share, a point after the quality, a quality one numeral off its "
                                   "ore's value - is mended where one repair fits each failed line (got " + dropped.note + "; " +
                                       point.note + "; " + share.note + qxNotes + ")");
            }();
            // ...and stays unmended where two edits would fit: Hephaestanite's
            // 896 read "96" (a dropped 8 gives 896, a dropped 1 916; session
            // 113146's 600 kg rock), and Copper's 652 read "852" (652 and
            // 855 are both one numeral off; session 145519's 1,959 kg rock)
            [&] {
                SCMiner::TextLineReader unread;
                SCMiner::RockContents two, three;
                const bool a = SCMiner::readFiveContents(
                    fiveRows({"4.12% RAWSLICON510", "3.53% AEPHAESTANITE(R 96", "59.70% EPHAESTANITE(R 330",
                              "2.41% QUARTZ(RAW) 522", "30.22% INERTMATERIALS0", ""}),
                    "Hephaestanite", 600, 18.36f, unread, two);
                bool b = false;
                b = SCMiner::readFiveContents(fiveRows({"6.28%TN(ORE)537", "6.29% COPPER (ORE) 852",
                                                        "45.48% COPPER(ORE) 359", "4193% INERTMATERIALS 0", ""}),
                                              "Copper", 1959, 27.51f, unread, three);
                allPassed &= check(!a && !two.whole && !b && !three.whole,
                                   "5.0 composition by line: a line two edits would mend stays unmended (got " +
                                       two.note + "; " + three.note + ")");
            }();
            // The list weighed by the mass of the rock it is of (light round
            // 16): the panel shows the next rock (1,159 kg, its list right)
            // while the view still holds the last (502 kg) - the look reads
            // its own mass alike twice, by line on the glyph's box and where
            // the label stands, and its volume so
            [&] {
                SCMiner::TextLineReader unread;
                auto row = [](const std::string& text) {
                    SCMiner::FiveFigure f;
                    f.lineText = text;
                    f.lineMean = 0.99f;
                    f.labelText = text;
                    f.labelMean = 0.99f;
                    return f;
                };
                const std::vector<std::string> copper = {"7.74% TIN (ORE) 537", "10.48% COPPER (ORE) 652",
                                                         "32.64% COPPER (ORE) 359", "49.12% INERT MATERIALS 0"};
                const std::vector<std::string> aluminium = {"8.47% CORUNDUM (RAW) 665", "3.19% ALUMINUM (ORE) 511",
                                                            "62.72% ALUMINUM (ORE) 318", "25.60% INERT MATERIALS 0"};
                SCMiner::FiveLook next;
                next.mass = row("1159");
                next.volume = row("18.36 SCU");
                float mass = 502, scu = 16.09f;
                const bool own = SCMiner::fiveListWeighedBy(next, mass, scu);
                SCMiner::RockContents byOwn, byView;
                const bool taken = SCMiner::readFiveContents(fiveRows(copper), "Copper", mass, scu, unread, byOwn);
                const bool viewTaken =
                    SCMiner::readFiveContents(fiveRows(copper), "Copper", 502, 16.09f, unread, byView);
                allPassed &= check(own && std::abs(mass - 1159) < 0.5f && std::abs(scu - 18.36f) < 1e-4f && taken &&
                                       byOwn.whole && !viewTaken,
                                   "5.0 composition by line: a list right for its look's own 1,159 kg (read alike twice, "
                                   "and 18.36 SCU) is weighed by them and taken while the view still holds 502 kg, "
                                   "which refuses it (got " + byOwn.note + "; " + byView.note + ")");
                // ...a list that fits neither the look's own figures nor the view's
                float mass2 = 450, scu2 = 16.09f;
                const bool own2 = SCMiner::fiveListWeighedBy(next, mass2, scu2);
                SCMiner::RockContents neither, neitherView;
                const bool n1 =
                    SCMiner::readFiveContents(fiveRows(aluminium), "Aluminium", mass2, scu2, unread, neither);
                const bool n2 =
                    SCMiner::readFiveContents(fiveRows(aluminium), "Aluminium", 450, 16.09f, unread, neitherView);
                allPassed &= check(own2 && !n1 && !neither.whole && !n2 && !neitherView.whole,
                                   "5.0 composition by line: a list that fits neither the look's own mass and volume "
                                   "nor the rock on view's is refused (got " + neither.note + "; " +
                                       neitherView.note + ")");
                // ...and the view's figures stay where the look reads its mass
                // once, reads the view's mass with one figure misread, or reads
                // another mass alike twice and no volume: no SCU then
                SCMiner::FiveLook once, misread, noVolume;
                once.mass.labelText = "1159";
                once.mass.labelMean = 0.99f;
                once.volume = row("18.36 SCU");
                misread.mass = row("1158");
                misread.volume = row("18.36 SCU");
                noVolume.mass = row("1159");
                float m1 = 502, s1 = 16.09f, m2 = 1159, s2 = 18.36f, m3 = 502, s3 = 16.09f;
                const bool o1 = SCMiner::fiveListWeighedBy(once, m1, s1);
                const bool o2 = SCMiner::fiveListWeighedBy(misread, m2, s2);
                const bool o3 = SCMiner::fiveListWeighedBy(noVolume, m3, s3);
                allPassed &= check(!o1 && m1 == 502 && std::abs(s1 - 16.09f) < 1e-4f && !o2 && m2 == 1159 && o3 &&
                                       std::abs(m3 - 1159) < 0.5f && s3 == 0,
                                   "5.0 composition by line: the rock on view's mass and SCU weigh the list where the "
                                   "look reads its own mass once or one figure off the view's (1158 for 1159); another "
                                   "mass read alike twice without its volume leaves no SCU to weigh by");
            }();
            // A second voice for a list its own lines break (light round 16,
            // line bright round 4): what the rock's other looks read of each
            // line - each made-up look read with what the looks before it
            // read, then added to it, as the app does
            [&] {
                SCMiner::TextLineReader unread;
                const std::string tin = "7.74% TIN (ORE) 537", cu1 = "10.48% COPPER (ORE) 652",
                                  cu2 = "32.64% COPPER (ORE) 359", inert = "49.12% INERT MATERIALS 0";
                auto look = [&](SCMiner::FiveListMemory& memory, const std::vector<std::string>& texts,
                                SCMiner::RockContents& out, float mass) {
                    const bool given = SCMiner::readFiveContents(fiveRows(texts), "Copper", mass, 18.36f, unread, out,
                                                                 &memory);
                    memory.add(out);
                    return given;
                };
                // (c) every line read alike on two looks: a quality unread, a
                // share off the sum, a share without its sign - none whole
                SCMiner::FiveListMemory memory;
                memory.forRock(1159, 0);
                SCMiner::RockContents a, b, c;
                const bool ga = look(memory, {tin, "10.48% COPPER (ORE)", cu2, inert, ""}, a, 1159);
                const bool gb = look(memory, {tin, cu1, cu2, "49.17% INERT MATERIALS 0", ""}, b, 1159);
                const bool gc = look(memory, {"7.74 TIN (ORE) 537", cu1, cu2, inert, ""}, c, 1159);
                allPassed &= check(!ga && !gb && !a.whole && !b.whole,
                                   "5.0 composition, a second voice: no list where a line was read once only - the "
                                   "first two looks of a rock, each with a line broken (got " + a.note + "; " +
                                       b.note + ")");
                allPassed &= check(gc && c.whole && c.note == "5.0: by two looks" && c.parts.size() == 4 &&
                                       std::abs(c.parts[0].percent - 7.74f) < 1e-4f && c.parts[1].quality == 652 &&
                                       std::abs(c.parts[3].percent - 49.12f) < 1e-4f && c.parts[3].inert,
                                   "5.0 composition, a second voice: a list whose every line two looks of the rock "
                                   "read alike is given on the third, none of whose own lines gave it (got " +
                                       c.note + ")");
                // two lists of two readings each: none, unless a check drops one
                SCMiner::FiveListMemory two, dropped;
                two.forRock(1159, 0);
                dropped.forRock(1159, 0);
                SCMiner::RockContents t;
                for (int i = 0; i < 2; i++) {
                    look(two, {tin, cu1, cu2, inert, ""}, t, 1159);
                    look(two, {tin, "10.43% COPPER (ORE) 652", cu2, "49.17% INERT MATERIALS 0", ""}, t, 1159);
                    look(dropped, {tin, cu1, cu2, inert, ""}, t, 1159);
                    look(dropped, {tin, cu1, cu2, "49.17% INERT MATERIALS 0", ""}, t, 1159);
                }
                SCMiner::RockContents both, one;
                const bool gBoth = look(two, {"7.74 TIN", "", cu2, "", ""}, both, 1159);
                const bool gOne = look(dropped, {"7.74 TIN", "", cu2, "", ""}, one, 1159);
                allPassed &= check(!gBoth && !both.whole && gOne && one.whole &&
                                       std::abs(one.parts[3].percent - 49.12f) < 1e-4f,
                                   "5.0 composition, a second voice: lines read two ways twice each give no list "
                                   "(10.48 / 49.12 and 10.43 / 49.17 both add up), and one list where the sum drops the "
                                   "other (49.17 with 10.48 is over 100) (got " + both.note + "; " + one.note + ")");
                // a share read once (7.73 for 7.74), the rest confirmed: no
                // list, and none by the sum, whose window holds both shares
                SCMiner::FiveListMemory trap;
                trap.forRock(1159, 0);
                SCMiner::RockContents m1, m2, onceRead;
                look(trap, {tin, "10.48% COPPER (ORE)", cu2, inert, ""}, m1, 1159);
                look(trap, {"7.74 TIN (ORE) 537", cu1, cu2, inert, ""}, m2, 1159);
                const bool gTrap = look(trap, {"7.73% TIN (ORE) 537", cu1, "32.64% COPPER (ORE)", inert, ""}, onceRead, 1159);
                allPassed &= check(!gTrap && !onceRead.whole,
                                   "5.0 composition, a second voice: a share one look read (7.73 for 7.74) is no voice "
                                   "where the others' lines would complete it, and the sum's window holds both (got " +
                                       onceRead.note + ")");
                // (d) a share by the sum: the inert rest read 49.17% (over 100)
                // twice and its numerals 4912 without a sign - on two readings,
                // on one, and two shares of the window read
                auto sumLooks = [&](SCMiner::FiveListMemory& m, int signless) {
                    m.forRock(1159, 0);
                    SCMiner::RockContents r;
                    look(m, {tin, cu1, cu2, "49.17% INERT MATERIALS 0", ""}, r, 1159);
                    look(m, {tin, cu1, cu2, "49.17% INERT MATERIALS 0", ""}, r, 1159);
                    for (int i = 0; i < signless; i++) look(m, {tin, cu1, cu2, "49.12 INERT MATERIALS 0", ""}, r, 1159);
                };
                SCMiner::FiveListMemory sum2, sum1, sumTwo, sumHeavy;
                sumLooks(sum2, 1);
                sumLooks(sum1, 0);
                sumLooks(sumTwo, 1);
                sumLooks(sumHeavy, 0);
                SCMiner::RockContents d2, d1, dTwo, dHeavy;
                const bool g2 = look(sum2, {tin, cu1, cu2, "49.12 INERT MATERIALS 0", ""}, d2, 1159);
                const bool g1 = look(sum1, {tin, cu1, cu2, "49.12 INERT MATERIALS 0", ""}, d1, 1159);
                const bool gTwo = look(sumTwo, {tin, cu1, cu2, "49.13 INERT MATERIALS 0", ""}, dTwo, 1159);
                const bool gHeavy = look(sumHeavy, {tin, cu1, cu2, "49.12 INERT MATERIALS 0", ""}, dHeavy, 1300);
                allPassed &= check(g2 && d2.note == "5.0: a share by the sum, read twice" &&
                                       std::abs(d2.parts[3].percent - 49.12f) < 1e-4f && g1 &&
                                       d1.note == "5.0: a share by the sum" && std::abs(d1.parts[3].percent - 49.12f) < 1e-4f,
                                   "5.0 composition, a second voice: the inert rest's share as 100 less the rest, "
                                   "where its numerals stand on two readings (4912 twice, 49.17% over 100 twice) and on "
                                   "one (got " + d2.note + "; " + d1.note + ")");
                allPassed &= check(!gTwo && !dTwo.whole && !gHeavy && !dHeavy.whole,
                                   "5.0 composition, a second voice: no share by the sum where two of its window stand "
                                   "on readings (4912, 4913), nor where the list it makes does not fit the mass (got " +
                                       dTwo.note + "; " + dHeavy.note + ")");
                // a list the look's own lines give stays as they give it
                SCMiner::FiveListMemory other;
                other.forRock(1159, 0);
                SCMiner::RockContents o, ownList;
                for (int i = 0; i < 2; i++)
                    look(other, {tin, "10.43% COPPER (ORE) 652", cu2, "49.17% INERT MATERIALS 0", ""}, o, 1159);
                const bool gOwn = look(other, {tin, cu1, cu2, inert, ""}, ownList, 1159);
                allPassed &= check(gOwn && ownList.note == "5.0: by line" &&
                                       std::abs(ownList.parts[1].percent - 10.48f) < 1e-4f,
                                   "5.0 composition, a second voice: a list the look's own lines give is never changed "
                                   "by what other looks read (got " + ownList.note + ")");
            }();
            [&] {
                // ...fed and used only on looks whose own mass read is the
                // rock on view's (450 kg read where 502 kg is on view: not),
                // and forgotten for another rock on view or a new start of the
                // steadier's sums
                auto massLook = [](const std::string& text, int readings) {
                    SCMiner::FiveLook l;
                    if (readings >= 1) {
                        l.mass.labelText = text;
                        l.mass.labelMean = 0.99f;
                    }
                    if (readings >= 2) {
                        l.mass.lineText = text;
                        l.mass.lineMean = 0.99f;
                    }
                    return l;
                };
                const bool gate = !SCMiner::fiveOwnMassIs(massLook("450", 2), 502) &&
                                  SCMiner::fiveOwnMassIs(massLook("502", 2), 502) &&
                                  SCMiner::fiveOwnMassIs(massLook("503", 1), 502) &&
                                  !SCMiner::fiveOwnMassIs(massLook("502", 0), 502);
                SCMiner::RockContents read;
                read.lines.resize(4);
                SCMiner::FiveListMemory m;
                m.forRock(1959, 3);
                m.add(read);
                m.forRock(1958, 3);
                const bool kept = m.slots.size() == 4 && m.slots[0].size() == 1;
                m.forRock(1656, 3);
                const bool otherRock = m.slots.empty();
                m.add(read);
                m.forRock(1656, 4);
                const bool restarted = m.slots.empty();
                allPassed &= check(gate && kept && otherRock && restarted,
                                   "5.0 composition, a second voice: the rock's memory goes only with looks whose own "
                                   "mass read is the rock on view's (not 450 kg for 502), stays for the mass one figure "
                                   "off (1959 -> 1958) and is forgotten for another rock (1656) or a new start");
            }();
            [&] {
                // ...and a look whose two readings of the mass say two values
                // once each, both the rock on view's with one figure misread at
                // most (180 / 189 for 189 kg), is that rock's look all the
                // same - not where one is another mass's (180 / 198), nor for
                // values of another rock alone (450 / 520 for 502 kg)
                auto tiedLook = [](const std::string& glyphs, const std::string& line) {
                    SCMiner::FiveLook l;
                    l.mass.labelText = glyphs;
                    l.mass.labelMean = 0.99f;
                    l.mass.lineText = line;
                    l.mass.lineMean = 0.99f;
                    return l;
                };
                const bool tied = SCMiner::fiveOwnMassIs(tiedLook("180", "189"), 189) &&
                                  SCMiner::fiveOwnMassIs(tiedLook("189", "180"), 189) &&
                                  SCMiner::fiveOwnMassTied(tiedLook("188", "189"), 189);
                const bool traps = !SCMiner::fiveOwnMassIs(tiedLook("180", "198"), 189) &&
                                   !SCMiner::fiveOwnMassIs(tiedLook("450", "520"), 502) &&
                                   !SCMiner::fiveOwnMassIs(tiedLook("10", "14"), 189) &&
                                   !SCMiner::fiveOwnMassTied(tiedLook("189", "189"), 189);
                allPassed &= check(tied && traps,
                                   "5.0 composition, a second voice: a look whose readings of the mass say 180 and 189 "
                                   "once each is the 189 kg rock's own look (its list goes to the rock's memory and "
                                   "sum); not 180 / 198, 450 / 520 for 502 kg, 10 / 14 for 189 kg");
            }();
            // ...and the steadier holds a rock whose mass its list by
            // line does not fit (the shares of another rock: 80.70%
            // iron), gives it where the list fits, and holds the
            // stand-in whose list is the inert rest alone where no
            // ore's name was read
            auto listed = [&](SCMiner::FiveLook l, const std::vector<std::string>& lines) {
                l.list.clear();
                for (const std::string& text : lines) {
                    SCMiner::FiveFigure line;
                    line.labelText = text;
                    line.labelMean = 0.97f;
                    line.labelLeast = 0.90f;
                    l.list.push_back(line);
                }
                return l;
            };
            // (in a lambda of its own: its steadiers' frame is freed after it)
            [&] {
                SCMiner::FiveSteadier fitting, unfitting, inertList;
                SCMiner::RockStats fittingR, unfittingR, inertListR;
                const bool fittingGiven = twice(
                    listed(scanned("18782", ""), {"13.28% IRON (ORE) 521", "44.92% IRON (ORE) 325", "41.78% INERT MATERIALS 0"}),
                    fitting, fittingR);
                const bool unfittingGiven = twice(
                    listed(scanned("18782", ""), {"80.70% IRON (ORE) 521", "19.28% INERT MATERIALS 0"}), unfitting, unfittingR);
                const bool inertListGiven =
                    twice(listed(scanned("3755", ""), {"100.00% INERT MATERIALS 0"}), inertList, inertListR);
                allPassed &= check(fittingGiven && fittingR.mass == 18782.0f && !unfittingGiven &&
                                       unfitting.note().find("the mass against the composition") != std::string::npos &&
                                       !inertListGiven && inertList.note().find("stand-in, by its list") != std::string::npos,
                                   "5.0 panel over several looks: a rock whose mass its composition by line does not "
                                   "fit is held, and the stand-in whose list is the inert rest alone (got " +
                                       fitting.note() + "; " + unfitting.note() + "; " + inertList.note() + ")");
            }();
            // ...and the rock's SCU where the glyphs find no volume: its row
            // by line reads 26.28 SCU, the volume the mass is weighed by -
            // the rock carries it where its composition fits (the list job
            // weighs by the rock's SCU alone), not where the list does not
            // add up to say (in a lambda of its own: its steadiers' frame is
            // freed after it)
            [&] {
                auto volumeByLine = [](SCMiner::FiveLook l) {
                    l.volume = SCMiner::FiveFigure();
                    l.volume.lineText = "26.28 SCU";
                    l.volume.lineMean = 0.97f;
                    l.volume.lineLeast = 0.95f;
                    return l;
                };
                SCMiner::FiveSteadier vouched, unsaid;
                SCMiner::RockStats vouchedR, unsaidR;
                const bool vouchedGiven = twice(
                    volumeByLine(listed(scanned("18782", ""), {"13.28% IRON (ORE) 521", "44.92% IRON (ORE) 325",
                                                               "41.78% INERT MATERIALS 0"})),
                    vouched, vouchedR);
                const bool unsaidGiven = twice(
                    volumeByLine(listed(scanned("18782", ""), {"13.28% IRON (ORE) 521", "44.92% IRON (ORE) 325"})),
                    unsaid, unsaidR);
                allPassed &= check(vouchedGiven && vouchedR.mass == 18782.0f && std::abs(vouchedR.scu - 26.28f) < 1e-4f &&
                                       unsaidGiven && unsaidR.scu == 0.0f,
                                   "5.0 panel over several looks: the volume by line the composition vouches for is the "
                                   "rock's SCU where the glyphs find none; not where the list does not add up (got " +
                                       vouched.note() + ", scu " + std::to_string(vouchedR.scu) + "; " + unsaid.note() +
                                       ", scu " + std::to_string(unsaidR.scu) + ")");
            }();
            // One look by label (readByLabel), judged by the composition:
            // the glyphs find no figure, the rows by label read 18782,
            // 0%, +35% 28.80 and 26.28 SCU, the list 58.20% iron and the
            // inert rest, the glyphs see no word before the resistance
            // and +35% before the instability, and the mass's own row by
            // line reads 18782 (each figure's own row as its row by
            // label) - the rock on that one look; not with the switch
            // off, not where the label row reads 18788 and the own row
            // 18782 (the composition cannot tell a last numeral), not
            // off another rock's list, not where the row drops the
            // modifier's sign, not where the resistance by label is 8%
            // and its own row 0%
            auto byLabelOnly = [&](const std::string& massRow, const std::string& ownMass,
                                   const std::string& instRow, const std::vector<std::string>& list,
                                   const std::string& resRow = "0%", int resWords = 0,
                                   const std::string& ownRes = "0%") {
                SCMiner::FiveLook l;
                l.seen = true;
                l.toneMapped = true;
                l.scale = 1.0;
                auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                    f.labelText = text;
                    f.labelMean = 0.93f;
                    f.labelLeast = 0.80f;
                };
                row(l.mass, massRow);
                row(l.res, resRow);
                row(l.inst, instRow);
                row(l.volume, "26.28 SCU");
                // each figure's own row by line, as read on the glyphs' box
                auto own = [](SCMiner::FiveFigure& f, const std::string& text) {
                    f.lineText = text;
                    f.lineMean = 0.97f;
                    f.lineLeast = 0.95f;
                };
                own(l.mass, ownMass);
                own(l.res, ownRes);
                own(l.inst, "+35% 28.80");
                l.resWords = resWords;
                l.instWords = 1;
                l.instDelta.text = "+35%";
                return listed(l, list);
            };
            const std::vector<std::string> ironLines = {"13.28% IRON (ORE) 521", "44.92% IRON (ORE) 325",
                                                        "41.78% INERT MATERIALS 0"};
            // (in a lambda of its own: its steadiers' frame is freed after it)
            [&] {
                SCMiner::FiveSteadier oneOn, oneOff, oneLast, oneOther, oneUnsigned, oneSpeck;
                for (SCMiner::FiveSteadier* s : {&oneOn, &oneLast, &oneOther, &oneUnsigned, &oneSpeck}) s->readByLabel(true);
                SCMiner::RockStats oneOnR, oneOffR, oneLastR, oneOtherR, oneUnsignedR, oneSpeckR;
                const bool oneOnGiven = oneOn.add(byLabelOnly("18782", "18782", "+35%  28.80", ironLines), oneOnR);
                const bool oneOffGiven = oneOff.add(byLabelOnly("18782", "18782", "+35%  28.80", ironLines), oneOffR);
                const bool oneLastGiven = oneLast.add(byLabelOnly("18788", "18782", "+35%  28.80", ironLines), oneLastR);
                const bool oneOtherGiven = oneOther.add(
                    byLabelOnly("18782", "18782", "+35%  28.80", {"80.70% IRON (ORE) 521", "19.28% INERT MATERIALS 0"}),
                    oneOtherR);
                const bool oneUnsignedGiven =
                    oneUnsigned.add(byLabelOnly("18782", "18782", "35%  28.80", ironLines), oneUnsignedR);
                const bool oneSpeckGiven =
                    oneSpeck.add(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "8%"), oneSpeckR);
                // ...and where the glyphs see two words before the
                // resistance they cannot tell: given where both rows read
                // nothing before 0% that could be part of a modifier (a
                // speck), not where the figure's own row reads +25% there
                SCMiner::FiveSteadier twoSpecks, twoDiffer;
                twoSpecks.readByLabel(true);
                twoDiffer.readByLabel(true);
                SCMiner::RockStats twoSpecksR, twoDifferR;
                const bool twoSpecksGiven =
                    twoSpecks.add(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "* 0%", 2, ". 0%"), twoSpecksR);
                const bool twoDifferGiven = twoDiffer.add(
                    byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "* 0%", 2, "+25% 0%"), twoDifferR);
                allPassed &= check(twoSpecksGiven && twoSpecksR.resistance == 0.0f && twoSpecksR.resistanceDelta == 0.0f &&
                                       !twoDifferGiven,
                                   "5.0 panel, read by label: one look where the glyphs see two words before the "
                                   "resistance gives the rock where both rows by line read nothing that could be a "
                                   "modifier there; not where one reads +25% (got " + twoSpecks.note() + "; " +
                                       twoDiffer.note() + ")");
                allPassed &= check(oneOnGiven && oneOnR.mass == 18782.0f && oneOnR.resistance == 0.0f &&
                                       std::abs(oneOnR.instability - 28.80f) < 1e-4f && oneOnR.instabilityDelta == 35.0f &&
                                       std::abs(oneOnR.scu - 26.28f) < 1e-4f &&
                                       oneOn.note().find("by label one look") != std::string::npos && !oneOffGiven &&
                                       !oneLastGiven && !oneOtherGiven && !oneUnsignedGiven && !oneSpeckGiven,
                                   "5.0 panel, read by label: one look whose rows by label the composition by line "
                                   "vouches for gives the rock; not with the switch off, a last numeral the mass's own "
                                   "row reads otherwise, another rock's list, a modifier without its sign, nor a "
                                   "resistance its own row reads otherwise (got " +
                                       oneOn.note() + "; " + oneOff.note() + "; " + oneLast.note() + "; " +
                                       oneOther.note() + "; " + oneUnsigned.note() + "; " + oneSpeck.note() + ")");
            }();
            // Two looks by label (byTwoLooks, light round 6): bright ground,
            // the glyphs find no figure and no own row reads, the rows by
            // label read unsure (0.70) 1919, +24% 51%, -35% 48.65 and 16.09
            // SCU on two looks, the list as on 06_1919 (222823) with its
            // inert rest's share unread - the rock on the second look; not on
            // one look, not where both looks read the mass 1219 (it does not
            // fit 16.09 SCU and the list)
            [&] {
                const std::vector<std::string> goldLines = {"2.23% BEXALITE (RAW) 597", "10.54% GOLD (ORE) 553",
                                                            "32.31% GOLD (ORE) 7", "2.49% BORASE (ORE) 584",
                                                            "5240 INERTMATERIALS0"};
                auto bright = [&](const std::string& mass) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.70f;
                        f.labelLeast = 0.40f;
                    };
                    row(l.mass, mass);
                    row(l.res, "+24% 51%");
                    row(l.inst, "-35% 48.65");
                    row(l.volume, "16.09 SCU");
                    return listed(l, goldLines);
                };
                SCMiner::FiveSteadier twice, once, misfit, offOut, offIn;
                for (SCMiner::FiveSteadier* s : {&twice, &once, &misfit, &offOut, &offIn}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats twiceR, onceR, misfitR, offOutR, offInR;
                const bool twiceFirst = twice.add(bright("1919"), twiceR);
                const bool twiceGiven = twice.add(bright("1919"), twiceR);
                const bool onceGiven = once.add(bright("1919"), onceR);
                const bool misfitFirst = misfit.add(bright("1219"), misfitR);
                const bool misfitGiven = misfit.add(bright("1219"), misfitR);
                // ...a look before them reading 1219 (one numeral off, which
                // the composition rules out) holds nothing; 1918 (which it
                // cannot tell from 1919) holds the rock (evidence)
                bool offOutGiven = false, offInGiven = false;
                for (const char* mass : {"1219", "1919", "1919"}) offOutGiven = offOut.add(bright(mass), offOutR);
                for (const char* mass : {"1918", "1919", "1919"}) offInGiven = offIn.add(bright(mass), offInR);
                allPassed &= check(!twiceFirst && twiceGiven && twiceR.mass == 1919.0f && twiceR.resistance == 51.0f &&
                                       std::abs(twiceR.instability - 48.65f) < 1e-4f && twiceR.resistanceDelta == 24.0f &&
                                       twiceR.instabilityDelta == -35.0f && std::abs(twiceR.scu - 16.09f) < 1e-4f &&
                                       twice.note().find("by label two looks") != std::string::npos && !onceGiven &&
                                       !misfitFirst && !misfitGiven && offOutGiven && offOutR.mass == 1919.0f &&
                                       !offInGiven,
                                   "5.0 panel, read by label on two looks (bright ground): the four rows by label read "
                                   "alike on two looks, the mass fitting the SCU and the list (its inert rest the rest "
                                   "to 100), give the rock - after a look reading 1219 too; not on one look, nor where "
                                   "both read the mass 1219 for 1919, nor after a look reading 1918 (got " +
                                       twice.note() + "; " + once.note() + "; " + misfit.note() + "; " + offOut.note() +
                                       "; " + offIn.note() + ")");
            }();
            // The Gatac Hyun's lost point (Hyun round 1, 8 December 2026): on
            // his ground recording (111333) the rows by label read the volume
            // "188 SCU" and the instability "-35%105" for 1.88 SCU and -35%
            // 1.05. The panel writes both with two places, so where the Hyun
            // rule is on (setPanelHyun) the last two numerals are they: two
            // looks by label of 97 kg, +24% 29%, -35%105 and 188 SCU, the
            // rock's list fitting, give 97 / 29% / -35% 1.05 / 1.88 SCU on the
            // second look; not with the rule off, not on one look, not where
            // the volume reads 1188 SCU (11.88: the mass does not fit it) nor
            // where a numeral stands before the run behind a point ("1.188")
            [&] {
                const PanelSwitches keep;
                const std::vector<std::string> titaniumLines = {"4.23% AGRICIUM (ORE) 588", "4.53% ASLARITE (RAW) 575",
                                                                "11.94% TITANIUM (ORE) 516", "62.35% TITANIUM (ORE) 295",
                                                                "16.93% INERT MATERIALS 0"};
                auto pointless = [&](const std::string& volume) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.70f;
                        f.labelLeast = 0.40f;
                    };
                    row(l.mass, "97");
                    row(l.res, "+24% 29%");
                    row(l.inst, "-35%105");
                    row(l.volume, volume);
                    return listed(l, titaniumLines);
                };
                SCMiner::FiveSteadier on, off, once, eleven, behind, comma;
                for (SCMiner::FiveSteadier* s : {&on, &off, &once, &eleven, &behind, &comma}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats onR, offR, onceR, elevenR, behindR, commaR;
                SCMiner::setPanelHyun(true);
                const bool onFirst = on.add(pointless("188 SCU"), onR);
                const bool onGiven = on.add(pointless("188 SCU"), onR);
                const bool onceGiven = once.add(pointless("188 SCU"), onceR);
                bool elevenGiven = eleven.add(pointless("1188 SCU"), elevenR);
                elevenGiven = eleven.add(pointless("1188 SCU"), elevenR) || elevenGiven;
                bool behindGiven = behind.add(pointless("1.188 SCU"), behindR);
                behindGiven = behind.add(pointless("1.188 SCU"), behindR) || behindGiven;
                bool commaGiven = comma.add(pointless("1,188 SCU"), commaR);
                commaGiven = comma.add(pointless("1,188 SCU"), commaR) || commaGiven;
                SCMiner::setPanelHyun(false);
                bool offGiven = off.add(pointless("188 SCU"), offR);
                offGiven = off.add(pointless("188 SCU"), offR) || offGiven;
                allPassed &= check(!onFirst && onGiven && onR.mass == 97.0f && onR.resistance == 29.0f &&
                                       std::abs(onR.instability - 1.05f) < 1e-4f && onR.resistanceDelta == 24.0f &&
                                       onR.instabilityDelta == -35.0f && std::abs(onR.scu - 1.88f) < 1e-4f && !onceGiven &&
                                       !elevenGiven && !behindGiven && !commaGiven && !offGiven,
                                   "5.0 panel, the Gatac Hyun's lost point: the rows by label reading -35%105 and 188 "
                                   "SCU on two looks, the list fitting, give -35% 1.05 and 1.88 SCU where the Hyun rule "
                                   "is on; not with it off, not on one look, nor for 1188 SCU (the mass does not fit), "
                                   "1.188 or 1,188 SCU (got " +
                                       on.note() + "; " + once.note() + "; " + eleven.note() + "; " + behind.note() + "; " +
                                       comma.note() + "; " + off.note() + ")");
            }();
            // The Gatac Hyun's lost sign (Hyun round 2, 8 December 2026): on
            // his ground recording (111333) the rows by label read a modifier
            // without its sign ('35%62.27' for -35% 62.27). Where the Hyun rule
            // is on, a look of 97 kg, +24% 29%, 35%1.05 and 1.88 SCU and a look
            // of the same figures reading -35% give the rock with -35%, in
            // either order; not with the rule off, not on two looks that both
            // read the numerals alone, not where looks of the same figures
            // read +35% and -35% (two signs)
            [&] {
                const PanelSwitches keep;
                const std::vector<std::string> titaniumLines = {"4.23% AGRICIUM (ORE) 588", "4.53% ASLARITE (RAW) 575",
                                                                "11.94% TITANIUM (ORE) 516", "62.35% TITANIUM (ORE) 295",
                                                                "16.93% INERT MATERIALS 0"};
                auto looked = [&](const std::string& inst) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.70f;
                        f.labelLeast = 0.40f;
                    };
                    row(l.mass, "97");
                    row(l.res, "+24% 29%");
                    row(l.inst, inst);
                    row(l.volume, "1.88 SCU");
                    return listed(l, titaniumLines);
                };
                SCMiner::FiveSteadier signedFirst, bareFirst, twoBare, twoSigns, off;
                for (SCMiner::FiveSteadier* s : {&signedFirst, &bareFirst, &twoBare, &twoSigns, &off}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats signedR, bareR, twoBareR, twoSignsR, offR;
                SCMiner::setPanelHyun(true);
                const bool signedFirstGiven = signedFirst.add(looked("-35%1.05"), signedR);
                const bool signedGiven = signedFirst.add(looked("35%1.05"), signedR);
                const bool bareFirstGiven = bareFirst.add(looked("35%1.05"), bareR);
                const bool bareGiven = bareFirst.add(looked("-35%1.05"), bareR);
                bool twoBareGiven = twoBare.add(looked("35%1.05"), twoBareR);
                twoBareGiven = twoBare.add(looked("35%1.05"), twoBareR) || twoBareGiven;
                bool twoSignsGiven = false;
                for (const char* inst : {"+35%1.05", "-35%1.05", "35%1.05"})
                    twoSignsGiven = twoSigns.add(looked(inst), twoSignsR) || twoSignsGiven;
                SCMiner::setPanelHyun(false);
                bool offGiven = off.add(looked("-35%1.05"), offR);
                offGiven = off.add(looked("35%1.05"), offR) || offGiven;
                auto rockIs = [](const SCMiner::RockStats& r) {
                    return r.mass == 97.0f && r.resistance == 29.0f && std::abs(r.instability - 1.05f) < 1e-4f &&
                           r.resistanceDelta == 24.0f && r.instabilityDelta == -35.0f && std::abs(r.scu - 1.88f) < 1e-4f;
                };
                allPassed &= check(!signedFirstGiven && signedGiven && rockIs(signedR) &&
                                       signedFirst.note().find("two looks") != std::string::npos && !bareFirstGiven &&
                                       bareGiven && rockIs(bareR) && !twoBareGiven && !twoSignsGiven && !offGiven,
                                   "5.0 panel, the Gatac Hyun's lost sign: a look reading the instability's modifier "
                                   "35% without its sign and a look of the same figures reading -35% give the rock with "
                                   "-35% where the Hyun rule is on, in either order; not with it off, not on two looks "
                                   "without the sign, not where looks of the same figures read +35% and -35% (got " +
                                       signedFirst.note() + "; " + bareFirst.note() + "; " + twoBare.note() + "; " +
                                       twoSigns.note() + "; " + off.note() + ")");
            }();
            // The game's zeros beside a mass kept by label (Hyun round 3, 8
            // December 2026): on his ground recording (111333) two looks read
            // 91 kg by label, a look missed the panel, then the panel showed
            // the game's zeros (0.00, 0%, 0.00, 0.00 SCU) and the tally by
            // label gave 91 kg, 0%, 0.00 on the third such look, the glyphs
            // reading the 0.00 as an unsure 1700. Such looks give nothing - with
            // the Hyun rule on, and with it off where the glyphs read an unsure
            // mass of two numerals; a Raw Ice rock (5646 kg, 0%, 0.00, 39.52
            // SCU) read so on two looks is given as before
            [&] {
                const PanelSwitches keep;
                auto row = [](SCMiner::FiveFigure& f, const std::string& text, float sure) {
                    f.labelText = text;
                    f.labelMean = sure;
                    f.labelLeast = sure - 0.10f;
                };
                auto bare = [] {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    return l;
                };
                // the 91 kg rock: its mass and volume sure by label, the
                // modifiers' rows under the tally's 0.85 - not given
                auto rock91 = [&] {
                    SCMiner::FiveLook l = bare();
                    row(l.mass, "91", 0.95f);
                    row(l.res, "+25% 26%", 0.80f);
                    row(l.inst, "-35% 0.79", 0.80f);
                    row(l.volume, "1.88 SCU", 0.95f);
                    return l;
                };
                // the game's zeros, the glyphs taking an unsure mass: four
                // numerals for the 0.00 (the Hyun's lettering) or two
                auto zeros = [&](bool four) {
                    SCMiner::FiveLook l = bare();
                    l.resWords = 0;
                    l.instWords = 0;
                    if (four) {
                        l.mass = figure("1700", {place("17", {0.56f, 0.54f}, 0.3f), place("71", {0.56f, 0.54f}, 0.3f),
                                                 place("08", {0.56f, 0.54f}, 0.3f), place("08", {0.56f, 0.54f}, 0.3f)});
                    } else {
                        l.mass = figure("45", {place("49", {0.56f, 0.55f}, 0.3f), place("51", {0.56f, 0.55f}, 0.3f)});
                    }
                    row(l.mass, "0.00", 0.95f);
                    row(l.res, "0%", 0.95f);
                    row(l.inst, "0.00", 0.95f);
                    row(l.volume, "0.00 SCU", 0.95f);
                    return l;
                };
                auto ice = [&] {
                    SCMiner::FiveLook l = bare();
                    l.resWords = 0;
                    l.instWords = 0;
                    row(l.mass, "5646", 0.95f);
                    row(l.res, "0%", 0.95f);
                    row(l.inst, "0.00", 0.95f);
                    row(l.volume, "39.52 SCU", 0.95f);
                    return l;
                };
                SCMiner::FiveSteadier on, off, iceRock;
                for (SCMiner::FiveSteadier* s : {&on, &off, &iceRock}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                auto run = [&](SCMiner::FiveSteadier& s, bool four, bool& before, std::string& held) {
                    SCMiner::RockStats r;
                    before = s.add(rock91(), r);
                    before = s.add(rock91(), r) || before;
                    s.add(SCMiner::FiveLook(), r);
                    bool given = false;
                    for (int i = 0; i < 4; i++) {
                        given = s.add(zeros(four), r) || given;
                        if (s.note().find("the game's zeros") != std::string::npos) held = s.note();
                    }
                    return given;
                };
                bool onBefore = false, offBefore = false;
                std::string onHeld, offHeld;
                SCMiner::setPanelHyun(true);
                const bool onGiven = run(on, true, onBefore, onHeld);
                SCMiner::setPanelHyun(false);
                const bool offGiven = run(off, false, offBefore, offHeld);
                SCMiner::RockStats iceR;
                bool iceGiven = iceRock.add(ice(), iceR);
                iceGiven = iceRock.add(ice(), iceR) || iceGiven;
                allPassed &= check(!onBefore && !onGiven && !onHeld.empty() && !offBefore && !offGiven && !offHeld.empty() &&
                                       iceGiven && iceR.mass == 5646.0f && iceR.resistance == 0.0f &&
                                       iceR.instability == 0.0f && std::abs(iceR.scu - 39.52f) < 1e-4f,
                                   "5.0 panel, the game's zeros beside a mass kept by label: after two looks of 91 kg by "
                                   "label and a miss, looks of the game's zeros (0.00, 0%, 0.00, 0.00 SCU) give nothing, "
                                   "with the Hyun rule on and off; a Raw Ice rock of 0% and 0.00 read on two looks is "
                                   "given (got " +
                                       on.note() + "; " + off.note() + "; " + iceRock.note() + ")");
            }();
            // The game's zeros vote in no tally (Hyun round 4, 8 December
            // 2026): on his ground recording (111333) the Laranite rock of
            // 286 kg showed its values, then the game's zeros (0.00, 0%, 0.00,
            // 0.00 SCU) on two looks, then its values again; the zeros' rows by
            // label held its two looks of the same figures in the rows' tally,
            // and their instability 0.00 beside its 8.00 (one numeral off) held
            // it too: it was never given. Where the Hyun rule is on, a look of
            // 97 kg, +24% 29%, -35% 8.00 and 1.88 SCU, two looks of the zeros
            // and a look of the same figures give the rock (on every ship
            // since round 5: the check after this one). Looks of the zeros give nothing,
            // alone or where the tallies by label stand at the rock before them
            // (91 kg given on two looks sure of every row)
            [&] {
                const PanelSwitches keep;
                auto row = [](SCMiner::FiveFigure& f, const std::string& text, float sure) {
                    f.labelText = text;
                    f.labelMean = sure;
                    f.labelLeast = sure - 0.10f;
                };
                auto bare = [] {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    return l;
                };
                auto values = [&] {
                    SCMiner::FiveLook l = bare();
                    row(l.mass, "97", 0.70f);
                    row(l.res, "+24% 29%", 0.70f);
                    row(l.inst, "-35%8.00", 0.70f);
                    row(l.volume, "1.88 SCU", 0.70f);
                    return listed(l, {"4.23% AGRICIUM (ORE) 588", "4.53% ASLARITE (RAW) 575", "11.94% TITANIUM (ORE) 516",
                                      "62.35% TITANIUM (ORE) 295", "16.93% INERT MATERIALS 0"});
                };
                auto rock91 = [&] {
                    SCMiner::FiveLook l = bare();
                    row(l.mass, "91", 0.95f);
                    row(l.res, "+25% 26%", 0.95f);
                    row(l.inst, "-35% 0.79", 0.95f);
                    row(l.volume, "1.88 SCU", 0.95f);
                    return listed(l, {"2.67% AGRICIUM (ORE) 588", "3.63% ASLARITE (RAW) 575", "12.11% TITANIUM (ORE) 516",
                                      "58.45% TITANIUM (ORE) 295", "23.11% INERT MATERIALS 0"});
                };
                // the game's zeros, the glyphs taking an unsure mass of four
                // numerals for the 0.00 (the Hyun's lettering)
                auto zeros = [&] {
                    SCMiner::FiveLook l = bare();
                    l.resWords = 0;
                    l.instWords = 0;
                    l.mass = figure("1700", {place("17", {0.56f, 0.54f}, 0.3f), place("71", {0.56f, 0.54f}, 0.3f),
                                             place("08", {0.56f, 0.54f}, 0.3f), place("08", {0.56f, 0.54f}, 0.3f)});
                    row(l.mass, "0.00", 0.95f);
                    row(l.res, "0%", 0.95f);
                    row(l.inst, "0.00", 0.95f);
                    row(l.volume, "0.00 SCU", 0.95f);
                    return l;
                };
                SCMiner::FiveSteadier on, alone, after91;
                for (SCMiner::FiveSteadier* s : {&on, &alone, &after91}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                // values, the zeros twice, the values again: whether given
                // before the zeros, on them, and on the values again
                auto run = [&](SCMiner::FiveSteadier& s, SCMiner::RockStats& r, bool& before, bool& onZeros) {
                    before = s.add(values(), r);
                    onZeros = false;
                    for (int i = 0; i < 2; i++) onZeros = s.add(zeros(), r) || onZeros;
                    return s.add(values(), r);
                };
                SCMiner::RockStats onR, aloneR, after91R;
                bool onBefore = false, onZeros = false;
                SCMiner::setPanelHyun(true);
                const bool onGiven = run(on, onR, onBefore, onZeros);
                bool aloneGiven = false;
                for (int i = 0; i < 4; i++) aloneGiven = alone.add(zeros(), aloneR) || aloneGiven;
                bool given91 = after91.add(rock91(), after91R);
                given91 = after91.add(rock91(), after91R) || given91;
                bool after91Given = false;
                std::string after91Held;
                for (int i = 0; i < 3; i++) {
                    after91Given = after91.add(zeros(), after91R) || after91Given;
                    if (after91.note().find("the game's zeros") != std::string::npos) after91Held = after91.note();
                }
                SCMiner::setPanelHyun(false);
                allPassed &= check(!onBefore && !onZeros && onGiven && onR.mass == 97.0f && onR.resistance == 29.0f &&
                                       std::abs(onR.instability - 8.00f) < 1e-4f && onR.resistanceDelta == 24.0f &&
                                       onR.instabilityDelta == -35.0f && std::abs(onR.scu - 1.88f) < 1e-4f &&
                                       !aloneGiven && given91 && !after91Given && !after91Held.empty(),
                                   "5.0 panel, the game's zeros vote in no tally: where the Hyun rule is on, a look of 97 kg, "
                                   "+24% 29%, -35% 8.00 and 1.88 SCU, two looks of the game's zeros (0.00, 0%, 0.00, 0.00 "
                                   "SCU) and a look of the same figures give the rock; looks of the zeros give nothing, "
                                   "alone or after a rock of 91 kg given on two looks (got " +
                                       on.note() + "; " + alone.note() + "; " + after91.note() + ")");
            }();
            // The game's zeros on every ship (Hyun round 5, 8 December 2026):
            // a rock of another ship (232327: 632 kg, 21%, 9.08, 14.10 SCU, the
            // game's zeros between two sightings of it) - a look of its figures
            // by label, two looks of the zeros (the glyphs taking an unsure 00
            // for the 0.00), a look of the same figures: the rock is given on
            // the look after the zeros, where the zeros' rows by label held it
            // in the rows' tally before. A rock of 1176 kg, 32%, 42.58 and 12.36
            // SCU given on two looks sure of its glyphs and rows, then the zeros
            // three times, the glyphs taking an unsure 1000 for the 0.00: nothing
            // given on them, though the tallies by label stand at the rock before
            // and the glyph sums leave its four numerals open
            [&] {
                const PanelSwitches keep;
                auto row = [](SCMiner::FiveFigure& f, const std::string& text, float sure) {
                    f.labelText = text;
                    f.labelMean = sure;
                    f.labelLeast = sure - 0.10f;
                };
                auto bare = [] {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    return l;
                };
                auto rock632 = [&](float sure) {
                    SCMiner::FiveLook l = bare();
                    row(l.mass, "632", sure);
                    row(l.res, "21%", sure);
                    row(l.inst, "9.08", sure);
                    row(l.volume, "14.10 SCU", sure);
                    return listed(l, {"4.89% AGRICIUM (ORE) 588", "2.50% ASLARITE (RAW) 575", "13.69% TITANIUM (ORE) 622",
                                      "45.69% TITANIUM (ORE) 295", "33.21% INERT MATERIALS 0"});
                };
                // a place where every glyph was tried, as the reader's: its best
                // glyph at top, every other at rest
                auto digit = [&](char best, float top, float rest, float apart) {
                    std::vector<float> scores(10, rest);
                    scores[best - '0'] = top;
                    return place("0123456789", scores, apart);
                };
                auto rock1176 = [&] {
                    SCMiner::FiveLook l = bare();
                    l.mass = figure("1176", {digit('1', 0.95f, 0.5f, 1.0f), digit('1', 0.95f, 0.5f, 1.0f),
                                             digit('7', 0.95f, 0.5f, 1.0f), digit('6', 0.95f, 0.5f, 1.0f)});
                    row(l.mass, "1176", 0.95f);
                    row(l.res, "32%", 0.95f);
                    row(l.inst, "42.58", 0.95f);
                    row(l.volume, "12.36 SCU", 0.95f);
                    return listed(l, {"6.74% LARANITE (RAW) 698", "39.59% LARANITE (RAW) 298", "7.52% TUNGSTEN (ORE) 530",
                                      "46.13% INERT MATERIALS 0"});
                };
                auto zeros1000 = [&] {
                    SCMiner::FiveLook l = bare();
                    l.resWords = 0;
                    l.instWords = 0;
                    l.mass = figure("1000", {digit('1', 0.56f, 0.54f, 0.3f), digit('0', 0.56f, 0.54f, 0.3f),
                                             digit('0', 0.56f, 0.54f, 0.3f), digit('0', 0.56f, 0.54f, 0.3f)});
                    row(l.mass, "0.00", 0.95f);
                    row(l.res, "0%", 0.95f);
                    row(l.inst, "0.00", 0.95f);
                    row(l.volume, "0.00 SCU", 0.95f);
                    return l;
                };
                auto zeros = [&] {
                    SCMiner::FiveLook l = bare();
                    l.resWords = 0;
                    l.instWords = 0;
                    l.mass = figure("00", {place("08", {0.93f, 0.91f}, 0.3f), place("08", {0.93f, 0.91f}, 0.3f)});
                    row(l.mass, "0.00", 0.95f);
                    row(l.res, "0%", 0.95f);
                    row(l.inst, "0.00", 0.95f);
                    row(l.volume, "0.00 SCU", 0.95f);
                    return l;
                };
                SCMiner::setPanelHyun(false);
                SCMiner::FiveSteadier between, after;
                for (SCMiner::FiveSteadier* s : {&between, &after}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats betweenR, afterR;
                const bool before = between.add(rock632(0.70f), betweenR);
                bool onZeros = false;
                for (int i = 0; i < 2; i++) onZeros = between.add(zeros(), betweenR) || onZeros;
                const bool given = between.add(rock632(0.70f), betweenR);
                bool given1176 = after.add(rock1176(), afterR);
                given1176 = after.add(rock1176(), afterR) || given1176;
                const bool rightBefore = afterR.mass == 1176.0f && afterR.resistance == 32.0f;
                bool afterGiven = false;
                std::string afterHeld;
                for (int i = 0; i < 3; i++) {
                    afterGiven = after.add(zeros1000(), afterR) || afterGiven;
                    if (after.note().find("the game's zeros, no rock's figures") != std::string::npos) afterHeld = after.note();
                }
                allPassed &= check(!before && !onZeros && given && betweenR.mass == 632.0f &&
                                       betweenR.resistance == 21.0f && std::abs(betweenR.instability - 9.08f) < 1e-4f &&
                                       std::abs(betweenR.scu - 14.10f) < 1e-4f && given1176 && rightBefore && !afterGiven &&
                                       !afterHeld.empty(),
                                   "5.0 panel, the game's zeros on every ship: on another ship than the Gatac Hyun a look "
                                   "of 632 kg, 21%, 9.08 and 14.10 SCU, two looks of the game's zeros and a look of the "
                                   "same figures give the rock; looks of the zeros after a rock of 1176 kg given on two "
                                   "looks give nothing (got " +
                                       between.note() + "; " + after.note() + ")");
            }();
            // A new rock read by label alone (values round 19): on bright ground
            // the glyphs read no mass and the next rock's modifiers were the
            // same words, so nothing started the sums again and the rock
            // before's 29 % held the new rock's 24 % (113146, 529 -> 344 kg).
            // Two looks by label of 529 kg (+25% 29%, -35% 81.02, 18.36 SCU,
            // its list) give it; the next rock's looks by label - 344 kg,
            // +25% 24%, -35% 44.75, 14.10 SCU, its list, no glyphs - start the
            // sums again and give 344 kg on its second look, as two such looks
            // give it on a steadier of its own; a look of the first rock whose
            // mass by label alone reads another (52 kg, the rest as the rock
            // has them) starts nothing, nor does the next rock in the Gatac
            // Hyun's lettering (its own rules)
            [&] {
                const PanelSwitches keep;
                auto byLabels = [&](const std::string& mass, const std::string& res, const std::string& inst,
                                    const std::string& volume, const std::vector<std::string>& lines) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.95f;
                        f.labelLeast = 0.80f;
                    };
                    row(l.mass, mass);
                    row(l.res, res);
                    row(l.inst, inst);
                    row(l.volume, volume);
                    return listed(l, lines);
                };
                const std::vector<std::string> before = {"13.94% TORITE (ORE) 528", "52.44% TORITE (ORE) 262",
                                                         "33.61% INERT MATERIALS 0"};
                const std::vector<std::string> next = {"11.97% TORITE (ORE) 661", "35.77% TORITE (ORE) 262",
                                                       "52.25% INERT MATERIALS 0"};
                const SCMiner::FiveLook rockBefore = byLabels("529", "+25% 29%", "-35% 81.02", "18.36 SCU", before);
                const SCMiner::FiveLook rockNext = byLabels("344", "+25% 24%", "-35% 44.75", "14.10 SCU", next);
                const SCMiner::FiveLook massMisread = byLabels("52", "+25% 29%", "-35% 81.02", "18.36 SCU", before);
                // ...and the scan's stand-in after a rock read by label alone,
                // its 241 kg read whole by the glyphs where the sums hold no
                // mass of the glyphs: it starts the sums again too
                SCMiner::FiveLook standIn = byLabels("241", "0%", "0.00", "18.36 SCU", {"100.00% INERT MATERIALS 0"});
                {
                    const SCMiner::FiveFigure byLabel = standIn.mass;
                    standIn.mass = clearFigure("241");
                    standIn.mass.labelText = byLabel.labelText;
                    standIn.mass.labelMean = byLabel.labelMean;
                    standIn.mass.labelLeast = byLabel.labelLeast;
                }
                SCMiner::FiveSteadier after, own, misread, hyun, scanned;
                for (SCMiner::FiveSteadier* s : {&after, &own, &misread, &hyun, &scanned}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats afterR, ownR, misreadR, hyunR, scannedR;
                bool beforeGiven = after.add(rockBefore, afterR);
                beforeGiven = after.add(rockBefore, afterR) || beforeGiven;
                const bool nextFirst = after.add(rockNext, afterR);
                const bool nextGiven = after.add(rockNext, afterR);
                own.add(rockNext, ownR);
                const bool ownGiven = own.add(rockNext, ownR);
                misread.add(rockBefore, misreadR);
                misread.add(rockBefore, misreadR);
                misread.add(massMisread, misreadR);
                SCMiner::setPanelHyun(true);
                hyun.add(rockBefore, hyunR);
                hyun.add(rockBefore, hyunR);
                hyun.add(rockNext, hyunR);
                hyun.add(rockNext, hyunR);
                SCMiner::setPanelHyun(false);
                scanned.add(rockBefore, scannedR);
                scanned.add(rockBefore, scannedR);
                scanned.add(standIn, scannedR);
                const std::string standInNote = scanned.note();
                allPassed &= check(beforeGiven && !nextFirst && nextGiven && afterR.mass == 344.0f &&
                                       afterR.resistance == 24.0f && std::abs(afterR.instability - 44.75f) < 1e-3f &&
                                       ownGiven && misread.note().find("mass by label") == std::string::npos &&
                                       hyun.note().find("mass by label") == std::string::npos &&
                                       standInNote.find("mass by label 241") != std::string::npos,
                                   "5.0 panel, a new rock read by label alone: 344 kg after 529 kg, no glyphs and the "
                                   "same modifier words, starts the sums again and is given on its second look; a "
                                   "mass by label misread alone (52 kg) starts nothing, nor the Gatac Hyun's; the "
                                   "scan's stand-in read whole by the glyphs after a rock read by label alone starts "
                                   "the sums again (got " +
                                       after.note() + "; " + own.note() + "; " + misread.note() + "; " + hyun.note() +
                                       "; " + standInNote + ")");
            }();
            // ...and the cuts of the look that starts the sums again by label
            // (values round 19b): on 201553 the 535 kg rock's first look read
            // its resistance '6%' on one stretched cut beside 0 % by label and
            // on the tighter cut, and that one cut held the rock four looks.
            // Here 344 kg's first look, after 529 kg's two, reads its
            // resistance 21% on one stretched cut beside 24% by label and on
            // the tighter cut: its next look gives 344 kg. The same misread
            // on a look that starts no sums by label (a rock's first look)
            // still holds the next, and so does 21% read on two cuts of the
            // look that starts them by label
            [&] {
                const PanelSwitches keep;
                auto byLabels = [&](const std::string& mass, const std::string& res, const std::string& inst,
                                    const std::string& volume, const std::vector<std::string>& lines) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.95f;
                        f.labelLeast = 0.80f;
                    };
                    row(l.mass, mass);
                    row(l.res, res);
                    row(l.inst, inst);
                    row(l.volume, volume);
                    return listed(l, lines);
                };
                const SCMiner::FiveLook rockBefore =
                    byLabels("529", "+25% 29%", "-35% 81.02", "18.36 SCU",
                             {"13.94% TORITE (ORE) 528", "52.44% TORITE (ORE) 262", "33.61% INERT MATERIALS 0"});
                const SCMiner::FiveLook rockNext =
                    byLabels("344", "+25% 24%", "-35% 44.75", "14.10 SCU",
                             {"11.97% TORITE (ORE) 661", "35.77% TORITE (ORE) 262", "52.25% INERT MATERIALS 0"});
                // (the resistance's tighter cut 24%, one stretched cut 21% - or both)
                auto misread = [&](bool both) {
                    SCMiner::FiveLook l = rockNext;
                    l.tight.assign(3, SCMiner::FiveLook::Tight());
                    l.tight[1].text = "+25% 24%";
                    l.tight[1].mean = 0.95f;
                    l.third.assign(6, SCMiner::FiveLook::Tight());
                    l.third[3].text = "21%";
                    l.third[3].mean = 0.74f;
                    if (both) {
                        l.third[2].text = "21%";
                        l.third[2].mean = 0.74f;
                    }
                    return l;
                };
                SCMiner::FiveSteadier restarted, first, twoCuts;
                for (SCMiner::FiveSteadier* s : {&restarted, &first, &twoCuts}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats restartedR, firstR, twoCutsR;
                restarted.add(rockBefore, restartedR);
                restarted.add(rockBefore, restartedR);
                restarted.add(misread(false), restartedR);
                const std::string restartNote = restarted.note();
                const bool restartedGiven = restarted.add(rockNext, restartedR);
                first.add(misread(false), firstR);
                const bool firstGiven = first.add(rockNext, firstR);
                twoCuts.add(rockBefore, twoCutsR);
                twoCuts.add(rockBefore, twoCutsR);
                twoCuts.add(misread(true), twoCutsR);
                const bool twoCutsGiven = twoCuts.add(rockNext, twoCutsR);
                const std::string held = "the line read the resistance 21% too";
                allPassed &= check(restartNote.find("mass by label 344") != std::string::npos && restartedGiven &&
                                       restartedR.mass == 344.0f && restartedR.resistance == 24.0f &&
                                       std::abs(restartedR.instability - 44.75f) < 1e-3f && !firstGiven &&
                                       first.note().find(held) != std::string::npos && !twoCutsGiven &&
                                       twoCuts.note().find(held) != std::string::npos,
                                   "5.0 panel, the look that starts the sums again by label: its one cut that reads "
                                   "the resistance 21% beside 24% by label holds the rock no more (344 kg given on "
                                   "the next look); the same cut on a rock's first look, or 21% on two cuts, still "
                                   "holds it (got " +
                                       restartNote + "; " + restarted.note() + "; " + first.note() + "; " +
                                       twoCuts.note() + ")");
            }();
            // ...and the list of the rock given last (values round 19c): the
            // list sums go by the view's mass and the steadier's restarts()
            // (ContentsJob, the bench). On 205747 865 kg was given two looks
            // before the sums - another rock's - started again by label at
            // 865; counted as a restart, that threw the rock's own list look
            // away. Here 529 kg's two looks give it; 344 kg's look starts the
            // sums again by label - another rock: one restart more, and 529 kg's
            // list sum starts again -; 529 kg's next look starts them again by
            // label at the mass given last: no restart more, and its list sum
            // keeps its look
            [&] {
                const PanelSwitches keep;
                auto byLabels = [&](const std::string& mass, const std::string& res, const std::string& inst,
                                    const std::string& volume, const std::vector<std::string>& lines) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.95f;
                        f.labelLeast = 0.80f;
                    };
                    row(l.mass, mass);
                    row(l.res, res);
                    row(l.inst, inst);
                    row(l.volume, volume);
                    return listed(l, lines);
                };
                const SCMiner::FiveLook rockBefore =
                    byLabels("529", "+25% 29%", "-35% 81.02", "18.36 SCU",
                             {"13.94% TORITE (ORE) 528", "52.44% TORITE (ORE) 262", "33.61% INERT MATERIALS 0"});
                const SCMiner::FiveLook rockNext =
                    byLabels("344", "+25% 24%", "-35% 44.75", "14.10 SCU",
                             {"11.97% TORITE (ORE) 661", "35.77% TORITE (ORE) 262", "52.25% INERT MATERIALS 0"});
                SCMiner::FiveSteadier steadier;
                steadier.readByLabel(true);
                steadier.twoVoices(true);
                SCMiner::RockStats rock;
                bool given = steadier.add(rockBefore, rock);
                given = steadier.add(rockBefore, rock) || given;
                const float givenMass = rock.mass;
                SCMiner::FiveListSum other, back;
                other.forRock(givenMass, steadier.restarts());
                other.add(SCMiner::FiveListLook());
                const int before = steadier.restarts();
                steadier.add(rockNext, rock);
                const std::string otherNote = steadier.note();
                const int afterOther = steadier.restarts();
                other.forRock(givenMass, steadier.restarts());
                back.forRock(givenMass, steadier.restarts());
                back.add(SCMiner::FiveListLook());
                steadier.add(rockBefore, rock);
                const std::string backNote = steadier.note();
                back.forRock(givenMass, steadier.restarts());
                allPassed &= check(given && givenMass == 529.0f &&
                                       otherNote.find("mass by label 344") != std::string::npos &&
                                       afterOther == before + 1 && other.given == 0 &&
                                       backNote.find("mass by label 529") != std::string::npos &&
                                       steadier.restarts() == afterOther && back.given == 1,
                                   "5.0 panel, a new start by label at the mass given last: 529 kg given, 344 kg's look "
                                   "starts the sums again by label - one restart more, 529 kg's list sum starts again "
                                   "-, 529 kg's next look starts them again by label: no restart more, its list sum "
                                   "keeps its look (got " +
                                       otherNote + "; " + backNote + "; restarts " + std::to_string(before) + " " +
                                       std::to_string(afterOther) + " " + std::to_string(steadier.restarts()) + ")");
            }();
            // Looks seen by colour only (light round 10): the label column
            // found by the labels' own colour shows the panel where the ink
            // did not - covered by sunlit leaves of the labels' colour (bank
            // 1151: 1451 read), or still showing the game's zeros (145519
            // 23_707: 0% read before 1%). Such a look may agree with clean
            // looks, never hold or give a value alone: the looks of the check
            // above, one by colour only reading 1918, or the resistance 0%,
            // before two clean looks of 1919 / 1% holds nothing (read on a
            // clean look, each holds the rock); two looks by colour only give
            // nothing, a clean look and one by colour only give the rock
            [&] {
                const std::vector<std::string> goldLines = {"2.23% BEXALITE (RAW) 597", "10.54% GOLD (ORE) 553",
                                                            "32.31% GOLD (ORE) 7", "2.49% BORASE (ORE) 584",
                                                            "5240 INERTMATERIALS0"};
                auto bright = [&](const std::string& mass, const std::string& res, bool byColour) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    l.byColourOnly = byColour;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.70f;
                        f.labelLeast = 0.40f;
                    };
                    row(l.mass, mass);
                    row(l.res, res);
                    row(l.inst, "-35% 48.65");
                    row(l.volume, "16.09 SCU");
                    return listed(l, goldLines);
                };
                SCMiner::FiveSteadier covered, zeros, coveredClean, zerosClean, alone, confirmed;
                for (SCMiner::FiveSteadier* s : {&covered, &zeros, &coveredClean, &zerosClean, &alone, &confirmed}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats coveredR, zerosR, coveredCleanR, zerosCleanR, aloneR, confirmedR;
                bool coveredGiven = false, zerosGiven = false, coveredCleanGiven = false, zerosCleanGiven = false;
                for (int i = 0; i < 3; i++) {
                    coveredGiven = covered.add(bright(i == 0 ? "1918" : "1919", "+24% 51%", i == 0), coveredR);
                    zerosGiven = zeros.add(bright("1919", i == 0 ? "0%" : "+24% 1%", i == 0), zerosR);
                    coveredCleanGiven = coveredClean.add(bright(i == 0 ? "1918" : "1919", "+24% 51%", false), coveredCleanR);
                    zerosCleanGiven = zerosClean.add(bright("1919", i == 0 ? "0%" : "+24% 1%", false), zerosCleanR);
                }
                allPassed &= check(coveredGiven && coveredR.mass == 1919.0f && zerosGiven && zerosR.mass == 1919.0f &&
                                       zerosR.resistance == 1.0f && !coveredCleanGiven && !zerosCleanGiven,
                                   "5.0 panel, a look seen by colour only holds nothing: one reading the mass 1918 (a "
                                   "covered panel) or the resistance 0% (the game's zeros) before two clean looks of "
                                   "1919 / 1% leaves the rock to them; read on a clean look, each holds it (got " +
                                       covered.note() + "; " + zeros.note() + "; " + coveredClean.note() + "; " +
                                       zerosClean.note() + ")");
                const bool aloneFirst = alone.add(bright("1919", "+24% 51%", true), aloneR);
                const bool aloneGiven = alone.add(bright("1919", "+24% 51%", true), aloneR);
                const bool confirmedFirst = confirmed.add(bright("1919", "+24% 51%", false), confirmedR);
                const bool confirmedGiven = confirmed.add(bright("1919", "+24% 51%", true), confirmedR);
                // ...nor where a clean look read the resistance and the
                // instability but not the mass (no second voice asked of it)
                SCMiner::FiveSteadier massUnread;
                massUnread.readByLabel(true);
                massUnread.twoVoices(true);
                SCMiner::RockStats massUnreadR;
                bool massUnreadGiven = massUnread.add(bright("", "+24% 51%", false), massUnreadR);
                for (int i = 0; i < 2; i++) massUnreadGiven = massUnread.add(bright("1919", "+24% 51%", true), massUnreadR);
                allPassed &= check(!aloneFirst && !aloneGiven && !confirmedFirst && confirmedGiven &&
                                       confirmedR.mass == 1919.0f && confirmedR.resistance == 51.0f &&
                                       std::abs(confirmedR.instability - 48.65f) < 1e-4f && !massUnreadGiven,
                                   "5.0 panel, looks seen by colour only give nothing alone: two of them reading the "
                                   "rock alike give nothing, nor after a clean look that read all but the mass; a "
                                   "clean look and one by colour only give it on the second (got " +
                                       alone.note() + "; " + massUnread.note() + "; " + confirmed.note() + ")");
            }();
            // A look seen only because a look before read the same mass at the
            // panel's right edge (light round 18, FiveLook::edgeAgreed -
            // readPanelFive sees it as one by colour under the sure bar) lends
            // its readings to clean looks and gives no rock itself: after a
            // clean look of 1919 it gives nothing, the clean look after it
            // does; its 1918 before two clean looks of 1919 holds nothing
            [&] {
                const std::vector<std::string> goldLines = {"2.23% BEXALITE (RAW) 597", "10.54% GOLD (ORE) 553",
                                                            "32.31% GOLD (ORE) 7", "2.49% BORASE (ORE) 584",
                                                            "5240 INERTMATERIALS0"};
                auto look = [&](const std::string& mass, bool agreed) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    l.byColourOnly = agreed;
                    l.colourBelowBar = agreed;
                    l.edgeAgreed = agreed;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.70f;
                        f.labelLeast = 0.40f;
                    };
                    row(l.mass, mass);
                    row(l.res, "+24% 51%");
                    row(l.inst, "-35% 48.65");
                    row(l.volume, "16.09 SCU");
                    return listed(l, goldLines);
                };
                SCMiner::FiveSteadier after, before;
                for (SCMiner::FiveSteadier* s : {&after, &before}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats afterR, beforeR;
                const bool afterFirst = after.add(look("1919", false), afterR);
                const bool afterAgreed = after.add(look("1919", true), afterR);
                const bool afterClean = after.add(look("1919", false), afterR);
                bool beforeGiven = false;
                for (int i = 0; i < 3; i++) beforeGiven = before.add(look(i == 0 ? "1918" : "1919", i == 0), beforeR);
                allPassed &= check(!afterFirst && !afterAgreed && afterClean && afterR.mass == 1919.0f &&
                                       afterR.resistance == 51.0f && beforeGiven && beforeR.mass == 1919.0f,
                                   "5.0 panel, a look seen only by a look before's mass at the right edge gives no "
                                   "rock: after a clean look of 1919 nothing, the clean look after it gives it; its "
                                   "1918 before two clean looks of 1919 holds nothing (got " +
                                       after.note() + "; " + before.note() + ")");
            }();
            // A clean look's rock held for want of a second voice waits for the
            // next look (values round 20; 232327 23_1176: the values on the
            // panel for 1.0 s, two looks, the second left out): one look by
            // label gives 18782 / 0% / +35% 28.80, held for the resistance's
            // second voice; the next look, which gives no rock itself (its rows
            // by label unsure, no volume), lends the voice where its line reads
            // the held rock's mass and figures - the rock given on it; not where
            // it reads the mass 18788 or the resistance 8%, not after a look
            // between, not on a look by colour only
            [&] {
                auto next = [&](const std::string& mass, const std::string& res, bool byColour) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    l.byColourOnly = byColour;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.70f;
                        f.labelLeast = 0.40f;
                    };
                    row(l.mass, mass);
                    row(l.res, res);
                    row(l.inst, "+35%  28.80");
                    l.resWords = 0;
                    l.instWords = 1;
                    l.instDelta.text = "+35%";
                    return l;
                };
                SCMiner::FiveSteadier lent, otherMass, otherRes, between, colour;
                for (SCMiner::FiveSteadier* s : {&lent, &otherMass, &otherRes, &between, &colour}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats lentR, otherMassR, otherResR, betweenR, colourR;
                const SCMiner::FiveLook first = byLabelOnly("18782", "18782", "+35%  28.80", ironLines);
                const bool lentFirst = lent.add(first, lentR);
                const std::string lentHeld = lent.note();
                const bool lentNext = lent.add(next("18782", "0%", false), lentR);
                otherMass.add(first, otherMassR);
                const bool otherMassNext = otherMass.add(next("18788", "0%", false), otherMassR);
                otherRes.add(first, otherResR);
                const bool otherResNext = otherRes.add(next("18782", "8%", false), otherResR);
                between.add(first, betweenR);
                between.add(SCMiner::FiveLook(), betweenR);
                const bool betweenNext = between.add(next("18782", "0%", false), betweenR);
                colour.add(first, colourR);
                const bool colourNext = colour.add(next("18782", "0%", true), colourR);
                allPassed &= check(!lentFirst && lentHeld.find("held: one voice for the resistance") != std::string::npos &&
                                       lentNext && lentR.mass == 18782.0f && lentR.resistance == 0.0f &&
                                       std::abs(lentR.instability - 28.80f) < 1e-4f && lentR.instabilityDelta == 35.0f &&
                                       std::abs(lentR.scu - 26.28f) < 1e-4f && !otherMassNext && !otherResNext &&
                                       !betweenNext && !colourNext,
                                   "5.0 panel, a rock held for want of a second voice: the next look, giving no rock "
                                   "itself, lends it where its line reads the held mass and figures; not the mass 18788, "
                                   "the resistance 8%, after a look between, nor by colour only (got " +
                                       lentHeld + "; " + lent.note() + "; " + otherMass.note() + "; " + otherRes.note() +
                                       "; " + between.note() + "; " + colour.note() + ")");
            }();
            // ...and never the rock given last at that mass with another
            // instability (values round 20, light round 12's guard; 105752's
            // 283 kg rock without the laser's modifiers between its given
            // looks): 18782 / 0% / +35% 28.80 given by the next look's voice,
            // then the laser off - 0% / 44.31, no modifier, the sums start
            // again - held for the resistance's voice: the next look reading
            // 18782 / 0% / 44.31 gives nothing
            [&] {
                auto bare = [&](const std::string& inst, bool own) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [&](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = own ? 0.93f : 0.70f;
                        f.labelLeast = own ? 0.80f : 0.40f;
                        if (!own) return;
                        f.lineText = text;
                        f.lineMean = 0.97f;
                        f.lineLeast = 0.95f;
                    };
                    row(l.mass, "18782");
                    row(l.res, "0%");
                    row(l.inst, inst);
                    if (own) row(l.volume, "26.28 SCU");
                    l.resWords = 0;
                    l.instWords = 0;
                    return own ? listed(l, ironLines) : l;
                };
                auto next = [&](const std::string& inst) {
                    SCMiner::FiveLook l = bare(inst, false);
                    if (inst.find('+') != std::string::npos) {
                        l.instWords = 1;
                        l.instDelta.text = "+35%";
                    }
                    return l;
                };
                SCMiner::FiveSteadier s;
                s.readByLabel(true);
                s.twoVoices(true);
                SCMiner::RockStats r;
                s.add(byLabelOnly("18782", "18782", "+35%  28.80", ironLines), r);
                const bool laserOn = s.add(next("+35%  28.80"), r);
                const float laserInst = r.instability;
                const bool offFirst = s.add(bare("44.31", true), r);
                const std::string offHeld = s.note();
                const bool offNext = s.add(next("44.31"), r);
                allPassed &= check(laserOn && std::abs(laserInst - 28.80f) < 1e-4f && !offFirst &&
                                       offHeld.find("held: one voice for the resistance") != std::string::npos && !offNext,
                                   "5.0 panel, a rock held for want of a second voice: not lent by the next look where the "
                                   "rock given last at that mass read another instability (got " +
                                       offHeld + "; " + s.note() + ")");
            }();
            // A reading one numeral off that does not come back (light round
            // 11; 145519 15_251: the instability 0.08 read once for 0.00, then
            // 0.00 on every look, held the rock 45 s): the looks of the checks
            // above, one reading the mass 1918 and three reading 1919, give
            // the rock on the fourth (the line read 1919 on two looks after
            // the 1918, before this one) - round 6's hold stays on the third
            // (the check above); never where the 1918 comes back, nor where a
            // line reading of the rock is longer than its value and ends in
            // it (148.65 beside 48.65: a first numeral a rock in front may
            // hide), nor where a line read a modifier other than the rock's
            // (-45% beside -35%; bank n1b_125944 at 95 %: -35% shown as none).
            // The instability read 0.88 on two looks holds 0.00 (0 and 8 in
            // two places, 145519 05_615), read once it does not
            [&] {
                const std::vector<std::string> goldLines = {"2.23% BEXALITE (RAW) 597", "10.54% GOLD (ORE) 553",
                                                            "32.31% GOLD (ORE) 7", "2.49% BORASE (ORE) 584",
                                                            "5240 INERTMATERIALS0"};
                auto bright = [&](const std::string& mass, const std::string& inst) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.70f;
                        f.labelLeast = 0.40f;
                    };
                    row(l.mass, mass);
                    row(l.res, "+24% 51%");
                    row(l.inst, inst);
                    row(l.volume, "16.09 SCU");
                    return listed(l, goldLines);
                };
                SCMiner::FiveSteadier gone, back, hidden, otherModifier, zeroEight, zeroEightOnce;
                for (SCMiner::FiveSteadier* s : {&gone, &back, &hidden, &otherModifier, &zeroEight, &zeroEightOnce}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats goneR, backR, hiddenR, otherModifierR, zeroEightR, zeroEightOnceR;
                bool goneThird = false, goneFourth = false;
                const char* goneMasses[4] = {"1918", "1919", "1919", "1919"};
                for (int i = 0; i < 4; i++) {
                    const bool given = gone.add(bright(goneMasses[i], "-35% 48.65"), goneR);
                    if (i == 2) goneThird = given;
                    if (i == 3) goneFourth = given;
                }
                bool backGiven = false, hiddenGiven = false, otherModifierGiven = false, zeroEightGiven = false,
                     zeroEightOnceGiven = false;
                for (const char* mass : {"1918", "1919", "1918", "1919", "1919", "1919"})
                    backGiven = back.add(bright(mass, "-35% 48.65"), backR) || backGiven;
                for (int i = 0; i < 4; i++)
                    hiddenGiven = hidden.add(bright(i == 0 ? "1918" : "1919", i == 0 ? "-35% 148.65" : "-35% 48.65"),
                                             hiddenR) || hiddenGiven;
                for (int i = 0; i < 6; i++)
                    otherModifierGiven = otherModifier.add(bright(i == 0 ? "1918" : "1919", i == 0 ? "-45% 48.65" : "-35% 48.65"),
                                                           otherModifierR) || otherModifierGiven;
                for (int i = 0; i < 7; i++) {
                    // (the looks reading 0.88 read no mass: by label they give no rock themselves)
                    zeroEightGiven = zeroEight.add(bright(i < 2 ? "" : "1919", i < 2 ? "-35% 0.88" : "-35% 0.00"),
                                                   zeroEightR) || zeroEightGiven;
                    if (i < 6)
                        zeroEightOnceGiven = zeroEightOnce.add(bright(i < 1 ? "" : "1919", i < 1 ? "-35% 0.88" : "-35% 0.00"),
                                                               zeroEightOnceR) || zeroEightOnceGiven;
                }
                allPassed &= check(!goneThird && goneFourth && goneR.mass == 1919.0f && goneR.resistance == 51.0f &&
                                       std::abs(goneR.instability - 48.65f) < 1e-4f && !backGiven && !hiddenGiven &&
                                       !otherModifierGiven,
                                   "5.0 panel, a line reading one numeral off holds the rock only while it may come "
                                   "back: 1918 once, then 1919 on three looks gives 1919 on the fourth; not where "
                                   "1918 comes back, nor where a line read 148.65 beside 48.65, nor where it read the "
                                   "modifier -45% beside -35% (got " +
                                       gone.note() + "; " + back.note() + "; " + hidden.note() + "; " +
                                       otherModifier.note() + ")");
                allPassed &= check(!zeroEightGiven && zeroEightOnceGiven && zeroEightOnceR.instability == 0.0f,
                                   "5.0 panel, the instability read 0.88 by line on two looks holds 0.00 (0 and 8 in "
                                   "two places); read once, it does not (got " +
                                       zeroEight.note() + "; " + zeroEightOnce.note() + ")");
            }();
            // A look seen by colour only from a column under the sure bar (light
            // round 12) adds nothing to the tallies by label: on 145519 the
            // looks of 22_727 found so filled them with 727 and held 23_707
            // (707) all along. Three such looks reading the mass 1918 before
            // two clean looks of 1919 hold nothing - by the texts by label
            // (no volume: no other rule gives) nor by the rows' tally of the
            // two looks -, and such a look is no look of the two either: one
            // reading 1919 before a clean look of 1919 gives nothing yet
            [&] {
                const std::vector<std::string> goldLines = {"2.23% BEXALITE (RAW) 597", "10.54% GOLD (ORE) 553",
                                                            "32.31% GOLD (ORE) 7", "2.49% BORASE (ORE) 584",
                                                            "5240 INERTMATERIALS0"};
                auto rows = [&](const std::string& mass, bool weak, float mean, bool volume) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    l.byColourOnly = weak;
                    l.colourBelowBar = weak;
                    // (no modifiers by the texts: the glyphs saw no words;
                    // with the volume the rows tell the modifiers)
                    if (!volume) {
                        l.resWords = 0;
                        l.instWords = 0;
                    }
                    auto row = [&](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = mean;
                        f.labelLeast = mean - 0.3f;
                    };
                    row(l.mass, mass);
                    row(l.res, volume ? "+24% 51%" : "51%");
                    row(l.inst, volume ? "-35% 48.65" : "48.65");
                    if (volume) row(l.volume, "16.09 SCU");
                    return listed(l, goldLines);
                };
                SCMiner::FiveSteadier texts, tally, pair;
                for (SCMiner::FiveSteadier* s : {&texts, &tally, &pair}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats textsR, tallyR, pairR;
                bool textsGiven = false, tallyGiven = false;
                for (int i = 0; i < 5; i++) {
                    textsGiven = texts.add(rows(i < 3 ? "1918" : "1919", i < 3, 0.95f, false), textsR);
                    tallyGiven = tally.add(rows(i < 3 ? "1918" : "1919", i < 3, 0.70f, true), tallyR);
                }
                const bool pairWeak = pair.add(rows("1919", true, 0.70f, true), pairR);
                const bool pairFirst = pair.add(rows("1919", false, 0.70f, true), pairR);
                const bool pairSecond = pair.add(rows("1919", false, 0.70f, true), pairR);
                allPassed &= check(textsGiven && textsR.mass == 1919.0f && textsR.resistance == 51.0f && tallyGiven &&
                                       tallyR.mass == 1919.0f && !pairWeak && !pairFirst && pairSecond &&
                                       pairR.mass == 1919.0f,
                                   "5.0 panel, looks seen by colour only below the sure bar add nothing to the tallies "
                                   "by label: three reading 1918 hold no rock of 1919 read on two clean looks after "
                                   "them (by the texts, by the rows' tally of two looks), and one reading 1919 is no "
                                   "look of the two (got " + texts.note() + "; " + tally.note() + "; " + pair.note() + ")");
            }();
            // ...and such a look gives the rock alone where the game's data vouch
            // for it (light round 13, FiveSteadier::byGameData): each figure read
            // alike by two cuts of its row, an earlier look of the rock read so,
            // the mass the volume times the composition by line. Two looks of the
            // iron rock 18782 / 0% / -35% 28.80, found by colour under the bar,
            // their rows by label and on the tighter cut alike, no glyphs: the
            // second gives; one alone gives nothing, nor two whose mass the
            // composition does not fit (18982), nor two whose resistance's cuts
            // disagree (8% on the tighter cut). A cut that drops the modifier's
            // sign takes it from another ('35%28.80' beside '-35%  28.80'); where
            // no cut reads the sign, nothing. And not the rock given last at that
            // mass with another resistance (two clean looks gave 18782 / 0%, two
            // such looks read 25%) (in a lambda of its own: its steadiers' frame
            // is freed after it)
            [&] {
                auto weak = [&](const std::string& mass, const std::string& res, const std::string& inst,
                                const std::string& tightMass, const std::string& tightRes, const std::string& tightInst) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    l.byColourOnly = true;
                    l.colourBelowBar = true;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.93f;
                        f.labelLeast = 0.80f;
                    };
                    row(l.mass, mass);
                    row(l.res, res);
                    row(l.inst, inst);
                    row(l.volume, "26.28 SCU");
                    l.tight.assign(3, SCMiner::FiveLook::Tight());
                    const std::string tightTexts[3] = {tightMass, tightRes, tightInst};
                    for (size_t k = 0; k < 3; k++) {
                        l.tight[k].text = tightTexts[k];
                        l.tight[k].mean = 0.95f;
                    }
                    return listed(l, ironLines);
                };
                const SCMiner::FiveLook alike = weak("18782", "0%", "-35%  28.80", "18782", "0%", "-35%28.80");
                const SCMiner::FiveLook heavy = weak("18982", "0%", "-35%  28.80", "18982", "0%", "-35%28.80");
                const SCMiner::FiveLook apart = weak("18782", "0%", "-35%  28.80", "18782", "8%", "-35%28.80");
                const SCMiner::FiveLook dropped = weak("18782", "0%", "-35%  28.80", "18782", "0%", "35%28.80");
                const SCMiner::FiveLook unsignedBoth = weak("18782", "0%", "35%  28.80", "18782", "0%", "35%28.80");
                const SCMiner::FiveLook other = weak("18782", "25%", "+35%  28.80", "18782", "25%", "+35%28.80");
                SCMiner::FiveSteadier pair, single, unfit, disagree, signFrom, noSign, last;
                for (SCMiner::FiveSteadier* s : {&pair, &single, &unfit, &disagree, &signFrom, &noSign, &last}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats pairR, singleR, r, signR, lastR;
                const bool pairFirst = pair.add(alike, r);
                const bool pairGiven = pair.add(alike, pairR);
                const bool singleGiven = single.add(alike, singleR);
                unfit.add(heavy, r);
                const bool unfitGiven = unfit.add(heavy, r);
                disagree.add(apart, r);
                const bool disagreeGiven = disagree.add(apart, r);
                signFrom.add(dropped, r);
                const bool signGiven = signFrom.add(dropped, signR);
                noSign.add(unsignedBoth, r);
                const bool noSignGiven = noSign.add(unsignedBoth, r);
                // (the clean looks: the iron rock with +35 % before its instability)
                const SCMiner::FiveLook clean = byLabelOnly("18782", "18782", "+35%  28.80", ironLines);
                last.add(clean, r);
                const bool lastClean = last.add(clean, lastR);
                last.add(other, r);
                const bool lastGiven = last.add(other, r);
                allPassed &= check(!pairFirst && pairGiven && pairR.mass == 18782.0f && pairR.resistance == 0.0f &&
                                       std::abs(pairR.instability - 28.80f) < 1e-3f && pairR.instabilityDelta == -35.0f &&
                                       pair.note().find("by label game data") != std::string::npos && !singleGiven &&
                                       !unfitGiven && !disagreeGiven,
                                   "5.0 panel, a look found by colour under the sure bar gives where the game's data "
                                   "vouch: of two such looks reading 18782 / 0% / -35% 28.80 alike on two cuts each, "
                                   "the mass fitting the composition by line, the second gives; one alone nothing, "
                                   "nor two of 18982 (the composition does not fit), nor two whose resistance reads 8% "
                                   "on the tighter cut (got " +
                                       pair.note() + "; " + single.note() + "; " + unfit.note() + "; " + disagree.note() +
                                       ")");
                allPassed &= check(signGiven && signR.instabilityDelta == -35.0f && !noSignGiven,
                                   "5.0 panel, a look found by colour under the sure bar given by the game's data: a "
                                   "cut that drops the modifier's sign ('35%28.80') takes it from another cut "
                                   "('-35%  28.80'); where no cut reads the sign, nothing (got " +
                                       signFrom.note() + "; " + noSign.note() + ")");
                // ...and from another look of the rock: every cut of one look
                // read '35%' unsigned, a cut of the other '-35%' - the second
                // gives with -35 %, whichever came first; two looks that read
                // no sign at all still give nothing (above)
                SCMiner::FiveSteadier fromLater, fromEarlier;
                for (SCMiner::FiveSteadier* s : {&fromLater, &fromEarlier}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats laterR, earlierR;
                fromLater.add(unsignedBoth, r);
                const bool laterGiven = fromLater.add(dropped, laterR);
                fromEarlier.add(dropped, r);
                const bool earlierGiven = fromEarlier.add(unsignedBoth, earlierR);
                allPassed &= check(laterGiven && laterR.instabilityDelta == -35.0f && earlierGiven &&
                                       earlierR.instabilityDelta == -35.0f && laterR.mass == 18782.0f && !noSignGiven,
                                   "5.0 panel, a look found by colour under the sure bar whose cuts all read the "
                                   "modifier unsigned ('35%  28.80', '35%28.80') takes its sign from another look of the "
                                   "rock whose cut read it ('-35%  28.80'), before or after it (got " +
                                       fromLater.note() + "; " + fromEarlier.note() + ")");
                allPassed &= check(lastClean && lastR.resistance == 0.0f && !lastGiven &&
                                       last.note().find("given last") != std::string::npos,
                                   "5.0 panel, looks found by colour under the sure bar never give the rock given last "
                                   "(18782 / 0% by two clean looks) at that mass with another resistance (25%) by the "
                                   "game's data (got " +
                                       last.note() + ")");
            }();
            // ...and the other picture after it (reader round 21,
            // FiveSteadier::byWeakLookBefore): a look found by colour under
            // the bar reads 18782 / 0% / -35% 28.80 alike on two cuts each and
            // gives nothing alone; the next look, a clean one whose rows by
            // label read 18782, 0% and the instability without its sign
            // ('35%  28.80') - no rock of its own - gives the rock with -35 %.
            // Not where that look reads the instability 28.88 (alone, or on a
            // second cut beside 28.80), nor where a second cut reads another
            // figure (13.47 - only the rule's own 'none otherwise' holds
            // that one), nor where the look before read no sign on any cut,
            // nor the clean look alone
            // (in a lambda of its own: its steadiers' frame is freed after it)
            [&] {
                auto weakLook = [&](const std::string& inst, const std::string& tightInst) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    l.byColourOnly = true;
                    l.colourBelowBar = true;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.93f;
                        f.labelLeast = 0.80f;
                    };
                    row(l.mass, "18782");
                    row(l.res, "0%");
                    row(l.inst, inst);
                    row(l.volume, "26.28 SCU");
                    l.tight.assign(3, SCMiner::FiveLook::Tight());
                    const std::string tightTexts[3] = {"18782", "0%", tightInst};
                    for (size_t k = 0; k < 3; k++) {
                        l.tight[k].text = tightTexts[k];
                        l.tight[k].mean = 0.95f;
                    }
                    return listed(l, ironLines);
                };
                auto cleanLook = [&](const std::string& inst, const std::string& tightInst) {
                    SCMiner::FiveLook l;
                    l.seen = true;
                    l.toneMapped = true;
                    l.scale = 1.0;
                    auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                        f.labelText = text;
                        f.labelMean = 0.93f;
                        f.labelLeast = 0.80f;
                    };
                    row(l.mass, "18782");
                    row(l.res, "0%");
                    row(l.inst, inst);
                    row(l.volume, "26.28 SCU");
                    if (!tightInst.empty()) {
                        l.tight.assign(3, SCMiner::FiveLook::Tight());
                        l.tight[2].text = tightInst;
                        l.tight[2].mean = 0.95f;
                    }
                    return listed(l, ironLines);
                };
                const SCMiner::FiveLook signedBefore = weakLook("-35%  28.80", "-35%28.80");
                const SCMiner::FiveLook noSignBefore = weakLook("35%  28.80", "35%28.80");
                const SCMiner::FiveLook after = cleanLook("35%  28.80", "");
                const SCMiner::FiveLook afterOther = cleanLook("35%  28.88", "");
                const SCMiner::FiveLook afterBoth = cleanLook("35%  28.80", "35%28.88");
                const SCMiner::FiveLook afterAnother = cleanLook("35%  28.80", "35%13.47");
                SCMiner::FiveSteadier lent, alone, other, both, another, unsignedToo;
                for (SCMiner::FiveSteadier* s : {&lent, &alone, &other, &both, &another, &unsignedToo}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                SCMiner::RockStats r, lentR;
                const bool lentFirst = lent.add(signedBefore, r);
                const bool lentGiven = lent.add(after, lentR);
                const bool aloneGiven = alone.add(after, r);
                other.add(signedBefore, r);
                const bool otherGiven = other.add(afterOther, r);
                both.add(signedBefore, r);
                const bool bothGiven = both.add(afterBoth, r);
                another.add(signedBefore, r);
                const bool anotherGiven = another.add(afterAnother, r);
                unsignedToo.add(noSignBefore, r);
                const bool unsignedGiven = unsignedToo.add(after, r);
                allPassed &= check(!lentFirst && lentGiven && lentR.mass == 18782.0f && lentR.resistance == 0.0f &&
                                       std::abs(lentR.instability - 28.80f) < 1e-3f && lentR.instabilityDelta == -35.0f &&
                                       lent.note().find("a look by colour before") != std::string::npos && !aloneGiven &&
                                       !otherGiven && !bothGiven && !anotherGiven && !unsignedGiven,
                                   "5.0 panel, a look found by colour under the sure bar whose rock the game's data vouch "
                                   "for (18782 / 0% / -35% 28.80 alike on two cuts) gives nothing alone; the next look, "
                                   "a clean one reading 18782, 0% and the instability without its sign and giving no "
                                   "rock itself, gives it with -35 % - not where it reads 28.88 (alone, or on a second "
                                   "cut beside 28.80), nor where a second cut reads another figure (13.47), nor after a "
                                   "look that read no sign, nor alone (got " +
                                       lent.note() + "; " + alone.note() + "; " + other.note() + "; " + both.note() +
                                       "; " + another.note() + "; " + unsignedToo.note() + ")");
            }();
            // Two readings of each figure on one look (byTwoReadings),
            // where the rule above gives nothing: the mass's row by
            // label with a speck after it ("18782."), its own row
            // 18782; a speck read as a numeral before the resistance
            // by label ("1 0%"), where the same row on the tighter cut
            // and the figure's own row read 0% with nothing before it;
            // an instability with no own row and no words counted
            // (the glyphs found no figure) read +35% 28.80 alike by
            // label and on the tighter cut - each gives the rock; not
            // where the tighter cut reads another modifier, not a
            // resistance read 40% by label and on the tighter cut
            // that its own row reads 0%, not a 40% by label where the
            // tighter cut and the own row read 0% (two cuts of one
            // span do not outvote each other), not with the switch off
            // (in a lambda of its own: its steadiers' frame is freed after it)
            [&] {
                auto tight = [](SCMiner::FiveLook l, const std::string& mass, const std::string& res,
                                const std::string& inst) {
                    l.tight.assign(3, SCMiner::FiveLook::Tight());
                    const std::string texts[3] = {mass, res, inst};
                    for (size_t k = 0; k < 3; k++) {
                        l.tight[k].text = texts[k];
                        l.tight[k].mean = 0.95f;
                    }
                    return l;
                };
                auto noOwnInst = [](SCMiner::FiveLook l) {
                    l.inst.lineText.clear();
                    l.inst.lineMean = l.inst.lineLeast = -1;
                    l.instWords = -1;
                    l.instDelta = SCMiner::FiveFigure();
                    return l;
                };
                SCMiner::FiveSteadier speckAfter, speckBefore, noOwn, otherModifier, fortyTwice, outvoted, switchOff;
                for (SCMiner::FiveSteadier* s : {&speckAfter, &speckBefore, &noOwn, &otherModifier, &fortyTwice, &outvoted})
                    s->readByLabel(true);
                SCMiner::RockStats speckAfterR, speckBeforeR, noOwnR, otherModifierR, fortyTwiceR, outvotedR, switchOffR;
                const bool speckAfterGiven = speckAfter.add(
                    tight(byLabelOnly("18782.", "18782", "+35%  28.80", ironLines), "18782", "0%", "+35%28.80"),
                    speckAfterR);
                const bool speckBeforeGiven = speckBefore.add(
                    tight(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "1 0%"), "18782", " 0%", "+35%28.80"),
                    speckBeforeR);
                const bool noOwnGiven = noOwn.add(
                    noOwnInst(tight(byLabelOnly("18782", "18782", "+35%  28.80", ironLines), "18782", "0%", "+35%28.80")),
                    noOwnR);
                const bool otherModifierGiven = otherModifier.add(
                    noOwnInst(tight(byLabelOnly("18782", "18782", "+35%  28.80", ironLines), "18782", "0%", "+25%28.80")),
                    otherModifierR);
                const bool fortyTwiceGiven = fortyTwice.add(
                    tight(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "40%"), "18782", "40%", "+35%28.80"),
                    fortyTwiceR);
                const bool outvotedGiven = outvoted.add(
                    tight(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "40%"), "18782", "0%", "+35%28.80"),
                    outvotedR);
                const bool switchOffGiven = switchOff.add(
                    tight(byLabelOnly("18782.", "18782", "+35%  28.80", ironLines), "18782", "0%", "+35%28.80"),
                    switchOffR);
                auto rockA = [](const SCMiner::RockStats& r) {
                    return r.mass == 18782.0f && r.resistance == 0.0f && r.resistanceDelta == 0.0f &&
                           std::abs(r.instability - 28.80f) < 1e-4f && r.instabilityDelta == 35.0f &&
                           std::abs(r.scu - 26.28f) < 1e-4f;
                };
                allPassed &= check(speckAfterGiven && rockA(speckAfterR) &&
                                       speckAfter.note().find("two readings") != std::string::npos &&
                                       speckBeforeGiven && rockA(speckBeforeR) && noOwnGiven && rockA(noOwnR) &&
                                       !otherModifierGiven && !fortyTwiceGiven && !outvotedGiven && !switchOffGiven,
                                   "5.0 panel, read by label: one look the rule of one reading leaves gives the "
                                   "rock where two readings of each figure agree - a speck after the mass, a speck "
                                   "before the resistance its tighter cut and own row do not read, an instability "
                                   "with no own row read alike on both cuts; not with another modifier on the "
                                   "tighter cut, a 40% its own row reads 0%, a 40% by label the tighter cut would "
                                   "outvote, nor with the switch off (got " +
                                       speckAfter.note() + "; " + speckBefore.note() + "; " + noOwn.note() + "; " +
                                       otherModifier.note() + "; " + fortyTwice.note() + "; " + outvoted.note() + "; " +
                                       switchOff.note() + ")");
            }();
            // A speck read as a numeral before the resistance on both
            // cuts by label ("1 0%"), where the glyphs see no word and
            // its own row reads 0% with nothing before it: outvoted,
            // the rock given (byTwoReadings); not where the speck
            // holds a sign ("+1 0%": a modifier's start) or a per
            // cent sign ("1% 0%"), nor where the own row reads it too
            // (in a lambda of its own: its steadiers' frame is freed after it)
            [&] {
                auto both = [](SCMiner::FiveLook l, const std::string& res) {
                    l.tight.assign(3, SCMiner::FiveLook::Tight());
                    const std::string texts[3] = {"18782", res, "+35%28.80"};
                    for (size_t k = 0; k < 3; k++) {
                        l.tight[k].text = texts[k];
                        l.tight[k].mean = 0.95f;
                    }
                    return l;
                };
                SCMiner::FiveSteadier apart, withSign, withPercent, ownToo;
                for (SCMiner::FiveSteadier* s : {&apart, &withSign, &withPercent, &ownToo}) s->readByLabel(true);
                SCMiner::RockStats apartR, withSignR, withPercentR, ownTooR;
                const bool apartGiven =
                    apart.add(both(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "1 0%"), "1 0%"), apartR);
                const bool withSignGiven = withSign.add(
                    both(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "+1 0%"), "+1 0%"), withSignR);
                const bool withPercentGiven = withPercent.add(
                    both(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "1% 0%"), "1% 0%"), withPercentR);
                const bool ownTooGiven = ownToo.add(
                    both(byLabelOnly("18782", "18782", "+35%  28.80", ironLines, "1 0%", 0, "1 0%"), "1 0%"), ownTooR);
                allPassed &= check(apartGiven && apartR.mass == 18782.0f && apartR.resistance == 0.0f &&
                                       apartR.resistanceDelta == 0.0f &&
                                       apart.note().find("two readings") != std::string::npos && !withSignGiven &&
                                       !withPercentGiven && !ownTooGiven,
                                   "5.0 panel, read by label: a speck both cuts by label read before 0% (\"1 0%\") "
                                   "where the glyphs see no word and the own row reads 0% alone is outvoted; not "
                                   "with a sign or a per cent sign in it, nor where the own row reads it too (got " +
                                       apart.note() + "; " + withSign.note() + "; " + withPercent.note() + "; " +
                                       ownToo.note() + ")");
            }();
            // The third voice (byTwoReadings): a resistance with no own
            // row read '0%' by label and '-0%' on the tighter cut (a
            // speck before it), the figure's own part stretched '0%'
            // and the mass's '18782' - the rock given; not where the
            // stretched mass reads 18788 (a last numeral the mass
            // check cannot see), not where the stretched resistance
            // reads 40%, nor a 40% by label and on the tighter cut
            // the stretched cut reads 0% (no 40% and no 0% either)
            // (in a lambda of its own: its steadiers' frame is freed after it)
            [&] {
                auto voiced = [](SCMiner::FiveLook l, const std::string& resLabel, const std::string& resTight,
                                 const std::string& massThird, const std::string& resThird) {
                    l.res.labelText = resLabel;
                    l.res.lineText.clear();
                    l.res.lineMean = l.res.lineLeast = -1;
                    l.tight.assign(3, SCMiner::FiveLook::Tight());
                    const std::string texts[3] = {"18782", resTight, "+35%28.80"};
                    for (size_t k = 0; k < 3; k++) {
                        l.tight[k].text = texts[k];
                        l.tight[k].mean = 0.95f;
                    }
                    l.third.assign(6, SCMiner::FiveLook::Tight());
                    l.third[1].text = massThird;
                    l.third[1].mean = 0.95f;
                    l.third[3].text = resThird;
                    l.third[3].mean = 0.95f;
                    return l;
                };
                const auto base = byLabelOnly("18782", "18782", "+35%  28.80", ironLines);
                SCMiner::FiveSteadier given, lastNumeral, otherRes, outvoted;
                for (SCMiner::FiveSteadier* s : {&given, &lastNumeral, &otherRes, &outvoted}) s->readByLabel(true);
                SCMiner::RockStats givenR, lastNumeralR, otherResR, outvotedR;
                const bool givenGiven = given.add(voiced(base, "0%", "-0%", "18782", "0%"), givenR);
                const bool lastNumeralGiven = lastNumeral.add(voiced(base, "0%", "-0%", "18788", "0%"), lastNumeralR);
                const bool otherResGiven = otherRes.add(voiced(base, "0%", "-0%", "18782", "40%"), otherResR);
                const bool outvotedGiven = outvoted.add(voiced(base, "40%", "40%", "18782", "0%"), outvotedR);
                allPassed &= check(givenGiven && givenR.mass == 18782.0f && givenR.resistance == 0.0f &&
                                       givenR.resistanceDelta == 0.0f &&
                                       given.note().find("two readings") != std::string::npos &&
                                       !lastNumeralGiven && !otherResGiven && !outvotedGiven,
                                   "5.0 panel, read by label: the figure's own part read stretched is a third "
                                   "voice - a resistance with no own row and a speck on the tighter cut given with "
                                   "the row by label; not where the stretched mass reads another last numeral, the "
                                   "stretched resistance another figure, nor two cuts of one span it reads "
                                   "otherwise (got " +
                                       given.note() + "; " + lastNumeral.note() + "; " + otherRes.note() + "; " +
                                       outvoted.note() + ")");
            }();
            // Too small to read (FiveSteadier::add): the third voice's
            // rock above, its panel found at 0.80 of the 1440-line
            // panel - under the smallest size the readers were measured
            // at - is not given however its readings agree; at 0.90 it
            // is, as before (in a lambda of its own: its steadiers'
            // frame is freed after it)
            [&] {
                auto sized = [&](double size) {
                    SCMiner::FiveLook l = byLabelOnly("18782", "18782", "+35%  28.80", ironLines);
                    l.res.labelText = "0%";
                    l.res.lineText.clear();
                    l.res.lineMean = l.res.lineLeast = -1;
                    l.tight.assign(3, SCMiner::FiveLook::Tight());
                    const std::string texts[3] = {"18782", "-0%", "+35%28.80"};
                    for (size_t k = 0; k < 3; k++) {
                        l.tight[k].text = texts[k];
                        l.tight[k].mean = 0.95f;
                    }
                    l.third.assign(6, SCMiner::FiveLook::Tight());
                    l.third[1].text = "18782";
                    l.third[1].mean = 0.95f;
                    l.third[3].text = "0%";
                    l.third[3].mean = 0.95f;
                    l.scale = size;
                    return l;
                };
                SCMiner::FiveSteadier under, over;
                for (SCMiner::FiveSteadier* s : {&under, &over}) s->readByLabel(true);
                SCMiner::RockStats underR, overR;
                const bool underGiven = under.add(sized(0.70), underR);
                const bool overGiven = over.add(sized(0.80), overR);
                allPassed &= check(!underGiven && under.note().find("too small") != std::string::npos && overGiven &&
                                       overR.mass == 18782.0f && overR.resistance == 0.0f,
                                   "5.0 panel: a panel found under the smallest size the readers read right at "
                                   "(0.74 of the 1440-line panel) gives no rock however its readings agree - at "
                                   "0.70 not given, at 0.80 given (got " +
                                       under.note() + "; " + over.note() + ")");
            }();
            // Independent evidence (twoVoices): the rock by label of one
            // look above - its rows' cuts are crops of the same pixels
            // read by one reader, one voice - is not given; on a second
            // look reading the same it is. Not where an earlier look
            // read the instability one numeral off (20.80 for 28.80:
            // its round numerals are in doubt), not where the second
            // look's instability reads a B (2B.80, the line reader's 6
            // or 8: no voice), and with the switch off on one look as
            // before (in a lambda of its own: its steadiers' frame is
            // freed after it)
            [&] {
                SCMiner::FiveSteadier once, two, doubt, bee, off;
                for (SCMiner::FiveSteadier* s : {&once, &two, &doubt, &bee, &off}) s->readByLabel(true);
                for (SCMiner::FiveSteadier* s : {&once, &two, &doubt, &bee}) s->twoVoices(true);
                const SCMiner::FiveLook first = byLabelOnly("18782", "18782", "+35%  28.80", ironLines);
                SCMiner::FiveLook flipped = byLabelOnly("18782", "18782", "+35%  20.80", ironLines);
                flipped.inst.lineText = "+35% 20.80";
                SCMiner::FiveLook withB = first;
                withB.inst.labelText = "+35%  2B.80";
                withB.inst.lineText = "+35% 2B.80";
                SCMiner::RockStats r, twoR, offR;
                const bool onceGiven = once.add(first, r);
                two.add(first, r);
                const bool twoGiven = two.add(first, twoR);
                doubt.add(flipped, r);
                doubt.add(first, r);
                const bool doubtGiven = doubt.add(first, r);
                bee.add(first, r);
                const bool beeGiven = bee.add(withB, r);
                const bool offGiven = off.add(first, offR);
                allPassed &= check(!onceGiven && once.note().find("one voice for the") != std::string::npos &&
                                       twoGiven && twoR.mass == 18782.0f && twoR.instability > 28.79f &&
                                       twoR.instability < 28.81f && !doubtGiven &&
                                       doubt.note().find("instability 20.80 too") != std::string::npos && !beeGiven &&
                                       bee.note().find("one voice for the instability") != std::string::npos && offGiven,
                                   "5.0 panel, independent evidence: a rock by label on one look (its rows' cuts one "
                                   "voice) is not given, on a second look reading the same it is; not after a look "
                                   "that read the instability one numeral off (20.80 for 28.80), not where the "
                                   "second look's instability is a B (2B.80), and with the switch off on one look as "
                                   "before (got " +
                                       once.note() + "; " + two.note() + "; " + doubt.note() + "; " + bee.note() + ")");
            }();
            // ...and a look kept unread (seen only by a look before's mass at
            // the right edge, FiveLook::edgeAgreed - light round 18) lends
            // the next clean look its second voice where its row reads the
            // same figure: given on that look; not where the kept look's
            // instability reads 20.80, nor where its mass was another
            [&] {
                SCMiner::FiveSteadier kept, other, otherMass;
                for (SCMiner::FiveSteadier* s : {&kept, &other, &otherMass}) {
                    s->readByLabel(true);
                    s->twoVoices(true);
                }
                const SCMiner::FiveLook first = byLabelOnly("18782", "18782", "+35%  28.80", ironLines);
                SCMiner::FiveLook off = byLabelOnly("18782", "18782", "+35%  20.80", ironLines);
                off.inst.lineText = "+35% 20.80";
                auto agreedOf = [](SCMiner::FiveLook l, const std::string& mass) {
                    l.byColourOnly = l.colourBelowBar = l.edgeAgreed = true;
                    l.edgeMass = mass;
                    return l;
                };
                SCMiner::RockStats keptR, r;
                const bool keptFirst = kept.add(agreedOf(first, "18782"), keptR);
                const bool keptGiven = kept.add(first, keptR);
                other.add(agreedOf(off, "18782"), r);
                const bool otherGiven = other.add(first, r);
                otherMass.add(agreedOf(first, "18783"), r);
                const bool otherMassGiven = otherMass.add(first, r);
                allPassed &= check(!keptFirst && keptGiven && keptR.mass == 18782.0f && keptR.instability > 28.79f &&
                                       keptR.instability < 28.81f && !otherGiven &&
                                       other.note().find("one voice for the instability") != std::string::npos &&
                                       !otherMassGiven && otherMass.note().find("one voice for the") != std::string::npos,
                                   "5.0 panel, a look kept unread (seen only by a look before's mass at the right "
                                   "edge) lends the next clean look its second voice: 18782 / 28.80 given on that "
                                   "look; not where the kept look's instability reads 20.80, nor where its mass was "
                                   "18783 (got " +
                                       kept.note() + "; " + other.note() + "; " + otherMass.note() + ")");
            }();
            // The composition read stays over a new start of the sums: the
            // rock above on a look whose list fits it, then - the laser's
            // modifier gone, the sums start again - on two looks whose list
            // reads a share wrong (68 per cent iron): the third look gives
            // the rock with the list read first, where read again it would
            // be held for the mass against the composition (in a lambda of
            // its own: its steadier's frame is freed after it)
            [&] {
                const SCMiner::FiveLook first = byLabelOnly("18782", "18782", "+35%  28.80", ironLines);
                SCMiner::FiveLook gone =
                    listed(first, {"23.28% IRON (ORE) 521", "44.92% IRON (ORE) 325", "31.78% INERT MATERIALS 0"});
                gone.inst.labelText = "28.80";
                gone.inst.lineText = "28.80";
                gone.instWords = 0;
                gone.instDelta = SCMiner::FiveFigure();
                SCMiner::FiveSteadier kept;
                kept.readByLabel(true);
                kept.twoVoices(true);
                SCMiner::RockStats r;
                kept.add(first, r);
                kept.add(gone, r);
                const bool given = kept.add(gone, r);
                allPassed &= check(given && r.mass == 18782.0f && std::abs(r.instability - 28.80f) < 1e-3f &&
                                       kept.note().find("inst modifier") != std::string::npos,
                                   "5.0 panel: the composition read stays over a new start of the sums (the modifier "
                                   "gone), the rock given with the list read before it (got " +
                                       kept.note() + ")");
            }();
            // The mass of a rock of ice and inert (density one, exactly)
            // against its volume to the rounding, not to 0.3 per cent: the
            // Golem's 5646 kg at 39.52 SCU read 5648 on one look by both
            // readers at the app's look times - held; 5646 fits, and so does
            // 5265 at 36.85 SCU whose shares add up to 99.98; an iron rock's
            // mass 0.2 per cent off still fits as before (in a lambda)
            [&] {
                const std::vector<std::pair<float, std::string>> iceList = {
                    {12.33f, "Ice"}, {47.58f, "Ice"}, {40.08f, "Inert"}};
                const std::vector<std::pair<float, std::string>> ice2 = {
                    {13.90f, "Ice"}, {51.39f, "Ice"}, {34.69f, "Inert"}};
                const std::vector<std::pair<float, std::string>> iron = {
                    {13.28f, "Iron"}, {44.92f, "Iron"}, {41.80f, "Inert"}};
                const float ironMass = 26.28f * 142.857f * (0.1328f * 7.87f + 0.4492f * 7.87f + 0.418f) * 1.002f;
                allPassed &= check(SCMiner::fiveMassFits(5646, 39.52f, iceList) == 1 &&
                                       SCMiner::fiveMassFits(5648, 39.52f, iceList) == 0 &&
                                       SCMiner::fiveMassFits(5265, 36.85f, ice2) == 1 &&
                                       SCMiner::fiveMassFits(ironMass, 26.28f, iron) == 1,
                                   "5.0 panel: a rock of ice and inert weighs its volume to the rounding - 5646 kg "
                                   "at 39.52 SCU fits, 5648 does not (0.04 per cent off), 5265 at 36.85 SCU with "
                                   "shares adding up to 99.98 fits; an iron rock 0.2 per cent off still fits");
            }();
            // Read by label (readByLabel): a figure the glyphs find on
            // no look - the Golem's instability on bright ice - from
            // its row where its label stands, read the same sure of
            // itself (0.95) on two looks; not with the switch off, not
            // on one look, not where the line is unsure (0.80). A mass
            // the sums leave open between 6 and 8 at its second place:
            // the row's 68, not 88, whose eight the sums rule out at
            // the first
            auto instByLabel = [&](const std::string& row, float mean) {
                SCMiner::FiveLook l = sure;
                l.inst = SCMiner::FiveFigure();
                l.inst.labelText = row;
                l.inst.labelMean = mean;
                l.inst.labelLeast = mean;
                return l;
            };
            auto massByLabel = [&](const std::string& row, float mean) {
                SCMiner::FiveLook l = look(0.95f, 0.60f, 0.88f, 0.90f);
                l.mass.labelText = row;
                l.mass.labelMean = mean;
                l.mass.labelLeast = mean;
                return l;
            };
            SCMiner::FiveSteadier labelOn, labelOff, labelOnce, labelUnsure, labelOpen, labelRuledOut;
            for (SCMiner::FiveSteadier* s : {&labelOn, &labelOnce, &labelUnsure, &labelOpen, &labelRuledOut})
                s->readByLabel(true);
            SCMiner::RockStats onR, offR, onceR, unsureR, openR, ruledR;
            const bool onGiven = twice(instByLabel("1.25", 0.95f), labelOn, onR);
            const bool offGiven = twice(instByLabel("1.25", 0.95f), labelOff, offR);
            const bool onceGiven = labelOnce.add(instByLabel("1.25", 0.95f), onceR);
            const bool unsureGiven = twice(instByLabel("1.25", 0.80f), labelUnsure, unsureR);
            const bool openGiven = twice(massByLabel("68", 0.95f), labelOpen, openR);
            const bool ruledGiven = twice(massByLabel("88", 0.95f), labelRuledOut, ruledR);
            allPassed &= check(onGiven && onR.mass == 68.0f && std::abs(onR.instability - 1.25f) < 1e-4f &&
                                   labelOn.note().find("by label i") != std::string::npos && !offGiven &&
                                   !onceGiven && !unsureGiven && openGiven && openR.mass == 68.0f && !ruledGiven,
                               "5.0 panel over several looks, read by label: a figure the glyphs find on no "
                               "look is taken from its row read the same sure of itself on two looks; not with "
                               "the switch off, on one look, unsure (0.80), nor off a glyph the sums rule out "
                               "(got " + labelOn.note() + "; " + labelOff.note() + "; " + labelOnce.note() + "; " +
                                   labelUnsure.note() + "; " + labelOpen.note() + "; " + labelRuledOut.note() + ")");
            // Two words before the resistance on every look (a speck
            // in front of it): the row's text by line tells the
            // modifier - none where nothing that could be part of one
            // stands before the figure, the one it reads; not where
            // numerals stand there ("425%22%" is +25% read badly)
            auto speckled = [&](const std::string& resRow) {
                SCMiner::FiveLook l = sure;
                l.resWords = 2;
                l.res.lineText = resRow;
                l.res.lineMean = 0.95f;
                l.res.lineLeast = 0.95f;
                return l;
            };
            SCMiner::FiveSteadier noneByLine, plusByLine, badlyByLine;
            SCMiner::RockStats noneRock, plusRock, badlyRock;
            const bool byNone = twice(speckled("* 22%"), noneByLine, noneRock);
            const bool byPlus = twice(speckled("+25% 22%"), plusByLine, plusRock);
            bool byBadly = false;
            for (int i = 0; i < 3; i++) byBadly = badlyByLine.add(speckled("425%22%"), badlyRock) || byBadly;
            allPassed &= check(byNone && noneRock.resistance == 22.0f && noneRock.resistanceDelta == 0.0f &&
                                   byPlus && plusRock.resistance == 22.0f && plusRock.resistanceDelta == 25.0f &&
                                   plusRock.resistanceAdjusted && !byBadly,
                               "5.0 panel over several looks: two words before the resistance on every look, "
                               "its row by line tells none or +25%, not 425%22% (got " + noneByLine.note() +
                                   "; " + plusByLine.note() + "; " + badlyByLine.note() + ")");
            // ...and the instability's row case by case: told where it
            // reads the modifier or nothing that could be part of one
            // before the figure; not where numerals or a sign stand
            // there, nor where its figure is not as long as the
            // glyphs' (the box began inside what stands in front, as
            // "26.72" of "428.72" on the bank)
            auto byInstRow = [&](const std::string& instRow, SCMiner::RockStats& r, std::string& note) {
                SCMiner::FiveLook l = sure;
                l.instWords = 2;
                l.inst.lineText = instRow;
                l.inst.lineMean = 0.95f;
                l.inst.lineLeast = 0.95f;
                SCMiner::FiveSteadier s;
                const bool given = twice(l, s, r);
                note += " " + s.note();
                return given;
            };
            SCMiner::RockStats minusRock, speckRock, otherRock;
            std::string rowNotes;
            const bool byMinus = byInstRow("-35% 1.25", minusRock, rowNotes);
            const bool bySpeck = byInstRow("~1.25", speckRock, rowNotes);
            const bool byDigits = byInstRow("35% 1.25", otherRock, rowNotes);
            const bool bySign = byInstRow("- 1.25", otherRock, rowNotes);
            const bool byLonger = byInstRow("11.25", otherRock, rowNotes);
            allPassed &= check(byMinus && minusRock.instabilityDelta == -35.0f && bySpeck &&
                                   speckRock.instabilityDelta == 0.0f && !byDigits && !bySign && !byLonger,
                               "5.0 panel over several looks: two words before the instability, its row by "
                               "line tells -35% 1.25 and ~1.25, not 35% 1.25, - 1.25 or 11.25 (got" + rowNotes +
                                   ")");
            // A modifier whose glyphs' least sure place matches under
            // the bar (0.75) is settled where the row's text by line
            // reads it as the sums do on two looks; not where it reads
            // another
            auto withModifier = [&](const std::string& resRow) {
                SCMiner::FiveLook l = sure;
                l.resWords = 1;
                l.resDelta = figure("+25%", {place("+-", {0.75f, 0.30f}, 1.0f), place("27", {0.75f, 0.40f}, 1.0f),
                                             place("56", {0.75f, 0.40f}, 1.0f), place("%", {0.95f}, 0.0f)});
                l.res.lineText = resRow;
                l.res.lineMean = 0.95f;
                l.res.lineLeast = 0.95f;
                return l;
            };
            SCMiner::FiveSteadier modAgrees, modOther;
            SCMiner::RockStats modRock, otherModRock;
            const bool byModAgrees = twice(withModifier("+25% 22%"), modAgrees, modRock);
            const bool byModOther = twice(withModifier("+26% 22%"), modOther, otherModRock);
            allPassed &= check(byModAgrees && modRock.resistanceDelta == 25.0f && !byModOther,
                               "5.0 panel over several looks: a modifier its glyphs match at 0.75, the row "
                               "by line reading +25% as they do on two looks, settles; not where it reads "
                               "+26% (got " + modAgrees.note() + "; " + modOther.note() + ")");
            // ...and where the row drops the sign ("25% 22%"), the
            // numerals by line and the sign by the glyphs: +25% for
            // the resistance, -35% for the instability ("35%1.25");
            // not where the numerals differ ("26% 22%")
            auto withMinus = [&](const std::string& instRow) {
                SCMiner::FiveLook l = sure;
                l.instWords = 1;
                l.instDelta = figure("-35%", {place("+-", {0.30f, 0.75f}, 1.0f), place("37", {0.75f, 0.40f}, 1.0f),
                                              place("56", {0.75f, 0.40f}, 1.0f), place("%", {0.95f}, 0.0f)});
                l.inst.lineText = instRow;
                l.inst.lineMean = 0.95f;
                l.inst.lineLeast = 0.95f;
                return l;
            };
            SCMiner::FiveSteadier plusUnsigned, minusUnsigned, otherUnsigned;
            SCMiner::RockStats plusUnsignedRock, minusUnsignedRock, otherUnsignedRock;
            const bool byPlusUnsigned = twice(withModifier("25% 22%"), plusUnsigned, plusUnsignedRock);
            const bool byMinusUnsigned = twice(withMinus("35%1.25"), minusUnsigned, minusUnsignedRock);
            const bool byOtherUnsigned = twice(withModifier("26% 22%"), otherUnsigned, otherUnsignedRock);
            allPassed &= check(byPlusUnsigned && plusUnsignedRock.resistanceDelta == 25.0f && byMinusUnsigned &&
                                   minusUnsignedRock.instabilityDelta == -35.0f && !byOtherUnsigned,
                               "5.0 panel over several looks: a row that drops the modifier's sign gives its "
                               "numerals, the glyphs the sign: 25% 22% settles +25%, 35%1.25 -35%; 26% 22% "
                               "not (got " + plusUnsigned.note() + "; " + minusUnsigned.note() + "; " +
                                   otherUnsigned.note() + ")");
            // A modifier the panel changes within the rock: settled
            // -34% (its glyphs clear on two looks), a look whose own
            // glyphs read -35% too faintly to start the sums again,
            // its row by line -35% as well, gives -35%; a look with
            // no modifier glyphs of its own, its row -34% behind a
            // speck, gives -34% again
            auto changing = [&](const std::string& text, float four, float five, int words,
                                const std::string& instRow) {
                SCMiner::FiveLook l = sure;
                l.instWords = words;
                if (words == 1)
                    l.instDelta = figure(text, {place("+-", {0.30f, 0.95f}, 1.0f), place("37", {0.95f, 0.30f}, 1.0f),
                                                place("45", {four, five}, 1.0f), place("%", {0.95f}, 0.0f)});
                l.inst.lineText = instRow;
                l.inst.lineMean = 0.95f;
                l.inst.lineLeast = 0.95f;
                return l;
            };
            SCMiner::FiveSteadier flipping;
            SCMiner::RockStats before, changed, back;
            flipping.add(changing("-34%", 0.95f, 0.20f, 1, "-34% 1.25"), before);
            const bool settledBefore34 = flipping.add(changing("-34%", 0.95f, 0.20f, 1, "-34% 1.25"), before);
            const bool onChanged = flipping.add(changing("-35%", 0.80f, 0.85f, 1, "-35% 1.25"), changed);
            const std::string changedNote = flipping.note();
            const bool onBack = flipping.add(changing("", 0, 0, 2, "-34% . 1.25"), back);
            allPassed &= check(settledBefore34 && before.instabilityDelta == -34.0f && onChanged &&
                                   changed.instabilityDelta == -35.0f && onBack &&
                                   back.instabilityDelta == -34.0f,
                               "5.0 panel over several looks: a modifier the panel changes within the rock "
                               "follows the newest look its glyphs and its row agree on: -34%, -35%, -34% "
                               "(got " + changedNote + "; " + flipping.note() + ")");
        }
    }
    // A 5.0 panel whose labels stand sure and that gave no rock is looked at
    // again at once (fivePanelWaits): the game's zeros, or a rock held for
    // its agreeing look - not a given rock, a false column, a 4.10 panel
    [&] {
        SCMiner::ScanPanel bare;
        bare.labelGlyph = SCMiner::FIVE_PANEL;
        bare.labels = cv::Point(3110, 690);
        bare.confidence = 0.94;
        SCMiner::ScanPanel given = bare, falseColumn = bare, older = bare, none = bare;
        given.found = true;
        falseColumn.confidence = 0.6;
        older.labelGlyph = 'M';
        none.labels = cv::Point(-1, -1);
        allPassed &= check(SCMiner::fivePanelWaits(bare) && !SCMiner::fivePanelWaits(given) &&
                               !SCMiner::fivePanelWaits(falseColumn) && !SCMiner::fivePanelWaits(older) &&
                               !SCMiner::fivePanelWaits(none),
                           "5.0 panel: labels sure and no rock given - looked at again at once; not a given rock, "
                           "a column at 0.6, a 4.10 panel, no labels");
    }();
    // A look at a rock the 5.0 steadier holds whose panel it saw weakly (its
    // labels dropped) or with its column under the sure bar is looked at again
    // at once too while no rock is on view (fiveHeldLookAgain, reader round
    // 22) - not where no rock is held, where a rock is on view (its eight
    // misses keep their pace), where the look gave it, where the 5.0 reader
    // saw no panel, nor on a 4.10 panel; fivePanelWaits left both looks waiting
    [&] {
        SCMiner::ScanPanel weak;
        weak.labelGlyph = SCMiner::FIVE_PANEL;
        weak.labels = cv::Point(-1, -1);
        weak.confidence = 0.62;
        SCMiner::FiveLook seen;
        seen.seen = true;
        seen.colourBelowBar = true;
        SCMiner::ScanPanel under = weak, given = weak, older = weak;
        under.labels = cv::Point(3110, 690);
        under.confidence = 0.78;
        given.found = true;
        older.labelGlyph = 'M';
        const SCMiner::FiveLook none;
        const bool again =
            SCMiner::fiveHeldLookAgain(weak, seen, true, false) && SCMiner::fiveHeldLookAgain(under, seen, true, false);
        const bool onView =
            !SCMiner::fiveHeldLookAgain(weak, seen, true, true) && !SCMiner::fiveHeldLookAgain(under, seen, true, true);
        const bool notElse = !SCMiner::fiveHeldLookAgain(weak, seen, false, false) &&
                             !SCMiner::fiveHeldLookAgain(given, seen, true, false) &&
                             !SCMiner::fiveHeldLookAgain(weak, none, true, false) &&
                             !SCMiner::fiveHeldLookAgain(older, seen, true, false);
        const bool waitedBefore = !SCMiner::fivePanelWaits(weak) && !SCMiner::fivePanelWaits(under);
        allPassed &= check(again && onView && notElse && waitedBefore,
                           "5.0 panel: a held rock's look that saw its panel weakly or under the sure bar - looked at "
                           "again at once while no rock is on view; not with a rock on view, without a held rock, a "
                           "given rock, no 5.0 panel, a 4.10 panel (again " + std::to_string(again) + ", on view " +
                               std::to_string(onView) + ", not else " + std::to_string(notElse) + ", waited before " +
                               std::to_string(waitedBefore) + ")");
    }();
    // Past the view's eighth miss a look the 5.0 reader saw the panel on - its
    // labels dropped, a miss of the view - leaves the steadier what it summed
    // (fiveKeptOverMiss, reader round 22b); the eighth miss clears it whatever
    // the look, a look without any panel after it too, so does one on a 4.10
    // panel, and a look that read a rock starts the count again. The looks as
    // the app takes them: RockViewHold, and rockGone's gone() on each miss
    // from the eighth.
    [&] {
        SCMiner::ScanPanel none, weak;
        weak.labelGlyph = SCMiner::FIVE_PANEL;
        weak.confidence = 0.62;
        SCMiner::ScanPanel older = weak;
        older.labelGlyph = 'M';
        SCMiner::FiveLook unseen, seen;
        seen.seen = true;
        seen.colourBelowBar = true;
        SCMiner::RockViewHold hold;
        // each look a miss of the view: '.' the view stays, 'c' the steadier
        // cleared with the view going back, 'k' kept over it
        auto miss = [&](const SCMiner::ScanPanel& panel, const SCMiner::FiveLook& look) {
            if (!hold.missed()) return '.';
            const bool kept = SCMiner::fiveKeptOverMiss(panel, look, hold.misses());
            hold.gone();
            return kept ? 'k' : 'c';
        };
        std::string got;
        for (int i = 0; i < 10; i++) got += miss(weak, seen);
        got += miss(none, unseen);
        got += miss(weak, seen);
        got += miss(older, seen);
        got += miss(weak, seen);
        hold.read();
        for (int i = 0; i < 9; i++) got += miss(weak, seen);
        got += miss(none, unseen);
        const std::string want = ".......ckkckck.......ckc";
        allPassed &= check(got == want,
                           "5.0 panel: past the view's eighth miss a weak look keeps the steadier's sums; the eighth "
                           "clears them whatever the look, a look without any panel and one on a 4.10 panel after it "
                           "too, a rock read starts the count again (got " + got + ", want " + want + ")");
    }();
    // ...and the look counts there as the 5.0 steadier took it
    // (fiveKeptOverMiss with the steadier, reader round 22b): a look the
    // reader saw the panel on that the steadier took as no look - by the
    // learned finder and not read, seen by a look before's mass only - clears
    // its sums as a look without any panel would. The looks as the app takes
    // them: the steadier first, then the view's miss.
    [&] {
        SCMiner::ScanPanel weak;
        weak.labelGlyph = SCMiner::FIVE_PANEL;
        weak.confidence = 0.62;
        SCMiner::FiveLook byColour, byModel, byEdge;
        byColour.seen = byModel.seen = byEdge.seen = true;
        byColour.colourBelowBar = byModel.colourBelowBar = true;
        byModel.byModel = true;
        byEdge.edgeAgreed = true;
        SCMiner::FiveSteadier five;
        SCMiner::RockViewHold hold;
        // '.' the view stays, 'c' the steadier cleared, 'k' kept over the miss
        auto miss = [&](const SCMiner::FiveLook& look) {
            SCMiner::RockStats unused;
            five.add(look, unused);
            if (!hold.missed()) return '.';
            const bool kept = SCMiner::fiveKeptOverMiss(weak, five, hold.misses());
            hold.gone();
            return kept ? 'k' : 'c';
        };
        std::string got;
        for (int i = 0; i < 9; i++) got += miss(byColour);
        got += miss(byModel);
        got += miss(byColour);
        got += miss(byEdge);
        got += miss(byColour);
        const std::string want = ".......ckckck";
        allPassed &= check(got == want,
                           "5.0 panel: past the view's eighth miss a look the steadier took as no look (the learned "
                           "finder's unread, one seen by a look before's mass only) clears its sums as one without a "
                           "panel; a weak look it took keeps them (got " + got + ", want " + want + ")");
    }();
    // ...but such a look keeps them where they hold no two line readings of
    // a figure one numeral apart (fiveKeptOverMissAgreeing, reader round 23):
    // past the eighth miss the learned finder's unread look and one seen by
    // a look before's mass only keep the sums of a rock read alike (429 kg,
    // 0 %, -35 % 8.39, by label), and clear sums that read its instability
    // 8.99 on one look and 8.39 on the next; a look the steadier took keeps
    // them all the same, the eighth miss and a look without any panel clear
    [&] {
        SCMiner::ScanPanel none, weak;
        weak.labelGlyph = SCMiner::FIVE_PANEL;
        weak.confidence = 0.62;
        auto byLabels = [](const std::string& inst) {
            SCMiner::FiveLook l;
            l.seen = true;
            l.toneMapped = true;
            l.scale = 1.0;
            auto row = [](SCMiner::FiveFigure& f, const std::string& text) {
                f.labelText = text;
                f.labelMean = 0.95f;
                f.labelLeast = 0.80f;
            };
            row(l.mass, "429");
            row(l.res, "0%");
            row(l.inst, inst);
            row(l.volume, "18.51 SCU");
            return l;
        };
        SCMiner::FiveLook byColour, byModel, byEdge;
        byColour.seen = byModel.seen = byEdge.seen = true;
        byColour.colourBelowBar = byModel.colourBelowBar = true;
        byModel.byModel = true;
        byEdge.edgeAgreed = true;
        SCMiner::FiveSteadier alike, apart;
        for (SCMiner::FiveSteadier* s : {&alike, &apart}) {
            s->readByLabel(true);
            s->twoVoices(true);
        }
        SCMiner::RockStats unused;
        alike.add(byLabels("-35% 8.39"), unused);
        apart.add(byLabels("-35% 8.99"), unused);
        apart.add(byLabels("-35% 8.39"), unused);
        // the steadier first, then the view's miss: 'k' kept over it, 'c' cleared
        auto at = [&](SCMiner::FiveSteadier& five, const SCMiner::ScanPanel& panel, const SCMiner::FiveLook& look,
                      int misses) {
            SCMiner::RockStats r;
            five.add(look, r);
            return SCMiner::fiveKeptOverMissAgreeing(panel, five, misses) ? 'k' : 'c';
        };
        std::string got;
        got += at(alike, weak, byModel, 9);
        got += at(alike, weak, byEdge, 10);
        got += at(alike, weak, byModel, 8);
        got += at(alike, none, SCMiner::FiveLook(), 11);
        got += at(apart, weak, byModel, 9);
        got += at(apart, weak, byEdge, 10);
        got += at(apart, weak, byColour, 11);
        const std::string want = "kkcccck";
        allPassed &= check(got == want,
                           "5.0 panel: past the view's eighth miss a look the steadier took as no look keeps sums read "
                           "alike, and clears sums with two line readings of a figure one numeral apart; a look it "
                           "took keeps them, the eighth miss and a look without any panel clear (got " + got +
                               ", want " + want + ")");
    }();
    // The glance at a 5.0 panel's last place (glanceAtFiveSpot): on the
    // app's picture of a Torite rock it finds the label column where the
    // full look kept the spot, at the column's own score; a black screen
    // there gives nothing to look at
    [&] {
        const cv::Mat cut = testPicture("scanpanel/panel5_torite.png", L"SELFTEST_FIVE_TORITE");
        if (cut.empty()) {
            allPassed &= check(false, "5.0 glance: the Torite picture is there");
            return;
        }
        const PanelSwitches keep;
        SCMiner::setPanelToneMapped(true);
        const cv::Mat frame = onBlackScreen(cut, 3001, 596);
        SCMiner::ScanPanel seen;
        SCMiner::readPanelFive(frame, seen, nullptr);
        const SCMiner::FiveSpot spot = SCMiner::fiveSpotOf(seen);
        const cv::Rect window = SCMiner::fiveGlanceWindow(spot, frame.size());
        const double there = window.area() > 0 ? SCMiner::glanceAtFiveSpot(spot, frame(window), frame.rows) : -1;
        const cv::Mat black = cv::Mat::zeros(frame.size(), frame.type());
        const double none = window.area() > 0 ? SCMiner::glanceAtFiveSpot(spot, black(window), frame.rows) : 1;
        allPassed &= check(spot.known && there >= SCMiner::FIVE_GLANCE_BAR && none < 0.5,
                           "5.0 glance at the panel's last place: the Torite picture's column " + std::to_string(there) +
                               " (look " + std::to_string(seen.confidence) + "), a black screen " + std::to_string(none));
    }();
    // A panel that stood sure on the last look is looked for there first
    // (inkAtLastColumn): the Torite picture read twice gives the same
    // column and figures, the second time from the part of the frame its
    // panel stands in
    [&] {
        const cv::Mat cut = testPicture("scanpanel/panel5_torite.png", L"SELFTEST_FIVE_TORITE");
        if (cut.empty()) {
            allPassed &= check(false, "5.0 panel looked for where it stood: the Torite picture is there");
            return;
        }
        const PanelSwitches keep;
        SCMiner::setPanelToneMapped(true);
        const cv::Mat frame = onBlackScreen(cut, 3001, 596);
        SCMiner::ScanPanel none, first, second;
        SCMiner::FiveLook firstLook, secondLook;
        SCMiner::readPanelFive(cv::Mat::zeros(frame.size(), frame.type()), none, nullptr);
        // (the last sure place moved off first, by the picture 500 pixels
        // to the right: it is kept over looks that find none)
        SCMiner::readPanelFive(onBlackScreen(cut, 3501, 596), none, nullptr);
        SCMiner::readPanelFive(frame, first, nullptr, &firstLook);
        SCMiner::readPanelFive(frame, second, nullptr, &secondLook);
        const std::string firstNote = first.note, secondNote = second.note;
        const std::string marker = " where it stood";
        const size_t at = secondNote.find(marker);
        const bool same = at != std::string::npos && firstNote.find(marker) == std::string::npos &&
                          secondNote.substr(0, at) + secondNote.substr(at + marker.size()) == firstNote &&
                          SCMiner::fiveLookJson(firstLook) == SCMiner::fiveLookJson(secondLook);
        allPassed &= check(first.labels.x >= 0 && same,
                           "5.0 panel looked for where it stood on the last look: the same column and figures (got " +
                               firstNote.substr(0, 60) + " | " + secondNote.substr(0, 75) + ")");
    }();
    // ...and where it last stood sure, after looks that found no panel or
    // none sure: the Torite picture, a black screen, the picture blurred
    // (its column under 0.85), the picture again - read where it stood, the
    // same column and figures as on its own
    [&] {
        const cv::Mat cut = testPicture("scanpanel/panel5_torite.png", L"SELFTEST_FIVE_TORITE");
        if (cut.empty()) {
            allPassed &= check(false, "5.0 panel looked for where it last stood sure: the Torite picture is there");
            return;
        }
        const PanelSwitches keep;
        SCMiner::setPanelToneMapped(true);
        const cv::Mat frame = onBlackScreen(cut, 3001, 596);
        const cv::Mat black = cv::Mat::zeros(frame.size(), frame.type());
        cv::Mat soft;
        cv::GaussianBlur(cut, soft, cv::Size(0, 0), 2.0);
        const cv::Mat blurred = onBlackScreen(soft, 3001, 596);
        SCMiner::ScanPanel none, alone, unsure, after;
        SCMiner::FiveLook aloneLook, afterLook;
        SCMiner::readPanelFive(black, none, nullptr);
        // (the last sure place moved off first, as above)
        SCMiner::readPanelFive(onBlackScreen(cut, 3501, 596), none, nullptr);
        SCMiner::readPanelFive(frame, alone, nullptr, &aloneLook);
        SCMiner::readPanelFive(black, none, nullptr);
        SCMiner::readPanelFive(blurred, unsure, nullptr);
        SCMiner::readPanelFive(frame, after, nullptr, &afterLook);
        const std::string marker = " where it stood";
        const size_t at = after.note.find(marker);
        const bool same = at != std::string::npos && alone.note.find(marker) == std::string::npos &&
                          after.note.substr(0, at) + after.note.substr(at + marker.size()) == alone.note &&
                          SCMiner::fiveLookJson(aloneLook) == SCMiner::fiveLookJson(afterLook);
        double unsureColumn = -1;
        std::sscanf(unsure.note.c_str(), "five: column %lf", &unsureColumn);
        allPassed &= check(unsureColumn >= 0.5 && unsureColumn < 0.85 && same,
                           "5.0 panel looked for where it last stood sure, after a look with no panel and one not "
                           "sure (" + std::to_string(unsureColumn) + "): the same column and figures (got " +
                               alone.note.substr(0, 60) + " | " + after.note.substr(0, 75) + ")");
    }();
    // The label column found in the labels' own colour where the brightness
    // ink finds none sure (columnByColour): the Hyun's panel (blue-violet
    // labels) over made-up sunlit orange pebbles as bright as its strokes and
    // as large, by the lettering's share of the light. Where no column stood
    // sure nearby the ink's column stays under 0.85; where the dark panel
    // stood sure the look before, the colour finds it there. The same
    // pictures hue-turned by 120 degrees (a HUD of another colour on ground
    // of another colour); and over pebbles of the labels' own colour no
    // column by colour, nothing taken elsewhere.
    [&] {
        const cv::Mat cut = testPicture("scanpanel/panel5_hyun_ground.png", L"SELFTEST_FIVE_HYUN");
        if (cut.empty()) {
            allPassed &= check(false, "5.0 panel found by the labels' colour: the Hyun picture is there");
            return;
        }
        const PanelSwitches keep;
        SCMiner::setPanelToneMapped(true);
        auto percentile = [](std::vector<uchar> v, double q) {
            const size_t i = (std::min)(v.size() - 1, (size_t)std::floor(q * (double)(v.size() - 1)));
            std::nth_element(v.begin(), v.begin() + (std::ptrdiff_t)i, v.end());
            return (double)v[i];
        };
        // the cut's lettering over pebbles (one at a time from one seed, each
        // draw in its own statement so every compiler draws the same)
        auto overPebbles = [&](const cv::Mat& c, const cv::Scalar& pebble, int count = 2200, double strength = 1.0) {
            cv::Mat ground(c.size(), CV_8UC3, pebble * 0.6);
            cv::RNG rng(9);
            for (int i = 0; i < count; i++) {
                const int x = rng.uniform(0, c.cols);
                const int y = rng.uniform(0, c.rows);
                const int w = rng.uniform(1, 5);
                const int h = rng.uniform(1, 4);
                const double angle = rng.uniform(0.0, 180.0);
                const double k = rng.uniform(0.5, 1.0);
                cv::ellipse(ground, cv::Point(x, y), cv::Size(w, h), angle, 0, 360, pebble * k, cv::FILLED, cv::LINE_AA);
            }
            std::vector<cv::Mat> planes;
            cv::split(c, planes);
            const cv::Mat high = cv::max(cv::max(planes[0], planes[1]), planes[2]);
            const std::vector<uchar> all(high.begin<uchar>(), high.end<uchar>());
            const double from = percentile(all, 0.5), to = percentile(all, 0.995);
            cv::Mat out(c.size(), CV_8UC3);
            for (int y = 0; y < c.rows; y++) {
                for (int x = 0; x < c.cols; x++) {
                    const double a = strength *
                        (std::min)(1.0, (std::max)(0.0, (high.at<uchar>(y, x) - from) / (std::max)(1.0, to - from)));
                    const cv::Vec3b p = c.at<cv::Vec3b>(y, x), q = ground.at<cv::Vec3b>(y, x);
                    for (int j = 0; j < 3; j++) out.at<cv::Vec3b>(y, x)[j] = cv::saturate_cast<uchar>(a * p[j] + (1 - a) * q[j]);
                }
            }
            return out;
        };
        auto hueTurned = [](const cv::Mat& c) {
            cv::Mat hsv, out;
            cv::cvtColor(c, hsv, cv::COLOR_BGR2HSV_FULL);
            for (int y = 0; y < hsv.rows; y++)
                for (int x = 0; x < hsv.cols; x++) hsv.at<cv::Vec3b>(y, x)[0] = (uchar)((hsv.at<cv::Vec3b>(y, x)[0] + 85) % 256);
            cv::cvtColor(hsv, out, cv::COLOR_HSV2BGR_FULL);
            return out;
        };
        const cv::Mat black = cv::Mat::zeros(cv::Size(5120, 1440), CV_8UC3);
        const cv::Scalar orange(130, 196, 246), labelsOwn(244, 176, 133);
        // dark: the panel as it is; bright: over pebbles. The last sure place
        // moved off first (the picture 500 pixels to the right), then the
        // bright picture where no column stood, the dark one, the bright one
        struct Seen {
            SCMiner::ScanPanel alone, dark, bright;
        };
        auto sequence = [&](const cv::Mat& dark, const cv::Mat& bright) {
            Seen seen;
            SCMiner::ScanPanel none;
            SCMiner::readPanelFive(black, none, nullptr);
            SCMiner::readPanelFive(onBlackScreen(dark, 3501, 596), none, nullptr);
            SCMiner::readPanelFive(onBlackScreen(bright, 2601, 596), seen.alone, nullptr);
            SCMiner::readPanelFive(onBlackScreen(dark, 3001, 596), seen.dark, nullptr);
            SCMiner::readPanelFive(onBlackScreen(bright, 3001, 596), seen.bright, nullptr);
            return seen;
        };
        auto columnOf = [](const SCMiner::ScanPanel& p) {
            double c = -1;
            std::sscanf(p.note.c_str(), "five: column %lf", &c);
            return c;
        };
        auto byColour = [](const SCMiner::ScanPanel& p) { return p.note.find(" by colour") != std::string::npos; };
        auto foundByColour = [&](const Seen& s) {
            return columnOf(s.alone) < 0.85 && !byColour(s.alone) && s.dark.confidence >= 0.85 && !byColour(s.dark) &&
                   byColour(s.bright) && s.bright.confidence >= 0.85 && std::abs(s.bright.labels.x - s.dark.labels.x) <= 2 &&
                   std::abs(s.bright.labels.y - s.dark.labels.y) <= 2;
        };
        auto told = [&](const Seen& s) {
            return "(alone " + std::to_string(columnOf(s.alone)) + (byColour(s.alone) ? " by colour" : "") + ", dark " +
                   s.dark.note.substr(0, 40) + ", bright " + s.bright.note.substr(0, 50) + ")";
        };
        const Seen orangeSeen = sequence(cut, overPebbles(cut, orange));
        allPassed &= check(foundByColour(orangeSeen),
                           "5.0 panel on bright orange pebbles: no sure column in the ink, found by the labels' colour "
                           "where the dark panel stood " + told(orangeSeen));
        const Seen turnedSeen = sequence(hueTurned(cut), hueTurned(overPebbles(cut, orange)));
        allPassed &= check(foundByColour(turnedSeen),
                           "5.0 panel on bright pebbles, both hue-turned by 120 degrees (a HUD of another colour): found "
                           "by its own colour " + told(turnedSeen));
        // ...and from 0.65 on (light round 12): the lettering at 65 % of its
        // light over the pebbles, the colour's column under the sure bar
        // (0.80) - found there by colour all the same, where the dark panel
        // stood
        const Seen denseSeen = sequence(cut, overPebbles(cut, orange, 2200, 0.65));
        const double denseColumn = columnOf(denseSeen.bright);
        int denseX = -1, denseY = -1;
        {
            double score = 0;
            std::sscanf(denseSeen.bright.note.c_str(), "five: column %lf at %d,%d", &score, &denseX, &denseY);
        }
        allPassed &= check(!byColour(denseSeen.alone) && denseSeen.dark.confidence >= 0.85 &&
                               byColour(denseSeen.bright) && denseColumn >= 0.65 && denseColumn < 0.85 &&
                               std::abs(denseX - denseSeen.dark.labels.x) <= 2 &&
                               std::abs(denseY - denseSeen.dark.labels.y) <= 2,
                           "5.0 panel, fainter lettering on bright pebbles: the colour's column under the sure bar, "
                           "from 0.65 on, found by the labels' colour where the dark panel stood " + told(denseSeen));
        // ...but not over the ink's own column where that stands at the bar
        // (light round 12: on the Golem's 224632 the colour's column replaced
        // the ink's on looks read before): the lettering at 70 % of its light,
        // the ink's column at the bar, the colour's under the sure bar - the
        // ink's is kept
        const Seen inkSeen = sequence(cut, overPebbles(cut, orange, 2200, 0.70));
        allPassed &= check(columnOf(inkSeen.alone) >= 0.5 && columnOf(inkSeen.alone) < 0.85 && !byColour(inkSeen.bright) &&
                               columnOf(inkSeen.bright) >= 0.5 && columnOf(inkSeen.bright) < 0.85,
                           "5.0 panel, lettering at 70 % on bright pebbles: where the ink's own column stands at the "
                           "bar, the colour's under the sure bar is not taken over it " + told(inkSeen));
        // ...where it stands at the bar elsewhere (light round 12, 145519: the
        // list's rows, the HUD's top), the colour's is taken at the panel's
        // place: the lettering at 65 % where the dark panel stood, a copy at
        // 75 % (its ink's column at the bar) elsewhere on the screen
        {
            SCMiner::ScanPanel none, dark, elsewhere;
            SCMiner::readPanelFive(onBlackScreen(cut, 3501, 596), none, nullptr);
            SCMiner::readPanelFive(onBlackScreen(cut, 3001, 596), dark, nullptr);
            cv::Mat both;
            cv::max(onBlackScreen(overPebbles(cut, orange, 2200, 0.65), 3001, 596),
                    onBlackScreen(overPebbles(cut, orange, 2200, 0.75), 2601, 596), both);
            SCMiner::readPanelFive(both, elsewhere, nullptr);
            double score = 0;
            int x = -1, y = -1;
            std::sscanf(elsewhere.note.c_str(), "five: column %lf at %d,%d", &score, &x, &y);
            allPassed &= check(dark.confidence >= 0.85 && byColour(elsewhere) && score >= 0.65 && score < 0.85 &&
                                   std::abs(x - dark.labels.x) <= 2 && std::abs(y - dark.labels.y) <= 2,
                               "5.0 panel, lettering at 65 % on bright pebbles and a copy at 75 % elsewhere: where the "
                               "ink's own column stands at the bar elsewhere, the colour's under the sure bar is taken "
                               "where the dark panel stood (got " + elsewhere.note.substr(0, 90) + ")");
        }
        // ...and the ink's column stands at the colour's place whatever the two
        // sizes (light round 13, the gate's snapshot 134221_14 in JPEG at 95:
        // the ink's 1 px from the colour's, 0.887 against 0.914 - the look keeps
        // the ink's column, clean, where round 12's 0.02 made it one by colour);
        // 10 px away (the gate's bold 151815_43) or 90 / 200 px (145519's list
        // rows) it stands elsewhere; on 1080 lines 4 px is at the place, 6 not
        {
            const SCMiner::FiveSpot ink{true, {3079, 697}, 0.887}, colour{true, {3078, 696}, 0.914};
            const SCMiner::FiveSpot tenAway{true, {3012, 668}, 0.887}, tenColour{true, {3022, 668}, 0.873};
            const SCMiner::FiveSpot listRows{true, {3168, 896}, 0.78};
            const SCMiner::FiveSpot small{true, {2309, 523}, 0.665}, fourOff{true, {2313, 527}, 0.686},
                sixOff{true, {2315, 523}, 0.665};
            allPassed &= check(SCMiner::fiveInkAtColourPlace(ink, colour, 1.0) &&
                                   !SCMiner::fiveInkAtColourPlace(tenAway, tenColour, 1.0) &&
                                   !SCMiner::fiveInkAtColourPlace(listRows, colour, 1.0) &&
                                   SCMiner::fiveInkAtColourPlace(fourOff, small, 0.75) &&
                                   !SCMiner::fiveInkAtColourPlace(sixOff, small, 0.75),
                               "5.0 panel, the ink's own column at the colour's place whatever the sizes: 1 px from "
                               "it at 0.887 against 0.914 the look keeps the ink's (clean); 10 px or 90 / 200 px away "
                               "it stands elsewhere; on 1080 lines 4 px at the place, 6 px not");
        }
        // ...and the MASS row read by line at the right edge, the line not sure
        // of it, is the panel where a look before read the same mass there
        // sure (light round 18, 145519's 688 kg rock: '688' at 0.89 one look
        // after '688' sure, the column 29 px and 0.031 of the size apart)
        {
            const SCMiner::FiveSpot before{true, {3147, 732}, 1.020}, now{true, {3118, 706}, 0.989};
            const SCMiner::FiveSpot below{true, {3147, 832}, 1.020}, smaller{true, {3147, 732}, 0.900};
            allPassed &= check(SCMiner::fiveEdgeAgreed("688", now, "688", before, 1, 1.0) &&
                                   SCMiner::fiveEdgeAgreed(" 688 ", now, "688", before, 3, 1.0) &&
                                   !SCMiner::fiveEdgeAgreed("588", now, "688", before, 1, 1.0) &&
                                   !SCMiner::fiveEdgeAgreed("0.00", now, "0.00", before, 1, 1.0) &&
                                   !SCMiner::fiveEdgeAgreed("688", now, "688", before, 4, 1.0) &&
                                   !SCMiner::fiveEdgeAgreed("688", now, "688", before, 0, 1.0) &&
                                   !SCMiner::fiveEdgeAgreed("688", now, "688", below, 1, 1.0) &&
                                   !SCMiner::fiveEdgeAgreed("688", now, "688", smaller, 1, 1.0) &&
                                   !SCMiner::fiveEdgeAgreed("688", now, "688", SCMiner::FiveSpot(), 1, 1.0) &&
                                   !SCMiner::fiveEdgeAgreed("688", now, "", before, 1, 1.0),
                               "5.0 panel, the MASS row by line at the right edge, the line not sure of it (688 at "
                               "0.89): the panel where a look before (3 at most, its column within 40 px and 0.08 of "
                               "the size) read the same mass there sure; not for 588, no whole mass, a 4th look, "
                               "another place or size, or no look before");
        }
        const Seen ownSeen = sequence(cut, overPebbles(cut, labelsOwn));
        const bool nothingElse = ownSeen.bright.confidence < 0.85 ||
                                 (std::abs(ownSeen.bright.labels.x - ownSeen.dark.labels.x) <= 2 &&
                                  std::abs(ownSeen.bright.labels.y - ownSeen.dark.labels.y) <= 2);
        allPassed &= check(ownSeen.dark.confidence >= 0.85 && !byColour(ownSeen.bright) && nothingElse,
                           "5.0 panel over pebbles of the labels' own colour: no column by colour, nothing taken "
                           "elsewhere " + told(ownSeen));
    }();
    // The 5.0 panel's learned finder (resources/panel_finder.onnx, panel
    // model rounds 1-2): his Prospector's panel over sunlit sand (2 December
    // 2026, 145519, 07_377: 377 kg, +24% 1%, -35% 0.53), cut to the panel
    // alone and set on a screen of its own mean colour, where neither the ink
    // nor the labels' colour stands sure
    [&] {
        const cv::Mat cut = testPicture("scanpanel/panel5_prospector_sand.png", L"SELFTEST_FIVE_PROSPECTOR_SAND");
        SCMiner::TextLineReader lines;
        const bool linesReady = lines.loadEmbedded(SCMiner::TextLineReader::Model::Five);
        if (cut.empty() || !linesReady) {
            allPassed &= check(false, "5.0 panel's learned finder: the picture on sand and the line reader are there");
            return;
        }
        const PanelSwitches keep;
        SCMiner::setPanelToneMapped(true);
        const cv::Scalar sand = cv::mean(cut);
        auto onSand = [&](const cv::Mat& c) {
            cv::Mat screen(cv::Size(5120, 1440), CV_8UC3, sand);
            c.copyTo(screen(cv::Rect(3084, 596, c.cols, c.rows)));
            return screen;
        };
        // the model the program carries, by its size and its bytes' FNV-1a
        // hash, and its find on the picture as the app's OpenCV gave it when
        // the model was taken in: the loader, the picture's preparation and
        // OpenCV's dnn as they were
        SCMiner::FiveModelFind find;
        const bool found = SCMiner::fiveModelFind(onSand(cut), find);
        char got[200];
        std::snprintf(got, sizeof(got), "%zu bytes, hash %016llx, %.4f at %.1f,%.1f x%.4f", SCMiner::fiveModelBytes(),
                      (unsigned long long)SCMiner::fiveModelHash(), find.confidence, find.labels.x, find.labels.y,
                      find.scale);
        allPassed &= check(SCMiner::fiveModelReady() && SCMiner::fiveModelBytes() == 1428534 &&
                               SCMiner::fiveModelHash() == 0x2d561f6c3730a2bfull && found &&
                               std::abs(find.confidence - 0.699f) <= 0.02f && std::abs(find.labels.x - 3118.7) <= 2 &&
                               std::abs(find.labels.y - 694.1) <= 2 && std::abs(find.scale - 1.018) <= 0.01,
                           "5.0 panel's learned finder loads (resources/panel_finder.onnx) and finds his Prospector's "
                           "panel on sunlit sand as when it was taken in: 0.70 at 3118.7,694.1 x1.018 (got " +
                               std::string(got) + ")");
        // ...the look: the ink's and the colour's column under the sure bar,
        // the panel found by the model at its labels
        SCMiner::ScanPanel seen;
        SCMiner::FiveLook look;
        const bool read = SCMiner::readPanelFive(onSand(cut), seen, &lines, &look);
        double column = -1;
        std::sscanf(seen.note.c_str(), "five: column %lf", &column);
        allPassed &= check(read && look.byModel && column < 0.85 && seen.note.find(" by colour") == std::string::npos &&
                               std::abs(seen.labels.x - 3118) <= 6 && std::abs(seen.labels.y - 694) <= 6,
                           "5.0 panel on sunlit sand, no column sure in the ink or the labels' colour: found by the "
                           "learned finder at its labels, its label words read there (got " +
                               seen.note.substr(0, 170) + ")");
        // ...the same sand without the panel (the ground under its list over
        // the panel's place): the finder says nothing
        cv::Mat ground = cut.clone();
        {
            const cv::Mat below = cut(cv::Rect(0, 395, cut.cols, cut.rows - 395)).clone();
            for (int y = 0; y < ground.rows; y += below.rows) {
                const int h = (std::min)(below.rows, ground.rows - y);
                below(cv::Rect(0, 0, below.cols, h)).copyTo(ground(cv::Rect(0, y, ground.cols, h)));
            }
        }
        SCMiner::FiveModelFind none;
        SCMiner::fiveModelFind(onSand(ground), none);
        SCMiner::ScanPanel groundSeen;
        SCMiner::FiveLook groundLook;
        const bool groundRead = SCMiner::readPanelFive(onSand(ground), groundSeen, &lines, &groundLook);
        allPassed &= check(none.confidence < 0.5f && !groundRead && !groundLook.byModel,
                           "5.0 panel's learned finder on the same sand without the panel: nothing (got " +
                               std::to_string(none.confidence) + ", " + groundSeen.note.substr(0, 120) + ")");
        // ...and the panel with its label column in blocks of six pixels: the
        // finder still sees the panel, the line reader reads no label word
        // there - no panel
        cv::Mat blocked = cut.clone();
        {
            const cv::Rect labels(26, 88, 114, 82);
            cv::Mat small, part = blocked(labels);
            cv::resize(part, small, cv::Size(labels.width / 6, labels.height / 6), 0, 0, cv::INTER_AREA);
            cv::resize(small, part, labels.size(), 0, 0, cv::INTER_NEAREST);
        }
        SCMiner::FiveModelFind blockedFind;
        SCMiner::fiveModelFind(onSand(blocked), blockedFind);
        SCMiner::ScanPanel blockedSeen;
        SCMiner::FiveLook blockedLook;
        const bool blockedRead = SCMiner::readPanelFive(onSand(blocked), blockedSeen, &lines, &blockedLook);
        allPassed &= check(blockedFind.confidence >= 0.5f && !blockedRead && !blockedLook.byModel,
                           "5.0 panel with its label column in blocks: the learned finder sees a panel (" +
                               std::to_string(blockedFind.confidence) + ") but no label word reads there - no panel (got " +
                               blockedSeen.note.substr(0, 150) + ")");
        // ...and a look so found is weak: three of them start nothing and
        // give nothing alone; the same looks taken as clean ones start the
        // rock ("first")
        SCMiner::FiveSteadier weak, clean;
        for (SCMiner::FiveSteadier* s : {&weak, &clean}) {
            s->readRowsWith(&lines);
            s->readByLabel(true);
            s->twoVoices(true);
        }
        SCMiner::FiveLook asClean = look;
        asClean.byModel = false;
        asClean.colourBelowBar = false;
        asClean.byColourOnly = false;
        asClean.inkElsewhere = false;
        bool weakGiven = false;
        SCMiner::RockStats weakR, cleanR;
        for (int i = 1; i <= 3; i++) {
            weakGiven = weak.add(look, weakR) || weakGiven;
            clean.add(asClean, cleanR);
        }
        allPassed &= check(look.byModel && !weakGiven && weak.note().find("(first") == std::string::npos &&
                               clean.note().find("(first") != std::string::npos,
                           "5.0 panel found by the learned finder: a weak look - three start nothing and give nothing "
                           "alone, the same looks taken as clean ones start the rock (got " +
                               weak.note().substr(0, 60) + "; clean " + clean.note().substr(0, 60) + ")");
        // ...and one is read only where the rock waits for a second voice:
        // three alone are no looks at all, nor is one after a clean look of
        // the rock that was not held for want of one
        SCMiner::FiveLook weakOne = look;
        weakOne.byModel = true;
        weakOne.colourBelowBar = true;
        weakOne.byColourOnly = true;
        SCMiner::FiveSteadier alone, after;
        for (SCMiner::FiveSteadier* s : {&alone, &after}) {
            s->readRowsWith(&lines);
            s->readByLabel(true);
            s->twoVoices(true);
        }
        SCMiner::RockStats aloneR, afterR;
        for (int i = 1; i <= 3; i++) alone.add(weakOne, aloneR);
        after.add(asClean, afterR);
        after.add(weakOne, afterR);
        SCMiner::FiveSteadier one;
        one.readRowsWith(&lines);
        one.readByLabel(true);
        one.twoVoices(true);
        SCMiner::RockStats oneR;
        one.add(asClean, oneR);
        allPassed &= check(alone.note().rfind("steady 0 looks", 0) == 0 && one.note().find("held:") == std::string::npos &&
                               after.note().rfind("steady 1 looks", 0) == 0 &&
                               after.note().find("by colour below the bar") == std::string::npos,
                           "5.0 panel found by the learned finder: a weak look is read only where the rock waits for a "
                           "second voice - three alone are no looks, nor is one after a clean look not held (got " +
                               alone.note().substr(0, 40) + "; the clean look " + one.note().substr(0, 70) + "; after " +
                               after.note().substr(0, 70) + ")");
    }();
    // Reader round 24: the instability modifier's minus by its own pixels
    // (fiveMinusBefore) on made-up rows cut by label: '35%' right-aligned at
    // the layout's deltaEnd in the figures' white on a dark ground, with and
    // without its minus - a short level bar 0.9 units under the numerals'
    // centre, dE - 33.5 .. dE - 29.5 -, a faint one (0.7 of the numerals'
    // stroke: seen; 0.4: not), a stray dash of clutter at the numerals' top
    // and a long streak through the sign's place, and a plus (never a minus)
    [&] {
        auto rowOf = [](double s, double minus, int clutter) {
            const cv::Point2d at((173.5 - 102) * s, 5 * s);
            cv::Mat row((int)std::lround(22 * s), (int)std::lround(142 * s), CV_8UC3, cv::Scalar(20, 25, 30));
            auto bar = [&](double u0, double v0, double u1, double v1, double share) {
                const cv::Scalar ground(20, 25, 30), ink(235, 235, 240);
                cv::rectangle(row, cv::Point((int)std::lround(at.x + u0 * s), (int)std::lround(at.y + v0 * s)),
                              cv::Point((int)std::lround(at.x + u1 * s) - 1, (int)std::lround(at.y + v1 * s) - 1),
                              ground + (ink - ground) * share, cv::FILLED);
            };
            static const double digits[11][4] = {{-28.5, 0, -21.5, 1.8},   {-27.5, 4.4, -21.5, 6.2}, {-28.5, 8.7, -21.5, 10.5},
                                                 {-23.3, 0, -21.5, 10.5},  {-19.5, 0, -12.5, 1.8},   {-19.5, 0, -17.7, 6.2},
                                                 {-19.5, 4.4, -12.5, 6.2}, {-14.3, 4.4, -12.5, 10.5}, {-19.5, 8.7, -12.5, 10.5},
                                                 {-11, 0, -8, 3},          {-4, 7.5, -1, 10.5}};   // '3', '5', '%'
            for (const auto& b : digits) bar(b[0], b[1], b[2], b[3], 1.0);
            cv::line(row, cv::Point((int)std::lround(at.x - 2 * s), (int)std::lround(at.y)),
                     cv::Point((int)std::lround(at.x - 10 * s), (int)std::lround(at.y + 10.5 * s)), cv::Scalar(235, 235, 240),
                     (std::max)(1, (int)std::lround(1.8 * s)));
            if (minus > 0) bar(-33.5, 5.3, -29.5, 7.1, minus);
            if (clutter == 1) bar(-33.5, 0.2, -29.5, 2.0, 1.0);                // a dash at the numerals' top
            if (clutter == 2) bar(-46, 5.3, -29.5, 7.1, 1.0);                  // a streak through the sign's place
            if (clutter == 3) {                                                // a plus
                bar(-36.5, 5.3, -29.5, 7.1, 1.0);
                bar(-33.9, 2.7, -32.1, 9.7, 1.0);
            }
            return std::make_pair(row, at);
        };
        auto seen = [&](double s, double minus, int clutter) {
            const auto [row, at] = rowOf(s, minus, clutter);
            return SCMiner::fiveMinusBefore(row, s, at);
        };
        const bool minus = seen(1.0, 1.0, 0), minus2 = seen(2.0, 1.0, 0), none = seen(1.0, 0, 0), faint = seen(1.0, 0.7, 0),
                   fainter = seen(1.0, 0.4, 0), dash = seen(1.0, 0, 1), streak = seen(1.0, 0, 2), plus = seen(1.0, 0, 3),
                   plus2 = seen(2.0, 0, 3);
        allPassed &= check(minus && minus2 && !none && faint && !fainter && !dash && !streak && !plus && !plus2,
                           "5.0 panel's instability modifier: its minus by its own pixels - seen at 1x and 2x and faint (0.7), "
                           "not where none stands, too faint (0.4), a dash at the numerals' top, a streak through the "
                           "sign's place or a plus (got " + std::to_string(minus) + std::to_string(minus2) +
                               std::to_string(none) + std::to_string(faint) + std::to_string(fainter) + std::to_string(dash) +
                               std::to_string(streak) + std::to_string(plus) + std::to_string(plus2) + ")");
    }();

    // Reader round 32: the modifiers' plus by its own pixels (fivePlusBefore)
    // on made-up rows cut by label as the minus' above: a plus - a level bar
    // dE - 36.5 .. dE - 29.5 at the numerals' mid-height and an upright arm
    // through its middle from 2.7 to 9.7 units - seen at 1x and 2x and faint
    // (0.7); not where none stands, too faint (0.4), a minus, a streak
    // through the sign's place, or a bar with an upright at its end (a 4)
    [&] {
        auto rowOf = [](double s, double plus, int clutter) {
            const cv::Point2d at((173.5 - 102) * s, 5 * s);
            cv::Mat row((int)std::lround(22 * s), (int)std::lround(142 * s), CV_8UC3, cv::Scalar(20, 25, 30));
            auto bar = [&](double u0, double v0, double u1, double v1, double share) {
                const cv::Scalar ground(20, 25, 30), ink(235, 235, 240);
                cv::rectangle(row, cv::Point((int)std::lround(at.x + u0 * s), (int)std::lround(at.y + v0 * s)),
                              cv::Point((int)std::lround(at.x + u1 * s) - 1, (int)std::lround(at.y + v1 * s) - 1),
                              ground + (ink - ground) * share, cv::FILLED);
            };
            static const double digits[11][4] = {{-28.5, 0, -21.5, 1.8},   {-27.5, 4.4, -21.5, 6.2}, {-28.5, 8.7, -21.5, 10.5},
                                                 {-23.3, 0, -21.5, 10.5},  {-19.5, 0, -12.5, 1.8},   {-19.5, 0, -17.7, 6.2},
                                                 {-19.5, 4.4, -12.5, 6.2}, {-14.3, 4.4, -12.5, 10.5}, {-19.5, 8.7, -12.5, 10.5},
                                                 {-11, 0, -8, 3},          {-4, 7.5, -1, 10.5}};   // '3', '5', '%'
            for (const auto& b : digits) bar(b[0], b[1], b[2], b[3], 1.0);
            cv::line(row, cv::Point((int)std::lround(at.x - 2 * s), (int)std::lround(at.y)),
                     cv::Point((int)std::lround(at.x - 10 * s), (int)std::lround(at.y + 10.5 * s)), cv::Scalar(235, 235, 240),
                     (std::max)(1, (int)std::lround(1.8 * s)));
            if (plus > 0) {
                bar(-36.5, 5.3, -29.5, 7.1, plus);
                bar(-33.9, 2.7, -32.1, 9.7, plus);
            }
            if (clutter == 1) bar(-33.5, 5.3, -29.5, 7.1, 1.0);                // a minus
            if (clutter == 2) bar(-46, 5.3, -29.5, 7.1, 1.0);                  // a streak through the sign's place
            if (clutter == 3) {                                                // a bar with an upright at its end
                bar(-36.5, 5.3, -29.5, 7.1, 1.0);
                bar(-31.3, 0, -29.5, 10.5, 1.0);
            }
            return std::make_pair(row, at);
        };
        auto seen = [&](double s, double plus, int clutter) {
            const auto [row, at] = rowOf(s, plus, clutter);
            return SCMiner::fivePlusBefore(row, s, at);
        };
        const bool plus = seen(1.0, 1.0, 0), plus2 = seen(2.0, 1.0, 0), none = seen(1.0, 0, 0), faint = seen(1.0, 0.7, 0),
                   fainter = seen(1.0, 0.4, 0), minus = seen(1.0, 0, 1), minus2 = seen(2.0, 0, 1), streak = seen(1.0, 0, 2),
                   four = seen(1.0, 0, 3);
        allPassed &= check(plus && plus2 && !none && faint && !fainter && !minus && !minus2 && !streak && !four,
                           "5.0 panel's modifiers: the plus by its own pixels - seen at 1x and 2x and faint (0.7), not "
                           "where none stands, too faint (0.4), a minus, a streak through the sign's place or a bar with "
                           "an upright at its end (got " + std::to_string(plus) + std::to_string(plus2) +
                               std::to_string(none) + std::to_string(faint) + std::to_string(fainter) + std::to_string(minus) +
                               std::to_string(minus2) + std::to_string(streak) + std::to_string(four) + ")");
    }();
    // fiveThinOne on rows cut by label out of 213016 (look 303: 51 read '5', 10.60; look 1593: 11.31): 51 over 5 and
    // 11.31 over 1.31 seen; 511, 151, 111.31 and 110.60 not
    [&] {
        const cv::Mat m51 = testPicture("five_thin_one_mass51.png", L"SELFTEST_FIVE_THIN_ONE_MASS51"),
                      i1060 = testPicture("five_thin_one_inst1060.png", L"SELFTEST_FIVE_THIN_ONE_INST1060"),
                      i1131 = testPicture("five_thin_one_inst1131.png", L"SELFTEST_FIVE_THIN_ONE_INST1131");
        // (each cut's size, where the figures end and the row's top in it, as
        // readPanelFive's note gave them: 'column at L,T xS')
        auto seen = [](const cv::Mat& row, double s, double xe, double yt, bool mass, const char* shorter,
                       const char* longer) {
            return SCMiner::fiveThinOne(row, s, cv::Point2d(xe, yt), mass, shorter, longer);
        };
        const bool m = seen(m51, 0.9, 118, 4, true, "5", "51"), m511 = seen(m51, 0.9, 118, 4, true, "51", "511"),
                   m151 = seen(m51, 0.9, 118, 4, true, "51", "151"),
                   i = seen(i1131, 0.887, 117, 5, false, "1.31", "11.31"),
                   i111 = seen(i1131, 0.887, 117, 5, false, "11.31", "111.31"),
                   i110 = seen(i1060, 0.9, 118, 5, false, "10.60", "110.60");
        allPassed &= check(!m51.empty() && !i1060.empty() && !i1131.empty() && m && !m511 && !m151 && i && !i111 && !i110,
                           "5.0 panel's thin 1 in the Gatac Hyun's lettering by its own pixels: 51 over 5 and 11.31 over "
                           "1.31 on rows cut by label out of his recording, never 511 or 151 over 51, 111.31 over 11.31 "
                           "or 110.60 over 10.60 (got " +
                               std::to_string(m) + std::to_string(m511) + std::to_string(m151) + std::to_string(i) +
                               std::to_string(i111) + std::to_string(i110) + ")");
    }();
    // fiveThinRow, the tally's asking, on mass rows cut by label out of 163256 - bold lettering over grey stones in
    // the sun (look 1010: 171 read '17'; look 984: a stone's glint under its last 1; look 978: 166)
    [&] {
        const cv::Mat m171 = testPicture("five_thin_one_mass171.png", L"SELFTEST_FIVE_THIN_ONE_MASS171"),
                      glint = testPicture("five_thin_one_mass171_glint.png", L"SELFTEST_FIVE_THIN_ONE_MASS171_GLINT"),
                      m166 = testPicture("five_thin_one_mass166.png", L"SELFTEST_FIVE_THIN_ONE_MASS166"),
                      m51 = testPicture("five_thin_one_mass51.png", L"SELFTEST_FIVE_THIN_ONE_MASS51");
        // (the scale as readPanelFive's ladder has 0.9, and with it the row's top where fiveThinOneEnd puts it)
        const double s = 0.78 + 0.06 + 0.06;
        const cv::Point2d end(118, 5);
        const SCMiner::FiveThinRow bold = SCMiner::fiveThinRow(m171, s, end, true),
                                   stone = SCMiner::fiveThinRow(glint, s, end, true),
                                   none = SCMiner::fiveThinRow(m166, s, end, true),
                                   thin = SCMiner::fiveThinRow(m51, 0.9, cv::Point2d(118, 4), true);
        const bool seen171 = SCMiner::fiveThinOneIn(bold.seen, "17", "171"),
                   seen117 = SCMiner::fiveThinOneIn(bold.seen, "17", "117"),
                   overGlint = SCMiner::fiveThinOneIn(stone.seen, "17", "171") ||
                               SCMiner::fiveThinOneIn(stone.seen, "17", "117"),
                   in166 = SCMiner::fiveThinOneIn(none.seen, "166", "1166") ||
                           SCMiner::fiveThinOneIn(none.seen, "166", "1616") ||
                           SCMiner::fiveThinOneIn(none.seen, "166", "1661"),
                   steadier = SCMiner::fiveThinOne(m171, s, end, true, "17", "171"),
                   dark = SCMiner::fiveThinOneIn(thin.seen, "5", "51");
        allPassed &= check(!m171.empty() && !glint.empty() && !m166.empty() && !m51.empty() && seen171 && !seen117 &&
                               bold.bars == 2 && !overGlint && stone.bars == 2 && !in166 && none.bars == 0 &&
                               !steadier && dark && thin.bars == 1,
                           "5.0 panel's thin 1 as the tally asks it, bold over sunlit stones: 171 over 17 and never "
                           "117, two bars; over a stone's glint two bars and no figure; no 1 and no bar in a 166; the "
                           "steadier's asking says nothing there; in the dark 51 over 5 as before (got " +
                               std::to_string(seen171) + std::to_string(seen117) + std::to_string(bold.bars) + " " +
                               std::to_string(overGlint) + std::to_string(stone.bars) + " " + std::to_string(in166) +
                               std::to_string(none.bars) + " " + std::to_string(steadier) + " " +
                               std::to_string(dark) + std::to_string(thin.bars) + ")");
    }();
}

}  // namespace selftest_detail
