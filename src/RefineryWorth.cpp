// What the open refinery orders will fetch (RefineryWorth.h): each part at
// the best price in its refinery's system, anywhere where none there buys it.
#include "RefineryWorth.h"

#include "RefineryData.h"
#include "WalletLogDetail.h"

#include <cmath>

namespace SCMiner {

using namespace wallet_detail;

namespace {

const char* systemOfRefinery(const std::string& station) {
    const std::string s = lower(station);
    for (const Refinery& r : REFINERIES) {
        if (lower(r.name) == s) return r.system;
    }
    return "";
}

}  // namespace

RefineryWorth refineryWorth(const std::vector<RefineryOrder>& orders, const UexPrices& prices) {
    RefineryWorth out;
    for (const RefineryOrder& order : orders) {
        const std::string system = systemOfRefinery(order.station);
        long long value = 0;
        for (const RefineryOrder::Part& part : order.parts) {
            if (part.yield <= 0) continue;
            // "Quantainium (Raw)" comes out as Quantainium
            std::string ore = part.material;
            const size_t bracket = ore.find(" (");
            if (bracket != std::string::npos) ore.erase(bracket);
            const UexOffer* there = system.empty() ? nullptr : prices.bestIn(ore, system);
            const double price = there ? there->price : prices.bestPrice(ore);
            value += std::llround(part.yield / 100.0 * price);
        }
        if (value > 0) {
            out.aUec += value;
            out.orders++;
        }
    }
    return out;
}

}  // namespace SCMiner
