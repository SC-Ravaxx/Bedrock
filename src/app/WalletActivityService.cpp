// The time of play by activity (WalletActivity.h): while a wallet session is
// open, a look at the player every WALLET_ACTIVITY_LOOK_S - the seat and its
// ship, the contracts running, goods bought on board - and the span of what it
// finds goes on in the session (T lines in the wallet file).
#include "AppInternal.h"
#include "WalletActivity.h"

namespace SCMiner {

void Application::serviceWalletActivity(bool open, long long now) {
    const auto at = std::chrono::steady_clock::now();
    if (!open || !wallet_ || at - lastActivityLook_ < std::chrono::seconds(WALLET_ACTIVITY_LOOK_S)) return;
    lastActivityLook_ = at;
    const std::string ship = seatShip();
    const WalletActivity activity =
        activityNow(seated(), telemetrySeat_.known ? telemetrySeat_.turret : -1, ship,
                    !library_.runningContracts().empty(), walletGoods(wallet_->sessions(), now).onBoard);
    wallet_->doing(now, activity, GameState::label(ship));
}

}  // namespace SCMiner
