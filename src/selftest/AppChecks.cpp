// The self-test of the app's own shared helpers (src/app, app_detail): the
// small rules more than one of its files goes by, each pinned with the cases
// where the copies it replaced differed. Not the services themselves - those
// are checked through what they read and write, in the other files here.
#include "SelfTestSupport.h"
#include "../app/AppInternal.h"

namespace selftest_detail {

void checkAppServices(bool& allPassed) {
    namespace App = SCMiner::app_detail;
    // ---- local time as text: one timeStamp for now and for a given moment ----
    {
        std::tm local{};
        local.tm_year = 2026 - 1900;
        local.tm_mon = 10;
        local.tm_mday = 26;
        local.tm_hour = 7;
        local.tm_min = 5;
        local.tm_sec = 9;
        local.tm_isdst = -1;
        const std::time_t when = std::mktime(&local);
        // the scan log's and the console's clock, a keep_ folder's name,
        // rock_scans.csv's moment, a Datarunner note's minute
        allPassed &= check(App::timeStamp("%H:%M:%S", when) == "07:05:09" &&
                               App::timeStamp("%Y%m%d_%H%M%S", when) == "20261126_070509" &&
                               App::timeStamp("%Y-%m-%d %H:%M:%S", when) == "2026-11-26 07:05:09" &&
                               App::timeStamp("%H:%M", when) == "07:05" && App::timeStamp("", when).empty() &&
                               App::timeStamp("%Y").size() == 4,
                           "App: timeStamp writes the moment it is given in local time, in the format asked, "
                           "and now where it is given none");
    }
    // ---- a screen rectangle as the capture takes it ----
    {
        const SCMiner::CaptureRegion left = App::regionOf(cv::Rect(-2560, -40, 1920, 1080));
        allPassed &= check(left.x == -2560 && left.y == -40 && left.width == 1920 && left.height == 1080,
                           "App: regionOf hands the capture a screen rectangle as it is, left of and above the "
                           "primary monitor too");
    }
    // ---- another rock by its mass: a quarter off the held one ----
    {
        using SCMiner::RockScans::massFarOff;
        allPassed &= check(!massFarOff(1000, 1250) && massFarOff(1000, 1251) && !massFarOff(1000, 750) &&
                               massFarOff(1000, 749) && !massFarOff(1000, 1000) && !massFarOff(0, 0) &&
                               massFarOff(4000, 2999) && !massFarOff(4000, 3000),
                           "App: a mass more than a quarter off the held one is another rock, a quarter "
                           "exactly is not - measured from the held mass, either way");
    }
    // ---- the list on view: beside its own rock only (light round 15) ----
    {
        allPassed &= check(!App::listStaysOn(1959, 1656) && !App::listStaysOn(575, 600),
                           "App: the list on view comes off for another rock of its ore within a quarter of its "
                           "mass (1959 -> 1656 kg, 575 -> 600 kg)");
        allPassed &= check(App::listStaysOn(1959, 1958) && App::listStaysOn(21460, 21464) &&
                               App::listStaysOn(1959, 1959) && !App::listStaysOn(0, 0),
                           "App: the list on view stays for its own mass and for that mass with one figure misread "
                           "(1959 -> 1958 kg), and no reading is asked for it");
        // ...and made-up looks through it, each reading taken as the app
        // takes it (takeRockContents: a whole reading shows its list where it
        // equals the last whole one; on view, no reading)
        struct View {
            float listFor = 0;
            std::string shown, seen;
            int readings = 0;
        };
        auto look = [](View& v, float mass, const std::string& reading) {
            if (App::listStaysOn(v.listFor, mass)) return;
            v.listFor = 0;
            v.readings++;
            if (reading.empty()) return;
            if (reading != v.seen) {
                v.seen = reading;
                return;
            }
            v.listFor = mass;
            v.shown = reading;
        };
        View next{1959, "A", "A", 0};
        look(next, 1656, "");   // the next rock, its list not read whole
        const bool offAtOnce = next.listFor == 0 && next.readings == 1;
        look(next, 1656, "B");
        const bool oneNotEnough = next.listFor == 0;
        look(next, 1656, "B");
        allPassed &= check(offAtOnce && oneNotEnough && next.listFor == 1656 && next.shown == "B" && next.readings == 3,
                           "App: 1959 kg's list comes off on the first look at the 1656 kg rock of its ore, which "
                           "reads its own list there and then; that list shows after two whole readings alike");
        View minedDown{1959, "A", "A", 0};
        look(minedDown, 1700, "A");   // the rock mined down, its list read as before
        const bool backAtOnce = minedDown.listFor == 1700 && minedDown.shown == "A" && minedDown.readings == 1;
        look(minedDown, 1700, "");
        look(minedDown, 1701, "");
        allPassed &= check(backAtOnce && minedDown.listFor == 1700 && minedDown.readings == 1,
                           "App: a rock mined down from 1959 to 1700 kg has its list back on the first reading that "
                           "reads it whole, and keeps it with no more readings");
    }
    // ---- the list on view beside a mass one figure off: a new start parts two rocks ----
    {
        allPassed &= check(App::listStaysOnRock(21460, 21464, 7, 7) && App::listStaysOnRock(166, 166, 6, 12) &&
                               !App::listStaysOnRock(166, 168, 6, 12) && !App::listStaysOnRock(157, 152, 3, 4) &&
                               !App::listStaysOnRock(1959, 1656, 6, 6) && !App::listStaysOnRock(0, 0, 0, 0),
                           "App: the list on view stays beside a mass one figure off its own only while the steadier "
                           "sums the same looks (21460 -> 21464 kg); given after a new start, 168 kg beside 166 kg's "
                           "list and 152 kg beside 157 kg's are other rocks; its own mass keeps it whatever the starts");
        // made-up looks, each reading taken as the app takes it: two rocks of
        // one ore in a row (157 kg's list on view, 152 kg given after the
        // steadier started again) and one rock seen twice (21460 kg misread as
        // 21464 on the same sums, then given at 21460 after a new start)
        struct View {
            float listFor = 0;
            int listRestarts = -1;
            std::string shown, seen;
            int readings = 0;
        };
        auto look = [](View& v, float mass, int restarts, const std::string& reading) {
            if (App::listStaysOnRock(v.listFor, mass, v.listRestarts, restarts)) return;
            v.listFor = 0;
            v.readings++;
            if (reading.empty()) return;
            if (reading != v.seen) {
                v.seen = reading;
                return;
            }
            v.listFor = mass;
            v.listRestarts = restarts;
            v.shown = reading;
        };
        View pair{157, 3, "A", "A", 0};
        look(pair, 152, 4, "B");
        const bool offAtOnce = pair.listFor == 0 && pair.readings == 1;
        look(pair, 152, 4, "B");
        View twice{21460, 7, "A", "A", 0};
        look(twice, 21464, 7, "");
        look(twice, 21460, 8, "");
        allPassed &= check(offAtOnce && pair.listFor == 152 && pair.shown == "B" && pair.readings == 2 &&
                               twice.listFor == 21460 && twice.shown == "A" && twice.readings == 0,
                           "App: 157 kg's list comes off on the first look at the 152 kg rock given after a new start, "
                           "which reads its own list there and shows it on the second reading alike; one rock misread "
                           "by a figure on the same sums, or back at its own mass after a new start, keeps its list "
                           "with no reading");
    }
    // ---- a list weighed by the look's own mass that says the rock on view's (light round 16) ----
    {
        const std::string tin = "Tin:100.00:340;", other = "Tin:44.13:537;-:55.86:0;";
        allPassed &= check(App::listIsTheViewsToo(tin, tin, 13, 13, 13) && !App::listIsTheViewsToo(other, tin, 13, 13, 13) &&
                               !App::listIsTheViewsToo(tin, tin, 429, 13, 13) && !App::listIsTheViewsToo(tin, tin, 13, 13, 88) &&
                               !App::listIsTheViewsToo(tin, tin, 13, 88, 13) && !App::listIsTheViewsToo("", "", 13, 13, 13),
                           "App: a list read for the look's own mass (5 kg) that says what the last whole reading of "
                           "the rock on view (13 kg) said is that rock's second reading - not another list, not where "
                           "that reading was of another rock on view, nor once the view moved on");
        const std::string l10 = "Hephaestanite:5.31:692;Hephaestanite:94.68:330;",
                          l189 = "Hephaestanite:11.45:692;Hephaestanite:88.54:330;";
        allPassed &= check(App::listFirstForItsMass(true, 10, 189, l10, l189) &&
                               !App::listFirstForItsMass(false, 10, 189, l10, l189) &&
                               !App::listFirstForItsMass(true, 189, 189, l10, l189) &&
                               !App::listFirstForItsMass(true, 10, 189, l10, l10) &&
                               !App::listFirstForItsMass(true, 10, 189, "", l189),
                           "App: a whole list read for the look's own mass (10 kg) while the view holds 189 kg is the "
                           "first of two for 10 kg - not where it is not whole, was asked for the rock on view, or says "
                           "the last whole reading again");
        SCMiner::RockContents read;
        read.parts.resize(2);
        read.parts[0].ore = "Tin";
        read.parts[0].percent = 44.13f;
        read.parts[0].quality = 537;
        read.parts[1].inert = true;
        read.parts[1].percent = 55.86f;
        allPassed &= check(App::listKeyOf(read) == other, "App: a list as one line, as the view keeps it (got " +
                                                              App::listKeyOf(read) + ")");
    }
    // ---- a rock's list from its looks summed (the cloud's proposal C, 6 December 2026) ----
    [&] {
        // Made-up looks of a rock holding 30.00 % Agricium at 667 and 69.99 %
        // inert rest: every share of a line -30 under its best, a line past
        // the list nothing but no lettering. Look A also has 30.01 % 4 under
        // the best (with 69.99 that adds up to 100.00: a lead of 4); B the same
        // and 69.98 % on the second line 6 under; C 30.01 % and 29.99 % 4 and
        // 7 under.
        using SCMiner::FiveListLook;
        const std::vector<int>& values = SCMiner::fiveListQualityValues();
        auto lookOf = [&](const std::map<int, double>& first, const std::map<int, double>& second, int share0,
                          int share1, const std::string& ore, int quality) {
            FiveListLook look;
            for (int r = 0; r < 4; r++) {
                FiveListLook::Row row;
                row.share.assign(10001, r < 2 ? -30.0 : -50.0);
                row.nothing = r < 2 ? -50.0 : 0.0;
                if (r == 0) row.share[share0] = 0.0;
                if (r == 1) row.share[share1] = 0.0;
                for (const auto& [h, v] : r == 0 ? first : r == 1 ? second : std::map<int, double>()) row.share[h] = v;
                row.name = r == 0 ? ore : r == 1 ? "Inert" : "";
                row.quality.assign(values.size(), -20.0);
                for (size_t i = 0; i < values.size(); i++) {
                    if (r == 0 && values[i] == quality) row.quality[i] = 0.0;
                }
                look.rows.push_back(row);
            }
            return look;
        };
        const FiveListLook A = lookOf({{3001, -4.0}}, {}, 3000, 6999, "Agricium", 667);
        const FiveListLook B = lookOf({{3001, -4.0}}, {{6998, -6.0}}, 3000, 6999, "Agricium", 667);
        const FiveListLook C = lookOf({{3001, -4.0}, {2999, -7.0}}, {}, 3000, 6999, "Agricium", 667);
        const std::string right = "Agricium:30.00:667;-:69.99:0;";
        // the bar: one look at a lead of 4 gives nothing, two different looks 8
        // nothing, three 12 the list
        SCMiner::FiveListSum sum;
        sum.forRock(1500, 1);
        sum.add(A);
        const SCMiner::FiveListChoice one = sum.choose();
        sum.add(B);
        const SCMiner::FiveListChoice two = sum.choose();
        sum.add(C);
        const SCMiner::FiveListChoice three = sum.choose();
        allPassed &= check(!one.given && std::abs(one.lead - 4) < 1e-6 && !two.given && std::abs(two.lead - 8) < 1e-6 &&
                               three.given && std::abs(three.lead - 12) < 1e-6 &&
                               SCMiner::sumKeyOfChoice(three) == right && sum.choose(12.0).given &&
                               !sum.choose(12.5).given && SCMiner::FIVE_LIST_SUM_BAR == 10.0,
                           "Summed list: a rock's looks summed give its list at a lead of 10 - three looks leading by "
                           "4, 4 and 4 (12), not one (4) or two (8) (got " + SCMiner::sumKeyOfChoice(three) + " at " +
                               std::to_string(three.lead) + ")");
        // looks alike count once: look A eight times stays at A's lead
        SCMiner::FiveListSum still;
        still.forRock(1500, 1);
        int counted = 0;
        for (int k = 0; k < 8; k++) counted += still.add(A) ? 1 : 0;
        const SCMiner::FiveListChoice eight = still.choose();
        allPassed &= check(counted == 1 && still.counted == 1 && still.given == 8 && !eight.given &&
                               std::abs(eight.lead - 4) < 1e-6,
                           "Summed list: one look given eight times counts once - a player standing still gives no "
                           "more evidence than one look (lead " + std::to_string(eight.lead) + ", counted " +
                               std::to_string(still.counted) + ")");
        // the sum starts anew with the next rock: after the 1,500 kg rock's
        // three looks, one look of a Tin rock of 900 kg (40.00 % at 340, 59.99 %
        // inert, a lead of 4) gives that rock's list only, and not at the bar -
        // the first rock's list is not carried over; nor across a restart of the
        // steadier for the same mass
        const FiveListLook D = lookOf({{4001, -4.0}}, {}, 4000, 5999, "Tin", 340);
        SCMiner::FiveListSum turn = sum;
        turn.forRock(900, 1);
        turn.add(D);
        const SCMiner::FiveListChoice next = turn.choose();
        SCMiner::FiveListSum again = sum;
        again.forRock(1500, 2);
        again.add(D);
        const SCMiner::FiveListChoice restarted = again.choose();
        SCMiner::FiveListSum same = sum;
        same.forRock(1500, 1);
        allPassed &= check(!next.given && turn.counted == 1 && SCMiner::sumKeyOfChoice(next) == "Tin:40.00:340;-:59.99:0;" &&
                               !restarted.given && again.counted == 1 && same.counted == 3,
                           "Summed list: the sum starts anew with the next rock (another mass on view, or the "
                           "steadier starting again) - two rocks in turn, the second's one look gives no list and "
                           "never the first rock's (got " + SCMiner::sumKeyOfChoice(next) + ")");
        // ...and with the rock gone from the view (forgetRockLists, as the
        // app's view and the bench let it go): two Agricium rocks in turn, 157
        // and 152 kg - one figure apart, so forRock alone keeps the first one's
        // sum and memory - and one rock seen twice: the next sum starts empty
        // either way, and the next rock's look never gives the first one's list
        {
            const FiveListLook E = lookOf({{1511, -4.0}}, {}, 1510, 8489, "Agricium", 796);
            SCMiner::FiveListSum first;
            first.forRock(157, 1);
            first.add(A);
            first.add(B);
            first.add(C);
            const bool firstGiven = first.choose().given;
            SCMiner::FiveListMemory memory;
            memory.forRock(157, 1);
            SCMiner::RockContents read;
            read.lines.resize(2);
            memory.add(read);
            SCMiner::FiveListSum held = first;   // (forRock alone)
            held.forRock(152, 1);
            held.add(E);
            const SCMiner::FiveListChoice heldGives = held.choose();
            SCMiner::forgetRockLists(memory, first);
            SCMiner::FiveListSum twice = first;
            first.forRock(152, 1);
            first.add(E);
            const SCMiner::FiveListChoice second = first.choose();
            twice.forRock(157, 1);
            memory.forRock(152, 1);
            allPassed &= check(firstGiven && heldGives.given && SCMiner::sumKeyOfChoice(heldGives) == right &&
                                   !second.given && first.counted == 1 && SCMiner::sumKeyOfChoice(second) != right &&
                                   twice.counted == 0 && twice.given == 0 && memory.slots.empty(),
                               "Summed list: the rock gone from the view takes its sum and its list memory with it - "
                               "157 kg's three looks give its list, the 152 kg rock after it (one figure off) sums its "
                               "own look alone and never shows 157 kg's (forRock alone gave " +
                                   SCMiner::sumKeyOfChoice(heldGives) + "), and 157 kg seen again starts anew (got " +
                                   SCMiner::sumKeyOfChoice(second) + ")");
        }
        // a look the schedule leaves out is read for the sum alone
        // (listSumAlone): the rock's eight tries spent and the next looks
        // within five seconds, A, B and C sum to its list; the schedule alone
        // reads none of them - and none is read where the view has a list,
        // where the look's own mass is not the rock's, where it is weighed by
        // another rock's mass, with the sum off, or in the last second before
        // the schedule's next reading (4.5 s after its last)
        {
            SCMiner::FiveListSum bySchedule, alone, traps;
            bySchedule.forRock(1500, 1);
            alone.forRock(1500, 1);
            traps.forRock(1500, 1);
            int scheduled = 0, summedAlone = 0, trapped = 0;
            for (const FiveListLook* look : {&A, &B, &C}) {
                if (App::listReadNow(App::LIST_TRIES_RUNNING, 1.0, false)) {
                    bySchedule.add(*look);
                    alone.add(*look);
                    scheduled++;
                    continue;
                }
                if (App::listSumAlone(true, false, true, false, 1.0)) {
                    alone.add(*look);
                    summedAlone++;
                }
                for (const bool trap : {App::listSumAlone(true, true, true, false, 1.0),
                                        App::listSumAlone(true, false, false, false, 1.0),
                                        App::listSumAlone(true, false, true, true, 1.0),
                                        App::listSumAlone(false, false, true, false, 1.0),
                                        App::listSumAlone(true, false, true, false, 4.5)}) {
                    if (trap) {
                        traps.add(*look);
                        trapped++;
                    }
                }
            }
            const SCMiner::FiveListChoice gotAlone = alone.choose(), gotSchedule = bySchedule.choose(),
                                          gotTraps = traps.choose();
            allPassed &= check(scheduled == 0 && summedAlone == 3 && gotAlone.given &&
                                   SCMiner::sumKeyOfChoice(gotAlone) == right && !gotSchedule.given && trapped == 0 &&
                                   !gotTraps.given,
                               "Summed list: a look the schedule leaves out (eight tries spent, within five seconds) "
                               "is read for the sum alone - three such looks give the rock's list (got " +
                                   SCMiner::sumKeyOfChoice(gotAlone) + " at " + std::to_string(gotAlone.lead) +
                                   "); none is read with a list on view, another own mass, a look weighed by another "
                                   "rock's mass, the sum off or in the last second before the schedule's next "
                                   "reading (" + std::to_string(trapped) + " read)");
        }
        // never in place of a list on view; only the looks the rock's list memory takes
        allPassed &= check(App::listBySum(false, true) && !App::listBySum(true, true) && !App::listBySum(false, false) &&
                               App::listSums(true, 1500, 1500, true) && !App::listSums(true, 900, 1500, true) &&
                               !App::listSums(true, 1500, 1500, false) && !App::listSums(false, 1500, 1500, true),
                           "Summed list: given only where the view has no list for the rock, never in place of one on "
                           "view; fed only by readings for the rock on view on looks whose own mass is that rock's");
    }();
    // ---- a share read two ways for one rock (composition round 2) ----
    [&] {
        // the hue copy of session 222823: the 4,628 kg rock's inert rest read
        // 7.93 once and 7.95 twice - two alike, every check passed
        const std::string r793 = "Bexalite:2.80:597;Gold:10.04:553;Gold:74.40:264;Borase:4.81:584;-:7.93:0;",
                          r795 = "Bexalite:2.80:597;Gold:10.04:553;Gold:74.40:264;Borase:4.81:584;-:7.95:0;",
                          twoOff = "Bexalite:2.81:597;Gold:10.04:553;Gold:74.40:264;Borase:4.81:584;-:7.92:0;",
                          quality = "Bexalite:2.80:591;Gold:10.04:553;Gold:74.40:264;Borase:4.81:584;-:7.95:0;",
                          shorter = "Bexalite:2.80:597;Gold:10.04:553;Gold:74.40:264;-:12.74:0;";
        SCMiner::FiveListVotes votes;
        votes.add(4628, r793);
        votes.add(4629, r795);   // (the mass with one figure misread: the same rock)
        votes.add(4628, r795);
        const bool held = votes.inDoubt(4628, r795) && votes.inDoubt(4628, r793);
        votes.add(4628, r795);
        const bool led = !votes.inDoubt(4628, r795);   // three against one
        // ...and nothing held where no reading of the rock said one share otherwise:
        // the list alone, another rock's (another mass), two shares off, a
        // quality otherwise (bandOf's matter), a line fewer
        int trapped = 0;
        for (const std::string& rival : {r795, twoOff, quality, shorter}) {
            SCMiner::FiveListVotes alone;
            alone.add(4628, rival);
            alone.add(9100, r793);
            alone.add(4628, r795);
            alone.add(4628, r795);
            trapped += alone.inDoubt(4628, r795) ? 1 : 0;
        }
        SCMiner::FiveListVotes elsewhere;
        elsewhere.add(1260, r793);
        elsewhere.add(4628, r795);
        elsewhere.add(4628, r795);
        trapped += elsewhere.inDoubt(4628, r795) ? 1 : 0;
        allPassed &= check(held && led && trapped == 0,
                           "List in doubt: a rock's inert rest read 7.93 once and 7.95 twice shows neither by two "
                           "alike, 7.95 read three times against once shows; nothing held where no other reading of "
                           "the rock said one share otherwise - the list alone, another rock's, two shares off, a "
                           "quality otherwise, a line fewer (" + std::to_string(trapped) + " held)");
    }();
    // ---- a list by its lines: each line alike on another look of the rock (composition round 2) ----
    [&] {
        // session 232327, the 1,176 kg Laranite rock: three looks before its
        // figures read every line of its list, the one look with the figures
        // on view read it whole - and the rock was gone before a second reading
        const auto rowsOf = [](std::initializer_list<const char*> texts) {
            std::vector<SCMiner::FiveFigure> rows;
            for (const char* text : texts) {
                SCMiner::FiveFigure row;
                row.labelText = text;
                row.labelMean = 0.9f;   // (read as given: no reader needed)
                rows.push_back(row);
            }
            return rows;
        };
        const auto lookOf = [&](float mass, std::initializer_list<const char*> texts) {
            return std::vector<SCMiner::FiveLookBefore>{{mass, rowsOf(texts)}};
        };
        SCMiner::TextLineReader unread;
        SCMiner::RockContents read, earlier;
        const bool whole = SCMiner::readFiveContents(rowsOf({"6.74% LARANITE (RAW 698", "39.59% LARANITE (RAW 298",
                                                             "7.52% TUNGSTEN(ORE)530", "46.13% INERT MATERIAI 0"}),
                                                     "Laranite", 1176, 12.36f, unread, read);
        const SCMiner::FiveListMemory none;
        const bool byLook = SCMiner::fiveListLinesAlike(
            read, 1176, none,
            lookOf(1176, {"6.74% LARANITE (RAW 698", "39.59% LARANITE (RAW 298", "7.52% TUNGSTEN (ORE)530", "46.13% INERT MATERIA 0"}),
            unread);
        // two lines from an earlier reading of the rock, two from a look before
        SCMiner::readFiveContents(rowsOf({"6.74% LARANITE (RAW 698", "39.59% LARANITE (RAW 298", "7.52% TUNGSTEN (ORE 53"}),
                                  "Laranite", 1176, 12.36f, unread, earlier);
        SCMiner::FiveListMemory memory;
        memory.forRock(1176, 10);
        memory.add(earlier);
        const bool byBoth = SCMiner::fiveListLinesAlike(
            read, 1176, memory,
            lookOf(1176, {"6.14% LARANITE (RAW 698", "39.39% LARANITE (RAW 298", "7.52% TUNGSTEN (ORE)530", "46.13% INERT MATERIA 0"}),
            unread);
        // ...and nothing said where a line reads otherwise, a quality
        // otherwise, the look is another mass's, a line above was not cut, or
        // the rock's readings alone had some lines
        int said = 0;
        for (const auto& look :
             {lookOf(1176, {"6.74% LARANITE (RAW 698", "39.39% LARANITE (RAW 298", "7.52% TUNGSTEN (ORE)530", "46.13% INERT MATERIA 0"}),
              lookOf(1176, {"6.74% LARANITE (RAW 698", "39.59% LARANITE (RAW 298", "7.52% TUNGSTEN (ORE)536", "46.13% INERT MATERIA 0"}),
              lookOf(1260, {"6.74% LARANITE (RAW 698", "39.59% LARANITE (RAW 298", "7.52% TUNGSTEN (ORE)530", "46.13% INERT MATERIA 0"})}) {
            said += SCMiner::fiveListLinesAlike(read, 1176, none, look, unread) ? 1 : 0;
        }
        std::vector<SCMiner::FiveLookBefore> uncut =
            lookOf(1176, {"6.74% LARANITE (RAW 698", "", "7.52% TUNGSTEN (ORE)530", "46.13% INERT MATERIA 0"});
        uncut[0].list[1].labelMean = -1;   // (no cut there: the rows under it are no lines of this list)
        said += SCMiner::fiveListLinesAlike(read, 1176, none, uncut, unread) ? 1 : 0;
        said += SCMiner::fiveListLinesAlike(read, 1176, memory, {}, unread) ? 1 : 0;
        allPassed &= check(whole && byLook && byBoth && said == 0,
                           "List by its lines: a whole reading whose every line another look of the rock read alike is "
                           "its own second (1,176 kg of 232327: all four lines on a look before the figures; two on "
                           "the rock's readings, two on such a look); nothing said where a line reads otherwise, a "
                           "quality otherwise, the look is another mass's, a line above was not cut, or only the "
                           "rock's readings had some lines (" + std::to_string(said) + " said)");
    }();
    // ---- a list put together line by line over the rock's looks (composition round 3) ----
    [&] {
        // session 145519, the 1,656 kg Copper rock: no look read its list whole,
        // but each line read alike on two looks
        const auto rowsOf = [](std::initializer_list<const char*> texts) {
            std::vector<SCMiner::FiveFigure> rows;
            for (const char* text : texts) {
                SCMiner::FiveFigure row;
                row.labelText = text;
                row.labelMean = 0.9f;   // (read as given: no reader needed)
                rows.push_back(row);
            }
            return rows;
        };
        SCMiner::TextLineReader unread;
        const auto readOf = [&](std::initializer_list<const char*> texts, float mass, float scu) {
            SCMiner::RockContents read;
            SCMiner::readFiveContents(rowsOf(texts), "Copper", mass, scu, unread, read);
            return read;
        };
        const auto look = rowsOf({"8.31% TM(ORE)664", "8.07%  COPPER (ORE)742", "40.56% COPPER(ORE) 359",
                                  "43.04% INERT MATERIALS"});
        const SCMiner::RockContents read = readOf({"8.31% TM(ORE)664", "8.07%  COPPER (ORE)742", "40.56% COPPER(ORE) 359",
                                                   "43.04% INERT MATERIALS"}, 1656, 23.92f);
        SCMiner::FiveListMemory memory;
        memory.forRock(1656, 40);
        memory.add(readOf({"8.31%TN(ORE)664", "8.07% COPPER (ORE)7A2", "40.56% COPPER(ORE) 359", "43.04% INERT MATERIALS"},
                          1656, 23.92f));
        const auto before = [&](float mass, std::initializer_list<const char*> texts) {
            return SCMiner::FiveLookBefore{mass, rowsOf(texts)};
        };
        const auto right = before(1656, {"8.31%TIN(ORE)664", "8.07% COPPER (ORE)742", "40.56% COPPER(ORE) 359",
                                         "43.04% INERT MATERIALS"});
        const auto put = [&](const SCMiner::RockContents& r, float mass, float scu,
                             const std::vector<SCMiner::FiveLookBefore>& looks, std::string& key) {
            SCMiner::RockContents out;
            const bool given = SCMiner::fiveListPutTogether(r, look, "Copper", mass, scu, memory, looks, unread, out);
            key.clear();
            for (const SCMiner::RockPartRead& part : out.parts) {
                key += (part.inert ? std::string("-") : part.ore) + ":" + std::to_string(std::lround(part.percent * 100)) +
                       ":" + std::to_string(part.quality) + ";";
            }
            return given && out.whole;
        };
        const std::string want = "Tin:831:664;Copper:807:742;Copper:4056:359;-:4304:0;";
        std::string got, misread;
        const bool together = !read.whole && put(read, 1656, 23.92f, {right}, got) && got == want;
        // ...the line 2 misread alike twice as a quality Copper has not (142):
        // that value is no voice, the list stands
        const bool past142 = put(read, 1656, 23.92f,
                                 {right, before(1656, {"8.31%TIN(ORE)664", "8.07% COPPER (ORE)142"}),
                                  before(1656, {"8.31%TIN(ORE)664", "8.07% COPPER (ORE)142"})},
                                 misread) && misread == want;
        // ...and nothing put together where a line was read once only (no look
        // before), the look before is another mass's (the 1,959 kg rock on view
        // as the 1,656 kg rock's lines came), a share was read otherwise alike
        // twice (in dispute), the mass is another rock's, or the reading is whole
        int given = 0;
        std::string none;
        given += put(read, 1656, 23.92f, {}, none) ? 1 : 0;
        given += put(read, 1656, 23.92f,
                     {before(1959, {"8.31%TIN(ORE)664", "8.07% COPPER (ORE)742", "40.56% COPPER(ORE) 359",
                                    "43.04% INERT MATERIALS"})},
                     none) ? 1 : 0;
        given += put(read, 1656, 23.92f,
                     {right, before(1656, {"8.31%TIN(ORE)664", "8.70% COPPER (ORE)742"}),
                      before(1656, {"8.31%TIN(ORE)664", "8.70% COPPER (ORE)742"})},
                     none) ? 1 : 0;
        given += put(read, 1959, 23.92f, {right}, none) ? 1 : 0;
        const SCMiner::RockContents whole = readOf({"8.31%TIN(ORE)664", "8.07% COPPER (ORE)742", "40.56% COPPER(ORE) 359",
                                                    "43.04% INERT MATERIALS"}, 1656, 23.92f);
        given += put(whole, 1656, 23.92f, {right}, none) ? 1 : 0;
        allPassed &= check(together && past142 && whole.whole && given == 0,
                           "List put together by its lines: a reading not whole whose every line two looks of the rock "
                           "read alike gives the rock's list (1,656 kg of 145519: a line each on an earlier reading, "
                           "this look and a look before the figures; 142 for 742 twice is no voice); nothing where a "
                           "line was read once, the look before is another mass's, a share was read otherwise alike "
                           "twice, the mass is another rock's, or the reading is whole (" + got + ", " +
                               std::to_string(given) + " given)");
    }();
    // ---- the next rock's list read beside the list on view (light round 17) ----
    {
        allPassed &= check(App::listAsked(81, 81, 508) && !App::listAsked(81, 81, 0) && !App::listAsked(81, 81, 82) &&
                               App::listAsked(0, 508, 0) && App::listAsked(81, 508, 0),
                           "App: while 81 kg's list is on view a look reads the list where its own mass is another "
                           "rock's (508 kg) - not where it reads none, nor 81 kg with one figure off; with no list on "
                           "view or another rock on view, as before");
        // ...and the run of looks of session 145519: 508 kg's list read beside
        // 81 kg's on view, then the view takes 508 kg
        const std::string l81 = "Corundum:7.75:665;Aluminium:6.65:511;Aluminium:45.26:318;-:40.33:0;",
                          l508 = "Corundum:6.92:665;Aluminium:5.67:511;Aluminium:46.10:318;-:41.30:0;";
        float listFor = 81;
        std::string seen = l81, shown = l81;
        bool second = false;
        const bool asked = App::listAsked(listFor, 81, 508);
        if (asked && App::listFirstForItsMass(true, 508, 81, l508, seen)) {
            seen = l508;
            second = true;
        }
        const bool keptOn = listFor == 81 && shown == l81;
        const bool askedThen = App::listAsked(listFor, 508, 0) && App::listReadNow(8, 1.0, second);
        if (askedThen && !App::listStaysOn(listFor, 508)) listFor = 0;
        if (askedThen && l508 == seen) {
            listFor = 508;
            shown = l508;
        }
        allPassed &= check(asked && keptOn && askedThen && listFor == 508 && shown == l508,
                           "App: 508 kg's list read beside 81 kg's on view is the first of two for 508 kg - 81 kg's "
                           "list stays on view; once the view takes 508 kg its first whole reading shows the list, "
                           "past the eight readings and the five seconds");
    }
    // ---- the second of two by the reading kept for its mass (list round 1) ----
    {
        using SCMiner::RockScans::ScanPart;
        allPassed &= check(App::listSecondByItsMass(true, 25612, 25612) && App::listSecondByItsMass(true, 21460, 21464) &&
                               !App::listSecondByItsMass(false, 25612, 25612) &&
                               !App::listSecondByItsMass(true, 508, 81) && !App::listSecondByItsMass(true, 0, 0),
                           "App: a whole reading of a list is the second of two where the reading kept for its mass "
                           "says the same - for the mass on view or that mass one figure off, not without a kept "
                           "reading that says it, nor read for another rock's mass (508 kg beside 81 kg on view)");
        // ...and the pictures of the recording pm: two Iron rocks looked at
        // in turn, one whole reading each time
        const std::vector<ScanPart> g = {{"Iron", false, 14.42f, 521}, {"Iron", false, 60.74f, 325}, {"", true, 24.82f, 0}},
                                    h = {{"Iron", false, 13.81f, 521}, {"Iron", false, 46.61f, 325}, {"", true, 39.57f, 0}},
                                    gMisread = {{"Iron", false, 14.42f, 521}, {"Iron", false, 60.74f, 325},
                                                {"", true, 24.83f, 0}};
        SCMiner::RockScans::ListReadings kept;
        const std::vector<ScanPart>* last = nullptr;   // the last whole reading, of whichever rock (contentsSeen_)
        // a whole reading of `list` for the rock of `mass` on view: whether the view shows it
        auto shows = [&](float mass, const std::vector<ScanPart>& list) {
            const bool keptSaysIt = kept.confirms(mass, list);
            const bool second = last == &list || App::listSecondByItsMass(keptSaysIt, mass, mass);
            last = &list;
            return second;
        };
        const bool firstG = !shows(25612, g), firstH = !shows(19554, h);
        const bool secondG = shows(25612, g), secondH = shows(19554, h);
        // a misread of the 25,612 kg rock's list in between starts it again
        const bool misread = !shows(25612, gMisread) && !shows(25612, g) && shows(25612, g);
        allPassed &= check(firstG && firstH && secondG && secondH && misread,
                           "App: two Iron rocks looked at in turn, 25,612 and 19,554 kg, a whole reading each time - "
                           "each list shows on its rock's second reading though the other rock's list was read in "
                           "between; another reading of 25,612 kg's list in between starts that rock again");
    }
    // ---- the list's readings: eight running, then every five seconds; the second of two at once ----
    {
        allPassed &= check(App::listReadNow(0, 0.1, false) && App::listReadNow(7, 0.1, false) &&
                               !App::listReadNow(8, 1.0, false) && !App::listReadNow(12, 4.9, false) &&
                               App::listReadNow(8, 5.0, false),
                           "App: a rock's list is read on every look for eight readings, then every five seconds");
        allPassed &= check(App::listReadNow(8, 1.0, true) && App::listReadNow(30, 0.1, true),
                           "App: the second of two readings of a list is read at once, past the eight and within the "
                           "five seconds (707 kg read whole on the eighth reading after 727 kg's seven)");
    }
    // ---- the debug CSV logs: a new file with its header, an old one put aside ----
    {
        namespace fs = std::filesystem;
        TempFolder temp("app_debug_csv");
        const fs::path file = temp.path() / "probe.csv", old = temp.path() / "probe.old.csv";
        // the file's text without the carriage returns a Windows stream writes
        auto text = [](const fs::path& at) {
            std::string all = readFile(at);
            all.erase(std::remove(all.begin(), all.end(), '\r'), all.end());
            return all;
        };
        auto append = [&](const App::DebugCsv& log, bool lookAtOld) {
            std::ofstream out;
            const bool open = App::openDebugCsv(out, log, lookAtOld, temp.path());
            if (open) out << "1,2" << std::endl;
            return open;
        };
        const App::DebugCsv any{"probe", "a,b", 0};
        const bool fresh = append(any, true) && text(file) == "a,b\n1,2\n" && !fs::exists(old);
        // a cap the file is at: kept; one line on it is past: put aside
        std::error_code ec;
        const App::DebugCsv capped{"probe", "a,b", fs::file_size(file, ec)};
        const bool atCap = append(capped, true) && text(file) == "a,b\n1,2\n1,2\n" && !fs::exists(old);
        const bool pastCap = append(capped, true) && text(old) == "a,b\n1,2\n1,2\n" && text(file) == "a,b\n1,2\n";
        // another header: put aside, unless the old one is not looked at
        writeFile(file, "x,y\n7\n");
        const bool notLooked = append(any, false) && text(file) == "x,y\n7\n1,2\n";
        const bool otherHeader = append(any, true) && text(old) == "x,y\n7\n1,2\n" && text(file) == "a,b\n1,2\n";
        allPassed &= check(fresh && atCap && pastCap && notLooked && otherHeader,
                           "App: a debug CSV log starts with its header, and one with another header or past its "
                           "size is put aside as <name>.old.csv - up to its size it is kept");
        allPassed &= check(App::csvSafe("a \"b\"\r\nc", 6) == "a 'b' " && App::csvSafe("x\ny") == "x y" &&
                               App::csvSafe("") .empty(),
                           "App: csvSafe makes double quotes single and line ends blanks, and cuts to the length "
                           "asked");
        const std::string clock = App::clockMillis();
        allPassed &= check(clock.size() == 12 && clock[2] == ':' && clock[5] == ':' && clock[8] == '.' &&
                               std::isdigit((unsigned char)clock[9]) && std::isdigit((unsigned char)clock[11]),
                           "App: clockMillis writes the time of day with its milliseconds, hh:mm:ss.mmm");
    }
    // ---- the overlay frame's hit test: the mouse's point signed (B5) ----
    {
        auto lParamOf = [](int x, int y) {
            return (LPARAM)(((unsigned long)(y & 0xFFFF) << 16) | (unsigned long)(x & 0xFFFF));
        };
        const POINT left = App::screenPointOf(lParamOf(-1700, -300));
        const POINT right = App::screenPointOf(lParamOf(2500, 1400));
        allPassed &= check(left.x == -1700 && left.y == -300 && right.x == 2500 && right.y == 1400,
                           "App: the overlay frame reads the mouse's point signed - on a monitor left of or above "
                           "the primary one it is negative, not 65,000 and more");
    }
    // ---- the copy of the game's text the Wallet reads names from ----
    {
        const auto kept = SCMiner::GameTexts::keptText(std::filesystem::path("E:/RSI/StarCitizen/LIVE"));
        allPassed &= check(kept == SCMiner::AppPaths::data() / "game_text_LIVE.ini",
                           "App: the game's text kept for a channel is game_text_<channel>.ini in the data folder - "
                           "the name GameTexts writes and the Wallet reads");
    }
    // ---- rock_readings.csv: 20 MB, then it starts over (the user's decision) ----
    {
        namespace fs = std::filesystem;
        TempFolder temp("app_rock_readings");
        const fs::path file = temp.path() / "rock_readings.csv", old = temp.path() / "rock_readings.old.csv";
        auto openAt = [&](std::uintmax_t size) {
            writeFile(file, std::string(App::ROCK_READINGS_LOG.header) + "\n");
            std::error_code ec;
            fs::resize_file(file, size, ec);
            std::ofstream out;
            return !ec && App::openDebugCsv(out, App::ROCK_READINGS_LOG, true, temp.path());
        };
        std::error_code ec;
        const bool atCap = openAt(App::ROCK_LOG_MAX_BYTES) && fs::file_size(file, ec) == App::ROCK_LOG_MAX_BYTES &&
                           !fs::exists(old, ec);
        const bool pastCap = openAt(App::ROCK_LOG_MAX_BYTES + 1) &&
                             fs::file_size(old, ec) == App::ROCK_LOG_MAX_BYTES + 1 &&
                             fs::file_size(file, ec) < 1000;
        allPassed &= check(App::ROCK_LOG_MAX_BYTES == 20ull * 1024 * 1024 && atCap && pastCap,
                           "App: rock_readings.csv past 20 MB is put aside as rock_readings.old.csv and starts "
                           "over, at 20 MB it is kept");
    }
    // ---- scan_log.csv: the scan's processor time is its last column ----
    {
        const std::string header = App::SCAN_LOG.header;
        allPassed &= check(header == "time,slot,result,value,confidence,agreement,scan_ms,capture_ms,record_ms,"
                                     "track_ms,locate_ms,pin_slid,interval_ms,found,best_pin,off_x,off_y,outside,"
                                     "second,second_ms,ship,font,place,cpu_ms" &&
                               std::count(header.begin(), header.end(), ',') == 23,
                           "App: scan_log.csv has 24 columns, those it had in their order and cpu_ms behind them");
        allPassed &= check(App::scanLogEnd(151.6, -1) == ",152" && App::scanLogEnd(0.0, -1) == ",0" &&
                               App::scanLogEnd(151.6, 57) == ",152,57" && App::scanLogEnd(31.2, 0) == ",31,0",
                           "App: a scan's line ends with its processor time in whole milliseconds, a replayed "
                           "recording's frame only behind it");
    }
    // ---- a refinery quote as it is sent: the app's and the dev tool's ----
    [&] {
        SCMiner::RefineryPanel panel;
        panel.kind = SCMiner::RefineryBar::Band::Setup;
        panel.method = SCMiner::REFINING_METHODS[0].name;
        panel.cost = 1234.5;
        panel.seconds = 3600;
        auto row = [](const char* material, bool inert, int quantity, int yield) {
            SCMiner::RefineryRow r;
            r.material = material;
            r.inert = inert;
            r.quantity = quantity;
            r.quality = 500;
            r.yield = yield;
            return r;
        };
        panel.rows = {row("Iron (Ore)", false, 120, 90), row("Inert Materials", true, 40, 0), row("", false, 10, 5),
                      row("Tin (Ore)", false, 0, 0), row("Gold (Ore)", false, 30, -1), row("Copper (Ore)", false, 15, 0)};
        const SCMiner::RefineryShare::Reading r = SCMiner::RefineryShare::readingOf(panel, "Levski", 1764140000, 42, 2);
        SCMiner::RefineryPanel unknown = panel;
        unknown.method = "No Such Method";
        allPassed &= check(r.station == "Levski" && r.observed == 1764140000 && r.capacity == 42 && r.workload == 2 &&
                               r.method == SCMiner::REFINING_METHODS[0].key && r.cost == 1234.5 && r.seconds == 3600 &&
                               r.items.size() == 2 && r.items[0].material == "Iron (Ore)" && r.items[0].quantity == 120 &&
                               r.items[0].quality == 500 && r.items[0].yield == 90 &&
                               r.items[1].material == "Copper (Ore)" && r.items[1].yield == 0 &&
                               SCMiner::RefineryShare::readingOf(unknown, "Levski", 0, -1, -1).method.empty(),
                           "App: a refinery quote is sent with the method's game key and only the rows with a "
                           "material, a quantity and a yield read, inert ones left out");
    }();
    // ---- a job off the window's thread: its result once done, and an exception inside it kept in the job ----
    {
        SCMiner::AppJob<std::string> job;
        const bool started = job.start([] { return std::string("done"); });
        const bool busy = job.busy();
        job.finish();
        const bool ready = job.ready();
        const std::optional<std::string> result = job.take("[self-test] a job");
        // ...one whose work throws: out of take() it would leave the main loop and end Bedrock
        SCMiner::AppJob<std::string> throwing;
        const bool startedToo = throwing.start([]() -> std::string { throw std::runtime_error("thrown on purpose"); });
        throwing.finish();
        std::string why;
        std::optional<std::string> none;
        bool escaped = false;
        try {
            none = throwing.take("[self-test] a job made to throw", &why);
        } catch (...) {
            escaped = true;
        }
        allPassed &= check(started && busy && ready && result == std::string("done") && !job.busy() && startedToo &&
                               !escaped && !none && why == "thrown on purpose" && !throwing.busy(),
                           "App: a job gives its result once done, and one that throws gives none and why - the "
                           "exception stays in the job, and the app goes on");
    }
    // ---- the close's time limit: a job that does not end is left behind at its deadline, not waited for ----
    {
        std::promise<void> release;
        const std::shared_future<void> released = release.get_future().share();
        bool started = false, kept = false;
        int left = 0;
        const auto from = std::chrono::steady_clock::now();
        {
            SCMiner::AppJob<std::string> hanging, done;
            const bool hangs = hanging.start([released] {
                // a request with no answer, for as long as this lasts
                const bool answered = released.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
                return std::string(answered ? "answered" : "late");
            });
            started = hangs && done.start([] { return std::string("done"); });
            done.finish();
            left = SCMiner::leaveJobsBehindAfter(from + std::chrono::milliseconds(100), hanging, done);
            kept = !hanging.busy() && done.take("[self-test] a job") == std::string("done");
        }   // the jobs' end, as the Application's: nothing left in them to wait for
        const double tookMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        release.set_value();   // (the work left behind ends now, on its own thread)
        allPassed &= check(started && left == 1 && kept && tookMs < 1000.0,
                           "App: at the close a job that does not end is left behind at its time limit and does not "
                           "hold the close, and one that is done keeps its result");
    }
    // ---- the close's two lists (Application::closeRequests): a feedback message waited for, the rest left ----
    [&] {
        std::promise<void> answers;
        const std::shared_future<void> answered = answers.get_future().share();
        // stand-ins by the Application's job names
        struct Jobs {
            SCMiner::AppJob<std::string> feedbackJob_, pluginJob_, langFeedJob_, crewListJob_, crewJob_, linkJob_, linkAskJob_,
                rockShareJob_, shareJob_, stationsJob_, uexJob_, uexShopsJob_, goalShipsJob_, shopListsJob_, uexSendJob_,
                uexDirectoryJob_, uexMarketJob_, uexThreadsJob_, uexVersionsJob_;
        };
        Jobs jobs;
        // the upload takes 300 ms, longer than the time limit of 100 ms below; the requests get no answer while the
        // close lasts
        bool started = jobs.feedbackJob_.start([] {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            return std::string("arrived");
        });
        for (SCMiner::AppJob<std::string>* request :
             {&jobs.pluginJob_, &jobs.langFeedJob_, &jobs.crewListJob_, &jobs.crewJob_, &jobs.linkJob_, &jobs.linkAskJob_,
              &jobs.rockShareJob_, &jobs.shareJob_, &jobs.stationsJob_, &jobs.uexJob_, &jobs.uexShopsJob_,
              &jobs.goalShipsJob_, &jobs.shopListsJob_, &jobs.uexSendJob_, &jobs.uexDirectoryJob_, &jobs.uexMarketJob_,
              &jobs.uexThreadsJob_, &jobs.uexVersionsJob_}) {
            started = request->start([answered] {
                const bool came = answered.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
                return std::string(came ? "answered" : "late");
            }) && started;
        }
        const int left =
            SCMiner::Application::closeRequests(jobs, std::chrono::steady_clock::now() + std::chrono::milliseconds(100));
        const bool waited = jobs.feedbackJob_.ready();
        const std::optional<std::string> upload = jobs.feedbackJob_.take("[self-test] the feedback message");
        answers.set_value();   // (the requests left behind end now, on their own threads)
        allPassed &= check(started && left == 18 && waited && upload == std::string("arrived"),
                           "App: at the close a feedback message the player sent is waited for to its end, past the "
                           "time limit, and the 18 other requests are left behind at it");
    }();
    // ---- the capture's rectangle back from its region ----
    {
        const cv::Rect box(-2560, -40, 1920, 1080);
        allPassed &= check(App::rectOf(App::regionOf(box)) == box,
                           "App: rectOf gives back the rectangle regionOf was given, left of and above the primary "
                           "monitor too");
    }
    // ---- a debug CSV log for the run: opened at its first line, once ----
    {
        namespace fs = std::filesystem;
        TempFolder temp("app_debug_csv_run");
        const App::DebugCsv log{"probe", "a,b", 0};
        bool first = false, again = false;
        {
            App::DebugCsvStream csv(log, temp.path());
            first = csv.open();
            if (first) csv.out() << "1,2" << std::endl;
            again = csv.open();
            if (again) csv.out() << "3,4" << std::endl;
        }
        std::string lines = readFile(temp.path() / "probe.csv");
        lines.erase(std::remove(lines.begin(), lines.end(), '\r'), lines.end());
        // where its folder cannot be made - a file in its place - it stays shut for the run, made or not
        const fs::path blocked = temp.path() / "blocked";
        writeFile(blocked, "x");
        App::DebugCsvStream shut(log, blocked);
        const bool none = !shut.open();
        std::error_code ec;
        fs::remove(blocked, ec);
        const bool stillNone = !shut.open();
        allPassed &= check(first && again && lines == "a,b\n1,2\n3,4\n" && none && stillNone,
                           "App: a debug CSV log is opened at its first line and kept for the run, its header written "
                           "once, and one that did not open stays shut for the run");
    }
    // ---- the live scan's label order and signature range, which the label replay calls too (app-11) ----
    {
        using SCMiner::Application;
        // the aim at 10,5 and the last scan's label at 100,95: continuity weighs 0.7, the aim 0.3
        const cv::Rect atAim(0, 0, 20, 10), atLast(90, 90, 20, 10), farOff(500, 0, 20, 10);
        std::vector<cv::Rect> followed{farOff, atAim, atLast}, fresh{farOff, atLast, atAim};
        Application::orderByPlausibility(followed, cv::Point(10, 5), cv::Point(100, 95));
        Application::orderByPlausibility(fresh, cv::Point(10, 5), std::nullopt);
        allPassed &= check(followed == std::vector<cv::Rect>{atLast, atAim, farOff} &&
                               fresh == std::vector<cv::Rect>{atAim, atLast, farOff},
                           "App: the scan reads the label beside the last scan's first, then the one at the aim; "
                           "with no last label, the one nearest the aim first");
        allPassed &= check(!Application::inSignatureRange(1499) && Application::inSignatureRange(1500) &&
                               Application::inSignatureRange(SCMiner::MAX_VALID_SIGNATURE + 5000) &&
                               !Application::inSignatureRange(SCMiner::MAX_VALID_SIGNATURE + 5001),
                           "App: a value read is a signature from 1500 up to 5000 past the largest in the tables");
    }
}

}  // namespace selftest_detail
