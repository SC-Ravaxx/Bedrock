// The Wallet's savings goal (WalletGoal.h): its file, the share and the hours
// left, the sum typed, the picker's lists. Fetching UEX's ship prices is
// Application's (UexService.cpp).
#include "WalletGoal.h"

#include "MiniJson.h"
#include "MiningHardware.h"
#include "UexPrices.h"
#include "WalletPeriods.h"
#include "WhereToBuy.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>

namespace SCMiner {

namespace {

const char* kindWord(GoalKind kind) {
    return kind == GoalKind::Ship ? "ship" : kind == GoalKind::Gear ? "gear" : "amount";
}

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// A whole number written in digits alone; -1 where it is not one or is past GOAL_MOST
long long digitsOf(const std::string& s) {
    if (s.empty()) return -1;
    long long v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return -1;
        v = v * 10 + (c - '0');
        if (v > GOAL_MOST) return -1;
    }
    return v;
}

// A name kept on one line of the file
std::string oneLine(std::string s) {
    std::replace_if(s.begin(), s.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return s;
}

}  // namespace

WalletGoal readWalletGoal(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    WalletGoal goal;
    std::string line, kind;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const size_t space = line.find(' ');
        const std::string key = line.substr(0, space);
        const std::string value = space == std::string::npos ? std::string() : line.substr(space + 1);
        if (key == "kind") kind = value;
        else if (key == "name") goal.name = value;
        else if (key == "price") goal.price = digitsOf(value);
        else if (key == "uex") goal.uexId = (int)std::max(0LL, digitsOf(value));
    }
    if (kind == "ship") goal.kind = GoalKind::Ship;
    else if (kind == "gear") goal.kind = GoalKind::Gear;
    else if (kind == "amount") goal.kind = GoalKind::Amount;
    else return {};
    if (goal.price <= 0 || (goal.kind != GoalKind::Amount && goal.name.empty())) return {};
    if (goal.kind == GoalKind::Amount) {
        goal.name.clear();
        goal.uexId = 0;
    }
    return goal;
}

bool writeWalletGoal(const std::filesystem::path& file, const WalletGoal& goal) {
    if (!goal.set()) {
        std::error_code ec;
        std::filesystem::remove(file, ec);
        return !ec;
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << "# Bedrock: the savings goal on the Wallet page\n";
    out << "kind " << kindWord(goal.kind) << "\n";
    if (goal.kind != GoalKind::Amount) out << "name " << oneLine(goal.name) << "\n";
    out << "price " << goal.price << "\n";
    if (goal.kind == GoalKind::Ship && goal.uexId > 0) out << "uex " << goal.uexId << "\n";
    return (bool)out;
}

bool walletGoalShown(const std::string& channel) { return channel.empty(); }

int goalShare(long long balance, long long price) {
    if (price <= 0) return 0;
    if (balance >= price) return 100;
    if (balance <= 0) return 0;
    return (std::min)(GOAL_SHORT_MOST, (int)std::lround(100.0 * (double)balance / (double)price));
}

long long goalPerHour(const WalletPeriodSums& week) {
    return week.played > 0 ? aUecAnHour(week.total, week.played) : 0;
}

long long goalHours(long long balance, long long price, long long perHour) {
    if (perHour <= 0 || balance >= price) return -1;
    return (std::max)(1LL, std::llround((double)(price - balance) / (double)perHour));
}

long long parseGoalAmount(const std::string& typed) {
    std::string s;
    for (const char c : typed) {
        if (c != ' ') s += (char)std::tolower((unsigned char)c);
    }
    const auto cut = [&s](const std::string& tail) {
        if (s.size() <= tail.size() || s.compare(s.size() - tail.size(), tail.size(), tail) != 0) return false;
        s.resize(s.size() - tail.size());
        return true;
    };
    cut("auec");
    long long unit = 1;
    if (cut("mil") || cut("m")) unit = 1000000;
    else if (cut("k")) unit = 1000;
    if (unit == 1) {
        // the digits, grouped however the player writes thousands: three
        // after each mark - 1.5 is no sum
        std::string digits;
        size_t group = 0;
        bool marked = false;
        for (const char c : s) {
            if (c == ',' || c == '.') {
                if (digits.empty() || (marked && group != 3)) return 0;
                marked = true;
                group = 0;
            } else {
                digits += c;
                group++;
            }
        }
        if (marked && group != 3) return 0;
        return (std::max)(0LL, digitsOf(digits));
    }
    // ...a figure of thousands or millions: one decimal point at most
    const size_t point = s.find_first_of(",.");
    if (point != std::string::npos && s.find_first_of(",.", point + 1) != std::string::npos) return 0;
    const std::string whole = s.substr(0, point);
    const std::string part = point == std::string::npos ? std::string() : s.substr(point + 1);
    if (whole.empty() && part.empty()) return 0;
    const long long w = whole.empty() ? 0 : digitsOf(whole);
    if (w < 0 || (!part.empty() && digitsOf(part) < 0) || w > GOAL_MOST / unit) return 0;
    long long v = w * unit, step = unit;
    for (const char c : part) {
        step /= 10;
        v += (c - '0') * step;
    }
    return v > 0 && v <= GOAL_MOST ? v : 0;
}

bool readUexShipPrices(const std::string& json, std::vector<GoalItem>& out, std::string& why) {
    out.clear();
    JsonValue answer;
    if (!parseJson(json, answer, why)) {
        why = "Ship price list unreadable: " + why;
        return false;
    }
    const JsonValue* data = uexRows(answer, why);
    if (!data) return false;
    std::map<int, GoalItem> cheapest;   // by UEX's id of the ship
    for (const JsonValue& row : data->items) {
        GoalItem ship;
        ship.uexId = (int)row.numberOr("id_vehicle");
        ship.name = row.textOr("vehicle_name");
        ship.price = std::llround(row.numberOr("price_buy"));
        if (ship.uexId <= 0 || ship.name.empty() || ship.price <= 0) continue;
        const auto kept = cheapest.find(ship.uexId);
        if (kept == cheapest.end() || ship.price < kept->second.price) cheapest[ship.uexId] = ship;
    }
    for (auto& [id, ship] : cheapest) out.push_back(std::move(ship));
    return true;
}

std::vector<GoalItem> gearGoalItems(const UexShops& shops) {
    std::vector<GoalItem> out;
    const auto add = [&](const char* name) {
        double best = 0;
        for (const ShopOffer& offer : shops.offersFor(name)) {
            if (offer.price > 0 && (best <= 0 || offer.price < best)) best = offer.price;
        }
        if (best > 0) out.push_back({name, std::llround(best), 0});
    };
    for (int i = 0; i < MINING_LASER_COUNT; i++) add(MINING_LASERS[i].name);
    for (int i = 0; i < MINING_MODULE_COUNT; i++) add(MINING_MODULES[i].name);
    for (int i = 0; i < MINING_GADGET_COUNT; i++) add(MINING_GADGETS[i].name);
    return out;
}

std::vector<GoalItem> goalItemsShown(const std::vector<GoalItem>& items, const std::string& typed) {
    std::vector<std::string> words;
    std::istringstream in(lower(typed));
    for (std::string word; in >> word;) words.push_back(word);
    std::vector<GoalItem> out;
    for (const GoalItem& item : items) {
        const std::string name = lower(item.name);
        if (std::all_of(words.begin(), words.end(),
                        [&name](const std::string& w) { return name.find(w) != std::string::npos; })) {
            out.push_back(item);
        }
    }
    std::sort(out.begin(), out.end(), [](const GoalItem& a, const GoalItem& b) {
        return a.price != b.price ? a.price < b.price : a.name < b.name;
    });
    return out;
}

bool isGoalItem(const WalletGoal& goal, GoalKind kind, const GoalItem& item) {
    if (!goal.set() || goal.kind != kind || kind == GoalKind::Amount) return false;
    if (kind == GoalKind::Ship && goal.uexId > 0 && item.uexId > 0) return goal.uexId == item.uexId;
    return goal.name == item.name;
}

bool refreshGoalPrice(WalletGoal& goal, GoalKind kind, const std::vector<GoalItem>& items) {
    for (const GoalItem& item : items) {
        if (!isGoalItem(goal, kind, item)) continue;
        if (goal.price == item.price && goal.name == item.name) return false;
        goal.price = item.price;
        goal.name = item.name;   // (a ship UEX has named anew, by its id)
        return true;
    }
    return false;
}

}  // namespace SCMiner
