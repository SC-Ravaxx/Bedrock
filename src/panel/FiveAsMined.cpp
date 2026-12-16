// FiveAsMined: a rock's figures as mined, on the tally's gives - the port of simple_replay.py's as_mined() (the
// spec), line for line. No picture, no reader.

#include "FiveAsMined.h"

#include "MiningAdvice.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

namespace SCMiner {

namespace {

// Whether a figure is the kept one with its modifier dropped: the kept figure itself, or it / (1 + modifier) within
// `wide` - the modifier as read or one further from 0 (the game cuts its prints: +24 for +25, -34 for -35)
bool modifierDropped(double figure, double kept, int modifier, double wide) {
    if (std::abs(figure - kept) < 0.005) return true;
    if (modifier == 0) return false;
    for (const int m : {modifier, modifier + (modifier > 0 ? 1 : -1)}) {
        if (std::abs(figure - kept / (1 + m / 100.0)) <= wide + 1e-9) return true;
    }
    return false;
}

}  // namespace

FiveAsMined::Figures FiveAsMined::figuresOf(const RockStats& rock) {
    Figures f;
    f.set = true;
    f.mass = (int)std::lround(rock.mass);
    f.res = (int)std::lround(rock.resistance);
    f.inst = (int)std::lround((double)rock.instability * 100.0);
    f.volume = (int)std::lround((double)rock.scu * 100.0);
    f.resModifier = (int)std::lround(rock.resistanceDelta);
    f.instModifier = (int)std::lround(rock.instabilityDelta);
    return f;
}

bool FiveAsMined::wholeRead(const FiveTally::Look& now, Figures& read) {
    Figures f;
    int* const figure[3] = {&f.mass, &f.res, &f.inst};
    for (int k = 0; k < 3; k++) {
        const std::vector<int>& values = now.values[k];
        if (values.empty() || std::any_of(values.begin(), values.end(), [&](int v) { return v != values.front(); }))
            return false;
        *figure[k] = values.front();
    }
    int* const modifier[2] = {&f.resModifier, &f.instModifier};
    for (int row = 0; row < 2; row++) {
        const std::vector<std::pair<int, int>>& carried = now.modifiers[row];
        if (carried.empty()) continue;
        if (std::any_of(carried.begin(), carried.end(),
                        [&](const std::pair<int, int>& m) { return m.second != carried.front().second; }))
            return false;
        *modifier[row] = carried.front().second;
    }
    if (f.resModifier == 0 && f.instModifier == 0) return false;
    f.set = true;
    read = f;
    return true;
}

bool FiveAsMined::confirms(const Figures& kept, const Figures& plain) {
    return modifierDropped(plain.res, kept.res, kept.resModifier, FIVE_AS_MINED_RES) &&
           modifierDropped(plain.inst / 100.0, kept.inst / 100.0, kept.instModifier, FIVE_AS_MINED_INST);
}

void FiveAsMined::clear() {
    *this = FiveAsMined();
}

void FiveAsMined::add(const FiveReads& look, bool given, RockStats& rock) {
    Figures read;
    if (wholeRead(FiveTally::readsOf(look), read)) read_ = read;
    if (!given) return;
    const Figures give = figuresOf(rock);
    if (give.mass != mass_) {
        mass_ = give.mass;
        mined_ = Figures();
        if (read_.mass != mass_) read_ = Figures();
    }
    if (give.resModifier != 0 || give.instModifier != 0) {
        mined_ = give;
        return;
    }
    const Figures kept = mined_.set ? mined_ : read_;
    if (!kept.set || kept.mass != mass_ || !confirms(kept, give)) return;
    // (a read taken so becomes the rock's figures as mined, with this give's volume)
    if (!mined_.set) {
        mined_ = kept;
        mined_.volume = give.volume;
    }
    rock.resistance = (float)kept.res;
    rock.instability = (float)kept.inst / 100.0f;
    rock.resistanceDelta = (float)kept.resModifier;
    rock.instabilityDelta = (float)kept.instModifier;
    rock.resistanceAdjusted = rock.resistanceDelta != 0;
    if (give.volume == 0) rock.scu = (float)mined_.volume / 100.0f;
}

}  // namespace SCMiner
