#pragma once
// The Wallet's changes as a CSV file for a spreadsheet (the page's Export
// CSV): UTF-8 with a byte order mark - Excel reads it as UTF-8 then -, the
// header "Date,Time,Change,Balance,Kind,What" and a row per change, the oldest
// first: its date and time on the player's clock (2026-12-19, 20:14:05), the
// change and the balance after it as plain integers, its kind (walletKindOf)
// and what made it (its label). Fields quoted as RFC 4180 has it, each line
// ended by CR LF.
#include "Wallet.h"

#include <ctime>
#include <string>
#include <vector>

namespace SCMiner {

// A moment (Unix seconds) as a date and a time of day
using CsvClock = std::tm (*)(long long at);
// ...on this PC's clock, as the page shows the changes
std::tm localClock(long long at);

std::string walletCsv(const std::vector<Wallet::Session>& sessions, CsvClock clock = localClock);
// One field: as it is, or between quotes - its own quotes doubled - where it
// holds a comma, a quote or a line break
std::string csvField(const std::string& text);

}  // namespace SCMiner
