#include "WalletLog.h"

#include "MiningHardware.h"
#include "RefineryData.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace SCMiner {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool endsWith(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

// The line's own time: "<2026-11-20T12:11:45.619Z> ..."
long long stampOf(std::string_view line) {
    if (line.size() < 26 || line[0] != '<' || line[11] != 'T') return -1;
    return TradeBook::millisOf(std::string(line.substr(1, 23)));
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

std::string labelOf(const MoneyEvent& e) { return e.where.empty() ? e.what : e.what + " \xC2\xB7 " + e.where; }

const char* systemOfRefinery(const std::string& station) {
    const std::string s = lower(station);
    for (const Refinery& r : REFINERIES) {
        if (lower(r.name) == s) return r.system;
    }
    return "";
}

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
    // the game's names, item_Name<class>=... and vehicle_Name<class>=..., once
    textsRead_ = true;
    std::ifstream in(texts_, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        const bool item = line.compare(0, 9, "item_Name") == 0;
        const bool vehicle = !item && line.compare(0, 12, "vehicle_Name") == 0;
        if (!item && !vehicle) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const size_t from = item ? 9 : 12;
        std::string key = lower(line.substr(from, eq - from));
        const size_t comma = key.find(',');   // "...,P=" a text with a parameter
        if (comma != std::string::npos) key.erase(comma);
        if (!key.empty() && key[0] == '_') key.erase(0, 1);
        std::string value = line.substr(eq + 1);
        while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
        if (!key.empty() && !value.empty()) (item ? names_ : vehicles_).emplace(key, value);
    }
}

std::vector<MoneyEvent> WalletLog::named() {
    std::vector<MoneyEvent> out(events_.begin(), events_.end());
    bool any = false;
    for (const MoneyEvent& e : out) any |= !e.ship.empty();
    if (!any) return out;
    readTexts();
    for (MoneyEvent& e : out) {
        if (e.ship.empty()) continue;
        const std::string cls = ships_.classOf(e.ship);
        if (!cls.empty()) e.what += " \xC2\xB7 " + shipName(cls, vehicles_);
    }
    return out;
}

std::string entitlementOf(std::string_view line) {
    const std::string_view key = "entitlement:uuid:";
    const size_t at = line.find(key);
    if (at == std::string_view::npos) return std::string();
    const size_t from = at + key.size();
    size_t to = from;
    while (to < line.size() && (std::isxdigit((unsigned char)line[to]) || line[to] == '-')) to++;
    return to - from == 36 ? lower(std::string(line.substr(from, to - from))) : std::string();
}

bool ShipBook::learn(const std::string& entitlement, const std::string& shipClass) {
    if (entitlement.empty() || shipClass.empty()) return false;
    std::string& known = ships_[entitlement];
    if (known == shipClass) return false;
    known = shipClass;
    return true;
}

std::string ShipBook::classOf(const std::string& entitlement) const {
    const auto found = ships_.find(entitlement);
    return found != ships_.end() ? found->second : std::string();
}

bool ShipBook::line(std::string_view text) {
    const bool claim = text.find("<Claim request sent>") != std::string_view::npos;
    if (claim || text.find("<Deliver request sent>") != std::string_view::npos) {
        Pending p;
        p.entitlement = entitlementOf(text);
        p.ms = stampOf(text);
        if (p.entitlement.empty() || p.ms < 0) return false;
        if (claim) claiming_ = p.entitlement;
        asked_.push_back(p);
        if (asked_.size() > 8) asked_.erase(asked_.begin());
        return false;
    }
    if (text.find("SetVehicleSpawningInformations - VehicleEntityId: [") != std::string_view::npos) {
        // the ship asked for last, a few seconds before - a claimed one comes
        // at once, or is delivered later with a line of its own
        const long long ms = stampOf(text);
        const std::string id = field(text, "VehicleEntityId: [");
        if (ms < 0 || id.size() < 6) return false;
        for (auto p = asked_.rbegin(); p != asked_.rend(); ++p) {
            if (ms - p->ms < 0 || ms - p->ms > 30000) continue;
            spawned_[id] = p->entitlement;
            if (spawned_.size() > 16) spawned_.erase(spawned_.begin());
            asked_.erase(std::next(p).base());
            break;
        }
        return false;
    }
    // a spawned ship's class, the first line that names it with its id
    for (auto s = spawned_.begin(); s != spawned_.end(); ++s) {
        const std::string tail = "_" + s->first;
        size_t at = text.find(tail);
        while (at != std::string_view::npos) {
            const size_t end = at + tail.size();
            if (end >= text.size() || !std::isdigit((unsigned char)text[end])) break;
            at = text.find(tail, end);
        }
        if (at == std::string_view::npos) continue;
        size_t from = at;
        while (from > 0 && (std::isalnum((unsigned char)text[from - 1]) || text[from - 1] == '_')) from--;
        const std::string cls(text.substr(from, at - from));
        // a maker's three to five capitals first: "ANVL_", "RSI_"
        size_t caps = 0;
        while (caps < cls.size() && std::isupper((unsigned char)cls[caps])) caps++;
        if (caps < 3 || caps > 5 || caps >= cls.size() || cls[caps] != '_') continue;
        const std::string entitlement = s->second;
        spawned_.erase(s);
        return learn(entitlement, cls);
    }
    return false;
}

std::string shipName(const std::string& shipClass, const std::map<std::string, std::string>& vehicleNames) {
    // ships the texts name under another key (5.0 PTU, Nov 2026)
    static const struct {
        const char* cls;
        const char* key;
        const char* name;
    } OTHER[] = {
        {"anvl_c8r_pisces", "anvl_c8r_pisces_rescue", "Anvil C8R Pisces Rescue"},
        {"argo_mpuv_1t", "argo_mpuv_tractor", "Argo MPUV Tractor"},
        {"crus_spirit_c1", "crus_c1_spirit", "Crusader C1 Spirit"},
        {"gama_railen", "xian_railen", "Gatac Railen"},
        {"rsi_constellation_mk5_centaurus", "rsi_constellation_mk5_andromeda", "RSI Constellation Mk V Centaurus"},
    };
    const std::string cls = lower(shipClass);
    const auto found = vehicleNames.find(cls);
    if (found != vehicleNames.end()) return found->second;
    for (const auto& o : OTHER) {
        if (cls != o.cls) continue;
        const auto there = vehicleNames.find(o.key);
        return there != vehicleNames.end() ? there->second : o.name;
    }
    std::string name = shipClass;
    const size_t maker = name.find('_');
    if (maker != std::string::npos) name.erase(0, maker + 1);
    std::replace(name.begin(), name.end(), '_', ' ');
    return name;
}

std::vector<std::pair<std::string, std::string>> shipsIn(const std::vector<std::filesystem::path>& logs,
                                                         const std::atomic<bool>* stop) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::filesystem::path& log : logs) {
        if (stop && stop->load()) break;
        ShipBook book;
        std::ifstream in(log, std::ios::binary);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            book.line(line);
            if (stop && stop->load()) return out;
        }
        for (const auto& [entitlement, cls] : book.ships()) out.emplace_back(entitlement, cls);
    }
    return out;
}

std::string WalletLog::itemName(const std::string& itemClass) {
    const std::string cls = lower(itemClass);
    const auto ours = [&](const char* id) { return cls == id || endsWith(cls, std::string("_") + id); };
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
                             (quantity > 1 ? grouped(quantity) + " \xC3\x97 " : "") + itemName(item);
    out.clear();
    MoneyEvent all;
    all.ms = ms;
    all.amount = (sold ? 1 : -1) * std::llround(paid);
    all.what = quantity > 1 ? what + " \xC2\xB7 " + eachText(paid / (double)quantity) + " each" : what;
    out.push_back(all);
    if (quantity > 1) {
        // (the price as one piece's)
        MoneyEvent each = all;
        each.amount = (sold ? 1 : -1) * std::llround(paid * (double)quantity);
        each.what = what + " \xC2\xB7 " + eachText(paid) + " each";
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
                it->what = "Contract: " + title;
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
        if (e->amount == delta) return labelOf(*e);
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
        return where.empty() ? what : what + " \xC2\xB7 " + where;
    };
    for (size_t i = 0; i < n; i++) {
        for (size_t j = i + 1; j < n; j++) {
            if (near[i]->amount + near[j]->amount == delta) return together({near[i], near[j]});
        }
    }
    for (size_t i = 0; i < n; i++) {
        for (size_t j = i + 1; j < n; j++) {
            for (size_t k = j + 1; k < n; k++) {
                if (near[i]->amount + near[j]->amount + near[k]->amount == delta) {
                    return together({near[i], near[j], near[k]});
                }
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
