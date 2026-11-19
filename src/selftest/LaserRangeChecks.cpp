// The self-test of the LASER RANGE gauge, 4.10 and 5.0, on each ship's HUD, SDR and
// tone mapped.
#include "SelfTestSupport.h"

namespace selftest_detail {

void checkLaserRange(bool& allPassed) {
    // The LASER RANGE gauge: the figure beside its white triangle, read
    // numeral by numeral, the gauge placed from the scan panel's labels.
    // A cut of the Prospector's at 27 m, put back where it was on a
    // 5120 x 1440 screen with the labels at 3096,699 at size 1.001.
    {
        const cv::Mat gauge = testPicture("scanpanel/gauge_prospector_27.png", L"SELFTEST_GAUGE_PROSPECTOR");
        allPassed &= check(!gauge.empty(), "the Prospector's LASER RANGE picture is beside the build or inside the exe");
        if (!gauge.empty()) {
            const cv::Rect at(2236, 568, gauge.cols, gauge.rows);
            cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            gauge.copyTo(screen(at));
            SCMiner::ScanPanel panel;
            panel.labels = cv::Point(3096, 699);
            panel.labelScale = 1.001;
            panel.labelGlyph = 'L';
            const SCMiner::LaserRangeLook look = SCMiner::readLaserRange(screen, panel);
            allPassed &= check(look.metres == 27, "the Prospector's LASER RANGE gauge reads 27 m (got " +
                                                      std::to_string(look.metres) + ": " + look.note + ")");
            // the triangle without its figure is no reading
            cv::Mat bare(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            gauge.colRange(0, 22).copyTo(bare(cv::Rect(at.x, at.y, 22, at.height)));
            const SCMiner::LaserRangeLook none = SCMiner::readLaserRange(bare, panel);
            // ...nor a figure that stands where another one belongs: the
            // labels 30 units lower put 27 m some ten degrees off its place
            SCMiner::ScanPanel lower = panel;
            lower.labels.y += 30;
            const SCMiner::LaserRangeLook astray = SCMiner::readLaserRange(screen, lower);
            // ...nor a HUD whose gauge is not known: the MOLE's pilot seat
            // has no laser
            SCMiner::ScanPanel seat = panel;
            seat.labelGlyph = 'K';
            const SCMiner::LaserRangeLook pilot = SCMiner::readLaserRange(screen, seat);
            allPassed &= check(none.metres == 0 && astray.metres == 0 && pilot.metres == 0,
                               "...and nothing for the triangle alone, for 27 m off its place, or beside the MOLE "
                               "pilot's labels (got " + std::to_string(none.metres) + ", " +
                                   std::to_string(astray.metres) + ", " + std::to_string(pilot.metres) + ")");
        }
    }
    // ...and the current patch's HUD: a red 43 m on blue space - where
    // the most coloured pixels are the ground's - 21 units further left
    // of the labels, here at 3108,696 at size 1.003
    {
        const cv::Mat gauge = testPicture("scanpanel/gauge_prospector_43.png", L"SELFTEST_GAUGE_PROSPECTOR_43");
        allPassed &= check(!gauge.empty(), "the current Prospector HUD's LASER RANGE picture is beside the build or "
                                           "inside the exe");
        if (!gauge.empty()) {
            cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            gauge.copyTo(screen(cv::Rect(2215, 584, gauge.cols, gauge.rows)));
            SCMiner::ScanPanel panel;
            panel.labels = cv::Point(3108, 696);
            panel.labelScale = 1.003;
            panel.labelGlyph = 'L';
            const SCMiner::LaserRangeLook look = SCMiner::readLaserRange(screen, panel);
            SCMiner::ScanPanel lower = panel;
            lower.labels.y += 30;
            const SCMiner::LaserRangeLook astray = SCMiner::readLaserRange(screen, lower);
            allPassed &= check(look.metres == 43 && astray.metres == 0,
                               "...its red 43 m on blue reads 43, and nothing 30 units off its place (got " +
                                   std::to_string(look.metres) + ", " + std::to_string(astray.metres) + ": " +
                                   look.note + ")");
        }
    }
    // ...and the same HUD as the app sees it on an HDR desktop, tone
    // mapped (DxgiCapture): a green 12 m whose triangle tops out near 190,
    // cut from the app's own scan recording of 30.10.2026 with the labels
    // it found in that look, 3093,642 at size 0.965. Taken for what it is,
    // the triangle is not white enough to be found.
    {
        const cv::Mat gauge = testPicture("scanpanel/gauge_prospector_live12.png", L"SELFTEST_GAUGE_PROSPECTOR_LIVE");
        allPassed &= check(!gauge.empty(), "the tone-mapped LASER RANGE picture is beside the build or inside the exe");
        if (!gauge.empty()) {
            cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            gauge.copyTo(screen(cv::Rect(2256, 498, gauge.cols, gauge.rows)));
            SCMiner::ScanPanel panel;
            panel.labels = cv::Point(3093, 642);
            panel.labelScale = 0.965;
            panel.labelGlyph = 'L';
            const SCMiner::LaserRangeLook look = SCMiner::readLaserRange(screen, panel, true);
            const SCMiner::LaserRangeLook asIs = SCMiner::readLaserRange(screen, panel, false);
            allPassed &= check(look.metres == 12 && asIs.metres == 0,
                               "...tone mapped, its green 12 m reads 12, and nothing taken as an SDR picture (got " +
                                   std::to_string(look.metres) + ", " + std::to_string(asIs.metres) + ": " +
                                   look.note + ")");
        }
    }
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
    // ...and a MOLE turret seat's, whose figure runs down a near straight
    // line: a red 16 m on rock, the labels at 3436,602 at size 1.468
    {
        const cv::Mat gauge = testPicture("scanpanel/gauge_turret_16.png", L"SELFTEST_GAUGE_TURRET");
        allPassed &= check(!gauge.empty(), "the MOLE turret's LASER RANGE picture is beside the build or inside "
                                           "the exe");
        if (!gauge.empty()) {
            cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            gauge.copyTo(screen(cv::Rect(2180, 488, gauge.cols, gauge.rows)));
            SCMiner::ScanPanel panel;
            panel.labels = cv::Point(3436, 602);
            panel.labelScale = 1.468;
            panel.labelGlyph = 'T';
            const SCMiner::LaserRangeLook look = SCMiner::readLaserRange(screen, panel);
            // the labels 30 units lower put 16 m some 27 units along the
            // line off its place
            SCMiner::ScanPanel lower = panel;
            lower.labels.y += 44;
            const SCMiner::LaserRangeLook astray = SCMiner::readLaserRange(screen, lower);
            // ...and the Prospector's gauge is elsewhere
            SCMiner::ScanPanel prospector = panel;
            prospector.labelGlyph = 'L';
            const SCMiner::LaserRangeLook other = SCMiner::readLaserRange(screen, prospector);
            allPassed &= check(look.metres == 16 && astray.metres == 0 && other.metres == 0,
                               "...a MOLE turret's red 16 m reads 16, and nothing 30 units off its place or "
                               "beside a Prospector's labels (got " +
                                   std::to_string(look.metres) + ", " + std::to_string(astray.metres) + ", " +
                                   std::to_string(other.metres) + ": " + look.note + ")");
        }
    }
    // ...and the Golem's, with its long labels at 3216,543 at size
    // 1.242: a green 33 m, the figure leaning 32 degrees down the arc
    {
        const cv::Mat gauge = testPicture("scanpanel/gauge_golem_33.png", L"SELFTEST_GAUGE_GOLEM");
        allPassed &= check(!gauge.empty(), "the Golem's LASER RANGE picture is beside the build or inside the exe");
        if (!gauge.empty()) {
            cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            gauge.copyTo(screen(cv::Rect(2156, 623, gauge.cols, gauge.rows)));
            SCMiner::ScanPanel panel;
            panel.labels = cv::Point(3216, 543);
            panel.labelScale = 1.242;
            panel.labelGlyph = 'H';
            const SCMiner::LaserRangeLook look = SCMiner::readLaserRange(screen, panel);
            // the labels 60 units lower put 33 m where some 10 m belongs
            SCMiner::ScanPanel lower = panel;
            lower.labels.y += 75;
            const SCMiner::LaserRangeLook astray = SCMiner::readLaserRange(screen, lower);
            allPassed &= check(look.metres == 33 && astray.metres == 0,
                               "...the Golem's green 33 m reads 33, and nothing 60 units off its place (got " +
                                   std::to_string(look.metres) + ", " + std::to_string(astray.metres) + ": " +
                                   look.note + ")");
        }
    }
    // ...but a pale 78 on rock, whose 8 matches the 4's picture at 0.82
    // and its own at 0.67, is not taken for 74 (labels at 3190,546 at
    // size 1.217), nor a 118 whose 8 matches the 4's at 0.87, 0.10
    // ahead of a 3, for 114 (labels at 3202,529 at the same size)
    {
        const cv::Mat gauge = testPicture("scanpanel/gauge_golem_78.png", L"SELFTEST_GAUGE_GOLEM_78");
        const cv::Mat gauge118 = testPicture("scanpanel/gauge_golem_118.png", L"SELFTEST_GAUGE_GOLEM_118");
        allPassed &= check(!gauge.empty() && !gauge118.empty(),
                           "the Golem's pale 78 and 118 are beside the build or inside the exe");
        if (!gauge.empty() && !gauge118.empty()) {
            cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            gauge.copyTo(screen(cv::Rect(2131, 679, gauge.cols, gauge.rows)));
            SCMiner::ScanPanel panel;
            panel.labels = cv::Point(3190, 546);
            panel.labelScale = 1.217;
            panel.labelGlyph = 'H';
            const SCMiner::LaserRangeLook look = SCMiner::readLaserRange(screen, panel);
            cv::Mat screen2(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            gauge118.copyTo(screen2(cv::Rect(2130, 704, gauge118.cols, gauge118.rows)));
            SCMiner::ScanPanel panel2 = panel;
            panel2.labels = cv::Point(3202, 529);
            const SCMiner::LaserRangeLook look2 = SCMiner::readLaserRange(screen2, panel2);
            allPassed &= check((look.metres == 0 || look.metres == 78) &&
                                   (look2.metres == 0 || look2.metres == 118),
                               "...and they read 78 and 118 or nothing, never 74 or 114 (got " +
                                   std::to_string(look.metres) + ", " + std::to_string(look2.metres) + ": " +
                                   look.note + "; " + look2.note + ")");
        }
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
        SCMiner::TextLineReader lines;
        const bool loaded = lines.loadEmbedded();
        allPassed &= check(!hdr.empty() && !sdr.empty() && !unsure.empty() && loaded,
                           "the 5.0 Golem's LASER RANGE pictures are beside the build or inside the exe, and the "
                           "line reader loads");
        if (!hdr.empty() && !sdr.empty() && !unsure.empty() && loaded) {
            const auto put = [](const cv::Mat& cut, int x, int y) {
                cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
                cut.copyTo(screen(cv::Rect(x, y, cut.cols, cut.rows)));
                return screen;
            };
            const auto fivePanel = [](int x, int y, double size) {
                SCMiner::ScanPanel p;
                p.labels = cv::Point(x, y);
                p.labelScale = size;
                p.labelGlyph = SCMiner::FIVE_PANEL;
                return p;
            };
            const cv::Mat screen260 = put(hdr, 2102, 824), screen279 = put(sdr, 2105, 842),
                          screen288 = put(unsure, 2107, 846);
            const SCMiner::ScanPanel at260 = fivePanel(3189, 555, 1.123), at279 = fivePanel(3190, 561, 1.123),
                                     at288 = fivePanel(3194, 563, 1.123);
            const SCMiner::LaserRangeLook look260 = SCMiner::readLaserRange(screen260, at260, true, &lines, "golem");
            const SCMiner::LaserRangeLook look279 = SCMiner::readLaserRange(screen279, at279, false, &lines, "golem");
            allPassed &= check(look260.metres == 260 && look279.metres == 279,
                               "a 5.0 Golem's gauge reads by line: the app's HDR 260 m and the recording's 279 m (got " +
                                   std::to_string(look260.metres) + ", " + std::to_string(look279.metres) + ": " +
                                   look260.note + "; " + look279.note + ")");
            // ...and nothing where the log names no ship, or one whose
            // gauge stands elsewhere, or with no line reader at hand; nor
            // a figure the line is not sure of
            const SCMiner::LaserRangeLook noShip = SCMiner::readLaserRange(screen279, at279, false, &lines, nullptr);
            const SCMiner::LaserRangeLook other = SCMiner::readLaserRange(screen279, at279, false, &lines, "prospector");
            const SCMiner::LaserRangeLook noLines = SCMiner::readLaserRange(screen279, at279, false, nullptr, "golem");
            const SCMiner::LaserRangeLook look288 = SCMiner::readLaserRange(screen288, at288, false, &lines, "golem");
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
        SCMiner::TextLineReader lines;
        const bool loaded = lines.loadEmbedded();
        allPassed &= check(!hdr.empty() && !sdr.empty() && loaded,
                           "the 5.0 MOLE turret's LASER RANGE pictures are beside the build or inside the exe");
        if (!hdr.empty() && !sdr.empty() && loaded) {
            cv::Mat screen250(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0)), screen41 = screen250.clone();
            hdr.copyTo(screen250(cv::Rect(2172, 672, hdr.cols, hdr.rows)));
            sdr.copyTo(screen41(cv::Rect(2203, 526, sdr.cols, sdr.rows)));
            SCMiner::ScanPanel at250, at41;
            at250.labels = cv::Point(2388, 1162);
            at250.labelScale = 1.096;
            at250.labelGlyph = SCMiner::FIVE_PANEL;
            at41 = at250;
            at41.labels = cv::Point(2387, 1177);
            at41.labelScale = 1.112;
            const SCMiner::LaserRangeLook look250 = SCMiner::readLaserRange(screen250, at250, true, &lines, "mole");
            const SCMiner::LaserRangeLook look41 = SCMiner::readLaserRange(screen41, at41, false, &lines, "mole");
            const SCMiner::LaserRangeLook golem = SCMiner::readLaserRange(screen250, at250, true, &lines, "golem");
            allPassed &= check(look250.metres == 250 && look41.metres == 41 && golem.metres == 0,
                               "a 5.0 MOLE turret's gauge reads by line: the app's HDR 250 m and the recording's "
                               "41 m, and nothing as a Golem's (got " +
                                   std::to_string(look250.metres) + ", " + std::to_string(look41.metres) + ", " +
                                   std::to_string(golem.metres) + ": " + look250.note + "; " + look41.note + ")");
            // past 235 m its figure leans the other way: the recording's
            // 365 m (labels 2388,1181 at 1.096), its lean -10 degrees
            const cv::Mat cut365 = testPicture("scanpanel/gauge5_turret_365.png", L"SELFTEST_GAUGE5_TURRET_365");
            cv::Mat screen365(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            if (!cut365.empty()) cut365.copyTo(screen365(cv::Rect(2181, 745, cut365.cols, cut365.rows)));
            SCMiner::ScanPanel at365 = at250;
            at365.labels = cv::Point(2388, 1181);
            const SCMiner::LaserRangeLook look365 = SCMiner::readLaserRange(screen365, at365, false, &lines, "mole");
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
