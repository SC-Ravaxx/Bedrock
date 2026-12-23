// UEX's prices of the ores (UexPrices.h): its answers read into the terminals
// that buy each refined ore - or sell it - with their places, and the best
// price for an ore, anywhere or in one system.
#include "UexPrices.h"
#include "Lang.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <unordered_map>

#include "MiniJson.h"
#include "TextTools.h"

namespace SCMiner {

std::string UexPrices::commodityOf(const std::string& ore) {
    if (ore == "Aluminium") return "Aluminum";
    // Ice goes by what is sold of it, refined: Pressurized Ice, in UEX's price
    // list and on its marketplace alike
    if (ore == "Ice") return "Pressurized Ice";
    return ore;
}

namespace {

struct Place {
    std::string system, place;
    std::string nickname;   // the terminal's short name
};

// "Stanton  ·  Crusader": the system and the body the terminal is on or by -
// the moon where there is one, else the planet. The terminal's own name says
// the station or the town. What a station orbits is no body where it has
// neither: a gateway's orbit is the gateway again ("Nyx Gateway (Pyro
// system)"), a People's Service Station's the station - those go by their
// system alone. Levski has no planet and no station, and its orbit is the
// body: Delamar.
Place placeOf(const JsonValue& terminal) {
    Place out;
    out.system = terminal.textOr("star_system_name");
    std::string body = terminal.textOr("moon_name");
    if (body.empty()) body = terminal.textOr("planet_name");
    if (body.empty() && terminal.textOr("space_station_name").empty()) body = terminal.textOr("orbit_name");
    out.place = out.system;
    if (!body.empty() && body != out.system) out.place += (out.place.empty() ? "" : "  \xC2\xB7  ") + body;
    out.nickname = terminal.textOr("nickname");
    return out;
}

// The rows of an answer: {"status":"ok","data":[...]}
// ...with its own word for an answer without a status
const JsonValue* rowsOf(const JsonValue& answer, std::string& why) {
    if (answer.textOr("status").empty()) {
        why = TR_NOOP("Response without status");
        return nullptr;
    }
    return uexRows(answer, why);
}

}  // namespace

bool uexOk(const JsonValue& answer, std::string& why) {
    if (answer.textOr("status") == "ok") return true;
    why = englishNote(TR_NOOP("UEX responded: {0}"), {answer.textOr("status", TR_NOOP("nothing"))});
    return false;
}

const JsonValue* uexRows(const JsonValue& answer, std::string& why) {
    if (!uexOk(answer, why)) return nullptr;
    const JsonValue* data = answer.find("data");
    if (!data || data->kind != JsonValue::Kind::Array) {
        why = TR_NOOP("Response contained no data");
        return nullptr;
    }
    return data;
}

std::vector<int> uexBoxSizes(const std::string& list) {
    std::vector<int> sizes;
    for (size_t at = 0; at < list.size();) {
        size_t end = list.find(',', at);
        if (end == std::string::npos) end = list.size();
        const int size = std::atoi(list.substr(at, end - at).c_str());
        if (size > 0) sizes.push_back(size);
        at = end + 1;
    }
    return sizes;
}

bool UexPrices::read(const std::string& pricesJson, const std::string& terminalsJson, long long now,
                     std::string& why, const std::string& commoditiesJson) {
    JsonValue prices;
    if (!parseJson(pricesJson, prices, why)) {
        why = englishNote(TR_NOOP("Price list unreadable: {0}"), {why});
        return false;
    }
    const JsonValue* priceRows = rowsOf(prices, why);
    if (!priceRows) return false;

    std::unordered_map<long long, Place> places;
    if (!terminalsJson.empty()) {
        JsonValue terminals;
        std::string skip;
        if (parseJson(terminalsJson, terminals, skip)) {
            if (const JsonValue* rows = rowsOf(terminals, skip)) {
                for (const JsonValue& t : rows->items) {
                    const long long id = (long long)t.numberOr("id", -1);
                    if (id >= 0) places[id] = placeOf(t);
                }
            }
        }
    }

    // the illegal goods, by UEX's id of the commodity and by its name
    std::unordered_map<long long, bool> illegalById;
    std::unordered_map<std::string, bool> illegalByName;
    if (!commoditiesJson.empty()) {
        JsonValue commodities;
        std::string skip;
        if (parseJson(commoditiesJson, commodities, skip)) {
            if (const JsonValue* rows = rowsOf(commodities, skip)) {
                for (const JsonValue& c : rows->items) {
                    // (a figure, 0 or 1, as UEX sends it; true or false taken too)
                    const JsonValue* flag = c.find("is_illegal");
                    const bool illegal = flag && (flag->kind == JsonValue::Kind::Bool ? flag->boolean
                                                  : flag->kind == JsonValue::Kind::Number && flag->number != 0);
                    const long long id = (long long)c.numberOr("id", -1);
                    if (id >= 0) illegalById[id] = illegal;
                    if (!c.textOr("name").empty()) illegalByName[c.textOr("name")] = illegal;
                }
            }
        }
    }

    std::map<std::string, std::vector<UexOffer>> byCommodity;
    std::map<std::string, std::map<std::string, UexOffer>> bestBySystem;
    std::map<std::string, UexOffer> cheapestBuy;
    std::vector<UexCommodityLine> lines;
    for (const JsonValue& row : priceRows->items) {
        const std::string commodity = row.textOr("commodity_name");
        if (commodity.empty()) continue;
        const long long reported = (long long)row.numberOr("date_modified");
        if (now > 0 && reported > 0 && now - reported > REPORT_DAYS * 86400) continue;
        UexOffer offer;
        offer.terminal = row.textOr("terminal_name");
        offer.reported = reported;
        const auto place = places.find((long long)row.numberOr("id_terminal", -1));
        if (place != places.end()) {
            offer.system = place->second.system;
            offer.place = place->second.place;
            offer.nickname = place->second.nickname;
        }
        {
            // the line itself, both ways
            UexCommodityLine line;
            line.commodity = commodity;
            line.terminal = offer.terminal;
            line.system = offer.system;
            line.place = offer.place;
            line.buy = row.numberOr("price_buy");
            line.sell = row.numberOr("price_sell");
            line.scuBuy = (int)row.numberOr("scu_buy");
            line.stockBuy = (int)row.numberOr("status_buy");
            line.scuSellStock = (int)row.numberOr("scu_sell_stock");
            line.scuSell = (int)row.numberOr("scu_sell");
            line.stockSell = (int)row.numberOr("status_sell");
            line.boxes = uexBoxSizes(row.textOr("container_sizes"));
            line.reported = reported;
            const auto byId = illegalById.find((long long)row.numberOr("id_commodity", -1));
            const auto byName = illegalByName.find(commodity);
            line.illegal = byId != illegalById.end() ? byId->second
                                                     : byName != illegalByName.end() && byName->second;
            if (line.buy > 0 || line.sell > 0) lines.push_back(std::move(line));
        }
        // What it pays. 7 is a terminal whose stock is full: it takes nothing now
        const double sell = row.numberOr("price_sell");
        const int sellStatus = (int)row.numberOr("status_sell");
        if (sell > 0 && sellStatus < 7) {
            UexOffer pays = offer;
            pays.price = sell;
            pays.status = sellStatus;
            UexOffer& best = bestBySystem[commodity][TextTools::lowerAscii(pays.system)];
            if (pays.price > best.price || (pays.price == best.price && pays.reported > best.reported)) best = pays;
            byCommodity[commodity].push_back(std::move(pays));
        }
        // ...and what it asks. 1 is a terminal that has none
        const double buy = row.numberOr("price_buy");
        const int buyStatus = (int)row.numberOr("status_buy");
        if (buy > 0 && buyStatus != 1) {
            UexOffer asks = offer;
            asks.price = buy;
            asks.status = buyStatus;
            const auto cheapest = cheapestBuy.find(commodity);
            if (cheapest == cheapestBuy.end() || asks.price < cheapest->second.price ||
                (asks.price == cheapest->second.price && asks.reported > cheapest->second.reported)) {
                cheapestBuy[commodity] = std::move(asks);
            }
        }
    }
    for (auto& entry : byCommodity) {
        auto& offers = entry.second;
        // best first; of two alike the more recent report
        std::sort(offers.begin(), offers.end(), [](const UexOffer& a, const UexOffer& b) {
            return a.price != b.price ? a.price > b.price : a.reported > b.reported;
        });
        if ((int)offers.size() > OFFERS_KEPT) offers.resize(OFFERS_KEPT);
    }
    if (byCommodity.empty()) {
        why = TR_NOOP("Price list empty");
        return false;
    }
    byCommodity_ = std::move(byCommodity);
    bestBySystem_ = std::move(bestBySystem);
    cheapestBuy_ = std::move(cheapestBuy);
    rows_ = std::move(lines);
    return true;
}

const std::vector<UexOffer>& UexPrices::offersFor(const std::string& ore) const {
    static const std::vector<UexOffer> none;
    const auto found = byCommodity_.find(commodityOf(ore));
    return found == byCommodity_.end() ? none : found->second;
}

double UexPrices::bestPrice(const std::string& ore) const {
    const std::vector<UexOffer>& offers = offersFor(ore);
    return offers.empty() ? 0.0 : offers.front().price;
}

const UexOffer* UexPrices::bestIn(const std::string& ore, const std::string& system) const {
    const auto bySystem = bestBySystem_.find(commodityOf(ore));
    if (bySystem == bestBySystem_.end() || system.empty()) return nullptr;
    const auto best = bySystem->second.find(TextTools::lowerAscii(system));
    return best == bySystem->second.end() ? nullptr : &best->second;
}

const UexOffer* UexPrices::cheapestBuy(const std::string& ore) const {
    const auto cheapest = cheapestBuy_.find(commodityOf(ore));
    return cheapest == cheapestBuy_.end() ? nullptr : &cheapest->second;
}

std::string UexPrices::mostValuable(const std::vector<std::string>& ores) const {
    std::string best;
    double top = 0;
    for (const std::string& ore : ores) {
        const double price = bestPrice(ore);
        if (price > top) {
            top = price;
            best = ore;
        }
    }
    return best;
}

}  // namespace SCMiner
