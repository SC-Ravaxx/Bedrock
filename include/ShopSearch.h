#pragma once
// The Shops page's catalogue: every item and ship UEX lists a shop for, and
// Bedrock's blueprints that no shop sells, searched by name.
#include "WhereToBuy.h"

#include <chrono>
#include <string>
#include <vector>

namespace SCMiner {

enum class ShopSegment { All, Personal, ShipParts, Ships };

struct ShopEntry {
    std::string name;
    // UEX's category ("Quantum Drives"), of a blueprint no shop sells the one
    // its type is filed under; "" for a ship, which the page names itself
    std::string category;
    ShopSegment segment = ShopSegment::Personal;   // never All
    int blueprint = -1;              // Bedrock's of that name, in CRAFT_BLUEPRINTS; -1 none
    std::vector<ShopOffer> offers;   // empty: no shop sells it
};

class ShopCatalogue {
public:
    // UEX's answers as it sends them; `vehicles` may be "" - ships then go by
    // the short names of the price list
    struct Lists {
        std::string items;        // items_prices_all
        std::string categories;   // categories
        std::string terminals;    // terminals
        std::string shipPrices;   // vehicles_purchases_prices_all
        std::string vehicles;     // vehicles
    };
    // Builds the catalogue anew; false and `why` where a list cannot be read
    bool read(const Lists& lists, std::string& why);
    // Items with a shop first, then the shorter name, then by name
    const std::vector<ShopEntry>& entries() const { return entries_; }

private:
    std::vector<ShopEntry> entries_;
};

// The entries of `segment` whose names hold every word typed, in any case
std::vector<const ShopEntry*> shopSearch(const ShopCatalogue& catalogue, const std::string& typed,
                                         ShopSegment segment);

// The page's big lists (items_prices_all: 6.4 MB, 25 Dec 2026) are asked of
// UEX at most this often (his decision of that day)
constexpr int SHOPS_PAGE_HOURS = 12;

// Whether to ask UEX for the page's lists now: only once the page has been
// opened in this run, then every SHOPS_PAGE_HOURS - after a failure after
// `retry`. `since`: how long ago they were last asked for, where `asked`.
bool shopListsDue(bool opened, bool asked, bool failed, std::chrono::steady_clock::duration since,
                  std::chrono::minutes retry);

}  // namespace SCMiner
