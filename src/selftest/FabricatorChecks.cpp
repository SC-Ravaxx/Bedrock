// The self-test of the fabrication kiosk read off the screen (FabricatorKiosk):
// a tooltip's lines named as a blueprint, the page counter's figures, and cuts
// of the player's pictures - ten of the PTU's kiosk (5.0, 29 November 2026, as
// the app saw them) and four of LIVE's (4.10, 18 November) - each read where it
// stood on the screen, and scaled to 0.75 and 1.25 as a kiosk seen from
// further away or nearer. Then what the app does with it (FabricatorWatch):
// when it looks, what it marks and counts, the foot's words, and the library's
// new source in a data folder of the check's own.
#include "SelfTestSupport.h"

#include "FabricatorKiosk.h"
#include "FabricatorWatch.h"

namespace {

using SCMiner::KioskCertainty;
using SCMiner::KioskFilter;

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

// A reading as the app's look would hand it back, made up: the list found or
// not with its filter, and a tooltip naming a blueprint (-1 none) so surely
SCMiner::KioskReading madeUp(bool list, KioskFilter owned, int blueprint, KioskCertainty certainty) {
    SCMiner::KioskReading r;
    r.list.found = list;
    if (list) r.list.bar = cv::Rect(1508, 330, 616, 34);
    r.list.owned = owned;
    r.tooltip.found = blueprint >= 0;
    r.tooltip.blueprint = blueprint;
    r.tooltip.certainty = blueprint >= 0 ? certainty : KioskCertainty::None;
    return r;
}

// What the app does with the kiosk, with made-up readings and its own clock:
// when it looks, what it marks and counts, what the foot says, where the
// pointer is on the picture, and the recipe card's line
void checkFabricatorWatch(bool& allPassed) {
    using SCMiner::FabricatorWatch;
    using Clock = FabricatorWatch::Clock;
    const Clock::time_point t0 = Clock::now();
    auto at = [&](int ms) { return t0 + std::chrono::milliseconds(ms); };
    const int up = FabricatorWatch::UP_MS, after = FabricatorWatch::RESULT_MS;
    const int arclight = blueprintRow("Arclight Pistol"), s38 = blueprintRow("S-38 Pistol"),
              p4 = blueprintRow("P4-AR Rifle");
    const cv::Rect bar(1508, 330, 616, 34);
    {
        FabricatorWatch w;
        bool timing = w.lookNow(at(0), false) && !w.lookNow(at(0), true);
        w.looked(at(0));
        timing &= !w.lookNow(at(999), false) && w.lookNow(at(1000), false);
        // the list up with Owned on: one look after the other
        w.looked(at(1000));
        w.take(madeUp(true, KioskFilter::On, -1, KioskCertainty::None), at(1300));
        timing &= !w.lookNow(at(1299), false) && w.lookNow(at(1300), false) && !w.lookNow(at(1300), true);
        // ...looked for where its bar stood while it is up, anywhere once it is gone
        timing &= w.lastBar(at(1300 + up)) == bar && w.lastBar(at(1301 + up)).area() == 0;
        // ...once a second again when it is gone, or with the filter off
        w.looked(at(1300 + up));
        timing &= !w.lookNow(at(1801 + up), false) && w.lookNow(at(2300 + up), false);
        const int t = 2300 + up;
        w.looked(at(t));
        w.take(madeUp(true, KioskFilter::Off, -1, KioskCertainty::None), at(t + 100));
        timing &= !w.lookNow(at(t + 500), false) && w.lookNow(at(t + 1000), false);
        allPassed &= check(timing, "Fabricator: a look once a second, none while one is read; one after the other "
                                   "(0.3 s apart) while the list is up with Owned on, near where its bar stood");
    }
    {
        auto marks = [&](bool list, KioskFilter owned, KioskCertainty c) {
            return FabricatorWatch::toMark(madeUp(list, owned, arclight, c));
        };
        const bool only = marks(true, KioskFilter::On, KioskCertainty::Sure) == arclight &&
                          marks(true, KioskFilter::On, KioskCertainty::Likely) < 0 &&
                          marks(true, KioskFilter::On, KioskCertainty::None) < 0 &&
                          marks(true, KioskFilter::Off, KioskCertainty::Sure) < 0 &&
                          marks(true, KioskFilter::Unknown, KioskCertainty::Sure) < 0 &&
                          marks(false, KioskFilter::On, KioskCertainty::Sure) < 0 &&
                          FabricatorWatch::readsTooltip(madeUp(true, KioskFilter::On, -1, KioskCertainty::None).list) &&
                          !FabricatorWatch::readsTooltip(madeUp(true, KioskFilter::Off, -1, KioskCertainty::None).list) &&
                          !FabricatorWatch::readsTooltip(madeUp(true, KioskFilter::Unknown, -1, KioskCertainty::None).list) &&
                          !FabricatorWatch::readsTooltip(madeUp(false, KioskFilter::On, -1, KioskCertainty::None).list);
        allPassed &= check(only, "...the tooltip read only where the list shows the Owned filter on, and only a sure "
                                 "name marked - never a likely one, never with the filter off or not known");
    }
    {
        // a visit: Arclight new, again (the library has it now), the S-38 owned
        // already, the P4-AR likely; then away and back while the count still
        // shows, and back once it has gone
        FabricatorWatch v;
        auto take = [&](int ms, int blueprint, KioskCertainty c, bool fresh) {
            const int b = v.take(madeUp(true, KioskFilter::On, blueprint, c), at(ms));
            if (b >= 0) v.marked(b, fresh);
            return b;
        };
        bool counts = take(0, arclight, KioskCertainty::Sure, true) == arclight &&
                      take(600, arclight, KioskCertainty::Sure, false) == arclight &&
                      take(1200, s38, KioskCertainty::Sure, false) == s38 &&
                      take(1800, p4, KioskCertainty::Likely, false) < 0;
        counts &= v.readCount() == 2 && v.freshCount() == 1;
        v.take(madeUp(false, KioskFilter::Unknown, -1, KioskCertainty::None), at(2400));   // a look that missed it
        counts &= v.readCount() == 2 && v.freshCount() == 1;
        take(1800 + up + after, s38, KioskCertainty::Sure, false);
        counts &= v.readCount() == 2 && v.freshCount() == 1;
        take(1800 + 2 * (up + after) + 1, s38, KioskCertainty::Sure, false);
        counts &= v.readCount() == 1 && v.freshCount() == 0;
        allPassed &= check(counts, "...a visit counts each blueprint read sure once, and the new ones among them; a "
                                   "list seen again while its count still shows goes on with it, later one starts anew");
    }
    {
        const std::wstring dot = L"  \u00B7  ", reading = L"Reading the fabricator" + dot,
                           left = L"Fabricator read" + dot;
        using SCMiner::fabricatorFootWords;
        const bool words =
            fabricatorFootWords(true, KioskFilter::On, 0, 0) == reading + L"Point at each blueprint" &&
            fabricatorFootWords(true, KioskFilter::On, 1, 0) == reading + L"1 blueprint read, none new" &&
            fabricatorFootWords(true, KioskFilter::On, 4, 0) == reading + L"4 blueprints read, none new" &&
            fabricatorFootWords(true, KioskFilter::On, 4, 1) == reading + L"1 new blueprint marked" &&
            fabricatorFootWords(true, KioskFilter::On, 7, 3) == reading + L"3 new blueprints marked" &&
            fabricatorFootWords(true, KioskFilter::Off, 0, 0) == reading + L"Turn on the Owned filter" &&
            fabricatorFootWords(true, KioskFilter::Off, 7, 3) ==
                reading + L"3 new blueprints marked" + dot + L"Turn on the Owned filter" &&
            fabricatorFootWords(true, KioskFilter::Unknown, 0, 0) == L"Reading the fabricator" &&
            fabricatorFootWords(false, KioskFilter::On, 7, 3) == left + L"3 new blueprints marked" &&
            fabricatorFootWords(false, KioskFilter::Off, 4, 0) == left + L"4 blueprints read, none new" &&
            fabricatorFootWords(false, KioskFilter::On, 0, 0).empty();
        // ...and as the clock goes: at the kiosk, then the count for a while
        // after leaving it, then nothing
        FabricatorWatch f;
        bool clock = f.footWords(at(0)).empty();
        f.take(madeUp(true, KioskFilter::On, -1, KioskCertainty::None), at(0));
        clock &= f.footWords(at(100)) == reading + L"Point at each blueprint";
        const int b = f.take(madeUp(true, KioskFilter::On, arclight, KioskCertainty::Sure), at(600));
        f.marked(b, true);
        clock &= f.footWords(at(600 + up)) == reading + L"1 new blueprint marked" &&
                 f.footWords(at(601 + up)) == left + L"1 new blueprint marked" &&
                 f.footWords(at(600 + up + after)) == left + L"1 new blueprint marked" &&
                 f.footWords(at(601 + up + after)).empty();
        allPassed &= check(words && clock, "...the foot's words: at the kiosk what it reads and marks or the filter to "
                                           "turn on, for 10 s after leaving the visit's count, then nothing");
    }
    {
        // Arclight new, the S-38, Arclight again; then twelve more
        using Reads = std::vector<SCMiner::FabricatorFoot::Read>;
        FabricatorWatch f;
        auto read = [&](int ms, int blueprint, bool fresh) {
            f.marked(f.take(madeUp(true, KioskFilter::On, blueprint, KioskCertainty::Sure), at(ms)), fresh);
        };
        read(0, arclight, true);
        read(300, s38, false);
        read(600, arclight, false);
        bool list = f.foot(at(600)).last == Reads{{arclight, true}, {s38, false}};
        Reads latest;
        for (int b = 0; b < 12; b++) {
            read(900 + 300 * b, b, b == 11);
            latest.insert(latest.begin(), {b, b == 11});
        }
        latest.resize(FabricatorWatch::FOOT_READS);
        list &= f.readCount() == 14 && f.foot(at(4200)).last == latest;
        list &= f.foot(at(4200 + up + after)).last == latest && f.foot(at(4201 + up + after)) == SCMiner::FabricatorFoot{};
        allPassed &= check(list, "...and over them the ten blueprints read last, the latest first and each once, the new "
                                 "ones marked, as long as the words stand");
    }
    {
        cv::Point p;
        const cv::Rect screen(0, 0, 5120, 1440);
        const cv::Size picture(5120, 1440);
        // the game on the lower of two monitors, the virtual screen from y -1440
        bool pointer = SCMiner::pointerInPicture(1625, 506, screen, picture, p) && p == cv::Point(1625, 506);
        pointer &= !SCMiner::pointerInPicture(1625, -300, screen, picture, p);
        // ...a window of the game left of the main monitor
        const cv::Rect window(-2560, 100, 1920, 1080);
        pointer &= SCMiner::pointerInPicture(-2000, 300, window, cv::Size(1920, 1080), p) && p == cv::Point(560, 200);
        pointer &= !SCMiner::pointerInPicture(-640, 300, window, cv::Size(1920, 1080), p) &&
                   !SCMiner::pointerInPicture(-2000, 99, window, cv::Size(1920, 1080), p);
        allPassed &= check(pointer, "...the pointer on the game's picture: the screen's point less the viewport's top "
                                    "left, on any monitor; none where it is off the picture");
    }
    {
        // Whether Windows' pointer follows the game's arrow at the kiosk: the
        // console's line says where the pointer was and where the box, once
        // for each tooltip and way it was found; a snapshot's note where
        // GetCursorPos had the pointer
        using SCMiner::fabricatorConsoleWords;
        using SCMiner::KioskTooltipAt;
        const int truedef = blueprintRow("TrueDef-Pro Core Red/Silver");
        SCMiner::KioskReading r;
        r.list.found = true;
        r.list.owned = KioskFilter::On;
        r.tooltip.found = true;
        r.tooltip.box = cv::Rect(1804, 973, 356, 72);
        r.tooltip.blueprint = truedef;
        r.tooltip.name = "TrueDef-Pro Core Red/Silver";
        r.tooltip.certainty = KioskCertainty::Sure;
        r.pointer = cv::Point(1786, 953);
        r.tooltipAt = KioskTooltipAt::Pointer;
        bool words = fabricatorConsoleWords(r, truedef, true) ==
                     "TrueDef-Pro Core Red/Silver: owned, seen at the kiosk - pointer 1786,953, tooltip at 1804,973";
        SCMiner::KioskReading beside = r;
        beside.pointer = cv::Point(2560, 720);
        beside.tooltipAt = KioskTooltipAt::BesideList;
        words &= fabricatorConsoleWords(beside, truedef, false) ==
                 "TrueDef-Pro Core Red/Silver: owned already - pointer 2560,720, no tooltip there; found beside the "
                 "list at 1804,973";
        SCMiner::KioskReading likely = beside;
        likely.pointer = cv::Point(-1, -1);
        likely.tooltip.box = cv::Rect(1660, 991, 359, 44);
        likely.tooltip.blueprint = p4;
        likely.tooltip.name = "P4-AR Rifle";
        likely.tooltip.certainty = KioskCertainty::Likely;
        words &= fabricatorConsoleWords(likely, -1, false) ==
                 "P4-AR Rifle: not sure, not marked - no pointer; tooltip found beside the list at 1660,991";
        SCMiner::KioskReading none;
        none.list = r.list;
        none.pointer = cv::Point(2560, 720);
        none.boxesBesideList = 0;
        words &= fabricatorConsoleWords(none, -1, false) == "no tooltip - pointer 2560,720";
        SCMiner::KioskReading two = none;
        two.pointer = cv::Point(-1, -1);
        two.boxesBesideList = 2;
        words &= fabricatorConsoleWords(two, -1, false) == "no tooltip read, 2 boxes beside the list like one - no pointer";
        FabricatorWatch w;
        SCMiner::KioskReading moved = beside;
        moved.pointer += cv::Point(40, 30);
        moved.tooltip.box += cv::Point(40, 30);
        const bool once = !w.consoleLine(beside, truedef, false).empty() && w.consoleLine(beside, truedef, false).empty() &&
                          w.consoleLine(moved, truedef, false).empty() && !w.consoleLine(none, -1, false).empty() &&
                          !w.consoleLine(beside, truedef, false).empty() && !w.consoleLine(r, truedef, false).empty();
        const cv::Rect screen(0, 0, 5120, 1440);
        const std::string lead = "pointer (GetCursorPos): ";
        const bool note =
            SCMiner::snapshotPointerWords(true, 1786, 953, screen) == lead + "1786,953 on the screen, 1786,953 in the picture" &&
            SCMiner::snapshotPointerWords(true, 2600, -500, screen) == lead + "2600,-500 on the screen, off the picture" &&
            SCMiner::snapshotPointerWords(true, -2000, 300, cv::Rect(-2560, 100, 1920, 1080)) ==
                lead + "-2000,300 on the screen, 560,200 in the picture" &&
            SCMiner::snapshotPointerWords(false, 0, 0, screen) == lead + "not known";
        allPassed &= check(words && once && note,
                           "...the console says for a tooltip where the pointer was and where its box - at the "
                           "pointer or found beside the list - once each; a snapshot's note where GetCursorPos had the "
                           "pointer on the screen and in the picture");
    }
    {
        const std::wstring click = L"  \u00B7  Click to untick";
        using SCMiner::MinerGUI;
        const bool line = MinerGUI::ownedSinceWords(L"2026-11-29 18:05 (kiosk)") ==
                              L"Seen at the fabricator 2026-11-29" + click &&
                          MinerGUI::ownedSinceWords(L"2026-03-26 21:17") == L"Since 2026-03-26" + click &&
                          MinerGUI::ownedSinceWords(L"2026-11-02 10:00 (by hand)") ==
                              L"Ticked manually 2026-11-02" + click &&
                          MinerGUI::ownedSinceWords(L"2026-10-01 12:00 (assumed)") ==
                              L"Assumed - Contract paid none on 2026-10-01" + click &&
                          MinerGUI::ownedSinceWords(L"(start)") == L"Known from start" + click;
        allPassed &= check(line, "...the recipe card's line for a blueprint seen at the fabricator, beside the log's, "
                                 "the hand's and the assumed one's");
    }
}

// The library's new source, in a data folder of the check's own: what the
// kiosk marks, what it leaves, the file written and read back, and the log's
// line taking over
void checkKioskSource(bool& allPassed) {
    namespace fs = std::filesystem;
    const TempFolder temp("kiosk");
    temp.made();
    const int fromLog = blueprintRow("S-38 Pistol"), missing = blueprintRow("Arclight Pistol"),
              byHand = blueprintRow("Field Recon Suit Arms"), assumed = blueprintRow("Field Recon Suit Core"),
              unticked = blueprintRow("Field Recon Suit Legs");
    if (fromLog < 0 || missing < 0 || byHand < 0 || assumed < 0 || unticked < 0) {
        allPassed &= check(false, "Fabricator: the five blueprints the kiosk's marks are checked with are in the tables");
        return;
    }
    writeFile(temp.path() / SCMiner::BlueprintLibrary::FILE_NAME,
              "owned\t2026-03-26 21:17\tS-38 Pistol\tlog\n"
              "owned\t2026-11-02 10:00\tField Recon Suit Arms\thand\n"
              "owned\t2026-10-01 12:00\tField Recon Suit Core\tassumed: ship in distress\n"
              "not-owned\t2026-11-20 09:00\tfield recon suit legs\thand\n");
    const DataFolder ownData(temp.path());
    bool marked = false, kept = false, back = false, logged = false;
    {
        SCMiner::BlueprintLibrary lib;
        lib.load();
        const bool before = lib.owned(fromLog) && !lib.owned(missing) && !lib.owned(unticked) && lib.owned(assumed);
        marked = before && lib.seenAtKiosk(missing) && !lib.seenAtKiosk(missing) && !lib.seenAtKiosk(fromLog) &&
                 !lib.seenAtKiosk(byHand) && !lib.seenAtKiosk(assumed) && lib.seenAtKiosk(unticked) &&
                 !lib.seenAtKiosk(-1);
        const std::vector<std::string> stamps = lib.stamps();
        const std::string seen = stamps[missing];
        kept = lib.sourceOf(missing) == "kiosk" && lib.sourceOf(unticked) == "kiosk" && lib.owned(unticked) &&
               lib.sourceOf(fromLog) == "log" && stamps[fromLog] == "2026-03-26 21:17" &&
               lib.sourceOf(byHand) == "hand" && lib.sourceOf(assumed) == "kiosk" && seen.size() == 24 &&
               seen.substr(16) == " (kiosk)";
    }
    {
        SCMiner::BlueprintLibrary lib;
        lib.load();
        // the five of the file; the blueprints every player starts with are
        // owned beside them, unless the file names them
        int fromFile = 0;
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
            if (lib.owned(b) && lib.sourceOf(b) != "start") fromFile++;
        }
        back = lib.sourceOf(missing) == "kiosk" && lib.sourceOf(unticked) == "kiosk" && lib.sourceOf(fromLog) == "log" &&
               lib.sourceOf(byHand) == "hand" && fromFile == 5;
        SCMiner::ContractScan scan;
        lib.feedLine(gamelog::at("2026-08-27", "22:10:00") + gamelog::receivedBlueprint("Arclight Pistol"), scan);
        logged = lib.sourceOf(missing) == "log" && lib.stamps()[missing] == "2026-08-27 22:10";
    }
    allPassed &= check(marked && kept, "Fabricator: a blueprint seen at the kiosk is owned, new where it was not - one "
                                       "ticked off by hand too; the log's and the hand's stay as they are, an assumed "
                                       "one is seen now");
    allPassed &= check(back && logged, "...written to the library's file and read back as seen at the kiosk; a log line "
                                       "for it later names when it came");
}

// A screen in another light: each level v as 255 (v/255)^gamma, times gain
cv::Mat inOtherLight(const cv::Mat& screen, double gain, double gamma) {
    cv::Mat levels(1, 256, CV_8U);
    for (int v = 0; v < 256; v++) {
        levels.at<uchar>(0, v) = cv::saturate_cast<uchar>(255.0 * std::pow(v / 255.0, gamma) * gain);
    }
    cv::Mat out;
    cv::LUT(screen, levels, out);
    return out;
}

// The kiosk in any light: the PTU's kiosk in a dark room (snapshots of 22:54,
// 2-2.5 times as dark as at 17:22 - the bar's green 21 for 49), found by its
// bar standing out of its ground and read once its part is brought to the
// light the reader was measured in; the PTU's and the dark room's made darker
// and lighter still; nothing in the dark where there is nothing
void checkKioskLight(bool& allPassed, const cv::Mat& ptu, const cv::Mat& lists, SCMiner::TextLineReader& lines) {
    const cv::Mat dark = testPicture("fabricator/dark_room.png", L"SELFTEST_FABRICATOR_DARK");
    if (dark.cols != 676 || dark.rows != 572) {
        allPassed &= check(false, "the kiosk in a dark room's picture (tests/fabricator/dark_room.png)");
        return;
    }
    struct Tip {
        Cut cut;
        int px, py;
        const char* name;
    };
    const Tip f55{{0, 471, 160, 1600, 446}, 1650, 496, "F55 LMG Magazine (150 cap)"};
    const Tip orc{{160, 471, 160, 1585, 466}, 1635, 516, "ORC-mkX Core Woodland"};
    const Cut darkFilter{320, 676, 123, 1508, 303}, darkCounter{443, 676, 129, 1508, 1246};
    // a screen of the dark room's list with a tooltip (or none), at a size
    auto darkScreen = [&](const Tip* tip, double f) {
        cv::Mat screen = screenWith(dark, {darkFilter, darkCounter}, f);
        if (tip) {
            putOn(screen, dark, tip->cut, f, static_cast<int>(std::lround(tip->cut.x * f)),
                  static_cast<int>(std::lround(tip->cut.y * f)));
        }
        return screen;
    };
    auto at = [](int x, int y, double f) {
        return cv::Point(static_cast<int>(std::lround(x * f)), static_cast<int>(std::lround(y * f)));
    };
    {
        bool ok = true;
        std::string seen;
        for (const double f : SCALES) {
            for (const Tip* tip : {&f55, &orc}) {
                const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(darkScreen(tip, f), at(tip->px, tip->py, f), lines);
                const bool right = r.list.found && r.list.owned == KioskFilter::On && r.list.page == 1 &&
                                   r.list.pages == 2 && r.list.gain > 2.1 && r.list.gain < 2.6 &&
                                   r.tooltip.blueprint == blueprintRow(tip->name) &&
                                   r.tooltip.certainty == KioskCertainty::Sure;
                ok &= right;
                if (!right) {
                    seen += " " + std::to_string(f).substr(0, 4) + ": list " + (r.list.found ? "found" : "none") +
                            " light x" + std::to_string(r.list.gain).substr(0, 4) + ", " +
                            (r.tooltip.name.empty() ? "-" : r.tooltip.name) + " " + sureName(r.tooltip.certainty) + " (" +
                            r.tooltip.why + ")";
                }
            }
            // ...the pointer between the tiles, as on the snapshot of 22:54:15
            const SCMiner::KioskReading none = SCMiner::readFabricatorKiosk(darkScreen(nullptr, f), at(1814, 576, f), lines);
            const bool right = none.list.found && none.list.owned == KioskFilter::On && !none.tooltip.found &&
                               none.tooltip.blueprint < 0 && none.boxesBesideList == 0;
            ok &= right;
            if (!right) seen += " " + std::to_string(f).substr(0, 4) + ": between the tiles " + none.tooltip.why;
        }
        // ...and the app's look marks it
        const SCMiner::KioskReading look = SCMiner::FabricatorWatch::look(darkScreen(&f55, 1.0), at(f55.px, f55.py, 1.0),
                                                                          lines, cv::Rect());
        ok &= SCMiner::FabricatorWatch::toMark(look) == blueprintRow(f55.name);
        allPassed &= check(ok, "Fabricator, the kiosk in a dark room (PTU 22:54, the bar's green 21 for 49): the list "
                               "found by its bar standing out of its ground, Owned on, page 1/2, its part brought to "
                               "the light of 17:22 (x2.3); F55 LMG Magazine (150 cap) and ORC-mkX Core Woodland sure, "
                               "nothing with the pointer between the tiles, at 1, 0.75 and 1.25 times the size; the "
                               "app's look marks F55" + seen);
    }
    {
        // The light rule: a kiosk within a tenth of 17:22's light read as it
        // is - the picture itself, not a copy; the dark room's only its part
        const cv::Mat ptuScreen = screenWith(lists, {Cut{0, 676, 123, 1508, 303}, Cut{123, 676, 129, 1508, 1246}}, 1.0);
        const SCMiner::KioskList ptuList = SCMiner::readKioskList(ptuScreen, lines);
        const cv::Mat darkOne = darkScreen(&f55, 1.0);
        const SCMiner::KioskList darkList = SCMiner::readKioskList(darkOne, lines);
        const cv::Mat lit = SCMiner::kioskInLight(darkOne, darkList);
        bool rule = ptuList.found && ptuList.gain == 1.0 && SCMiner::kioskInLight(ptuScreen, ptuList).data == ptuScreen.data;
        rule &= darkList.found && lit.data != darkOne.data;
        if (rule) {
            // the bar's teal right of its heading at 17:22's green now, the
            // picture's far corner as it was
            const cv::Rect& b = darkList.bar;
            const cv::Vec3b barThen = darkOne.at<cv::Vec3b>(b.y + b.height / 2, b.x + b.width * 3 / 4);
            const cv::Vec3b barNow = lit.at<cv::Vec3b>(b.y + b.height / 2, b.x + b.width * 3 / 4);
            rule &= barThen[1] >= 18 && barThen[1] <= 24 && std::abs(barNow[1] - 49) <= 3 &&
                    lit.at<cv::Vec3b>(5, 5000) == darkOne.at<cv::Vec3b>(5, 5000);
        }
        allPassed &= check(rule, "...the light rule: a kiosk within a tenth of 17:22's light is read as it is, the "
                                 "picture itself; the dark room's part brought to it, the bar's green 21 to 49, the "
                                 "rest of the picture as it was");
    }
    {
        // The 17:22 kiosk further away and darker: its first bar at three
        // quarters of the size over the tiles below it, made 0.3 and 0.45
        // times as light - the heading on the bar too dark for paleOf's
        // level, counted in by standing over the bar's green
        const cv::Mat tiles = testPicture("fabricator/ptu_tiles.png", L"SELFTEST_FABRICATOR_TILES");
        bool ok = tiles.cols == 676 && tiles.rows == 330;
        if (ok) {
            const cv::Mat screen = screenWith(tiles, {Cut{0, 676, 330, 1508, 303}}, 0.75);
            for (const double gain : {0.3, 0.45}) {
                const SCMiner::KioskList list = SCMiner::readKioskList(inOtherLight(screen, gain, 1.0), lines);
                ok &= list.found && list.owned == KioskFilter::On && list.gain > 1.0;
            }
        }
        allPassed &= check(ok, "...the PTU's kiosk of 17:22 at three quarters of the size, made 0.3 and 0.45 times as "
                               "light (tests/fabricator/ptu_tiles.png): its bar found over the tiles with the heading "
                               "counted in, Owned on");
    }
    {
        // Lighter and darker still: each channel times 0.3 to 1.4, and the
        // levels darkened as the dark room darkens them (a gamma of 1.5) - the
        // PTU's first page with Demeco's tooltip, and the dark room with F55's
        struct Light {
            double gain, gamma;
        };
        const Light lights[] = {{0.3, 1.0}, {0.45, 1.0}, {0.7, 1.0}, {1.4, 1.0}, {1.0, 1.5}};
        const Cut demeco{0, 471, 189, 1575, 456};
        cv::Mat ptuScreen = screenWith(lists, {Cut{0, 676, 123, 1508, 303}, Cut{123, 676, 129, 1508, 1246}}, 1.0);
        putOn(ptuScreen, ptu, demeco, 1.0, demeco.x, demeco.y);
        const cv::Mat darkOne = darkScreen(&f55, 1.0);
        int readings = 0, sureWrong = 0;
        bool ok = true;
        std::string seen;
        for (const Light& light : lights) {
            struct Case {
                const cv::Mat* screen;
                cv::Point pointer;
                const char* name;
            };
            const Case cases[] = {{&ptuScreen, cv::Point(1625, 506), "Demeco LMG Battery (100 cap)"},
                                  {&darkOne, cv::Point(f55.px, f55.py), f55.name}};
            for (const Case& c : cases) {
                const SCMiner::KioskReading r =
                    SCMiner::readFabricatorKiosk(inOtherLight(*c.screen, light.gain, light.gamma), c.pointer, lines);
                readings++;
                const int want = blueprintRow(c.name);
                if (r.tooltip.certainty == KioskCertainty::Sure && r.tooltip.blueprint != want) sureWrong++;
                const bool right = r.list.found && r.list.owned == KioskFilter::On && r.tooltip.blueprint == want &&
                                   r.tooltip.certainty == KioskCertainty::Sure;
                ok &= right;
                if (!right) {
                    seen += " " + std::string(c.name).substr(0, 6) + " x" + std::to_string(light.gain).substr(0, 4) +
                            " ^" + std::to_string(light.gamma).substr(0, 3) + ": list " + (r.list.found ? "found" : "none") +
                            ", " + (r.tooltip.name.empty() ? "-" : r.tooltip.name) + " " + sureName(r.tooltip.certainty) +
                            " (" + r.tooltip.why + ")";
                }
            }
        }
        allPassed &= check(ok && sureWrong == 0 && readings == 10,
                           "...in any light: the PTU's first page with Demeco LMG Battery (100 cap) and the dark room "
                           "with F55 LMG Magazine (150 cap), each channel times 0.3, 0.45, 0.7 and 1.4 and darkened "
                           "by a gamma of 1.5 - the list and the same name sure each time, none of the 10 sure of "
                           "another (" + std::to_string(sureWrong) + ")" + seen);
    }
    {
        // The X the kiosk showed (ORC-mkX Core Woodland in the dark room): in
        // both readings at least the margin less likely written with S or T -
        // what Cryo-Star SL and XL, QuadraCell MT and MX are weighed on
        double least = 1e9;
        int weighed = 0;
        for (const double f : SCALES) {
            const cv::Mat screen = darkScreen(&orc, f);
            const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(screen, at(orc.px, orc.py, f), lines);
            const cv::Mat lit = SCMiner::kioskInLight(screen, r.list);
            for (const std::vector<SCMiner::KioskPiece>* pieces : {&r.tooltip.firstPieces, &r.tooltip.secondPieces}) {
                for (const SCMiner::KioskPiece& piece : *pieces) {
                    const size_t x = piece.text.find("mkX");
                    if (x == std::string::npos || (piece.where & cv::Rect(0, 0, lit.cols, lit.rows)) != piece.where) continue;
                    const cv::Mat p = lines.probabilities(lit(piece.where));
                    std::vector<int> classes;
                    if (p.empty() || !lines.classesOf(piece.text, classes)) continue;
                    const double asRead = SCMiner::TextLineReader::logLikelihood(p, classes);
                    for (const char other : {'S', 'T'}) {
                        std::string text = piece.text;
                        text[x + 2] = other;
                        if (!lines.classesOf(text, classes)) continue;
                        least = (std::min)(least, asRead - SCMiner::TextLineReader::logLikelihood(p, classes));
                        weighed++;
                    }
                }
            }
        }
        allPassed &= check(weighed >= 12 && least >= SCMiner::kioskNeighbourMargin(),
                           "...the X the kiosk showed, ORC-mkX in the dark room: written with S or T at least " +
                               std::to_string(SCMiner::kioskNeighbourMargin()).substr(0, 4) +
                               " less likely in both readings at 1, 0.75 and 1.25 times the size (" +
                               std::to_string(weighed) + " weighed, the least " + std::to_string(least).substr(0, 5) +
                               ") - so X is one of the letters seen");
    }
    {
        // Nothing in the dark where there is nothing: a screen of dark teal
        // noise, a scan panel's picture made dark and light, and the PTU's
        // list without a tooltip made dark - a list, no tooltip
        cv::Mat noise(1440, 5120, CV_8UC3);
        cv::RNG rng(1129);
        rng.fill(noise, cv::RNG::NORMAL, cv::Scalar(10, 10, 3), cv::Scalar(2, 2, 2));
        bool nothing = SCMiner::findKioskBars(noise).empty();
        const SCMiner::KioskReading inNoise = SCMiner::readFabricatorKiosk(noise, cv::Point(2560, 720), lines);
        nothing &= !inNoise.list.found && inNoise.tooltip.blueprint < 0;
        const cv::Mat panel = testPicture("scanpanel/panel_prospector_1440.png", L"SELFTEST_PROSPECTOR");
        nothing &= !panel.empty() && panel.cols <= 5000 && panel.rows <= 1400;
        if (nothing) {
            const cv::Mat screen = onBlackScreen(panel, 60, 20, cv::Size(5120, 1440));
            for (const double gain : {0.3, 1.4}) {
                const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(
                    inOtherLight(screen, gain, 1.0), cv::Point(60 + panel.cols / 2, 20 + panel.rows / 2), lines);
                nothing &= !r.list.found && r.tooltip.blueprint < 0;
            }
        }
        const cv::Mat bare = screenWith(lists, {Cut{0, 676, 123, 1508, 303}, Cut{123, 676, 129, 1508, 1246}}, 1.0);
        for (const double gain : {0.3, 0.45}) {
            const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(inOtherLight(bare, gain, 1.0), cv::Point(-1, -1), lines);
            nothing &= r.list.found && !r.tooltip.found && r.tooltip.blueprint < 0 && r.boxesBesideList == 0;
        }
        allPassed &= check(nothing, "...and nothing in the dark where there is nothing: no bar in a screen of dark teal "
                                    "noise, no list on a scan panel's picture made 0.3 and 1.4 times as light, no "
                                    "tooltip beside the PTU's list made 0.3 and 0.45 times as light");
    }
}

// The kiosk aboard a ship (PTU 5.0, 3 December 2026): the Drake Ironclad
// Assault's olive-grey and dark (its bar 19,28,25 on a ground of 16,18,15,
// the screen's pixel grid over it), the Anvil Carrack's in a console, turned
// 7.8 degrees - each found by its bar's own colour against its ground,
// turned straight and read in the station's colours; and the seat, which
// the game keeps while the player is in his ship's crew channel, no bar to
// the look
void checkKioskAboard(bool& allPassed, SCMiner::TextLineReader& lines) {
    const cv::Mat ships = testPicture("fabricator/ships.png", L"SELFTEST_FABRICATOR_SHIPS");
    if (ships.cols != 700 || ships.rows != 680) {
        allPassed &= check(false, "the kiosks aboard ships' picture (tests/fabricator/ships.png)");
        return;
    }
    struct Ship {
        Cut cut;
        int px, py;
        double turnLeast, turnMost;
        const char* what;
    };
    const Ship ships2[] = {{{0, 700, 340, 1500, 420}, 1659, 643, -3.5, -1.5, "Ironclad"},
                           {{340, 640, 340, 1620, 420}, 1772, 648, -9.0, -6.5, "Carrack"}};
    const int demeco = blueprintRow("Demeco LMG Battery (100 cap)");
    {
        bool ok = true;
        std::string seen;
        for (const Ship& s : ships2) {
            for (const double f : SCALES) {
                const cv::Mat screen = screenWith(ships, {s.cut}, f);
                const cv::Point p(static_cast<int>(std::lround(s.px * f)), static_cast<int>(std::lround(s.py * f)));
                const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(screen, p, lines);
                const bool right = r.list.found && !r.list.view.empty() && r.list.tilt >= s.turnLeast &&
                                   r.list.tilt <= s.turnMost && r.list.owned == KioskFilter::On &&
                                   r.tooltip.blueprint == demeco && r.tooltip.certainty == KioskCertainty::Sure;
                ok &= right;
                if (!right) {
                    seen += std::string(" ") + s.what + " " + std::to_string(f).substr(0, 4) + ": list " +
                            (r.list.found ? "found" : "none") + " turned " + std::to_string(r.list.tilt).substr(0, 5) +
                            ", " + (r.tooltip.name.empty() ? "-" : r.tooltip.name) + " " + sureName(r.tooltip.certainty) +
                            " (" + r.tooltip.why + ")";
                }
            }
            // ...and the app's look marks it, the tooltip found beside the
            // list where the pointer is not known
            const cv::Mat screen = screenWith(ships, {s.cut}, 1.0);
            const SCMiner::KioskReading look =
                SCMiner::FabricatorWatch::look(screen, cv::Point(s.px, s.py), lines, cv::Rect());
            const SCMiner::KioskReading blind = SCMiner::FabricatorWatch::look(screen, cv::Point(-1, -1), lines, cv::Rect());
            const bool marks = SCMiner::FabricatorWatch::toMark(look) == demeco && SCMiner::FabricatorWatch::toMark(blind) == demeco;
            ok &= marks;
            if (!marks) seen += std::string(" ") + s.what + ": the app's look marks nothing (" + look.tooltip.why + " / " + blind.tooltip.why + ")";
        }
        allPassed &= check(ok, "Fabricator aboard a ship (PTU 5.0, 3 Dec): the Ironclad Assault's olive-grey kiosk (its "
                               "bar 19,28,25 on 16,18,15, turned 2.5 degrees) and the Carrack's turned 7.8 degrees - the "
                               "list found by its bar's own colour against its ground, turned straight and brought to the "
                               "station's colours, Owned on, Demeco LMG Battery (100 cap) sure at 1, 0.75 and 1.25 times "
                               "the size; the app's look marks it, with the pointer and without" + seen);
    }
    {
        using SCMiner::FabricatorWatch;
        const bool gate = FabricatorWatch::mayLook(true, true, false, false) &&
                          FabricatorWatch::mayLook(true, false, false, false) &&
                          !FabricatorWatch::mayLook(true, true, true, false) &&
                          !FabricatorWatch::mayLook(true, false, true, false) &&
                          !FabricatorWatch::mayLook(true, true, false, true) &&
                          !FabricatorWatch::mayLook(false, true, false, false);
        allPassed &= check(gate, "...the kiosk looked for with the player in his ship's seat - the game keeps him seated "
                                 "while he is in its crew channel, standing at its kiosk - but not while he scans, a "
                                 "rock's panel was up in the last 30 s or the game is off the screen");
    }
}

// A turned kiosk's picture, for a player's other places and mounts: round the
// middle of the first bar, + for its right end higher
cv::Mat turnedRound(const cv::Mat& screen, const cv::Point2f& middle, double degrees) {
    cv::Mat out;
    cv::warpAffine(screen, out, cv::getRotationMatrix2D(middle, degrees, 1.0), screen.size(), cv::INTER_CUBIC,
                   cv::BORDER_CONSTANT, cv::Scalar::all(0));
    return out;
}

cv::Point pointTurned(const cv::Point& p, const cv::Point2f& middle, double degrees) {
    const cv::Mat m = cv::getRotationMatrix2D(middle, degrees, 1.0);
    return cv::Point(static_cast<int>(std::lround(m.at<double>(0, 0) * p.x + m.at<double>(0, 1) * p.y + m.at<double>(0, 2))),
                     static_cast<int>(std::lround(m.at<double>(1, 0) * p.x + m.at<double>(1, 1) * p.y + m.at<double>(1, 2))));
}

// The kiosk of the Greycat MFC (5.0, 23 December): a list three fifths the
// station's size, turned 1.6 degrees, behind a blue veil that lies on its bar
// and its ground alike; and another ship's, seen from aside, its yellow
// housing in the page counter's part
void checkKioskInMfc(bool& allPassed, SCMiner::TextLineReader& lines) {
    const cv::Mat sheet = testPicture("fabricator/mfc.png", L"SELFTEST_FABRICATOR_MFC");
    if (sheet.cols != 620 || sheet.rows != 1160) {
        allPassed &= check(false, "the Greycat MFC's kiosk's picture (tests/fabricator/mfc.png)");
        return;
    }
    // the whole list with Demeco's tooltip, and two more tooltips put where
    // they stood: the pointer's arrow lies over Demeco's box's corner, the
    // others' fill is hardly more teal than a tooltip's is asked to be
    const Cut list{0, 580, 680, 1896, 440};
    struct Tip {
        std::vector<Cut> cuts;
        int px, py;
        const char* name;
    };
    const Tip tips[] = {{{list}, 2231, 702, "Demeco LMG Battery (100 cap)"},
                        {{list, {680, 250, 80, 2030, 590}}, 2048, 603, "Arclight Pistol Battery (30 cap)"},
                        {{list, {760, 250, 80, 2220, 588}}, 2236, 600, "Atzkav Sniper Rifle Battery (8 cap)"}};
    auto listRight = [](const SCMiner::KioskReading& r) {
        return r.list.found && r.list.owned == KioskFilter::On && r.list.page == 1 && r.list.pages == 35;
    };
    auto got = [](const SCMiner::KioskReading& r) {
        return std::string(r.list.found ? " list" : " no list") + (r.list.owned == KioskFilter::On ? ", Owned on" : ", Owned not on") +
               ", page " + std::to_string(r.list.page) + "/" + std::to_string(r.list.pages) + ", " +
               (r.tooltip.name.empty() ? "-" : r.tooltip.name) + " " + sureName(r.tooltip.certainty) + " (" + r.tooltip.why + ")";
    };
    {
        bool lists = true, names = true;
        std::string seenLists, seenNames;
        for (const Tip& tip : tips) {
            for (const double f : SCALES) {
                const cv::Point p(static_cast<int>(std::lround(tip.px * f)), static_cast<int>(std::lround(tip.py * f)));
                const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(screenWith(sheet, tip.cuts, f), p, lines);
                const bool right = listRight(r) && r.list.tilt < -1.0 && r.list.tilt > -2.2;
                const bool named = r.tooltip.blueprint == blueprintRow(tip.name) && r.tooltip.certainty == KioskCertainty::Sure;
                lists &= right;
                names &= named;
                if (!right) seenLists += " " + std::to_string(f).substr(0, 4) + ":" + got(r);
                if (!named) seenNames += " " + std::to_string(f).substr(0, 4) + ":" + got(r);
            }
        }
        allPassed &= check(lists, "Fabricator in the Greycat MFC (LIVE 5.0, 23 Dec): the list of a kiosk three fifths the "
                                  "station's size, turned 1.6 degrees and veiled blue (its bar 28,62,73 on 26,46,61) found at "
                                  "1, 0.75 and 1.25 times the size, Owned on, page 1/35" + seenLists);
        allPassed &= check(names, "...and its tooltips read as large as the station's: Demeco LMG, Arclight Pistol and Atzkav "
                                  "Sniper Rifle Battery sure at the three sizes" + seenNames);
    }
    {
        // Turned either way, darker and lighter: the list and its page
        const cv::Mat screen = screenWith(sheet, tips[0].cuts, 1.0);
        const cv::Point2f middle(2108, 546);
        bool ok = true;
        std::string seen;
        auto read = [&](const cv::Mat& picture, const cv::Point& p, const std::string& what) {
            const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(picture, p, lines);
            const bool right = listRight(r) && r.tooltip.blueprint == blueprintRow(tips[0].name) &&
                               r.tooltip.certainty != KioskCertainty::None;
            ok &= right;
            if (!right) seen += " " + what + ":" + got(r);
        };
        const cv::Point p(tips[0].px, tips[0].py);
        for (const double degrees : {-6.0, 6.0}) {
            read(turnedRound(screen, middle, degrees), pointTurned(p, middle, degrees), std::to_string(degrees).substr(0, 4) + " degrees");
        }
        for (const double gain : {0.45, 1.4}) {
            cv::Mat lit;
            screen.convertTo(lit, -1, gain);
            read(lit, p, "light x" + std::to_string(gain).substr(0, 4));
        }
        allPassed &= check(ok, "...found turned 6 degrees more to either side, at 0.45 and at 1.4 times the light, its tooltip "
                               "named" + seen);
    }
    {
        // The app's look: marked with the pointer and without it, and the bar
        // it looks near the next time is the picture's, not the view's
        const cv::Mat screen = screenWith(sheet, tips[1].cuts, 1.0), alone = screenWith(sheet, tips[0].cuts, 1.0);
        const int arclight = blueprintRow(tips[1].name), demeco = blueprintRow(tips[0].name);
        using SCMiner::FabricatorWatch;
        const SCMiner::KioskReading look = FabricatorWatch::look(screen, cv::Point(tips[1].px, tips[1].py), lines, cv::Rect());
        const cv::Rect bar = SCMiner::kioskBarOnPicture(look.list);
        const SCMiner::KioskReading nearBy = FabricatorWatch::look(screen, cv::Point(tips[1].px, tips[1].py), lines, bar);
        const SCMiner::KioskReading blind = FabricatorWatch::look(alone, cv::Point(-1, -1), lines, bar);
        const bool place = std::abs(bar.x + bar.width / 2 - 2108) <= 4 && std::abs(bar.y + bar.height / 2 - 546) <= 4 &&
                           std::abs(bar.width - 363) <= 8;
        const bool marks = FabricatorWatch::toMark(look) == arclight && FabricatorWatch::toMark(nearBy) == arclight &&
                           FabricatorWatch::toMark(blind) == demeco;
        allPassed &= check(place && marks, "...the app's look marks Arclight under the pointer, once more near where the bar stood "
                                           "(" + std::to_string(bar.x) + "," + std::to_string(bar.y) + " " + std::to_string(bar.width) +
                                               "x" + std::to_string(bar.height) + " on the picture), and Demeco with the pointer not "
                                               "known (" + look.tooltip.why + "; " + blind.tooltip.why + ")");
    }
    {
        // The other ship's: read straight on the picture, no tooltip up
        bool ok = true;
        std::string seen;
        for (const double f : SCALES) {
            const cv::Mat screen = screenWith(sheet, {{840, 620, 170, 1630, 360}, {1010, 200, 150, 1840, 1180}}, f);
            const cv::Point p(static_cast<int>(std::lround(1555 * f)), static_cast<int>(std::lround(779 * f)));
            const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(screen, p, lines);
            const bool right = listRight(r) && !r.tooltip.found && r.tooltip.blueprint < 0;
            ok &= right;
            if (!right) seen += " " + std::to_string(f).substr(0, 4) + ":" + got(r);
        }
        allPassed &= check(ok, "...another ship's kiosk, a tenth smaller than the station's in a yellow housing: Owned on, page "
                               "1/35 clear of the housing below it, no tooltip, at the three sizes" + seen);
    }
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
            return n.certainty == c && n.blueprint == (name ? blueprintRow(name) : -1);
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
            // P8-AR Rifle lies a letter away: sure only as the line reader weighs the two on the picture
            {&ptu, {1498, 471, 160, 1592, 923}, 1642, 973, "PTU 172258", "P4-AR Rifle", KioskCertainty::Sure},
            {&live, {0, 471, 189, 643, 410}, 693, 460, "LIVE ammo", "Atzkav Sniper Rifle Battery (8 cap)", KioskCertainty::Sure},
            {&live, {189, 471, 189, 212, 508}, 262, 558, "LIVE ammo", "BR-2 Shotgun Magazine (12 cap)", KioskCertainty::Sure},
            {&live, {378, 471, 160, 358, 379}, 408, 429, "LIVE sidearms", "Arclight Pistol", KioskCertainty::Sure},
            {&live, {538, 471, 160, 613, 1012}, 663, 1062, "LIVE sidearms, all", "Arclight \"Nightstalker\" Pistol",
             KioskCertainty::Sure},
        };
        int sureWrong = 0, readings = 0;
        for (const Shot& shot : shots) {
            const int want = blueprintRow(shot.name);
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
        {
            // ...and turned three degrees either way, where a bar still passes
            // as a straight one, shorter than it is
            int right = 0;
            std::string seen;
            for (const ListShot& shot : listShots) {
                const cv::Mat straight = screenWith(lists, {shot.filter, shot.counter}, 1.0);
                const cv::Point2f middle(shot.filter.x + shot.filter.width / 2.0f, shot.filter.y + 100.0f);
                for (const double degrees : {-3.0, 3.0}) {
                    const SCMiner::KioskList list = SCMiner::readKioskList(turnedRound(straight, middle, degrees), *lines);
                    if (list.found && list.owned == shot.owned && list.page == shot.page && list.pages == shot.pages) {
                        right++;
                        continue;
                    }
                    seen += std::string(" ") + shot.picture + " " + std::to_string(degrees).substr(0, 4) + ": " +
                            (list.found ? "found" : "none") + " owned " + std::to_string(static_cast<int>(list.owned)) + " page " +
                            std::to_string(list.page) + "/" + std::to_string(list.pages);
                }
            }
            allPassed &= check(right == 8, "...the four lists turned three degrees either way: Owned and the page as on the "
                                           "straight ones (" + std::to_string(right) + " of 8)" + seen);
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
            const int want = blueprintRow(demeco.name);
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

        // The look the app takes (FabricatorWatch::look): the tooltip read and
        // marked only with the Owned filter on. The PTU's first page with its
        // first tile's tooltip, the list looked for anywhere, near where its
        // bar stood a little off, and near a place far from it; LIVE's
        // sidearms with the filter off, whose Nightstalker a reading of
        // everything names sure, read for the list alone.
        {
            using SCMiner::FabricatorWatch;
            const Shot& demeco = shots[0];
            const ListShot& page1 = listShots[0];
            cv::Mat onPage = screenWith(lists, {page1.filter, page1.counter}, 1.0);
            putOn(onPage, *demeco.sheet, demeco.cut, 1.0, demeco.cut.x, demeco.cut.y);
            const cv::Point pointer(demeco.px, demeco.py);
            const SCMiner::KioskReading anywhere = FabricatorWatch::look(onPage, pointer, *lines, cv::Rect());
            const cv::Rect bar = anywhere.list.bar;
            const SCMiner::KioskReading nearBy =
                FabricatorWatch::look(onPage, pointer, *lines, bar + cv::Point(40, -20));
            const SCMiner::KioskReading farOff =
                FabricatorWatch::look(onPage, pointer, *lines, cv::Rect(4200, 1300, 600, 34));
            const SCMiner::KioskReading offPicture = FabricatorWatch::look(onPage, cv::Point(-1, -1), *lines, bar);
            auto sameBar = [&](const SCMiner::KioskReading& r) {
                return r.list.found && (r.list.bar & bar).area() >= 0.9 * bar.area();
            };
            const int want = blueprintRow(demeco.name);
            const bool marks = bar.area() > 0 && FabricatorWatch::toMark(anywhere) == want &&
                               FabricatorWatch::toMark(nearBy) == want && FabricatorWatch::toMark(farOff) == want &&
                               sameBar(nearBy) && sameBar(farOff) && sameBar(offPicture) &&
                               offPicture.tooltipAt == SCMiner::KioskTooltipAt::BesideList &&
                               FabricatorWatch::toMark(offPicture) == want;
            allPassed &= check(marks, "Fabricator: the app's look marks " + std::string(demeco.name) +
                                          " off the PTU's list, Owned on, found anywhere, near where its bar stood "
                                          "and past a place far from it; with the pointer off the picture the one "
                                          "tooltip beside the list (" +
                                          anywhere.tooltip.why + "; " + offPicture.tooltip.why + ")");
            const ListShot& all = listShots[3];
            const Shot& nightstalker = shots[13];
            cv::Mat everything = screenWith(lists, {all.filter, all.counter}, 1.0);
            putOn(everything, *nightstalker.sheet, nightstalker.cut, 1.0, nightstalker.cut.x, nightstalker.cut.y);
            const SCMiner::KioskReading off =
                FabricatorWatch::look(everything, cv::Point(nightstalker.px, nightstalker.py), *lines, cv::Rect());
            allPassed &= check(off.list.found && off.list.owned == KioskFilter::Off && !off.tooltip.found &&
                                   FabricatorWatch::toMark(off) < 0,
                               "...and with the Owned filter off reads the list alone: the Nightstalker under the "
                               "pointer is not read (" + off.tooltip.why + ")");
        }

        // Without the pointer - Windows' pointer may not follow the arrow the
        // game draws at the kiosk: the one box beside the list like its
        // tooltip (0.58 of the bar wide, a light line down its sides,
        // lettering), read by the same rules. Tooltips put beside their
        // lists, the pointer not known and far from them, at the three sizes.
        [&] {
            struct Pair {
                const Shot* shot;
                const ListShot* list;
            };
            const Pair pairs[] = {{&shots[0], &listShots[0]},  {&shots[5], &listShots[0]},  {&shots[8], &listShots[1]},
                                  {&shots[9], &listShots[1]},  {&shots[10], &listShots[2]}, {&shots[11], &listShots[2]}};
            auto onList = [&](const ListShot& list, double f) { return screenWith(lists, {list.filter, list.counter}, f); };
            auto withTip = [&](cv::Mat screen, const Shot& shot, double f) {
                putOn(screen, *shot.sheet, shot.cut, f, static_cast<int>(std::lround(shot.cut.x * f)),
                      static_cast<int>(std::lround(shot.cut.y * f)));
                return screen;
            };
            int sureWrong = 0, readings = 0;
            for (const Pair& pair : pairs) {
                const Shot& shot = *pair.shot;
                const int want = blueprintRow(shot.name);
                bool ok = want >= 0;
                std::string seen;
                for (const double f : SCALES) {
                    const cv::Mat screen = withTip(onList(*pair.list, f), shot, f);
                    std::vector<cv::Point> pointers{cv::Point(-1, -1)};
                    if (f == 1.0) pointers.push_back(cv::Point(4600, 200));
                    for (const cv::Point& p : pointers) {
                        const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(screen, p, *lines);
                        readings++;
                        if (r.tooltip.certainty == KioskCertainty::Sure && r.tooltip.blueprint != want) sureWrong++;
                        const bool right = r.tooltip.blueprint == want && r.tooltip.certainty == shot.certainty &&
                                           r.tooltipAt == SCMiner::KioskTooltipAt::BesideList && r.boxesBesideList == 1;
                        ok &= right;
                        if (!right) {
                            seen += " " + std::to_string(f).substr(0, 4) + ": " + (r.tooltip.name.empty() ? "-" : r.tooltip.name) +
                                    " " + sureName(r.tooltip.certainty) + ", " + std::to_string(r.boxesBesideList) +
                                    " box(es) (" + r.tooltip.why + ")";
                        }
                    }
                }
                allPassed &= check(ok, "Fabricator, no pointer: " + std::string(shot.picture) + " - the one tooltip beside "
                                       "the list names " + shot.name + " " + sureName(shot.certainty) +
                                       " at 1, 0.75 and 1.25 times the size, the pointer not known or far from it" +
                                       (seen.empty() ? "" : " - got" + seen));
            }
            allPassed &= check(sureWrong == 0 && readings == 24,
                               "...and none of the 24 readings without the pointer is sure of another blueprint (" +
                                   std::to_string(sureWrong) + ")");

            // None read beside the list where it shows no tooltip - the list
            // alone, a tooltip's box filled over with the list's ground (the
            // arrow and the tile left) - and none where the boxes are not
            // the one tooltip: two of them, one a quarter wider than the
            // list's, one without its lettering, one without the light lines
            // down its sides
            const ListShot& page1 = listShots[0];
            const Shot& demeco = shots[0];
            const cv::Mat bare = onList(page1, 1.0);
            const cv::Mat withDemeco = withTip(bare.clone(), demeco, 1.0);
            const cv::Rect box = SCMiner::findKioskTooltip(withDemeco, cv::Point(demeco.px, demeco.py));
            cv::Scalar fill;
            {
                // the box's fill: the middle of each channel, its lettering left out
                std::vector<uchar> ch[3];
                for (int y = box.y; y < box.y + box.height; y++) {
                    for (int x = box.x; x < box.x + box.width; x++) {
                        const cv::Vec3b c = withDemeco.at<cv::Vec3b>(y, x);
                        if ((std::min)({c[0], c[1], c[2]}) >= 100) continue;
                        for (int k = 0; k < 3; k++) ch[k].push_back(c[k]);
                    }
                }
                for (int k = 0; k < 3 && !ch[k].empty(); k++) {
                    std::nth_element(ch[k].begin(), ch[k].begin() + ch[k].size() / 2, ch[k].end());
                    fill[k] = ch[k][ch[k].size() / 2];
                }
            }
            const int edge = (std::max)(3, box.width / 60);
            cv::Mat filledOver = withDemeco.clone();
            filledOver(cv::Rect(box.x - 3, box.y - 3, box.width + 6, box.height + 6)).setTo(cv::Scalar(31, 35, 22));
            cv::Mat unlettered = withDemeco.clone();
            unlettered(cv::Rect(box.x + 2 * edge, box.y + edge, box.width - 4 * edge, box.height - 2 * edge)).setTo(fill);
            cv::Mat unframed = withDemeco.clone();
            for (const int x : {box.x, box.x + box.width - 1}) {
                unframed(cv::Rect(x - 4 * edge, box.y, 8 * edge + 1, box.height)).setTo(fill);
            }
            cv::Mat twice = withTip(withDemeco.clone(), shots[4], 1.0);   // Field Recon Suit Core, three rows lower
            cv::Mat wider = bare.clone();
            putOn(wider, *demeco.sheet, demeco.cut, 1.25, demeco.cut.x - 12, demeco.cut.y - 12);
            // ...and one as large right of the list's tiles, where the kiosk's
            // pane has framed boxes with lettering of its own
            cv::Mat rightOf = bare.clone();
            putOn(rightOf, *demeco.sheet, demeco.cut, 1.0, demeco.cut.x + 600, demeco.cut.y);
            struct Case {
                const char* what;
                const cv::Mat* screen;
                int boxes;
            };
            const Case noTip[] = {{"the list alone", &bare, 0}, {"the box filled over", &filledOver, 0}};
            const Case otherBox[] = {{"two tooltips", &twice, 2},
                                     {"a quarter wider", &wider, 0},
                                     {"right of the tiles", &rightOf, 0},
                                     {"no lettering", &unlettered, 0},
                                     {"no frame", &unframed, 0}};
            auto noneRead = [&](const Case* cases, size_t n, std::string& seen) {
                bool ok = box.area() > 0;
                for (size_t i = 0; i < n; i++) {
                    const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(*cases[i].screen, cv::Point(-1, -1), *lines);
                    const bool right = r.list.found && !r.tooltip.found && r.tooltip.blueprint < 0 &&
                                       r.boxesBesideList == cases[i].boxes;
                    ok &= right;
                    if (!right) {
                        seen += std::string(" ") + cases[i].what + ": " + std::to_string(r.boxesBesideList) + " box(es), " +
                                (r.tooltip.name.empty() ? "-" : r.tooltip.name) + " (" + r.tooltip.why + ")";
                    }
                }
                return ok;
            };
            std::string seenNoTip, seenOther;
            const bool noneWithout = noneRead(noTip, std::size(noTip), seenNoTip);
            const bool noneOther = noneRead(otherBox, std::size(otherBox), seenOther);
            allPassed &= check(noneWithout,
                               "...no tooltip read beside the PTU's list where it shows none: the list alone, the "
                               "tooltip's box filled over with the arrow and the tile left" + seenNoTip);
            allPassed &= check(noneOther,
                               "...and none where the boxes beside it are not its one tooltip: two tooltips, a box a "
                               "quarter wider than the list's, one right of its tiles, one without lettering, one "
                               "without its light sides" +
                                   seenOther);
        }();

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
        checkKioskLight(allPassed, ptu, lists, *lines);
        checkKioskAboard(allPassed, *lines);
        checkKioskInMfc(allPassed, *lines);
    }();
    checkFabricatorWatch(allPassed);
    checkKioskSource(allPassed);
}

void checkFabricatorNeighbours(bool& allPassed) {
    // --- Names a letter apart (P4-AR and P8-AR Rifle, M3A to M8A Cannon ...):
    //     a whole name is sure only where the line reader's own probabilities
    //     find every name a letter away far less likely, in both readings ---
    {
        // CTC on made-up probabilities, two steps over blank, a and b:
        // "" 0.5 x 0.6 = 0.30, "a" 0.4 x 0.6 + 0.5 x 0.3 + 0.4 x 0.3 = 0.51,
        // "b" 0.12, "ab" 0.04, "ba" 0.03 - together 1; "aa" needs a blank
        // between, three steps
        const cv::Mat two = (cv::Mat_<float>(2, 3) << 0.5f, 0.4f, 0.1f, 0.6f, 0.3f, 0.1f);
        const cv::Mat three = (cv::Mat_<float>(3, 3) << 0.2f, 0.7f, 0.1f, 0.5f, 0.25f, 0.25f, 0.1f, 0.8f, 0.1f);
        auto p = [](const cv::Mat& m, const std::vector<int>& text) {
            return std::exp(SCMiner::TextLineReader::logLikelihood(m, text));
        };
        // (the made-up figures are floats: alike to a millionth)
        auto is = [](double a, double b) { return std::abs(a - b) < 1e-6; };
        const bool ctc = is(p(two, {}), 0.30) && is(p(two, {1}), 0.51) && is(p(two, {2}), 0.12) &&
                         is(p(two, {1, 2}), 0.04) && is(p(two, {2, 1}), 0.03) && p(two, {1, 1}) == 0.0 &&
                         is(p(three, {1, 1}), 0.7 * 0.5 * 0.8) &&
                         is(p(three, {1}), 0.7 * 0.5 * 0.1 + 0.7 * 0.25 * 0.1 + 0.7 * 0.25 * 0.8 + 0.2 * 0.25 * 0.1 +
                                               0.2 * 0.25 * 0.8 + 0.2 * 0.5 * 0.8);
        allPassed &= check(ctc, "the line reader's ln P of a text: on made-up probabilities the sum over every way of "
                                "laying it on the steps (\"a\" 0.51 of two steps), none for a doubled letter without "
                                "a blank between");
    }
    {
        // Weighed only in letters the kiosk's tooltips have shown and kept
        // apart: a glyph never seen may be read as another with any certainty
        auto seen = [](const char* a, const char* b) {
            return SCMiner::kioskLettersSeen(blueprintRow(a), blueprintRow(b));
        };
        const bool ok = seen("P4-AR Rifle", "P8-AR Rifle") && seen("CSP-68H Backpack", "CSP-68L Backpack") &&
                        seen("CVSA Cannon", "MVSA Cannon") && seen("Cryo-Star SL", "Cryo-Star XL") &&
                        seen("QuadraCell MX", "QuadraCell MT") && !seen("Attrition-1 Repeater", "Attrition-5 Repeater") &&
                        !seen("Attrition-5 Repeater", "Attrition-1 Repeater") && !seen("JS-500", "JS-300") &&
                        !seen("ORC-mkV Arms Desert", "ORC-mkX Arms Desert") && !seen("FR-76", "FR-86") &&
                        !seen("Omnisky XII Cannon", "Omnisky III Cannon") && !seen("P4-AR Rifle", "no such blueprint");
        allPassed &= check(ok, "names a letter apart are weighed only in letters the kiosk has shown and kept apart: "
                               "P4-AR and P8-AR, CSP-68H and L, CVSA and MVSA, Cryo-Star SL and XL, QuadraCell MX and "
                               "MT - not Attrition-1 and 5, JS-500 and 300 (the 5 seen, too close to 3), ORC-mkV and "
                               "mkX, FR-76 and 86, Omnisky XII and III");
    }
    {
        // Where the two names differ, written as the other writes it; the
        // reader's own spaces kept; nothing where the difference spans two
        // pieces
        auto variant = [&](std::vector<std::string> texts, const char* read, const char* other, int piece,
                           const char* text) {
            std::vector<SCMiner::KioskPiece> pieces;
            for (const std::string& t : texts) pieces.push_back({cv::Rect(0, 0, 10, 10), 0, t});
            SCMiner::KioskVariant v;
            const bool placed = SCMiner::kioskVariant(pieces, blueprintRow(read), blueprintRow(other), v);
            return piece < 0 ? !placed : placed && v.piece == piece && v.text == text;
        };
        const bool written =
            variant({"P4-AR Rifle"}, "P4-AR Rifle", "P8-AR Rifle", 0, "P8-AR Rifle") &&
            variant({"P4 -AR Rifle"}, "P4-AR Rifle", "P8-AR Rifle", 0, "P8 -AR Rifle") &&
            variant({"CSP-68H", "Backpack"}, "CSP-68H Backpack", "CSP-68L Backpack", 0, "CSP-68L") &&
            variant({"Cryo-Star SL"}, "Cryo-Star SL", "Cryo-Star XL", 0, "Cryo-Star XL") &&
            variant({"SNS-R6"}, "SNS-R6", "SNSR5", 0, "SNSR5") && variant({"FS-9 LMG"}, "FS-9 LMG", "F55 LMG", 0, "F55 LMG") &&
            variant({"Deadbolt V", "Cannon"}, "Deadbolt V Cannon", "Deadbolt I Cannon", 0, "Deadbolt I") &&
            variant({"SNS-", "R6"}, "SNS-R6", "SNSR5", -1, "") &&
            variant({"Deadbolt I", "Cannon"}, "Deadbolt I Cannon", "Deadbolt VI Cannon", -1, "") &&
            variant({"Deadbolt IV Cannon"}, "Deadbolt IV Cannon", "Deadbolt V Cannon", -1, "") &&
            variant({"Deadbolt II", "Cannon"}, "Deadbolt II Cannon", "Deadbolt III Cannon", -1, "") &&
            variant({"Suckerpunch", "Cannon"}, "Suckerpunch Cannon", "Suckerpunch-L Cannon", -1, "") &&
            variant({"SNS-R6"}, "SNS-R6", "SNS-R6x", -1, "");
        allPassed &= check(written, "a name read whole as a name a letter away writes it: P4-AR as P8-AR Rifle, H as L, "
                                    "S as X, V as I, SNS-R6 as SNSR5, the reader's own spaces kept; not where the "
                                    "letters that differ lie in two pieces, nor a letter more or less (I and VI, IV "
                                    "and V, II and III, -L, x), which the line reader can lose and stay sure");
    }
    [&] {
        SCMiner::TextLineReader* const lines = panelLines();
        const cv::Mat ptu = testPicture("fabricator/ptu_tooltips.png", L"SELFTEST_FABRICATOR_PTU");
        if (!lines || ptu.cols != 471 || ptu.rows != 1658) {
            allPassed &= check(false, "the kiosk's PTU pictures and the line reader, for the names a letter apart");
            return;
        }
        std::vector<int> classes;
        allPassed &= check(lines->classesOf("P8-AR Rifle", classes) && classes.size() == 11 &&
                               !lines->classesOf("P8\tAR", classes),
                           "a text as the line reader's classes, one a character; none with a character it lacks");
        // P4-AR Rifle on the PTU, where it stood, at three sizes: P8-AR Rifle
        // weighed in both readings, far less likely
        const Cut rifle{1498, 471, 160, 1592, 923};
        int sure = 0;
        std::string seen;
        for (const double f : SCALES) {
            const cv::Mat screen = screenWith(ptu, {rifle}, f);
            const SCMiner::KioskTooltip tip = SCMiner::readKioskTooltip(
                screen, cv::Point(static_cast<int>(std::lround(1642 * f)), static_cast<int>(std::lround(973 * f))), *lines);
            bool weighed = tip.neighbours.size() == 1 && tip.neighbours[0].blueprint == blueprintRow("P8-AR Rifle");
            for (const SCMiner::KioskNeighbour& n : tip.neighbours) {
                weighed &= n.first >= SCMiner::kioskNeighbourMargin() && n.second >= SCMiner::kioskNeighbourMargin();
                char text[120];
                std::snprintf(text, sizeof text, " %.2f: %.1f / %.1f", f, n.first, n.second);
                seen += text;
            }
            if (weighed && tip.certainty == KioskCertainty::Sure && tip.blueprint == blueprintRow("P4-AR Rifle") &&
                tip.why.find("P8-AR Rifle") != std::string::npos) {
                sure++;
            }
        }
        allPassed &= check(sure == 3, "PTU 172258: P4-AR Rifle sure at 1, 0.75 and 1.25 times the size, P8-AR Rifle "
                                      "less likely by the margin in both readings (" + seen + " )");

        // Names a letter apart in the kiosk's own lettering: P4-AR Rifle's 4
        // replaced by the 8 of S-38 Magazine, and names set from the PTU's
        // glyphs, each where P4-AR Rifle stood. Each names itself, sure or
        // likely, and none another sure - P8-AR Rifle never P4-AR.
        const cv::Mat set = testPicture("fabricator/transplants.png", L"SELFTEST_FABRICATOR_TRANSPLANTS");
        const char* const setNames[] = {"P8-AR Rifle", "M3A Cannon", "M8A Cannon", "Attrition-3 Repeater",
                                        "Singe Cannon (S2)", "Taiga", "SunFire"};
        if (set.cols != 471 || set.rows != 130 * 7) {
            allPassed &= check(false, "the transplanted names' picture (tests/fabricator/transplants.png)");
            return;
        }
        int named = 0, wrong = 0, readings = 0;
        std::string missed;
        for (int i = 0; i < 7; i++) {
            for (const double f : SCALES) {
                const cv::Mat screen = screenWith(set, {Cut{130 * i, 471, 130, 1592, 923}}, f);
                const SCMiner::KioskTooltip tip = SCMiner::readKioskTooltip(
                    screen, cv::Point(static_cast<int>(std::lround(1642 * f)), static_cast<int>(std::lround(973 * f))), *lines);
                readings++;
                const int want = blueprintRow(setNames[i]);
                if (tip.blueprint == want && tip.certainty != KioskCertainty::None) {
                    named++;
                } else {
                    missed += std::string(" ") + setNames[i] + " at " + std::to_string(f).substr(0, 4) + ": " +
                              (tip.name.empty() ? "-" : tip.name) + " " + sureName(tip.certainty);
                }
                if (tip.certainty == KioskCertainty::Sure && tip.blueprint != want) wrong++;
            }
        }
        allPassed &= check(named == 21 && wrong == 0 && readings == 21,
                           "names a letter apart set in the kiosk's lettering (P8-AR Rifle, M3A and M8A Cannon, "
                           "Attrition-3 Repeater, Singe Cannon (S2), Taiga, SunFire): each named, sure or likely, at "
                           "1, 0.75 and 1.25 times the size, none sure of another (" + std::to_string(named) +
                               " of 21 named, " + std::to_string(wrong) + " sure of another)" + missed);
    }();
}

}  // namespace selftest_detail
