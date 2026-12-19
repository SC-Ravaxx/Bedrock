// A sale held against UEX's best price in its system (SaleCheck.h): the sale behind a change, its check, and the
// Wallet's own lines for it (Wallet::keepSale, Wallet::loadSale).
#include "SaleCheck.h"

#include "GamePlaces.h"
#include "Lang.h"
#include "TextField.h"
#include "TextTools.h"
#include "TradeBook.h"
#include "UexPrices.h"
#include "Wallet.h"
#include "WalletLog.h"
#include "WhereToBuy.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <sstream>

namespace SCMiner {

namespace {

// whatMade names a change by an event from half a minute before it on
constexpr long long SALE_NEAR_MS = 30000;

const std::string DOT = " \xC2\xB7 ";

// A name from UEX as one line of the wallet file
std::string oneLine(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    return text;
}

// UEX's prices this young are the ones a sale is held against; with older ones or none it waits for new ones
bool pricesYoung(long long pricesAge) { return pricesAge >= 0 && pricesAge < UEX_PRICES_MINUTES * 60; }

}  // namespace

std::string saleSystem(const std::string& place) {
    const std::string name = TextTools::trimmed(place);
    if (name.empty()) return std::string();
    // where the log said no more than the system (TradeBook::placeOf)
    for (const char* system : {"Stanton", "Pyro", "Nyx"}) {
        if (TextTools::sameAscii(name, system)) return system;
    }
    // a station, a town, an outpost, a gateway with its system: where it stands
    NavPoint point;
    if (navPoint(name, "", point) && !point.system.empty()) return point.system;
    return placeByLogName(name, "").system;
}

SaleCheck checkSale(const Trade& trade, const UexPrices& prices) {
    SaleCheck out;
    const std::string commodity = TradeBook::nameOf(trade.resource);
    const std::string system = saleSystem(trade.place);
    if (!trade.sold || trade.refused || !(trade.scu > 0) || commodity.empty() || system.empty()) return out;
    const UexOffer* best = prices.bestIn(commodity, system);
    if (!best || !(best->price > 0)) return out;
    const double below = 1.0 - trade.perScu() / best->price;
    out.under = below <= SALE_SLACK ? 0 : (int)std::lround(below * 100.0);
    out.system = best->system.empty() ? system : best->system;
    out.terminal = best->nickname.empty() ? best->terminal : best->nickname;
    return out;
}

const Trade* saleBehind(long long at, long long delta, const std::string& what, const std::vector<Trade>& trades) {
    const Trade* found = nullptr;
    long long nearest = 0;
    for (const Trade& t : trades) {
        if (!t.sold || t.refused) continue;
        const MoneyEvent e = eventOf(t);
        const long long off = std::llabs(e.ms - at * 1000);
        if (e.amount != delta || off > SALE_NEAR_MS) continue;
        // "Sold 35 SCU Quantainium" alone, or with " · <where>" after it
        if (what != e.what && what.compare(0, e.what.size() + DOT.size(), e.what + DOT) != 0) continue;
        if (!found || off < nearest) {
            found = &t;
            nearest = off;
        }
    }
    return found;
}

bool keepSaleCheck(Wallet& wallet, long long at, long long delta, const std::string& what,
                   const std::vector<Trade>& trades, const UexPrices& prices) {
    const Trade* sale = saleBehind(at, delta, what, trades);
    return sale && wallet.keepSale(at, checkSale(*sale, prices));
}

std::vector<long long> salesUnchecked(const Wallet& wallet, const std::vector<Trade>& trades) {
    std::vector<long long> out;
    if (wallet.sessions().empty()) return out;
    for (const Wallet::Change& c : wallet.sessions().back().changes) {
        if (!c.what.empty() && !c.sale.known() && saleBehind(c.at, c.delta, c.what, trades)) out.push_back(c.at);
    }
    return out;
}

bool checkSalesWaiting(Wallet& wallet, std::vector<long long>& waiting, const std::vector<Trade>& trades,
                       const UexPrices& prices, long long pricesAge) {
    if (!pricesYoung(pricesAge)) return false;
    std::vector<Wallet::Change> due;
    for (const Wallet::Session& s : wallet.sessions()) {
        for (const Wallet::Change& c : s.changes) {
            if (std::find(waiting.begin(), waiting.end(), c.at) != waiting.end()) due.push_back(c);
        }
    }
    waiting.clear();
    bool kept = false;
    for (const Wallet::Change& c : due) kept |= keepSaleCheck(wallet, c.at, c.delta, c.what, trades, prices);
    return kept;
}

std::string saleLine(const SaleCheck& check) {
    return std::to_string(check.under) + " " + oneLine(check.system) + DOT + oneLine(check.terminal);
}

bool readSaleLine(const std::string& rest, SaleCheck& out) {
    std::istringstream words(rest);
    int under = -1;
    std::string names;
    if (!(words >> under) || under < 0 || !std::getline(words >> std::ws, names)) return false;
    const size_t dot = names.find(DOT);
    if (dot == 0 || dot == std::string::npos) return false;
    out.under = under;
    out.system = names.substr(0, dot);
    out.terminal = names.substr(dot + DOT.size());
    return true;
}

std::wstring salePillWords(const SaleCheck& check) {
    const auto capitals = [](const std::string& name) {
        std::wstring wide = Chars::toWide(Chars::fromUtf8(name));
        for (wchar_t& c : wide) c = (wchar_t)std::towupper(c);
        return wide;
    };
    if (!check.known()) return std::wstring();
    if (check.under == 0) return fill(tr(L"BEST IN {0}"), {capitals(check.system)});
    return fill(tr(L"{0} % UNDER {1}"), {std::to_wstring(check.under), capitals(check.terminal)});
}

bool saleCheckFor(const std::string& channel) { return channel.empty(); }

std::wstring salePillIn(const std::string& channel, const SaleCheck& check) {
    return saleCheckFor(channel) ? salePillWords(check) : std::wstring();
}

bool walletWantsUexPrices(const std::string& channel, bool saleWaiting, long long pricesAge, bool uexOn) {
    return saleCheckFor(channel) && saleWaiting && uexOn && !pricesYoung(pricesAge);
}

bool Wallet::keepSale(long long at, const SaleCheck& check) {
    if (!check.known()) return false;
    for (auto s = sessions_.rbegin(); s != sessions_.rend(); ++s) {
        for (Change& c : s->changes) {
            if (c.at != at) continue;
            c.sale = check;
            write("P " + std::to_string(at) + " " + saleLine(check));
            return true;
        }
    }
    return false;
}

void Wallet::loadSale(const std::string& line) {
    std::istringstream words(line);
    char kind = 0;
    long long at = 0;
    std::string rest;
    SaleCheck check;
    if (!(words >> kind >> at) || !std::getline(words >> std::ws, rest) || !readSaleLine(rest, check)) return;
    for (auto s = sessions_.rbegin(); s != sessions_.rend(); ++s) {
        for (Change& c : s->changes) {
            if (c.at != at) continue;
            c.sale = check;
            return;
        }
    }
}

}  // namespace SCMiner
