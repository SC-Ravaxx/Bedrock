#pragma once
// The Wallet's Summary over a period (WalletPage.cpp): the day it shows, or
// the last 7 or 30 days, or all the wallet's days, as seen at a moment -
// rolling, by local date: a window across a change to or from summer time is
// still its days long. A day's figures are those of the wallet's days begun
// on it (walletDays, Wallet.h: a session past midnight counts to its day).
#include "Wallet.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace SCMiner {

// The Summary's periods, in the order of its row. Today: the day the page
// shows - the one going on, else the last; the others a window of calendar
// days ending today
enum class WalletPeriod { Today, Week, Month, All };

// A bar of a period's chart: a calendar day, or a week from Monday to Sunday
struct WalletBar {
    long long at = 0;       // its (first) day's local noon, Unix seconds: a moment on it, for its date
    long long total = 0;    // what the wallet's days begun in it came to
    long long played = 0;   // seconds in the game on them
    int daysPlayed = 0;     // calendar days of play in it; 0 none
};

// What a period came to
struct WalletPeriodSums {
    std::vector<WalletBar> days;           // the window's calendar days, oldest first (Today: the day shown)
    long long total = 0;                   // what its days came to
    long long played = 0;                  // seconds in the game
    int daysPlayed = 0;
    std::vector<Wallet::Change> changes;   // its changes, oldest first
    std::vector<size_t> dayIndexes;        // its wallet days' places in `days`, oldest first
};

// The period as seen at `now` (Unix seconds): Week today and the 6 days before
// it, Month the 29 before it, All from the wallet's first day to today (or its
// last day, should that lie later); Today the last day alone. Days without
// play are empty days of the window. `goingOn`: the last day still going on -
// its game time runs to `now`.
WalletPeriodSums walletPeriodSums(WalletPeriod period, const std::vector<WalletDay>& days, long long now,
                                  bool goingOn);

// All of a wallet spanning more than this many days is drawn a bar a week:
// the 30 days' own count of bars, still apart at the page's width
constexpr size_t WALLET_DAY_BARS = 30;
// The bars of a period's chart: its days, or for All over WALLET_DAY_BARS
// days its weeks (then `weeks` true)
std::vector<WalletBar> walletBars(WalletPeriod period, const std::vector<WalletBar>& days, bool& weeks);
// ...its days a week each, Monday to Sunday; the first week's Monday may lie
// before the first day
std::vector<WalletBar> walletWeeks(const std::vector<WalletBar>& days);

// The bar that came to the most (walletBest) or the least (walletWorst) of
// those with play, the first of equals; -1 none
int walletBest(const std::vector<WalletBar>& bars);
int walletWorst(const std::vector<WalletBar>& bars);

// aUEC an hour of the hours in the game (a minute at least), rounded
long long aUecAnHour(long long total, long long seconds);

// What came in and what went out, kind by kind (walletKindOf), the most first
struct WalletKinds {
    std::vector<std::pair<std::string, long long>> earned, spent;
};
WalletKinds walletKinds(const std::vector<Wallet::Change>& changes);

// The local noon `n` calendar days after the day of `t` (before it where n is
// below 0): stepped by date with mktime, never by 86,400 s - a day of 23 or 25
// hours moves no date
long long noonAfter(long long t, int n);

}  // namespace SCMiner
