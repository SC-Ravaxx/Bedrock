// The self-test of the plain rule that decides a 5.0 panel's composition list in the stretch of the figures' tally
// (FiveListRule.h; the spec: list_replay.py's list_reading() and list_rule(), list_order.py), with made-up looks:
// what a reading is, when a stretch's list is settled, proved and kept, the order looks reach the rule in, when the
// list shows and leaves, what the tally says of a look, and the log line written from the reads the rule takes.
#include "SelfTestSupport.h"

#include "FiveListRule.h"
#include "FiveListSum.h"
#include "FiveTally.h"
#include "MinerGUI.h"
#include "MiningAdvice.h"
#include "RefineryTerminal.h"
#include "RockContents.h"
#include "RockScans.h"

#include <algorithm>
#include <string>
#include <vector>

namespace selftest_detail {

namespace {

using SCMiner::FiveList;
using SCMiner::FiveListReads;
using SCMiner::FiveListRule;
using SCMiner::FiveListView;
using SCMiner::fiveListKey;

using Rows = std::vector<std::string>;

// A rock of tin as its list's rows read by line (session 113146, 870 kg), the same with a share's last numeral
// off inside the sum's window, and a rock of iron
const Rows TIN = {"14.68% TIN(ORE)537", "54.00% TIN(ORE)340", "5.29% COPPER(ORE) 359", "26.01% INERTMATERIALS 0"};
const Rows TIN_OFF = {"14.67% TIN(ORE)537", "54.00% TIN(ORE)340", "5.29% COPPER(ORE) 359", "26.01% INERTMATERIALS 0"};
const Rows IRON = {"10.55% IRON (ORE) 664", "36.10% IRON (ORE) 325", "53.33% INERT MATERIALS 0"};
const char* const TIN_KEY = "Tin:14.68:537;Tin:54.00:340;Copper:5.29:359;-:26.01:0;";
const char* const IRON_KEY = "Iron:10.55:664;Iron:36.10:325;-:53.33:0;";
constexpr int TIN_MASS = 870;
// A look whose rows read alike on two cuts and are not the rock's (session 222823, the 4,628 kg rock, look
// v0_00138: the inert rest 7.95 for 7.93 on the cut by label and on the tighter cut), and the rock's own rows
const Rows HYUN_LABEL = {"2.80%  BEXALITE(RAW) 597", "10.04% GOLD(ORE) 553", "74.40% GOLD(ORE)264",
                         "4.81%  BORASE(ORE) 584", "7.95%INERTMATERIAL0", ""};
const Rows HYUN_TIGHT = {"2.80%  BEXALITE(RAW) 597", "10.04% GOLD(ORE)553", "74.40%GOLD(ORE)264",
                         "4.81% BORASE(ORE) 584", "7.95%INERTMATERIAL0", ""};
const Rows HYUN_RIGHT = {"2.80%  BEXALITE(RAW) 597", "10.04% GOLD(ORE) 553", "74.40% GOLD(ORE)264",
                         "4.81%  BORASE(ORE) 584", "7.93%INERTMATERIAL0", ""};
const char* const HYUN_KEY = "Bexalite:2.80:597;Gold:10.04:553;Gold:74.40:264;Borase:4.81:584;-:7.93:0;";
constexpr int HYUN_MASS = 4628;

std::vector<SCMiner::FiveListRowRead> read(const Rows& rows) {
    std::vector<SCMiner::FiveListRowRead> out;
    for (const std::string& text : rows) out.push_back({text, 0.97f, 0.81f});
    return out;
}

FiveList listOf(const Rows& rows) {
    return SCMiner::fiveListReading(read(rows));
}

// a look of a stretch the tally counted, its rows read (`mass`: the stretch's leading mass, 0 for none)
FiveListReads looked(int stretch, const Rows& rows, int mass = TIN_MASS) {
    FiveListReads look;
    look.stretch = stretch;
    look.counted = true;
    look.mass = mass;
    look.rows = read(rows);
    return look;
}

// ...its rows unread, its stretch's looks summed to a list at a lead
FiveListReads summed(int stretch, const FiveList& list, double lead, int mass = TIN_MASS) {
    FiveListReads look = looked(stretch, {"PA"}, mass);
    look.summed.list = list;
    look.summed.lead = lead;
    look.summed.looks = 1;
    return look;
}

std::string shown(const FiveList& list) {
    return list.empty() ? std::string("nothing") : fiveListKey(list);
}

// a look whose rows by label and tighter cuts read the three figures, sure (as FiveTallyChecks.cpp's)
SCMiner::FiveReads figures(const std::string& mass, const std::string& res, const std::string& inst) {
    SCMiner::FiveReads look;
    look.seen = true;
    const std::string* texts[3] = {&mass, &res, &inst};
    for (int k = 0; k < 3; k++) {
        if (texts[k]->empty()) continue;
        look.rows[k].label = {*texts[k], 0.98f};
        look.rows[k].twice = look.rows[k].label;
    }
    return look;
}

}  // namespace

void checkFiveListRule(bool& allPassed) {
    // What a reading is
    [&] {
        const std::string whole = fiveListKey(listOf(TIN));
        Rows under = TIN;
        under.push_back("PA");
        const bool walked = whole == TIN_KEY && fiveListKey(listOf(IRON)) == IRON_KEY &&
                            fiveListKey(listOf(under)) == TIN_KEY;
        allPassed &= check(walked, "5.0 list: a reading is the rows from the top until the shares add up, each a "
                                   "share, a name and an ore's quality (got " + whole + ")");
    }();
    [&] {
        // the list's end is the row under the lines that add up: an inert rest of 0.00 belongs to the list (session
        // 105752, the 7 kg rock), and a line there that does not fit says the rows above were not read right
        const Rows rest = {"46.66% IRON (ORE) 664", "53.33% IRON (ORE) 325", "0.00%INERTMATERIALS0", "A"};
        Rows unfit = TIN;
        unfit.push_back("36.10% IRON (ORE) 325");
        const std::string whole = shown(listOf(rest));
        const bool open = SCMiner::fiveListWalkOpen(read({rest[0], rest[1]})) && !SCMiner::fiveListWalkOpen(read(rest));
        allPassed &= check(whole == "Iron:46.66:664;Iron:53.33:325;-:0.00:0;" && open && listOf(unfit).empty(),
                           "5.0 list: a reading goes to the list's end - a line under the lines that add up belongs "
                           "to it where it fits, and makes it no reading where it does not (got " + whole + ", " +
                               shown(listOf(unfit)) + ")");
    }();
    [&] {
        Rows unread = TIN, apart = TIN, other = TIN, short3(TIN.begin(), TIN.begin() + 3);
        unread[2] = "5.29% COPPER(ORE)";
        apart[0] = "15.68% TIN(ORE)537";
        other[1] = "54.00% TIN(ORE)348";
        const bool none = listOf(unread).empty() && listOf(apart).empty() && listOf(other).empty() &&
                          listOf(short3).empty();
        allPassed &= check(none,
                           "5.0 list: a row that does not read, shares that do not add up and a quality none of its "
                           "ore's give no reading (got " + shown(listOf(unread)) + ", " + shown(listOf(apart)) + ", " +
                               shown(listOf(other)) + ", " + shown(listOf(short3)) + ")");
    }();
    [&] {
        const Rows standIn = {"100.00% INERTMATERIALS 0"};
        FiveListRule read, bySum;
        read.add(looked(1, standIn));
        const FiveList twice = read.add(looked(1, standIn));
        const FiveList sum = bySum.add(summed(1, {{"Inert", 10000, 0}}, 25.0));
        allPassed &= check(twice.empty() && sum.empty(),
                           "5.0 list: the scan's stand-in, the inert rest alone, never counts, read or summed (got " +
                               shown(twice) + ", " + shown(sum) + ")");
    }();
    // When a stretch's list is settled
    [&] {
        FiveListRule rule;
        const FiveList once = rule.add(looked(1, TIN));
        const FiveList twice = rule.add(looked(1, TIN));
        allPassed &= check(once.empty() && fiveListKey(twice) == TIN_KEY && !rule.proved(),
                           "5.0 list: two readings alike in a stretch settle its list, one does not (got " +
                               shown(once) + ", then " + shown(twice) + ")");
    }();
    [&] {
        // the list twice beside another once holds it (3 x 1 > 2); with a third reading it leads threefold
        FiveListRule rule;
        rule.add(looked(1, TIN));
        rule.add(looked(1, TIN_OFF));
        const FiveList held = rule.add(looked(1, TIN));
        const FiveList given = rule.add(looked(1, TIN));
        allPassed &= check(held.empty() && fiveListKey(given) == TIN_KEY,
                           "5.0 list: a runner-up above a third of the leader's readings holds the list, at a third "
                           "it is given (got " + shown(held) + ", then " + shown(given) + ")");
    }();
    [&] {
        FiveListRule another, uncounted;
        another.add(looked(1, TIN));
        const FiveList next = another.add(looked(2, TIN));
        FiveListReads look = looked(1, TIN);
        look.counted = false;
        uncounted.add(look);
        const FiveList none = uncounted.add(look);
        allPassed &= check(next.empty() && none.empty(),
                           "5.0 list: a new stretch starts with nothing counted, and a look the tally did not count "
                           "is no reading (got " + shown(next) + ", " + shown(none) + ")");
    }();
    [&] {
        // the stretch's rock is its leading mass: the 507 kg rock's list, read and summed on a look of a stretch
        // before any mass led, is not the 575 kg rock's that the stretch then has
        FiveListRule massless, other;
        massless.add(looked(1, TIN, 0));
        const FiveList none = massless.add(summed(1, listOf(TIN), 12.0, 0));
        const bool unasked = !massless.asks(1, true, 0) && massless.asks(1, true, TIN_MASS);
        other.add(summed(1, listOf(TIN), 12.0, 507));
        const FiveList next = other.add(looked(1, IRON, 575));
        const FiveList back = other.add(looked(1, IRON, 507));
        allPassed &= check(none.empty() && unasked && next.empty() && back.empty() && !other.proved(),
                           "5.0 list: a stretch's list is its leading mass's - a look of a stretch with no mass "
                           "leading is not asked, and another mass leading starts with nothing counted (got " +
                               shown(none) + ", " + shown(next) + ", " + shown(back) + ")");
    }();
    // The sum's proof
    [&] {
        FiveListRule atBar, under;
        const FiveList proved = atBar.add(summed(1, listOf(TIN), 10.0));
        const FiveList open = under.add(summed(1, listOf(TIN), 9.9));
        allPassed &= check(fiveListKey(proved) == TIN_KEY && atBar.proved() && open.empty(),
                           "5.0 list: the stretch's looks summed prove their list on one look at the sum's bar, "
                           "under it they do not (got " + shown(proved) + ", " + shown(open) + ")");
    }();
    [&] {
        FiveListRule rule;
        rule.add(summed(1, listOf(TIN), 12.0));
        const bool asksOn = rule.asks(1, true, TIN_MASS), asksNext = rule.asks(2, true, TIN_MASS);
        FiveList after;
        for (int look = 0; look < 3; look++) after = rule.add(looked(1, IRON));
        FiveListRule open;
        open.add(looked(1, TIN));
        const bool asked = !asksOn && asksNext && open.asks(1, true, TIN_MASS) && !open.asks(1, false, TIN_MASS);
        allPassed &= check(asked && fiveListKey(after) == TIN_KEY,
                           "5.0 list: a stretch whose list is proved asks for no more rows and keeps it; an open one "
                           "asks for those of the looks the tally counted (got " + shown(after) + ")");
    }();
    // Two cuts of one look are one voice
    [&] {
        // the 4,628 kg rock's look read wrong alike on both cuts puts no list on view alone, in the feed's order and
        // under the view; two looks that read the rock's own list settle it
        SCMiner::FiveListFeed feed;
        FiveListView view;
        FiveListReads wrong = looked(1, HYUN_LABEL, HYUN_MASS);
        wrong.tight = read(HYUN_TIGHT);
        view.given(1);
        feed.look(wrong, true);
        feed.rowsRead(wrong);
        const std::string alone = shown(view.look(true, 1, feed.rule().list()));
        const bool readOnce = !listOf(HYUN_LABEL).empty() &&
                              fiveListKey(listOf(HYUN_LABEL)) == fiveListKey(listOf(HYUN_TIGHT)) && !feed.rule().proved();
        FiveListRule rule;
        rule.add(looked(1, HYUN_RIGHT, HYUN_MASS));
        const FiveList right = rule.add(looked(1, HYUN_RIGHT, HYUN_MASS));
        allPassed &= check(alone == "nothing" && readOnce && fiveListKey(right) == HYUN_KEY,
                           "5.0 list: a look's rows read alike on two cuts are ONE reading - alone they put no list "
                           "on view (the 4,628 kg rock's inert rest 7.95 for 7.93 on both cuts); two looks alike "
                           "settle it (got " + alone + ", then " + shown(right) + ")");
    }();
    [&] {
        Rows under = TIN, unread = TIN;
        under.push_back("PA");
        unread[1] = "PA";
        const int reading = SCMiner::fiveListRowsRead(looked(1, under));
        const int none = SCMiner::fiveListRowsRead(looked(1, unread));
        allPassed &= check(reading == 5 && none == 2,
                           "5.0 list: a look's job reads its rows down to the row under the list or to one that "
                           "does not read, on one cut (got " + std::to_string(reading) + ", " + std::to_string(none) +
                               ")");
    }();
    // The sum in a job of its own
    [&] {
        FiveListRule rule;
        rule.add(looked(1, {"PA"}));
        const FiveList under = rule.prove(1, TIN_MASS, {listOf(TIN), 9.9, 2});
        const FiveList elsewhere = rule.prove(2, TIN_MASS, {listOf(TIN), 12.0, 2});
        const FiveList lighter = rule.prove(1, TIN_MASS + 1, {listOf(TIN), 12.0, 2});
        const FiveList proved = rule.prove(1, TIN_MASS, {listOf(TIN), 12.0, 2});
        const FiveList stands = rule.prove(1, TIN_MASS, {listOf(IRON), 12.0, 3});
        allPassed &= check(under.empty() && elsewhere.empty() && lighter.empty() && fiveListKey(proved) == TIN_KEY &&
                               fiveListKey(stands) == TIN_KEY && rule.proved(),
                           "5.0 list: a rock's looks summed in a job of their own prove its list at the sum's bar - "
                           "for the rock that is still the rule's, and not over a list proved before (got " +
                               shown(under) + ", " + shown(elsewhere) + ", " + shown(lighter) + ", " + shown(proved) +
                               ", " + shown(stands) + ")");
    }();
    // The order looks reach the rule in: one look's rows out at a time; of the looks taken meanwhile the newest whose
    // rows can be read is read next, the others count without their own, after that look
    [&] {
        SCMiner::FiveListFeed feed;
        const bool out = feed.look(looked(1, {}), true);
        const bool waits = !feed.look(looked(1, {}), true) && !feed.look(looked(1, {}), false) &&
                           !feed.look(looked(1, {}), true) && feed.rowsOut();
        feed.rowsRead(looked(1, TIN));
        const std::string one = shown(feed.rule().list());
        FiveListReads next;
        const bool readNext = feed.nextRows(next) && feed.rowsOut();
        const bool once = !feed.nextRows(next);
        feed.rowsRead(looked(1, TIN));
        const std::string two = shown(feed.rule().list());
        // (a look kept while its rock's list is proved meanwhile counts without its rows)
        SCMiner::FiveListFeed proved;
        proved.look(looked(1, {}), true);
        proved.look(looked(1, {}), true);
        proved.rowsRead(looked(1, TIN));
        proved.sumRead(1, TIN_MASS, {listOf(TIN), 12.0, 1});
        const bool notRead = !proved.nextRows(next) && !proved.rowsOut() && shown(proved.rule().list()) == TIN_KEY;
        allPassed &= check(out && waits && one == "nothing" && readNext && once && two == TIN_KEY && notRead,
                           "5.0 list: of the looks taken while a look's rows are out the newest whose rows can be read "
                           "is read next, the others count without theirs; one whose rock's list was proved meanwhile "
                           "is not read (got " + one + ", then " + two + ")");
    }();
    [&] {
        SCMiner::FiveListFeed feed;
        const Rows unread = {"14.68% TIN(ORE)537", "PA"};
        feed.look(looked(1, {}), true);
        const bool sums = feed.rowsRead(looked(1, unread));
        const bool rowsGoOn = feed.look(looked(1, {}), true);
        const bool second = feed.rowsRead(looked(1, unread));
        feed.sumRead(1, TIN_MASS, {listOf(TIN), 12.0, 1});
        const std::string proved = shown(feed.rule().list());
        // (one reading is no list yet, read alike on two cuts or not; a look without rows has none to sum)
        SCMiner::FiveListFeed once, twice, rowless;
        FiveListReads both = looked(1, TIN);
        both.tight = read(TIN);
        once.look(looked(1, {}), true);
        twice.look(looked(1, {}), true);
        rowless.look(looked(1, {}), true);
        const bool oneReading = once.rowsRead(looked(1, TIN));
        const bool alikeSums = twice.rowsRead(both);
        const bool none = rowless.rowsRead(looked(1, {}));
        allPassed &= check(sums && rowsGoOn && !second && proved == TIN_KEY && oneReading && alikeSums && !none,
                           "5.0 list: where a rock has no list after a look's rows its looks are summed in a job of "
                           "their own, one sum at a time - the next look's rows do not wait for it (got " + proved +
                               ")");
    }();
    // The list kept for its rock's mass
    [&] {
        FiveListRule rule;
        rule.add(looked(1, TIN, TIN_MASS));
        rule.add(looked(1, TIN, TIN_MASS));
        const FiveList other = rule.add(looked(2, TIN, TIN_MASS + 1));
        const FiveList another = rule.add(looked(3, IRON, TIN_MASS));
        const FiveList again = rule.add(looked(4, TIN, TIN_MASS));
        allPassed &= check(other.empty() && another.empty() && fiveListKey(again) == TIN_KEY && rule.proved(),
                           "5.0 list: a list once settled is kept for its rock's mass - one reading that says it "
                           "again proves it, not for another mass and not another list (got " + shown(other) + ", " +
                               shown(another) + ", then " + shown(again) + ")");
    }();
    // The list beside the rock on view
    [&] {
        FiveListView view;
        const FiveList tin = listOf(TIN), iron = listOf(IRON);
        view.given(1);
        const std::string beside = shown(view.look(true, 1, tin));
        const std::string lost = shown(view.look(true, 1, {}));
        view.look(true, 1, tin);
        const std::string before = shown(view.look(true, 2, iron));   // (the next stretch's rock is not given yet)
        view.given(2);
        const std::string left = shown(view.look(true, 2, {}));
        const std::string next = shown(view.look(true, 2, iron));
        view.gone();
        const std::string gone = shown(view.look(false, 2, iron));
        allPassed &= check(beside == TIN_KEY && lost == "nothing" && before == TIN_KEY && left == "nothing" &&
                               next == IRON_KEY && gone == "nothing",
                           "5.0 list: the stretch's list shows beside the rock the tally gave in it and leaves with "
                           "it (got " + beside + ", " + lost + ", " + before + ", " + left + ", " + next + ", " + gone +
                               ")");
    }();
    // What the tally says of a look
    [&] {
        SCMiner::FiveTally tally;
        SCMiner::RockStats rock;
        tally.add(figures("2322", "+25% 88%", "-35% 107.82"), rock);
        const bool first = tally.stretch() == 0 && tally.counted() && tally.leadingMass() == 2322;
        tally.add(figures("2382", "+25% 88%", "-35% 107.82"), rock);
        const bool off = tally.stretch() == 0 && !tally.counted() && tally.leadingMass() == 2322;
        tally.add(figures("815", "61%", "51.30"), rock);
        const bool next = tally.stretch() == 1 && tally.counted() && tally.leadingMass() == 815;
        for (int look = 0; look < SCMiner::FIVE_TALLY_NO_READ_LOOKS; look++) tally.add(SCMiner::FiveReads(), rock);
        const bool let = tally.stretch() == 2 && !tally.counted() && tally.leadingMass() == 0;
        allPassed &= check(first && off && next && let,
                           "5.0 tally: it says each look's stretch, whether the look counted for it - one row off "
                           "its leader does not - and the stretch's leading mass (stretch " +
                               std::to_string(tally.stretch()) + ")");
    }();
    // The log line is written from the reads the rule takes
    [&] {
        FiveListReads look = looked(3, TIN, TIN_MASS);
        look.tight.resize(2);
        look.rows[1].ms = 41.0f;
        look.tight[1] = {"54.00% TIN(ORE)340", 0.95f, 0.72f, 38.5f};
        look.summed = {listOf(TIN), 12.5, 2};
        const std::string line = SCMiner::fiveListJson(look);
        const std::string start = "{\"st\":3,\"cn\":1,\"m\":870,\"rows\":[{\"t\":\"14.68% TIN(ORE)537\",\"m\":0.9700,"
                                  "\"l\":0.8100},";
        const std::string second = "{\"t\":\"54.00% TIN(ORE)340\",\"m\":0.9700,\"l\":0.8100,\"ms\":41.0,"
                                   "\"tt\":\"54.00% TIN(ORE)340\",\"tm\":0.9500,\"tl\":0.7200,\"tms\":38.5}";
        const std::string sum = std::string("\"sum\":{\"k\":\"") + TIN_KEY + "\",\"lead\":12.500,\"n\":2}";
        // ...and by the bench's clock: when the look was taken, and that an earlier look's rows were out then
        FiveListReads clocked = looked(3, TIN, TIN_MASS);
        clocked.at = 12.34;
        clocked.behind = true;
        const bool timed = SCMiner::fiveListJson(clocked).rfind("{\"st\":3,\"cn\":1,\"m\":870,\"at\":12.340,\"bh\":1,"
                                                                "\"rows\":[", 0) == 0;
        const bool written = line.rfind(start, 0) == 0 && line.find(second) != std::string::npos && timed &&
                             line.find(sum) != std::string::npos && line.find("\"one\":") == std::string::npos;
        allPassed &= check(written, "5.0 list: the bench's log line is written from the look's reads as the rule "
                                    "takes them, with what each read took (got " + line.substr(0, 70) + ")");
    }();
}

namespace {

// A rock of tin on view, given in stretch 1, down the tally's path as the app drives it (fiveListLook,
// takeFiveListRows, showFiveList): each look's rows to the rule in their order, the stretch's list on view and what
// the record takes of it (fiveListForRecord) - and, with `sum`, the rock's looks summed where its rows leave no list
struct Recorded {
    SCMiner::RockScans::Scan scan;
    std::string shown;   // the list on view after the last look
};

Recorded recordedTin(const std::vector<Rows>& looks, const SCMiner::FiveListSummed* sum = nullptr, bool v5 = false) {
    SCMiner::FiveListFeed feed;
    SCMiner::FiveListView view;
    SCMiner::RockScans::Recorder record;
    SCMiner::RockStats rock;
    rock.ore = "Tin";
    rock.mass = (float)TIN_MASS;
    rock.scu = 6.09f;
    rock.resistance = 12.0f;
    rock.instability = 21.5f;
    rock.v5 = v5;
    record.taken(rock, rock, 1766433600, "prospector", "Aaron Halo", 1440, 1.0f);
    view.given(1);
    Recorded out;
    for (const Rows& rows : looks) {
        const FiveListReads look = looked(1, rows);
        if (feed.look(look, true)) {
            record.tried((float)look.mass);
            if (feed.rowsRead(look) && sum) feed.sumRead(1, TIN_MASS, *sum);
        }
        const FiveList& onView = view.look(true, feed.rule().stretch(), feed.rule().list());
        record.listed(rock.mass, SCMiner::fiveListForRecord(feed.rule(), onView));
        out.shown = shown(onView);
    }
    record.gone();
    const std::vector<SCMiner::RockScans::Scan> done = record.done();
    if (!done.empty()) out.scan = done.front();
    return out;
}

// The report's entry for the rock (RockScans::body), from its observed second on
std::string reported(const SCMiner::RockScans::Scan& scan) {
    const std::string body = SCMiner::RockScans::body({scan}, "3.1.2", 50000, "LIVE", "00112233aabbccdd");
    const size_t at = body.find("{\"observed\"");
    return at == std::string::npos ? body : body.substr(at);
}

// A made-up look of a rock's list for its sum (as AppChecks' lookOf builds them): each line's share sure at
// `shares` (hundredths, every other 30 under; `beside`: one more 5 under), its name, and its quality sure at
// `quality` with `next` 6 under it and every other value 20 under; a row past the list nothing but no lettering
SCMiner::FiveListLook summedLook(const std::vector<int>& shares, const std::vector<std::string>& names,
                                 const std::vector<int>& quality, const std::vector<int>& next, int beside) {
    const std::vector<int>& values = SCMiner::fiveListQualityValues();
    SCMiner::FiveListLook look;
    for (size_t r = 0; r <= shares.size(); r++) {
        SCMiner::FiveListLook::Row row;
        const bool line = r < shares.size();
        row.share.assign(10001, line ? -30.0 : -50.0);
        row.nothing = line ? -50.0 : 0.0;
        if (line) {
            row.share[(size_t)shares[r]] = 0.0;
            if (r == 0 && beside > 0) row.share[(size_t)beside] = -5.0;
            row.name = names[r];
        }
        row.quality.assign(values.size(), -20.0);
        for (size_t i = 0; line && i < values.size(); i++) {
            if (values[i] == quality[r]) row.quality[i] = 0.0;
            else if (values[i] == next[r]) row.quality[i] = -6.0;
        }
        look.rows.push_back(row);
    }
    return look;
}

// The rock parts the Ore Finder gives Beryl's quality for (ROCK_PARTS): a Beryl rock's two and Quantainium's one
std::vector<SCMiner::RockPart> berylParts() {
    std::vector<SCMiner::RockPart> out;
    for (int i = 0; i < SCMiner::ROCK_PART_COUNT; i++) {
        if (std::string(SCMiner::ROCK_PARTS[i].ore) == "Beryl") out.push_back(SCMiner::ROCK_PARTS[i]);
    }
    return out;
}

// What the Ore Finder's rock card says of each part's quality (MinerGUI::rockPartQuality) for the rocks of a system,
// "|" after each part; and a text as plain ASCII for a check's "got"
std::wstring finderQualities(const std::vector<SCMiner::RockPart>& parts, const std::string& system) {
    std::wstring out;
    for (const SCMiner::RockPart& part : parts) {
        const SCMiner::MinerGUI::PartQuality q = SCMiner::MinerGUI::rockPartQuality(part, system);
        out += std::to_wstring(q.low) + L"-" + std::to_wstring(q.high) + L" " + std::to_wstring(q.mostly) + L"/" +
               std::to_wstring(q.mostlyOr) + L"|";
    }
    return out;
}

std::string plainText(const std::wstring& text) {
    std::string out;
    for (const wchar_t c : text) out += c < 128 ? (char)c : c == 0x2013 ? '-' : c == 0xB7 ? '.' : '?';
    return out;
}

// Whether a text names one of Beryl's own values (324 ... 955; the old rocks') and none of Aslarite's (287 ... 963;
// Beryl's second row), or with `aslarite` the other way round
bool namesBerylRow(const std::wstring& text, bool aslarite) {
    const std::vector<int> own = {324, 547, 677, 717, 860, 937, 955}, second = {287, 575, 602, 741, 854, 927, 963};
    auto names = [&](const std::vector<int>& values) {
        return std::any_of(values.begin(), values.end(),
                           [&](int v) { return text.find(std::to_wstring(v)) != std::wstring::npos; });
    };
    return aslarite ? names(second) && !names(own) : names(own) && !names(second);
}

}  // namespace

// The list the tally's path shows goes to the rock scans' record - rock_scans.csv and the service - where two of the
// rock's looks read it alike, as the contents job's did; a list the looks summed alone proved shows and stays out
void checkFiveListToRecord(bool& allPassed) {
    [&] {
        const Recorded twice = recordedTin({TIN, TIN});
        const std::string csv = SCMiner::RockScans::csvLine(twice.scan, "2026-12-22 21:00:00");
        const std::string rock = reported(twice.scan);
        const bool taken = SCMiner::RockScans::partsText(twice.scan.parts) ==
                               "Tin 14.68 537; Tin 54.00 340; Copper 5.29 359; inert 26.01" &&
                           twice.shown == TIN_KEY && twice.scan.listTried && SCMiner::RockScans::sendable(twice.scan) &&
                           rock.find("\"list\":\"read\",\"parts\":[{\"ore\":\"Tin\",\"percent\":14.68,\"quality\":537},"
                                     "{\"ore\":\"Tin\",\"percent\":54.00,\"quality\":340},"
                                     "{\"ore\":\"Copper\",\"percent\":5.29,\"quality\":359},"
                                     "{\"inert\":true,\"percent\":26.01}]}") != std::string::npos;
        allPassed &= check(taken, "5.0 list to the record: the list the tally's stretch shows for the rock on view, "
                                  "read alike on two looks, is the rock's in rock_scans.csv and in the report to the "
                                  "service (got " + csv + " | " + rock + ")");
    }();
    [&] {
        // one reading, and the looks summed proving the list where no reading did: what shows, and what goes
        const SCMiner::FiveListSummed sum{listOf(TIN), 12.0, 3};
        const Recorded once = recordedTin({TIN});
        const Recorded bySum = recordedTin({{"PA"}}, &sum);
        // ...and a Nyx I rock of 5.0, its list read alike: in rock_scans.csv, not sent (RockScans::sendable)
        const Recorded nyx = recordedTin({TIN, TIN}, nullptr, true);
        const bool kept = once.shown == "nothing" && once.scan.parts.empty() && once.scan.listTried &&
                          bySum.shown == TIN_KEY && bySum.scan.parts.empty() && bySum.scan.listTried &&
                          reported(bySum.scan).find("\"list\":\"tried\",\"parts\":[]") != std::string::npos &&
                          nyx.scan.parts.size() == 4 && !SCMiner::RockScans::sendable(nyx.scan);
        allPassed &= check(kept, "5.0 list to the record: one reading gives the record nothing, a list the looks "
                                 "summed proved alone shows and stays out of it - the record's rule is two readings "
                                 "alike - and a Nyx I rock's list stays in rock_scans.csv, not sent (got " +
                                     once.shown + ", " + bySum.shown + " with " +
                                     std::to_string(bySum.scan.parts.size()) + " parts, " +
                                     std::to_string(nyx.scan.parts.size()) + ")");
    }();
}

// Beryl's two rows of quality values (ORE_BANDS): a Stanton or Pyro rock's Beryl comes at Beryl's own values, a Nyx I
// rock's at Aslarite's, which the game's resource type points at (his word, 22 Dec 2026) - each reader takes both
void checkBerylRows(bool& allPassed) {
    [&] {
        const Rows stanton = {"8.12% BERYL(RAW) 860", "70.55% BERYL(RAW) 324", "21.32% INERTMATERIALS 0"};
        const Rows nyx = {"7.82% BERYL(RAW) 854", "85.53% BERYL(RAW) 287", "6.63% INERTMATERIALS 0"};
        const Rows quantainium = {"8.40% QUANTAINIUM(RAW) 852", "30.21% QUANTAINIUM(RAW) 514", "6.07% BERYL(RAW) 677",
                                  "55.30% INERTMATERIALS 0"};
        const std::string a = shown(listOf(stanton)), b = shown(listOf(nyx)), c = shown(listOf(quantainium));
        allPassed &= check(a == "Beryl:8.12:860;Beryl:70.55:324;-:21.32:0;" &&
                               b == "Beryl:7.82:854;Beryl:85.53:287;-:6.63:0;" &&
                               c == "Quantainium:8.40:852;Quantainium:30.21:514;Beryl:6.07:677;-:55.30:0;",
                           "Beryl's two rows: a Stanton Beryl rock's list at Beryl's own values and a Nyx I one's at "
                           "Aslarite's both read whole, and so does a Quantainium rock's with a Beryl part at an old "
                           "value (got " + a + ", " + b + ", " + c + ")");
    }();
    [&] {
        // the contents job's rules (nameContentsByRock, contentsHold, qualityOfOre) and the refinery terminal's take
        // either row, and no value between them
        SCMiner::RockContents stanton;
        stanton.parts = {{"", false, 8.12f, 860}, {"", false, 70.55f, 324}, {"", true, 21.32f, 0}};
        const bool named = SCMiner::nameContentsByRock("Beryl", stanton) && SCMiner::contentsHold(stanton) &&
                           stanton.parts[0].ore == "Beryl" && stanton.parts[1].ore == "Beryl";
        const bool terminal = SCMiner::refineryQualityFits("Beryl (Raw)", 860) &&
                              SCMiner::refineryQualityFits("Beryl (Raw)", 854) &&
                              !SCMiner::refineryQualityFits("Beryl (Raw)", 858);
        const bool either = SCMiner::qualityOfOre("Beryl", 955) && SCMiner::qualityOfOre("Beryl", 963) &&
                            !SCMiner::qualityOfOre("Beryl", 958);
        allPassed &= check(named && either && terminal,
                           "Beryl's two rows: the contents job names and holds a Stanton Beryl rock's list at 860 and "
                           "324, Beryl comes at 955 and at 963 (one of each row), not at 958, and the refinery "
                           "terminal takes Beryl at 860 and 854, not at 858 (got " +
                               std::string(named ? "named" : "not named") + ", " +
                               (either ? "either row" : "not either row") + ", " +
                               (terminal ? "terminal" : "not the terminal") + ")");
    }();
    [&] {
        // the looks summed: a Stanton Beryl rock's lines printed 860 and 324, each read next as Aslarite's 854
        // and 287 - two looks give its own values, never Aslarite's
        const SCMiner::FiveListLook first =
            summedLook({812, 7055, 2132}, {"Beryl", "Beryl", "Inert"}, {860, 324, 0}, {854, 287, 0}, 0);
        const SCMiner::FiveListLook second =
            summedLook({812, 7055, 2132}, {"Beryl", "Beryl", "Inert"}, {860, 324, 0}, {854, 287, 0}, 813);
        SCMiner::FiveListSum sum;
        sum.forRock(1500, 1);
        sum.add(first);
        sum.add(second);
        const SCMiner::FiveListChoice choice = sum.choose();
        const std::string key = SCMiner::sumKeyOfChoice(choice);
        allPassed &= check(choice.given && key == "Beryl:8.12:860;Beryl:70.55:324;-:21.32:0;",
                           "Beryl's two rows: a Stanton Beryl rock's looks summed give its lines at 860 and 324, not "
                           "Aslarite's 854 and 287 the reader leans to next (got " + key + " at " +
                               std::to_string(choice.lead) + ")");
    }();
    // The Ore Finder's rock card, a check a place: Beryl's parts at the row of the system's rocks
    const std::vector<SCMiner::RockPart> parts = berylParts();
    {
        const std::wstring stanton = finderQualities(parts, "STANTON"), pyro = finderQualities(parts, "PYRO");
        allPassed &= check(parts.size() == 3 && stanton == pyro && namesBerylRow(stanton, false),
                           "Beryl's two rows: the Ore Finder gives a Beryl rock's parts and Quantainium's Beryl part "
                           "at Beryl's own values in Stanton and in Pyro, the old rocks (got " +
                               plainText(stanton) + " / " + plainText(pyro) + ")");
    }
    {
        // ...in Nyx at Aslarite's: what the same parts made of Aslarite, whose one row is Beryl's second, come at
        std::vector<SCMiner::RockPart> aslarite = parts;
        for (SCMiner::RockPart& part : aslarite) part.ore = "Aslarite";
        const std::wstring nyx = finderQualities(parts, "NYX");
        allPassed &= check(parts.size() == 3 && nyx == finderQualities(aslarite, "NYX") && namesBerylRow(nyx, true),
                           "Beryl's two rows: the Ore Finder gives the same parts at Aslarite's values in Nyx, the "
                           "rocks 5.0 brought (got " + plainText(nyx) + ")");
    }
    {
        // ...and under All systems those of the system the player is in, Beryl's own while none is known
        const std::string inNyx = SCMiner::MinerGUI::oreFinderRockSystem("ALL", "NYX"),
                          unknown = SCMiner::MinerGUI::oreFinderRockSystem("ALL", ""),
                          filtered = SCMiner::MinerGUI::oreFinderRockSystem("PYRO", "NYX");
        allPassed &= check(inNyx == "NYX" && unknown.empty() && filtered == "PYRO" &&
                               finderQualities(parts, unknown) == finderQualities(parts, "STANTON"),
                           "Beryl's two rows: under All systems the Ore Finder takes the rocks of the system the "
                           "player is in, Beryl's own values while none is known; filtered, the system it is "
                           "filtered to (got " + inNyx + ", '" + unknown + "', " + filtered + ", " +
                               plainText(finderQualities(parts, unknown)) + ")");
    }
}

}  // namespace selftest_detail
