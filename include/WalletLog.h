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
// Which ship a claim was for the claim's line does not say, only its
// entitlement; that ship is known once it is delivered - after a claim or
// from a hangar alike:
//
//   <..> <Claim request sent> Sending claim request [..] to server for entitlement
//   [urn:sc:platform:entitlement:uuid:<E>]. Expedited: 0 [..]
//   <..> <Deliver request sent> Sending deliver request [..] to server for entitlement
//   [urn:sc:platform:entitlement:uuid:<E>]. [..]
//   <..> <CEntityComponentShipListProvider::SetVehicleSpawningInformations> SetVehicleSpawningInformations -
//   VehicleEntityId: [<id>], LandingArea: ..
//   ... and later, once the ship is used, its class with that id: ANVL_Hornet_F7CM_Mk2_<id>
//
// An entitlement stays the ship's: what was learned is kept (ships.txt),
// and the older logs (logbackups) are read for it once.
//
// And what the open refinery orders will fetch.
#include "RefineryOrders.h"
#include "TradeBook.h"
#include "UexPrices.h"

#include <atomic>
#include <deque>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace SCMiner {

struct MoneyEvent {
    long long ms = 0;        // when, in milliseconds since 1970, UTC
    long long amount = 0;    // what it came to, aUEC, signed as the balance moves; 0 where not said
    int sign = 0;            // where the amount is not said: +1 money in, -1 money out
    std::string what;        // "Sold 35 SCU Quantainium", "Insurance claim", "Contract: Crash the Party"
    std::string where;       // "ARC-L1 Wide Forest Station"; "" not said
    std::string ship;        // a claim's: the ship's entitlement; "" not known
};

// Which ship an entitlement is: learned off the log's lines, as above
class ShipBook {
public:
    // A line of a log, in order; true where it taught an entitlement's ship
    bool line(std::string_view text);
    // A ship learned elsewhere (ships.txt, the older logs); true where new or other
    bool learn(const std::string& entitlement, const std::string& shipClass);
    // The ship's class, "ANVL_Hornet_F7CM_Mk2"; "" not known
    std::string classOf(const std::string& entitlement) const;
    const std::map<std::string, std::string>& ships() const { return ships_; }
    // The entitlement a claim's request named, while its answer is to come
    const std::string& claiming() const { return claiming_; }

private:
    struct Pending {
        std::string entitlement;
        long long ms = 0;
    };
    std::map<std::string, std::string> ships_;     // entitlement -> class
    std::vector<Pending> asked_;                   // claimed or to be delivered, not spawned yet
    std::map<std::string, std::string> spawned_;   // a spawned ship's entity id -> its entitlement, its class to come
    std::string claiming_;
};

// The entitlement in "...entitlement:uuid:<E>]"; "" none
std::string entitlementOf(std::string_view line);
// A ship's class as the game's texts name it - a few under another key -,
// else the class with spaces: "Anvil F7C-M Super Hornet Mk II"
std::string shipName(const std::string& shipClass, const std::map<std::string, std::string>& vehicleNames);
// The ships every log in `logs` delivered, read in the order given; `stop`
// set ends it early
std::vector<std::pair<std::string, std::string>> shipsIn(const std::vector<std::filesystem::path>& logs,
                                                         const std::atomic<bool>* stop = nullptr);

class WalletLog {
public:
    // A line of the live log; true where it was one of the above
    bool line(std::string_view text);
    // The newest last, EVENTS_KEPT at most
    const std::deque<MoneyEvent>& events() const { return events_; }
    // ...and with each claim's ship, where it is known: "Insurance claim · Anvil F8C Lightning"
    std::vector<MoneyEvent> named();
    // Which ship each entitlement is; and how often it learned one (for what
    // was named before to be named again)
    ShipBook& ships() { return ships_; }
    int shipsLearned() const { return shipsLearned_; }
    void learned() { shipsLearned_++; }
    // Where the game's English texts are (Bedrock's copy, game_text_<channel>.ini),
    // for a purchase's name; read once, when a name is first wanted
    void setTexts(const std::filesystem::path& ini);

    // A purchase's or a sale's line at a shop as events: the price as all of
    // it - and, for several, as one piece's -, each with what one cost;
    // false for any other line
    bool purchase(std::string_view line, std::vector<MoneyEvent>& out);
    // An item's name: a mining laser's, module's or gadget's as Bedrock's
    // tables have it, else the game's (setTexts), else its class
    std::string itemName(const std::string& itemClass);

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

// A deal at a commodity terminal as an event
MoneyEvent eventOf(const Trade& trade);
// An order's bill - when it was placed, what it cost -; false where either is not known
bool eventOf(const RefineryOrder& order, MoneyEvent& out);

// What made a change of `delta` aUEC, the balance first seen at its new
// figure at `at` (Unix seconds): the event whose amount it is - or two or
// three together, made one after the other -, from half a minute before to
// a quarter after; where none adds up, the nearest whose amount is not said
// and whose sign fits, a quarter of a minute either side. "" for none.
std::string whatMade(long long at, long long delta, const std::vector<MoneyEvent>& events);

// What the open refinery orders will fetch: each part's yield at UEX's best
// price in its refinery's system, anywhere where none there buys it; a part
// with no price counts nothing
struct RefineryWorth {
    long long aUec = 0;
    int orders = 0;   // the orders that count anything
};
RefineryWorth refineryWorth(const std::vector<RefineryOrder>& orders, const UexPrices& prices);

}  // namespace SCMiner
