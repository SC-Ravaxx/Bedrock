#pragma once
// The 5.0 list's shares chosen as the likeliest set that adds up, over the
// looks of one rock (the cloud's proposal C, with B for the qualities: docs
// five-list-bright-ground, tools/five_list_probe.py `chosen`).
//
// A look's list lines are cut three ways each - the share, the ore's name
// and the quality on their own, where the layout puts them - and nothing of
// a share or a quality is read and then checked. The line reader's own
// probabilities say how likely every share there is (0.01 % to 100.00 %) and
// every quality an ore can have; a rock's looks add these up, and the list
// is the likeliest set of shares that adds up to the rock, each line's ore as
// most looks read it, each quality the likeliest of that ore's values (its
// eight, Beryl's of both its rows).
// It comes with its lead - ln P of the choice less ln P of the best other -
// and is given only at a lead of FIVE_LIST_SUM_BAR or more.
//
// Three safeguards (his decision of 6 December 2026): the sum starts anew
// with every rock (forRock, as the app's list memory does); looks that are
// (nearly) the same count once (a player standing still gives many alike
// looks, and one look's lead given k times is k times its lead, also for a
// wrong list); and the bar.
#include <opencv2/core.hpp>

#include <array>
#include <map>
#include <string>
#include <vector>

namespace SCMiner {

class TextLineReader;
struct FiveFigure;

// The lead a summed list needs to be given (ln P of the list less ln P of the
// best other list)
constexpr double FIVE_LIST_SUM_BAR = 10.0;
// A line whose share's cut is likelier no lettering than any share by this
// much is no line of the list on that look: its name and quality are not read
constexpr double FIVE_LIST_EMPTY = 8.0;
// The nets a look's list is read on side by side - its rows in the rows' job, its words in the sum's: the reader's
// own and reading ahead's copies of the model (TextLineReader::probabilities). Measured in the app's own code at
// Idle, OpenCV at the app's 6 threads, 160 looks each in ABBA order (lists_cpp_1212 nets8.out): a sum 608 / 576 /
// 381 ms alone on 1 / 2 / 4 nets (CPU 1,717 / 1,070 / 1,157 ms), 787 / 736 / 636 ms beside the next look's figures,
// and those figures 705 / 822 / 480 ms a look (median) beside it; a look's rows 286 / 289 / 157 ms (CPU 847 / 504 /
// 519 ms). The copies are reading ahead's, made at the first look whatever this is: 4 nets add no memory
constexpr size_t FIVE_LIST_NETS = 4;

// Where a list line's three words stand in its whole-line cut
// (FiveFigure::labelRow): share, name and quality, each [from, to) in the
// cut's pixels (readPanelFive; empty where the cut has none of it)
using FiveListWords = std::array<int, 6>;

// What one look says of its list: per line from the top, ln P of every share
// (by its hundredths, 1 to 10000), of no lettering at all, the ore's name as
// read on its own (snapped, "Inert" for the inert rest, "" unread) and ln P of
// every quality value an ore has (fiveListQualityValues)
struct FiveListLook {
    struct Row {
        std::vector<double> share;   // [0] unused
        double nothing = 0;
        std::string name;
        std::vector<double> quality;
    };
    std::vector<Row> rows;
};

// Every value ORE_BANDS has, once, ascending: the qualities a look weighs
const std::vector<int>& fiveListQualityValues();

// The list a sum of looks gives
struct FiveListChoice {
    bool any = false;                 // a set of shares that adds up was found
    bool given = false;               // ...every name read, not the scan's stand-in, at the bar
    std::vector<int> shares;          // hundredths
    std::vector<std::string> ores;    // "Inert" for the inert rest, "?" unread
    std::vector<int> qualities;       // 0 for the inert rest
    double lead = 0;                  // the least of the shares' and the qualities' leads
    double sharesLead = 0;
    bool leadAtLeast = false;         // ...at least this (FiveListSum::choose not exact)
    int looks = 0;                    // looks in the sum
    std::string note;
};

// A rock's looks summed. Kept for the rock on view alone, and handed to a
// reading as a copy (as FiveListMemory).
struct FiveListSum {
    float mass = 0;                   // the rock on view it sums for
    int restarts = -1;                // ...and the steadier's count of new starts then
    int given = 0;                    // looks handed to it, alike ones too
    int counted = 0;                  // ...counted
    std::vector<std::vector<double>> share;    // per line, summed
    std::vector<double> nothing;
    std::vector<int> having;                   // per line, the looks that cut it
    std::vector<std::map<std::string, int>> names;
    std::vector<std::vector<double>> quality;
    // each counted look's leanings, to tell a look alike one counted before:
    // per line, (candidate, ln P less the line's best) for every candidate
    // within FIVE_LIST_ALIKE_RANGE of it - shares 1..10000, 0 for no
    // lettering, quality values from 10001 on
    std::vector<std::vector<std::vector<std::pair<int, float>>>> leanings;
    std::vector<std::vector<std::string>> lookNames;   // ...and the names each read
    // A new rock: another mass on view, or the steadier starting again
    void forRock(float viewMass, int steadierRestarts);
    // The look into the sum - unless it is alike a look counted already
    // (fiveListLooksAlike): false then, and the sum stays as it was
    bool add(const FiveListLook& look);
    // `exact`: the leads as they are; else a shares' lead well over the bar
    // may be given as less than it is (leadAtLeast) - the choice is the same
    FiveListChoice choose(double bar = FIVE_LIST_SUM_BAR, bool exact = false) const;
    // How far the look is from the nearest look counted (fiveListLookDistance),
    // -1 where none is counted
    double nearest(const FiveListLook& look) const;
};

// What one look's list lines give: each line's three words read by the
// reader's probabilities. Lines from the top until the first the look could
// not cut; `words` beside `list` (FiveLook::listWords).
FiveListLook fiveListLookOf(const std::vector<FiveFigure>& list, const std::vector<FiveListWords>& words,
                            TextLineReader& lines);

// ln P of every share (index: its hundredths, 1..10000) on a word's
// probabilities (TextLineReader::probabilities): 6.24% or, for a reader that
// lets the point fall, 624%, whichever is likelier. [0] is unused.
// Empty where the alphabet lacks a numeral, the point or the per cent sign.
std::vector<double> fiveShareLikelihoods(const cv::Mat& probabilities, const TextLineReader& lines);

// How far two looks' leanings are apart: the most any candidate's ln P less
// its line's best differs (each taken no lower than -FIVE_LIST_ALIKE_RANGE),
// over every line; infinity for a different number of lines or names
double fiveListLookDistance(const std::vector<std::vector<std::pair<int, float>>>& a,
                            const std::vector<std::vector<std::pair<int, float>>>& b);
constexpr double FIVE_LIST_ALIKE_RANGE = 20.0;
// Two looks this close or closer count once (SCMINER_FIVE_LIST_ALIKE in dev
// builds, a negative value: none)
double fiveListAlike();
std::vector<std::vector<std::pair<int, float>>> fiveListLeanings(const FiveListLook& look);

// A choice as the bench writes a list: ore:share:quality; per line, '-' for
// the inert rest
std::string sumKeyOfChoice(const FiveListChoice& c);

// The summed choice in the app: SCMINER_FIVE_LIST_SUM=0 turns it off (dev)
bool fiveListSumOn();

// For the replica against the probe: a picture's list lines cut as
// readPanelFive cuts them, the panel's labels at (L, T) and size s
void fiveListRowsAt(const cv::Mat& bgr, int L, int T, double s, std::vector<FiveFigure>& rows,
                    std::vector<FiveListWords>& words);

}  // namespace SCMiner
