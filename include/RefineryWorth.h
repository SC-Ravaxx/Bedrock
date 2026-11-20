#pragma once
// What the open refinery orders will fetch, for the Wallet page: each part's
// yield at UEX's best price (UexPrices.h). Not here: the orders themselves
// (RefineryOrders.h) or the balance (Wallet.h).
#include "RefineryOrders.h"
#include "UexPrices.h"

#include <vector>

namespace SCMiner {

// What the open refinery orders will fetch: each part's yield at UEX's best
// price in its refinery's system, anywhere where none there buys it; a part
// with no price counts nothing
struct RefineryWorth {
    long long aUec = 0;
    int orders = 0;   // the orders that count anything
};
RefineryWorth refineryWorth(const std::vector<RefineryOrder>& orders, const UexPrices& prices);

}  // namespace SCMiner
