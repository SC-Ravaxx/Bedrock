// UEX: the token, prices, marketplace, shops, directory, the reports and the
// account. The Datarunner is in DatarunnerService.cpp.
#include "AppInternal.h"
#include "ShopSearch.h"
#include "Lang.h"
#include "SaleCheck.h"
#include "WholeFile.h"

namespace SCMiner {

// UEX's API, at the address its documentation gives (api.uexcorp.space answers too)
static const char* const UEX_API = "https://api.uexcorp.uk/2.0/";
namespace app_detail {

// Bedrock's app token for UEX: uex_token.dat beside the program, which the
// build writes out of uex_token.txt and a release carries (CMakeLists.txt).
// Read once; "" without the file - a build that asks UEX anonymously.
std::string uexToken() {
    static const std::string token = [] {
        std::ifstream in(AppPaths::program() / "uex_token.dat");
        std::string line;
        if (!in || !std::getline(in, line)) return std::string();
        return UexReports::unmixAppToken(line);
    }();
    return token;
}

// How long ago a file was written, in seconds; -1 where there is none
long long secondsSinceWritten(const std::filesystem::path& file) {
    std::error_code ec;
    const auto written = std::filesystem::last_write_time(file, ec);
    if (ec) return -1;
    const auto since = std::filesystem::file_time_type::clock::now() - written;
    return (long long)std::chrono::duration_cast<std::chrono::seconds>(since).count();
}
}  // namespace app_detail

static std::string wholeFile(const std::filesystem::path& file) {
    std::string text;
    WholeFile::read(file, text);
    return text;
}

// Written beside it and moved into place: a run that ends halfway leaves the
// list that was kept, not half a new one
static void keepFile(const std::filesystem::path& file, const std::string& bytes) {
    const std::filesystem::path fresh = file.string() + ".new";
    {
        std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return;
        out.write(bytes.data(), (std::streamsize)bytes.size());
        if (!out) return;
    }
    std::error_code ec;
    std::filesystem::rename(fresh, file, ec);
}

// The header that carries Bedrock's app token to UEX
static std::string uexAuthHeader(const std::string& token) { return "Authorization: Bearer " + token; }

// One question to UEX's API with Bedrock's app token, and once more without
// it where UEX turns the token away. `withoutToken`, where given: true on the
// way in asks without the token; set true where UEX turned it away - a run
// that was refused once asks without it from then on (loadUex).
static bool uexAsk(const std::string& path, std::string& body, std::string& why, bool* withoutToken = nullptr) {
    std::vector<std::string> headers;
    if (const std::string token = uexToken(); !token.empty() && !(withoutToken && *withoutToken)) {
        headers.push_back(uexAuthHeader(token));
    }
    if (httpsGet(std::string(UEX_API) + path, headers, body, why)) return true;
    if (headers.empty() || (why != "Server responded 401" && why != "Server responded 403")) return false;
    if (withoutToken) *withoutToken = true;
    why.clear();
    return httpsGet(std::string(UEX_API) + path, {}, body, why);
}

// The Ore Finder's prices, off the UI thread: two lists of a megabyte each,
// fetched and read. Each is the one kept in uex\ while that is young enough -
// the price list for half an hour, the terminal list for a week - and UEX's
// after that. One that cannot be fetched leaves the one kept in place,
// however old: an old price says its age, a missing one says nothing.
Application::UexOutcome Application::loadUex(const std::filesystem::path& folder) {
    UexOutcome out;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const std::filesystem::path pricesFile = folder / "prices.json";
    const std::filesystem::path terminalsFile = folder / "terminals.json";
    const long long now = (long long)std::time(nullptr);
    // A token UEX no longer takes is answered 403, "Invalid bearer token.",
    // where the same question without one is answered in full - so a token
    // withdrawn must not cost every Bedrock its prices: asked again without
    // (uexAsk), and for the rest of this run (out.tokenRefused)

    // The terminals first: the prices are read against them for the places
    std::string terminalsWhy;
    const std::string terminals =
        uexListCached(terminalsFile, "terminals", 7ll * 24 * 3600, terminalsWhy, &out.tokenRefused);
    if (terminals.empty()) out.placesNote = "No terminal list: " + terminalsWhy;

    // ...the commodities, for the plugins: which goods are illegal - kept a
    // week, the file UEX reports read too
    std::string commoditiesWhy;
    const std::string commodities =
        uexListCached(folder / "commodities.json", "commodities", 7ll * 24 * 3600, commoditiesWhy);

    // ...the vehicles, for the plugins that plan cargo: kept a week
    {
        std::string vehiclesWhy;
        const std::string body = uexListCached(folder / "vehicles.json", "vehicles", 7ll * 24 * 3600, vehiclesWhy);
        auto vehicles = std::make_shared<std::vector<UexVehicle>>();
        if (!body.empty() && readUexVehicles(body, *vehicles, vehiclesWhy) && !vehicles->empty()) out.vehicles = vehicles;
    }

    const long long pricesAge = secondsSinceWritten(pricesFile);
    auto prices = std::make_shared<UexPrices>();
    std::string why;
    if (pricesAge >= 0 && pricesAge < UEX_PRICES_MINUTES * 60 &&
        prices->read(wholeFile(pricesFile), terminals, now, why, commodities)) {
        out.prices = prices;
        out.fetchedAt = now - pricesAge;
        return out;
    }
    std::string body;
    why.clear();
    if (uexAsk("commodities_prices_all", body, why, &out.tokenRefused) && prices->read(body, terminals, now, why, commodities)) {
        keepFile(pricesFile, body);
        out.prices = prices;
        out.fetchedAt = now;
        return out;
    }
    out.note = why;
    if (pricesAge >= 0) {
        auto kept = std::make_shared<UexPrices>();
        std::string skip;
        if (kept->read(wholeFile(pricesFile), terminals, now, skip, commodities)) {
            out.prices = kept;
            out.fetchedAt = now - pricesAge;
        }
    }
    return out;
}

// Collects an answer that has come, and asks when the Ore Finder is open, a plugin wants them or a sale in LIVE's
// wallet waits for its check (SaleCheck.h) - and the prices are half an hour old, or there are none yet
void Application::serviceUex() {
    if (!gui_) return;
    if (!uexPushed_) {
        uexPushed_ = true;
        gui_->setUexPrices(uexWanted_, nullptr, 0, "");
    }
    if (uexJob_.ready()) {
        // (an exception in the job: no prices, and why - as a fetch that failed says)
        std::string why;
        const std::optional<UexOutcome> came = uexJob_.take("[uex] prices", &why);
        UexOutcome done = came.value_or(UexOutcome{});
        if (!came) done.note = why;
        if (done.prices) {
            uexPrices_ = done.prices;
            uexFetchedAt_ = done.fetchedAt;
        }
        if (done.vehicles) uexVehicles_ = done.vehicles;
        uexNote_ = done.note;
        std::cout << "\nUEX prices: "
                  << (uexPrices_ ? std::to_string(((long long)std::time(nullptr) - uexFetchedAt_) / 60) + " min old"
                                 : std::string("none"))
                  << (uexNote_.empty() ? "" : " - " + uexNote_)
                  << (done.placesNote.empty() ? "" : " - " + done.placesNote)
                  << (done.tokenRefused ? " (UEX turned the app token away; asked without it)" : "") << std::endl;
        gui_->setUexPrices(uexWanted_, uexPrices_, uexFetchedAt_, uexNote_);
    }
    // ...and to the plugins that read them (hauling)
    if (plugins_) plugins_->setUex(uexWanted_ ? uexPrices_ : nullptr, uexFetchedAt_, uexWanted_ ? uexVehicles_ : nullptr);
    const bool pluginsWant = plugins_ && plugins_->wantsUex(gui_->pluginPagesOpen());
    const long long age = uexPrices_ ? (long long)std::time(nullptr) - uexFetchedAt_ : -1;
    const bool walletWants = walletWantsUexPrices(walletChannel_, !walletSalesWaiting_.empty(), age, uexWanted_);
    if (!uexWanted_ || uexJob_.busy() || !(gui_->plannerOpen() || pluginsWant || walletWants)) return;
    if (uexPrices_ && age >= 0 && age < UEX_PRICES_MINUTES * 60) return;
    const auto now = std::chrono::steady_clock::now();
    if (uexTried_ && now - uexTriedAt_ < std::chrono::minutes(uexNote_.empty() ? 1 : UEX_RETRY_MINUTES)) return;
    uexTried_ = true;
    uexTriedAt_ = now;
    const std::filesystem::path folder = AppPaths::data() / "uex";
    uexJob_.start([folder]() { return loadUex(folder); });
}
namespace app_detail {

// A list of UEX's, the one kept in `file` while it is younger than `maxAge`
// seconds, else fetched (and kept); the one kept, however old, where it
// cannot be. "" and `why` when there is neither.
std::string uexListCached(const std::filesystem::path& file, const char* endpoint, long long maxAge,
                                 std::string& why, bool* withoutToken) {
    std::string kept = wholeFile(file);
    const long long age = secondsSinceWritten(file);
    if (!kept.empty() && age >= 0 && age < maxAge) return kept;
    std::string body;
    bool fetched = uexAsk(endpoint, body, why, withoutToken);
    JsonValue answer;
    if (fetched && (!parseJson(body, answer, why) || answer.textOr("status") != "ok")) {
        fetched = false;
        if (why.empty()) why = englishNote(TR_NOOP("UEX responded: {0}"), {answer.textOr("status", TR_NOOP("nothing"))});
    }
    if (fetched) {
        keepFile(file, body);
        return body;
    }
    return kept;
}
}  // namespace app_detail

std::string Application::uexTokenForProbe() { return uexToken(); }

std::string Application::uexMarketForProbe(const std::filesystem::path& folder, const std::string& ore) {
    const auto started = std::chrono::steady_clock::now();
    const UexMarketAnswer answer = loadUexMarket(folder, ore, nullptr);
    const long long ms = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - started).count();
    if (!answer.listings) return ore + ": no listings - " + answer.note + "\n";
    const long long now = (long long)std::time(nullptr);
    int buying = 0, selling = 0;
    for (const UexListing& listing : *answer.listings) (listing.buying ? buying : selling)++;
    std::string out = ore + ": " + std::to_string(buying) + " buying, " + std::to_string(selling) + " selling; " +
                      std::to_string(ms) + " ms\n";
    int shown = 0;
    for (const UexListing& listing : *answer.listings) {
        if (!listing.buying || shown >= 4) continue;
        shown++;
        out += "    buys " + (listing.quality > 0 ? "Q" + std::to_string(listing.quality) + " " : std::string()) +
               "for " + std::to_string((long long)listing.price) + " / " + listing.unit + ", posted " +
               std::to_string((now - listing.added) / 86400) + " d ago, renewed " +
               std::to_string((now - listing.renewed) / 86400) + " d ago\n";
    }
    return out;
}

// The marketplace's listings of one ore, both ways, off the UI thread - and
// the marketplace's items first where they are not known yet (kept a day)
Application::UexMarketAnswer Application::loadUexMarket(const std::filesystem::path& folder, const std::string& ore,
                                                       std::shared_ptr<const std::map<std::string, int>> items) {
    UexMarketAnswer out;
    out.ore = ore;
    std::string why;
    if (!items) {
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        const std::string list =
            uexListCached(folder / "market_items.json", "marketplace_prices_averages_all", 24ll * 3600, why);
        auto read = std::make_shared<std::map<std::string, int>>();
        if (list.empty() || !UexMarket::readItems(list, *read, why)) {
            out.note = englishNote(TR_NOOP("Marketplace items: {0}"), {why});
            return out;
        }
        out.items = read;
        items = read;
    }
    const int item = UexMarket::itemFor(*items, ore);
    if (!item) {
        out.listings = std::make_shared<std::vector<UexListing>>();
        out.note = englishNote(TR_NOOP("No {0} on the marketplace"), {ore});
        return out;
    }
    const long long now = (long long)std::time(nullptr);
    auto listings = std::make_shared<std::vector<UexListing>>();
    for (const char* operation : {"buy", "sell"}) {
        std::string body;
        why.clear();
        if (!uexAsk("marketplace_listings?id_item=" + std::to_string(item) + "&operation=" + operation, body, why)) {
            out.note = why;
            return out;
        }
        std::vector<UexListing> read;
        if (!UexMarket::readListings(body, now, read, why)) {
            out.note = why;
            return out;
        }
        listings->insert(listings->end(), read.begin(), read.end());
    }
    out.listings = listings;
    return out;
}

HttpAnswer Application::postToUex(const std::string& url, const std::string& token, const std::string& key,
                                  const std::string& body, UexSent& sent) {
    HttpAnswer answer;
    const std::vector<std::string> headers = {uexAuthHeader(token), "secret-key: " + key, "Content-Type: application/json"};
    if (!httpsPost(url, headers, body, answer)) return answer;
    sent.answered = true;
    sent.httpStatus = answer.status;
    sent.said = UexReports::verdict(answer.status, answer.body, &sent.user);
    sent.keyTrouble = UexReports::keyTrouble(answer.status, answer.body);
    sent.accountTrouble = UexReports::accountTrouble(answer.status, answer.body);
    return answer;
}

// The player's conversations and notifications, with their key - off the UI
// thread. Null where UEX would not answer.
std::shared_ptr<UexThreads> Application::loadUexThreads(const std::string& key) {
    const std::string token = uexToken();
    std::vector<std::string> headers = {"secret-key: " + key};
    if (!token.empty()) headers.push_back(uexAuthHeader(token));
    std::string body, why;
    auto threads = std::make_shared<UexThreads>();
    if (!httpsGet(std::string(UEX_API) + "marketplace_negotiations", headers, body, why) ||
        !UexMarket::readNegotiations(body, *threads, why)) {
        std::cout << "\nUEX conversations: " << why << std::endl;
        return nullptr;
    }
    if (!threads->hashByListing.empty() && httpsGet(std::string(UEX_API) + "user_notifications", headers, body, why)) {
        UexMarket::readNotifications(body, *threads);
    }
    return threads;
}

// Collects listings that have come, and asks for the next ore wanted: the
// UEX tab's first, then the rock's good parts - one at a time, each ore
// again only after ten minutes
void Application::serviceUexMarket() {
    if (!gui_) return;
    if (uexMarketJob_.ready()) {
        // (an exception in the job: nothing to show - the ore is asked again in ten minutes)
        UexMarketAnswer done = uexMarketJob_.take("[uex] marketplace").value_or(UexMarketAnswer{});
        if (done.items) uexMarketItems_ = done.items;
        if (done.listings || !done.note.empty()) {
            gui_->setUexMarket(done.ore, done.listings, (long long)std::time(nullptr), done.note);
        }
    }
    // the player's conversations, with their key, while the UEX tab is up
    if (uexThreadsJob_.ready()) {
        auto threads = uexThreadsJob_.take("[uex] conversations").value_or(nullptr);
        if (threads) gui_->setUexThreads(std::move(threads));
    }
    if (uexWanted_ && !uexKey_.empty() && !uexKeyTrouble_ && !uexThreadsJob_.busy() &&
        !gui_->uexMarketWanted().empty() &&
        (!uexThreadsEver_ || std::chrono::steady_clock::now() - uexThreadsAsked_ > std::chrono::minutes(2))) {
        uexThreadsEver_ = true;
        uexThreadsAsked_ = std::chrono::steady_clock::now();
        const std::string key = uexKey_;
        uexThreadsJob_.start([key]() { return loadUexThreads(key); });
    }
    if (!uexWanted_ || uexMarketJob_.busy()) return;
    const auto now = std::chrono::steady_clock::now();
    auto due = [&](const std::string& ore) {
        const auto asked = uexMarketAsked_.find(ore);
        return asked == uexMarketAsked_.end() || now - asked->second >= std::chrono::minutes(UEX_MARKET_MINUTES);
    };
    std::string next;
    const std::string tab = gui_->uexMarketWanted();
    if (!tab.empty() && due(tab)) next = tab;
    for (const std::string& ore : uexRockOres_) {
        if (next.empty() && due(ore)) next = ore;
    }
    if (next.empty()) return;
    uexMarketAsked_[next] = now;
    const std::filesystem::path folder = AppPaths::data() / "uex";
    const auto items = uexMarketItems_;
    uexMarketJob_.start([folder, next, items]() { return loadUexMarket(folder, next, items); });
}

// The shops of the gadgets, the laser heads and the modules, off the UI
// thread: three lists of UEX's (a tenth, a quarter and four tenths of a
// megabyte), each the one kept in uex\ while it is younger than half a day.
// A list that cannot be fetched is the one kept, however old; with one of
// them neither, nothing and why - a shop list short of a category would
// say its items are sold nowhere. keptOnly: the three kept, whatever their
// age, and UEX not asked - nothing where one of them is missing.
Application::UexShopsOutcome Application::loadUexShops(const std::filesystem::path& folder, bool keptOnly) {
    UexShopsOutcome out;
    out.keptOnly = keptOnly;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    auto shops = std::make_shared<UexShops>();
    for (const int category : {28, 29, 30}) {
        const std::string number = std::to_string(category);
        const std::string endpoint = "items_prices?id_category=" + number;
        const std::filesystem::path file = folder / ("items_prices_" + number + ".json");
        std::string why;
        const std::string list =
            keptOnly ? wholeFile(file) : uexListCached(file, endpoint.c_str(), UEX_SHOPS_HOURS * 3600ll, why);
        if (list.empty()) {
            out.note = keptOnly ? std::string(TR_NOOP("none kept")) : why.empty() ? std::string(TR_NOOP("UEX sent nothing")) : why;
            return out;
        }
        if (!shops->read(list, why)) {
            out.note = why;
            return out;
        }
        if (!why.empty()) out.note = why;   // not fetched: the one kept was read
    }
    out.shops = shops;
    return out;
}

// Collects the shops that have come, and asks for them from the start - not
// first when the Gear page opens, which then waited on UEX. First the
// lists kept from before, whatever their age and without asking UEX, so
// the page has them at once; then each list as uexListCached has it,
// fetched where it is half a day old; again once what came is half a day
// old - and after a failure every UEX_RETRY_MINUTES
void Application::serviceUexShops() {
    if (!gui_) return;
    if (uexShopsJob_.ready()) {
        // (an exception in the job: no shops for what was asked - the lists kept are read first, then fetched -,
        // and why, as a fetch that failed says)
        std::string why;
        const std::optional<UexShopsOutcome> came = uexShopsJob_.take("[uex] shops", &why);
        UexShopsOutcome done = came.value_or(UexShopsOutcome{});
        if (!came) {
            done.note = why;
            done.keptOnly = !uexShopsKeptRead_;
        }
        if (done.keptOnly) {
            // what there was before: shown while the fresh ones are fetched,
            // and nothing said where none was kept
            uexShopsKeptRead_ = true;
            if (done.shops) {
                uexShops_ = done.shops;
                std::cout << "\nUEX shops: " << uexShops_->itemCount() << " items kept from before" << std::endl;
                gui_->setGearShops(uexShops_, "");
            }
        } else {
            if (done.shops) uexShops_ = done.shops;
            uexShopsNote_ = done.note;
            std::cout << "\nUEX shops: "
                      << (uexShops_ ? std::to_string(uexShops_->itemCount()) + " items" : std::string("none"))
                      << (uexShopsNote_.empty() ? "" : " - " + uexShopsNote_) << std::endl;
            gui_->setGearShops(uexShops_, uexShopsNote_);
        }
    }
    if (!uexWanted_ || uexShopsJob_.busy()) return;
    const std::filesystem::path folder = AppPaths::data() / "uex";
    if (!uexShopsKeptRead_) {
        uexShopsJob_.start([folder]() { return loadUexShops(folder, true); });
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (uexShopsTried_) {
        const bool fresh = uexShops_ && uexShopsNote_.empty();
        if (now - uexShopsTriedAt_ < (fresh ? std::chrono::minutes(UEX_SHOPS_HOURS * 60)
                                            : std::chrono::minutes(UEX_RETRY_MINUTES))) {
            return;
        }
    }
    uexShopsTried_ = true;
    uexShopsTriedAt_ = now;
    uexShopsJob_.start([folder]() { return loadUexShops(folder); });
}

// UEX's ship prices are fetched again at most this often: a ship's price moves
// with a patch, not within an evening
static constexpr long long UEX_SHIP_PRICES_HOURS = 1;

// UEX's ship purchase prices for the Wallet's savings goal, off the UI thread:
// the list kept in uex\ while it is younger than UEX_SHIP_PRICES_HOURS, else
// UEX's (a twentieth of a megabyte on 19 Dec 2026); the one kept, however
// old, where UEX cannot be asked
Application::GoalShipsOutcome Application::loadUexShipPrices(const std::filesystem::path& folder) {
    GoalShipsOutcome out;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    std::string why;
    const std::string list = uexListCached(folder / "vehicles_purchases_prices.json", "vehicles_purchases_prices_all",
                                           UEX_SHIP_PRICES_HOURS * 3600, why);
    auto ships = std::make_shared<std::vector<GoalItem>>();
    if (list.empty() || !readUexShipPrices(list, *ships, why)) {
        out.note = why.empty() ? std::string(TR_NOOP("UEX sent nothing")) : why;
        return out;
    }
    out.ships = ships;
    out.note = why;   // not fetched: the one kept was read
    return out;
}

// Collects the ship prices that have come, and asks for them while the
// goal's picker is up on Ship: once, and again after UEX_SHIP_PRICES_HOURS -
// after a failure every UEX_RETRY_MINUTES
void Application::serviceWalletGoalShips() {
    if (!gui_) return;
    if (goalShipsJob_.ready()) {
        // (an exception in the job: no list, and why - as a fetch that failed says)
        std::string why;
        const std::optional<GoalShipsOutcome> came = goalShipsJob_.take("[uex] ship prices", &why);
        GoalShipsOutcome done = came.value_or(GoalShipsOutcome{});
        if (!came) done.note = why;
        std::cout << "\nUEX ship prices: " << (done.ships ? std::to_string(done.ships->size()) + " ships" : std::string("none"))
                  << (done.note.empty() ? "" : " - " + done.note) << std::endl;
        // (a list that came stays where a later ask brings none)
        goalShipsFailed_ = !done.ships;
        if (done.ships || !goalShipsCame_) gui_->setWalletGoalShips(done.ships, done.note);
        goalShipsCame_ = goalShipsCame_ || done.ships;
    }
    if (!uexWanted_ || goalShipsJob_.busy() || !gui_->walletGoalShipsWanted()) return;
    const auto now = std::chrono::steady_clock::now();
    if (goalShipsAsked_ && now - goalShipsAskedAt_ < (goalShipsFailed_ ? std::chrono::minutes(UEX_RETRY_MINUTES)
                                                                       : std::chrono::minutes(UEX_SHIP_PRICES_HOURS * 60))) {
        return;
    }
    goalShipsAsked_ = true;
    goalShipsAskedAt_ = now;
    const std::filesystem::path folder = AppPaths::data() / "uex";
    goalShipsJob_.start([folder]() { return loadUexShipPrices(folder); });
}

// The Shops page's lists, off the UI thread, read into its catalogue there
// (items_prices_all is 6.4 MB): each the one kept in uex\\ while it is young
// enough - the two price lists SHOPS_PAGE_HOURS, the rest a week -, else
// UEX's; the one kept, however old, where it cannot be asked. Without one it
// needs, nothing and why; vehicles.json only gives ships their full names.
// keptOnly: those kept, whatever their age, and UEX not asked.
Application::ShopListsOutcome Application::loadShopLists(const std::filesystem::path& folder, bool keptOnly) {
    ShopListsOutcome out;
    out.keptOnly = keptOnly;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    constexpr long long halfDay = SHOPS_PAGE_HOURS * 3600ll, week = 7ll * 24 * 3600;
    struct List {
        std::string ShopCatalogue::Lists::*into;
        const char* file;
        const char* endpoint;
        long long maxAge;
        bool needed;
    };
    const List wanted[] = {
        {&ShopCatalogue::Lists::items, "items_prices_all.json", "items_prices_all", halfDay, true},
        {&ShopCatalogue::Lists::categories, "categories.json", "categories", week, true},
        {&ShopCatalogue::Lists::terminals, "terminals.json", "terminals", week, true},
        {&ShopCatalogue::Lists::shipPrices, "vehicles_purchases_prices.json", "vehicles_purchases_prices_all",
         halfDay, true},
        {&ShopCatalogue::Lists::vehicles, "vehicles.json", "vehicles", week, false},
    };
    ShopCatalogue::Lists lists;
    for (const List& list : wanted) {
        std::string why;
        std::string& text = lists.*list.into;
        text = keptOnly ? wholeFile(folder / list.file)
                        : uexListCached(folder / list.file, list.endpoint, list.maxAge, why);
        if (text.empty() && list.needed) {
            out.note = keptOnly ? std::string(TR_NOOP("none kept"))
                       : why.empty() ? std::string(TR_NOOP("UEX sent nothing")) : why;
            return out;
        }
        if (!why.empty()) out.note = why;   // not fetched: the one kept is read
    }
    auto catalogue = std::make_shared<ShopCatalogue>();
    std::string why;
    if (catalogue->read(lists, why)) {
        out.catalogue = catalogue;
    } else {
        out.note = why;
    }
    return out;
}

// Once the Shops page has been opened: collects the catalogue that has come
// and reads or asks for the next - first the lists kept from before, then as
// shopListsDue has it
void Application::serviceShopLists() {
    if (!gui_) return;
    if (shopListsJob_.ready()) {
        // (an exception in the job: nothing new, and why - as a fetch that failed says)
        std::string why;
        const std::optional<ShopListsOutcome> came = shopListsJob_.take("[uex] shop lists", &why);
        ShopListsOutcome done = came.value_or(ShopListsOutcome{});
        if (!came) done.note = why;
        if (done.catalogue) shopCatalogue_ = done.catalogue;
        // (nothing said where none was kept: they are asked for next)
        if (came && done.keptOnly) done.note.clear();
        else shopListsFailed_ = !done.catalogue || !done.note.empty();
        std::cout << "\nUEX shop lists: "
                  << (shopCatalogue_ ? std::to_string(shopCatalogue_->entries().size()) + " entries" : std::string("none"))
                  << (done.keptOnly ? " kept from before" : "") << (done.note.empty() ? "" : " - " + done.note)
                  << std::endl;
        gui_->setShopCatalogue(shopCatalogue_, done.note);
    }
    const bool opened = gui_->shopsPageOpened();
    if (!uexWanted_ || shopListsJob_.busy()) return;
    const std::filesystem::path folder = AppPaths::data() / "uex";
    if (opened && !shopListsKeptRead_) {
        shopListsKeptRead_ = true;
        shopListsJob_.start([folder]() { return loadShopLists(folder, true); });
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (!shopListsDue(opened, shopListsAsked_, shopListsFailed_, now - shopListsAskedAt_,
                      std::chrono::minutes(UEX_RETRY_MINUTES))) {
        return;
    }
    shopListsAsked_ = true;
    shopListsAskedAt_ = now;
    shopListsJob_.start([folder]() { return loadShopLists(folder); });
}

// UEX's ids for what is reported, off the UI thread: its terminals,
// commodities and refining methods, each kept a week
std::shared_ptr<UexDirectory> Application::loadUexDirectory(const std::filesystem::path& folder) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const long long week = 7ll * 24 * 3600;
    std::string why;
    const std::string terminals = uexListCached(folder / "terminals.json", "terminals", week, why);
    const std::string commodities = uexListCached(folder / "commodities.json", "commodities", week, why);
    const std::string methods = uexListCached(folder / "methods.json", "refineries_methods", week, why);
    auto directory = std::make_shared<UexDirectory>();
    if (terminals.empty() || commodities.empty() || methods.empty() ||
        !directory->read(terminals, commodities, methods, why)) {
        std::cout << "\nUEX reports: UEX's lists could not be read - " << why << std::endl;
        return nullptr;
    }
    return directory;
}

void Application::askUexDirectory() {
    if (uexDirectory_ || uexDirectoryJob_.busy()) return;
    const auto now = std::chrono::steady_clock::now();
    if (uexDirectoryAsked_ && now - uexDirectoryTried_ <= std::chrono::minutes(UEX_RETRY_MINUTES)) return;
    uexDirectoryAsked_ = true;
    uexDirectoryTried_ = now;
    const std::filesystem::path folder = AppPaths::data() / "uex";
    uexDirectoryJob_.start([folder]() { return loadUexDirectory(folder); });
}

void Application::readUexReported() {
    if (uexReportedRead_) return;
    uexReportedRead_ = true;
    std::ifstream in(AppPaths::data() / "uex" / "reported.txt");
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        uexReported_.insert(line);
        // a Datarunner report's rows: UEX's five minutes, over a restart
        Datarunner::Sent sent;
        if (Datarunner::readSentKey(line, sent)) datarunnerSent_.push_back(sent);
    }
}

// Done, and so never again - kept for the next start. The newest 600 are
// kept; anything older is long past the two minutes a trade is reported in.
void Application::rememberUexReported(const std::string& key) {
    readUexReported();
    if (!uexReported_.insert(key).second) return;
    std::error_code ec;
    const std::filesystem::path folder = AppPaths::data() / "uex";
    std::filesystem::create_directories(folder, ec);
    std::ofstream out(folder / "reported.txt", std::ios::app);
    out << key << "\n";
    if (uexReported_.size() > 1200) {
        // written anew with the newest only: the file is in order, the set is not
        std::ifstream in(folder / "reported.txt");
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty()) lines.push_back(line);
        }
        in.close();
        if (lines.size() > 600) lines.erase(lines.begin(), lines.end() - 600);
        std::ofstream fresh(folder / "reported.txt", std::ios::trunc);
        for (const std::string& kept : lines) fresh << kept << "\n";
        uexReported_ = std::set<std::string>(lines.begin(), lines.end());
    }
}

void Application::reportRefineryJob(const UexRefineryJob& job) {
    if (uexReportSince_ <= 0 || uexKey_.empty() || uexKeyTrouble_) return;
    if (job.placed > 0 && job.placed < uexReportSince_) return;   // placed before the player agreed
    readUexReported();
    const std::string key = "refinery|" + job.key();
    if (uexReported_.count(key)) return;
    if (std::any_of(uexQueue_.begin(), uexQueue_.end(), [&](const UexPending& p) { return p.key == key; })) return;
    UexPending item;
    item.key = key;
    item.job = job;
    uexQueue_.push_back(std::move(item));
}

// Collects a report that has gone, and sends the next one - one at a time,
// off the UI thread, and only what can be told for certain: a job whose
// station is not exactly one of UEX's refineries is left out, and the window
// says why
void Application::serviceUexReports() {
    const auto now = std::chrono::steady_clock::now();
    if (uexSendJob_.ready()) {
        // (an exception in the job: not sent, and why - as a report that did not get there)
        std::string why;
        const std::optional<UexSent> came = uexSendJob_.take("[uex] report", &why);
        UexSent sent = came.value_or(UexSent{});
        if (!came) {
            sent.shot = uexSendShot_;
            sent.note = englishNote(TR_NOOP("Not sent ({0})"), {why});
        }
        if (sent.shot > 0) {
            if (sent.keyTrouble) uexKeyTrouble_ = true;
            if (sent.answered) uexAccountTrouble_ = sent.accountTrouble;
            if (!sent.user.empty()) uexUser_ = sent.user;
            datarunnerAnswered(sent);
            pushUexAccount();
            return;
        }
        if (sent.keyTrouble) {
            uexKeyTrouble_ = true;      // the same key again would only be turned away again
        } else if (!sent.key.empty()) {
            rememberUexReported(sent.key);
        }
        // the account as the last answer had it: refused, or taken again (a
        // report that did not get through says nothing of it)
        if (sent.answered) uexAccountTrouble_ = sent.accountTrouble;
        if (!sent.user.empty()) uexUser_ = sent.user;
        uexReportNote_ = sent.note;
        uexReportNoteAt_ = (long long)std::time(nullptr);
        std::cout << "\nUEX report: " << sent.note << std::endl;
        keepRefineryNotes({sent.note});
        pushUexAccount();
    }
    if (uexDirectoryJob_.ready()) {
        if (auto directory = uexDirectoryJob_.take("[uex] lists").value_or(nullptr)) uexDirectory_ = std::move(directory);
    }
    if (uexQueue_.empty() || uexSendJob_.busy()) return;
    // What can no longer go: a refinery job once reporting is off, a
    // Datarunner report once the Datarunner is off - and anything without a
    // key UEX takes. A picture's report says so on its card.
    for (auto it = uexQueue_.begin(); it != uexQueue_.end();) {
        const bool off = uexKey_.empty() || uexKeyTrouble_ || (it->shot > 0 ? datarunnerSince_ <= 0 : uexReportSince_ <= 0);
        if (!off) {
            ++it;
            continue;
        }
        if (it->shot > 0) {
            UexSent dropped;
            dropped.shot = it->shot;
            dropped.note = uexKeyTrouble_ ? TR_NOOP("UEX did not accept this key") : TR_NOOP("Datarunner off");
            datarunnerAnswered(dropped);
        }
        it = uexQueue_.erase(it);
    }
    if (uexQueue_.empty()) return;
    const std::string token = uexToken();
    // A Datarunner picture's report: written when the player pressed Send
    if (uexQueue_.front().shot > 0) {
        UexPending item = std::move(uexQueue_.front());
        uexQueue_.pop_front();
        if (token.empty()) {
            UexSent none;
            none.shot = item.shot;
            none.note = TR_NOOP("This build has no UEX app token");
            datarunnerAnswered(none);
            return;
        }
        const std::string key = uexKey_;
        const std::string url = std::string(UEX_API) + "data_submit/";
        uexSendShot_ = item.shot;
        const bool going = uexSendJob_.start([url, token, key, item]() {
            UexSent sent;
            sent.shot = item.shot;
            sent.rows = item.rows;
            const HttpAnswer answer = postToUex(url, token, key, item.body, sent);
            if (!sent.answered) {
                sent.note = englishNote(TR_NOOP("Not sent ({0})"), {answer.why});
                return sent;
            }
            sent.status = UexReports::statusWord(answer.body);
            sent.ids = UexReports::reportIds(answer.body);
            sent.duplicate = UexReports::duplicateNamed(answer.body);
            sent.note = sent.said;
            return sent;
        });
        if (!going) uexQueue_.push_front(std::move(item));   // no thread to be had: it goes on the next round
        return;
    }
    askUexDirectory();
    if (!uexDirectory_) return;
    UexPending item = std::move(uexQueue_.front());
    uexQueue_.pop_front();
    const UexDirectory& directory = *uexDirectory_;
    const bool production = DEV_ENV("SCMINER_UEX_DRYRUN") == nullptr;
    std::string why;
    const UexRefineryJob& job = item.job;
    const int terminal = directory.refineryTerminal(job.station, why);
    const int method = directory.method(job.method);
    std::vector<std::pair<int, UexRefineryJob::Item>> items;
    std::string missing;
    for (const UexRefineryJob::Item& part : job.items) {
        const int commodity = directory.commodity(part.material);
        if (!commodity) missing = part.material;
        else if (part.quantity >= 0 && part.yield >= 0) items.push_back({commodity, part});
    }
    const std::string label = englishNote(TR_NOOP("Refinery job at {0}"), {job.station});
    if (!terminal || !method || !missing.empty() || items.empty() || job.cost < 0 || job.seconds <= 0) {
        uexReportNote_ = englishNote(TR_NOOP("{0}: Not reported ({1})"),
                                     {label, !terminal  ? why
                                             : !method  ? englishNote(TR_NOOP("Method unknown to UEX: {0}"), {job.method})
                                             : !missing.empty() ? englishNote(TR_NOOP("Not listed on UEX: {0}"), {missing})
                                                                : std::string(TR_NOOP("Job not read completely"))});
        uexReportNoteAt_ = (long long)std::time(nullptr);
        keepRefineryNotes({uexReportNote_});
        rememberUexReported(item.key);
        pushUexAccount();
        return;
    }
    const std::string body = UexReports::refineryJob(terminal, method, job.cost, (job.seconds + 59) / 60, items, production);
    if (token.empty()) {
        uexReportNote_ = TR_NOOP("This build has no UEX app token - Reporting unavailable");
        uexReportNoteAt_ = (long long)std::time(nullptr);
        uexQueue_.clear();
        pushUexAccount();
        return;
    }
    const std::string key = uexKey_;
    const std::string url = std::string(UEX_API) + "user_refineries_jobs_add/";
    const std::string itemKey = item.key;
    uexSendShot_ = 0;
    const bool going = uexSendJob_.start([url, token, key, body, label, itemKey]() {
        UexSent sent;
        sent.key = itemKey;
        const HttpAnswer answer = postToUex(url, token, key, body, sent);
        if (!sent.answered) {
            sent.note = englishNote(TR_NOOP("{0}: Not sent ({1})"), {label, answer.why});
            return sent;
        }
        if (sent.keyTrouble) sent.key.clear();   // not done: it goes again once the key is right
        sent.note = sent.said.empty() ? englishNote(TR_NOOP("{0}: Accepted by UEX"), {label}) : englishNote(TR_NOOP("{0}: {1}"), {label, sent.said});
        return sent;
    });
    if (!going) uexQueue_.push_front(std::move(item));   // no thread to be had: it goes on the next round
}

void Application::pushUexAccount() {
    if (!gui_) return;
    MinerGUI::UexAccount account;
    account.on = uexReportSince_ > 0;
    account.since = uexReportSince_;
    account.keyEnd = uexKey_.size() >= 4 ? uexKey_.substr(uexKey_.size() - 4) : std::string();
    account.keyTrouble = uexKeyTrouble_;
    account.accountTrouble = uexAccountTrouble_;
    account.note = uexReportNote_;
    account.noteAt = uexReportNoteAt_;
    account.user = uexUser_;
    account.hasToken = !uexToken().empty();
    account.keyChanges = uexKeyChanges_;
    account.datarunner = datarunnerSince_ > 0;
    account.datarunnerSince = datarunnerSince_;
    account.datarunnerAuto = datarunnerAuto_.on;
    account.introOff = datarunnerIntroOff_;
    gui_->setUexAccount(account);
}

// What the player pressed on a UEX card: 1 a key pasted (the clipboard's
// text), 2 the key forgotten, 3 agreed - reporting on, 4 declined or switched
// off (the key stays), 5 the first start's offer made, whatever came of it;
// 10 and 11 sending without a click on and off
void Application::uexAccountAction(int action, const std::string& text) {
    const long long now = (long long)std::time(nullptr);
    if (action == 1) {
        std::string key = text;
        key.erase(std::remove_if(key.begin(), key.end(), [](unsigned char c) { return std::isspace(c) != 0; }),
                  key.end());
        if (!UexReports::keyLooksRight(key)) {
            uexReportNote_ = TR_NOOP("Not a UEX secret key. It must be 40 letters and digits.");
        } else if (!UexKey::save(key)) {
            uexReportNote_ = TR_NOOP("The key could not be saved on this PC.");
        } else {
            uexKey_ = key;
            uexKeyTrouble_ = false;
            uexAccountTrouble_.clear();   // another key may be another account
            uexKeyChanges_++;
            uexReportNote_ = TR_NOOP("Key saved");
        }
    } else if (action == 2) {
        UexKey::forget();
        uexKey_.clear();
        uexKeyTrouble_ = false;
        uexAccountTrouble_.clear();
        uexReportSince_ = 0;
        datarunnerSince_ = 0;
        uexQueue_.clear();
        saveRegionConfig();
        uexReportNote_ = TR_NOOP("Key removed, reporting off");
    } else if (action == 3) {
        if (uexKey_.empty()) {
            uexReportNote_ = TR_NOOP("Paste your UEX secret key first");
        } else {
            uexReportSince_ = now;
            saveRegionConfig();
            uexReportNote_ = TR_NOOP("Reporting on");
        }
    } else if (action == 4) {
        const bool was = uexReportSince_ > 0;
        uexReportSince_ = 0;
        uexAccountTrouble_.clear();   // the next report, reporting on again, tells anew
        uexQueue_.clear();
        saveRegionConfig();
        uexReportNote_ = was ? TR_NOOP("Reporting off") : (uexKey_.empty() ? "" : TR_NOOP("Account connected, reporting off"));
    } else if (action == 5) {
        // the first start's offer was made: not again
        uexOffered_ = true;
        saveRegionConfig();
        pushUexAccount();
        return;
    } else if (action == 8 || action == 9) {
        // the Datarunner's introduction: not to come up by itself any more,
        // or to come up again - nothing to tell
        datarunnerIntroOff_ = action == 8;
        saveRegionConfig();
        pushUexAccount();
        return;
    } else if (action == 10 || action == 11) {
        // sending without a click switched on or off - the card shows which.
        // Off, a page whose report is queued without a click and has not
        // gone yet is the player's again, as if never sent; one already on
        // the wire is left to UEX's answer
        datarunnerAuto_.on = action == 10;
        saveRegionConfig();
        if (!datarunnerAuto_.on) {
            for (auto it = uexQueue_.begin(); it != uexQueue_.end();) {
                if (it->shot <= 0 || !it->automatic) {
                    ++it;
                    continue;
                }
                const auto shot = shotById(it->shot);
                if (shot != datarunnerShots_.end()) datarunnerAuto_.takeBack(**shot);
                it = uexQueue_.erase(it);
            }
        }
        std::cout << "\nUEX Datarunner: sending without a click " << (datarunnerAuto_.on ? "on" : "off") << std::endl;
        pushUexAccount();
        pushDatarunner();
        return;
    } else if (action == 6) {
        // UEX Datarunner on: the pictures taken from now on are read
        if (uexKey_.empty()) {
            uexReportNote_ = TR_NOOP("Paste your UEX secret key first");
        } else {
            datarunnerSince_ = now;
            datarunnerFolder_.clear();   // looked at anew, what is there now left alone
            saveRegionConfig();
            uexReportNote_ = TR_NOOP("Datarunner on");
        }
    } else if (action == 7) {
        datarunnerSince_ = 0;
        saveRegionConfig();
        uexReportNote_ = TR_NOOP("Datarunner off");
    }
    uexReportNoteAt_ = now;
    std::cout << "\nUEX reports: " << uexReportNote_ << std::endl;
    pushUexAccount();
}

}  // namespace SCMiner
