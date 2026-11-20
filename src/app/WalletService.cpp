// The Wallet page's figures: Game Telemetry's stream read on a thread of its
// own (TelemetryFeed.h), the aUEC balance it tells kept in sessions in
// wallet.txt (Wallet.h), and what the page is to say while there is none.
#include "AppInternal.h"
#include "AppPaths.h"
#include "GameFiles.h"

#include <algorithm>
#include <cctype>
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
            // (at the moment it was first seen at that figure, not three seconds on)
            const long long firstSeen = secondsNow - (ms - walletSettle_.since()) / 1000;
            changed |= wallet_->seen(held, firstSeen, walletGame_);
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

    // What made the session's changes, as soon as the log, the terminals'
    // deals or a refinery order's bill tells it: a change for three minutes
    // after it, and every change of the session for three minutes after
    // Bedrock started - the log is read from its start again then
    if (walletStartedAt_ == 0) walletStartedAt_ = secondsNow;
    if (!wallet_->sessions().empty() && now - lastWalletLabel_ >= std::chrono::seconds(2)) {
        lastWalletLabel_ = now;
        const bool starting = secondsNow - walletStartedAt_ < 180;
        const long long sessionFrom = wallet_->sessions().back().from;
        std::vector<std::pair<long long, long long>> open;   // when, how much
        for (const Wallet::Change& c : wallet_->sessions().back().changes) {
            if (c.what.empty() && (starting || secondsNow - c.at < 180)) open.emplace_back(c.at, c.delta);
        }
        if (!open.empty()) {
            if (!library_.gameLog().empty()) {
                std::string channel = library_.gameLog().parent_path().filename().string();
                for (char& ch : channel) ch = (char)std::toupper((unsigned char)ch);
                walletLog_.setTexts(AppPaths::data() / ("game_text_" + channel + ".ini"));
            }
            std::vector<MoneyEvent> events(walletLog_.events().begin(), walletLog_.events().end());
            for (const Trade& t : library_.trades().trades()) {
                if (t.refused) continue;
                MoneyEvent e = eventOf(t);
                if (e.ms >= (sessionFrom - 60) * 1000) events.push_back(std::move(e));
            }
            for (const RefineryOrder& o : refineryOrders_.orders()) {
                MoneyEvent e;
                if (eventOf(o, e)) events.push_back(std::move(e));
            }
            for (const auto& [at, delta] : open) {
                const std::string what = whatMade(at, delta, events);
                if (!what.empty()) changed |= wallet_->label(at, what);
            }
        }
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
