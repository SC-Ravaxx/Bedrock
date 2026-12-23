// What moved the player's aUEC, off the game's log (WalletLog.h): shop
// purchases and sales, refinery orders, claims and contracts, and which of
// them made a change of the balance. Which ship a claim was for is
// ShipBook.cpp; what the refinery orders will fetch, RefineryWorth.cpp.
#include "WalletLog.h"

#include "BlueprintLibrary.h"
#include "GameLogLine.h"
#include "Lang.h"
#include "MiningHardware.h"
#include "TextTools.h"
#include "Wallet.h"
#include "WalletKinds.h"
#include "WalletLogDetail.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <utility>

namespace SCMiner {

namespace wallet_detail {

// The line's own time: "<2026-11-20T12:11:45.619Z> ..."
long long stampOf(std::string_view line) {
    const std::string_view stamp = GameLogLine::stampIn(line);
    if (line.size() < 26 || stamp.empty()) return -1;
    return TradeBook::millisOf(std::string(stamp));
}

// What stands in name[...]; "" where it is not there
std::string field(std::string_view line, std::string_view name) {
    const size_t at = line.find(name);
    if (at == std::string_view::npos) return std::string();
    const size_t from = at + name.size();
    const size_t to = line.find(']', from);
    if (to == std::string_view::npos) return std::string();
    return std::string(line.substr(from, to - from));
}

}  // namespace wallet_detail

using namespace wallet_detail;

namespace {

std::string scuText(double scu) {
    char s[32];
    if (std::fabs(scu - std::round(scu)) < 0.005) std::snprintf(s, sizeof s, "%.0f", scu);
    else std::snprintf(s, sizeof s, "%.2f", scu);
    std::string t = s;
    if (t.find('.') != std::string::npos) {
        while (t.back() == '0') t.pop_back();
        if (t.back() == '.') t.pop_back();
    }
    return t;
}

std::string grouped(long long v) {
    std::string s = std::to_string(v < 0 ? -v : v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, ",");
    return (v < 0 ? "-" : "") + s;
}

// What one piece cost: in whole aUEC from 100 on, below to the hundredth
std::string eachText(double each) {
    if (each >= 100) return grouped(std::llround(each));
    char s[32];
    std::snprintf(s, sizeof s, "%.2f", each);
    std::string t = s;
    while (t.back() == '0') t.pop_back();
    if (t.back() == '.') t.pop_back();
    return t;
}

constexpr std::string_view CONTRACT_HEAD = "Contract: ";

// The most a terminal takes for loading `scu` SCU. The game prices it at 150
// aUEC and, by the box, 20 to 30 an SCU (GlobalShopCommodityData of 5.0);
// Levski took 1.4 times that on 23 December 2026: 1,216 for 32 SCU, 2,224 for
// 64, 4,240 for 128. Twice the price, for a terminal that takes more.
constexpr double LOADING_BASE_MOST = 2 * 150, LOADING_SCU_MOST = 2 * 30;

long long loadingFeeMost(double scu) { return std::llround(LOADING_BASE_MOST + LOADING_SCU_MOST * scu); }

// A contract's label: its title as the game's text spells it, without what
// Bedrock or a language pack writes after it in the game
// ("Remove Hostile Forces · Easy · 50 STD <EM4>[BP]</EM4>")
std::string contractLabel(std::string_view title) {
    return std::string(CONTRACT_HEAD) + ContractScan::bareTitle(title);
}

std::string labelOf(const MoneyEvent& e) { return e.where.empty() ? e.what : e.what + std::string(LABEL_DOT) + e.where; }

}  // namespace

void WalletLog::add(MoneyEvent e) {
    events_.push_back(std::move(e));
    while (events_.size() > EVENTS_KEPT) events_.pop_front();
}

void WalletLog::setTexts(const std::filesystem::path& ini) {
    if (ini == texts_) return;
    texts_ = ini;
    textsRead_ = false;
    names_.clear();
}

void WalletLog::readTexts() {
    if (textsRead_ || texts_.empty()) return;
    // the game's names, item_Name<class>=... and vehicle_Name<class>=..., once - where
    // the file is not there yet (Bedrock writes it as it starts), the next time
    std::ifstream in(texts_, std::ios::binary);
    if (!in) return;
    textsRead_ = true;
    std::string line;
    while (std::getline(in, line)) {
        const bool item = line.compare(0, 9, "item_Name") == 0;
        const bool vehicle = !item && line.compare(0, 12, "vehicle_Name") == 0;
        if (!item && !vehicle) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const size_t from = item ? 9 : 12;
        std::string key = TextTools::lowerAscii(line.substr(from, eq - from));
        const size_t comma = key.find(',');   // "...,P=" a text with a parameter
        if (comma != std::string::npos) key.erase(comma);
        if (!key.empty() && key[0] == '_') key.erase(0, 1);
        std::string value = line.substr(eq + 1);
        while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
        if (!key.empty() && !value.empty()) (item ? names_ : vehicles_).emplace(key, value);
    }
}

bool WalletLog::namesKnown() {
    readTexts();
    return textsRead_;
}

std::vector<MoneyEvent> WalletLog::named() {
    std::vector<MoneyEvent> out(events_.begin(), events_.end());
    readTexts();
    for (MoneyEvent& e : out) {
        e.what = renamed(e.what);   // (read before the texts were known)
        if (e.ship.empty()) continue;
        const std::string cls = ships_.classOf(e.ship);
        if (!cls.empty()) e.what += std::string(LABEL_DOT) + shipName(cls, vehicles_);
    }
    return out;
}

std::string WalletLog::itemName(const std::string& itemClass) {
    const std::string cls = TextTools::lowerAscii(itemClass);
    const auto ours = [&](const char* id) { return cls == id || TextTools::endsWith(cls, std::string("_") + id); };
    for (const MiningLaser& l : MINING_LASERS) {
        if (ours(l.id)) return l.name;
    }
    for (const MiningModule& m : MINING_MODULES) {
        if (ours(m.id)) return m.name;
    }
    for (const MiningGadget& g : MINING_GADGETS) {
        if (ours(g.id)) return g.name;
    }
    readTexts();
    const auto found = names_.find(cls);
    return found != names_.end() ? found->second : itemClass;
}

// "Bought 1,000 × <item> · 30 each", "Sold <item>": the item between the verb
// (and the count) and the first " · ", or the end
std::string WalletLog::renamed(const std::string& what) {
    if (what.compare(0, CONTRACT_HEAD.size(), CONTRACT_HEAD) == 0) {
        return contractLabel(std::string_view(what).substr(CONTRACT_HEAD.size()));
    }
    for (const std::string verb : {"Bought ", "Sold "}) {
        if (what.compare(0, verb.size(), verb) != 0) continue;
        size_t from = verb.size();
        const size_t dot = what.find(LABEL_DOT, from);
        const size_t times = what.find(LABEL_TIMES, from);
        if (times != std::string::npos && times < dot) from = times + LABEL_TIMES.size();
        const size_t to = dot == std::string::npos ? what.size() : dot;
        const std::string item = what.substr(from, to - from);
        const std::string name = itemName(item);
        return name == item ? what : what.substr(0, from) + name + what.substr(to);
    }
    return what;
}

int renameLabels(Wallet& wallet, WalletLog& log) {
    std::vector<std::pair<long long, std::string>> renamed;
    for (const Wallet::Session& s : wallet.sessions()) {
        for (const Wallet::Change& c : s.changes) {
            if (c.what.empty()) continue;
            std::string what = log.renamed(c.what);
            if (what != c.what) renamed.emplace_back(c.at, std::move(what));
        }
    }
    int n = 0;
    for (const auto& [at, what] : renamed) n += wallet.label(at, what) ? 1 : 0;
    return n;
}

bool WalletLog::purchase(std::string_view line, std::vector<MoneyEvent>& out) {
    const bool bought = line.find("Sending SShopBuyRequest") != std::string_view::npos;
    const bool sold = !bought && line.find("Sending SShopSellRequest") != std::string_view::npos;
    if (!bought && !sold) return false;
    const long long ms = stampOf(line);
    const std::string price = field(line, "client_price[");
    const std::string item = field(line, "itemName[");
    if (ms < 0 || price.empty() || item.empty()) return false;
    const double paid = std::atof(price.c_str());
    const long long quantity = std::atoll(field(line, "quantity[").c_str());
    if (!(paid > 0)) return false;
    const std::string what = std::string(sold ? "Sold " : "Bought ") +
                             (quantity > 1 ? grouped(quantity) + std::string(LABEL_TIMES) : "") + itemName(item);
    out.clear();
    MoneyEvent all;
    all.ms = ms;
    all.amount = (sold ? 1 : -1) * std::llround(paid);
    all.what = quantity > 1 ? what + std::string(LABEL_DOT) + eachText(paid / (double)quantity) + " each" : what;
    out.push_back(all);
    if (quantity > 1) {
        // (the price as one piece's)
        MoneyEvent each = all;
        each.amount = (sold ? 1 : -1) * std::llround(paid * (double)quantity);
        each.what = what + std::string(LABEL_DOT) + eachText(paid) + " each";
        out.push_back(each);
    }
    return true;
}

bool WalletLog::line(std::string_view text) {
    std::vector<MoneyEvent> bought;
    if (purchase(text, bought)) {
        for (MoneyEvent& b : bought) add(std::move(b));
        return true;
    }
    MoneyEvent e;
    if (text.find("<CEntityComponentMiningShopUIProvider::OnRefineryRequest>") != std::string_view::npos) {
        e.ms = stampOf(text);
        e.sign = -1;
        e.what = "Refinery order";
        if (e.ms < 0) return false;
        add(std::move(e));
        return true;
    }
    if (ships_.line(text)) shipsLearned_++;
    if (text.find("<RmTokenResponseClaim>") != std::string_view::npos &&
        text.find("result: Success") != std::string_view::npos) {
        e.ms = stampOf(text);
        e.sign = -1;
        e.what = "Insurance claim";
        e.ship = ships_.claiming();
        if (e.ms < 0) return false;
        add(std::move(e));
        return true;
    }
    if (text.find("<MissionEnded>") != std::string_view::npos &&
        text.find("MISSION_STATE_COMPLETED") != std::string_view::npos) {
        const std::string_view key = "mission_id ";
        const size_t at = text.find(key);
        e.ms = stampOf(text);
        if (at == std::string_view::npos || e.ms < 0) return false;
        const size_t from = at + key.size();
        const size_t to = text.find(' ', from);
        endedMission_ = std::string(text.substr(from, to == std::string_view::npos ? std::string_view::npos : to - from));
        endedAt_ = e.ms;
        e.sign = 1;
        e.what = "Contract completed";
        add(std::move(e));
        return true;
    }
    // ...and the contract's title, the notification that comes with its end
    if (!endedMission_.empty() && text.find("<SHUDEvent_OnNotification> Added notification \"") != std::string_view::npos &&
        text.find("MissionId: [" + endedMission_ + "]") != std::string_view::npos) {
        const long long ms = stampOf(text);
        const std::string_view open = "Added notification \"";
        const size_t from = text.find(open) + open.size();
        const size_t to = text.find('"', from);
        if (ms < 0 || ms - endedAt_ > 5000 || to == std::string_view::npos) return false;
        std::string title(text.substr(from, to - from));
        while (!title.empty() && (title.back() == ' ' || title.back() == ':')) title.pop_back();
        if (title.empty() || title.compare(0, 9, "Objective") == 0) return false;
        for (auto it = events_.rbegin(); it != events_.rend(); ++it) {
            if (it->ms == endedAt_ && it->what == "Contract completed") {
                it->what = contractLabel(title);
                break;
            }
        }
        endedMission_.clear();
        return true;
    }
    return false;
}

MoneyEvent eventOf(const Trade& trade) {
    MoneyEvent e;
    e.ms = TradeBook::millisOf(trade.stamp);
    e.amount = (trade.sold ? 1 : -1) * std::llround(trade.total);
    if (trade.loaded) e.feeMost = loadingFeeMost(trade.scu);
    const std::string name = TradeBook::nameOf(trade.resource);
    e.what = std::string(trade.sold ? "Sold " : "Bought ") + scuText(trade.scu) + " SCU " + (name.empty() ? "cargo" : name);
    e.where = trade.place;
    return e;
}

bool eventOf(const RefineryOrder& order, MoneyEvent& out) {
    if (order.cost < 0 || order.placed <= 0) return false;
    out = MoneyEvent();
    out.ms = order.placed * 1000;
    out.amount = -std::llround(order.cost);
    out.what = "Refinery order";
    out.where = order.station;
    return true;
}

std::string walletKindOf(const std::string& what) {
    if (what.empty()) return WalletKind::NOT_KNOWN;
    if (isHandKind(what)) return what;   // set by hand: the kind itself
    const auto starts = [&](const char* head) { return what.rfind(head, 0) == 0; };
    if (starts("Contract")) return WalletKind::CONTRACTS;
    if (starts("Insurance claim")) return WalletKind::CLAIMS;
    if (starts("Refinery order")) return WalletKind::REFINERY;
    if (!starts("Bought ") && !starts("Sold ")) return WalletKind::ITEMS;
    // a terminal's deal is in SCU: "Sold 35 SCU Quantainium", two of them together
    if (what.find(" SCU ") != std::string::npos) return WalletKind::COMMODITIES;
    // a shop's: the item, without how many and what one cost
    std::string item = what.substr(what.find(' ') + 1);
    const size_t times = item.find(LABEL_TIMES);
    if (times != std::string::npos) item.erase(0, times + LABEL_TIMES.size());
    const size_t dot = item.find(LABEL_DOT);
    if (dot != std::string::npos) item.erase(dot);
    for (const MiningLaser& l : MINING_LASERS) {
        if (item == l.name) return WalletKind::MINING_GEAR;
    }
    for (const MiningModule& m : MINING_MODULES) {
        if (item == m.name) return WalletKind::MINING_GEAR;
    }
    for (const MiningGadget& g : MINING_GADGETS) {
        if (item == g.name) return WalletKind::MINING_GEAR;
    }
    const std::string low = TextTools::lowerAscii(item);
    const auto has = [&](std::initializer_list<const char*> words) {
        for (const char* w : words) {
            if (low.find(w) != std::string::npos) return true;
        }
        return false;
    };
    // (a rifle's magazine is ammunition, not a rifle)
    if (has({"magazine", "battery", "ammo", "cartridge", "rounds", "_mag"})) return WalletKind::AMMUNITION;
    if (has({"medpen", "medgun", "medical", "medkit"})) return WalletKind::MEDICAL;
    if (has({"rifle", "pistol", "smg", "shotgun", "sniper", "lmg", "launcher", "knife", "grenade", "railgun"})) {
        return WalletKind::WEAPONS;
    }
    if (has({"helmet", "armor", "armour", "undersuit", "backpack", " core", " arms", " legs"})) return WalletKind::ARMOR;
    return WalletKind::ITEMS;
}

bool addUpTo(std::initializer_list<const MoneyEvent*> events, long long delta) {
    long long amount = 0, feeMost = 0;
    for (const MoneyEvent* e : events) {
        amount += e->amount;
        feeMost += e->feeMost;
    }
    return delta <= amount && delta >= amount - feeMost;
}

std::string whatMade(long long at, long long delta, const std::vector<MoneyEvent>& events) {
    if (delta == 0) return std::string();
    const long long t = at * 1000;
    // the events with an amount around it, the nearest first
    std::vector<const MoneyEvent*> near;
    for (const MoneyEvent& e : events) {
        if (e.amount != 0 && e.ms >= t - 30000 && e.ms <= t + 15000) near.push_back(&e);
    }
    std::sort(near.begin(), near.end(), [&](const MoneyEvent* a, const MoneyEvent* b) {
        return std::llabs(a->ms - t) < std::llabs(b->ms - t);
    });
    for (const MoneyEvent* e : near) {
        if (addUpTo({e}, delta)) return labelOf(*e);
    }
    // two or three, one after the other: the balance held still too short between them
    const size_t n = (std::min)(near.size(), (size_t)10);
    const auto together = [&](std::vector<const MoneyEvent*> some) {
        std::sort(some.begin(), some.end(), [](const MoneyEvent* a, const MoneyEvent* b) { return a->ms < b->ms; });
        std::string what, where = some.front()->where;
        for (const MoneyEvent* e : some) {
            if (!what.empty()) what += ", ";
            what += e->what;
            if (e->where != where) where.clear();
        }
        return where.empty() ? what : what + std::string(LABEL_DOT) + where;
    };
    for (size_t i = 0; i < n; i++) {
        for (size_t j = i + 1; j < n; j++) {
            if (addUpTo({near[i], near[j]}, delta)) return together({near[i], near[j]});
        }
    }
    for (size_t i = 0; i < n; i++) {
        for (size_t j = i + 1; j < n; j++) {
            for (size_t k = j + 1; k < n; k++) {
                if (addUpTo({near[i], near[j], near[k]}, delta)) return together({near[i], near[j], near[k]});
            }
        }
    }
    // one whose amount the log does not say: by the time, and which way it went
    const int sign = delta > 0 ? 1 : -1;
    const MoneyEvent* best = nullptr;
    for (const MoneyEvent& e : events) {
        if (e.amount != 0 || e.sign != sign || std::llabs(e.ms - t) > 15000) continue;
        if (!best || std::llabs(e.ms - t) < std::llabs(best->ms - t)) best = &e;
    }
    return best ? labelOf(*best) : std::string();
}

}  // namespace SCMiner
