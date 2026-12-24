#pragma once
// The rock panel as Star Citizen 5.0 draws it.
//
//     SCAN RESULTS
//     SAVRILIUM (ORE)
//     MASS:                        2322
//     RESISTANCE:          +25%     88%
//     INSTABILITY:         -35%  107.82
//     (          IMPOSSIBLE          )
//     COMPOSITION             15.46 SCU
//     [||||||||||||||||||||||||||||||||]
//     15.30%  SAVRILIUM (ORE)       580
//     38.80%  SAVRILIUM (ORE)       322
//      6.54%  GOLD (ORE)            553
//     39.34%  INERT MATERIALS         0
//
// 4.10's long panel has the same rows. What 5.0 changed: the figures stand
// right-aligned at the panel's right edge in a thinner face; the resistance
// and the instability carry the laser's modifier in front of them, and the
// figures themselves already have it in them; the colour of a figure says
// how severe it is, not whether a laser is in it; a rock under one SCU has
// its volume with an SI prefix (754.38m SCU is 0.75438 SCU).

#include "FiveTally.h"

#include <opencv2/core.hpp>

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace SCMiner {

struct ScanPanel;
struct RockStats;
class TextLineReader;

// ScanPanel::labelGlyph of a 5.0 panel
inline constexpr char FIVE_PANEL = '5';

// One look at a 5.0 panel as read, sure or not, for reading several looks of
// one rock as one (FiveSteadier). A figure is read glyph by glyph from its
// right end; each place keeps how well every glyph its format allows there
// matched.
struct FivePlace {
    std::string glyphs;          // the glyphs that may stand here
    std::vector<float> scores;   // ...how well each matched, at its best shape and shift
    // ...how far apart each two are as the matching sees them: [i * n + j] is
    // 2 (1 - likeness of glyph j on a clean glyph i), as the margin takes it
    std::vector<float> apart;
    float counters = -1;         // the zero/eight counters where both may stand, -1 elsewhere
};
struct FiveFigure {
    bool seen = false;           // a word ends where the figure ends
    bool sure = false;           // ...read sure in this one look
    bool whole = false;          // ...its text fills the format and was not cut
    std::string text;            // the likeliest text
    std::vector<FivePlace> places;   // one per glyph of the text, left to right
    // The second reader's text of the figure's row (TextLineReader), read on
    // the box the glyph reader found: the laser's modifier in front of the
    // figure, SCU after the volume. Its characters' mean and least certainty,
    // -1 where it did not read.
    std::string lineText;
    float lineMean = -1, lineLeast = -1;
    // ...the row as cut for it, read only where the rock still needs it
    // (FiveSteadier::add); empty where there is no second reader
    cv::Mat row;
    // The row read by line where its label stands, whatever the glyph
    // reader found (FiveSteadier::readByLabel); -1 where not read
    std::string labelText;
    float labelMean = -1, labelLeast = -1;
    // ...that row as cut, for the steadier's reading by label (readByLabel)
    cv::Mat labelRow;
};
struct FiveLook {
    bool seen = false;           // the panel's labels were found
    bool toneMapped = false;     // ...on a tone-mapped frame (the zero's counter limit)
    // ...by the labels' own colour only: the ink alone would not have shown
    // the panel there (readPanelFive). Such a look may agree with clean
    // looks, never hold or give a value alone (FiveSteadier::add)
    bool byColourOnly = false;
    // ...from a column under the sure bar (columnByColour takes it from 0.65
    // on): such a look is taken by label only (FiveSteadier::add)
    bool colourBelowBar = false;
    // ...where the ink's own column stood at the bar elsewhere: a look seen
    // before, which the app holds the panel on (RockViewHold::seen)
    bool inkElsewhere = false;
    // ...only because a look before read the same mass at the panel's right
    // edge (fiveEdgeAgreed; readPanelFive sets byColourOnly and colourBelowBar
    // with it), that mass in edgeMass: the steadier keeps such a look unread
    // and lends its rows as a second voice only (FiveSteadier::add, keptVoice)
    bool edgeAgreed = false;
    std::string edgeMass;
    // ...by the learned finder (PanelFiveModel.h) where neither the ink nor
    // the colour stood sure: weak as colourBelowBar, which is set with it
    // (inkElsewhere where the look before the finder showed the panel), and
    // read by FiveSteadier::add only while it may give the rock
    bool byModel = false;
    double scale = 0;
    FiveFigure mass, res, inst, volume;
    // Words left of the resistance and the instability: 0 none, 1 the
    // laser's modifier (resDelta, instDelta), more: neither can be told
    int resWords = -1, instWords = -1;
    FiveFigure resDelta, instDelta;
    // The ore's name above MASS: only its row, cut for the second reader,
    // and read where the steadier must know the ore (the scan's stand-in)
    FiveFigure ore;
    // The composition's lines under COMPOSITION, top down, each cut whole
    // where the list's lines stand (labelRow: share, name, quality), for
    // reading by line; for the bench read here (SCMINER_FIVE_LIST_ROWS)
    std::vector<FiveFigure> list;
    // ...and where each line's share, ore's name and quality stand in its cut
    // (FiveListWords: from, to of each), for the list summed over looks
    std::vector<std::array<int, 6>> listWords;
    // The mass's, the resistance's and the instability's rows beside their
    // labels cut three units tighter above and below - another cut and, as
    // the line reader brings every row to one height, another scale - for
    // a second reading on one look (FiveSteadier::byTwoReadings), read only
    // there. Kept in a vector: the self-test's frame holds many looks.
    struct Tight {
        cv::Mat row;
        std::string text;
        float mean = -1;    // -1 where not read
    };
    std::vector<Tight> tight;   // mass, resistance, instability, where cut
    // The same three rows cut a third time, each stretched to twice its
    // width - from 160 units and from 180 - in that order (mass x2, mass f2,
    // res x2, ...); the second is read where two readings need a third voice
    std::vector<Tight> third;
    // Where the laser's modifiers end (the layout's deltaEnd) and the
    // instability's row tops, in the pixels of that row's cut by label
    // (inst.labelRow): the place of its modifier's sign (fiveMinusBefore)
    cv::Point2d instDeltaAt{-1, -1};
    // ...and the same for the resistance's row (res.labelRow), for its
    // modifier's plus (fivePlusBefore)
    cv::Point2d resDeltaAt{-1, -1};
};

// A 5.0 panel on the screen. False when there is none. True when the panel
// was seen: `labels` and `labelScale` place it, and `found` says whether its
// figures were read.
// `look`, when given, gets every figure as read, sure or not.
bool readPanelFive(const cv::Mat& frame, ScanPanel& panel, TextLineReader* lines, FiveLook* look = nullptr);
// ...and the look of the last readPanelFive, for the app, which reads the
// panel through readScanPanel
const FiveLook& lastFiveLook();
// Whether a look of this run took the other labels beside the reticle - a
// language pack's MASS: RES: INST:, or the game's own where its language file
// has others (setPanelLabels): from then on every look searches for them,
// before that one in eight (besideColumn). Set false, the next look that may
// searches. For the self-test.
void setPanelOtherLabels(bool seen);
bool panelOtherLabels();
// Where a 5.0 panel's labels last stood sure, for a glance between two full
// looks (Application::lookForRock): its labels and size in the frame
struct FiveSpot {
    bool known = false;
    cv::Point labels{-1, -1};
    double scale = 0;
};
// The part of a frame the glance needs: the label column with room about
// it for the HUD's sway; empty for a spot not known
cv::Rect fiveGlanceWindow(const FiveSpot& spot, const cv::Size& frame);
// How well the panel's label column stands in that part (cut from a frame
// `frameRows` tall) at the spot's size: the column's score, -1 for none
double glanceAtFiveSpot(const FiveSpot& spot, const cv::Mat& window, int frameRows);
// Whether the ink's own label column stands at the place where the labels'
// colour found the panel's: within 6 pixels of a 1440-line screen (`screen`
// = rows / 1440) across and down, whatever the two sizes. Where it stands at
// the bar there and the colour's under the sure bar, a look keeps the ink's
// column (readPanelFive). Reader round 13: on the gate's snapshot 134221_14
// (JPEG at 95) the ink's stood 1 pixel from the colour's at 0.887 against
// 0.914 - more than round 12's 0.02 apart -, the look became one by colour
// below the bar and the next snapshot's rock (13116 kg) was lost; the columns
// elsewhere of round 12 stood 10 pixels away and more (234 looks on the
// benches, all but 2 over 120), those within 6 pixels 0.020-0.035 apart
bool fiveInkAtColourPlace(const FiveSpot& ink, const FiveSpot& colour, double screen);
// Whether a row cut by label (FiveFigure::labelRow, BGR) shows a minus - a
// short level bar at its numerals' mid-height - in the sign's place of a
// two-digit modifier ending at `at`.x (the layout's deltaEnd; `at`.y the
// row's top; pixels of the cut, `s` pixels per unit): the second voice for
// a sign the line reader dropped (reader round 24). False where it cannot
// tell; never a plus.
bool fiveMinusBefore(const cv::Mat& labelRow, double s, cv::Point2d at);
// Its twin for a plus - a level bar with an upright arm through its middle,
// in the sign's place of a modifier ending at `at`.x (reader round 32). False
// where it cannot tell; never a minus.
bool fivePlusBefore(const cv::Mat& labelRow, double s, cv::Point2d at);
// Whether a row cut by label shows `longer` where the line read `shorter`, the same less one numeral 1 (`end`: the
// figures' end and the row's top in the cut, whole pixels); false where it shows `shorter` or cannot tell
bool fiveThinOne(const cv::Mat& labelRow, double s, cv::Point2d end, bool mass, const std::string& shorter,
                 const std::string& longer);
// The same row as the tally asks it (figureByPixels), on bright ground and in bold lettering too: its figure's
// pieces - each 1 an I, any other numeral a W, empty where it cannot tell - and how many stand as a 1's bar
struct FiveThinRow {
    std::string seen;
    int bars = 0;
    // ...where `seen` is empty, why: cut (no room for the measures), ink (no figure clear of the ground), word (none
    // at the figures' end), open (a piece may be a 1 the measures missed)
    const char* why = "";
};
FiveThinRow fiveThinRow(const cv::Mat& labelRow, double s, cv::Point2d end, bool mass);
// ...and whether a row whose pieces read `seen` shows `longer` where the line read `shorter`
bool fiveThinOneIn(const std::string& seen, const std::string& shorter, const std::string& longer);
// ...and `end` for a look's row cut by label, the mass's or the instability's; x <= 0 where the look does not place it
cv::Point2d fiveThinOneEnd(const FiveLook& look, bool mass);
// Whether the MASS row read by line at the panel's right edge, the line not
// sure of it (massByLine wants 0.90), is the mass the line read there sure on
// a look before: the same whole number, 1 to 3 looks before, that look's label
// column within 40 pixels of a 1440-line screen (`screen` = rows / 1440) and
// 0.08 of the size of this one's (the HUD's sway between looks). Reader round
// 18 of light-1201: on his session of 2 December 2026 (145519) the 688 kg
// rock's second look read '688' at 0.89 one look after '688' sure, its column
// 29 pixels and 0.031 of the size from that look's, and was no panel
// (readPanelFive: a look under the sure bar with no word at its right edge)
bool fiveEdgeAgreed(const std::string& text, const FiveSpot& here, const std::string& before, const FiveSpot& there,
                    int looksSince, double screen);
// A look's reads as the tally takes them (FiveTally.h): of the look as the steadier took it, with the rows it read
// (FiveSteadier::lastLook). `byPixels` (where the tally decides): each line read of the mass and the instability is
// held against its row's pixels, and counts for the figure they show where the line dropped a thin 1
// (FiveLineRead::byPixels)
FiveReads fiveReadsOf(const FiveLook& look, bool byPixels);
// ...and the ore's name above MASS where the tally asks for it (FiveTally::asksOre): the look's row of it read by line,
// or the steadier's read of that row where it read it on the look (the scan's stand-in)
void fiveReadOre(FiveReads& reads, const FiveLook& look, TextLineReader* lines);
// The thin 1's answer for a line read of the mass or the instability (FiveReads::MASS, INST) as the tally takes it:
// the figure the read counts for where the row's pixels show one 1 more, "?" where they leave it open, "=" where they
// show no 1 more; empty where they cannot answer, and `why` then says why: hyun (not the Gatac Hyun's lettering - the
// tally does not ask), row (the row not cut by label), end (the figures' end not placed), form (the read does not fit
// the row's form) or FiveThinRow::why
struct FiveThinAnswer {
    std::string figure;
    const char* why = "";
};
FiveThinAnswer fiveThinAnswer(const FiveLook& look, int row, const std::string& text);
// For the bench: a look as one line of JSON, the reads the tally takes written from `reads` (fiveReadsOf(look,
// false) where not given)
std::string fiveLookJson(const FiveLook& look, const FiveReads& reads);
std::string fiveLookJson(const FiveLook& look);
// For the bench's full log (SCMINER_FIVE_LABEL_ROWS: each row's own cut and its cut by label; _TWICE: the tighter
// cut; _THIRD: the two stretched ones): every cut of the four figures' rows as readPanelFive cut them, read on `lines`
// - a reader of the log's own, so the app's reader and its read-ahead go on as the steadier asks them -, each read
// with what it took and, for the mass and the instability, the thin 1's answer (fiveThinAnswer). `unread`: the
// steadier left the look unread (the learned finder's weak look, a look kept for an edge's mass), its marks written
std::string fiveCutsJson(const FiveLook& look, TextLineReader& lines, bool unread);
// ...and what the tally heard of a look (FiveTally::readsOf, the instability and the volume in hundredths) and what
// it stands on after it (FiveTally::state)
std::string fiveTallyJson(const FiveTally& tally, const FiveReads& heard);

// A figure as the second reader read its row (FiveFigure::lineText), taken
// at the row's right end: the mass "2322", the resistance "88%" or the
// instability "107.82" with the laser's modifier in front of it ("+25%",
// into `modifier`, empty where none), the volume "15.46" or "754.38m" before
// SCU. Letters such a reader makes of numerals count as numerals (o O @ 0,
// l I | 1, B 8), and whatever stands in front is left out. False where the
// row ends in none of these.
enum class FiveRow { MASS, RES, INST, VOLUME };
bool fiveLineFigure(const std::string& line, FiveRow row, std::string& value, std::string& modifier);
// The words in front of the resistance or the instability by the second
// reader's text of its row: 1 and the modifier ("+25%") where the row reads
// one right before the figure, 0 where nothing stands before the figure that
// could be part of one (no numeral, per cent sign or sign: "* 0%" is a speck
// before 0%), -1 where it cannot tell ("425%65%" is +25% read badly) or
// the row ends in no figure. `figure` is the glyph reader's text of it: the
// row tells only where its figure is as long (the box began where the
// figure begins, not inside what stands in front).
int fiveLineWords(const std::string& line, FiveRow row, const std::string& figure, std::string& modifier);

// A line of the composition as the second reader reads it (FiveLook::list):
// "15.30% SAVRILIUM (ORE) 580" is 15.30 per cent of Savrilium, "39.34%
// INERT MATERIALS 0" the inert rest ("Inert"). False where the line does not
// begin with a share or names no ore (snapOreName).
bool fiveListByLine(const std::string& line, float& share, std::string& ore);
// Whether a rock's mass is its volume times its composition's densities
// (ORE_DENSITIES, the inert rest at 1) times the kilograms of an SCU at
// density one, 142.857 or Nyx I's 13.141: 1 it is, within 0.3 per cent (3
// with an ore whose density the sources disagree on) and the panel's
// rounding; 0 it is not; -1 where the list cannot say (its shares do not
// add up to 100, an ore without a density)
int fiveMassFits(float mass, float scu, const std::vector<std::pair<float, std::string>>& list);

// Looks at one 5.0 panel read as one.
//
// On the app's own pictures (an HDR desktop, tone mapped) a single look is
// rarely sure of all three figures. So every glyph's match at every place is
// summed over the looks of one rock, the older looks fading, and a figure is
// settled once the sums pass the bars a single look must pass (see
// FiveSteadier::add). A look clearly of other glyphs, or with a figure of
// another shape read clearly, is another rock: the sums start again from it.
// A look with a figure of another shape not read clearly is left out, and
// the rock is given only on a look that went into all three figures' sums.
// Where the sums stay under the margin - the round numerals 0 3 5 6 8 9 at
// this size - the second reader's text of the figure's row decides, summed
// over the rock's looks as well (see FiveSteadier::judge); and where the
// glyph reader sees two words in front of the resistance or the instability
// on every look, so does the row's text of the modifier (wordsOf). Each row
// costs the second reader 50-60 ms: it reads only the rows the rock still
// needs (add).
class FiveSteadier {
public:
    // One look. True when the mass, the resistance and the instability are
    // settled, with their modifiers; `rock` then holds them, and the volume
    // where that is settled too.
    bool add(const FiveLook& look, RockStats& rock);
    void clear();
    int looks() const { return looks_; }
    // A rock held over its looks and not given yet: the app looks again on
    // the next scan then (lookForRock), the next look that agrees gives it
    bool waiting() const { return looks_ > 0 && !given_; }
    // The second reader for the rows a look carries (FiveFigure::row); without
    // it only the texts a look already has count
    void readRowsWith(TextLineReader* lines) { lines_ = lines; }
    // On: each row is read by line where its label stands as well
    // (FiveFigure::labelRow), whatever the glyph reader found, and a figure
    // the glyphs leave open is taken from those texts over the looks (add);
    // off by default, on in the app (the bench without: SCMINER_FIVE_NO_BY_LABEL)
    void readByLabel(bool on) { byLabel_ = on; }
    // On: a rock is given only where each figure rests on independent
    // evidence (see add) - crops of the same pixels read by one reader are
    // one voice; off by default, on in the app (the bench without:
    // SCMINER_FIVE_ONE_VOICE)
    void twoVoices(bool on) { twoVoices_ = on; }
    // The last look as added, with the rows read for it
    const FiveLook& lastLook() const { return last_; }
    // How often the sums started again on another rock's look (the note's "N again")
    int restarts() const { return restarts_; }
    // Whether two line readings of the sums read a figure one numeral apart
    // at its length - a contrary the evidence holds the rock on for good
    // ("the line read the instability 8.99 too"; reader round 23)
    bool linesOneNumeralApart() const;
    // For the bench and the log: each figure as the sums read it, '?' after
    // one not settled
    std::string note() const;

    enum { MASS, RES, INST, VOLUME, RES_DELTA, INST_DELTA, FIGURES };

private:
    struct Place {
        std::string glyphs;
        std::vector<double> sums;    // each glyph's match, summed with fading
        std::vector<double> apart;   // the same for how far apart they are
        double counters = 0, countersWeight = 0;
    };
    // a text the second reader read for a figure, over the rock's looks
    struct LineText {
        std::string text;
        double weight = 0;           // summed with fading
        int looks = 0;
        double certainty = 0;        // the line's mean certainty, summed
    };
    struct Figure {
        std::string shape;           // the text, each numeral a D
        std::vector<Place> places;
        double weight = 0;           // the looks' weights, summed with fading
        int looks = 0;
        std::string text;            // what the sums read
        bool settled = false;
        std::vector<LineText> lines;
        bool byLine = false;         // ...settled by the second reader's text
    };
    // what the sums read of a figure, and whether it passes the bars
    void judge(Figure& f) const;
    // whether a glyph stands within the sums' margin of a place's likeliest
    bool open(const Place& p, char glyph, double weight) const;
    // The words in front of the resistance (0) or the instability (1) for
    // the rock: the glyph reader's where a look had none or one; else the
    // second reader's votes from the looks with two (fiveLineWords). -1 not
    // told, 0 none, 1 a modifier - the glyphs' (RES_DELTA, INST_DELTA), or
    // the line's text in `lineModifier`.
    int wordsOf(int row, std::string& lineModifier) const;
    // the rock as the sums and the second reader's texts read it, whatever
    // the last look went into; false while a figure or a modifier is open
    bool rockOf(RockStats& rock) const;
    // whether a row (MASS, RES, INST, VOLUME) is still open for the rock:
    // its figure (or modifier) took the look and is not settled, or the
    // words in front of it are not told
    bool rowOpen(int row, const bool* took) const;
    // a row's text to the tallies of the figures that took the look: the
    // figure's, the modifier's, and the words' where the look had two
    void takeRow(int row, const FiveFigure& read, const bool* took, int lookWords);
    Figure figures_[FIGURES];
    // A modifier the panel changed within the rock: the newest text a
    // look's own glyphs and its row's text by line agreed on where the
    // settled one differs, for the resistance (0) and the instability (1);
    // held until the sums start again, empty for none (see add)
    std::string flips_[2];
    int resWords_ = -1, instWords_ = -1;
    std::vector<LineText> words_[2];     // the second reader's votes: "" none, else the modifier
    // The rows' texts by label (readByLabel) for MASS, RES, INST, VOLUME, over
    // the looks: kept when the glyphs' sums start again - a mass read sure
    // two numerals off says another rock - and emptied by clear()
    std::vector<LineText> labels_[4];
    bool byLabel_ = false;
    TextLineReader* lines_ = nullptr;
    FiveLook last_;
    std::string ore_;                    // the rock's ore by line, once read (snapOreName)
    // The rock's composition by line: its lines from the top while their
    // shares add up to 100 (fiveListByLine), read once a rock is to be given
    // and kept until the sums start again; empty while not read so
    std::vector<std::pair<float, std::string>> list_;
    // ...read off the last look's lines where not yet; false where its
    // lines give no such list
    bool listOf();
    // Whether a mass and volume fit the rock's composition (fiveMassFits),
    // its list read again where a kept one does not fit
    int massFits(float mass, float scu);
    // The Gatac Hyun's mass or instability by label (k) with the 1 the line dropped, where the rock's tally or the
    // own row reads it and the row's pixels show it (fiveThinOne); never a 1 taken out
    void thinOne(int k);
    // The rock of the last look's rows by label alone, where its composition
    // vouches for the mass (see add); false where it does not
    bool byOneLook(const FiveLook& look, RockStats& rock);
    // ...or where it gives nothing, of two readings of each figure that
    // agree (see add)
    bool byTwoReadings(const FiveLook& look, RockStats& rock);
    // ...or where those give nothing, of the last look's four rows by label
    // read as on an earlier look (see byTwoLooks in FiveSteadier.cpp)
    bool byTwoLooks(const FiveLook& look, RockStats& rock);
    // A look's four rows by label as byTwoLooks takes them, each read
    // already: the figures' texts and the modifiers as the rows tell them
    struct LabelLook {
        std::string mass, res, resDelta, inst, instDelta, volume;
        bool operator==(const LabelLook& o) const {
            return mass == o.mass && res == o.res && resDelta == o.resDelta && inst == o.inst &&
                   instDelta == o.instDelta && volume == o.volume;
        }
    };
    bool labelLook(const FiveLook& look, LabelLook& out) const;
    // ...whether an earlier look since clear() read `now` so (byTwoLooks): in
    // the Gatac Hyun's lettering also where one of the two read a modifier
    // without its sign and the other with it, `now` then with it
    // (FiveSteadier.cpp, Hyun round 2)
    bool twoLooksMeet(LabelLook& now);
    // ...whether `rock` is the game's zeros beside a mass this look did not
    // read - one kept from looks before (add; FiveSteadier.cpp, Hyun round 3)
    bool zerosBesideKeptMass(const RockStats& rock);
    // ...whether the last look shows the game's zeros in the Gatac Hyun's
    // lettering (setPanelHyun): its mass row by label 0.00 or its volume row
    // by label 0.00 SCU - no rock's figures, so it votes in no tally (addLook,
    // keepTwoLooks); and the same as a hold on such a look, which then gives
    // nothing and whose readings are no voice of a rock (add; FiveSteadier.cpp,
    // Hyun round 4)
    bool gameZerosLook() const;
    bool heldOnGameZeros();
    // A look's rock read by two cuts of each row or more, every cut alike and
    // the modifiers as the cuts that cover them read them (dataLook), at the
    // look's number since clear() and whether it was a look found by colour
    // under the sure bar (byGameData)
    struct DataLook {
        int look = 0;
        bool weak = false;
        std::string mass, res, resDelta, inst, instDelta;
        bool sameRock(const DataLook& o) const {
            return mass == o.mass && res == o.res && resDelta == o.resDelta && inst == o.inst && instDelta == o.instDelta;
        }
    };
    // What byTwoLooks keeps of the looks since clear(), over the sums'
    // restarts: their LabelLooks, a tally of every row by label read (faded
    // as the sums), the rock last given at a mass and modifiers, and the
    // last list whose inert rest's share stood unread; and byGameData's
    // DataLooks of the last few looks, with the looks counted
    struct TwoLooks {
        std::vector<LabelLook> looks;
        std::vector<std::pair<std::string, double>> votes[4];
        struct Given {
            float mass = 0, resDelta = 0, instDelta = 0, res = 0, inst = 0;
        };
        std::vector<Given> given;
        std::vector<std::pair<float, std::string>> inertList;
        std::vector<std::pair<float, std::string>> fit;   // the list the last look's rock fit
        std::vector<DataLook> data;
        int counted = 0;
    };
    TwoLooks twoLooks_;
    // after each look (add): its rows by label into twoLooks_, its rock where given
    void keepTwoLooks(const FiveLook& look, bool given, const RockStats& rock);
    // whether the list a rock by two looks fit rules out another mass (evidence)
    bool twoLooksRuleOut(float mass, float scu) const;
    // add without the evidence (twoVoices): the rules as they were
    bool addLook(const FiveLook& look, RockStats& rock);
    // the mass by label of a look whose glyphs did not read the mass, where
    // its rows by label show another rock than the one in the sums; "" where
    // not (values round 19, see addLook)
    std::string massByLabelAnother(const FiveLook& look);
    // A figure's value one reader read on one look: the mass (0), the
    // resistance (1) or the instability (2), by line on any cut of its row
    // or by the glyphs. The looks of the rock so far, emptied by clear().
    struct Heard {
        int look = 0;
        int figure = 0;
        float value = 0;
        bool glyph = false;
        bool byColour = false;       // on a look seen by colour only (FiveLook::byColourOnly)
        bool modified = false;       // a line reading with a modifier in front (the resistance, the instability)
        float modifier = 0;
    };
    std::vector<Heard> heard_;
    int heardLooks_ = 0;
    bool twoVoices_ = false;
    // the last look's readings (last_, with the rows read for it)
    void hear(std::vector<Heard>& into) const;
    // The look that started the sums again by massByLabelAnother, and its
    // readings without a line cut that alone reads a figure other than its
    // row by label (values round 19b, see add)
    bool restartByLabel_ = false;
    void apartFromLabel(std::vector<Heard>& now) const;
    // whether the rock rests on independent evidence, of the readings of the
    // looks before (heard_, or as agreeing leaves them) and this one; why
    // not, for the note
    bool evidence(const RockStats& rock, const std::vector<Heard>& before, const std::vector<Heard>& now,
                  std::string& why) const;
    // The readings the evidence weighs: a look seen by colour only may agree,
    // never hold - its reading of a figure stays only where it is the rock's
    // value and a clean look (before, or this one) read that value too
    std::vector<Heard> agreeing(const std::vector<Heard>& readings, const std::vector<Heard>& now,
                                const RockStats& rock) const;
    // ...nor give a rock alone: on such a look each figure must have been
    // read on a clean look of the rock before; why not, for the note
    bool byColourAgrees(const RockStats& rock, std::string& why) const;
    // A line reading one numeral off holds the rock only while it may come
    // back (light round 11): not where the line read the value itself on two
    // looks after it, before this one, and never the reading again - unless a
    // line reading of the rock is longer than one of its values and ends in
    // it, or a line read a modifier other than the rock's
    static bool contraryGone(const Heard& contrary, const std::vector<Heard>& before, const std::vector<Heard>& now,
                             const RockStats& rock);
    // ...and a line reading off only in 0 and 8, in two places or more, holds
    // the rock where the line read it on two looks
    static bool zeroEightTwice(const Heard& reading, const std::string& text, const std::string& valueText,
                               const std::vector<Heard>& before, const std::vector<Heard>& now);
    // Reader round 13: a figure (MASS, RES, INST) read alike by two cuts of
    // its row or more (dataLook), the cuts read here where `readMore`
    bool cutsAgree(int k, bool readMore, std::string& value, std::string& modifier);
    // ...the last look's rock so (false where a figure is not), into dataNow_
    bool dataLook(bool readMore);
    DataLook dataNow_;
    // ...and a look found by colour under the sure bar given by it where the
    // game's data vouch for it (see FiveSteadier.cpp); `now` its readings
    bool byGameData(const FiveLook& look, const std::vector<Heard>& now, RockStats& rock);
    // ...and the look kept for the looks after it
    void keepDataLook(const FiveLook& look, bool read, bool given);
    // Reader round 21: a clean look that gives no rock itself gives the rock
    // of such a look found by colour before it, where its lines read that
    // rock - the other picture byGameData asks of an earlier look, after it
    // (see FiveSteadier.cpp); `now` its readings
    bool byWeakLookBefore(const FiveLook& look, const std::vector<Heard>& now, RockStats& rock);
    // The looks seen only by a look before's mass at the right edge
    // (FiveLook::edgeAgreed), kept unread - the newest three (add) - and the
    // second voice one of them lends the resistance (k 1) or the instability
    // (k 2) of `rock`, into `into` (keptVoice; reader round 18)
    std::vector<FiveLook> kept_;
    bool keptVoice(const RockStats& rock, int k, std::vector<Heard>& into);
    // Two looks' modifiers in front of one row as one, the signed one where
    // the other look's cuts read its numerals unsigned ("u35%", cutsAgree);
    // false where they differ or neither is signed
    static bool modifiersMeet(const std::string& a, const std::string& b, std::string& out);
    std::string held_;                   // why the last look's rock was not given, for the note
    bool heldForVoice_ = false;          // ...a clean look's, for want of a second voice (add)
    // Reader round 20 (class V, the short windows): the rock a clean look held
    // for want of a second voice for its resistance (figure 1) or instability
    // (2), with that look's readings, for the next look alone - which may be
    // that voice where it gives no rock itself (voiceOfNextLook)
    struct Waiting {
        int figure = 0;                  // 0: no rock waits
        float mass = 0, res = 0, inst = 0, scu = 0, resDelta = 0, instDelta = 0;
        int restarts = 0;                // restarts_ when it was held
        std::vector<Heard> readings;     // the holding look's own
    };
    Waiting waiting_;
    void keepWaiting(const RockStats& rock, const std::vector<Heard>& now);
    bool voiceOfNextLook(const FiveLook& look, const Waiting& waited, const std::vector<Heard>& now, RockStats& rock);
    std::string labelled_;               // the figures the last look's rock took by label, for the note
    std::string lastRows_;               // the rows read for the last look, for the note
    int looks_ = 0;
    int restarts_ = 0;
    // The glyphs in doubt (see addLook): from a look whose glyphs called it
    // another rock where its rows by label read it as before, until the
    // panel goes. The sums then close no numeral (open), and a glyph sure of
    // another numeral holds the rock only where the glyphs read that figure
    // on an earlier look too (evidence). Emptied by clear(), kept when the
    // sums start again
    bool doubted_ = false;
    int doubts_ = 0;                     // looks so kept, for the note
    bool labelOnly_ = false;             // the last look so kept: its glyphs are heard as nothing
    bool given_ = false;                 // the rock was given on a look since clear()
    float lastGiven_[3] = {0, -1, -1};   // the rock given last (mass, resistance, instability), kept where the sums start again
    std::string doubtNote_;              // the last look's check against the rows, for the note
    bool toneMapped_ = false;
    std::string why_;                // why the sums last started again, for the note
};

// The figures as the panel writes them: "2322", "88%", "+25%" (the laser's
// modifier), "107.82", and the volume "15.46" or "754.38m". False for
// anything else.
bool fiveWhole(const std::string& text, float& value);
bool fivePercent(const std::string& text, float& value);
bool fiveDelta(const std::string& text, float& value);
bool fiveTwoPlaces(const std::string& text, float& value);
bool fiveVolume(const std::string& text, float& scu);

// For the bench: the frame the next look is of (SCMINER_FIVE_HARVEST)
void fiveHarvestFile(const std::string& file);

// The composition list of a 5.0 panel: where it stands, and its lines as
// printed, top down.
// A share or quality is given only where every glyph of it is sure.
struct FiveListLine {
    std::string shareText, qualityText;
    float share = 0;          // per cent
    int quality = -1;         // -1 not read; 0 the inert rest's
    bool shareSure = false, qualitySure = false;
    double bright = 0;        // the share's ink
    bool dim = false;         // drawn faint, as the inert rest's line is
    bool byValues = false;    // the quality taken as the one value of the rock's ores that fits
    cv::Rect name;            // where its name stands
};
cv::Rect fiveContentsRegion(const ScanPanel& panel, const cv::Size& frame);
// `qualities`: the values the rock's ores come in (fiveQualities), for the
// qualities not sure numeral by numeral
std::vector<FiveListLine> readFiveList(const cv::Mat& frame, const ScanPanel& panel,
                                       const std::vector<int>* qualities = nullptr);
// Every quality a rock of that kind can show: its ores' ORE_BANDS values up
// to the band each part reaches. Empty for a kind without parts.
std::vector<int> fiveQualities(const std::string& rockOre);
bool fiveShare(const std::string& text, float& value);   // "15.30%"

// The slashed zero against the eight by their counters: '0', '8', or 0 for
// neither clearly. `cell` is CV_32F, 16 high (2 over the figures' top) and a
// numeral's advance wide, the glyph against its right edge.
char zeroOrEight(const cv::Mat& cell);

// How many numerals two figures differ in, set right-aligned: "2322" and
// "2382" one, "954" and "1954" one, "88" and "1139" four
int numeralsOff(const std::string& a, const std::string& b);

// The part of the frame the app keeps of a 5.0 panel (PanelKeep.h): the
// panel with room round it
cv::Rect fivePanelCut(const ScanPanel& panel, const cv::Size& frame);

}  // namespace SCMiner
