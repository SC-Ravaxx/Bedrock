// Which laser heads break the scanned rock: firing, the rock's own
// resistance, power through it, solo and least overpowered heads, and the
// fewest heads needed. The words and drawing of the rock view are in RockView.cpp.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

// Picking a ship sets a loadout up rather than leaving it blank: the head the
// ship comes with, no modules, stock power. That is a real configuration
// someone can fly, and it means the rock view says something useful before
// anyone has opened the loadout window at all.
void MinerGUI::setFiringAll() {
    firing_.assign(heads_.size(), 1);
}

int MinerGUI::firingCount() const {
    int n = 0;
    for (size_t i = 0; i < heads_.size(); i++) {
        if (i < firing_.size() && firing_[i] && heads_[i].laser) n++;
    }
    return n;
}

// What all the firing heads put out together. Fracture power adds: two heads
// on one rock is two beams on one rock, and the charge bar does not care
// which arm the energy came down.
LaserOutput MinerGUI::firingOutput() const {
    LaserOutput out;
    float reach = 0;
    for (size_t i = 0; i < heads_.size(); i++) {
        if (i >= firing_.size() || !firing_[i] || !heads_[i].laser) continue;
        const LaserOutput one = onRock((int)i);
        out.fracture += one.fracture;
        out.atRange += one.atRange;
        reach += one.fracture * one.falloff;
    }
    // The distance's share alone. What the resistance holds back is the gap
    // between this and atRange, and it gets its own words on screen.
    out.falloff = out.fracture > 0 ? reach / out.fracture : 0.0f;
    return out;
}

// The rock's own resistance with nothing on it: the panel's figure taken back
// through the head that coloured it (see rockOwnResistance).
float MinerGUI::rockOwnResistanceBare() const {
    if (rock_.resistance <= 0) return 0.0f;     // none, or not read
    // 5.0 prints the laser's modifier beside the figure, and the figure
    // already carries it: the rock's own is the figure taken back through it
    if (rock_.deltasRead) {
        return rockOwnResistance(rock_.resistance, rock_.resistanceDelta != 0, 1.0f + rock_.resistanceDelta / 100.0f);
    }
    // In a turret the panel is coloured by that turret's head alone
    const int own = ownHead();
    if (own >= 0) {
        return rockOwnResistance(rock_.resistance, rock_.resistanceAdjusted,
                                 outputOf(heads_[own], 0).resistance / 100.0f);
    }
    float factor = 0;
    int counted = 0;
    for (const MiningLoadout& h : heads_) {
        if (!h.laser) continue;
        factor += outputOf(h, 0).resistance / 100.0f;
        counted++;
    }
    return rockOwnResistance(rock_.resistance, rock_.resistanceAdjusted,
                             counted > 0 ? factor / counted : 1.0f);
}

float MinerGUI::rockResistanceForBreak() const {
    RockStats own = rock_;
    own.resistance = rockOwnResistanceBare();
    return withGadget(own, fittedGadget_).resistance;
}

// What the firing heads put through a rock of the given own resistance, each
// through its own factor - for weighing a gadget that would change it.
float MinerGUI::powerThroughOwn(float ownResistancePercent) const {
    float through = 0;
    for (size_t i = 0; i < heads_.size(); i++) {
        if (i >= firing_.size() || !firing_[i] || !heads_[i].laser) continue;
        const LaserOutput one = outputOf(heads_[i], rock_.distance);
        through += one.atRange * resistanceLetsThrough(ownResistancePercent, one.resistance);
    }
    return through;
}

// ...and what the one head a miner flies alone puts through: on a MOLE the
// head the rock view speaks to (soloHead), not the three together. The gadget
// advice weighs this; with the sum of all three, a rock the recommended
// Hofstede holds at 97 % looks comfortable and gets a BoreMax, where a Sabir
// takes it to 86 %.
float MinerGUI::powerThroughSolo(float ownResistancePercent) const {
    if (heads_.size() < 2) return powerThroughOwn(ownResistancePercent);
    const int head = soloHead();
    if (head < 0 || !heads_[head].laser) return powerThroughOwn(ownResistancePercent);
    const LaserOutput one = outputOf(heads_[head], rock_.distance);
    return one.atRange * resistanceLetsThrough(ownResistancePercent, one.resistance);
}

// Of heads that are all too strong for the rock - each would hold it below
// its own minimum - the one closest to holding it: the largest share of its
// minimum. A Hofstede that turns down to 10 % beats a Helix II that stops at
// 30 %. -1 when a head holds the rock properly, or none has the power.
int MinerGUI::leastOverpoweredHead() const {
    int best = -1;
    float bestRatio = 0;
    for (size_t i = 0; i < heads_.size(); i++) {
        if (!heads_[i].laser) continue;
        const float share = shareForHead((int)i);
        if (share <= 0 || share > BREAK_EDGE) continue;
        const float least = heads_[i].laser->throttleMin;
        if (least <= 0 || share >= least) return -1;   // this one holds it properly
        const float ratio = share / least;
        if (ratio > bestRatio) {
            bestRatio = ratio;
            best = (int)i;
        }
    }
    return best;
}

LaserOutput MinerGUI::onRock(int head) const {
    LaserOutput one = outputOf(heads_[head], rock_.distance);
    one.atRange *= resistanceLetsThrough(rockResistanceForBreak(), one.resistance);
    return one;
}

LaserOutput MinerGUI::ownOutput() const {
    const int own = ownHead();
    return own >= 0 ? onRock(own) : firingOutput();
}

// The safest head that can do this rock alone, or -1.
int MinerGUI::safestSingleHead() const {
    const std::vector<int> able = headsThatHoldAlone();
    return able.empty() ? -1 : able.front();
}

int MinerGUI::ownHead() const {
    // the seat first: it says the turret even where two heads carry one laser
    if (turretSeat_ >= 0 && turretSeat_ < (int)heads_.size() && heads_.size() >= 2) return turretSeat_;
    if (!turretLaser_ || heads_.size() < 2) return -1;
    const auto carries = [&](int i) {
        return heads_[i].laser && std::strcmp(heads_[i].laser->id, turretLaser_->id) == 0;
    };
    if (turretHead_ >= 0 && turretHead_ < (int)heads_.size() && carries(turretHead_)) return turretHead_;
    turretHead_ = -1;
    for (int i = 0; i < (int)heads_.size(); i++) {
        if (carries(i)) {
            turretHead_ = i;
            break;
        }
    }
    return turretHead_;
}

// The rock view's own choice, the same as rockVerdict makes it: the player's
// head where it holds the rock, would backing away, or is out of its reach,
// else the safest head that holds it alone, else the one that comes closest.
int MinerGUI::soloHead() const {
    if (heads_.size() < 2) return -1;
    const int own = ownHead();
    if (own >= 0) {
        if (rock_.distance > 0 && outputOf(heads_[own], rock_.distance).falloff <= 0.0f) return own;
        const float share = shareForHead(own);
        if (share > 0 && share <= BREAK_EDGE) return own;
    }
    const int safest = safestSingleHead();
    return safest >= 0 ? safest : leastOverpoweredHead();
}

void MinerGUI::setTurretSeat(int head) {
    if (head == turretSeat_) return;
    turretSeat_ = head;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

int MinerGUI::setTurretLaser(const MiningLaser* laser) {
    if (laser != turretLaser_) {
        turretLaser_ = laser;
        turretHead_ = -1;
        if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
    }
    return ownHead();
}

std::wstring MinerGUI::headPlace(int head) const {
    if (head < 0 || head >= (int)heads_.size() || heads_.size() < 2) return L"";
    if (heads_.size() == 2) return head == 0 ? tr(L"LEFT") : tr(L"RIGHT");
    if (heads_.size() == 3) {
        return head == 0 ? tr(L"LEFT") : (head == 1 ? tr(L"FRONT") : tr(L"RIGHT"));
    }
    wchar_t numbered[16];
    printInto(numbered, 16, tr(L"HEAD %d"), head + 1);
    return numbered;
}

std::wstring MinerGUI::headLabel(int head) const {
    if (head < 0 || head >= (int)heads_.size()) return L"";
    if (!heads_[head].laser) {
        wchar_t empty[24];
        printInto(empty, 24, tr(L"HEAD %d"), head + 1);
        return empty;
    }
    // Every one of them ends in "Mining Laser"; the name is what comes before.
    std::string name = heads_[head].laser->name;
    static const std::string TAIL = " Mining Laser";
    if (name.size() > TAIL.size() &&
        name.compare(name.size() - TAIL.size(), TAIL.size(), TAIL) == 0) {
        name.resize(name.size() - TAIL.size());
    }
    std::wstring out = toW(name);

    // Two of the same laser need telling apart, and headPlace does that -
    // "LEFT" and "RIGHT" beat "1" and "2" because that is how you reach them
    // from the seat.
    return out;
}

float MinerGUI::shareForHead(int head) const {
    if (rock_.mass <= 0 || head < 0 || head >= (int)heads_.size()) return -1;
    if (!heads_[head].laser) return -1;
    const LaserOutput one = onRock(head);
    if (one.atRange <= 0) return -1;
    return rock_.mass * modelOf(rock_).decayPerMass / one.atRange;
}

// The heads that can do it on their own, the safest of them first.
//
// Safest means the widest green band among those with power to spare, and a
// throttle that sits where there is room to move either way: a head running
// at 95 % has nothing left to drive the bar up with, and one whose share
// falls under its own floor cannot be turned down far enough to hold it.
std::vector<int> MinerGUI::headsThatHoldAlone() const {
    std::vector<std::pair<float, int>> able;
    for (size_t i = 0; i < heads_.size(); i++) {
        if (!heads_[i].laser) continue;
        const float share = shareForHead((int)i);
        if (share < 0 || share > BREAK_EDGE) continue;
        if (share < heads_[i].laser->throttleMin) continue;
        const LaserOutput one = outputOf(heads_[i], rock_.distance);
        const float centred = 1.0f - std::fabs(share - 0.6f) / 0.6f;
        able.push_back({one.window * (0.5f + 0.5f * (std::max)(0.0f, centred)), (int)i});
    }
    std::sort(able.begin(), able.end(),
              [](const std::pair<float, int>& a, const std::pair<float, int>& b) {
                  return a.first > b.first;
              });
    std::vector<int> out;
    for (const auto& one : able) out.push_back(one.second);
    return out;
}

// The fewest that will do, taken safest first.
//
// Heads are added in order of how much room each leaves for error - the same
// judgement safestSingleHead makes - and the list stops as soon as what is on
// it can hold the rock with something to spare. Strongest-first would answer
// a different question: fewest heads by power, rather than the fewest that
// are comfortable to fly.
std::vector<int> MinerGUI::fewestHeadsNeeded() const {
    std::vector<int> picked;
    if (rock_.mass <= 0) return picked;
    const float needs = rock_.mass * modelOf(rock_).decayPerMass;

    // Strongest first, because the question is how FEW. Widest window first
    // answers a different one: on a MOLE with a Hofstede and two Helixes it
    // works down from the weakest head to "all three", where the two strongest
    // hold the same rock at 81 %.
    //
    // Among heads that put out the same, the wider window goes first - that
    // is the tie-break, not the rule.
    std::vector<std::pair<float, int>> order;
    for (size_t i = 0; i < heads_.size(); i++) {
        if (!heads_[i].laser) continue;
        const LaserOutput one = onRock((int)i);
        if (one.atRange <= 0) continue;
        order.push_back({one.atRange, (int)i});
    }
    std::sort(order.begin(), order.end(),
              [this](const std::pair<float, int>& a, const std::pair<float, int>& b) {
                  if (std::fabs(a.first - b.first) > 1.0f) return a.first > b.first;
                  return outputOf(heads_[a.second], rock_.distance).window >
                         outputOf(heads_[b.second], rock_.distance).window;
              });

    float have = 0;
    for (const auto& one : order) {
        picked.push_back(one.second);
        have += onRock(one.second).atRange;
        // 0.90 rather than 1.0: a head at full throttle has nothing left to
        // push the bar up with, which is the same reserve safestSingleHead
        // insists on.
        if (needs / have <= 0.90f) return picked;
    }
    picked.clear();      // not even all of them
    return picked;
}

}  // namespace SCMiner
