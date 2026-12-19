#pragma once

#include <map>
#include <string>
#include <vector>

namespace SCMiner {

// A terminal that buys a refined ore, as UEX's community reports it - or,
// from cheapestBuy, one that sells it
struct UexOffer {
    std::string terminal;    // "TDD Orison"
    std::string nickname;    // its short name, as UEX's terminal list has it: "CRU-L1"; "" not said
    std::string place;       // "Stanton  ·  Crusader", the Ore Finder's separator
    std::string system;      // "Stanton"
    double price = 0;        // aUEC it pays for one SCU (asks, from cheapestBuy)
    long long reported = 0;  // when that was reported, Unix seconds
    // How much of it the terminal holds, in UEX's inventory states: 1 empty
    // ... 7 full; 0 where nobody said
    int status = 0;
    // High or very high: it takes some more, but maybe not a whole hold
    bool nearlyFull() const { return status == 5 || status == 6; }
};

// One line of UEX's price list as it came: a commodity at a terminal, both
// ways - for the plugins that want the whole list (bedrock.uex.prices)
struct UexCommodityLine {
    std::string commodity;      // UEX's name: "Laranite"
    std::string terminal;       // "TDD Orison"
    std::string system;         // "Stanton"; "" where the terminal list does not say
    std::string place;          // "Stanton  ·  Crusader"
    double buy = 0;             // what one SCU costs there; 0 where it is not sold
    double sell = 0;            // what one SCU fetches; 0 where it is not bought
    int scuBuy = 0;             // SCU it has to sell, as last reported; 0 not said
    int stockBuy = 0;           // its stock, 1 empty ... 7 full; 0 not said
    int scuSellStock = 0;       // SCU of it the terminal holds, bought from players
    int scuSell = 0;            // SCU of it the terminal still buys (its demand), as last reported; 0 not said
    int stockSell = 0;          // ...as a state: 7 full, it takes nothing now
    std::vector<int> boxes;     // the box sizes it is sold in, SCU: {1, 2, 4, 8, 16, 24, 32}
    long long reported = 0;     // when, Unix seconds
    bool illegal = false;       // UEX's commodity list marks it illegal (is_illegal)
};

// UEX's commodity prices are asked for again once this old - the Ore Finder's, the plugins', and those a sale in the
// Wallet waits for (SaleCheck.h)
inline constexpr int UEX_PRICES_MINUTES = 30;

// What the refined ores fetch at the terminals: UEX's price list
// (commodities_prices_all) read against its terminal list (terminals), for
// the places. uexcorp.space is community-run, its prices players' reports.
class UexPrices {
public:
    static constexpr int OFFERS_KEPT = 5;
    // A report older than this is no price any more
    static constexpr long long REPORT_DAYS = 30;

    // Reads the two answers; `now` is what the reports' age is counted from.
    // The terminal list may be empty - the offers then go without places.
    // UEX's commodity list, where given, marks the lines of illegal goods.
    bool read(const std::string& pricesJson, const std::string& terminalsJson, long long now, std::string& why,
              const std::string& commoditiesJson = std::string());

    // The terminals that pay most for one SCU of an ore once refined, best
    // first, OFFERS_KEPT at most - by Bedrock's name of the ore; empty where
    // UEX knows no buyer
    const std::vector<UexOffer>& offersFor(const std::string& ore) const;
    // ...the best of them, 0 where there is none
    double bestPrice(const std::string& ore) const;
    // ...the best in one system ("Pyro", in any case); nullptr where UEX
    // knows no buyer there
    const UexOffer* bestIn(const std::string& ore, const std::string& system) const;
    // The terminal that sells it cheapest - what buying it costs; nullptr
    // where none is reported to have any
    const UexOffer* cheapestBuy(const std::string& ore) const;
    // The ore among `ores` whose refined form fetches most; "" where none has a price
    std::string mostValuable(const std::vector<std::string>& ores) const;
    bool empty() const { return byCommodity_.empty(); }
    // Every line of the list, reports older than REPORT_DAYS left out
    const std::vector<UexCommodityLine>& rows() const { return rows_; }

    // UEX's name of an ore's refined form: Bedrock's, but Aluminium is
    // "Aluminum" there
    static std::string commodityOf(const std::string& ore);

private:
    std::map<std::string, std::vector<UexOffer>> byCommodity_;              // by UEX's name
    std::map<std::string, std::map<std::string, UexOffer>> bestBySystem_;   // ...and system, lower case
    std::map<std::string, UexOffer> cheapestBuy_;
    std::vector<UexCommodityLine> rows_;
};

struct JsonValue;

// UEX's answer envelope, {"status":"ok","data":[...]}: whether its status is
// "ok" - else `why` is "UEX responded: <the status, or nothing>" -...
bool uexOk(const JsonValue& answer, std::string& why);
// ...and its rows: nullptr where the status is not ok or no data list came
// ("Response contained no data")
const JsonValue* uexRows(const JsonValue& answer, std::string& why);
// UEX's container sizes, "1,2,4,8", as figures; a part that is no size above 0
// is left out
std::vector<int> uexBoxSizes(const std::string& list);

}  // namespace SCMiner
