// The Wallet page's figures: Game Telemetry's stream read on a thread of its
// own (TelemetryFeed.h), the aUEC balance it tells kept in sessions in
// wallet.txt (Wallet.h), and what the page is to say while there is none.
#include "AppInternal.h"
#include "AppPaths.h"
#include "GameFiles.h"

#include <algorithm>
#include <ctime>

namespace SCMiner {

void Application::serviceWallet() {
    if (!gui_) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastWalletLook_ < std::chrono::milliseconds(250)) return;
    lastWalletLook_ = now;
    const long long secondsNow = (long long)std::time(nullptr);
    bool changed = false;
    if (!wallet_) {
        wallet_ = std::make_unique<Wallet>(AppPaths::data() / "wallet.txt");
        wallet_->load();
        telemetryFeed_ = std::make_unique<Telemetry::Feed>();
        telemetryFeed_->start();
        changed = true;
    }
    const Telemetry::Feed::State state = telemetryFeed_->look();
    if (state.connected && state.connectedAt != walletStreamAt_) {
        // a stream come up: the game it is from - its process's start - and
        // a balance held anew
        walletStreamAt_ = state.connectedAt;
        walletGame_ = GameFiles::gameStarted();
        walletSettle_ = Settle(3000);
        walletTaken_ = false;
        std::cout << "\nGame Telemetry: the game's stream is up" << std::endl;
    }
    bool live = false;
    if (state.connected && state.last.actor && state.last.uec > 0) {
        const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        long long held = 0;
        if (walletSettle_.hold(state.last.uec, ms, held)) {
            changed |= wallet_->seen(held, secondsNow, walletGame_);
            walletTaken_ = true;
        } else if (walletTaken_) {
            wallet_->still(secondsNow);   // (not before: the session would be the last game's)
        }
        // the page has a balance once one has held in this stream
        live = walletTaken_;
    }
    if (!state.connected && walletStreamAt_ != 0 && walletMode_ == (int)MinerGUI::WalletView::Live) {
        std::cout << "\nGame Telemetry: the game's stream is down" << std::endl;
        wallet_->flush();
    }

    // With no balance: the game running or not, and Game Telemetry on in its
    // settings or not (as the Settings' look last found it)
    using V = MinerGUI::WalletView;
    V::Mode mode = V::Closed;
    if (live) {
        mode = V::Live;
    } else if (state.connected) {
        mode = V::Waiting;   // the stream up, the game still loading
    } else {
        if (gui_->walletPageShown() && now - lastWalletGameLook_ >= std::chrono::seconds(5)) {
            lastWalletGameLook_ = now;
            walletGameRunning_ = GameFiles::gameRunning();
        }
        bool offered = false, on = telemetryWanted_ == 1;
        for (const GameTelemetry::Channel& c : telemetryChannels_) {
            offered |= c.hasOption;
            on |= c.hasOption && c.on;
        }
        const bool off = telemetryLooked_ && offered && !on;
        mode = off ? V::Off : walletGameRunning_ ? V::Waiting : V::Closed;
    }
    if (changed || (int)mode != walletMode_ ||
        (mode == V::Live && gui_->walletPageShown() && now - lastWalletPush_ >= std::chrono::seconds(5))) {
        walletMode_ = (int)mode;
        lastWalletPush_ = now;
        V view;
        view.mode = mode;
        view.sessions = wallet_->sessions();
        view.now = secondsNow;
        gui_->setWallet(std::move(view));
    }
}

}  // namespace SCMiner
