#pragma once
// What moved the player's aUEC, for the Wallet's changes to say what they
// were. Most of it the game's log tells - a deal at a commodity terminal
// (TradeBook reads those), a purchase or sale at a shop, a refinery order
// placed, an insurance claim, a contract completed:
//
//   <..> [Notice] <CEntityComponentShopUIProvider::SendShopBuyRequest> Sending SShopBuyRequest - playerId[..]
//   shopId[..] shopName[SCShop_Levski_CargoOffice_ITEM] kioskId[..] client_price[28400.000000]
//   itemClassGUID[..] itemName[behr_rifle_ballistic_02_mag_civilian] quantity[200]  [..]
//   (<CEntityComponentShoppingProvider::SendStandardItemBuyRequest> alike, and a sale
//   <...::SendShopSellRequest> Sending SShopSellRequest - ... client_price[473.000000] ...)
//   <..> [Notice] <CEntityComponentMiningShopUIProvider::OnRefineryRequest> Sending SShopRefineryRequest - ...
//   <..> [Notice] <RmTokenResponseClaim> Received claim response [..] from server, result: Success [..]
//   <..> [Notice] <MissionEnded> Received MissionEnded push message for: mission_id <id> - mission_state
//   MISSION_STATE_COMPLETED [..]
//   <..> [Notice] <SHUDEvent_OnNotification> Added notification "Crash the Party: " [77] to queue. New
//   queue size: 1, MissionId: [<id>], ObjectiveId: [] [..]
//
// client_price is what all of it cost (200 magazines 28,400) - by the
// figures in the logs of 2026; a purchase of several is taken the other way
// as well, the price one piece's, should a balance say so. A refinery
// order's bill and a claim's or a contract's amount the log does not say:
// the bill Bedrock read off the refinery's terminal (RefineryOrders), the
// others by the time alone. In the game of 20 Nov 2026 the balance moved
// half a second before a claim's line, and with a contract's end.
//
#include "Lang.h"
#include "RefineryOrders.h"
#include "ShipBook.h"
#include "TradeBook.h"

#include <deque>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace SCMiner {

// The separators of a label's parts - "Sold 35 SCU Quantainium · ARC-L1 Wide
// Forest Station", "Bought 1,000 × <item> · 30 each" -: wallet.txt keeps them
// (the L lines, and a P line's system and terminal), and the labels' readers
// split at them
inline constexpr std::string_view LABEL_DOT = " \xC2\xB7 ", LABEL_TIMES = " \xC3\x97 ";

struct MoneyEvent {
    long long ms = 0;        // when, in milliseconds since 1970, UTC
    long long amount = 0;    // what it came to, aUEC, signed as the balance moves; 0 where not said
    long long feeMost = 0;   // ...and what the balance lost besides at most: a deal's loading fee, not said either
    int sign = 0;            // where the amount is not said: +1 money in, -1 money out
    std::string what;        // "Sold 35 SCU Quantainium", "Insurance claim", "Contract: Crash the Party"
    std::string where;       // "ARC-L1 Wide Forest Station"; "" not said
    std::string ship;        // a claim's: the ship's entitlement; "" not known
};

class WalletLog {
public:
    // A line of the live log; true where it was one of the above
    bool line(std::string_view text);
    // The newest last, EVENTS_KEPT at most
    const std::deque<MoneyEvent>& events() const { return events_; }
    // ...and with each claim's ship, where it is known: "Insurance claim · Anvil F8C Lightning";
    // a purchase read before the game's texts were known with its item's name now (renamed)
    std::vector<MoneyEvent> named();
    // Which ship each entitlement is; and how often it learned one (for what
    // was named before to be named again)
    ShipBook& ships() { return ships_; }
    int shipsLearned() const { return shipsLearned_; }
    void learned() { shipsLearned_++; }
    // Where the game's English texts are (Bedrock's copy, game_text_<channel>.ini),
    // for a purchase's name; read once, when a name is first wanted - where the
    // file is not there yet, again the next time
    void setTexts(const std::filesystem::path& ini);
    const std::filesystem::path& texts() const { return texts_; }
    // The texts read (where setTexts names a file that is there)
    bool namesKnown();

    // A purchase's or a sale's line at a shop as events: the price as all of
    // it - and, for several, as one piece's -, each with what one cost;
    // false for any other line
    bool purchase(std::string_view line, std::vector<MoneyEvent>& out);
    // An item's name: a mining laser's, module's or gadget's as Bedrock's
    // tables have it, else the game's (setTexts), else its class
    std::string itemName(const std::string& itemClass);
    // A purchase's or a sale's words with the item's name where they hold its
    // class ("Bought 1,000 × lbco_rifle_energy_01_mag · 30 each" -> "Bought
    // 1,000 × Skarnov Rifle Battery (30 cap) · 30 each"), a contract's with the
    // game's own title, without the marks written after it; any others as they are
    std::string renamed(const std::string& what);

    static constexpr size_t EVENTS_KEPT = 200;

private:
    void add(MoneyEvent e);
    std::deque<MoneyEvent> events_;
    std::string endedMission_;       // a contract completed: its id, its event waiting for the title
    long long endedAt_ = 0;
    std::filesystem::path texts_;
    bool textsRead_ = false;
    std::map<std::string, std::string> names_;   // item_Name<class>, the class lower case
    std::map<std::string, std::string> vehicles_;   // vehicle_Name<class>, the class lower case
    void readTexts();
    ShipBook ships_;
    int shipsLearned_ = 0;
};

class Wallet;

// The Wallet's labels as WalletLog::renamed has them now, in the file too: a
// purchase read before Bedrock knew where the game's texts are kept the item's
// class, a contract the marks after its title (until 3.1.2); how many it changed
int renameLabels(Wallet& wallet, WalletLog& log);

// A deal at a commodity terminal as an event
MoneyEvent eventOf(const Trade& trade);
// An order's bill - when it was placed, what it cost -; false where either is not known
bool eventOf(const RefineryOrder& order, MoneyEvent& out);

// Whether the events together are a change of `delta` aUEC: their amounts, less the loading fees they may have had
bool addUpTo(std::initializer_list<const MoneyEvent*> events, long long delta);

// What made a change of `delta` aUEC, the balance first seen at its new
// figure at `at` (Unix seconds): the event that adds up to it - or two or
// three together, made one after the other -, from half a minute before to
// a quarter after; where none adds up, the nearest whose amount is not said
// and whose sign fits, a quarter of a minute either side. "" for none.
std::string whatMade(long long at, long long delta, const std::vector<MoneyEvent>& events);

// The kinds walletKindOf gives, in English as the wallet's summary keys them:
// the activity split and the refinery bill compare them, the page shows them
// translated
namespace WalletKind {
inline constexpr const char* COMMODITIES = TR_NOOP("Commodities");
inline constexpr const char* REFINERY = TR_NOOP("Refinery");
inline constexpr const char* CONTRACTS = TR_NOOP("Contracts");
inline constexpr const char* CLAIMS = TR_NOOP("Insurance claims");
inline constexpr const char* AMMUNITION = TR_NOOP("Ammunition");
inline constexpr const char* WEAPONS = TR_NOOP("Weapons");
inline constexpr const char* ARMOR = TR_NOOP("Armor");
inline constexpr const char* MEDICAL = TR_NOOP("Medical");
inline constexpr const char* MINING_GEAR = TR_NOOP("Mining gear");
inline constexpr const char* ITEMS = TR_NOOP("Items");
inline constexpr const char* NOT_KNOWN = TR_NOOP("Not known");
}  // namespace WalletKind

// What kind of thing a change was, by what made it (whatMade's words), for
// the Wallet's summary: one of WalletKind's - NOT_KNOWN where nothing was
// said -, or a kind set by hand itself (WalletKinds.h)
std::string walletKindOf(const std::string& what);

}  // namespace SCMiner
