#pragma once
// The Wallet's changes as CSV (Export CSV): UTF-8 with BOM (Excel takes it as UTF-8 then), a row per change oldest
// first, local date and time, plain integers, walletKindOf and the label, RFC 4180 quoting, CR LF.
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
