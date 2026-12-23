// An income shared among the crew (WalletSplit.h): the panel a change opens, the refinery bill that goes with an
// income, the share.
#include "WalletSplit.h"

#include "TextTools.h"
#include "WalletKinds.h"
#include "WalletLog.h"
#include "WhereToBuy.h"

#include <algorithm>

namespace SCMiner {

namespace {

// The place a label ends with - the `where` whatMade puts after its last " · ": "Sold 35 SCU Quantainium · ARC-L1
// Wide Forest Station" -; "" where it names none
std::string placeOf(const std::string& what) {
    static const std::string DOT = " \xC2\xB7 ";
    const size_t dot = what.rfind(DOT);
    return dot == std::string::npos ? std::string() : TextTools::trimmed(what.substr(dot + DOT.size()));
}

// Whether two places are one: where Bedrock knows both, by where they stand (navPoint, as a sale's check finds its
// system: "ARC-L1" is "ARC-L1 Wide Forest Station"); else by name
bool samePlace(const std::string& a, const std::string& b) {
    NavPoint pa, pb;
    if (navPoint(a, "", pa) && navPoint(b, "", pb)) {
        return pa.system == pb.system && pa.x == pb.x && pa.y == pb.y && pa.z == pb.z;
    }
    return TextTools::sameAscii(a, b);
}

}  // namespace

ChangePanel changePanel(const Wallet::Change& c) {
    if (kindByHand(c.what)) return ChangePanel::Kind;
    return c.delta > 0 ? ChangePanel::Split : ChangePanel::None;
}

const Wallet::Change* refineryBillFor(const Wallet::Change& income, const std::vector<Wallet::Session>& sessions) {
    const std::string station = placeOf(income.what);
    if (station.empty()) return nullptr;
    const Wallet::Change* bill = nullptr;
    for (const Wallet::Session& s : sessions) {
        for (const Wallet::Change& c : s.changes) {
            if (c.at >= income.at || income.at - c.at > SPLIT_BILL_WITHIN || (bill && c.at <= bill->at)) continue;
            if (walletKindOf(c.what) == WalletKind::REFINERY && samePlace(placeOf(c.what), station)) bill = &c;
        }
    }
    return bill;
}

long long splitShare(long long income, long long bill, int players) {
    const long long left = income + bill;
    return left > 0 ? left / std::clamp(players, SPLIT_PLAYERS_MIN, SPLIT_PLAYERS_MAX) : 0;
}

int splitPlayers(int players, int step) { return std::clamp(players + step, SPLIT_PLAYERS_MIN, SPLIT_PLAYERS_MAX); }

std::wstring splitDigits(long long share) { return std::to_wstring(share); }

}  // namespace SCMiner
