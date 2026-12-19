#pragma once
// The kinds a player gives a change the game's log does not explain (the KIND panel), kept as the change's label
// (an L line), so a reload keeps it, older builds show it and walletKindOf counts it as itself.
#include "Lang.h"

#include <string>

namespace SCMiner {

class Wallet;

// In the panel's order; their English names are what the wallet keeps
inline constexpr const char* HAND_KINDS[] = {TR_NOOP("Fuel and repair"), TR_NOOP("Fines"),  TR_NOOP("Transfers"),
                                             TR_NOOP("Food and drink"),  TR_NOOP("Medical"), TR_NOOP("Items"),
                                             TR_NOOP("Other")};
inline constexpr int HAND_KIND_COUNT = (int)(sizeof(HAND_KINDS) / sizeof(HAND_KINDS[0]));

// Whether `what`, a change's label, is one of them
bool isHandKind(const std::string& what);
// A change whose kind may be set by hand: nothing from the log says what made
// it, or its kind was set by hand before
bool kindByHand(const std::string& what);
// Sets the kind of the change at `at` (Unix seconds) - one of HAND_KINDS, on
// such a change only; false where nothing changed
bool setKindByHand(Wallet& wallet, long long at, const std::string& kind);
// Whether the automatic labelling is to name a change labelled `what` made at `at`: an empty one for three minutes
// (the whole session while `starting`), a claim once a ship is learned; a kind set by hand stays.
bool labelWanted(const std::string& what, long long at, long long now, bool starting, bool shipsNew);

}  // namespace SCMiner
