#pragma once
// What pays - the Wallet's Summary by activity: the time of play spent on one
// activity at a time (Mining, Trading, Contracts, Other; activityNow), kept as
// T lines in the wallet file, and the money of a period split the same four
// ways from the wallet's own changes - their labels alone, so the split is the
// same after a reload and for days played before the time was recorded.
// The card that shows it: src/gui/WalletActivityCard.cpp; the looks at the
// player: src/app/WalletActivityService.cpp.
#include "Wallet.h"

#include <map>
#include <string>
#include <vector>

namespace SCMiner {

// In the order of the card. A moment goes to one of them (activityNow).
enum class WalletActivity { Mining, Contracts, Trading, Other };
constexpr int WALLET_ACTIVITIES = 4;

// The T line's word for it: "mining", "contracts", "trading", "other"
const char* activityWord(WalletActivity activity);
// The T line of a span: "T <from> <to> <activity> <ship>" (the ship's name for
// mining alone)
std::string spanLine(const Wallet::Span& span);
// ...read back; false where it is not one
bool spanOfLine(const std::string& line, Wallet::Span& out);
// A span added to a session's: one going on from where the last of the same
// activity and ship got to (a span written again as it grew, or carried on)
// lengthens it
void addSpan(std::vector<Wallet::Span>& spans, const Wallet::Span& span);

// A ship that mines, by the class or the name the game gives it: one of
// MINING_SHIPS (minerKind), or one the scan knows to mine without a panel of
// its own - the ROC, the Arrastra, the Orion (panelsWanted's list)
bool shipMines(const std::string& ship);

// The activity of a moment, the first that applies: in the pilot's seat of a
// ship that mines, or in one of a MOLE's turrets (`turret` 0..2, -1 none);
// goods bought on board; a contract running; else Other. The seat is what the
// player does that moment, goods bought a trip under way; a contract can stay
// taken for hours without being worked on.
WalletActivity activityNow(bool pilot, int turret, const std::string& ship, bool contractRunning, bool goodsOnBoard);

// A deal at a commodity terminal as the wallet labels it: "Sold 35 SCU
// Quantainium"
struct WalletDeal {
    bool sold = false;
    double scu = 0.0;
    std::string commodity;
};
// ...a change's deals - two or three made together one after the other, a
// comma between them, the terminal after them; none where its label says
// anything else
std::vector<WalletDeal> walletDeals(const std::string& what);
// An ore the code knows, raw or refined: a ship's (MINERAL_SIGNATURES) or the
// ROC's - "Quantainium (Raw)", "Gold (Ore)", "Taranite"
bool minedOre(const std::string& commodity);
// A gathering order's reward: a contract of the "Purchase Order: Ship Mined
// Ore" kind (Shubin's, any size)
bool gatheringOrder(const std::string& what);

// Goods bought at commodity terminals, over a channel's whole wallet, first
// in first out per commodity: a sale takes from the oldest buy of its
// commodity still on board; what it cannot take was not bought (ore mined,
// salvage). A buy is off board once sold, after an insurance claim, or after
// GOODS_ON_BOARD_S of play since it. Serves the money (which sales are
// Trading) and the clock (goods on board now).
struct WalletGoods {
    // a sale's change (by its time): of each of its deals, the SCU taken
    // from goods bought before
    std::map<long long, std::vector<double>> taken;
    bool onBoard = false;   // goods bought still on board at the moment asked for
};
WalletGoods walletGoods(const std::vector<Wallet::Session>& sessions, long long now);
// Goods lost with a ship would keep the clock on Trading for good: a buy
// counts as on board for four hours of play at most - a trade run's length
constexpr long long GOODS_ON_BOARD_S = 4 * 3600;

// A row of an opened activity: an ore sold, a cost, a ship's time, a
// contract, a commodity, a kind
struct ActivityRow {
    std::string name;        // as the wallet says it, in English: "Quantainium", "Refinery", "MISC Prospector"
    std::string detail;      // shown after it (a claim's ship); empty none
    double scu = 0.0;        // goods' SCU; 0 none
    int count = 0;           // the changes in it (refinery orders)
    long long aUec = 0;
    long long seconds = 0;   // a ship's time in its seat
};

// A period by activity: the money, the time recorded, and the rows of each
struct ActivitySums {
    long long aUec[WALLET_ACTIVITIES] = {};        // the four add up to the period's total
    long long seconds[WALLET_ACTIVITIES] = {};     // time of play recorded
    long long timedAuec[WALLET_ACTIVITIES] = {};   // money of the sessions with time recorded
    bool timed = false;                            // time recorded in the period at all
    // Mining's: ORE SOLD, its gathering orders, COSTS (Refinery, Mining gear,
    // claims of ships that mine), TIME by ship
    std::vector<ActivityRow> oreSold, orders, costs, ships;
    std::vector<ActivityRow> contracts;            // Contracts': each contract's rewards
    std::vector<ActivityRow> sold, bought;         // Trading's, by commodity
    std::vector<ActivityRow> earned, spent;        // Other's, by kind (walletKindOf)
};
// ...of these sessions (a period's), with the goods of the whole wallet
// (walletGoods); the rows the most first
ActivitySums activitySums(const std::vector<const Wallet::Session*>& sessions, const WalletGoods& goods);

// aUEC an hour of an activity: its money over its time, of the sessions that
// have time recorded - a session played before the time was recorded says
// nothing of either; false where the activity has no time
bool activityAnHour(const ActivitySums& sums, WalletActivity activity, long long& perHour);

}  // namespace SCMiner
