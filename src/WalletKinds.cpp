// The kinds set by hand on the Wallet's changes (WalletKinds.h), and which
// changes the automatic labelling still names.
#include "WalletKinds.h"

#include "Wallet.h"

#include <utility>

namespace SCMiner {

namespace {

// How long after a change the log may still tell what made it: a shop's or a claim's line comes within seconds,
// a refinery bill once its terminal is read (WalletService labels every two seconds)
constexpr long long LABEL_WITHIN = 180;

}  // namespace

bool isHandKind(const std::string& what) {
    for (const char* kind : HAND_KINDS) {
        if (what == kind) return true;
    }
    return false;
}

bool kindByHand(const std::string& what) { return what.empty() || isHandKind(what); }

bool setKindByHand(Wallet& wallet, long long at, const std::string& kind) {
    if (!isHandKind(kind)) return false;
    const Wallet::Change* c = std::as_const(wallet).changeAt(at);
    return c != nullptr && kindByHand(c->what) && wallet.labelInSession(at, kind);
}

bool labelWanted(const std::string& what, long long at, long long now, bool starting, bool shipsNew) {
    if (what.empty()) return starting || now - at < LABEL_WITHIN;
    return shipsNew && what == "Insurance claim";
}

}  // namespace SCMiner
