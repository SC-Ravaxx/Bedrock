#pragma once
// The 5.0 panel's composition list decided by ONE plain rule in the stretch of the figures' tally (FiveTally.h),
// beside today's list logic and in its place where the tally decides (fiveTallyDecides). The spec is list_replay.py's
// list_reading() and list_rule() and, for the order looks reach the rule in, list_order.py; this is their port,
// line for line.
//
// A READING is one look's list rows as the line reader read them, walked from the top to the list's end: until the
// shares add up to the rock and the row under them is no line. It COUNTS where every row walked reads a share, a
// name and - an ore's - a quality, the shares add up, no line stands under the list that does not fit it, every
// quality is one of its ore's values and the list is not the scan's stand-in (the inert rest alone) - on a
// look the tally counted, for the ROCK that look's stretch has: the stretch and its leading mass. The rock's list
// is SETTLED on the reading most of its looks gave, at FIVE_LIST_READINGS alike and FIVE_LIST_LEAD times the
// runner-up. A look is ONE reading whatever cuts of its rows read alike: two cuts of one look share their pixels,
// they are one voice. The list is PROVED where the rock's looks SUMMED (FiveListSum) reach their bar. A list once
// settled or proved is KEPT for its rock's mass: one reading that says it again proves it. A rock whose list is
// proved asks for no more rows; a new stretch, or
// another mass leading in it, starts with nothing counted, and a stretch with no mass leading has no rock to
// count for. The list shows beside the rock the tally gave in its stretch and leaves with it (FiveListView).
// Looks come in the order FiveListFeed gives them: no clock, no picture and no reader in here.

#include "RockScans.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace SCMiner {

struct RockContents;

// The rule's constants, as measured on 188 sightings with a list to judge (lists_1212\NOTES_lists.md)
// A list is settled by two readings alike, of two looks: one reading that passes every check showed a wrong list on
// 10 looks of 3 rocks (a share's last numeral off inside the sum's window); two alike, with the sum and the kept
// list, on none. Two cuts of ONE look alike are no second reading: of 2,282 such looks on 16 sets 3 read a numeral
// wrong on both cuts (session 222823, the 4,628 kg rock: the inert rest 7.95 for 7.93; lists_cpp_1212 class7.out)...
inline constexpr int FIVE_LIST_READINGS = 2;
// ...its leader three times the runner-up's readings, the figures' own number (FIVE_TALLY_LEAD)
inline constexpr int FIVE_LIST_LEAD = 3;

// One line of a list: its ore ("Inert" for the inert rest), its share in hundredths of a per cent, its quality
struct FiveListEntry {
    std::string ore;
    int share = 0;
    int quality = 0;
    bool operator==(const FiveListEntry& o) const { return ore == o.ore && share == o.share && quality == o.quality; }
};
// A list as one value, its lines from the top; empty: none
using FiveList = std::vector<FiveListEntry>;

// One row of the list as the line reader read it on one cut: its text, its characters' mean and least certainty
// (-1 where the cut was not read) and the ms the read took (-1 where the row came read with its look)
struct FiveListRowRead {
    std::string text;
    float mean = -1, least = -1;
    float ms = -1;
};
// What looks summed give (FiveListSum): the likeliest list that adds up, its lead, the looks counted (0: not summed)
struct FiveListSummed {
    FiveList list;
    double lead = 0;
    int looks = 0;
};
// One look's list, filled once (readFiveListLook, RockContents.h): the bench's log line is written from it
// (<csv>.lists.jsonl) and the rule reads it - what the log says is what the rule saw
struct FiveListReads {
    int stretch = -1;                     // the tally's stretch the look belongs to (FiveTally::stretch)
    bool counted = false;                 // ...whether the tally counted the look for it (FiveTally::counted)
    int mass = 0;                         // ...and the stretch's leading mass then, 0 for none
    std::vector<FiveListRowRead> rows;    // the list's rows from the top on their cut by label, as far as read
    std::vector<FiveListRowRead> tight;   // ...and, for the bench's log alone, each cut three units tighter
    FiveListSummed summed;                // the rock's looks summed, this one among them
    FiveListSummed alone;                 // ...and this look summed alone: the bench's log alone
    double rowsMs = 0, sumMs = 0;         // what the rows by line and the sums took
    bool behind = false;                  // taken while an earlier look's rows were out: it counts without its own
    double at = -1;                       // the second the look was taken, by the bench's clock: its log alone
};

// A look's reading: its rows walked from the top to the list's end; empty where it does not count
FiveList fiveListReading(const std::vector<FiveListRowRead>& rows);
// Whether that walk needs the row under those read: each of them reads, and their shares fall short of the rock
// or the row under the list has not been read yet
bool fiveListWalkOpen(const std::vector<FiveListRowRead>& rows);
// The rows a look's job reads by line (readFiveListLook): those the walk needs, on one cut - what the bench's clock
// charges the job
int fiveListRowsRead(const FiveListReads& look);
// A list as the bench writes one: 'ore:share:quality;' a line, '-' for the inert rest
std::string fiveListKey(const FiveList& list);
// ...and as the rock view takes one
RockContents fiveListContents(const FiveList& list);

class FiveListRule {
public:
    // Whether a look's rows are to be read: the tally counted it for a rock - its stretch has a leading mass -
    // whose list is not proved yet
    bool asks(int stretch, bool counted, int mass) const;
    // One look. The list of its stretch's rock: the proved one, else the settled one; empty for none
    const FiveList& add(const FiveListReads& look);
    // The rock's looks summed in a job of their own: they prove their list where that rock is still the rule's
    // and its list is not proved yet
    const FiveList& prove(int stretch, int mass, const FiveListSummed& summed);
    // Whether that rock is the rule's and its list not proved yet
    bool open(int stretch, int mass) const;
    // ...as of the last look, and that look's stretch
    const FiveList& list() const { return list_; }
    int stretch() const { return stretch_; }
    bool proved() const { return !proved_.empty(); }
    // Whether that list was read whole and alike on FIVE_LIST_READINGS looks of the stretch: a settled list always,
    // one proved by the looks summed or by one reading that says the kept list not always
    bool readAlike() const;

private:
    // a list read in the stretch and the looks that read it
    struct Count {
        FiveList list;
        int readings = 0;
    };
    void count(const FiveList& reading);
    // the stretch's leading list where it is settled; empty where it is not
    FiveList settled() const;
    // whether a reading says the list kept for the mass again: the same rock, seen again
    bool saysKept(const FiveList& reading, int mass) const;
    // whether the stretch's looks summed prove their list: at the sum's bar, and a list that counts
    static bool provedBySum(const FiveListSummed& summed);

    // The rock the counts are for: a stretch of the tally and its leading mass. A stretch can hold looks of two
    // rocks - started again after looks without a read while the old panel was still up, it read one figure there
    // and the next rock's did not contradict it twice (session 113146, the 575 kg rock: the 507 kg rock's list,
    // proved by that one look, stood beside it for 16 looks)
    int stretch_ = -1;
    int mass_ = 0;
    std::vector<Count> counts_;       // in the order first read: among lists read equally often the first leads
    FiveList proved_;
    FiveList list_;                   // the stretch's list as of the last look
    std::map<int, FiveList> kept_;    // by the rock's mass, for the session
};

// The order looks reach the rule in where their rows are read in a job beside the figures - the app's, and the
// bench's by its clock. One look's rows are out at a time: of the looks taken meanwhile the newest whose rows can be
// read is kept to be read next, the others count without their own, after that look. Where a rock has no list after
// a look's rows its looks are summed with that look - in a job of their own, one at a time, so that the next look's
// rows never wait for a sum: its pass costs a look and more (0.9 s where it ran, lists_1212), and in one job with the
// rows 444 of 3,116 looks counted without rows (lists_cpp_1212 app6_2.out)
class FiveListFeed {
public:
    // A look the tally took; `readable`: its rows can be read. True: they are to be read now and come back by
    // rowsRead(). False: the look counted as it is, or waits behind the look whose rows are out - kept to be read
    // next where its rows can be read (nextRows), the look kept before it then counting without its own
    bool look(const FiveListReads& look, bool readable);
    // The look whose rows were out, as read: it counts, and after it the looks taken since without their rows. True:
    // its rock has no list yet and no sum is out - the rock's looks are to be summed with this one, and sumRead()
    // brings what they give
    bool rowsRead(const FiveListReads& look);
    // After rowsRead: the look kept to be read next, where the rule still asks for its rows - true: `look` is it, and
    // its rows are to be read now and come back by rowsRead(); false: none was kept, or it counted without its rows
    bool nextRows(FiveListReads& look);
    void sumRead(int stretch, int mass, const FiveListSummed& summed);
    const FiveListRule& rule() const { return rule_; }
    bool rowsOut() const { return rowsOut_; }

private:
    FiveListRule rule_;
    bool rowsOut_ = false;
    bool sumOut_ = false;
    std::vector<FiveListReads> behind_;   // the looks taken while the rows were out that count without their rows
    std::optional<FiveListReads> next_;   // ...and the newest whose rows can be read, kept to be read next
};

// The list beside the rock on view: the rule's list of the stretch the tally gave that rock in
class FiveListView {
public:
    // The rock went off view, and its list with it
    void gone();
    // The tally gave a rock in this stretch: another stretch's list leaves with its rock
    void given(int stretch);
    // After a look of `stretch`, whose list is `list`: the list on view, the stretch's own while its rock is on view
    const FiveList& look(bool rockOnView, int stretch, const FiveList& list);

private:
    int stretch_ = -1;
    FiveList list_;
};

// What the list on view gives the rock scans' record (rock_scans.csv and the service, RockScans::Recorder::listed):
// its parts in the panel's order, the inert rest as inert - where it is the rule's list and two looks read it alike
// (readAlike), the record's rule for a list as the contents job had it (RockScans::ListReadings). None else: a list
// proved by the looks summed alone shows, as it did beside the contents job, and stays out of the record.
std::vector<RockScans::ScanPart> fiveListForRecord(const FiveListRule& rule, const FiveList& onView);

}  // namespace SCMiner
