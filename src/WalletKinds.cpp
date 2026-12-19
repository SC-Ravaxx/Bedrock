// The kinds set by hand on the Wallet's changes (WalletKinds.h), and which
// changes the automatic labelling still names.
#include "WalletKinds.h"

#include "Wallet.h"

namespace SCMiner {

namespace {

// How long after a change the log may still tell what made it: a shop's or a
// claim's line comes within seconds, a refinery order's bill once its terminal
// has been read (WalletService's labelling, every two seconds)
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
    for (const Wallet::Session& s : wallet.sessions()) {
        for (const Wallet::Change& c : s.changes) {
            if (c.at == at) return kindByHand(c.what) && wallet.label(at, kind);
        }
    }
    return false;
}

bool labelWanted(const std::string& what, long long at, long long now, bool starting, bool shipsNew) {
    if (what.empty()) return starting || now - at < LABEL_WITHIN;
    return shipsNew && what == "Insurance claim";
}

}  // namespace SCMiner
