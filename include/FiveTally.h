#pragma once
// The 5.0 panel's figures decided by ONE tally of the line reader's reads, beside the FiveSteadier and in its place
// (fiveTallyDecides). The spec is simple_replay.py's tally(); this is its port, line for line.
//
// A READ of a row is a line read - the row's own cut, its cut by label, the tighter cut, the stretched cut - sure at
// FIVE_TALLY_SURE whose text, every space taken out, fits the row's form (MASS 1-5 numerals; RESISTANCE [+-NN%]NN%;
// INSTABILITY [+-NN%]N.NN; the volume N.NN before SCU), and one more where the glyph reader reads the value a line
// read of the same look reads. Per row the tally counts the reads of each value since its last restart. A row is
// SETTLED on its leading value; the rock is GIVEN on a look that reads one of its three settled figures, never the
// game's placeholder, with the volume where that is settled and the modifiers most of the figures' reads carry. The
// placeholder prints 0 % and 0.00 at a mass of its volume x the game's kilograms a SCU, which the tally learns from
// the panel's own placeholders: a rock that reads 0 % and 0.00 at another mass is given, and - not in the spec - one
// whose ore's name settles on Ice (FIVE_TALLY_ORE_SURE). '0.00 SCU' is no volume.
// It RESTARTS where two rows contradict their leaders in one look, where one row does so twice running with the same
// value, after FIVE_TALLY_NO_READ_LOOKS looks without a read, and - not in the spec - where it would give a rock a zero
// of the panel before it (openingZero). Looks come in the order they are taken: no clock, no picture and no reader in
// here. What a row's pixels say of a read comes with the read (FiveLineRead::byPixels).

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace SCMiner {

struct RockStats;

// The tally's constants, each as measured on 267 sightings with truth (simple_1212\NOTES_simple.md, replay_w56_v2.out)
// A line read counts from this certainty: at it the reader is right on 96.9-100 % of its masses, 94.6-100 % of its
// resistances and 88.6-100 % of its instabilities (13 sets, by cut and light), and its misreads come at every one
inline constexpr double FIVE_TALLY_SURE = 0.90;
// A row is settled by two reads alike: 248 sightings set at a median of 0.92 s, by three 230 at 1.49 s...
inline constexpr int FIVE_TALLY_READS = 2;
// ...of one look or more: a look's cuts are reads of their own (one look alone sets 201 of 204 at 0.76 s)...
inline constexpr int FIVE_TALLY_LOOKS = 1;
// ...its leader three times the runner-up's reads (15 misread looks, all the reader's dropped thin 1)
inline constexpr int FIVE_TALLY_LEAD = 3;
// Looks in a row without a read after which the rock is let go: against a time gap misread looks 16 -> 15, flips
// 7 -> 5, 248 set either way
inline constexpr int FIVE_TALLY_NO_READ_LOOKS = 4;
// The game's placeholder while it scans: 0 % and 0.00 at a mass of its volume x one factor - 13.107-13.127 kg a SCU
// on the 18 sets (log2_1217\out\trace251_l2.txt) -, and a real rock may read 0 % and 0.00 (a145519 15_251: 251 kg at
// 7.71 SCU). The tally learns the factor from two placeholder-shaped settled figures of different volumes whose
// kilograms a SCU agree within this share...
inline constexpr double FIVE_TALLY_PLACEHOLDER_SAME = 0.01;
// ...and takes a rock in the placeholder's shape for the placeholder where its settled volume x that factor is its
// mass within 1 kg (the print's rounding) and this share of it (the factor's spread above)
inline constexpr double FIVE_TALLY_PLACEHOLDER_FIT_KG = 1.0;
inline constexpr double FIVE_TALLY_PLACEHOLDER_FIT_SHARE = 0.01;
// A rock of Raw Ice prints the placeholder's figures as its own: an Ice rock holds ice and the inert rest alone
// (ROCK_PARTS), both of density 1, and ice prints 0 % and 0.00 (MINEABLE_ELEMENTS' ice_raw) - CUP's 5350 kg at
// 37.45 SCU of 24 December 2026 was never given, nor any rock of Raw Ice since the tally decides (3.1.0). The ore's
// name above MASS tells it from the placeholder: a rock in the placeholder's shape is given where the stretch's reads
// of the name settle on Ice as a row settles (FIVE_TALLY_READS alike - one read a look, so two looks - and
// FIVE_TALLY_LEAD times the runner-up). A read of it counts from this certainty, the bar oreByLine and the steadier
// take a name at: a name has no form to gate it
inline constexpr double FIVE_TALLY_ORE_SURE = 0.70;

// One line read of a row: its text and the reader's mean certainty, -1 where the cut was not read
struct FiveLineRead {
    std::string text;
    float certainty = -1;
    // The figure the read counts for where its row's pixels show another than it reads - the read's own with the
    // thin 1 the line reader dropped (fiveReadsOf, PanelFive.h) -, "?" where more than one place fits: the read then
    // counts for nothing. Empty: it counts as read. The log's l1 / b1 / t1 / f21 beside the read
    std::string byPixels;
};
// A row of one look as the tally takes it
struct FiveRowReads {
    bool seen = false, whole = false;   // the glyph reader's figure: a word stands there, its text fills the format
    std::string text;                   // ...and its text
    FiveLineRead line;                  // the row's own cut (the log's lt / lm)
    FiveLineRead label;                 // its cut by label (bt / bm)
    FiveLineRead twice;                 // the tighter cut (twice.<row>.t / m); never the volume's
    FiveLineRead third;                 // the stretched cut from 180 units (third.<row>.f2 / f2m); never the volume's
};
// One look's reads, filled once after FiveSteadier::add (fiveReadsOf, PanelFive.h): the bench's log line is written
// from it (<csv>.looks.jsonl) and the tally reads it - what the log says is what the tally saw
struct FiveReads {
    enum { MASS, RES, INST, VOLUME, ROWS };
    bool seen = false;                  // the panel's labels were found
    FiveRowReads rows[ROWS];
    FiveLineRead ore;                   // the ore's name above MASS, read where the tally asks for it (the log's ore)
};

class FiveTally {
public:
    // One look. True where the rock is given: `rock` then holds its mass, resistance and instability, the modifiers
    // and the volume where its row is settled (0 where not: the volume never holds the rock back)
    bool add(const FiveReads& look, RockStats& rock);
    // The reader starts over: every count gone. The placeholder's factor stays: it is the game's, learned from the
    // panel and the same for every rock while the panel is read (see placeholders_)
    void clear();
    // What the list's rule goes by (FiveListRule.h): the stretch the last look belongs to - the count of the tally's
    // restarts -, whether that look counted for it (it read a figure and left no row off its leader) and the
    // stretch's leading mass then, 0 for none
    int stretch() const { return stretch_; }
    bool counted() const { return counted_; }
    int leadingMass() const;
    // Whether the look's ore is to be read (fiveReadOre, PanelFive.h): its reads or the stretch's settled figures are
    // in the placeholder's shape, and the stretch's ore is not settled yet
    bool asksOre(const FiveReads& look) const;

    // What the tally stands on after a look, for the bench's log (fiveTallyJson): per row its values counted since
    // the last restart in the order first read and its settled figure (-1: not settled); looks without a read in a
    // row; how often its counts were cleared
    struct State {
        struct Value {
            int value = 0, reads = 0, looks = 0;
        };
        std::vector<Value> counts[FiveReads::ROWS];
        int settled[FiveReads::ROWS] = {-1, -1, -1, -1};
        int idle = 0;
        int restarts = 0;
        double kgPerScu = 0;   // the placeholder's kilograms a SCU learned from the panel (0: not yet)
        std::string ore;       // the stretch's ore, settled (empty: not yet)
    };
    State state() const;

    // What one look reads: per row the values, one entry a read (the instability and the volume in hundredths), and
    // the modifiers its line reads carry. FiveAsMined.h takes a look's reads the same way
    struct Look {
        std::vector<int> values[FiveReads::ROWS];
        std::vector<std::pair<int, int>> modifiers[2];   // (value, modifier): the resistance's, the instability's
        std::string ore;   // the ore a sure read of its name names (snapOreName), empty for none; no figure's read
        bool none() const;
    };
    static Look readsOf(const FiveReads& look);

private:
    // one value of a row: its reads since the last restart and the looks they came from
    struct Count {
        int value = 0;
        int reads = 0;
        int looks = 0;
        bool besideMass = false;   // a look read it once the stretch had a mass
    };
    // a modifier line reads carried in front of a value of the resistance or the instability
    struct Modifier {
        int value = 0;
        int modifier = 0;
        int reads = 0;
    };
    // the value with the most reads, the one read first among equals
    static size_t leaderOf(const std::vector<Count>& counts);
    // whether the look's reads start the tally again: two rows without their leading value, or one row the second
    // look running with the same value (its first read's)
    bool contradicts(const Look& now);
    void restart();
    void count(const Look& now);
    // a row's leading value where it is settled; false where it is not
    bool settled(int row, int& value) const;
    // Whether the rock given stands on a zero of the panel before it. The game shows its panel empty until a rock's
    // figures come, 0.00, 0 % and 0.00, and that 0.00 is no mass: a settled 0 % or 0.00 no look read once the stretch
    // had a mass is the empty panel's where this look reads the row otherwise, sure or not. The Golem's 2536 kg, 45 %,
    // 133.30 of 1 December 2026, its labels set anew as StarStrings', was given 0 % on four looks: the 45 % stood under
    // the bar on the first two. No look of the gate's 8,871 is such a one; two real rocks of 0 % there had their zero
    // read before their mass too, and the look reads it again.
    bool openingZero(const FiveReads& look) const;
    // the modifier most line reads of a row's value carried (0: none of them carried one)
    int modifierOf(int row, int value) const;
    // the rock where its three figures are settled, are not the placeholder and the look reads one of them - in the
    // placeholder's shape its mass
    bool given(const Look& now, RockStats& rock) const;
    // after a look: settled figures in the placeholder's shape with a settled volume are noted, and from two of
    // different volumes whose kilograms a SCU agree the placeholder's factor is learned (once)
    void learnPlaceholder();
    // whether a rock in the placeholder's shape is a real rock: the factor is learned, its volume settled, and the
    // volume x the factor is not its mass
    bool realRockInShape(int mass) const;
    // the stretch's ore where its reads settle on it as a row's figure settles; empty where they do not
    std::string settledOre() const;

    // In the order first read: among values (modifiers) read equally often the one read first leads
    std::vector<Count> counts_[FiveReads::ROWS];
    std::vector<Modifier> modifiers_[2];
    // the ores the name above MASS was read as since the last restart, each with its reads
    std::vector<std::pair<std::string, int>> ores_;
    // the value a row contradicted its leader with on the look before; unset where it did not
    struct Pending {
        bool set = false;
        int value = 0;
    };
    Pending pending_[3];
    int stretch_ = 0;        // restarts so far
    bool counted_ = false;   // the last look counted for its stretch
    int idle_ = 0;       // looks in a row without a read
    int restarts_ = 0;   // (the bench's log: how often the counts were cleared)
    // The placeholder-shaped figures seen (mass; volume in hundredths) and the kilograms a SCU learned from them (0:
    // not yet). Neither restart() nor clear() forgets them - a rock's new start must not withhold the next real rock
    // in the placeholder's shape again: they live as long as the tally, which is as long as the panel is read (the
    // app's Application::fiveTally_, the bench's tally of one set)
    struct Placeholder {
        int mass = 0, volume = 0;
    };
    std::vector<Placeholder> placeholders_;
    double kgPerScu_ = 0;
};

// Whether the tally gives the 5.0 panel's rock in the steadier's place: yes, unless a dev build has
// SCMINER_FIVE_TALLY=0; read once
bool fiveTallyDecides();
// The figure a line read of a row (FiveReads::MASS ...) reads, as written - "171", "7.66", without the modifier -,
// where the read fits the row's form; false where it does not
bool fiveTallyFigure(int row, const std::string& text, std::string& figure);

}  // namespace SCMiner
