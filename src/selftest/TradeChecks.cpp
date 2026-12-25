// The self-test of trading and UEX: the trade book, UEX's prices, the gear's shops
// and their order, reporting a refinery job to UEX, the UEX marketplace and
// what a ship's hold takes. The
// Datarunner is in DatarunnerChecks.cpp.
#include "SelfTestSupport.h"
#include "ShopSearch.h"
#include "UexVehicles.h"
#include "CargoPack.h"
#include "MiningAdvice.h"
#include "MarkerLabel.h"
#include "SignatureAnalyzer.h"
#include "FabricatorKiosk.h"
#include "Wallet.h"
#include "TextTools.h"
#include "GameFiles.h"

#include <algorithm>
#include <ctime>

namespace selftest_detail {

void checkTradeBook(bool& allPassed) {
    // --- The trade book: what a commodity terminal's request
    //     says, which requests the shop refused, and where each was made.
    //     The lines are the game's own, their ids made up. ---
    {
        using SCMiner::Trade;
        using SCMiner::TradeBook;
        const std::string sale =
            "<2026-09-28T11:37:34.512Z> [Notice] <CEntityComponentCommodityUIProvider::SendCommoditySellRequest> Sending "
            "SShopCommoditySellRequest - playerId[1234567890123] shopId[9876543210987] "
            "shopName[SCShop_Trdpst_Warehouse_OTLW_Int_A] kioskId[5555555555555] amount[1021440.000000] "
            "resourceGUID[ca524406-0e3e-4d5e-baad-8a6c7b42054b] autoLoading[0] quantity[64] "
            "transactionMode[ResourceContainer] Cargo Box Data:  [boxSize[2] | unitAmount[32]] "
            "[Team_CoreGameplayFeatures][Shops][UI]";
        const std::string purchase =
            "<2026-09-28T11:30:00.101Z> [Notice] <CEntityComponentCommodityUIProvider::SendCommodityBuyRequest> Sending "
            "SShopCommodityBuyRequest - playerId[1234567890123] shopId[9876543210987] "
            "shopName[SCShop_ht_delta_shubin_m_store] kioskId[5555555555555] price[1377500.000000] "
            "shopPricePerCentiSCU[275.500000] resourceGUID[21825507-7923-4683-9bf3-9cfe316940e3] autoLoading[0] "
            "quantity[5000.000000 cSCU] Cargo Box Data: boxSize[1.000000] | unitAmount[50] "
            "[Team_CoreGameplayFeatures][Shops][UI]";
        Trade sold, bought, none;
        const bool parsed =
            TradeBook::parseRequest(sale, sold) && sold.sold && sold.stamp == "2026-09-28T11:37:34.512" &&
            sold.resource == "ca524406-0e3e-4d5e-baad-8a6c7b42054b" && sold.scu == 64.0 && sold.total == 1021440.0 &&
            sold.shop == "SCShop_Trdpst_Warehouse_OTLW_Int_A" && std::abs(sold.perScu() - 15960.0) < 0.01 &&
            TradeBook::parseRequest(purchase, bought) && !bought.sold && bought.scu == 50.0 && bought.total == 1377500.0 &&
            std::abs(bought.perScu() - 27550.0) < 0.01 && std::string(TradeBook::nameOf(sold.resource)) == "Elespo" &&
            std::string(TradeBook::nameOf(bought.resource)) == "Gold" &&
            !TradeBook::parseRequest("<2026-09-28T11:37:34.512Z> [Notice] <CreateCommodityInfo> Shopping Kiosk Context", none);
        allPassed &= check(parsed, "a sale's request says what, how much in SCU and for how much; a purchase's counts "
                                   "in hundredths of an SCU, and its price is not its price per one");

        auto refusal = [](const char* stamp, const char* type) {
            return std::string("<") + stamp +
                   "Z> [Error] <CEntityComponentCommodityUIProvider::RmToken_CommodityTransactionResponse> Commodity "
                   "Transaction Response Error - playerId[1234567890123] result[InvalidQuantityError] type[" + type +
                   "] [Team_CoreGameplayFeatures][Shops]";
        };
        std::string again = sale;
        again.replace(again.find("11:37:34.512"), 12, "11:38:00.000");
        TradeBook book;
        book.line(purchase, "Shubin Mining Facility SMO-18");
        book.line(sale, "Levski");
        book.line(refusal("2026-09-28T11:37:34.900", "Selling"), "Levski");   // the sale above: refused
        book.line(refusal("2026-09-28T11:37:36.000", "Buying"), "Levski");    // no purchase a moment before it
        book.line(again, "Levski");
        book.line(again, "");                                                  // the same line read again
        const std::vector<Trade> all = book.trades();
        const bool booked = all.size() == 3 && !all[0].sold && !all[0].refused &&
                            all[0].place == "Shubin Mining Facility SMO-18" && all[1].sold && all[1].refused &&
                            all[2].sold && !all[2].refused && all[2].place == "Levski";
        allPassed &= check(booked, "a request counts until the shop's error follows it within moments; a line read "
                                   "twice is one trade, and keeps the place it was made at");

        // a log that is over, all at once: where the trade was made is what
        // the lines before it said of the ship's place
        const std::string log =
            "<2026-09-11T10:27:45.903Z> Loading screen for Nyx : SC_Frontend closed after 44.25 seconds\n"
            "<2026-09-11T10:31:49.569Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
            "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Levski "
            "for route to destination rs_ext_nyx-pyro_jp1 [Team_CGP4][QuantumTravel]\r\n" +
            sale + "\n";
        TradeBook history;
        const bool has = TradeBook::hasRequest(log) && !TradeBook::hasRequest("<2026-09-11T10:27:45.903Z> Loading screen");
        history.replay(log);
        history.replay(log);
        const std::vector<Trade> seen = history.trades();
        allPassed &= check(has && seen.size() == 1 && seen[0].place == "Levski" && seen[0].scu == 64.0,
                           "a finished log's trades are read with the place its own lines put the ship at (got " +
                               std::string(seen.empty() ? "nothing" : seen[0].place) + ")");

        // a login inside Levski: the log has the system alone. The cargo
        // office's name says Levski, the Shubin store's says no place - and
        // the same of a deal trades.txt has with the system
        const std::string WAREHOUSE = "SCShop_Trdpst_Warehouse_OTLW_Int_A";
        const std::string OFFICE = "SCShop_Levski_CargoOffice_Commodities";
        std::string atOffice = sale;
        atOffice.replace(atOffice.find(WAREHOUSE), WAREHOUSE.size(), OFFICE);
        TradeBook byShop, keptByShop;
        byShop.line(purchase, "Nyx");
        byShop.line(atOffice, "Nyx");
        const std::vector<Trade> placed = byShop.trades();
        const TempFolder shopFolder("trades_shop_place");
        const std::filesystem::path shopFile = shopFolder.made() / TradeBook::FILE_NAME;
        writeFile(shopFile, "2026-09-28T11:37:34.512\tS\tca524406-0e3e-4d5e-baad-8a6c7b42054b\t64.00\t1021440\t" +
                                OFFICE + "\tNyx\t0\n");
        keptByShop.load(shopFile);
        allPassed &= check(placed.size() == 2 && placed[0].place == "Nyx" && placed[1].place == "Levski" &&
                               keptByShop.count() == 1 && keptByShop.trades()[0].place == "Levski",
                           "a deal is made where its shop stands when the shop's name says it, though the log had the "
                           "player's system alone - in trades.txt too");

        // auto-loading: off the request, and kept with it. A trades.txt from
        // before 3.2 does not say it: the line does, read again
        std::string loading = purchase;
        loading.replace(loading.find("autoLoading[0]"), 14, "autoLoading[1]");
        const TempFolder folder("trades_autoloading");
        const std::filesystem::path file = folder.made() / TradeBook::FILE_NAME;
        writeFile(file, "2026-09-28T11:30:00.101\tB\t21825507-7923-4683-9bf3-9cfe316940e3\t50.00\t1377500\t"
                        "SCShop_ht_delta_shubin_m_store\tLevski\t0\n");
        TradeBook older, kept;
        older.load(file);
        const bool notSaid = older.count() == 1 && !older.trades()[0].loaded;
        const bool said = older.line(loading, "Levski") && older.trades()[0].loaded && !older.line(loading, "Levski");
        const bool saved = older.save();
        kept.load(file);
        allPassed &= check(!bought.loaded && notSaid && said && saved && kept.count() == 1 && kept.trades()[0].loaded,
                           "a deal the terminal loads into the ship is known for one, in trades.txt too - and one kept "
                           "there before that was, once its line is read again");
    }
}

void checkUexPrices(bool& allPassed) {
    // --- UEX's prices: the JSON reader, and the five places that
    //     pay most for a refined ore - terminals that are full, prices nobody
    //     has seen for a month and terminals that pay nothing left out ---
    {
        using SCMiner::JsonValue;
        using SCMiner::UexOffer;
        using SCMiner::UexPrices;
        JsonValue v;
        std::string why;
        const std::string text =
            " {\"a\": [1, -2.5e2, true, null], \"b\": \"x\\u00e9\\\"\\n\\ud83d\\ude00\", \"c\": {}} ";
        const JsonValue* a = SCMiner::parseJson(text, v, why) ? v.find("a") : nullptr;
        const bool reads = a && a->items.size() == 4 && a->items[0].number == 1.0 && a->items[1].number == -250.0 &&
                           a->items[2].boolean && a->items[3].kind == JsonValue::Kind::Null &&
                           v.textOr("b") == "x\xC3\xA9\"\n\xF0\x9F\x98\x80" && v.numberOr("missing", 7) == 7 &&
                           v.find("c") && v.find("c")->kind == JsonValue::Kind::Object;
        JsonValue bad;
        std::string badWhy;
        const bool refuses = !SCMiner::parseJson("{\"a\": 1,}", bad, badWhy) &&
                             !SCMiner::parseJson("[1] 2", bad, badWhy) &&
                             !SCMiner::parseJson(std::string(100, '['), bad, badWhy) &&
                             !SCMiner::parseJson("\"never closed", bad, badWhy) && !SCMiner::parseJson("", bad, badWhy);
        allPassed &= check(reads && refuses, "the JSON reader takes what UEX sends - escapes, a \\u pair as one "
                                             "character, exponents - and refuses what is broken or nested past reason");

        const long long now = 1791300000;   // a fixed now, about 2026-10-06
        auto terminal = [](int id, const char* system, const char* planet, const char* moon, const char* orbit,
                           const char* station) {
            auto text = [](const char* s) { return s ? "\"" + std::string(s) + "\"" : std::string("null"); };
            return "{\"id\":" + std::to_string(id) + ",\"star_system_name\":" + text(system) +
                   ",\"planet_name\":" + text(planet) + ",\"moon_name\":" + text(moon) + ",\"orbit_name\":" +
                   text(orbit) + ",\"space_station_name\":" + text(station) + "}";
        };
        const std::string terminals =
            "{\"status\":\"ok\",\"data\":[" + terminal(90, "Stanton", "Crusader", nullptr, "Crusader", nullptr) + "," +
            terminal(507, "Pyro", "Pyro V", "Ignis", "Pyro V", nullptr) + "," +
            terminal(742, "Pyro", nullptr, nullptr, "Nyx Gateway (Pyro system)", "Nyx Gateway (Pyro)") + "," +
            terminal(778, "Nyx", nullptr, nullptr, "Delamar", nullptr) + "]}";
        std::string rows;
        auto price = [&](int id, const char* name, const char* commodity, double sell, int status, double days) {
            if (!rows.empty()) rows += ",";
            rows += "{\"id_terminal\":" + std::to_string(id) + ",\"terminal_name\":\"" + name +
                    "\",\"commodity_name\":\"" + commodity + "\",\"price_sell\":" + std::to_string(sell) +
                    ",\"status_sell\":" + std::to_string(status) +
                    ",\"date_modified\":" + std::to_string(now - (long long)(days * 86400)) + "}";
        };
        price(90, "TDD Orison", "Quantainium", 170000, 1, 3.7);
        price(507, "Ashland", "Quantainium", 160000, 1, 4.5);
        price(742, "Nyx Gateway (Pyro)", "Quantainium", 180000, 7, 1);   // full: buys nothing now
        price(778, "Levski", "Quantainium", 190000, 1, 40);              // a month and more old
        price(778, "Levski", "Quantainium", 0, 1, 1);                    // pays nothing
        price(90, "TDD Orison", "Quantainium (Raw)", 50000, 1, 1);       // the ore, not refined
        price(742, "Nyx Gateway (Pyro)", "Aluminum", 4500, 2, 1);
        price(778, "Levski", "Lindinium", 51000, 1, 2);
        for (int i = 0; i < 7; i++) price(90 + i, "Terminal", "Gold", 25000 + 1000 * (i / 2), 1, 7 - i);
        price(507, "Ashland", "Laranite", 9100, 5, 1);                   // stock high: nearly full
        price(778, "Levski", "Pressurized Ice", 4600, 1, 1);             // what ice is sold as
        // ...and what terminals ask for it: the cheapest one that has any
        auto asks = [&](int id, const char* name, const char* commodity, double buy, int status, double days) {
            rows += ",{\"id_terminal\":" + std::to_string(id) + ",\"terminal_name\":\"" + name +
                    "\",\"commodity_name\":\"" + commodity + "\",\"price_sell\":0,\"price_buy\":" + std::to_string(buy) +
                    ",\"status_buy\":" + std::to_string(status) +
                    ",\"date_modified\":" + std::to_string(now - (long long)(days * 86400)) + "}";
        };
        asks(90, "TDD Orison", "Gold", 27550, 3, 1);
        asks(507, "Ashland", "Gold", 24000, 1, 1);                       // out of stock: no offer
        asks(778, "Levski", "Gold", 26000, 4, 2);
        const std::string list = "{\"status\":\"ok\",\"data\":[" + rows + "]}";
        UexPrices prices;
        const bool read = prices.read(list, terminals, now, why);
        const auto& q = prices.offersFor("Quantainium");
        const auto& al = prices.offersFor("Aluminium");
        const auto& lin = prices.offersFor("Lindinium");
        const auto& gold = prices.offersFor("Gold");
        const std::string dot = "  \xC2\xB7  ";
        bool goldOrdered = gold.size() == 5;
        for (size_t i = 1; goldOrdered && i < gold.size(); i++) {
            goldOrdered = gold[i - 1].price > gold[i].price ||
                          (gold[i - 1].price == gold[i].price && gold[i - 1].reported > gold[i].reported);
        }
        const bool offers = read && q.size() == 2 && q[0].terminal == "TDD Orison" && q[0].price == 170000 &&
                            q[0].place == "Stanton" + dot + "Crusader" && q[1].place == "Pyro" + dot + "Ignis" &&
                            al.size() == 1 && al[0].place == "Pyro" && lin.size() == 1 &&
                            lin[0].place == "Nyx" + dot + "Delamar" && goldOrdered && gold[0].price == 28000 &&
                            prices.bestPrice("Ice") == 4600 && prices.bestPrice("Tin") == 0 &&
                            prices.mostValuable({"Gold", "Aluminium", "Quantainium", "Ice"}) == "Quantainium" &&
                            prices.mostValuable({"Tin"}).empty();
        // the best in a system (any case), the cheapest seller, the stock
        const UexOffer* pyro = prices.bestIn("Quantainium", "PYRO");
        const UexOffer* cheapest = prices.cheapestBuy("Gold");
        const auto& laranite = prices.offersFor("Laranite");
        const bool around = pyro && pyro->terminal == "Ashland" && pyro->price == 160000 &&
                            !prices.bestIn("Quantainium", "Nyx") && cheapest && cheapest->terminal == "Levski" &&
                            cheapest->price == 26000 && !laranite.empty() && laranite[0].nearlyFull() &&
                            !q[0].nearlyFull();
        allPassed &= check(around, "UEX's best buyer in the player's own system, the cheapest terminal selling it "
                                   "(one out of stock left out), and a terminal nearly full said so");
        UexPrices refused;
        std::string refusedWhy;
        const bool says = !refused.read("{\"status\":\"error\",\"message\":\"x\"}", "", now, refusedWhy) &&
                          !refusedWhy.empty() && !refused.read("<html>", "", now, refusedWhy) && refused.empty();
        allPassed &= check(offers && says,
                           "UEX's best five for a refined ore, best first and the newer report first of two alike; "
                           "full terminals, month-old prices, nought and the raw ore left out; a gateway goes by its "
                           "system, Levski by Delamar; Aluminium is UEX's Aluminum, ice its Pressurized Ice (got " +
                               std::to_string(q.size()) + " for Quantainium" + (why.empty() ? "" : ", " + why) + ")");

        // ---- the whole list, for the plugins: every line both ways, with
        // the stock and the box sizes; month-old and priceless lines out ----
        std::string full = rows;
        full += ",{\"id_terminal\":507,\"terminal_name\":\"Ashland\",\"commodity_name\":\"Agricium\",\"price_buy\":2400,"
                "\"price_sell\":2650,\"scu_buy\":312,\"status_buy\":4,\"scu_sell_stock\":20,\"scu_sell\":140,"
                "\"status_sell\":2,"
                "\"container_sizes\":\"1,2,4,8,16\",\"date_modified\":" + std::to_string(now - 3600) + "}";
        UexPrices all;
        std::string allWhy;
        const bool allRead = all.read("{\"status\":\"ok\",\"data\":[" + full + "]}", terminals, now, allWhy);
        const SCMiner::UexCommodityLine* agri = nullptr;
        size_t levski = 0;
        for (const SCMiner::UexCommodityLine& r : all.rows()) {
            if (r.commodity == "Agricium") agri = &r;
            if (r.terminal == "Levski") levski++;
        }
        const bool rowsKept = allRead && all.rows().size() == 19 && agri && agri->buy == 2400 && agri->sell == 2650 &&
                              agri->scuBuy == 312 && agri->stockBuy == 4 && agri->scuSellStock == 20 &&
                              agri->scuSell == 140 &&
                              agri->stockSell == 2 && agri->boxes == std::vector<int>{1, 2, 4, 8, 16} &&
                              agri->system == "Pyro" && agri->place == "Pyro" + dot + "Ignis" &&
                              agri->reported == now - 3600 && levski == 3;
        // ...and UEX's vehicles: the hold and the box sizes
        std::vector<SCMiner::UexVehicle> vehicles;
        std::string vehiclesWhy;
        const bool vehiclesRead = SCMiner::readUexVehicles(
            "{\"status\":\"ok\",\"data\":[{\"name\":\"Freelancer MAX\",\"name_full\":\"MISC Freelancer MAX\",\"scu\":120,"
            "\"container_sizes\":\"1,2,4,8,16,24,32\"},{\"name\":\"Prospector\",\"name_full\":\"MISC Prospector\","
            "\"scu\":0,\"container_sizes\":null},{\"name\":\"\",\"scu\":5}]}",
            vehicles, vehiclesWhy);
        std::vector<SCMiner::UexVehicle> none;
        const bool vehiclesOk = vehiclesRead && vehicles.size() == 2 && vehicles[0].fullName == "MISC Freelancer MAX" &&
                                vehicles[0].scu == 120 && vehicles[0].boxes.size() == 7 && vehicles[0].boxes.back() == 32 &&
                                vehicles[1].scu == 0 && vehicles[1].boxes.empty() &&
                                !SCMiner::readUexVehicles("{\"status\":\"error\"}", none, vehiclesWhy) && !vehiclesWhy.empty();
        // ...the illegal goods, by UEX's commodity list: by its id, else by
        // the name; a flag 0/1 or true/false; without the list none is
        UexPrices marked, unmarked;
        std::string markedWhy;
        const std::string flagged =
            "{\"status\":\"ok\",\"data\":[{\"id_terminal\":507,\"terminal_name\":\"Ashland\",\"id_commodity\":4,"
            "\"commodity_name\":\"Altruciatoxin\",\"price_buy\":3900,\"status_buy\":4,\"date_modified\":" +
            std::to_string(now - 3600) +
            "},{\"id_terminal\":507,\"terminal_name\":\"Ashland\",\"commodity_name\":\"Neon\",\"price_sell\":9000,"
            "\"status_sell\":2,\"date_modified\":" + std::to_string(now - 3600) +
            "},{\"id_terminal\":507,\"terminal_name\":\"Ashland\",\"id_commodity\":9,\"commodity_name\":\"Agricium\","
            "\"price_sell\":2650,\"status_sell\":2,\"date_modified\":" + std::to_string(now - 3600) + "}]}";
        const std::string commodities =
            "{\"status\":\"ok\",\"data\":[{\"id\":4,\"name\":\"Altruciatoxin (old name)\",\"is_illegal\":1},"
            "{\"id\":52,\"name\":\"Neon\",\"is_illegal\":true},{\"id\":9,\"name\":\"Agricium\",\"is_illegal\":0}]}";
        const bool markedRead = marked.read(flagged, terminals, now, markedWhy, commodities) &&
                                unmarked.read(flagged, terminals, now, markedWhy);
        std::string illegalOnes, unmarkedOnes;
        for (const SCMiner::UexCommodityLine& r : marked.rows()) illegalOnes += r.illegal ? r.commodity + "|" : "";
        for (const SCMiner::UexCommodityLine& r : unmarked.rows()) unmarkedOnes += r.illegal ? r.commodity + "|" : "";
        allPassed &= check(markedRead && marked.rows().size() == 3 && illegalOnes == "Altruciatoxin|Neon|" &&
                               unmarkedOnes.empty(),
                           "UEX's illegal goods marked on the price lines by its commodity list - by UEX's id, else "
                           "the name -, none without the list (got " + illegalOnes + ")");
        allPassed &= check(rowsKept && vehiclesOk, "UEX's whole price list kept for the plugins - each line both ways, "
                                                   "its stock, what it still buys and box sizes, month-old and priceless "
                                                   "lines out - and its "
                                                   "vehicles' holds and box sizes");
    }
}

void checkShopSearch(bool& allPassed) {
    // --- The Shops page's catalogue (ShopSearch.h), from UEX's lists of 25
    //     December 2026 cut down (tests/shops): items and ships joined to
    //     their terminals, Bedrock's blueprints, search, segments, order ---
    using SCMiner::ShopCatalogue;
    using SCMiner::ShopEntry;
    using SCMiner::ShopInOrder;
    using SCMiner::ShopSegment;
    const auto recorded = [](const char* name) {
        const unsigned char* bytes = nullptr;
        size_t size = 0;
        return SCMiner::embeddedResource(name, &bytes, &size) ? std::string((const char*)bytes, size) : std::string();
    };
    const ShopCatalogue::Lists lists{recorded("SELFTEST_SHOPS_ITEMS"), recorded("SELFTEST_SHOPS_CATEGORIES"),
                                     recorded("SELFTEST_SHOPS_TERMINALS"), recorded("SELFTEST_SHOPS_SHIP_PRICES"),
                                     recorded("SELFTEST_SHOPS_VEHICLES")};
    ShopCatalogue catalogue;
    std::string why;
    const bool read = catalogue.read(lists, why);
    const auto listed = [](const ShopCatalogue& from, const std::string& typed, ShopSegment segment) {
        std::string out;
        for (const ShopEntry* e : SCMiner::shopSearch(from, typed, segment)) out += (out.empty() ? "" : " | ") + e->name;
        return out;
    };
    // the one entry a search names; an empty one where it names none or several
    const auto entry = [&](const std::string& typed) {
        const auto found = SCMiner::shopSearch(catalogue, typed, ShopSegment::All);
        return found.size() == 1 ? *found[0] : ShopEntry{};
    };
    // ...and the first listed of one that names several
    const auto first = [&](const std::string& typed) {
        const auto found = SCMiner::shopSearch(catalogue, typed, ShopSegment::All);
        return found.empty() ? ShopEntry{} : *found[0];
    };
    const auto fromCheckmate = [](const ShopEntry& e) {
        return SCMiner::onePerPlace(SCMiner::nearestFirst(e.offers, "Pyro", "Checkmate"));
    };
    const auto way = [](const ShopInOrder& s) { return s.offer.where + " " + SCMiner::gigametres(s.metres); };

    const ShopEntry magazine = entry("p4-ar magazine");
    const ShopEntry rifle = first("p4-ar rifle");
    bool joined = read && rifle.name == "P4-AR Rifle" && rifle.category == "Personal Weapons" &&
                  rifle.offers.size() == 16;
    for (const SCMiner::ShopOffer& o : rifle.offers) joined = joined && o.located && !o.system.empty();
    allPassed &= check(joined, "Shops: a price row names its terminal by id, and the terminal list gives its system "
                               "and place - all 16 shops of the P4-AR Rifle placed (" +
                                   std::to_string(rifle.offers.size()) + (why.empty() ? "" : ", " + why) + ")");
    const auto nearby = fromCheckmate(rifle);
    allPassed &= check(nearby.size() == 16 && way(nearby[0]) == "Checkmate Station 0.0 Gm" &&
                           way(nearby[1]) == "Patch City 10.1 Gm",
                       "Shops: from Checkmate the P4-AR Rifle's 16 places come nearest first, Checkmate Station "
                       "0.0 Gm and Patch City 10.1 Gm (got " +
                           std::to_string(nearby.size()) + (nearby.size() > 1 ? ", " + way(nearby[0]) + ", " + way(nearby[1]) : "") +
                           ")");

    // one item at one terminal twice, the newer report first and last
    ShopCatalogue::Lists twice = lists;
    const auto row = [](const char* item, int price, int modified, int category = 18) {
        return std::string("{\"item_name\":\"") + item + "\",\"id_category\":" + std::to_string(category) +
               ",\"id_terminal\":1,\"price_buy\":" + std::to_string(price) +
               ",\"date_modified\":" + std::to_string(modified) + ",\"terminal_name\":\"T\"}";
    };
    twice.items = "{\"status\":\"ok\",\"data\":[" + row("Older first", 90, 1) + "," + row("Older first", 100, 2) + "," +
                  row("Older last", 100, 2) + "," + row("Older last", 90, 1) + "]}";
    ShopCatalogue newer;
    std::string newerWhy;
    std::string prices;
    if (newer.read(twice, newerWhy)) {
        for (const ShopEntry* e : SCMiner::shopSearch(newer, "older", ShopSegment::All)) {
            for (const SCMiner::ShopOffer& o : e->offers) prices += std::to_string((int)o.price) + " ";
        }
    }
    allPassed &= check(prices == "100 100 ", "Shops: of one item at one terminal twice the newer report counts "
                                             "(got " + prices + newerWhy + ")");

    const std::string words = listed(catalogue, "  RIFLE p4 warHAWK ", ShopSegment::All);
    allPassed &= check(words == "P4-AR \"Warhawk\" Rifle" && listed(catalogue, "p4-ar zzz", ShopSegment::All).empty() &&
                           SCMiner::shopSearch(catalogue, "", ShopSegment::All).size() == catalogue.entries().size(),
                       "Shops: every word typed is looked for in the name, in any case; nothing typed leaves all (got " +
                           words + ")");

    const std::string order = listed(catalogue, "p4-ar", ShopSegment::All);
    allPassed &= check(order ==
                           "P4-AR Rifle | P4-AR \"Warhawk\" Rifle | P4-AR \"Boneyard\" Rifle | P4-AR Magazine (40 Cap) | "
                           "P4-AR \"Nightstalker\" Rifle | P4-AR \"Desert Shadow\" Rifle | P4-AR \"Blacklist\" Rifle | "
                           "P4-AR \"SecondWind\" Rifle",
                       "Shops: what a shop sells comes first, then the shorter name (got " + order + ")");

    const std::string ships = listed(catalogue, "golem", ShopSegment::Ships);
    const std::string ownGolem = listed(catalogue, "golem", ShopSegment::ShipParts);
    allPassed &= check(ships == "Drake Golem | Drake Golem Ox" && ownGolem == "GOLEM MC-4 Ore Pod" &&
                           listed(catalogue, "golem", ShopSegment::Personal).empty() &&
                           listed(catalogue, "p4-ar", ShopSegment::Personal) == order &&
                           listed(catalogue, "p4-ar", ShopSegment::ShipParts).empty(),
                       "Shops: Ships holds UEX's ships, Personal the rest that is no ship part (got " + ships + " / " +
                           ownGolem + ")");
    // UEX's category section decides, of a sold item and of a blueprint alike
    const std::string sold = listed(catalogue, "akura", ShopSegment::ShipParts);
    const std::string livery = listed(catalogue, "arrow light green", ShopSegment::ShipParts);
    const std::string made = listed(catalogue, "absolutezero", ShopSegment::ShipParts);
    allPassed &= check(sold == "5CA 'Akura'" && !livery.empty() && made == "AbsoluteZero",
                       "Shops: Ship parts holds UEX's vehicle sections and the blueprints filed under them (got " +
                           sold + " / " + livery + " / " + made + ")");

    const ShopEntry pod = entry("golem mc-4");
    const ShopEntry blacklist = entry("p4 blacklist");
    // the entry's blueprint is the one of its name, in any case
    const auto ownBlueprint = [](const ShopEntry& e) {
        return e.blueprint >= 0 && SCMiner::TextTools::sameAscii(SCMiner::CRAFT_BLUEPRINTS[e.blueprint].name, e.name);
    };
    allPassed &= check(pod.offers.empty() && ownBlueprint(pod) && pod.category == "Container" &&
                           blacklist.offers.empty() && ownBlueprint(blacklist) &&
                           blacklist.category == "Personal Weapons",
                       "Shops: a blueprint no shop sells is a craftable-only entry under UEX's category of its type "
                       "(got " + pod.category + " / " + blacklist.category + ")");

    // where an entry is filed, and under which of the two lists
    const auto filed = [](const ShopCatalogue& from, const std::string& typed) {
        const auto found = SCMiner::shopSearch(from, typed, ShopSegment::All);
        if (found.empty()) return std::string("none");
        return found[0]->category + (found[0]->segment == ShopSegment::Personal ? ", Personal" : ", Ship parts");
    };
    // a gadget and a laser head sold, both of UEX's Utility section; one of each made only
    ShopCatalogue::Lists gear = lists;
    gear.items = "{\"status\":\"ok\",\"data\":[" + row("BoreMax", 90, 1, 28) + "," +
                 row("Arbor MH1 Mining Laser", 90, 1, 29) + "]}";
    ShopCatalogue mining;
    std::string miningWhy;
    mining.read(gear, miningWhy);
    const std::string gadgets = filed(mining, "boremax") + " / " + filed(mining, "sabir");
    const std::string heads = filed(mining, "arbor mh1") + " / " + filed(mining, "arbor mh2");
    allPassed &= check(gadgets == "Gadgets, Personal / Gadgets, Personal" &&
                           heads == "Mining Laser Heads, Ship parts / Mining Laser Heads, Ship parts",
                       "Shops: the mining gadgets UEX files under Utility are Personal, sold or made (got " + gadgets +
                           " / " + heads + ")");

    std::set<std::string> uexNames, unfiled;
    SCMiner::JsonValue categories;
    std::string categoriesWhy;
    if (SCMiner::parseJson(lists.categories, categories, categoriesWhy)) {
        if (const SCMiner::JsonValue* data = SCMiner::uexRows(categories, categoriesWhy)) {
            for (const SCMiner::JsonValue& c : data->items) uexNames.insert(c.textOr("name"));
        }
    }
    for (const ShopEntry& e : catalogue.entries()) {
        if (e.offers.empty() && !uexNames.count(e.category)) unfiled.insert(e.category);
    }
    ShopCatalogue::Lists noCategories = lists;
    noCategories.categories = "{\"status\":\"ok\",\"data\":[]}";
    ShopCatalogue bare;
    std::string bareWhy;
    bare.read(noCategories, bareWhy);
    const std::string own = filed(bare, "golem mc-4");
    allPassed &= check(!uexNames.empty() && unfiled.empty() && own == "Container, Personal",
                       "Shops: every blueprint type has a UEX category; one without keeps its own name, under Personal "
                       "(got " + (unfiled.empty() ? std::string("all filed") : *unfiled.begin()) + " / " + own + ")");
    allPassed &= check(magazine.name == "P4-AR Magazine (40 Cap)" && ownBlueprint(magazine) && !magazine.offers.empty(),
                       "Shops: the blueprint of a sold item is found without regard to case, and it is listed once");

    const ShopEntry golem = first("drake golem");
    const auto yards = fromCheckmate(golem);
    allPassed &= check(golem.name == "Drake Golem" && golem.category.empty() && golem.segment == ShopSegment::Ships &&
                           yards.size() == 5 && way(yards[0]) == "Checkmate Station 0.0 Gm" &&
                           yards[0].offer.price == 1005480 && yards[4].offer.where == "Levski" &&
                           yards[4].offer.price == 1111320,
                       "Shops: a ship goes by its full name, with every shop that sells it at that shop's price (got " +
                           golem.name + ", " + std::to_string(yards.size()) + " places)");
    ShopCatalogue::Lists noVehicles = lists;
    noVehicles.vehicles.clear();
    ShopCatalogue shortNames;
    std::string shortWhy;
    const bool shortRead = shortNames.read(noVehicles, shortWhy);
    const std::string shortGolem = listed(shortNames, "golem", ShopSegment::Ships);
    ShopCatalogue::Lists refused = lists;
    refused.items = "{\"status\":\"error\"}";
    std::string refusedWhy;
    const bool refusedRead = ShopCatalogue().read(refused, refusedWhy);
    allPassed &= check(shortRead && shortGolem == "Golem | Golem Ox" && !refusedRead && !refusedWhy.empty(),
                       "Shops: without the vehicle list ships go by the price list's names; a list UEX refused is "
                       "no catalogue (got " + shortGolem + " / " + refusedWhy + ")");

    // The lists as the app keeps them in uex\, read without asking UEX: a
    // day old at the start, and again while young
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        const TempFolder temp("shop_lists");
        const fs::path& folder = temp.made();
        const std::pair<const char*, const std::string*> kept[] = {
            {"items_prices_all.json", &lists.items},
            {"categories.json", &lists.categories},
            {"terminals.json", &lists.terminals},
            {"vehicles_purchases_prices.json", &lists.shipPrices},
            {"vehicles.json", &lists.vehicles}};
        bool written = true;
        for (const auto& [file, text] : kept) {
            writeFile(folder / file, *text);
            written = written && !text->empty() && fs::file_size(folder / file, ec) == text->size();
        }
        const auto entries = [](const SCMiner::Application::ShopListsOutcome& o) {
            return o.catalogue ? o.catalogue->entries().size() : 0;
        };
        SCMiner::Application::ShopListsOutcome old, young, noNames, noItems;
        // (only once all are there and young or unasked: a list missing would be asked for)
        if (written) {
            young = SCMiner::Application::loadShopLists(folder);
            for (const auto& [file, text] : kept) {
                fs::last_write_time(folder / file, fs::file_time_type::clock::now() - std::chrono::hours(25 * 7), ec);
            }
            old = SCMiner::Application::loadShopLists(folder, true);
            fs::remove(folder / "vehicles.json", ec);
            noNames = SCMiner::Application::loadShopLists(folder, true);
            fs::remove(folder / "items_prices_all.json", ec);
            noItems = SCMiner::Application::loadShopLists(folder, true);
        }
        const size_t all = catalogue.entries().size();
        allPassed &= check(!young.keptOnly && entries(young) == all && young.note.empty() && old.keptOnly &&
                               entries(old) == all && old.note.empty() && entries(noNames) == all && noItems.keptOnly &&
                               !noItems.catalogue,
                           "Shops: the lists kept in uex\\ are read without asking UEX while young, and at the start "
                           "whatever their age; without the vehicle list still, without the price list not (" +
                               std::to_string(entries(young)) + ", " + std::to_string(entries(old)) + ", " +
                               std::to_string(entries(noNames)) + " of " + std::to_string(all) + ")");
    }

    using std::chrono::minutes;
    const minutes retry(10), halfDay(12 * 60);
    const auto due = [&](bool opened, bool asked, bool failed, minutes since) {
        return SCMiner::shopListsDue(opened, asked, failed, since, retry);
    };
    allPassed &= check(!due(false, false, false, minutes(0)) && !due(false, true, false, halfDay) &&
                           due(true, false, false, minutes(0)) && !due(true, true, false, halfDay - minutes(1)) &&
                           due(true, true, false, halfDay) && !due(true, true, true, retry - minutes(1)) &&
                           due(true, true, true, retry),
                       "Shops: UEX's big lists are asked for only once the page has been opened, then every 12 h, "
                       "after a failure after the retry time");
}

void checkGearShops(bool& allPassed) {
    // --- The gear's shops: where places stand (NavPlaces, out of the game's
    //     containers), UEX's shops for the gadgets, laser heads and modules,
    //     and the order they are listed in - the player's system first,
    //     nearest first, the other systems through their gateways ---
    {
        using SCMiner::NavPoint;
        using SCMiner::ShopInOrder;
        using SCMiner::UexShops;
        auto at = [](const std::string& name, const std::string& system, NavPoint& p) {
            return SCMiner::navPoint(name, system, p);
        };
        auto gm = [](const NavPoint& a, const NavPoint& b) { return SCMiner::travelMetres(a, b) / 1e9; };
        auto tenths = [](double v) {
            char text[32];
            std::snprintf(text, sizeof(text), "%.2f", v);
            return std::string(text);
        };
        NavPoint hurston, arccorp, hurL1, arcL1, area18;
        const bool found = at("Hurston", "", hurston) && at("ArcCorp", "Stanton", arccorp) &&
                           at("HUR-L1 Green Glade Station", "", hurL1) && at("arc l1", "Stanton", arcL1) &&
                           at("Area 18", "", area18);
        const bool spaced = found && std::abs(gm(hurston, arccorp) - 22.88) < 0.01 &&
                         std::abs(gm(hurston, hurL1) - 1.29) < 0.01 && std::abs(gm(arccorp, arcL1) - 2.89) < 0.01 &&
                         gm(arccorp, area18) == 0.0;
        allPassed &= check(spaced, "places stand where the game's containers put them: Hurston to ArcCorp 22.88 Gm, "
                                "Hurston to HUR-L1 1.29, ArcCorp to ARC-L1 2.89, Area 18 on ArcCorp (got " +
                                    (found ? tenths(gm(hurston, arccorp)) + ", " + tenths(gm(hurston, hurL1)) + ", " +
                                                 tenths(gm(arccorp, arcL1))
                                           : std::string("a place not found")) +
                                    ")");

        // by the names the log, GamePlaces and UEX give them
        NavPoint p, q;
        const bool names =
            at("Pyro Gateway (Nyx)", "Stanton", p) && p.system == "Nyx" && !at("Stanton Gateway", "", p) &&
            at("Stanton Gateway", "Pyro", p) && p.system == "Pyro" && at("PYR2-L4", "", p) &&
            at("Checkmate Station", "Pyro", q) && p.x == q.x && p.y == q.y && at("Stanton-Pyro Jump Point", "", p) &&
            at("Pyro Gateway", "Stanton", q) && p.x == q.x && p.system == "Stanton" &&
            at("Nyx Gateway (Stanton system)", "", p) && at("Nyx Gateway", "Stanton", q) && p.x == q.x &&
            !at("Magnus Gateway", "Stanton", q) && !at("Castra Gateway", "Nyx", q) &&
            at("MicroTech", "Stanton", p) && at("Delamar", "Nyx", q) && !at("Aaron Halo", "Stanton", p) &&
            !at("Glaciem Ring", "Nyx", p) && !at("", "Stanton", p) && !at("Rustbucket", "Pyro", p) &&
            !at("HUR-L12", "Stanton", p) && !at("ARC-L1x", "Stanton", p);
        std::vector<SCMiner::GamePlace> logged;
        for (const char* name : {"Hurston", "Aberdeen", "Arial", "Ita", "Magda", "Crusader", "Cellin", "Daymar", "Yela",
                                 "ArcCorp", "Lyria", "Wala", "microTech", "Calliope", "Clio", "Euterpe", "Lorville",
                                 "Area18", "Orison", "New Babbage", "Everus Harbor", "Seraphim Station",
                                 "Port Tressler", "Baijini Point", "Grim HEX", "Yela Asteroid Belt", "Pyro I", "Monox",
                                 "Bloom", "Pyro IV", "Pyro V", "Ignis", "Vatra", "Adir", "Fairo", "Fuego", "Vuur",
                                 "Terminus", "Checkmate", "Ruin Station", "Orbituary", "Gaslight", "Patch City",
                                 "Rod's Fuel 'N Supplies", "Dudley & Daughters", "Starlight Service Station",
                                 "Megumi Refueling", "Endgame", "Shepherd's Rest", "Terminus Ring", "Levski",
                                 "Delamar", "People's Service Station Alpha", "PYR2 L4", "PYR6-L5",
                                 "MIC-L5 Modern Icarus Station"}) {
            logged.push_back(SCMiner::placeByLogName(name, ""));
        }
        for (const char* planet : {"HUR", "CRU", "ARC", "MIC"}) {
            for (int n = 1; n <= 5; n++) logged.push_back(SCMiner::placeByLogName(std::string(planet) + "-L" + std::to_string(n), ""));
        }
        for (const char* code : {"RR_JP_StantonPyro", "RR_JP_StantonMagnus", "RR_JP_StantonTerra", "RR_JP_PyroStanton",
                                 "RR_JP_PyroNyx", "RR_JP_NyxPyro", "RR_JP_NyxCastra", "RR_P2_L4", "RR_P6_LEO",
                                 "RR_HUR_LEO", "Nyx_Levski", "Stanton1_Lorville"}) {
            logged.push_back(SCMiner::placeByLocationCode(code, ""));
        }
        logged.push_back(SCMiner::placeByDestination("rs_ext_nyx-pyro_jp1", ""));
        logged.push_back(SCMiner::placeByDestination("levski_all-001", ""));
        std::string unplaced;
        for (const SCMiner::GamePlace& place : logged) {
            if (!place.known() || !at(place.name, place.system, p)) unplaced += (unplaced.empty() ? "" : ", ") + place.name;
        }
        allPassed &= check(names && unplaced.empty(),
                           "a place has its point by every name it goes by: a station by its Lagrange point, a gateway "
                           "by its system in brackets, the jump point it stands at or the log's code for it - by the "
                           "gateways' real names only -, Checkmate by PYR2 L4; a belt, a ring, a gateway of two "
                           "systems without one say none (" +
                               (unplaced.empty() ? std::string("every place the log names placed") : "unplaced: " + unplaced) + ")");

        // UEX's items_prices, as it sends them
        struct Row {
            const char* item;
            double price;
            const char* terminal;
            const char* system;
            const char* planet;
            const char* orbit;
            const char* station;
            const char* city;
            const char* outpost;
            long long modified;
        };
        auto answer = [](const std::vector<Row>& rows) {
            auto text = [](const char* s) {
                if (!s) return std::string("null");
                std::string out = "\"";
                for (const char* c = s; *c; c++) out += (*c == '"' ? std::string("\\\"") : std::string(1, *c));
                return out + "\"";
            };
            std::string json = "{\"status\":\"ok\",\"data\":[";
            for (size_t i = 0; i < rows.size(); i++) {
                const Row& r = rows[i];
                json += std::string(i ? "," : "") + "{\"id_category\":29,\"item_name\":" + text(r.item) +
                        ",\"price_buy\":" + std::to_string((long long)r.price) + ",\"terminal_name\":" + text(r.terminal) +
                        ",\"star_system_name\":" + text(r.system) + ",\"planet_name\":" + text(r.planet) +
                        ",\"orbit_name\":" + text(r.orbit) + ",\"moon_name\":null,\"space_station_name\":" +
                        text(r.station) + ",\"city_name\":" + text(r.city) + ",\"outpost_name\":" + text(r.outpost) +
                        ",\"date_modified\":" + std::to_string(r.modified) + ",\"game_version\":\"4.10.2\"}";
            }
            return json + "]}";
        };
        // every place UEX sold a laser head, a module or a gadget at (8 November 2026)
        const std::vector<Row> everywhere = {
            {"Head", 1, "Refinery Shop - Levski", "Nyx", nullptr, "Delamar", nullptr, "Levski", nullptr, 1},
            {"Head", 1, "Refinery Shop - Pyro Gateway (Nyx)", "Nyx", nullptr, "Pyro Gateway (Nyx system)", "Pyro Gateway (Nyx)", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Stanton Gateway (Nyx)", "Nyx", nullptr, "Stanton Gateway (Nyx system)", "Stanton Gateway (Nyx)", nullptr, nullptr, 1},
            {"Head", 1, "Tools & Supplies - Levski", "Nyx", nullptr, "Delamar", nullptr, "Levski", nullptr, 1},
            {"Head", 1, "Tools & Supplies - People's Service Station Alpha", "Nyx", nullptr, "People's Service Station Alpha", "People's Service Station Alpha", nullptr, nullptr, 1},
            {"Head", 1, "Tools & Supplies - People's Service Station Delta", "Nyx", nullptr, "People's Service Station Delta", "People's Service Station Delta", nullptr, nullptr, 1},
            {"Head", 1, "Tools & Supplies - People's Service Station Lambda", "Nyx", nullptr, "People's Service Station Lambda", "People's Service Station Lambda", nullptr, nullptr, 1},
            {"Head", 1, "Tools & Supplies - People's Service Station Theta", "Nyx", nullptr, "People's Service Station Theta", "People's Service Station Theta", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Checkmate", "Pyro", "Monox", "Monox Lagrange Point 4", "Checkmate Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Nyx Gateway (Pyro)", "Pyro", nullptr, "Nyx Gateway (Pyro system)", "Nyx Gateway (Pyro)", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Orbituary", "Pyro", "Bloom", "Bloom", "Orbituary", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Ruin Station", "Pyro", "Terminus", "Terminus", "Ruin Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Stanton Gateway (Pyro)", "Pyro", nullptr, "Stanton Gateway (Pyro system)", "Stanton Gateway (Pyro)", nullptr, nullptr, 1},
            {"Head", 1, "Shop Terminal - Bueno Ravine", "Pyro", "Bloom", "Bloom", nullptr, nullptr, "Bueno Ravine", 1},
            {"Head", 1, "Shop Terminal - Carver's Ridge", "Pyro", "Bloom", "Bloom", nullptr, nullptr, "Carver's Ridge", 1},
            {"Head", 1, "Shop Terminal - Ostler's Claim", "Pyro", "Monox", "Monox", nullptr, nullptr, "Ostler's Claim", 1},
            {"Head", 1, "Shop Terminal - Stag's Rut", "Pyro", "Pyro I", "Pyro I", nullptr, nullptr, "Stag's Rut", 1},
            {"Head", 1, "Shop Terminal - Yang's Place", "Pyro", "Monox", "Monox", nullptr, nullptr, "Yang's Place", 1},
            {"Head", 1, "Dumper's Depot - Area 18", "Stanton", "ArcCorp", "ArcCorp", nullptr, "Area 18", nullptr, 1},
            {"Head", 1, "Dumper's Depot - GrimHEX", "Stanton", "Crusader", "Crusader", "Green Imperial Housing Exchange", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - ARC-L1", "Stanton", "ArcCorp", "ArcCorp Lagrange Point 1", "ARC-L1 Wide Forest Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - ARC-L2", "Stanton", "ArcCorp", "ArcCorp Lagrange Point 2", "ARC-L2 Lively Pathway Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - ARC-L4", "Stanton", "ArcCorp", "ArcCorp Lagrange Point 4", "ARC-L4 Faint Glen Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - CRU-L1", "Stanton", "Crusader", "Crusader Lagrange Point 1", "CRU-L1 Ambitious Dream Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - HUR-L1", "Stanton", "Hurston", "Hurston Lagrange Point 1", "HUR-L1 Green Glade Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - HUR-L2", "Stanton", "Hurston", "Hurston Lagrange Point 2", "HUR-L2 Faithful Dream Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - MIC-L1", "Stanton", "MicroTech", "microTech Lagrange Point 1", "MIC-L1 Shallow Frontier Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - MIC-L2", "Stanton", "MicroTech", "microTech Lagrange Point 2", "MIC-L2 Long Forest Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - MIC-L5", "Stanton", "MicroTech", "microTech Lagrange Point 5", "MIC-L5 Modern Icarus Station", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Nyx Gateway (Stanton)", "Stanton", nullptr, "Nyx Gateway (Stanton system)", "Nyx Gateway (Stanton)", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Pyro Gateway (Stanton)", "Stanton", nullptr, "Pyro Gateway (Stanton system)", "Pyro Gateway (Stanton)", nullptr, nullptr, 1},
            {"Head", 1, "Refinery Shop - Terra Gateway (Stanton)", "Stanton", nullptr, "Terra Gateway (Stanton system)", "Terra Gateway (Stanton)", nullptr, nullptr, 1},
            {"Head", 1, "Shubin Interstellar - Commons - New Babbage", "Stanton", "MicroTech", "MicroTech", nullptr, "New Babbage", nullptr, 1},
            {"Head", 1, "Tammany and Sons - Metro Center - Lorville", "Stanton", "Hurston", "Hurston", nullptr, "Lorville", nullptr, 1},
        };
        UexShops all;
        std::string why;
        const bool readAll = all.read(answer(everywhere), why);
        std::string lost;
        for (const SCMiner::ShopOffer& o : all.offersFor("Head")) {
            if (!o.located) lost += (lost.empty() ? "" : ", ") + o.where;
        }
        const auto& heads = all.offersFor("Head");
        auto shopAt = [&](const std::string& where, const std::string& system) -> const SCMiner::ShopOffer* {
            for (const SCMiner::ShopOffer& o : heads) {
                if (o.where == where && o.system == system) return &o;
            }
            return nullptr;
        };
        const SCMiner::ShopOffer* lorville = shopAt("Lorville", "Stanton");
        const SCMiner::ShopOffer* gateway = shopAt("Pyro Gateway", "Nyx");
        const SCMiner::ShopOffer* outpost = shopAt("Stag's Rut", "Pyro");
        const bool split = lorville && lorville->shop == "Tammany and Sons - Metro Center" && gateway &&
                           gateway->shop == "Refinery Shop" && outpost && outpost->shop == "Shop Terminal" &&
                           shopAt("ARC-L1", "Stanton") && shopAt("GrimHEX", "Stanton");
        allPassed &= check(readAll && heads.size() == everywhere.size() && lost.empty() && split,
                           "every one of the 34 places UEX sells mining gear at has its point - an outpost by its "
                           "planet -, and a terminal's name gives the shop and the place (" +
                               std::to_string(heads.size()) + " read" + (lost.empty() ? "" : ", no point: " + lost) +
                               (why.empty() ? "" : ", " + why) + ")");

        // ...and in order: a Helix II at eight places, one of them three times
        const std::vector<Row> helix = {
            {"Helix II Mining Laser", 108000, "Refinery Shop - Levski", "Nyx", nullptr, "Delamar", nullptr, "Levski", nullptr, 1788000000},
            {"Helix II Mining Laser", 99000, "Dumper's Depot - Area 18", "Stanton", "ArcCorp", "ArcCorp", nullptr, "Area 18", nullptr, 1780000000},
            {"Helix II Mining Laser", 108000, "Dumper's Depot - Area 18", "Stanton", "ArcCorp", "ArcCorp", nullptr, "Area 18", nullptr, 1788000000},
            {"Helix II Mining Laser", 97000, "Dumper's Depot - Area 18", "Stanton", "ArcCorp", "ArcCorp", nullptr, "Area 18", nullptr, 1770000000},
            {"Helix II Mining Laser", 108000, "Refinery Shop - HUR-L1", "Stanton", "Hurston", "Hurston Lagrange Point 1", "HUR-L1 Green Glade Station", nullptr, nullptr, 1788000000},
            {"Helix II Mining Laser", 108000, "Admin - Everus Harbor", "Stanton", "Hurston", "Hurston", "Everus Harbor", nullptr, nullptr, 1788000000},
            {"Helix II Mining Laser", 102600, "Tammany and Sons - Metro Center - Lorville", "Stanton", "Hurston", "Hurston", nullptr, "Lorville", nullptr, 1788000000},
            {"Helix II Mining Laser", 108000, "Refinery Shop - Stanton Gateway (Pyro)", "Pyro", nullptr, "Stanton Gateway (Pyro system)", "Stanton Gateway (Pyro)", nullptr, nullptr, 1788000000},
            {"Helix II Mining Laser", 108000, "Refinery Shop - Nyx Gateway (Pyro)", "Pyro", nullptr, "Nyx Gateway (Pyro system)", "Nyx Gateway (Pyro)", nullptr, nullptr, 1788000000},
            {"Helix II Mining Laser", 108000, "Refinery Shop - Pyro Gateway (Nyx)", "Nyx", nullptr, "Pyro Gateway (Nyx system)", "Pyro Gateway (Nyx)", nullptr, nullptr, 1788000000},
            {"Helix II Mining Laser", 0, "Refinery Shop - MIC-L1", "Stanton", "MicroTech", "microTech Lagrange Point 1", "MIC-L1 Shallow Frontier Station", nullptr, nullptr, 1788000000},
            {"Rieger-C3 Module", 57000, "Refinery Shop - Levski", "Nyx", nullptr, "Delamar", nullptr, "Levski", nullptr, 1788000000},
        };
        UexShops shops;
        std::string shopsWhy;
        const bool readHelix = shops.read(answer(helix), shopsWhy);
        auto order = [&](const std::string& system, const std::string& place) {
            std::string out;
            for (const ShopInOrder& s : SCMiner::nearestFirst(shops.offersFor("Helix II Mining Laser"), system, place)) {
                out += (out.empty() ? "" : " | ") + s.offer.where + (s.home ? "" : " (" + s.offer.system + ")");
                if (s.metres >= 0) out += " " + tenths(s.metres / 1e9);
            }
            return out;
        };
        const auto atArc = SCMiner::nearestFirst(shops.offersFor("Helix II Mining Laser"), "Stanton",
                                                 "ARC-L1 Wide Forest Station");
        std::string sequence;
        for (const ShopInOrder& s : atArc) sequence += (sequence.empty() ? "" : ", ") + s.offer.where;
        // the way to Levski: to the Nyx Gateway in Stanton, on from the Stanton Gateway in Nyx
        NavPoint nyxOut, nyxIn, levski;
        const bool through = at("Nyx Gateway", "Stanton", nyxOut) && at("Stanton Gateway", "Nyx", nyxIn) &&
                             at("Levski", "Nyx", levski);
        double viaGateways = -1, toLevski = -2;
        if (through) viaGateways = gm(arcL1, nyxOut) + gm(nyxIn, levski);
        for (const ShopInOrder& s : atArc) {
            if (s.offer.where == "Levski") toLevski = s.metres / 1e9;
        }
        const bool nearest = readHelix && atArc.size() == 8 &&
                          sequence == "Area 18, Stanton Gateway, Lorville, Everus Harbor, HUR-L1, Levski, Nyx Gateway, "
                                      "Pyro Gateway" &&
                          atArc[0].offer.price == 108000 && std::abs(atArc[0].metres / 1e9 - 2.89) < 0.01 &&
                          !atArc[1].home && atArc[1].offer.system == "Pyro" && atArc[2].offer.price == 102600 &&
                          atArc[4].home && through && std::abs(toLevski - viaGateways) < 1e-6 &&
                          std::abs(toLevski - 104.89) < 0.01;
        allPassed &= check(nearest, "at ARC-L1 the shops come nearest first whatever their system, into Pyro and Nyx "
                                    "by the way through their gateways: the Stanton Gateway in Pyro before Lorville, "
                                    "Lorville before Everus Harbor at the same Hurston, being cheaper, Levski at "
                                    "104.89 Gm; of one terminal reported twice the newer price; a price of nought "
                                    "left out (got " +
                                     order("Stanton", "ARC-L1 Wide Forest Station") + ")");
        // without a place: the player's system first, then by price - and
        // without even that, by price alone; no distances either way
        const auto inPyro = SCMiner::nearestFirst(shops.offersFor("Helix II Mining Laser"), "Pyro", "");
        const auto nowhere = SCMiner::nearestFirst(shops.offersFor("Helix II Mining Laser"), "", "");
        bool unmeasured = !inPyro.empty() && !nowhere.empty();
        for (const auto* list : {&inPyro, &nowhere}) {
            for (const ShopInOrder& s : *list) unmeasured = unmeasured && s.metres < 0;
        }
        const bool byPrice = unmeasured && inPyro.size() == 8 && inPyro[0].home && inPyro[1].home && !inPyro[2].home &&
                             inPyro[0].offer.where == "Nyx Gateway" && inPyro[2].offer.where == "Lorville" &&
                             nowhere[0].offer.where == "Lorville" && !nowhere[0].home &&
                             order("Nyx", "Levski").rfind("Levski 0.00 | Pyro Gateway 32.36 |", 0) == 0;
        allPassed &= check(byPrice && shops.offersFor("Rieger-C3 Module").size() == 1 &&
                               shops.offersFor("Pitman Mining Laser").empty(),
                           "where the player's place has no point, their system first and then the cheaper; from "
                           "Levski its own gateway at 32.36 Gm; an item UEX lists nowhere has no shop (got " +
                               order("Pyro", "") + " / " + order("Nyx", "Levski") + ")");
        UexShops refused;
        std::string refusedWhy;
        allPassed &= check(!refused.read("{\"status\":\"error\",\"message\":\"x\"}", refusedWhy) && !refusedWhy.empty() &&
                               !refused.read("<html>", refusedWhy) && refused.empty(),
                           "a shop list UEX refused, or no list at all, is no list");

        // UEX's names for the gear (8 November 2026) are Bedrock's: each of
        // Bedrock's but four is one UEX sells under that very name
        const std::vector<std::string> uexNames = {
            "BoreMax", "Okunis", "OptiMax", "Sabir", "Stalwart", "Waveshift",
            "Arbor MH1 Mining Laser", "Arbor MH2 Mining Laser", "Arbor MHV Mining Laser", "Helix I Mining Laser",
            "Helix II Mining Laser", "Hofstede-S1 Mining Laser", "Hofstede-S2 Mining Laser", "Impact I Mining Laser",
            "Impact II Mining Laser", "Klein-S1 Mining Laser", "Klein-S2 Mining Laser", "Lancet MH1 Mining Laser",
            "Lancet MH2 Mining Laser", "Lawson Mining Laser", "S0 Helix", "S00 Hofstede",
            "Brandt Module", "FLTR Module", "FLTR-L Module", "FLTR-XL Module", "Focus II Module", "Focus III Module",
            "Focus Module", "Forel Module", "Lifeline Module", "Optimum Module", "Rieger Module", "Rieger-C2 Module",
            "Rieger-C3 Module", "Rime Module", "Stampede Module", "Surge Module", "Torpid Module", "Torrent II Module",
            "Torrent III Module", "Torrent Module", "Vaux Module", "Vaux-C2 Module", "Vaux-C3 Module", "XTR Module",
            "XTR-L Module", "XTR-XL Module"};
        std::vector<std::string> notSold;
        int named = 0;
        auto sold = [&](const char* name) {
            named++;
            if (std::find(uexNames.begin(), uexNames.end(), name) == uexNames.end()) notSold.push_back(name);
        };
        for (const SCMiner::MiningLaser& l : SCMiner::MINING_LASERS) sold(l.name);
        for (const SCMiner::MiningModule& m : SCMiner::MINING_MODULES) sold(m.name);
        for (const SCMiner::MiningGadget& g : SCMiner::MINING_GADGETS) sold(g.name);
        std::sort(notSold.begin(), notSold.end());
        std::string notSoldText;
        for (const std::string& name : notSold) notSoldText += (notSoldText.empty() ? "" : ", ") + name;
        allPassed &= check(named == 48 &&
                               notSoldText == "Clearcut Module, Deluge Module, Overrun Module, Pitman Mining Laser",
                           "Bedrock names its 48 heads, modules and gadgets as UEX does - all but the four UEX "
                           "lists no shop for (" + std::to_string(named) + " named; not UEX's: " + notSoldText + ")");
        // ...and all four have a blueprint: made, not bought - their line
        // says so (the Golem's Pitman as well, 4.10.3). An item without a
        // blueprint still says that no shop is known: the Brandt Module (the
        // gadgets have blueprints from 5.0 build 13359551 on)
        {
            std::string craftable;
            for (const std::string& name : notSold) {
                if (std::wstring(SCMiner::noShopWords(name)) == L"Craftable only") {
                    craftable += (craftable.empty() ? "" : ", ") + name;
                }
            }
            allPassed &= check(craftable == "Clearcut Module, Deluge Module, Overrun Module, Pitman Mining Laser" &&
                                   std::wstring(SCMiner::noShopWords("Brandt Module")) == L"No shop known to UEX",
                               "the Gear page says the four items no shop sells are craftable only (" + craftable +
                                   "), and of one without a blueprint that no shop is known");
        }

        // The three lists as the app keeps them in uex\, read again while
        // young without asking UEX: a gadget's, a head's, a module's - and
        // with one of them a refusal, nothing and why
        {
            namespace fs = std::filesystem;
            std::error_code ec;
            const TempFolder temp("gear_shops");
            const fs::path& folder = temp.made();
            auto keep = [&](int category, const std::string& text) {
                const fs::path file = folder / ("items_prices_" + std::to_string(category) + ".json");
                writeFile(file, text);
                return fs::file_size(file, ec) == text.size();
            };
            const bool kept =
                keep(28, answer({{"OptiMax", 5650, "Refinery Shop - HUR-L1", "Stanton", "Hurston",
                                  "Hurston Lagrange Point 1", "HUR-L1 Green Glade Station", nullptr, nullptr, 1}})) &&
                keep(29, answer({{"Helix II Mining Laser", 108000, "Dumper's Depot - Area 18", "Stanton", "ArcCorp",
                                  "ArcCorp", nullptr, "Area 18", nullptr, 1}})) &&
                keep(30, answer({{"Rieger-C3 Module", 57000, "Refinery Shop - Levski", "Nyx", nullptr, "Delamar",
                                  nullptr, "Levski", nullptr, 1}}));
            // (only once all three are there: a list missing would be asked for)
            SCMiner::Application::UexShopsOutcome fromKept, refusedOne, oldKept, noneKept;
            if (kept) fromKept = SCMiner::Application::loadUexShops(folder);
            // ...the same three a day old: read as they are at the start,
            // without asking UEX - and one of them gone, nothing
            if (kept) {
                const auto dayOld = fs::file_time_type::clock::now() - std::chrono::hours(25);
                for (const int category : {28, 29, 30}) {
                    fs::last_write_time(folder / ("items_prices_" + std::to_string(category) + ".json"), dayOld, ec);
                }
                oldKept = SCMiner::Application::loadUexShops(folder, true);
                const fs::path heads = folder / "items_prices_29.json";
                fs::rename(heads, folder / "away.json", ec);
                noneKept = SCMiner::Application::loadUexShops(folder, true);
                fs::rename(folder / "away.json", heads, ec);
                // (young again: the refusal below must not send for the others)
                for (const int category : {28, 29, 30}) {
                    fs::last_write_time(folder / ("items_prices_" + std::to_string(category) + ".json"),
                                        fs::file_time_type::clock::now(), ec);
                }
            }
            if (kept && keep(29, "{\"status\":\"error\",\"message\":\"x\"}")) {
                refusedOne = SCMiner::Application::loadUexShops(folder);
            }
            allPassed &= check(oldKept.keptOnly && oldKept.shops && oldKept.shops->itemCount() == 3 &&
                                   oldKept.note.empty() && noneKept.keptOnly && !noneKept.shops,
                               "at the start the shop lists kept from before are read whatever their age, without "
                               "asking UEX, and one of them missing leaves none (" +
                                   (oldKept.shops ? std::to_string(oldKept.shops->itemCount()) + " items" : "none: " + oldKept.note) +
                                   ")");
            const auto gadget = fromKept.shops ? SCMiner::nearestFirst(fromKept.shops->offersFor("OptiMax"), "Stanton", "HUR-L1")
                                           : std::vector<ShopInOrder>();
            allPassed &= check(kept && fromKept.shops && fromKept.note.empty() && fromKept.shops->itemCount() == 3 &&
                                   gadget.size() == 1 && gadget[0].home && gadget[0].metres == 0.0 &&
                                   fromKept.shops->offersFor("Rieger-C3 Module").size() == 1 && !refusedOne.shops &&
                                   !refusedOne.note.empty(),
                               "the gadgets', heads' and modules' shops kept in uex\\ are read as one list without "
                               "asking UEX while young; one of them refused leaves no list, and why (" +
                                   (fromKept.shops ? std::to_string(fromKept.shops->itemCount()) + " items" : "none: " + fromKept.note) +
                                   ", refused: " + (refusedOne.note.empty() ? std::string("no reason") : refusedOne.note) + ")");
        }

        // The Gear page's lines: one shop per place, a gateway named with its
        // system, the nearest places as many as the line holds and then how
        // many more - and without distances the places alone
        {
            auto shop = [](const char* where, const char* system, double gigametresAway, double price) {
                ShopInOrder s;
                s.offer.where = where;
                s.offer.system = system;
                s.offer.price = price;
                s.home = std::string(system) == "Pyro";
                s.metres = gigametresAway < 0 ? -1.0 : gigametresAway * 1e9;
                return s;
            };
            const std::vector<ShopInOrder> lancet = {
                shop("Orbituary", "Pyro", 28.04, 94000),     shop("Stanton Gateway", "Pyro", 47.81, 94000),
                shop("Stanton Gateway", "Pyro", 47.81, 96000), shop("Nyx Gateway", "Pyro", 57.7, 94000),
                shop("Area 18", "Stanton", 64.43, 94000),    shop("Levski", "Nyx", 90.1, 94000)};
            const auto places = SCMiner::onePerPlace(lancet);
            const std::string dot = "  \xC2\xB7  ";
            size_t allNamed = 0, twoNamed = 0, oneNamed = 9;
            const std::string all = SCMiner::shopLine(places, [](const std::string&) { return true; }, &allNamed);
            const std::string two =
                SCMiner::shopLine(places, [](const std::string& t) { return t.size() <= 70; }, &twoNamed);
            const std::string one = SCMiner::shopLine(places, [](const std::string&) { return false; }, &oneNamed);
            std::vector<ShopInOrder> unmeasured = places;
            for (ShopInOrder& s : unmeasured) s.metres = -1;
            const std::string bare = SCMiner::shopLine(unmeasured, [](const std::string& t) { return t.size() <= 50; });
            size_t noneNamed = 7;
            const bool lines =
                places.size() == 5 && places[1].offer.price == 94000 &&
                all == "Orbituary 28.0 Gm" + dot + "Stanton Gateway (Pyro) 47.8 Gm" + dot + "Nyx Gateway (Pyro) 57.7 Gm" +
                           dot + "Area 18 64.4 Gm" + dot + "Levski 90.1 Gm" &&
                allNamed == 5 && two == "Orbituary 28.0 Gm" + dot + "Stanton Gateway (Pyro) 47.8 Gm" + dot + "3 more" &&
                twoNamed == 2 && one == "Orbituary 28.0 Gm" + dot + "4 more" && oneNamed == 1 &&
                bare == "Orbituary" + dot + "Stanton Gateway (Pyro)" + dot + "3 more" &&
                SCMiner::shopLine({}, nullptr, &noneNamed).empty() && noneNamed == 0 &&
                SCMiner::shopPlace(places[3].offer) == "Area 18" && SCMiner::gigametres(0) == "0.0 Gm" &&
                SCMiner::gigametres(-1).empty();
            allPassed &= check(lines, "an item's line on the Gear page: one shop per place, a gateway with its system, "
                                      "as many places as the line holds and how many more (got \"" +
                                          two + "\" / \"" + one + "\" / \"" + bare + "\")");
        }
    }
}

void checkUexReports(bool& allPassed) {
    // --- Reporting to UEX: the refinery a job was placed at - only where
    //     exactly one fits -, UEX's names for what the refinery calls
    //     otherwise, the request as UEX wants it, its answers ---
    {
        using SCMiner::UexDirectory;
        namespace R = SCMiner::UexReports;
        auto terminal = [](int id, const char* type, const char* nick, const char* place, const char* moon,
                           const char* planet, int available = 1) {
            auto text = [](const char* s) { return s ? "\"" + std::string(s) + "\"" : std::string("null"); };
            return "{\"id\":" + std::to_string(id) + ",\"type\":" + text(type) + ",\"nickname\":" + text(nick) +
                   ",\"name\":" + text(nick) + ",\"displayname\":" + text(place) + ",\"space_station_name\":" +
                   text(place) + ",\"moon_name\":" + text(moon) + ",\"planet_name\":" + text(planet) +
                   ",\"is_available\":" + std::to_string(available) + "}";
        };
        const std::string terminals =
            "{\"status\":\"ok\",\"data\":[" +
            terminal(778, "commodity", "Levski", "Levski", nullptr, nullptr) + "," +
            terminal(786, "commodity_raw", "Levski", "Levski", nullptr, nullptr) + "," +
            terminal(788, "refinery", "Levski", "Levski", nullptr, nullptr) + "," +
            terminal(100, "commodity", "HUR-L1", "HUR-L1 Green Glade Station", nullptr, "Hurston") + "," +
            terminal(101, "refinery", "HUR-L1", "HUR-L1 Green Glade Station", nullptr, "Hurston") + "," +
            terminal(507, "commodity", "Ashland", "Ashland", "Ignis", "Pyro V") + "," +
            terminal(510, "commodity", "Chawla's Beach", "Chawla's Beach", nullptr, "Pyro IV") + "," +
            terminal(688, "commodity", "Sacren's Plot", "Sacren's Plot", nullptr, "Pyro IV") + "," +
            terminal(900, "commodity", "Shubin SM0-18", "Shubin SM0-18", "Wala", "ArcCorp") + "," +
            terminal(999, "commodity", "Gone", "Gone", nullptr, nullptr, 0) + "," +
            terminal(252, "commodity", "Pyro Gateway (Stanton)", "Pyro Gateway (Stanton)", nullptr, nullptr) + "," +
            terminal(743, "commodity", "Pyro Gateway (Nyx)", "Pyro Gateway (Nyx)", nullptr, nullptr) + "," +
            "{\"id\":436,\"type\":\"commodity\",\"nickname\":\"Checkmate\",\"name\":\"Admin - Checkmate\","
            "\"displayname\":\"Checkmate\",\"space_station_name\":\"Checkmate Station\","
            "\"orbit_name\":\"Monox Lagrange Point 4\",\"is_available\":1}]}";
        const std::string commodities =
            "{\"status\":\"ok\",\"data\":[{\"id\":33,\"name\":\"Gold\"},{\"id\":5,\"name\":\"Aluminum\"},"
            "{\"id\":6,\"name\":\"Aluminum (Ore)\"},{\"id\":125,\"name\":\"Ice (Raw)\"},{\"id\":162,\"name\":\"Stileron "
            "(Raw)\"},{\"id\":181,\"name\":\"Construction Material Rubble\"},{\"id\":48,\"name\":\"Iron (Ore)\"}]}";
        const std::string methods =
            "{\"status\":\"ok\",\"data\":[{\"id\":1,\"name\":\"Cormack\"},{\"id\":2,\"name\":\"Pyrometric Chromalysis\"}]}";
        UexDirectory directory;
        std::string why;
        const bool read = directory.read(terminals, commodities, methods, why);
        const bool names = read && directory.refineryTerminal("HUR-L1 Green Glade Station", why) == 101 &&
                           directory.refineryTerminal("Levski", why) == 788 &&
                           directory.refineryTerminal("Nowhere", why) == 0 && directory.commodity("Gold") == 33 &&
                           directory.commodity("Aluminium") == 5 && directory.commodity("Aluminium (Ore)") == 6 &&
                           directory.commodity("Raw Ice") == 125 && directory.commodity("Stileron (Ore)") == 162 &&
                           directory.commodity("Construction Rubble") == 181 && directory.commodity("Iron (Ore)") == 48 &&
                           directory.commodity("Unobtainium") == 0 && directory.method("Cormack Method") == 1 &&
                           directory.method("PYROMETRIC CHROMALYSIS") == 2 && directory.method("XCR Reaction") == 0;
        allPassed &= check(names, "UEX's names for what the refinery says otherwise: Raw Ice, Stileron (Ore), "
                                  "Construction Rubble, Aluminium, the Cormack Method - and a refinery by its station");
        // ...and the commodity terminal a Datarunner's picture was taken at:
        // the town its shop is named after before a wrong place, a station's
        // or an outpost's own name, SMO read as SM0, ore sales at the raw
        // terminal, a gateway with its system, a Pyro rest stop by its name
        // or its point - and every one at a place with several, none where
        // the terminal is gone
        using IdList = std::vector<int>;
        const bool terminalsFit =
            read && directory.tradeTerminals("SCShop_Levski_CargoOffice_Commodities", "Crusader") == IdList{778} &&
            directory.tradeTerminals("SCShop_Admin_lt_base_g", "HUR-L1") == IdList{100} &&
            directory.tradeTerminals("SCShop_Trdpst_Warehouse_OTLW_Int_A", "Ignis") == IdList{507} &&
            directory.tradeTerminals("SCShop_Admin_lt_base_g", "Shubin SMO-18") == IdList{900} &&
            directory.tradeTerminals("SCShop_Levski_Refinery_OreSales", "Levski") == IdList{786} &&
            directory.tradeTerminals("SCShop_Trdpst_Warehouse_CFP_Int_A", "Pyro IV") == IdList({510, 688}) &&
            directory.tradeTerminals("SCShop_Admin_lt_base_g", "Pyro Gateway (Stanton)") == IdList{252} &&
            directory.tradeTerminals("SCShop_Admin_lt_base_g", "Pyro Gateway (Nyx)") == IdList{743} &&
            directory.tradeTerminals("SCShop_Admin_lt_base_g", "Checkmate") == IdList{436} &&
            directory.tradeTerminals("SCShop_Admin_lt_base_g", "PYR2 L4") == IdList{436} &&
            directory.tradeTerminals("SCShop_Admin_lt_base_g", "Gone").empty() &&
            directory.tradeTerminals("SCShop_Admin_lt_base_g", "").empty() &&
            directory.terminalName(436) == "Admin - Checkmate" && directory.terminalName(12345).empty() &&
            directory.commodityTerminals().size() == 10 && directory.commodityNames().size() == 7;
        allPassed &= check(terminalsFit, "a Datarunner picture's terminal: by its shop's town, a station, an outpost, "
                                         "ore sales, a gateway's system, a Lagrange point - every one at a place with "
                                         "several, none where it is gone");
        SCMiner::UexRefineryJob::Item iron;
        iron.material = "Iron (Ore)";
        iron.quantity = 484;
        iron.yield = 235;
        const std::string job = R::refineryJob(788, 2, 194, 8, {{48, iron}}, false);
        const bool bodies = job == "{\"is_production\":0,\"id_terminal\":788,\"id_refinery_method\":2,\"cost\":194,"
                                   "\"time_minutes\":8,\"items\":[{\"id_commodity\":48,\"quantity\":484,\"yield\":235}]}";
        allPassed &= check(bodies, "a refinery job as UEX's documentation writes it");
        std::string user;
        const bool answers =
            R::verdict(200, "{\"status\":\"ok\",\"data\":{\"username\":\"Runner\"}}", &user).empty() && user == "Runner" &&
            R::verdict(200, "{\"status\":\"user_not_verified\"}").find("verified with RSI") != std::string::npos &&
            R::keyTrouble(200, "{\"status\":\"invalid_secret_key\"}") &&
            !R::keyTrouble(200, "{\"status\":\"terminal_not_found\"}") && R::keyTrouble(403, "") &&
            // ...and the account behind a good key: restricted, barred,
            // unverified - the key stays, the next job tries again
            !R::keyTrouble(200, "{\"status\":\"user_not_allowed\"}") &&
            R::accountTrouble(200, "{\"status\":\"user_not_allowed\"}") == "datarunner" &&
            R::verdict(200, "{\"status\":\"user_not_allowed\"}").find("this account") != std::string::npos &&
            R::accountTrouble(200, "{\"status\":\"user_disabled\"}") == "blocked" &&
            !R::keyTrouble(200, "{\"status\":\"user_not_verified\"}") &&
            R::accountTrouble(200, "{\"status\":\"user_not_verified\"}") == "unverified" &&
            R::accountTrouble(200, "{\"status\":\"ok\"}").empty() &&
            R::verdict(500, "").find("500") != std::string::npos &&
            R::keyLooksRight(std::string(40, 'a')) && !R::keyLooksRight(std::string(39, 'a')) &&
            // the app token beside the program: "Ab9" mixed as CMakeLists.txt mixes it
            R::unmixAppToken("26,226,156\n") == "Ab9" && R::unmixAppToken("26, 226, 156") == "Ab9" &&
            R::unmixAppToken("").empty() && R::unmixAppToken("26,x,7").empty() &&
            R::unmixAppToken("26,226,156,256").empty() && R::unmixAppToken("91").empty() &&
            !R::keyLooksRight(std::string(39, 'a') + " ") &&
            R::jsonText("a\"b\\c\n") == "\"a\\\"b\\\\c\\n\"";
        allPassed &= check(answers, "UEX's answers read: taken, and by whom; the key turned away stops the reports, a "
                                    "terminal it does not know does not, nor an account it restricts; a key has 40 "
                                    "letters and digits");
        // ...and the app token beside the program, where a release carries it:
        // there, it has to read (a package without it reports nothing)
        {
            std::error_code ec;
            if (std::filesystem::exists(SCMiner::AppPaths::program() / "uex_token.dat", ec)) {
                allPassed &= check(SCMiner::Application::uexTokenForProbe().size() >= 20,
                                   "the UEX app token beside the program reads");
            } else {
                std::cout << "  (no uex_token.dat beside the program: this build asks UEX anonymously)" << std::endl;
            }
        }
    }
}

void checkUexMarket(bool& allPassed) {
    // --- The UEX marketplace: its figures come as numbers or as
    //     strings; sold out, lapsed and other currencies are out; a quality
    //     of 0 or 1 is none said; renewed is the later of put up and approved;
    //     a buyer asking for better than the part is no buyer for it ---
    {
        namespace Mk = SCMiner::UexMarket;
        const long long now = 1791300000;
        auto row = [&](int id, const char* op, const std::string& price, const char* unit, const char* quality,
                       int soldOut, long long expires, const char* currency, long long added, long long approved) {
            return "{\"id\":" + std::to_string(id) + ",\"slug\":\"listing-" + std::to_string(id) + "\",\"title\":\"T" +
                   std::to_string(id) + "\",\"operation\":\"" + op + "\",\"price\":" + price + ",\"unit\":\"" + unit +
                   "\",\"quality\":" + quality + ",\"is_sold_out\":" + std::to_string(soldOut) +
                   ",\"date_expiration\":" + std::to_string(expires) + ",\"currency\":\"" + currency +
                   "\",\"date_added\":" + std::to_string(added) + ",\"date_approved\":" + std::to_string(approved) +
                   ",\"user_username\":\"someone\",\"location\":\"Levski\"}";
        };
        const long long day = 86400;
        const std::string json =
            "{\"status\":\"ok\",\"data\":[" +
            row(1, "buy", "\"81000000\"", "unit", "null", 0, now + 60 * day, "UEC", now - day, now - day) + "," +
            row(2, "buy", "30000000", "scu", "960", 0, now + 30 * day, "UEC", now - 82 * day, now - 8 * day) + "," +
            row(3, "sell", "\"2500000\"", "cscu", "1", 0, now + 9 * day, "UEC", now - 2 * day, now - 2 * day) + "," +
            row(4, "sell", "5", "scu", "700", 1, now + 9 * day, "UEC", now - 2 * day, now - 2 * day) + "," +
            row(5, "sell", "6", "scu", "700", 0, now - day, "UEC", now - 70 * day, now - 61 * day) + "," +
            row(6, "buy", "7", "scu", "700", 0, now + 9 * day, "WIF", now - 2 * day, now - 2 * day) + "]}";
        std::vector<SCMiner::UexListing> listings;
        std::string why;
        const bool read = Mk::readListings(json, now, listings, why);
        bool reads = read && listings.size() == 3 && listings[0].price == 81000000 && listings[0].buying &&
                     listings[0].quality == -1 && listings[1].quality == 960 && listings[1].renewed == now - 8 * day &&
                     listings[2].quality == -1 && !listings[2].buying && listings[2].perScu() == 250000000.0 &&
                     listings[1].perScu() == 30000000.0 && listings[0].perScu() == 0 &&
                     listings[0].url() == "https://uexcorp.space/marketplace/item/info/listing-1/";
        const auto forGood = Mk::buyersFor(listings, 975);
        const auto forLess = Mk::buyersFor(listings, 900);
        std::map<std::string, int> items;
        const bool named = Mk::readItems("{\"status\":\"ok\",\"data\":[{\"id_item\":5943,\"item_name\":\"Ouratite\"},"
                                         "{\"id_item\":\"5852\",\"item_name\":\"Aluminum\"},"
                                         "{\"id_item\":5948,\"item_name\":\"Pressurized Ice\"}]}", items, why) &&
                           Mk::itemFor(items, "Ouratite") == 5943 && Mk::itemFor(items, "Aluminium") == 5852 &&
                           Mk::itemFor(items, "Ice") == 5948 && Mk::itemFor(items, "Tin") == 0;
        // the player's conversations: the newest about a listing, its page
        // from a notification, and that page's shape for the others
        SCMiner::UexThreads threads;
        const bool talks =
            Mk::readNegotiations("{\"status\":\"ok\",\"data\":[{\"id_listing\":7,\"hash\":\"aaa111\",\"date_modified\":5},"
                                 "{\"id_listing\":7,\"hash\":\"bbb222\",\"date_modified\":9},"
                                 "{\"id_listing\":8,\"hash\":\"ccc333\",\"date_modified\":1}]}", threads, why);
        const bool before = threads.threadUrl(7).empty() && threads.hasThread(7) && !threads.hasThread(9);
        Mk::readNotifications("{\"status\":\"ok\",\"data\":[{\"redir\":\"/marketplace/talk/bbb222/\"}]}", threads);
        const bool learnt = threads.threadUrl(7) == "https://uexcorp.space/marketplace/talk/bbb222/" &&
                            threads.threadUrl(8) == "https://uexcorp.space/marketplace/talk/ccc333/" &&
                            threads.threadUrl(9).empty();
        allPassed &= check(talks && before && learnt, "the player's UEX conversations: the newest about a listing, its "
                                                      "page from a notification, the page's shape for the rest");
        allPassed &= check(reads && forGood.size() == 1 && forGood[0].quality == 960 && forLess.empty() && named,
                           "the UEX marketplace read: figures as numbers or strings, sold out, lapsed and other "
                           "currencies out, quality 0 or 1 none, renewed from the approval, cSCU counted in SCU; "
                           "a buyer for better than the part is none, nor one that names no quality; ice is the "
                           "marketplace's Pressurized Ice (got " +
                               std::to_string(listings.size()) + ")");
    }
}

// Rocks judged by their own figures where only one kind of rock fits them (RockScans::judgeLook,
// SignatureAnalyzer::rocksProved): his session of 22 December 2026 in the Gatac Hyun, Nyx I's ground 22:12-22:17,
// then an asteroid field beside it from 22:21:56 while the log still named Nyx I. Each run: one rock's figures as
// the view's check got them on that many looks in a row (rock_readings.csv; place-1222\runs_rock_readings.txt).
static void checkRocksByTheirFigures(bool& allPassed) {
    using namespace SCMiner;
    using namespace SCMiner::RockScans;
    struct Run {
        const char* ore;
        float mass, resistance, instability, scu;
        int looks;
    };
    auto rockOf = [](const Run& run) {
        RockStats r;
        r.ore = run.ore;
        r.mass = run.mass;
        r.resistance = run.resistance;
        r.instability = run.instability;
        r.scu = run.scu;
        return r;
    };
    // where the app stands at Nyx I: the place as the log names it (GameLogFeed's standAt), a 5.0 log
    auto atNyx1 = [](SignatureAnalyzer& at) {
        at.setGameGeneration(5);
        at.setSystemFilter("NYX");
        standAt(at, placeByLogName("Nyx I", "Nyx"), false);
    };
    static const Run GROUND[] = {
        {"Bexalite", 139, 42, 15.56f, 1.65f, 6}, {"Copper", 158, 0, 1.16f, 1.44f, 7},
        {"Copper", 142, 0, 0.99f, 1.65f, 5},     {"Copper", 158, 0, 1.16f, 1.44f, 4},
        {"Copper", 129, 0, 0.93f, 0.00f, 4},     {"Copper", 281, 0, 1.91f, 3.58f, 4},
        {"Copper", 129, 0, 0.93f, 1.44f, 6},     {"Copper", 281, 0, 1.91f, 3.58f, 3},
        {"Copper", 166, 0, 1.18f, 1.88f, 3},     {"Copper", 258, 0, 1.70f, 4.09f, 5},
        {"Copper", 166, 0, 1.18f, 0.00f, 3},     {"Aluminium", 62, 1, 0.16f, 1.88f, 11}};
    // ...the field up to his recording (22:23:08), the stand-in of the first rock first
    static const Run FIELD[] = {
        {"Torite", 2533, 0, 0.00f, 17.73f, 4},       {"Torite", 6158, 17, 216.22f, 17.73f, 12},
        {"Torite", 4369, 23, 142.50f, 13.85f, 10},   {"Torite", 17017, 26, 617.18f, 46.69f, 11},
        {"Torite", 6158, 25, 216.22f, 17.73f, 10},   {"Torite", 4369, 23, 142.50f, 0.00f, 21},
        {"Torite", 4369, 23, 142.50f, 13.85f, 4},    {"Torite", 6158, 25, 216.22f, 17.73f, 11}};
    // Every look of a run judged: the looks held, and whether each look the view took had Nyx I's numbers
    // (`v5`: all of them, `usual`: none). The rule before (`placeOnly`): the place alone gave the numbers.
    struct Tally {
        int held = 0, v5 = 0, usual = 0;
    };
    auto judge = [&](LookCheck& check, SignatureAnalyzer& at, const Run& run, bool placeOnly, Tally& t) {
        for (int i = 0; i < run.looks; i++) {
            RockStats look = rockOf(run);
            const std::string why = placeOnly ? (look.v5 = at.ownRock(v5Fits(look)), check.notTaken(look))
                                              : judgeLook(check, at, look);
            if (!why.empty()) t.held++;
            else if (look.v5) t.v5++;
            else t.usual++;
        }
    };

    // Nyx I's ground: every look taken by Nyx I's numbers, before as after
    {
        SignatureAnalyzer before, after;
        atNyx1(before);
        atNyx1(after);
        LookCheck checkBefore, checkAfter;
        Tally was, now;
        for (const Run& run : GROUND) {
            judge(checkBefore, before, run, true, was);
            judge(checkAfter, after, run, false, now);
        }
        // ...one look of a ground rock that only the usual numbers fit - the SCU's first numeral hidden, 1.10 for
        // 11.10 - is held, and the place stays Nyx I's; the same twice proves the usual kind
        LookCheck misread;
        RockStats once = rockOf({"Copper", 1100, 0, 1.20f, 1.10f, 1});
        const bool oneHeld = judgeLook(misread, after, once) == "heavier than its densest part" && once.v5 &&
                             after.rocksHere() == SignatureAnalyzer::Rocks::Own;
        RockStats back = rockOf({"Copper", 158, 0, 1.16f, 1.44f, 1});
        const bool groundAgain = judgeLook(misread, after, back).empty() && back.v5;
        RockStats twice = rockOf({"Copper", 1100, 0, 1.20f, 1.10f, 1});
        judgeLook(misread, after, twice);
        judgeLook(misread, after, twice);
        const bool twiceProves = !twice.v5 && after.rocksHere() == SignatureAnalyzer::Rocks::Either;
        // Figures that fit both kinds go by the place: Savrilium of 450 kg at 2.00 SCU, 225 kg a SCU - by Nyx I's
        // numbers at its ground, by the usual ones once its rocks proved those
        SignatureAnalyzer both;
        atNyx1(both);
        LookCheck bothCheck;
        RockStats atGround = rockOf({"Savrilium", 450, 50, 20.0f, 2.00f, 1});
        const bool groundTakes = kindOf(atGround) == Kind::Unknown && judgeLook(bothCheck, both, atGround).empty() &&
                                 atGround.v5;
        for (int i = 0; i < KIND_LOOKS; i++) {
            RockStats asteroid = rockOf(FIELD[2]);
            judgeLook(bothCheck, both, asteroid);
        }
        RockStats inField = rockOf({"Savrilium", 450, 50, 20.0f, 2.00f, 1});
        const bool fieldTakes = judgeLook(bothCheck, both, inField).empty() && !inField.v5;
        // ...while a ground rock's first look there still goes by Nyx I's numbers, the only ones that fit it
        RockStats groundRock = rockOf(GROUND[1]);
        const bool groundInField = judgeLook(bothCheck, both, groundRock).empty() && groundRock.v5;
        allPassed &= check(was.held == 0 && now.held == 0 && was.v5 == 61 && now.v5 == 61 && now.usual == 0 &&
                               oneHeld && groundAgain && twiceProves && groundTakes && fieldTakes && groundInField,
                           "Nyx I's ground rocks keep Nyx I's numbers - all 61 looks of 22:12-22:17 as before, the "
                           "first look after an asteroid's proof too; one look only the usual numbers fit is held "
                           "there, two prove the usual kind; figures that fit both go by the place");
    }

    // The field: two looks of its first rock prove the usual kind, every rock after it is taken on its first look
    // by the usual numbers - the place alone held each seven looks as heavier than Nyx I's densest part
    {
        SignatureAnalyzer before, after;
        atNyx1(before);
        atNyx1(after);
        LookCheck checkBefore, checkAfter;
        Tally was, now;
        for (const Run& run : FIELD) {
            judge(checkBefore, before, run, true, was);
            judge(checkAfter, after, run, false, now);
        }
        // the recording's rocks (view_5120x1440.csv): the looks from the game's first panel to the first value
        // the view took - looks before the first that found the figures, then those until one was taken
        struct Sighting {
            int unfound;
            Run run;
        };
        static const Sighting RECORDED[] = {{0, {"Torite", 4369, 23, 142.50f, 13.85f, 9}},
                                            {3, {"Torite", 17017, 26, 617.18f, 0.00f, 2}},
                                            {0, {"Torite", 6158, 25, 216.22f, 17.73f, 9}},
                                            {2, {"Torite", 4369, 23, 142.50f, 13.85f, 10}},
                                            {1, {"Savrilium", 42486, 84, 441.15f, 18.56f, 9}}};
        auto firstValue = [&](LookCheck& check, SignatureAnalyzer& at, const Sighting& s, bool placeOnly) {
            for (int i = 0; i < s.run.looks; i++) {
                RockStats look = rockOf(s.run);
                const std::string why = placeOnly ? (look.v5 = at.ownRock(v5Fits(look)), check.notTaken(look))
                                                  : judgeLook(check, at, look);
                if (why.empty()) return s.unfound + i + 1;
            }
            return 0;
        };
        std::string looksBefore, looksAfter;
        for (const Sighting& s : RECORDED) {
            looksBefore += std::to_string(firstValue(checkBefore, before, s, true)) + " ";
            looksAfter += std::to_string(firstValue(checkAfter, after, s, false)) + " ";
        }
        // ...and 17017's SCU, 46.69 after the rescan's 0.00: held six looks till the rock left, now on its first
        const Run withScu{"Torite", 17017, 26, 617.18f, 46.69f, 6};
        Tally scuWas, scuNow;
        judge(checkBefore, before, withScu, true, scuWas);
        judge(checkAfter, after, withScu, false, scuNow);
        allPassed &= check(was.held == 43 && was.v5 == 40 && now.held == 4 && now.usual == 79 && now.v5 == 0 &&
                               looksBefore == "8 4 8 10 9 " && looksAfter == "1 4 1 3 2 " && scuWas.held == 6 &&
                               scuNow.held == 0 && scuNow.usual == 6,
                           "the asteroids beside Nyx I go by the usual numbers once two looks prove them: of the "
                           "field's 83 looks to 22:23:10, 4 held (the stand-in) instead of 43; the recording's "
                           "rocks on look 1 4 1 3 2 from the game's first panel instead of 8 4 8 10 9");

        // ...and the break by the usual numbers: the Hyun's stock Arbor MH1 within its full range on the rocks'
        // resistance as printed white, by the view's maths (MinerGUI::onRock, RockView). Nyx I's 1.45 a kg would
        // have none held; the game's bar said EASY, EASY, HARD.
        MiningLoadout arbor;
        for (int i = 0; i < MINING_LASER_COUNT; i++) {
            if (std::string(MINING_LASERS[i].id) == "grin_arbor_s1") arbor.laser = &MINING_LASERS[i];
        }
        auto verdict = [&](float mass, float resistance, bool v5) {
            LaserOutput out = outputOf(arbor);
            out.atRange *= resistanceLetsThrough(resistance, out.resistance);
            RockStats rock;
            rock.mass = mass;
            rock.v5 = v5;
            return throttleFor(mass, arbor.laser, out.atRange, modelOf(rock).decayPerMass);
        };
        RockStats taken4369 = rockOf(FIELD[2]), taken6158 = rockOf(FIELD[4]), taken17017 = rockOf(FIELD[3]);
        judgeLook(checkAfter, after, taken4369);
        judgeLook(checkAfter, after, taken6158);
        judgeLook(checkAfter, after, taken17017);
        const ThrottleAdvice a = verdict(4369, 23, taken4369.v5), b = verdict(6158, 25, taken6158.v5),
                             c = verdict(17017, 26, taken17017.v5);
        const ThrottleAdvice wasA = verdict(4369, 23, true), wasB = verdict(6158, 25, true),
                             wasC = verdict(17017, 26, true);
        allPassed &= check(arbor.laser && a.possible && std::fabs(a.toHold - 47.95f) < 0.3f && b.possible &&
                               std::fabs(b.toHold - 69.69f) < 0.3f && !c.possible &&
                               std::fabs(c.toHold - 195.67f) < 0.5f && !wasA.possible && !wasB.possible &&
                               !wasC.possible && std::fabs(wasA.toHold - 347.66f) < 0.6f &&
                               std::fabs(wasB.toHold - 505.26f) < 0.8f && std::fabs(wasC.toHold - 1418.6f) < 2.0f,
                           "the field's Torite by the usual numbers with the Arbor MH1: 4,369 kg holds at 48 %, "
                           "6,158 kg at 70 %, 17,017 kg needs 196 % - by Nyx I's numbers 348 %, 505 % and 1,419 %, "
                           "none held");
    }

    // The label and the rest that read by the place's table follow: 3,200 is one Savrilium in the field, not two of
    // Nyx I's; 3,400 one Lindinium, not Savrilium + Bexalite; 2,000 Salvage, not Harvestable/Salvage - until the
    // place changes, or Nyx I's own rocks prove themselves again
    {
        SignatureAnalyzer at;
        atNyx1(at);
        auto first = [&](int signature) {
            const std::vector<AnalysisResult> results = at.analyzeSignature(signature);
            if (results.empty()) return std::string("-");
            return results[0].name + " x" + std::to_string(results[0].clusterSize) +
                   (results[0].inSelectedSystem ? "" : " (not here)");
        };
        const std::string ground3200 = first(3200), ground2000 = first(2000), ground3400 = first(3400);
        // ...the marker label's words over the 3,200 of his session (the signal marker's pin)
        auto label = [&](int signature) {
            const auto words = MarkerLabel::wordsFor(at.analyzeSignature(signature), at.outOfPlace());
            return words ? words->text : std::wstring();
        };
        const std::wstring groundLabel = label(3200);
        LookCheck look;
        for (int i = 0; i < KIND_LOOKS; i++) {
            RockStats asteroid = rockOf(FIELD[2]);
            judgeLook(look, at, asteroid);
        }
        const std::string field3200 = first(3200), field2000 = first(2000), field3400 = first(3400);
        const std::wstring fieldLabel = label(3200);
        for (int i = 0; i < KIND_LOOKS; i++) {
            RockStats copper = rockOf(GROUND[1]);
            judgeLook(look, at, copper);
        }
        const std::string back3200 = first(3200);
        for (int i = 0; i < KIND_LOOKS; i++) {
            RockStats asteroid = rockOf(FIELD[2]);
            judgeLook(look, at, asteroid);
        }
        standAt(at, placeByLogName("Nyx I", "Nyx"), false);
        const std::string anew3200 = first(3200);
        allPassed &= check(ground3200 == "Savrilium x2" && ground2000 == "Harvestable/Salvage x1" &&
                               ground3400 == "Savrilium + Bexalite x1" && field3200 == "Savrilium x1" &&
                               field2000 == "Salvage x1" && field3400 == "Lindinium x1" && back3200 == "Savrilium x2" &&
                               anew3200 == "Savrilium x2" && groundLabel == L"Savrilium \u00D72" &&
                               fieldLabel == L"Savrilium",
                           "the signatures at Nyx I read by the usual table once its rocks proved the usual kind: "
                           "3,200 one Savrilium (the marker label: Savrilium, not Savrilium x2), 3,400 Lindinium, "
                           "2,000 Salvage - Nyx I's own again after two looks of a ground rock, or a new place line");
    }

    // The rock-scan record: an asteroid at a place the log names Nyx I goes without a place and is sent (the
    // service keeps it with none, judged by the usual numbers like any rock); Nyx I's own keep the place, unsent
    {
        SignatureAnalyzer at;
        atNyx1(at);
        LookCheck look;
        RockStats asteroid = rockOf(FIELD[2]), copper = rockOf(GROUND[1]);
        for (int i = 0; i < KIND_LOOKS; i++) judgeLook(look, at, asteroid);
        judgeLook(look, at, copper);
        Recorder recorder;
        recorder.taken(asteroid, asteroid, 1797800000, "hyun", "Nyx - Nyx I");
        recorder.taken(copper, copper, 1797800060, "hyun", "Nyx - Nyx I");
        recorder.gone();
        const std::vector<Scan> kept = recorder.done();
        const bool record = kept.size() == 2 && kept[0].place.empty() && !kept[0].v5 && sendable(kept[0]) &&
                            kept[1].place == "Nyx - Nyx I" && kept[1].v5 && !sendable(kept[1]) &&
                            placeOfRock("Pyro - Monox", asteroid) == "Pyro - Monox" &&
                            body(std::vector<Scan>{kept[0]}, "3.1.1", 50000, "LIVE", "0123456789abcdef")
                                    .find("\"place\"") == std::string::npos;
        allPassed &= check(record, "rock scans: an asteroid at a place the log names Nyx I is kept and sent without a "
                                   "place; Nyx I's own rocks keep theirs and stay unsent");
    }
}

void checkCargoPack(bool& allPassed) {
    namespace C = SCMiner::CargoPack;
    const std::vector<int> all = {1, 2, 4, 8, 16, 24, 32};
    const auto boxes = [](const C::Load& l) {
        std::string s;
        for (auto it = l.boxes.rbegin(); it != l.boxes.rend(); ++it) {
            s += (s.empty() ? "" : " ") + std::to_string(it->second) + "x" + std::to_string(it->first);
        }
        return s;
    };
    // the Zeus CL as Ratjack's cargo grid sheet loads it: 2 x 32, 8 x 4, 16 x 2
    std::string name;
    const C::Load zeus = C::fit(C::gridsOf("RSI_Zeus_CL", nullptr, &name), all);
    // the Freelancer MAX: 120 in all, 64 where only the tall boxes are sold
    // (its rear grid is 3 high: one layer of them), 50 of it in three boxes
    const std::vector<C::Grid> max = C::gridsOf("MISC Freelancer MAX");
    const C::Load full = C::fit(max, all), tall = C::fit(max, {8, 16, 24, 32}), part = C::fit(max, all, 50);
    // the Cutlass Black takes 2s at most; a ship by the game's name, an
    // edition by the name it starts with
    const C::Load cutlass = C::fit(C::gridsOf("DRAK_Cutlass_Black"), all);
    const bool byName = !C::gridsOf("MISC Hull A").empty() && C::gridsOf("No Such Ship").empty() &&
                        C::gridsOf("Drake Caterpillar Best In Show Edition").size() == C::gridsOf("DRAK_Caterpillar").size();
    const bool ok = name == "RSI Zeus Mk II CL" && zeus.capacity == 128 && boxes(zeus) == "2x32 8x4 16x2" &&
                    full.capacity == 120 && full.scu == 120 && tall.capacity == 64 && boxes(tall) == "2x32" &&
                    part.scu == 50 && boxes(part) == "1x32 1x16 1x2" && cutlass.capacity == 46 &&
                    cutlass.boxes.rbegin()->first == 2 && byName && full.grids.size() == 3 && max[0].place == "rear" &&
                    full.grids[0].scu == 108 && full.grids[1].scu == 6 && full.grids[2].scu == 6 &&
                    part.grids[0].scu + part.grids[1].scu + part.grids[2].scu == 50;
    if (!ok) {
        std::cout << "    cargo: zeus " << zeus.capacity << " [" << boxes(zeus) << "] max " << full.capacity << " ["
                  << boxes(full) << "] tall " << tall.capacity << " [" << boxes(tall) << "] 50: " << part.scu << " ["
                  << boxes(part) << "] cutlass " << cutlass.capacity << " [" << boxes(cutlass) << "] names " << byName
                  << std::endl;
    }
    allPassed &= check(ok, "Cargo: a ship's grids from the game packed with the boxes sold - the Zeus CL as the "
                           "reference sheet loads it, a Freelancer MAX with tall boxes only, part of a hold in the "
                           "fewest boxes, grid by grid, the Cutlass's 2 SCU at most");

    // A ship that takes other modules: the Galaxy carries 64 SCU with its
    // Stock Module and 792 with its Cargo Module (512 in the module, 216 on
    // its lift); the Retaliator none with its Unladen modules, 74 with both
    // cargo modules, whose grids sit on their lifts. Grids that sit in an
    // item of the ship count too: the Centaurus's on its lift, the MOTH's at
    // its salvage fillers
    std::vector<std::string> galaxyTakes, retaliatorTakes, none;
    const C::Load stock = C::fit(C::gridsOf("RSI Galaxy", nullptr, nullptr, "", &galaxyTakes), all);
    const C::Load cargoModule = C::fit(C::gridsOf("RSI_Galaxy", nullptr, nullptr, "cargo module"), all);
    const C::Load unknownModule = C::fit(C::gridsOf("RSI Galaxy", nullptr, nullptr, "No Such Module"), all);
    const std::vector<C::Grid> unladen = C::gridsOf("Aegis Retaliator", nullptr, nullptr, "", &retaliatorTakes);
    const C::Load bothCargo =
        C::fit(C::gridsOf("AEGS_Retaliator", nullptr, nullptr, "Cargo Front Module + Cargo Rear Module"), all);
    const C::Load centaurus = C::fit(C::gridsOf("RSI Constellation Mk V Centaurus"), all);
    const C::Load moth = C::fit(C::gridsOf("ARGO_MOTH"), all);
    C::gridsOf("MISC Freelancer MAX", nullptr, nullptr, "", &none);
    const bool modules = stock.capacity == 64 && cargoModule.capacity == 792 && unknownModule.capacity == 64 &&
                         galaxyTakes == std::vector<std::string>{"Stock Module", "Cargo Module", "Med Bay Module"} &&
                         unladen.empty() && retaliatorTakes.size() == 4 && bothCargo.capacity == 74 &&
                         centaurus.capacity == 240 && moth.capacity == 224 && none.empty();
    if (!modules) {
        std::cout << "    modules: galaxy " << stock.capacity << " / " << cargoModule.capacity << " [" << boxes(cargoModule)
                  << "] / " << unknownModule.capacity << ", " << galaxyTakes.size() << " sets; retaliator "
                  << unladen.size() << " grids, " << retaliatorTakes.size() << " sets, " << bothCargo.capacity
                  << "; centaurus " << centaurus.capacity << ", moth " << moth.capacity << ", max " << none.size()
                  << std::endl;
    }
    allPassed &= check(modules, "Cargo: a ship's other modules - the Galaxy 64 SCU with its Stock Module, 792 with its "
                                "Cargo Module; the Retaliator 74 with both cargo modules -, and grids on a ship's lift "
                                "or salvage filler");

    // The blueprints' evidence file loses the other game's lines only where
    // it is read and written anew. A folder in its place (as a file another
    // program holds) fails both: the reading of the logs is not over, and the
    // next start reads them again and takes the lines out then.
    [&] {
        namespace fs = std::filesystem;
        using SCMiner::BlueprintLibrary;
        const TempFolder folder("bedrock_selftest_evidence_held");
        const fs::path data = folder.path() / "data", evidence = data / BlueprintLibrary::ARCHIVE_NAME;
        const fs::path gameLog = folder.path() / "LIVE" / "Game.log";
        const std::string ptuLine = gamelog::at("2026-10-01", "09:10:00") + gamelog::receivedBlueprint("Marlin");
        const std::string ownLine =
            gamelog::at("2026-10-02", "10:00:00") + gamelog::receivedBlueprint("Testudo Arms Nightveil");
        // a library whose logs were never checked for the other game's, and a
        // PTU log the launcher left in LIVE's folder
        writeFile(data / BlueprintLibrary::FILE_NAME, "payouts\t1\ntrades\t1\n");
        writeFile(folder.path() / "LIVE" / "logbackups" / "Game Build(11414557) 01 Oct 26 (09 00 00).log",
                  gamelog::at("2026-10-01", "09:00:00") + "[Trace] @env_session:  'ptu-sc-alpha-470-11414557'\n" +
                      ptuLine + "\n");
        std::error_code ec;
        fs::create_directories(evidence, ec);
        SCMiner::AppPaths::useDataFolder(data);
        bool notOver = false, over = false;
        {
            BlueprintLibrary lib;
            lib.load();
            SCMiner::ContractScan before;
            lib.feedLine(ptuLine, before);   // taken as LIVE's by an older library
            lib.setGameLog(gameLog);
            for (int i = 0; i < 5 && lib.historyPending(); i++) lib.poll();
            notOver = !lib.logsChecked() && lib.archived() == 1 && fs::is_directory(evidence, ec);
        }
        fs::remove_all(evidence, ec);
        writeFile(evidence, "# kept\n" + ptuLine + "\n" + ownLine + "\n");
        {
            BlueprintLibrary lib;
            lib.load();
            lib.setGameLog(gameLog);
            for (int i = 0; i < 5 && lib.historyPending(); i++) lib.poll();
            over = lib.logsChecked() && lib.archived() == 1;
        }
        SCMiner::AppPaths::useDataFolder({});
#ifdef _WIN32
        const std::string eol = "\r\n";   // as the text-mode stream before wrote it
#else
        const std::string eol = "\n";
#endif
        const std::string kept = readFile(evidence);
        allPassed &= check(notOver && over && kept == "# kept" + eol + ownLine + eol,
                           "Blueprint library: the other game's lines leave the evidence file only where it is read "
                           "and written anew - a folder in its place leaves the reading of the logs to the next start");
    }();

    // A save that cannot be written - a folder in the file's place - stays to
    // be done: the trades and the blueprint library are written by the next
    // save once the file can be, every line ended as the text-mode streams
    // before ended it
    [&] {
        namespace fs = std::filesystem;
        const TempFolder folder("bedrock_selftest_saves_held");
        auto linesAsBefore = [](const std::string& text) {
            size_t lines = 0, crlf = 0;
            for (size_t i = 0; i < text.size(); i++) {
                if (text[i] != '\n') continue;
                lines++;
                if (i > 0 && text[i - 1] == '\r') crlf++;
            }
#ifdef _WIN32
            return lines > 0 && crlf == lines;
#else
            return lines > 0 && crlf == 0;
#endif
        };
        std::error_code ec;
        const fs::path trades = folder.path() / SCMiner::TradeBook::FILE_NAME;
        fs::create_directories(trades, ec);
        SCMiner::TradeBook book;
        book.load(trades);
        book.line("<2026-09-28T11:37:34.512Z> [Notice] <CEntityComponentCommodityUIProvider::SendCommoditySellRequest> "
                  "Sending SShopCommoditySellRequest - playerId[1234567890123] shopId[9876543210987] "
                  "shopName[SCShop_Trdpst_Warehouse_OTLW_Int_A] kioskId[5555555555555] amount[1021440.000000] "
                  "resourceGUID[ca524406-0e3e-4d5e-baad-8a6c7b42054b] autoLoading[0] quantity[64] "
                  "transactionMode[ResourceContainer] Cargo Box Data:  [boxSize[2] | unitAmount[32]] "
                  "[Team_CoreGameplayFeatures][Shops][UI]",
                  "Levski");
        const bool tradesHeld = book.count() == 1 && !book.save();
        fs::remove(trades, ec);
        const bool tradesLater = book.save();
        const std::string tradesFile = readFile(trades);
        allPassed &= check(tradesHeld && tradesLater &&
                               tradesFile.find("\tSCShop_Trdpst_Warehouse_OTLW_Int_A\tLevski\t0") != std::string::npos &&
                               linesAsBefore(tradesFile),
                           "Trade book: a save that cannot be written (a folder in the file's place) stays to be done, "
                           "and the next one writes it, its line ends as before");

        const fs::path data = folder.path() / "data", library = data / SCMiner::BlueprintLibrary::FILE_NAME;
        fs::create_directories(library, ec);
        SCMiner::AppPaths::useDataFolder(data);
        int marlin = -1;
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT && marlin < 0; b++) {
            if (std::string(SCMiner::CRAFT_BLUEPRINTS[b].name) == "Marlin") marlin = b;
        }
        bool libraryHeld = false;
        {
            SCMiner::BlueprintLibrary lib;
            lib.load();
            lib.setByHand(marlin, true);
            libraryHeld = !lib.save();
            fs::remove(library, ec);
            lib.poll();
        }
        SCMiner::AppPaths::useDataFolder({});
        const std::string libraryFile = readFile(library);
        allPassed &= check(marlin >= 0 && libraryHeld && libraryFile.find("\tMarlin\thand") != std::string::npos &&
                               linesAsBefore(libraryFile),
                           "Blueprint library: a save that cannot be written (a folder in the file's place) is made "
                           "again by the next poll, its line ends as before");
    }();
    checkRocksByTheirFigures(allPassed);
    [&] {
        // The kiosk's tooltip read as the app's look reads it (readKioskTooltipOf), the self-test's and
        // --fabricator's read too: at the pointer only where it is on the picture. The PTU's Demeco tooltip
        // put in the screen's top left corner, its arrow's tip at 0,0.
        SCMiner::TextLineReader* const lines = panelLines();
        const cv::Mat ptu = testPicture("fabricator/ptu_tooltips.png", L"SELFTEST_FABRICATOR_PTU");
        bool corner = lines && ptu.cols == 471 && ptu.rows == 1658;
        if (corner) {
            cv::Mat screen(1440, 5120, CV_8UC3, cv::Scalar::all(0));
            ptu(cv::Rect(50, 50, 421, 139)).copyTo(screen(cv::Rect(0, 0, 421, 139)));
            const SCMiner::KioskReading on = SCMiner::readFabricatorKiosk(screen, cv::Point(0, 0), *lines);
            const SCMiner::KioskReading off = SCMiner::readFabricatorKiosk(screen, cv::Point(-1, -1), *lines);
            corner = on.tooltip.blueprint == blueprintRow("Demeco LMG Battery (100 cap)") && !off.tooltip.found;
        }
        allPassed &= check(corner, "Fabricator: a kiosk's tooltip read at the pointer only where the pointer is on the "
                                   "picture, as the app's look reads it - the PTU's Demeco tooltip in the screen's top "
                                   "left corner read with the pointer at 0,0, none with it one pixel off");
    }();
    {
        // A moment's local date as one number (localDate): the day walletDays counts a session to and the bar
        // walletPeriodSums counts that day to. Later dates larger across a year's end too.
        std::tm eve{};
        eve.tm_year = 2026 - 1900;
        eve.tm_mon = 11;
        eve.tm_mday = 31;
        eve.tm_hour = 23;
        eve.tm_min = 59;
        eve.tm_sec = 59;
        eve.tm_isdst = -1;
        const long long last = static_cast<long long>(std::mktime(&eve));
        const std::tm clock = SCMiner::localClock(last);
        allPassed &= check(clock.tm_mday == 31 && clock.tm_hour == 23 && clock.tm_min == 59 &&
                               SCMiner::localDate(last - 23 * 3600) == SCMiner::localDate(last) &&
                               SCMiner::localDate(last + 1) > SCMiner::localDate(last) &&
                               SCMiner::localDate(last + 1) == SCMiner::localDate(last + 24 * 3600 - 1),
                           "Wallet: a moment's local date as one number - the same through New Year's Eve, larger "
                           "from midnight on, the same through New Year's Day");
    }
    {
        // TextTools' starts and ends with: an empty head or tail is in every text, a longer one in none; a name
        // kept on one line of a file
        namespace Text = SCMiner::TextTools;
        allPassed &= check(Text::startsWith("Contract: Ship Mined Ore", "Contract: ") && Text::startsWith("Sold", "") &&
                               Text::startsWith("", "") && !Text::startsWith("Sold", "Sold ") &&
                               !Text::startsWith("", "S") && Text::endsWith("Pyro Gateway", " Gateway") &&
                               Text::endsWith(" Gateway", " Gateway") && Text::endsWith("", "") &&
                               !Text::endsWith("Gateway", " Gateway") && !Text::endsWith("Quantainium (Raw)", "(Ore)") &&
                               Text::oneLine("Wide\r\nForest\nStation\r") == "Wide  Forest Station " &&
                               Text::oneLine("ARC-L1\t\xC2\xB7") == "ARC-L1\t\xC2\xB7",
                           "Text tools: a text starts or ends with another - an empty one always, a longer one never; "
                           "a name kept on one line - each CR and LF a space, every other byte as it is");
    }
    {
        // TextTools' case of one byte, as its texts': A to Z and a to z turned, every other of the 256 bytes as it is
        namespace Text = SCMiner::TextTools;
        bool asTexts = true;
        for (int b = 0; b < 256; b++) {
            const char c = static_cast<char>(b);
            asTexts &= Text::upperAscii(c) == Text::upperAscii(std::string(1, c))[0] &&
                       Text::lowerAscii(c) == Text::lowerAscii(std::string(1, c))[0];
        }
        allPassed &= check(asTexts && Text::upperAscii('q') == 'Q' && Text::lowerAscii('Q') == 'q' &&
                               Text::upperAscii('{') == '{' && Text::lowerAscii('@') == '@' &&
                               Text::upperAscii('\xE4') == '\xE4' && Text::lowerAscii('\xC4') == '\xC4',
                           "Text tools: one byte's case as a text's - a to z and A to Z turned, every other byte of "
                           "the 256 as it is");
    }
    {
        // The processes by name on a made-up /proc (GameFiles::procOf): every folder named by a pid whose comm is
        // one of the names - the game's and its launcher's, as gameRunning asks under Linux
        namespace fs = std::filesystem;
        const TempFolder folder("bedrock_selftest_proc_of");
        const fs::path proc = folder.path();
        const auto process = [&](const char* id, const char* comm) {
            std::error_code ec;
            fs::create_directories(proc / id, ec);
            writeFile(proc / id / "comm", std::string(comm) + "\n");
        };
        process("412", "StarCitizen.exe");
        process("77", "StarCitizen_Lau");
        process("90", "bash");
        process("self", "StarCitizen.exe");
        process("5120", "StarCitizen.exe");
        std::vector<std::string> named;
        for (const fs::path& p : SCMiner::GameFiles::procOf({"StarCitizen.exe", "StarCitizen_Lau"}, proc)) {
            named.push_back(SCMiner::GameFiles::textOf(p.filename()));
        }
        std::sort(named.begin(), named.end());
        allPassed &= check(named == std::vector<std::string>{"412", "5120", "77"} &&
                               SCMiner::GameFiles::procOf({"StarCitizen.exe"}, proc / "none").empty(),
                           "Game files: the processes by name on a made-up /proc - each folder named by a pid whose "
                           "comm is one of the names, none where there is no /proc");
    }
}

}  // namespace selftest_detail
