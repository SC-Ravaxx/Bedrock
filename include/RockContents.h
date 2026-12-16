#pragma once
// What a rock is made of, read off the scan panel's composition list.
//
// Under the figures the panel lists the rock part by part:
//
//     COMP.                 21.30 SCU
//     10.55%  IRON (ORE)         664
//     36.10%  IRON (ORE)         325
//     53.33%  INERT MATERIALS      0
//
// a share of the rock, what it is, and its quality - the number the crafting
// bench reads off the refined material. A rock of an ore is built from parts
// (ROCK_PARTS, MiningHardware.h): a little of the ore at any quality, the
// bulk of it out of the ore's two lowest values, a side ore or two, and the
// rest inert. So the same ore stands in the list twice, and the line worth
// having is the small one.
//
// The list stands under the panel's label column, at a place and a lean of
// its seat's own, so its table is found by its lettering - the column the
// shares begin at, the column the qualities end at - and its words are read
// by the second reader, share, name and quality each on its own: a whole
// line is too wide for it. What it gives back is checked the way no single
// figure of the panel can be: the shares have to add up to the rock, and
// every quality has to be one of the eight values its ore has.

#include <opencv2/core.hpp>

#include "FiveListRule.h"
#include "FiveListSum.h"

#include <cstddef>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace SCMiner {

struct ScanPanel;
class TextLineReader;

struct RockPartRead {
    std::string ore;         // as the signature table spells it; "" for the inert rest
    bool inert = false;
    float percent = 0;       // of the rock
    int quality = 0;         // as printed: one of the ore's eight values, 0 for the inert rest
    std::string shareText, nameText, qualityText;   // as the reader gave them, for the tools
};

// One line of a 5.0 list as one look read it, whole list or not: its share,
// ore and quality where the line reads all three (the inert rest none), and
// the share's numerals before its per cent sign whatever else read - for the
// rock's other looks to vouch for it (FiveListMemory)
struct FiveListSlot {
    bool parsed = false;
    bool empty = false;      // neither a share nor a name: no line of the list stands there
    float percent = 0;
    std::string ore;         // "Inert" for the inert rest
    int quality = 0;
    std::string numerals;    // "4117" for 41.17%
};

struct FiveListSumRead;
struct FiveListPut;

struct RockContents {
    std::vector<RockPartRead> parts;   // in the panel's order
    bool whole = false;      // every line made sense, and the shares add up to the rock
    float sum = 0;           // of the shares read
    std::string note;        // for the tools: why not, or how it was read
    double ms = 0;
    std::vector<FiveListSlot> lines;   // 5.0: each line read on the look, from the top
    // 5.0: whether every line was read alike on another look of the rock
    // (fiveListLinesAlike), read in a job of its own; none where not asked
    std::shared_ptr<std::future<bool>> linesAlike;
    // 5.0: a reading not whole - its list put together line by line over the
    // rock's looks (fiveListPutTogether), in a job of its own; none where not
    // asked
    std::shared_ptr<FiveListPut> putTogether;
    // 5.0: what the look gave the rock's summed list, and the list the sum
    // gives with it (readFiveListSum); none where the look was not summed
    std::shared_ptr<const FiveListSumRead> summed;
};

// A look's part in its rock's summed list (FiveListSum) and what the sum
// gives with it
struct FiveListSumRead {
    FiveListLook look;        // for the rock's sum (FiveListSum::add)
    bool counted = false;     // ...counted there: no look alike it was counted before
    FiveListChoice choice;    // the sum's choice with this look
    RockContents list;        // ...as a list: whole where it is given at the bar and passes every check of a list
};

// What the looks of the rock on view read on each line of its list: kept for
// that rock alone, and handed to a reading as a copy (readFiveContents).
// Another mass on view, or the steadier starting its sums again, and it is
// another rock's: forRock forgets it.
struct FiveListMemory {
    std::vector<std::vector<FiveListSlot>> slots;   // per line, every reading of it
    float mass = 0;          // the rock on view it was read for
    int restarts = -1;       // ...and the steadier's count of new starts then
    void forRock(float viewMass, int steadierRestarts);
    void add(const RockContents& read);
};

// The rock gone from the view (Application::clearRockView): its list memory
// and its looks summed go with it, whatever the next rock weighs - forRock
// alone keeps both for a rock one figure off, and that rock's looks would sum
// with the last one's. The bench lets a rock go the same way: on his Gatac
// Hyun recording of 11 December 2026 two Agricium rocks of 157 and 152 kg
// came one after the other, the view gone between them, and the bench showed
// 157 kg's summed list beside 152 kg where the app read 152 kg's own.
void forgetRockLists(FiveListMemory& memory, FiveListSum& sum);

// Every whole 5.0 list the view got, by the rock it was read for (its mass,
// the last eight rocks'). A share misread alike on two looks passes every
// check of a list and the second of two: in the hue copy of session 222823
// the 4,628 kg rock's inert 7.93 read 7.93 once and 7.95 twice, and 7.95 went
// on view. Where another whole reading for the rock said the list with one
// share otherwise, that share is in doubt: two alike show the list only once
// its readings lead the other's by two (inDoubt).
struct FiveListVotes {
    struct Rock {
        float mass = 0;
        std::vector<std::string> keys;   // each whole reading's list as one line (listKeyOf)
    };
    std::vector<Rock> rocks;
    void add(float mass, const std::string& key);
    bool inDoubt(float mass, const std::string& key) const;
};

// A 5.0 look that left no rock on view, its own mass read alike twice: the
// lines of its list as cut, kept unread for the rock of that mass, whose
// figures the view has not given yet (Application::noteFiveLookForList)
struct FiveLookBefore {
    float mass = 0;
    std::vector<FiveFigure> list;
};

// A whole 5.0 reading for the rock of `mass` whose every line another look of
// the rock read alike: one of the rock's readings so far (`memory`), or - read
// now, the newest first, and only where those lack the line - one of the looks
// of its mass from before its figures came (`before`). Per line two looks
// alike, not the whole list twice (line bright round 4): on session 232327
// the 1,176 kg rock's three looks before its figures read every line, and the
// one look with its figures on view read them whole - the rock was gone before
// a second. `rowsRead`: the lines read for it.
bool fiveListLinesAlike(const RockContents& read, float mass, const FiveListMemory& memory,
                        const std::vector<FiveLookBefore>& before, TextLineReader& lines, int* rowsRead = nullptr);

// A 5.0 reading for the rock of `mass` that is not whole, its list put
// together line by line over the rock's looks: the rock's readings so far
// (`memory`), the looks of its mass from before its figures came (`before`,
// read now down to the first line a look did not cut) and this look's rows
// (those `read` read, the rest of `list` read now). Every line a value read
// alike on two of them - never one -, the shares adding up to the rock, every
// quality one of its ore's, a rock of its kind and the mass fitting its list
// (byTwoLooks, as readFiveContents' second voice); none where a line was read
// alike twice as another value its ore can have, too. A rock seen for a look
// or two with its figures is gone before two whole readings agree, though
// each line of its list was read alike on two looks. `out` gets the list
// ("5.0: put together by its lines"); `rowsRead`: the lines read for it.
bool fiveListPutTogether(const RockContents& read, const std::vector<FiveFigure>& list, const std::string& rockOre,
                         float mass, float scu, const FiveListMemory& memory, const std::vector<FiveLookBefore>& before,
                         TextLineReader& lines, RockContents& out, int* rowsRead = nullptr);

// That job's answer: the list put together, whole where there was one
struct FiveListPut {
    std::future<RockContents> job;
};

// Two masses read for one rock: the same, or the same with one figure
// misread (21,460 and 21,464 on one Copper rock, look by look). Two rocks a
// pilot looks at one after the other do not differ in a single figure.
bool sameMassRead(float a, float b);

// "10.55%" -> 10.55; also "1055%" and "10.55", which the reader writes when
// it loses the full stop or the sign. False for anything that is no share.
bool parseShare(const std::string& text, float& percent);
// "664" -> 664, with the letters a reader of words puts for numerals (O, I,
// S, B) put right. False for anything that is no whole number up to 1000.
bool parseQuality(const std::string& text, int& quality);
// Whether a quality is one of the ore's eight values (ORE_BANDS)
bool qualityOfOre(const std::string& ore, int quality);

// The names the list's lines have by the rock's own kind, where the reader
// was not asked for them: a rock of `rockOre` holds the ores ROCK_PARTS
// names and an inert rest, in whatever order the panel lists them, and a
// line is the ore whose value its quality is - within what that part of the
// rock can come to. The line without a quality is the inert rest. Fills in
// `ore`/`inert` and says yes when every line's quality is one ore's and no
// other's - or, where two ores have the value (Hephaestanite and Quartz at
// 330), when the rock's other lines or its weight leave one: `kgPerScu` is
// the panel's mass over its SCU, 0 where not known.
bool nameContentsByRock(const std::string& rockOre, RockContents& contents, double kgPerScu = 0);

// Whether named lines can be a rock's of that kind, or a piece of one: a rock
// has one part of its ore that comes at any quality and one out of the two
// lowest values, so two lines of the ore above those are not its lines - an
// Ice rock's 322 misread as 922, which is a value Ice has, would make a
// second such line. Says yes for a kind ROCK_PARTS does not have, and of
// ores the kind does not hold.
bool contentsFitRock(const std::string& rockOre, const RockContents& contents);

// Whether a list hangs together: every part named, every quality one its ore
// has, and the shares adding up to the rock - which is a little under 100,
// since the panel cuts each share off after its second place. Sets `whole`
// and `sum`.
bool contentsHold(RockContents& contents);

// The composition list of a panel whose label column was found (ScanPanel::
// labels, labelScale). `rockOre` is the name the panel's own heading gave,
// "" when it was not read: with it the lines' names follow from the rock's
// kind and only shares and qualities are read; without it, or where that
// does not fit, the names are read too. `kgPerScu`, the rock's mass over its
// SCU, helps name the lines by the rock's kind (nameContentsByRock). Some
// 50 ms a word, 200 to 350 ms a list, so not on a window's thread.
bool readRockContents(const cv::Mat& frame, const ScanPanel& panel, const std::string& rockOre,
                      TextLineReader& lines, RockContents& out, double kgPerScu = 0);

// The part of the picture the list is looked for in - all the reader looks
// at, so a caller that reads on another thread need keep no more than this:
// the same reading comes of the cut-out, with the panel's `labels` moved by
// the cut-out's corner. Empty where no label column was found.
cv::Rect rockContentsRegion(const ScanPanel& panel, const cv::Size& frame);

struct RockStats;
struct FiveLook;
struct FiveFigure;
// A 5.0 panel's composition, off the lines readPanelFive cuts whole under
// COMPOSITION (FiveLook::list: share, ore's name, quality), each read by line
// where the look has not read it yet. Whole where the lines from the top add
// up to the rock (fiveListByLine), every ore's quality is one of its values
// (the inert rest's is 0 by its name), the list is not the scan's stand-in
// (the inert rest alone), its lines fit the rock's kind where `rockOre` is
// known (contentsFitRock), and the rock on view weighs what the list says at
// its volume (fiveMassFits; no list without a mass and an SCU). A share read
// one numeral off can still add up (11.56 for 11.58 on one look of the app's
// pictures): the app shows a list once two readings agree (takeRockContents).
// With `kept`, the rock's other looks are a second voice where the look's own
// lines give no list - never where they give one: every line a value read
// alike on two looks of the rock, this one counting ("5.0: by two looks"),
// else one share as 100 less the rest where every other line is so, the
// line's ore and quality too, its numerals read before its per cent sign and
// the line under the list reading no line ("5.0: a share by the sum"); every
// check above all the same. Every line read goes into `out.lines`.
bool readFiveContents(const std::vector<FiveFigure>& list, const std::string& rockOre, float mass, float scu,
                      TextLineReader& lines, RockContents& out, const FiveListMemory* kept = nullptr);
// The rock's other looks as a second voice for its list: SCMINER_FIVE_LIST_VOICES=1
bool fiveListVoices();
// The look's list lines into the rock's sum (FiveListSum, the caller's copy),
// and the list the sum then gives: the likeliest set of shares that adds up
// over the rock's looks, each quality the likeliest of its ore's values, at a
// lead of FIVE_LIST_SUM_BAR - and, as any list by line, not the scan's
// stand-in, a rock of its kind where `rockOre` is known, and fitting the rock's
// mass at its volume. In `out.summed`; `words` beside `list` (FiveLook::listWords).
void readFiveListSum(const std::vector<FiveFigure>& list, const std::vector<std::array<int, 6>>& words,
                     const std::string& rockOre, float mass, float scu, TextLineReader& lines, FiveListSum& sum,
                     RockContents& out);
// ...the same for a look's lines read already (fiveListLookOf)
void fiveListSumGives(const FiveListLook& look, const std::string& rockOre, float mass, float scu, FiveListSum& sum,
                      RockContents& out);
// The looks of one rock of the figures' tally - a stretch and its leading mass - summed for its list
// (FiveListRule.h): anew with every stretch and with another mass leading
struct FiveListStretchSum {
    int stretch = -1;
    int mass = 0;
    FiveListSum sum;
};
// One look's list for the rule of the tally's stretch (FiveListRule.h), into `out`, which holds the tally's part
// already: the rows a look cut (`list`, `words` and its `scale`: FiveLook's) read by line from the top - those
// read before are taken as read - while the walk is open (fiveListWalkOpen), a reading's lines again on their
// tighter cut, and with `sum` the look into its rock's sum and the list that gives. `forLog`: every
// row the look cut, each on its tighter cut as well, and the look summed alone - the bench's log line
// (fiveListJson)
void readFiveListLook(const std::vector<FiveFigure>& list, const std::vector<FiveListWords>& words, double scale,
                      TextLineReader& lines, FiveListStretchSum* sum, bool forLog, FiveListReads& out);
// A look's rows as cut into their rock's sum (`sum`: anew with another stretch or mass) and what the sum then
// gives - the sum's own job (FiveListFeed)
FiveListSummed sumFiveListLook(const std::vector<FiveFigure>& list, const std::vector<FiveListWords>& words,
                               TextLineReader& lines, int stretch, int mass, FiveListStretchSum& sum);
std::string fiveListJson(const FiveListReads& reads);
// Whether a 5.0 look's own mass read - the value its readings of the mass
// give most often - is that mass, or that mass with one figure misread: the
// look shows the rock on view, and its list may go with that rock's
bool fiveOwnMassIs(const FiveLook& look, float mass);
// ...or where its readings of the mass say two values or more once each (no
// mass of its own) and every one of them is that mass, or that mass with one
// figure misread: the look shows the rock on view whichever value is right
bool fiveOwnMassTied(const FiveLook& look, float mass);
// The mass and SCU a 5.0 look's list is weighed by: the rock on view's
// (`mass`, `scu` as given), but the look's own where it reads its mass alike
// twice and that is another rock's mass - then its own volume, read alike
// twice, or 0 for none. True where the look's own were taken: the list is
// then that rock's, not the rock on view's.
bool fiveListWeighedBy(const FiveLook& look, float& mass, float& scu);
// The list of the rock on view as the app reads it on a look
// (Application::readContentsOnHud): under the panel's labels on the whole
// frame, for a rock of `rock`'s ore, mass and SCU; `five` is the look a 5.0
// panel was read in, and `fiveLines` the reader of a 5.0 panel's list (the
// 5.0 model), `lines` of a 4.10 one's. For the bench.
bool readContentsOnLook(const cv::Mat& frame, const ScanPanel& panel, const FiveLook& five, const RockStats& rock,
                        TextLineReader& lines, TextLineReader& fiveLines, RockContents& out,
                        const FiveListMemory* kept = nullptr);

}  // namespace SCMiner
