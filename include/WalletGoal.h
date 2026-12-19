#pragma once
// The Wallet's savings goal (WalletGoalCard.cpp draws it): a ship, an item of
// the Gear page's or a sum typed, its price, and how far the balance is
// towards it - the share it holds, the hours left at the aUEC an hour of the
// last 7 days (WalletPeriods.h). One goal for the player, kept in
// WALLET_GOAL_FILE in the data folder and shown with LIVE's wallet alone:
// PTU money is not the player's.
#include <filesystem>
#include <string>
#include <vector>

namespace SCMiner {

class UexShops;            // WhereToBuy.h
struct WalletPeriodSums;   // WalletPeriods.h

enum class GoalKind { Ship, Gear, Amount };

struct WalletGoal {
    GoalKind kind = GoalKind::Ship;
    std::string name;      // UEX's name of the ship or the item; "" for a sum
    long long price = 0;   // aUEC; 0: no goal
    int uexId = 0;         // UEX's id of the ship (id_vehicle); 0 for gear and a sum
    bool set() const { return price > 0; }
};

constexpr const char* WALLET_GOAL_FILE = "wallet_goal.txt";

// The goal kept in `file`; none (price 0) where the file is missing or holds
// no goal: an unknown kind, no price, a ship or an item without a name
WalletGoal readWalletGoal(const std::filesystem::path& file);
// ...kept there; no goal removes the file. False where that failed.
bool writeWalletGoal(const std::filesystem::path& file, const WalletGoal& goal);

// Whether a goal goes with the wallet of `channel` ("" for LIVE's, as
// AppPaths::fileChannel names it): with LIVE's alone
bool walletGoalShown(const std::string& channel);

// How much of the price the balance holds, in whole per cent, rounded: 100
// only once it is reached or passed, so at most 99 short of it
int goalShare(long long balance, long long price);
// ...the most a share short of the price shows
constexpr int GOAL_SHORT_MOST = 99;

// The aUEC an hour of the last 7 days: the Week's total over its time in the
// game (aUecAnHour); 0 where no time was played in them
long long goalPerHour(const WalletPeriodSums& week);

// The hours until the price at `perHour`: rounded, 1 at least; -1 for none -
// reached, or a rate of 0 or below
long long goalHours(long long balance, long long price, long long perHour);

// A sum typed for an amount goal, in aUEC; 0 where it is none. Without a
// letter after it every ',' '.' and space groups the digits ("1,476,000",
// "1.476.000", "1 476 000", "1476000"); with k, m or mil after it one ',' or
// '.' is the decimal point ("1.5m", "1,5m", "250k", "2 mil"). A trailing
// "aUEC" is let through. At most GOAL_MOST.
long long parseGoalAmount(const std::string& typed);
// ...the most a goal can be: an int still holds it for the page's figures,
// and the dearest ship UEX listed cost 65,356,200 (19 Dec 2026)
constexpr long long GOAL_MOST = 2000000000;

// A choice in the picker's list: a ship or an item at its cheapest shop
struct GoalItem {
    std::string name;
    long long price = 0;
    int uexId = 0;   // a ship's id_vehicle
};

// UEX's ship purchase prices (vehicles_purchases_prices_all), a row a ship
// and shop: {"status":"ok","data":[{"id_vehicle":251,"vehicle_name":"Golem",
// "price_buy":1005480,"terminal_name":"New Deal Lorville",...},...]}. Each
// ship once, at its cheapest shop; a row without a price left out. False and
// `why` where the answer is none.
bool readUexShipPrices(const std::string& json, std::vector<GoalItem>& out, std::string& why);

// The Gear page's items - laser heads, modules, gadgets (MiningHardware.h) -
// each at the cheapest of the shops UEX lists for it; those none sells left out
std::vector<GoalItem> gearGoalItems(const UexShops& shops);

// The list as the picker shows it: the items whose names hold every word
// typed, in any case; cheapest first, equal prices by name
std::vector<GoalItem> goalItemsShown(const std::vector<GoalItem>& items, const std::string& typed);

// Whether an item of a list of `kind` is the goal: a ship by its UEX id (by
// name where either has none), an item by its name
bool isGoalItem(const WalletGoal& goal, GoalKind kind, const GoalItem& item);

// The goal's price from a list of `kind` fetched anew; true where it changed.
// A sum keeps its own, and a goal the list does not hold the price it had.
bool refreshGoalPrice(WalletGoal& goal, GoalKind kind, const std::vector<GoalItem>& items);

}  // namespace SCMiner
