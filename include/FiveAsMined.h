#pragma once
// The 5.0 panel's figures AS MINED, on the tally's gives (FiveTally.h): the view shows a rock's resistance and
// instability WITH the laser's modifier, and the game prints them without it at some rocks' start or in between
// (+25% 58% / +35% 143.61 on one look, 46% / 106.38 for eight seconds, then the modified ones again). The spec is
// simple_replay.py's as_mined(); this is its port, line for line.
//
// THE ROCK is the mass the tally gave last; a give of another mass drops what was kept. A give that carries a
// modifier passes as it is and is from then on the rock's figures as mined. Until one did, a READ stands in: the
// newest look whose reads give one value in each of mass, resistance and instability with a modifier in front. A
// give WITHOUT a modifier, of the kept mass, whose two figures are the kept ones or the kept ones / (1 + modifier),
// leaves with the kept resistance, instability and modifiers: the arithmetic only confirms figures read from the
// panel, nothing computed is given. Every other plain give passes at once - no hold (each one measured lost
// sightings). No clock, no picture and no reader in here.

#include "FiveTally.h"

namespace SCMiner {

// How far a plain figure may stand from the kept one / (1 + modifier): the print's rounding, the widths the judge
// calls `base shown` by. On 267 sightings they answer all 16 such looks of the tally, no sighting lost or later;
// 0.9 % / 0.015 give the same (modifier_1212\NOTES_modifier.md)
inline constexpr double FIVE_AS_MINED_RES = 1.0;    // per cent
inline constexpr double FIVE_AS_MINED_INST = 0.03;

class FiveAsMined {
public:
    // One look, after FiveTally::add: `given` and `rock` are the tally's answer on `look`. A give without a modifier
    // that the rock's kept figures confirm leaves as those figures with their modifiers, every other as it came
    void add(const FiveReads& look, bool given, RockStats& rock);
    // The reader starts over on another rock: nothing is kept
    void clear();

private:
    // A rock's figures as the tally counts them: the instability and the volume in hundredths; 0 = no volume, no
    // modifier
    struct Figures {
        bool set = false;
        int mass = 0, res = 0, inst = 0, volume = 0;
        int resModifier = 0, instModifier = 0;
    };
    static Figures figuresOf(const RockStats& rock);
    // the look's reads where they can stand in: one value in each of the three rows, one modifier a row at most and
    // one of them other than 0
    static bool wholeRead(const FiveTally::Look& now, Figures& read);
    // whether a give without a modifier is `kept` with its modifiers dropped, by the game or by the reader
    static bool confirms(const Figures& kept, const Figures& plain);

    int mass_ = -1;   // the rock: the mass given last (-1: none yet)
    Figures mined_;   // its figures as mined: its last give that carried a modifier, or the read a plain give confirmed
    Figures read_;    // the read that stands in until then, with the mass it read
};

}  // namespace SCMiner
