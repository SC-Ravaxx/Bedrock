// The self-test of the fabrication kiosk read off the screen (FabricatorKiosk):
// a tooltip's lines named as a blueprint, the page counter's figures, and cuts
// of the player's pictures - ten of the PTU's kiosk (5.0, 29 November 2026, as
// the app saw them) and four of LIVE's (4.10, 18 November) - each read where it
// stood on the screen, and scaled to 0.75 and 1.25 as a kiosk seen from
// further away or nearer.
#include "SelfTestSupport.h"

#include "FabricatorKiosk.h"

namespace {

using SCMiner::KioskCertainty;
using SCMiner::KioskFilter;

int blueprintNamed(const char* name) {
    for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
        if (std::string(SCMiner::CRAFT_BLUEPRINTS[b].name) == name) return b;
    }
    return -1;
}

// A cut in one of the sheets of tests/fabricator: its rows in the sheet, and
// where it stood on the 5120x1440 screen
struct Cut {
    int sheetY, width, height;
    int x, y;
};

// A cut of a sheet scaled by f and put on a screen with its top left at x,y
void putOn(cv::Mat& screen, const cv::Mat& sheet, const Cut& c, double f, int x, int y) {
    const cv::Mat piece = sheet(cv::Rect(0, c.sheetY, c.width, c.height));
    cv::Mat sized = piece;
    if (f != 1.0) cv::resize(piece, sized, cv::Size(), f, f, f < 1.0 ? cv::INTER_AREA : cv::INTER_CUBIC);
    const cv::Rect at = cv::Rect(x, y, sized.cols, sized.rows) & cv::Rect(0, 0, screen.cols, screen.rows);
    sized(cv::Rect(0, 0, at.width, at.height)).copyTo(screen(at));
}

// A black 5120x1440 screen with cuts of a sheet where they stood, all scaled
// by f about the screen's top left, the screen growing with them
cv::Mat screenWith(const cv::Mat& sheet, const std::vector<Cut>& cuts, double f) {
    const cv::Size size((std::max)(5120, static_cast<int>(std::lround(5120 * f))),
                        (std::max)(1440, static_cast<int>(std::lround(1440 * f))));
    cv::Mat out(size, CV_8UC3, cv::Scalar::all(0));
    for (const Cut& c : cuts) {
        putOn(out, sheet, c, f, static_cast<int>(std::lround(c.x * f)), static_cast<int>(std::lround(c.y * f)));
    }
    return out;
}

const double SCALES[] = {1.0, 0.75, 1.25};

const char* sureName(KioskCertainty c) {
    return c == KioskCertainty::Sure ? "sure" : c == KioskCertainty::Likely ? "likely" : "none";
}

}  // namespace

namespace selftest_detail {

void checkFabricatorKiosk(bool& allPassed) {
    // --- The fabrication kiosk: the game writes nothing about it to its log,
    //     and a tile shows no name - the name stands in the tooltip beside
    //     the pointer, and only names of the table may come out of it ---
    {
        auto named = [](const std::vector<std::string>& lines, const char* name, KioskCertainty c) {
            const SCMiner::KioskName n = SCMiner::kioskNameOf(lines);
            return n.certainty == c && n.blueprint == (name ? blueprintNamed(name) : -1);
        };
        const bool whole =
            named({"Demeco LMG Battery (100", "cap)"}, "Demeco LMG Battery (100 cap)", KioskCertainty::Sure) &&
            named({"TrueDef- Pro Core", "Red/Silver"}, "TrueDef-Pro Core Red/Silver", KioskCertainty::Sure) &&
            named({"S-38Pistol"}, "S-38 Pistol", KioskCertainty::Sure) &&
            named({"P4-AR Magazine (4O cap)"}, "P4-AR Magazine (40 cap)", KioskCertainty::Sure) &&
            named({"Arclight Pistol"}, "Arclight Pistol", KioskCertainty::Sure) &&
            named({"Arclight Pistol Battery (30 cap)"}, "Arclight Pistol Battery (30 cap)", KioskCertainty::Sure) &&
            named({"Guardian (Ind/1/B)"}, "Guardian", KioskCertainty::Sure);
        allPassed &= check(whole, "a tooltip's lines name a blueprint sure as its whole name: a long name over two "
                                  "lines, a space the reader put in or left out, an O for a 0, a ship part's tag that "
                                  "agrees with its size and grade");
        const bool unsure =
            named({"P4-AR Rifle"}, "P4-AR Rifle", KioskCertainty::Likely) &&
            named({"Field Recon Suit Arm"}, "Field Recon Suit Arms", KioskCertainty::Likely) &&
            named({"FIELD RECON SUIT ARMS"}, "Field Recon Suit Arms", KioskCertainty::Likely) &&
            named({"Guardian (Ind/2/B)"}, "Guardian", KioskCertainty::Likely) &&
            SCMiner::kioskNameOf({"Atzkav Sniper Rifle Battery"}).certainty != KioskCertainty::Sure &&
            named({"AMMO"}, nullptr, KioskCertainty::None) && named({""}, nullptr, KioskCertainty::None);
        allPassed &= check(unsure, "...likely, never sure: a name another lies a letter away from (P4-AR and P8-AR "
                                   "Rifle), a letter lost, a name in capitals as a heading writes it, a tag of another "
                                   "size; the first of two lines alone is not sure, a heading names none");
        int page = 0, pages = 0;
        bool counter = SCMiner::parseKioskPage(" 1/35 ", page, pages) && page == 1 && pages == 35;
        counter &= SCMiner::parseKioskPage("2/2", page, pages) && page == 2 && pages == 2;
        counter &= SCMiner::parseKioskPage("l/6", page, pages) && page == 1 && pages == 6;
        counter &= !SCMiner::parseKioskPage("3/2", page, pages) && !SCMiner::parseKioskPage("1/", page, pages) &&
                   !SCMiner::parseKioskPage("AMMO", page, pages) && !SCMiner::parseKioskPage("12", page, pages);
        allPassed &= check(counter, "the page counter's figures: \"1/35\", a 1 read as an l; none for a page past the "
                                    "last, half a counter or none");
    }
    [&] {
        SCMiner::TextLineReader* const lines = panelLines();
        const cv::Mat ptu = testPicture("fabricator/ptu_tooltips.png", L"SELFTEST_FABRICATOR_PTU");
        const cv::Mat live = testPicture("fabricator/live_tooltips.png", L"SELFTEST_FABRICATOR_LIVE");
        const cv::Mat lists = testPicture("fabricator/lists.png", L"SELFTEST_FABRICATOR_LISTS");
        const bool there = lines && ptu.cols == 471 && ptu.rows == 1658 && live.cols == 471 && live.rows == 698 &&
                           lists.cols == 676 && lists.rows == 1007;
        allPassed &= check(there, "the kiosk's pictures (tests/fabricator, or the exe's own) and the line reader");
        if (!there) return;

        // Each tooltip cut round its box with the pointer, where it stood. The
        // PTU's pointer is the tip of the game's arrow; LIVE's pictures show
        // none, there it is set 18 pixels up and left of the box's corner, as
        // the arrow stands on the PTU's.
        struct Shot {
            const cv::Mat* sheet;
            Cut cut;
            int px, py;
            const char* picture;
            const char* name;
            KioskCertainty certainty;
        };
        const Shot shots[] = {
            {&ptu, {0, 471, 189, 1575, 456}, 1625, 506, "PTU 172244", "Demeco LMG Battery (100 cap)", KioskCertainty::Sure},
            {&ptu, {189, 471, 160, 1658, 458}, 1708, 508, "PTU 172246", "P4-AR Magazine (40 cap)", KioskCertainty::Sure},
            {&ptu, {349, 471, 160, 1859, 460}, 1909, 510, "PTU 172247", "S-38 Magazine (20 cap)", KioskCertainty::Sure},
            {&ptu, {509, 471, 160, 1590, 700}, 1640, 750, "PTU 172248", "Field Recon Suit Arms", KioskCertainty::Sure},
            {&ptu, {669, 471, 160, 1555, 918}, 1605, 968, "PTU 172249", "Field Recon Suit Core", KioskCertainty::Sure},
            {&ptu, {829, 471, 189, 1736, 903}, 1786, 953, "PTU 172250", "TrueDef-Pro Core Red/Silver", KioskCertainty::Sure},
            {&ptu, {1018, 471, 160, 1570, 1098}, 1620, 1148, "PTU 172251", "Field Recon Suit Helmet", KioskCertainty::Sure},
            {&ptu, {1178, 471, 160, 1587, 475}, 1637, 525, "PTU 172256", "Field Recon Suit Legs", KioskCertainty::Sure},
            {&ptu, {1338, 471, 160, 1543, 700}, 1593, 750, "PTU 172257", "S-38 Pistol", KioskCertainty::Sure},
            // P8-AR Rifle lies a letter away: likely, however well it reads
            {&ptu, {1498, 471, 160, 1592, 923}, 1642, 973, "PTU 172258", "P4-AR Rifle", KioskCertainty::Likely},
            {&live, {0, 471, 189, 643, 410}, 693, 460, "LIVE ammo", "Atzkav Sniper Rifle Battery (8 cap)", KioskCertainty::Sure},
            {&live, {189, 471, 189, 212, 508}, 262, 558, "LIVE ammo", "BR-2 Shotgun Magazine (12 cap)", KioskCertainty::Sure},
            {&live, {378, 471, 160, 358, 379}, 408, 429, "LIVE sidearms", "Arclight Pistol", KioskCertainty::Sure},
            {&live, {538, 471, 160, 613, 1012}, 663, 1062, "LIVE sidearms, all", "Arclight \"Nightstalker\" Pistol",
             KioskCertainty::Sure},
        };
        int sureWrong = 0, readings = 0;
        for (const Shot& shot : shots) {
            const int want = blueprintNamed(shot.name);
            bool ok = want >= 0;
            std::string seen;
            for (const double f : SCALES) {
                const cv::Mat screen = screenWith(*shot.sheet, {shot.cut}, f);
                const cv::Point pointer(static_cast<int>(std::lround(shot.px * f)), static_cast<int>(std::lround(shot.py * f)));
                const SCMiner::KioskTooltip tip = SCMiner::readKioskTooltip(screen, pointer, *lines);
                readings++;
                if (tip.certainty == KioskCertainty::Sure && tip.blueprint != want) sureWrong++;
                const bool right = tip.blueprint == want && tip.certainty == shot.certainty;
                ok &= right;
                if (!right) {
                    seen += " " + std::to_string(f).substr(0, 4) + ": " + (tip.name.empty() ? "-" : tip.name) + " " +
                            sureName(tip.certainty) + " (" + tip.why + ")";
                }
            }
            allPassed &= check(ok, std::string(shot.picture) + ": the tooltip names " + shot.name + " " +
                                       sureName(shot.certainty) + " at 1, 0.75 and 1.25 times the size" +
                                       (seen.empty() ? "" : " - got" + seen));
        }
        allPassed &= check(sureWrong == 0 && readings == 42,
                           "...and none of the 42 readings is sure of another blueprint (" + std::to_string(sureWrong) +
                               ")");

        // The list: its first section's bar with the filter row over it and
        // the page counter under the list, cut out and put back where they
        // stood. On LIVE's sidearms the Owned filter is off: all blueprints.
        struct ListShot {
            Cut filter, counter;
            const char* picture;
            KioskFilter owned;
            int page, pages;
        };
        const ListShot listShots[] = {
            {{0, 676, 123, 1508, 303}, {123, 676, 129, 1508, 1246}, "PTU, page 1", KioskFilter::On, 1, 2},
            {{252, 676, 123, 1508, 303}, {375, 676, 129, 1508, 1246}, "PTU, page 2", KioskFilter::On, 2, 2},
            {{504, 670, 124, 156, 256}, {628, 670, 128, 156, 1190}, "LIVE ammo", KioskFilter::On, 1, 35},
            {{756, 668, 124, 150, 196}, {880, 668, 127, 150, 1127}, "LIVE sidearms, all", KioskFilter::Off, 1, 11},
        };
        for (const ListShot& shot : listShots) {
            bool ok = true;
            std::string seen;
            for (const double f : SCALES) {
                const cv::Mat screen = screenWith(lists, {shot.filter, shot.counter}, f);
                const SCMiner::KioskList list = SCMiner::readKioskList(screen, *lines);
                const bool right = list.found && list.owned == shot.owned && list.page == shot.page &&
                                   list.pages == shot.pages;
                ok &= right;
                if (!right) {
                    seen += " " + std::to_string(f).substr(0, 4) + ": " + (list.found ? "found" : "none") + " owned " +
                            std::to_string(static_cast<int>(list.owned)) + " page " + std::to_string(list.page) + "/" +
                            std::to_string(list.pages);
                }
            }
            allPassed &= check(ok, std::string(shot.picture) + ": the list, Owned " +
                                       (shot.owned == KioskFilter::On ? "on" : "off") + ", page " +
                                       std::to_string(shot.page) + "/" + std::to_string(shot.pages) +
                                       " at 1, 0.75 and 1.25 times the size" + (seen.empty() ? "" : " - got" + seen));
        }

        // The whole reading as the app makes it: the PTU's first page with the
        // tooltip of its first tile. A tooltip of another size than the list's
        // (0.58 of its bar's width on both kiosks) is likely at most.
        {
            const Shot& demeco = shots[0];
            const ListShot& page1 = listShots[0];
            auto whole = [&](double g) {
                cv::Mat screen = screenWith(lists, {page1.filter, page1.counter}, 1.0);
                // the tooltip's cut scaled by g about the pointer, 50 pixels in
                const int at = static_cast<int>(std::lround(50 * g));
                putOn(screen, *demeco.sheet, demeco.cut, g, demeco.px - at, demeco.py - at);
                return SCMiner::readFabricatorKiosk(screen, cv::Point(demeco.px, demeco.py), *lines);
            };
            const SCMiner::KioskReading same = whole(1.0), larger = whole(1.25);
            const int want = blueprintNamed(demeco.name);
            const bool listRead = same.list.found && same.list.owned == KioskFilter::On && same.list.page == 1 &&
                                  same.list.pages == 2;
            allPassed &= check(listRead && same.tooltip.blueprint == want &&
                                   same.tooltip.certainty == KioskCertainty::Sure,
                               "the whole reading: the PTU's list, Owned on, page 1/2, and its tooltip sure of " +
                                   std::string(demeco.name) + " (" + same.tooltip.why + ")");
            allPassed &= check(larger.list.found && larger.tooltip.blueprint == want &&
                                   larger.tooltip.certainty == KioskCertainty::Likely,
                               "...a tooltip a quarter larger than the list's own is likely only (" +
                                   larger.tooltip.why + ")");
        }

        // Nothing where there is no kiosk or no tooltip at the pointer: a scan
        // panel's picture, the pointer on it; a tooltip with the pointer a box
        // further down than where the game sets it
        const cv::Mat panel = testPicture("scanpanel/panel_prospector_1440.png", L"SELFTEST_PROSPECTOR");
        bool nothing = !panel.empty() && panel.cols <= 5000 && panel.rows <= 1400;
        if (nothing) {
            const cv::Mat screen = onBlackScreen(panel, 60, 20, cv::Size(5120, 1440));
            const SCMiner::KioskReading none =
                SCMiner::readFabricatorKiosk(screen, cv::Point(60 + panel.cols / 2, 20 + panel.rows / 2), *lines);
            nothing = !none.list.found && !none.tooltip.found && none.tooltip.blueprint < 0;
        }
        const SCMiner::KioskTooltip away =
            SCMiner::readKioskTooltip(screenWith(ptu, {shots[1].cut}, 1.0), cv::Point(1708, 708), *lines);
        nothing &= !away.found && away.blueprint < 0;
        allPassed &= check(nothing, "...no list and no tooltip on a scan panel's picture, and no tooltip where the "
                                    "pointer stands a box away from it");
    }();
}

}  // namespace selftest_detail
