#pragma once
// A commodity sale held against UEX's best price in its system when its change is labelled ("BEST IN STANTON",
// "4 % UNDER CRU-L1"); kept as "P <at> <under> <system> · <terminal>" in wallet.txt, older builds pass over it.
#include <string>
#include <vector>

namespace SCMiner {

class UexPrices;
class Wallet;
struct Trade;

struct SaleCheck {
    int under = -1;          // whole per cent below the best; 0 the best or as good (SALE_SLACK); -1 not checked
    std::string system;      // the sale's star system, as UEX names it: "Stanton"
    std::string terminal;    // the best terminal's short name, as UEX gives it: "CRU-L1"
    bool known() const { return under >= 0; }
};

// UEX's prices are what players report, and they lag the game's: a sale this
// close below the best reported counts as the best
inline constexpr double SALE_SLACK = 0.02;

// The star system of a deal's place as TradeBook keeps it - a station, a town,
// "Pyro Gateway (Stanton)", the system alone; "" where it does not say
std::string saleSystem(const std::string& place);
// A sale (`trade`, sold) against UEX's best sell price for its commodity in its system; not checked where it is
// no sale, its system is not known or UEX knows no buyer there
SaleCheck checkSale(const Trade& trade, const UexPrices& prices);
// The sale whose event labelled the change of `delta` at `at` `what`: its amount the change's, its words the
// label's start, the nearest within whatMade's half minute; nullptr for none
const Trade* saleBehind(long long at, long long delta, const std::string& what, const std::vector<Trade>& trades);
// ...checked and kept with the change; true where the wallet got a check
bool keepSaleCheck(Wallet& wallet, long long at, long long delta, const std::string& what,
                   const std::vector<Trade>& trades, const UexPrices& prices);
// The changes of the wallet's open session (its last) that a sale labelled and that have no check yet: they wait
// for UEX's prices. An earlier session's sales stay as they are
std::vector<long long> salesUnchecked(const Wallet& wallet, const std::vector<Trade>& trades);
// ...each held against `prices` once they are younger than UEX_PRICES_MINUTES (`pricesAge` seconds), then let go
// (`waiting` emptied): a check kept where UEX knows the sale's best; true where the wallet got one
bool checkSalesWaiting(Wallet& wallet, std::vector<long long>& waiting, const std::vector<Trade>& trades,
                       const UexPrices& prices, long long pricesAge);

// A check as the rest of its line in wallet.txt, after "P <at> " - "4 Stanton
// · CRU-L1" -, and back; false for a line broken off
std::string saleLine(const SaleCheck& check);
bool readSaleLine(const std::string& rest, SaleCheck& out);

// The pill's words: "BEST IN STANTON", "4 % UNDER CRU-L1"; "" not checked
std::wstring salePillWords(const SaleCheck& check);

// UEX's prices are LIVE's economy: a sale is held against them - its P line written, its pill drawn - in LIVE's
// wallet alone (`channel` as AppPaths::fileChannel names it, "" LIVE's); a PTU sale against them says nothing
bool saleCheckFor(const std::string& channel);
// ...the pill's words in the wallet of `channel`: "" in another channel's
std::wstring salePillIn(const std::string& channel, const SaleCheck& check);
// LIVE's wallet asks for UEX's commodity prices while a sale of its open session waits for its check - under the
// Ore Finder's rules: UEX on, and none younger than UEX_PRICES_MINUTES there (`pricesAge` seconds, -1 none)
bool walletWantsUexPrices(const std::string& channel, bool saleWaiting, long long pricesAge, bool uexOn);

}  // namespace SCMiner
