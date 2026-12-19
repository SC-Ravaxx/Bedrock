#pragma once
// An income shared among the crew - the SPLIT panel under it on the Wallet page: which panel a change opens, the
// refinery bill taken off first, one player's share and the share as the game's transfer field takes it.
#include "Wallet.h"

#include <string>
#include <vector>

namespace SCMiner {

// Among how many an income is split: two at least - one keeps it all -, twenty at most (the approved stepper)
inline constexpr int SPLIT_PLAYERS_MIN = 2, SPLIT_PLAYERS_MAX = 20;
// How long before an income its station's refinery bill still goes with it: an order takes hours to a day or two,
// a week leaves room
inline constexpr long long SPLIT_BILL_WITHIN = 7 * 24 * 3600;

// The panel a change of the Day tab opens under it: KIND where the log did not say what made it (or a kind was set
// by hand), SPLIT for an income the log named; none for a spend the log named
enum class ChangePanel { None, Kind, Split };
ChangePanel changePanel(const Wallet::Change& c);
// The refinery bill that goes with `income`: the latest change of kind Refinery before it, SPLIT_BILL_WITHIN at most,
// whose label names the income's station; nullptr for none
const Wallet::Change* refineryBillFor(const Wallet::Change& income, const std::vector<Wallet::Session>& sessions);
// One player's share: `income` less `bill` (the bill's change, negative; 0 for none), split among `players`, rounded
// down; 0 where the bill takes it all
long long splitShare(long long income, long long bill, int players);
// `players` a step (-1, +1) on, kept within SPLIT_PLAYERS_MIN .. SPLIT_PLAYERS_MAX
int splitPlayers(int players, int step);
// The share as the game's transfer field takes it: digits alone, "99760"
std::wstring splitDigits(long long share);

}  // namespace SCMiner
