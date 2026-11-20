#pragma once
// What the files reading the game's log for the Wallet share (WalletLog.cpp,
// ShipBook.cpp, RefineryWorth.cpp), each defined in WalletLog.cpp. Internal:
// not for the rest of the app.
#include <string>
#include <string_view>

namespace SCMiner::wallet_detail {

std::string lower(std::string s);
// The line's own time: "<2026-11-20T12:11:45.619Z> ..."; -1 none
long long stampOf(std::string_view line);
// What stands in name[...]; "" where it is not there
std::string field(std::string_view line, std::string_view name);

}  // namespace SCMiner::wallet_detail
