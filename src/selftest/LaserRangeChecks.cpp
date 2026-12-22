// The self-test of the LASER RANGE gauge on 5.0's HUD, SDR and tone mapped.
#include "SelfTestSupport.h"

namespace selftest_detail {

namespace {

// A 5.0 scan panel known by its label column alone - where its labels stand
// and their size: what the gauge is placed from.
SCMiner::ScanPanel panelAt(int x, int y, double size) {
    SCMiner::ScanPanel p;
    p.labels = cv::Point(x, y);
    p.labelScale = size;
    p.labelGlyph = SCMiner::FIVE_PANEL;
    return p;
}

}  // namespace

void checkLaserRange(bool& allPassed) {
    // the way back from the tone map: SDR white (137) and above is 255,
    // below it the level an SDR capture holds
    {
        const int black = SCMiner::ToneMap::sdrLevel(0), white = SCMiner::ToneMap::sdrLevel(137),
                  above = SCMiner::ToneMap::sdrLevel(190), grey = SCMiner::ToneMap::sdrLevel(63);
        allPassed &= check(black == 0 && white == 255 && above == 255 && grey == 123,
                           "the tone map undone: 0, 137, 190 and 63 come back as 0, 255, 255 and 123 (got " +
                               std::to_string(black) + ", " + std::to_string(white) + ", " + std::to_string(above) +
                               ", " + std::to_string(grey) + ")");
    }

    // A 5.0 gauge: the arc, triangle and figure of 4.10's, beside the
    // 5.0 panel's labels (FIVE_PANEL - the same panel for every ship, so
    // the log's ship names the gauge), its figure read by line where the
    // glyph reader places it: 4.10's numeral pictures read under half of
    // 5.0's figures. Cuts of the PTU of 17 November 2026 put back where
    // they were on a 5120 x 1440 screen: the app's own HDR snapshot at
    // 260 m (labels 3189,555 at 5.0 size 1.123) and the recording's 279 m
    // (3190,561 at 1.123), both left open by the glyphs after two
    // numerals; and the recording's 288 m (3194,563), which the line reads
    // right but at 0.87 only
    {
        const cv::Mat hdr = testPicture("scanpanel/gauge5_golem_260_hdr.png", L"SELFTEST_GAUGE5_GOLEM_260");
        const cv::Mat sdr = testPicture("scanpanel/gauge5_golem_279.png", L"SELFTEST_GAUGE5_GOLEM_279");
        const cv::Mat unsure = testPicture("scanpanel/gauge5_golem_288_unsure.png", L"SELFTEST_GAUGE5_GOLEM_288");
        SCMiner::TextLineReader* const lines = panelLines();
        const bool loaded = lines != nullptr;
        allPassed &= check(!hdr.empty() && !sdr.empty() && !unsure.empty() && loaded,
                           "the 5.0 Golem's LASER RANGE pictures are beside the build or inside the exe, and the "
                           "line reader loads");
        if (!hdr.empty() && !sdr.empty() && !unsure.empty() && loaded) {
            const cv::Mat screen260 = onBlackScreen(hdr, 2102, 824), screen279 = onBlackScreen(sdr, 2105, 842),
                          screen288 = onBlackScreen(unsure, 2107, 846);
            const SCMiner::ScanPanel at260 = panelAt(3189, 555, 1.123),
                                     at279 = panelAt(3190, 561, 1.123),
                                     at288 = panelAt(3194, 563, 1.123);
            const SCMiner::LaserRangeLook look260 = SCMiner::readLaserRange(screen260, at260, true, lines, "golem");
            const SCMiner::LaserRangeLook look279 = SCMiner::readLaserRange(screen279, at279, false, lines, "golem");
            allPassed &= check(look260.metres == 260 && look279.metres == 279,
                               "a 5.0 Golem's gauge reads by line: the app's HDR 260 m and the recording's 279 m (got " +
                                   std::to_string(look260.metres) + ", " + std::to_string(look279.metres) + ": " +
                                   look260.note + "; " + look279.note + ")");
            // ...and nothing where the log names no ship, or one whose
            // gauge stands elsewhere, or with no line reader at hand; nor
            // a figure the line is not sure of
            const SCMiner::LaserRangeLook noShip = SCMiner::readLaserRange(screen279, at279, false, lines, nullptr);
            const SCMiner::LaserRangeLook other = SCMiner::readLaserRange(screen279, at279, false, lines, "prospector");
            const SCMiner::LaserRangeLook noLines = SCMiner::readLaserRange(screen279, at279, false, nullptr, "golem");
            const SCMiner::LaserRangeLook look288 = SCMiner::readLaserRange(screen288, at288, false, lines, "golem");
            allPassed &= check(noShip.metres == 0 && other.metres == 0 && noLines.metres == 0 && look288.metres == 0,
                               "...and nothing beside a 5.0 panel with no ship, a Prospector's, no line reader, or "
                               "for 288 m read at 0.87 (got " +
                                   std::to_string(noShip.metres) + ", " + std::to_string(other.metres) + ", " +
                                   std::to_string(noLines.metres) + ", " + std::to_string(look288.metres) + ": " +
                                   look288.note + ")");
        }
    }
    // ...and the MOLE turret's on 5.0, its gauge above and left of the
    // turret's row of labels under the reticle, the triangle running near
    // straight down: the app's HDR snapshot at 250 m (labels 2388,1162 at
    // 5.0 size 1.096) and the recording's 41 m (2387,1177 at 1.112). The
    // log names the MOLE whatever its seat, the panel's row the turret;
    // as a Golem's the same cut reads nothing
    {
        const cv::Mat hdr = testPicture("scanpanel/gauge5_turret_250_hdr.png", L"SELFTEST_GAUGE5_TURRET_250");
        const cv::Mat sdr = testPicture("scanpanel/gauge5_turret_41.png", L"SELFTEST_GAUGE5_TURRET_41");
        SCMiner::TextLineReader* const lines = panelLines();
        const bool loaded = lines != nullptr;
        allPassed &= check(!hdr.empty() && !sdr.empty() && loaded,
                           "the 5.0 MOLE turret's LASER RANGE pictures are beside the build or inside the exe");
        if (!hdr.empty() && !sdr.empty() && loaded) {
            cv::Mat screen250 = onBlackScreen(hdr, 2172, 672), screen41 = onBlackScreen(sdr, 2203, 526);
            SCMiner::ScanPanel at250 = panelAt(2388, 1162, 1.096),
                               at41 = panelAt(2387, 1177, 1.112);
            const SCMiner::LaserRangeLook look250 = SCMiner::readLaserRange(screen250, at250, true, lines, "mole");
            const SCMiner::LaserRangeLook look41 = SCMiner::readLaserRange(screen41, at41, false, lines, "mole");
            const SCMiner::LaserRangeLook golem = SCMiner::readLaserRange(screen250, at250, true, lines, "golem");
            allPassed &= check(look250.metres == 250 && look41.metres == 41 && golem.metres == 0,
                               "a 5.0 MOLE turret's gauge reads by line: the app's HDR 250 m and the recording's "
                               "41 m, and nothing as a Golem's (got " +
                                   std::to_string(look250.metres) + ", " + std::to_string(look41.metres) + ", " +
                                   std::to_string(golem.metres) + ": " + look250.note + "; " + look41.note + ")");
            // past 235 m its figure leans the other way: the recording's
            // 365 m (labels 2388,1181 at 1.096), its lean -10 degrees
            const cv::Mat cut365 = testPicture("scanpanel/gauge5_turret_365.png", L"SELFTEST_GAUGE5_TURRET_365");
            cv::Mat screen365 = onBlackScreen(cut365, 2181, 745);
            SCMiner::ScanPanel at365 = at250;
            at365.labels = cv::Point(2388, 1181);
            const SCMiner::LaserRangeLook look365 = SCMiner::readLaserRange(screen365, at365, false, lines, "mole");
            allPassed &= check(!cut365.empty() && look365.metres == 365,
                               "...and past 235 m, where its figure leans the other way: the recording's 365 m "
                               "(got " +
                                   std::to_string(look365.metres) + ": " + look365.note + ")");
        }
        // whose gauge, by the log: the MOLE whatever its seat - taking the
        // turret writes no line and reads as leaving the pilot seat
        const auto same = [](const char* a, const char* b) {
            return (!a && !b) || (a && b && std::string(a) == b);
        };
        allPassed &= check(same(SCMiner::gaugeShipOf("Argo MOLE", false), "mole") &&
                               same(SCMiner::gaugeShipOf("Argo MOLE Teach's Special", true), "mole") &&
                               same(SCMiner::gaugeShipOf("MISC Prospector", true), "prospector") &&
                               same(SCMiner::gaugeShipOf("Drake Golem Teach's Special", true), "golem") &&
                               same(SCMiner::gaugeShipOf("MISC Prospector", false), nullptr) &&
                               same(SCMiner::gaugeShipOf("Anvil Hornet", true), nullptr),
                           "the 5.0 gauge's ship by the log: a MOLE in any seat, a Prospector or Golem at its "
                           "controls, nothing else");
    }
}

}  // namespace selftest_detail
